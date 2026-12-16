// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    rendttf.cpp

    TrueType/OpenType font files for layout text.

***************************************************************************/

#include "emu.h"
#include "rendttf.h"

#include "emuopts.h"
#include "fileio.h"
#include "render.h"
#include "rendfont.h"

#include "corestr.h"
#include "util/path.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wcast-qual"
#pragma GCC diagnostic ignored "-Wshadow"
#if !defined(__clang__)
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#endif
#endif
#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include "bgfx/3rdparty/stb/stb_truetype.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif


namespace {

// glyphs are rasterised at this height and scaled by render_font
constexpr float RASTER_HEIGHT = 128.0f;

// slant of synthetic italics (about 12 degrees)
constexpr float SYNTH_SLANT = 0.21f;

// extra stroke width of synthetic bold, relative to the height
constexpr float SYNTH_BOLD = 0.03f;

} // anonymous namespace


//**************************************************************************
//  TTF MEMORY FONT
//**************************************************************************

struct ttf_memory_font::impl
{
	data_ptr        data;
	stbtt_fontinfo  info;
	float           scale = 0.0f;
	int             ascent = 0;
	int             height = 0;
	int             bold = 0;       // synthetic bold, in pixels
	bool            italic = false; // synthetic italic
};


ttf_memory_font::ttf_memory_font()
{
}


ttf_memory_font::~ttf_memory_font()
{
}


bool ttf_memory_font::load(data_ptr data, bool synth_bold, bool synth_italic, int &height)
{
	if (!data || data->empty())
		return false;

	auto f = std::make_unique<impl>();
	f->data = std::move(data);
	int const offset = stbtt_GetFontOffsetForIndex(f->data->data(), 0);
	if ((0 > offset) || !stbtt_InitFont(&f->info, f->data->data(), offset))
		return false;

	int ascent, descent, linegap;
	stbtt_GetFontVMetrics(&f->info, &ascent, &descent, &linegap);
	f->scale = stbtt_ScaleForPixelHeight(&f->info, RASTER_HEIGHT);
	f->ascent = int(std::ceil(float(ascent) * f->scale));
	f->height = f->ascent - int(std::floor(float(descent) * f->scale));
	f->bold = synth_bold ? std::max(1, int(std::lround(float(f->height) * SYNTH_BOLD))) : 0;
	f->italic = synth_italic;

	height = f->height;
	m_impl = std::move(f);
	return true;
}


void ttf_memory_font::close()
{
	m_impl.reset();
}


//-------------------------------------------------
//  rasterise - draw one glyph with the given
//  scale factors into a bitmap one line high
//-------------------------------------------------

namespace {

void rasterise(
		stbtt_fontinfo const &info, int glyph,
		float sx, float sy,     // font units to pixels
		int ascent, int height, // baseline and line height in pixels
		int bold,               // synthetic bold, extra pixels
		float slant,            // synthetic italic, pixels per row
		bitmap_argb32 &bitmap, std::int32_t &xoffs)
{
	int x0, y0, x1, y1;
	stbtt_GetGlyphBitmapBox(&info, glyph, sx, sy, &x0, &y0, &x1, &y1);
	int const gw = x1 - x0;
	int const gh = y1 - y0;
	if ((0 >= gw) || (0 >= gh) || (0 >= height))
	{
		// blank glyph (e.g. space) - render_font still wants a bitmap
		bitmap.allocate(1, std::max(height, 1));
		bitmap.fill(rgb_t(0x00, 0xff, 0xff, 0xff));
		xoffs = 0;
		return;
	}

	std::vector<u8> cov(size_t(gw) * gh);
	stbtt_MakeGlyphBitmap(&info, cov.data(), gw, gh, gw, sx, sy, glyph);

	// horizontal shift per bitmap row for synthetic italics, relative to the
	// baseline; fractional shifts are spread over two pixels to avoid steps
	auto const shift =
			[ascent, slant] (int row) -> float
			{
				return float(ascent - row) * slant;
			};
	int const minshift = int(std::floor(std::min(shift(0), shift(height - 1))));
	int const maxshift = int(std::ceil(std::max(shift(0), shift(height - 1))));
	int const bw = gw + bold + (maxshift - minshift) + (slant ? 1 : 0);

	bitmap.allocate(bw, height);
	bitmap.fill(rgb_t(0x00, 0xff, 0xff, 0xff));
	xoffs = x0 + minshift;

	std::vector<float> row(bw);
	for (int y = 0; y < gh; y++)
	{
		int const dy = ascent + y0 + y;
		if ((0 > dy) || (height <= dy))
			continue;
		u8 const *const src = &cov[size_t(y) * gw];
		float const off = shift(dy) - float(minshift);
		int const whole = int(std::floor(off));
		float const frac = off - float(whole);
		std::fill(row.begin(), row.end(), 0.0f);
		for (int dx = 0; dx < (gw + bold); dx++)
		{
			// synthetic bold: widest coverage of the pixels to the left
			u8 a = 0;
			for (int k = 0; k <= bold; k++)
			{
				int const x = dx - k;
				if ((0 <= x) && (gw > x))
					a = std::max(a, src[x]);
			}
			if (a)
			{
				int const x = whole + dx;
				if ((0 <= x) && (bw > x))
					row[x] += float(a) * (1.0f - frac);
				if (frac && (0 <= (x + 1)) && (bw > (x + 1)))
					row[x + 1] += float(a) * frac;
			}
		}
		u32 *const dst = &bitmap.pix(dy);
		for (int x = 0; x < bw; x++)
		{
			int const a = std::min(int(std::lround(row[x])), 0xff);
			if (a)
				dst[x] = rgb_t(u8(a), 0xff, 0xff, 0xff);
		}
	}
}

} // anonymous namespace


//-------------------------------------------------
//  get_bitmap - glyph at the raster height, used
//  by render_font for metrics
//-------------------------------------------------

bool ttf_memory_font::get_bitmap(char32_t chnum, bitmap_argb32 &bitmap, std::int32_t &width, std::int32_t &xoffs, std::int32_t &yoffs)
{
	if (!m_impl)
		return false;
	impl &f = *m_impl;

	// missing characters are drawn with glyph 0 (.notdef), like the OSD fonts do
	int const glyph = stbtt_FindGlyphIndex(&f.info, int(chnum));

	int advance, lsb;
	stbtt_GetGlyphHMetrics(&f.info, glyph, &advance, &lsb);
	width = int(std::lround(float(advance) * f.scale)) + f.bold;
	yoffs = 0;

	rasterise(f.info, glyph, f.scale, f.scale, f.ascent, f.height, f.bold, f.italic ? SYNTH_SLANT : 0.0f, bitmap, xoffs);
	return true;
}


//-------------------------------------------------
//  draw_scaled - draw a glyph directly at the
//  size it is displayed at, so text stays sharp
//  however large it is shown
//-------------------------------------------------

void ttf_memory_font::draw_scaled(char32_t chnum, float aspect, bitmap_argb32 &dest, std::int32_t left)
{
	dest.fill(rgb_t(0x00, 0xff, 0xff, 0xff));
	if (!m_impl || (0 >= dest.height()))
		return;
	impl &f = *m_impl;

	int const glyph = stbtt_FindGlyphIndex(&f.info, int(chnum));

	// dest is one line high; scale everything from the raster height to it
	float const ratio = float(dest.height()) / float(f.height);
	float const sy = f.scale * ratio;
	float const sx = sy * aspect;
	int const ascent = int(std::lround(float(f.ascent) * ratio));
	int const bold = f.bold ? std::max(1, int(std::lround(float(f.bold) * ratio * aspect))) : 0;
	float const slant = f.italic ? (SYNTH_SLANT * aspect) : 0.0f;

	bitmap_argb32 glyphbitmap;
	std::int32_t xoffs;
	rasterise(f.info, glyph, sx, sy, ascent, dest.height(), bold, slant, glyphbitmap, xoffs);

	// copy into place; the cell was laid out from the raster-height metrics,
	// so allow for a pixel of rounding difference at either side
	int const dx0 = xoffs - left;
	for (int y = 0; (y < glyphbitmap.height()) && (y < dest.height()); y++)
	{
		u32 const *const src = &glyphbitmap.pix(y);
		u32 *const dst = &dest.pix(y);
		for (int x = 0; x < glyphbitmap.width(); x++)
		{
			int const dx = dx0 + x;
			if ((0 <= dx) && (dest.width() > dx))
				dst[dx] = src[x];
		}
	}
}


//**************************************************************************
//  FONT LOOKUP FOR LAYOUTS
//**************************************************************************

namespace {

// metric-compatible free substitutes for common proprietary fonts
struct font_substitute
{
	char const *name;
	char const *subst[2];
};

font_substitute const f_substitutes[] =
{
	{ "Arial",              { "Liberation Sans",        "Arimo" } },
	{ "Helvetica",          { "Liberation Sans",        "Arimo" } },
	{ "Arial Narrow",       { "Liberation Sans Narrow", nullptr } },
	{ "Times New Roman",    { "Liberation Serif",       "Tinos" } },
	{ "Times",              { "Liberation Serif",       "Tinos" } },
	{ "Courier New",        { "Liberation Mono",        "Cousine" } },
	{ "Courier",            { "Liberation Mono",        "Cousine" } },
	{ "Calibri",            { "Carlito",                nullptr } },
	{ "Cambria",            { "Caladea",                nullptr } }
};


bool has_font_extension(std::string_view name)
{
	for (std::string_view ext : { std::string_view(".ttf"), std::string_view(".otf"), std::string_view(".ttc") })
		if ((name.length() > ext.length()) && !core_stricmp(name.substr(name.length() - ext.length()), ext))
			return true;
	return false;
}


std::string strip_spaces(std::string_view name)
{
	std::string result;
	for (char c : name)
		if (' ' != c)
			result.push_back(c);
	return result;
}

} // anonymous namespace


//-------------------------------------------------
//  layout_font_file - load a font file, sharing
//  the data between users
//-------------------------------------------------

std::shared_ptr<std::vector<u8> const> render_manager::layout_font_file(emu_file &file, std::string const &filename)
{
	if (file.open(filename))
		return nullptr;

	std::string const key(file.fullpath());
	auto const found(m_layout_font_files.find(key));
	if (m_layout_font_files.end() != found)
	{
		file.close();
		return found->second;
	}

	u64 const size(file.size());
	if (!size || (size > (64U << 20)))
	{
		file.close();
		return nullptr;
	}
	auto data = std::make_shared<std::vector<u8> >(size);
	if (file.read(data->data(), size) != size)
	{
		file.close();
		return nullptr;
	}
	file.close();

	osd_printf_verbose("Layout font file %s loaded\n", key);
	m_layout_font_files.emplace(key, data);
	return data;
}


//-------------------------------------------------
//  layout_font_open - try to open one family
//  from font files or the system
//-------------------------------------------------

std::unique_ptr<osd_font> render_manager::layout_font_open(std::string_view family, bool bold, bool italic, char const *searchpath, char const *dirname, int &height)
{
	// candidate file names, best match first; the flags say what must be synthesised
	struct candidate { std::string name; bool synth_bold, synth_italic; };
	std::vector<candidate> candidates;
	if (has_font_extension(family))
	{
		candidates.push_back(candidate{ std::string(family), bold, italic });
	}
	else
	{
		std::string const base(strip_spaces(family));
		static char const *const exts[] = { ".ttf", ".otf" };
		auto const add =
				[&candidates, &base] (char const *style, bool sb, bool si)
				{
					for (char const *ext : exts)
						candidates.push_back(candidate{ base + style + ext, sb, si });
				};
		if (bold && italic)
		{
			add("-BoldItalic", false, false);
			add("-BoldOblique", false, false);
			add("-Italic", true, false);
			add("-Bold", false, true);
			add("-Regular", true, true);
			add("", true, true);
		}
		else if (bold)
		{
			add("-Bold", false, false);
			add("-Regular", true, false);
			add("", true, false);
		}
		else if (italic)
		{
			add("-Italic", false, false);
			add("-Oblique", false, false);
			add("-Regular", false, true);
			add("", false, true);
		}
		else
		{
			add("-Regular", false, false);
			add("", false, false);
		}
	}

	auto const try_files =
			[this, &candidates, &height] (emu_file &file, std::string const &prefix) -> osd_font::ptr
			{
				for (candidate const &c : candidates)
				{
					std::string filename(prefix);
					util::path_append(filename, c.name);
					auto data(layout_font_file(file, filename));
					if (data)
					{
						auto font(std::make_unique<ttf_memory_font>());
						if (font->load(std::move(data), c.synth_bold, c.synth_italic, height))
							return font;
						osd_printf_warning("Layout font file %s is not a usable TrueType/OpenType font\n", filename);
					}
				}
				return nullptr;
			};

	// 1. next to the layout (artwork directory or archive)
	std::string const search(searchpath ? searchpath : "");
	std::string const dir(dirname ? dirname : "");
	if (!search.empty() || !dir.empty())
	{
		emu_file file(search.empty() ? dir : search, OPEN_FLAG_READ);
		auto font(try_files(file, search.empty() ? std::string() : dir));
		if (font)
			return font;
	}

	// 2. font path
	{
		emu_file file(machine().options().font_path(), OPEN_FLAG_READ);
		auto font(try_files(file, std::string()));
		if (font)
			return font;
	}

	// 3. system font through the OSD font provider
	if (!has_font_extension(family))
	{
		std::string name(family);
		if (bold)
			name += "[B]";
		if (italic)
			name += "[I]";
		osd_font::ptr font(machine().osd().font_alloc());
		if (font && font->open(machine().options().font_path(), name, height))
			return font;
	}

	return nullptr;
}


//-------------------------------------------------
//  layout_font_alloc - get a font for a layout
//  text component
//-------------------------------------------------

std::unique_ptr<render_font> render_manager::layout_font_alloc(std::string_view family, bool bold, bool italic, char const *searchpath, char const *dirname)
{
	// no font requested - artwork font as before
	if (family.empty())
	{
		if (!bold && !italic)
			return font_alloc(machine().options().artwork_font());
		family = machine().options().artwork_font();
	}

	std::string const desc(util::string_format("'%s'%s%s", family, bold ? " bold" : "", italic ? " italic" : ""));
	int height = 0;

	osd_font::ptr font(layout_font_open(family, bold, italic, searchpath, dirname, height));

	// free substitute for a well-known proprietary font
	if (!font)
	{
		for (font_substitute const &s : f_substitutes)
		{
			if (core_stricmp(s.name, family))
				continue;
			for (char const *subst : s.subst)
			{
				if (!subst)
					break;
				font = layout_font_open(subst, bold, italic, searchpath, dirname, height);
				if (font)
				{
					if (m_layout_font_warnings.emplace(desc).second)
						osd_printf_warning("Layout font %s not found, using substitute '%s'\n", desc, subst);
					break;
				}
			}
			break;
		}
	}

	if (font)
		return std::unique_ptr<render_font>(new render_font(*this, std::move(font), height));

	// give up and use the artwork font
	if (m_layout_font_warnings.emplace(desc).second)
		osd_printf_warning("Layout font %s not found (looked next to the layout, in -fontpath and in the system fonts), using the artwork font\n", desc);
	return font_alloc(machine().options().artwork_font());
}


//-------------------------------------------------
//  layout_font - shared font for layout text
//  components, opened on first use
//-------------------------------------------------

render_font &render_manager::layout_font(std::string_view family, bool bold, bool italic, char const *searchpath, char const *dirname)
{
	std::string key(util::string_format("%s|%d|%d|%s|%s", family, bold ? 1 : 0, italic ? 1 : 0, searchpath ? searchpath : "", dirname ? dirname : ""));
	if (m_layout_fonts_closed)
		key = "|closed";
	auto found(m_layout_fonts.find(key));
	if (m_layout_fonts.end() == found)
	{
		// after exit has begun only the built-in font is safe to open
		std::unique_ptr<render_font> font(m_layout_fonts_closed ? font_alloc(nullptr) : layout_font_alloc(family, bold, italic, searchpath, dirname));
		found = m_layout_fonts.emplace(std::move(key), std::move(font)).first;
	}
	return *found->second;
}


//-------------------------------------------------
//  layout_fonts_close - release layout fonts
//  while the OSD font provider still runs
//-------------------------------------------------

void render_manager::layout_fonts_close()
{
	m_layout_fonts.clear();
	m_layout_fonts_closed = true;
}

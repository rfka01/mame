// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    rendttf.h

    TrueType/OpenType font files for layout text.

    Layout <text> and <simplecounter> components may name a font with
    the font, bold and italic attributes.  The font is looked up in
    this order:

    1. a font file next to the layout (artwork directory or archive)
    2. a font file in the font path (-fontpath, "fonts" by default)
    3. an installed system font, via the OSD font provider
    4. a metric-compatible free substitute for well-known proprietary
       fonts (Arial -> Liberation Sans etc.), again 1 to 3
    5. the artwork font (-artwork_font), with a warning

    Font files are found by name: the family with spaces removed,
    a dash and the style, i.e. Family-Regular, Family-Italic,
    Family-Bold or Family-BoldItalic, with extension .ttf or .otf.

***************************************************************************/

#ifndef MAME_EMU_RENDTTF_H
#define MAME_EMU_RENDTTF_H

#pragma once

#include "osdepend.h"

#include <memory>
#include <vector>


// ======================> ttf_memory_font

// an osd_font that rasterises a font file held in memory
class ttf_memory_font : public osd_font
{
public:
	using data_ptr = std::shared_ptr<std::vector<u8> const>;

	ttf_memory_font();
	virtual ~ttf_memory_font();

	// load the font data; synthesise bold/italic if the face lacks them
	bool load(data_ptr data, bool synth_bold, bool synth_italic, int &height);

	// osd_font interface
	virtual bool open(std::string const &font_path, std::string const &name, int &height) override { return false; }
	virtual void close() override;
	virtual bool get_bitmap(char32_t chnum, bitmap_argb32 &bitmap, std::int32_t &width, std::int32_t &xoffs, std::int32_t &yoffs) override;

	// draw a glyph at the size it is displayed at; dest is one line high,
	// left is the x offset of its left edge from the pen position
	void draw_scaled(char32_t chnum, float aspect, bitmap_argb32 &dest, std::int32_t left);

private:
	struct impl;
	std::unique_ptr<impl> m_impl;
};

#endif // MAME_EMU_RENDTTF_H

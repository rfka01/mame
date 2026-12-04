// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    Commodore PC 10-III / PC 20-III on-board video (Paradise PVC4)

    The PVC4 is set up as a monochrome or as a color adapter by rear panel
    switch 2:
      monochrome: MDA text, Hercules 720x348 graphics (2 pages),
                  132 columns text with 25 or 44 lines
      color:      CGA text and graphics, Plantronics ColorPlus 320x200 in
                  16 colors and 640x200 in 4 colors, 132x25 text
    The 132 column modes ("Alpha132") are set up by Commodore's VSET utility
    (AGA video setup): it writes an extended mode register at 3BAh (write
    only, monochrome) or 3DFh (color, the same bits shifted left by one):
      bit 6 (3DFh bit 7)  set by VSET together with the other bits, unknown
      bit 3 (3DFh bit 4)  132 columns, 24 MHz dot clock, 8 pixel cells
    and programs the CRTC for 132 displayed characters.
    The board enables or disables the adapter through its configuration
    register at 230h ("AUTOCONFIG": the BIOS leaves it off when it finds an
    expansion card of the same kind).

    Character generator 318086-0x (32 KiB), 16 bytes per character, pixels
    stored LSB first:
      A14       character set: 0 Scandinavian (code page 865), 1 USA (437)
      A13       selects slightly different variants, not used here
      A12       character code bit 7
      A11       0 MDA font (9x14 cells), 1 CGA font (8x8 cells)
      A10-A4    character code bits 6-0
      A3-A0     row

    Documentation: Commodore PC 10-III / PC 20-III technical manual and
    user's manual, appendix L (video modes)

    TODO:
    - the font used in 132 column mode is a guess: the monochrome 9x14
      font (without the 9th column) when the character cells are taller
      than 8 lines, the 8x8 font otherwise
    - VSET's "emulation text" mode (E80)
    - light pen
    - the composite color decoding is a simple model, the color carrier
      phase does not depend on the horizontal sync position

***************************************************************************/

#include "emu.h"
#include "pc10iii_v.h"

#include <numbers>

#define LOG_REGS (1U << 1)

//#define VERBOSE (LOG_GENERAL | LOG_REGS)
#include "logmacro.h"


DEFINE_DEVICE_TYPE(PC10III_VIDEO, pc10iii_video_device, "pc10iii_video", "Commodore PC 10-III on-board video (Paradise PVC4)")


namespace {

constexpr XTAL MDA_CLOCK(16'257'000);
constexpr XTAL CGA_CLOCK(14'318'181);
constexpr XTAL ALPHA132_CLOCK(24'000'000);

} // anonymous namespace


pc10iii_video_device::pc10iii_video_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock) :
	device_t(mconfig, PC10III_VIDEO, tag, owner, clock),
	device_palette_interface(mconfig, *this),
	m_screen(*this, "screen"),
	m_crtc(*this, "crtc"),
	m_monitor(*this, "MONITOR"),
	m_chargen(*this, finder_base::DUMMY_TAG),
	m_mono(false),
	m_enable(true),
	m_charset(0x4000),
	m_charbank(0),
	m_mode(0),
	m_hgc_config(0),
	m_color_select(0),
	m_plantronics(0),
	m_ext(0),
	m_crtc_index(0),
	m_crtc_r9(0),
	m_hsync(false),
	m_vsync(false),
	m_video_toggle(0),
	m_frame(0),
	m_hpixels(8)
{
}


static INPUT_PORTS_START( pc10iii_video )
	PORT_START("MONITOR")
	PORT_CONFNAME( 0x03, 0x00, "Color monitor" )
	PORT_CONFSETTING(    0x00, "RGBI" )
	PORT_CONFSETTING(    0x01, "Composite color (JMP614 in)" )
	PORT_CONFSETTING(    0x02, "Composite monochrome (JMP614 out)" )
INPUT_PORTS_END

ioport_constructor pc10iii_video_device::device_input_ports() const
{
	return INPUT_PORTS_NAME( pc10iii_video );
}


void pc10iii_video_device::device_add_mconfig(machine_config &config)
{
	SCREEN(config, m_screen);
	m_screen->set_raw(CGA_CLOCK, 912, 0, 640, 262, 0, 200);
	m_screen->set_screen_update(m_crtc, FUNC(mc6845_device::screen_update));

	MC6845(config, m_crtc, CGA_CLOCK / 8);
	m_crtc->set_screen(m_screen);
	m_crtc->set_show_border_area(false);
	m_crtc->set_char_width(8);
	m_crtc->set_update_row_callback(FUNC(pc10iii_video_device::update_row));
	m_crtc->out_hsync_callback().set(FUNC(pc10iii_video_device::hsync_w));
	m_crtc->out_vsync_callback().set(FUNC(pc10iii_video_device::vsync_w));
}


void pc10iii_video_device::device_start()
{
	// CGA colors (RGBI, with dark yellow turned into brown by the monitor)
	for (unsigned i = 0; i < 16; i++)
	{
		u8 const intensity = BIT(i, 3) ? 0x55 : 0x00;
		u8 const r = (BIT(i, 2) ? 0xaa : 0x00) + intensity;
		u8 g = (BIT(i, 1) ? 0xaa : 0x00) + intensity;
		u8 const b = (BIT(i, 0) ? 0xaa : 0x00) + intensity;
		if (i == 6)
			g = 0x55;
		set_pen_color(i, rgb_t(r, g, b));
	}

	// monochrome monitor
	set_pen_color(PEN_MONO + 0, rgb_t(0x00, 0x00, 0x00));
	set_pen_color(PEN_MONO + 1, rgb_t(0x00, 0x55, 0x00));
	set_pen_color(PEN_MONO + 2, rgb_t(0x00, 0xaa, 0x00));
	set_pen_color(PEN_MONO + 3, rgb_t(0x00, 0xff, 0x00));

	m_line.resize(2048);
	m_signal.resize(2048 * 4 + 16);
	for (unsigned k = 0; k < 8; k++)
	{
		m_carrier_cos[k] = cosf(2.0f * std::numbers::pi_v<float> * k / 8.0f);
		m_carrier_sin[k] = sinf(2.0f * std::numbers::pi_v<float> * k / 8.0f);
	}

	m_vram = std::make_unique<u8[]>(0x10000);
	std::fill_n(m_vram.get(), 0x10000, 0);

	save_pointer(NAME(m_vram), 0x10000);
	save_item(NAME(m_mono));
	save_item(NAME(m_enable));
	save_item(NAME(m_charset));
	save_item(NAME(m_charbank));
	save_item(NAME(m_mode));
	save_item(NAME(m_hgc_config));
	save_item(NAME(m_color_select));
	save_item(NAME(m_plantronics));
	save_item(NAME(m_ext));
	save_item(NAME(m_crtc_index));
	save_item(NAME(m_crtc_r9));
	save_item(NAME(m_hsync));
	save_item(NAME(m_vsync));
	save_item(NAME(m_video_toggle));
	save_item(NAME(m_frame));
	save_item(NAME(m_hpixels));
}

void pc10iii_video_device::device_reset()
{
	m_mode = 0;
	m_hgc_config = 0;
	m_color_select = 0;
	m_plantronics = 0;
	m_ext = 0;
	update_clock();
}


void pc10iii_video_device::set_mono(bool mono)
{
	m_mono = mono;
	m_mode = 0;
	m_hgc_config = 0;
	m_ext = 0;
	update_clock();
}

void pc10iii_video_device::update_clock()
{
	if (m_ext & EXT_132)
	{
		m_hpixels = 8;
		m_crtc->set_unscaled_clock(ALPHA132_CLOCK / 8);
		m_crtc->set_hpixels_per_column(m_hpixels);
	}
	else if (m_mono)
	{
		bool const gfx = m_mode & MMODE_GFX;
		m_hpixels = gfx ? 16 : 9;
		m_crtc->set_unscaled_clock(MDA_CLOCK / (gfx ? 16 : 9));
		m_crtc->set_hpixels_per_column(m_hpixels);
	}
	else
	{
		m_hpixels = ((m_mode & CMODE_GFX) && (m_mode & CMODE_640)) ? 16 : 8;
		m_crtc->set_unscaled_clock(CGA_CLOCK / ((m_mode & CMODE_HIRES) ? 8 : 16));
		m_crtc->set_hpixels_per_column(m_hpixels);
	}
}

void pc10iii_video_device::hsync_w(int state)
{
	m_hsync = state;
}

void pc10iii_video_device::vsync_w(int state)
{
	m_vsync = state;
	if (state)
		m_frame++;
}


//**************************************************************************
//  BUS INTERFACE
//**************************************************************************

bool pc10iii_video_device::mem_decoded(offs_t offset) const
{
	if (!m_enable)
		return false;

	if (m_mono)
		return (offset < 0x8000) || (m_hgc_config & HCFG_PG1EN); // Hercules page 1 overlaps the CGA memory
	else
		return offset >= 0x8000;
}

u8 pc10iii_video_device::mem_r(offs_t offset)
{
	return m_vram[m_mono ? (offset & 0xffff) : (offset & 0x7fff)];
}

void pc10iii_video_device::mem_w(offs_t offset, u8 data)
{
	m_vram[m_mono ? (offset & 0xffff) : (offset & 0x7fff)] = data;
}

bool pc10iii_video_device::io_decoded(offs_t offset) const
{
	if (!m_enable)
		return false;

	if (m_mono)
		return (offset <= 0x0b) || (offset == 0x0f); // 3BCh-3BEh belong to the parallel port
	else
		return (offset >= 0x20) && (offset <= 0x2f);
}

u8 pc10iii_video_device::io_r(offs_t offset)
{
	u8 data = 0xff;

	if (m_mono)
	{
		switch (offset)
		{
		case 0x01: case 0x03: case 0x05: case 0x07:
			data = m_crtc->register_r();
			break;
		case 0x0a:
			// bit 0 horizontal retrace, bit 3 video, bit 7 vertical retrace (active low, Hercules)
			if (!machine().side_effects_disabled())
				m_video_toggle ^= 0x08;
			data = 0x70 | (m_hsync ? 0x01 : 0x00) | m_video_toggle | (m_vsync ? 0x00 : 0x80);
			break;
		}
	}
	else
	{
		switch (offset)
		{
		case 0x21: case 0x23: case 0x25: case 0x27:
			data = m_crtc->register_r();
			break;
		case 0x2a:
			// bit 0 display inactive, bit 3 vertical retrace
			data = 0xf0 | ((m_hsync || m_vsync) ? 0x01 : 0x00) | (m_vsync ? 0x08 : 0x00);
			break;
		}
	}

	return data;
}

void pc10iii_video_device::io_w(offs_t offset, u8 data)
{
	if (m_mono)
	{
		switch (offset)
		{
		case 0x00: case 0x02: case 0x04: case 0x06:
			crtc_address_w(data);
			break;
		case 0x01: case 0x03: case 0x05: case 0x07:
			crtc_register_w(data);
			break;
		case 0x0a:
			ext_w(data);
			break;
		case 0x08:
			LOGMASKED(LOG_REGS, "mono mode %02x\n", data);
			if (!(m_hgc_config & HCFG_GFXEN))
				data &= ~MMODE_GFX;
			if (!(m_hgc_config & HCFG_PG1EN))
				data &= ~MMODE_PG1;
			m_mode = data;
			update_clock();
			break;
		case 0x0f:
			LOGMASKED(LOG_REGS, "Hercules config %02x\n", data);
			m_hgc_config = data;
			break;
		}
	}
	else
	{
		switch (offset)
		{
		case 0x20: case 0x22: case 0x24: case 0x26:
			crtc_address_w(data);
			break;
		case 0x21: case 0x23: case 0x25: case 0x27:
			crtc_register_w(data);
			break;
		case 0x2f:
			ext_w(data >> 1);
			break;
		case 0x28:
			LOGMASKED(LOG_REGS, "color mode %02x\n", data);
			m_mode = data;
			update_clock();
			break;
		case 0x29:
			m_color_select = data;
			break;
		case 0x2d:
			LOGMASKED(LOG_REGS, "Plantronics %02x\n", data);
			m_plantronics = data & 0x70;
			update_clock();
			break;
		}
	}
}


void pc10iii_video_device::crtc_address_w(u8 data)
{
	m_crtc_index = data & 0x1f;
	m_crtc->address_w(data);
}

void pc10iii_video_device::crtc_register_w(u8 data)
{
	if (m_crtc_index == 9)
		m_crtc_r9 = data & 0x1f;
	m_crtc->register_w(data);
}

void pc10iii_video_device::ext_w(u8 data)
{
	LOGMASKED(LOG_REGS, "extended mode %02x\n", data);
	m_ext = data;
	update_clock();
}


//**************************************************************************
//  DISPLAY
//**************************************************************************

std::array<u8, 4> pc10iii_video_device::gfx_palette() const
{
	u8 const intensity = BIT(m_color_select, 4) ? 8 : 0;
	if (m_mode & CMODE_BW)
		return { u8(m_color_select & 0x0f), u8(3 | intensity), u8(4 | intensity), u8(7 | intensity) };
	else if (BIT(m_color_select, 5))
		return { u8(m_color_select & 0x0f), u8(3 | intensity), u8(5 | intensity), u8(7 | intensity) };
	else
		return { u8(m_color_select & 0x0f), u8(2 | intensity), u8(4 | intensity), u8(6 | intensity) };
}

MC6845_UPDATE_ROW(pc10iii_video_device::update_row)
{
	if (y >= bitmap.height())
		return;

	bool const video = m_enable && (m_mode & (m_mono ? MMODE_VIDEO : CMODE_VIDEO));
	if (!video)
	{
		u32 *pixel = &bitmap.pix(y);
		unsigned const width = std::min<unsigned>(x_count * m_hpixels, bitmap.width());
		std::fill_n(pixel, width, pen_color(0));
		return;
	}

	if (m_mono)
	{
		if (m_mode & MMODE_GFX)
			hgc_gfx_row(bitmap, y, ma, ra, x_count);
		else
			mda_text_row(bitmap, y, ma, ra, x_count, cursor_x);
	}
	else
	{
		// color modes render RGBI color numbers, sent to the RGBI or the composite output
		unsigned const width = std::min<unsigned>(x_count * m_hpixels, std::min<unsigned>(bitmap.width(), m_line.size()));
		if (m_mode & CMODE_GFX)
			cga_gfx_row(&m_line[0], ma, ra, x_count);
		else
			cga_text_row(&m_line[0], ma, ra, x_count, cursor_x);

		u32 *pixel = &bitmap.pix(y);
		u8 const monitor = m_monitor->read();
		if ((monitor == MONITOR_RGBI) || (m_ext & EXT_132)) // the 24 MHz dot clock isn't locked to the color carrier
		{
			for (unsigned x = 0; x < width; x++)
				*pixel++ = pen_color(m_line[x]);
		}
		else
		{
			// one pixel lasts one or two periods of the 14.31818 MHz clock (four per color carrier cycle)
			unsigned const ticks = ((m_mode & CMODE_HIRES) || (m_hpixels == 16)) ? 1 : 2;
			bool const color = (monitor == MONITOR_COMPOSITE_COLOR) && !(m_mode & CMODE_BW); // the BW bit turns off the color burst
			composite_row(pixel, width, ticks, color);
		}
	}
}

// NTSC composite output: the CGA chroma generator outputs a square wave at
// the color carrier frequency whose phase depends on the RGB bits; together
// with the intensity bit it gives four signal levels.  The signal is sampled
// eight times per carrier cycle and decoded with a one cycle box filter,
// which also produces the artifact colors of the 640 pixel modes.
void pc10iii_video_device::composite_row(u32 *pixel, unsigned width, unsigned ticks, bool color)
{
	// chroma square waves for RGB 0-7, eight samples per color carrier cycle
	static constexpr u8 chroma[8] = { 0x00, 0x0f, 0x78, 0x3c, 0xc3, 0x87, 0xf0, 0xff };
	static constexpr float level[4] = { 0.0f, 0.71f, 0.28f, 1.0f }; // chroma off/on, intensity off/on
	static constexpr float HUE = 112.5f * std::numbers::pi_v<float> / 180.0f;     // turns blue onto the U axis
	static constexpr float SATURATION = 0.8f;

	unsigned const samples = std::min<unsigned>(width * ticks * 2, m_signal.size() - 8);
	for (unsigned n = 0; n < samples; n++)
	{
		u8 const c = m_line[n / (ticks * 2)];
		m_signal[n + 4] = level[BIT(chroma[c & 7], 7 - (n & 7)) | (BIT(c, 3) << 1)];
	}
	std::fill_n(&m_signal[0], 4, 0.0f);
	std::fill_n(&m_signal[samples + 4], 4, 0.0f);

	float const cos_hue = cosf(HUE), sin_hue = sinf(HUE);
	for (unsigned x = 0; x < width; x++)
	{
		unsigned const center = x * ticks * 2 + ticks; // sample index of the pixel center
		float y = 0.0f, ci = 0.0f, cq = 0.0f;
		for (unsigned k = 0; k < 8; k++)
		{
			unsigned const n = center + k - 4;
			float const s = m_signal[n + 4];
			y += s;
			ci += s * m_carrier_cos[n & 7];
			cq += s * m_carrier_sin[n & 7];
		}
		y /= 8.0f;

		float r = y, g = y, b = y;
		if (color)
		{
			float const u = (ci * cos_hue - cq * sin_hue) * (SATURATION / 4.0f);
			float const v = (ci * sin_hue + cq * cos_hue) * (SATURATION / 4.0f);
			r = y + 1.140f * v;
			g = y - 0.395f * u - 0.581f * v;
			b = y + 2.032f * u;
		}
		auto const clamp = [] (float c) { return u8(std::clamp(c * 255.0f + 0.5f, 0.0f, 255.0f)); };
		*pixel++ = rgb_t(clamp(r), clamp(g), clamp(b));
	}
}

void pc10iii_video_device::mda_text_row(bitmap_rgb32 &bitmap, int y, u16 ma, u8 ra, u16 x_count, s8 cursor_x)
{
	// 80x25 characters in 9x14 cells, or 132 columns in 8 pixel wide cells
	bool const blink = m_mode & MMODE_BLINK;
	bool const alpha132 = m_ext & EXT_132;
	offs_t const font = (alpha132 && (m_crtc_r9 < 8)) ? 0x800 : 0x000;
	offs_t const mask = alpha132 ? 0x7fff : 0x0fff;
	u32 *pixel = &bitmap.pix(y);

	for (unsigned i = 0; i < x_count; i++)
	{
		offs_t const offset = ((ma + i) << 1) & mask;
		u8 const chr = m_vram[offset + 0];
		u8 const att = m_vram[offset + 1];

		bool duplicate = (chr & 0xe0) == 0xc0; // line drawing characters extend into the 9th column
		u8 data = m_chargen[m_charbank | m_charset | (BIT(chr, 7) << 12) | font | ((chr & 0x7f) << 4) | (ra & 0x0f)];

		unsigned fg, bg;
		switch (att)
		{
		case 0x00: case 0x08: case 0x80: case 0x88:
			fg = bg = 0; // no display
			break;
		case 0x70: case 0x78:
			fg = 0; bg = 2; // reverse
			break;
		case 0xf0: case 0xf8:
			fg = 0; bg = blink ? 2 : 3;
			break;
		default:
			fg = BIT(att, 3) ? 3 : 2; bg = 0;
			break;
		}

		if ((ra == 12) && ((att & 0x07) == 1))
		{
			// underline
			duplicate = true;
			data = 0xff;
		}

		if ((m_frame & 0x10) && blink && BIT(att, 7))
			data = 0;

		if ((i == cursor_x) && (m_frame & 0x08))
		{
			duplicate = true;
			data = 0xff;
		}

		for (unsigned bit = 0; bit < 8; bit++)
			*pixel++ = pen_color(PEN_MONO + (BIT(data, bit) ? fg : bg));
		if (!alpha132)
			*pixel++ = pen_color(PEN_MONO + ((duplicate && BIT(data, 7)) ? fg : bg));
	}
}

void pc10iii_video_device::hgc_gfx_row(bitmap_rgb32 &bitmap, int y, u16 ma, u8 ra, u16 x_count)
{
	// 720x348 pixels, 2 pages of 32 KiB, 4 interleaved banks
	offs_t const base = ((m_mode & MMODE_PG1) ? 0x8000 : 0x0000) | ((ra & 0x03) << 13);
	u32 *pixel = &bitmap.pix(y);

	for (unsigned i = 0; i < x_count; i++)
	{
		offs_t const offset = base | (((ma + i) << 1) & 0x1fff);
		u16 const data = (m_vram[offset] << 8) | m_vram[offset + 1];
		for (int bit = 15; bit >= 0; bit--)
			*pixel++ = pen_color(PEN_MONO + (BIT(data, bit) ? 2 : 0));
	}
}

void pc10iii_video_device::cga_text_row(u8 *pixel, u16 ma, u8 ra, u16 x_count, s8 cursor_x)
{
	// 40x25, 80x25 or 132x25 characters in 8x8 cells
	bool const blink = m_mode & CMODE_BLINK;

	for (unsigned i = 0; i < x_count; i++)
	{
		offs_t const offset = ((ma + i) << 1) & 0x3fff;
		u8 const chr = m_vram[offset + 0];
		u8 const att = m_vram[offset + 1];

		u8 data = m_chargen[m_charbank | m_charset | (BIT(chr, 7) << 12) | 0x800 | ((chr & 0x7f) << 4) | (ra & 0x07)];
		u8 const fg = att & 0x0f;
		u8 const bg = blink ? ((att >> 4) & 0x07) : (att >> 4);

		if (blink && BIT(att, 7) && (m_frame & 0x10))
			data = 0;

		if ((i == cursor_x) && (m_frame & 0x08))
			data = 0xff;

		for (unsigned bit = 0; bit < 8; bit++)
			*pixel++ = BIT(data, bit) ? fg : bg;
	}
}

void pc10iii_video_device::cga_gfx_row(u8 *pixel, u16 ma, u8 ra, u16 x_count)
{
	// two interleaved banks; the Plantronics modes add a second plane at +4000h
	std::array<u8, 4> const palette = gfx_palette();

	for (unsigned i = 0; i < x_count; i++)
	{
		offs_t const offset = (((ma + i) << 1) & 0x1fff) | ((ra & 0x01) << 13);
		offs_t const base0 = (m_plantronics & PLANT_SWAP) ? 0x4000 : 0x0000;
		u16 const plane0 = (m_vram[offset | base0] << 8) | m_vram[(offset | base0) + 1];
		u16 const plane1 = (m_vram[offset | (base0 ^ 0x4000)] << 8) | m_vram[(offset | (base0 ^ 0x4000)) + 1];

		if (m_mode & CMODE_640)
		{
			if (m_plantronics & PLANT_640X4)
			{
				// 640x200, 4 colors: one bit per plane
				for (int bit = 15; bit >= 0; bit--)
					*pixel++ = palette[(BIT(plane1, bit) << 1) | BIT(plane0, bit)];
			}
			else
			{
				// 640x200, 2 colors
				for (int bit = 15; bit >= 0; bit--)
					*pixel++ = BIT(plane0, bit) ? (m_color_select & 0x0f) : 0;
			}
		}
		else
		{
			for (int bit = 14; bit >= 0; bit -= 2)
			{
				if (m_plantronics & PLANT_320X16)
				{
					// 320x200, 16 colors: plane 0 holds c1/c0, plane 1 c3/c2; c2 = I, c1 = R, c0 = G, c3 = B
					u8 const c1 = BIT(plane0, bit + 1), c0 = BIT(plane0, bit);
					u8 const c3 = BIT(plane1, bit + 1), c2 = BIT(plane1, bit);
					*pixel++ = (c2 << 3) | (c1 << 2) | (c0 << 1) | c3;
				}
				else
				{
					// 320x200, 4 colors
					*pixel++ = palette[BIT(plane0, bit, 2)];
				}
			}
		}
	}
}

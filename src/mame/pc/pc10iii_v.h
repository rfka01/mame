// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    Commodore PC 10-III / PC 20-III on-board video (Paradise PVC4)

***************************************************************************/

#ifndef MAME_PC_PC10III_V_H
#define MAME_PC_PC10III_V_H

#pragma once

#include "video/mc6845.h"

#include "emupal.h"
#include "screen.h"


class pc10iii_video_device : public device_t, public device_palette_interface
{
public:
	pc10iii_video_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock = 0);

	template <typename T> void set_chargen(T &&tag) { m_chargen.set_tag(std::forward<T>(tag)); }

	// set up by the board: rear switch 2 (monochrome or color) and switch 1 (character set)
	void set_mono(bool mono);
	void set_charset_us(bool us) { m_charset = us ? 0x4000 : 0x0000; }
	void set_chargen_bank(offs_t base) { m_charbank = base; } // several character generators in one region
	void set_enable(bool enable) { m_enable = enable; }

	bool mono() const { return m_mono; }
	bool enabled() const { return m_enable; }

	// accesses decoded by the board, offsets relative to B0000h and 3B0h
	bool mem_decoded(offs_t offset) const;
	u8 mem_r(offs_t offset);
	void mem_w(offs_t offset, u8 data);
	bool io_decoded(offs_t offset) const;
	u8 io_r(offs_t offset);
	void io_w(offs_t offset, u8 data);

protected:
	// device_t implementation
	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD;
	virtual ioport_constructor device_input_ports() const override ATTR_COLD;
	virtual void device_start() override ATTR_COLD;
	virtual void device_reset() override ATTR_COLD;

	// device_palette_interface implementation
	virtual u32 palette_entries() const noexcept override { return 20; }

private:
	enum : u8
	{
		// MDA/Hercules mode register (3B8h)
		MMODE_HIRES = 0x01,
		MMODE_GFX   = 0x02,
		MMODE_VIDEO = 0x08,
		MMODE_BLINK = 0x20,
		MMODE_PG1   = 0x80,

		// Hercules register (3BFh)
		HCFG_GFXEN  = 0x01,
		HCFG_PG1EN  = 0x02,

		// CGA mode register (3D8h)
		CMODE_HIRES = 0x01,
		CMODE_GFX   = 0x02,
		CMODE_BW    = 0x04,
		CMODE_VIDEO = 0x08,
		CMODE_640   = 0x10,
		CMODE_BLINK = 0x20,

		// Plantronics ColorPlus register (3DDh)
		PLANT_SWAP   = 0x40, // CPU sees plane 1 at B8000h and plane 0 at BC000h
		PLANT_640X4  = 0x20,
		PLANT_320X16 = 0x10,

		// AT&T/M24 register (3DEh)
		ATT_400      = 0x01, // 640x400 graphics instead of double scanned lines
		ATT_FONT     = 0x04, // alternate character font (ROM plane 1, CA13)
		ATT_PAGE     = 0x08, // simulated 200 line mode shows the plane at BC000h
		ATT_UNDERLINE = 0x40,

		// Paradise register (3XBh, locked)
		PAR_80COL    = 0x01, // mode register bit 0 ignored, always 80 columns
		PAR_CRTCLOCK = 0x02, // CRTC registers R0-R12 write protected
		PAR_VIDEOEN  = 0x04, // 0 = flicker override, the video enable bit is forced on
		PAR_NOPLANT  = 0x08, // Plantronics and AT&T/M24 registers disabled
		PAR_CLOCK2   = 0x10, // 24 MHz high speed clock
		PAR_9DOT     = 0x20, // 9 dot alpha characters
		PAR_OLIMONO  = 0x40, // monochrome Olivetti monitor
		PAR_MONO     = 0x80, // monochrome I/O mapping at 3Bxh

		// configuration register (3XAh write, locked)
		CNF_BORDER   = 0x04, // border (overscan) area displayed
		CNF_CINTEN   = 0x08,
		CNF_CSYNC    = 0x10,
		CNF_200      = 0x40, // 1 = IBM CGA 200 lines, 0 = AT&T/M24 400 lines
		CNF_1BANK    = 0x80,

		// Commodore extended mode register (3BAh write in monochrome mode, 3DFh bits shifted left by one in color mode)
		EXT_132      = 0x08  // 132 columns, 24 MHz dot clock
	};

	enum : u8
	{
		MONITOR_RGBI = 0,
		MONITOR_COMPOSITE_COLOR,
		MONITOR_COMPOSITE_MONO
	};

	static constexpr unsigned PEN_MONO = 16; // black, dark, normal and bright monochrome

	required_device<screen_device> m_screen;
	required_device<mc6845_device> m_crtc;
	required_ioport m_monitor;
	required_ioport m_straps;
	required_region_ptr<u8> m_chargen;

	std::unique_ptr<u8[]> m_vram;
	bool m_mono;
	bool m_enable;
	offs_t m_charset;
	offs_t m_charbank;
	u8 m_mode;          // 3X8h
	u8 m_hgc_config;    // 3BFh
	u8 m_color_select;  // 3D9h
	u8 m_plantronics;   // 3DDh
	u8 m_att;           // 3DEh
	u8 m_paradise;      // 3XBh
	u8 m_config;        // 3XAh
	u8 m_ext;           // 3BAh / 3DFh
	u8 m_unlock;        // consecutive reads of 3X8h
	bool m_lpen;        // light pen latch
	u8 m_crtc_index;
	u8 m_crtc_reg[18];
	bool m_hsync;
	bool m_vsync;
	u8 m_video_toggle;
	u32 m_frame;

	// display geometry, recomputed when registers change
	unsigned m_hpixels;   // pixels per character clock
	unsigned m_dots;      // dot clock periods per character clock
	unsigned m_scan;      // displayed lines per CRTC line (2 in AT&T 400 line mode)
	u32 m_dotclock;

	std::vector<u8> m_line;       // RGBI color numbers of the current line
	std::vector<float> m_signal;  // composite signal of the current line
	float m_carrier_cos[8];
	float m_carrier_sin[8];

	void update_geometry();
	u32 select_clock() const;
	bool att_400() const { return !m_mono && !(m_config & CNF_200); }
	bool video_on() const;
	void reset_registers();
	void set_paradise(u8 data);
	void crtc_address_w(u8 data);
	void crtc_register_w(u8 data);
	void ext_w(u8 data);
	void hsync_w(int state);
	void vsync_w(int state);
	std::array<u8, 4> gfx_palette() const;
	int cursor_column(u16 ma, u8 ra) const;

	u32 screen_update(screen_device &screen, bitmap_rgb32 &bitmap, const rectangle &cliprect);
	void mda_text_line(u32 *pixel, u16 ma, u8 ra, unsigned columns, int cursor_x);
	void hgc_gfx_line(u32 *pixel, u16 ma, u8 ra, unsigned columns);
	void cga_text_line(u8 *pixel, u16 ma, u8 ra, u8 font_row, bool last_row, unsigned columns, int cursor_x);
	void cga_gfx_line(u8 *pixel, u16 ma, u8 ra, unsigned columns, unsigned sub);
	void color_output(u32 *pixel, unsigned width);
	void composite_line(u32 *pixel, unsigned width, unsigned ticks, bool color);
};

DECLARE_DEVICE_TYPE(PC10III_VIDEO, pc10iii_video_device)

#endif // MAME_PC_PC10III_V_H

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
		MMODE_GFX   = 0x02,
		MMODE_VIDEO = 0x08,
		MMODE_BLINK = 0x20,
		MMODE_PG1   = 0x80,

		// Hercules configuration register (3BFh)
		HCFG_GFXEN  = 0x01,
		HCFG_PG1EN  = 0x02,

		// CGA mode control register (3D8h)
		CMODE_HIRES = 0x01,
		CMODE_GFX   = 0x02,
		CMODE_BW    = 0x04,
		CMODE_VIDEO = 0x08,
		CMODE_640   = 0x10,
		CMODE_BLINK = 0x20,

		// Plantronics ColorPlus register (3DDh)
		PLANT_SWAP   = 0x40, // plane 0 at BC000h, plane 1 at B8000h
		PLANT_640X4  = 0x20,
		PLANT_320X16 = 0x10,

		// extended mode register (3BAh write in monochrome mode, 3DFh bits shifted left by one in color mode)
		EXT_132     = 0x08  // 132 columns, 24 MHz dot clock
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
	required_region_ptr<u8> m_chargen;

	std::unique_ptr<u8[]> m_vram;
	bool m_mono;
	bool m_enable;
	offs_t m_charset;
	offs_t m_charbank;
	u8 m_mode;          // 3B8h or 3D8h
	u8 m_hgc_config;    // 3BFh
	u8 m_color_select;  // 3D9h
	u8 m_plantronics;   // 3DDh
	u8 m_ext;           // 3BAh / 3DFh
	u8 m_crtc_index;
	u8 m_crtc_r9;       // maximum raster address, selects the font in 132 column mode
	bool m_hsync;
	bool m_vsync;
	u8 m_video_toggle;
	u32 m_frame;
	unsigned m_hpixels;  // pixels per character clock
	std::vector<u8> m_line;       // RGBI color numbers of the current row
	std::vector<float> m_signal;  // composite signal of the current row
	float m_carrier_cos[8];
	float m_carrier_sin[8];

	void update_clock();
	void crtc_address_w(u8 data);
	void crtc_register_w(u8 data);
	void ext_w(u8 data);
	void hsync_w(int state);
	void vsync_w(int state);
	std::array<u8, 4> gfx_palette() const;

	MC6845_UPDATE_ROW(update_row);
	void mda_text_row(bitmap_rgb32 &bitmap, int y, u16 ma, u8 ra, u16 x_count, s8 cursor_x);
	void hgc_gfx_row(bitmap_rgb32 &bitmap, int y, u16 ma, u8 ra, u16 x_count);
	void cga_text_row(u8 *pixel, u16 ma, u8 ra, u16 x_count, s8 cursor_x);
	void cga_gfx_row(u8 *pixel, u16 ma, u8 ra, u16 x_count);
	void composite_row(u32 *pixel, unsigned width, unsigned ticks, bool color);
};

DECLARE_DEVICE_TYPE(PC10III_VIDEO, pc10iii_video_device)

#endif // MAME_PC_PC10III_V_H

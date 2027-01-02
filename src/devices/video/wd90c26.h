// license:BSD-3-Clause
// copyright-holders:Angelo Salese

#ifndef MAME_VIDEO_WD90C26_H
#define MAME_VIDEO_WD90C26_H

#pragma once

#include "video/pc_vga_paradise.h"

class wd90c26_vga_device : public wd90c11a_vga_device
{
public:
	wd90c26_vga_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock = 0);

protected:
	wd90c26_vga_device(const machine_config &mconfig, device_type type, const char *tag, device_t *owner, uint32_t clock);

	virtual void crtc_map(address_map &map) override ATTR_COLD;
	virtual void gc_map(address_map &map) override ATTR_COLD;
	virtual void sequencer_map(address_map &map) override ATTR_COLD;

	u8 m_pr18_fp_status = 0;
	u8 m_fp_control[2]{};
	u8 m_pr1b_fp_unlock = 0;
	u8 m_pr35_powerdown = 0;
	u8 m_pr36_lcd_height = 0;
};

// WD90C24A/A2, driving a 640x480 flat panel
class wd90c24a_vga_device : public wd90c26_vga_device
{
public:
	wd90c24a_vga_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock = 0);

	// a monochrome panel shows the intensity of the colour data
	void set_mono_panel(bool mono) { m_mono_panel = mono; }
	// a monitor at the CRT outputs (seen by the monitor detection)
	void set_crt_connected(bool connected) { m_crt_connected = connected; }

	// the main screen is the CRT with the CRTC timings, the panel has its own screen
	virtual uint32_t screen_update(screen_device &screen, bitmap_rgb32 &bitmap, const rectangle &cliprect) override;
	uint32_t lcd_update(screen_device &screen, bitmap_rgb32 &bitmap, const rectangle &cliprect);

protected:
	virtual void device_start() override ATTR_COLD;
	virtual void device_reset() override ATTR_COLD;

	virtual void crtc_map(address_map &map) override ATTR_COLD;
	virtual void sequencer_map(address_map &map) override ATTR_COLD;
	virtual void io_3cx_map(address_map &map) override ATTR_COLD;

private:
	static constexpr int PANEL_WIDTH = 640;
	static constexpr int PANEL_HEIGHT = 480;

	bitmap_rgb32 m_fp_bitmap;
	bool m_mono_panel = false;
	bool m_crt_connected = false;
	u8 m_pr37_blink = 0;
	u8 m_pr39_color_lcd = 0;
	u8 m_pr41_vexp = 0;
	u8 m_pr44_refresh = 0;
	u8 m_pr22_23_scratch[2]{};
	u8 m_seq2x[16]{};

	void update_high_color();
	u8 monitor_status_r(offs_t offset);
};

DECLARE_DEVICE_TYPE(WD90C26, wd90c26_vga_device)
DECLARE_DEVICE_TYPE(WD90C24A, wd90c24a_vga_device)

#endif // MAME_VIDEO_WD90C26_H

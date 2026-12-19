// license:BSD-3-Clause
// copyright-holders:Angelo Salese

#ifndef MAME_VIDEO_PC_VGA_MATROX_H
#define MAME_VIDEO_PC_VGA_MATROX_H

#pragma once

#include "video/pc_vga.h"

#include "screen.h"

class matrox_vga_device :  public svga_device
{
public:
	// TODO: overlay, interlace
	static constexpr feature_type imperfect_features() { return feature::GRAPHICS; }

	matrox_vga_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock = 0);

	void ramdac_ext_map(address_map &map) ATTR_COLD;

	virtual uint8_t mem_r(offs_t offset) override;
	virtual void mem_w(offs_t offset, uint8_t data) override;
	virtual uint8_t mem_linear_r(offs_t offset) override;
	virtual void mem_linear_w(offs_t offset, uint8_t data) override;

	// memory fitted on the board (2, 4 or 8 MiB); the buffer is always vram_size
	void set_installed_vram(u32 size) { m_installed_vram = size; }
	u32 installed_vram() const { return m_installed_vram; }

	// TODO: polarity select
	bool vsync_status() { return vga_vsync(); }
	u32 vcount_r() { return screen().vpos() & 0xfff; }

	// OPTION interleave: memory 64 bits wide, CRTC offset and start address in larger units
	void set_option_interleave(u8 state) { m_interleave_memory = state; }

	// drawing engine side, same window as the host sees
	u8 read_memory(u32 address)
	{
		address %= vga.svga_intf.vram_size;
		return (address < m_installed_vram) ? vga.memory[address] : 0xff;
	}

	void write_memory(u32 address, u8 data)
	{
		address %= vga.svga_intf.vram_size;
		if (address < m_installed_vram)
			vga.memory[address] = data;
	}

	virtual uint32_t screen_update(screen_device &screen, bitmap_rgb32 &bitmap, const rectangle &cliprect) override;

protected:
	virtual void io_3bx_3dx_map(address_map &map) override ATTR_COLD;

	virtual void device_start() override ATTR_COLD;
	virtual void device_reset() override ATTR_COLD;

	virtual uint16_t offset() override;
	virtual uint32_t latch_start_addr() override;
	virtual void recompute_params() override;
	virtual void palette_update() override;

	void crtcext_map(address_map &map) ATTR_COLD;
	void ramdac_indexed_map(address_map &map) ATTR_COLD;
	void flush_true_color_mode();
private:
	virtual space_config_vector memory_space_config() const override;
	virtual u16 line_compare_mask() override;

	address_space_config m_crtcext_space_config;
	address_space_config m_ramdac_indexed_space_config;

	// CRTC
	u8 crtcext0_address_gen_r();
	void crtcext0_address_gen_w(offs_t offset, u8 data);
	u8 crtcext1_horizontal_counter_r();
	void crtcext1_horizontal_counter_w(offs_t offset, u8 data);
	u8 crtcext2_vertical_counter_r();
	void crtcext2_vertical_counter_w(offs_t offset, u8 data);
	u8 crtcext3_misc_r();
	void crtcext3_misc_w(offs_t offset, u8 data);
	u8 m_crtcext_index = 0;

	u8 m_crtcext_misc = 0;
	u8 m_crtcext_horz_counter = 0;
	u8 m_crtcext_vert_counter = 0;
	u8 m_crtcext_horz_half_count = 0;
	bool m_mgamode = false;
	bool m_interlace_mode = false;
	u8 m_interleave_memory = 0;
	u32 m_installed_vram = 8 * 1024 * 1024;
	u64 m_geometry_logged = 0;

	// RAMDAC
	u8 ramdac_ext_indexed_r();
	void ramdac_ext_indexed_w(offs_t offset, u8 data);

	u8 cursor_write_index_r();
	void cursor_write_index_w(offs_t offset, u8 data);
	u8 cursor_data_r();
	void cursor_data_w(offs_t offset, u8 data);
	u8 cursor_read_index_r();
	void cursor_read_index_w(offs_t offset, u8 data);

	u8 m_cursor_write_index = 0;
	u8 m_cursor_read_index = 0;
	u8 m_cursor_index_state = 0;
	u8 m_cursor_color[12]{};
	u8 m_cursor_ram[0x400]{};
	u8 m_cursor_ccr = 0, m_cursor_dcc = 0;
	u16 m_cursor_x = 0, m_cursor_y = 0;

	u8 truecolor_ctrl_r();
	void truecolor_ctrl_w(offs_t offset, u8 data);
	u8 multiplex_ctrl_r();
	void multiplex_ctrl_w(offs_t offset, u8 data);

	u8 m_multiplex_ctrl = 0;
	u8 m_truecolor_ctrl = 0;

	u8 m_msc = 0;

	// PLL
	u8 pll_data_r(offs_t offset);
	u32 pixel_pll_clock() const;
	void pll_data_w(offs_t offset, u8 data);

	u8 m_pll_par = 0;
	u8 m_tvp_reg[0x40]{};
	u8 m_pll_data[12]{};
};

DECLARE_DEVICE_TYPE(MATROX_VGA, matrox_vga_device)

#endif // MAME_VIDEO_PC_VGA_MATROX_H

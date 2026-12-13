// license:BSD-3-Clause
// copyright-holders:Wilbert Pol
#ifndef MAME_BUS_ISA_CGA_H
#define MAME_BUS_ISA_CGA_H

#pragma once

#include "isa.h"
#include "cga_comp.h"
#include "video/mc6845.h"
#include "emupal.h"
#include "screen.h"


//**************************************************************************
//  TYPE DEFINITIONS
//**************************************************************************

// ======================> isa8_cga_device

class isa8_cga_device :
		public device_t,
		public device_isa8_card_interface
{
	friend class isa8_cga_superimpose_device;
//  friend class isa8_ec1841_0002_device;
	friend class isa8_cga_poisk2_device;
	friend class isa8_cga_pc1512_device;

public:
	static constexpr feature_type imperfect_features() { return feature::GRAPHICS; }
	// construction/destruction
	isa8_cga_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock);

	virtual MC6845_UPDATE_ROW( crtc_update_row );
	template<bool blink, bool si, bool comp, bool alt, int width> MC6845_UPDATE_ROW( cga_text );
	MC6845_UPDATE_ROW( cga_gfx_4bppl_update_row );
	MC6845_UPDATE_ROW( cga_gfx_4bpph_update_row );
	MC6845_UPDATE_ROW( cga_gfx_2bpp_update_row );
	MC6845_UPDATE_ROW( cga_gfx_1bpp_update_row );

protected:
	isa8_cga_device(const machine_config &mconfig, device_type type, const char *tag, device_t *owner, uint32_t clock);

	required_device<mc6845_device> m_crtc;
	required_ioport m_cga_config;

	// device-level overrides
	virtual void device_start() override ATTR_COLD;
	virtual void device_reset() override ATTR_COLD;

	// optional information overrides
	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD;
	virtual ioport_constructor device_input_ports() const override ATTR_COLD;
	virtual const tiny_rom_entry *device_rom_region() const override ATTR_COLD;

	virtual uint32_t screen_update(screen_device &screen, bitmap_rgb32 &bitmap, const rectangle &cliprect);

	void hsync_changed(int state);
	void vsync_changed(int state);

public:
	void mode_control_w(uint8_t data);
	virtual void set_palette_luts();
	void plantronics_w(uint8_t data);
	virtual uint8_t io_read(offs_t offset);
	virtual void io_write(offs_t offset, uint8_t data);

public:
	int     m_framecnt;

	uint8_t   m_mode_control;  /* wo 0x3d8 */
	uint8_t   m_color_select;  /* wo 0x3d9 */
	//uint8_t   m_status;   //unused?     /* ro 0x3da */

	int     m_update_row_type, m_y;
	uint8_t   m_palette_lut_2bpp[4];
	offs_t  m_chr_gen_offset[4];
	uint8_t   m_font_selection_mask;
	uint8_t   *m_chr_gen_base;
	uint8_t   *m_chr_gen;
	uint8_t   m_vsync;
	uint8_t   m_hsync;
	int     m_de = 0;
	static constexpr int VSYNC_TO_DISPLAY = 22;

	// Raster beam renderer, used for the IBM CGA: the picture is built from
	// the CRTC's display enable periods as they happen, at the 14.318 MHz dot
	// clock, so changes of the CRTC, mode and colour registers in the middle of
	// a scanline (8088 MPH, Area 5150) show where they would on a monitor.
	// The composite output is decoded from the CGA's chroma and intensity
	// signals like an NTSC monitor would.
	static constexpr int LINE_HDOTS = 1024;      // dot clocks kept per scanline (912 in the BIOS modes)
	static constexpr int HSYNC_TO_DISPLAY = 192; // dot clocks from HSYNC to the first displayed character in the BIOS modes
	static constexpr int BORDER_W = 40;          // overscan shown left and right of the BIOS picture, in dot clocks
	static constexpr int BORDER_H = 20;          // and above and below it, in lines
	static constexpr int VISIBLE_W = 640 + 2 * BORDER_W;
	static constexpr int VISIBLE_H = 200 + 2 * BORDER_H;
	bool    m_beam = false;
	bool    m_dot_clock = false;
	attotime m_line_start;
	int     m_h_done = 0;
	int     m_line_phase = 0;
	int     m_hsync_width = 160;   // dot clocks of the last HSYNC pulse  // carrier phase (dot clocks modulo 4) at the start of the line
	int     m_seg_h0 = 0;
	uint16_t m_seg_ma = 0;
	uint8_t m_seg_ra = 0;
	int     m_seg_cursor = -1;
	int     m_char_index = -1;
	uint8_t m_char_pixels[16];
	std::vector<uint8_t> m_linebuf;
	std::vector<uint32_t> m_composite_line;
	cga_composite_filter m_composite;
	bitmap_rgb32 m_bitmap;
	bool beam_mode() const;
	int beam_position() const;
	int beam_position_at(const attotime &t) const;
	void beam_catch_up();
	void beam_catch_up_to(int h);
	void beam_scanline();
	uint8_t beam_border() const;
	device_execute_interface *m_cpu = nullptr;
	int vram_wait();
	void vram_flush();
	// a CPU write the CGA carries out in its access slot, after the wait states
	bool     m_vram_pending = false;
	uint16_t m_vram_pending_addr = 0;
	uint8_t  m_vram_pending_data = 0;
	attotime m_vram_pending_time;
	uint8_t vram_r(offs_t offset);
	void vram_w(offs_t offset, uint8_t data);
	void beam_char(int index, int char_hdots);
	void beam_line_out(int y);
	void de_changed(int state);
	size_t  m_vram_size;
	std::vector<uint8_t> m_vram;
	bool    m_superimpose;
	uint8_t   m_plantronics; /* This should be moved into the appropriate subclass */
	offs_t  m_start_offset;
	required_device<palette_device> m_palette;
	required_device<screen_device> m_screen;

private:
	MC6845_RECONFIGURE(reconfigure);
};

// device type definition
DECLARE_DEVICE_TYPE(ISA8_CGA, isa8_cga_device)


// ======================> isa8_cga_superimpose_device

class isa8_cga_superimpose_device :
		public isa8_cga_device
{
public:
	// construction/destruction
	isa8_cga_superimpose_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock);
protected:
	isa8_cga_superimpose_device(const machine_config &mconfig, device_type type, const char *tag, device_t *owner, uint32_t clock);
};

// device type definition
DECLARE_DEVICE_TYPE(ISA8_CGA_SUPERIMPOSE, isa8_cga_superimpose_device)


// ======================> isa8_poisk2_device

class isa8_cga_poisk2_device :
		public isa8_cga_device
{
public:
	// construction/destruction
	isa8_cga_poisk2_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock);
	// optional information overrides
	virtual const tiny_rom_entry *device_rom_region() const override ATTR_COLD;
};

// device type definition
DECLARE_DEVICE_TYPE(ISA8_CGA_POISK2, isa8_cga_poisk2_device)


// ======================> isa8_pc1512_device

class isa8_cga_pc1512_device :
		public isa8_cga_device
{
public:
	// construction/destruction
	isa8_cga_pc1512_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock);
	// optional information overrides
	virtual ioport_constructor device_input_ports() const override ATTR_COLD;
	virtual const tiny_rom_entry *device_rom_region() const override ATTR_COLD;

	virtual MC6845_UPDATE_ROW( crtc_update_row ) override;
	MC6845_UPDATE_ROW( pc1512_gfx_4bpp_update_row );

protected:
	// device-level overrides
	virtual void device_start() override ATTR_COLD;
	virtual void device_reset() override ATTR_COLD;

public:
	uint8_t   m_write;
	uint8_t   m_read;
	uint8_t   m_mc6845_address;
	uint8_t   m_mc6845_locked_register[31];

public:
	// Static information
	// mapping of the 4 planes into videoram
	// (text data should be readable at videoram+0)
	static const offs_t vram_offset[4];
	static const uint8_t mc6845_writeonce_register[31];

	virtual uint8_t io_read(offs_t offset) override;
	virtual void io_write(offs_t offset, uint8_t data) override;

	void vram_w(offs_t offset, uint8_t data);
};

// device type definition
DECLARE_DEVICE_TYPE(ISA8_CGA_PC1512, isa8_cga_pc1512_device)

// ======================> isa8_wyse700_device

class isa8_wyse700_device :
		public isa8_cga_device
{
public:
	// construction/destruction
	isa8_wyse700_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock);
	// optional information overrides
	virtual const tiny_rom_entry *device_rom_region() const override ATTR_COLD;

protected:
	// device-level overrides
	virtual void device_start() override ATTR_COLD;
	virtual void device_reset() override ATTR_COLD;

public:
	virtual uint8_t io_read(offs_t offset) override;
	virtual void io_write(offs_t offset, uint8_t data) override;
	virtual uint32_t screen_update(screen_device &screen, bitmap_rgb32 &bitmap, const rectangle &cliprect) override;
	void change_resolution(uint8_t mode);

	memory_bank_creator m_vrambank;
	uint8_t m_bank_offset;
	uint8_t m_bank_base;
	uint8_t m_control;
};

// device type definition
DECLARE_DEVICE_TYPE(ISA8_WYSE700, isa8_wyse700_device)

// ======================> isa8_ec1841_0002_device

class isa8_ec1841_0002_device :
		public isa8_cga_device
{
public:
	// construction/destruction
	isa8_ec1841_0002_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock);

protected:
	// device-level overrides
	virtual void device_start() override ATTR_COLD;
	virtual void device_reset() override ATTR_COLD;

public:
	virtual uint8_t io_read(offs_t offset) override;
	virtual void io_write(offs_t offset, uint8_t data) override;

	uint8_t   m_p3df;
	uint8_t char_ram_read(offs_t offset);
	void char_ram_write(offs_t offset, uint8_t data);
};

// device type definition
DECLARE_DEVICE_TYPE(ISA8_EC1841_0002, isa8_ec1841_0002_device)

// ======================> isa8_cga_iskr1031_device

class isa8_cga_iskr1030m_device :
		public isa8_cga_device
{
public:
	// construction/destruction
	isa8_cga_iskr1030m_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock);
	virtual const tiny_rom_entry *device_rom_region() const override ATTR_COLD;
};

// device type definition
DECLARE_DEVICE_TYPE(ISA8_CGA_ISKR1030M, isa8_cga_iskr1030m_device)

// ======================> isa8_cga_iskr1031_device

class isa8_cga_iskr1031_device :
		public isa8_cga_device
{
public:
	// construction/destruction
	isa8_cga_iskr1031_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock);
	virtual const tiny_rom_entry *device_rom_region() const override ATTR_COLD;
};

// device type definition
DECLARE_DEVICE_TYPE(ISA8_CGA_ISKR1031, isa8_cga_iskr1031_device)

// ======================> isa8_cga_mc1502_device

class isa8_cga_mc1502_device :
		public isa8_cga_device
{
public:
	// construction/destruction
	isa8_cga_mc1502_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock);
	// optional information overrides
	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD;
	virtual const tiny_rom_entry *device_rom_region() const override ATTR_COLD;
private:
	MC6845_RECONFIGURE(reconfigure);
};

// device type definition
DECLARE_DEVICE_TYPE(ISA8_CGA_MC1502, isa8_cga_mc1502_device)


class isa8_cga_m24_device :
		public isa8_cga_device
{
public:
	// construction/destruction
	isa8_cga_m24_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock);
	virtual uint8_t io_read(offs_t offset) override;
	virtual void io_write(offs_t offset, uint8_t data) override;
	virtual MC6845_UPDATE_ROW( crtc_update_row ) override;
	MC6845_UPDATE_ROW( m24_gfx_1bpp_m24_update_row );
	MC6845_RECONFIGURE(reconfigure);

protected:
	isa8_cga_m24_device(const machine_config &mconfig, device_type type, const char *tag, device_t *owner, uint32_t clock);
	virtual void device_reset() override ATTR_COLD;
	// optional information overrides
	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD;
	virtual const tiny_rom_entry *device_rom_region() const override ATTR_COLD;
	uint8_t m_mode2, m_index;
};

// device type definition
DECLARE_DEVICE_TYPE(ISA8_CGA_M24, isa8_cga_m24_device)

class isa8_cga_cportiii_device :
		public isa8_cga_m24_device
{
public:
	isa8_cga_cportiii_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock);
	uint8_t port_13c6_r();
	void port_13c6_w(uint8_t data);
	uint8_t port_23c6_r();
	void port_23c6_w(uint8_t data);
	uint8_t char_ram_read(offs_t offset);
	void char_ram_write(offs_t offset, uint8_t data);
protected:
	virtual void device_reset() override ATTR_COLD;
	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD;
	virtual const tiny_rom_entry *device_rom_region() const override ATTR_COLD;
};

DECLARE_DEVICE_TYPE(ISA8_CGA_CPORTIII, isa8_cga_cportiii_device)


class isa8_cga_chameleon_device : public isa8_cga_device
{
public:
	// construction/destruction
	isa8_cga_chameleon_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock);
	virtual const tiny_rom_entry *device_rom_region() const override ATTR_COLD;
	virtual MC6845_UPDATE_ROW( crtc_update_row ) override;
protected:
	virtual void device_start() override ATTR_COLD;
private:
	std::vector<uint8_t> m_charram;
	uint8_t chr_read(offs_t offset);
	void chr_write(offs_t offset, uint8_t data);
	virtual void set_palette_luts() override;
	uint8_t m_color_lut[2][4];
};

DECLARE_DEVICE_TYPE(ISA8_CGA_CHAMELEON, isa8_cga_chameleon_device)


// ======================> isa8_cga_pcxport_device

// The PC Transporter's CGA needs to share the system with another screen, which stock CGA struggles with,
// and it also programs non-standard CRTC setups that stock CGA doesn't handle properly (but probably should).
// In the interests of containing the blast radius, we're splitting out this subclass.

class isa8_cga_pcxport_device : public isa8_cga_device
{
public:
	// construction/destruction
	isa8_cga_pcxport_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock);

	// the character generator is stock CGA's, so look for it under that device's name
	static auto parent_rom_device_type() { return &ISA8_CGA; }

	virtual MC6845_UPDATE_ROW( crtc_update_row ) override;

protected:
	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD;

private:
	MC6845_RECONFIGURE(reconfigure);
};

DECLARE_DEVICE_TYPE(ISA8_CGA_PCXPORT, isa8_cga_pcxport_device)

#endif  // MAME_BUS_ISA_CGA_H

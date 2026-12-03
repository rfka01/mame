// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    HP LaserJet 4 and LaserJet 4 Plus laser printers

    The printers with their Centronics parallel interface; see
    bus/centronics/hp_lj4.h for the devices that plug into a computer's
    port, and hp/laserjet4p.cpp for the printers on their own.

***************************************************************************/

#ifndef MAME_MACHINE_HP_LJ4_H
#define MAME_MACHINE_HP_LJ4_H

#pragma once

#include "cpu/i960/i960.h"
#include "imagedev/pdfprinter.h"
#include "machine/eepromser.h"

#include "screen.h"

#include <map>
#include <memory>
#include <vector>


class hp_lj4_device : public device_t
{
public:
	// the engine timing and the system tick are derived from the firmware,
	// not measured
	static constexpr feature_type imperfect_features() { return feature::TIMING; }

	hp_lj4_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock = 0);

	DECLARE_INPUT_CHANGED_MEMBER(key_changed);

	// parallel interface: data, /STROBE and /INIT from the computer, the
	// status lines to it
	void data_w(u8 data) { m_pdata = data; }
	void strobe_w(int state);
	void init_w(int state);
	auto busy_cb() { return m_busy_cb.bind(); }
	auto ack_cb() { return m_ack_cb.bind(); }
	auto perror_cb() { return m_perror_cb.bind(); }
	auto fault_cb() { return m_fault_cb.bind(); }
	auto select_cb() { return m_select_cb.bind(); }

protected:
	hp_lj4_device(const machine_config &mconfig, device_type type, const char *tag, device_t *owner, u32 clock, bool lj4);

	// device_t implementation
	virtual void device_start() override ATTR_COLD;
	virtual void device_reset() override ATTR_COLD;
	virtual void device_post_load() override ATTR_COLD;
	virtual const tiny_rom_entry *device_rom_region() const override ATTR_COLD;
	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD;
	virtual ioport_constructor device_input_ports() const override ATTR_COLD;

	void common_config(machine_config &config) ATTR_COLD;
	void mem_map(address_map &map) ATTR_COLD;

	required_device<i960_cpu_device> m_maincpu;

private:
	// the page: A4 at 600 dpi (placeholder: should follow the paper)
	static constexpr int PAGE_W = 4960;
	static constexpr int PAGE_H = 7016;
	static constexpr int PAGE_STRIDE = PAGE_W / 8;
	// where the video lines land on the sheet: measured on the 4M Plus by printing PostScript
	// pages and comparing them with Ghostscript (the 4 Plus firmware sends 230 lines before the
	// sheet's top edge); the LaserJet 4 sends 116, its PCL pages then land where those of
	// the 4 Plus do
	static constexpr int PAGE_X0 = 112;
	static constexpr int PAGE_Y0_LJ4P = -230;
	static constexpr int PAGE_Y0_LJ4 = -116;
	int page_y0() const { return m_lj4 ? PAGE_Y0_LJ4 : PAGE_Y0_LJ4P; }
	static constexpr int VIEW_W = PAGE_W / 8;                 // paper view, 1/8 scale
	static constexpr int VIEW_H = PAGE_H / 8;

	struct band { u32 lines, words, src; bool blank; };

	static constexpr u32 SIMM_RAM_MAX = 0x800000;
	static constexpr unsigned SIMM_PD_SHIFT[8] = { 12, 12, 8, 8, 28, 28, 24, 24 };

	required_device<eeprom_serial_93cxx_device> m_eeprom;
	required_ioport m_keys;
	output_finder<16> m_vfd;
	output_finder<3> m_leds;   // 0 Form Feed, 1 On Line, 2 Ready
	required_device<pdf_printer_device> m_printout;

	devcb_write_line m_busy_cb;
	devcb_write_line m_ack_cb;
	devcb_write_line m_perror_cb;
	devcb_write_line m_fault_cb;
	devcb_write_line m_select_cb;

	optional_ioport m_simm;
	optional_memory_region m_ps;

	bool const m_lj4;   // LaserJet 4: 1TX6 custom chip, some bits elsewhere

	// front panel display: VFD controller with a write address and user defined characters
	u8 m_vfd_addr;
	u8 m_vfd_skip;

	std::map<offs_t, u32> m_regs;

	// interrupt controller of the custom chip: 16 sources, each with its own i960 vector
	u16 m_irq_pending;      // 34000240
	u16 m_irq_enable;       // 34000200
	u16 m_irq_posted;       // sources already passed to the CPU
	u8 m_irq_vector[16];    // 34000300-3400033c
	u32 m_timer_ctrl;       // 34000080

	emu_timer *m_panel_timer;
	emu_timer *m_tick_timer;
	emu_timer *m_eng_timer;
	emu_timer *m_ready_timer;
	emu_timer *m_band_timer;
	emu_timer *m_ack_timer;
	emu_timer *m_dma_timer;

	// engine
	u8 m_eng_cmd;
	u8 m_eng_sts;
	bool m_eng_ext;     // previous command was the f1 prefix
	bool m_eng_ready;   // input 4 (34000100 bit 20)
	bool m_eng_busy;    // a page is being printed

	// video output
	std::vector<band> m_bands;      // running band first, then the queued one
	std::unique_ptr<u8 []> m_page;  // one bit per dot
	std::unique_ptr<u8 []> m_view;  // grey level per view pixel
	int m_page_y;
	bool m_page_dirty;

	// parallel port
	u8 m_pdata;         // data lines from the computer
	u8 m_platch;        // byte latched at the strobe
	u16 m_plines;       // 33000008 bits 8-14 as written
	bool m_pstrobe;
	bool m_pavail;      // a byte waits (33000008 bit 15)
	bool m_pbusy;       // busy since the strobe, until the byte is read
	bool m_pack;        // /ACK pulse running
	int m_out_busy, m_out_ack, m_out_perror, m_out_fault, m_out_select;

	// SIMM slots 4-11 (index 0-7)
	u32 m_simm_bank[8];         // bank registers 30400000-30b00000
	offs_t m_simm_mapped[8];    // where a bank is mapped, 0 if not
	u32 m_simm_mapsize[8];
	u32 m_simm_ram_size;        // RAM SIMM in slots 4/5
	std::unique_ptr<u32 []> m_simm_ram;
	std::unique_ptr<u32 []> m_ps_rom;   // PostScript SIMM in slot 6

	TIMER_CALLBACK_MEMBER(panel_done);
	TIMER_CALLBACK_MEMBER(tick);
	TIMER_CALLBACK_MEMBER(eng_reply);
	TIMER_CALLBACK_MEMBER(eng_ready);
	TIMER_CALLBACK_MEMBER(band_done);
	TIMER_CALLBACK_MEMBER(ack_done);
	TIMER_CALLBACK_MEMBER(dma_timeout);

	void set_irq(int source);
	void update_irq();
	void vfd_w(u8 data);
	u8 eng_status(u8 cmd);
	void eng_outputs(u32 old, u32 data);
	void page_end();
	void band_queue();
	void band_start();
	void eject_page();
	void par_update();
	u8 simm_pd(int slot, int n) const;
	void simm_map(int slot);
	u32 paper_update(screen_device &screen, bitmap_rgb32 &bitmap, const rectangle &cliprect);

	u32 regs_r(offs_t offset, u32 mem_mask);
	void regs_w(offs_t offset, u32 data, u32 mem_mask);
};


class hp_lj4p_device : public hp_lj4_device
{
public:
	hp_lj4p_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock = 0);

protected:
	hp_lj4p_device(const machine_config &mconfig, device_type type, const char *tag, device_t *owner, u32 clock);

	virtual const tiny_rom_entry *device_rom_region() const override ATTR_COLD;
	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD;
	virtual ioport_constructor device_input_ports() const override ATTR_COLD;
};


// the 4 Plus with the PostScript SIMM (and 6 MB)
class hp_lj4mp_device : public hp_lj4p_device
{
public:
	hp_lj4mp_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock = 0);

protected:
	virtual const tiny_rom_entry *device_rom_region() const override ATTR_COLD;
	virtual ioport_constructor device_input_ports() const override ATTR_COLD;
};


DECLARE_DEVICE_TYPE(HP_LJ4, hp_lj4_device)
DECLARE_DEVICE_TYPE(HP_LJ4P, hp_lj4p_device)
DECLARE_DEVICE_TYPE(HP_LJ4MP, hp_lj4mp_device)

#endif // MAME_MACHINE_HP_LJ4_H

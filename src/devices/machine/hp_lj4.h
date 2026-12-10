// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    HP LaserJet 4 and LaserJet 4 Plus laser printers

    The printers with their Centronics parallel interface; see
    bus/centronics/hp_lj4.h for the devices that plug into a computer's
    port, and hp/laserjet4.cpp for the printers on their own.

***************************************************************************/

#ifndef MAME_MACHINE_HP_LJ4_H
#define MAME_MACHINE_HP_LJ4_H

#pragma once

#include "bus/hp_simm/simm.h"
#include "cpu/i960/i960.h"
#include "imagedev/pdfprinter.h"
#include "machine/eepromser.h"
#include "machine/printer_host_layout.h"

#include "diserial.h"
#include "screen.h"

#include <map>
#include <memory>
#include <vector>


class hp_lj4_device : public device_t, public device_serial_interface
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

	// serial interface (RS-232C): data from the computer on RxD, the printer's TxD and DTR
	void rxd_w(int state) { rx_w(state); }
	auto txd_cb() { return m_txd_cb.bind(); }
	auto dtr_cb() { return m_dtr_cb.bind(); }

	// 4ML LocalTalk line (the transceiver's data, see the LocalTalk notes in the source)
	void lt_rxd_w(int state);
	auto lt_txd_cb() { return m_lt_txd_cb.bind(); }

protected:
	printer_host_layout m_layout;   // the layout with the computer's screen filled in

	hp_lj4_device(const machine_config &mconfig, device_type type, const char *tag, device_t *owner, u32 clock, bool lj4);

	// device_t implementation
	virtual void device_config_complete() override ATTR_COLD;
	virtual void device_start() override ATTR_COLD;
	virtual void device_reset() override ATTR_COLD;
	virtual void device_post_load() override ATTR_COLD;
	virtual const tiny_rom_entry *device_rom_region() const override ATTR_COLD;
	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD;
	virtual ioport_constructor device_input_ports() const override ATTR_COLD;

	// device_serial_interface implementation
	virtual void tra_callback() override;
	virtual void tra_complete() override;
	virtual void rcv_complete() override;

	void common_config(machine_config &config) ATTR_COLD;
	void mem_map(address_map &map) ATTR_COLD;

	required_device<i960_cpu_device> m_maincpu;
	optional_device_array<hp_simm_slot_device, 4> m_sockets;

private:
	// the page buffer at 600 dpi, large enough for Legal (8.5 by 14 inch)
	static constexpr int PAGE_W = 5100;
	static constexpr int PAGE_H = 8400;
	static constexpr int PAGE_STRIDE = (PAGE_W + 7) / 8;
	// where the video lines land on the sheet: measured on the 4M Plus by printing PostScript
	// pages and comparing them with Ghostscript (the 4 Plus firmware sends 230 lines before the
	// sheet's top edge); the LaserJet 4 sends 116, its PCL pages then land where those of
	// the 4 Plus do
	static constexpr int PAGE_X0 = 112;
	static constexpr int PAGE_Y0_LJ4PLUS = -230;
	static constexpr int PAGE_Y0_LJ4 = -116;
	// 4ML (300 dpi): the line count starts at 0 at the first band; the paper's top edge is
	// line 57 and 35000000 is the left margin in 1/600 inch (x = 2 * dot + margin - 212 in
	// 600 dpi dots), both from PostScript test pages (absolute positions on the paper) and
	// consistent with PCL (PCL's Y origin is the top margin, 1/2 inch); not compared with a
	// real printer
	static constexpr int PAGE_Y0_LJ4ML = -2 * 57;
	static constexpr int PAGE_X0_LJ4ML = -212;
	int page_y0() const { return m_dpi300 ? 0 : m_lj4 ? PAGE_Y0_LJ4 : PAGE_Y0_LJ4PLUS; }
	static constexpr int VIEW_W = (PAGE_W + 7) / 8;           // paper view, 1/8 scale
	static constexpr int VIEW_H = PAGE_H / 8;

	// paper in the upper cassette: engine code (status 0d), size in dots
	struct paper { u8 code; int w, h; };
	static const paper PAPERS[4];

	struct band { u32 lines, words, src; bool blank; u32 margin; };

	static constexpr unsigned SIMM_PD_SHIFT[8] = { 12, 12, 8, 8, 28, 28, 24, 24 };

	required_device<eeprom_serial_93cxx_device> m_eeprom;
	required_ioport m_keys;
	required_ioport m_paper;
	output_finder<16, 7> m_vfd;   // the dot rows of the 16 characters
	output_finder<3> m_leds;   // 0 Form Feed, 1 On Line, 2 Ready
	output_finder<4> m_ml_leds;   // 4ML: 0 Ready, 1 Data, 2 Paper, 3 Error
	required_device<pdf_printer_device> m_printout;
	required_device<screen_device> m_paper_screen;

	devcb_write_line m_busy_cb;
	devcb_write_line m_ack_cb;
	devcb_write_line m_perror_cb;
	devcb_write_line m_fault_cb;
	devcb_write_line m_select_cb;
	devcb_write_line m_txd_cb;
	devcb_write_line m_dtr_cb;
	devcb_write_line m_lt_txd_cb;   // 4ML LocalTalk line


	bool const m_lj4;   // LaserJet 4: 1TX6 custom chip, some bits elsewhere
	bool const m_dpi300;   // 4ML: 300 dpi engine

	// front panel display: VFD controller with a write address and user defined characters
	u8 m_vfd_addr;
	u8 m_vfd_def;    // defining a character: 1 the code is next, 2-6 the columns
	u8 m_vfd_defcode;
	u8 m_vfd_code[16];
	u8 m_vfd_udc[0x100][5];   // user defined characters, columns, bit 7 the top row
	bool m_vfd_udef[0x100];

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
	emu_timer *m_ml_timer;
	emu_timer *m_lt_timer;
	bool m_ml_busy = false;
	u8 m_lt_status = 0;

	// 4ML LocalTalk: line (SDLC) and controller
	enum { LT_WAIT_NONE = 0, LT_WAIT_ACK, LT_WAIT_CTS };
	emu_timer *m_lt_tx_timer;
	emu_timer *m_lt_rx_timer;
	emu_timer *m_lt_reply_timer;
	emu_timer *m_lt_rxend_timer;
	std::vector<u8> m_lt_txbits;    // the frame being sent, one bit per element
	u32 m_lt_txpos = 0;
	bool m_lt_txdma = false;        // it came from DMA channel B
	std::vector<u8> m_lt_dmaframe;  // from DMA channel B, waiting for the line
	std::vector<u8> m_lt_pending;   // the data frame after an RTS from DMA channel B
	std::vector<u8> m_lt_reply;     // CTS or ACK, waiting for the line
	int m_lt_line = 1;              // our TxD
	int m_lt_rxd = 1;
	attotime m_lt_rx_edge;          // the last edge on our RxD (carrier sense)
	int m_lt_rxones = 0;
	int m_lt_rxbits = 0;
	u8 m_lt_rxbyte = 0;
	bool m_lt_rxframe = false;
	std::vector<u8> m_lt_rxdata;
	u8 m_lt_addr = 0;               // 33000028 written
	u8 m_lt_event = 0;              // 33000028 read (source 14)
	int m_lt_wait = LT_WAIT_NONE;
	u8 m_lt_wait_node = 0;
	bool m_lt_got = false;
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
	int m_page_w, m_page_h;   // the sheet
	bool m_page_dirty;

	// parallel port
	u8 m_pdata;         // data lines from the computer
	u8 m_platch;        // byte latched at the strobe
	u16 m_plines;       // 33000008 bits 8-14 as written
	bool m_pstrobe;
	bool m_pavail;      // a byte waits (33000008 bit 15)
	bool m_pbusy;       // busy since the strobe, until the byte is read
	bool m_pack;        // /ACK pulse running
	bool m_pack_wait;   // byte taken while the firmware holds BUSY: /ACK when it lets go
	int m_out_busy, m_out_ack, m_out_perror, m_out_fault, m_out_select;

	// serial port
	u8 m_srx;           // received byte
	bool m_srx_full;    // 33000018 bit 9
	bool m_srx_overrun;
	u8 m_stx;           // byte waiting for the transmitter
	bool m_stx_full;
	bool m_ppend;       // a parallel byte waits for the DMA channel
	static constexpr unsigned SRX_FIFO = 16;
	u8 m_srx_fifo[SRX_FIFO];   // received bytes waiting for the DMA channel
	u8 m_srx_head, m_srx_wait;
	bool m_dma_hold;    // the DMA channel holds the computer off (see dma_byte)

	// SIMM slots 4-11 (index 0-7)
	u32 m_simm_bank[8];         // bank registers 30400000-30b00000
	offs_t m_simm_mapped[8];    // where a bank is mapped, 0 if not
	u32 m_simm_mapsize[8];

	TIMER_CALLBACK_MEMBER(panel_done);
	TIMER_CALLBACK_MEMBER(tick);
	TIMER_CALLBACK_MEMBER(eng_reply);
	TIMER_CALLBACK_MEMBER(ml_latch_done);
	TIMER_CALLBACK_MEMBER(lt_sent);
	TIMER_CALLBACK_MEMBER(lt_tx_bit);
	TIMER_CALLBACK_MEMBER(lt_rx_bit);
	TIMER_CALLBACK_MEMBER(lt_reply_go); TIMER_CALLBACK_MEMBER(lt_rx_end);
	void lt_send(const std::vector<u8> &frame, bool dma);
	void lt_tx_next();
	void lt_frame_received();
	void lt_event(u8 code);
	TIMER_CALLBACK_MEMBER(eng_ready);
	TIMER_CALLBACK_MEMBER(band_done);
	TIMER_CALLBACK_MEMBER(ack_done);
	TIMER_CALLBACK_MEMBER(dma_timeout);

	void set_irq(int source);
	void update_irq();
	void vfd_w(u8 data);
	void vfd_draw(int digit);
	u8 eng_status(u8 cmd);
	void eng_outputs(u32 old, u32 data);
	void page_end();
	void band_queue();
	void band_start();
	void eject_page();
	void view_clear();
	void par_update();
	attotime dma_idle_time();
	bool dma_ready(bool serial);
	void dma_byte(u8 data);
	void dma_release();
	void ser_dtr_update();
	void ser_config();
	void ser_tx_dma();
	bool ser_tx_idle() const { return !m_stx_full && is_transmit_register_empty(); }
	u8 simm_pd(int slot, int n) const;
	void simm_map(int slot);
	u32 paper_update(screen_device &screen, bitmap_rgb32 &bitmap, const rectangle &cliprect);

	u32 regs_r(offs_t offset, u32 mem_mask);
	u32 regs_r_main(offs_t offset, u32 mem_mask);
	void regs_w(offs_t offset, u32 data, u32 mem_mask);
	void regs_w_main(offs_t offset, u32 data, u32 mem_mask);
};


class hp_lj4plus_device : public hp_lj4_device
{
public:
	hp_lj4plus_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock = 0);

protected:
	hp_lj4plus_device(const machine_config &mconfig, device_type type, const char *tag, device_t *owner, u32 clock);

	virtual const tiny_rom_entry *device_rom_region() const override ATTR_COLD;
	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD;
};


// the 4 Plus with the PostScript SIMM (and 6 MB)
class hp_lj4mp_device : public hp_lj4plus_device
{
public:
	hp_lj4mp_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock = 0);

protected:
	virtual const tiny_rom_entry *device_rom_region() const override ATTR_COLD;
	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD;
};


// the LaserJet 4ML: 4L class 300 dpi printer with the 4P/4MP/4ML firmware,
// PostScript on board and LocalTalk
class hp_lj4ml_device : public hp_lj4_device
{
public:
	hp_lj4ml_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock = 0);

protected:
	virtual const tiny_rom_entry *device_rom_region() const override ATTR_COLD;
	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD;
	virtual ioport_constructor device_input_ports() const override ATTR_COLD;

private:
	void ml_map(address_map &map) ATTR_COLD;
};


DECLARE_DEVICE_TYPE(HP_LJ4, hp_lj4_device)
DECLARE_DEVICE_TYPE(HP_LJ4PLUS, hp_lj4plus_device)
DECLARE_DEVICE_TYPE(HP_LJ4MPLUS, hp_lj4mp_device)
DECLARE_DEVICE_TYPE(HP_LJ4ML, hp_lj4ml_device)

#endif // MAME_MACHINE_HP_LJ4_H

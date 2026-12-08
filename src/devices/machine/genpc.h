// license:BSD-3-Clause
// copyright-holders:Wilbert Pol, Miodrag Milanovic
/*****************************************************************************
 *
 * includes/pc.h
 *
 ****************************************************************************/

#ifndef MAME_MACHINE_GENPC_H
#define MAME_MACHINE_GENPC_H

#pragma once

#include "imagedev/cassette.h"
#include "machine/am9517a.h"
#include "machine/i8255.h"
#include "machine/ins8250.h"
#include "machine/pic8259.h"
#include "machine/pit8253.h"
#include "machine/ram.h"
#include "sound/spkrdev.h"

#include "bus/isa/isa.h"
#include "bus/isa/isa_cards.h"


class i8088cx_device;

class pc_noppi_mb_device : public device_t
{
public:
	// construction/destruction
	pc_noppi_mb_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock = 0);

	// configuration
	auto int_callback() { return m_int_callback.bind(); }
	auto nmi_callback() { return m_nmi_callback.bind(); }
	auto kbdclk_callback() { return m_kbdclk_callback.bind(); }
	auto kbddata_callback() { return m_kbddata_callback.bind(); }

	template <typename T> void set_cputag(T &&tag)
	{
		m_maincpu.set_tag(std::forward<T>(tag));
		m_isabus.lookup()->set_memspace(m_maincpu, AS_PROGRAM);
		m_isabus.lookup()->set_iospace(m_maincpu, AS_IO);
		m_isabus.lookup()->iochrdy_callback().set_inputline(m_maincpu, INPUT_LINE_HALT);
	}

	void map(address_map &map) ATTR_COLD;

	uint8_t pit_out2() { return m_pit_out2; } // helper for near-clones with multifunction ics instead of 8255s

	void nmi_enable_w(uint8_t data);

	void pc_speaker_set_spkrdata(int state);

	void pc_pit8253_out1_changed(int state);
	void pc_pit8253_out2_changed(int state);

	uint8_t pc_ppi_portb_r();

	// interface to the keyboard
	void keyboard_clock_w(int state);
	void keyboard_data_w(int state);

protected:
	pc_noppi_mb_device(const machine_config &mconfig, device_type type, const char *tag, device_t *owner, uint32_t clock);

	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD;
	virtual void device_start() override ATTR_COLD;
	virtual void device_reset() override ATTR_COLD;
	virtual void device_reset_after_children() override ATTR_COLD;

	void pic_int_w(int state);

	void iochck_w(int state);

	void pc_page_w(offs_t offset, uint8_t data);

	void pc_ppi_portb_w(uint8_t data);

	required_device<cpu_device>             m_maincpu;
	i8088cx_device *m_cx = nullptr;   // a cycle exact 8088: the DMA logic runs with its bus clock
public:
	required_device<pic8259_device>         m_pic8259;
	required_device<pit8253_device>         m_pit8253;
	required_device<am9517a_device>         m_dma8237;
protected:
	required_device<speaker_sound_device>   m_speaker;
	required_device<isa8_device>            m_isabus;
	required_device<ram_device>             m_ram;

	devcb_write_line m_int_callback;
	devcb_write_line m_nmi_callback;
	devcb_write_line m_kbdclk_callback;
	devcb_write_line m_kbddata_callback;

	uint8_t m_pit_out1;
	uint8_t m_pit_out2;

	bool nmi_enabled() const { return m_nmi_enabled; }

	uint8_t m_ppi_portc_switch_high;
	uint8_t m_ppi_keyboard_clear;
	uint8_t m_ppi_keyb_clock;
	uint8_t m_ppi_clock_signal;
	uint8_t m_ppi_data_signal;
	uint8_t m_ppi_shift_register;
	uint8_t m_ppi_shift_enable;
	uint8_t m_ppi_portb;

private:
	uint8_t pc_ppi_porta_r();

	void pc_dma_hrq_changed(int state);
	void pc_dma8237_out_eop(int state);
	uint8_t pc_dma_read_byte(offs_t offset);
	void pc_dma_write_byte(offs_t offset, uint8_t data);
	uint8_t pc_dma8237_1_dack_r();
	uint8_t pc_dma8237_2_dack_r();
	uint8_t pc_dma8237_3_dack_r();
	void pc_dma8237_0_dack_w(uint8_t data);
	void pc_dma8237_1_dack_w(uint8_t data);
	void pc_dma8237_2_dack_w(uint8_t data);
	void pc_dma8237_3_dack_w(uint8_t data);
	template <unsigned Channel> void pc_dack_w(int state);

	uint8_t m_nmi_enabled;
	uint8_t m_pc_spkrdata;

	// U73 is an LS74 - dual flip flop
	// Q2 is set by OUT1 from the 8253 and goes to DRQ1 on the 8237
	uint8_t m_u73_q2;
	int8_t  m_dma_channel;
	uint8_t m_dma_offset[4];
	bool    m_cur_eop;

	// With a cycle exact 8088, the 8237 and the logic that hands it the bus run with the
	// clock of the 8088 (they share it on the board), from the 8088's bus clock callback.
	int cx_bus_clock(uint8_t status);
	void cx_out1_rising();
	void cx_u73_set();

	enum : uint8_t { CX_ARB_IDLE, CX_ARB_HOLDA, CX_ARB_DMA };
	uint8_t m_cx_arb;           // HRQ -> HLDA sequence
	uint8_t m_cx_arb_clocks;    // clocks of the DMA cycle, up to 1
	uint8_t m_cx_dma_wait;      // clocks DMA WAIT stays after HLDA ends
	bool    m_cx_hrq;           // HRQ of the 8237
	bool    m_cx_dack0;         // DACK0 clears U73

	// The 8088 runs ahead of the PIT by up to an instruction, so the edges of OUT1 that
	// clock U73 are extrapolated from their period and are seen on the 8088's clock.
	bool     m_cx_edges_on;
	uint32_t m_cx_edge_period, m_cx_edge_candidate;
	uint64_t m_cx_edge_next, m_cx_edge_last;
};

DECLARE_DEVICE_TYPE(PCNOPPI_MOTHERBOARD, pc_noppi_mb_device)


class ibm5160_mb_device : public pc_noppi_mb_device
{
public:
	// construction/destruction
	ibm5160_mb_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock = 0);

	void map(address_map &map) ATTR_COLD;

protected:
	ibm5160_mb_device(const machine_config &mconfig, device_type type, const char *tag, device_t *owner, uint32_t clock);

	// device_t implementation
	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD;
	virtual ioport_constructor device_input_ports() const override ATTR_COLD;

	required_device<i8255_device>           m_ppi8255;

private:
	uint8_t pc_ppi_porta_r();
	uint8_t pc_ppi_portc_r();
};

DECLARE_DEVICE_TYPE(IBM5160_MOTHERBOARD, ibm5160_mb_device)


class ibm5150_mb_device : public ibm5160_mb_device
{
public:
	// construction/destruction
	ibm5150_mb_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock = 0);

	virtual void pc_pit8253_out2_changed(int state);

protected:
	ibm5150_mb_device(const machine_config &mconfig, device_type type, const char *tag, device_t *owner, uint32_t clock);

	// device_t implementation
	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD;
	virtual ioport_constructor device_input_ports() const override ATTR_COLD;

private:
	uint8_t pc_ppi_porta_r();
	uint8_t pc_ppi_portc_r();
	void pc_ppi_portb_w(uint8_t data);

	required_device<cassette_image_device>  m_cassette;
};

DECLARE_DEVICE_TYPE(IBM5150_MOTHERBOARD, ibm5150_mb_device)


class ec1841_mb_device : public ibm5160_mb_device
{
public:
	// construction/destruction
	ec1841_mb_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock = 0);

protected:
	ec1841_mb_device(const machine_config &mconfig, device_type type, const char *tag, device_t *owner, uint32_t clock);

	// optional information overrides
	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD;
	virtual ioport_constructor device_input_ports() const override ATTR_COLD;
	virtual void device_start() override ATTR_COLD;

private:
	uint8_t pc_ppi_portc_r();
	void pc_ppi_portb_w(uint8_t data);
};

DECLARE_DEVICE_TYPE(EC1841_MOTHERBOARD, ec1841_mb_device)


class ec1840_mb_device : public ec1841_mb_device
{
public:
	// construction/destruction
	ec1840_mb_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock = 0);

protected:
	// optional information overrides
	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD;
	virtual ioport_constructor device_input_ports() const override ATTR_COLD;

private:
	uint8_t pc_ppi_portc_r();
};

DECLARE_DEVICE_TYPE(EC1840_MOTHERBOARD, ec1840_mb_device)

#endif // MAME_MACHINE_GENPC_H

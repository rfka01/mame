// license:BSD-3-Clause
// copyright-holders:rfka01
#ifndef MAME_MACHINE_PC87334_H
#define MAME_MACHINE_PC87334_H

#pragma once

#include "bus/isa/isa.h"
#include "imagedev/floppy.h"
#include "machine/ins8250.h"
#include "machine/pc_lpt.h"
#include "machine/upd765.h"

class pc87334_device : public device_t, public device_isa16_card_interface
{
public:
	pc87334_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock = 0);

	// BADDR1-0 strap: index/data at $398, $26e, $15c or $2e
	void set_baddr(u8 baddr) { m_baddr = baddr & 3; }
	// CFG4-0 strap, selects the power-on FER/FAR/PTR values (table 2-1)
	void set_cfg(u8 cfg) { m_cfg = cfg & 0x1f; }

	auto txd1() { return m_txd_cb[0].bind(); }
	auto ndtr1() { return m_ndtr_cb[0].bind(); }
	auto nrts1() { return m_nrts_cb[0].bind(); }
	auto txd2() { return m_txd_cb[1].bind(); }
	auto ndtr2() { return m_ndtr_cb[1].bind(); }
	auto nrts2() { return m_nrts_cb[1].bind(); }

	void rxd1_w(int state) { m_uart[0]->rx_w(state); }
	void ndcd1_w(int state) { m_uart[0]->dcd_w(state); }
	void ndsr1_w(int state) { m_uart[0]->dsr_w(state); }
	void nri1_w(int state) { m_uart[0]->ri_w(state); }
	void ncts1_w(int state) { m_uart[0]->cts_w(state); }
	void rxd2_w(int state) { m_uart[1]->rx_w(state); }
	void ndcd2_w(int state) { m_uart[1]->dcd_w(state); }
	void ndsr2_w(int state) { m_uart[1]->dsr_w(state); }
	void nri2_w(int state) { m_uart[1]->ri_w(state); }
	void ncts2_w(int state) { m_uart[1]->cts_w(state); }

	static void floppy_formats(format_registration &fr);

	virtual void remap(int space_id, offs_t start, offs_t end) override;

protected:
	virtual void device_start() override ATTR_COLD;
	virtual void device_reset() override ATTR_COLD;
	virtual void device_post_load() override;
	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD;

	virtual uint8_t dack_r(int line) override;
	virtual void dack_w(int line, uint8_t data) override;
	virtual void eop_w(int state) override;

private:
	required_device<pc8477b_device> m_fdc;
	required_device_array<ns16550_device, 2> m_uart;
	required_device<pc_lpt_device> m_lpt;

	devcb_write_line::array<2> m_txd_cb;
	devcb_write_line::array<2> m_ndtr_cb;
	devcb_write_line::array<2> m_nrts_cb;

	u8 m_baddr;
	u8 m_cfg;

	u8 m_index;
	u8 m_regs[0x10];
	u8 m_index_reads;
	bool m_data_write_pending;

	// currently decoded addresses, 0 = not mapped
	u16 m_fdc_base;
	u16 m_lpt_base;
	u16 m_uart_base[2];

	int m_uart_irq[2];
	int m_lpt_irq;
	int m_irq_out[4];

	u8 config_r(offs_t offset);
	void config_w(offs_t offset, u8 data);
	void write_register(u8 index, u8 data);

	void unmap_functions();
	void fdc_off_map(address_map &map) ATTR_COLD;
	u16 uart_address(int uart) const;
	int uart_irq_line(int uart) const;
	int lpt_irq_line() const;
	void update_irqs();

	void fdc_irq_w(int state);
	void fdc_drq_w(int state);
	template <unsigned N> void uart_irq_w(int state);
	void lpt_irq_w(int state);
};

DECLARE_DEVICE_TYPE(PC87334, pc87334_device)

#endif // MAME_MACHINE_PC87334_H

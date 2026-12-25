// license:BSD-3-Clause
// copyright-holders:rfka01
#ifndef MAME_MACHINE_PC87317_H
#define MAME_MACHINE_PC87317_H

#pragma once

#include "bus/isa/isa.h"
#include "imagedev/floppy.h"
#include "machine/8042kbdc.h"
#include "machine/ds128x.h"
#include "machine/ins8250.h"
#include "machine/pc_lpt.h"
#include "machine/upd765.h"

class pc87317_device : public device_t, public device_isa16_card_interface, public device_nvram_interface
{
public:
	pc87317_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock = 0);

	// BADDR1-0 strap: 2 = index/data at $15c/$15d, 3 = at $2e/$2f (both wake up in the Config state)
	void set_baddr(u8 baddr) { m_baddr = baddr & 3; }
	// CFG0 strap: FDC, KBC and RTC wake up active
	void set_cfg0(bool state) { m_cfg0 = state; }

	auto kbdreset() { return m_kbdreset_cb.bind(); }
	auto gatea20() { return m_gatea20_cb.bind(); }
	auto irq1() { return m_irq1_cb.bind(); }
	auto irq8() { return m_irq8_cb.bind(); }
	// GPIO port pins, ports 1 to 3 (0 to 2 here); unconnected pins read as pulled up
	template <unsigned N> auto gpio_in() { return m_gpio_in_cb[N].bind(); }
	template <unsigned N> auto gpio_out() { return m_gpio_out_cb[N].bind(); }

	auto txd1() { return m_txd_cb[0].bind(); }
	auto ndtr1() { return m_ndtr_cb[0].bind(); }
	auto nrts1() { return m_nrts_cb[0].bind(); }
	auto txd2() { return m_txd_cb[1].bind(); }
	auto ndtr2() { return m_ndtr_cb[1].bind(); }
	auto nrts2() { return m_nrts_cb[1].bind(); }

	// UART1 (logical device 6) and UART2 (logical device 5) pins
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

	// device_nvram_interface: the RTC upper RAM and the bank 1 and 2 registers
	virtual void nvram_default() override;
	virtual bool nvram_read(util::read_stream &file) override;
	virtual bool nvram_write(util::write_stream &file) override;

	virtual uint8_t dack_r(int line) override;
	virtual void dack_w(int line, uint8_t data) override;
	virtual void eop_w(int state) override;

private:
	enum : int
	{
		LDN_KBC = 0,
		LDN_MOUSE,
		LDN_RTC,
		LDN_FDC,
		LDN_LPT,
		LDN_UART2,
		LDN_UART1,
		LDN_GPIO,
		LDN_PM,
		LDN_COUNT
	};

	// I/O windows the chip decodes, one per function
	enum : int
	{
		WIN_KBC_DATA = 0,
		WIN_KBC_CMD,
		WIN_RTC,
		WIN_FDC,
		WIN_LPT,
		WIN_UART2,
		WIN_UART1,
		WIN_GPIO,
		WIN_PM,
		WIN_PM1_EVT,
		WIN_PM1_TMR,
		WIN_PM1_CNT,
		WIN_GPE,
		WIN_COUNT
	};

	required_device<pc8477b_device> m_fdc;
	required_device_array<ns16550_device, 2> m_uart;
	required_device<pc_lpt_device> m_lpt;
	required_device<ds12885_device> m_rtc;
	required_device<kbdc8042_device> m_kbdc;

	devcb_write_line m_kbdreset_cb;
	devcb_write_line m_gatea20_cb;
	devcb_write_line m_irq1_cb;
	devcb_write_line m_irq8_cb;
	devcb_read8::array<3> m_gpio_in_cb;
	devcb_write8::array<3> m_gpio_out_cb;
	devcb_write_line::array<2> m_txd_cb;
	devcb_write_line::array<2> m_ndtr_cb;
	devcb_write_line::array<2> m_nrts_cb;

	u8 m_baddr;
	bool m_cfg0;

	// configuration
	u8 m_index;
	u8 m_ldn;
	u8 m_card[0x30];
	u8 m_ld[LDN_COUNT][0x100];

	// decoded windows, base 0 = not decoded
	u16 m_win_base[WIN_COUNT];
	u8 m_win_len[WIN_COUNT];

	// RTC banks
	u8 m_rtc_index;
	u8 m_rtc_dv;            // divider chain bits of register A as written, select the bank
	u8 m_rtc_bank1[0x40];
	u8 m_rtc_bank2[0x40];
	u8 m_rtc_upper[0x80];

	// GPIO ports 1-3: data, direction, output type, pull-up; port 1 lock/polarity/in2out
	u8 m_gpio_data[3];
	u8 m_gpio_dir[3];
	u8 m_gpio_type[3];
	u8 m_gpio_pullup[3];
	u8 m_gpio_bank1[3];

	// power management
	u8 m_pm_index;
	u8 m_pm[0x20];
	u8 m_acpi_evt[4];
	u8 m_acpi_cnt[2];
	u8 m_acpi_gpe[8];

	bool m_kbc_sysflag;
	bool m_kbc_cmdbyte_next;
	int m_irq_state[LDN_COUNT];
	int m_last_dma_line;

	u8 config_r(offs_t offset);
	void config_w(offs_t offset, u8 data);
	void card_w(u8 index, u8 data);
	void ld_w(u8 index, u8 data);
	u8 ld_r(u8 index);
	void reset_ld_defaults();

	bool function_enabled(int ldn) const;
	u16 ld_base(int ldn, int pair = 0) const { return (m_ld[ldn][0x60 + pair * 2] << 8) | m_ld[ldn][0x61 + pair * 2]; }

	void unmap_window(int win);
	void map_window(int win, u16 base, u8 len);
	void map_functions();

	void request_irq(int ldn, int state);
	void irq_kbd_w(int state) { request_irq(LDN_KBC, state); }
	void irq_mouse_w(int state) { request_irq(LDN_MOUSE, state); }
	void irq_rtc_w(int state) { request_irq(LDN_RTC, state); }
	void irq_fdc_w(int state) { request_irq(LDN_FDC, state); }
	void irq_lpt_w(int state) { request_irq(LDN_LPT, state); }
	void irq_uart1_w(int state) { request_irq(LDN_UART1, state); }
	void irq_uart2_w(int state) { request_irq(LDN_UART2, state); }
	void drq_fdc_w(int state);

	u8 kbc_data_r(offs_t offset);
	void kbc_data_w(offs_t offset, u8 data);
	u8 kbc_cmd_r(offs_t offset);
	void kbc_cmd_w(offs_t offset, u8 data);
	u8 rtc_r(offs_t offset);
	void rtc_w(offs_t offset, u8 data);
	u8 rtc_bank_r(u8 index);
	void rtc_bank_w(u8 index, u8 data);
	u8 gpio_r(offs_t offset);
	void gpio_w(offs_t offset, u8 data);
	u8 pm_r(offs_t offset);
	void pm_w(offs_t offset, u8 data);
	u8 pm1_tmr_r(offs_t offset);

	u8 float_r() { return 0xff; }
	void float_w(u8 data) { }
};

DECLARE_DEVICE_TYPE(PC87317, pc87317_device)

#endif // MAME_MACHINE_PC87317_H

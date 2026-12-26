// license:BSD-3-Clause
// copyright-holders:Carl
#ifndef MAME_MACHINE_DP8390_H
#define MAME_MACHINE_DP8390_H

#pragma once

#include "dinetwork.h"


// device stuff

class dp8390_device : public device_t, public device_network_interface
{
public:
	auto irq_callback() { return m_irq_cb.bind(); }
	auto breq_callback() { return m_breq_cb.bind(); }
	auto mem_read_callback() { return m_mem_read_cb.bind(); }
	auto mem_write_callback() { return m_mem_write_cb.bind(); }

	void remote_write(uint16_t data);
	void cs_write(offs_t offset, uint8_t data);
	uint16_t remote_read();
	uint8_t cs_read(offs_t offset);
	void dp8390_reset(int state);
	void recv_cb(uint8_t *buf, int len) override;

protected:
	enum class TYPE {
		DP8390D,
		RTL8019A
	};

	// construction/destruction
	dp8390_device(const machine_config &mconfig, device_type type, const char *tag, device_t *owner, uint32_t clock, TYPE varian, u32 bandwidth);

	// device-level overrides
	virtual void device_start() override ATTR_COLD;
	virtual void device_reset() override ATTR_COLD;

	// RTL8019A registers in page 3
	virtual uint8_t rtl_9346cr_r() { return m_8019regs.cr9346; }
	virtual void rtl_page3_w(offs_t offset, uint8_t data) { }

	TYPE const m_variant;

private:
	devcb_write_line    m_irq_cb;
	devcb_write_line    m_breq_cb;
	devcb_read8         m_mem_read_cb;
	devcb_write8        m_mem_write_cb;

	void set_cr(uint8_t newcr);
	void check_dma_complete();
	void do_tx();
	void do_loopback();
	bool address_match(uint8_t const *buf) const;
	void check_irq() { m_irq_cb((m_regs.imr & m_regs.isr & 0x7f)?ASSERT_LINE:CLEAR_LINE); }
	void recv_overflow();
	void stop();
	void recv(uint8_t *buf, int len);

	int m_reset;
	int m_rdma_active;
	uint8_t m_loopback_fifo[8];
	uint8_t m_loopback_fifo_index;

	struct {
		uint8_t cr;
		uint16_t clda;
		uint8_t pstart;
		uint8_t pstop;
		uint8_t bnry;
		uint8_t tsr;
		uint8_t tpsr;
		uint8_t ncr;
		uint8_t fifo;
		uint16_t tbcr;
		uint8_t isr;
		uint16_t crda;
		uint16_t rsar;
		uint16_t rbcr;
		uint8_t rsr;
		uint8_t rcr;
		uint8_t cntr0;
		uint8_t tcr;
		uint8_t cntr1;
		uint8_t dcr;
		uint8_t cntr2;
		uint8_t imr;

		uint8_t par[6];
		uint8_t curr;
		uint8_t mar[8];

		uint8_t rnpp;
		uint8_t lnpp;
		uint16_t ac;
	} m_regs;

protected:
	struct {
		uint8_t cr9346;
		uint8_t bpage;
		uint8_t config0;
		uint8_t config1;
		uint8_t config2;
		uint8_t config3;
		uint8_t config4;
		uint8_t csnsav;
		uint8_t intr;
	} m_8019regs;
};

class rtl8019a_device : public dp8390_device
{
public:
	rtl8019a_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock = 0);

	// 9346 serial EEPROM
	auto eeprom_cs_callback() { return m_eeprom_cs_cb.bind(); }
	auto eeprom_sk_callback() { return m_eeprom_sk_cb.bind(); }
	auto eeprom_di_callback() { return m_eeprom_di_cb.bind(); }
	auto eeprom_do_callback() { return m_eeprom_do_cb.bind(); }
	// software requests loading the configuration from the EEPROM
	auto autoload_callback() { return m_autoload_cb.bind(); }
	// software has changed CONFIG1-3
	auto config_callback() { return m_config_cb.bind(); }

	uint8_t config0() const { return m_8019regs.config0; }
	uint8_t config1() const { return m_8019regs.config1; }
	uint8_t config2() const { return m_8019regs.config2; }
	uint8_t config3() const { return m_8019regs.config3; }
	void set_config0(uint8_t data) { m_8019regs.config0 = data; }
	void set_config1(uint8_t data) { m_8019regs.config1 = data; }
	void set_config2(uint8_t data) { m_8019regs.config2 = data; }
	void set_config3(uint8_t data) { m_8019regs.config3 = data; }
	void set_config4(uint8_t data) { m_8019regs.config4 = data; }
	void set_csnsav(uint8_t data) { m_8019regs.csnsav = data; }

protected:
	virtual void device_start() override ATTR_COLD;
	virtual void device_reset() override ATTR_COLD;

	virtual uint8_t rtl_9346cr_r() override;
	virtual void rtl_page3_w(offs_t offset, uint8_t data) override;

private:
	devcb_write_line m_eeprom_cs_cb;
	devcb_write_line m_eeprom_sk_cb;
	devcb_write_line m_eeprom_di_cb;
	devcb_read_line  m_eeprom_do_cb;
	devcb_write_line m_autoload_cb;
	devcb_write_line m_config_cb;
};

class dp8390d_device : public dp8390_device
{
public:
	dp8390d_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock = 0);
};

// device type definition
DECLARE_DEVICE_TYPE(DP8390D,  dp8390d_device)
DECLARE_DEVICE_TYPE(RTL8019A, rtl8019a_device)

#endif // MAME_MACHINE_DP8390_H

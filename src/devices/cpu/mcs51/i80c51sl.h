// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    Intel 80C51SL keyboard controller

***************************************************************************/

#ifndef MAME_CPU_MCS51_I80C51SL_H
#define MAME_CPU_MCS51_I80C51SL_H

#pragma once

#include "i80c51.h"

DECLARE_DEVICE_TYPE(I80C51SL, i80c51sl_device)

class i80c51sl_device : public i80c51_device
{
public:
	i80c51sl_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock);

	// host side: offset bit 0 is A0 (data/command), bit 1 is A1 (second register set)
	u8 host_r(offs_t offset);
	void host_w(offs_t offset, u8 data);

	// keyboard sense lines KSI0-7 for the scan line selected by the low nibble of P0
	auto ksi_cb() { return m_ksi_cb.bind(); }
	// LED0-3 (upper nibble of P0)
	auto led_cb() { return m_led_cb.bind(); }
	// A/D inputs AIN0-3
	template <unsigned N> auto ain_cb() { return m_ain_cb[N].bind(); }

	auto pcobf_cb() { return m_pcobf_cb.bind(); }
	auto auxobf1_cb() { return m_auxobf1_cb.bind(); }
	auto auxobf2_cb() { return m_auxobf2_cb.bind(); }
	auto gatea20_cb() { return m_gatea20_cb.bind(); }
	auto rcl_cb() { return m_rcl_cb.bind(); } // host reset, active low

	// external keyboard clock (P3.0/SIF00), falling edges request the SIF0 interrupt
	void sif0_w(int state);

protected:
	virtual void device_start() override ATTR_COLD;
	virtual void device_reset() override ATTR_COLD;

	virtual space_config_vector memory_space_config() const override;
	virtual void sfr_map(address_map &map) override ATTR_COLD;

	virtual void irqs_complete_and_mask(u16 &ints, u16 int_mask) override;
	virtual u16 interrupt_mask() override;
	virtual void interrupt_taken() override;
	virtual bool manage_idle_on_interrupt(u16 ints) override;

private:
	enum : u8
	{
		ST_OBF = 0x01,
		ST_IBF = 0x02,
		ST_A2  = 0x08,
		ST_HW  = ST_OBF | ST_IBF | ST_A2
	};

	enum : u8 { OBF_NONE, OBF_PCOBF, OBF_AUX1, OBF_AUX2 };

	struct host_regs
	{
		u8 in;      // input data, written by the host
		u8 out;     // output data, read by the host
		u8 status;
		u8 obf_line;
	};

	address_space_config m_sl_xdata_config;

	devcb_read8 m_ksi_cb;
	devcb_write8 m_led_cb;
	devcb_read8::array<4> m_ain_cb;
	devcb_write_line m_pcobf_cb;
	devcb_write_line m_auxobf1_cb;
	devcb_write_line m_auxobf2_cb;
	devcb_write_line m_gatea20_cb;
	devcb_write_line m_rcl_cb;

	host_regs m_host[2];
	u8 m_xreg[0x20];  // 7FE0-7FFF
	u8 m_ien1;        // E8: interrupt expansion enable
	u8 m_exp_pending; // edge triggered expansion requests
	u8 m_adcon;
	u8 m_addat;
	u8 m_adstat;
	u8 m_sfr_unk[0x80];
	int m_sif0;

	void xdata_internal_map(address_map &map) ATTR_COLD;

	u8 xreg_r(offs_t offset);
	void xreg_w(offs_t offset, u8 data);

	u8 p0_sl_r();
	void p0_sl_w(u8 data);
	u8 ien1_r();
	void ien1_w(u8 data);
	u8 adcon_r();
	void adcon_w(u8 data);
	u8 addat_r();
	u8 adstat_r();
	void adstat_w(u8 data);
	u8 unk_r(offs_t offset);
	void unk_w(offs_t offset, u8 data);

	int host_set(offs_t offset) const;
	void kbc_out(int set, u8 data, u8 line);
	void update_obf();
	u16 expansion_pending();
};

#endif // MAME_CPU_MCS51_I80C51SL_H

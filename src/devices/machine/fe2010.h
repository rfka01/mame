// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    Faraday FE2010 / FE2010A PC/XT bus, CPU and peripheral controller

***************************************************************************/

#ifndef MAME_MACHINE_FE2010_H
#define MAME_MACHINE_FE2010_H

#pragma once

#include "machine/genpc.h"


class fe2010_device : public pc_noppi_mb_device
{
public:
	fe2010_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock);

	void map(address_map &map) ATTR_COLD;

	// boards that wire the VID0/VID1 pins to their own switches instead of the VID input port
	auto vid_callback() { return m_vid_cb.bind(); }

	// current CPU clock as selected by the configuration register
	uint32_t cpu_clock() const;

	// 8087 INT output, an NMI when enabled by configuration bit 1 and the NMI mask (A0h)
	void npu_int_w(int state);

protected:
	fe2010_device(const machine_config &mconfig, device_type type, const char *tag, device_t *owner, uint32_t clock, bool turbo);

	// device_t implementation
	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD;
	virtual ioport_constructor device_input_ports() const override ATTR_COLD;
	virtual void device_start() override ATTR_COLD;
	virtual void device_reset() override ATTR_COLD;

private:
	enum : u8
	{
		CFG_NO_PARITY = 0x01,
		CFG_NMI_8087  = 0x02,
		CFG_RAM0      = 0x04,
		CFG_LOCK      = 0x08,
		CFG_RAM1      = 0x10,
		CFG_FAST      = 0x20,
		CFG_7MHZ      = 0x40,
		CFG_9MHZ      = 0x80
	};

	u8 portb_r();
	void portb_w(u8 data);
	u8 portc_r();
	void portc_w(u8 data);
	void config_w(u8 data);

	void fe_iochck_w(int state);
	void update_cpu_clock();

	optional_ioport m_vid;
	devcb_read8 m_vid_cb;

	const bool m_turbo;

	u8 m_config;
	u8 m_switches;
	u8 m_portb;
	bool m_iochck;
	bool m_npu_int;
};


class fe2010a_device : public fe2010_device
{
public:
	fe2010a_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock);
};


DECLARE_DEVICE_TYPE(FE2010,  fe2010_device)
DECLARE_DEVICE_TYPE(FE2010A, fe2010a_device)

#endif // MAME_MACHINE_FE2010_H

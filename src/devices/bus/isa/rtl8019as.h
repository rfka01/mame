// license:BSD-3-Clause
// copyright-holders:rfka01
#ifndef MAME_BUS_ISA_RTL8019AS_H
#define MAME_BUS_ISA_RTL8019AS_H

#pragma once

#include "isa.h"
#include "isapnp.h"
#include "machine/dp8390.h"
#include "machine/eepromser.h"


class isa16_rtl8019as_device : public device_t,
							   public device_isa16_card_interface,
							   public device_isapnp_card_interface
{
public:
	isa16_rtl8019as_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock);

protected:
	virtual void device_start() override ATTR_COLD;
	virtual void device_reset_after_children() override ATTR_COLD;

	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD;
	virtual ioport_constructor device_input_ports() const override ATTR_COLD;

	virtual void remap(int space_id, offs_t start, offs_t end) override;

	virtual u8 pnp_rom_r(offs_t offset) override;
	virtual void pnp_ld_defaults(u8 ld) override;
	virtual u8 pnp_ld_write(u8 ld, u8 reg, u8 data) override;
	virtual void pnp_ld_changed(u8 ld) override;
	virtual void pnp_csn_changed(u8 csn) override;
	virtual bool pnp_key_enabled() override { return m_pnp_mode; }
	virtual bool pnp_alt_key_enabled() override { return true; }

private:
	void build_default_eeprom();
	u8 eeprom_byte(offs_t offset);
	void load_eeprom();
	void autoload_w(int state);
	void config_w(int state);

	void irq_w(int state);
	void update_irq();

	u16 port_r(offs_t offset, u16 mem_mask = ~0);
	void port_w(offs_t offset, u16 data, u16 mem_mask = ~0);
	u16 range_check_r(offs_t offset);
	void range_check_w(offs_t offset, u16 data);
	u8 mem_r(offs_t offset);
	void mem_w(offs_t offset, u8 data);

	required_device<rtl8019a_device> m_nic;
	required_device<eeprom_serial_93cxx_device> m_eeprom;
	required_ioport m_config;

	u16 m_default_eeprom[0x40];
	u8 m_prom[16];
	std::unique_ptr<u8 []> m_sram;

	bool m_pnp_mode;
	u16 m_io_base;      // currently installed, 0 = nothing
	int m_irq;          // currently connected, -1 = none
	u8 m_irq_state;
};

DECLARE_DEVICE_TYPE(ISA16_RTL8019AS, isa16_rtl8019as_device)

#endif // MAME_BUS_ISA_RTL8019AS_H

// license:BSD-3-Clause
// copyright-holders:rfka01
#ifndef MAME_BUS_DMV_K804_H
#define MAME_BUS_DMV_K804_H

#pragma once

#include "dmvbus.h"
#include "bus/ieee488/ieee488.h"
#include "machine/upd7210.h"


// ======================> dmv_k804_device

class dmv_k804_device :
		public device_t,
		public device_dmvslot_interface,
		public device_ieee488_interface
{
public:
	// construction/destruction
	dmv_k804_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock);

	// GPIB cable to another K804 (set up before device_start)
	ieee488_device &own_bus() const { return *m_ieee; }
	bool linked() const { return m_link != nullptr; }
	void link_to(ieee488_device &bus) { m_link = &bus; }

protected:
	// device_t implementation
	virtual void device_start() override ATTR_COLD;
	virtual void device_reset() override ATTR_COLD;
	virtual ioport_constructor device_input_ports() const override ATTR_COLD;
	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD;

	// device_dmvslot_interface implementation
	virtual void io_read(int ifsel, offs_t offset, uint8_t &data) override;
	virtual void io_write(int ifsel, offs_t offset, uint8_t data) override;
	virtual void dack_read(int channel, uint8_t &data) override;
	virtual void dack_write(int channel, uint8_t data) override;
	virtual bool drives_irq() const override { return true; }

	// device_ieee488_interface implementation
	virtual void ieee488_eoi(int state) override { m_gpib->eoi_w(state); }
	virtual void ieee488_dav(int state) override { m_gpib->dav_w(state); }
	virtual void ieee488_nrfd(int state) override { m_gpib->nrfd_w(state); }
	virtual void ieee488_ndac(int state) override { m_gpib->ndac_w(state); }
	virtual void ieee488_ifc(int state) override { m_gpib->ifc_w(state); }
	virtual void ieee488_srq(int state) override { m_gpib->srq_w(state); }
	virtual void ieee488_atn(int state) override { m_gpib->atn_w(state); }
	virtual void ieee488_ren(int state) override { m_gpib->ren_w(state); }

private:
	bool selected(int ifsel, offs_t offset) const;
	int dma_channel() const { return m_config->read() & 0x01; }
	void drq_w(int state);

	required_device<upd7210_device> m_gpib;
	required_device<ieee488_device> m_ieee;
	required_ioport m_dsw;
	required_ioport m_config;

	ieee488_device *m_bus;          // the GPIB the uPD7210 is on
	ieee488_device *m_link;         // GPIB of another K804, through a cable
	int m_drq;
};


// device type definition
DECLARE_DEVICE_TYPE(DMV_K804, dmv_k804_device)

#endif // MAME_BUS_DMV_K804_H

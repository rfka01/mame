// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    DEC Rainbow 100 bundle option connectors (J4 and J5)

***************************************************************************/

#ifndef MAME_BUS_RAINBOW100_BUNDLE_H
#define MAME_BUS_RAINBOW100_BUNDLE_H

#pragma once


class device_rainbow_bundle_interface;


// ======================> rainbow_bundle_slot_device

class rainbow_bundle_slot_device : public device_t,
								   public device_single_card_slot_interface<device_rainbow_bundle_interface>
{
public:
	template <typename T>
	rainbow_bundle_slot_device(machine_config const &mconfig, char const *tag, device_t *owner, T &&opts, char const *dflt)
		: rainbow_bundle_slot_device(mconfig, tag, owner, u32(0))
	{
		set_options(std::forward<T>(opts), dflt, false);
	}
	rainbow_bundle_slot_device(machine_config const &mconfig, char const *tag, device_t *owner, u32 clock);

	// memory space of the 8088, for the cards with access to the shared memory
	template <typename T> void set_memspace(T &&tag, int spacenum) { m_space.set_tag(std::forward<T>(tag), spacenum); }

	// to the system module
	auto irq_callback() { return m_irq_cb.bind(); } // BDL INT L
	auto dmac_irq_callback() { return m_dmac_irq_cb.bind(); } // DMAC INT L

	// not on the connector: pulsed when the card accesses its disk drive
	auto activity_callback() { return m_activity_cb.bind(); }

	// true if the card grounds BDL PRES L
	bool present() const;

	// BDL SEL 1 L, ports 20h to 2Fh
	u8 sel1_r(offs_t offset);
	void sel1_w(offs_t offset, u8 data);

	// BDL SEL 2 L, ports 60h to 6Fh
	u8 sel2_r(offs_t offset);
	void sel2_w(offs_t offset, u8 data);

protected:
	virtual void device_start() override ATTR_COLD;

private:
	friend class device_rainbow_bundle_interface;

	required_address_space m_space;
	devcb_write_line m_irq_cb;
	devcb_write_line m_dmac_irq_cb;
	devcb_write_line m_activity_cb;

	device_rainbow_bundle_interface *m_card;
};


// ======================> device_rainbow_bundle_interface

class device_rainbow_bundle_interface : public device_interface
{
public:
	virtual bool present() const { return true; }
	virtual u8 sel1_r(offs_t offset) { return 0xff; }
	virtual void sel1_w(offs_t offset, u8 data) { }
	virtual u8 sel2_r(offs_t offset) { return 0xff; }
	virtual void sel2_w(offs_t offset, u8 data) { }

protected:
	device_rainbow_bundle_interface(machine_config const &mconfig, device_t &device);

	required_address_space const &memspace() const { return m_slot->m_space; }

	void irq_w(int state) { m_slot->m_irq_cb(state); }
	void dmac_irq_w(int state) { m_slot->m_dmac_irq_cb(state); }
	void activity_w(int state) { m_slot->m_activity_cb(state); }

private:
	rainbow_bundle_slot_device *const m_slot;
};


DECLARE_DEVICE_TYPE(RAINBOW_BUNDLE_SLOT, rainbow_bundle_slot_device)

void rainbow_bundle_cards(device_slot_interface &device);

#endif // MAME_BUS_RAINBOW100_BUNDLE_H

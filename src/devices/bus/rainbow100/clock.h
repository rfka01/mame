// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    DEC Rainbow 100 memory sockets used by clock add-ons

***************************************************************************/

#ifndef MAME_BUS_RAINBOW100_CLOCK_H
#define MAME_BUS_RAINBOW100_CLOCK_H

#pragma once


class device_rainbow_clock_interface;


// ======================> rainbow_clock_slot_device

class rainbow_clock_slot_device : public device_t,
								  public device_single_card_slot_interface<device_rainbow_clock_interface>
{
public:
	template <typename T>
	rainbow_clock_slot_device(machine_config const &mconfig, char const *tag, device_t *owner, T &&opts, char const *dflt)
		: rainbow_clock_slot_device(mconfig, tag, owner, u32(0))
	{
		set_options(std::forward<T>(opts), dflt, false);
	}
	rainbow_clock_slot_device(machine_config const &mconfig, char const *tag, device_t *owner, u32 clock);

	bool present() const { return m_card != nullptr; }

	// data is what the original chip puts on the bus
	u8 read(offs_t offset, u8 data);

	// returns true if the original chip is selected, too
	bool write(offs_t offset, u8 data);

protected:
	virtual void device_start() override ATTR_COLD;

private:
	device_rainbow_clock_interface *m_card;
};


// ======================> device_rainbow_clock_interface

class device_rainbow_clock_interface : public device_interface
{
public:
	virtual u8 read(offs_t offset, u8 data) = 0;
	virtual bool write(offs_t offset, u8 data) { return true; }

protected:
	device_rainbow_clock_interface(machine_config const &mconfig, device_t &device);
};


DECLARE_DEVICE_TYPE(RAINBOW_CLOCK_SLOT, rainbow_clock_slot_device)

void rainbow100a_clock_cards(device_slot_interface &device);
void rainbow100b_clock_cards(device_slot_interface &device);

#endif // MAME_BUS_RAINBOW100_CLOCK_H

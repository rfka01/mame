// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    DEC Rainbow 100 memory sockets used by clock add-ons

    The Rainbow has no clock of its own.  Add-ons plug into the socket of a
    memory chip on the system module and carry that chip piggyback:

    PC100-A     NVRAM (X2212), ED000h
    PC100-B     upper firmware ROM, F8000h and FC000h

***************************************************************************/

#include "emu.h"
#include "clock.h"

#include "clikclok.h"


DEFINE_DEVICE_TYPE(RAINBOW_CLOCK_SLOT, rainbow_clock_slot_device, "rainbow_clock_slot", "DEC Rainbow 100 memory socket (clock add-on)")


rainbow_clock_slot_device::rainbow_clock_slot_device(machine_config const &mconfig, char const *tag, device_t *owner, u32 clock)
	: device_t(mconfig, RAINBOW_CLOCK_SLOT, tag, owner, clock)
	, device_single_card_slot_interface<device_rainbow_clock_interface>(mconfig, *this)
	, m_card(nullptr)
{
}

void rainbow_clock_slot_device::device_start()
{
	m_card = get_card_device();
}

u8 rainbow_clock_slot_device::read(offs_t offset, u8 data)
{
	return m_card ? m_card->read(offset, data) : data;
}

bool rainbow_clock_slot_device::write(offs_t offset, u8 data)
{
	return m_card ? m_card->write(offset, data) : true;
}


device_rainbow_clock_interface::device_rainbow_clock_interface(machine_config const &mconfig, device_t &device)
	: device_interface(device, "rainbowclock")
{
}


void rainbow100a_clock_cards(device_slot_interface &device)
{
	device.option_add("clikclok", RAINBOW_CLIKCLOK_A);
}

void rainbow100b_clock_cards(device_slot_interface &device)
{
	device.option_add("clikclok", RAINBOW_CLIKCLOK_B);
}

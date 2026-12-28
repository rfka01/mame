// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    DEC Rainbow 100 memory option connector (J6) and 8088 socket

    J6 takes the memory extension.  Its size is set with the -ram option of
    MAME, so plain memory cards are not listed here.

    A PC100-A only takes the PC100-A memory cards (64K or 192K) directly.  A
    PC100-B memory card needs the memory adapter, with or without 8087.

    The Univation board gets its option select signal from a clip on the
    system module, it is not part of J6.

***************************************************************************/

#include "emu.h"
#include "memopt.h"

#include "npu8087.h"
#include "univation.h"


DEFINE_DEVICE_TYPE(RAINBOW_MEMOPT_SLOT, rainbow_memopt_slot_device, "rainbow_memopt_slot", "DEC Rainbow 100 memory option connector")


rainbow_memopt_slot_device::rainbow_memopt_slot_device(machine_config const &mconfig, char const *tag, device_t *owner, u32 clock)
	: device_t(mconfig, RAINBOW_MEMOPT_SLOT, tag, owner, clock)
	, device_single_card_slot_interface<device_rainbow_memopt_interface>(mconfig, *this)
	, m_space(*this, finder_base::DUMMY_TAG, -1, 8)
	, m_nmi_cb(*this)
	, m_ready_cb(*this)
	, m_card(nullptr)
{
}

void rainbow_memopt_slot_device::device_start()
{
	m_card = get_card_device();
}

void rainbow_memopt_slot_device::esc_opcode_w(u32 data)
{
	if (m_card)
		m_card->esc_opcode_w(data);
}

void rainbow_memopt_slot_device::esc_data_w(u32 data)
{
	if (m_card)
		m_card->esc_data_w(data);
}

u8 rainbow_memopt_slot_device::sel4_r(offs_t offset)
{
	return m_card ? m_card->sel4_r(offset) : 0xff;
}

void rainbow_memopt_slot_device::sel4_w(offs_t offset, u8 data)
{
	if (m_card)
		m_card->sel4_w(offset, data);
}


device_rainbow_memopt_interface::device_rainbow_memopt_interface(machine_config const &mconfig, device_t &device)
	: device_interface(device, "rainbowmemopt")
	, m_slot(dynamic_cast<rainbow_memopt_slot_device *>(device.owner()))
{
}


void rainbow_memopt_cards(device_slot_interface &device)
{
	device.option_add("8087", RAINBOW_NPU8087);
	device.option_add("adapter", RAINBOW_MEMORY_ADAPTER);
	device.option_add("univation", RAINBOW_UNIVATION);
}

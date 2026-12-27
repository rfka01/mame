// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    DEC Rainbow 100 color/graphics option connector (J7)

    40-pin header on the system module, signals from table 3-35 of the
    Rainbow Technical Manual Addendum (EK-RB100-TM):

     1  A3 H                 2  INIT L
     3  BAD0 H               4  GRAPHIC SEL L (ports 50h-5Fh)
     5  BAD1 H               6  BRD88 H
     7  BAD2 H               8  BWR88 H
     9  BAD3 H              10  +5 V
    11  BAD4 H              12  +5 V
    13  BAD5 H              14  +5 V
    15  BAD6 H              16  +5 V
    17  BAD7 H              18  GND
    19  A0 H                20  GND
    21  A1 H                22  GND
    23  A2 H                24  GND
    25  RED                 26  GND
    27  GREEN               28  GND
    29  BLUE                30  +12 V
    31  GRF VID 1 H         32  +12 V
    33  GRF VID 2 H         34  GRF VID 3 H
    35  GRF BLANK L         36  GRF VID 4 H
    37  GRF SYNC L          38  GRF INTR L
    39  GRAPHICS PRES L     40  VERT BLANK L

    RED, GREEN and BLUE go straight to the video connector (J3).  The four
    GRF VID lines feed the monochrome DAC on the system module; port 0Ah
    bit 2 selects between that DAC and the text video (DC011/DC012).
    The PC100-A system module uses GRF VID 1 and 2 only.

***************************************************************************/

#include "emu.h"
#include "graphics.h"

#include "pc100gfx.h"


DEFINE_DEVICE_TYPE(RAINBOW_GRAPHICS_SLOT, rainbow_graphics_slot_device, "rainbow_graphics_slot", "DEC Rainbow 100 color/graphics option connector")


//**************************************************************************
//  SLOT
//**************************************************************************

rainbow_graphics_slot_device::rainbow_graphics_slot_device(machine_config const &mconfig, char const *tag, device_t *owner, u32 clock)
	: device_t(mconfig, RAINBOW_GRAPHICS_SLOT, tag, owner, clock)
	, device_single_card_slot_interface<device_rainbow_graphics_interface>(mconfig, *this)
	, m_irq_cb(*this)
	, m_monitor_config_cb(*this, MONITOR_AUTODETECT)
	, m_mono_type_cb(*this, 1)
	, m_card(nullptr)
	, m_mono_2bit(false)
{
}

void rainbow_graphics_slot_device::device_start()
{
	m_card = get_card_device();
}

u8 rainbow_graphics_slot_device::read(offs_t offset)
{
	return m_card ? m_card->read(offset) : 0xff;
}

void rainbow_graphics_slot_device::write(offs_t offset, u8 data)
{
	if (m_card)
		m_card->write(offset, data);
}

void rainbow_graphics_slot_device::graph_en_w(int state)
{
	if (m_card)
		m_card->graph_en_w(state);
}

u8 rainbow_graphics_slot_device::monitor() const
{
	return m_card ? m_card->monitor() : u8(MONITOR_COLOR);
}


//**************************************************************************
//  CARD INTERFACE
//**************************************************************************

device_rainbow_graphics_interface::device_rainbow_graphics_interface(machine_config const &mconfig, device_t &device)
	: device_interface(device, "rainbowgfx")
	, m_slot(dynamic_cast<rainbow_graphics_slot_device *>(device.owner()))
{
}


//**************************************************************************
//  CARDS
//**************************************************************************

void rainbow_graphics_cards(device_slot_interface &device)
{
	device.option_add("color", PC100_GRAPHICS);
}

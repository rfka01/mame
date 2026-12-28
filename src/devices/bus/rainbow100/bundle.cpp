// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    DEC Rainbow 100 bundle option connectors (J4 and J5)

    Two 40-pin headers on the system module that take either the hard disk
    controller or the extended communications option.  Both cards use both
    headers, so there is only one slot.  Signals from tables 3-32 and 3-33 of
    the Rainbow Technical Manual Addendum (EK-RB100-TM); those marked with *
    are not used by the hard disk controller:

    J4   1        INIT L            5  * DMAC INT L
         2      * -12 V             7  * BDL SEL 1 L (ports 20h-2Fh)
         3        BDL PRES L        9  * BDL REQ L
         4, 8     +12 V            11  * BDL SEL 3 L (ports 30h-3Fh)
        12, 16    +5 V             13  * BDL SEL 4 L (ports 70h-7Fh)
        18-28     GND (even)       25  * BDL ACK L
        23        BDL INT L        27  * 2.5 MHz
        33        BWR 88 H         29  * 05A H
        35        BRD 88 H         31  * 05C L
                                   40  * NONSHRCYC H

    J5   1-15     BAD 0-7 H (odd)   2-16  * SHD 0-7 (even)
        17-23     A 0-3 H (odd)    18-32  * SHMA 0-7 (even)
        25        BDL SEL 2 L      34     * SHRAM 0 RAS L
                  (ports 60h-6Fh)  36     * SHRAM CAS L
        27, 31    +5 V             38     * BDL SH WR L
        33, 35, 37 GND             39     * SHRAM 1 RAS L

    Neither card uses BDL SEL 3 L and BDL SEL 4 L, so they are not emulated.
    A card with access to the shared memory uses the memory space of the 8088
    instead of the signals; the arbiter is not emulated.

***************************************************************************/

#include "emu.h"
#include "bundle.h"

#include "corvus.h"
#include "extcomm.h"
#include "rd51.h"


DEFINE_DEVICE_TYPE(RAINBOW_BUNDLE_SLOT, rainbow_bundle_slot_device, "rainbow_bundle_slot", "DEC Rainbow 100 bundle option connectors")


//**************************************************************************
//  SLOT
//**************************************************************************

rainbow_bundle_slot_device::rainbow_bundle_slot_device(machine_config const &mconfig, char const *tag, device_t *owner, u32 clock)
	: device_t(mconfig, RAINBOW_BUNDLE_SLOT, tag, owner, clock)
	, device_single_card_slot_interface<device_rainbow_bundle_interface>(mconfig, *this)
	, m_space(*this, finder_base::DUMMY_TAG, -1, 8)
	, m_irq_cb(*this)
	, m_dmac_irq_cb(*this)
	, m_activity_cb(*this)
	, m_card(nullptr)
{
}

void rainbow_bundle_slot_device::device_start()
{
	m_card = get_card_device();
}

bool rainbow_bundle_slot_device::present() const
{
	return m_card && m_card->present();
}

u8 rainbow_bundle_slot_device::sel1_r(offs_t offset)
{
	return m_card ? m_card->sel1_r(offset) : 0xff;
}

void rainbow_bundle_slot_device::sel1_w(offs_t offset, u8 data)
{
	if (m_card)
		m_card->sel1_w(offset, data);
}

u8 rainbow_bundle_slot_device::sel2_r(offs_t offset)
{
	return m_card ? m_card->sel2_r(offset) : 0xff;
}

void rainbow_bundle_slot_device::sel2_w(offs_t offset, u8 data)
{
	if (m_card)
		m_card->sel2_w(offset, data);
}


//**************************************************************************
//  CARD INTERFACE
//**************************************************************************

device_rainbow_bundle_interface::device_rainbow_bundle_interface(machine_config const &mconfig, device_t &device)
	: device_interface(device, "rainbowbdl")
	, m_slot(dynamic_cast<rainbow_bundle_slot_device *>(device.owner()))
{
}


//**************************************************************************
//  CARDS
//**************************************************************************

void rainbow_bundle_cards(device_slot_interface &device)
{
	device.option_add("corvus", RAINBOW_CORVUS);
	device.option_add("extcomm", PC1XX_BB);
	device.option_add("rd51", PC100_RD51);
}

// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    K804 IEEE-488 interface (C3273-K804)

    NCR documentation: Functional Specification FS 017-0005179 Rev. A,
    "K804 IEEE-488 IF" (preliminary), with appendix A (installation) and
    schematic 017-0032641 ("SCHEM. IEEE 488 INTERF. K804", assembly
    017-0032640-A).

    Board:
    - A6   NEC uPD7210 GPIB controller, CLOCK from a 6 MHz oscillator (X1)
    - A4   SN75161A and A5 SN75160A bus transceivers, driven by T/R1-T/R3
    - B2   74LS251 selects one of IFSEL0/-IFSEL4/ after switches S1-2..4
           (IFS1, IFS2, IFS4); S1-1 ("A") is compared with BA3 by a 74LS86,
           so the card takes eight ports, x0-x7 or x8-xF.  RS0-RS2 are
           BA0-BA2.
    - DMA: DRQ goes to DRQ0 (c29) or DRQ1 (a29), DACK0/ (c30) or DACK1/
           (a30) to the uPD7210's DACK/.  Channel 0 is the default; the
           board takes channel 1 "by inserting a wire and cutting the
           channel 0 selection" (S2 on the schematic).
    - The INT output only reaches INT/ (c31) through a 74LS125 enabled by
      AUTO/ (2nd generation bus with AUTOCONFIG).  On the DM-V's 1st
      generation bus the interrupt is "permanently disabled" and PERC/
      (a2) is tied to ground.
    - 2nd generation only, not emulated: IDSEL/ (c11) reads the ID 15h
      and the interrupt flag (BD7) through a 74LS244 (B7, jumpers J1/J2).
      On the photographed board (label "IEEE-488 I/F, KIT 3273-K804-V001,
      603-6091287"; NEC D7210C, 6.000000 MHz oscillator) B7 is empty.

    IF selection switch S1 ("4 2 1 A", ON = closed), from appendix A:

        IFSEL  4 2 1 A  ports       IFSEL  4 2 1 A  ports
        0A     o o o x  60-67       2B     o x o o  38-3F (default)
        0B     o o o o  68-6F       3A     o x x x  B0-B7
        1A     o o x x  70-77       3B     o x x o  B8-BF
        1B     o o x o  78-7F       4A     x o o x  C0-C7
        2A     o x o x  30-37       4B     x o o o  C8-CF

    GPIB: the cards share the DM-V's IEEE-488 bus (":ieee_bus"), so two
    K804 in one machine are connected by their cables, as NCR's
    diagnostic V1K804 expects ("Unit Under Test" and "Device Simulation
    Adapter", the latter on IFSEL 2A).

    NCR's diagnostic V1K804 (Version 001, menu item 8 on the DMV
    diagnostic diskette) with UUT on 2B and DSA on 2A: phases 1 (DM V
    bus), 2 (init), 3 (send, also by DMA), 5 (parallel poll), 6 (serial
    poll) and 7 (REN, DEC, EOI) pass.  Phase 4 (receive) fails at its
    last check: it sets 8237 channel 0 to six transfers, has the DSA send
    a single byte, then wants the channel 0 TC bit in the 8237 status
    with a current count that has not run out.  That is what an external
    EOP/ (bus pin a11) leaves behind, but nothing drives EOP/: not the
    K804, and on the controller board (System Technical Manual, appendix
    A) EOP/ only has a 10k pull-up and is read together with DACK3/ for
    the floppy controller's TC flip-flop (A5).  With the hardware as
    documented the check cannot pass; the emulation follows the hardware.

***************************************************************************/

#include "emu.h"
#include "k804.h"


static INPUT_PORTS_START( dmv_k804 )
	PORT_START("DSW")
	PORT_DIPNAME( 0x0f, 0x05, "K804 IFSEL (S1 4 2 1 A)" )
	PORT_DIPSETTING( 0x00, "0A: 60-67 (o o o x)" )
	PORT_DIPSETTING( 0x01, "0B: 68-6F (o o o o)" )
	PORT_DIPSETTING( 0x02, "1A: 70-77 (o o x x)" )
	PORT_DIPSETTING( 0x03, "1B: 78-7F (o o x o)" )
	PORT_DIPSETTING( 0x04, "2A: 30-37 (o x o x)" )
	PORT_DIPSETTING( 0x05, "2B: 38-3F (o x o o)" )
	PORT_DIPSETTING( 0x06, "3A: B0-B7 (o x x x)" )
	PORT_DIPSETTING( 0x07, "3B: B8-BF (o x x o)" )
	PORT_DIPSETTING( 0x08, "4A: C0-C7 (x o o x)" )
	PORT_DIPSETTING( 0x09, "4B: C8-CF (x o o o)" )

	PORT_START("CONFIG")
	PORT_CONFNAME( 0x01, 0x00, "K804 DMA channel (S2)" )
	PORT_CONFSETTING( 0x00, "0 (DRQ0/DACK0)" )
	PORT_CONFSETTING( 0x01, "1 (DRQ1/DACK1)" )
INPUT_PORTS_END


DEFINE_DEVICE_TYPE(DMV_K804, dmv_k804_device, "dmv_k804", "K804 IEEE-488 Interface")


dmv_k804_device::dmv_k804_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock)
	: device_t(mconfig, DMV_K804, tag, owner, clock)
	, device_dmvslot_interface(mconfig, *this)
	, device_ieee488_interface(mconfig, *this)
	, m_gpib(*this, "upd7210")
	, m_ieee(*this, ":" IEEE488_TAG)
	, m_dsw(*this, "DSW")
	, m_config(*this, "CONFIG")
	, m_drq(0)
{
}

void dmv_k804_device::device_start()
{
	if (!m_ieee->started())
		throw device_missing_dependencies();

	// the card hangs on the DM-V's GPIB like a device in an IEEE-488 slot
	m_ieee->add_device(nullptr, this);

	save_item(NAME(m_drq));
}

void dmv_k804_device::device_reset()
{
	// PERC/ (a2) is grounded on the board
	out_irq(CLEAR_LINE);
}

ioport_constructor dmv_k804_device::device_input_ports() const
{
	return INPUT_PORTS_NAME( dmv_k804 );
}

void dmv_k804_device::device_add_mconfig(machine_config &config)
{
	UPD7210(config, m_gpib, 6_MHz_XTAL);
	m_gpib->dio_read_cb().set([this] () { return m_ieee->dio_r(); });
	m_gpib->dio_write_cb().set([this] (uint8_t data) { m_ieee->dio_w(this, data); });
	m_gpib->eoi_write_cb().set([this] (int state) { m_ieee->eoi_w(this, state); });
	m_gpib->dav_write_cb().set([this] (int state) { m_ieee->dav_w(this, state); });
	m_gpib->nrfd_write_cb().set([this] (int state) { m_ieee->nrfd_w(this, state); });
	m_gpib->ndac_write_cb().set([this] (int state) { m_ieee->ndac_w(this, state); });
	m_gpib->ifc_write_cb().set([this] (int state) { m_ieee->ifc_w(this, state); });
	m_gpib->srq_write_cb().set([this] (int state) { m_ieee->srq_w(this, state); });
	m_gpib->atn_write_cb().set([this] (int state) { m_ieee->atn_w(this, state); });
	m_gpib->ren_write_cb().set([this] (int state) { m_ieee->ren_w(this, state); });
	m_gpib->drq_write_cb().set(FUNC(dmv_k804_device::drq_w));
}

bool dmv_k804_device::selected(int ifsel, offs_t offset) const
{
	uint8_t const dsw = m_dsw->read() & 0x0f;
	return (dsw >> 1) == ifsel && BIT(offset, 3) == BIT(dsw, 0);
}

void dmv_k804_device::io_read(int ifsel, offs_t offset, uint8_t &data)
{
	if (selected(ifsel, offset))
		data = m_gpib->read(offset & 7);
}

void dmv_k804_device::io_write(int ifsel, offs_t offset, uint8_t data)
{
	if (selected(ifsel, offset))
		m_gpib->write(offset & 7, data);
}

void dmv_k804_device::drq_w(int state)
{
	if (state != m_drq)
	{
		m_drq = state;
		out_drq(dma_channel(), state);
	}
}

void dmv_k804_device::dack_read(int channel, uint8_t &data)
{
	if (channel == dma_channel())
		data = m_gpib->dack_r();
}

void dmv_k804_device::dack_write(int channel, uint8_t data)
{
	if (channel == dma_channel())
		m_gpib->dack_w(data);
}

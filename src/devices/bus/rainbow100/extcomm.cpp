// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    DEC PC1XX-BB extended communications option

    Two more serial ports for the Rainbow 100, and a DMA controller:
    - port A: RS-422, synchronous with external clocks (up to 880 kHz)
    - port B: RS-423, synchronous or asynchronous with modem control

    Main components: 7201 multiprotocol serial controller, 5 MHz 8237 DMA
    controller, baud rate generator.

    The board takes the place of the hard disk controller, so a Rainbow has
    either of them.  Start with -bundle extcomm; the ports are
    -bundle:extcomm:porta and -bundle:extcomm:portb.  MS-DOS 2.05 and later
    know port B as AUX2.  They do not support port A.

    The Programmer's Reference Guide (AA-V172A-TV and addendum AV-Y890A-TV)
    was not available.  NEWCOM1.DOC (in RBTECDOC.ZIP) only describes the BIOS
    functions of CP/M-86/80 for port B.  Known for certain:

    Port   Use                          Source
    20h    modem signals of port B      MS-DOS 2.05 BIOS listing (QV068-GZ)
    21h    baud rate of port B          MS-DOS 2.05 BIOS listing
    27h    reset (write anything)       EK-PC100-TM 3.4.2, boot ROM
    29h    data of port B               MS-DOS 2.05 BIOS listing
    2Ah    control/status of port A     MS-DOS 2.05 BIOS listing
    2Bh    control/status of port B     MS-DOS 2.05 BIOS listing
    60h-   DMA controller               EK-RB100-TM 3.5.4 (BDL SEL 2 L)
    6Fh

    Interrupts of the 8088 (vector addresses for the 100-A or DTR of the
    keyboard 8251 on): 7201 type 25h (BDL INT L), DMA type 23h (DMAC INT L).

    DMA reaches the first 64 KB of the 8088 memory: the shared RAM and the
    private 2 KB of the 8088, but no optional memory.

    Assumptions (no original software for DMA or port A was available to check
    them):
    - The registers of the DMA controller are at 60h-6Fh in the order of the
      8237.  EK-RB100-TM only says that BDL SEL 2 L selects this chip, and the
      older EK-PC100-TM assigns the signal to the 7201 instead.
    - 28h is the data register of port A.
    - The baud rate generator is a COM8116 with its usual crystal, the board
      gets no suitable clock from the system module.  The rate codes are the
      same as for the communications port (MS-DOS uses the same table).  The
      nibbles are assigned to transmitter and receiver as in port 06h.
    - Bits 4-7 of port 20h select the source of the clocks for port B.
      MS-DOS always sets all four for "internal clocking".
    - DMA channels 0 to 3 serve the receiver and transmitter of port A, then
      those of port B.  This is the order of the priorities in the 7201.
    - The DMA interrupt comes with the end of a block (EOP), and is cleared by
      reading the status of the DMA controller.  The boot ROM resets the whole
      board instead.
    - The modem signals of port A are those of the 7201.

    TODO:
    - The arbiter of the shared memory.  The transfers do not slow down the
      8088 and the Z80.

***************************************************************************/

#include "emu.h"
#include "extcomm.h"

#include "bus/rs232/rs232.h"
#include "machine/am9517a.h"
#include "machine/com8116.h"
#include "machine/z80sio.h"

#define LOG_REGS    (1U << 1)

#define VERBOSE (0)
#include "logmacro.h"

#define LOGREGS(...)    LOGMASKED(LOG_REGS, __VA_ARGS__)


namespace {

class pc1xx_bb_device : public device_t, public device_rainbow_bundle_interface
{
public:
	pc1xx_bb_device(machine_config const &mconfig, char const *tag, device_t *owner, u32 clock);

	// device_rainbow_bundle_interface implementation
	virtual u8 sel1_r(offs_t offset) override;
	virtual void sel1_w(offs_t offset, u8 data) override;
	virtual u8 sel2_r(offs_t offset) override;
	virtual void sel2_w(offs_t offset, u8 data) override;

protected:
	// device_t implementation
	virtual void device_start() override ATTR_COLD;
	virtual void device_reset() override ATTR_COLD;
	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD;

private:
	u8 modem_r();
	void modem_w(u8 data);
	void baud_w(u8 data);

	bool internal_clock() const { return (m_modem & 0xf0) == 0xf0; }

	void eop_w(int state);

	required_device<upd7201_device> m_mpsc;
	required_device<am9517a_device> m_dmac;
	required_device<com8116_device> m_brg;
	required_device<rs232_port_device> m_porta;
	required_device<rs232_port_device> m_portb;

	u8 m_modem;
};

pc1xx_bb_device::pc1xx_bb_device(machine_config const &mconfig, char const *tag, device_t *owner, u32 clock)
	: device_t(mconfig, PC1XX_BB, tag, owner, clock)
	, device_rainbow_bundle_interface(mconfig, *this)
	, m_mpsc(*this, "mpsc")
	, m_dmac(*this, "dmac")
	, m_brg(*this, "brg")
	, m_porta(*this, "porta")
	, m_portb(*this, "portb")
	, m_modem(0xff)
{
}

void pc1xx_bb_device::device_start()
{
	save_item(NAME(m_modem));
}

void pc1xx_bb_device::device_reset()
{
	modem_w(0xff);
	dmac_irq_w(CLEAR_LINE);
}

u8 pc1xx_bb_device::sel1_r(offs_t offset)
{
	switch (offset)
	{
	case 0x0:
		return modem_r();

	case 0x8: case 0x9: case 0xa: case 0xb:
		return m_mpsc->cd_ba_r(offset & 3);

	default:
		if (!machine().side_effects_disabled())
			logerror("%s: read from unknown port %02X\n", machine().describe_context(), 0x20 + offset);
		return 0xff;
	}
}

void pc1xx_bb_device::sel1_w(offs_t offset, u8 data)
{
	switch (offset)
	{
	case 0x0:
		LOGREGS("%s: modem signals %02X\n", machine().describe_context(), data);
		modem_w(data);
		break;

	case 0x1:
		LOGREGS("%s: baud rate %02X\n", machine().describe_context(), data);
		baud_w(data);
		break;

	case 0x7:
		LOGREGS("%s: reset\n", machine().describe_context());
		m_mpsc->reset();
		m_dmac->reset();
		device_reset(); // but not the devices at the ports
		break;

	case 0x8: case 0x9: case 0xa: case 0xb:
		m_mpsc->cd_ba_w(offset & 3, data);
		break;

	default:
		logerror("%s: %02X to unknown port %02X\n", machine().describe_context(), data, 0x20 + offset);
		break;
	}
}

u8 pc1xx_bb_device::sel2_r(offs_t offset)
{
	if (offset == 0x8 && !machine().side_effects_disabled())
		dmac_irq_w(CLEAR_LINE);

	return m_dmac->read(offset);
}

void pc1xx_bb_device::sel2_w(offs_t offset, u8 data)
{
	LOGREGS("%s: DMA register %X = %02X\n", machine().describe_context(), offset, data);
	m_dmac->write(offset, data);
}

/*  Modem signals of port B (20h), read; 0 = on

    4    Received line signal detector (RLSD)
    3    Clear to send (CTS)
    2    Data set ready (DSR)
    1    Secondary received line signal detector (SRLSD) or speed indicator
    0    Ring indicator (RI)
*/
u8 pc1xx_bb_device::modem_r()
{
	return 0xe0 |
			(m_portb->dcd_r() ? 0x10 : 0x00) |
			(m_portb->cts_r() ? 0x08 : 0x00) |
			(m_portb->dsr_r() ? 0x04 : 0x00) |
			(m_portb->si_r() ? 0x02 : 0x00) |
			(m_portb->ri_r() ? 0x01 : 0x00);
}

/*  Modem signals of port B (20h), write; 0 = on

    7-4  All 1: clocks from the baud rate generator
    3    Request to send (RTS)
    2    Data terminal ready (DTR)
    1    Secondary request to send (SRTS), not emulated
    0    Speed select
*/
void pc1xx_bb_device::modem_w(u8 data)
{
	m_modem = data;

	m_portb->write_rts(BIT(data, 3));
	m_portb->write_dtr(BIT(data, 2));
	m_portb->write_spds(BIT(data, 0));
}

void pc1xx_bb_device::baud_w(u8 data)
{
	m_brg->str_w(data & 0x0f);
	m_brg->stt_w(data >> 4);
}

void pc1xx_bb_device::eop_w(int state)
{
	if (state)
		dmac_irq_w(ASSERT_LINE);
}

void pc1xx_bb_device::device_add_mconfig(machine_config &config)
{
	// both clocks come from the system module
	UPD7201(config, m_mpsc, 24.0734_MHz_XTAL / 5 / 2); // nominally 2.5 MHz
	m_mpsc->out_int_callback().set([this] (int state) { irq_w(state); });
	m_mpsc->out_txda_callback().set(m_porta, FUNC(rs232_port_device::write_txd));
	m_mpsc->out_rtsa_callback().set(m_porta, FUNC(rs232_port_device::write_rts));
	m_mpsc->out_dtra_callback().set(m_porta, FUNC(rs232_port_device::write_dtr));
	m_mpsc->out_txdb_callback().set(m_portb, FUNC(rs232_port_device::write_txd));
	m_mpsc->out_rxdrqa_callback().set(m_dmac, FUNC(am9517a_device::dreq0_w));
	m_mpsc->out_txdrqa_callback().set(m_dmac, FUNC(am9517a_device::dreq1_w));
	m_mpsc->out_rxdrqb_callback().set(m_dmac, FUNC(am9517a_device::dreq2_w));
	m_mpsc->out_txdrqb_callback().set(m_dmac, FUNC(am9517a_device::dreq3_w));

	AM9517A(config, m_dmac, 24.0734_MHz_XTAL / 5); // nominally 5 MHz
	m_dmac->out_hreq_callback().set(m_dmac, FUNC(am9517a_device::hack_w));
	m_dmac->out_eop_callback().set(FUNC(pc1xx_bb_device::eop_w));
	m_dmac->in_memr_callback().set([this] (offs_t offset) { return memspace()->read_byte(offset & 0xffff); });
	m_dmac->out_memw_callback().set([this] (offs_t offset, u8 data) { memspace()->write_byte(offset & 0xffff, data); });
	m_dmac->in_ior_callback<0>().set(m_mpsc, FUNC(upd7201_device::da_r));
	m_dmac->out_iow_callback<1>().set(m_mpsc, FUNC(upd7201_device::da_w));
	m_dmac->in_ior_callback<2>().set(m_mpsc, FUNC(upd7201_device::db_r));
	m_dmac->out_iow_callback<3>().set(m_mpsc, FUNC(upd7201_device::db_w));

	COM8116(config, m_brg, 5.0688_MHz_XTAL);
	m_brg->fr_handler().set([this] (int state) { if (internal_clock()) m_mpsc->rxcb_w(state); });
	m_brg->ft_handler().set([this] (int state) { if (internal_clock()) m_mpsc->txcb_w(state); });

	RS232_PORT(config, m_porta, default_rs232_devices, nullptr); // actually RS-422
	m_porta->rxd_handler().set(m_mpsc, FUNC(upd7201_device::rxa_w));
	m_porta->cts_handler().set(m_mpsc, FUNC(upd7201_device::ctsa_w));
	m_porta->dcd_handler().set(m_mpsc, FUNC(upd7201_device::dcda_w));
	m_porta->rxc_handler().set(m_mpsc, FUNC(upd7201_device::rxca_w));
	m_porta->txc_handler().set(m_mpsc, FUNC(upd7201_device::txca_w));

	RS232_PORT(config, m_portb, default_rs232_devices, nullptr); // actually RS-423
	m_portb->rxd_handler().set(m_mpsc, FUNC(upd7201_device::rxb_w));
	m_portb->cts_handler().set(m_mpsc, FUNC(upd7201_device::ctsb_w));
	m_portb->dcd_handler().set(m_mpsc, FUNC(upd7201_device::dcdb_w));
	m_portb->rxc_handler().set([this] (int state) { if (!internal_clock()) m_mpsc->rxcb_w(state); });
	m_portb->txc_handler().set([this] (int state) { if (!internal_clock()) m_mpsc->txcb_w(state); });
}

} // anonymous namespace


DEFINE_DEVICE_TYPE_PRIVATE(PC1XX_BB, device_rainbow_bundle_interface, pc1xx_bb_device, "pc1xx_bb", "DEC PC1XX-BB extended communications option")

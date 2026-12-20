// license:BSD-3-Clause
// copyright-holders:rfka01
/**********************************************************************

    DTK PTI-227W Super I/O card

    Winbond W83757(A)F super I/O plus a W83758P I/O coupler (line
    drivers, game port timers, IDE buffers).

    Known boards (all with the same jumper layout as the user's guide,
    later ones add JP11/JP16/JP18):
    - PT1227W V2      W83757F,  FCC ID F825K4PTI227W, JP16, no JP11
    - UN 1075G 011088 W83757AF, FCC ID F825K4PTI227W, JP11, JP16
    - UN1075H 011093  W83757F,  FCC ID KDDPTI227W, JP11, JP16, JP18
    - PT1227W V3.2    W83757AF, FCC ID KDDPTI227W, JP11, JP16, JP18
    Emulated: a W83757AF board (UN 1075G / V3.2).

    W83757(A)F functions:
    - 765A compatible FDC, 24 MHz, 2 drives
    - 2x 16450 compatible UARTs
    - parallel port (CR3 bit 7 selects output only on the 'AF)
    - IDE decode (CS0/CS1, IRQ14)
    - game port decode (GMRD#/GMWR#, the timers are in the W83758P)

    The W83757AF adds configuration registers:
    write 0x89 to 0x250 to unlock, 0x251 = index, 0x252 = data,
    any other value written to 0x250 locks them again.
    CR0: bit 0 IPD, 1 APD, 2-3 MOD0/1 (power down),
         bit 4 FDCS (1 = 3F0), bit 5 FDCE (1 = FDC disabled),
         bit 6 IDES (1 = 1F0), bit 7 IDEE (1 = IDE disabled)
    CR1: bits 0/2 UART A, bits 1/3 UART B, bits 4-5 LPT,
         bit 6 UPSA, bit 7 A/B exchange
    CR3: bit 7 printer output only (1) or bidirectional (0)

    Card jumpers (from the DTK user's guide V1.00 and the Micro House
    entry Q3/95, which agree on all functions; their JP6 pin numbering
    differs, so the settings are named by function):
    JP6   FDD/HDD straps: A/B change, FDD address, IDE enable,
          HDD address, FDC enable (they load CR0 at power on)
    JP9   COMA/COMB/LPT address straps (they load CR1 at power on)
    JP12  IRQ routing: COMA IRQ4/3/5, COMB IRQ3/4/5, LPT IRQ7/5
    J1/J2 IDE IOR/IOW path (buffered or direct), not emulated
    JP8   HDD LED
    JP11  "PRT DIR CTRL", printer direction (power-on CR3 bit 7)
    JP16  "GAME ENABLE"
    JP18  unknown (below JP9)
    JP1 IDE, JP2 game, JP3 COMA, JP4 COMB, JP5 FDD, JP15 printer

    TODO:
    - power down modes (IPD/APD/MOD0-1)
    - FDD A/B exchange
    - JP11 jumper positions vs. direction are a guess
    - JP18 function

**********************************************************************/

#include "emu.h"
#include "pti227w.h"

#include "bus/ata/atadev.h"
#include "bus/pc_joy/pc_joy.h"
#include "bus/rs232/hlemouse.h"
#include "bus/rs232/null_modem.h"
#include "bus/rs232/rs232.h"
#include "bus/rs232/terminal.h"
#include "imagedev/floppy.h"
#include "machine/idectrl.h"
#include "machine/ins8250.h"
#include "machine/pc_lpt.h"
#include "machine/upd765.h"

#include "formats/naslite_dsk.h"

#define LOG_MAP     (1U << 1)
#define LOG_CONFIG  (1U << 2)

#define VERBOSE (0)
#include "logmacro.h"

#define LOGMAP(...)     LOGMASKED(LOG_MAP, __VA_ARGS__)
#define LOGCONFIG(...)  LOGMASKED(LOG_CONFIG, __VA_ARGS__)


namespace {

class isa16_pti227w_device : public device_t, public device_isa16_card_interface
{
public:
	isa16_pti227w_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock);

	static void floppy_formats(format_registration &fr);

protected:
	virtual void device_start() override ATTR_COLD;
	virtual void device_reset() override ATTR_COLD;
	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD;
	virtual ioport_constructor device_input_ports() const override ATTR_COLD;

	virtual void remap(int space_id, offs_t start, offs_t end) override;

	virtual u8 dack_r(int line) override;
	virtual void dack_w(int line, u8 data) override;
	virtual void eop_w(int state) override;

private:
	enum : int
	{
		SRC_FDC = 0,
		SRC_UARTA,
		SRC_UARTB,
		SRC_LPT,
		SRC_IDE,
		SRC_COUNT
	};

	required_device<smc37c78_device> m_fdc;
	required_device_array<ns16450_device, 2> m_uart;
	required_device<pc_lpt_device> m_lpt;
	required_device<ide_controller_device> m_ide;
	required_device<pc_joy_device> m_joy;
	required_ioport m_straps;
	required_ioport m_jumpers;

	u8 m_cr[4];
	u8 m_index;
	bool m_unlocked;
	bool m_installed;

	int m_irq_state[SRC_COUNT];
	int m_irq_line[SRC_COUNT];

	std::vector<std::pair<offs_t, offs_t>> m_ranges;

	void install_range(offs_t start, offs_t end);
	void unmap_ranges();
	void update_mapping();

	bool fdc_enabled() const { return !BIT(m_cr[0], 5); }
	bool ide_enabled() const { return !BIT(m_cr[0], 7); }
	offs_t fdc_base() const { return BIT(m_cr[0], 4) ? 0x3f0 : 0x370; }
	offs_t ide_base() const { return BIT(m_cr[0], 6) ? 0x1f0 : 0x170; }
	offs_t uart_base(int which) const;
	offs_t lpt_base() const;

	void set_irq(int source, int state);
	void drive_irq(int line, int state);

	u8 config_r(offs_t offset);
	void config_w(offs_t offset, u8 data);

	u8 ide_alt_r();
	void ide_alt_w(u8 data);
	void ide_map(address_map &map) ATTR_COLD;
	void lpt_map(address_map &map) ATTR_COLD;
	void ide_alt_map(address_map &map) ATTR_COLD;

	void fdc_irq_w(int state) { set_irq(SRC_FDC, state); }
	void fdc_drq_w(int state);
	void uarta_irq_w(int state) { set_irq(SRC_UARTA, state); }
	void uartb_irq_w(int state) { set_irq(SRC_UARTB, state); }
	void lpt_irq_w(int state) { set_irq(SRC_LPT, state); }
	void ide_irq_w(int state) { set_irq(SRC_IDE, state); }
};


isa16_pti227w_device::isa16_pti227w_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock)
	: device_t(mconfig, ISA16_PTI227W, tag, owner, clock)
	, device_isa16_card_interface(mconfig, *this)
	, m_fdc(*this, "fdc")
	, m_uart(*this, "uart%u", 0U)
	, m_lpt(*this, "lpt")
	, m_ide(*this, "ide")
	, m_joy(*this, "joy")
	, m_straps(*this, "STRAPS")
	, m_jumpers(*this, "JUMPERS")
	, m_cr{ 0, 0, 0, 0 }
	, m_index(0)
	, m_unlocked(false)
	, m_installed(false)
{
	std::fill(std::begin(m_irq_state), std::end(m_irq_state), 0);
	std::fill(std::begin(m_irq_line), std::end(m_irq_line), 0);
}


/***************************************************************************
    CONFIGURATION
***************************************************************************/

static INPUT_PORTS_START( pti227w )
	// power-on strap jumpers, they set the initial CR0/CR1 values
	PORT_START("STRAPS")
	PORT_CONFNAME( 0x8000, 0x0000, "JP6-1: FDD A&B change mode" )
	PORT_CONFSETTING(      0x0000, "Normal" )
	PORT_CONFSETTING(      0x8000, "A&B change" )
	PORT_CONFNAME( 0x0010, 0x0010, "JP6-2: FDD address" )
	PORT_CONFSETTING(      0x0000, "370-377" )
	PORT_CONFSETTING(      0x0010, "3F0-3F7" )
	PORT_CONFNAME( 0x0080, 0x0000, "JP6-3: IDE bus (HDD)" )
	PORT_CONFSETTING(      0x0000, "Enabled" )
	PORT_CONFSETTING(      0x0080, "Disabled" )
	PORT_CONFNAME( 0x0040, 0x0040, "JP6-4: HDD address" )
	PORT_CONFSETTING(      0x0000, "170-177, 376-377" )
	PORT_CONFSETTING(      0x0040, "1F0-1F7, 3F6-3F7" )
	PORT_CONFNAME( 0x0020, 0x0000, "JP6-5: FDD controller" )
	PORT_CONFSETTING(      0x0000, "Enabled" )
	PORT_CONFSETTING(      0x0020, "Disabled" )
	// UART A: CR1 bits 0 (JP9-1) / 2 (JP9-2)
	PORT_CONFNAME( 0x0500, 0x0400, "JP9-1/2: Serial port I (COMA)" )
	PORT_CONFSETTING(      0x0000, "COM4 (2E8h)" )
	PORT_CONFSETTING(      0x0400, "COM1 (3F8h)" )
	PORT_CONFSETTING(      0x0100, "COM3 (3E8h)" )
	PORT_CONFSETTING(      0x0500, "Disabled" )
	// UART B: CR1 bits 1 (JP9-3) / 3 (JP9-4)
	PORT_CONFNAME( 0x0a00, 0x0800, "JP9-3/4: Serial port II (COMB)" )
	PORT_CONFSETTING(      0x0000, "COM3 (3E8h)" )
	PORT_CONFSETTING(      0x0800, "COM2 (2F8h)" )
	PORT_CONFSETTING(      0x0200, "COM4 (2E8h)" )
	PORT_CONFSETTING(      0x0a00, "Disabled" )
	// LPT: CR1 bits 5 (JP9-5) / 4 (JP9-6)
	PORT_CONFNAME( 0x3000, 0x2000, "JP9-5/6: Parallel port" )
	PORT_CONFSETTING(      0x0000, "LPT3 (3BCh)" )
	PORT_CONFSETTING(      0x1000, "LPT2 (278h)" )
	PORT_CONFSETTING(      0x2000, "LPT1 (378h)" )
	PORT_CONFSETTING(      0x3000, "Disabled" )

	PORT_START("JUMPERS")
	PORT_CONFNAME( 0x03, 0x00, "JP12-1/2/3: Serial port I IRQ" )
	PORT_CONFSETTING(    0x00, "IRQ4" )
	PORT_CONFSETTING(    0x01, "IRQ3" )
	PORT_CONFSETTING(    0x02, "IRQ5" )
	PORT_CONFNAME( 0x0c, 0x00, "JP12-4/5/6: Serial port II IRQ" )
	PORT_CONFSETTING(    0x00, "IRQ3" )
	PORT_CONFSETTING(    0x04, "IRQ4" )
	PORT_CONFSETTING(    0x08, "IRQ5" )
	PORT_CONFNAME( 0x10, 0x00, "JP12-7/8: Parallel port IRQ" )
	PORT_CONFSETTING(    0x00, "IRQ7" )
	PORT_CONFSETTING(    0x10, "IRQ5" )
	PORT_CONFNAME( 0x80, 0x00, "JP11: Printer direction (PRT DIR CTRL)" )
	PORT_CONFSETTING(    0x00, "Bidirectional" )
	PORT_CONFSETTING(    0x80, "Output only" )
	PORT_CONFNAME( 0x40, 0x40, "JP16: Game port" )
	PORT_CONFSETTING(    0x40, "Enabled" )
	PORT_CONFSETTING(    0x00, "Disabled" )
INPUT_PORTS_END

ioport_constructor isa16_pti227w_device::device_input_ports() const
{
	return INPUT_PORTS_NAME( pti227w );
}

static void pti227w_floppies(device_slot_interface &device)
{
	device.option_add("35ed", FLOPPY_35_ED);
	device.option_add("525hd", FLOPPY_525_HD);
	device.option_add("35hd", FLOPPY_35_HD);
	device.option_add("525dd", FLOPPY_525_DD);
	device.option_add("35dd", FLOPPY_35_DD);
}

void isa16_pti227w_device::floppy_formats(format_registration &fr)
{
	fr.add_pc_formats();
	fr.add(FLOPPY_NASLITE_FORMAT);
}

static void pti227w_com(device_slot_interface &device)
{
	device.option_add("microsoft_mouse", MSFT_HLE_SERIAL_MOUSE);
	device.option_add("logitech_mouse",  LOGITECH_HLE_SERIAL_MOUSE);
	device.option_add("wheel_mouse",     WHEEL_HLE_SERIAL_MOUSE);
	device.option_add("msystems_mouse",  MSYSTEMS_HLE_SERIAL_MOUSE);
	device.option_add("rotatable_mouse", ROTATABLE_HLE_SERIAL_MOUSE);
	device.option_add("terminal",        SERIAL_TERMINAL);
	device.option_add("null_modem",      NULL_MODEM);
}

void isa16_pti227w_device::device_add_mconfig(machine_config &config)
{
	SMC37C78(config, m_fdc, XTAL(24'000'000));
	m_fdc->intrq_wr_callback().set(FUNC(isa16_pti227w_device::fdc_irq_w));
	m_fdc->drq_wr_callback().set(FUNC(isa16_pti227w_device::fdc_drq_w));
	FLOPPY_CONNECTOR(config, "fdc:0", pti227w_floppies, "35hd", isa16_pti227w_device::floppy_formats).enable_sound(true);
	FLOPPY_CONNECTOR(config, "fdc:1", pti227w_floppies, "525hd", isa16_pti227w_device::floppy_formats).enable_sound(true);

	static const char *const serport_tags[2] = { "serport0", "serport1" };
	for (int i = 0; i < 2; i++)
	{
		NS16450(config, m_uart[i], XTAL(1'843'200));
		m_uart[i]->out_tx_callback().set(serport_tags[i], FUNC(rs232_port_device::write_txd));
		m_uart[i]->out_dtr_callback().set(serport_tags[i], FUNC(rs232_port_device::write_dtr));
		m_uart[i]->out_rts_callback().set(serport_tags[i], FUNC(rs232_port_device::write_rts));

		rs232_port_device &serport(RS232_PORT(config, serport_tags[i], pti227w_com, i ? nullptr : "microsoft_mouse"));
		serport.rxd_handler().set(m_uart[i], FUNC(ins8250_uart_device::rx_w));
		serport.dcd_handler().set(m_uart[i], FUNC(ins8250_uart_device::dcd_w));
		serport.dsr_handler().set(m_uart[i], FUNC(ins8250_uart_device::dsr_w));
		serport.ri_handler().set(m_uart[i], FUNC(ins8250_uart_device::ri_w));
		serport.cts_handler().set(m_uart[i], FUNC(ins8250_uart_device::cts_w));
	}
	m_uart[0]->out_int_callback().set(FUNC(isa16_pti227w_device::uarta_irq_w));
	m_uart[1]->out_int_callback().set(FUNC(isa16_pti227w_device::uartb_irq_w));

	PC_LPT(config, m_lpt);
	m_lpt->irq_handler().set(FUNC(isa16_pti227w_device::lpt_irq_w));

	IDE_CONTROLLER(config, m_ide).options(ata_devices, "hdd", "cdrom", false);
	m_ide->irq_handler().set(FUNC(isa16_pti227w_device::ide_irq_w));

	PC_JOY(config, m_joy);
}


/***************************************************************************
    DEVICE
***************************************************************************/

void isa16_pti227w_device::device_start()
{
	set_isa_device();
	m_isa->set_dma_channel(2, this, true);

	save_item(NAME(m_cr));
	save_item(NAME(m_index));
	save_item(NAME(m_unlocked));
	save_item(NAME(m_irq_state));
	save_item(NAME(m_irq_line));
}

void isa16_pti227w_device::device_reset()
{
	// release anything still asserted from before the reset
	for (int i = 0; i < SRC_COUNT; i++)
	{
		if (m_irq_state[i] && m_irq_line[i])
			drive_irq(m_irq_line[i], CLEAR_LINE);
		m_irq_state[i] = 0;
	}

	const u16 straps = m_straps->read();
	const u8 jumpers = m_jumpers->read();

	m_cr[0] = straps & 0xf0;
	m_cr[1] = (straps >> 8) & 0xbf;
	m_cr[2] = 0;
	m_cr[3] = jumpers & 0x80;
	m_index = 0;
	m_unlocked = false;

	m_irq_line[SRC_FDC] = 6;
	static const int uarta_irqs[4] = { 4, 3, 5, 4 };
	static const int uartb_irqs[4] = { 3, 4, 5, 3 };
	m_irq_line[SRC_UARTA] = uarta_irqs[jumpers & 3];
	m_irq_line[SRC_UARTB] = uartb_irqs[(jumpers >> 2) & 3];
	m_irq_line[SRC_LPT] = BIT(jumpers, 4) ? 5 : 7;
	m_irq_line[SRC_IDE] = 14; // hardwired

	update_mapping();
}

void isa16_pti227w_device::remap(int space_id, offs_t start, offs_t end)
{
	// the bus asks to reinstall everything (e.g. after a chipset remap):
	// the previous handlers are already gone, don't unmap foreign ones
	if (space_id == AS_IO)
	{
		m_ranges.clear();
		m_installed = false;
		update_mapping();
	}
}

offs_t isa16_pti227w_device::uart_base(int which) const
{
	// same encoding as the W83787F: (bit 2+n, bit n)
	const u8 setting = (BIT(m_cr[1], 2 + which) << 1) | BIT(m_cr[1], which);
	if (setting == 3)
		return 0;
	static const offs_t ports[3] = { 0x2e8, 0x3e8, 0x3f8 };
	return ports[setting] ^ (which ? 0x100 : 0x000);
}

offs_t isa16_pti227w_device::lpt_base() const
{
	const u8 setting = (m_cr[1] >> 4) & 3;
	if (setting == 3)
		return 0;
	static const offs_t ports[3] = { 0x3bc, 0x278, 0x378 };
	return ports[setting];
}

void isa16_pti227w_device::install_range(offs_t start, offs_t end)
{
	m_ranges.emplace_back(start, end);
}

void isa16_pti227w_device::unmap_ranges()
{
	// park an open-bus handler instead of unmapping: on the 16-bit ISA I/O space an
	// unmap needs word-aligned bounds (377h/3F7h alone would throw), and widening
	// the range would take out a neighbour such as the motherboard's IDE at 376h
	for (auto const &r : m_ranges)
		m_isa->install_device(r.first, r.second,
				read8smo_delegate(*this, [] () { return u8(0xff); }, "open_bus_r"),
				write8smo_delegate(*this, [] (u8 data) { }, "open_bus_w"));
	m_ranges.clear();
}

void isa16_pti227w_device::update_mapping()
{
	if (m_installed)
		unmap_ranges();
	m_installed = true;

	if (fdc_enabled())
	{
		// the FDC only decodes base+2..5 and base+7, base+6 belongs to IDE
		const offs_t base = fdc_base();
		LOGMAP("FDC at %03x\n", base);
		m_isa->install_device(base, base + 7, *m_fdc, &smc37c78_device::map);
		install_range(base + 2, base + 5);
		install_range(base + 7, base + 7);
	}

	if (ide_enabled())
	{
		const offs_t base = ide_base();
		LOGMAP("IDE at %03x/%03x\n", base, base + 0x206);
		m_isa->install_device(base, base + 7, *this, &isa16_pti227w_device::ide_map);
		m_isa->install_device(base + 0x200, base + 0x207, *this, &isa16_pti227w_device::ide_alt_map);
		install_range(base, base + 7);
		install_range(base + 0x206, base + 0x206);
	}

	for (int i = 0; i < 2; i++)
	{
		const offs_t base = uart_base(i);
		if (base)
		{
			LOGMAP("UART %c at %03x\n", 'A' + i, base);
			m_isa->install_device(base, base + 7,
					read8sm_delegate(*m_uart[i], FUNC(ns16450_device::ins8250_r)),
					write8sm_delegate(*m_uart[i], FUNC(ns16450_device::ins8250_w)));
			install_range(base, base + 7);
		}
	}

	if (const offs_t base = lpt_base(); base)
	{
		LOGMAP("LPT at %03x\n", base);
		m_isa->install_device(base, base + 3, *this, &isa16_pti227w_device::lpt_map);
		install_range(base, base + 3);
	}

	if (BIT(m_jumpers->read(), 6))
	{
		m_isa->install_device(0x0200, 0x0207,
				read8smo_delegate(*m_joy, FUNC(pc_joy_device::joy_port_r)),
				write8smo_delegate(*m_joy, FUNC(pc_joy_device::joy_port_w)));
		install_range(0x0200, 0x0207);
	}

	// configuration registers (W83757AF only); they are not tracked
	// in m_ranges as they never move
	m_isa->install_device(0x0250, 0x0252,
			read8sm_delegate(*this, FUNC(isa16_pti227w_device::config_r)),
			write8sm_delegate(*this, FUNC(isa16_pti227w_device::config_w)));
}


/***************************************************************************
    CONFIGURATION REGISTERS
***************************************************************************/

u8 isa16_pti227w_device::config_r(offs_t offset)
{
	if (offset != 2 || !m_unlocked)
		return 0xff;

	return (m_index < 4) ? m_cr[m_index] : 0xff;
}

void isa16_pti227w_device::config_w(offs_t offset, u8 data)
{
	switch (offset)
	{
	case 0:
		m_unlocked = (data == 0x89);
		break;

	case 1:
		if (m_unlocked)
			m_index = data;
		break;

	case 2:
		if (!m_unlocked || m_index >= 4)
			break;

		LOGCONFIG("CR%d = %02x\n", m_index, data);
		if (m_cr[m_index] != data)
		{
			m_cr[m_index] = data;
			if (m_index < 2)
				update_mapping();
		}
		break;
	}
}


/***************************************************************************
    IDE
***************************************************************************/

u8 isa16_pti227w_device::ide_alt_r()
{
	return m_ide->read_cs1(6 / 2, 0xff);
}

void isa16_pti227w_device::ide_alt_w(u8 data)
{
	m_ide->write_cs1(6 / 2, data, 0xff);
}

void isa16_pti227w_device::ide_map(address_map &map)
{
	map(0x0, 0x7).rw(m_ide, FUNC(ide_controller_device::cs0_r), FUNC(ide_controller_device::cs0_w));
}

void isa16_pti227w_device::lpt_map(address_map &map)
{
	map(0x0, 0x0).rw(m_lpt, FUNC(pc_lpt_device::data_r), FUNC(pc_lpt_device::data_w));
	map(0x1, 0x1).r(m_lpt, FUNC(pc_lpt_device::status_r));
	map(0x2, 0x2).r(m_lpt, FUNC(pc_lpt_device::control_r));
	// CR3 bit 7 set: output only, the direction bit can't turn the port around
	map(0x2, 0x2).lw8(NAME([this] (u8 data) {
		m_lpt->control_w(BIT(m_cr[3], 7) ? (data & ~0x20) : data);
	}));
}

void isa16_pti227w_device::ide_alt_map(address_map &map)
{
	map(0x6, 0x6).rw(FUNC(isa16_pti227w_device::ide_alt_r), FUNC(isa16_pti227w_device::ide_alt_w));
}


/***************************************************************************
    INTERRUPTS / DMA
***************************************************************************/

void isa16_pti227w_device::drive_irq(int line, int state)
{
	switch (line)
	{
	case 3:  m_isa->irq3_w(state); break;
	case 4:  m_isa->irq4_w(state); break;
	case 5:  m_isa->irq5_w(state); break;
	case 6:  m_isa->irq6_w(state); break;
	case 7:  m_isa->irq7_w(state); break;
	case 14: m_isa->irq14_w(state); break;
	case 15: m_isa->irq15_w(state); break;
	}
}

void isa16_pti227w_device::set_irq(int source, int state)
{
	state = state ? ASSERT_LINE : CLEAR_LINE;

	bool enabled = true;
	switch (source)
	{
	case SRC_FDC:   enabled = fdc_enabled(); break;
	case SRC_UARTA: enabled = uart_base(0) != 0; break;
	case SRC_UARTB: enabled = uart_base(1) != 0; break;
	case SRC_LPT:   enabled = lpt_base() != 0; break;
	case SRC_IDE:   enabled = ide_enabled(); break;
	}

	// a disabled function drives nothing, but still allow a release
	if (!enabled && state == ASSERT_LINE)
		return;

	if (m_irq_state[source] != state)
	{
		m_irq_state[source] = state;
		drive_irq(m_irq_line[source], state);
	}
}

void isa16_pti227w_device::fdc_drq_w(int state)
{
	if (fdc_enabled())
		m_isa->drq2_w(state);
}

u8 isa16_pti227w_device::dack_r(int line)
{
	return (line == 2 && fdc_enabled()) ? m_fdc->dma_r() : 0xff;
}

void isa16_pti227w_device::dack_w(int line, u8 data)
{
	if (line == 2 && fdc_enabled())
		m_fdc->dma_w(data);
}

void isa16_pti227w_device::eop_w(int state)
{
	m_fdc->tc_w(state == ASSERT_LINE);
}

} // anonymous namespace

DEFINE_DEVICE_TYPE_PRIVATE(ISA16_PTI227W, device_isa16_card_interface, isa16_pti227w_device, "isa_pti227w", "DTK PTI-227W Super I/O card")

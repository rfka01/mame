// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    Realtek RTL8019AS based ISA Ethernet card

    The usual one chip NE2000 compatible Plug and Play card. Everything is
    configured by a 93C46:

    00-03  CONFIG1-CONFIG4
    04-09  Ethernet address
    0A-11  product ID (rest of the NE2000 PROM)
    12-1A  PnP serial identifier with checksum
    1B-7F  PnP resource data

    In Plug and Play mode the card is inactive until a PnP BIOS or operating
    system sets it up.  In jumperless mode it takes the I/O base and the
    interrupt from the EEPROM, which also works on boards without PnP
    support.  Realtek's RSET8019 for DOS selects the mode.

    TODO:
    - boot ROM
    - jumper mode (JP pin high)
    - the power down modes

***************************************************************************/

#include "emu.h"
#include "rtl8019as.h"

#include "multibyte.h"

//#define VERBOSE 1
#include "logmacro.h"


DEFINE_DEVICE_TYPE(ISA16_RTL8019AS, isa16_rtl8019as_device, "rtl8019as", "Realtek RTL8019AS PnP Ethernet Adapter")

// CONFIG1 bits 6-4 and 3-0
static constexpr u8 IRQ_LINES[8] = { 9, 3, 4, 5, 10, 11, 12, 15 };
static constexpr u16 IO_BASES[16] =
{
	0x300, 0x320, 0x340, 0x360, 0x200, 0x220, 0x240, 0x260,
	0x380, 0x3a0, 0x3c0, 0x3e0, 0x280, 0x2a0, 0x2c0, 0x2e0
};

// after the example in the RTL8019AS data sheet, without the optional boot ROM
static constexpr u8 PNP_RESOURCES[] =
{
	0x0a, 0x10, 0x10,                                   // PnP version 1.0, vendor version 1.0
	0x82, 0x22, 0x00,                                   // ANSI identifier string
	'R','E','A','L','T','E','K',' ','P','L','U','G',' ','&',' ','P','L','A','Y',' ',
	'E','T','H','E','R','N','E','T',' ','C','A','R','D', 0x00,
	0x16, 0x4a, 0x8c, 0x80, 0x19, 0x02, 0x00,           // logical device RTL8019, I/O range check supported
	0x1c, 0x41, 0xd0, 0x80, 0xd6,                       // compatible with PNP80D6 (NE2000)
	0x47, 0x00, 0x20, 0x02, 0x80, 0x03, 0x20, 0x20,     // I/O 220-380, 32 ports
	0x22, 0x38, 0x9e,                                   // IRQ 3, 4, 5, 9, 10, 11, 12, 15
	0x79                                                // end, the checksum follows
};

static constexpr offs_t EEPROM_SIZE = 0x80;
static constexpr offs_t EEPROM_ID = 0x04;
static constexpr offs_t EEPROM_PNP = 0x12;
static_assert(EEPROM_PNP + 9 + std::size(PNP_RESOURCES) + 1 <= EEPROM_SIZE);


isa16_rtl8019as_device::isa16_rtl8019as_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock)
	: device_t(mconfig, ISA16_RTL8019AS, tag, owner, clock)
	, device_isa16_card_interface(mconfig, *this)
	, device_isapnp_card_interface(mconfig, *this, 1)
	, m_nic(*this, "nic")
	, m_eeprom(*this, "eeprom")
	, m_config(*this, "CONFIG")
	, m_pnp_mode(false)
	, m_io_base(0)
	, m_irq(-1)
	, m_irq_state(0)
{
}

void isa16_rtl8019as_device::device_add_mconfig(machine_config &config)
{
	RTL8019A(config, m_nic);
	m_nic->irq_callback().set(FUNC(isa16_rtl8019as_device::irq_w));
	m_nic->mem_read_callback().set(FUNC(isa16_rtl8019as_device::mem_r));
	m_nic->mem_write_callback().set(FUNC(isa16_rtl8019as_device::mem_w));
	m_nic->eeprom_cs_callback().set(m_eeprom, FUNC(eeprom_serial_93cxx_device::cs_write));
	m_nic->eeprom_sk_callback().set(m_eeprom, FUNC(eeprom_serial_93cxx_device::clk_write));
	m_nic->eeprom_di_callback().set(m_eeprom, FUNC(eeprom_serial_93cxx_device::di_write));
	m_nic->eeprom_do_callback().set(m_eeprom, FUNC(eeprom_serial_93cxx_device::do_read));
	m_nic->autoload_callback().set(FUNC(isa16_rtl8019as_device::autoload_w));
	m_nic->config_callback().set(FUNC(isa16_rtl8019as_device::config_w));

	EEPROM_93C46_16BIT(config, m_eeprom);
}

static INPUT_PORTS_START( rtl8019as )
	PORT_START("CONFIG")
	PORT_CONFNAME(0x01, 0x00, "Plug and Play")
	PORT_CONFSETTING(   0x00, "Set by EEPROM")
	PORT_CONFSETTING(   0x01, "Forced on (PNP pin)")
INPUT_PORTS_END

ioport_constructor isa16_rtl8019as_device::device_input_ports() const
{
	return INPUT_PORTS_NAME(rtl8019as);
}

void isa16_rtl8019as_device::device_start()
{
	set_isa_device();
	m_isa->add_pnp_card(*this);

	m_sram = make_unique_clear<u8 []>(0x4000);
	std::fill(std::begin(m_prom), std::end(m_prom), 0);

	build_default_eeprom();
	m_eeprom->default_data(m_default_eeprom, sizeof(m_default_eeprom));

	save_item(NAME(m_prom));
	save_pointer(NAME(m_sram), 0x4000);
	save_item(NAME(m_pnp_mode));
	save_item(NAME(m_irq_state));
}

void isa16_rtl8019as_device::build_default_eeprom()
{
	u8 data[EEPROM_SIZE];
	std::fill(std::begin(data), std::end(data), 0xff);

	data[0] = 0x40; // CONFIG1: IRQ 10, I/O 300
	data[1] = 0x00; // CONFIG2: medium auto-detection, no boot ROM
	data[2] = 0x81; // CONFIG3: Plug and Play, inactive after power-up
	data[3] = 0x00; // CONFIG4

	// Realtek's OUI
	u8 *const id = &data[EEPROM_ID];
	id[0] = 0x00;
	id[1] = 0xe0;
	id[2] = 0x4c;
	put_u24be(&id[3], machine().rand() & 0xffffff);
	std::fill_n(&id[6], 8, 0x00);

	// RTL8019, serial number from the Ethernet address
	u8 *const pnp = &data[EEPROM_PNP];
	put_u32be(&pnp[0], 0x4a8c8019);
	pnp[4] = id[5];
	pnp[5] = id[4];
	pnp[6] = id[3];
	pnp[7] = id[2];
	pnp[8] = pnp_serial_checksum(pnp);

	u8 *const end = std::copy(std::begin(PNP_RESOURCES), std::end(PNP_RESOURCES), &pnp[9]);
	u8 sum = 0;
	for (u8 value : PNP_RESOURCES)
		sum += value;
	*end = -sum;

	for (unsigned i = 0; i < std::size(m_default_eeprom); i++)
		m_default_eeprom[i] = get_u16le(&data[i * 2]);
}

u8 isa16_rtl8019as_device::eeprom_byte(offs_t offset)
{
	return (offset < EEPROM_SIZE) ? u8(m_eeprom->internal_read(offset >> 1) >> (BIT(offset, 0) * 8)) : 0xff;
}

void isa16_rtl8019as_device::device_reset_after_children()
{
	load_eeprom();
}

void isa16_rtl8019as_device::autoload_w(int state)
{
	load_eeprom();
}

void isa16_rtl8019as_device::load_eeprom()
{
	const bool pnp_pin = BIT(m_config->read(), 0);

	m_nic->set_config0(pnp_pin ? 0x10 : 0x00);
	m_nic->set_config1(eeprom_byte(0) | 0x80);
	m_nic->set_config2(eeprom_byte(1));
	m_nic->set_config3(eeprom_byte(2) & 0xf9);
	m_nic->set_config4(eeprom_byte(3) & 0x01);
	m_pnp_mode = pnp_pin || BIT(eeprom_byte(2), 7);

	for (unsigned i = 0; i < 14; i++)
		m_prom[i] = eeprom_byte(EEPROM_ID + i);
	m_prom[14] = m_prom[15] = 0x57; // 16-bit slot
	m_nic->set_mac(m_prom);

	LOG("%s mode, CONFIG1 %02x CONFIG2 %02x CONFIG3 %02x\n", m_pnp_mode ? "Plug and Play" : "jumperless",
			m_nic->config1(), m_nic->config2(), m_nic->config3());

	pnp_load_defaults();
}


//-------------------------------------------------
//  Plug and Play
//-------------------------------------------------

u8 isa16_rtl8019as_device::pnp_rom_r(offs_t offset)
{
	return eeprom_byte(EEPROM_PNP + offset);
}

void isa16_rtl8019as_device::pnp_ld_defaults(u8 ld)
{
	pnp_set_io_base(0, 0, IO_BASES[m_nic->config1() & 0x0f]);
	pnp_set_reg(0, PNP_IRQ_SELECT, IRQ_LINES[(m_nic->config1() >> 4) & 7]);
	pnp_set_reg(0, PNP_IRQ_SELECT + 1, 0x02); // high, edge

	// the EEPROM only decides about the activation in Plug and Play mode
	pnp_set_reg(0, PNP_ACTIVATE, (m_pnp_mode && BIT(eeprom_byte(2), 0)) ? 0 : 1);
}

u8 isa16_rtl8019as_device::pnp_ld_write(u8 ld, u8 reg, u8 data)
{
	switch (reg)
	{
	case PNP_ACTIVATE:
	case PNP_RANGE_CHECK:
		return data;

	case PNP_IO_BASE:
		return data & 0x03;

	case PNP_IO_BASE + 1:
		return data & 0xe0;

	case PNP_IRQ_SELECT:
		return ((data & 0x0f) == 2) ? 9 : (data & 0x0f);

	case 0xf6: // vendor control
		if (BIT(data, 2))
			pnp_clear_csn();
		return 0;
	}

	// read only
	return pnp_reg(ld, reg);
}

void isa16_rtl8019as_device::pnp_csn_changed(u8 csn)
{
	m_nic->set_csnsav(csn);
	pnp_set_reg(0, 0xf5, csn);
}

void isa16_rtl8019as_device::pnp_ld_changed(u8 ld)
{
	const u16 base = pnp_io_base(0, 0);
	const bool active = pnp_active(0);

	// CONFIG1 and CONFIG3 follow the PnP registers
	u8 config1 = m_nic->config1();
	const auto ios = std::find(std::begin(IO_BASES), std::end(IO_BASES), base);
	if (ios != std::end(IO_BASES))
		config1 = (config1 & 0xf0) | (ios - std::begin(IO_BASES));
	const auto irqs = std::find(std::begin(IRQ_LINES), std::end(IRQ_LINES), pnp_irq(0, 0));
	if (irqs != std::end(IRQ_LINES))
		config1 = (config1 & 0x8f) | ((irqs - std::begin(IRQ_LINES)) << 4);
	m_nic->set_config1(config1);
	m_nic->set_config3((m_nic->config3() & 0xfe) | (active ? 0 : 1));

	pnp_set_reg(0, 0xf0, m_nic->config0());
	pnp_set_reg(0, 0xf1, m_nic->config1());
	pnp_set_reg(0, 0xf2, m_nic->config2());
	pnp_set_reg(0, 0xf3, m_nic->config3());

	if (m_io_base)
		m_isa->unmap_device(m_io_base, m_io_base + 0x1f);
	m_io_base = ((active || pnp_range_check(0)) && ios != std::end(IO_BASES)) ? base : 0;
	remap(AS_IO, 0, 0xffff);

	update_irq();
}

void isa16_rtl8019as_device::remap(int space_id, offs_t start, offs_t end)
{
	if (space_id != AS_IO || !m_io_base)
		return;

	if (pnp_active(0))
		m_isa->install16_device(m_io_base, m_io_base + 0x1f, read16s_delegate(*this, FUNC(isa16_rtl8019as_device::port_r)), write16s_delegate(*this, FUNC(isa16_rtl8019as_device::port_w)));
	else
		m_isa->install16_device(m_io_base, m_io_base + 0x1f, read16sm_delegate(*this, FUNC(isa16_rtl8019as_device::range_check_r)), write16sm_delegate(*this, FUNC(isa16_rtl8019as_device::range_check_w)));
}

u16 isa16_rtl8019as_device::range_check_r(offs_t offset)
{
	return pnp_range_check_r(0) * 0x0101;
}

void isa16_rtl8019as_device::range_check_w(offs_t offset, u16 data)
{
}


//-------------------------------------------------
//  Interrupt
//-------------------------------------------------

void isa16_rtl8019as_device::irq_w(int state)
{
	m_irq_state = state ? 1 : 0;
	if (m_irq >= 0)
		m_isa->irq_w(m_irq, m_irq_state);
}

void isa16_rtl8019as_device::config_w(int state)
{
	// IRQEN may have changed
	pnp_set_reg(0, 0xf1, m_nic->config1());
	pnp_set_reg(0, 0xf2, m_nic->config2());
	pnp_set_reg(0, 0xf3, m_nic->config3());
	update_irq();
}

void isa16_rtl8019as_device::update_irq()
{
	const u8 level = pnp_irq(0, 0);
	const bool valid = std::find(std::begin(IRQ_LINES), std::end(IRQ_LINES), level) != std::end(IRQ_LINES);
	const int irq = (pnp_active(0) && valid && BIT(m_nic->config1(), 7)) ? level : -1;
	if (irq == m_irq)
		return;

	if (m_irq >= 0)
		m_isa->irq_w(m_irq, CLEAR_LINE);
	m_irq = irq;
	if (m_irq >= 0)
		m_isa->irq_w(m_irq, m_irq_state);
}


//-------------------------------------------------
//  NE2000 registers, 00-0F NIC, 10-17 remote DMA,
//  18-1F reset
//-------------------------------------------------

u16 isa16_rtl8019as_device::port_r(offs_t offset, u16 mem_mask)
{
	offset <<= 1;
	if (offset < 0x10)
	{
		const u16 low = ACCESSING_BITS_0_7 ? m_nic->cs_read(offset) : 0xff;
		const u16 high = ACCESSING_BITS_8_15 ? m_nic->cs_read(offset + 1) : 0xff;
		return low | (high << 8);
	}

	if (offset < 0x18)
	{
		const u16 data = m_nic->remote_read();
		return (mem_mask == 0xff00) ? (data << 8) : data;
	}

	m_nic->dp8390_reset(CLEAR_LINE);
	return 0;
}

void isa16_rtl8019as_device::port_w(offs_t offset, u16 data, u16 mem_mask)
{
	offset <<= 1;
	if (offset < 0x10)
	{
		if (ACCESSING_BITS_0_7)
			m_nic->cs_write(offset, data & 0xff);
		if (ACCESSING_BITS_8_15)
			m_nic->cs_write(offset + 1, data >> 8);
	}
	else if (offset < 0x18)
	{
		m_nic->remote_write((mem_mask == 0xff00) ? (data >> 8) : data);
	}
	else
	{
		m_nic->dp8390_reset(ASSERT_LINE);
	}
}

// 0000-001F PROM, 4000-7FFF internal SRAM

u8 isa16_rtl8019as_device::mem_r(offs_t offset)
{
	offset &= 0x7fff;
	if (offset < 0x20)
		return m_prom[offset >> 1];
	if (offset >= 0x4000)
		return m_sram[offset - 0x4000];
	return 0xff;
}

void isa16_rtl8019as_device::mem_w(offs_t offset, u8 data)
{
	offset &= 0x7fff;
	if (offset >= 0x4000)
		m_sram[offset - 0x4000] = data;
}

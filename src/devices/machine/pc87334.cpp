// license:BSD-3-Clause
// copyright-holders:rfka01
/**************************************************************************************************

National Semiconductor PC87334VLJ/VJG SuperI/O

PC8477B floppy controller, two NS16550 UARTs (UART2 doubles as IrDA SIR), EPP/ECP parallel port
and IDE chip select decoding.

Configuration is done thru an index/data register pair whose location is set by the BADDR1-0
straps ($398/$399, $26e/$26f, $15c/$15d, $2e/$2f). The first read of the index register after
reset returns the ID byte 88h, the second one 00h. A configuration register is only updated after
two consecutive writes to the data register.

Registers: 00 FER, 01 FAR, 02 PTR, 03 FCR, 04 PCR, 06 PMC, 07 TUP, 08 SID, 09 ASC, 0E IRC.
The CFG4-0 straps select the power-on values of FER, FAR and PTR.

TODO:
- IDE decoding (FER bits 6-7) is not hooked up, use a separate IDE controller;
- EPP/ECP, IrDA SIR, power down modes, PPM (floppy on the parallel port), four drive mode;
- TUP clock divisor bits (MIDI baud rates).

**************************************************************************************************/

#include "emu.h"
#include "pc87334.h"

#include "formats/naslite_dsk.h"

#define LOG_CONFIG (1U << 1)

#define VERBOSE (0)
#include "logmacro.h"

#define LOGCONFIG(...) LOGMASKED(LOG_CONFIG, __VA_ARGS__)


DEFINE_DEVICE_TYPE(PC87334, pc87334_device, "pc87334", "National Semiconductor PC87334 SuperI/O")

namespace {

// Table 2-1, power-on FER and FAR per CFG4-0
const u8 cfg_fer[32] = {
	0x4f, 0x4f, 0xcf, 0x4f, 0x4f, 0xcf, 0x4b, 0x4b, 0xcb, 0x4b, 0x4b, 0xcb, 0x0f, 0x0f, 0x0f, 0x0f,
	0x49, 0x49, 0xc9, 0xc9, 0x07, 0x07, 0x07, 0x07, 0x47, 0x47, 0xc7, 0x47, 0x47, 0xc7, 0x08, 0x00
};

const u8 cfg_far[32] = {
	0x10, 0x11, 0x11, 0x39, 0x24, 0x38, 0x00, 0x01, 0x01, 0x09, 0x08, 0x08, 0x10, 0x11, 0x39, 0x24,
	0x00, 0x01, 0x01, 0x00, 0x10, 0x11, 0x39, 0x24, 0x10, 0x11, 0x11, 0x39, 0x24, 0x38, 0x10, 0x10
};

// Table 2-2
const u16 config_base[4] = { 0x398, 0x26e, 0x15c, 0x02e };

// Table 2-8, COM3/COM4 per FAR bits 7-6
const u16 com3_base[4] = { 0x3e8, 0x338, 0x2e8, 0x220 };
const u16 com4_base[4] = { 0x2e8, 0x238, 0x2e0, 0x228 };

static void pc_hd_floppies(device_slot_interface &device)
{
	device.option_add("35ed", FLOPPY_35_ED);
	device.option_add("35hd", FLOPPY_35_HD);
	device.option_add("35dd", FLOPPY_35_DD);
	device.option_add("525hd", FLOPPY_525_HD);
	device.option_add("525dd", FLOPPY_525_DD);
}

} // anonymous namespace


pc87334_device::pc87334_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock)
	: device_t(mconfig, PC87334, tag, owner, clock)
	, device_isa16_card_interface(mconfig, *this)
	, m_fdc(*this, "fdc")
	, m_uart(*this, "uart%u", 1U)
	, m_lpt(*this, "lpt")
	, m_txd_cb(*this)
	, m_ndtr_cb(*this)
	, m_nrts_cb(*this)
	, m_baddr(0)
	, m_cfg(0)
	, m_index(0)
	, m_index_reads(0)
	, m_data_write_pending(false)
	, m_fdc_base(0)
	, m_lpt_base(0)
	, m_uart_base{ 0, 0 }
	, m_uart_irq{ 0, 0 }
	, m_lpt_irq(0)
	, m_irq_out{ 0, 0, 0, 0 }
{
	std::fill(std::begin(m_regs), std::end(m_regs), 0);
}

void pc87334_device::floppy_formats(format_registration &fr)
{
	fr.add_pc_formats();
	fr.add(FLOPPY_NASLITE_FORMAT);
}

void pc87334_device::device_add_mconfig(machine_config &config)
{
	PC8477B(config, m_fdc, 24_MHz_XTAL, upd765_family_device::mode_t::AT);
	m_fdc->intrq_wr_callback().set(FUNC(pc87334_device::fdc_irq_w));
	m_fdc->drq_wr_callback().set(FUNC(pc87334_device::fdc_drq_w));
	FLOPPY_CONNECTOR(config, "fdc:0", pc_hd_floppies, "35hd", pc87334_device::floppy_formats).enable_sound(true);
	FLOPPY_CONNECTOR(config, "fdc:1", pc_hd_floppies, nullptr, pc87334_device::floppy_formats);

	NS16550(config, m_uart[0], 1.8432_MHz_XTAL);
	m_uart[0]->out_int_callback().set(FUNC(pc87334_device::uart_irq_w<0>));
	m_uart[0]->out_tx_callback().set([this] (int state) { m_txd_cb[0](state); });
	m_uart[0]->out_dtr_callback().set([this] (int state) { m_ndtr_cb[0](state); });
	m_uart[0]->out_rts_callback().set([this] (int state) { m_nrts_cb[0](state); });

	NS16550(config, m_uart[1], 1.8432_MHz_XTAL);
	m_uart[1]->out_int_callback().set(FUNC(pc87334_device::uart_irq_w<1>));
	m_uart[1]->out_tx_callback().set([this] (int state) { m_txd_cb[1](state); });
	m_uart[1]->out_dtr_callback().set([this] (int state) { m_ndtr_cb[1](state); });
	m_uart[1]->out_rts_callback().set([this] (int state) { m_nrts_cb[1](state); });

	PC_LPT(config, m_lpt);
	m_lpt->irq_handler().set(FUNC(pc87334_device::lpt_irq_w));
}

void pc87334_device::device_start()
{
	set_isa_device();
	m_isa->set_dma_channel(2, this, true);

	save_item(NAME(m_index));
	save_item(NAME(m_regs));
	save_item(NAME(m_index_reads));
	save_item(NAME(m_data_write_pending));
	save_item(NAME(m_uart_irq));
	save_item(NAME(m_lpt_irq));
	save_item(NAME(m_irq_out));
}

void pc87334_device::device_reset()
{
	m_index = 0;
	m_index_reads = 0;
	m_data_write_pending = false;

	std::fill(std::begin(m_regs), std::end(m_regs), 0);
	m_regs[0x00] = cfg_fer[m_cfg];
	m_regs[0x01] = cfg_far[m_cfg];
	m_regs[0x02] = (m_cfg == 0x1f) ? 0x02 : 0x00;
	// ID 0101 0xxx, revision bits unknown
	m_regs[0x08] = 0x50;
	m_regs[0x09] = 0xc0;

	m_fdc->set_rate(500000);

	unmap_functions();
	remap(AS_IO, 0, 0xffff);
}

void pc87334_device::device_post_load()
{
	unmap_functions();
	remap(AS_IO, 0, 0xffff);
}


/**************************************************************************************************
    Configuration registers
**************************************************************************************************/

u8 pc87334_device::config_r(offs_t offset)
{
	if (offset == 0)
	{
		// ID byte on the first two reads after reset
		if (m_index_reads < 2)
		{
			const u8 id = m_index_reads ? 0x00 : 0x88;
			if (!machine().side_effects_disabled())
				m_index_reads++;
			return id;
		}
		return m_index & 0x8f;
	}

	if (!machine().side_effects_disabled())
		m_data_write_pending = false;

	switch (m_index & 0x0f)
	{
		case 0x00: case 0x01: case 0x02: case 0x03: case 0x04:
		case 0x06: case 0x07: case 0x08: case 0x09: case 0x0e:
			return m_regs[m_index & 0x0f];
	}
	return 0x00;
}

void pc87334_device::config_w(offs_t offset, u8 data)
{
	if (offset == 0)
	{
		m_index = data;
		m_index_reads = 2;
		m_data_write_pending = false;
		return;
	}

	// registers only update on the second of two consecutive data writes
	if (!m_data_write_pending)
	{
		m_data_write_pending = true;
		return;
	}
	m_data_write_pending = false;

	write_register(m_index & 0x0f, data);
}

void pc87334_device::write_register(u8 index, u8 data)
{
	// PTR bit 6: lock all configuration registers until reset
	if (BIT(m_regs[0x02], 6))
		return;

	const u8 old = m_regs[index];

	// PMC bit 5: selective lock
	if (BIT(m_regs[0x06], 5))
	{
		switch (index)
		{
			case 0x00: data = (data & ~0x10) | (old & 0x10); break;
			case 0x01: data = old; break;
			case 0x02: data = (data & ~0x0c) | (old & 0x0c); break;
			case 0x03: data = (data & ~0xc0) | (old & 0xc0); break;
			case 0x06: data = (data & ~0x20) | (old & 0x20); break;
			case 0x07: data = (data & ~0x01) | (old & 0x01); break;
		}
	}

	switch (index)
	{
		case 0x00: case 0x01: case 0x02: case 0x03: case 0x04: case 0x06: case 0x0e:
			m_regs[index] = data;
			break;
		case 0x07:
			// bits 5-6 are status bits
			m_regs[index] = (data & 0x9f) | (old & 0x60);
			break;
		case 0x09:
			// bit 3 is the PNF status bit
			m_regs[index] = (data & ~0x08) | (old & 0x08);
			break;
		default:
			LOGCONFIG("write to unknown register %02x = %02x\n", index, data);
			return;
	}

	LOGCONFIG("%s: config reg %02x = %02x\n", machine().describe_context(), index, data);

	if (index <= 0x02)
	{
		unmap_functions();
		remap(AS_IO, 0, 0xffff);
		update_irqs();
	}
}


/**************************************************************************************************
    Address decoding
**************************************************************************************************/

u16 pc87334_device::uart_address(int uart) const
{
	const u8 far = m_regs[0x01];
	const u8 com = uart ? ((far >> 4) & 3) : ((far >> 2) & 3);
	switch (com)
	{
		case 0: return 0x3f8;
		case 1: return 0x2f8;
		case 2: return com3_base[far >> 6];
		default: return com4_base[far >> 6];
	}
}

int pc87334_device::uart_irq_line(int uart) const
{
	// COM1/COM3 drive IRQ4, COM2/COM4 IRQ3
	const u8 far = m_regs[0x01];
	const u8 com = uart ? ((far >> 4) & 3) : ((far >> 2) & 3);
	return BIT(com, 0) ? 3 : 4;
}

int pc87334_device::lpt_irq_line() const
{
	switch (m_regs[0x01] & 3)
	{
		case 0: return BIT(m_regs[0x02], 3) ? 7 : 5; // LPTB $378
		case 1: return 7; // LPTA $3bc
		case 2: return 5; // LPTC $278
	}
	return 0;
}

void pc87334_device::unmap_functions()
{
	if (m_fdc_base)
	{
		// leave +6 alone, it belongs to the IDE controller; the I/O space
		// may be 32 bits wide, so float the byte lanes instead of unmapping
		m_isa->install_device(m_fdc_base, m_fdc_base + 7, *this, &pc87334_device::fdc_off_map);
		m_fdc_base = 0;
	}
	if (m_lpt_base)
	{
		m_isa->unmap_device(m_lpt_base, m_lpt_base + 3);
		m_lpt_base = 0;
	}
	for (int i = 0; i < 2; i++)
	{
		if (m_uart_base[i])
		{
			m_isa->unmap_device(m_uart_base[i], m_uart_base[i] + 7);
			m_uart_base[i] = 0;
		}
	}
}

void pc87334_device::fdc_off_map(address_map &map)
{
	map(0x0, 0x5).lrw8(NAME([] () -> u8 { return 0xff; }), NAME([] (u8 data) { }));
	map(0x7, 0x7).lrw8(NAME([] () -> u8 { return 0xff; }), NAME([] (u8 data) { }));
}

void pc87334_device::remap(int space_id, offs_t start, offs_t end)
{
	if (space_id != AS_IO)
		return;

	const u8 fer = m_regs[0x00];
	const u8 far = m_regs[0x01];

	const u16 cfg = config_base[m_baddr];
	m_isa->install_device(cfg, cfg + 1, read8sm_delegate(*this, FUNC(pc87334_device::config_r)), write8sm_delegate(*this, FUNC(pc87334_device::config_w)));

	if (BIT(fer, 3))
	{
		m_fdc_base = BIT(fer, 5) ? 0x370 : 0x3f0;
		m_isa->install_device(m_fdc_base, m_fdc_base + 7, *m_fdc, &pc8477b_device::map);
	}

	if (BIT(fer, 0) && ((far & 3) != 3))
	{
		static const u16 lpt_base[3] = { 0x378, 0x3bc, 0x278 };
		m_lpt_base = lpt_base[far & 3];
		m_isa->install_device(m_lpt_base, m_lpt_base + 3, *m_lpt, &pc_lpt_device::isa_map);
	}

	// UART2 after UART1, so it wins when both sit at the same address
	for (int i = 0; i < 2; i++)
	{
		if (BIT(fer, 1 + i))
		{
			m_uart_base[i] = uart_address(i);
			m_isa->install_device(m_uart_base[i], m_uart_base[i] + 7,
					read8sm_delegate(*m_uart[i], FUNC(ns16550_device::ins8250_r)),
					write8sm_delegate(*m_uart[i], FUNC(ns16550_device::ins8250_w)));
		}
	}
}


/**************************************************************************************************
    Interrupts and DMA
**************************************************************************************************/

void pc87334_device::update_irqs()
{
	int irq3 = 0, irq4 = 0, irq5 = 0, irq7 = 0;

	for (int i = 0; i < 2; i++)
	{
		if (BIT(m_regs[0x00], 1 + i) && m_uart_irq[i])
		{
			if (uart_irq_line(i) == 3)
				irq3 = 1;
			else
				irq4 = 1;
		}
	}

	if (BIT(m_regs[0x00], 0) && m_lpt_irq)
	{
		if (lpt_irq_line() == 5)
			irq5 = 1;
		else if (lpt_irq_line() == 7)
			irq7 = 1;
	}

	// only touch the lines that change, other cards may share them
	const int lines[4] = { irq3, irq4, irq5, irq7 };
	for (int i = 0; i < 4; i++)
	{
		if (lines[i] == m_irq_out[i])
			continue;
		m_irq_out[i] = lines[i];
		switch (i)
		{
			case 0: m_isa->irq3_w(lines[i]); break;
			case 1: m_isa->irq4_w(lines[i]); break;
			case 2: m_isa->irq5_w(lines[i]); break;
			case 3: m_isa->irq7_w(lines[i]); break;
		}
	}
}

void pc87334_device::fdc_irq_w(int state)
{
	if (BIT(m_regs[0x00], 3))
		m_isa->irq6_w(state ? ASSERT_LINE : CLEAR_LINE);
}

void pc87334_device::fdc_drq_w(int state)
{
	if (BIT(m_regs[0x00], 3))
		m_isa->drq2_w(state ? ASSERT_LINE : CLEAR_LINE);
}

template <unsigned N> void pc87334_device::uart_irq_w(int state)
{
	m_uart_irq[N] = state;
	update_irqs();
}

void pc87334_device::lpt_irq_w(int state)
{
	m_lpt_irq = state;
	update_irqs();
}

uint8_t pc87334_device::dack_r(int line)
{
	return m_fdc->dma_r();
}

void pc87334_device::dack_w(int line, uint8_t data)
{
	m_fdc->dma_w(data);
}

void pc87334_device::eop_w(int state)
{
	m_fdc->tc_w(state == ASSERT_LINE);
}

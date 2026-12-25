// license:BSD-3-Clause
// copyright-holders:rfka01
/**************************************************************************************************

National Semiconductor PC87317VUL SuperI/O Plug and Play Compatible with ACPI Compliant
Controller/Extender

Plug and Play configuration thru an index/data register pair, logical devices:
0 KBC (keyboard), 1 KBC (mouse), 2 RTC and APC, 3 FDC (PC8477 compatible), 4 parallel port,
5 UART2 with infrared, 6 UART1, 7 GPIO ports, 8 power management (function enables, ACPI fixed
registers, WATCHDOG).

The RTC is an MC146818 superset with three banks selected by the divider chain bits of register A:
bank 0 has 64 more bytes of RAM at 40h-7Fh, bank 1 the century, date and month alarms and a window
to 128 bytes of upper RAM, bank 2 the APC (power control) registers.

TODO:
- Full Plug and Play ISA mode (BADDR1 = 0), only the motherboard mode index pairs are decoded;
- Programmable chip selects, X-Bus data buffer;
- UART extended banks and infrared modes, EPP/ECP;
- APC wake up events, WATCHDOG, SMI and SCI generation, general purpose events;
- KBC is the HLE 8042, not the National keyboard controller firmware.

**************************************************************************************************/

#include "emu.h"
#include "pc87317.h"

#include "machine/pckeybrd.h"

#include "formats/naslite_dsk.h"

#define LOG_CONFIG  (1U << 1)
#define LOG_RTC     (1U << 2)
#define LOG_PM      (1U << 3)

#define VERBOSE (LOG_GENERAL)
#include "logmacro.h"

#define LOGCONFIG(...) LOGMASKED(LOG_CONFIG, __VA_ARGS__)
#define LOGRTC(...)    LOGMASKED(LOG_RTC, __VA_ARGS__)
#define LOGPM(...)     LOGMASKED(LOG_PM, __VA_ARGS__)

DEFINE_DEVICE_TYPE(PC87317, pc87317_device, "pc87317", "National Semiconductor PC87317VUL SuperI/O")

pc87317_device::pc87317_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock)
	: device_t(mconfig, PC87317, tag, owner, clock)
	, device_isa16_card_interface(mconfig, *this)
	, device_nvram_interface(mconfig, *this)
	, m_fdc(*this, "fdc")
	, m_uart(*this, "uart%u", 1U)
	, m_lpt(*this, "lpt")
	, m_rtc(*this, "rtc")
	, m_kbdc(*this, "kbdc")
	, m_kbdreset_cb(*this)
	, m_gatea20_cb(*this)
	, m_irq1_cb(*this)
	, m_irq8_cb(*this)
	, m_gpio_in_cb(*this, 0xff)
	, m_gpio_out_cb(*this)
	, m_txd_cb(*this)
	, m_ndtr_cb(*this)
	, m_nrts_cb(*this)
	, m_baddr(3)
	, m_cfg0(true)
{
}

static void pc_hd_floppies(device_slot_interface &device)
{
	device.option_add("35ed", FLOPPY_35_ED);
	device.option_add("525hd", FLOPPY_525_HD);
	device.option_add("35hd", FLOPPY_35_HD);
	device.option_add("525dd", FLOPPY_525_DD);
	device.option_add("35dd", FLOPPY_35_DD);
}

void pc87317_device::floppy_formats(format_registration &fr)
{
	fr.add_pc_formats();
	fr.add(FLOPPY_NASLITE_FORMAT);
}

void pc87317_device::device_add_mconfig(machine_config &config)
{
	PC8477B(config, m_fdc, 24_MHz_XTAL, upd765_family_device::mode_t::AT);
	m_fdc->intrq_wr_callback().set(FUNC(pc87317_device::irq_fdc_w));
	m_fdc->drq_wr_callback().set(FUNC(pc87317_device::drq_fdc_w));
	FLOPPY_CONNECTOR(config, "fdc:0", pc_hd_floppies, "35hd", pc87317_device::floppy_formats).enable_sound(true);
	FLOPPY_CONNECTOR(config, "fdc:1", pc_hd_floppies, nullptr, pc87317_device::floppy_formats).enable_sound(true);

	// UART1 is logical device 6, UART2 logical device 5
	NS16550(config, m_uart[0], 1.8432_MHz_XTAL);
	m_uart[0]->out_int_callback().set(FUNC(pc87317_device::irq_uart1_w));
	m_uart[0]->out_tx_callback().set([this] (int state) { m_txd_cb[0](state); });
	m_uart[0]->out_dtr_callback().set([this] (int state) { m_ndtr_cb[0](state); });
	m_uart[0]->out_rts_callback().set([this] (int state) { m_nrts_cb[0](state); });

	NS16550(config, m_uart[1], 1.8432_MHz_XTAL);
	m_uart[1]->out_int_callback().set(FUNC(pc87317_device::irq_uart2_w));
	m_uart[1]->out_tx_callback().set([this] (int state) { m_txd_cb[1](state); });
	m_uart[1]->out_dtr_callback().set([this] (int state) { m_ndtr_cb[1](state); });
	m_uart[1]->out_rts_callback().set([this] (int state) { m_nrts_cb[1](state); });

	PC_LPT(config, m_lpt);
	m_lpt->irq_handler().set(FUNC(pc87317_device::irq_lpt_w));

	DS12885(config, m_rtc, 32.768_kHz_XTAL);
	m_rtc->irq().set(FUNC(pc87317_device::irq_rtc_w));

	KBDC8042(config, m_kbdc);
	m_kbdc->set_keyboard_type(kbdc8042_device::KBDC8042_PS2);
	m_kbdc->set_interrupt_type(kbdc8042_device::KBDC8042_DOUBLE);
	m_kbdc->input_buffer_full_callback().set(FUNC(pc87317_device::irq_kbd_w));
	m_kbdc->input_buffer_full_mouse_callback().set(FUNC(pc87317_device::irq_mouse_w));
	m_kbdc->system_reset_callback().set([this] (int state) { m_kbdreset_cb(state); });
	m_kbdc->gate_a20_callback().set([this] (int state) { m_gatea20_cb(state); });
	m_kbdc->set_keyboard_tag("at_keyboard");

	at_keyboard_device &at_keyb(AT_KEYB(config, "at_keyboard", pc_keyboard_device::KEYBOARD_TYPE::AT, 1));
	at_keyb.keypress().set(m_kbdc, FUNC(kbdc8042_device::keyboard_w));
}

void pc87317_device::device_start()
{
	set_isa_device();
	m_isa->set_dma_channel(0, this, true);
	m_isa->set_dma_channel(1, this, true);
	m_isa->set_dma_channel(2, this, true);
	m_isa->set_dma_channel(3, this, true);

	std::fill(std::begin(m_win_base), std::end(m_win_base), 0);
	std::fill(std::begin(m_win_len), std::end(m_win_len), 0);

	save_item(NAME(m_index));
	save_item(NAME(m_ldn));
	save_item(NAME(m_card));
	save_item(NAME(m_ld));
	save_item(NAME(m_rtc_index));
	save_item(NAME(m_rtc_dv));
	save_item(NAME(m_rtc_bank1));
	save_item(NAME(m_rtc_bank2));
	save_item(NAME(m_rtc_upper));
	save_item(NAME(m_gpio_data));
	save_item(NAME(m_gpio_dir));
	save_item(NAME(m_gpio_type));
	save_item(NAME(m_gpio_pullup));
	save_item(NAME(m_gpio_bank1));
	save_item(NAME(m_pm_index));
	save_item(NAME(m_pm));
	save_item(NAME(m_acpi_evt));
	save_item(NAME(m_acpi_cnt));
	save_item(NAME(m_acpi_gpe));
	save_item(NAME(m_irq_state));
	save_item(NAME(m_kbc_sysflag));
	save_item(NAME(m_kbc_cmdbyte_next));
	save_item(NAME(m_last_dma_line));
}

void pc87317_device::reset_ld_defaults()
{
	for (auto &ld : m_ld)
	{
		std::fill(std::begin(ld), std::end(ld), 0);
		ld[0x74] = ld[0x75] = 0x04;     // no DMA
	}

	const u8 active = m_cfg0 ? 1 : 0;

	m_ld[LDN_KBC][0x30] = active;
	m_ld[LDN_KBC][0x61] = 0x60;
	m_ld[LDN_KBC][0x63] = 0x64;
	m_ld[LDN_KBC][0x70] = 0x01;
	m_ld[LDN_KBC][0x71] = 0x02;
	m_ld[LDN_KBC][0xf0] = 0x40;

	m_ld[LDN_MOUSE][0x70] = 0x0c;
	m_ld[LDN_MOUSE][0x71] = 0x02;

	m_ld[LDN_RTC][0x30] = active;
	m_ld[LDN_RTC][0x61] = 0x70;
	m_ld[LDN_RTC][0x70] = 0x08;

	m_ld[LDN_FDC][0x30] = active;
	m_ld[LDN_FDC][0x60] = 0x03;
	m_ld[LDN_FDC][0x61] = 0xf2;
	m_ld[LDN_FDC][0x70] = 0x06;
	m_ld[LDN_FDC][0x71] = 0x03;
	m_ld[LDN_FDC][0x74] = 0x02;
	m_ld[LDN_FDC][0xf0] = 0x20;

	m_ld[LDN_LPT][0x60] = 0x02;
	m_ld[LDN_LPT][0x61] = 0x78;
	m_ld[LDN_LPT][0x70] = 0x07;
	m_ld[LDN_LPT][0xf0] = 0xf2;

	m_ld[LDN_UART2][0x60] = 0x02;
	m_ld[LDN_UART2][0x61] = 0xf8;
	m_ld[LDN_UART2][0x70] = 0x03;
	m_ld[LDN_UART2][0x71] = 0x03;
	m_ld[LDN_UART2][0xf0] = 0x02;

	m_ld[LDN_UART1][0x60] = 0x03;
	m_ld[LDN_UART1][0x61] = 0xf8;
	m_ld[LDN_UART1][0x70] = 0x04;
	m_ld[LDN_UART1][0x71] = 0x03;
	m_ld[LDN_UART1][0xf0] = 0x02;
}

void pc87317_device::device_reset()
{
	m_index = 0;
	m_ldn = 0;
	std::fill(std::begin(m_card), std::end(m_card), 0);
	m_card[0x20] = 0xd0;        // SID
	m_card[0x21] = 0x04;        // SIOC1: PC-AT drive mode
	m_card[0x22] = m_baddr;     // SIOC2

	reset_ld_defaults();

	for (int i = 0; i < 3; i++)
	{
		m_gpio_data[i] = 0xff;
		m_gpio_dir[i] = 0x00;
		m_gpio_type[i] = 0x00;
		m_gpio_pullup[i] = 0xff;
		m_gpio_bank1[i] = 0x00;
	}

	m_pm_index = 0;
	std::fill(std::begin(m_pm), std::end(m_pm), 0);
	m_pm[0x00] = 0xff;          // FER1
	m_pm[0x01] = 0x87;          // FER2
	m_pm[0x03] = m_cfg0 ? 0x00 : 0x01; // PMC2: clock source
	m_pm[0x04] = 0x0e;          // PMC3
	std::fill(std::begin(m_acpi_evt), std::end(m_acpi_evt), 0);
	std::fill(std::begin(m_acpi_cnt), std::end(m_acpi_cnt), 0);
	std::fill(std::begin(m_acpi_gpe), std::end(m_acpi_gpe), 0);

	m_rtc_index = 0;
	m_rtc->address_w(0x0a);
	m_rtc_dv = m_rtc->data_r() & 0x70;
	if (m_rtc_dv == 0x30 || m_rtc_dv == 0x40)
		m_rtc_dv = 0x20;

	std::fill(std::begin(m_irq_state), std::end(m_irq_state), 0);
	m_last_dma_line = -1;
	m_kbc_sysflag = false;
	m_kbc_cmdbyte_next = false;

	remap(AS_IO, 0, 0xffff);
}

void pc87317_device::device_post_load()
{
	// the I/O space isn't saved, redo the decoding from the loaded configuration
	std::fill(std::begin(m_win_base), std::end(m_win_base), 0);
	remap(AS_IO, 0, 0xffff);
}

/**************************************************************************************************
    NVRAM
**************************************************************************************************/

void pc87317_device::nvram_default()
{
	std::fill(std::begin(m_rtc_upper), std::end(m_rtc_upper), 0);
	std::fill(std::begin(m_rtc_bank1), std::end(m_rtc_bank1), 0);
	std::fill(std::begin(m_rtc_bank2), std::end(m_rtc_bank2), 0);

	m_rtc_bank1[0x09] = 0xc0;   // date of month alarm
	m_rtc_bank1[0x0a] = 0xc0;   // month alarm

	m_rtc_bank2[0x02] = 0x41;   // APSR
	m_rtc_bank2[0x09] = 0xa0;   // APCR3
	m_rtc_bank2[0x0a] = 0x2d;   // APCR4
	m_rtc_bank2[0x0b] = 0x2d;   // APCR5
	m_rtc_bank2[0x0c] = 0x2d;   // APCR6
	m_rtc_bank2[0x0d] = 0x05;   // APCR7
	m_rtc_bank2[0x0f] = 0xc9;   // date of month alarm address
	m_rtc_bank2[0x10] = 0xca;   // month alarm address
	m_rtc_bank2[0x11] = 0xc8;   // century address
}

bool pc87317_device::nvram_read(util::read_stream &file)
{
	auto const [err1, actual1] = util::read(file, m_rtc_upper, sizeof(m_rtc_upper));
	if (err1 || actual1 != sizeof(m_rtc_upper))
		return false;
	auto const [err2, actual2] = util::read(file, m_rtc_bank1, sizeof(m_rtc_bank1));
	if (err2 || actual2 != sizeof(m_rtc_bank1))
		return false;
	auto const [err3, actual3] = util::read(file, m_rtc_bank2, sizeof(m_rtc_bank2));
	return !err3 && actual3 == sizeof(m_rtc_bank2);
}

bool pc87317_device::nvram_write(util::write_stream &file)
{
	auto const [err1, actual1] = util::write(file, m_rtc_upper, sizeof(m_rtc_upper));
	if (err1)
		return false;
	auto const [err2, actual2] = util::write(file, m_rtc_bank1, sizeof(m_rtc_bank1));
	if (err2)
		return false;
	auto const [err3, actual3] = util::write(file, m_rtc_bank2, sizeof(m_rtc_bank2));
	return !err3;
}

/**************************************************************************************************
    Configuration registers
**************************************************************************************************/

u8 pc87317_device::config_r(offs_t offset)
{
	if (offset == 0)
		return m_index;

	if (m_index < 0x30)
	{
		switch (m_index)
		{
			case 0x07: return m_ldn;
			case 0x20: case 0x21: case 0x22: case 0x23: case 0x24:
				return m_card[m_index];
			default:
				return 0xff;
		}
	}

	return ld_r(m_index);
}

void pc87317_device::config_w(offs_t offset, u8 data)
{
	if (offset == 0)
	{
		m_index = data;
		return;
	}

	if (m_index < 0x30)
		card_w(m_index, data);
	else
		ld_w(m_index, data);
}

void pc87317_device::card_w(u8 index, u8 data)
{
	LOGCONFIG("card register %02x = %02x\n", index, data);
	switch (index)
	{
		case 0x02:
			if (BIT(data, 0))
			{
				// soft reset, keeps the CSN
				reset_ld_defaults();
				map_functions();
			}
			break;

		case 0x07:
			m_ldn = data;
			break;

		case 0x21:
			// bit 4 follows the CFG1 strap, bits 7-6 lock with bit 5
			if (BIT(m_card[0x21], 5))
				data = (data & 0x3f) | (m_card[0x21] & 0xc0);
			m_card[0x21] = (data & ~0x10) | (m_card[0x21] & 0x10) | (m_card[0x21] & 0x20);
			break;

		case 0x22:
			m_card[0x22] = (data & 0xfc) | (m_card[0x22] & 0x03);
			break;

		case 0x23:
			m_card[0x23] = data & 0x0f;
			break;

		case 0x24:
			m_card[0x24] = data;
			break;

		default:
			break;
	}
}

u8 pc87317_device::ld_r(u8 index)
{
	if (m_ldn >= LDN_COUNT)
		return 0xff;
	return m_ld[m_ldn][index];
}

void pc87317_device::ld_w(u8 index, u8 data)
{
	if (m_ldn >= LDN_COUNT)
		return;

	LOGCONFIG("logical device %d register %02x = %02x\n", m_ldn, index, data);

	switch (index)
	{
		case 0x30:
			m_ld[m_ldn][index] = data & 1;
			break;

		case 0x60: case 0x61: case 0x62: case 0x63:
		{
			// read-only address bits of each logical device
			static const u16 fixed_mask[LDN_COUNT] = { 0x0004, 0x0000, 0x0001, 0x0005, 0xfc03, 0x0007, 0x0007, 0x0007, 0x0001 };
			static const u16 fixed_value[LDN_COUNT] = { 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000 };
			m_ld[m_ldn][index] = data;
			if (index <= 0x61)
			{
				u16 base = ld_base(m_ldn);
				base = (base & ~fixed_mask[m_ldn]) | fixed_value[m_ldn];
				m_ld[m_ldn][0x60] = base >> 8;
				m_ld[m_ldn][0x61] = base & 0xff;
			}
			else if (m_ldn == LDN_KBC)
			{
				m_ld[m_ldn][0x63] |= 0x04;  // command address has A2 set
			}
			break;
		}

		case 0x70:
			m_ld[m_ldn][index] = data & 0x0f;
			break;

		case 0x71:
			m_ld[m_ldn][index] = (m_ld[m_ldn][index] & ~0x02) | (data & 0x02);
			break;

		case 0x74: case 0x75:
			if (m_ldn == LDN_FDC || m_ldn == LDN_LPT || m_ldn == LDN_UART2)
				m_ld[m_ldn][index] = data & 0x07;
			break;

		default:
			m_ld[m_ldn][index] = data;
			break;
	}

	if (index == 0x30 || (index >= 0x60 && index <= 0x63))
		map_functions();
}

/**************************************************************************************************
    Address decoding
**************************************************************************************************/

bool pc87317_device::function_enabled(int ldn) const
{
	if (!BIT(m_ld[ldn][0x30], 0))
		return false;

	switch (ldn)
	{
		case LDN_KBC:
		case LDN_MOUSE: return BIT(m_pm[0x00], 0);
		case LDN_RTC:   return BIT(m_pm[0x00], 2);
		case LDN_FDC:   return BIT(m_pm[0x00], 3);
		case LDN_LPT:   return BIT(m_pm[0x00], 4);
		case LDN_UART2: return BIT(m_pm[0x00], 5);
		case LDN_UART1: return BIT(m_pm[0x00], 6);
		case LDN_GPIO:  return BIT(m_pm[0x01], 7);
		default:        return true;
	}
}

void pc87317_device::unmap_window(int win)
{
	if (!m_win_base[win])
		return;

	// the ISA bus may be wider than 8 bits, so float the byte lanes instead of unmapping;
	// the FDC block leaves base+6 to the IDE controller (alternate status)
	const u16 base = m_win_base[win];
	if (win == WIN_FDC)
	{
		m_isa->install_device(base, base + 5, read8smo_delegate(*this, FUNC(pc87317_device::float_r)), write8smo_delegate(*this, FUNC(pc87317_device::float_w)));
		m_isa->install_device(base + 7, base + 7, read8smo_delegate(*this, FUNC(pc87317_device::float_r)), write8smo_delegate(*this, FUNC(pc87317_device::float_w)));
	}
	else
	{
		m_isa->install_device(base, base + m_win_len[win] - 1, read8smo_delegate(*this, FUNC(pc87317_device::float_r)), write8smo_delegate(*this, FUNC(pc87317_device::float_w)));
	}
	m_win_base[win] = 0;
	m_win_len[win] = 0;
}

void pc87317_device::map_window(int win, u16 base, u8 len)
{
	if (m_win_base[win] == base && m_win_len[win] == len)
		return;

	unmap_window(win);
	if (!base)
		return;

	const offs_t end = base + len - 1;
	switch (win)
	{
		case WIN_KBC_DATA:
			m_isa->install_device(base, end, read8sm_delegate(*this, FUNC(pc87317_device::kbc_data_r)), write8sm_delegate(*this, FUNC(pc87317_device::kbc_data_w)));
			break;
		case WIN_KBC_CMD:
			m_isa->install_device(base, end, read8sm_delegate(*this, FUNC(pc87317_device::kbc_cmd_r)), write8sm_delegate(*this, FUNC(pc87317_device::kbc_cmd_w)));
			break;
		case WIN_RTC:
			m_isa->install_device(base, end, read8sm_delegate(*this, FUNC(pc87317_device::rtc_r)), write8sm_delegate(*this, FUNC(pc87317_device::rtc_w)));
			break;
		case WIN_FDC:
			m_isa->install_device(base, end, *m_fdc, &pc8477b_device::map);
			break;
		case WIN_LPT:
			m_isa->install_device(base, end, *m_lpt, &pc_lpt_device::isa_map);
			break;
		case WIN_UART2:
			m_isa->install_device(base, end, read8sm_delegate(*m_uart[1], FUNC(ns16550_device::ins8250_r)), write8sm_delegate(*m_uart[1], FUNC(ns16550_device::ins8250_w)));
			break;
		case WIN_UART1:
			m_isa->install_device(base, end, read8sm_delegate(*m_uart[0], FUNC(ns16550_device::ins8250_r)), write8sm_delegate(*m_uart[0], FUNC(ns16550_device::ins8250_w)));
			break;
		case WIN_GPIO:
			m_isa->install_device(base, end, read8sm_delegate(*this, FUNC(pc87317_device::gpio_r)), write8sm_delegate(*this, FUNC(pc87317_device::gpio_w)));
			break;
		case WIN_PM:
			m_isa->install_device(base, end, read8sm_delegate(*this, FUNC(pc87317_device::pm_r)), write8sm_delegate(*this, FUNC(pc87317_device::pm_w)));
			break;
		case WIN_PM1_EVT:
			m_isa->install_device(base, end,
					read8sm_delegate(*this, NAME([this] (offs_t offset) { return m_acpi_evt[offset & 3]; })),
					write8sm_delegate(*this, NAME([this] (offs_t offset, u8 data) {
						// status bits (low half) are cleared by writing 1
						if ((offset & 3) < 2)
							m_acpi_evt[offset & 3] &= ~data;
						else
							m_acpi_evt[offset & 3] = data;
					})));
			break;
		case WIN_PM1_TMR:
			m_isa->install_device(base, end, read8sm_delegate(*this, FUNC(pc87317_device::pm1_tmr_r)), write8smo_delegate(*this, FUNC(pc87317_device::float_w)));
			break;
		case WIN_PM1_CNT:
			m_isa->install_device(base, end,
					read8sm_delegate(*this, NAME([this] (offs_t offset) { return m_acpi_cnt[offset & 1]; })),
					write8sm_delegate(*this, NAME([this] (offs_t offset, u8 data) { m_acpi_cnt[offset & 1] = data; LOGPM("PM1 control %d = %02x\n", offset & 1, data); })));
			break;
		case WIN_GPE:
			m_isa->install_device(base, end,
					read8sm_delegate(*this, NAME([this] (offs_t offset) { return m_acpi_gpe[offset & 7]; })),
					write8sm_delegate(*this, NAME([this] (offs_t offset, u8 data) {
						if ((offset & 7) < 4)
							m_acpi_gpe[offset & 7] &= ~data;
						else
							m_acpi_gpe[offset & 7] = data;
					})));
			break;
	}

	m_win_base[win] = base;
	m_win_len[win] = len;
	LOG("%s: window %d at %04x-%04x\n", machine().describe_context(), win, base, end);
}

void pc87317_device::map_functions()
{
	auto base_if = [this] (int ldn, int pair, u16 mask) -> u16 {
		return function_enabled(ldn) ? (ld_base(ldn, pair) & mask) : 0;
	};

	map_window(WIN_KBC_DATA, base_if(LDN_KBC, 0, 0xffff), 1);
	map_window(WIN_KBC_CMD, base_if(LDN_KBC, 1, 0xffff), 1);
	map_window(WIN_RTC, base_if(LDN_RTC, 0, 0xfffe), 2);
	map_window(WIN_FDC, base_if(LDN_FDC, 0, 0xfff8), 8);
	map_window(WIN_LPT, base_if(LDN_LPT, 0, 0xfffc), 4);
	map_window(WIN_UART2, base_if(LDN_UART2, 0, 0xfff8), 8);
	map_window(WIN_UART1, base_if(LDN_UART1, 0, 0xfff8), 8);
	map_window(WIN_GPIO, base_if(LDN_GPIO, 0, 0xfff8), 8);
	map_window(WIN_PM, base_if(LDN_PM, 0, 0xfffe), 2);

	const bool pm_on = function_enabled(LDN_PM);
	auto acpi_base = [this, pm_on] (int index, int fer2_bit, u16 mask) -> u16 {
		if (!pm_on || (fer2_bit >= 0 && !BIT(m_pm[0x01], fer2_bit)))
			return 0;
		return ((m_pm[index + 1] << 8) | m_pm[index]) & mask;
	};
	map_window(WIN_PM1_EVT, acpi_base(0x08, 3, 0xfffc), 4);
	map_window(WIN_PM1_TMR, acpi_base(0x0a, -1, 0xfffc), 4);
	map_window(WIN_PM1_CNT, acpi_base(0x0c, 4, 0xfffe), 2);
	map_window(WIN_GPE, acpi_base(0x0e, 5, 0xfff8), 8);
}

void pc87317_device::remap(int space_id, offs_t start, offs_t end)
{
	if (space_id != AS_IO)
		return;

	switch (m_baddr)
	{
		case 2:
			m_isa->install_device(0x015c, 0x015d, read8sm_delegate(*this, FUNC(pc87317_device::config_r)), write8sm_delegate(*this, FUNC(pc87317_device::config_w)));
			break;
		case 3:
			m_isa->install_device(0x002e, 0x002f, read8sm_delegate(*this, FUNC(pc87317_device::config_r)), write8sm_delegate(*this, FUNC(pc87317_device::config_w)));
			break;
		default:
			logerror("Full Plug and Play ISA mode not supported\n");
			break;
	}

	// a remap of the whole bus may have overwritten the windows: install them all again
	std::fill(std::begin(m_win_base), std::end(m_win_base), 0);
	map_functions();
}

/**************************************************************************************************
    Interrupts and DMA
**************************************************************************************************/

void pc87317_device::request_irq(int ldn, int state)
{
	if (!function_enabled(ldn))
		state = 0;

	const int line = m_ld[ldn][0x70] & 0x0f;
	m_irq_state[ldn] = state;

	switch (line)
	{
		case 1:  m_irq1_cb(state); break;
		case 3:  m_isa->irq3_w(state); break;
		case 4:  m_isa->irq4_w(state); break;
		case 5:  m_isa->irq5_w(state); break;
		case 6:  m_isa->irq6_w(state); break;
		case 7:  m_isa->irq7_w(state); break;
		case 8:  m_irq8_cb(state); break;
		case 9:  m_isa->irq2_w(state); break;
		case 10: m_isa->irq10_w(state); break;
		case 11: m_isa->irq11_w(state); break;
		case 12: m_isa->irq12_w(state); break;
		case 14: m_isa->irq14_w(state); break;
		case 15: m_isa->irq15_w(state); break;
		default: break;
	}
}

void pc87317_device::drq_fdc_w(int state)
{
	if (!function_enabled(LDN_FDC))
		return;

	switch (m_ld[LDN_FDC][0x74] & 7)
	{
		case 0: m_isa->drq0_w(state); break;
		case 1: m_isa->drq1_w(state); break;
		case 2: m_isa->drq2_w(state); break;
		case 3: m_isa->drq3_w(state); break;
		default: break;
	}
}

uint8_t pc87317_device::dack_r(int line)
{
	if ((m_ld[LDN_FDC][0x74] & 7) == line)
	{
		m_last_dma_line = line;
		return m_fdc->dma_r();
	}
	return 0xff;
}

void pc87317_device::dack_w(int line, uint8_t data)
{
	if ((m_ld[LDN_FDC][0x74] & 7) == line)
	{
		m_last_dma_line = line;
		m_fdc->dma_w(data);
	}
}

void pc87317_device::eop_w(int state)
{
	if (m_last_dma_line >= 0 && (m_ld[LDN_FDC][0x74] & 7) == m_last_dma_line)
		m_fdc->tc_w(state == ASSERT_LINE);
}

/**************************************************************************************************
    Keyboard controller
**************************************************************************************************/

// The HLE 8042 always reports the system flag set; the BIOS tells a cold from a warm
// boot by it, so track it here: clear at power on, set by the self test or the command byte.
u8 pc87317_device::kbc_data_r(offs_t offset)
{
	return m_kbdc->data_r(0);
}

void pc87317_device::kbc_data_w(offs_t offset, u8 data)
{
	if (m_kbc_cmdbyte_next)
		m_kbc_sysflag = BIT(data, 2);
	m_kbc_cmdbyte_next = false;
	m_kbdc->data_w(0, data);
}

u8 pc87317_device::kbc_cmd_r(offs_t offset)
{
	return (m_kbdc->data_r(4) & ~0x04) | (m_kbc_sysflag ? 0x04 : 0x00);
}

void pc87317_device::kbc_cmd_w(offs_t offset, u8 data)
{
	m_kbc_cmdbyte_next = (data == 0x60);
	if (data == 0xaa)
		m_kbc_sysflag = true;
	m_kbdc->data_w(4, data);
}

/**************************************************************************************************
    RTC with banks
**************************************************************************************************/

u8 pc87317_device::rtc_bank_r(u8 index)
{
	const int bank = (m_rtc_dv == 0x30) ? 1 : (m_rtc_dv == 0x40) ? 2 : 0;

	if (index == 0x0a)
	{
		m_rtc->address_w(index);
		return (m_rtc->data_r() & ~0x70) | m_rtc_dv;
	}

	if (index < 0x40 || bank == 0)
	{
		m_rtc->address_w(index);
		return m_rtc->data_r();
	}

	const u8 reg = index & 0x3f;
	if (bank == 1)
	{
		switch (reg)
		{
			case 0x08: case 0x09: case 0x0a: case 0x10:
				return m_rtc_bank1[reg];
			case 0x13:
				return m_rtc_upper[m_rtc_bank1[0x10] & 0x7f];
			default:
				return 0x00;
		}
	}

	if (reg <= 0x11)
		return m_rtc_bank2[reg];
	return 0x00;
}

void pc87317_device::rtc_bank_w(u8 index, u8 data)
{
	const int bank = (m_rtc_dv == 0x30) ? 1 : (m_rtc_dv == 0x40) ? 2 : 0;

	if (index == 0x0a)
	{
		// the divider chain bits select the bank; the MC146818 core only knows bank 0, keep it running
		m_rtc_dv = data & 0x70;
		if (m_rtc_dv == 0x30 || m_rtc_dv == 0x40)
			data = (data & ~0x70) | 0x20;
		m_rtc->address_w(index);
		m_rtc->data_w(data);
		return;
	}

	if (index < 0x40 || bank == 0)
	{
		m_rtc->address_w(index);
		m_rtc->data_w(data);
		return;
	}

	const u8 reg = index & 0x3f;
	if (bank == 1)
	{
		switch (reg)
		{
			case 0x08: case 0x09: case 0x0a:
				m_rtc_bank1[reg] = data;
				break;
			case 0x10:
				m_rtc_bank1[reg] = data & 0x7f;
				break;
			case 0x13:
				m_rtc_upper[m_rtc_bank1[0x10] & 0x7f] = data;
				break;
			default:
				break;
		}
		return;
	}

	LOGRTC("APC register %02x = %02x\n", index, data);
	switch (reg)
	{
		case 0x02: case 0x0e:
			break;      // status registers are read only
		default:
			if (reg <= 0x11)
				m_rtc_bank2[reg] = data;
			break;
	}
}

u8 pc87317_device::rtc_r(offs_t offset)
{
	if (offset & 1)
		return rtc_bank_r(m_rtc_index);
	return m_rtc_index;
}

void pc87317_device::rtc_w(offs_t offset, u8 data)
{
	if (offset & 1)
		rtc_bank_w(m_rtc_index, data);
	else
		m_rtc_index = data & 0x7f;
}

/**************************************************************************************************
    GPIO ports
**************************************************************************************************/

u8 pc87317_device::gpio_r(offs_t offset)
{
	offset &= 7;
	const bool bank1 = BIT(m_card[0x22], 7);
	const int port = bank1 ? 2 : (offset >> 2);

	if (bank1 && offset < 4)
		return (offset < 3) ? m_gpio_bank1[offset] : 0xff;

	switch (offset & 3)
	{
		case 0:
		{
			// inputs return the pin, outputs the register
			const u8 pins = m_gpio_in_cb[port]();
			return (m_gpio_data[port] & m_gpio_dir[port]) | (pins & ~m_gpio_dir[port]);
		}
		case 1: return m_gpio_dir[port];
		case 2: return m_gpio_type[port];
		default: return m_gpio_pullup[port];
	}
}

void pc87317_device::gpio_w(offs_t offset, u8 data)
{
	offset &= 7;
	const bool bank1 = BIT(m_card[0x22], 7);
	const int port = bank1 ? 2 : (offset >> 2);

	if (bank1 && offset < 4)
	{
		if (offset < 3)
			m_gpio_bank1[offset] = data;
		return;
	}

	switch (offset & 3)
	{
		case 0: m_gpio_data[port] = data; break;
		case 1: m_gpio_dir[port] = data; break;
		case 2: m_gpio_type[port] = data; break;
		default: m_gpio_pullup[port] = data; break;
	}
	if ((offset & 3) <= 1)
	{
		LOG("GPIO port %d data %02x direction %02x\n", port + 1, m_gpio_data[port], m_gpio_dir[port]);
		m_gpio_out_cb[port](0, m_gpio_data[port] | ~m_gpio_dir[port]);
	}
}

/**************************************************************************************************
    Power management
**************************************************************************************************/

u8 pc87317_device::pm_r(offs_t offset)
{
	if (!(offset & 1))
		return m_pm_index;

	switch (m_pm_index)
	{
		case 0x03:
			// valid multiplier clock status follows the multiplier enable
			return (m_pm[0x03] & 0x7f) | (BIT(m_pm[0x03], 2) << 7);
		case 0x10:
			return 0x00;    // write only
		default:
			return (m_pm_index < 0x11) ? m_pm[m_pm_index] : 0xff;
	}
}

void pc87317_device::pm_w(offs_t offset, u8 data)
{
	if (!(offset & 1))
	{
		m_pm_index = data & 0x1f;
		return;
	}

	LOGPM("PM register %02x = %02x\n", m_pm_index, data);
	if (m_pm_index >= 0x11)
		return;

	m_pm[m_pm_index] = data;
	switch (m_pm_index)
	{
		case 0x00: case 0x01:
		case 0x08: case 0x09: case 0x0a: case 0x0b:
		case 0x0c: case 0x0d: case 0x0e: case 0x0f:
			map_functions();
			break;
		default:
			break;
	}
}

u8 pc87317_device::pm1_tmr_r(offs_t offset)
{
	// 24 bit ACPI timer at 3.579545 MHz, needs PMC3 bit 0
	if (!BIT(m_pm[0x04], 0))
		return 0;
	const u32 ticks = u32(machine().time().as_ticks(3'579'545)) & 0x00ffffff;
	return ticks >> ((offset & 3) * 8);
}

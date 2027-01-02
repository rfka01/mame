// license:BSD-3-Clause
// copyright-holders:Carl
// Commodore PC 10 / PC 20 / PC 30
/***************************************************************************
Commodore PC10 / PC20 / PC30
Links: http://www.zimmers.net/cbmpics/cpcs.html , https://de.wikipedia.org/wiki/Commodore_PC-10_bis_PC-60 , http://mingos-commodorepage.tumblr.com/post/123656301482/commodore-pc-20-beim-pc-20-handelt-es-sich-um
http://www.richardlagendijk.nl/cip/computer/item/pc20ii/de
Form Factor: Desktop
CPU: 8088 @ 4.77 MHz
RAM: 256K / 512K / 640K
BUS: 5x ISA
Video: MDA
Mass storage: PC10: 1 or 2x 5.25" 360K , PC20: 1x 360K + 10MB HD, PC30: 1x 360K + 20MB HD
On board ports: Floppy, serial, parallel, speaker
Options: 8087 FPU


Commodore PC-10 III
=============
Links: http://dostalgie.de/downloads/pc10III-20III/PC10III_OM_COMMODORE_EN_DE.pdf ; ftp://ftp.zimmers.net/pub/cbm-pc/documents/PC-8088-Information.txt
Info: PC10-III and PC20-III are the same machines - PC10 has two floppies, PC20 one floppy and one harddisk
Form Factor: Desktop
CPU: 8088 @ 4.77 MHz / 7.16 MHz / 9.54 MHz
RAM: 640K
Bus: 3x ISA
Video: On board (Paradise PVC4): MDA/Hercules/Alpha132 or CGA/Plantronics, selected by rear switch 2
Mass storage: 1x Floppy 5.25" 360K and (PC10) another 360K or (PC20) 3.5" harddisk
On board ports: Floppy, XTA(8-bit IDE) Harddisk, Mouse, serial, parallel, RTC, Speaker
Options: 8087 FPU
***************************************************************************/

#include "emu.h"

#include "cpu/i86/i86.h"
#include "bus/pc_kbd/keyboards.h"
#include "bus/pc_kbd/pc_kbdc.h"
#include "bus/isa/fdc.h"
#include "bus/isa/hdc.h"
#include "bus/rs232/hlemouse.h"
#include "bus/rs232/rs232.h"
#include "machine/fe2010.h"
#include "imagedev/floppy.h"
#include "machine/busmouse.h"
#include "machine/genpc.h"
#include "machine/i8087.h"
#include "machine/i8255.h"
#include "machine/ins8250.h"
#include "machine/msm6242.h"
#include "machine/pc_lpt.h"
#include "pc10iii_v.h"
#include "machine/nvram.h"
#include "softlist_dev.h"


namespace {

class compc_state : public driver_device
{
public:
	compc_state(const machine_config &mconfig, device_type type, const char *tag) :
		driver_device(mconfig, type, tag),
		m_maincpu(*this, "maincpu"),
		m_mb(*this, "mb"),
		m_dsw0(*this, "DSW0")
	{ }

	required_device<cpu_device> m_maincpu;
	required_device<pc_noppi_mb_device> m_mb;
	optional_ioport m_dsw0;

	u8 pio_portc_r();

	void compc(machine_config &config) ATTR_COLD;
	void compc1(machine_config &config) ATTR_COLD;
	void compc_io(address_map &map) ATTR_COLD;
	void compc_map(address_map &map) ATTR_COLD;
	void fe2010_io(address_map &map) ATTR_COLD;

protected:
	void fe2010_common(machine_config &config) ATTR_COLD;
};


// PC 10-III / PC 20-III: the on-board video adapter, serial and parallel
// ports, the RTC and the mouse port (Amiga mouse connector, Logitech bus
// mouse compatible registers) are switched on and moved by the
// configuration register at 230h.  The BIOS ("AUTOCONFIG") first looks for expansion cards and then puts
// the on-board ports on the remaining addresses, so they are overlaid on the
// ISA bus with taps instead of replacing the handlers of expansion cards.
class pc10iii_state : public compc_state
{
public:
	pc10iii_state(const machine_config &mconfig, device_type type, const char *tag) :
		compc_state(mconfig, type, tag),
		m_isabus(*this, "mb:isa"),
		m_lpt(*this, "lpt"),
		m_uart(*this, "uart"),
		m_rtc(*this, "rtc"),
		m_video(*this, "video"),
		m_mouse_ppi(*this, "mouse:ppi"),
		m_ndp(*this, "ndp"),
		m_sw(*this, "SW"),
		m_charrom(*this, "CHARROM"),
		m_npu_cfg(*this, "NPU"),
		m_config(0),
		m_npu(false),
		m_uart_irq(0)
	{ }

	void pc10iii(machine_config &config) ATTR_COLD;

protected:
	virtual void machine_start() override ATTR_COLD;
	virtual void machine_reset() override ATTR_COLD;

private:
	// configuration register 230h
	enum : u8
	{
		CFG_LPT    = 0x03, // 0 off, 1 3BCh, 2 378h, 3 278h
		CFG_COM    = 0x0c, // 0 off, 1 2F8h, 2 3F8h, 3 reserved
		CFG_MOUSE  = 0x10,
		CFG_RTC    = 0x40,
		CFG_VENB_N = 0x80  // write: on-board video enable (active low); read: on-board video is monochrome
	};

	required_device<isa8_device> m_isabus;
	required_device<pc_lpt_device> m_lpt;
	required_device<ins8250_device> m_uart;
	required_device<msm6242_device> m_rtc;
	required_device<pc10iii_video_device> m_video;
	required_device<i8255_device> m_mouse_ppi;
	required_device<i8087_device> m_ndp;
	required_ioport m_sw;
	required_ioport m_charrom;
	required_ioport m_npu_cfg;

	u8 m_config;
	bool m_npu;         // 8087 in its socket
	int m_uart_irq;
	memory_passthrough_handler m_taps;

	void pc10iii_io(address_map &map) ATTR_COLD;

	u8 config_r();
	void config_w(u8 data);
	offs_t lpt_base() const;
	offs_t com_base() const;
	void uart_irq_w(int state);
	void update_uart_irq();
	void install_taps();
};


u8 compc_state::pio_portc_r()
{
	u8 data;
	if(BIT(m_mb->pc_ppi_portb_r(), 3))
	{
		/* read hi nibble of S2 */
		data = (m_dsw0->read() >> 4) & 0x0f;
	}
	else
	{
		/* read lo nibble of S2 */
		data = m_dsw0->read() & 0x0f;
	}
	if(m_mb->pit_out2())
		data |= 0x20;
	return data;
}

static INPUT_PORTS_START(compc)
	PORT_START("DSW0") /* IN1 */
	PORT_DIPNAME( 0xc0, 0x40, "Number of floppy drives")
	PORT_DIPSETTING(    0x00, "1" )
	PORT_DIPSETTING(    0x40, "2" )
	PORT_DIPSETTING(    0x80, "3" )
	PORT_DIPSETTING(    0xc0, "4" )
	PORT_DIPNAME( 0x30, 0x30, "Graphics adapter")
	PORT_DIPSETTING(    0x00, "EGA/VGA" )
	PORT_DIPSETTING(    0x10, "Color 40x25" )
	PORT_DIPSETTING(    0x20, "Color 80x25" )
	PORT_DIPSETTING(    0x30, "Monochrome" )
	PORT_DIPNAME( 0x0c, 0x04, "System RAM") // switches 3 and 4, has to match the installed RAM
	PORT_DIPSETTING(    0x00, "128K" )
	PORT_DIPSETTING(    0x04, "256K" )
	PORT_DIPSETTING(    0x08, "512K" )
	PORT_DIPSETTING(    0x0c, "640K" )
	PORT_DIPNAME( 0x02, 0x00, "8087 installed")
	PORT_DIPSETTING(    0x00, DEF_STR(No) )
	PORT_DIPSETTING(    0x02, DEF_STR(Yes) )
	PORT_DIPNAME( 0x01, 0x01, "Boot from floppy")
	PORT_DIPSETTING(    0x01, DEF_STR(Yes) )
	PORT_DIPSETTING(    0x00, DEF_STR(No) )
INPUT_PORTS_END

// configuration switches on the rear panel; switches 1 and 2 are read at reset
static INPUT_PORTS_START(pc10iii)
	PORT_START("SW")
	PORT_DIPNAME( 0x01, 0x01, "Character set") PORT_DIPLOCATION("SW:1")
	PORT_DIPSETTING(    0x01, "USA/Europe" )
	PORT_DIPSETTING(    0x00, "Scandinavian" )
	PORT_DIPNAME( 0x02, 0x00, "On-board video adapter") PORT_DIPLOCATION("SW:2")
	PORT_DIPSETTING(    0x02, "Monochrome" )
	PORT_DIPSETTING(    0x00, "Color" )
	// switches 3 and 4 drive the FE2010A VID0 and VID1 pins
	PORT_DIPNAME( 0x0c, 0x04, "Default video mode") PORT_DIPLOCATION("SW:3,4")
	PORT_DIPSETTING(    0x0c, "Monochrome" )
	PORT_DIPSETTING(    0x04, "80 column color" )
	PORT_DIPSETTING(    0x08, "40 column color" )
	PORT_DIPSETTING(    0x00, "No monitor" )

	PORT_START("CHARROM")
	PORT_CONFNAME( 0x03, 0x01, "Character ROM")
	PORT_CONFSETTING(    0x00, "318086-01 (USA only)" )
	PORT_CONFSETTING(    0x01, "318086-02" )
	PORT_CONFSETTING(    0x02, "318086-03" )

	// the socket next to the CPU takes an 8087 (8087-1 for 9.54 MHz); the BIOS finds it by itself
	PORT_START("NPU")
	PORT_CONFNAME( 0x01, 0x00, "8087 math coprocessor")
	PORT_CONFSETTING(    0x00, "Not installed" )
	PORT_CONFSETTING(    0x01, "Installed" )
INPUT_PORTS_END

void compc_state::compc_map(address_map &map)
{
	map.unmap_value_high();
	map(0xf0000, 0xfffff).rom().region("bios", 0);
}

void compc_state::compc_io(address_map &map)
{
	map.unmap_value_high();
	map(0x0000, 0x00ff).m(m_mb, FUNC(pc_noppi_mb_device::map));
	map(0x0062, 0x0062).r(FUNC(compc_state::pio_portc_r));
}

void compc_state::fe2010_io(address_map &map)
{
	map.unmap_value_high();
	map(0x0000, 0x00ff).m(m_mb, FUNC(fe2010_device::map));
}

void pc10iii_state::pc10iii_io(address_map &map)
{
	fe2010_io(map);
	// 231h only exists on later boards (the BIOS tests it as a scratch register), its function is unknown
	// BIOS 4.38 and later keep their SETUP data in the first sector of the hard disk
	map(0x0230, 0x0230).rw(FUNC(pc10iii_state::config_r), FUNC(pc10iii_state::config_w));
}


void pc10iii_state::machine_start()
{
	save_item(NAME(m_config));
	save_item(NAME(m_uart_irq));
	save_item(NAME(m_npu));
}

void pc10iii_state::machine_reset()
{
	// the on-board video adapter is monochrome or color depending on rear switch 2
	m_video->set_mono(BIT(m_sw->read(), 1));
	m_video->set_charset_us(BIT(m_sw->read(), 0));
	m_video->set_chargen_bank(m_charrom->read() * 0x8000);
	m_video->set_enable(true);

	m_config = 0;
	m_uart_irq = 0;
	update_uart_irq();

	// an empty socket leaves the ESC instructions without effect and the TEST input inactive
	m_npu = BIT(m_npu_cfg->read(), 0);
	if (!m_npu)
		m_maincpu->set_input_line(INPUT_LINE_TEST, CLEAR_LINE);

	// expansion cards install their handlers when they start or reset, so overlay the taps afterwards
	install_taps();
}

void pc10iii_state::install_taps()
{
	address_space &io = m_maincpu->space(AS_IO);
	m_taps.remove();

	// parallel port: 3 registers at 3BCh, 378h or 278h
	for (offs_t base : { 0x3bc, 0x378, 0x278 })
	{
		io.install_read_tap(base, base + 2, "onboard_lpt_r",
				[this, base] (offs_t offset, u8 &data, u8 mem_mask) { if (lpt_base() == base) data = m_lpt->read(offset - base); },
				&m_taps);
		io.install_write_tap(base, base + 2, "onboard_lpt_w",
				[this, base] (offs_t offset, u8 &data, u8 mem_mask) { if (lpt_base() == base) m_lpt->write(offset - base, data); },
				&m_taps);
	}

	// serial port: 8 registers at 3F8h or 2F8h
	for (offs_t base : { 0x3f8, 0x2f8 })
	{
		io.install_read_tap(base, base + 7, "onboard_com_r",
				[this, base] (offs_t offset, u8 &data, u8 mem_mask) { if (com_base() == base) data = m_uart->ins8250_r(offset - base); },
				&m_taps);
		io.install_write_tap(base, base + 7, "onboard_com_w",
				[this, base] (offs_t offset, u8 &data, u8 mem_mask) { if (com_base() == base) m_uart->ins8250_w(offset - base, data); },
				&m_taps);
	}

	// video adapter: B0000h-BFFFFh, 3B0h-3BBh/3BFh (monochrome) or 3D0h-3DFh (color)
	address_space &mem = m_maincpu->space(AS_PROGRAM);
	mem.install_read_tap(0xb0000, 0xbffff, "onboard_video_mem_r",
			[this] (offs_t offset, u8 &data, u8 mem_mask) { if (m_video->mem_decoded(offset - 0xb0000)) data = m_video->mem_r(offset - 0xb0000); },
			&m_taps);
	mem.install_write_tap(0xb0000, 0xbffff, "onboard_video_mem_w",
			[this] (offs_t offset, u8 &data, u8 mem_mask) { if (m_video->mem_decoded(offset - 0xb0000)) m_video->mem_w(offset - 0xb0000, data); },
			&m_taps);
	io.install_read_tap(0x3b0, 0x3df, "onboard_video_io_r",
			[this] (offs_t offset, u8 &data, u8 mem_mask) { if (m_video->io_decoded(offset - 0x3b0)) data = m_video->io_r(offset - 0x3b0); },
			&m_taps);
	io.install_write_tap(0x3b0, 0x3df, "onboard_video_io_w",
			[this] (offs_t offset, u8 &data, u8 mem_mask) { if (m_video->io_decoded(offset - 0x3b0)) m_video->io_w(offset - 0x3b0, data); },
			&m_taps);

	// bus mouse interface at 23Ch
	io.install_read_tap(0x23c, 0x23f, "onboard_mouse_r",
			[this] (offs_t offset, u8 &data, u8 mem_mask) { if (m_config & CFG_MOUSE) data = m_mouse_ppi->read(offset - 0x23c); },
			&m_taps);
	io.install_write_tap(0x23c, 0x23f, "onboard_mouse_w",
			[this] (offs_t offset, u8 &data, u8 mem_mask) { if (m_config & CFG_MOUSE) m_mouse_ppi->write(offset - 0x23c, data); },
			&m_taps);

	// real-time clock: OKI 6242 at 2C0h
	io.install_read_tap(0x2c0, 0x2cf, "onboard_rtc_r",
			[this] (offs_t offset, u8 &data, u8 mem_mask) { if (m_config & CFG_RTC) data = (data & 0xf0) | m_rtc->read(offset - 0x2c0); },
			&m_taps);
	io.install_write_tap(0x2c0, 0x2cf, "onboard_rtc_w",
			[this] (offs_t offset, u8 &data, u8 mem_mask) { if (m_config & CFG_RTC) m_rtc->write(offset - 0x2c0, data); },
			&m_taps);
}

u8 pc10iii_state::config_r()
{
	// bit 7 tells whether the on-board video adapter is set up as monochrome (rear switch 2)
	return (m_config & ~CFG_VENB_N) | (m_video->mono() ? CFG_VENB_N : 0);
}

void pc10iii_state::config_w(u8 data)
{
	if ((data ^ m_config) & ~CFG_VENB_N)
		logerror("config %02x: LPT %s, COM %s, mouse %s, RTC %s, video %s\n", data,
				std::array<char const *, 4>{ "off", "3BCh", "378h", "278h" }[data & CFG_LPT],
				std::array<char const *, 4>{ "off", "2F8h", "3F8h", "reserved" }[(data & CFG_COM) >> 2],
				(data & CFG_MOUSE) ? "on" : "off", (data & CFG_RTC) ? "on" : "off", (data & CFG_VENB_N) ? "off" : "on");

	m_config = data;
	m_video->set_enable(!(data & CFG_VENB_N));
	update_uart_irq();
}

offs_t pc10iii_state::lpt_base() const
{
	static constexpr offs_t base[4] = { 0, 0x3bc, 0x378, 0x278 };
	return base[m_config & CFG_LPT];
}

offs_t pc10iii_state::com_base() const
{
	static constexpr offs_t base[4] = { 0, 0x2f8, 0x3f8, 0 };
	return base[(m_config & CFG_COM) >> 2];
}

void pc10iii_state::uart_irq_w(int state)
{
	m_uart_irq = state;
	update_uart_irq();
}

void pc10iii_state::update_uart_irq()
{
	// COM1 (3F8h) interrupts on IRQ4, COM2 (2F8h) on IRQ3
	m_isabus->irq4_w((com_base() == 0x3f8) ? m_uart_irq : 0);
	m_isabus->irq3_w((com_base() == 0x2f8) ? m_uart_irq : 0);
}

void compc_state::compc(machine_config &config)
{
	// the original PC 10 / PC 20 has discrete Intel peripherals, no Faraday chipset
	I8088(config, m_maincpu, XTAL(14'318'181)/3);
	m_maincpu->set_addrmap(AS_PROGRAM, &compc_state::compc_map);
	m_maincpu->set_addrmap(AS_IO, &compc_state::compc_io);
	m_maincpu->set_irq_acknowledge_callback("mb:pic8259", FUNC(pic8259_device::inta_cb));

	PCNOPPI_MOTHERBOARD(config, m_mb).set_cputag(m_maincpu);
	m_mb->int_callback().set_inputline(m_maincpu, 0);
	m_mb->nmi_callback().set_inputline(m_maincpu, INPUT_LINE_NMI);
	m_mb->kbdclk_callback().set("keyboard", FUNC(pc_kbdc_device::clock_write_from_mb));
	m_mb->kbddata_callback().set("keyboard", FUNC(pc_kbdc_device::data_write_from_mb));
	// the Phoenix BIOS timer 2 test needs counters to load while their gate is low, which MAME's 8253 only does in its FE2010 variant
	config.device_remove("mb:pit8253");
	fe2010_pit_device &pit(FE2010_PIT(config, "mb:pit8253"));
	pit.set_clk<0>(XTAL(14'318'181)/12.0); /* heartbeat IRQ */
	pit.out_handler<0>().set("mb:pic8259", FUNC(pic8259_device::ir0_w));
	pit.set_clk<1>(XTAL(14'318'181)/12.0); /* dram refresh */
	pit.out_handler<1>().set(m_mb, FUNC(pc_noppi_mb_device::pc_pit8253_out1_changed));
	pit.set_clk<2>(XTAL(14'318'181)/12.0); /* pio port c pin 4, and speaker polling enough */
	pit.out_handler<2>().set(m_mb, FUNC(pc_noppi_mb_device::pc_pit8253_out2_changed));

	// FIXME: determine ISA bus clock
	ISA8_SLOT(config, "isa1", 0, "mb:isa", pc_isa8_cards, "mda", false);
	ISA8_SLOT(config, "isa2", 0, "mb:isa", pc_isa8_cards, "lpt", false);
	ISA8_SLOT(config, "isa3", 0, "mb:isa", pc_isa8_cards, "com", false);
	ISA8_SLOT(config, "isa4", 0, "mb:isa", pc_isa8_cards, "fdc_xt", false);

	pc_kbdc_device &pc_kbdc(PC_KBDC(config, "keyboard", pc_xt_keyboards, STR_KBD_IBM_PC_XT_83));
	pc_kbdc.out_clock_cb().set(m_mb, FUNC(pc_noppi_mb_device::keyboard_clock_w));
	pc_kbdc.out_data_cb().set(m_mb, FUNC(pc_noppi_mb_device::keyboard_data_w));

	/* internal ram */
	RAM(config, RAM_TAG).set_default_size("256K").set_extra_options("512K, 640K");

	/* software lists */
	SOFTWARE_LIST(config, "disk_list").set_original("ibm5150");
}

// the default video card is an MDA, so the VID0/VID1 inputs read as monochrome
static DEVICE_INPUT_DEFAULTS_START( fe2010_mono )
	DEVICE_INPUT_DEFAULTS("VID", 0x03, 0x03)
DEVICE_INPUT_DEFAULTS_END

void compc_state::fe2010_common(machine_config &config)
{
	m_maincpu->set_addrmap(AS_PROGRAM, &compc_state::compc_map);
	m_maincpu->set_addrmap(AS_IO, &compc_state::fe2010_io);
	m_maincpu->set_irq_acknowledge_callback("mb:pic8259", FUNC(pic8259_device::inta_cb));

	m_mb->set_cputag(m_maincpu);
	m_mb->int_callback().set_inputline(m_maincpu, 0);
	m_mb->nmi_callback().set_inputline(m_maincpu, INPUT_LINE_NMI);
	m_mb->kbdclk_callback().set("keyboard", FUNC(pc_kbdc_device::clock_write_from_mb));
	m_mb->kbddata_callback().set("keyboard", FUNC(pc_kbdc_device::data_write_from_mb));
	m_mb->set_input_default(DEVICE_INPUT_DEFAULTS_NAME(fe2010_mono));

	// FIXME: PC-1: video, floppy, serial and parallel ports are on board
	ISA8_SLOT(config, "isa1", 0, "mb:isa", pc_isa8_cards, "mda", false);
	ISA8_SLOT(config, "isa2", 0, "mb:isa", pc_isa8_cards, "lpt", false);
	ISA8_SLOT(config, "isa3", 0, "mb:isa", pc_isa8_cards, "com", false);
	ISA8_SLOT(config, "isa4", 0, "mb:isa", pc_isa8_cards, "fdc_xt", false);

	pc_kbdc_device &pc_kbdc(PC_KBDC(config, "keyboard", pc_xt_keyboards, STR_KBD_IBM_PC_XT_83));
	pc_kbdc.out_clock_cb().set(m_mb, FUNC(fe2010_device::keyboard_clock_w));
	pc_kbdc.out_data_cb().set(m_mb, FUNC(fe2010_device::keyboard_data_w));

	RAM(config, RAM_TAG).set_default_size("640K").set_extra_options("256K, 512K");

	SOFTWARE_LIST(config, "disk_list").set_original("ibm5150");
}

// the serial port takes any serial mouse as well
static void pc10iii_serial(device_slot_interface &device)
{
	default_rs232_devices(device);
	device.option_add("microsoft_mouse", MSFT_HLE_SERIAL_MOUSE);
	device.option_add("logitech_mouse",  LOGITECH_HLE_SERIAL_MOUSE);
	device.option_add("wheel_mouse",     WHEEL_HLE_SERIAL_MOUSE);
	device.option_add("rotatable_mouse", ROTATABLE_HLE_SERIAL_MOUSE);
}

static void pc10iii_fdc(device_slot_interface &device)
{
	device.option_add("fdc", ISA8_FDC_XT);
}

static void pc10iii_xta(device_slot_interface &device)
{
	device.option_add("xta", ISA8_XTA_ONBOARD);
}

void pc10iii_state::pc10iii(machine_config &config)
{
	// FE2010A, 4.77 / 7.16 / 9.54 MHz
	i8088_cpu_device &cpu(I8088(config, m_maincpu, XTAL(28'636'363)/6));
	FE2010A(config, m_mb, XTAL(28'636'363));
	fe2010_common(config);
	m_maincpu->set_addrmap(AS_IO, &pc10iii_state::pc10iii_io);

	// optional 8087 in the socket next to the CPU, its INT output goes to the FE2010A NMI logic
	cpu.esc_opcode_handler().set([this] (u32 data) { if (m_npu) m_ndp->insn_w(data); });
	cpu.esc_data_handler().set([this] (u32 data) { if (m_npu) m_ndp->addr_w(data); });
	I8087(config, m_ndp, XTAL(28'636'363)/6);
	m_ndp->set_space_88(m_maincpu, AS_PROGRAM);
	m_ndp->irq().set([this] (int state) { if (m_npu) downcast<fe2010_device &>(*m_mb).npu_int_w(state); });
	m_ndp->busy().set([this] (int state) { if (m_npu) m_maincpu->set_input_line(INPUT_LINE_TEST, state); });

	downcast<fe2010_device &>(*m_mb).vid_callback().set_ioport("SW").rshift(2);

	// video, floppy, serial and parallel ports are on board, leaving three expansion slots
	config.device_remove("isa1");
	config.device_remove("isa2");
	config.device_remove("isa3");
	config.device_remove("isa4");
	ISA8_SLOT(config, "isa1", 0, "mb:isa", pc_isa8_cards, nullptr, false);
	ISA8_SLOT(config, "isa2", 0, "mb:isa", pc_isa8_cards, nullptr, false);
	ISA8_SLOT(config, "isa3", 0, "mb:isa", pc_isa8_cards, nullptr, false);

	// SMC FDC9268 floppy disk controller (upd765 compatible with data separator); 5.25" 360K and 3.5" 720K drives
	ISA8_SLOT(config, "fdc", 0, "mb:isa", pc10iii_fdc, "fdc", true).set_option_machine_config("fdc",
			[] (device_t *device) { device->subdevice<floppy_connector>("fdc:1")->set_default_option("35dd"); }); // drive B: is a 3.5" drive

	// on-board XTA hard disk interface (CN202), the WD IDE Superbios is part of the system BIOS;
	// an empty slot corresponds to jumper JMP208 in position A (no Commodore hard disk)
	ISA8_SLOT(config, "xta", 0, "mb:isa", pc10iii_xta, "xta", false);

	// Paradise PVC4
	PC10III_VIDEO(config, m_video);
	m_video->set_chargen("gfx1");

	// Paradise PPC1 parallel port
	PC_LPT(config, m_lpt);
	m_lpt->irq_handler().set(m_isabus, FUNC(isa8_device::irq7_w));

	// WD8250 serial port
	INS8250(config, m_uart, XTAL(1'843'200));
	m_uart->out_tx_callback().set("serport", FUNC(rs232_port_device::write_txd));
	m_uart->out_dtr_callback().set("serport", FUNC(rs232_port_device::write_dtr));
	m_uart->out_rts_callback().set("serport", FUNC(rs232_port_device::write_rts));
	m_uart->out_int_callback().set(FUNC(pc10iii_state::uart_irq_w));

	rs232_port_device &serport(RS232_PORT(config, "serport", pc10iii_serial, nullptr));
	serport.rxd_handler().set(m_uart, FUNC(ins8250_uart_device::rx_w));
	serport.dcd_handler().set(m_uart, FUNC(ins8250_uart_device::dcd_w));
	serport.dsr_handler().set(m_uart, FUNC(ins8250_uart_device::dsr_w));
	serport.ri_handler().set(m_uart, FUNC(ins8250_uart_device::ri_w));
	serport.cts_handler().set(m_uart, FUNC(ins8250_uart_device::cts_w));

	MSM6242(config, m_rtc, XTAL(32'768)).set_year0(1980); // OKI 6242 (U401), the BIOS counts the years from 1980

	// mouse port (5720 chip), IRQ 2: the connector takes Amiga mice (Commodore 1352, two buttons),
	// the counters are read through a Logitech bus mouse compatible interface
	BUS_MOUSE(config, "mouse").set_irq_line(2).extint_callback().set(m_isabus, FUNC(isa8_device::irq2_w));
}

void compc_state::compc1(machine_config &config)
{
	// PC-1 at 4.77 MHz: FE2010 (the 10 MHz version has an FE2010A)
	I8088(config, m_maincpu, XTAL(14'318'181)/3);
	FE2010(config, m_mb, XTAL(14'318'181));
	fe2010_common(config);
}

ROM_START(compc10)
	ROM_REGION(0x10000, "bios", 0)
	ROM_DEFAULT_BIOS("v205")
	ROM_SYSTEM_BIOS(0, "v201", "v2.01")
	ROMX_LOAD("bios2.01-380258-01.bin", 0xc000, 0x4000, CRC(921de6aa) SHA1(eb6c3fe4200cb40da20131b264521ba9f82021b2), ROM_BIOS(0))
	ROM_SYSTEM_BIOS(1, "v203", "v2.03")
	ROMX_LOAD("380258-03", 0xc000, 0x4000, CRC(fbe53865) SHA1(a6d6433c055d1c328f71403a2ed2fd5908c23d40), ROM_BIOS(1))
	ROM_SYSTEM_BIOS(2, "v205", "v2.05")
	ROMX_LOAD("380258-04", 0xc000, 0x4000, CRC(e61084da) SHA1(dfb360a6ec6cb1250d8a6243f12a0d702e8479cb), ROM_BIOS(2))
	ROM_SYSTEM_BIOS(3, "v12", "Rev. 1.2")
	ROMX_LOAD("cbm-pc10-bios-v-380204-01c-u44.bin", 0xe000, 0x2000, CRC(5257356e) SHA1(a8edd33db6c746bd7cdb20ba357bbe98074327c9), ROM_BIOS(3)) // 380204-01C, 1984
ROM_END

// Note: Commodore PC20-III, PC10-III and COLT share the same BIOS
ROM_START(pc10iii)
	ROM_DEFAULT_BIOS("v441")
	ROM_SYSTEM_BIOS(0, "v435", "v4.35")
	ROM_SYSTEM_BIOS(1, "v435c", "v4.35c")
	ROM_SYSTEM_BIOS(2, "v436", "v4.36")
	ROM_SYSTEM_BIOS(3, "v436b", "v4.36b")
	ROM_SYSTEM_BIOS(4, "v436c", "v4.36c")
	ROM_SYSTEM_BIOS(5, "v438", "v4.38")
	ROM_SYSTEM_BIOS(6, "v439", "v4.39")
	ROM_SYSTEM_BIOS(7, "v440", "v4.40")
	ROM_SYSTEM_BIOS(8, "v441", "v4.41")
	ROM_SYSTEM_BIOS(9, "v436wd", "v4.36 with WD IDE Superbios 2.0")
	ROM_SYSTEM_BIOS(10, "v437t", "v4.37 test version with WD IDE Superbios 2.0")

	ROM_REGION(0x10000, "bios", 0)
	ROMX_LOAD("318085-01.u201", 0x8000, 0x8000, CRC(be752d1e) SHA1(5e5e63cd6d6269816cd691602e4c4d209fe3df67), ROM_BIOS(0))
	ROMX_LOAD("318085-01_pc-3_bios_4.35c.bin", 0x8000, 0x8000, CRC(adbc4ab7) SHA1(c157e5bc115906705849f185e4fe8e42ab28930c), ROM_BIOS(1))
	ROMX_LOAD("318085-02.u201", 0x8000, 0x8000, CRC(db0c9d04) SHA1(1314ce606840f4f78e58e5f78909e8971387f387), ROM_BIOS(2))
	ROMX_LOAD("318085-03.u201", 0x8000, 0x8000, CRC(559e6b76) SHA1(cdfd4781f3520db7f5111469ebb29c10b39ab587), ROM_BIOS(3))
	ROMX_LOAD("318085-04.u201", 0x8000, 0x8000, CRC(f81e67f0) SHA1(b46613cb5c6ac4beb769778bc35f81777ebe02e1), ROM_BIOS(4))
	ROMX_LOAD("318085-05.u201", 0x8000, 0x8000, CRC(ae9e6a31) SHA1(853ee251cf230818c407a8d13ef060a21c90a8c1), ROM_BIOS(5))
	ROMX_LOAD("318085-06.u201", 0x8000, 0x8000, CRC(1901993c) SHA1(f75060c1c442376bd42c61e74fa9eee053351791), ROM_BIOS(6))
	ROMX_LOAD("318085-07.u201", 0x8000, 0x8000, CRC(505d52b0) SHA1(f717c6ab791d51f35e1c38ffbc81a44075b5f2f8), ROM_BIOS(7))
	ROMX_LOAD("318085-08.u201", 0x8000, 0x8000, CRC(7e228dc8) SHA1(958dfdd637bd31c01b949fac729d6973a7e630bc), ROM_BIOS(8))
	ROMX_LOAD("cbm-pc10c-bios-v4.36-wdide-318085-02.bin", 0x8000, 0x8000, CRC(586cbd7c) SHA1(4398bb5406ec2f8f04978883f207f9cfb229c4e7), ROM_BIOS(9))
	ROMX_LOAD("cbm-pc10c-bios-v4.37test-318085-03.bin", 0x8000, 0x8000, CRC(8d336610) SHA1(86f0344cc2190b2f1577a7a187b0e3d0f1db553f), ROM_BIOS(10))

	// character generators (A14 selects the character set with rear switch 1, see pc10iii_v.cpp), chosen with the "Character ROM" setting
	ROM_REGION(0x18000, "gfx1", 0)
	// 318086-01: USA only (16K, without A14); came with BIOS 4.35c
	ROM_LOAD("318086-01_p10c_164a.bin", 0x00000, 0x4000, CRC(ee6c27f0) SHA1(e769cc3a49a1d708bd74eb4ac85bb6ea67220d38))
	ROM_RELOAD(                         0x04000, 0x4000)
	// 318086-02: Scandinavian (code page 865) and USA (code page 437); also found in a PC 10 SD
	// another dump (CRC 7ff2c561) differs in the unused A13 half
	ROM_LOAD("318086-02.u607",          0x08000, 0x8000, CRC(b406651c) SHA1(856f58353391a74a06ebb8ec9f8333d7d69e5fd6))
	// 318086-03: like 318086-02 with redrawn zero, ae and o slash glyphs in the Scandinavian set
	ROM_LOAD("318086-03.u607",          0x10000, 0x8000, CRC(f195a38b) SHA1(0e90e60ee00c64aa17673267294f5e83f136db93))
ROM_END


/*********************************************************** Commodore PC-1 ***

Links: http://www.amiga-stuff.com/hardware/pc-i.html , http://www.zimmers.net/cbmpics/cpci.html
Form Factor: Desktop
CPU: 8088 @ 4.77 MHz
RAM: 512K / 640K
Bus: Proprietary expansion slot, carrying almost all ISA signals
Video: On board, MDA/Hercules/CGA
Mass storage: 1x 5.25" 360K
On board ports: Floppy, floppy expansion (for Amiga A1010/1011 (720 KB, 3.5") or A1020 (360 KB, 5.25" drives), speaker (but no speaker fitted), mouse,
Options: 8087 FPU
Expansion: Expansion box: 2x ISA

******************************************************************************/

ROM_START( compc1 )
	ROM_DEFAULT_BIOS("bios12")
	ROM_REGION(0x10000, "bios", 0)
	ROM_SYSTEM_BIOS(0, "bios11", "PC-1 BIOS Rev. 1.1")
	ROMX_LOAD("pc1_bios.bin", 0xc000, 0x4000, CRC(e37367c8) SHA1(9aac9c38b4ebdb9a740e393199c2eff75a0bde03), ROM_BIOS(0))
	ROM_SYSTEM_BIOS(1, "bios12", "PC-1 BIOS Rev. 1.2")
	ROMX_LOAD("cbm-pci-bios-v1.2-380270-02.bin", 0xc000, 0x4000, CRC(7f744f87) SHA1(07f94a7e8ca4ddd1c738b304d24358711b4cd2ca), ROM_BIOS(1))
	ROM_REGION(0x8000, "gfx1", 0)
	ROM_LOAD("pc1_char.bin", 0x0000, 0x4000, CRC(ee6c27f0) SHA1(e769cc3a49a1d708bd74eb4ac85bb6ea67220d38))
ROM_END

} // anonymous namespace


//    YEAR  NAME     PARENT   COMPAT  MACHINE  INPUT     CLASS        INIT        COMPANY                        FULLNAME               FLAGS
COMP( 1984, compc10, ibm5150, 0,      compc,   compc,    compc_state, empty_init, "Commodore Business Machines", "Commodore PC 10",     MACHINE_NOT_WORKING )
COMP( 1987, pc10iii, ibm5150, 0,      pc10iii, pc10iii,  pc10iii_state, empty_init, "Commodore Business Machines", "Commodore PC-10 III", MACHINE_NOT_WORKING )
COMP( 198?, compc1,  ibm5150, 0,      compc1,  0,        compc_state, empty_init, "Commodore Business Machines", "PC-1",                MACHINE_NOT_WORKING )

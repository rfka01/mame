// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    Siemens Nixdorf PCD-5ND notebook (1995)

    Main board DADK5MBBF5 REV:3E, display/video board DADK5WB1B01 REV:3B.
    The PCD-4ND is the i486 sister model in the same case.

    - CPU: Intel Pentium P54C/LM, 75 or 90 MHz, 256 KiB L2 cache
      (emulated as the 90 MHz model)
    - Chipset: ACC Micro 2057 + ACC Micro 2016 (U9), the BIOS calls it
      "ACC2066", configuration registers at $f2/$f3; QUANTA 4J5582UH05 gate array
    - RAM: 8 MiB on board, one slot for 8, 16 or 32 MiB modules (slot "memslot")
    - Video: Chips & Technologies F65545 on VL-Bus, 1 MiB (2x Toshiba TC514260BJL-70),
      TFT colour panel 640x480 or 800x600, DSTN 800x600, external VGA
    - Super I/O: National PC87334VLJ (FDC, 2x UART incl. IrDA, EPP parallel),
      configured thru $398/$399; POST writes FER=4F PTR=88 FAR=10 FCR=01 IRC=37,
      later FER=4B FAR=00 (UART2 off) with the default setup
    - RTC: Dallas DS12885Q (128 bytes CMOS)
    - Keyboard/power management controller: 8051 family MCU running
      Phoenix MultiKey "DK5Q3E21 1995-10-26" from an external 27C256 (U21)
    - Audio: ESS ES688 (Sound Blaster Pro compatible)
    - PCMCIA: 2x type II or 1x type III
    - 86 key keyboard, 19 mm trackball (PS/2 mouse)
    - BIOS: Phoenix 4.0 "Pentium Version 1.03", 128 KiB flash (Intel N28F010, U5),
      holds the compressed system BIOS, the C&T 284.10 VGA BIOS and
      PhoenixMISER (suspend to disk)

    Panel type:
    The system BIOS asks the keyboard controller for the panel ID (command
    DA 9C), stores it in CMOS $41 bits 2-0 and returns it to the VGA BIOS thru
    INT 15h AX=5F40h, translated with this table:
      ID 0 -> C&T panel #6, 640x480 18-bit TFT
      ID 1 -> C&T panel #8, 800x600 TFT
      ID 2 -> C&T panel #4, 800x600 DSTN
      ID 3-5 -> C&T panel #5, 640x480 Sharp TFT
      ID 6 -> C&T panel #3, 640x480 DSTN
      ID 7 -> C&T panel #1, 640x480 monochrome STN
    The VGA BIOS then programs the panel size into the F65545 (XR1C/XR65/XR68).

    ACC configuration register $02 (shadow RAM for E0000-FFFFF), as used by POST:
      bit 3: shadow RAM write enable
      bit 4: read from shadow RAM instead of the flash
      bit 5: shadow RAM write protect
    The BIOS decompresses the VGA BIOS to E000, later moves it to C000 and puts
    a 4 KiB option ROM at E900; C0000-DFFFF is treated as plain RAM here
    (D0000-DFFFF becomes SMRAM in SMM, see below).

    TODO:
    - ACC chipset beyond shadowing, SMM and DRAM bank decoding: cache, power
      management timers and their SMI sources
    - keyboard controller MCU (8051 with the host interfaces and output
      latches in the QUANTA gate array), the SNI specific commands are
      answered by a high level stand-in
    - IDE decoding of the PC87334, PCMCIA, ES688, IrDA, docking unit
    - BitBLT engine of the F65545 (Windows driver)

***************************************************************************/

#include "emu.h"

#include "bus/isa/isa_cards.h"
#include "bus/rs232/rs232.h"
#include "cpu/i386/i386.h"
#include "machine/8042kbdc.h"
#include "machine/at.h"
#include "machine/ds128x.h"
#include "machine/pc87334.h"
#include "machine/pckeybrd.h"
#include "video/pc_vga_chips.h"

#include "screen.h"

#include "pcd5nd.lh"

#define LOG_ACC     (1U << 1)
#define LOG_KBC     (1U << 2)

#define VERBOSE (0)
#include "logmacro.h"

#define LOGACC(...) LOGMASKED(LOG_ACC, __VA_ARGS__)
#define LOGKBC(...) LOGMASKED(LOG_KBC, __VA_ARGS__)


/***************************************************************************
    Memory expansion

    8 MiB on board (bank 0), one slot for an 8, 16 or 32 MiB module.
    The 16 MiB module carries two 8 MiB banks, the 32 MiB module one bank.
***************************************************************************/

class pcd5nd_memory_module_device : public device_t
{
public:
	u8 bank_mb(int bank) const { return m_bank_mb[bank]; }

protected:
	pcd5nd_memory_module_device(const machine_config &mconfig, device_type type, const char *tag, device_t *owner, u32 clock, u8 bank0, u8 bank1)
		: device_t(mconfig, type, tag, owner, clock)
		, m_bank_mb{ bank0, bank1 }
	{ }

	virtual void device_start() override ATTR_COLD { }

private:
	const u8 m_bank_mb[2];
};

class pcd5nd_mem8_device : public pcd5nd_memory_module_device
{
public:
	pcd5nd_mem8_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock = 0);
};

class pcd5nd_mem16_device : public pcd5nd_memory_module_device
{
public:
	pcd5nd_mem16_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock = 0);
};

class pcd5nd_mem32_device : public pcd5nd_memory_module_device
{
public:
	pcd5nd_mem32_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock = 0);
};

class pcd5nd_memory_slot_device : public device_t, public device_single_card_slot_interface<pcd5nd_memory_module_device>
{
public:
	template <typename T>
	pcd5nd_memory_slot_device(const machine_config &mconfig, const char *tag, device_t *owner, T &&opts, const char *dflt)
		: pcd5nd_memory_slot_device(mconfig, tag, owner, 0)
	{
		option_reset();
		opts(*this);
		set_default_option(dflt);
		set_fixed(false);
	}

	pcd5nd_memory_slot_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock = 0);

	u8 bank_mb(int bank) const { return get_card_device() ? get_card_device()->bank_mb(bank) : 0; }

protected:
	virtual void device_start() override ATTR_COLD { }
};

DEFINE_DEVICE_TYPE(PCD5ND_MEM8,  pcd5nd_mem8_device,  "pcd5nd_mem8",  "PCD-4ND/5ND 8 MB memory module")
DEFINE_DEVICE_TYPE(PCD5ND_MEM16, pcd5nd_mem16_device, "pcd5nd_mem16", "PCD-4ND/5ND 16 MB memory module")
DEFINE_DEVICE_TYPE(PCD5ND_MEM32, pcd5nd_mem32_device, "pcd5nd_mem32", "PCD-4ND/5ND 32 MB memory module")
DEFINE_DEVICE_TYPE(PCD5ND_MEMORY_SLOT, pcd5nd_memory_slot_device, "pcd5nd_memslot", "PCD-4ND/5ND memory expansion slot")

pcd5nd_mem8_device::pcd5nd_mem8_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock)
	: pcd5nd_memory_module_device(mconfig, PCD5ND_MEM8, tag, owner, clock, 8, 0)
{ }

pcd5nd_mem16_device::pcd5nd_mem16_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock)
	: pcd5nd_memory_module_device(mconfig, PCD5ND_MEM16, tag, owner, clock, 8, 8)
{ }

pcd5nd_mem32_device::pcd5nd_mem32_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock)
	: pcd5nd_memory_module_device(mconfig, PCD5ND_MEM32, tag, owner, clock, 32, 0)
{ }

pcd5nd_memory_slot_device::pcd5nd_memory_slot_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock)
	: device_t(mconfig, PCD5ND_MEMORY_SLOT, tag, owner, clock)
	, device_single_card_slot_interface<pcd5nd_memory_module_device>(mconfig, *this)
{ }

static void pcd5nd_memory_modules(device_slot_interface &device)
{
	device.option_add("8m",  PCD5ND_MEM8);
	device.option_add("16m", PCD5ND_MEM16);
	device.option_add("32m", PCD5ND_MEM32);
}


namespace {

class pcd5nd_state : public driver_device
{
public:
	pcd5nd_state(const machine_config &mconfig, device_type type, const char *tag)
		: driver_device(mconfig, type, tag)
		, m_maincpu(*this, "maincpu")
		, m_mb(*this, "mb")
		, m_memslot(*this, "memslot")
		, m_vga(*this, "vga")
		, m_kbdc(*this, "kbdc")
		, m_shadow(*this, "shadow")
		, m_dseg(*this, "dseg")
		, m_fnkeys(*this, "FNKEYS")
		, m_panel(*this, "PANEL")
		, m_floppy(*this, "board1:superio:fdc:%u", 0U)
		, m_out_turbo(*this, "lcd_turbo")
		, m_out_standby(*this, "lcd_standby")
		, m_out_padlk(*this, "lcd_padlk")
		, m_out_ac(*this, "lcd_ac")
		, m_out_bat1(*this, "lcd_bat1")
		, m_out_bat2(*this, "lcd_bat2")
		, m_out_charge(*this, "lcd_charge")
		, m_out_bat_level(*this, "lcd_bat_level")
		, m_out_hdd(*this, "lcd_hdd")
		, m_out_fdd(*this, "lcd_fdd")
		, m_out_power(*this, "power_led")
		, m_out_battery(*this, "battery_led")
	{ }

	void pcd5nd(machine_config &config) ATTR_COLD;

protected:
	virtual void machine_start() override ATTR_COLD;
	virtual void machine_reset() override ATTR_COLD;

private:
	required_device<pentium_device> m_maincpu;
	required_device<at_mb_device> m_mb;
	required_device<pcd5nd_memory_slot_device> m_memslot;

	// DRAM: bank 0 on board, banks 1-3 on the module
	std::unique_ptr<u8[]> m_dram;
	offs_t m_dram_size = 0;
	offs_t m_bank_size[4]{};
	offs_t m_bank_offset[4]{};
	u8 m_dram_config = 0xff;
	required_device<f65545_vga_device> m_vga;
	required_device<kbdc8042_device> m_kbdc;
	memory_view m_shadow;
	memory_view m_dseg;
	required_ioport m_fnkeys;
	required_ioport m_panel;
	optional_device_array<floppy_connector, 2> m_floppy;
	output_finder<> m_out_turbo;
	output_finder<> m_out_standby;
	output_finder<> m_out_padlk;
	output_finder<> m_out_ac;
	output_finder<> m_out_bat1;
	output_finder<> m_out_bat2;
	output_finder<> m_out_charge;
	output_finder<> m_out_bat_level;
	output_finder<> m_out_hdd;
	output_finder<> m_out_fdd;
	output_finder<> m_out_power;
	output_finder<> m_out_battery;
	emu_timer *m_status_timer = nullptr;
	attotime m_hdd_until;
	memory_passthrough_handler m_hdd_tap;

	TIMER_CALLBACK_MEMBER(status_update);

	u8 m_acc_index = 0;
	u8 m_acc_regs[0x100]{};
	u8 m_port92 = 0;
	int m_kbc_a20 = 0;
	bool m_kbc_sys = false;
	bool m_smm_ready = false;
	int m_smiact = 0;
	bool m_kbc_cmd60 = false;

	// SNI keyboard controller extensions, channel 0 is $60/$64, channel 1 the
	// private SMM channel at $460/$464
	u8 m_kbc_pending_data[2]{};
	u8 m_kbc_fifo[4]{};
	u8 m_kbc_fifo_count = 0;
	u8 m_kbc2_fifo[4]{};
	u8 m_kbc2_fifo_count = 0;
	bool m_kbc2_last_cmd = false;
	u8 m_kbc_e1 = 0;
	u8 m_kbc_e2 = 0;
	u8 m_kbc_event = 0;

	// SMM
	std::unique_ptr<u8[]> m_smram;
	offs_t m_smram_window = 0;
	u16 m_fn_prev = 0;
	emu_timer *m_fn_timer = nullptr;

	void main_map(address_map &map) ATTR_COLD;
	void main_io(address_map &map) ATTR_COLD;

	u8 acc_r(offs_t offset);
	void acc_w(offs_t offset, u8 data);
	void update_shadow();

	u8 port92_r();
	void port92_w(u8 data);
	void system_reset();
	void kbc_a20_w(int state);
	void update_a20();

	u8 kbc_data_r();
	void kbc_data_w(u8 data);
	u8 kbc_status_r();
	void kbc_command_w(u8 data);
	void kbc_reply(std::initializer_list<u8> data);
	bool sni_command(int ch, u8 data);
	void sni_reply(int ch, std::initializer_list<u8> data);
	u8 kbc2_data_r();
	void kbc2_data_w(u8 data);
	u8 kbc2_status_r();
	void kbc2_command_w(u8 data);

	void smiact_w(int state);
	offs_t smram_top() const;
	void update_smram_window();
	void update_dram();
	void hotkey(u8 code);
	TIMER_CALLBACK_MEMBER(fn_scan);

	static void superio_config(device_t *device);
};


/***************************************************************************
    ACC chipset configuration registers
***************************************************************************/

u8 pcd5nd_state::acc_r(offs_t offset)
{
	if (offset == 0)
		return m_acc_index;

	return m_acc_regs[m_acc_index];
}

void pcd5nd_state::acc_w(offs_t offset, u8 data)
{
	if (offset == 0)
	{
		m_acc_index = data;
		return;
	}

	LOGACC("%s: ACC reg %02x = %02x\n", machine().describe_context(), m_acc_index, data);
	const u8 old = m_acc_regs[m_acc_index];
	m_acc_regs[m_acc_index] = data;

	switch (m_acc_index)
	{
		case 0x00:
		case 0x12:
			update_dram();
			update_smram_window();
			break;
		case 0x02:
			update_shadow();
			break;
		case 0x5a:
			// bit 3: software SMI, used by POST to relocate SMBASE to D0000
			if (BIT(data, 3) && !BIT(old, 3))
				m_maincpu->set_input_line(INPUT_LINE_SMI, ASSERT_LINE);
			break;
	}
}

void pcd5nd_state::update_shadow()
{
	const u8 reg = m_acc_regs[0x02];
	const bool read_ram = BIT(reg, 4);
	const bool write_ram = BIT(reg, 3) && !BIT(reg, 5);
	m_shadow.select((read_ram ? 2 : 0) | (write_ram ? 1 : 0));
}

/***************************************************************************
    SMM

    The first SMI (software SMI thru register 5A bit 3) relocates SMBASE to
    D0000. In SMM D0000-DFFFF is the 64 KiB SMRAM, outside of SMM the BIOS
    reaches it 64 KiB above the top of DRAM while register 00 bit 7 is set.
    The top of DRAM comes from the bank configuration in registers 12 and 00,
    decoded with the BIOS' own table (EA00:04E5).
    SMI status is in registers 7C and 7D, 7D bit 4 is the keyboard controller
    hot key. The handlers acknowledge with register 5A bit 7.
***************************************************************************/

// SMI# stays asserted until the CPU acknowledges it with SMIACT#: the core
// samples the line between instructions, a zero length pulse would be lost
void pcd5nd_state::smiact_w(int state)
{
	if (state)
		m_maincpu->set_input_line(INPUT_LINE_SMI, CLEAR_LINE);
	if (!state && m_smiact)
		m_smm_ready = true;
	m_smiact = state;
	m_dseg.select(state ? 1 : 0);
}

offs_t pcd5nd_state::smram_top() const
{
	static const u8 config_mb[][2] = {
		{ 0x00, 0x01 }, { 0x04, 0x02 }, { 0x07, 0x03 }, { 0x09, 0x04 }, { 0x10, 0x08 }, { 0x11, 0x05 },
		{ 0x12, 0x06 }, { 0x13, 0x07 }, { 0x14, 0x10 }, { 0x15, 0x09 }, { 0x16, 0x0a }, { 0x17, 0x18 },
		{ 0x18, 0x0d }, { 0x19, 0x10 }, { 0x20, 0x14 }, { 0x21, 0x28 }, { 0x22, 0x1c }, { 0x23, 0x20 },
		{ 0x24, 0x24 }, { 0x25, 0x28 }, { 0x26, 0x30 }, { 0x27, 0x34 }, { 0x28, 0x40 } };

	const u8 key = ((m_acc_regs[0x12] & 0x03) << 4) | (m_acc_regs[0x00] & 0x0f);
	for (auto const &entry : config_mb)
		if (entry[0] == key)
			return offs_t(entry[1]) << 20;
	return 0;
}

void pcd5nd_state::update_smram_window()
{
	address_space &space = m_maincpu->space(AS_PROGRAM);
	const offs_t top = smram_top();
	const offs_t window = (BIT(m_acc_regs[0x00], 7) && top) ? (top + 0x10000) : 0;
	if (window == m_smram_window)
		return;

	if (m_smram_window)
	{
		const offs_t old = m_smram_window;
		if (old + 0xffff < m_dram_size)
			space.install_ram(old, old + 0xffff, m_dram.get() + old);
		else
			space.unmap_readwrite(old, old + 0xffff);
	}

	m_smram_window = window;
	if (window)
		space.install_ram(window, window + 0xffff, m_smram.get());
}

/***************************************************************************
    DRAM bank decoding

    The low nibble of register 00 and bits 1-0 of register 12 select the
    bank configuration. POST first selects the probe configuration (00=x9,
    12=xA) which puts banks 0-3 at 0, 32, 64 and 96 MiB, each repeating
    within its 32 MiB window. It then writes test patterns at +2, +4, +8 and
    +16 MiB to find the size of every bank, looks up the combination
    (F000:5EB9: 8 / 8+8 / 8+8+8 / 8+32 MiB) and programs the matching
    configuration (10h, 14h, 17h, 21h in the BIOS table EA00:04E5). An
    unknown combination falls back to the 8 MiB configuration.
    Outside the probe configuration the DRAM is mapped linearly up to the
    size of the selected configuration.
***************************************************************************/

void pcd5nd_state::update_dram()
{
	const u8 config = ((m_acc_regs[0x12] & 0x03) << 4) | (m_acc_regs[0x00] & 0x0f);
	if (config == m_dram_config)
		return;
	m_dram_config = config;

	address_space &space = m_maincpu->space(AS_PROGRAM);
	space.unmap_readwrite(0x00100000, 0x07ffffff);

	if (config == 0x29)
	{
		// probe configuration
		for (int bank = 0; bank < 4; bank++)
		{
			const offs_t size = m_bank_size[bank];
			if (!size)
				continue;
			const offs_t window = offs_t(bank) << 25;
			for (offs_t start = window; start < window + 0x2000000; start += size)
			{
				const offs_t first = std::max<offs_t>(start, 0x00100000);
				if (first < start + size)
					space.install_ram(first, start + size - 1, m_dram.get() + m_bank_offset[bank] + (first - start));
			}
		}
		LOGACC("DRAM probe configuration\n");
		return;
	}

	const offs_t top = std::min(smram_top(), m_dram_size);
	if (top > 0x00100000)
		space.install_ram(0x00100000, top - 1, m_dram.get() + 0x00100000);
	LOGACC("DRAM configuration %02x, %u KiB\n", config, top >> 10);
}

void pcd5nd_state::hotkey(u8 code)
{
	LOGKBC("hot key event %02x\n", code);
	m_kbc_event = code;
	m_acc_regs[0x7d] |= 0x10;
	// only once the BIOS has set up its SMI handler (first SMI completed)
	if (m_smm_ready)
		m_maincpu->set_input_line(INPUT_LINE_SMI, ASSERT_LINE);
}

/***************************************************************************
    Fn key

    The keyboard controller turns Fn + key into an event code, signals the
    chipset (SMI) and the BIOS SMI handler fetches the code with KBC command
    EB on the private channel. Event codes from the controller firmware:
      Fn+Esc 0D (Setup while "PRESS Fn+ESC FOR SETUP" is shown)
      Fn+F2 02 (Low Power), Fn+F10 0A (Gray Scale), Fn+F11 0B (Reverse Video),
      Fn+F12 0C (LCD/CRT)
    Not passed on yet: Fn+F3/F4 (Standby/Suspend, codes 03/04, need power
    management), Fn+F5 05, Fn+F9 09, Fn+F1/F8 and the cursor keys (handled
    inside the controller), Fn+F6 (sends 06 to the host).
    Fn is mapped to the Menu key (or the right Windows key); as on the real
    thing with an external keyboard, Alt+Shift stands in for Fn as well.
***************************************************************************/

TIMER_CALLBACK_MEMBER(pcd5nd_state::fn_scan)
{
	static const struct { u16 mask; u8 code; } fn_keys[] = {
		{ 0x0001, 0x0d }, // Esc
		{ 0x0002, 0x02 }, // F2
		{ 0x0004, 0x0a }, // F10
		{ 0x0008, 0x0b }, // F11
		{ 0x0010, 0x0c }  // F12
	};

	const u16 keys = m_fnkeys->read();
	const bool fn = BIT(keys, 8) || ((keys & 0x0600) && (keys & 0x1800));
	const u16 pressed = fn ? (keys & ~m_fn_prev) : 0;
	m_fn_prev = keys;

	for (auto const &k : fn_keys)
		if (pressed & k.mask)
			hotkey(k.code);
}


/***************************************************************************
    A20 gate, port 92h
***************************************************************************/

u8 pcd5nd_state::port92_r()
{
	return m_port92;
}

// A reset from the keyboard controller or port 92h with shutdown code 0 in
// CMOS (a real restart, e.g. Setup saving with KBC command FEh) also resets
// the PC87334: the BIOS probes for the Super I/O ID again, which the chip only
// returns after a reset, and otherwise programs $2e/$2f instead. Resets that
// resume POST (cache test, return from protected mode) keep the Super I/O as
// programmed from Setup, the BIOS does not set it up again after them.
void pcd5nd_state::system_reset()
{
	u8 shutdown;
	{
		auto dis = machine().disable_side_effects();
		shutdown = subdevice<mc146818_device>("mb:rtc")->read_direct(0x0f);
	}

	m_maincpu->pulse_input_line(INPUT_LINE_RESET, attotime::zero);
	m_smm_ready = false; // a CPU reset puts SMBASE back to 30000h
	m_maincpu->set_input_line(INPUT_LINE_SMI, CLEAR_LINE);
	if (!shutdown)
		if (device_t *const superio = subdevice("board1:superio"))
			superio->reset();
}

void pcd5nd_state::port92_w(u8 data)
{
	if (BIT(data, 0) && !BIT(m_port92, 0))
		system_reset();

	m_port92 = data & 0x03;
	update_a20();
}

void pcd5nd_state::kbc_a20_w(int state)
{
	m_kbc_a20 = state;
	update_a20();
}

void pcd5nd_state::update_a20()
{
	m_maincpu->set_input_line(INPUT_LINE_A20, (m_kbc_a20 || BIT(m_port92, 1)) ? ASSERT_LINE : CLEAR_LINE);
}


/***************************************************************************
    Keyboard controller

    The real thing is a Phoenix MultiKey MCU with SNI specific commands, the
    standard 8042 part is handled by the HLE controller and the commands the
    BIOS uses are answered here:
      DA 9C  panel ID (bits 2-0, see the table on top)
      C7     status, read inverted (docking unit etc.), 0xff = nothing attached
      D5/D7  two bytes each, saved by the BIOS (versions?)
      E1/E2  followed by a data byte (CMOS $7C/$7D), read back with E5/E6
      EB     hot key event code (see the Fn key below)
      80-83  battery readings, E3/E4, 97/98 and others no reply
    The controller firmware (8051, I/O at $7FE0-$7FFF in its external space,
    output latches at $0000-$0003) has a second host interface that shows up
    at $460/$464 and is used by the SMI handler.
***************************************************************************/

void pcd5nd_state::kbc_reply(std::initializer_list<u8> data)
{
	m_kbc_fifo_count = 0;
	for (u8 d : data)
		if (m_kbc_fifo_count < std::size(m_kbc_fifo))
			m_kbc_fifo[m_kbc_fifo_count++] = d;

	if (m_kbc_fifo_count)
	{
		m_kbdc->at_8042_receive(m_kbc_fifo[0]);
		std::copy(std::begin(m_kbc_fifo) + 1, std::end(m_kbc_fifo), std::begin(m_kbc_fifo));
		m_kbc_fifo_count--;
	}
}

u8 pcd5nd_state::kbc_data_r()
{
	const u8 data = m_kbdc->data_r(0);

	if (!machine().side_effects_disabled() && m_kbc_fifo_count)
	{
		m_kbdc->at_8042_receive(m_kbc_fifo[0]);
		std::copy(std::begin(m_kbc_fifo) + 1, std::end(m_kbc_fifo), std::begin(m_kbc_fifo));
		m_kbc_fifo_count--;
	}

	return data;
}

void pcd5nd_state::kbc_data_w(u8 data)
{
	if (m_kbc_pending_data[0])
	{
		LOGKBC("%s: KBC0 SNI data %02x\n", machine().describe_context(), data);
		if (m_kbc_pending_data[0] == 0xe1)
			m_kbc_e1 = data;
		else
			m_kbc_e2 = data;
		m_kbc_pending_data[0] = 0;
		return;
	}

	// bit 2 of the command byte is the system flag
	if (m_kbc_cmd60)
	{
		m_kbc_sys = BIT(data, 2);
		m_kbc_cmd60 = false;
	}

	m_kbdc->data_w(0, data);
}

u8 pcd5nd_state::kbc_status_r()
{
	// The HLE controller always reports the system flag as set, which makes
	// the BIOS take every power-on for a warm reset and act on the shutdown
	// code left in CMOS. The flag is clear at power-on and follows bit 2 of
	// the command byte; a CPU reset does not touch it.
	// Bit 4 is the keylock input, which the notebook does not have: it reads
	// as unlocked (the HLE controller derives it from its input port and
	// reports the keyboard as locked until the first port 60h write).
	return (m_kbdc->data_r(4) & ~0x14) | 0x10 | (m_kbc_sys ? 0x04 : 0x00);
}

void pcd5nd_state::sni_reply(int ch, std::initializer_list<u8> data)
{
	if (!ch)
	{
		kbc_reply(data);
		return;
	}

	m_kbc2_fifo_count = 0;
	for (u8 d : data)
		if (m_kbc2_fifo_count < std::size(m_kbc2_fifo))
			m_kbc2_fifo[m_kbc2_fifo_count++] = d;
}

// returns false for commands the standard 8042 should see
bool pcd5nd_state::sni_command(int ch, u8 data)
{
	m_kbc_pending_data[ch] = 0;
	LOGKBC("%s: KBC%d command %02x\n", machine().describe_context(), ch, data);
	switch (data)
	{
		// DA, 9D, 9E only set or clear flags in controller RAM (firmware $2193,
		// $1D46, $1D49); DB returns a status byte the BIOS never reads
		case 0xda:
		case 0x9d:
		case 0x9e:
		case 0xdb:
			return true;

		// panel ID (controller RAM DF)
		case 0x9c: sni_reply(ch, { u8(m_panel->read() & 0x07) }); return true;

		// battery and charger readings (controller RAM E2, E0, CE, B5)
		case 0x80: sni_reply(ch, { 0x64 }); return true;
		case 0x81: sni_reply(ch, { 0x64 }); return true;
		case 0x82: sni_reply(ch, { 0x00 }); return true;
		case 0x83: sni_reply(ch, { 0x00 }); return true;
		case 0x9f: sni_reply(ch, { 0x00 }); return true;

		// module/dock status, active low: bit 2 = diskette drive in the bay,
		// bit 1 probably the docking unit. POST copies it to CMOS 40h and drops the
		// drive A: setting when bit 2 is high ("System configuration invalid")
		case 0xc7:
		{
			const bool fdd = m_floppy[0].found() && m_floppy[0]->get_device();
			sni_reply(ch, { u8(fdd ? 0xfb : 0xff) });
			return true;
		}

		case 0xd5:
		case 0xd7:
			sni_reply(ch, { 0x00, 0x00 });
			return true;

		case 0xdc:
		case 0xdd:
			sni_reply(ch, { 0x00 });
			return true;

		// E1/E2 store a byte from CMOS $7C/$7D, E5/E6 read it back
		case 0xe1:
		case 0xe2:
			m_kbc_pending_data[ch] = data;
			return true;
		case 0xe5: sni_reply(ch, { m_kbc_e1 }); return true;
		case 0xe6: sni_reply(ch, { m_kbc_e2 }); return true;

		// hot key event code
		case 0xeb:
			sni_reply(ch, { m_kbc_event });
			return true;

		case 0xe3:
		case 0xe4:
		case 0x87: case 0x88: case 0x89: case 0x8c: case 0x8d: case 0x8e: case 0x8f:
		case 0x91: case 0x97: case 0x98: case 0x99: case 0x9a:
			return true;
	}

	return ch != 0;
}

void pcd5nd_state::kbc_command_w(u8 data)
{
	m_kbc_cmd60 = (data == 0x60);
	if (!sni_command(0, data))
		m_kbdc->data_w(4, data);
}

u8 pcd5nd_state::kbc2_data_r()
{
	const u8 data = m_kbc2_fifo_count ? m_kbc2_fifo[0] : 0x00;
	if (!machine().side_effects_disabled() && m_kbc2_fifo_count)
	{
		std::copy(std::begin(m_kbc2_fifo) + 1, std::end(m_kbc2_fifo), std::begin(m_kbc2_fifo));
		m_kbc2_fifo_count--;
	}
	return data;
}

void pcd5nd_state::kbc2_data_w(u8 data)
{
	m_kbc2_last_cmd = false;
	switch (m_kbc_pending_data[1])
	{
		case 0xe1: m_kbc_e1 = data; break;
		case 0xe2: m_kbc_e2 = data; break;
		default: LOGKBC("%s: KBC1 data %02x\n", machine().describe_context(), data); break;
	}
	m_kbc_pending_data[1] = 0;
}

u8 pcd5nd_state::kbc2_status_r()
{
	// OBF, system flag, last write was a command
	return (m_kbc2_fifo_count ? 0x01 : 0x00) | 0x04 | (m_kbc2_last_cmd ? 0x08 : 0x00);
}

void pcd5nd_state::kbc2_command_w(u8 data)
{
	m_kbc2_last_cmd = true;
	sni_command(1, data);
}


/***************************************************************************
    Address maps
***************************************************************************/

void pcd5nd_state::main_map(address_map &map)
{
	map.unmap_value_high();
	// RAM is installed in machine_start
	map(0x000a0000, 0x000bffff).rw(m_vga, FUNC(f65545_vga_device::mem_r), FUNC(f65545_vga_device::mem_w));
	// RAM normally, SMRAM in SMM
	map(0x000d0000, 0x000dffff).view(m_dseg);
	m_dseg[0](0x000d0000, 0x000dffff).nopw();
	m_dseg[1](0x000d0000, 0x000dffff).nopw();
	map(0x000e0000, 0x000fffff).view(m_shadow);
	// read flash, writes dropped
	m_shadow[0](0x000e0000, 0x000fffff).rom().region("bios", 0).nopw();
	// read flash, write shadow RAM
	m_shadow[1](0x000e0000, 0x000fffff).rom().region("bios", 0);
	// read shadow RAM, write protected
	m_shadow[2](0x000e0000, 0x000fffff).nopw();
	// read and write shadow RAM
	m_shadow[3](0x000e0000, 0x000fffff).nopw();
	map(0xfffe0000, 0xffffffff).rom().region("bios", 0);
}

void pcd5nd_state::main_io(address_map &map)
{
	map.unmap_value_high();
	map(0x0000, 0x001f).rw("mb:dma8237_1", FUNC(am9517a_device::read), FUNC(am9517a_device::write));
	map(0x0020, 0x0023).rw("mb:pic8259_master", FUNC(pic8259_device::read), FUNC(pic8259_device::write)).umask32(0x0000ffff);
	// $22/$24 is written once during POST (54h/44h), purpose unknown
	// (nopw() ignores the unit mask and would swallow the PIC writes too)
	map(0x0022, 0x0022).lw8(NAME([] (u8 data) { }));
	map(0x0024, 0x0024).lw8(NAME([] (u8 data) { }));
	map(0x0040, 0x005f).rw("mb:pit8254", FUNC(pit8254_device::read), FUNC(pit8254_device::write));
	map(0x0060, 0x0060).rw(FUNC(pcd5nd_state::kbc_data_r), FUNC(pcd5nd_state::kbc_data_w));
	map(0x0061, 0x0061).rw(m_mb, FUNC(at_mb_device::portb_r), FUNC(at_mb_device::portb_w));
	map(0x0064, 0x0064).rw(FUNC(pcd5nd_state::kbc_status_r), FUNC(pcd5nd_state::kbc_command_w));
	map(0x0070, 0x007f).w(m_mb, FUNC(at_mb_device::rtcas_nmi_w)).umask32(0x00ff00ff);
	map(0x0070, 0x007f).rw("mb:rtc", FUNC(mc146818_device::data_r), FUNC(mc146818_device::data_w)).umask32(0xff00ff00);
	map(0x0080, 0x008f).rw(m_mb, FUNC(at_mb_device::page8_r), FUNC(at_mb_device::page8_w));
	map(0x0092, 0x0092).rw(FUNC(pcd5nd_state::port92_r), FUNC(pcd5nd_state::port92_w));
	map(0x00a0, 0x00a3).rw("mb:pic8259_slave", FUNC(pic8259_device::read), FUNC(pic8259_device::write)).umask32(0x0000ffff);
	map(0x00c0, 0x00df).rw("mb:dma8237_2", FUNC(am9517a_device::read), FUNC(am9517a_device::write)).umask32(0x00ff00ff);
	map(0x00ed, 0x00ed).lw8(NAME([] (u8 data) { })); // I/O delay
	map(0x00f0, 0x00f0).w(m_mb, FUNC(at_mb_device::fpu_clear_w));
	map(0x00f2, 0x00f3).rw(FUNC(pcd5nd_state::acc_r), FUNC(pcd5nd_state::acc_w));
	map(0x03b0, 0x03df).m(m_vga, FUNC(f65545_vga_device::io_map));
	// second keyboard controller interface, used by the SMI handler
	map(0x0460, 0x0460).rw(FUNC(pcd5nd_state::kbc2_data_r), FUNC(pcd5nd_state::kbc2_data_w));
	map(0x0464, 0x0464).rw(FUNC(pcd5nd_state::kbc2_status_r), FUNC(pcd5nd_state::kbc2_command_w));
}


/***************************************************************************
    Machine
***************************************************************************/

static INPUT_PORTS_START( pcd5nd )
	PORT_START("PANEL")
	PORT_CONFNAME( 0x07, 0x01, "LCD panel" )
	PORT_CONFSETTING(    0x01, "TFT colour 800x600" )
	PORT_CONFSETTING(    0x00, "TFT colour 640x480" )

	// read by the Fn emulation, the keys still reach the PC thru the keyboard
	// (IPT_OTHER, not IPT_KEYBOARD: MAME only enables the first device with
	// keyboard inputs, which would lock out the AT keyboard)
	PORT_START("FNKEYS")
	PORT_BIT( 0x0001, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Fn: Esc (Setup)") PORT_CODE(KEYCODE_ESC)
	PORT_BIT( 0x0002, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Fn: F2 (Low Power)") PORT_CODE(KEYCODE_F2)
	PORT_BIT( 0x0004, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Fn: F10 (Gray Scale)") PORT_CODE(KEYCODE_F10)
	PORT_BIT( 0x0008, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Fn: F11 (Reverse Video)") PORT_CODE(KEYCODE_F11)
	PORT_BIT( 0x0010, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Fn: F12 (LCD/CRT)") PORT_CODE(KEYCODE_F12)
	// the Windows keys and Alt+Shift tend to be taken by the host OS, so the
	// Menu key is the default; the field can be reassigned in the input menu
	PORT_BIT( 0x0100, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Fn") PORT_CODE(KEYCODE_MENU) PORT_CODE(KEYCODE_RWIN)
	PORT_BIT( 0x0200, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Fn: Left Alt") PORT_CODE(KEYCODE_LALT)
	PORT_BIT( 0x0400, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Fn: Right Alt") PORT_CODE(KEYCODE_RALT)
	PORT_BIT( 0x0800, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Fn: Left Shift") PORT_CODE(KEYCODE_LSHIFT)
	PORT_BIT( 0x1000, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Fn: Right Shift") PORT_CODE(KEYCODE_RSHIFT)
INPUT_PORTS_END

void pcd5nd_state::machine_start()
{
	address_space &space = m_maincpu->space(AS_PROGRAM);

	// bank 0 is the on board memory, the module adds banks 1 (and 2)
	m_bank_size[0] = 8 << 20;
	m_bank_size[1] = offs_t(m_memslot->bank_mb(0)) << 20;
	m_bank_size[2] = offs_t(m_memslot->bank_mb(1)) << 20;
	m_bank_size[3] = 0;
	m_dram_size = 0;
	for (int bank = 0; bank < 4; bank++)
	{
		m_bank_offset[bank] = m_dram_size;
		m_dram_size += m_bank_size[bank];
	}
	m_dram = std::make_unique<u8[]>(m_dram_size);
	std::fill_n(m_dram.get(), m_dram_size, 0);
	u8 *const ram = m_dram.get();

	space.install_ram(0x00000000, 0x0009ffff, ram);
	space.install_ram(0x000c0000, 0x000cffff, ram + 0xc0000);

	m_smram = std::make_unique<u8[]>(0x10000);
	std::fill_n(m_smram.get(), 0x10000, 0);
	m_dseg[0].install_ram(0x000d0000, 0x000dffff, ram + 0xd0000);
	m_dseg[1].install_ram(0x000d0000, 0x000dffff, m_smram.get());

	m_shadow[1].install_writeonly(0x000e0000, 0x000fffff, ram + 0xe0000);
	m_shadow[2].install_rom(0x000e0000, 0x000fffff, ram + 0xe0000);
	m_shadow[3].install_ram(0x000e0000, 0x000fffff, ram + 0xe0000);

	save_pointer(NAME(m_dram), m_dram_size);
	save_item(NAME(m_dram_config));
	save_item(NAME(m_acc_index));
	save_item(NAME(m_acc_regs));
	save_item(NAME(m_port92));
	save_item(NAME(m_kbc_a20));
	save_item(NAME(m_kbc_sys));
	save_item(NAME(m_smm_ready));
	save_item(NAME(m_smiact));
	save_item(NAME(m_kbc_cmd60));
	save_item(NAME(m_kbc_pending_data));
	save_item(NAME(m_kbc_fifo));
	save_item(NAME(m_kbc_fifo_count));
	save_item(NAME(m_kbc2_fifo));
	save_item(NAME(m_kbc2_fifo_count));
	save_item(NAME(m_kbc2_last_cmd));
	save_item(NAME(m_kbc_e1));
	save_item(NAME(m_kbc_e2));
	save_item(NAME(m_kbc_event));
	save_pointer(NAME(m_smram), 0x10000);
	save_item(NAME(m_smram_window));
	save_item(NAME(m_fn_prev));
	save_item(NAME(m_hdd_until));

	m_status_timer = timer_alloc(FUNC(pcd5nd_state::status_update), this);
	m_fn_timer = timer_alloc(FUNC(pcd5nd_state::fn_scan), this);
}

/***************************************************************************
    Function display

    The real one is driven by the keyboard/power management controller.
    CapsLK, NumLK and ScrLK come straight from the keyboard LED outputs
    (led1, led0, led2), the rest is derived here: running from the mains
    adapter with a full battery in compartment 1, CPU at full speed, disk
    symbols while the drive motor runs or the IDE ports are accessed.
***************************************************************************/

TIMER_CALLBACK_MEMBER(pcd5nd_state::status_update)
{
	bool fdd = false;
	for (auto &conn : m_floppy)
		if (conn.found() && conn->get_device() && !conn->get_device()->mon_r())
			fdd = true;
	m_out_fdd = fdd ? 1 : 0;
	m_out_hdd = (machine().time() < m_hdd_until) ? 1 : 0;
}

void pcd5nd_state::machine_reset()
{
	m_kbc_sys = false;
	m_kbc_cmd60 = false;
	m_smm_ready = false;
	m_smiact = 0;
	m_acc_index = 0;
	std::fill(std::begin(m_acc_regs), std::end(m_acc_regs), 0);
	update_shadow();
	m_dram_config = 0xff;
	update_dram();

	m_port92 = 0;
	update_a20();

	std::fill(std::begin(m_kbc_pending_data), std::end(m_kbc_pending_data), 0);
	m_kbc_fifo_count = 0;
	m_kbc2_fifo_count = 0;
	m_kbc2_last_cmd = false;
	m_kbc_event = 0;
	m_fn_prev = 0;
	m_dseg.select(0);
	update_smram_window();

	m_out_turbo = 1;
	m_out_standby = 0;
	m_out_padlk = 0;
	m_out_ac = 1;
	m_out_bat1 = 1;
	m_out_bat2 = 0;
	m_out_charge = 0;
	m_out_bat_level = 3;
	m_out_hdd = 0;
	m_out_fdd = 0;
	m_out_power = 1;
	m_out_battery = 0;
	m_hdd_until = attotime::zero;

	// hard disk symbol, the IDE ports are installed by the ISA card at reset
	m_hdd_tap.remove();
	m_hdd_tap = m_maincpu->space(AS_IO).install_readwrite_tap(0x1f0, 0x1f7, "hdd_activity",
			[this] (offs_t offset, u32 &data, u32 mem_mask) { m_hdd_until = machine().time() + attotime::from_msec(100); },
			[this] (offs_t offset, u32 &data, u32 mem_mask) { m_hdd_until = machine().time() + attotime::from_msec(100); },
			&m_hdd_tap);
	m_status_timer->adjust(attotime::from_msec(50), 0, attotime::from_msec(50));
	m_fn_timer->adjust(attotime::from_msec(20), 0, attotime::from_msec(20));
}

static void pcd5nd_isa_onboard(device_slot_interface &device)
{
	device.option_add_internal("superio", PC87334);
}

void pcd5nd_state::superio_config(device_t *device)
{
	pc87334_device &superio = *downcast<pc87334_device *>(device);
	superio.set_baddr(0); // index/data at $398/$399, as probed first by the BIOS
	superio.txd1().set(":serport", FUNC(rs232_port_device::write_txd));
	superio.ndtr1().set(":serport", FUNC(rs232_port_device::write_dtr));
	superio.nrts1().set(":serport", FUNC(rs232_port_device::write_rts));
}

void pcd5nd_state::pcd5nd(machine_config &config)
{
	PENTIUM(config, m_maincpu, 90'000'000); // P54C/LM, 60 MHz bus x 1.5
	m_maincpu->set_addrmap(AS_PROGRAM, &pcd5nd_state::main_map);
	m_maincpu->set_addrmap(AS_IO, &pcd5nd_state::main_io);
	m_maincpu->set_irq_acknowledge_callback("mb:pic8259_master", FUNC(pic8259_device::inta_cb));
	m_maincpu->smiact().set(FUNC(pcd5nd_state::smiact_w));

	AT_MB(config, m_mb).at_softlists(config);

	// the keyboard controller sits outside the chipset, see above
	config.device_remove("mb:keybc");
	KBDC8042(config, m_kbdc);
	m_kbdc->set_keyboard_type(kbdc8042_device::KBDC8042_PS2);
	m_kbdc->set_interrupt_type(kbdc8042_device::KBDC8042_DOUBLE);
	m_kbdc->system_reset_callback().set([this] (int state) { if (state) system_reset(); });
	m_kbdc->gate_a20_callback().set(FUNC(pcd5nd_state::kbc_a20_w));
	m_kbdc->input_buffer_full_callback().set("mb:pic8259_master", FUNC(pic8259_device::ir1_w));
	m_kbdc->input_buffer_full_mouse_callback().set("mb:pic8259_slave", FUNC(pic8259_device::ir4_w));
	m_kbdc->set_keyboard_tag("at_keyboard");

	at_keyboard_device &at_keyb(AT_KEYB(config, "at_keyboard", pc_keyboard_device::KEYBOARD_TYPE::AT, 1));
	at_keyb.keypress().set(m_kbdc, FUNC(kbdc8042_device::keyboard_w));

	// DS12885 with 128 bytes of CMOS, the panel ID lives at $41
	ds12885_device &rtc(DS12885(config.replace(), "mb:rtc"));
	rtc.irq().set("mb:pic8259_slave", FUNC(pic8259_device::ir0_w));
	rtc.set_century_index(0x32);

	// VL-Bus video
	screen_device &screen(SCREEN(config, "screen").set_lcd());
	screen.set_raw(25.175_MHz_XTAL, 1056, 0, 800, 628, 0, 600);
	screen.set_screen_update(m_vga, FUNC(f65545_vga_device::screen_update));

	F65545_VGA(config, m_vga, 0);
	m_vga->set_screen("screen");
	m_vga->set_vram_size(0x100000);

	// on board devices: PC87334 at $398 (FDC, COM1, IrDA UART, LPT), IDE stand-in
	ISA16_SLOT(config, "board1", 0, "mb:isabus", pcd5nd_isa_onboard, "superio", true).set_option_machine_config("superio", superio_config);
	ISA16_SLOT(config, "board2", 0, "mb:isabus", pc_isa16_cards, "ide", true);

	rs232_port_device &serport(RS232_PORT(config, "serport", default_rs232_devices, nullptr));
	serport.rxd_handler().set("board1:superio", FUNC(pc87334_device::rxd1_w));
	serport.dcd_handler().set("board1:superio", FUNC(pc87334_device::ndcd1_w));
	serport.dsr_handler().set("board1:superio", FUNC(pc87334_device::ndsr1_w));
	serport.ri_handler().set("board1:superio", FUNC(pc87334_device::nri1_w));
	serport.cts_handler().set("board1:superio", FUNC(pc87334_device::ncts1_w));

	// 8 MiB on board plus the module: 8, 16, 24 or 40 MiB in total
	PCD5ND_MEMORY_SLOT(config, m_memslot, pcd5nd_memory_modules, nullptr);

	config.set_default_layout(layout_pcd5nd);
}


/*
    BIOS versions

    The flash holds the compressed modules (VGA BIOS, Setup, power
    management) in its lower 64 KiB and the system BIOS in the upper 64 KiB.
    01/05/96 is a dump of the chip, F3M51 the file BF3M51.BIN from the SNI
    flash boot disk (FastPacket self-extracting image 5NDBIOS.EXE, FLASH95,
    release 28.Feb.97). The revision field reads REV-?????/???? in both, the
    flash utility fills it in.
    F3K51 is reconstructed: only its system BIOS part is available (PCD5ND.BIO
    of an update, as seen at F000), combined with the lower 64 KiB of the
    dumped chip.
*/
ROM_START( pcd5nd )
	ROM_REGION32_LE( 0x20000, "bios", 0 )
	ROM_DEFAULT_BIOS("f3m51")

	// REV-F3M51, 02/21/97, last release
	ROM_SYSTEM_BIOS( 0, "f3m51", "REV-F3M51 02/21/97" )
	ROMX_LOAD( "bf3m51.bin", 0x00000, 0x20000, CRC(6a2f90dd) SHA1(75704a83976e4bb02a028e761d01bd053cc0d4e7), ROM_BIOS(0) )

	// REV-F3K51/3D11, 03/04/96
	ROM_SYSTEM_BIOS( 1, "f3k51", "REV-F3K51 03/04/96 (reconstructed)" )
	ROMX_LOAD( "pcd-5nd_flash_28010.bin", 0x00000, 0x20000, CRC(4fb29624) SHA1(a908de2e6bd2fb21642eac35889c26f761e65557), ROM_BIOS(1) )
	ROMX_LOAD( "bf3k51_f000.bin", 0x10000, 0x10000, CRC(d73b9804) SHA1(75656d4502babba859eecf8e8cd46fe2948e6649) BAD_DUMP, ROM_BIOS(1) )

	// Phoenix 4.0 Pentium Version 1.03, 01/05/96, VGA BIOS 284.10 12/14/95
	ROM_SYSTEM_BIOS( 2, "010596", "01/05/96 (flash dump)" )
	ROMX_LOAD( "pcd-5nd_flash_28010.bin", 0x00000, 0x20000, CRC(4fb29624) SHA1(a908de2e6bd2fb21642eac35889c26f761e65557), ROM_BIOS(2) )

	ROM_REGION( 0x8000, "kbc", 0 )
	// Phoenix MultiKey, "DK5Q3E21 1995-10-26", not hooked up
	ROM_LOAD( "pc-d_5nd_27c256_3e21_5nd_m.bin", 0x0000, 0x8000, CRC(cd81e22d) SHA1(ce041965345967debd7880473cc6d574ee551d0a) )
ROM_END

} // anonymous namespace


//    YEAR  NAME    PARENT  COMPAT  MACHINE  INPUT   CLASS         INIT        COMPANY            FULLNAME   FLAGS
COMP( 1995, pcd5nd, 0,      0,      pcd5nd,  pcd5nd, pcd5nd_state, empty_init, "Siemens Nixdorf", "PCD-5ND", MACHINE_NOT_WORKING | MACHINE_NO_SOUND )

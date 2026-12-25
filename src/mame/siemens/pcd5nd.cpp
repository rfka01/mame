// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    Siemens Nixdorf PCD-5ND (1995) and PCD-4ND (1994) notebooks

    Main board DADK5MBBF5 REV:3E, display/video board DADK5WB1B01 REV:3B.
    The PCD-4ND is the i486 sister model in the same case, see below.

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
    - Keyboard/power management controller: Intel 80C51SL running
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

    PCD-4ND:
    - CPU: Intel i486SX, DX2 or DX4-75/100 (SL enhanced), emulated as DX4-75
    - RAM: 4 MiB on board, one card with 4, 8 or 16 MiB (8, 12 or 20 MiB in total)
    - Video: Western Digital WD90C24A on VL-Bus, 1 MiB, 640x480 panel:
      monochrome 64 grey levels 9.5", DSTN 256 colours 10.4" or TFT 256
      colours 9.5" (only colour and monochrome are offered here)
    - Keyboard controller: 80C51SL with Phoenix MultiKey "DK9Q3C11 1994-07-27"
      (27C256), the same key matrix as the PCD-5ND, but the board latches
      are written thru P1 instead of external data memory, see below
    - BIOS: Phoenix "A486 Version 1.03", 128 KiB flash. Up to F3O51 the lower
      64 KiB hold the uncompressed WD VGA BIOS (E0000-E9FFF) and the
      PhoenixMISER option ROM (EA000-EFFFF), F3Q42 uses compressed modules
      like the PCD-5ND.
    The panel type comes from the keyboard controller (command C7 reads a
    buffer onto P1, bits 5-4 inverted): the system BIOS stores it in CMOS
    $41 bits 2-0 (0 monochrome, 1 colour STN, 2 colour TFT, 4 TFT) and the VGA
    BIOS programs PR18 from it (00 dual panel STN, 11 TFT).

    TODO:
    - ACC chipset beyond shadowing, SMM and DRAM bank decoding: cache, power
      management timers and their SMI sources
    - keyboard controller: the board status inputs, the P1 latches and most
      output latch bits are not identified (function display, power
      management), docking unit status
    - IDE decoding of the PC87334, PCMCIA, ES688, IrDA, docking unit
    - BitBLT engine of the F65545 (Windows driver)

***************************************************************************/

#include "emu.h"

#include "bus/isa/isa_cards.h"
#include "bus/pc_kbd/keyboards.h"
#include "bus/pc_kbd/pc_kbdc.h"
#include "bus/rs232/rs232.h"
#include "cpu/i386/i386.h"
#include "cpu/mcs51/i80c51sl.h"
#include "machine/at.h"
#include "machine/ds128x.h"
#include "machine/pc87334.h"
#include "machine/ram.h"
#include "video/pc_vga_chips.h"
#include "video/wd90c26.h"

#include "screen.h"

#include "utf8.h"

#include "pcd4nd.lh"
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

class pcd4nd_mem4_device : public pcd5nd_memory_module_device
{
public:
	pcd4nd_mem4_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock = 0);
};

class pcd4nd_mem8_device : public pcd5nd_memory_module_device
{
public:
	pcd4nd_mem8_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock = 0);
};

class pcd4nd_mem16_device : public pcd5nd_memory_module_device
{
public:
	pcd4nd_mem16_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock = 0);
};

DEFINE_DEVICE_TYPE(PCD5ND_MEM8,  pcd5nd_mem8_device,  "pcd5nd_mem8",  "PCD-5ND 8 MB memory module")
DEFINE_DEVICE_TYPE(PCD5ND_MEM16, pcd5nd_mem16_device, "pcd5nd_mem16", "PCD-5ND 16 MB memory module")
DEFINE_DEVICE_TYPE(PCD5ND_MEM32, pcd5nd_mem32_device, "pcd5nd_mem32", "PCD-5ND 32 MB memory module")
DEFINE_DEVICE_TYPE(PCD4ND_MEM4,  pcd4nd_mem4_device,  "pcd4nd_mem4",  "PCD-4ND 4 MB memory card")
DEFINE_DEVICE_TYPE(PCD4ND_MEM8,  pcd4nd_mem8_device,  "pcd4nd_mem8",  "PCD-4ND 8 MB memory card")
DEFINE_DEVICE_TYPE(PCD4ND_MEM16, pcd4nd_mem16_device, "pcd4nd_mem16", "PCD-4ND 16 MB memory card")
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

// the 4ND cards: one 4 MiB bank, two 4 MiB banks, one 16 MiB bank
// (8, 12 or 20 MiB with the on board memory, see the DRAM decoding)
pcd4nd_mem4_device::pcd4nd_mem4_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock)
	: pcd5nd_memory_module_device(mconfig, PCD4ND_MEM4, tag, owner, clock, 4, 0)
{ }

pcd4nd_mem8_device::pcd4nd_mem8_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock)
	: pcd5nd_memory_module_device(mconfig, PCD4ND_MEM8, tag, owner, clock, 4, 4)
{ }

pcd4nd_mem16_device::pcd4nd_mem16_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock)
	: pcd5nd_memory_module_device(mconfig, PCD4ND_MEM16, tag, owner, clock, 16, 0)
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

static void pcd4nd_memory_modules(device_slot_interface &device)
{
	device.option_add("4m",  PCD4ND_MEM4);
	device.option_add("8m",  PCD4ND_MEM8);
	device.option_add("16m", PCD4ND_MEM16);
}


namespace {

class pcd_nd_state : public driver_device
{
protected:
	pcd_nd_state(const machine_config &mconfig, device_type type, const char *tag)
		: driver_device(mconfig, type, tag)
		, m_maincpu(*this, "maincpu")
		, m_mb(*this, "mb")
		, m_memslot(*this, "memslot")
		, m_ram(*this, RAM_TAG)
		, m_kbc(*this, "kbc")
		, m_kbd(*this, "kbd")
		, m_aux(*this, "aux")
		, m_shadow(*this, "shadow")
		, m_dseg(*this, "dseg")
		, m_lowseg(*this, "lowseg")
		, m_kso(*this, "KSO%u", 0U)
		, m_panel(*this, "PANEL")
		, m_floppy(*this, "board1:superio:fdc:%u", 0U)
		, m_out_kbd_led(*this, "led%u", 0U)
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

	virtual void machine_start() override ATTR_COLD;
	virtual void machine_reset() override ATTR_COLD;

	void pcd_nd_common(machine_config &config) ATTR_COLD;

	required_device<i386_device> m_maincpu;
	required_device<at_mb_device> m_mb;
	required_device<pcd5nd_memory_slot_device> m_memslot;
	required_device<ram_device> m_ram;

	// DRAM: bank 0 on board, banks 1-3 on the module
	std::unique_ptr<u8[]> m_dram_alloc;
	u8 *m_dram = nullptr;
	offs_t m_dram_size = 0;
	offs_t m_bank_size[4]{};
	offs_t m_bank_offset[4]{};
	u8 m_dram_config = 0xff;
	u8 m_onboard_mb = 8;
	// RAM size (-ram) to module banks: total MiB, bank 1, bank 2
	struct ram_option { u8 total, bank1, bank2; };
	const ram_option *m_ram_options = nullptr;
	int m_ram_option_count = 0;
	// DRAM configuration (registers 12 and 00) to MiB, from the BIOS table
	const u8 (*m_config_mb)[2] = nullptr;
	size_t m_config_count = 0;
	// probe configuration: bank window size and banks visible in it
	u8 m_probe_window_shift = 25;
	int m_probe_banks = 4;
	// 4ND: ACC register 1C bit 4 reports the second half of the 8 MiB card
	bool m_acc_1c_card8 = false;
	// SMRAM: where SMM sees it (5ND: D0000 after the BIOS relocated SMBASE,
	// 4ND: SMBASE stays at 30000) and the offset of the window above DRAM
	offs_t m_smram_smm_base = 0x000d0000;
	offs_t m_smram_window_offset = 0x10000;
	// 5ND: hot key SMIs only after the first SMI moved SMBASE to D0000;
	// the 4ND handler lives at the default SMBASE, the BIOS never moves it
	bool m_smi_needs_reloc = true;
	required_device<i80c51sl_device> m_kbc;
	required_device<pc_kbdc_device> m_kbd;
	required_device<pc_kbdc_device> m_aux;
	memory_view m_shadow;
	memory_view m_dseg;
	memory_view m_lowseg;
	required_ioport_array<16> m_kso;
	required_ioport m_panel;
	optional_device_array<floppy_connector, 2> m_floppy;
	output_finder<3> m_out_kbd_led;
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
	int m_kbc_a20 = 1;
	bool m_smm_ready = false;
	int m_smiact = 0;

	// keyboard controller board logic
	u8 m_kbc_latch[4]{};
	u8 m_kbc_p1 = 0xff;
	u8 m_kbc_p2 = 0xff;
	u8 m_kbc_p3 = 0xff;
	u8 m_kbc_led = 0;
	u8 m_kbc_reg[2]{};
	int m_kbd_clk = 1;
	int m_kbd_data = 1;
	int m_aux_clk = 1;
	int m_aux_data = 1;

	// SMM
	std::unique_ptr<u8[]> m_smram;
	offs_t m_smram_window = 0;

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

	void kbc_program(address_map &map) ATTR_COLD;
	void kbc_latch_w(offs_t offset, u8 data);
	u8 kbc_ksi_r(offs_t offset);
	void kbc_p1_w(u8 data);
	void kbc_p2_w(u8 data);
	u8 kbc_p3_r();
	void kbc_p3_w(u8 data);
	void kbc_rcl_w(int state);
	void kbd_clk_w(int state);
	void kbd_data_w(int state);
	void aux_clk_w(int state);
	void aux_data_w(int state);

	void smiact_w(int state);
	offs_t smram_top() const;
	void update_smram_window();
	void update_dram();
	void hotkey_smi();
	template <offs_t Port> u32 ide32_r(offs_t offset, u32 mem_mask);
	template <offs_t Port> void ide32_w(offs_t offset, u32 data, u32 mem_mask);

	static void superio_config(device_t *device);
};


class pcd5nd_state : public pcd_nd_state
{
public:
	pcd5nd_state(const machine_config &mconfig, device_type type, const char *tag)
		: pcd_nd_state(mconfig, type, tag)
		, m_vga(*this, "vga")
		, m_gain(*this, "GA_IN")
	{ }

	void pcd5nd(machine_config &config) ATTR_COLD;

private:
	required_device<f65545_vga_device> m_vga;
	required_ioport m_gain;

	void main_map_5nd(address_map &map) ATTR_COLD;
	void main_io_5nd(address_map &map) ATTR_COLD;
	void kbc_xdata(address_map &map) ATTR_COLD;
	u8 kbc_latch_r(offs_t offset);
	void kbc_led_w(u8 data);
	u8 kbc_p1_r();
};


class pcd4nd_state : public pcd_nd_state
{
public:
	pcd4nd_state(const machine_config &mconfig, device_type type, const char *tag)
		: pcd_nd_state(mconfig, type, tag)
		, m_vga(*this, "vga")
		, m_monitor(*this, "MONITOR")
	{ }

	void pcd4nd(machine_config &config) ATTR_COLD;

protected:
	virtual void machine_reset() override ATTR_COLD;

private:
	required_device<wd90c24a_vga_device> m_vga;
	required_ioport m_monitor;

	void main_map_4nd(address_map &map) ATTR_COLD;
	void main_io_4nd(address_map &map) ATTR_COLD;
	void kbc_led_w(u8 data);
	u8 kbc_p1_r();
	void kbc_p3_w(u8 data);
};


/***************************************************************************
    ACC chipset configuration registers
***************************************************************************/

u8 pcd_nd_state::acc_r(offs_t offset)
{
	if (offset == 0)
		return m_acc_index;

	if (m_acc_index == 0x1c && m_acc_1c_card8)
		return m_acc_regs[0x1c] | 0x10;
	return m_acc_regs[m_acc_index];
}

void pcd_nd_state::acc_w(offs_t offset, u8 data)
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

void pcd_nd_state::update_shadow()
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

    PCD-4ND (F3Q42): the BIOS builds the SMRAM image at 80000 and copies it
    to the window directly at the top of DRAM (EA00:0432, no 64 KiB gap).
    SMBASE stays at 30000, so SMM sees the SMRAM at 30000-3FFFF (the handler
    at EA00:5B88 uses 3000:xxxx for its data and stack); D0000 stays RAM.
    The hot key handler fetches the event code with command EB thru $64/$60.
***************************************************************************/

// SMI# stays asserted until the CPU acknowledges it with SMIACT#: the core
// samples the line between instructions, a zero length pulse would be lost
void pcd_nd_state::smiact_w(int state)
{
	if (state)
		m_maincpu->set_input_line(INPUT_LINE_SMI, CLEAR_LINE);
	if (!state && m_smiact)
		m_smm_ready = true;
	m_smiact = state;
	if (m_smram_smm_base == 0x00030000)
		m_lowseg.select(state ? 1 : 0);
	else
		m_dseg.select(state ? 1 : 0);
}

// DRAM configuration to MiB, as in the BIOS tables (5ND EA00:04E5, 4ND EA00:0402):
// the configurations 10, 14, 17 and 21 used by the BIOS are 8, 8+8, 8+8+8 and
// 8+32 MiB on the 5ND, 4, 4+4, 4+4+4 and 4+16 MiB on the 4ND
static const u8 pcd5nd_config_mb[][2] = {
	{ 0x00, 0x01 }, { 0x04, 0x02 }, { 0x07, 0x03 }, { 0x09, 0x04 }, { 0x10, 0x08 }, { 0x11, 0x05 },
	{ 0x12, 0x06 }, { 0x13, 0x07 }, { 0x14, 0x10 }, { 0x15, 0x09 }, { 0x16, 0x0a }, { 0x17, 0x18 },
	{ 0x18, 0x0d }, { 0x19, 0x10 }, { 0x20, 0x14 }, { 0x21, 0x28 }, { 0x22, 0x1c }, { 0x23, 0x20 },
	{ 0x24, 0x24 }, { 0x25, 0x28 }, { 0x26, 0x30 }, { 0x27, 0x34 }, { 0x28, 0x40 } };

static const u8 pcd4nd_config_mb[][2] = {
	{ 0x00, 0x01 }, { 0x04, 0x02 }, { 0x07, 0x03 }, { 0x09, 0x04 }, { 0x10, 0x04 }, { 0x11, 0x05 },
	{ 0x12, 0x06 }, { 0x13, 0x07 }, { 0x14, 0x08 }, { 0x15, 0x09 }, { 0x16, 0x0a }, { 0x17, 0x0c },
	{ 0x18, 0x0d }, { 0x19, 0x10 }, { 0x20, 0x14 }, { 0x21, 0x14 }, { 0x22, 0x1c }, { 0x23, 0x20 },
	{ 0x24, 0x24 }, { 0x25, 0x28 }, { 0x26, 0x30 }, { 0x27, 0x34 }, { 0x28, 0x40 },
	{ 0x3d, 0x0c }, // probe for the 8 MiB card, not in the BIOS table
	{ 0x3e, 0x0c } };

offs_t pcd_nd_state::smram_top() const
{
	const u8 key = ((m_acc_regs[0x12] & 0x03) << 4) | (m_acc_regs[0x00] & 0x0f);
	for (size_t i = 0; i < m_config_count; i++)
		if (m_config_mb[i][0] == key)
			return offs_t(m_config_mb[i][1]) << 20;
	return 0;
}

void pcd_nd_state::update_smram_window()
{
	address_space &space = m_maincpu->space(AS_PROGRAM);
	const offs_t top = smram_top();
	const offs_t window = (BIT(m_acc_regs[0x00], 7) && top) ? (top + m_smram_window_offset) : 0;
	if (window == m_smram_window)
		return;

	if (m_smram_window)
	{
		const offs_t old = m_smram_window;
		if (old + 0xffff < m_dram_size)
			space.install_ram(old, old + 0xffff, m_dram + old);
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

    PCD-4ND (F000:68B0): the probe configuration puts banks 0-3 at 0, 16, 32
    and 48 MiB, the tests are at +1, +2 and +4 MiB. Combinations (F000:5F46)
    4 / 4+4 / 4+16 MiB give 10h, 14h, 21h. The 8 MiB card looks like one
    4 MiB bank in the probe and sets register 1C bit 4: then POST selects
    configuration 3Dh, checks for memory at 8 MiB not repeating at 12 MiB and
    programs 3Eh (12 MiB, register 13 = 0Dh).
***************************************************************************/

void pcd_nd_state::update_dram()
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
		const offs_t window_size = offs_t(1) << m_probe_window_shift;
		for (int bank = 0; bank < m_probe_banks; bank++)
		{
			const offs_t size = m_bank_size[bank];
			if (!size)
				continue;
			const offs_t window = offs_t(bank) << m_probe_window_shift;
			for (offs_t start = window; start < window + window_size; start += size)
			{
				const offs_t first = std::max<offs_t>(start, 0x00100000);
				if (first < start + size)
					space.install_ram(first, start + size - 1, m_dram + m_bank_offset[bank] + (first - start));
			}
		}
		LOGACC("DRAM probe configuration\n");
		return;
	}

	const offs_t top = std::min(smram_top(), m_dram_size);
	if (top > 0x00100000)
		space.install_ram(0x00100000, top - 1, m_dram + 0x00100000);
	LOGACC("DRAM configuration %02x, %u KiB\n", config, top >> 10);
}

// each 32-bit access is two 16-bit accesses to the IDE data port
template <offs_t Port>
u32 pcd_nd_state::ide32_r(offs_t offset, u32 mem_mask)
{
	if (!BIT(m_acc_regs[0x30], 2))
		return 0xffffffff;

	address_space &io = m_maincpu->space(AS_IO);
	u32 data = 0;
	if (ACCESSING_BITS_0_15)
		data |= io.read_word(Port);
	if (ACCESSING_BITS_16_31)
		data |= u32(io.read_word(Port)) << 16;
	return data;
}

template <offs_t Port>
void pcd_nd_state::ide32_w(offs_t offset, u32 data, u32 mem_mask)
{
	if (!BIT(m_acc_regs[0x30], 2))
		return;

	address_space &io = m_maincpu->space(AS_IO);
	if (ACCESSING_BITS_0_15)
		io.write_word(Port, data & 0xffff);
	if (ACCESSING_BITS_16_31)
		io.write_word(Port, data >> 16);
}

// the keyboard controller pulls bit 3 of its output latch at $0002 low to
// report a hot key (Fn combination) to the chipset
void pcd_nd_state::hotkey_smi()
{
	LOGKBC("hot key SMI\n");
	m_acc_regs[0x7d] |= 0x10;
	// only once the BIOS has set up its SMI handler (first SMI completed)
	if (m_smm_ready || !m_smi_needs_reloc)
		m_maincpu->set_input_line(INPUT_LINE_SMI, ASSERT_LINE);
}


/***************************************************************************
    A20 gate, port 92h
***************************************************************************/

u8 pcd_nd_state::port92_r()
{
	return m_port92;
}

// A reset from the keyboard controller or port 92h with shutdown code 0 in
// CMOS (a real restart, e.g. Setup saving with KBC command FEh) also resets
// the PC87334: the BIOS probes for the Super I/O ID again, which the chip only
// returns after a reset, and otherwise programs $2e/$2f instead. Resets that
// resume POST (cache test, return from protected mode) keep the Super I/O as
// programmed from Setup, the BIOS does not set it up again after them.
void pcd_nd_state::system_reset()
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

void pcd_nd_state::port92_w(u8 data)
{
	if (BIT(data, 0) && !BIT(m_port92, 0))
		system_reset();

	m_port92 = data & 0x03;
	update_a20();
}

void pcd_nd_state::kbc_a20_w(int state)
{
	m_kbc_a20 = state;
	update_a20();
}

void pcd_nd_state::update_a20()
{
	m_maincpu->set_input_line(INPUT_LINE_A20, (m_kbc_a20 || BIT(m_port92, 1)) ? ASSERT_LINE : CLEAR_LINE);
}


/***************************************************************************
    Keyboard controller

    Intel 80C51SL (the 8XC51SL-AH with the second host register set) running
    Phoenix MultiKey "DK5Q3E21 1995-10-26" with the SNI extensions from an
    external 27C256 (U21), 16 MHz. The PC reaches it at $60/$64 and, thru the
    second register set, at $460/$464 (used by the SMI handler). Board logic
    as used by the firmware:
      $0000-$0003  output latches (write), $0000 reads the board status:
                   bits 5-4 panel ID bits 1-0, bit 2 low = diskette drive
                   module in the bay, bit 1 probably the docking unit; the
                   other bits decide the power-on path of the firmware
      $0002 bit 3  hot key, pulsed low (SMI, ACC register 7D bit 4)
      $0002 bit 4  system reset, active low: after power-on the firmware
                   waits about half a second, checks board status bit 7
                   and then releases it
      P1           data bus for two more latches, strobed by P0.5 (LED1) and
                   P0.6 (LED2); with P2.7 low a buffer drives P1 instead,
                   bit 0 is panel ID bit 2
      P3.0/P3.1    external keyboard clock/data (docking unit)
      P3.3/P3.5    trackball (PS/2 mouse) clock/data, P3.3 is INT1
      AIN0-3       battery/charger readings
    The keyboard matrix (16 scan lines x 8 sense lines) is decoded from the
    firmware tables (key code = KSI * 16 + KSO, table at $26FC).

    PCD-4ND (Phoenix MultiKey "DK9Q3C11 1994-07-27", no second register set):
    the firmware writes its latches thru P1 only, strobed high by P0.4 (RAM
    $AE, as the 5ND latch at $0000: keyboard LEDs), P0.7 (RAM $89, as the 5ND
    latch at $0002: hot key and system reset), P0.5 (RAM $8B) and P3.6
    (RAM $AF); P0.6 is a separate output. With P2.7 low a buffer drives P1,
    bits 5-4 are the panel type (inverted, 11 monochrome, 01 colour TFT),
    bit 2 low is the diskette drive module (as bit 2 of the 5ND board
    status), the BIOS reads the buffer with command C7.
***************************************************************************/

void pcd_nd_state::kbc_program(address_map &map)
{
	map(0x0000, 0x7fff).rom().region("kbc", 0);
}

void pcd5nd_state::kbc_xdata(address_map &map)
{
	map(0x0000, 0x0003).rw(FUNC(pcd5nd_state::kbc_latch_r), FUNC(pcd5nd_state::kbc_latch_w));
}

u8 pcd5nd_state::kbc_latch_r(offs_t offset)
{
	if (offset)
		return 0xff;

	const u8 panel = m_panel->read();
	const bool fdd = m_floppy[0].found() && m_floppy[0]->get_device();
	return (m_gain->read() & ~0x34) | ((panel & 0x03) << 4) | (fdd ? 0x00 : 0x04);
}

void pcd_nd_state::kbc_latch_w(offs_t offset, u8 data)
{
	const u8 old = m_kbc_latch[offset];
	m_kbc_latch[offset] = data;
	if (old != data)
		LOGKBC("%s: KBC latch %u = %02x\n", machine().describe_context(), offset, data);

	// keyboard LEDs on the function display: bit 3 Caps Lock, bit 4 Num Lock,
	// bit 5 Scroll Lock (outputs as with the AT keyboard: led0 Num, led1
	// Caps, led2 Scroll)
	if (offset == 0)
	{
		m_out_kbd_led[0] = BIT(data, 4);
		m_out_kbd_led[1] = BIT(data, 3);
		m_out_kbd_led[2] = BIT(data, 5);
	}

	if (offset == 2)
	{
		if (BIT(old, 3) && !BIT(data, 3))
			hotkey_smi();

		// the controller switches the system on (power button, resume) and
		// holds it in reset while bit 4 is low
		if (BIT(old ^ data, 4))
		{
			LOGKBC("%s: system %s\n", machine().describe_context(), BIT(data, 4) ? "running" : "held in reset");
			if (BIT(data, 4))
			{
				m_smm_ready = false;
				m_maincpu->set_input_line(INPUT_LINE_SMI, CLEAR_LINE);
			}
			m_maincpu->set_input_line(INPUT_LINE_RESET, BIT(data, 4) ? CLEAR_LINE : ASSERT_LINE);
		}
	}
}

u8 pcd_nd_state::kbc_ksi_r(offs_t offset)
{
	return m_kso[offset & 0x0f]->read();
}

void pcd5nd_state::kbc_led_w(u8 data)
{
	// P0.5 and P0.6 strobe P1 into two latches on the falling edge
	for (int i = 0; i < 2; i++)
	{
		const int bit = 1 + i;
		if (BIT(m_kbc_led, bit) && !BIT(data, bit))
		{
			if (m_kbc_reg[i] != m_kbc_p1)
				LOGKBC("%s: KBC P1 latch %u = %02x\n", machine().describe_context(), i, m_kbc_p1);
			m_kbc_reg[i] = m_kbc_p1;
		}
	}
	m_kbc_led = data;
}

u8 pcd5nd_state::kbc_p1_r()
{
	// with P2.7 low a buffer drives P1, bit 0 is panel ID bit 2
	if (!BIT(m_kbc_p2, 7))
		return 0xfe | BIT(m_panel->read(), 2);
	return m_kbc_p1;
}

void pcd4nd_state::kbc_led_w(u8 data)
{
	// P0.4, P0.5 and P0.7 (LED0, LED1, LED3) strobe P1 into latches
	if (!BIT(m_kbc_led, 0) && BIT(data, 0))
		kbc_latch_w(0, m_kbc_p1);
	if (!BIT(m_kbc_led, 1) && BIT(data, 1))
		kbc_latch_w(1, m_kbc_p1);
	if (!BIT(m_kbc_led, 3) && BIT(data, 3))
		kbc_latch_w(2, m_kbc_p1);
	m_kbc_led = data;
}

u8 pcd4nd_state::kbc_p1_r()
{
	// with P2.7 low a buffer drives P1, bits 5-4 are the panel type, bit 2
	// low = diskette drive module in the bay (POST clears the drive type in
	// CMOS $10 without it)
	if (!BIT(m_kbc_p2, 7))
	{
		const bool fdd = m_floppy[0].found() && m_floppy[0]->get_device();
		return 0xca | (fdd ? 0x00 : 0x04) | (m_panel->read() & 0x30);
	}
	return m_kbc_p1;
}

void pcd4nd_state::kbc_p3_w(u8 data)
{
	// P3.6 strobes P1 into the fourth latch
	if (!BIT(m_kbc_p3, 6) && BIT(data, 6))
		kbc_latch_w(3, m_kbc_p1);
	pcd_nd_state::kbc_p3_w(data);
}

void pcd_nd_state::kbc_p1_w(u8 data)
{
	m_kbc_p1 = data;
}

void pcd_nd_state::kbc_p2_w(u8 data)
{
	m_kbc_p2 = data;
}

u8 pcd_nd_state::kbc_p3_r()
{
	// open drain lines: the controller's own output and the device
	return m_kbc_p3
			& ~(m_kbd_clk ? 0x00 : 0x01) & ~(m_kbd_data ? 0x00 : 0x02)
			& ~(m_aux_clk ? 0x00 : 0x08) & ~(m_aux_data ? 0x00 : 0x20);
}

void pcd_nd_state::kbc_p3_w(u8 data)
{
	m_kbc_p3 = data;
	m_kbd->clock_write_from_mb(BIT(data, 0));
	m_kbd->data_write_from_mb(BIT(data, 1));
	m_aux->clock_write_from_mb(BIT(data, 3));
	m_aux->data_write_from_mb(BIT(data, 5));
}

void pcd_nd_state::kbd_clk_w(int state)
{
	m_kbd_clk = state;
	m_kbc->sif0_w(state);
}

void pcd_nd_state::kbd_data_w(int state)
{
	m_kbd_data = state;
}

void pcd_nd_state::aux_clk_w(int state)
{
	m_aux_clk = state;
	m_kbc->set_input_line(MCS51_INT1_LINE, state ? CLEAR_LINE : ASSERT_LINE);
}

void pcd_nd_state::aux_data_w(int state)
{
	m_aux_data = state;
}

// RCL (host reset), active low
void pcd_nd_state::kbc_rcl_w(int state)
{
	if (!state)
		system_reset();
}


/***************************************************************************
    Address maps
***************************************************************************/

void pcd_nd_state::main_map(address_map &map)
{
	map.unmap_value_high();
	// RAM is installed in machine_start, video memory in the model maps
	// RAM normally, SMRAM in SMM on the 4ND (SMBASE stays at 30000)
	map(0x00030000, 0x0003ffff).view(m_lowseg);
	m_lowseg[0](0x00030000, 0x0003ffff).nopw();
	m_lowseg[1](0x00030000, 0x0003ffff).nopw();
	// RAM normally, SMRAM in SMM on the 5ND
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

void pcd_nd_state::main_io(address_map &map)
{
	map.unmap_value_high();
	map(0x0000, 0x001f).rw("mb:dma8237_1", FUNC(am9517a_device::read), FUNC(am9517a_device::write));
	map(0x0020, 0x0023).rw("mb:pic8259_master", FUNC(pic8259_device::read), FUNC(pic8259_device::write)).umask32(0x0000ffff);
	// $22/$24 is written once during POST (54h/44h), purpose unknown
	// (nopw() ignores the unit mask and would swallow the PIC writes too)
	map(0x0022, 0x0022).lw8(NAME([] (u8 data) { }));
	map(0x0024, 0x0024).lw8(NAME([] (u8 data) { }));
	map(0x0040, 0x005f).rw("mb:pit8254", FUNC(pit8254_device::read), FUNC(pit8254_device::write));
	map(0x0060, 0x0060).lrw8(NAME([this] () { return m_kbc->host_r(0); }), NAME([this] (u8 data) { m_kbc->host_w(0, data); }));
	map(0x0061, 0x0061).rw(m_mb, FUNC(at_mb_device::portb_r), FUNC(at_mb_device::portb_w));
	map(0x0064, 0x0064).lrw8(NAME([this] () { return m_kbc->host_r(1); }), NAME([this] (u8 data) { m_kbc->host_w(1, data); }));
	map(0x0070, 0x007f).w(m_mb, FUNC(at_mb_device::rtcas_nmi_w)).umask32(0x00ff00ff);
	map(0x0070, 0x007f).rw("mb:rtc", FUNC(mc146818_device::data_r), FUNC(mc146818_device::data_w)).umask32(0xff00ff00);
	map(0x0080, 0x008f).rw(m_mb, FUNC(at_mb_device::page8_r), FUNC(at_mb_device::page8_w));
	map(0x0092, 0x0092).rw(FUNC(pcd_nd_state::port92_r), FUNC(pcd_nd_state::port92_w));
	map(0x00a0, 0x00a3).rw("mb:pic8259_slave", FUNC(pic8259_device::read), FUNC(pic8259_device::write)).umask32(0x0000ffff);
	map(0x00c0, 0x00df).rw("mb:dma8237_2", FUNC(am9517a_device::read), FUNC(am9517a_device::write)).umask32(0x00ff00ff);
	map(0x00ed, 0x00ed).lw8(NAME([] (u8 data) { })); // I/O delay
	map(0x00f0, 0x00f0).w(m_mb, FUNC(at_mb_device::fpu_clear_w));
	map(0x00f2, 0x00f3).rw(FUNC(pcd_nd_state::acc_r), FUNC(pcd_nd_state::acc_w));
	// 32-bit IDE data ports of the chipset: with ACC register 30h bit 2 set
	// the BIOS transfers sectors with rep insd/outsd at 1F0h+400h (170h+400h)
	map(0x05f0, 0x05f3).rw(FUNC(pcd_nd_state::ide32_r<0x1f0>), FUNC(pcd_nd_state::ide32_w<0x1f0>));
	map(0x0570, 0x0573).rw(FUNC(pcd_nd_state::ide32_r<0x170>), FUNC(pcd_nd_state::ide32_w<0x170>));

	// second keyboard controller register set, used by the SMI handler of
	// the 5ND (the 4ND firmware leaves it disabled, it reads back as $ff)
	map(0x0460, 0x0460).lrw8(NAME([this] () { return m_kbc->host_r(2); }), NAME([this] (u8 data) { m_kbc->host_w(2, data); }));
	map(0x0464, 0x0464).lrw8(NAME([this] () { return m_kbc->host_r(3); }), NAME([this] (u8 data) { m_kbc->host_w(3, data); }));
}

void pcd5nd_state::main_map_5nd(address_map &map)
{
	main_map(map);
	map(0x000a0000, 0x000bffff).rw(m_vga, FUNC(f65545_vga_device::mem_r), FUNC(f65545_vga_device::mem_w));
}

void pcd5nd_state::main_io_5nd(address_map &map)
{
	main_io(map);
	map(0x03b0, 0x03df).m(m_vga, FUNC(f65545_vga_device::io_map));
}

void pcd4nd_state::main_map_4nd(address_map &map)
{
	main_map(map);
	map(0x000a0000, 0x000bffff).rw(m_vga, FUNC(wd90c24a_vga_device::mem_r), FUNC(wd90c24a_vga_device::mem_w));
}

void pcd4nd_state::main_io_4nd(address_map &map)
{
	main_io(map);
	map(0x03b0, 0x03df).m(m_vga, FUNC(wd90c24a_vga_device::io_map));
}


/***************************************************************************
    Machine
***************************************************************************/

static INPUT_PORTS_START( pcd_nd )
	PORT_START("AIN0")
	PORT_ADJUSTER(0xc0, "KBC AIN0")
	PORT_START("AIN1")
	PORT_ADJUSTER(0xc0, "KBC AIN1")
	PORT_START("AIN2")
	PORT_ADJUSTER(0xc0, "KBC AIN2")
	PORT_START("AIN3")
	PORT_ADJUSTER(0xc0, "KBC AIN3")

	// built-in keyboard, German layout, sense lines KSI0-7 per scan line
	PORT_START("KSO0")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("Alt") PORT_CODE(KEYCODE_LALT) PORT_CHAR(UCHAR_MAMEKEY(LALT))
	PORT_BIT( 0x06, IP_ACTIVE_LOW, IPT_UNUSED )
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("Pause") PORT_CODE(KEYCODE_PAUSE) PORT_CHAR(UCHAR_MAMEKEY(PAUSE))
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("Scroll Lock") PORT_CODE(KEYCODE_SCRLOCK) PORT_CHAR(UCHAR_MAMEKEY(SCRLOCK))
	PORT_BIT( 0x60, IP_ACTIVE_LOW, IPT_UNUSED )
	PORT_BIT( 0x80, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("Alt Gr") PORT_CODE(KEYCODE_RALT) PORT_CHAR(UCHAR_MAMEKEY(RALT))

	PORT_START("KSO1")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME(UTF8_UP) PORT_CODE(KEYCODE_UP) PORT_CHAR(UCHAR_MAMEKEY(UP))
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_UNUSED )
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("Home") PORT_CODE(KEYCODE_HOME) PORT_CHAR(UCHAR_MAMEKEY(HOME))
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("End") PORT_CODE(KEYCODE_END) PORT_CHAR(UCHAR_MAMEKEY(END))
	PORT_BIT( 0x30, IP_ACTIVE_LOW, IPT_UNUSED )
	PORT_BIT( 0x40, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("Print Screen") PORT_CODE(KEYCODE_PRTSCR) PORT_CHAR(UCHAR_MAMEKEY(PRTSCR))
	PORT_BIT( 0x80, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME(UTF8_LEFT) PORT_CODE(KEYCODE_LEFT) PORT_CHAR(UCHAR_MAMEKEY(LEFT))

	PORT_START("KSO2")
	PORT_BIT( 0x03, IP_ACTIVE_LOW, IPT_UNUSED )
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("Page Up") PORT_CODE(KEYCODE_PGUP) PORT_CHAR(UCHAR_MAMEKEY(PGUP))
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("Page Down") PORT_CODE(KEYCODE_PGDN) PORT_CHAR(UCHAR_MAMEKEY(PGDN))
	PORT_BIT( 0xf0, IP_ACTIVE_LOW, IPT_UNUSED )

	PORT_START("KSO3")
	PORT_BIT( 0x03, IP_ACTIVE_LOW, IPT_UNUSED )
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("Insert") PORT_CODE(KEYCODE_INSERT) PORT_CHAR(UCHAR_MAMEKEY(INSERT))
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("F12") PORT_CODE(KEYCODE_F12) PORT_CHAR(UCHAR_MAMEKEY(F12))
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_UNUSED )
	// the Windows keys tend to be taken by the host OS, so the Menu key is
	// the default; the field can be reassigned in the input menu
	PORT_BIT( 0x20, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("Fn") PORT_CODE(KEYCODE_MENU) PORT_CODE(KEYCODE_RWIN)
	PORT_BIT( 0x40, IP_ACTIVE_LOW, IPT_UNUSED )
	PORT_BIT( 0x80, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME(UTF8_RIGHT) PORT_CODE(KEYCODE_RIGHT) PORT_CHAR(UCHAR_MAMEKEY(RIGHT))

	PORT_START("KSO4")
	PORT_BIT( 0x03, IP_ACTIVE_LOW, IPT_UNUSED )
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("Delete") PORT_CODE(KEYCODE_DEL) PORT_CHAR(UCHAR_MAMEKEY(DEL))
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("F11") PORT_CODE(KEYCODE_F11) PORT_CHAR(UCHAR_MAMEKEY(F11))
	PORT_BIT( 0x30, IP_ACTIVE_LOW, IPT_UNUSED )
	PORT_BIT( 0x40, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("Num Lock") PORT_CODE(KEYCODE_NUMLOCK) PORT_CHAR(UCHAR_MAMEKEY(NUMLOCK))
	PORT_BIT( 0x80, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME(UTF8_DOWN) PORT_CODE(KEYCODE_DOWN) PORT_CHAR(UCHAR_MAMEKEY(DOWN))

	PORT_START("KSO5")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME(u8"\u00c4") PORT_CODE(KEYCODE_QUOTE)
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME(u8"\u00dc") PORT_CODE(KEYCODE_OPENBRACE)
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME(u8"\u00df ?") PORT_CODE(KEYCODE_MINUS)
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("0 =") PORT_CODE(KEYCODE_0)
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("P") PORT_CODE(KEYCODE_P)
	PORT_BIT( 0x20, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME(u8"\u00d6") PORT_CODE(KEYCODE_COLON)
	PORT_BIT( 0x40, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("< >") PORT_CODE(KEYCODE_BACKSLASH2)
	PORT_BIT( 0x80, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("- _") PORT_CODE(KEYCODE_SLASH)

	PORT_START("KSO6")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_UNUSED )
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("F7") PORT_CODE(KEYCODE_F7) PORT_CHAR(UCHAR_MAMEKEY(F7))
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("F8") PORT_CODE(KEYCODE_F8) PORT_CHAR(UCHAR_MAMEKEY(F8))
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("9 )") PORT_CODE(KEYCODE_9)
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("O") PORT_CODE(KEYCODE_O)
	PORT_BIT( 0x20, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("L") PORT_CODE(KEYCODE_L)
	PORT_BIT( 0x40, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME(". :") PORT_CODE(KEYCODE_STOP)
	PORT_BIT( 0x80, IP_ACTIVE_LOW, IPT_UNUSED )

	PORT_START("KSO7")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("F6") PORT_CODE(KEYCODE_F6) PORT_CHAR(UCHAR_MAMEKEY(F6))
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("+ *") PORT_CODE(KEYCODE_CLOSEBRACE)
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME(u8"\u00b4 `") PORT_CODE(KEYCODE_EQUALS)
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("8 (") PORT_CODE(KEYCODE_8)
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("I") PORT_CODE(KEYCODE_I)
	PORT_BIT( 0x20, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("K") PORT_CODE(KEYCODE_K)
	PORT_BIT( 0x40, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME(", ;") PORT_CODE(KEYCODE_COMMA)
	PORT_BIT( 0x80, IP_ACTIVE_LOW, IPT_UNUSED )

	PORT_START("KSO8")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("H") PORT_CODE(KEYCODE_H)
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("Z") PORT_CODE(KEYCODE_Y)
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("6 &") PORT_CODE(KEYCODE_6)
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("7 /") PORT_CODE(KEYCODE_7)
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("U") PORT_CODE(KEYCODE_U)
	PORT_BIT( 0x20, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("J") PORT_CODE(KEYCODE_J)
	PORT_BIT( 0x40, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("M") PORT_CODE(KEYCODE_M)
	PORT_BIT( 0x80, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("N") PORT_CODE(KEYCODE_N)

	PORT_START("KSO9")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("F5") PORT_CODE(KEYCODE_F5) PORT_CHAR(UCHAR_MAMEKEY(F5))
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("Backspace") PORT_CODE(KEYCODE_BACKSPACE) PORT_CHAR(8)
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("F9") PORT_CODE(KEYCODE_F9) PORT_CHAR(UCHAR_MAMEKEY(F9))
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("F10") PORT_CODE(KEYCODE_F10) PORT_CHAR(UCHAR_MAMEKEY(F10))
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_UNUSED )
	PORT_BIT( 0x20, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("# '") PORT_CODE(KEYCODE_BACKSLASH)
	PORT_BIT( 0x40, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("Enter") PORT_CODE(KEYCODE_ENTER) PORT_CODE(KEYCODE_ENTER_PAD) PORT_CHAR(13)
	PORT_BIT( 0x80, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("Space") PORT_CODE(KEYCODE_SPACE) PORT_CHAR(' ')

	PORT_START("KSO10")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("G") PORT_CODE(KEYCODE_G)
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("T") PORT_CODE(KEYCODE_T)
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("5 %") PORT_CODE(KEYCODE_5)
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("4 $") PORT_CODE(KEYCODE_4)
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("R") PORT_CODE(KEYCODE_R)
	PORT_BIT( 0x20, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("F") PORT_CODE(KEYCODE_F)
	PORT_BIT( 0x40, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("V") PORT_CODE(KEYCODE_V)
	PORT_BIT( 0x80, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("B") PORT_CODE(KEYCODE_B)

	PORT_START("KSO11")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("F4") PORT_CODE(KEYCODE_F4) PORT_CHAR(UCHAR_MAMEKEY(F4))
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("F3") PORT_CODE(KEYCODE_F3) PORT_CHAR(UCHAR_MAMEKEY(F3))
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("F2") PORT_CODE(KEYCODE_F2) PORT_CHAR(UCHAR_MAMEKEY(F2))
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME(u8"3 \u00a7") PORT_CODE(KEYCODE_3)
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("E") PORT_CODE(KEYCODE_E)
	PORT_BIT( 0x20, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("D") PORT_CODE(KEYCODE_D)
	PORT_BIT( 0x40, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("C") PORT_CODE(KEYCODE_C)
	PORT_BIT( 0x80, IP_ACTIVE_LOW, IPT_UNUSED )

	PORT_START("KSO12")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_UNUSED )
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("Caps Lock") PORT_CODE(KEYCODE_CAPSLOCK) PORT_CHAR(UCHAR_MAMEKEY(CAPSLOCK))
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("F1") PORT_CODE(KEYCODE_F1) PORT_CHAR(UCHAR_MAMEKEY(F1))
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("2 \"") PORT_CODE(KEYCODE_2)
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("W") PORT_CODE(KEYCODE_W)
	PORT_BIT( 0x20, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("S") PORT_CODE(KEYCODE_S)
	PORT_BIT( 0x40, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("X") PORT_CODE(KEYCODE_X)
	PORT_BIT( 0x80, IP_ACTIVE_LOW, IPT_UNUSED )

	PORT_START("KSO13")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("Esc") PORT_CODE(KEYCODE_ESC) PORT_CHAR(UCHAR_MAMEKEY(ESC))
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("Tab") PORT_CODE(KEYCODE_TAB) PORT_CHAR(9)
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME(u8"^ \u00b0") PORT_CODE(KEYCODE_TILDE)
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("1 !") PORT_CODE(KEYCODE_1)
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("Q") PORT_CODE(KEYCODE_Q)
	PORT_BIT( 0x20, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("A") PORT_CODE(KEYCODE_A)
	PORT_BIT( 0x40, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("Y") PORT_CODE(KEYCODE_Z)
	PORT_BIT( 0x80, IP_ACTIVE_LOW, IPT_UNUSED )

	PORT_START("KSO14")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_UNUSED )
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("Left Shift") PORT_CODE(KEYCODE_LSHIFT) PORT_CHAR(UCHAR_SHIFT_1)
	PORT_BIT( 0x3c, IP_ACTIVE_LOW, IPT_UNUSED )
	PORT_BIT( 0x40, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("Right Shift") PORT_CODE(KEYCODE_RSHIFT)
	PORT_BIT( 0x80, IP_ACTIVE_LOW, IPT_UNUSED )

	PORT_START("KSO15")
	PORT_BIT( 0x03, IP_ACTIVE_LOW, IPT_UNUSED )
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_KEYBOARD ) PORT_NAME("Ctrl") PORT_CODE(KEYCODE_LCONTROL) PORT_CODE(KEYCODE_RCONTROL) PORT_CHAR(UCHAR_MAMEKEY(LCONTROL))
	PORT_BIT( 0xf8, IP_ACTIVE_LOW, IPT_UNUSED )
INPUT_PORTS_END

static INPUT_PORTS_START( pcd5nd )
	PORT_INCLUDE( pcd_nd )

	PORT_START("PANEL")
	PORT_CONFNAME( 0x07, 0x01, "LCD panel" )
	PORT_CONFSETTING(    0x01, "TFT colour 800x600" )
	PORT_CONFSETTING(    0x00, "TFT colour 640x480" )

	PORT_START("GA_IN")
	PORT_CONFNAME( 0x01, 0x01, "Board status bit 0" )
	PORT_CONFSETTING(    0x00, "0" )
	PORT_CONFSETTING(    0x01, "1" )
	PORT_CONFNAME( 0x02, 0x02, "Board status bit 1 (docking unit?)" )
	PORT_CONFSETTING(    0x00, "0" )
	PORT_CONFSETTING(    0x02, "1" )
	PORT_CONFNAME( 0x08, 0x08, "Board status bit 3" )
	PORT_CONFSETTING(    0x00, "0" )
	PORT_CONFSETTING(    0x08, "1" )
	PORT_CONFNAME( 0x40, 0x40, "Board status bit 6" )
	PORT_CONFSETTING(    0x00, "0" )
	PORT_CONFSETTING(    0x40, "1" )
	PORT_CONFNAME( 0x80, 0x80, "Board status bit 7" )
	PORT_CONFSETTING(    0x00, "0" )
	PORT_CONFSETTING(    0x80, "1" )
INPUT_PORTS_END

static INPUT_PORTS_START( pcd4nd )
	PORT_INCLUDE( pcd_nd )

	// panel type at the keyboard controller, P1 bits 5-4 thru the buffer
	PORT_START("PANEL")
	PORT_CONFNAME( 0x30, 0x10, "LCD panel" )
	PORT_CONFSETTING(    0x10, "Colour 640x480" )
	PORT_CONFSETTING(    0x30, "Monochrome 640x480" )

	// a monitor at the CRT connector (Setup "Display Device": LCD, CRT, LCD & CRT)
	PORT_START("MONITOR")
	PORT_CONFNAME( 0x01, 0x00, "External monitor" )
	PORT_CONFSETTING(    0x00, "Not connected" )
	PORT_CONFSETTING(    0x01, "Connected" )
INPUT_PORTS_END

void pcd_nd_state::machine_start()
{
	address_space &space = m_maincpu->space(AS_PROGRAM);

	// bank 0 is the on board memory, the module adds banks 1 (and 2);
	// a RAM size other than the on board memory selects the module itself
	u8 bank1 = m_memslot->bank_mb(0);
	u8 bank2 = m_memslot->bank_mb(1);
	const u32 ram_mb = m_ram->size() >> 20;
	if (ram_mb != m_onboard_mb)
	{
		for (int i = 0; i < m_ram_option_count; i++)
		{
			if (m_ram_options[i].total != ram_mb)
				continue;
			if ((bank1 || bank2) && ((bank1 != m_ram_options[i].bank1) || (bank2 != m_ram_options[i].bank2)))
				logerror("RAM size %u MiB overrides the memory slot\n", ram_mb);
			bank1 = m_ram_options[i].bank1;
			bank2 = m_ram_options[i].bank2;
		}
	}
	m_bank_size[0] = offs_t(m_onboard_mb) << 20;
	m_bank_size[1] = offs_t(bank1) << 20;
	m_bank_size[2] = offs_t(bank2) << 20;
	m_bank_size[3] = 0;
	m_acc_1c_card8 = (m_probe_banks < 3) && m_bank_size[2];
	m_dram_size = 0;
	for (int bank = 0; bank < 4; bank++)
	{
		m_bank_offset[bank] = m_dram_size;
		m_dram_size += m_bank_size[bank];
	}
	// the RAM device holds the memory unless only the slot selected a module
	if (m_ram->size() == m_dram_size)
	{
		m_dram = m_ram->pointer();
	}
	else
	{
		m_dram_alloc = std::make_unique<u8[]>(m_dram_size);
		m_dram = m_dram_alloc.get();
		save_pointer(NAME(m_dram_alloc), m_dram_size);
	}
	std::fill_n(m_dram, m_dram_size, 0);
	u8 *const ram = m_dram;

	m_smram = std::make_unique<u8[]>(0x10000);
	std::fill_n(m_smram.get(), 0x10000, 0);

	space.install_ram(0x00000000, 0x0002ffff, ram);
	space.install_ram(0x00040000, 0x0009ffff, ram + 0x40000);
	space.install_ram(0x000c0000, 0x000cffff, ram + 0xc0000);

	m_lowseg[0].install_ram(0x00030000, 0x0003ffff, ram + 0x30000);
	m_lowseg[1].install_ram(0x00030000, 0x0003ffff, m_smram.get());
	m_dseg[0].install_ram(0x000d0000, 0x000dffff, ram + 0xd0000);
	m_dseg[1].install_ram(0x000d0000, 0x000dffff, m_smram.get());

	m_shadow[1].install_writeonly(0x000e0000, 0x000fffff, ram + 0xe0000);
	m_shadow[2].install_rom(0x000e0000, 0x000fffff, ram + 0xe0000);
	m_shadow[3].install_ram(0x000e0000, 0x000fffff, ram + 0xe0000);

	save_item(NAME(m_dram_config));
	save_item(NAME(m_acc_index));
	save_item(NAME(m_acc_regs));
	save_item(NAME(m_port92));
	save_item(NAME(m_kbc_a20));
	save_item(NAME(m_smm_ready));
	save_item(NAME(m_smiact));
	save_item(NAME(m_kbc_latch));
	save_item(NAME(m_kbc_p1));
	save_item(NAME(m_kbc_p2));
	save_item(NAME(m_kbc_p3));
	save_item(NAME(m_kbc_led));
	save_item(NAME(m_kbc_reg));
	save_item(NAME(m_kbd_clk));
	save_item(NAME(m_kbd_data));
	save_item(NAME(m_aux_clk));
	save_item(NAME(m_aux_data));
	save_pointer(NAME(m_smram), 0x10000);
	save_item(NAME(m_smram_window));
	save_item(NAME(m_hdd_until));

	m_status_timer = timer_alloc(FUNC(pcd_nd_state::status_update), this);
}

/***************************************************************************
    Function display

    The real one is driven by the keyboard/power management controller (thru
    latches not identified yet), it is derived here: running from the mains
    adapter with a full battery in compartment 1, CPU at full speed, disk
    symbols while the drive motor runs or the IDE ports are accessed.
***************************************************************************/

TIMER_CALLBACK_MEMBER(pcd_nd_state::status_update)
{
	bool fdd = false;
	for (auto &conn : m_floppy)
		if (conn.found() && conn->get_device() && !conn->get_device()->mon_r())
			fdd = true;
	m_out_fdd = fdd ? 1 : 0;
	m_out_hdd = (machine().time() < m_hdd_until) ? 1 : 0;
}

void pcd_nd_state::machine_reset()
{
	m_smm_ready = false;
	m_smiact = 0;
	m_acc_index = 0;
	std::fill(std::begin(m_acc_regs), std::end(m_acc_regs), 0);
	update_shadow();
	m_dram_config = 0xff;
	update_dram();

	m_port92 = 0;
	update_a20();

	// the keyboard controller powers the system up after about half a second
	std::fill(std::begin(m_kbc_latch), std::end(m_kbc_latch), 0x00);
	m_maincpu->set_input_line(INPUT_LINE_RESET, ASSERT_LINE);
	m_dseg.select(0);
	m_lowseg.select(0);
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
}

void pcd4nd_state::machine_reset()
{
	pcd_nd_state::machine_reset();
	m_vga->set_mono_panel(m_panel->read() == 0x30);
	m_vga->set_crt_connected(BIT(m_monitor->read(), 0));
}

static void pcd5nd_isa_onboard(device_slot_interface &device)
{
	device.option_add_internal("superio", PC87334);
}

void pcd_nd_state::superio_config(device_t *device)
{
	pc87334_device &superio = *downcast<pc87334_device *>(device);
	superio.set_baddr(0); // index/data at $398/$399, as probed first by the BIOS
	superio.txd1().set(":serport", FUNC(rs232_port_device::write_txd));
	superio.ndtr1().set(":serport", FUNC(rs232_port_device::write_dtr));
	superio.nrts1().set(":serport", FUNC(rs232_port_device::write_rts));
}

// everything but the CPU, video, memory card and the keyboard controller's board logic
void pcd_nd_state::pcd_nd_common(machine_config &config)
{
	m_maincpu->set_irq_acknowledge_callback("mb:pic8259_master", FUNC(pic8259_device::inta_cb));
	m_maincpu->smiact().set(FUNC(pcd_nd_state::smiact_w));

	AT_MB(config, m_mb).at_softlists(config);

	// the keyboard controller sits outside the chipset, see above
	config.device_remove("mb:keybc");
	I80C51SL(config, m_kbc, 16_MHz_XTAL);
	m_kbc->set_addrmap(AS_PROGRAM, &pcd_nd_state::kbc_program);
	m_kbc->ksi_cb().set(FUNC(pcd_nd_state::kbc_ksi_r));
	m_kbc->ain_cb<0>().set_ioport("AIN0");
	m_kbc->ain_cb<1>().set_ioport("AIN1");
	m_kbc->ain_cb<2>().set_ioport("AIN2");
	m_kbc->ain_cb<3>().set_ioport("AIN3");
	m_kbc->port_out_cb<1>().set(FUNC(pcd_nd_state::kbc_p1_w));
	m_kbc->port_out_cb<2>().set(FUNC(pcd_nd_state::kbc_p2_w));
	m_kbc->port_in_cb<3>().set(FUNC(pcd_nd_state::kbc_p3_r));
	m_kbc->pcobf_cb().set("mb:pic8259_master", FUNC(pic8259_device::ir1_w));
	m_kbc->auxobf1_cb().set("mb:pic8259_slave", FUNC(pic8259_device::ir4_w));
	m_kbc->gatea20_cb().set(FUNC(pcd_nd_state::kbc_a20_w));
	m_kbc->rcl_cb().set(FUNC(pcd_nd_state::kbc_rcl_w));

	// external keyboard on the docking unit, trackball
	PC_KBDC(config, m_kbd, pc_at_keyboards, nullptr);
	m_kbd->out_clock_cb().set(FUNC(pcd_nd_state::kbd_clk_w));
	m_kbd->out_data_cb().set(FUNC(pcd_nd_state::kbd_data_w));
	PC_KBDC(config, m_aux, ps2_mice, STR_HLE_PS2_MOUSE);
	m_aux->out_clock_cb().set(FUNC(pcd_nd_state::aux_clk_w));
	m_aux->out_data_cb().set(FUNC(pcd_nd_state::aux_data_w));

	// DS12885 with 128 bytes of CMOS, the panel ID lives at $41
	ds12885_device &rtc(DS12885(config.replace(), "mb:rtc"));
	rtc.irq().set("mb:pic8259_slave", FUNC(pic8259_device::ir0_w));
	rtc.set_century_index(0x32);

	// on board devices: PC87334 at $398 (FDC, COM1, IrDA UART, LPT), IDE stand-in
	ISA16_SLOT(config, "board1", 0, "mb:isabus", pcd5nd_isa_onboard, "superio", true).set_option_machine_config("superio", superio_config);
	ISA16_SLOT(config, "board2", 0, "mb:isabus", pc_isa16_cards, "ide", true);

	rs232_port_device &serport(RS232_PORT(config, "serport", default_rs232_devices, nullptr));
	serport.rxd_handler().set("board1:superio", FUNC(pc87334_device::rxd1_w));
	serport.dcd_handler().set("board1:superio", FUNC(pc87334_device::ndcd1_w));
	serport.dsr_handler().set("board1:superio", FUNC(pc87334_device::ndsr1_w));
	serport.ri_handler().set("board1:superio", FUNC(pc87334_device::nri1_w));
	serport.cts_handler().set("board1:superio", FUNC(pc87334_device::ncts1_w));

	config.set_default_layout(layout_pcd5nd);
}

void pcd5nd_state::pcd5nd(machine_config &config)
{
	PENTIUM(config, m_maincpu, 90'000'000); // P54C/LM, 60 MHz bus x 1.5
	m_maincpu->set_addrmap(AS_PROGRAM, &pcd5nd_state::main_map_5nd);
	m_maincpu->set_addrmap(AS_IO, &pcd5nd_state::main_io_5nd);

	pcd_nd_common(config);
	m_onboard_mb = 8;
	m_config_mb = pcd5nd_config_mb;
	m_config_count = std::size(pcd5nd_config_mb);

	m_kbc->set_addrmap(AS_DATA, &pcd5nd_state::kbc_xdata);
	m_kbc->led_cb().set(FUNC(pcd5nd_state::kbc_led_w));
	m_kbc->port_in_cb<1>().set(FUNC(pcd5nd_state::kbc_p1_r));
	m_kbc->port_out_cb<3>().set(FUNC(pcd5nd_state::kbc_p3_w));

	// VL-Bus video
	screen_device &screen(SCREEN(config, "screen").set_lcd());
	screen.set_raw(25.175_MHz_XTAL, 1056, 0, 800, 628, 0, 600);
	screen.set_screen_update(m_vga, FUNC(f65545_vga_device::screen_update));

	F65545_VGA(config, m_vga, 0);
	m_vga->set_screen("screen");
	m_vga->set_vram_size(0x100000);

	// 8 MiB on board plus the module: 8, 16, 24 or 40 MiB in total
	PCD5ND_MEMORY_SLOT(config, m_memslot, pcd5nd_memory_modules, nullptr);
	static const ram_option ram_5nd[] = { { 16, 8, 0 }, { 24, 8, 8 }, { 40, 32, 0 } };
	m_ram_options = ram_5nd;
	m_ram_option_count = std::size(ram_5nd);
	RAM(config, m_ram).set_default_size("8M").set_extra_options("16M,24M,40M");
}

void pcd4nd_state::pcd4nd(machine_config &config)
{
	I486DX4(config, m_maincpu, 75'000'000); // DX4-75, 25 MHz bus x 3
	m_maincpu->set_addrmap(AS_PROGRAM, &pcd4nd_state::main_map_4nd);
	m_maincpu->set_addrmap(AS_IO, &pcd4nd_state::main_io_4nd);

	pcd_nd_common(config);
	m_onboard_mb = 4;
	m_config_mb = pcd4nd_config_mb;
	m_config_count = std::size(pcd4nd_config_mb);
	m_probe_window_shift = 24;
	m_smram_smm_base = 0x00030000;
	m_smram_window_offset = 0;
	m_smi_needs_reloc = false;
	m_probe_banks = 2; // the second half of the 8 MiB card is not seen by the probe

	m_kbc->led_cb().set(FUNC(pcd4nd_state::kbc_led_w));
	m_kbc->port_in_cb<1>().set(FUNC(pcd4nd_state::kbc_p1_r));
	m_kbc->port_out_cb<3>().set(FUNC(pcd4nd_state::kbc_p3_w));

	// VL-Bus video, 640x480 panel and the CRT connector
	screen_device &screen(SCREEN(config, "screen").set_lcd());
	screen.set_raw(25.175_MHz_XTAL, 800, 0, 640, 525, 0, 480);
	screen.set_screen_update(m_vga, FUNC(wd90c24a_vga_device::lcd_update));

	screen_device &crt(SCREEN(config, "crt"));
	crt.set_raw(25.175_MHz_XTAL, 800, 0, 640, 525, 0, 480);
	crt.set_screen_update(m_vga, FUNC(wd90c24a_vga_device::screen_update));

	WD90C24A(config, m_vga, 0);
	m_vga->set_screen("crt");
	m_vga->set_vram_size(0x100000);

	config.set_default_layout(layout_pcd4nd);

	// 4 MiB on board plus the card: 4, 8, 12 or 20 MiB in total
	PCD5ND_MEMORY_SLOT(config, m_memslot, pcd4nd_memory_modules, nullptr);
	static const ram_option ram_4nd[] = { { 8, 4, 0 }, { 12, 4, 4 }, { 20, 16, 0 } };
	m_ram_options = ram_4nd;
	m_ram_option_count = std::size(ram_4nd);
	RAM(config, m_ram).set_default_size("4M").set_extra_options("8M,12M,20M");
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
	// Phoenix MultiKey, "DK5Q3E21 1995-10-26"
	ROM_LOAD( "pc-d_5nd_27c256_3e21_5nd_m.bin", 0x0000, 0x8000, CRC(cd81e22d) SHA1(ce041965345967debd7880473cc6d574ee551d0a) )
ROM_END

/*
    PCD-4ND BIOS versions

    F3Q42 is BF3Q42.BIN from the SNI flash boot disk (FLASH95), with the
    compressed modules in the lower 64 KiB. F3E41 is a dump of the chip:
    WD VGA BIOS 01/14/94 at E0000, PhoenixMISER at EA000, system BIOS.
    F3O51 is reconstructed from an update (4NDSYS.BIO for the system BIOS,
    4NDVGA.VBI for the VGA BIOS) and the PhoenixMISER of the dumped chip.
*/
ROM_START( pcd4nd )
	ROM_REGION32_LE( 0x20000, "bios", 0 )
	ROM_DEFAULT_BIOS("f3q42")

	// REV-F3Q42, 01/13/97, last release
	ROM_SYSTEM_BIOS( 0, "f3q42", "REV-F3Q42 01/13/97" )
	ROMX_LOAD( "bf3q42.bin", 0x00000, 0x20000, CRC(fa81cf6e) SHA1(91313a6856ca22f40710a6c9c8a65f8e340784ab), ROM_BIOS(0) )

	// REV-F3O51/3I21, 11/08/95
	ROM_SYSTEM_BIOS( 1, "f3o51", "REV-F3O51 11/08/95 (reconstructed)" )
	ROMX_LOAD( "pcd-4nd_flash_28010.bin", 0x00000, 0x20000, CRC(53c0beea) SHA1(bfa17947529c51a8c9315884e156c01ddd23c0d8), ROM_BIOS(1) )
	ROMX_LOAD( "4ndvga.vbi", 0x00000, 0x0a000, CRC(43c4d437) SHA1(0e04c0659a6bdca74be1b1f251da2f72bb5544d7), ROM_BIOS(1) )
	ROMX_LOAD( "4ndsys.bio", 0x10000, 0x10000, CRC(0f3e598c) SHA1(8720472cf1fddb0f753f76e259a412db45664437), ROM_BIOS(1) )

	// REV-F3E41, 10/07/94, VGA BIOS 01/14/94
	ROM_SYSTEM_BIOS( 2, "f3e41", "REV-F3E41 10/07/94 (flash dump)" )
	ROMX_LOAD( "pcd-4nd_flash_28010.bin", 0x00000, 0x20000, CRC(53c0beea) SHA1(bfa17947529c51a8c9315884e156c01ddd23c0d8), ROM_BIOS(2) )

	ROM_REGION( 0x8000, "kbc", 0 )
	// Phoenix MultiKey, "DK9Q3C11 1994-07-27"
	ROM_LOAD( "pcd-4nd_27c256.bin", 0x0000, 0x8000, CRC(d4f6afe5) SHA1(bca81513da7887a7cf911d136a30de11a3126535) )
ROM_END

} // anonymous namespace


//    YEAR  NAME    PARENT  COMPAT  MACHINE  INPUT   CLASS         INIT        COMPANY            FULLNAME   FLAGS
COMP( 1995, pcd5nd, 0,      0,      pcd5nd,  pcd5nd, pcd5nd_state, empty_init, "Siemens Nixdorf", "PCD-5ND", MACHINE_NOT_WORKING | MACHINE_NO_SOUND )
COMP( 1994, pcd4nd, 0,      0,      pcd4nd,  pcd4nd, pcd4nd_state, empty_init, "Siemens Nixdorf", "PCD-4ND", MACHINE_NOT_WORKING | MACHINE_NO_SOUND )

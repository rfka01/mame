// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

HP LaserJet 4M Plus, Hewlett Packard, May 1994
Hardware Info By Guru
---------------------

HP Product#: C2038
PCB#: C2038-80104 REV B
Sticker: C2038-60004 B-3412-L5

PCB is almost identical to LaserJet 4 but with slightly faster clocks.

Main components are....
- Intel NG80960KB-25 25MHz i960 CPU
- Motorola 1RJ7-0001 QFP208 all-in-1 custom chip
- 2x 16Mbit SOP44 mask ROM (word-wide interleaved)
- 4x Fujitsu 814260-70 RAM
- 93C56 EEPROM
- Oscillator 49.867MHz (for CPU), 44.732MHz (for custom chip)
- LT1181 RS232 chip
- Parallel port
- 9 pin serial port
- Expansion slot for HP Jet Direct network card
- 4x 72-pin SIMM slots for RAM and expansion modules (i.e. postscript or fonts)
- Front-facing card edge slot for user-swappable font cartridges


HP LaserJet 4, Hewlett Packard, October 1992
Hardware Info By Guru
---------------------

HP Product#: C2002
PCB#: C2002-60301

HP's first 600DPI laser printer. 2MB on-board memory expandable up to 34MB.

Main components are....
- Intel NG80960KA-20 20MHz i960 CPU
- Motorola 1TX6-0301 QFP208 all-in-1 custom chip
- 2x 16Mbit SOP44 mask ROM (word-wide interleaved)
- 4x Fujitsu 814260-70 RAM
- 93C56 EEPROM
- Oscillator 40.000MHz (for CPU), 29.82MHz (for custom chip)
- Parallel port
- 25 pin serial port
- Expansion slot for HP Jet Direct network card
- 4x 72-pin SIMM slots for RAM and expansion modules (i.e. postscript or fonts)
- Front-facing card edge slot for user-swappable font cartridges


HP Postscript SIMM for LaserJet 4 / 4 Plus, Hewlett Packard, 1993
Hardware Info By Guru
---------------------

HP Product#: C3129
PCB#: C3129-80001 REV A
Sticker: C3129-60001 A-3406

Adding this Postscript Level 2 SIMM to a HP LaserJet 4 Plus makes it a LaserJet 4M Plus.

Main components are....
- 4x 4Mbit SOP40 mask ROM
  Note ROMs are interleaved in WORD-WIDE mode u2+u3+u4+u5 then swap bytes 1<>2, 5<>6 across the entire
  image. Other bytes 0,3,4,7 remain as-is.
- 74F821 SOP24 10-Bit D-Type Flip-Flop. Compatible with AMD AM29821
- 1x PAL16V8H PLCC20 PAL
- 8x 74F257
- 1x 74F00


Additional notes
----------------

    The firmware (datecode 19931201) is the same for the LaserJet 4 Plus
    and the 4M Plus; the 4M Plus is a 4 Plus with the PostScript SIMM.
    The LaserJet 4 (firmware datecode 19920603, PCL 19920511) runs on the
    same register layout of its 1TX6 custom chip, with a few differences
    (see m_lj4): MIO absent and EEPROM data out in 37000000 bits 0 and 1,
    engine ready as a level on input 2 (34000100 bit 18).

    Working: power-on test, 00 READY, menus and keys, the self test from
    the TEST MENU prints, print jobs on the parallel and the serial port;
    pages go to the "printout" device.  A4, Letter, Legal or Executive
    paper in the upper cassette (configuration).  4 Plus and 4M Plus: a
    RAM SIMM of 4 or 8 MB in the first slot (configuration), PostScript
    (Level 2, version 2013.111) on the 4M Plus with the PostScript SIMM in
    the second slot.  PostScript was tested with the 43 examples from
    https://github.com/ivansostarko/postscript-examples (by Ivan
    Sostarko), printed one by one and as a single job; the pages match
    Ghostscript's output.  Not emulated: MIO, font SIMMs and cartridges, RAM
    SIMMs of 1 and 2 MB, SIMMs in the LaserJet 4, the lower cassette, the
    MP tray, envelopes, the IEEE 1284 modes of the parallel port.
    The EEPROM dumps hold the settings of the printers they come from:
    COPIES=2 on the 4 Plus, COPIES=3 on the LaserJet 4, so every page
    comes out two or three times until COPIES is changed in the PRINTING
    MENU.

    Memory map (from the firmware):
    - 00000000-003fffff: firmware ROM (two 16 bit ROMs, 32 bit wide)
    - 00e00000-00ffffff: 2 MB on board DRAM (bank registers 30200000 and
      30300000 put its two halves there)
    - 10000000: font cartridge slot, 20000000: MIO slot (both empty)
    - 30000000-3fffffff: registers of the custom chip

    Custom chip registers as far as known:
    - 30000000-30b00000: DRAM and SIMM bank configuration, one register
      per bank (see simm_map; on board DRAM 30200000/30300000 not
      emulated)
    - 3100001c: EEPROM (bit 26 CS, bit 25 DI, bit 24 clock)
    - 34000080: system timer, bits 16-23 period in 208 us units (the
      firmware's own conversion), bit 24 run; interrupt source 10
    - 34000100: engine lines: outputs in bits 19-25 (bit 20 engine
      ready request, bit 21 page start), inputs in bits 16-22 (bit 16
      engine powered, bit 17 must be set, bit 20 engine ready; the
      others are not understood)
    - 340001c0: bit 16 latched rising edge of engine ready (source 9),
      writing clears it
    - 340000c0: engine serial link: command byte out / status byte in
      (bits 24-31, bit 24 of the status = parity error); source 15
    - 34000140: front panel keys (bits 16-23, bit 24 valid); source 6 on
      a change
    - 34000180: power-on test progress codes
    - 34000200 interrupt enable, 34000240 pending, 34000280 set (software
      interrupt), 340002c0 clear, 34000300-3400033c i960 vector of each
      of the 16 sources
    - 34000404: front panel display (VFD controller), one byte per write;
      source 2 when it has been sent
    - 34000680: indicators (bits 31 Ready, 30 On Line, 29 Form Feed,
      active low)
    - 37000000: SIMM presence detect (4 bits per slot, the slot and the
      nibble selected by address bits, see simm_pd), bit 16 MIO card
      absent, bit 17 EEPROM DO
    - 32000020-32000034: video DMA of the page bands (see band_queue);
      35000000-3500000c: video settings (not understood, 3500000c = 1
      at page start)
    - 32000000-3200000c: I/O DMA channel for the data from the computer
      (see dma_ready), 32000010 bit 28 holds the port when the channel's
      count runs out; 32000014-3200001c: DMA channel for data to the
      computer (see ser_tx_dma); interrupt sources 12 and 11
    - 33000000: bit 28 data from the computer through DMA, bit 29 from the
      serial port instead of the parallel port, bit 30 data to the
      computer through DMA, bit 31 to the serial port
    - 33000004-3300000c: parallel port (see par_update), interrupt
      source 8 for a byte from the computer
    - 33000010-3300001c: serial port (see ser_config), interrupt sources
      14 (byte received) and 4 (transmitter empty)

    The print engine is a Canon EX+ (600 dpi, 12 pages per minute; the
    LaserJet 4/4M uses the EX with 8 pages per minute), reached through
    the serial link with a command set like other Canon engines.  The
    emulated engine answers with the configured paper in the upper
    cassette (see eng_status); the answers come from the firmware's
    reactions, not from a real engine.
    Printed pages go to the "printout" image (PDF) or, without one, to
    PNG files in the snapshot directory, at 600 dpi; the paper view
    shows the page being printed.

    Front panel: 16 character VFD, Ready indicator, keys On Line, Form
    Feed, MP Paper Size, Enter, Shift, Menu (Shift: Reset), Item (Shift:
    Continue), + (Shift: -).  Key bits from the firmware's reactions;
    Form Feed and MP Paper Size are not told apart yet (assumed).

***************************************************************************/

#include "emu.h"
#include "hp_lj4.h"

#include "hplj4.lh"
#include "hplj4p.lh"

#define LOG_REGS    (1U << 1)
#define LOG_POST    (1U << 2)
#define LOG_PANEL   (1U << 3)
#define LOG_ENGINE  (1U << 4)
#define LOG_VIDEO   (1U << 5)
#define LOG_PAR     (1U << 6)
#define LOG_SIMM    (1U << 7)
#define LOG_SER     (1U << 8)

#define VERBOSE 0
#include "logmacro.h"


DEFINE_DEVICE_TYPE(HP_LJ4, hp_lj4_device, "hplj4", "HP LaserJet 4")
DEFINE_DEVICE_TYPE(HP_LJ4P, hp_lj4p_device, "hplj4p", "HP LaserJet 4 Plus")
DEFINE_DEVICE_TYPE(HP_LJ4MP, hp_lj4mp_device, "hplj4mp", "HP LaserJet 4M Plus")


// engine codes found by printing PostScript's InputAttributes for each code; 03, 05, 09 and
// 0a (envelope sizes and B5, assumed) stop the 4 Plus in the upper cassette, 21 means paper
// of an unknown size (Letter)
const hp_lj4_device::paper hp_lj4_device::PAPERS[4] = {
	{ 0x01, 4960, 7016 },   // A4 (210 by 297 mm)
	{ 0x04, 5100, 6600 },   // Letter (8.5 by 11 inch)
	{ 0x0c, 5100, 8400 },   // Legal (8.5 by 14 inch)
	{ 0x0d, 4350, 6300 } }; // Executive (7.25 by 10.5 inch)


namespace {

ROM_START( hp_lj4p )
	ROM_REGION32_LE( 0x400000, "maincpu", 0 )
	ROM_LOAD32_WORD( "1818-5813.u260", 0x000000, 0x200000, CRC(e4659172) SHA1(c0f01adae6642406729a9e23d686a7ceb63176ee) )
	ROM_LOAD32_WORD( "1818-5812.u260", 0x000002, 0x200000, CRC(0525b900) SHA1(dda826a399b2b6165a4551dd6beee24fdc46bde8) )

	ROM_REGION16_LE( 0x100, "eeprom", 0 )
	ROM_LOAD( "93c56.u370", 0x000, 0x100, CRC(3d140dd3) SHA1(93c34f8c4010a86744258f3abe3dadd7f4f64f03) )
ROM_END

ROM_START( hp_lj4mp )
	ROM_REGION32_LE( 0x400000, "maincpu", 0 )
	ROM_LOAD32_WORD( "1818-5813.u260", 0x000000, 0x200000, CRC(e4659172) SHA1(c0f01adae6642406729a9e23d686a7ceb63176ee) )
	ROM_LOAD32_WORD( "1818-5812.u260", 0x000002, 0x200000, CRC(0525b900) SHA1(dda826a399b2b6165a4551dd6beee24fdc46bde8) )

	ROM_REGION16_LE( 0x100, "eeprom", 0 )
	ROM_LOAD( "93c56.u370", 0x000, 0x100, CRC(3d140dd3) SHA1(93c34f8c4010a86744258f3abe3dadd7f4f64f03) )

	// PostScript SIMM C3129-60001: four word wide mask ROMs, put together in device_start
	ROM_REGION16_LE( 0x200000, "ps", 0 )
	ROM_LOAD( "1818-5743.u2", 0x000000, 0x080000, CRC(5e195751) SHA1(aee583e89b47960d305614e1eb3319db0aaec70b) )
	ROM_LOAD( "1818-5741.u3", 0x080000, 0x080000, CRC(aacafeac) SHA1(8e4aa32c17a22929b4cec8d6818fd1be720187a5) )
	ROM_LOAD( "1818-5742.u4", 0x100000, 0x080000, CRC(2ef3a3f0) SHA1(07e3b2f15ff498f022f9b5ca2146a28fe6f347d7) )
	ROM_LOAD( "1818-5740.u5", 0x180000, 0x080000, CRC(6f50dd63) SHA1(056b6980e34b680e96ac8adda9a70b122cbe89b4) )
ROM_END

ROM_START( hp_lj4 )
	ROM_REGION32_LE( 0x400000, "maincpu", 0 )
	ROM_LOAD32_WORD( "1818-5428.u250", 0x000000, 0x200000, CRC(831520c3) SHA1(0ba8c9c2faa0fab0f983a10b524e58f69cdc5f1c) )
	ROM_LOAD32_WORD( "1818-5429.u260", 0x000002, 0x200000, CRC(4c02738a) SHA1(1db9973fd79cb4913e552036037d07b43e4dca67) )

	ROM_REGION16_LE( 0x100, "eeprom", 0 )
	ROM_LOAD( "93c56.bin", 0x000, 0x100, CRC(5c6f61c9) SHA1(d141c1810d13ae46a25c4bbda24d8d1c13e19f61) )
ROM_END


static INPUT_PORTS_START( hp_lj4 )
	// key bits as the firmware reacts to them; Form Feed and MP Paper Size not verified
	PORT_START("KEYS")
	PORT_BIT( 0x01, IP_ACTIVE_HIGH, IPT_KEYPAD ) PORT_NAME("+ / -") PORT_CODE(KEYCODE_PLUS_PAD) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(hp_lj4_device::key_changed), 0)
	PORT_BIT( 0x02, IP_ACTIVE_HIGH, IPT_KEYPAD ) PORT_NAME("Menu / Reset") PORT_CODE(KEYCODE_M) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(hp_lj4_device::key_changed), 0)
	PORT_BIT( 0x04, IP_ACTIVE_HIGH, IPT_KEYPAD ) PORT_NAME("Item / Continue") PORT_CODE(KEYCODE_I) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(hp_lj4_device::key_changed), 0)
	PORT_BIT( 0x08, IP_ACTIVE_HIGH, IPT_KEYPAD ) PORT_NAME("Enter") PORT_CODE(KEYCODE_ENTER) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(hp_lj4_device::key_changed), 0)
	PORT_BIT( 0x10, IP_ACTIVE_HIGH, IPT_KEYPAD ) PORT_NAME("MP Paper Size") PORT_CODE(KEYCODE_P) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(hp_lj4_device::key_changed), 0)
	PORT_BIT( 0x20, IP_ACTIVE_HIGH, IPT_KEYPAD ) PORT_NAME("Form Feed") PORT_CODE(KEYCODE_F) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(hp_lj4_device::key_changed), 0)
	PORT_BIT( 0x40, IP_ACTIVE_HIGH, IPT_KEYPAD ) PORT_NAME("On Line") PORT_CODE(KEYCODE_O) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(hp_lj4_device::key_changed), 0)
	PORT_BIT( 0x80, IP_ACTIVE_HIGH, IPT_KEYPAD ) PORT_NAME("Shift") PORT_CODE(KEYCODE_LSHIFT) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(hp_lj4_device::key_changed), 0)
	PORT_BIT( 0xff00, IP_ACTIVE_HIGH, IPT_UNUSED )

	// paper in the upper cassette; read at reset
	PORT_START("PAPER")
	PORT_CONFNAME( 0x03, 0x00, "Paper (upper cassette)" )
	PORT_CONFSETTING(    0x00, "A4" )
	PORT_CONFSETTING(    0x01, "Letter" )
	PORT_CONFSETTING(    0x02, "Legal" )
	PORT_CONFSETTING(    0x03, "Executive" )
INPUT_PORTS_END

static INPUT_PORTS_START( hp_lj4p )
	PORT_INCLUDE( hp_lj4 )

	// a RAM SIMM in the first slot (banks 4 and 5); read at reset
	PORT_START("SIMM")
	PORT_CONFNAME( 0x03, 0x00, "RAM SIMM (slot 1)" )
	PORT_CONFSETTING(    0x00, DEF_STR( None ) )
	PORT_CONFSETTING(    0x01, "4 MB (6 MB total)" )
	PORT_CONFSETTING(    0x02, "8 MB (10 MB total)" )
INPUT_PORTS_END

static INPUT_PORTS_START( hp_lj4mp )
	PORT_INCLUDE( hp_lj4p )

	// the 4M Plus comes with 6 MB
	PORT_MODIFY("SIMM")
	PORT_CONFNAME( 0x03, 0x01, "RAM SIMM (slot 1)" )
	PORT_CONFSETTING(    0x00, DEF_STR( None ) )
	PORT_CONFSETTING(    0x01, "4 MB (6 MB total)" )
	PORT_CONFSETTING(    0x02, "8 MB (10 MB total)" )
INPUT_PORTS_END



} // anonymous namespace


hp_lj4_device::hp_lj4_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock) :
	hp_lj4_device(mconfig, HP_LJ4, tag, owner, clock, true)
{
}

hp_lj4_device::hp_lj4_device(const machine_config &mconfig, device_type type, const char *tag, device_t *owner, u32 clock, bool lj4) :
	device_t(mconfig, type, tag, owner, clock),
	device_serial_interface(mconfig, *this),
	m_maincpu(*this, "maincpu"),
	m_eeprom(*this, "eeprom"),
	m_keys(*this, "KEYS"),
	m_paper(*this, "PAPER"),
	m_vfd(*this, "hplj4_vfd%u", 0U),
	m_leds(*this, "hplj4_led%u", 0U),
	m_printout(*this, "printout"),
	m_busy_cb(*this),
	m_ack_cb(*this),
	m_perror_cb(*this),
	m_fault_cb(*this),
	m_select_cb(*this),
	m_txd_cb(*this),
	m_dtr_cb(*this),
	m_simm(*this, "SIMM"),
	m_ps(*this, "ps"),
	m_lj4(lj4)
{
}

hp_lj4p_device::hp_lj4p_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock) :
	hp_lj4p_device(mconfig, HP_LJ4P, tag, owner, clock)
{
}

hp_lj4p_device::hp_lj4p_device(const machine_config &mconfig, device_type type, const char *tag, device_t *owner, u32 clock) :
	hp_lj4_device(mconfig, type, tag, owner, clock, false)
{
}

hp_lj4mp_device::hp_lj4mp_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock) :
	hp_lj4p_device(mconfig, HP_LJ4MP, tag, owner, clock)
{
}

const tiny_rom_entry *hp_lj4_device::device_rom_region() const
{
	return ROM_NAME(hp_lj4);
}

const tiny_rom_entry *hp_lj4p_device::device_rom_region() const
{
	return ROM_NAME(hp_lj4p);
}

const tiny_rom_entry *hp_lj4mp_device::device_rom_region() const
{
	return ROM_NAME(hp_lj4mp);
}

ioport_constructor hp_lj4_device::device_input_ports() const
{
	return INPUT_PORTS_NAME(hp_lj4);
}

ioport_constructor hp_lj4p_device::device_input_ports() const
{
	return INPUT_PORTS_NAME(hp_lj4p);
}

ioport_constructor hp_lj4mp_device::device_input_ports() const
{
	return INPUT_PORTS_NAME(hp_lj4mp);
}

void hp_lj4_device::device_start()
{
	m_vfd_addr = 0;
	m_vfd_skip = 0;
	m_irq_pending = 0;
	m_irq_enable = 0;
	m_irq_posted = 0;
	std::fill(std::begin(m_irq_vector), std::end(m_irq_vector), 0);
	m_timer_ctrl = 0;
	m_eng_cmd = 0;
	m_eng_sts = 0;
	m_eng_ext = false;
	m_eng_ready = false;
	m_eng_busy = false;
	m_page_y = page_y0();
	m_page_w = PAPERS[0].w;
	m_page_h = PAPERS[0].h;
	m_page_dirty = false;
	m_pdata = 0;
	m_platch = 0;
	m_plines = 0;
	m_pstrobe = true;
	m_pavail = false;
	m_pbusy = false;
	m_pack = false;
	m_out_busy = m_out_ack = m_out_perror = m_out_fault = m_out_select = -1;
	m_srx = 0;
	m_srx_full = false;
	m_srx_overrun = false;
	m_stx = 0;
	m_stx_full = false;
	m_dma_hold = false;
	m_ppend = false;
	m_srx_head = m_srx_wait = 0;
	std::fill(std::begin(m_srx_fifo), std::end(m_srx_fifo), 0);
	save_item(NAME(m_dma_hold));
	save_item(NAME(m_ppend));
	save_item(NAME(m_srx_fifo));
	save_item(NAME(m_srx_head));
	save_item(NAME(m_srx_wait));
	save_item(NAME(m_srx));
	save_item(NAME(m_srx_full));
	save_item(NAME(m_srx_overrun));
	save_item(NAME(m_stx));
	save_item(NAME(m_stx_full));
	// DTR off before the computer side starts sending (the null modem looks at it in its reset)
	m_txd_cb(1);
	m_dtr_cb(1);
	m_ack_timer = timer_alloc(FUNC(hp_lj4_device::ack_done), this);
	m_dma_timer = timer_alloc(FUNC(hp_lj4_device::dma_timeout), this);
	save_item(NAME(m_pdata));
	save_item(NAME(m_platch));
	save_item(NAME(m_plines));
	save_item(NAME(m_pstrobe));
	save_item(NAME(m_pavail));
	save_item(NAME(m_pbusy));
	save_item(NAME(m_pack));
	save_item(NAME(m_vfd_addr));
	save_item(NAME(m_vfd_skip));
	m_panel_timer = timer_alloc(FUNC(hp_lj4_device::panel_done), this);
	m_tick_timer = timer_alloc(FUNC(hp_lj4_device::tick), this);
	m_eng_timer = timer_alloc(FUNC(hp_lj4_device::eng_reply), this);
	m_band_timer = timer_alloc(FUNC(hp_lj4_device::band_done), this);
	m_page = make_unique_clear<u8 []>(PAGE_STRIDE * PAGE_H);
	m_view = std::make_unique<u8 []>(VIEW_W * VIEW_H);
	view_clear();
	save_pointer(NAME(m_page), PAGE_STRIDE * PAGE_H);
	save_pointer(NAME(m_view), VIEW_W * VIEW_H);
	save_item(NAME(m_page_y));
	save_item(NAME(m_page_w));
	save_item(NAME(m_page_h));
	save_item(NAME(m_page_dirty));
	m_ready_timer = timer_alloc(FUNC(hp_lj4_device::eng_ready), this);
	save_item(NAME(m_eng_ext));
	save_item(NAME(m_eng_ready));
	save_item(NAME(m_eng_busy));
	save_item(NAME(m_eng_cmd));
	save_item(NAME(m_eng_sts));
	save_item(NAME(m_irq_pending));
	save_item(NAME(m_irq_enable));
	save_item(NAME(m_irq_posted));
	save_item(NAME(m_irq_vector));
	save_item(NAME(m_timer_ctrl));

	// SIMMs: RAM in slot 1 (up to 8 MB), the PostScript ROM in slot 2
	std::fill(std::begin(m_simm_bank), std::end(m_simm_bank), 0x00ff0000);
	std::fill(std::begin(m_simm_mapped), std::end(m_simm_mapped), 0);
	m_simm_ram_size = 0;
	if (!m_lj4)
	{
		m_simm_ram = make_unique_clear<u32 []>(SIMM_RAM_MAX / 4);
		save_pointer(NAME(m_simm_ram), SIMM_RAM_MAX / 4);
	}
	if (m_ps)
	{
		// the four ROMs are word wide; a 64 bit group holds u2 bytes 0 and 2, u4 1 and 3,
		// u3 4 and 6, u5 5 and 7 (Guru: word interleaved u2-u5, bytes 1/2 and 5/6 swapped)
		u16 const *const src = &m_ps->as_u16();
		m_ps_rom = std::make_unique<u32 []>(0x200000 / 4);
		for (offs_t i = 0; i < 0x40000; i++)
		{
			u16 const u2 = src[0x00000 + i], u3 = src[0x40000 + i], u4 = src[0x80000 + i], u5 = src[0xc0000 + i];
			m_ps_rom[i * 2 + 0] = (u2 & 0xff) | ((u4 & 0xff) << 8) | ((u2 & 0xff00) << 8) | (u32(u4 & 0xff00) << 16);
			m_ps_rom[i * 2 + 1] = (u3 & 0xff) | ((u5 & 0xff) << 8) | ((u3 & 0xff00) << 8) | (u32(u5 & 0xff00) << 16);
		}
	}
	save_item(NAME(m_simm_bank));
	save_item(NAME(m_simm_ram_size));
}

void hp_lj4_device::device_post_load()
{
	for (int slot = 0; slot < 8; slot++)
		simm_map(slot);
}

INPUT_CHANGED_MEMBER(hp_lj4_device::key_changed)
{
	set_irq(6);
}

void hp_lj4_device::set_irq(int source)
{
	m_irq_pending |= 1U << source;
	update_irq();
}

// a source that becomes pending while enabled passes its vector to the CPU once; it can
// interrupt again after the firmware cleared it (34000200 bit = enabled, 340002c0 clears)
void hp_lj4_device::update_irq()
{
	// source 4, the serial transmitter is empty, is a level
	u16 const active = (m_irq_pending | (ser_tx_idle() ? (1U << 4) : 0)) & m_irq_enable;
	u16 const fresh = active & ~m_irq_posted;
	for (int i = 0; i < 16; i++)
		if (BIT(fresh, i) && m_irq_vector[i])
			m_maincpu->post_interrupt(m_irq_vector[i]);
	m_irq_posted = active;
}

// Canon EX+ engine status bytes with the upper cassette (UC) loaded with A4,
// no options, no errors, as far as the firmware's reactions show (not verified against a real
// engine).  Bits 1-6 carry the value; bit 7 set means "not present / ignore"; bit 0 as read by
// the firmware flags a parity error, so it stays clear.
//   13, 15, 1f: option units (bit 7 = absent); with 13 absent, 15/1f/3e/0e clear, the LJ4 Plus
//               firmware selects its configuration 7 (MP + UC, polls f1 08, 0b, 0d, 2a, 1f, 25,
//               f1 02), the LJ4 firmware its configuration 3 (MP + PC, polls 01, 0b, 0d, 0e, 2a,
//               1f, 25); the same answers serve the Canon EX of the LJ4 (not verified)
//   25: installed trays, bit 6 UC, bit 5 LC, bit 4 envelope feeder
//   0d: UC paper code (table at 0xa2af0): 00 empty, 21 paper present, otherwise a size
//       (04 Letter?, 0c, 01 A4, 0d, 0a, 03, 05, 09); 0b the same for the LC
//   2a: bit 6 UC tray, bit 5 LC tray (without bit 6 the firmware reports UC TRAY EMPTY)
// All other commands get 00.
u8 hp_lj4_device::eng_status(u8 cmd)
{
	bool const ext = m_eng_ext;
	m_eng_ext = (cmd == 0xf1);
	if (ext)
		return 0x00;   // f1 xx: extended status, all clear
	switch (cmd)
	{
	case 0x13: return 0x80;
	case 0x25: return 0x40;
	case 0x0d: return PAPERS[m_paper->read() & 3].code << 1;
	case 0x2a: return 0x40;
	default:   return 0x00;
	}
}

// the serial link to the engine's DC controller: a command byte written to 340000c0 bits
// 24-31 goes out, the status byte comes back in the same bits; interrupt source 15
TIMER_CALLBACK_MEMBER(hp_lj4_device::eng_reply)
{
	m_eng_sts = eng_status(m_eng_cmd);
	LOGMASKED(LOG_ENGINE, "engine cmd %02x -> sts %02x\n", m_eng_cmd, m_eng_sts);
	set_irq(15);
}

// the system timer: 34000080 bits 16-23 = period in units of 208 us (from the firmware's
// own conversion at 0x2810), bit 24 = run; interrupt source 10
// Video: the firmware programs a band (32000020 bits 8-15 words per line, 32000028 address,
// 3200002c bits 16-31 lines, 32000030 bit 1 blank band without data, 35000000 0x216 not
// understood) and starts it with 32000034 bit 3.  The chip holds the running band and one
// more; reading 32000034 bit 0 = room for the next.  Each finished band raises source 13.
// The dots are 32-bit words, most significant bit first, and the DMA clears the band memory it
// read (the firmware renders into cleared buffers).  The time per line is a placeholder.
static constexpr attotime LINE_PERIOD = attotime::from_usec(760);

void hp_lj4_device::band_queue()
{
	band const bd{ m_regs[0x3200002c] >> 16, (m_regs[0x32000020] >> 8) & 0xff, m_regs[0x32000028], bool(BIT(m_regs[0x32000030], 1)) };
	LOGMASKED(LOG_VIDEO, "band: %u lines, %u words, %08x%s\n", bd.lines, bd.words, bd.src, bd.blank ? ", blank" : "");
	m_bands.push_back(bd);
	if (m_bands.size() == 1)
		band_start();
}

// the whole band is moved when it starts (the firmware reuses a buffer only after the band
// that follows it is done)
void hp_lj4_device::band_start()
{
	band const &bd = m_bands.front();
	auto &space = m_maincpu->space(AS_PROGRAM);
	for (u32 l = 0; l < bd.lines; l++, m_page_y++)
	{
		if (bd.blank)
			continue;
		for (u32 w = 0; w < bd.words; w++)
		{
			offs_t const a = bd.src + (l * bd.words + w) * 4;
			u32 const d = space.read_dword(a);
			if (!d)
				continue;
			space.write_dword(a, 0);
			if ((m_page_y < 0) || (m_page_y >= m_page_h))
				continue;
			for (int b = 0; b < 32; b++)
			{
				int const x = PAGE_X0 + w * 32 + b;
				if (BIT(d, 31 - b) && (x < m_page_w))
				{
					m_page[m_page_y * PAGE_STRIDE + (x >> 3)] |= 0x80 >> (x & 7);
					u8 &v = m_view[(m_page_y / 8) * VIEW_W + x / 8];
					v = std::max(v - 4, 0);
					m_page_dirty = true;
				}
			}
		}
	}
	m_band_timer->adjust(LINE_PERIOD * std::max<u32>(bd.lines, 1));
}

TIMER_CALLBACK_MEMBER(hp_lj4_device::band_done)
{
	if (m_bands.empty())
		return;
	m_bands.erase(m_bands.begin());
	if (!m_bands.empty())
		band_start();
	set_irq(13);
}

// the page goes to the printout device (PDF, or PNG in the snapshot directory)
void hp_lj4_device::eject_page()
{
	if (m_page_dirty)
	{
		LOGMASKED(LOG_VIDEO, "page complete, %d lines\n", m_page_y - page_y0());
		printer_page_canvas page;
		page.reset(double(m_page_w) / 600, double(m_page_h) / 600, m_printout->output_dpi(600));
		printer_dot_style const style = printer_dot_style::pixel(600, 600);
		for (int y = 0; y < m_page_h; y++)
		{
			u8 const *const line = &m_page[y * PAGE_STRIDE];
			for (int x = 0; x < m_page_w; x++)
				if (BIT(line[x >> 3], ~x & 7))
					page.dot((x + 0.5) / 600, (y + 0.5) / 600, style);
		}
		m_printout->eject_page(page);
	}
	std::fill_n(m_page.get(), PAGE_STRIDE * PAGE_H, 0);
	m_page_y = page_y0();
	m_page_dirty = false;
}

// the paper view: the sheet white, the rest of the view grey
void hp_lj4_device::view_clear()
{
	for (int y = 0; y < VIEW_H; y++)
		for (int x = 0; x < VIEW_W; x++)
			m_view[y * VIEW_W + x] = ((x < m_page_w / 8) && (y < m_page_h / 8)) ? 0xff : 0x40;
}

u32 hp_lj4_device::paper_update(screen_device &screen, bitmap_rgb32 &bitmap, const rectangle &cliprect)
{
	for (int y = cliprect.top(); y <= cliprect.bottom(); y++)
	{
		u8 const *const src = &m_view[y * VIEW_W];
		u32 *const dst = &bitmap.pix(y);
		for (int x = cliprect.left(); x <= cliprect.right(); x++)
			dst[x] = rgb_t(src[x], src[x], src[x]);
	}
	return 0;
}

// Engine handshake as the firmware drives it: output 4 (34000100 bit 20) asks the engine to get
// ready; the engine answers with a rising edge on input 4 (also bit 20 on reads), which the
// custom chip latches in 340001c0 bit 16 with interrupt source 9 (a write to 340001c0 clears
// the latch).  The firmware then starts the page (bits 20 and 21 set, 3500000c = 1, video).
// While the page runs the engine is not ready; after the video stopped it gets ready again for
// the next page.  The delays are placeholders.
void hp_lj4_device::eng_outputs(u32 old, u32 data)
{
	LOGMASKED(LOG_ENGINE, "engine outputs %02x\n", (data >> 19) & 0x7f);
	if (BIT(data, 21) && !BIT(old, 21))
	{
		// page started: the paper view shows the new page
		m_eng_busy = true;
		view_clear();
		m_eng_ready = false;
		m_ready_timer->adjust(attotime::never);
	}
	if (!BIT(data, 20))
	{
		m_eng_ready = false;
		m_ready_timer->adjust(attotime::never);
	}
	else if (!BIT(old, 20) && !m_eng_busy && !m_eng_ready)
		m_ready_timer->adjust(attotime::from_msec(500));
}

void hp_lj4_device::page_end()
{
	if (!m_eng_busy)
		return;
	LOGMASKED(LOG_ENGINE, "engine: page end\n");
	m_eng_busy = false;
	eject_page();
	if (BIT(m_regs[0x34000100], 20) && !m_eng_ready)
		m_ready_timer->adjust(attotime::from_msec(100));
}

TIMER_CALLBACK_MEMBER(hp_lj4_device::eng_ready)
{
	LOGMASKED(LOG_ENGINE, "engine ready\n");
	m_eng_ready = true;
	m_regs[0x340001c0] |= 1U << 16;
	set_irq(9);
}

TIMER_CALLBACK_MEMBER(hp_lj4_device::tick)
{
	set_irq(10);
}

// Parallel port (from the firmware's routines at 0x65d0-0x6d30 and the interrupt handler at
// 0x627d0, LaserJet 4 Plus):
// - 33000004: read the byte from the computer, write a byte for the reverse channel
// - 33000008: bits 8-14 status lines to the computer as written (bit 11 /ACK, bit 12 BUSY,
//   the firmware's power-on values 8, 11, 12, 13, 14 set; 9 assumed PError, 13 Select,
//   14 /Fault), read: bit 15 a byte waits, bits 16-21 further events (IEEE 1284, not emulated)
// - 33000000 bit 28: bytes go to memory through the I/O DMA channel at 32000000 (address),
//   32000004 (bits 0-15 count), 32000008 (bit 0 enable) instead of interrupt source 8; when the
//   count runs out, or when no byte came for 3200000c bits 16-23 times a placeholder 50 ms, the
//   channel stops (32000008 bit 0 clear) and raises source 12; the firmware passes the (part)
//   filled buffer on and starts the channel again.  A byte that comes while the channel is
//   stopped waits (BUSY) until it runs again; raising source 8 instead makes the firmware
//   report 22 PAR IO ERROR once its buffers are full
// - 3300000c: IEEE 1284 modes and the extensibility byte (not emulated)
// The chip latches the byte at the falling edge of /STROBE, sets BUSY and raises interrupt
// source 8.  Reading 33000004 ends the handshake with an /ACK pulse, unless the firmware holds
// BUSY with bit 12 (its buffer is nearly full); then it pulses /ACK itself (bit 11) and
// releases bit 12 later.  The pulse length is a placeholder.
void hp_lj4_device::strobe_w(int state)
{
	if (!state && m_pstrobe && !m_pavail && dma_ready(false))
	{
		// DMA: the byte goes to memory, the handshake ends at once
		LOGMASKED(LOG_PAR, "parallel: DMA %02x\n", m_pdata);
		dma_byte(m_pdata);
		m_pbusy = true;
		m_pack = true;
		par_update();
		m_ack_timer->adjust(attotime::from_usec(2));
	}
	else if (!state && m_pstrobe && !m_pavail && !m_ppend && BIT(m_regs[0x33000000], 28) && !BIT(m_regs[0x33000000], 29))
	{
		// DMA mode, but the channel is stopped: the byte waits (BUSY) until it runs again
		m_platch = m_pdata;
		m_ppend = true;
		m_pbusy = true;
		LOGMASKED(LOG_PAR, "parallel: byte %02x waits for DMA\n", m_platch);
		par_update();
	}
	else if (!state && m_pstrobe && !m_pavail && !m_ppend)
	{
		m_platch = m_pdata;
		m_pavail = true;
		m_pbusy = true;
		LOGMASKED(LOG_PAR, "parallel: byte %02x\n", m_platch);
		par_update();
		set_irq(8);
	}
	m_pstrobe = state;
}

// the I/O DMA channel (32000000 address, 32000004 bits 0-15 count, 32000008 bit 0 enable)
// takes the bytes of the parallel port (33000000 bit 28) or the serial port (bits 28 and 29)
bool hp_lj4_device::dma_ready(bool serial)
{
	u32 const mode = m_regs[0x33000000];
	return BIT(mode, 28) && (BIT(mode, 29) == (serial ? 1 : 0)) && BIT(m_regs[0x32000008], 0) && (m_regs[0x32000004] & 0xffff);
}

void hp_lj4_device::dma_byte(u8 data)
{
	m_maincpu->space(AS_PROGRAM).write_byte(m_regs[0x32000000], data);
	m_regs[0x32000000]++;
	u16 const count = (m_regs[0x32000004] & 0xffff) - 1;
	m_regs[0x32000004] = (m_regs[0x32000004] & ~0xffff) | count;
	if (!count)
	{
		m_dma_timer->adjust(attotime::never);
		m_regs[0x32000008] &= ~1;   // the channel stops
		if (BIT(m_regs[0x32000010], 28))
		{
			// the firmware's last free buffer is full: the port holds the computer off until the
			// channel runs again (assumed from the firmware, which sets 32000010 bit 28 when it
			// starts the channel on its last buffer)
			m_dma_hold = true;
			par_update();
			ser_dtr_update();
		}
		set_irq(12);
	}
	else
		m_dma_timer->adjust(dma_idle_time());
}

void hp_lj4_device::dma_release()
{
	if (m_dma_hold && (BIT(m_regs[0x32000008], 0) || !BIT(m_regs[0x32000010], 28)))
	{
		m_dma_hold = false;
		par_update();
		ser_dtr_update();
	}

	// a byte that came while the channel was stopped
	if (m_ppend && dma_ready(false))
	{
		m_ppend = false;
		LOGMASKED(LOG_PAR, "parallel: DMA %02x (waited)\n", m_platch);
		dma_byte(m_platch);
		m_pack = true;
		par_update();
		m_ack_timer->adjust(attotime::from_usec(2));
	}
	else if (m_ppend && !BIT(m_regs[0x33000000], 28))
	{
		// DMA mode ended: the byte goes the interrupt way
		m_ppend = false;
		m_pavail = true;
		set_irq(8);
	}
	while (m_srx_wait && dma_ready(true))
	{
		u8 const data = m_srx_fifo[m_srx_head];
		m_srx_head = (m_srx_head + 1) % SRX_FIFO;
		m_srx_wait--;
		LOGMASKED(LOG_SER, "serial: DMA %02x (waited)\n", data);
		dma_byte(data);
	}
	if (m_srx_wait && !(BIT(m_regs[0x33000000], 28) && BIT(m_regs[0x33000000], 29)))
	{
		// DMA mode ended: the oldest byte goes the interrupt way, the others are lost
		m_srx = m_srx_fifo[m_srx_head];
		m_srx_wait = 0;
		m_srx_full = true;
		set_irq(14);
	}
}

// DTR (3300001c bit 16) unless the DMA channel holds the serial port
void hp_lj4_device::ser_dtr_update()
{
	bool const hold = m_dma_hold && BIT(m_regs[0x33000000], 29);
	m_dtr_cb((BIT(m_regs[0x3300001c], 16) && !hold) ? 0 : 1);
}

void hp_lj4_device::init_w(int state)
{
	LOGMASKED(LOG_PAR, "parallel: /INIT %d (not emulated)\n", state);
}

attotime hp_lj4_device::dma_idle_time()
{
	return attotime::from_msec(50) * std::max<u32>((m_regs[0x3200000c] >> 16) & 0xff, 1);   // placeholder unit
}

// no byte for a while: the channel stops and tells the firmware, which hands on a part
// filled buffer
TIMER_CALLBACK_MEMBER(hp_lj4_device::dma_timeout)
{
	LOGMASKED(LOG_PAR, "DMA timeout\n");
	m_regs[0x32000008] &= ~1;
	set_irq(12);
}

TIMER_CALLBACK_MEMBER(hp_lj4_device::ack_done)
{
	m_pack = false;
	m_pbusy = false;
	par_update();
}

void hp_lj4_device::par_update()
{
	bool const hold = m_dma_hold && !BIT(m_regs[0x33000000], 29);
	int const busy = (m_pbusy || hold || BIT(m_plines, 12)) ? 1 : 0;
	int const ack = (BIT(m_plines, 11) && !m_pack) ? 1 : 0;
	int const perror = BIT(m_plines, 9);
	int const select = BIT(m_plines, 13);
	int const fault = BIT(m_plines, 14);
	if (busy != m_out_busy)
		m_busy_cb(m_out_busy = busy);
	if (ack != m_out_ack)
		m_ack_cb(m_out_ack = ack);
	if (perror != m_out_perror)
		m_perror_cb(m_out_perror = perror);
	if (select != m_out_select)
		m_select_cb(m_out_select = select);
	if (fault != m_out_fault)
		m_fault_cb(m_out_fault = fault);
}

// Serial port (from the firmware's routines at 0x7360-0x7990 and the interrupt handlers at
// 0x62c50 and 0x62f10, LaserJet 4 Plus):
// - 33000010: bits 28-31 baud rate (0 57600, 1 38400, 2 19200, 3 9600, 4 4800, 5 2400,
//   6 1200, 7 600, 8 300 in the order of the SERIAL MENU), bits 20-25 further settings
//   (not understood; 8 data bits, no parity, 1 stop bit assumed)
// - 33000014: read the received byte, write a byte to send
// - 33000018: read: bit 9 a byte was received, bits 10-12 errors (bit 10 overrun assumed);
//   write: bit 8 (not understood)
// - 3300001c: bit 16 DTR (the firmware drops it when its buffer fills up, assumed), bits
//   14, 15, 17 not understood
// Interrupt source 14 when a byte has been received, source 4 while the transmitter is
// empty (the firmware enables it only while it has something to send).  SERIAL MENU of
// the 4 Plus: PACING=DTR/DSR (or XON/XOFF), BAUD RATE=9600, DTR POLARITY=HI, the same
// defaults as in the LaserJet 4P service manual.
void hp_lj4_device::ser_config()
{
	static u32 const rates[16] = { 57600, 38400, 19200, 9600, 4800, 2400, 1200, 600, 300, 300, 300, 300, 300, 300, 300, 300 };
	set_data_frame(1, 8, PARITY_NONE, STOP_BITS_1);
	set_rate(rates[m_regs[0x33000010] >> 28]);
}

void hp_lj4_device::rcv_complete()
{
	receive_register_extract();
	u8 const data = get_received_char();
	if (dma_ready(true))
	{
		LOGMASKED(LOG_SER, "serial: DMA %02x\n", data);
		dma_byte(data);
		return;
	}
	if (BIT(m_regs[0x33000000], 28) && BIT(m_regs[0x33000000], 29))
	{
		// DMA mode, but the channel is stopped: the byte waits until it runs again (the size of
		// the chip's buffer is a placeholder)
		if (m_srx_wait == SRX_FIFO)
		{
			m_srx_overrun = true;
			LOGMASKED(LOG_SER, "serial: %02x lost\n", data);
			return;
		}
		m_srx_fifo[(m_srx_head + m_srx_wait) % SRX_FIFO] = data;
		m_srx_wait++;
		LOGMASKED(LOG_SER, "serial: %02x waits for DMA\n", data);
		return;
	}
	if (m_srx_full)
		m_srx_overrun = true;
	m_srx = data;
	m_srx_full = true;
	LOGMASKED(LOG_SER, "serial: received %02x\n", m_srx);
	set_irq(14);
}

void hp_lj4_device::tra_callback()
{
	m_txd_cb(transmit_register_get_data_bit());
}

void hp_lj4_device::tra_complete()
{
	if (m_stx_full)
	{
		m_stx_full = false;
		transmit_register_setup(m_stx);
	}
	else
		ser_tx_dma();
	update_irq();
}

// the second DMA channel (32000014 address, 32000018 bits 0-15 count, 3200001c bit 0 enable)
// sends data to the computer: on the serial port with 33000000 bits 30 and 31, on the
// parallel port's reverse channel with bit 30 alone (not emulated); interrupt source 11 when
// the count runs out
void hp_lj4_device::ser_tx_dma()
{
	u32 const mode = m_regs[0x33000000];
	if (!BIT(mode, 30) || !BIT(mode, 31) || !BIT(m_regs[0x3200001c], 0) || !is_transmit_register_empty() || m_stx_full)
		return;
	u16 const count = m_regs[0x32000018] & 0xffff;
	if (!count)
	{
		m_regs[0x3200001c] &= ~1;
		set_irq(11);
		return;
	}
	u8 const data = m_maincpu->space(AS_PROGRAM).read_byte(m_regs[0x32000014]);
	m_regs[0x32000014]++;
	m_regs[0x32000018] = (m_regs[0x32000018] & ~0xffff) | (count - 1);
	LOGMASKED(LOG_SER, "serial: DMA send %02x\n", data);
	transmit_register_setup(data);
	if (count == 1)
	{
		m_regs[0x3200001c] &= ~1;
		set_irq(11);
	}
}

// VFD controller commands as the firmware uses them: 07 and 0f at power on (number of
// digits, brightness, assumed), e0 write address 0, f1/f5/f7 (display on and others,
// assumed), 10-1f and 80-8f per digit (not understood, ignored), fc followed by seven bytes
// (a user defined character, not shown); 20-7f characters
void hp_lj4_device::vfd_w(u8 data)
{
	if (m_vfd_skip)
	{
		m_vfd_skip--;
		return;
	}
	if ((data >= 0xe0) && (data <= 0xef))
		m_vfd_addr = data & 0x0f;
	else if (data == 0xfc)
		m_vfd_skip = 7;
	else if ((data >= 0x20) && (data < 0x80))
	{
		m_vfd[m_vfd_addr] = data;
		m_vfd_addr = (m_vfd_addr + 1) & 0x0f;
	}
}

// a byte to the front panel has been shifted out (interrupt source 2)
TIMER_CALLBACK_MEMBER(hp_lj4_device::panel_done)
{
	set_irq(2);
}

void hp_lj4_device::device_reset()
{
	m_page_w = PAPERS[m_paper->read() & 3].w;
	m_page_h = PAPERS[m_paper->read() & 3].h;
	view_clear();
	m_srx_full = false;
	m_srx_overrun = false;
	m_stx_full = false;
	m_dma_hold = false;
	m_ppend = false;
	m_srx_head = m_srx_wait = 0;
	ser_config();
	m_txd_cb(1);
	m_dtr_cb(1);
	if (m_simm)
	{
		static u32 const sizes[4] = { 0, 0x400000, 0x800000, 0 };
		m_simm_ram_size = sizes[m_simm->read() & 3];
	}
	for (int slot = 0; slot < 8; slot++)
	{
		m_simm_bank[slot] = 0x00ff0000;
		simm_map(slot);
	}
	m_pavail = false;
	m_pbusy = false;
	m_pack = false;
	par_update();
}

// SIMM slots
//
// The firmware knows the slots as 4 to 11, two per SIMM socket (a 72 pin
// SIMM has up to two banks).  Each slot has 4 presence detect bits in
// 37000000 or 37000220 (SIMM_PD_SHIFT); the 4 bits of a slot read at
// 37000000/37000220 + n * 0x44 are its nibbles 0 to 7:
// - nibble 0, bits 2-3 not 3: a RAM SIMM, bits 0-1 the size (0 4 MB,
//   1 2 MB, 2 1 MB, 3 8 MB; the 8 MB SIMM is two 4 MB banks, slots 4
//   and 5), bits 2-3 the speed
// - nibble 0, bits 2-3 = 3 and nibble 1 = f: empty
// - nibble 0, bits 2-3 = 3, otherwise a ROM SIMM: nibble 1 the type (0
//   ROM, 4/5 other types), nibble 2 the size (0 1 MB, 1 2 MB, 2 4 MB,
//   3 8 MB, 4 16 MB), nibble 3 the access time (0 220 ns ... f 70 ns),
//   nibbles 4-6 further timing (not understood)
// The firmware then programs the slot's bank register 30x00000 (x = slot):
// bits 8-15 the base address in MB, bits 16-23 timing (ff: off), bit 27
// set for ROM, low byte further timing.  RAM SIMMs of 1 and 2 MB are not
// emulated (the firmware maps them with bit 24 set, not understood).
//
// The PostScript SIMM's identification is not known; the one used here
// (c, 0, 1, f, 0, 0, 0: ROM, 2 MB, 70 ns) is accepted by the firmware
// (placeholder).  The PostScript code is linked for 0ee00000, where the
// firmware maps it.

u8 hp_lj4_device::simm_pd(int slot, int n) const
{
	if ((slot == 0) && m_simm_ram_size)
		return !n ? ((m_simm_ram_size == 0x800000) ? 0x3 : 0x0) : 0xf;
	if ((slot == 2) && m_ps_rom)
	{
		static u8 const id[7] = { 0xc, 0x0, 0x1, 0xf, 0x0, 0x0, 0x0 };
		return (n < 7) ? id[n] : 0xf;
	}
	return 0xf;
}

void hp_lj4_device::simm_map(int slot)
{
	auto &space = m_maincpu->space(AS_PROGRAM);
	if (m_simm_mapped[slot])
	{
		space.unmap_readwrite(m_simm_mapped[slot], m_simm_mapped[slot] + m_simm_mapsize[slot] - 1);
		m_simm_mapped[slot] = 0;
	}

	u32 const data = m_simm_bank[slot];
	offs_t const base = ((data >> 8) & 0xff) << 20;
	if (!base)
		return;
	if ((slot < 2) && (u32(slot) * 0x400000 < m_simm_ram_size) && (((data >> 16) & 0xff) != 0xff))
	{
		m_simm_mapsize[slot] = 0x400000;
		space.install_ram(base, base + 0x3fffff, 0, i960_cpu_device::BURST, &m_simm_ram[slot * 0x100000]);
		m_simm_mapped[slot] = base;
	}
	else if ((slot == 2) && m_ps_rom && BIT(data, 27))
	{
		m_simm_mapsize[slot] = 0x200000;
		space.install_rom(base, base + 0x1fffff, 0, i960_cpu_device::BURST, m_ps_rom.get());
		m_simm_mapped[slot] = base;
	}
	if (m_simm_mapped[slot])
		LOGMASKED(LOG_SIMM, "SIMM slot %d at %08x\n", slot + 4, base);
}

// the custom chip (placeholder: returns what was written and logs every access)
u32 hp_lj4_device::regs_r(offs_t offset, u32 mem_mask)
{
	offs_t const addr = 0x30000000 + offset * 4;
	if (addr == 0x34000240)
		return m_irq_pending;
	if (addr == 0x34000200)
		return m_irq_enable;
	if ((addr & 0xfffff000) == 0x37000000)
	{
		// bits 8-15 and 24-31: SIMM presence detect (see simm_pd)
		// bit 16: no MIO card; bit 17: EEPROM data out
		if (m_lj4)
			return 0xff00ff00 | (1U << 0) | (m_eeprom->do_read() << 1);   // 1TX6: the same bits in the low byte; no SIMMs (placeholder)
		u32 pd = 0;
		for (int slot = 0; slot < 8; slot++)
		{
			if (BIT(addr, 9) == (slot & 1))
				pd |= u32(simm_pd(slot, (addr & 0x1ff) / 0x44)) << SIMM_PD_SHIFT[slot];
		}
		return pd | (1U << 16) | (m_eeprom->do_read() << 17);
	}
	if (addr == 0x34000100)
	{
		if (m_lj4)   // LaserJet 4: the firmware waits for input 2 (bit 18) before it starts a page
			return (m_regs[addr] & ~0x7f0000) | (1U << 16) | (1U << 17) | (m_eng_busy ? 0 : (1U << 18));
		return (m_regs[addr] & ~0x7f0000) | (1U << 16) | (1U << 17) | (m_eng_ready ? (1U << 20) : 0);
	}
	if (addr == 0x340000c0)
		return u32(m_eng_sts) << 24;
	if (addr == 0x33000004)
	{
		u8 const data = m_platch;
		if (m_pavail && !machine().side_effects_disabled())
		{
			m_pavail = false;
			if (!BIT(m_plines, 12))
			{
				m_pack = true;
				m_ack_timer->adjust(attotime::from_usec(2));
			}
			else
				m_pbusy = false;   // BUSY held by bit 12
			par_update();
		}
		return data;
	}
	if (addr == 0x33000014)
	{
		if (!machine().side_effects_disabled())
		{
			m_srx_full = false;
			m_srx_overrun = false;
		}
		return m_srx;
	}
	if (addr == 0x33000018)
		return (m_regs[addr] & ~0x1e00) | (m_srx_full ? (1U << 9) : 0) | (m_srx_overrun ? (1U << 10) : 0);
	if (addr == 0x33000008)
		return (m_regs[addr] & ~0x3fff00) | (m_plines & 0x7f00) | (m_pavail ? 0x8000 : 0);
	if (addr == 0x32000034)
		return (m_regs[addr] & ~7) | ((m_bands.size() < 2) ? 1 : 0);
	if (addr == 0x34000140)
	{
		return 0x01000000 | (m_keys->read() << 16);   // front panel keys, bit 24 = valid
	}
	auto const it = m_regs.find(addr);
	u32 const data = (it != m_regs.end()) ? it->second : 0;
	if (!machine().side_effects_disabled())
		LOGMASKED(LOG_REGS, "%08x: read %08x = %08x & %08x\n", m_maincpu->pc(), addr, data, mem_mask);
	return data;
}

void hp_lj4_device::regs_w(offs_t offset, u32 data, u32 mem_mask)
{
	offs_t const addr = 0x30000000 + offset * 4;
	if (addr == 0x34000180)
		LOGMASKED(LOG_POST, "%08x: POST %08x\n", m_maincpu->pc(), data);
	else if (addr == 0x340000c0)
	{
		m_eng_cmd = data >> 24;
		m_eng_timer->adjust(attotime::from_usec(500));   // placeholder: time for both bytes
	}
	else if (addr == 0x3100001c)
	{
		// EEPROM: bit 26 chip select, bit 25 data in, bit 24 clock
		m_eeprom->cs_write(BIT(data, 26));
		m_eeprom->di_write(BIT(data, 25));
		m_eeprom->clk_write(BIT(data, 24));
	}
	else if (addr == 0x340002c0)
	{
		m_irq_pending &= ~data;
		update_irq();
	}
	else if (addr == 0x34000200)
	{
		m_irq_enable = data;
		LOGMASKED(LOG_REGS, "%08x: irq enable %04x\n", m_maincpu->pc(), data);
		update_irq();
	}
	else if (addr == 0x34000280)
	{
		// placeholder: sets pending bits (written for single sources)
		LOGMASKED(LOG_REGS, "%08x: irq set %08x\n", m_maincpu->pc(), data);
		m_irq_pending |= data;
		update_irq();
	}
	else if ((addr >= 0x34000300) && (addr <= 0x3400033c))
	{
		m_irq_vector[(addr - 0x34000300) >> 2] = data;
	}
	else if (addr == 0x34000080)
	{
		LOGMASKED(LOG_REGS, "%08x: timer %08x\n", m_maincpu->pc(), data);
		u32 const old = m_timer_ctrl;
		m_timer_ctrl = data;
		if (!BIT(data, 24))
			m_tick_timer->adjust(attotime::never);
		else if (!BIT(old, 24) || ((old ^ data) & 0xff0000))
		{
			attotime const period = attotime::from_usec(208 * std::max<u32>((data >> 16) & 0xff, 1));
			m_tick_timer->adjust(period, 0, period);
		}
	}
	else if (addr == 0x34000404)
	{
		LOGMASKED(LOG_PANEL, "%08x: panel %02x\n", m_maincpu->pc(), data >> 24);
		vfd_w(data >> 24);
		m_panel_timer->adjust(attotime::from_usec(10));   // placeholder: time to send a byte
	}
	else if ((addr >= 0x30400000) && (addr <= 0x30b00000) && !(addr & 0xfffff) && !m_lj4)
	{
		int const slot = ((addr >> 20) & 0xf) - 4;
		COMBINE_DATA(&m_simm_bank[slot]);
		LOGMASKED(LOG_SIMM, "SIMM bank %d: %08x\n", slot + 4, m_simm_bank[slot]);
		simm_map(slot);
		return;
	}
	else if (addr == 0x33000010)
	{
		COMBINE_DATA(&m_regs[addr]);
		LOGMASKED(LOG_SER, "serial: settings %08x\n", m_regs[addr]);
		ser_config();
		return;
	}
	else if (addr == 0x33000014)
	{
		LOGMASKED(LOG_SER, "serial: send %02x\n", data & 0xff);
		if (is_transmit_register_empty())
			transmit_register_setup(data & 0xff);
		else
		{
			m_stx = data & 0xff;
			m_stx_full = true;
		}
		update_irq();
		return;
	}
	else if (addr == 0x3300001c)
	{
		COMBINE_DATA(&m_regs[addr]);
		ser_dtr_update();
		return;
	}
	else if (addr == 0x33000008)
	{
		COMBINE_DATA(&m_regs[addr]);
		m_plines = m_regs[addr] & 0x7f00;
		LOGMASKED(LOG_PAR, "parallel: lines %04x\n", m_plines);
		par_update();
		return;
	}
	else if (addr == 0x340001c0)
	{
		// output 7: acknowledge the engine-ready latch
		m_regs[addr] &= ~(1U << 16);
		return;
	}
	else if (addr == 0x34000100)
	{
		u32 const old = m_regs[addr];
		COMBINE_DATA(&m_regs[addr]);
		eng_outputs(old, m_regs[addr]);
	}
	else if (addr == 0x32000008)
	{
		// bit 0 starts or stops the channel; the idle timeout runs from the first byte
		COMBINE_DATA(&m_regs[addr]);
		if (!BIT(m_regs[addr], 0))
			m_dma_timer->adjust(attotime::never);
		dma_release();
		return;
	}
	else if ((addr == 0x32000010) || (addr == 0x33000000))
	{
		COMBINE_DATA(&m_regs[addr]);
		dma_release();
		return;
	}
	else if (addr == 0x3200001c)
	{
		COMBINE_DATA(&m_regs[addr]);
		ser_tx_dma();
		return;
	}
	else if ((addr == 0x32000034) && BIT(data, 4))
	{
		// video stopped: end of the page for the engine
		COMBINE_DATA(&m_regs[addr]);
		m_bands.clear();
		m_band_timer->adjust(attotime::never);
		page_end();
	}
	else if ((addr == 0x32000034) && BIT(data, 3))
	{
		band_queue();
	}
	else if (addr == 0x34000680)
	{
		m_leds[0] = !BIT(data, 29);
		m_leds[1] = !BIT(data, 30);
		m_leds[2] = !BIT(data, 31);
	}
	else
		LOGMASKED(LOG_REGS, "%08x: write %08x = %08x & %08x\n", m_maincpu->pc(), addr, data, mem_mask);
	COMBINE_DATA(&m_regs[addr]);
}

void hp_lj4_device::mem_map(address_map &map)
{
	map.unmap_value_high();   // empty slots (font cartridges at 10000000, MIO at 20000000) read as all ones (placeholder)

	// multi-word accesses to memory go to consecutive addresses (BURST)
	map(0x00000000, 0x003fffff).rom().region("maincpu", 0).flags(i960_cpu_device::BURST);
	map(0x00e00000, 0x00ffffff).ram().flags(i960_cpu_device::BURST);   // placeholder: 2 MB on board
	map(0x30000000, 0x3fffffff).rw(FUNC(hp_lj4_device::regs_r), FUNC(hp_lj4_device::regs_w)).flags(i960_cpu_device::BURST);
}

void hp_lj4_device::common_config(machine_config &config)
{
	EEPROM_93C56_16BIT(config, m_eeprom);

	PDF_PRINTER(config, m_printout);

	screen_device &paper(SCREEN(config, "paper"));
	paper.set_refresh_hz(10);
	paper.set_vblank_time(ATTOSECONDS_IN_USEC(0));
	paper.set_size(VIEW_W, VIEW_H);
	paper.set_visarea_full();
	paper.set_screen_update(FUNC(hp_lj4_device::paper_update));
}

void hp_lj4_device::device_add_mconfig(machine_config &config)
{
	I80960KA(config, m_maincpu, 40'000'000 / 2);
	m_maincpu->set_addrmap(AS_PROGRAM, &hp_lj4_device::mem_map);
	common_config(config);
	config.set_default_layout(layout_hplj4);
}

void hp_lj4p_device::device_add_mconfig(machine_config &config)
{
	I80960KB(config, m_maincpu, 49'867'000 / 2);
	m_maincpu->set_addrmap(AS_PROGRAM, &hp_lj4p_device::mem_map);
	common_config(config);
	config.set_default_layout(layout_hplj4p);
}

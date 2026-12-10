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


HP LaserJet 4ML, Hewlett Packard, May, 1993
Hardware Info By Guru
---------------------

HP Product#: C2016
PCB#: C2016-80001 REV A
Sticker: C2016-60001 A-3314-46

This is a Macintosh-enhanced version of the low-end 300DPI 4L laser printer. This board has a dedicated CPU, 2MB memory and Postscript Level 2 on-board.
There are no expansion options and no expansion connectors, just like the 4L.

Main components are....
- Intel NG80960KA-20 i960 CPU. Clock likely to be 11.3846MHz [22.7692/2]
- HP 1TZ6-0001 QFP160 custom chip
- 8x NEC 424260-80 256kx16-bit DRAM (total=2MBx16-bit)
- 4x 16Mbit SOP44 mask ROM (main program, Postscript Level 2 and some additional fonts)
    ROMs are byte-wide interleaved, IC4+IC1=Postscript ROM and IC2+IC3=i960 Program.
- Oscillator 22.7692MHz (tied directly to custom QFP160 but not to the i960 CPU. CPU CLK pin is tied to the custom QFP160)
- HP 1TU3-0201 PLCC28. This is likely a PAL22V10 or similar. The same part is present on some other earlier LaserJet boards such as IIIP.
- 4 LEDs
- 1 push button
- Zilog Z8523310VSC PLCC44 EMSCC Single-Channel Serial Communication Controller (LocalTalk Protocol Engine)
- 2x 74HCT244 Logic
- 74F821 Logic 10-Bit D-Type Flip-Flop
- AM26LS30 Dual Differential EIA–422–A Drivers or Quad Single–Ended EIA–423–A Drivers
- DS8921M RS-422 Differential Line Driver and Receiver Pair
- LT1054CS Switched-Capacitor Voltage Converter with Regulator
- 93C56 EEPROM (0xFF filled, probably unused as this model has no user LCD menu and no way to adjust any settings)
- 7407 Logic
- 74HCT573 Logic
- 36 pin Centronics Parallel Port
- Apple Mini-DIN Serial Port
- 20 pin connector with pass-through on bottom side. This is for power input, sensor and motor signal I/O.


Additional notes
----------------

    The firmware (datecode 19931201) is the same for the LaserJet 4 Plus
    and the 4M Plus; the 4M Plus is a 4 Plus with the PostScript SIMM.
    The LaserJet 4 (firmware datecode 19920603, PCL 19920511) runs on the
    same register layout of its 1TX6 custom chip, with a few differences
    (see m_lj4): MIO absent and EEPROM data out in 37000000 bits 0 and 1,
    engine ready as a level on input 2 (34000100 bit 18), no ROM bit in
    the SIMM bank registers (a ROM SIMM is mapped when its timing is set).
    The SIMM presence detect lies in the same bits as on the 4 Plus.

    Working: power-on test, 00 READY, menus and keys, the self test from
    the TEST MENU prints, print jobs on the parallel and the serial port;
    pages go to the "printout" device.  A4, Letter, Legal or Executive
    paper in the upper cassette (configuration).  Four SIMM sockets as
    slot devices (bus/hp_simm: RAM SIMMs of 4 and 8 MB, the 92286-X602
    and -X702 Cyrillic font SIMMs, on the 4 Plus and 4M Plus also the
    C3129 PostScript SIMM, in any socket); the 4M Plus comes with 4 MB in
    the first and the PostScript SIMM in the second socket.  PostScript
    (Level 2, version 2013.111) needs a RAM SIMM.  PostScript was tested
    with the 43 examples from
    https://github.com/ivansostarko/postscript-examples (by Ivan
    Sostarko), printed one by one and as a single job; the pages match
    Ghostscript's output.  The font SIMMs print Cyrillic text in Line
    Printer, CG Times and Univers (symbol set 10N); Courier 10N selects
    the internal Courier and prints no Cyrillic characters (not verified
    on a real printer).  Not emulated: MIO, font cartridges, RAM SIMMs of
    1 and 2 MB, PostScript on the LaserJet 4 (the C3129 is code for the 4
    Plus), the lower cassette, the MP tray, envelopes, the IEEE 1284 modes
    of the parallel port.
    The EEPROMs hold settings made by Guru (COPIES=1); the 4M Plus has
    its own with the settings of the PS MENU.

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
    shows the page being printed.  Views: Paper and Control Panel, the
    same Upside Down (the page as seen from the front), Control Panel;
    connected to a computer also Computer, Paper and Control Panel (and
    Upside Down) with the computer's first screen, assumed 4:3 (see
    machine/printer_host_layout.h).

    Front panel: 16 character VFD, Ready indicator, keys On Line, Form
    Feed, MP Paper Size, Enter, Shift, Menu (Shift: Reset), Item (Shift:
    Continue), + (Shift: -).  Key bits from the firmware's reactions;
    Form Feed and MP Paper Size are not told apart yet (assumed).

    LaserJet 4ML (hplj4ml)
    ----------------------
    Firmware datecode 19930331, one firmware for the 4P, 4MP and 4ML; the
    model strap in 31000014 bit 30 selects the 4ML/4MP path (PostScript
    ROM, the four LEDs; the 4P/4MP LCD panel is driven as well).  The 1TZ6
    has the register layout of the 1TX6/1RJ7 with differences, found in
    the firmware and by its reactions (no documentation):
    - registers whose bits the LaserJet 4 has in bits 16-31 (34000080
      timer, 340000c0 engine link, 34000100 engine lines, 340001c0) use
      bits 0-15, the DMA modes in 33000000 bits 4-7 instead of 28-31; the
      emulation moves them (ml_shift).  The timer step is 111 us.
    - 34000100 input bit 10 (bit 26 in LaserJet 4 terms): the latched
      rising edge of engine ready (source 9), output bit 10 clears it;
      the firmware waits for input 2 before it starts a page
    - 31000000: LEDs (bits 0-3 Ready, Data, Paper, Error) and a latch for
      the LCD (see ml_latch_done); 31000008: keys, the button in bit 8,
      source 6 on a change; 3100001c: EEPROM (bit 2 CS, bit 1 DI, bit 0
      clock assumed, bit 4 DO); 31000028: a measurement at power on
      (placeholder value)
    - 3300000c bit 1: a byte from the computer waits; the firmware then
      takes the data through DMA channel A
    - 33000020-33000030 and DMA channel B: the LocalTalk controller (see
      lt_sent)
    - 35000000: left margin in 1/600 inch
    - memory: 4 MB DRAM (8x 256Kx16) in 1 MB banks at 00e00000, 00f00000,
      01000000 and 01100000, the PostScript ROM at 0ee00000 (fixed here,
      set by the firmware through the bank registers)
    The engine is a Canon PX (300 dpi, 4 pages per minute, as in the
    LaserJet 4L) on the same serial link; the emulated engine answers as
    for the 4 Plus.  The pages are put into the 600 dpi page memory as 2x2
    dots.  Position of the paper (top edge at line 57, 35000000 offset)
    from PostScript test pages; PCL agrees (its Y origin is the top
    margin).  Not compared with a real printer.
    Working: power on (the four LEDs light, then cycle), AppleTalk start
    without a network (Ready blinks for about 20 s), Ready, PCL and
    PostScript jobs from the parallel port, the PostScript demo page
    (button pressed briefly while Ready), LocalTalk on a Macintosh printer
    port (RS-232 option hplj4ml).  Not emulated: the LCD the firmware
    writes to, IEEE 1284
    modes.  The EEPROM dump is blank (0xff); the firmware writes its
    settings at the first power on (08 COLD RESET).

***************************************************************************/

#include "emu.h"
#include "hp_lj4.h"

#include "hplj4.lh"
#include "hplj4ml.lh"

#define LOG_REGS    (1U << 1)
#define LOG_POST    (1U << 2)
#define LOG_PANEL   (1U << 3)
#define LOG_ENGINE  (1U << 4)
#define LOG_VIDEO   (1U << 5)
#define LOG_PAR     (1U << 6)
#define LOG_SIMM    (1U << 7)
#define LOG_SER     (1U << 8)

#define VERBOSE (0)
#include "logmacro.h"


// LocalTalk bit time (see the LocalTalk notes below)
static const attotime LT_BIT = attotime::from_hz(229'500);

DEFINE_DEVICE_TYPE(HP_LJ4, hp_lj4_device, "hplj4", "HP LaserJet 4")
DEFINE_DEVICE_TYPE(HP_LJ4PLUS, hp_lj4plus_device, "hplj4plus", "HP LaserJet 4 Plus")
DEFINE_DEVICE_TYPE(HP_LJ4MPLUS, hp_lj4mp_device, "hplj4mplus", "HP LaserJet 4M Plus")
DEFINE_DEVICE_TYPE(HP_LJ4ML, hp_lj4ml_device, "hplj4ml", "HP LaserJet 4ML")


// engine codes found by printing PostScript's InputAttributes for each code; 03, 05, 09 and
// 0a (envelope sizes and B5, assumed) stop the 4 Plus in the upper cassette, 21 means paper
// of an unknown size (Letter)
const hp_lj4_device::paper hp_lj4_device::PAPERS[4] = {
	{ 0x01, 4960, 7016 },   // A4 (210 by 297 mm)
	{ 0x04, 5100, 6600 },   // Letter (8.5 by 11 inch)
	{ 0x0c, 5100, 8400 },   // Legal (8.5 by 14 inch)
	{ 0x0d, 4350, 6300 } }; // Executive (7.25 by 10.5 inch)


namespace {

ROM_START( hp_lj4plus )
	ROM_REGION32_LE( 0x400000, "maincpu", 0 )
	ROM_LOAD32_WORD( "1818-5813.u250", 0x000000, 0x200000, CRC(e4659172) SHA1(c0f01adae6642406729a9e23d686a7ceb63176ee) )
	ROM_LOAD32_WORD( "1818-5812.u260", 0x000002, 0x200000, CRC(0525b900) SHA1(dda826a399b2b6165a4551dd6beee24fdc46bde8) )

	ROM_REGION16_LE( 0x100, "eeprom", 0 )
	ROM_LOAD( "93c56.u370", 0x000, 0x100, CRC(0c38dba7) SHA1(002f51490fc7c02076c8654b3ec2acd12b821472) )
ROM_END

ROM_START( hp_lj4mplus )
	ROM_REGION32_LE( 0x400000, "maincpu", 0 )
	ROM_LOAD32_WORD( "1818-5813.u250", 0x000000, 0x200000, CRC(e4659172) SHA1(c0f01adae6642406729a9e23d686a7ceb63176ee) )
	ROM_LOAD32_WORD( "1818-5812.u260", 0x000002, 0x200000, CRC(0525b900) SHA1(dda826a399b2b6165a4551dd6beee24fdc46bde8) )

	// the settings of the 4M Plus, with those of the PS MENU
	ROM_REGION16_LE( 0x100, "eeprom", 0 )
	ROM_LOAD( "93c56.u370", 0x000, 0x100, CRC(aa862793) SHA1(83bdde947f72c27f49bed2f7801d6f5635303594) )
ROM_END

ROM_START( hp_lj4ml )
	// two byte wide ROMs each for the program and for PostScript
	ROM_REGION32_LE( 0x400000, "maincpu", 0 )
	ROM_LOAD16_BYTE( "1818-5634.ic2", 0x000000, 0x200000, CRC(c1deb1ca) SHA1(3759ac3e3c8bf6a01ffb5edacc451128768ddaf5) )
	ROM_LOAD16_BYTE( "1818-5635.ic3", 0x000001, 0x200000, CRC(7aed7bf6) SHA1(5d61ff3f50796d4b51806847c138c64df2103683) )

	ROM_REGION32_LE( 0x400000, "ps", 0 )
	ROM_LOAD16_BYTE( "1818-5636.ic4", 0x000000, 0x200000, CRC(8a3b4acb) SHA1(986406aeebc65d61c842530aa5506085df104b29) )
	ROM_LOAD16_BYTE( "1818-5633.ic1", 0x000001, 0x200000, CRC(77a93dc0) SHA1(9e5655f715a0d8eb77115730d8a4c454d802e071) )

	// all 0xff (no settings stored, there is no control panel menu)
	ROM_REGION16_LE( 0x100, "eeprom", 0 )
	ROM_LOAD( "93c56.bin", 0x000, 0x100, CRC(fea8a821) SHA1(c744cac6af7621524fc3a2b0a9a135a32b33c81b) )
ROM_END

ROM_START( hp_lj4 )
	ROM_REGION32_LE( 0x400000, "maincpu", 0 )
	ROM_LOAD32_WORD( "1818-5428.u250", 0x000000, 0x200000, CRC(831520c3) SHA1(0ba8c9c2faa0fab0f983a10b524e58f69cdc5f1c) )
	ROM_LOAD32_WORD( "1818-5429.u260", 0x000002, 0x200000, CRC(4c02738a) SHA1(1db9973fd79cb4913e552036037d07b43e4dca67) )

	ROM_REGION16_LE( 0x100, "eeprom", 0 )
	ROM_LOAD( "93c56.bin", 0x000, 0x100, CRC(e056c39f) SHA1(a642c5fe32c6e5babbffd7b75a0f4f721c7d842d) )
ROM_END


static INPUT_PORTS_START( hp_lj4 )
	// key bits as the firmware reacts to them; Form Feed and MP Paper Size not verified
	PORT_START("KEYS")
	PORT_BIT( 0x01, IP_ACTIVE_HIGH, IPT_KEYPAD ) PORT_NAME("+ / -") PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(hp_lj4_device::key_changed), 0)
	PORT_BIT( 0x02, IP_ACTIVE_HIGH, IPT_KEYPAD ) PORT_NAME("Menu / Reset") PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(hp_lj4_device::key_changed), 0)
	PORT_BIT( 0x04, IP_ACTIVE_HIGH, IPT_KEYPAD ) PORT_NAME("Item / Continue") PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(hp_lj4_device::key_changed), 0)
	PORT_BIT( 0x08, IP_ACTIVE_HIGH, IPT_KEYPAD ) PORT_NAME("Enter") PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(hp_lj4_device::key_changed), 0)
	PORT_BIT( 0x10, IP_ACTIVE_HIGH, IPT_KEYPAD ) PORT_NAME("MP Paper Size") PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(hp_lj4_device::key_changed), 0)
	PORT_BIT( 0x20, IP_ACTIVE_HIGH, IPT_KEYPAD ) PORT_NAME("Form Feed") PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(hp_lj4_device::key_changed), 0)
	PORT_BIT( 0x40, IP_ACTIVE_HIGH, IPT_KEYPAD ) PORT_NAME("On Line") PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(hp_lj4_device::key_changed), 0)
	PORT_BIT( 0x80, IP_ACTIVE_HIGH, IPT_KEYPAD ) PORT_NAME("Shift") PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(hp_lj4_device::key_changed), 0)
	PORT_BIT( 0xff00, IP_ACTIVE_HIGH, IPT_UNUSED )

	// paper in the upper cassette; read at reset
	PORT_START("PAPER")
	PORT_CONFNAME( 0x03, 0x00, "Paper (upper cassette)" )
	PORT_CONFSETTING(    0x00, "A4" )
	PORT_CONFSETTING(    0x01, "Letter" )
	PORT_CONFSETTING(    0x02, "Legal" )
	PORT_CONFSETTING(    0x03, "Executive" )
INPUT_PORTS_END

static INPUT_PORTS_START( hp_lj4ml )
	// the one front panel button (31000008 bit 8)
	PORT_START("KEYS")
	PORT_BIT( 0x01, IP_ACTIVE_HIGH, IPT_KEYPAD ) PORT_NAME("Front Panel Button") PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(hp_lj4_device::key_changed), 0)
	PORT_BIT( 0xfffe, IP_ACTIVE_HIGH, IPT_UNUSED )

	// paper in the cassette; read at reset
	PORT_START("PAPER")
	PORT_CONFNAME( 0x03, 0x00, "Paper (cassette)" )
	PORT_CONFSETTING(    0x00, "A4" )
	PORT_CONFSETTING(    0x01, "Letter" )
	PORT_CONFSETTING(    0x02, "Legal" )
	PORT_CONFSETTING(    0x03, "Executive" )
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
	m_sockets(*this, "simm%u", 1U),
	m_eeprom(*this, "eeprom"),
	m_keys(*this, "KEYS"),
	m_paper(*this, "PAPER"),
	m_vfd(*this, "hplj4_vfd%u_%u", 0U, 0U),
	m_leds(*this, "hplj4_led%u", 0U),
	m_ml_leds(*this, "hplj4ml_led%u", 0U),
	m_printout(*this, "printout"),
	m_paper_screen(*this, "paper"),
	m_busy_cb(*this),
	m_ack_cb(*this),
	m_perror_cb(*this),
	m_fault_cb(*this),
	m_select_cb(*this),
	m_txd_cb(*this),
	m_dtr_cb(*this),
	m_lt_txd_cb(*this),
	m_lj4(lj4),
	m_dpi300(type == HP_LJ4ML)
{
}

hp_lj4plus_device::hp_lj4plus_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock) :
	hp_lj4plus_device(mconfig, HP_LJ4PLUS, tag, owner, clock)
{
}

hp_lj4plus_device::hp_lj4plus_device(const machine_config &mconfig, device_type type, const char *tag, device_t *owner, u32 clock) :
	hp_lj4_device(mconfig, type, tag, owner, clock, false)
{
}

hp_lj4mp_device::hp_lj4mp_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock) :
	hp_lj4plus_device(mconfig, HP_LJ4MPLUS, tag, owner, clock)
{
}

hp_lj4ml_device::hp_lj4ml_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock) :
	hp_lj4_device(mconfig, HP_LJ4ML, tag, owner, clock, false)
{
}

const tiny_rom_entry *hp_lj4ml_device::device_rom_region() const
{
	return ROM_NAME(hp_lj4ml);
}

const tiny_rom_entry *hp_lj4_device::device_rom_region() const
{
	return ROM_NAME(hp_lj4);
}

const tiny_rom_entry *hp_lj4plus_device::device_rom_region() const
{
	return ROM_NAME(hp_lj4plus);
}

const tiny_rom_entry *hp_lj4mp_device::device_rom_region() const
{
	return ROM_NAME(hp_lj4mplus);
}

ioport_constructor hp_lj4_device::device_input_ports() const
{
	return INPUT_PORTS_NAME(hp_lj4);
}

ioport_constructor hp_lj4ml_device::device_input_ports() const
{
	return INPUT_PORTS_NAME(hp_lj4ml);
}

void hp_lj4_device::device_start()
{
	m_vfd_addr = 0;
	m_vfd_def = 0;
	m_vfd_defcode = 0;
	std::fill(std::begin(m_vfd_code), std::end(m_vfd_code), 0x20);
	std::fill(&m_vfd_udc[0][0], &m_vfd_udc[0][0] + sizeof(m_vfd_udc), 0);
	std::fill(std::begin(m_vfd_udef), std::end(m_vfd_udef), false);
	for (int d = 0; d < 16; d++)
		vfd_draw(d);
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
	m_pack_wait = false;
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
	save_item(NAME(m_pack_wait));
	save_item(NAME(m_vfd_addr));
	save_item(NAME(m_vfd_def));
	save_item(NAME(m_vfd_defcode));
	save_item(NAME(m_vfd_code));
	save_item(NAME(m_vfd_udc));
	save_item(NAME(m_vfd_udef));
	m_panel_timer = timer_alloc(FUNC(hp_lj4_device::panel_done), this);
	m_tick_timer = timer_alloc(FUNC(hp_lj4_device::tick), this);
	m_eng_timer = timer_alloc(FUNC(hp_lj4_device::eng_reply), this);
	m_ml_timer = timer_alloc(FUNC(hp_lj4_device::ml_latch_done), this);
	m_lt_timer = timer_alloc(FUNC(hp_lj4_device::lt_sent), this);
	m_lt_tx_timer = timer_alloc(FUNC(hp_lj4_device::lt_tx_bit), this);
	m_lt_rx_timer = timer_alloc(FUNC(hp_lj4_device::lt_rx_bit), this);
	m_lt_reply_timer = timer_alloc(FUNC(hp_lj4_device::lt_reply_go), this);
	m_lt_rxend_timer = timer_alloc(FUNC(hp_lj4_device::lt_rx_end), this);
	if (type() == HP_LJ4ML)
		m_lt_rx_timer->adjust(LT_BIT / 2, 0, LT_BIT);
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
	save_item(NAME(m_ml_busy));
	save_item(NAME(m_lt_status));
	save_item(NAME(m_lt_txbits));
	save_item(NAME(m_lt_txpos));
	save_item(NAME(m_lt_txdma));
	save_item(NAME(m_lt_dmaframe));
	save_item(NAME(m_lt_pending));
	save_item(NAME(m_lt_reply));
	save_item(NAME(m_lt_line));
	save_item(NAME(m_lt_rxd));
	save_item(NAME(m_lt_rx_edge));
	save_item(NAME(m_lt_rxones));
	save_item(NAME(m_lt_rxbits));
	save_item(NAME(m_lt_rxbyte));
	save_item(NAME(m_lt_rxframe));
	save_item(NAME(m_lt_rxdata));
	save_item(NAME(m_lt_addr));
	save_item(NAME(m_lt_event));
	save_item(NAME(m_lt_wait));
	save_item(NAME(m_lt_wait_node));
	save_item(NAME(m_lt_got));
	save_item(NAME(m_eng_cmd));
	save_item(NAME(m_eng_sts));
	save_item(NAME(m_irq_pending));
	save_item(NAME(m_irq_enable));
	save_item(NAME(m_irq_posted));
	save_item(NAME(m_irq_vector));
	save_item(NAME(m_timer_ctrl));

	// SIMM banks: mapped by the firmware through the bank registers
	std::fill(std::begin(m_simm_bank), std::end(m_simm_bank), 0x00ff0000);
	std::fill(std::begin(m_simm_mapped), std::end(m_simm_mapped), 0);
	save_item(NAME(m_simm_bank));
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
	// source 4, the serial transmitter is empty, is a level (4ML: the LocalTalk controller)
	bool const txidle = (type() != HP_LJ4ML) && ser_tx_idle();
	u16 const active = (m_irq_pending | (txidle ? (1U << 4) : 0)) & m_irq_enable;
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
static constexpr attotime LINE_PERIOD_LJ4ML = attotime::from_usec(1690);   // 4ML (Canon PX, as the 4L model)

void hp_lj4_device::band_queue()
{
	band const bd{ m_regs[0x3200002c] >> 16, (m_regs[0x32000020] >> 8) & 0xff, m_regs[0x32000028], bool(BIT(m_regs[0x32000030], 1)), m_regs[0x35000000] & 0xffff };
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
			// the page memory has 600 dpi; a 300 dpi engine (4ML) sets 2 by 2 dots
			int const scale = m_dpi300 ? 2 : 1;
			for (int b = 0; b < 32; b++)
			{
				if (!BIT(d, 31 - b))
					continue;
				for (int sy = 0; sy < scale; sy++)
				{
					int const y = m_page_y * scale + sy + (m_dpi300 ? PAGE_Y0_LJ4ML : 0);
					if ((y < 0) || (y >= m_page_h))
						continue;
					for (int sx = 0; sx < scale; sx++)
					{
						int const x = m_dpi300 ? ((w * 32 + b) * 2 + sx + int(bd.margin) + PAGE_X0_LJ4ML) : (PAGE_X0 + w * 32 + b);
						if ((x < 0) || (x >= m_page_w))
							continue;
						m_page[y * PAGE_STRIDE + (x >> 3)] |= 0x80 >> (x & 7);
						u8 &v = m_view[(y / 8) * VIEW_W + x / 8];
						v = std::max(v - 4, 0);
						m_page_dirty = true;
					}
				}
			}
		}
	}
	m_band_timer->adjust((m_dpi300 ? LINE_PERIOD_LJ4ML : LINE_PERIOD) * std::max<u32>(bd.lines, 1));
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

// the paper view: the sheet white (the screen shows only the sheet, see device_reset)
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

// 4ML LocalTalk.  The 1TZ6 has a LocalTalk engine; what it does is taken from the
// firmware's reactions (no documentation) and was tested against MAME's Macintosh Plus
// (Chooser, printing from the Finder):
// - the firmware runs LLAP itself: it builds ENQ (own, own, 81), RTS (node, own, 84) and the
//   data frames and hands them over through DMA channel B (33000000 bits 30/31): an ENQ alone,
//   a data frame together with its RTS in front; the engine sends the RTS, waits for the CTS
//   (for a node) and sends the data frame; it takes its own address from the frames
// - 3300002c bits 8-15 (source 4): the result: 01 sent, 08 (after 01) an ENQ nobody
//   answered (the firmware takes the address after enough of them), 10 an RTS without CTS
//   (the firmware tries again)
// - 33000028 read: the event code of source 14: 08 our ENQ was answered (address in use),
//   04 an RTS for us or for all (the firmware arms DMA channel A, 33000000 bits 28/29, for
//   up to 605 bytes at 32000000/32000004), 90 a good frame has ended (A0-C0 are errors, 80 is
//   only counted); then channel A stops (source 12) and the firmware takes the length from
//   the count left, less the two CRC bytes; the data frame lands there with its LLAP header
// - 33000028 written: a value the firmware picks while it looks for an address (not used)
// - the engine answers an ENQ for its address with ACK and an RTS for it with CTS itself
// The line carries the data bits at 229.5 kbit/s (SDLC as the Macintosh's SCC sends them in
// MAME's z80scc: flags, zero insertion, CRC-CCITT, no FM0 coding); frames are followed by
// 16 ones.  A dialog starts only after the line was idle for 400 us (carrier sense); an
// answer must start within 200 us.  The other times are placeholders.  Without a peer the
// frames go out to an empty network.

static u16 lt_crc(u16 crc, u8 data)
{
	crc ^= data;
	for (int i = 0; i < 8; i++)
		crc = (crc & 1) ? ((crc >> 1) ^ 0x8408) : (crc >> 1);
	return crc;
}

void hp_lj4_device::lt_send(const std::vector<u8> &frame, bool dma)
{
	if (dma)
		m_lt_dmaframe = frame;
	else
		m_lt_reply = frame;
	if (m_lt_txbits.empty())
		lt_tx_next();
}

// the next frame onto the line: a reply first, then the frame from DMA channel B
void hp_lj4_device::lt_tx_next()
{
	std::vector<u8> frame;
	if (!m_lt_reply.empty())
	{
		frame.swap(m_lt_reply);
		m_lt_txdma = false;
	}
	else if (!m_lt_dmaframe.empty())
	{
		// carrier sense: a dialog starts only after the line was idle for the inter dialog
		// gap (400 us; LLAP adds a random delay, not emulated)
		attotime const idle = machine().time() - m_lt_rx_edge;
		if (m_lt_rxframe || (idle < attotime::from_usec(400)))
		{
			m_lt_reply_timer->adjust(m_lt_rxframe ? attotime::from_usec(100) : (attotime::from_usec(400) - idle));
			return;
		}
		frame.swap(m_lt_dmaframe);
		m_lt_txdma = true;
	}
	else
		return;

	LOGMASKED(LOG_SER, "LocalTalk: send %02x %02x %02x (%u bytes)\n", frame[0], frame.size() > 1 ? frame[1] : 0, frame.size() > 2 ? frame[2] : 0, unsigned(frame.size()));
	auto const raw = [this] (u8 data, int bits) { for (int i = 0; i < bits; i++) m_lt_txbits.push_back(BIT(data, i)); };
	int ones = 0;
	auto const stuffed = [this, &ones] (u8 data)
	{
		for (int i = 0; i < 8; i++)
		{
			int const b = BIT(data, i);
			m_lt_txbits.push_back(b);
			ones = b ? (ones + 1) : 0;
			if (ones == 5)
			{
				m_lt_txbits.push_back(0);
				ones = 0;
			}
		}
	};
	m_lt_txbits.clear();
	raw(0x7e, 8);
	raw(0x7e, 8);
	u16 crc = 0xffff;
	for (u8 d : frame)
	{
		stuffed(d);
		crc = lt_crc(crc, d);
	}
	crc = ~crc;
	stuffed(crc & 0xff);
	stuffed(crc >> 8);
	raw(0x7e, 8);
	raw(0xff, 8);
	raw(0xff, 8);
	m_lt_txpos = 0;
	m_lt_tx_timer->adjust(attotime::zero, 0, LT_BIT);
}

TIMER_CALLBACK_MEMBER(hp_lj4_device::lt_tx_bit)
{
	if (m_lt_txpos < m_lt_txbits.size())
	{
		int const b = m_lt_txbits[m_lt_txpos++];
		if (b != m_lt_line)
			m_lt_txd_cb(m_lt_line = b);
		return;
	}

	// the frame is out
	m_lt_tx_timer->adjust(attotime::never);
	m_lt_txbits.clear();
	if (m_lt_txdma)
	{
		if (m_lt_wait == LT_WAIT_CTS)
			m_lt_timer->adjust(attotime::from_usec(200), 1);   // the answer window
		else if (!m_lt_pending.empty())
			m_lt_timer->adjust(attotime::from_usec(40), 2);    // the data after a broadcast RTS
		else
			m_lt_timer->adjust(attotime::zero, 0);
	}
	m_lt_txdma = false;
	lt_tx_next();
}

TIMER_CALLBACK_MEMBER(hp_lj4_device::lt_reply_go)
{
	if (m_lt_txbits.empty())
		lt_tx_next();
}

TIMER_CALLBACK_MEMBER(hp_lj4_device::lt_sent)
{
	switch (param)
	{
	case 0:
		// the buffer from DMA channel B is out: the channel stops (source 11), the result
		// (source 4) is "sent"; an ENQ then waits for an ACK
		m_regs[0x3200001c] &= ~1;
		set_irq(11);
		m_lt_status = 0x01;
		set_irq(4);
		if (m_lt_wait == LT_WAIT_ACK)
			m_lt_timer->adjust(attotime::from_usec(200), 1);
		break;

	case 1:
		// the answer window is over (200 us for the answer to start: while a frame comes in,
		// wait for its end)
		if ((m_lt_wait != LT_WAIT_NONE) && (m_lt_rxframe || ((machine().time() - m_lt_rx_edge) < attotime::from_usec(50))))
		{
			m_lt_timer->adjust(attotime::from_usec(50), 1);
			break;
		}
		if (m_lt_wait == LT_WAIT_ACK)
		{
			// an ENQ nobody answered (an answer was event 08)
			m_lt_wait = LT_WAIT_NONE;
			if (!m_lt_got)
			{
				m_lt_status = 0x08;
				set_irq(4);
			}
		}
		else if (m_lt_wait == LT_WAIT_CTS)
		{
			// an RTS without CTS
			m_lt_wait = LT_WAIT_NONE;
			m_lt_pending.clear();
			m_regs[0x3200001c] &= ~1;
			set_irq(11);
			m_lt_status = 0x10;
			set_irq(4);
		}
		break;

	case 2:
		// the data frame after the RTS
		m_lt_dmaframe.swap(m_lt_pending);
		m_lt_pending.clear();
		if (m_lt_txbits.empty())
			lt_tx_next();
		break;

	}
}

TIMER_CALLBACK_MEMBER(hp_lj4_device::lt_rx_end)
{
	m_regs[0x32000008] &= ~1;
	set_irq(12);
}

void hp_lj4_device::lt_event(u8 code)
{
	LOGMASKED(LOG_SER, "LocalTalk: event %02x\n", code);
	m_lt_event = code;
	set_irq(14);
}

void hp_lj4_device::lt_rxd_w(int state)
{
	if (state != m_lt_rxd)
	{
		m_lt_rx_timer->adjust(LT_BIT / 2, 0, LT_BIT);   // resynchronise on edges
		m_lt_rx_edge = machine().time();
	}
	m_lt_rxd = state;
}

TIMER_CALLBACK_MEMBER(hp_lj4_device::lt_rx_bit)
{
	int const b = m_lt_rxd;
	if (b)
	{
		if (++m_lt_rxones >= 7)
		{
			m_lt_rxframe = false;   // abort or idle
			m_lt_rxones = 7;
			return;
		}
	}
	else
	{
		int const ones = m_lt_rxones;
		m_lt_rxones = 0;
		if (ones == 6)
		{
			// a flag
			if (m_lt_rxframe && (m_lt_rxdata.size() >= 5))
				lt_frame_received();
			m_lt_rxframe = true;
			m_lt_rxdata.clear();
			m_lt_rxbits = 0;
			m_lt_rxbyte = 0;
			return;
		}
		if (ones == 5)
			return;   // zero deletion
	}
	if (!m_lt_rxframe)
		return;
	m_lt_rxbyte |= b << m_lt_rxbits;
	if (++m_lt_rxbits == 8)
	{
		if (m_lt_rxdata.size() < 1024)
			m_lt_rxdata.push_back(m_lt_rxbyte);
		m_lt_rxbyte = 0;
		m_lt_rxbits = 0;
	}
}

void hp_lj4_device::lt_frame_received()
{
	u16 crc = 0xffff;
	for (u8 d : m_lt_rxdata)
		crc = lt_crc(crc, d);
	u8 const dst = m_lt_rxdata[0], src = m_lt_rxdata[1], typ = m_lt_rxdata[2];
	LOGMASKED(LOG_SER, "LocalTalk: received %02x %02x %02x (%u bytes)%s\n", dst, src, typ, unsigned(m_lt_rxdata.size() - 2), (crc == 0xf0b8) ? "" : " CRC error");
	if ((crc != 0xf0b8) || !BIT(m_regs[0x33000020], 3))
		return;
	if ((dst != m_lt_addr) && (dst != 0xff))
		return;

	switch (typ)
	{
	case 0x81: // ENQ
	case 0x82: // ACK
		if (dst == m_lt_addr)
		{
			if (m_lt_wait == LT_WAIT_ACK)
			{
				m_lt_got = true;
				lt_event(0x08);   // the address is in use
			}
			else if (typ == 0x81)
			{
				// someone asks for our address: it is ours
				lt_send(std::vector<u8>{ m_lt_addr, m_lt_addr, 0x82 }, false);
				m_lt_reply_timer->adjust(attotime::from_usec(40));
			}
		}
		break;

	case 0x84: // RTS
		if (dst == m_lt_addr)
		{
			lt_send(std::vector<u8>{ src, m_lt_addr, 0x85 }, false);
			m_lt_reply_timer->adjust(attotime::from_usec(40));
		}
		lt_event(0x04);
		break;

	case 0x85: // CTS
		if ((dst == m_lt_addr) && (m_lt_wait == LT_WAIT_CTS) && (src == m_lt_wait_node))
		{
			m_lt_wait = LT_WAIT_NONE;
			m_lt_timer->adjust(attotime::from_usec(40), m_lt_pending.empty() ? 0 : 2);
		}
		break;

	default:
		if (typ < 0x80)
		{
			// a data frame (with its frame check sequence) through DMA channel A
			u32 const mode = m_regs[0x33000000];
			if (!BIT(mode, 28) || !BIT(mode, 29) || !BIT(m_regs[0x32000008], 0))
			{
				LOGMASKED(LOG_SER, "LocalTalk: no buffer (mode %08x, A %08x %08x %08x)\n", mode, m_regs[0x32000000], m_regs[0x32000004], m_regs[0x32000008]);
				lt_event(0x80);
				break;
			}
			for (u8 d : m_lt_rxdata)
			{
				u16 const count = m_regs[0x32000004] & 0xffff;
				if (!count)
					break;
				m_maincpu->space(AS_PROGRAM).write_byte(m_regs[0x32000000], d);
				m_regs[0x32000000]++;
				m_regs[0x32000004] = (m_regs[0x32000004] & ~0xffff) | (count - 1);
			}
			// a good frame: event 90, then the channel stops (source 12); the firmware takes the
			// length from the count left
			lt_event(0x90);
			m_lt_rxend_timer->adjust(attotime::from_usec(20));   // placeholder
		}
		break;
	}
}

// 4ML panel latch (31000000): bits 0-3 the LEDs (Ready, Data, Paper, Error), bits 8-15 and
// 7 a byte for the HD44780 LCD of the 4P/4MP panel the firmware drives as well (bit 7 RS),
// bit 6 starts the transfer; the latch is busy (bit 6 on reads) until it raises source 2.
// The time is a placeholder.
TIMER_CALLBACK_MEMBER(hp_lj4_device::ml_latch_done)
{
	m_ml_busy = false;
	set_irq(2);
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
	if (!m_pavail && !m_ppend)  // not when the next byte has come in meanwhile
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
	if (type() == HP_LJ4ML)
	{
		// 4ML: channel B feeds the LocalTalk engine a whole frame
		if (BIT(mode, 30) && BIT(mode, 31) && BIT(m_regs[0x3200001c], 0) && m_lt_dmaframe.empty() && m_lt_pending.empty() && !m_lt_txdma && !m_lt_timer->enabled())
		{
			u16 const count = m_regs[0x32000018] & 0xffff;
			std::vector<u8> frame;
			for (u16 i = 0; i < count; i++)
				frame.push_back(m_maincpu->space(AS_PROGRAM).read_byte(m_regs[0x32000014] + i));
			m_regs[0x32000014] += count;
			m_regs[0x32000018] &= ~0xffff;
			if (frame.size() < 3)
				frame.resize(3, 0);
			// ENQ and RTS to a node wait for the answer (see lt_sent)
			if (frame[2] == 0x81)
				m_lt_wait = LT_WAIT_ACK;
			else if ((frame[2] == 0x84) && (frame[0] != 0xff))
				m_lt_wait = LT_WAIT_CTS;
			else
				m_lt_wait = LT_WAIT_NONE;
			m_lt_wait_node = frame[0];
			m_lt_addr = frame[1];   // the engine's own address: the source of the frames sent
			m_lt_got = false;
			m_lt_pending.clear();
			if ((frame[2] == 0x84) && (frame.size() > 3))
			{
				// an RTS and the data frame after it
				m_lt_pending.assign(frame.begin() + 3, frame.end());
				frame.resize(3);
			}
			lt_send(frame, true);
		}
		return;
	}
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

// the VFD's character set: 5x7 dots, bit 4 the left column; 20-7e ASCII, a0-fe HP Roman-8
// (the codes the firmware uses for the accented letters of its languages).  The real
// character ROM is not known: the shapes are the usual 5x7 forms, descenders and accented
// capitals are drawn one row shorter (assumed)
static const u8 VFD_FONT[0xe0][7] =
{
	{ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 20 space
	{ 0x04, 0x04, 0x04, 0x04, 0x04, 0x00, 0x04 },   // 21 !
	{ 0x0a, 0x0a, 0x0a, 0x00, 0x00, 0x00, 0x00 },   // 22 "
	{ 0x0a, 0x0a, 0x1f, 0x0a, 0x1f, 0x0a, 0x0a },   // 23 #
	{ 0x04, 0x0f, 0x14, 0x0e, 0x05, 0x1e, 0x04 },   // 24 $
	{ 0x18, 0x19, 0x02, 0x04, 0x08, 0x13, 0x03 },   // 25 %
	{ 0x08, 0x14, 0x14, 0x08, 0x15, 0x12, 0x0d },   // 26 &
	{ 0x06, 0x06, 0x04, 0x08, 0x00, 0x00, 0x00 },   // 27 '
	{ 0x02, 0x04, 0x08, 0x08, 0x08, 0x04, 0x02 },   // 28 (
	{ 0x08, 0x04, 0x02, 0x02, 0x02, 0x04, 0x08 },   // 29 )
	{ 0x04, 0x15, 0x0e, 0x1f, 0x0e, 0x15, 0x04 },   // 2a *
	{ 0x00, 0x04, 0x04, 0x1f, 0x04, 0x04, 0x00 },   // 2b +
	{ 0x00, 0x00, 0x00, 0x06, 0x06, 0x04, 0x08 },   // 2c ,
	{ 0x00, 0x00, 0x00, 0x1f, 0x00, 0x00, 0x00 },   // 2d -
	{ 0x00, 0x00, 0x00, 0x00, 0x00, 0x06, 0x06 },   // 2e .
	{ 0x00, 0x01, 0x02, 0x04, 0x08, 0x10, 0x00 },   // 2f /
	{ 0x0e, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0e },   // 30 0
	{ 0x04, 0x0c, 0x04, 0x04, 0x04, 0x04, 0x0e },   // 31 1
	{ 0x0e, 0x11, 0x01, 0x0e, 0x10, 0x10, 0x1f },   // 32 2
	{ 0x1f, 0x01, 0x02, 0x06, 0x01, 0x11, 0x0e },   // 33 3
	{ 0x02, 0x06, 0x0a, 0x12, 0x1f, 0x02, 0x02 },   // 34 4
	{ 0x1f, 0x10, 0x1e, 0x01, 0x01, 0x11, 0x0e },   // 35 5
	{ 0x07, 0x08, 0x10, 0x1e, 0x11, 0x11, 0x0e },   // 36 6
	{ 0x1f, 0x01, 0x01, 0x02, 0x04, 0x08, 0x10 },   // 37 7
	{ 0x0e, 0x11, 0x11, 0x0e, 0x11, 0x11, 0x0e },   // 38 8
	{ 0x0e, 0x11, 0x11, 0x0f, 0x01, 0x02, 0x1c },   // 39 9
	{ 0x00, 0x00, 0x04, 0x00, 0x04, 0x00, 0x00 },   // 3a :
	{ 0x00, 0x00, 0x04, 0x00, 0x04, 0x04, 0x08 },   // 3b ;
	{ 0x01, 0x02, 0x04, 0x08, 0x04, 0x02, 0x01 },   // 3c <
	{ 0x00, 0x00, 0x1f, 0x00, 0x1f, 0x00, 0x00 },   // 3d =
	{ 0x08, 0x04, 0x02, 0x01, 0x02, 0x04, 0x08 },   // 3e >
	{ 0x0e, 0x11, 0x01, 0x06, 0x04, 0x00, 0x04 },   // 3f ?
	{ 0x0e, 0x11, 0x15, 0x17, 0x16, 0x10, 0x0f },   // 40 @
	{ 0x04, 0x0a, 0x11, 0x11, 0x1f, 0x11, 0x11 },   // 41 A
	{ 0x1e, 0x11, 0x11, 0x1e, 0x11, 0x11, 0x1e },   // 42 B
	{ 0x0e, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0e },   // 43 C
	{ 0x1e, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1e },   // 44 D
	{ 0x1f, 0x10, 0x10, 0x1e, 0x10, 0x10, 0x1f },   // 45 E
	{ 0x1f, 0x10, 0x10, 0x1e, 0x10, 0x10, 0x10 },   // 46 F
	{ 0x0f, 0x11, 0x10, 0x10, 0x13, 0x11, 0x0f },   // 47 G
	{ 0x11, 0x11, 0x11, 0x1f, 0x11, 0x11, 0x11 },   // 48 H
	{ 0x0e, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0e },   // 49 I
	{ 0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0c },   // 4a J
	{ 0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11 },   // 4b K
	{ 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1f },   // 4c L
	{ 0x11, 0x1b, 0x15, 0x15, 0x15, 0x11, 0x11 },   // 4d M
	{ 0x11, 0x11, 0x19, 0x15, 0x13, 0x11, 0x11 },   // 4e N
	{ 0x0e, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0e },   // 4f O
	{ 0x1e, 0x11, 0x11, 0x1e, 0x10, 0x10, 0x10 },   // 50 P
	{ 0x0e, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0d },   // 51 Q
	{ 0x1e, 0x11, 0x11, 0x1e, 0x14, 0x12, 0x11 },   // 52 R
	{ 0x0e, 0x11, 0x10, 0x0e, 0x01, 0x11, 0x0e },   // 53 S
	{ 0x1f, 0x15, 0x04, 0x04, 0x04, 0x04, 0x04 },   // 54 T
	{ 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0e },   // 55 U
	{ 0x11, 0x11, 0x11, 0x11, 0x11, 0x0a, 0x04 },   // 56 V
	{ 0x11, 0x11, 0x11, 0x15, 0x15, 0x15, 0x0a },   // 57 W
	{ 0x11, 0x11, 0x0a, 0x04, 0x0a, 0x11, 0x11 },   // 58 X
	{ 0x11, 0x11, 0x0a, 0x04, 0x04, 0x04, 0x04 },   // 59 Y
	{ 0x1f, 0x01, 0x02, 0x0e, 0x08, 0x10, 0x1f },   // 5a Z
	{ 0x0f, 0x08, 0x08, 0x08, 0x08, 0x08, 0x0f },   // 5b [
	{ 0x00, 0x10, 0x08, 0x04, 0x02, 0x01, 0x00 },   // 5c backslash
	{ 0x0f, 0x01, 0x01, 0x01, 0x01, 0x01, 0x0f },   // 5d ]
	{ 0x04, 0x0a, 0x11, 0x00, 0x00, 0x00, 0x00 },   // 5e ^
	{ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1f },   // 5f _
	{ 0x0c, 0x0c, 0x04, 0x02, 0x00, 0x00, 0x00 },   // 60 `
	{ 0x00, 0x00, 0x0c, 0x02, 0x0e, 0x12, 0x0f },   // 61 a
	{ 0x10, 0x10, 0x16, 0x19, 0x11, 0x19, 0x16 },   // 62 b
	{ 0x00, 0x00, 0x0e, 0x11, 0x10, 0x11, 0x0e },   // 63 c
	{ 0x01, 0x01, 0x0d, 0x13, 0x11, 0x13, 0x0d },   // 64 d
	{ 0x00, 0x00, 0x0e, 0x11, 0x1f, 0x10, 0x0e },   // 65 e
	{ 0x02, 0x05, 0x04, 0x0e, 0x04, 0x04, 0x04 },   // 66 f
	{ 0x00, 0x0e, 0x13, 0x13, 0x0d, 0x01, 0x0e },   // 67 g
	{ 0x10, 0x10, 0x16, 0x19, 0x11, 0x11, 0x11 },   // 68 h
	{ 0x04, 0x00, 0x0c, 0x04, 0x04, 0x04, 0x0e },   // 69 i
	{ 0x02, 0x00, 0x02, 0x02, 0x02, 0x12, 0x0c },   // 6a j
	{ 0x10, 0x10, 0x12, 0x14, 0x18, 0x14, 0x12 },   // 6b k
	{ 0x0c, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0e },   // 6c l
	{ 0x00, 0x00, 0x1a, 0x15, 0x15, 0x15, 0x15 },   // 6d m
	{ 0x00, 0x00, 0x16, 0x19, 0x11, 0x11, 0x11 },   // 6e n
	{ 0x00, 0x00, 0x0e, 0x11, 0x11, 0x11, 0x0e },   // 6f o
	{ 0x00, 0x16, 0x19, 0x19, 0x16, 0x10, 0x10 },   // 70 p
	{ 0x00, 0x0d, 0x13, 0x13, 0x0d, 0x01, 0x01 },   // 71 q
	{ 0x00, 0x00, 0x16, 0x19, 0x10, 0x10, 0x10 },   // 72 r
	{ 0x00, 0x00, 0x0f, 0x10, 0x0e, 0x01, 0x1e },   // 73 s
	{ 0x04, 0x04, 0x1f, 0x04, 0x04, 0x05, 0x02 },   // 74 t
	{ 0x00, 0x00, 0x11, 0x11, 0x11, 0x13, 0x0d },   // 75 u
	{ 0x00, 0x00, 0x11, 0x11, 0x11, 0x0a, 0x04 },   // 76 v
	{ 0x00, 0x00, 0x11, 0x11, 0x15, 0x15, 0x0a },   // 77 w
	{ 0x00, 0x00, 0x11, 0x0a, 0x04, 0x0a, 0x11 },   // 78 x
	{ 0x00, 0x11, 0x11, 0x0f, 0x01, 0x11, 0x0e },   // 79 y
	{ 0x00, 0x00, 0x1f, 0x02, 0x04, 0x08, 0x1f },   // 7a z
	{ 0x02, 0x04, 0x04, 0x08, 0x04, 0x04, 0x02 },   // 7b {
	{ 0x04, 0x04, 0x04, 0x00, 0x04, 0x04, 0x04 },   // 7c |
	{ 0x08, 0x04, 0x04, 0x02, 0x04, 0x04, 0x08 },   // 7d }
	{ 0x08, 0x15, 0x02, 0x00, 0x00, 0x00, 0x00 },   // 7e ~
	{ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 7f
	{ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 80
	{ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 81
	{ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 82
	{ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 83
	{ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 84
	{ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 85
	{ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 86
	{ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 87
	{ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 88
	{ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 89
	{ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 8a
	{ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 8b
	{ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 8c
	{ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 8d
	{ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 8e
	{ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 8f
	{ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 90
	{ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 91
	{ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 92
	{ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 93
	{ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 94
	{ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 95
	{ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 96
	{ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 97
	{ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 98
	{ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 99
	{ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 9a
	{ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 9b
	{ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 9c
	{ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 9d
	{ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 9e
	{ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 9f
	{ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // a0 space
	{ 0x08, 0x04, 0x0a, 0x11, 0x1f, 0x11, 0x11 },   // a1 À
	{ 0x04, 0x04, 0x0a, 0x11, 0x1f, 0x11, 0x11 },   // a2 Â
	{ 0x08, 0x1f, 0x10, 0x1e, 0x10, 0x10, 0x1f },   // a3 È
	{ 0x04, 0x1f, 0x10, 0x1e, 0x10, 0x10, 0x1f },   // a4 Ê
	{ 0x0a, 0x1f, 0x10, 0x1e, 0x10, 0x10, 0x1f },   // a5 Ë
	{ 0x04, 0x0e, 0x04, 0x04, 0x04, 0x04, 0x0e },   // a6 Î
	{ 0x0a, 0x0e, 0x04, 0x04, 0x04, 0x04, 0x0e },   // a7 Ï
	{ 0x02, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00 },   // a8 ´
	{ 0x08, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00 },   // a9 ˋ
	{ 0x04, 0x0a, 0x00, 0x00, 0x00, 0x00, 0x00 },   // aa ˆ
	{ 0x0a, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // ab ¨
	{ 0x09, 0x16, 0x00, 0x00, 0x00, 0x00, 0x00 },   // ac ˜
	{ 0x08, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0e },   // ad Ù
	{ 0x04, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0e },   // ae Û
	{ 0x06, 0x09, 0x1c, 0x08, 0x1c, 0x08, 0x1f },   // af ₤
	{ 0x1f, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // b0 ¯
	{ 0x02, 0x11, 0x11, 0x0a, 0x04, 0x04, 0x04 },   // b1 Ý
	{ 0x02, 0x04, 0x11, 0x0f, 0x01, 0x11, 0x0e },   // b2 ý
	{ 0x0e, 0x1b, 0x1b, 0x0e, 0x00, 0x00, 0x00 },   // b3 °
	{ 0x0e, 0x11, 0x10, 0x11, 0x0e, 0x02, 0x0c },   // b4 Ç
	{ 0x00, 0x0f, 0x18, 0x18, 0x0f, 0x02, 0x06 },   // b5 ç
	{ 0x1f, 0x00, 0x19, 0x1d, 0x17, 0x13, 0x11 },   // b6 Ñ
	{ 0x00, 0x0f, 0x00, 0x0e, 0x09, 0x09, 0x09 },   // b7 ñ
	{ 0x04, 0x04, 0x00, 0x04, 0x04, 0x04, 0x04 },   // b8 ¡
	{ 0x04, 0x00, 0x04, 0x0c, 0x10, 0x11, 0x0e },   // b9 ¿
	{ 0x00, 0x11, 0x0e, 0x0a, 0x0e, 0x11, 0x00 },   // ba ¤
	{ 0x06, 0x0b, 0x09, 0x1c, 0x08, 0x09, 0x1f },   // bb £
	{ 0x1b, 0x1b, 0x0e, 0x1f, 0x04, 0x1f, 0x04 },   // bc ¥
	{ 0x0e, 0x10, 0x0c, 0x12, 0x0c, 0x02, 0x1c },   // bd §
	{ 0x03, 0x05, 0x04, 0x0e, 0x04, 0x14, 0x18 },   // be ƒ
	{ 0x04, 0x04, 0x1f, 0x14, 0x1f, 0x04, 0x04 },   // bf ¢
	{ 0x1f, 0x00, 0x0c, 0x02, 0x0e, 0x12, 0x0f },   // c0 â
	{ 0x1f, 0x00, 0x0e, 0x11, 0x1f, 0x10, 0x0f },   // c1 ê
	{ 0x0e, 0x11, 0x00, 0x0e, 0x11, 0x11, 0x0e },   // c2 ô
	{ 0x0e, 0x11, 0x00, 0x11, 0x11, 0x13, 0x0d },   // c3 û
	{ 0x03, 0x00, 0x0c, 0x02, 0x0e, 0x12, 0x0f },   // c4 á
	{ 0x03, 0x00, 0x0e, 0x11, 0x1f, 0x10, 0x0f },   // c5 é
	{ 0x00, 0x03, 0x00, 0x0e, 0x11, 0x11, 0x0e },   // c6 ó
	{ 0x00, 0x03, 0x00, 0x11, 0x11, 0x13, 0x0d },   // c7 ú
	{ 0x18, 0x00, 0x0c, 0x02, 0x0e, 0x12, 0x0f },   // c8 à
	{ 0x18, 0x00, 0x0e, 0x11, 0x1f, 0x10, 0x0f },   // c9 è
	{ 0x00, 0x18, 0x00, 0x0e, 0x11, 0x11, 0x0e },   // ca ò
	{ 0x00, 0x18, 0x00, 0x11, 0x11, 0x13, 0x0d },   // cb ù
	{ 0x00, 0x11, 0x0c, 0x02, 0x0e, 0x12, 0x0f },   // cc ä
	{ 0x11, 0x00, 0x0e, 0x11, 0x1f, 0x10, 0x0f },   // cd ë
	{ 0x00, 0x11, 0x0e, 0x11, 0x11, 0x11, 0x0e },   // ce ö
	{ 0x00, 0x11, 0x00, 0x11, 0x11, 0x13, 0x0d },   // cf ü
	{ 0x04, 0x00, 0x04, 0x0a, 0x11, 0x1f, 0x11 },   // d0 Å
	{ 0x06, 0x09, 0x06, 0x02, 0x02, 0x02, 0x07 },   // d1 î
	{ 0x0e, 0x13, 0x15, 0x15, 0x15, 0x19, 0x0e },   // d2 Ø
	{ 0x07, 0x0a, 0x12, 0x1f, 0x12, 0x12, 0x13 },   // d3 Æ
	{ 0x06, 0x00, 0x0c, 0x02, 0x0e, 0x12, 0x0f },   // d4 å
	{ 0x03, 0x00, 0x06, 0x02, 0x02, 0x02, 0x07 },   // d5 í
	{ 0x00, 0x00, 0x0e, 0x13, 0x15, 0x19, 0x0e },   // d6 ø
	{ 0x00, 0x00, 0x0f, 0x02, 0x0f, 0x12, 0x0f },   // d7 æ
	{ 0x15, 0x0a, 0x11, 0x11, 0x1f, 0x11, 0x11 },   // d8 Ä
	{ 0x0c, 0x00, 0x06, 0x02, 0x02, 0x02, 0x07 },   // d9 ì
	{ 0x11, 0x0e, 0x11, 0x11, 0x11, 0x11, 0x0e },   // da Ö
	{ 0x11, 0x00, 0x11, 0x11, 0x11, 0x11, 0x0e },   // db Ü
	{ 0x06, 0x00, 0x1e, 0x10, 0x1c, 0x10, 0x1e },   // dc É
	{ 0x05, 0x00, 0x06, 0x02, 0x02, 0x02, 0x07 },   // dd ï
	{ 0x0e, 0x11, 0x1e, 0x11, 0x11, 0x1e, 0x10 },   // de ß
	{ 0x04, 0x0e, 0x11, 0x11, 0x11, 0x11, 0x0e },   // df Ô
	{ 0x02, 0x04, 0x0a, 0x11, 0x1f, 0x11, 0x11 },   // e0 Á
	{ 0x0d, 0x04, 0x0a, 0x11, 0x1f, 0x11, 0x11 },   // e1 Ã
	{ 0x0d, 0x16, 0x0c, 0x02, 0x0e, 0x12, 0x0f },   // e2 ã
	{ 0x1c, 0x12, 0x11, 0x1d, 0x11, 0x12, 0x1c },   // e3 Ð
	{ 0x0a, 0x04, 0x0a, 0x0e, 0x11, 0x11, 0x0e },   // e4 ð
	{ 0x02, 0x0e, 0x04, 0x04, 0x04, 0x04, 0x0e },   // e5 Í
	{ 0x08, 0x0e, 0x04, 0x04, 0x04, 0x04, 0x0e },   // e6 Ì
	{ 0x02, 0x0e, 0x11, 0x11, 0x11, 0x11, 0x0e },   // e7 Ó
	{ 0x08, 0x0e, 0x11, 0x11, 0x11, 0x11, 0x0e },   // e8 Ò
	{ 0x0d, 0x0e, 0x11, 0x11, 0x11, 0x11, 0x0e },   // e9 Õ
	{ 0x0d, 0x16, 0x0e, 0x11, 0x11, 0x11, 0x0e },   // ea õ
	{ 0x0a, 0x0e, 0x10, 0x0e, 0x01, 0x11, 0x0e },   // eb Š
	{ 0x0a, 0x04, 0x0f, 0x10, 0x0e, 0x01, 0x1e },   // ec š
	{ 0x02, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0e },   // ed Ú
	{ 0x0a, 0x11, 0x11, 0x0a, 0x04, 0x04, 0x04 },   // ee Ÿ
	{ 0x09, 0x00, 0x09, 0x09, 0x07, 0x01, 0x0e },   // ef ÿ
	{ 0x10, 0x1e, 0x11, 0x11, 0x1e, 0x10, 0x10 },   // f0 Þ
	{ 0x10, 0x1e, 0x11, 0x11, 0x1e, 0x10, 0x10 },   // f1 þ
	{ 0x00, 0x00, 0x00, 0x00, 0x06, 0x00, 0x00 },   // f2 ·
	{ 0x00, 0x0a, 0x0a, 0x0a, 0x0a, 0x0d, 0x18 },   // f3 µ
	{ 0x0f, 0x1a, 0x1a, 0x0d, 0x02, 0x02, 0x02 },   // f4 ¶
	{ 0x18, 0x08, 0x19, 0x0a, 0x1b, 0x05, 0x0b },   // f5 ¾
	{ 0x00, 0x00, 0x00, 0x1f, 0x00, 0x00, 0x00 },   // f6 —
	{ 0x10, 0x11, 0x12, 0x15, 0x0b, 0x17, 0x01 },   // f7 ¼
	{ 0x10, 0x11, 0x12, 0x17, 0x09, 0x13, 0x04 },   // f8 ½
	{ 0x0e, 0x12, 0x12, 0x0f, 0x00, 0x1f, 0x00 },   // f9 ª
	{ 0x0e, 0x11, 0x11, 0x0e, 0x00, 0x1f, 0x00 },   // fa º
	{ 0x00, 0x05, 0x0a, 0x14, 0x0a, 0x05, 0x00 },   // fb «
	{ 0x00, 0x00, 0x0f, 0x0f, 0x0f, 0x0f, 0x00 },   // fc ■
	{ 0x00, 0x14, 0x0a, 0x05, 0x0a, 0x14, 0x00 },   // fd »
	{ 0x04, 0x04, 0x1f, 0x04, 0x04, 0x00, 0x1f },   // fe ±
	{ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // ff
};

// VFD controller commands as the firmware uses them: 07 and 0f at power on (number of
// digits, brightness, assumed), e0-ef write address, f1/f5/f7 (display on and others,
// assumed), 10-1f and 80-8f per digit (not understood, ignored), fc, a code and five column
// bytes (bit 7 the top row to bit 1 the seventh) define a character: the languages of the
// C2026A SIMM are shown with such characters only (codes 90-9f).  Bit 0 is not shown: the
// SIMM sets it in the character it pads its lines with, and in places of others where
// nothing belongs on a 5x7 display.  20-7f and 90-ff characters
void hp_lj4_device::vfd_w(u8 data)
{
	if (m_vfd_def)
	{
		if (m_vfd_def == 1)
			m_vfd_defcode = data;
		else
			m_vfd_udc[m_vfd_defcode][m_vfd_def - 2] = data;
		if (++m_vfd_def == 7)
		{
			m_vfd_def = 0;
			m_vfd_udef[m_vfd_defcode] = true;
			for (int d = 0; d < 16; d++)
				if (m_vfd_code[d] == m_vfd_defcode)
					vfd_draw(d);
		}
		return;
	}
	if ((data >= 0xe0) && (data <= 0xef))
		m_vfd_addr = data & 0x0f;
	else if (data == 0xfc)
		m_vfd_def = 1;
	else if ((data >= 0x20) && ((data < 0x80) || (data >= 0x90)) && (data < 0xf0))
	{
		m_vfd_code[m_vfd_addr] = data;
		vfd_draw(m_vfd_addr);
		m_vfd_addr = (m_vfd_addr + 1) & 0x0f;
	}
}

void hp_lj4_device::vfd_draw(int digit)
{
	u8 const code = m_vfd_code[digit];
	for (int row = 0; row < 7; row++)
	{
		u8 bits = 0;
		if (m_vfd_udef[code])
		{
			for (int col = 0; col < 5; col++)
				bits |= BIT(m_vfd_udc[code][col], 7 - row) << (4 - col);
		}
		else
		{
			bits = VFD_FONT[code - 0x20][row];
		}
		m_vfd[digit][row] = bits;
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
	// the paper view shows the sheet only (the layouts are drawn for A4, other sizes are
	// stretched to it)
	m_paper_screen->set_visible_area(0, m_page_w / 8 - 1, 0, m_page_h / 8 - 1);
	m_srx_full = false;
	m_srx_overrun = false;
	m_stx_full = false;
	m_dma_hold = false;
	m_ppend = false;
	m_srx_head = m_srx_wait = 0;
	ser_config();
	m_txd_cb(1);
	m_dtr_cb(1);
	for (int slot = 0; slot < 8; slot++)
	{
		m_simm_bank[slot] = 0x00ff0000;
		simm_map(slot);
	}
	m_pavail = false;
	m_pbusy = false;
	m_pack = false;
	m_pack_wait = false;
	m_plines = 0x1000;  // BUSY until the firmware sets the lines (assumed)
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
// The SIMMs are slot devices (bus/hp_simm): RAM of 4 and 8 MB, the
// PostScript SIMM, font SIMMs.  Slots 4 and 5 are the banks of the first socket,
// 6 and 7 of the second and so on.

u8 hp_lj4_device::simm_pd(int slot, int n) const
{
	return m_sockets[slot >> 1] ? m_sockets[slot >> 1]->pd(slot & 1, n) : 0xf;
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
	hp_simm_slot_device *const socket = m_sockets[slot >> 1].target();
	int const bank = slot & 1;
	u32 *const mem = socket ? socket->bank_base(bank) : nullptr;
	u32 const size = socket ? socket->bank_size(bank) : 0;
	if (!mem || !size)
		return;
	if (!socket->rom() && (((data >> 16) & 0xff) != 0xff))
	{
		m_simm_mapsize[slot] = size;
		space.install_ram(base, base + size - 1, 0, i960_cpu_device::BURST, mem);
		m_simm_mapped[slot] = base;
	}
	else if (socket->rom() && (m_lj4 ? (((data >> 16) & 0xff) != 0xff) : BIT(data, 27)))   // LaserJet 4: no ROM bit, timing as for RAM
	{
		m_simm_mapsize[slot] = size;
		space.install_rom(base, base + size - 1, 0, i960_cpu_device::BURST, mem);
		m_simm_mapped[slot] = base;
	}
	if (m_simm_mapped[slot])
		LOGMASKED(LOG_SIMM, "SIMM slot %d at %08x\n", slot + 4, base);
}

// the custom chip (placeholder: returns what was written and logs every access)
// 4ML (1TZ6): some registers have their bits in other places than on the LaserJet 4; they
// are moved to the LaserJet 4 places here:
// - timer, engine command and status, engine outputs and inputs, engine ready latch: the
//   LaserJet 4 bits 16-31 are bits 0-15
// - 33000000, the DMA modes of the two channels: LaserJet 4 bits 28-31 are bits 4-7
static int ml_shift(offs_t addr)
{
	switch (addr)
	{
	case 0x34000080: case 0x340000c0: case 0x34000100: case 0x340001c0:
		return 16;
	case 0x33000000:
		return 24;
	default:
		return 0;
	}
}

u32 hp_lj4_device::regs_r(offs_t offset, u32 mem_mask)
{
	int const shift = (type() == HP_LJ4ML) ? ml_shift(0x30000000 + offset * 4) : 0;
	return regs_r_main(offset, mem_mask << shift) >> shift;
}

void hp_lj4_device::regs_w(offs_t offset, u32 data, u32 mem_mask)
{
	int const shift = (type() == HP_LJ4ML) ? ml_shift(0x30000000 + offset * 4) : 0;
	regs_w_main(offset, data << shift, mem_mask << shift);
}

u32 hp_lj4_device::regs_r_main(offs_t offset, u32 mem_mask)
{
	offs_t const addr = 0x30000000 + offset * 4;
	if (type() == HP_LJ4ML)
	{
		switch (addr)
		{
		case 0x31000000:
			// bit 6: the panel latch is still busy (see ml_latch_done)
			return (m_regs[addr] & ~0x40U) | (m_ml_busy ? 0x40 : 0);
		case 0x31000008:
			// keys: bit 15 scan valid, bits 7-14 the keys of the LCD panel the firmware also
			// knows (4P/4MP); the 4ML's button is bit 8
			return 0x8000 | (BIT(m_keys->read(), 0) << 8);
		case 0x31000014:
			// bit 30: model strap, set selects the 4ML/4MP path of the firmware (PostScript
			// ROM, LED panel, 111 us timer steps); clear runs the 4P path
			return m_regs[addr] | (1U << 30);
		case 0x3100001c:
			// bit 4: EEPROM data out
			return (m_regs[addr] & ~0x10U) | (m_eeprom->do_read() << 4);
		case 0x31000028:
			// bits 10-13 (and 26-29): a measurement the firmware averages over 16 samples at
			// power on to select timing tables for 31000020/31000024 (placeholder: 8)
			return (8U << 10) | (8U << 26);
		case 0x3300000c:
			// bit 1: a byte from the computer waits (with source 8); other bits IEEE 1284
			return (m_regs[addr] & ~2U) | (m_pavail ? 2 : 0);
		case 0x33000028:
			// bits 0-7: LocalTalk event code (source 14)
			return (m_regs[addr] & ~0xffU) | m_lt_event;
		case 0x3300002c:
		{
			// bits 8-15: LocalTalk controller status, read clears (see lt_sent)
			u8 const status = m_lt_status;
			if (!machine().side_effects_disabled() && ACCESSING_BITS_8_15)
				m_lt_status = 0;
			return (m_regs[addr] & ~0xff00U) | (u32(status) << 8);
		}
		default:
			// 37000000 bits 0-11: memory board slots of the 4P family (2 bits size, 2 bits
			// speed each); all ones as no board is fitted (the firmware's memory table for
			// the 4ML is fixed anyway)
			if ((addr & 0xfffff000) == 0x37000000)
				return 0xffff;
			break;
		}
	}
	if (addr == 0x34000240)
		return m_irq_pending;
	if (addr == 0x34000200)
		return m_irq_enable;
	if ((addr & 0xfffff000) == 0x37000000)
	{
		// bits 8-15 and 24-31: SIMM presence detect (see simm_pd)
		// bit 16: no MIO card; bit 17: EEPROM data out (LaserJet 4: bits 0 and 1)
		u32 pd = 0;
		for (int slot = 0; slot < 8; slot++)
		{
			if (BIT(addr, 9) == (slot & 1))
				pd |= u32(simm_pd(slot, (addr & 0x1ff) / 0x44)) << SIMM_PD_SHIFT[slot];
		}
		if (m_lj4)
			return pd | (1U << 0) | (m_eeprom->do_read() << 1);
		return pd | (1U << 16) | (m_eeprom->do_read() << 17);
	}
	if (addr == 0x34000100)
	{
		if (m_lj4)   // LaserJet 4: the firmware waits for input 2 (bit 18) before it starts a page
			return (m_regs[addr] & ~0x7f0000) | (1U << 16) | (1U << 17) | (m_eng_busy ? 0 : (1U << 18));
		u32 data = (m_regs[addr] & ~0x7f0000) | (1U << 16) | (1U << 17) | (m_eng_ready ? (1U << 20) : 0);
		if (type() == HP_LJ4ML)
		{
			// 4ML: input 2 as on the LaserJet 4 (the firmware waits for it before it starts a
			// page), the engine ready latch is input bit 26 (bit 10 as read)
			data |= m_eng_busy ? 0 : (1U << 18);
			data = (data & ~(1U << 26)) | (BIT(m_regs[0x340001c0], 16) << 26);
		}
		return data;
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
			{
				// BUSY held by bit 12: every byte still gets its /ACK pulse
				// (Centronics / IEEE 1284 compatible, nACKNLG on pin 10, per
				// the HP service manuals); it is given here when the firmware
				// lets go of BUSY. Moment and pulse length are assumed. Hosts
				// that wait for /ACK alone hung without it.
				m_pbusy = false;
				m_pack_wait = true;
			}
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

void hp_lj4_device::regs_w_main(offs_t offset, u32 data, u32 mem_mask)
{
	offs_t const addr = 0x30000000 + offset * 4;
	if (addr == 0x34000180)
		LOGMASKED(LOG_POST, "%08x: POST %08x\n", m_maincpu->pc(), data);
	else if (addr == 0x340000c0)
	{
		m_eng_cmd = data >> 24;
		m_eng_timer->adjust(attotime::from_usec(500));   // placeholder: time for both bytes
	}
	else if ((type() == HP_LJ4ML) && (addr == 0x31000000))
	{
		COMBINE_DATA(&m_regs[addr]);
		LOGMASKED(LOG_PANEL, "%08x: panel %04x\n", m_maincpu->pc(), m_regs[addr] & 0xffff);
		for (int i = 0; i < 4; i++)
			m_ml_leds[i] = BIT(m_regs[addr], i);
		if (BIT(m_regs[addr], 6))
		{
			m_ml_busy = true;
			m_ml_timer->adjust(attotime::from_usec(50));   // placeholder
		}
		return;
	}
	else if ((type() == HP_LJ4ML) && (addr == 0x33000028) && ACCESSING_BITS_0_7)
	{
		// LocalTalk: written with the node address chosen (not the address sent)
		LOGMASKED(LOG_SER, "%08x: LocalTalk 33000028 %02x\n", m_maincpu->pc(), data & 0xff);
	}
	else if ((type() == HP_LJ4ML) && (addr == 0x3100001c))
	{
		// 4ML EEPROM: bit 2 chip select, bit 1 data in, bit 0 clock (assumed from the
		// LaserJet 4 order; the firmware reads data out in bit 4)
		COMBINE_DATA(&m_regs[addr]);
		m_eeprom->cs_write(BIT(m_regs[addr], 2));
		m_eeprom->di_write(BIT(m_regs[addr], 1));
		m_eeprom->clk_write(BIT(m_regs[addr], 0));
		return;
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
		LOGMASKED(LOG_REGS, "%08x: irq vector %d = %08x\n", m_maincpu->pc(), (addr - 0x34000300) >> 2, data);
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
			// LaserJet 4: 208 us per step (the firmware's own conversion); 4ML: 111 us (its
			// firmware counts 111 us with the model strap 31000014 bit 30 set, 131 us without)
			u32 const unit = (type() == HP_LJ4ML) ? 111 : 208;
			attotime const period = attotime::from_usec(unit * std::max<u32>((data >> 16) & 0xff, 1));
			m_tick_timer->adjust(period, 0, period);
		}
	}
	else if (addr == 0x34000404)
	{
		LOGMASKED(LOG_PANEL, "%08x: panel %02x\n", m_maincpu->pc(), data >> 24);
		vfd_w(data >> 24);
		m_panel_timer->adjust(attotime::from_usec(10));   // placeholder: time to send a byte
	}
	else if ((addr >= 0x30400000) && (addr <= 0x30b00000) && !(addr & 0xfffff))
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
		if (m_pack_wait && !BIT(m_plines, 12))
		{
			m_pack_wait = false;
			m_pack = true;
			m_ack_timer->adjust(attotime::from_usec(2));
		}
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
		if ((type() == HP_LJ4ML) && BIT(m_regs[addr], 26))
		{
			// 4ML: a pulse on bit 26 (bit 10 as written) clears the engine ready latch
			m_regs[0x340001c0] &= ~(1U << 16);
			m_regs[addr] &= ~(1U << 26);
		}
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

// 4ML: the bank registers put the PostScript ROM at 0ee00000 (30100000 = 0080ee38) and
// the 4 MB DRAM in four 1 MB banks at 00e00000, 00f00000 (30200000/30300000) and, as the
// firmware's memory table for this model says, 01000000 and 01100000 (slots 4 and 5);
// the mapping is fixed here
void hp_lj4ml_device::ml_map(address_map &map)
{
	mem_map(map);
	map(0x01000000, 0x011fffff).ram().flags(i960_cpu_device::BURST);
	map(0x0ee00000, 0x0f1fffff).rom().region("ps", 0).flags(i960_cpu_device::BURST);
}

void hp_lj4_device::common_config(machine_config &config)
{
	EEPROM_93C56_16BIT(config, m_eeprom);

	PDF_PRINTER(config, m_printout);

	screen_device &paper(SCREEN(config, "paper"));
	// 60 Hz: the paper may be the machine's first screen, whose frames MAME throttles; at
	// 10 Hz each frame is beyond MAME's resync limit and the whole machine runs unthrottled
	paper.set_refresh_hz(60);
	paper.set_vblank_time(ATTOSECONDS_IN_USEC(0));
	paper.set_size(VIEW_W, VIEW_H);
	paper.set_visarea_full();
	paper.set_screen_update(FUNC(hp_lj4_device::paper_update));
}

// The views with the computer's screen name it as screen 0; the index of the
// computer's first screen is filled in here (see machine/printer_host_layout.h).
void hp_lj4_device::device_config_complete()
{
	m_layout.complete(*this);
}

void hp_lj4_device::device_add_mconfig(machine_config &config)
{
	I80960KA(config, m_maincpu, 40'000'000 / 2);
	m_maincpu->set_addrmap(AS_PROGRAM, &hp_lj4_device::mem_map);
	common_config(config);
	m_layout.set(layout_hplj4);   // device_config_complete fills in the computer's screen
	config.set_default_layout(m_layout.layout());

	// four 72 pin SIMM sockets
	for (auto &socket : m_sockets)
		HP_SIMM_SLOT(config, socket, hp_lj4_simms, nullptr);
}

void hp_lj4ml_device::device_add_mconfig(machine_config &config)
{
	// 22.7692 MHz to the custom chip, which clocks the CPU (half assumed)
	I80960KA(config, m_maincpu, 22'769'200 / 2);
	m_maincpu->set_addrmap(AS_PROGRAM, &hp_lj4ml_device::ml_map);
	common_config(config);
	m_layout.set(layout_hplj4ml);
	config.set_default_layout(m_layout.layout());
}

void hp_lj4plus_device::device_add_mconfig(machine_config &config)
{
	I80960KB(config, m_maincpu, 49'867'000 / 2);
	m_maincpu->set_addrmap(AS_PROGRAM, &hp_lj4plus_device::mem_map);
	common_config(config);
	m_layout.set(layout_hplj4);   // same panel as the LaserJet 4
	config.set_default_layout(m_layout.layout());

	// four 72 pin SIMM sockets
	for (auto &socket : m_sockets)
		HP_SIMM_SLOT(config, socket, hp_lj4plus_simms, nullptr);
}

void hp_lj4mp_device::device_add_mconfig(machine_config &config)
{
	hp_lj4plus_device::device_add_mconfig(config);

	// the 4M Plus comes with a 4 MB RAM SIMM (6 MB) and the PostScript SIMM
	m_sockets[0]->set_default_option("ram4m");
	m_sockets[1]->set_default_option("c3129");
}

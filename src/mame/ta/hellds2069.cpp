// license:BSD-3-Clause
// copyright-holders:Robert Flossmann
/***************************************************************************

    Hell DS 2069

    Editing terminal for the Digiset phototypesetting systems of
    Dr.-Ing. Rudolf Hell GmbH, Kiel, first half of the 1980s.  It works
    online as a terminal or stand-alone from two 5.25" drives, and also ran
    CP/M 2.2.  The bus, monitor ROM and floppy controller are close relatives
    of the Triumph-Adler alphatronic P2 (see alphatpx.cpp); the video,
    keyboard, RAM and V.24 boards are Hell's own.

    Written from the Hell drawings "DS 2069/2 Zeichnungsunterlagen", the
    ROMs and the disk images; board names below are those of the drawings.

    CPU-8085-3      8085A-2, 8 MHz crystal, three 2716, 1K static RAM
    128K-RAM-DYN    two banks of 64K, bank register at I/O 60h
    BC-TIMING       CRT5027, 32 MHz oscillator, control register at I/O 7Ch
    BC-VIDEO 2      2K characters and 2K attributes, 80x24
    BC-LZG          32K loadable character generator, 1024 characters 16x16
    MIN-FLOPPY-CON  FD1791, I/O 50h-54h
    TASA            keyboard interface, I/O 42h and 44h
    TAST            keyboard, 8039 with two 2716
    V24-INTERFACE   two 2661-3 USARTs, two 2653 polynomial generators,
                    8253 and 8259, I/O C0h-DFh

    There is no character ROM.  The monitor runs with whatever is in the
    character generator RAM, so its messages are unreadable until software
    has loaded a font.  Type B and Return at the monitor prompt to boot from
    the first drive.  The SIPRO disk loads its own font; under CP/M the
    program LF loads ASCII.SRI, after which the whole screen is readable.

    TODO:
    - 2653 polynomial generators, CRT step scan and brightness control
    - parallel interface board
    - third V.24 port on the SID and SOD pins of the 8085
    - card reader input of the keyboard
    - beeper frequency is a guess

***************************************************************************/

#include "emu.h"

#include "bus/rs232/rs232.h"
#include "cpu/i8085/i8085.h"
#include "cpu/mcs48/mcs48.h"
#include "imagedev/floppy.h"
#include "machine/input_merger.h"
#include "machine/pic8259.h"
#include "machine/pit8253.h"
#include "machine/scn_pci.h"
#include "machine/wd_fdc.h"
#include "sound/beep.h"
#include "video/tms9927.h"

#include "screen.h"
#include "softlist_dev.h"
#include "speaker.h"

#include "formats/hxchfe_dsk.h"


namespace {

class hellds2069_state : public driver_device
{
public:
	hellds2069_state(const machine_config &mconfig, device_type type, const char *tag) :
		driver_device(mconfig, type, tag),
		m_maincpu(*this, "maincpu"),
		m_kbdcpu(*this, "kbdcpu"),
		m_crtc(*this, "crtc"),
		m_fdc(*this, "fdc"),
		m_floppy(*this, "fdc:%u", 0U),
		m_beep(*this, "beeper"),
		m_rom(*this, "maincpu"),
		m_keys(*this, "COL.%u", 0U),
		m_leds(*this, "led%u", 1U)
	{ }

	void hellds2069(machine_config &config) ATTR_COLD;

protected:
	virtual void machine_start() override ATTR_COLD;
	virtual void machine_reset() override ATTR_COLD;

private:
	required_device<i8085a_cpu_device> m_maincpu;
	required_device<i8039_device> m_kbdcpu;
	required_device<crt5027_device> m_crtc;
	required_device<fd1791_device> m_fdc;
	required_device_array<floppy_connector, 2> m_floppy;
	required_device<beep_device> m_beep;
	required_region_ptr<u8> m_rom;
	required_ioport_array<16> m_keys;
	output_finder<7> m_leds;

	std::unique_ptr<u8[]> m_ram;    // 2 x 64K
	std::unique_ptr<u8[]> m_font;   // 32K
	u8 m_sram[0x400];
	u8 m_vram[0x1000];

	floppy_image_device *m_curfloppy;
	u8 m_bank;
	u8 m_vctrl;
	u8 m_vmode;
	u8 m_fdc_ctrl;
	bool m_vsync;
	u8 m_blink;
	u8 m_kbd_data;
	bool m_kbd_full;
	u8 m_kbd_ctrl;
	u8 m_kbd_p1, m_kbd_p2;
	bool m_bell;

	void mem_map(address_map &map) ATTR_COLD;
	void io_map(address_map &map) ATTR_COLD;
	void kbd_map(address_map &map) ATTR_COLD;

	bool ram_enabled(offs_t offset) const;
	offs_t ram_address(offs_t offset) const;
	static offs_t vram_address(offs_t offset);
	offs_t font_address(offs_t offset) const;
	u8 mem_r(offs_t offset);
	void mem_w(offs_t offset, u8 data);
	void bank_w(u8 data);

	u32 screen_update(screen_device &screen, bitmap_rgb32 &bitmap, const rectangle &cliprect);
	void vsync_w(int state);
	void vctrl_w(u8 data);
	void update_vsync_irq();

	u8 fdc_r(offs_t offset);
	void fdc_w(offs_t offset, u8 data);
	u8 fdc_status_r();
	void fdc_control_w(u8 data);

	u8 kbd_data_r();
	void kbd_leds_w(u8 data);
	void kbd_control_w(u8 data);
	void kbd_bus_w(u8 data);
	u8 kbd_p1_r();
	void kbd_p1_w(u8 data);
	void kbd_p2_w(u8 data);
	int kbd_t0_r();
	void update_beeper();
};


//**************************************************************************
//  MEMORY
//**************************************************************************

// Bank register, cleared by reset:
// 7  0 = RAM at 4000-FFFF        4  its bank
// 6  1 = RAM at 2000-3FFF        3  its bank
// 5  1 = RAM at 0000-1FFF        2  its bank
// 1  1 = RAM board off           0  1 = monitor ROM and its RAM off

bool hellds2069_state::ram_enabled(offs_t offset) const
{
	if (BIT(m_bank, 1))
		return false;
	if (offset & 0xc000)
		return !BIT(m_bank, 7);
	return BIT(m_bank, BIT(offset, 13) ? 6 : 5);
}

offs_t hellds2069_state::ram_address(offs_t offset) const
{
	int const bank = (offset & 0xc000) ? BIT(m_bank, 4) : BIT(offset, 13) ? BIT(m_bank, 3) : BIT(m_bank, 2);
	return (bank << 16) | offset;
}

// Rows are 128 bytes apart for the CPU.  Columns 64-79 are folded into the
// part of the 2K that rows 24-31 would use, so address lines 4 and 5 are
// not decoded there.
offs_t hellds2069_state::vram_address(offs_t offset)
{
	if (BIT(offset, 6))
		return (BIT(offset, 12) << 11) | 0x600 | (BIT(offset, 7, 3) << 6) | (BIT(offset, 10, 2) << 4) | (offset & 0x0f);
	else
		return (BIT(offset, 12) << 11) | (BIT(offset, 7, 5) << 6) | (offset & 0x3f);
}

// 16 lines of two bytes per character, left half at the even address
offs_t hellds2069_state::font_address(offs_t offset) const
{
	return (BIT(m_vctrl, 2, 2) << 13) | (offset & 0x1fff);
}

u8 hellds2069_state::mem_r(offs_t offset)
{
	if (offset < 0x2000 && !BIT(m_bank, 0))
	{
		if (offset < 0x1800)
			return m_rom[offset];
		if (offset < 0x1c00)
			return m_sram[offset & 0x3ff];
	}
	else if ((offset & 0xe000) == 0x2000)
	{
		if (BIT(m_vctrl, 1))
			return m_font[font_address(offset)];
		if (BIT(m_vctrl, 0))
		{
			if ((offset & 0xff0) == 0xf50)
				return m_crtc->read(offset & 0x0f);
			return m_vram[vram_address(offset & 0x1fff)];
		}
	}

	return ram_enabled(offset) ? m_ram[ram_address(offset)] : 0xff;
}

void hellds2069_state::mem_w(offs_t offset, u8 data)
{
	if (ram_enabled(offset))
		m_ram[ram_address(offset)] = data;

	if ((offset & 0xfc00) == 0x1800 && !BIT(m_bank, 0))
	{
		m_sram[offset & 0x3ff] = data;
	}
	else if ((offset & 0xe000) == 0x2000)
	{
		if (BIT(m_vctrl, 1))
			m_font[font_address(offset)] = data;
		if (BIT(m_vctrl, 0))
		{
			m_vram[vram_address(offset & 0x1fff)] = data;
			if ((offset & 0xff0) == 0xf50)
				m_crtc->write(offset & 0x0f, data);
			else if ((offset & 0xff0) == 0xf60)
				m_vmode = data; // bit 5 inverts the screen, bit 4 stops the step scan
		}
	}
}

void hellds2069_state::bank_w(u8 data)
{
	m_bank = data;
}

void hellds2069_state::mem_map(address_map &map)
{
	map(0x0000, 0xffff).rw(FUNC(hellds2069_state::mem_r), FUNC(hellds2069_state::mem_w));
}

void hellds2069_state::io_map(address_map &map)
{
	map.unmap_value_high();
	map(0x42, 0x43).rw(FUNC(hellds2069_state::kbd_data_r), FUNC(hellds2069_state::kbd_leds_w));
	map(0x44, 0x45).w(FUNC(hellds2069_state::kbd_control_w));
	map(0x50, 0x53).rw(FUNC(hellds2069_state::fdc_r), FUNC(hellds2069_state::fdc_w));
	map(0x54, 0x57).rw(FUNC(hellds2069_state::fdc_status_r), FUNC(hellds2069_state::fdc_control_w));
	map(0x60, 0x67).w(FUNC(hellds2069_state::bank_w));
	map(0x7c, 0x7f).w(FUNC(hellds2069_state::vctrl_w));
	map(0xc0, 0xc3).rw("usart1", FUNC(scn2661c_device::read), FUNC(scn2661c_device::write));
	map(0xc8, 0xcb).rw("usart2", FUNC(scn2661c_device::read), FUNC(scn2661c_device::write));
	map(0xd0, 0xd1).mirror(0x0a).rw("pic", FUNC(pic8259_device::read), FUNC(pic8259_device::write));
	map(0xd4, 0xd7).mirror(0x08).rw("pit", FUNC(pit8253_device::read), FUNC(pit8253_device::write));
}


//**************************************************************************
//  VIDEO
//**************************************************************************

// Control register: 0 = video RAM at 2000-3FFF, 1 = character generator there,
// 2-3 = quarter of the character generator, 5 = blank, 6 = no vertical interrupt

void hellds2069_state::vctrl_w(u8 data)
{
	m_vctrl = data;
	update_vsync_irq();
}

void hellds2069_state::vsync_w(int state)
{
	m_vsync = state;
	if (state)
		m_blink++;
	update_vsync_irq();
}

void hellds2069_state::update_vsync_irq()
{
	// The drawing shows RST 5.5 only.  The monitor waits for RST 6.5, and
	// SIPRO unmasks either of them, so both must be wired on the backplane.
	int const state = (m_vsync && !BIT(m_vctrl, 6)) ? ASSERT_LINE : CLEAR_LINE;
	m_maincpu->set_input_line(I8085_RST55_LINE, state);
	m_maincpu->set_input_line(I8085_RST65_LINE, state);
}

// Attributes: 7 = inverse, 6 = grey, 5 = blink, 4 = underline, 3 = dark (not
// strapped), 2 = hide character, 1-0 = quarter of the character generator

u32 hellds2069_state::screen_update(screen_device &screen, bitmap_rgb32 &bitmap, const rectangle &cliprect)
{
	static constexpr rgb_t BLACK(0, 0, 0), GREEN(0x30, 0xff, 0x40), GREY(0x1c, 0x96, 0x26);

	if (BIT(m_vctrl, 5))
	{
		bitmap.fill(BLACK, cliprect);
		return 0;
	}

	int const start = m_crtc->upscroll_offset();
	rectangle cursor;
	bool const cursor_on = m_crtc->cursor_bounds(cursor);

	for (int y = cliprect.top(); y <= cliprect.bottom(); y++)
	{
		int const row = (start + (y >> 4)) % 24;
		int const line = y & 15;
		for (int col = cliprect.left() >> 4; col <= cliprect.right() >> 4; col++)
		{
			offs_t const addr = vram_address((row << 7) | col);
			u8 const attr = m_vram[addr];
			offs_t const font = (BIT(attr, 0, 2) << 13) | (m_vram[0x800 | addr] << 5) | (line << 1);

			u16 data = BIT(attr, 2) ? 0 : (m_font[font] << 8) | m_font[font | 1];
			bool invert = BIT(attr, 7) ^ BIT(m_vmode, 5);
			if (BIT(attr, 4) && line == 15)
				invert = !invert;
			if ((BIT(attr, 5) && BIT(m_blink, 5)) || (cursor_on && cursor.contains(col << 4, y)))
				invert = !invert;
			if (invert)
				data = ~data;

			rgb_t const fg = BIT(attr, 6) ? GREY : GREEN;
			for (int x = 0; x < 16; x++)
				if (cliprect.contains((col << 4) + x, y))
					bitmap.pix(y, (col << 4) + x) = BIT(data, 15 - x) ? fg : BLACK;
		}
	}

	return 0;
}


//**************************************************************************
//  FLOPPY
//**************************************************************************

// the FD1791 has an inverted data bus, and so does the backplane
u8 hellds2069_state::fdc_r(offs_t offset)
{
	return m_fdc->read(offset) ^ 0xff;
}

void hellds2069_state::fdc_w(offs_t offset, u8 data)
{
	m_fdc->write(offset, data ^ 0xff);
}

u8 hellds2069_state::fdc_status_r()
{
	u8 data = 0x08; // spare input, open
	data |= m_fdc->drq_r() ? 0x80 : 0;
	data |= (m_fdc->intrq_r() && !BIT(m_fdc_ctrl, 1)) ? 0x40 : 0;
	data |= m_fdc->hld_r() ? 0x20 : 0x01;
	data |= (!m_curfloppy || m_curfloppy->ready_r()) ? 0x04 : 0;
	data |= (m_curfloppy && m_curfloppy->wpt_r()) ? 0x02 : 0;
	return data;
}

// 7-5 = drive select (active low), 4 = motor off, 2 = side 0, 1 = interrupt off, 0 = reset
void hellds2069_state::fdc_control_w(u8 data)
{
	m_fdc_ctrl = data;

	floppy_image_device *floppy = nullptr;
	if (!BIT(data, 7))
		floppy = m_floppy[0]->get_device();
	else if (!BIT(data, 6))
		floppy = m_floppy[1]->get_device();

	if (floppy != m_curfloppy)
	{
		m_fdc->set_floppy(floppy);
		m_curfloppy = floppy;
	}

	for (auto &conn : m_floppy)
		if (conn->get_device())
			conn->get_device()->mon_w(BIT(data, 4));

	if (floppy)
		floppy->ss_w(!BIT(data, 2));

	m_fdc->mr_w(!BIT(data, 0));
}

static void hellds2069_floppies(device_slot_interface &device)
{
	device.option_add("525dd", FLOPPY_525_DD); // BASF 6106/6108 class, 40 tracks, two sides
}

static void hellds2069_formats(format_registration &fr)
{
	fr.add_mfm_containers();
	fr.add(FLOPPY_HFE_FORMAT);
}


//**************************************************************************
//  KEYBOARD
//**************************************************************************

u8 hellds2069_state::kbd_data_r()
{
	return m_kbd_data;
}

void hellds2069_state::kbd_leds_w(u8 data)
{
	// 7 = EINF, 6 = EXT, 5 = SPSC, 4 = ANR, 3 = ANL, 2 = AUTO, 1 = BAB, 0 = beeper
	for (int i = 0; i < 7; i++)
		m_leds[i] = BIT(data, 7 - i);
	m_bell = BIT(data, 0);
	update_beeper();
}

void hellds2069_state::kbd_control_w(u8 data)
{
	// 5 = reset, 4 = keyboard lock, 0 = acknowledge; each of them empties the 8212
	m_kbd_ctrl = data;
	m_kbdcpu->set_input_line(INPUT_LINE_RESET, BIT(data, 5) ? ASSERT_LINE : CLEAR_LINE);
	if (data & 0x31)
	{
		m_kbd_full = false;
		m_maincpu->set_input_line(I8085_RST75_LINE, CLEAR_LINE);
	}
}

void hellds2069_state::kbd_bus_w(u8 data)
{
	// The MCS-48 core also calls this with FF on reset, where the real chip
	// gives no write strobe.  FF is not among the codes the keyboard sends.
	if (!(m_kbd_ctrl & 0x31) && data != 0xff)
	{
		m_kbd_data = data;
		m_kbd_full = true;
		m_maincpu->set_input_line(I8085_RST75_LINE, ASSERT_LINE);
	}
}

u8 hellds2069_state::kbd_p1_r()
{
	u8 data = 0xff;
	if (BIT(m_kbd_ctrl, 4))
		data &= ~0x04;
	if (m_kbd_full)
		data &= ~0x08;
	if (m_kbd_ctrl & 0x31)
		data &= ~0x10;
	return data;
}

void hellds2069_state::kbd_p1_w(u8 data)
{
	m_kbd_p1 = data;
	update_beeper();
}

void hellds2069_state::kbd_p2_w(u8 data)
{
	m_kbd_p2 = data;
}

int hellds2069_state::kbd_t0_r()
{
	// low nibble selects the column, high nibble the row, 0 = key pressed
	return !BIT(m_keys[m_kbd_p2 & 0x0f]->read(), m_kbd_p2 >> 4);
}

void hellds2069_state::update_beeper()
{
	m_beep->set_state(m_bell || !BIT(m_kbd_p1, 6));
}

void hellds2069_state::kbd_map(address_map &map)
{
	map(0x000, 0xfff).rom().region("kbdcpu", 0);
}

// MOS: meaning of the key in the monitor and CP/M where it differs from the keycap
static INPUT_PORTS_START( hellds2069 )

	PORT_START("COL.0")
	PORT_BIT(0x001, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("Space") PORT_CODE(KEYCODE_SPACE) PORT_CHAR(' ')
	PORT_BIT(0x002, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("F") PORT_CODE(KEYCODE_F) PORT_CHAR('f') PORT_CHAR('F')
	PORT_BIT(0x004, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("K") PORT_CODE(KEYCODE_K) PORT_CHAR('k') PORT_CHAR('K')
	PORT_BIT(0x008, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("Top 1  >")
	PORT_BIT(0x010, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("Left Bracket Symbol")
	PORT_BIT(0x020, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("Box 10")
	PORT_BIT(0x040, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("Tab Right")
	PORT_BIT(0x080, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("AUSL")
	PORT_BIT(0x100, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("8 Pt  S3")
	PORT_BIT(0x200, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("Left") PORT_CODE(KEYCODE_LEFT)

	PORT_START("COL.1")
	PORT_BIT(0x001, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME(u8"«  »") PORT_CODE(KEYCODE_BACKSLASH2) PORT_CHAR('<') PORT_CHAR('>')
	PORT_BIT(0x002, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("V") PORT_CODE(KEYCODE_V) PORT_CHAR('v') PORT_CHAR('V')
	PORT_BIT(0x004, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME(",  ?") PORT_CODE(KEYCODE_COMMA) PORT_CHAR(',') PORT_CHAR('?')
	PORT_BIT(0x008, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("Top 2  <")
	PORT_BIT(0x020, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("[GT]")
	PORT_BIT(0x040, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("SEITE")
	PORT_BIT(0x080, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("Play Left")
	PORT_BIT(0x100, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("10 Pt  S5")
	PORT_BIT(0x200, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("WORT Left")

	PORT_START("COL.2")
	PORT_BIT(0x001, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("1  ;") PORT_CODE(KEYCODE_1) PORT_CHAR('1') PORT_CHAR(';')
	PORT_BIT(0x002, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("5  &") PORT_CODE(KEYCODE_5) PORT_CHAR('5') PORT_CHAR('&')
	PORT_BIT(0x004, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("9  `") PORT_CODE(KEYCODE_9) PORT_CHAR('9') PORT_CHAR('`')
	PORT_BIT(0x008, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME(u8"Top 3  °")
	PORT_BIT(0x010, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("Down Arrow (Red)") PORT_CODE(KEYCODE_TAB)
	PORT_BIT(0x020, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("Tab Left")
	PORT_BIT(0x040, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME(u8"LÖSCH Line")
	PORT_BIT(0x080, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME(u8"LÖSCH WORT")
	PORT_BIT(0x100, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("16 Pt  S7")

	PORT_START("COL.3")
	PORT_BIT(0x001, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("Q") PORT_CODE(KEYCODE_Q) PORT_CHAR('q') PORT_CHAR('Q')
	PORT_BIT(0x002, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("T") PORT_CODE(KEYCODE_T) PORT_CHAR('t') PORT_CHAR('T')
	PORT_BIT(0x004, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("O") PORT_CODE(KEYCODE_O) PORT_CHAR('o') PORT_CHAR('O')
	PORT_BIT(0x008, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME(u8"Top 4  £")
	PORT_BIT(0x010, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("Double Up Arrow")
	PORT_BIT(0x020, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("AUTO")
	PORT_BIT(0x040, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("Stop")
	PORT_BIT(0x080, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME(u8"LÖSCH ZEICH")
	PORT_BIT(0x100, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("Double Box") PORT_CHAR(10)

	PORT_START("COL.4")
	PORT_BIT(0x001, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("A") PORT_CODE(KEYCODE_A) PORT_CHAR('a') PORT_CHAR('A')
	PORT_BIT(0x002, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("G") PORT_CODE(KEYCODE_G) PORT_CHAR('g') PORT_CHAR('G')
	PORT_BIT(0x004, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("L") PORT_CODE(KEYCODE_L) PORT_CHAR('l') PORT_CHAR('L')
	PORT_BIT(0x008, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("Top 5  $")
	PORT_BIT(0x010, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("Up Arrow (Red, MOS: Caps)") PORT_CODE(KEYCODE_CAPSLOCK) PORT_CHAR(UCHAR_MAMEKEY(CAPSLOCK))
	PORT_BIT(0x020, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("Box 2")
	PORT_BIT(0x040, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("Blank")
	PORT_BIT(0x080, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("WIED") PORT_CODE(KEYCODE_TILDE)
	PORT_BIT(0x100, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("M3")

	PORT_START("COL.5")
	PORT_BIT(0x001, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("Y") PORT_CODE(KEYCODE_Z) PORT_CHAR('y') PORT_CHAR('Y')
	PORT_BIT(0x002, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("B") PORT_CODE(KEYCODE_B) PORT_CHAR('b') PORT_CHAR('B')
	PORT_BIT(0x004, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME(".  !") PORT_CODE(KEYCODE_STOP) PORT_CHAR('.') PORT_CHAR('!')
	PORT_BIT(0x008, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME(u8"Top 6  ‰")
	PORT_BIT(0x010, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("Shift (Left)") PORT_CODE(KEYCODE_LSHIFT) PORT_CHAR(UCHAR_SHIFT_1)
	PORT_BIT(0x020, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("Box 5")
	PORT_BIT(0x040, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("Up") PORT_CODE(KEYCODE_UP)
	PORT_BIT(0x080, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("WORT UM")
	PORT_BIT(0x100, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("M6")

	PORT_START("COL.6")
	PORT_BIT(0x001, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("2  \"") PORT_CODE(KEYCODE_2) PORT_CHAR('2') PORT_CHAR('"')
	PORT_BIT(0x002, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("6  (") PORT_CODE(KEYCODE_6) PORT_CHAR('6') PORT_CHAR('(')
	PORT_BIT(0x004, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("0  /") PORT_CODE(KEYCODE_0) PORT_CHAR('0') PORT_CHAR('/')
	PORT_BIT(0x008, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("Top 7  ,")
	PORT_BIT(0x010, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("Shift (Right)") PORT_CODE(KEYCODE_RSHIFT)
	PORT_BIT(0x020, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("Box 8")
	PORT_BIT(0x040, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("Home") PORT_CODE(KEYCODE_HOME)
	PORT_BIT(0x080, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("M1")
	PORT_BIT(0x100, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("7 Pt  S2")

	PORT_START("COL.7")
	PORT_BIT(0x001, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("W") PORT_CODE(KEYCODE_W) PORT_CHAR('w') PORT_CHAR('W')
	PORT_BIT(0x002, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("Z") PORT_CODE(KEYCODE_Y) PORT_CHAR('z') PORT_CHAR('Z')
	PORT_BIT(0x004, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("P") PORT_CODE(KEYCODE_P) PORT_CHAR('p') PORT_CHAR('P')
	PORT_BIT(0x008, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME(u8"Top 8  ¿")
	PORT_BIT(0x010, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("Return") PORT_CODE(KEYCODE_ENTER) PORT_CHAR(13)
	PORT_BIT(0x020, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("Box 11")
	PORT_BIT(0x040, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("Down") PORT_CODE(KEYCODE_DOWN)
	PORT_BIT(0x080, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("M4")
	PORT_BIT(0x100, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("9 Pt  S4")

	PORT_START("COL.8")
	PORT_BIT(0x001, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("S") PORT_CODE(KEYCODE_S) PORT_CHAR('s') PORT_CHAR('S')
	PORT_BIT(0x002, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("H") PORT_CODE(KEYCODE_H) PORT_CHAR('h') PORT_CHAR('H')
	PORT_BIT(0x004, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME(u8"Ö") PORT_CODE(KEYCODE_COLON) PORT_CHAR('|') PORT_CHAR('\\')
	PORT_BIT(0x008, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME(u8"Top 9  ¡")
	PORT_BIT(0x020, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("[ZE]")
	PORT_BIT(0x040, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("[X]")
	PORT_BIT(0x080, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("F4") PORT_CODE(KEYCODE_F4) PORT_CHAR(UCHAR_MAMEKEY(F4))
	PORT_BIT(0x100, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("14 Pt  S6") PORT_CODE(KEYCODE_ESC) PORT_CHAR(27)

	PORT_START("COL.9")
	PORT_BIT(0x001, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("X") PORT_CODE(KEYCODE_X) PORT_CHAR('x') PORT_CHAR('X')
	PORT_BIT(0x002, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("N") PORT_CODE(KEYCODE_N) PORT_CHAR('n') PORT_CHAR('N')
	PORT_BIT(0x004, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME(u8"–  =") PORT_CODE(KEYCODE_SLASH) PORT_CHAR('-') PORT_CHAR('=')
	PORT_BIT(0x008, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("Top 0  +")
	PORT_BIT(0x020, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("Tab Centre")
	PORT_BIT(0x040, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME(u8"LÖSCH ZEILE")
	PORT_BIT(0x080, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("F3") PORT_CODE(KEYCODE_F3) PORT_CHAR(UCHAR_MAMEKEY(F3))
	PORT_BIT(0x100, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("20 Pt  S8")

	PORT_START("COL.10")
	PORT_BIT(0x001, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("3  \"") PORT_CODE(KEYCODE_3) PORT_CHAR('3') PORT_CHAR('"')
	PORT_BIT(0x002, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("7  )") PORT_CODE(KEYCODE_7) PORT_CHAR('7') PORT_CHAR(')')
	PORT_BIT(0x004, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME(u8"ß  *") PORT_CODE(KEYCODE_MINUS) PORT_CHAR('@') PORT_CHAR(':')
	PORT_BIT(0x008, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME(u8"Top Bullet  —") PORT_CODE(KEYCODE_ASTERISK) PORT_CHAR('$') PORT_CHAR('*')
	PORT_BIT(0x010, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("Right Bracket Symbol (MOS: Del)") PORT_CODE(KEYCODE_DEL) PORT_CHAR(UCHAR_MAMEKEY(DEL))
	PORT_BIT(0x020, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("BEF")
	PORT_BIT(0x040, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("SUCH")
	PORT_BIT(0x080, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("F2") PORT_CODE(KEYCODE_F2) PORT_CHAR(UCHAR_MAMEKEY(F2))
	PORT_BIT(0x100, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("Single Box (MOS: Backspace)") PORT_CODE(KEYCODE_BACKSPACE) PORT_CHAR(8)

	PORT_START("COL.11")
	PORT_BIT(0x001, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("E") PORT_CODE(KEYCODE_E) PORT_CHAR('e') PORT_CHAR('E')
	PORT_BIT(0x002, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("U") PORT_CODE(KEYCODE_U) PORT_CHAR('u') PORT_CHAR('U')
	PORT_BIT(0x004, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME(u8"Ü") PORT_CODE(KEYCODE_OPENBRACE) PORT_CHAR('}') PORT_CHAR(']')
	PORT_BIT(0x008, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME(u8"Top \"  ×") PORT_CODE(KEYCODE_PLUS_PAD) PORT_CHAR('+')
	PORT_BIT(0x010, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME(u8"Œ  ]") PORT_CODE(KEYCODE_INSERT) PORT_CHAR('#') PORT_CHAR('~')
	PORT_BIT(0x020, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("Box 3")
	PORT_BIT(0x040, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("FORMAT")
	PORT_BIT(0x080, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("F1") PORT_CODE(KEYCODE_F1) PORT_CHAR(UCHAR_MAMEKEY(F1))
	PORT_BIT(0x100, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("EXT")

	PORT_START("COL.12")
	PORT_BIT(0x001, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("D") PORT_CODE(KEYCODE_D) PORT_CHAR('d') PORT_CHAR('D')
	PORT_BIT(0x002, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("J") PORT_CODE(KEYCODE_J) PORT_CHAR('j') PORT_CHAR('J')
	PORT_BIT(0x004, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME(u8"Ä") PORT_CODE(KEYCODE_QUOTE) PORT_CHAR('{') PORT_CHAR('[')
	PORT_BIT(0x008, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("Top A")
	PORT_BIT(0x010, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("ANL")
	PORT_BIT(0x020, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("Box 6")
	PORT_BIT(0x040, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("ROLL Up") PORT_CODE(KEYCODE_PGUP)
	PORT_BIT(0x080, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("Quad Box (MOS: Ctrl)") PORT_CODE(KEYCODE_LCONTROL) PORT_CHAR(UCHAR_SHIFT_2)
	PORT_BIT(0x100, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("UMST")

	PORT_START("COL.13")
	PORT_BIT(0x001, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("C") PORT_CODE(KEYCODE_C) PORT_CHAR('c') PORT_CHAR('C')
	PORT_BIT(0x002, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("M") PORT_CODE(KEYCODE_M) PORT_CHAR('m') PORT_CHAR('M')
	PORT_BIT(0x004, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME(u8"Æ  [") PORT_CODE(KEYCODE_EQUALS) PORT_CHAR('_') PORT_CHAR('^')
	PORT_BIT(0x008, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("Top T")
	PORT_BIT(0x010, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("Box 1")
	PORT_BIT(0x020, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("Box 9")
	PORT_BIT(0x040, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("Right") PORT_CODE(KEYCODE_RIGHT)
	PORT_BIT(0x080, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("M2")
	PORT_BIT(0x100, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("Play Right")

	PORT_START("COL.14")
	PORT_BIT(0x001, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("4  %") PORT_CODE(KEYCODE_4) PORT_CHAR('4') PORT_CHAR('%')
	PORT_BIT(0x002, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("8  '") PORT_CODE(KEYCODE_8) PORT_CHAR('8') PORT_CHAR('\'')
	PORT_BIT(0x004, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME(u8"Ø") PORT_CODE(KEYCODE_CLOSEBRACE)
	PORT_BIT(0x008, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("ANR")
	PORT_BIT(0x010, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("Box 4")
	PORT_BIT(0x020, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("Hatched Box")
	PORT_BIT(0x040, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("WORT Right")
	PORT_BIT(0x080, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("M5")
	PORT_BIT(0x100, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("ZEILE Left")

	PORT_START("COL.15")
	PORT_BIT(0x001, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("R") PORT_CODE(KEYCODE_R) PORT_CHAR('r') PORT_CHAR('R')
	PORT_BIT(0x002, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("I") PORT_CODE(KEYCODE_I) PORT_CHAR('i') PORT_CHAR('I')
	PORT_BIT(0x004, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("Double Shift Arrow (MOS: Shift)") PORT_CODE(KEYCODE_BACKSLASH)
	PORT_BIT(0x010, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("Box 7")
	PORT_BIT(0x020, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("Slanted Hatched Box")
	PORT_BIT(0x040, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("EINF")
	PORT_BIT(0x080, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("6 Pt  S1")
	PORT_BIT(0x100, IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_NAME("ROLL Down") PORT_CODE(KEYCODE_PGDN)
INPUT_PORTS_END


//**************************************************************************
//  MACHINE
//**************************************************************************

void hellds2069_state::machine_start()
{
	m_ram = make_unique_clear<u8[]>(0x20000);
	m_font = make_unique_clear<u8[]>(0x8000);
	std::fill(std::begin(m_sram), std::end(m_sram), 0);
	std::fill(std::begin(m_vram), std::end(m_vram), 0);

	m_curfloppy = nullptr;
	m_vsync = false;
	m_vmode = 0;
	m_blink = 0;
	m_kbd_data = 0;
	m_kbd_full = false;
	m_kbd_ctrl = 0;
	m_kbd_p1 = m_kbd_p2 = 0xff;
	m_bell = false;

	save_pointer(NAME(m_ram), 0x20000);
	save_pointer(NAME(m_font), 0x8000);
	save_item(NAME(m_sram));
	save_item(NAME(m_vram));
	save_item(NAME(m_bank));
	save_item(NAME(m_vctrl));
	save_item(NAME(m_vmode));
	save_item(NAME(m_fdc_ctrl));
	save_item(NAME(m_vsync));
	save_item(NAME(m_blink));
	save_item(NAME(m_kbd_data));
	save_item(NAME(m_kbd_full));
	save_item(NAME(m_kbd_ctrl));
	save_item(NAME(m_kbd_p1));
	save_item(NAME(m_kbd_p2));
	save_item(NAME(m_bell));
}

void hellds2069_state::machine_reset()
{
	m_bank = 0;
	vctrl_w(0);
	fdc_control_w(0xff);
	kbd_leds_w(0);
	kbd_control_w(0x20);
	kbd_control_w(0);
}

void hellds2069_state::hellds2069(machine_config &config)
{
	I8085A(config, m_maincpu, 8_MHz_XTAL);
	m_maincpu->set_addrmap(AS_PROGRAM, &hellds2069_state::mem_map);
	m_maincpu->set_addrmap(AS_IO, &hellds2069_state::io_map);
	m_maincpu->in_inta_func().set("pic", FUNC(pic8259_device::acknowledge));

	I8039(config, m_kbdcpu, 6_MHz_XTAL);
	m_kbdcpu->set_addrmap(AS_PROGRAM, &hellds2069_state::kbd_map);
	m_kbdcpu->p1_in_cb().set(FUNC(hellds2069_state::kbd_p1_r));
	m_kbdcpu->p1_out_cb().set(FUNC(hellds2069_state::kbd_p1_w));
	m_kbdcpu->p2_out_cb().set(FUNC(hellds2069_state::kbd_p2_w));
	m_kbdcpu->bus_out_cb().set(FUNC(hellds2069_state::kbd_bus_w));
	m_kbdcpu->t0_in_cb().set(FUNC(hellds2069_state::kbd_t0_r));
	m_kbdcpu->t1_in_cb().set_constant(1); // card reader clock

	config.set_maximum_quantum(attotime::from_hz(50000));

	screen_device &screen(SCREEN(config, "screen"));
	screen.set_raw(32_MHz_XTAL, 1600, 0, 1280, 404, 0, 384);
	screen.set_screen_update(FUNC(hellds2069_state::screen_update));

	CRT5027(config, m_crtc, 32_MHz_XTAL / 16);
	m_crtc->set_char_width(16);
	m_crtc->vsyn_callback().set(FUNC(hellds2069_state::vsync_w));
	m_crtc->set_screen("screen");

	SPEAKER(config, "mono").front_center();
	BEEP(config, m_beep, 2000).add_route(ALL_OUTPUTS, "mono", 0.5);

	FD1791(config, m_fdc, 4_MHz_XTAL / 4);
	FLOPPY_CONNECTOR(config, m_floppy[0], hellds2069_floppies, "525dd", hellds2069_formats).enable_sound(true);
	FLOPPY_CONNECTOR(config, m_floppy[1], hellds2069_floppies, "525dd", hellds2069_formats).enable_sound(true);

	SOFTWARE_LIST(config, "flop_list").set_original("hellds2069_flop");

	pic8259_device &pic(PIC8259(config, "pic"));
	pic.out_int_callback().set_inputline(m_maincpu, I8085_INTR_LINE);

	pit8253_device &pit(PIT8253(config, "pit"));
	pit.set_clk<0>(5.0688_MHz_XTAL / 4);
	pit.set_clk<1>(5.0688_MHz_XTAL / 32);
	pit.set_clk<2>(5.0688_MHz_XTAL / 256);
	pit.out_handler<0>().set("pic", FUNC(pic8259_device::ir0_w));
	pit.out_handler<1>().set("pic", FUNC(pic8259_device::ir1_w));
	pit.out_handler<2>().set("pic", FUNC(pic8259_device::ir2_w));

	// active low open drain outputs of both USARTs tied together
	INPUT_MERGER_ANY_LOW(config, "txemt").output_handler().set("pic", FUNC(pic8259_device::ir3_w));
	INPUT_MERGER_ANY_LOW(config, "txrdy").output_handler().set("pic", FUNC(pic8259_device::ir4_w));
	INPUT_MERGER_ANY_LOW(config, "rxrdy").output_handler().set("pic", FUNC(pic8259_device::ir5_w));

	for (int i = 0; i < 2; i++)
	{
		char const *const port = i ? "v24_2" : "v24_1";
		scn2661c_device &usart(SCN2661C(config, i ? "usart2" : "usart1", 5.0688_MHz_XTAL));
		usart.txd_handler().set(port, FUNC(rs232_port_device::write_txd));
		usart.dtr_handler().set(port, FUNC(rs232_port_device::write_dtr));
		usart.rts_handler().set(port, FUNC(rs232_port_device::write_rts));
		if (i)
		{
			usart.txemt_dschg_handler().set("txemt", FUNC(input_merger_device::in_w<1>));
			usart.txrdy_handler().set("txrdy", FUNC(input_merger_device::in_w<1>));
			usart.rxrdy_handler().set("rxrdy", FUNC(input_merger_device::in_w<1>));
		}
		else
		{
			usart.txemt_dschg_handler().set("txemt", FUNC(input_merger_device::in_w<0>));
			usart.txrdy_handler().set("txrdy", FUNC(input_merger_device::in_w<0>));
			usart.rxrdy_handler().set("rxrdy", FUNC(input_merger_device::in_w<0>));
		}

		rs232_port_device &rs232(RS232_PORT(config, port, default_rs232_devices, nullptr));
		rs232.rxd_handler().set(usart, FUNC(scn2661c_device::rxd_w));
		rs232.dsr_handler().set(usart, FUNC(scn2661c_device::dsr_w));
		rs232.dcd_handler().set(usart, FUNC(scn2661c_device::dcd_w));
		rs232.cts_handler().set(usart, FUNC(scn2661c_device::cts_w));
	}
}


//**************************************************************************
//  ROM DEFINITIONS
//**************************************************************************

ROM_START( hellds2069 )
	ROM_REGION(0x1800, "maincpu", 0)
	ROM_LOAD("hell_b01_mos.bin", 0x0000, 0x0800, CRC(47355cb9) SHA1(c84b22c9937cc838c90ea4f906a740e67559fb3a)) // IC41
	ROM_LOAD("he_flp_b03.bin",   0x0800, 0x0800, CRC(000a7184) SHA1(95a648d548931d634158983369bf10cb3901f488)) // IC43
	ROM_LOAD("he_dsp_b02.bin",   0x1000, 0x0800, CRC(818f37e0) SHA1(7b32a77515339356f9f058a405702a6dda741995)) // IC45

	ROM_REGION(0x1000, "kbdcpu", 0)
	ROM_LOAD("key_01400_hel.bin", 0x0000, 0x0800, CRC(3379d4f1) SHA1(8d5b294b0c66b4aa30cc01c7040d44fe8e1ef82f)) // IC37
	ROM_LOAD("key_01399_hel.bin", 0x0800, 0x0800, CRC(a54519d3) SHA1(cb514f8214ff4ba03df4f1dcaec05ce3bb4f4bef)) // IC16
ROM_END

} // anonymous namespace


//    YEAR  NAME        PARENT  COMPAT  MACHINE     INPUT       CLASS             INIT        COMPANY                   FULLNAME   FLAGS
COMP( 1982, hellds2069, 0,      0,      hellds2069, hellds2069, hellds2069_state, empty_init, "Dr.-Ing. Rudolf Hell", "DS 2069", MACHINE_IMPERFECT_SOUND | MACHINE_SUPPORTS_SAVE )

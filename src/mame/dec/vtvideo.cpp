// license:BSD-3-Clause
// copyright-holders:Miodrag Milanovic,Karl-Ludwig Deisenhofer
/**********************************************************************
DEC VT Terminal video emulation
[ DC012 and DC011 emulation ]

01/05/2009 Initial implementation [Miodrag Milanovic]
Enhancements (2013 - 2015) by Karl-Ludwig Deisenhofer.

DEC VIDEO : STATE AS OF JULY 2014
---------------------------------
Code developed with Rainbow-100 hardware in mind (a PC-like machine with a video circuit similar to a VT100 equipped w. AVO)
Details (termination characters, option hardware, MHFU watchdog) differ when compared to VT.

As of July 2014, the Rainbow video section is more mature than the 'VT100_VIDEO' part (essentially unchanged since 2009).
List of features not yet ported to VT: line doubler; 48 line mode; soft scroll; intensity / palette, AVO (ext.attributes)

FIXME: work out the differences and identify common code between VT and Rainbow. Unify different code trees.

- REQUIRED TODOS / TESTS :
  * do line and character attributes (plus combinations) match real hardware?
  * how does the AVO fit in?

- SCROLLING REGIONS / SPLIT SCREEN SCROLLING: works on the Rainbow, not yet ported to VT.
  See VT100 Technical Manual: 4.7.4 Address Shuffling to 4.7.9 Split Screen Smooth Scrolling.
  More on scrolling regions: Rainbow 100 B technical documentation (QV069-GZ) April 1985 page 22

- NEW - INTERLACED MODE (Rainbow only):
  Vertical resolution increases from 240 to 480, while the refresh rate halves (flickers on CRTs).
  To accomplish this, the display controller repeats even lines in odd scans.
  VTVIDEO activates line doubling in 24 line, interlaced mode only.

  Although the DC12 has the ability to display 48 lines, most units are low on screen RAM and
  won't even show 80 x 48. -> REASON: (83 x 48 = 3984 Byte) > (screen RAM) minus 'scratch area'
  On a VT-180, BIOS scratch requires up to 700 bytes used for SETUP, flags, SILO, keyboard.

- POSSIBLE IMPROVEMENTS:

* exact colors for different VR201 monitors (for white, green and amber)

* ACCURATE VIDEO DELAYS:
  Position of the first visible scanline (relative to the vertical reset) depends on
  content of fill bytes at the beginning of screen RAM.

  Six invisible, linked lines are initially provided (at location $EE000+ on a Rainbow).
  Real-world DC hardware parses the (circular) chain until interrupted by blanking.
  BIOS assumes 2 lines are omitted @ 60 and 5 lines are at 50 Hertz (-> longer blank).

  VTVIDEO keeps it simple and skips up to 6 lines considered 'illegal' (offset < $12).
  Works even in cases where undocumented delays or lines are poked (SQUINT; VIDEO.PAS).

  Accurate timings for 4 modes (from VT-180 manual 6-30 on):
  Vertical frequency = (2 * HF = 31.468 Khz) / DIVIDER
  - 50 NI: (2 * HF = 31.468 Khz) / 630
  - 50 interlaced: (2 * HF = 31.468 Khz) / 629
  - 60 NI: (2 * HF = 31.468 Khz) / 524
  - 60 interlaced: (2 * HF = 31.468 Khz) / 525
**********************************************************************/

#include "emu.h"
#include "vtvideo.h"
#include "screen.h"

#include <algorithm>

/***************************************************************************
PARAMETERS
***************************************************************************/

#define VERBOSE         1
#include "logmacro.h"


DEFINE_DEVICE_TYPE(VT100_VIDEO, vt100_video_device, "vt100_video", "VT100 Video")
DEFINE_DEVICE_TYPE(RAINBOW_VIDEO, rainbow_video_device, "rainbow_video", "Rainbow Video")


vt100_video_device::vt100_video_device(const machine_config &mconfig, device_type type, const char *tag, device_t *owner, uint32_t clock)
	: device_t(mconfig, type, tag, owner, clock)
	, device_video_interface(mconfig, *this)
	, m_read_ram(*this, 0)
	, m_write_vert_freq_intr(*this)
	, m_write_lba3_lba4(*this)
	, m_write_lba7(*this)
	, m_char_rom(*this, finder_base::DUMMY_TAG)
	, m_palette(*this, "palette")
{
}


vt100_video_device::vt100_video_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock)
	: vt100_video_device(mconfig, VT100_VIDEO, tag, owner, clock)
{
}


rainbow_video_device::rainbow_video_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock)
	: vt100_video_device(mconfig, RAINBOW_VIDEO, tag, owner, clock)
{
}


//-------------------------------------------------
//  device_start - device-specific startup
//-------------------------------------------------

void vt100_video_device::device_start()
{
	// LBA7 is scan line frequency update
	m_lba7_change_timer = timer_alloc(FUNC(vt100_video_device::lba7_change), this);
	m_lba7_change_timer->adjust(clocks_to_attotime(765), 0, clocks_to_attotime(765));

	// LBA3 and LBA4 are first two stages of divide-by-17 counter
	m_lba3_change_timer = timer_alloc(FUNC(vt100_video_device::lba3_change), this);

	screen().register_vblank_callback(vblank_state_delegate(&vt100_video_device::vblank_callback, this));

	save_item(NAME(m_lba7));
	save_item(NAME(m_scroll_latch));
	save_item(NAME(m_blink_flip_flop));
	save_item(NAME(m_reverse_field));
	save_item(NAME(m_basic_attribute));
	save_item(NAME(m_columns));
	save_item(NAME(m_height));
	save_item(NAME(m_height_MAX));
	save_item(NAME(m_fill_lines));
	save_item(NAME(m_is_50hz));
	save_item(NAME(m_interlaced));
	save_item(NAME(m_scroll_latch_valid));
	save_item(NAME(m_notify_vblank));
	save_item(NAME(m_last_vblank));
	save_item(NAME(m_last_scroll));
	save_item(NAME(m_linedoubler));
}

//-------------------------------------------------
//  device_reset - device-specific reset
//-------------------------------------------------

void vt100_video_device::device_reset()
{
	m_palette->set_pen_color(0, 0x00, 0x00, 0x00); // black
	m_palette->set_pen_color(1, 0xff - 100, 0xff - 100, 0xff - 100);  // WHITE (dim)
	m_palette->set_pen_color(2, 0xff - 50, 0xff - 50, 0xff - 50);     // WHITE NORMAL
	m_palette->set_pen_color(3, 0xff, 0xff, 0xff);              // WHITE (brighter)

	m_height = 25;
	m_height_MAX = 25;

	m_lba7 = 0;

	m_scroll_latch = 0;
	m_scroll_latch_valid = false;
	m_last_scroll = 0;

	m_blink_flip_flop = 0;
	m_reverse_field = 1; // off; the DC012's power-up state isn't documented
	m_basic_attribute = 0;

	m_columns = 80;
	m_is_50hz = false;

	m_interlaced = true;
	m_fill_lines = 2; // for 60Hz
	recompute_parameters();
}

// ****** RAINBOW ******
// 4 color (= monochrome intensities) palette, 24 and 48 line modes.
void rainbow_video_device::device_reset()
{
	// (rest of the palette is set in the main program)
	m_palette->set_pen_color(0, 0x00, 0x00, 0x00); // black

	m_height = 24;  // <---- DEC-100
	m_height_MAX = 48;

	m_lba7 = 0;

	m_scroll_latch = 0;
	m_scroll_latch_valid = false;
	m_last_scroll = 0;

	m_blink_flip_flop = 0;
	m_reverse_field = 1; // off; the DC012's power-up state isn't documented
	m_basic_attribute = 0;

	m_columns = 80;

	m_is_50hz = false;

	m_interlaced = true;
	m_fill_lines = 2; // for 60Hz (not in use any longer -> detected)
	recompute_parameters();
}

/***************************************************************************
IMPLEMENTATION
***************************************************************************/

// Also used by Rainbow-100 ************
void vt100_video_device::recompute_parameters()
{
	// RAINBOW: 240 scan lines in non-interlaced mode (480 interlaced). VT-100 : same (?)
	m_linedoubler = false; // 24 "true" lines (240)  -OR-  48 lines with NO ghost lines (true 480)
	if ((m_interlaced) && (m_height == 24 || m_height == 25))
		m_linedoubler = true; // 24 lines with 'double scan' (false 480)

	int vert_pix_visible = m_height * (m_linedoubler ? 20 : 10);
	int vert_pix_total = m_is_50hz ? (m_interlaced ? 629 : 630/2) : (m_interlaced ? 525 : 524/2);
	attotime frame_period = clocks_to_attotime(vert_pix_total * 1530);

	// display 1 less filler pixel in 132 char. mode
	int horiz_pix_visible = m_columns * (m_columns == 132 ? 9 : 10);
	int horiz_pix_total = m_columns == 132 ? 1530 : 1020;

	// dot clock is divided by 1.5 in 80 column mode
	screen().set_unscaled_clock(m_columns == 132 ? clock() : clock() * 2 / 3);
	rectangle visarea(0, horiz_pix_visible - 1, 0, vert_pix_visible - 1);
	screen().configure(horiz_pix_total, vert_pix_total, visarea, frame_period);

	LOG("(RECOMPUTE) HPIX: %d (%d) - VPIX: %d (%d)\n", horiz_pix_visible, horiz_pix_total, vert_pix_visible, vert_pix_total);
	LOG("(RECOMPUTE) FREQUENCY: %f\n", frame_period.as_hz());
	if (m_interlaced)
		LOG("(RECOMPUTE) * INTERLACED *\n");
	if (m_linedoubler)
		LOG("(RECOMPUTE) * LINEDOUBLER *\n");
}

int vt100_video_device::lba7_r()
{
	return m_lba7;
}

void vt100_video_device::vblank_callback(screen_device &screen, bool state)
{
	if (state)
	{
		m_write_vert_freq_intr(ASSERT_LINE);
		notify_vblank(true);
	}
}

// Also used by Rainbow-100 ************
void vt100_video_device::dc012_w(offs_t offset, uint8_t data)
{
	if (!(data & 0x08))
	{
		if (!(data & 0x04))
		{
			m_scroll_latch_valid = false;
			m_scroll_latch = data & 0x03; // LSB is written first.
		}
		else // set MSB of scroll_latch
		{
			m_scroll_latch = (m_scroll_latch & 0x03) | ((data & 0x03) << 2);
			m_scroll_latch_valid = true;
		}
	}
	else
	{
		switch (data & 0x0f)
		{
		case 0x08:
			// toggle blink flip flop
			m_blink_flip_flop = !(m_blink_flip_flop) ? 1 : 0;
			break;
		case 0x09:
			// clear vertical frequency interrupt;
			m_write_vert_freq_intr(CLEAR_LINE);
			notify_vblank(false);
			break;
		case 0x0a:
			// PDF: reverse field ON
			m_reverse_field = 0;
			break;
		case 0x0b:
			// PDF: reverse field OFF
			// SETUP: dark screen selected
			m_reverse_field = 1;
			break;

			//  Writing a 11XX bit combination clears the blink-flip flop (valid for 0x0C - 0x0F):
		case 0x0c:
			// set basic attribute to underline / blink flip-flop off
			m_blink_flip_flop = 0;
			m_basic_attribute = 0; // base attribute (character bit 7) shown as underline
			break;

		case 0x0d:
			// (DEC Rainbow 100 DEFAULT) : reverse video with 24 lines / blink flip-flop off
			m_blink_flip_flop = 0;
			m_basic_attribute = 1; // base attribute (character bit 7) shown as reverse video

			if (m_height_MAX == 25) break; //  Abort on VT-100 for now.

			m_height = 24;  // (DEC Rainbow 100) : 24 line display
			recompute_parameters();
			break;

		case 0x0e:
			m_blink_flip_flop = 0;  // 'unsupported' DC012 command. Turns blink flip-flop off (11XX).
			break;

		case 0x0f:
			// (DEC Rainbow 100): reverse video with 48 lines / blink flip-flop off
			m_blink_flip_flop = 0;
			m_basic_attribute = 1;

			// 0x0f = 'reserved' on VT 100
			//  Abort on VT-100 for now.
			if (m_height_MAX == 25) break;

			m_height = 48;   // (DEC Rainbow 100) : 48 line display
			recompute_parameters();
			break;
		}
	}
}

// Writing to DC011 resets internal counters (& disturbs display) on real hardware.
void vt100_video_device::dc011_w(uint8_t data)
{
	if (!BIT(data, 5))
	{
		m_interlaced = true;

		if (!BIT(data, 4))
			m_columns = 80;
		else
			m_columns = 132;
	}
	else
	{
		m_interlaced = false;
		m_is_50hz = BIT(data, 4);
		m_fill_lines = m_is_50hz ? 5 : 2;
	}

	recompute_parameters();
}

void vt100_video_device::brightness_w(uint8_t data)
{
	//m_palette->set_pen_color(1, data, data, data);
}



void vt100_video_device::video_update(bitmap_ind16 &bitmap, const rectangle &cliprect)
{
	uint16_t addr = 0;
	int line = 0;
	int xpos = 0;
	int ypos = 0;
	int x = 0;
	uint8_t scroll_region = 1; // binary 1
	uint8_t display_type = 3;  // binary 11
	uint16_t temp = 0;

	if (m_read_ram(0) != 0x7f)
		return;

	int fill_lines = m_fill_lines;
	int vert_charlines_MAX = m_height + fill_lines;
	if (m_linedoubler)
	{
		vert_charlines_MAX *= 2;
		fill_lines *= 2;
	}
	while (line < vert_charlines_MAX)
	{
		uint8_t code = m_read_ram(addr + xpos);
		if (code == 0x7f)
		{
			// end of line, fill empty till end of line
			if (line >= fill_lines)
			{
				for (x = xpos; x < ((display_type != 3) ? (m_columns / 2) : m_columns); x++)
				{
					display_char(bitmap, code, x, ypos, scroll_region, display_type, false, false, false, false, false);
				}
			}
			// move to new data
			temp = m_read_ram(addr + xpos + 1) * 256 + m_read_ram(addr + xpos + 2);
			addr = (temp)& 0x1fff;
			// if A12 is 1 then it is 0x2000 block, if 0 then 0x4000 (AVO - not actually implemented?)
			/*if (addr & 0x1000)*/ addr &= 0xfff; /*else addr |= 0x2000;*/
			scroll_region = (temp >> 15) & 1;
			display_type = bitswap<2>((temp >> 13) & 3, 0, 1);
			if (line >= fill_lines)
				ypos++;
			xpos = 0;
			line++;
			if (m_linedoubler)
				line++;
		}
		else
		{
			// display regular char
			if (line >= fill_lines)
			{
				uint8_t attr = m_read_ram(0x1000 + addr + xpos);
				display_char(bitmap, code & 0x7f, xpos, ypos, scroll_region, display_type, BIT(code, 7), !BIT(attr, 2), !BIT(attr, 0), !BIT(attr, 1), false);
			}
			xpos++;
			if (xpos > m_columns)
			{
				line++;
				xpos = 0;
			}
		}
	}
}

// ****** RAINBOW ******
// Display 10 scan lines (or 20 in interlaced mode) for one character @ position X/Y
// NOTE: X or Y indicate a character position!

// 5 possible CHARACTER STATES (normal, reverse, bold, blink, underline) are encoded into display_type.
// From the VT-180 specs, chapter 6-43 (where multiple attributes are described):
//  1) reverse characters [ XOR of reverse video and reverse screen (A) ] normally have dim backgrounds with black characters (B)
//  2) bold and reverse together give a background of normal intensity

//  3) blink controls intensity: normal chars vary between A) normal and dim  (B) bold chars vary between bright and normal
//  4) blink applied to a
//       A) reverse character causes it to alternate between normal and reverse video representation
//       B) non-rev. "        : alternate between usual intensity and the next lower intensity
//  5) underline causes the 9.th scan to be forced to
//       A) white of the same intensity as the characters (for nonreversed characters),
//       b) to black (for reverse characters)
// LINE ATTRIBUTE 'double_height' always is interpreted as 'double width + double height'

// ATTRIBUTES:   No attributes = 0x0E
// 1 = display char. in REVERSE   (encoded as 1 in attribute) HIGH ACTIVE
//     (UNDERLINE instead when the DC012's basic attribute selects underline)
// 0 = display char. in BOLD      (encoded as 2 in attribute) LOW ACTIVE
// 0 = display char. w. BLINK     (encoded as 4 in attribute) LOW ACTIVE
// 0 = display char. w. UNDERLINE (encoded as 8 in attribute) LOW ACTIVE
void vt100_video_device::display_char(bitmap_ind16 &bitmap, uint8_t code, int x, int y, uint8_t scroll_region, uint8_t display_type, bool invert, bool bold, bool blink, bool underline, bool blank)
{
	int const y_preset = y * 10;
	int const smooth_offset = scroll_region ? m_last_scroll : 0; // valid after VBI

	for (int scan_line = 0; scan_line < (m_linedoubler ? 20 : 10); scan_line++)
	{
		// row of the character ROM (plus scroll offset; if active) -
		// IF INTERLACED: odd lines = even lines
		int const row = (m_linedoubler ? (scan_line >> 1) : scan_line) + smooth_offset;
		if (row <= 9)
			display_char_row(bitmap, code, x, y_preset + scan_line, row, display_type, invert, bold, blink, underline, blank);
	}

	// smooth scroll: the rows above the offset
	for (int extra = 1; extra <= smooth_offset * (m_linedoubler ? 2 : 1); extra++)
	{
		// IF INTERLACED: no odd lines
		int const row = smooth_offset - (m_linedoubler ? ((extra + 1) >> 1) : extra);
		if (y_preset >= extra)
			display_char_row(bitmap, code, x, y_preset - extra, row, display_type, invert, bold, blink, underline, blank);
		else // blank line. Might not work with TCS or other charsets (FIXME)
			display_char_row(bitmap, code, x, (m_linedoubler ? 480 : 240) - extra, 0, display_type, invert, bold, blink, underline, blank);
	}
}

// Display one row (0 to 9) of the character in column X at scan line Y of the bitmap
void vt100_video_device::display_char_row(bitmap_ind16 &bitmap, uint8_t code, int x, int y, int row, uint8_t display_type, bool invert, bool bold, bool blink, bool underline, bool blank)
{
	// VT100 technical manual (EK-VT100-TM-003) table 4-6-4: reverse =
	// reverse field XOR reverse video.  The base attribute (character bit 7)
	// is reverse video or underline as the basic attribute flip-flop selects
	// (4.6.3.8).
	bool const reverse_field = !m_reverse_field;
	bool const reverse_video = m_basic_attribute && invert;
	bool const underlined = underline || (!m_basic_attribute && invert);
	bool const reversed = reverse_video != reverse_field;

	// intensities: 0 off, 1 dim, 2 normal, 3 bright
	// reverse: black character on dim (normal when bold) background
	// otherwise: normal (bright when bold) on black
	// blink lowers a non-reverse character one step, and shows a reverse one
	// in its non-reverse form
	bool const blink_on = blink && m_blink_flip_flop;
	bool const reverse = reversed && !blink_on;
	int const fg_intensity = reverse ? 0 : (bold + 2 - ((blink_on && !reversed) ? 1 : 0));
	int const back_intensity = reverse ? (bold + 1) : 0;

	display_type &= 3;
	bool const double_width = display_type != 3; // all except normal: double width

	int const char_width = ((m_columns == 80) ? 10 : 9) * (double_width ? 2 : 1);
	int const x_preset = x * char_width;

	if (blank)
	{
		for (int b = 0; b < char_width; b++)
			bitmap.pix(y, x_preset + b) = reverse_field;
		return;
	}

	// 0 = bottom half of 'double height, double width' char.
	// 1 = double width
	// 2 = top half of 'double height, double width' char.
	// 3 = normal
	int j = row;
	if (display_type == 0)
		j = (row >> 1) + 5;
	else if (display_type == 2)
		j = row >> 1;

	// modify line since that is how it is stored in rom
	uint8_t line = m_char_rom[(code << 4) + ((j == 0) ? 15 : (j - 1))]; // code * 16

	// underline: the 9th scan takes the character intensity (black when reverse)
	if (underlined && (row == 8))
		line = 0xff;

	/* The char interleave is filled with the last bit.
	 *
	 * The DEC terminals use a single ROM bitmap font and
	 * dot-stretching to synthesize multiple variants that are not
	 * just nearest neighbor resampled. The result is the same
	 * as one would get by fake-bolding; the already doubled raster image;
	 * by rendering twice with 1px horizontal offset.
	 *
	 * For details see: https://vt100.net/dec/vt220/glyphs
	 */
	bool prev_bit = false;
	for (int b = 0; b < char_width; b++)
	{
		int const pos = double_width ? (b >> 1) : b;
		bool const bit = BIT(line, (pos < 8) ? (7 - pos) : 0);
		bitmap.pix(y, x_preset + b) = (bit || prev_bit) ? fg_intensity : back_intensity;
		prev_bit = bit;
	}
}

// ****** RAINBOW ******
// The DC012 has two counters modulo 10 for the row of the characters: the scan counter starts at 0 with the
// screen, the offset counter at the value of the scroll latch. The offset counter is in use in scrolling regions.
// The switch between them only happens when the scan counter is 0. A new line is fetched when the counter in use
// is 0, and when a scrolling region begins. See VT100 technical manual (EK-VT100-TM-003) 4.6.3.3 and 4.7.9.
// Skip fill (0xFF) lines and get the address of the first line
void rainbow_video_device::skip_fill_lines(line_fetch &line)
{
	for (int xp = 1; xp <= 6; xp += 1) // beware of circular references
	{
		// Fetch LINE ATTRIBUTE before it is gone
		uint8_t const attr = m_read_ram(0x1000 | ((line.addr + 1) & 0x0fff));

		line.addr = (m_read_ram(line.addr + 2) * 256 + m_read_ram(line.addr + 1)) & 0x0fff;
		line.scroll_region = attr & 1;
		line.display_type = (attr >> 1) & 3;

		if (line.addr >= 0x12)
			break;
	}
}

// Has to be called for every scan; true if a line is fetched during this scan
bool rainbow_video_device::line_begins(line_fetch &line, int scan, int &row) const
{
	bool new_line = false;
	if ((scan % 10) == 0)
	{
		new_line = line.scroll_region && !line.scrolling;
		line.scrolling = line.scroll_region;
	}

	row = (scan + (line.scrolling ? m_last_scroll : 0)) % 10;
	return new_line || (row == 0);
}

// Returns the number of characters before the terminator
int rainbow_video_device::fetch_line(line_fetch &line, int columns, uint8_t *code, uint8_t *attr)
{
	// a line without a terminator (0xFF) is repeated
	uint8_t data = 0;
	int length;
	for (length = 0; length <= columns; length++)
	{
		data = m_read_ram((line.addr + length) & 0x0fff);
		if (data == 0xff || length == columns)
			break;
		if (code)
		{
			code[length] = data;
			attr[length] = m_read_ram(0x1000 | ((line.addr + length) & 0x0fff)) & 15;
		}
	}

	if (data == 0xff)
	{
		//  LINE ATTRIBUTE - valid for all chars on next line  ** DO NOT SHUFFLE **
		uint8_t const temp = m_read_ram(0x1000 | ((line.addr + length + 1) & 0x0fff));
		line.scroll_region = temp & 1;
		line.display_type = (temp >> 1) & 3;

		// MOVE TO NEW DATA
		line.addr = (m_read_ram((line.addr + length + 2) & 0x0fff) * 256 + m_read_ram((line.addr + length + 1) & 0x0fff)) & 0x0fff;
	}

	return length;
}

// The DC012 requests the screen memory for the first scan of every line of characters, and keeps the 8088 waiting
// until the terminator has been read.  HOLD REQUEST starts three characters after the beginning of the horizontal
// blanking (VT100 technical manual 4.6.3.5 and figure 4-6-19).  The terminator ends it after another three
// characters, two later on double width lines.  The memory follows it two characters later (D2VHold on sheet 14 of
// the redrawn PC100-B schematic, github.com/bsdimp/rainbow100).
u32 rainbow_video_device::screen_ram_wait()
{
	static constexpr int SCAN_CLOCKS = 1530;

	int const char_clocks = (m_columns == 132) ? 9 : 15;
	int const blank_column = (m_columns == 132) ? 137 : 83; // horizontal blanking
	int const start_column = blank_column + 3 + 2;

	// position in the field; both fields of the interlaced modes read all the lines
	u64 const frame = screen().frame_period().as_ticks(clock());
	u64 const field = m_interlaced ? (frame / 2) : frame;
	int const fill = 10 * m_fill_lines; // scans above the first line
	u64 pos = (frame - std::min<u64>(frame, screen().time_until_pos(0).as_ticks(clock()))) % field;
	pos += SCAN_CLOCKS - start_column * char_clocks; // the request starts during the scan before
	int scan = pos / SCAN_CLOCKS;
	int const column = (int(pos % SCAN_CLOCKS) - (SCAN_CLOCKS - start_column * char_clocks)) / char_clocks;

	int const total = field / SCAN_CLOCKS;
	if (scan >= total)
		scan = 0;
	bool const half = m_interlaced && (m_height == 48); // every field has five scans of each line

	int length = 0;
	if (scan >= 240)
	{
		// the last fill line is repeated until the vertical reset
		int const first = (scan >= total - fill) ? (total - fill) : 240;
		if ((scan - first) % 10)
			return 0;
	}
	else if (m_read_ram(0) != 0xff)
	{
		// not initialized
		if (scan % (half ? 5 : 10))
			return 0;
		length = blank_column;
	}
	else
	{
		if (half)
			scan *= 2;
		if ((scan % 10) && !m_last_scroll)
			return 0;

		line_fetch line;
		skip_fill_lines(line);
		for (int i = 0; i <= scan; i++)
		{
			int row;
			bool const begins = line_begins(line, i, row);
			if (i == scan && !begins)
				return 0;
			if (begins)
			{
				bool const double_width = line.display_type != 3;
				length = fetch_line(line, blank_column, nullptr, nullptr);
				if (double_width)
					length = length * 2 + 2;
			}
		}
	}

	int const end = std::min(length, blank_column) + 3;
	return (column < end) ? ((end - column) * char_clocks) : 0;
}

void rainbow_video_device::video_update(bitmap_ind16 &bitmap, const rectangle &cliprect)
{
	if (m_read_ram(0) != 0xff) // video uninitialized?
		return;

	line_fetch line;
	skip_fill_lines(line);

	uint8_t code[132], attr[132];
	uint8_t display_type = 3;
	int length = 0;

	int const repeat = m_linedoubler ? 2 : 1;
	for (int scan = 0; scan < m_height * 10; scan++)
	{
		int row;
		if (line_begins(line, scan, row))
		{
			display_type = line.display_type;
			length = fetch_line(line, m_columns, code, attr);
		}

		for (int y = scan * repeat; y < (scan + 1) * repeat; y++)
		{
			if (y < cliprect.top() || y > cliprect.bottom())
				continue;

			// All except 3 is DOUBLE WIDTH 40 or 66 chars per line
			int const chars = (display_type != 3) ? (m_columns / 2) : m_columns;
			for (int x = 0; x < chars; x++)
			{
				// filler chars (00) and the rest of the line after the terminator are blanked
				// TODO: investigate side effect on regular zero character!
				bool const blank = (x >= length) || (code[x] == 0x00);
				uint8_t const a = blank ? 0x0e : attr[x];

				// see 'display_char' for an explanation of attribute encoding -
				display_char_row(bitmap, blank ? 0 : code[x], x, y, row, display_type, BIT(a, 0), !BIT(a, 1), !BIT(a, 2), !BIT(a, 3), blank);
			}
		}
	}
}

void rainbow_video_device::notify_vblank(bool v)
{
	m_notify_vblank = v;

	if (m_scroll_latch_valid)
	{
		// Line linking / unlinking is done during VBI (see 4.7.4 and up in VT manual).
		if ((v == false) && (m_last_vblank == true))
			m_last_scroll = m_scroll_latch;
	}

	m_last_vblank = v;
}

void rainbow_video_device::palette_select(int choice)
{
	switch (choice)
	{
	default:
	case 0x01:
		m_palette->set_pen_color(1, 0xff - 100, 0xff - 100, 0xff - 100);  // WHITE (dim)
		m_palette->set_pen_color(2, 0xff - 50, 0xff - 50, 0xff - 50);     // WHITE NORMAL
		m_palette->set_pen_color(3, 0xff, 0xff, 0xff);              // WHITE (brighter)
		break;

	case 0x02:
		m_palette->set_pen_color(1, 35, 200 - 55, 75);        // GREEN (dim)
		m_palette->set_pen_color(2, 35 + 55, 200, 75 + 55);        // GREEN (NORMAL)
		m_palette->set_pen_color(3, 35 + 110, 200 + 55, 75 + 110);         // GREEN (brighter)
		break;

	case 0x03:
		m_palette->set_pen_color(1, 213 - 47, 146 - 47, 82 - 47); // AMBER (dim)
		m_palette->set_pen_color(2, 213, 146, 82); // AMBER (NORMAL)
		m_palette->set_pen_color(3, 255, 193, 129); // AMBER (brighter)
		break;
	}
}

// ****** RAINBOW ******
void rainbow_video_device::video_blanking(bitmap_ind16 &bitmap, const rectangle &cliprect)
{
	// 'In reverse screen mode, termination forces the beam to the screen background intensity'
	// Background intensity means 'dim' (1) according to one source.
	bitmap.fill(!m_reverse_field ? 1 : 0, cliprect);
}

TIMER_CALLBACK_MEMBER(vt100_video_device::lba7_change)
{
	m_lba7 = (m_lba7) ? 0 : 1;
	m_write_lba7(m_lba7);

	if (!m_write_lba3_lba4.isunset())
	{
		// The first of every eight low periods of LBA 3 is twice as long
		m_write_lba3_lba4(2);
		m_lba3_change_timer->adjust(clocks_to_attotime(90), 3);
	}
}

TIMER_CALLBACK_MEMBER(vt100_video_device::lba3_change)
{
	m_write_lba3_lba4(param & 3);
	if (param <= 16)
		m_lba3_change_timer->adjust(clocks_to_attotime(45), param + 1);
}


//-------------------------------------------------
//  device_add_mconfig - add device configuration
//-------------------------------------------------

void vt100_video_device::device_add_mconfig(machine_config &config)
{
	PALETTE(config, m_palette).set_entries(4);
}

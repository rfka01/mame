// license:BSD-3-Clause
// copyright-holders:Angelo Salese
/**************************************************************************************************

Paradise / Western Digital SVGA LCD chipsets variants

WD90C24A/A2 flat panel support (as used in the Siemens Nixdorf PCD-4ND):
- PR18 bits 1-0 select the panel interface (00 dual panel STN, 11 TFT),
  bit 2 the colour TFT and bit 3 the monochrome TFT interface
- PR19 bit 4 enables the flat panel, bit 2 enables auto centering or (with
  bit 3) vertical expansion
- PR39 bit 5 selects the colour STN interface; a monochrome panel shows
  I = 0.3R + 0.59G + 0.11B in 64 grey levels
The picture is placed on a fixed 640x480 panel; 9 dot text is drawn with
8 dots when it would not fit. PR19 bit 5 enables the CRT outputs, shown on
the main screen with the CRTC timings; 3C2h bit 4 is the monitor detection.

TODO:
- WD90C20/'C20A, WD90C22;
- WD90C24A: mapping RAM (PR33-PR35), STN dithering, blinking (PR37),
  dual panel timings (PR36), PR41 vertical expansion start value;
...
- Locking for extra GC addresses;

**************************************************************************************************/

#include "emu.h"
#include "wd90c26.h"

#define VERBOSE (LOG_GENERAL)
//#define LOG_OUTPUT_FUNC osd_printf_info
#include "logmacro.h"


DEFINE_DEVICE_TYPE(WD90C26,  wd90c26_vga_device,   "wd90c26_vga",  "Western Digital WD90C26 VGA Controller")
DEFINE_DEVICE_TYPE(WD90C24A, wd90c24a_vga_device,  "wd90c24a_vga", "Western Digital WD90C24A VGA Controller")

wd90c26_vga_device::wd90c26_vga_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock)
	: wd90c26_vga_device(mconfig, WD90C26, tag, owner, clock)
{
}

wd90c26_vga_device::wd90c26_vga_device(const machine_config &mconfig, device_type type, const char *tag, device_t *owner, uint32_t clock)
	: wd90c11a_vga_device(mconfig, type, tag, owner, clock)
{
	m_crtc_space_config = address_space_config("crtc_regs", ENDIANNESS_LITTLE, 8, 8, 0, address_map_constructor(FUNC(wd90c26_vga_device::crtc_map), this));
	m_gc_space_config = address_space_config("gc_regs", ENDIANNESS_LITTLE, 8, 8, 0, address_map_constructor(FUNC(wd90c26_vga_device::gc_map), this));
	m_seq_space_config = address_space_config("sequencer_regs", ENDIANNESS_LITTLE, 8, 8, 0, address_map_constructor(FUNC(wd90c26_vga_device::sequencer_map), this));
}

// PR0:PR5, PR10:PR17, PR20:PR21, PR31:PR32 assumed same as derived classes
// TODO: implement the extra unlocks
// when PR30 is locked but PR10 ext CRTC read is enabled then $31-$3f
// reads with ASCII device signature "WD90C26REVx199y"
// (x = rev number, y = manufacturing year)
// cfr. section 6-17 at page 152
void wd90c26_vga_device::crtc_map(address_map &map)
{
	wd90c11a_vga_device::crtc_map(map);
	// PR18 Flat Panel Status
	map(0x31, 0x31).lrw8(
		NAME([this] (offs_t offset) {
			LOG("PR18 Flat Panel Status R\n");
			return m_pr18_fp_status;
		}),
		NAME([this] (offs_t offset, u8 data) {
			m_pr18_fp_status = data;
			LOG("PR18 Flat Panel Status W %02x\n", data);
		})
	);
//  PR19 Flat Panel Control I / PR1A Flat Panel Control II
	map(0x32, 0x33).lrw8(
		NAME([this] (offs_t offset) {
			LOG("PR%02X Flat Panel Control %s R\n", offset + 0x19, offset ? "II" : "I");
			return m_fp_control[offset];
		}),
		NAME([this] (offs_t offset, u8 data) {
			m_fp_control[offset] = data;
			LOG("PR%02X Flat Panel Control %s W %02x\n", offset + 0x19, offset ? "II" : "I", data);
		})
	);
//  PR1B Flat Panel Unlock
	map(0x34, 0x34).lrw8(
		NAME([this] (offs_t offset) {
			LOG("PR1B Flat Panel Unlock R\n");
			return m_pr1b_fp_unlock;
		}),
		NAME([this] (offs_t offset, u8 data) {
			m_pr1b_fp_unlock = data;
			LOG("PR1B Flat Panel Unlock W %02x\n", data);
		})
	);
//  map(0x35, 0x35) PR30 Mapping RAM Unlock
//  map(0x37, 0x37) PR41 Vertical Expansion Initial Value
//  map(0x38, 0x38) PR33 Mapping RAM Address Counter
//  map(0x39, 0x39) PR34 Mapping RAM Data
	// PR35 Mapping RAM Control and Power-Down
	map(0x3a, 0x3a).lrw8(
		NAME([this] (offs_t offset) {
			LOG("PR35 Mapping RAM Control and Power-Down R\n");
			return m_pr35_powerdown;
		}),
		NAME([this] (offs_t offset, u8 data) {
			m_pr35_powerdown = data;
			LOG("PR35 Mapping RAM Control and Power-Down W %02x\n", data);
		})
	);
	// PR36 LCD Panel Height Select
	map(0x3b, 0x3b).lrw8(
		NAME([this] (offs_t offset) {
			return m_pr36_lcd_height;
		}),
		NAME([this] (offs_t offset, u8 data) {
			m_pr36_lcd_height = data;
			LOG("PR36 LCD Panel Height W %02x\n", data);
		})
	);
//  map(0x3c, 0x3c) PR37 Flat Panel Blinking Control
//  map(0x3e, 0x3e) PR39 Color LCD Control
//  map(0x3f, 0x3f) PR44 Power-Down Memory Refresh Control
}

void wd90c26_vga_device::gc_map(address_map &map)
{
	wd90c11a_vga_device::gc_map(map);
//  map(0x10, 0x11) PR57/PR58 WD90C26 Feature Register I/II
//  map(0x12, 0x12) PR59 Memory Arbitration Cycle Setup
//  map(0x15, 0x15) PR62 FR Timing
}

void wd90c26_vga_device::sequencer_map(address_map &map)
{
	wd90c11a_vga_device::sequencer_map(map);
	m_ext_seq_view[1](0x08, 0x08).unmaprw(); // undefined, assume unmapped
	m_ext_seq_view[1](0x09, 0x09).unmaprw(); // ^
//  m_ext_seq_view[1](0x10, 0x10) PR30A Memory Interface Write Buffer & FIFO Control
//  m_ext_seq_view[1](0x14, 0x14) PR34A Video Memory Virtual Page
//  m_ext_seq_view[1](0x16, 0x16) PR45 Video Signature Control
//  m_ext_seq_view[1](0x17, 0x18) PR45A/PR45B Signature Analyzer
}


/**************************************************************************************************

WD90C24A/A2

**************************************************************************************************/

wd90c24a_vga_device::wd90c24a_vga_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock)
	: wd90c26_vga_device(mconfig, WD90C24A, tag, owner, clock)
{
	m_crtc_space_config = address_space_config("crtc_regs", ENDIANNESS_LITTLE, 8, 8, 0, address_map_constructor(FUNC(wd90c24a_vga_device::crtc_map), this));
	m_gc_space_config = address_space_config("gc_regs", ENDIANNESS_LITTLE, 8, 8, 0, address_map_constructor(FUNC(wd90c24a_vga_device::gc_map), this));
	m_seq_space_config = address_space_config("sequencer_regs", ENDIANNESS_LITTLE, 8, 8, 0, address_map_constructor(FUNC(wd90c24a_vga_device::sequencer_map), this));
}

void wd90c24a_vga_device::device_start()
{
	wd90c26_vga_device::device_start();

	m_fp_bitmap.allocate(1280, 1024);

	save_item(NAME(m_pr18_fp_status));
	save_item(NAME(m_fp_control));
	save_item(NAME(m_pr1b_fp_unlock));
	save_item(NAME(m_pr35_powerdown));
	save_item(NAME(m_pr36_lcd_height));
	save_item(NAME(m_pr37_blink));
	save_item(NAME(m_pr39_color_lcd));
	save_item(NAME(m_pr41_vexp));
	save_item(NAME(m_pr44_refresh));
	save_item(NAME(m_pr22_23_scratch));
	save_item(NAME(m_seq2x));
}

void wd90c24a_vga_device::device_reset()
{
	wd90c26_vga_device::device_reset();

	m_pr18_fp_status = 0;
	m_fp_control[0] = 0x20; // CRT enabled, flat panel disabled
	m_fp_control[1] = 0;
	m_pr1b_fp_unlock = 0;
	m_pr35_powerdown = 0;
	m_pr36_lcd_height = 0;
	m_pr37_blink = 0;
	m_pr39_color_lcd = 0;
	m_pr41_vexp = 0;
	m_pr44_refresh = 0;
	m_pr22_23_scratch[0] = m_pr22_23_scratch[1] = 0;
	std::fill(std::begin(m_seq2x), std::end(m_seq2x), 0);
	update_high_color();
}

/*
 * PR58A Memory Map to I/O Register for BLT Access in Local Bus (3C5.26h)
 *
 * ---x ---- High color shift control (16 bits at a time)
 * ---- xx-- TRCLR: 00 palette, 01 5-6-5, 10 6-5-5, 11 5-5-5
 * ---- --xx Map display memory to I/O ports 23C0h-23C5h (BITBLT, not implemented)
 *
 * TODO: 6-5-5 is shown as 5-6-5
 */
void wd90c24a_vga_device::update_high_color()
{
	const u8 trclr = (m_seq2x[6] >> 2) & 3;
	svga.rgb15_en = (trclr == 3);
	svga.rgb16_en = (trclr == 1) || (trclr == 2);
}

void wd90c24a_vga_device::sequencer_map(address_map &map)
{
	wd90c26_vga_device::sequencer_map(map);
	// PR22/PR23 scratch pad: the VGA BIOS keeps its flags here, PR23 bit 5
	// selects auto centering instead of vertical expansion (Setup "Expanded Mode")
	m_ext_seq_view[1](0x08, 0x09).lrw8(
		NAME([this] (offs_t offset) { return m_pr22_23_scratch[offset]; }),
		NAME([this] (offs_t offset, u8 data) { m_pr22_23_scratch[offset] = data; })
	);
	// PR58 and up (20h-2Fh), only reachable while PR20 is unlocked (index mask)
	map(0x20, 0x2f).lrw8(
		NAME([this] (offs_t offset) { return m_seq2x[offset]; }),
		NAME([this] (offs_t offset, u8 data) {
			m_seq2x[offset] = data;
			if (offset == 6)
			{
				LOG("PR58A W %02x\n", data);
				update_high_color();
			}
		})
	);
}

void wd90c24a_vga_device::crtc_map(address_map &map)
{
	wd90c26_vga_device::crtc_map(map);
	// PR41 Vertical Expansion Initial Value
	map(0x37, 0x37).lrw8(
		NAME([this] (offs_t offset) { return m_pr41_vexp; }),
		NAME([this] (offs_t offset, u8 data) { m_pr41_vexp = data; })
	);
	// PR37 Flat Panel Blinking Control
	map(0x3c, 0x3c).lrw8(
		NAME([this] (offs_t offset) { return m_pr37_blink; }),
		NAME([this] (offs_t offset, u8 data) { m_pr37_blink = data; })
	);
	// PR39 Color LCD Control
	map(0x3e, 0x3e).lrw8(
		NAME([this] (offs_t offset) { return m_pr39_color_lcd; }),
		NAME([this] (offs_t offset, u8 data) {
			m_pr39_color_lcd = data;
			LOG("PR39 Color LCD Control W %02x\n", data);
		})
	);
	// PR44 Power-Down Memory Refresh Control
	map(0x3f, 0x3f).lrw8(
		NAME([this] (offs_t offset) { return m_pr44_refresh; }),
		NAME([this] (offs_t offset, u8 data) { m_pr44_refresh = data; })
	);
}

void wd90c24a_vga_device::io_3cx_map(address_map &map)
{
	wd90c26_vga_device::io_3cx_map(map);
	map(0x02, 0x02).r(FUNC(wd90c24a_vga_device::monitor_status_r));
}

/*
 * Input Status 0 bit 4 = internal RAMDAC monitor detection: set when all three
 * DAC outputs are below a reference of about half scale with a monitor attached
 * (75 Ohm termination halves the output voltage). Approximated with palette
 * entry 0, the BIOS clears the PEL mask for the test so that every pixel uses it.
 */
u8 wd90c24a_vga_device::monitor_status_r(offs_t offset)
{
	u8 res = 0x60 | (vga.crtc.irq_latch << 7);
	const u8 *const rgb = &vga.dac.color[0];
	const int limit = m_crt_connected ? 32 : 16;
	if ((rgb[0] & 0x3f) < limit && (rgb[1] & 0x3f) < limit && (rgb[2] & 0x3f) < limit)
		res |= 0x10;
	return res;
}

// CRT outputs, PR19 bit 5
uint32_t wd90c24a_vga_device::screen_update(screen_device &screen, bitmap_rgb32 &bitmap, const rectangle &cliprect)
{
	if (!m_crt_connected || !BIT(m_fp_control[0], 5))
	{
		bitmap.fill(rgb_t::black(), cliprect);
		return 0;
	}
	return wd90c26_vga_device::screen_update(screen, bitmap, cliprect);
}

// flat panel, PR19 bit 4
uint32_t wd90c24a_vga_device::lcd_update(screen_device &screen, bitmap_rgb32 &bitmap, const rectangle &cliprect)
{
	bitmap.fill(rgb_t::black(), cliprect);

	const bool screen_on = vga.crtc.sync_en && !BIT(vga.sequencer.data[1], 5) && BIT(m_fp_control[0], 4);
	if (!screen_on || !vga.crtc.horz_disp_end || !vga.crtc.vert_disp_end)
		return 0;

	// 9 dot text does not fit on the panel, draw it with 8 dots
	const bool text = !vga.gc.alpha_dis;
	const u8 seq1 = vga.sequencer.data[1];
	const bool nine_dot = text && !BIT(seq1, 0);
	if (nine_dot && (vga.crtc.horz_disp_end + 1) * 9 > PANEL_WIDTH)
		vga.sequencer.data[1] |= 0x01;

	const int hclock_m = (text && !BIT(vga.sequencer.data[1], 0)) ? 9 : 8;
	const int width = std::min((vga.crtc.horz_disp_end + 1) * hclock_m, m_fp_bitmap.width());
	const int height = std::min(vga.crtc.vert_disp_end + 1, m_fp_bitmap.height());
	const rectangle src(0, width - 1, 0, height - 1);
	m_fp_bitmap.fill(rgb_t::black(), src);
	wd90c26_vga_device::screen_update(screen, m_fp_bitmap, src);
	vga.sequencer.data[1] = seq1;

	// PR19 bit 2 enables auto centering, with bit 3 vertical expansion instead
	// (approximated by line replication up to the panel height)
	const u8 pr19 = m_fp_control[0];
	const bool v_comp = BIT(pr19, 2);
	const bool v_expand = v_comp && BIT(pr19, 3) && (height < PANEL_HEIGHT);
	const int out_h = v_expand ? PANEL_HEIGHT : std::min(height, PANEL_HEIGHT);
	const int out_w = std::min(width, PANEL_WIDTH);
	const int xoff = (PANEL_WIDTH - out_w) / 2;
	const int yoff = v_comp ? (PANEL_HEIGHT - out_h) / 2 : 0;

	for (int y = std::max(cliprect.min_y, yoff); y <= std::min(cliprect.max_y, yoff + out_h - 1); y++)
	{
		const int sy = v_expand ? ((y - yoff) * height / PANEL_HEIGHT) : (y - yoff);
		if (sy < 0 || sy >= height)
			continue;
		const u32 *const s = &m_fp_bitmap.pix(sy);
		u32 *const d = &bitmap.pix(y);
		for (int x = std::max(cliprect.min_x, xoff); x <= std::min(cliprect.max_x, xoff + out_w - 1); x++)
		{
			const rgb_t c(s[x - xoff]);
			if (m_mono_panel)
			{
				// 64 grey levels
				const int i = ((c.r() * 77 + c.g() * 151 + c.b() * 28) >> 8) >> 2;
				const u8 g = pal6bit(i);
				d[x] = rgb_t(g, g, g);
			}
			else
			{
				d[x] = c;
			}
		}
	}

	return 0;
}

// license:GPL-2.0+
// copyright-holders:Miodrag Milanovic,Karl-Ludwig Deisenhofer
/***************************************************************************

    DEC Rainbow 100 Color/Graphics Option

    Plugs into J7 on the system module.  NEC uPD7220 with external write
    logic, 384x240 with 16 colors or 800x240 with 4 colors out of 4096.

COLOR EMULATION (NEC 7220 + extra hardware)
-------------------------------------------

-------------------- Differences to VT240: ---------------------------------------------------
   - Registers of graphics option not directly mapped (indirect access via mode register)
   - write mask is 16 bits wide (not only 8)
   - scroll register is 8 bits wide - not 16.
   - no "LINE ERASE MODE", 7220 DMA lines are unused. No ZOOM hardware (factor must always be 1)

   Two modes: highres and medres mode (different bank length..?)
   - MEDRES: palette of 16 colors out of 4096.   384 x 240
   - HIGRES: palette of  4 colors out of 4096.   800 x 240
   Palette takes 2 byte per palette entry. CLUT ("color map") is 32 byte long.
------------------------------------------------------------------------------------------------

DEC 'R-M-B' COLOR CABLE VS. THE UNOFFICIAL 'R-G-B' MODE (a bit of history)
   (1) the standard DEC "color cable" connected the green gun of a VR241 to the mono output of the Rainbow
   (2) an unofficial DIY cable enabled R-G-B graphics + separate text

EMULATION SPECIFIC
   (1) COLOR_MONITOR reflects DEC's recommendation (R-M-B with VR241 above)
   (2) DUAL MONITOR enables both screens, even if onboard graphics has been accidently shut off
       (also helps debugging semi broken programs, for example Doodle).
   (3) AUTODETECT (DIP setting) snoops the color palette and chooses the correct 'wiring'

SCREEN 1 vs. SCREEN 2 IN EMULATION
   All GDC 7220 output is displayed on the right. Be it color or monochrome, Option Graphics output is on screen 2.
   If you select MONO_MONITOR via DIP, output from GDC will appear on screen 2 in 16 shades of grey.
   The type of monochrome monitor (VR-210 A, B or C) is selectable via another DIP (coarsly simulates a phosphor color).

BUGS
- GDC diagnostic disk fails on 9 of 13 tests (tests 4 and 6 - 13).

Details
a. (Rainbow driver) : interaction between DEC's external hardware and the NEC 7220 isn't fully understood (see page 173 of AA-AE36A)
   It is also unclear what port $50 actually does when it 'synchronizes R-M-W cycles'.
   For now, we provide sane defaults for both vector and bitmap units without disturbing display mode(s) or the NEC 7220.
b. the Hblank / Vblank ratio is plainly wrong (quick test / subtest #6),
c. IRQs are flagged as 'erratic' (quick test / subtest #12).
d. (7220) : incorrect fifo stati are handed out (GDC reports FIFO_EMPTY instead of _FULL when quick test #4 floods the queue)
e. (7220) : RDAT with MOD 2 used extensively here, but unimplemented (modes other than 0 undocumented by NEC / Intel)

UNIMPLEMENTED:
- Rainbow 100 A palette quirks (2 bit palette... applies to certain modes only)

UNKNOWN IMPLEMENTATION DETAILS:
1. READBACK (hard copy programs like JOBSDUMP definitely use it. See also GDC diagnostics).  VRAM_R...?

2. UNVERIFIED DIVIDERS (31.188 Mhz / 32) is at least close to 1 Mhz (as on the VT240, which uses a very similar design)

3. UPD7220 / CORE oddities

To obtain pixel exact graphics use 'Graphics Only' in Video Options and cmd.line switches -nowindow -aspect1 auto -nokeepaspect
(Over-Under or Side-by-Side modes always distorted on my 1600 x 900 laptop)

***************************************************************************/

#include "emu.h"
#include "pc100gfx.h"

#include "video/upd7220.h"

#include "emupal.h"
#include "screen.h"


namespace {

// Indirect Register, port $53, see page 181 of AA-AE36A (PDF):
// (actual values : see comments)
#define GDC_SELECT_WRITE_BUFFER  0x01 // 0xFE
#define GDC_SELECT_PATTERN_MULTIPLIER 0x02 // 0xFD
#define GDC_SELECT_PATTERN       0x04 // 0xFB
#define GDC_SELECT_FG_BG         0x08 // 0xF7
#define GDC_SELECT_ALU_PS        0x10 // 0xEF
#define GDC_SELECT_COLOR_MAP     0x20 // 0xDF
#define GDC_SELECT_MODE_REGISTER 0x40 // 0xBF
#define GDC_SELECT_SCROLL_MAP    0x80 // 0x7F

// MODE REGISTER
#define GDC_MODE_HIGHRES        0x01
#define GDC_MODE_VECTOR         0x02

// ( " ) READBACK OPERATION  (if ENABLE_WRITES = 0):
#define GDC_MODE_ENABLE_WRITES       0x10
#define GDC_MODE_READONLY_SCROLL_MAP 0x20

// ( " )  READBACK OPERATION  (plane select = bit mask in bits 2 + 3 of MODE register):
#define GDC_MODE_READBACK_PLANE_MASK 12
#define GDC_MODE_READBACK_PLANE_00  0x00
#define GDC_MODE_READBACK_PLANE_01  0x04
#define GDC_MODE_READBACK_PLANE_02  0x08
#define GDC_MODE_READBACK_PLANE_03  0x0c

#define GDC_MODE_ENABLE_VSYNC_IRQ 0x40
#define GDC_MODE_ENABLE_VIDEO   0x80

// ALU_PS REGISTER (bits 5 + 4):
#define ALU_PS_MODE_MASK 48
#define REPLACE_MODE    00
#define COMPLEMENT_MODE 16
#define OVERLAY_MODE    32

class pc100_graphics_device : public device_t, public device_rainbow_graphics_interface
{
public:
	pc100_graphics_device(machine_config const &mconfig, char const *tag, device_t *owner, u32 clock);

	// device_rainbow_graphics_interface implementation
	virtual u8 read(offs_t offset) override;
	virtual void write(offs_t offset, u8 data) override;
	virtual void graph_en_w(int state) override { m_graph_en = state; }
	virtual u8 monitor() const override;

protected:
	virtual void device_start() override ATTR_COLD;
	virtual void device_reset() override ATTR_COLD;
	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD;

private:
	UPD7220_DISPLAY_PIXELS_MEMBER(hgdc_display_pixels);
	u16 vram_r(offs_t offset);
	void vram_w(offs_t offset, u16 data);
	void vblank_irq(int state);

	void soft_reset();
	void reset_patterns();

	void upd7220_map(address_map &map) ATTR_COLD;

	// VIDEO LEVELS:  0 is 100 % output; F is 0 % output. Range of 0...255.
	// FULL RANGE video levels for 100-B model, taken from page 46 of PDF
	static constexpr u8 video_levels[16] = { 255, 217, 201, 186, 171, 156, 140, 125, 110, 97, 79, 66, 54, 31, 18, 0 };

	required_device<upd7220_device> m_hgdc;
	required_device<screen_device> m_screen;
	required_device<palette_device> m_palette;
	required_shared_ptr<u16> m_video_ram;

	u8 m_write_buffer[16]; // 16 x 8 bits for CPU, 8 x 16 for GDC
	u8 m_color_map[32];
	u8 m_scroll_buffer[256];

	u8 m_indirect_register;
	u8 m_mode_register;
	u8 m_scroll_index;
	u8 m_color_map_index;
	u8 m_write_buffer_index;
	u8 m_alu_ps_register;
	u8 m_fg_bg;
	u8 m_vpat, m_patmult, m_patcnt, m_patidx;

	u16 m_write_mask;

	bool m_graph_en;        // 1 = monochrome output taken from this card
	u8 m_monitor_suggested;

	// logging only
	int m_last_message, m_last_mode, m_last_readback, m_last_scroll_index;
};


pc100_graphics_device::pc100_graphics_device(machine_config const &mconfig, char const *tag, device_t *owner, u32 clock)
	: device_t(mconfig, PC100_GRAPHICS, tag, owner, clock)
	, device_rainbow_graphics_interface(mconfig, *this)
	, m_hgdc(*this, "upd7220")
	, m_screen(*this, "screen")
	, m_palette(*this, "palette")
	, m_video_ram(*this, "vram")
	, m_graph_en(false)
	, m_last_message(0)
	, m_last_mode(0)
	, m_last_readback(0)
	, m_last_scroll_index(0)
{
}

void pc100_graphics_device::device_start()
{
	std::fill(std::begin(m_write_buffer), std::end(m_write_buffer), 0);
	std::fill(std::begin(m_color_map), std::end(m_color_map), 0);
	std::fill(std::begin(m_scroll_buffer), std::end(m_scroll_buffer), 0);

	m_mode_register = 0;
	m_vpat = m_patmult = m_patcnt = m_patidx = 0;
	m_monitor_suggested = rainbow_graphics_slot_device::MONITOR_COLOR;

	save_item(NAME(m_write_buffer));
	save_item(NAME(m_color_map));
	save_item(NAME(m_scroll_buffer));
	save_item(NAME(m_indirect_register));
	save_item(NAME(m_mode_register));
	save_item(NAME(m_scroll_index));
	save_item(NAME(m_color_map_index));
	save_item(NAME(m_write_buffer_index));
	save_item(NAME(m_alu_ps_register));
	save_item(NAME(m_fg_bg));
	save_item(NAME(m_vpat));
	save_item(NAME(m_patmult));
	save_item(NAME(m_patcnt));
	save_item(NAME(m_patidx));
	save_item(NAME(m_write_mask));
	save_item(NAME(m_graph_en));
	save_item(NAME(m_monitor_suggested));
}

void pc100_graphics_device::device_reset()
{
	soft_reset();
	reset_patterns();

	std::fill(std::begin(m_color_map), std::end(m_color_map), 0);
	m_color_map_index = 0;
}

u8 pc100_graphics_device::monitor() const
{
	if ((m_monitor_suggested < rainbow_graphics_slot_device::MONITOR_MONO) || (m_monitor_suggested > rainbow_graphics_slot_device::MONITOR_DUAL))
		return rainbow_graphics_slot_device::MONITOR_COLOR;
	return m_monitor_suggested;
}


// It * should be * OK to RESET the SCROLL_BUFFER and the COLOR_MAP (at least with WELL WRITTEN programs)

// Situation less clear for vector mode (some programs work extensively * before * the option reset)

// RESETS the PATTERN TO DEFAULT.
// NOTE 2: m_patmult  MUST BE LOADED BEFORE !!
void pc100_graphics_device::reset_patterns()
{
	m_vpat = 0xff;
	if (m_patmult == 0)
		m_patmult = 0x01;
	if (m_patcnt == 0)
		m_patcnt = m_patmult;
	if (m_patidx == 0)
		m_patidx = 7;
}

// used on machine reset and by writes to port 50h
void pc100_graphics_device::soft_reset()
{
	irq_w(0);
	m_monitor_suggested = monitor_config();
	m_indirect_register = 0;
	m_color_map_index = 0;
	for (int i = 0; i < 256; i++)
		m_scroll_buffer[i] = i;
	m_scroll_index = 0;
	m_write_buffer_index = 0;
	m_write_mask = 0x00;
	m_alu_ps_register = 0x0f;
	m_fg_bg = 0xf0;
	m_mode_register &= GDC_MODE_VECTOR | GDC_MODE_HIGHRES | GDC_MODE_ENABLE_WRITES | GDC_MODE_READONLY_SCROLL_MAP;
	m_mode_register |= GDC_MODE_ENABLE_VIDEO;
	logerror("** OPTION GRFX. RESET **\n");
}


UPD7220_DISPLAY_PIXELS_MEMBER( pc100_graphics_device::hgdc_display_pixels )
{
	const rgb_t *paletteX = m_palette->palette()->entry_list_raw();

	u16 plane0, plane1, plane2, plane3;
	u8 pen;

	if (!m_graph_en && (monitor_config() != rainbow_graphics_slot_device::MONITOR_DUAL))
	{
		for (int xi = 0; xi < 16; xi++) // blank screen when VT102 output active (..)
		{
			if (bitmap.cliprect().contains(x + xi, y))
				bitmap.pix(y, x + xi) = 0;
		}
		return; // no output from graphics option
	}

	// ********************* GET BITMAP DATA FOR 4 PLANES ***************************************
	// _READ_ BIT MAP  from 2 or 4 planes (plane 0 is least, plane 3 most significant). See page 42 / 43
	if (m_mode_register & GDC_MODE_HIGHRES)
	{
		address = ( m_scroll_buffer[ ((address & 0x7FC0) >> 7) & 0xff ] << 7) |  (address & 0x7F);
		plane0 = m_video_ram[((address & 0x3fff) + 0x0000)];
		plane1 = m_video_ram[((address & 0x3fff) + 0x8000)];
		plane2 = plane3 = 0;
	}
	else
	{
		address = ( m_scroll_buffer[ ((address & 0x3FC0) >> 7) & 0xff ] << 7) |  (address & 0x7F);
		// MED.RESOLUTION (4 planes, 4 color bits, 16 color map entries / 16 -or 4- MONOCHROME SHADES)
		plane0 = m_video_ram[((address & 0x1fff) + 0x00000)];
		plane1 = m_video_ram[((address & 0x1fff) + 0x08000)];
		plane2 = m_video_ram[((address & 0x1fff) + 0x10000)];
		plane3 = m_video_ram[((address & 0x1fff) + 0x18000)];
	}

	bool mono = (m_monitor_suggested == rainbow_graphics_slot_device::MONITOR_MONO) ? true : false; // 1 = MONO, 2 = COLOR, 3 = DUAL MONITOR; 4 = AUTO

	for (int xi = 0; xi < 16; xi++)
	{
		pen = BIT(plane0 ,xi) |
			 (BIT(plane1 ,xi) << 1) |
			 (BIT(plane2 ,xi) << 2) |
			 (BIT(plane3 ,xi) << 3);

		if (bitmap.cliprect().contains(x + xi, y))
			bitmap.pix(y, x + xi) = paletteX[mono ? (pen + 16) : pen];
	}
}

// NEC7220 Vsync IRQ ***************************************** GDC

// VERIFY: SCROLL_MAP & COLOR_MAP are updated at the next VSYNC (not immediately)... Are there more registers?
void pc100_graphics_device::vblank_irq(int state)
{
	// VERIFICATION NEEDED: IRQ raised before or after new palette loaded...?
	if (m_mode_register & GDC_MODE_ENABLE_VSYNC_IRQ) // 0x40
		irq_w(1);
	else
		irq_w(0);

	m_monitor_suggested = monitor_config();
	if (m_monitor_suggested < 1 || m_monitor_suggested > 3)
		m_monitor_suggested = rainbow_graphics_slot_device::MONITOR_COLOR;

	int mono_sum = 0;
	int green_sum = 0;
	for (u8 xi = 0; xi < 16; xi++) // DELAYED LOAD OF PALETTE ...
	{
		u8 colordata1  = m_color_map[xi];
		u8 colordata2 = m_color_map[xi + 16];      // Does it matter if the palette is incomplete...?

		//              Color map:  32 x 8
		//              2nd 16 Byte     1st 16 Bytes (colordata1)
		//              -----------     ------------
		//              7..4  3..0      7..4  3..0
		//              Mono  Blue      Red   Green
		// NOTE: 2nd 16 BYTES ARE MONO PALETTE, 1st 16 ARE COLOR PALETTE * HERE * (on the VT240 driver, it is the other way round)

		u8 mono = (colordata2 & 0xF0) >> 4;  // FIXME: limit palette in appropriate modes on 100-A
		mono_sum += mono;

		u8 blue = (colordata2 & 0x0F);

		u8 red  = (colordata1 & 0xF0) >> 4;
		u8 green =(colordata1 & 0x0F);
		green_sum += green;

		switch (m_monitor_suggested)
		{
		case rainbow_graphics_slot_device::MONITOR_MONO:
			switch (mono_type()) //  - monochrome monitor (phosphor) type  (1,2,3)
			{
			case 1: // BLACK & WHITE
				m_palette->set_pen_color(xi + 16, pal4bit(mono), pal4bit(mono), pal4bit(mono) );
				break;

			case 2: // GREEN SHADES. Hand picked value from vtvideo coarsly transformed into a RGB value:
				red   = u8( ( 35.0f / 100.0f) *  ( video_levels[ mono ] / 2.55f) );
				green = u8( (145.0f / 100.0f) *  ( video_levels[ mono ] / 2.55f) );
				blue  = u8( ( 75.0f / 100.0f) *  ( video_levels[ mono ] / 2.55f) );
				m_palette->set_pen_color(xi + 16, rgb_t( red, green, blue) );
				break;

			case 3: // AMBER. Assumption: "normal" value at 80 % is 213, 146, 82 (decimal)
				red   = u8( (213.0f / 100.0f) *  ( video_levels[ mono ] / 2.55f) );
				green = u8( (146.0f / 100.0f) *  ( video_levels[ mono ] / 2.55f) );
				blue  = u8( ( 82.0f / 100.0f) *  ( video_levels[ mono ] / 2.55f) );
				m_palette->set_pen_color(xi + 16, rgb_t( red, green, blue) );
				break;
			}
			break;

		case rainbow_graphics_slot_device::MONITOR_COLOR:
			if (!(m_mode_register & GDC_MODE_ENABLE_VIDEO))
				red = blue = 0; // Page 21 of AA-AE36A (PDF) explains why

			m_palette->set_pen_color(xi, pal4bit(red) , pal4bit(mono) , pal4bit(blue));
			break;

		case rainbow_graphics_slot_device::MONITOR_DUAL:
			m_palette->set_pen_color(xi, pal4bit(red), pal4bit(green), pal4bit(blue));
			break;
		}
	} // palette (loop)

	if (green_sum > 0 && green_sum == mono_sum) // (R-G-B + M) palette (split cable). Examples: PACMAN, AutoCad
	{
		if (m_monitor_suggested == rainbow_graphics_slot_device::MONITOR_MONO)
			logerror("\n[HINT: COLOR PALETTE DETECTED - SUITABLE FOR DUAL MONITOR] ");
		if (monitor_config() == rainbow_graphics_slot_device::MONITOR_AUTODETECT)
			m_monitor_suggested = rainbow_graphics_slot_device::MONITOR_DUAL;
	}

	if (green_sum == 0 && mono_sum > 0)  // No green = original DEC spec. Example: NLANDER. All older libaries use R-M-B.
	{
		if (monitor_config() == rainbow_graphics_slot_device::MONITOR_AUTODETECT)
			m_monitor_suggested = rainbow_graphics_slot_device::MONITOR_COLOR;
		if (m_monitor_suggested == rainbow_graphics_slot_device::MONITOR_DUAL)
			logerror("\n[HINT: SINGLE COLOR MONITOR ONLY!  GREEN MISSING => NO SPLIT CABLE]");
	}

} // 7220 vblank IRQ

// ********************************* NEC UPD7220 ***********************************************
// Readback mode: correct place?  Not for vector mode (really)...?

// NOTE: "More than one plane at a time can be enabled for a write operation; however,
//        only one plane can be enabled for a read operation at anyone time."

u16 pc100_graphics_device::vram_r(offs_t offset)
{
	if ((!(m_mode_register & GDC_MODE_VECTOR)) || machine().side_effects_disabled())  // (NOT VECTOR MODE)
	{
		// SCROLL_MAP IN BITMAP MODE ONLY...?
		if (m_mode_register & GDC_MODE_HIGHRES)
			offset = (m_scroll_buffer[(offset & 0x3FC0) >> 6] << 6) | (offset & 0x3F);
		else
			offset = (m_scroll_buffer[(offset & 0x1FC0) >> 6] << 6) | (offset & 0x3F);

		int readback_plane = 0;

		if (!(m_mode_register & GDC_MODE_ENABLE_WRITES)) // 0x10           // READBACK OPERATION - if ENABLE_WRITES NOT SET
		   readback_plane = (m_mode_register & GDC_MODE_READBACK_PLANE_MASK) >> 2; // READBACK PLANE 00..02, mask in bits 2+3

		return m_video_ram[ (offset & 0x7fff)  + (0x8000 * readback_plane)];
	}
	return 0xffff;
}

// NOTE: Rainbow has separate registers for fore and background.
void pc100_graphics_device::vram_w(offs_t offset, u16 data)
{
	if (m_mode_register & GDC_MODE_HIGHRES)
		offset = (m_scroll_buffer[(offset & 0x3FC0) >> 6] << 6) | (offset & 0x3F);
	else
		offset = (m_scroll_buffer[(offset & 0x1FC0) >> 6] << 6) | (offset & 0x3F);

	offset &= 0xffff; // same as in VT240?
	u16 chr = data; // VT240 : u8

	if (m_mode_register & GDC_MODE_VECTOR) // VT240 : if(SELECT_VECTOR_PATTERN_REGISTER)
	{
		chr = bitswap<8>(m_vpat, m_patidx, m_patidx, m_patidx, m_patidx, m_patidx, m_patidx, m_patidx, m_patidx);
		chr |= (chr << 8);
		if (m_patcnt-- == 0)
		{
			m_patcnt = m_patmult;
			if (m_patidx-- == 0)
				m_patidx = 7;
		}
	}
	else
	{
		chr = m_write_buffer[ m_write_buffer_index++ ];
		m_write_buffer_index &= 0xf;

		chr |= (m_write_buffer[m_write_buffer_index++] << 8);
		m_write_buffer_index &= 0xf;
	}

	if (m_mode_register & GDC_MODE_ENABLE_WRITES) // 0x10
	{
		// ALU_PS register: controls logic used in writing to the bitmap / inhibiting of writing to specified planes.
		//     plane select and logic operations on write buffer... (and more)  **** SEE  PAGE 36 ****
		int ps = m_alu_ps_register & 0x0F; // PLANE SELECT 0..3    // VT 240 : ~m_alu_ps_register & 3;
		u8 fore = ((m_fg_bg & 0xf0)) >> 4;
		u8 back =  (m_fg_bg & 0x0f);      // background : 0..3 confirmed, see p.39 AA-AE36A (PDF)

		for (int i = 0; i <= 3; i++)
		{
			if (BIT(ps, i)) // 1 means don't touch (bits already inverted)
			{
				u16 mem = m_video_ram[(offset & 0xffff) + (0x8000 * i)];

				u16 out = 0; // VT240 : u8
				for (int j = 0; j <= 15; j++)  // REPLACE MODE : one replaced by FG, zero by BG ( 16 instead of 8 bit on VT240 )
					out |= BIT(chr, j) ? ((fore & 1) << j) : ((back & 1) << j);

				switch ((m_alu_ps_register) & ALU_PS_MODE_MASK)
				{
				case OVERLAY_MODE: // (OR)
					out |= mem;
					break;

				case COMPLEMENT_MODE: // (XOR)
					out ^= ~mem;
					break;

				default: // ALL ELSE
					break;
				}

				if (!(m_mode_register & GDC_MODE_VECTOR)) // 0 : Text Mode and Write Mask Batch
					out = (out & ~m_write_mask) | (mem & m_write_mask);
				else
					out = (out & ~data) | (mem & data);

				if (m_mode_register & GDC_MODE_ENABLE_WRITES) // 0x10
					m_video_ram[(offset & 0xffff) + (0x8000 * i)] = out;
		   } // if plane selected

			fore >>= 1;
			back >>= 1;

		} // plane select (LOOP)
		return;
	} // if enable_writes
}

// (READ)
// Read  scroll buffer (see GDC Diagnostic Disk, SCROLL BUFFER test)
u8 pc100_graphics_device::read(offs_t offset)
{
	u8 data = 0;
	switch (offset)
	{
	case 0:
		data = m_mode_register; // ?
		break;

	case 1:
		if (m_indirect_register & GDC_SELECT_SCROLL_MAP ) // 0x80
		{
			// Documentation says it is always incremented (read and write):
			data = m_scroll_buffer[m_scroll_index++]; // // * READ * SCROLL_MAP ( 256 x 8 )
			m_scroll_index &= 0xFF; // 0...255  (CPU accesses 256 bytes)
			break;
		}
		else
			logerror("\n * UNEXPECTED CASE: READ REGISTER 50..55 with INDIRECT_REGISTER $%02x and OFFSET $%02x *", m_indirect_register, offset);
		break;

	case 6:
	case 7:
		data = m_hgdc->read(offset & 0x01);
		break;

	default:
		logerror("\n * UNHANDLED CASE: READ REGISTER 50..55 with INDIRECT_REGISTER $%02x and OFFSET $%02x *", m_indirect_register, offset);
		break;
	} // switch
	return data;
}

void pc100_graphics_device::write(offs_t offset, u8 data)
{
	switch (offset)
	{
	case 0: // Mode register must be reloaded following any write to port 50 (software reset).
		// FIXME: "Any write to this port also resynchronizes the
		//        read/modify/write memory cycles of the Graphics Option to those of the GDC." (?)

		if (data & 1) // PDF QV069 suggests 1 -> 0 -> 1. Most programs just set bit 0 (PACMAN).
		{
			// Graphics option software reset (separate from GDC reset...)
			soft_reset();
			reset_patterns();
		}
		break;

	case 1: //  51h = DATA loaded into (a register previously addressed by a write to 53h)
		if (m_indirect_register & GDC_SELECT_WRITE_BUFFER) // 0x01
		{
			m_write_buffer_index = 0;                   // (writing to 51h  CLEARS  the index counter)
			break;
		}

		if (m_indirect_register & GDC_SELECT_COLOR_MAP) // 0x20
		{
			m_color_map[m_color_map_index++] = ~data; // tilde data verified by DIAGNOSTIC!
			if (m_color_map_index == 32)
			{
				m_color_map_index = 0; // 0...31  (CPU accesses 32 bytes

				logerror("* COLOR MAP FULLY LOADED *\n");
				for (int zi = 0; zi < 16; zi++)
				{
					int g =  m_color_map[zi] & 0x0F;
					int r = (m_color_map[zi] & 0xF0) >> 4;

					int b =  m_color_map[zi + 16] & 0x0F;
					int m =  (m_color_map[zi + 16] & 0xF0) >> 4;
					logerror("[%d] %1x %1x %1x  %1x (1:1)\n", zi, r, g, b, m);
				}
				logerror("------------------------------\n");
			} // if all colors present
			break;
		}

		if (m_indirect_register & GDC_SELECT_SCROLL_MAP) // 0x80
		{
			if (!(m_mode_register & GDC_MODE_READONLY_SCROLL_MAP)) // ? READONLY / WRITE logic  correct...?
			{
				m_scroll_buffer[m_scroll_index] = data; // // WRITE TO SCROLL_MAP ( 256 x 8 )

				if (m_scroll_index == 255)
					logerror("---- SCROLL MAP FULLY LOADED ---*\n");
				m_scroll_index++;
				m_scroll_index &= 0xFF; // 0...255  (CPU accesses 256 bytes)
			}
			break;
		}

		// -----------------PATTERN + MULTIPLIER USED IN VECTOR MODE ONLY!
		// SEE PAGE 37 OF AA-AE36A (PDF).
		if (m_indirect_register & GDC_SELECT_PATTERN_MULTIPLIER) // 0x02
		{
			// On a Rainbow, 12 indicates a multiplier of 16-12 = 4 (example)
			m_patmult = 16 - (data & 15); // 4 bit register  // VT240: "patmult_w"
			break;
		}

		if (m_indirect_register & GDC_SELECT_PATTERN) // 0x04
		{
			// NOTE : Pattern Multiplier MUST BE LOADED before (!)
			m_vpat = data;
			break;
		}

		if (m_indirect_register & GDC_SELECT_FG_BG) // 0x08
		{
			m_fg_bg = data;  // Neither bitswap nor negated (and also not both)...
			break; //  Next: prepare FG / BG (4 bits each) + plane  in  ALU - PLANE_SELECT register.
		}

		if (m_indirect_register & GDC_SELECT_ALU_PS) // 0x10
		{
			m_alu_ps_register = ~data;  // Negated...
			break;
		}

		if (m_indirect_register & GDC_SELECT_MODE_REGISTER) // 0x40
		{
			m_mode_register =  data; // Neither bitswap nor negated (and also not both)...

			if (data & GDC_MODE_HIGHRES) // 0x01
			{
				if (m_last_message != 2)
				{
					m_last_message = 2;
					logerror("* HIGH RESOLUTION *\n");
				}
			}
			else
			{
				if (m_last_message != 3)
				{
					m_last_message = 3;
					logerror("MEDIUM RESOLUTION\n");
				}
			}

			if (m_last_mode != (data & GDC_MODE_VECTOR)) // 0x02
			{
				m_last_mode = data & GDC_MODE_VECTOR;
				if (data & GDC_MODE_VECTOR)
					logerror(" VECTOR MODE ");
				else
					logerror(" WORD MODE ");
			}

			if (m_last_readback != (data & GDC_MODE_ENABLE_WRITES)) // 0x10
			{
				m_last_readback = data & GDC_MODE_ENABLE_WRITES;
				if (data & GDC_MODE_ENABLE_WRITES) // 0x10
					logerror(" READBACK: OFF - ENABLE_WRITES ");
				else    // READBACK PLANE 00..02 - mask in bits 2+3:
					logerror(" READBACK MODE; plane = %02x ", m_mode_register & GDC_MODE_READBACK_PLANE_MASK); // unsure if PLANE is set... already?!
			}

			if (m_last_scroll_index != m_scroll_index)
			{
				m_last_scroll_index = m_scroll_index;
				if (data & GDC_MODE_READONLY_SCROLL_MAP) // 0x20
				   logerror(" SCROLL MAP READ_ONLY. Index : %02x ", m_scroll_index);
				else
				   logerror(" SCROLL MAP IS WRITABLE. Index : %02x ", m_scroll_index);
			}

			if (!(data & GDC_MODE_ENABLE_VSYNC_IRQ)) // 0x40
				irq_w(0); // also clears the interrupt

			// case 0x80 :  If this bit is a 1 red and blue outputs are enabled. If this bit is a 0 red and blue outputs are disabled (page 20 of AA-AE36A)
			break;
		} // GDC_SELECT_MODE_REGISTER

		logerror("\n* UNIMPLEMENTED CASE. MODE = %02x / m_indirect_register = %02x\n",m_mode_register, m_indirect_register);
		break;

	case 2:
		//  52h   Data written to this port is loaded into the Write Buffer
		//        While the CPU accesses the Write Buffer as sixteen 8-bit bytes,
		//        the GDC accesses the buffer as eight 16-bit words.
		//        A 16-bit Write Mask gives the GDC control over individual bits of a word.
		// --------------------  WRITE BUFFER USED IN WORD MODE ONLY !
		// "OUTPUT WRITE BUFFER IS THE INVERSE OF THE INPUT" (quote from 4-3 of the PDF)
		//  BITSWAP SEEMS NECESSARY (see digits in DOODLE)... !
		m_write_buffer[m_write_buffer_index++] = ~bitswap<8>(data, 0, 1, 2, 3, 4, 5, 6, 7);
		m_write_buffer_index &= 0xf; // write up to 16 bytes to port 52h.
		break;

	case 3: //  53h   Indirect Register; address selection for indirect addressing. See 51h.
		m_indirect_register = data ^ 0xff;

		// Index to WRITE_BUFFER is reset via dummy write to port 51h (not here!).

		if (m_indirect_register & GDC_SELECT_COLOR_MAP) // 0x20
			m_color_map_index = 0;                      // (also clears the index counter)
		// NEXT: 32 BYTE COLOR MAP, LOADED TO $51

		//if (m_indirect_register & GDC_SELECT_MODE_REGISTER) // 0x40
		//      logerror(" *** SELECT MODE REGISTER");

		if (m_indirect_register & GDC_SELECT_SCROLL_MAP) // 0x80
		{
			if (m_last_scroll_index != m_scroll_index)
			{
				m_last_scroll_index =  m_scroll_index;
				logerror(" *** SCROLL INDEX COUNTER RESET, old value = %d", m_scroll_index);
			}
			m_scroll_index = 0;                         // (also clears the index counter)
		}  // NEXT: LOAD 256 BYTE SCROLL MAP INTO $51
		break;

	// --------- WRITE MASK (2 x 8 = 16 bits) USED IN WORD MODE ONLY !
	// There is no specific order for the WRITE_MASK (according to txt/code samples in DEC's PDF).
	// NOTE: LOW <-> HI JUXTAPOSITION!
	case 4: // 54h   Write Mask LOW
		m_write_mask = ( bitswap<8>(data, 0, 1, 2, 3, 4, 5, 6, 7) << 8 )  | ( m_write_mask & 0x00FF );
		break;
	case 5: // 55h   Write Mask HIGH
		m_write_mask = ( m_write_mask & 0xFF00 ) | bitswap<8>(data, 0, 1, 2, 3, 4, 5, 6, 7);
		break;

	case 6:
	case 7:
		m_hgdc->write(offset & 0x01, data);
		break;
	} // switch

}


// Allocate 512 K (4 x 64 K x 16 bit) of memory (GDC):
void pc100_graphics_device::upd7220_map(address_map &map)
{
	map(0x00000, 0x3ffff).rw(FUNC(pc100_graphics_device::vram_r), FUNC(pc100_graphics_device::vram_w)).share("vram");
}

void pc100_graphics_device::device_add_mconfig(machine_config &config)
{
	// While the OSC frequency is confirmed, the divider is not (refresh rate is ~60 Hz with 32).
	UPD7220(config, m_hgdc, 31188000 / 32); // Duell schematics shows a 31.188 Mhz oscillator (confirmed by RFKA).
	m_hgdc->vsync_wr_callback().set(FUNC(pc100_graphics_device::vblank_irq));
	m_hgdc->set_addrmap(0, &pc100_graphics_device::upd7220_map);
	m_hgdc->set_display_pixels(FUNC(pc100_graphics_device::hgdc_display_pixels));
	m_hgdc->set_screen(m_screen);

	PALETTE(config, m_palette).set_entries(32);

	SCREEN(config, m_screen);
	m_screen->set_video_attributes(VIDEO_UPDATE_AFTER_VBLANK | VIDEO_ALWAYS_UPDATE);

	// VR241 color monitor is specified for 20 MHz bandwidth ( 60 Hz / 15.72 kHz horizontal rate )
	// - sufficient for 800 x 240 non-interlaced at 60 Hz (non interlaced).
	//m_screen->set_raw(31188000 / 2 , 992, 0, 800, 262, 0, 240);

	// Alternate configuration:
	m_screen->set_raw(31188000 / 4 , 496, 0, 400, 262, 0, 240);

	m_screen->set_screen_update("upd7220", FUNC(upd7220_device::screen_update));
}

} // anonymous namespace


DEFINE_DEVICE_TYPE_PRIVATE(PC100_GRAPHICS, device_rainbow_graphics_interface, pc100_graphics_device, "pc100gfx", "DEC Rainbow 100 Color/Graphics Option")

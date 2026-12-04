// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    Commodore PC 10-III / PC 20-III on-board video (Paradise PVC4)

    The Paradise PVC4 (Western Digital) is a "video card on a chip": CGA,
    MDA, Hercules 720x348, Plantronics ColorPlus and AT&T 6300 / Olivetti
    M24 400 line modes with a built-in 6845 compatible CRTC. The PC 10-III
    sets it up as a monochrome or as a color adapter by rear panel switch 2.

    Registers (X = B in monochrome, D in color mode):
      3X0-3X7  CRTC index and data (R0-R12 can be write protected)
      3X8      mode register, read/write; two consecutive reads unlock the
               configuration and Paradise registers for the next write
      3D9      color select (3B9 access in monochrome mode presets the light
               pen latch)
      3XA      status (read), configuration register (write, locked)
      3XB      Paradise register (write, locked), clears the light pen latch
      3DC      presets the light pen latch
      3DD      Plantronics ColorPlus register
      3DE      AT&T/M24 register
      3BF      Hercules register
    The Paradise and configuration registers are loaded at reset from pull-up
    and pull-down resistors on the video address and data lines, the
    PC 10-III values are not known, they are configurable here.

    The 132 column modes ("Alpha132") are set up by Commodore's VSET utility
    (AGA video setup): it writes a register of the board, not of the PVC4,
    at 3BAh (write, monochrome) or 3DFh (color, the same bits shifted left by
    one) without the unlock sequence:
      bit 6 (3DFh bit 7)  set by VSET together with the other bits, unknown
      bit 3 (3DFh bit 4)  132 columns, 24 MHz dot clock, 8 pixel cells
    The board enables or disables the adapter through its configuration
    register at 230h ("AUTOCONFIG": the BIOS leaves it off when it finds an
    expansion card of the same kind).

    The picture is drawn line by line, register and memory changes take
    effect from the current beam position on.

    Character generator 318086-0x (32 KiB), 16 bytes per character, pixels
    stored LSB first:
      A14       character set: 0 Scandinavian (code page 865), 1 USA (437)
      A13       CA13, alternate font selected by the AT&T/M24 register;
                this half has the 8x8 and the 9x14 fonts swapped
      A12       character code bit 7
      A11       0 MDA font (9x14 cells), 1 CGA font (8x8 cells)
      A10-A4    character code bits 6-0
      A3-A0     row

    Documentation: Paradise PVC4 data sheet; Commodore PC 10-III / PC 20-III
    technical manual and user's manual, appendix L (video modes)

    TODO:
    - the font used in 132 column mode is a guess: the monochrome 9x14
      font (without the 9th column) when the character cells are taller
      than 8 lines, the 8x8 font otherwise
    - AT&T 400 line text: the character rows are taken as twice the CRTC
      row plus the double scan line, the PC 10-III ROM has no 8x16 font
    - VSET's "emulation text" mode (E80)
    - light pen strobe and switch inputs
    - the border is drawn right of and below the display, like the 6845
      sync positions place it
    - the composite color decoding is a simple model, the color carrier
      phase does not depend on the horizontal sync position

***************************************************************************/

#include "emu.h"
#include "pc10iii_v.h"

#include <numbers>

#define LOG_REGS (1U << 1)

//#define VERBOSE (LOG_GENERAL | LOG_REGS)
#include "logmacro.h"


DEFINE_DEVICE_TYPE(PC10III_VIDEO, pc10iii_video_device, "pc10iii_video", "Commodore PC 10-III on-board video (Paradise PVC4)")


namespace {

// PVC4 clock inputs
constexpr XTAL CLOCK0(14'318'181); // CGA, Plantronics
constexpr XTAL CLOCK1(16'257'000); // MDA, Hercules
constexpr XTAL CLOCK2(24'000'000); // high speed (AT&T/M24, 132 columns)

} // anonymous namespace


pc10iii_video_device::pc10iii_video_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock) :
	device_t(mconfig, PC10III_VIDEO, tag, owner, clock),
	device_palette_interface(mconfig, *this),
	m_screen(*this, "screen"),
	m_crtc(*this, "crtc"),
	m_monitor(*this, "MONITOR"),
	m_straps(*this, "STRAPS"),
	m_chargen(*this, finder_base::DUMMY_TAG),
	m_mono(false),
	m_enable(true),
	m_charset(0x4000),
	m_charbank(0),
	m_mode(0),
	m_hgc_config(0),
	m_color_select(0),
	m_plantronics(0),
	m_att(0),
	m_paradise(0),
	m_config(CNF_200),
	m_ext(0),
	m_unlock(0),
	m_lpen(false),
	m_crtc_index(0),
	m_hsync(false),
	m_vsync(false),
	m_video_toggle(0),
	m_frame(0),
	m_hpixels(8),
	m_dots(8),
	m_scan(1),
	m_dotclock(CLOCK0.value())
{
	std::fill(std::begin(m_crtc_reg), std::end(m_crtc_reg), 0);
}


static INPUT_PORTS_START( pc10iii_video )
	PORT_START("MONITOR")
	PORT_CONFNAME( 0x03, 0x00, "Color monitor" )
	PORT_CONFSETTING(    0x00, "RGBI" )
	PORT_CONFSETTING(    0x01, "Composite color (JMP614 in)" )
	PORT_CONFSETTING(    0x02, "Composite monochrome (JMP614 out)" )

	// PVC4 configuration loaded at reset from pull-ups and pull-downs, unknown for the PC 10-III
	PORT_START("STRAPS")
	PORT_CONFNAME( 0x01, 0x00, "Video enable bit (PVC4 flicker override)" )
	PORT_CONFSETTING(    0x00, "Ignored, display always on" )
	PORT_CONFSETTING(    0x01, "Honored, like IBM CGA/MDA" )
	PORT_CONFNAME( 0x02, 0x00, "Scan lines (PVC4 configuration)" )
	PORT_CONFSETTING(    0x00, "IBM CGA 200 lines" )
	PORT_CONFSETTING(    0x02, "AT&T/M24 400 lines" )
	PORT_CONFNAME( 0x04, 0x00, "Border area (PVC4 configuration)" )
	PORT_CONFSETTING(    0x00, DEF_STR( Off ) )
	PORT_CONFSETTING(    0x04, DEF_STR( On ) )
	PORT_CONFNAME( 0x08, 0x08, "Character width (PVC4 Paradise register)" )
	PORT_CONFSETTING(    0x00, "8 dots" )
	PORT_CONFSETTING(    0x08, "9 dots" )
	PORT_CONFNAME( 0x10, 0x00, "Olivetti monitor type (PVC4 Paradise register)" )
	PORT_CONFSETTING(    0x00, "Color" )
	PORT_CONFSETTING(    0x10, "Monochrome" )
	PORT_CONFNAME( 0x20, 0x00, "Plantronics and AT&T registers (PVC4 Paradise register)" )
	PORT_CONFSETTING(    0x00, DEF_STR( On ) )
	PORT_CONFSETTING(    0x20, DEF_STR( Off ) )
	PORT_CONFNAME( 0x40, 0x00, "40 column modes (PVC4 Paradise register)" )
	PORT_CONFSETTING(    0x00, DEF_STR( On ) )
	PORT_CONFSETTING(    0x40, "Off, always 80 columns" )
INPUT_PORTS_END

ioport_constructor pc10iii_video_device::device_input_ports() const
{
	return INPUT_PORTS_NAME( pc10iii_video );
}


void pc10iii_video_device::device_add_mconfig(machine_config &config)
{
	SCREEN(config, m_screen);
	m_screen->set_raw(CLOCK0, 912, 0, 640, 262, 0, 200);
	m_screen->set_screen_update(FUNC(pc10iii_video_device::screen_update));

	// the built-in CRTC provides the timing, the light pen latch and the sync status bits
	MC6845(config, m_crtc, CLOCK0 / 8);
	m_crtc->set_char_width(8);
	m_crtc->out_hsync_callback().set(FUNC(pc10iii_video_device::hsync_w));
	m_crtc->out_vsync_callback().set(FUNC(pc10iii_video_device::vsync_w));
}


void pc10iii_video_device::device_start()
{
	// CGA colors (RGBI, with dark yellow turned into brown by the monitor)
	for (unsigned i = 0; i < 16; i++)
	{
		u8 const intensity = BIT(i, 3) ? 0x55 : 0x00;
		u8 const r = (BIT(i, 2) ? 0xaa : 0x00) + intensity;
		u8 g = (BIT(i, 1) ? 0xaa : 0x00) + intensity;
		u8 const b = (BIT(i, 0) ? 0xaa : 0x00) + intensity;
		if (i == 6)
			g = 0x55;
		set_pen_color(i, rgb_t(r, g, b));
	}

	// monochrome monitor
	set_pen_color(PEN_MONO + 0, rgb_t(0x00, 0x00, 0x00));
	set_pen_color(PEN_MONO + 1, rgb_t(0x00, 0x55, 0x00));
	set_pen_color(PEN_MONO + 2, rgb_t(0x00, 0xaa, 0x00));
	set_pen_color(PEN_MONO + 3, rgb_t(0x00, 0xff, 0x00));

	m_line.resize(4096);
	m_signal.resize(4096 * 4 + 16);
	for (unsigned k = 0; k < 8; k++)
	{
		m_carrier_cos[k] = cosf(2.0f * std::numbers::pi_v<float> * k / 8.0f);
		m_carrier_sin[k] = sinf(2.0f * std::numbers::pi_v<float> * k / 8.0f);
	}

	m_vram = std::make_unique<u8[]>(0x10000);
	std::fill_n(m_vram.get(), 0x10000, 0);

	save_pointer(NAME(m_vram), 0x10000);
	save_item(NAME(m_mono));
	save_item(NAME(m_enable));
	save_item(NAME(m_charset));
	save_item(NAME(m_charbank));
	save_item(NAME(m_mode));
	save_item(NAME(m_hgc_config));
	save_item(NAME(m_color_select));
	save_item(NAME(m_plantronics));
	save_item(NAME(m_att));
	save_item(NAME(m_paradise));
	save_item(NAME(m_config));
	save_item(NAME(m_ext));
	save_item(NAME(m_unlock));
	save_item(NAME(m_lpen));
	save_item(NAME(m_crtc_index));
	save_item(NAME(m_crtc_reg));
	save_item(NAME(m_hsync));
	save_item(NAME(m_vsync));
	save_item(NAME(m_video_toggle));
	save_item(NAME(m_frame));
	save_item(NAME(m_hpixels));
	save_item(NAME(m_dots));
	save_item(NAME(m_scan));
	save_item(NAME(m_dotclock));
}

void pc10iii_video_device::device_reset()
{
	reset_registers();
}

void pc10iii_video_device::reset_registers()
{
	// the Paradise and configuration registers are loaded from the straps
	u8 const straps = m_straps->read();
	m_paradise = (m_mono ? PAR_MONO : 0x00)
			| (BIT(straps, 0) ? PAR_VIDEOEN : 0x00)
			| (BIT(straps, 3) ? PAR_9DOT : 0x00)
			| (BIT(straps, 4) ? PAR_OLIMONO : 0x00)
			| (BIT(straps, 5) ? PAR_NOPLANT : 0x00)
			| (BIT(straps, 6) ? PAR_80COL : 0x00);
	m_config = (BIT(straps, 1) ? 0x00 : CNF_200) | (BIT(straps, 2) ? CNF_BORDER : 0x00) | 0x03;

	m_mode = 0;
	m_hgc_config = 0;
	m_color_select = 0;
	m_plantronics = 0;
	m_att = 0;
	m_ext = 0;
	m_unlock = 0;
	m_lpen = false;
	update_geometry();
}


void pc10iii_video_device::set_mono(bool mono)
{
	m_mono = mono;
	m_paradise = (m_paradise & ~PAR_MONO) | (mono ? PAR_MONO : 0x00);
	m_mode = 0;
	m_hgc_config = 0;
	m_plantronics = 0; // cleared in monochrome mode
	m_att = 0;
	m_ext = 0;
	update_geometry();
}

void pc10iii_video_device::set_paradise(u8 data)
{
	LOGMASKED(LOG_REGS, "Paradise register %02x\n", data);
	bool const mono = data & PAR_MONO;
	m_paradise = data;
	if (mono != m_mono)
	{
		// I/O mapping changed: like selecting the other adapter
		m_mono = mono;
		m_mode = 0;
		m_hgc_config = 0;
		m_ext = 0;
	}
	if (m_mono || (data & PAR_NOPLANT))
	{
		m_plantronics = 0;
		m_att = 0;
	}
	update_geometry();
}


bool pc10iii_video_device::video_on() const
{
	// with the flicker override the video enable bit is forced on
	return m_enable && (!(m_paradise & PAR_VIDEOEN) || (m_mode & (m_mono ? MMODE_VIDEO : CMODE_VIDEO)));
}

u32 pc10iii_video_device::select_clock() const
{
	// clock selection table of the data sheet
	bool const gfx = m_mode & CMODE_GFX; // bit 1 in both mode registers
	bool const cnf200 = m_config & CNF_200;
	if ((m_ext & EXT_132) || (m_paradise & PAR_CLOCK2))
		return CLOCK2.value();
	if (!gfx && (m_paradise & PAR_9DOT) && !cnf200)
		return CLOCK2.value();
	if (m_paradise & PAR_MONO)
		return CLOCK1.value();
	if (!cnf200)
		return CLOCK1.value();
	return CLOCK0.value();
}

void pc10iii_video_device::update_geometry()
{
	m_dotclock = select_clock();

	if (m_mono)
	{
		if (m_mode & MMODE_GFX)
			m_hpixels = m_dots = 16; // Hercules
		else if (m_dotclock == CLOCK2.value())
			m_hpixels = m_dots = 8;  // 132 columns
		else
			m_hpixels = m_dots = (m_paradise & PAR_9DOT) ? 9 : 8;
		m_scan = 1;
	}
	else
	{
		bool const hires = (m_mode & CMODE_HIRES) || (m_paradise & PAR_80COL);
		m_hpixels = ((m_mode & CMODE_GFX) && (m_mode & CMODE_640)) ? 16 : 8;
		m_dots = hires ? 8 : 16; // the 40 column modes divide the clock by two
		m_scan = att_400() ? 2 : 1;
	}

	// the CRTC counts lines of the double scanned picture once
	u32 const charclock = m_dotclock / m_dots;
	m_crtc->set_unscaled_clock(charclock / m_scan);
	m_crtc->set_hpixels_per_column(m_hpixels);

	unsigned const rows = (m_crtc_reg[9] & 0x1f) + 1;
	unsigned const htotal = (m_crtc_reg[0] + 1) * m_hpixels;
	unsigned const vtotal = (((m_crtc_reg[4] & 0x7f) + 1) * rows + (m_crtc_reg[5] & 0x1f)) * m_scan;
	unsigned hvis = m_crtc_reg[1] * m_hpixels;
	unsigned vvis = (m_crtc_reg[6] & 0x7f) * rows * m_scan;
	if (!m_mono && (m_config & CNF_BORDER))
	{
		hvis = std::max(hvis, std::min<unsigned>(m_crtc_reg[2] * m_hpixels, htotal));
		vvis = std::max(vvis, std::min<unsigned>((m_crtc_reg[7] & 0x7f) * rows * m_scan, vtotal));
	}

	if (!m_crtc_reg[0] || !hvis || !vvis || (hvis > htotal) || (vvis > vtotal) || (htotal > m_line.size()))
		return; // not set up yet

	rectangle const visarea(0, hvis - 1, 0, vvis - 1);
	attotime const period = attotime(0, HZ_TO_ATTOSECONDS(charclock * m_hpixels) * htotal * vtotal);
	if ((m_screen->width() != htotal) || (m_screen->height() != vtotal) || (m_screen->visible_area() != visarea) || (m_screen->frame_period() != period))
		m_screen->configure(htotal, vtotal, visarea, period);
}

void pc10iii_video_device::hsync_w(int state)
{
	m_hsync = state;
}

void pc10iii_video_device::vsync_w(int state)
{
	m_vsync = state;
	if (state)
		m_frame++;
}


//**************************************************************************
//  BUS INTERFACE
//**************************************************************************

bool pc10iii_video_device::mem_decoded(offs_t offset) const
{
	if (!m_enable)
		return false;

	if (m_mono)
		return (offset < 0x8000) || (m_hgc_config & HCFG_PG1EN); // Hercules page 1 overlaps the CGA memory
	else
		return offset >= 0x8000;
}

u8 pc10iii_video_device::mem_r(offs_t offset)
{
	if (m_mono)
		return m_vram[offset & 0xffff];

	// Plantronics plane select: the CPU sees plane 1 at B8000h and plane 0 at BC000h
	offs_t index = offset & 0x7fff;
	if ((m_plantronics & PLANT_SWAP) && (m_plantronics & (PLANT_640X4 | PLANT_320X16)))
		index ^= 0x4000;
	return m_vram[index];
}

void pc10iii_video_device::mem_w(offs_t offset, u8 data)
{
	// the picture is drawn line by line, the beam sees the memory as it is when it gets there
	m_screen->update_partial(m_screen->vpos());

	if (m_mono)
	{
		m_vram[offset & 0xffff] = data;
		return;
	}

	offs_t index = offset & 0x7fff;
	if ((m_plantronics & PLANT_SWAP) && (m_plantronics & (PLANT_640X4 | PLANT_320X16)))
		index ^= 0x4000;
	m_vram[index] = data;
}

bool pc10iii_video_device::io_decoded(offs_t offset) const
{
	if (!m_enable)
		return false;

	if (m_mono)
		return (offset <= 0x0b) || (offset == 0x0f); // 3BCh-3BEh belong to the parallel port
	else
		return (offset >= 0x20) && (offset <= 0x2f);
}

u8 pc10iii_video_device::io_r(offs_t offset)
{
	bool const se = !machine().side_effects_disabled();
	unsigned const reg = offset & 0x0f;
	u8 data = 0xff;
	u8 unlock = 0;

	switch (reg)
	{
	case 0x1: case 0x3: case 0x5: case 0x7:
		data = m_crtc->register_r();
		break;

	case 0x8:
		// mode register; two reads in succession unlock the configuration and Paradise registers
		data = m_mode;
		unlock = std::min<u8>(m_unlock + 1, 2);
		break;

	case 0x9:
		if (m_mono && se)
		{
			m_lpen = true; // 3B9h presets the light pen latch
			m_crtc->assert_light_pen_input();
		}
		break;

	case 0xa:
		if (m_mono)
		{
			// bit 0 horizontal retrace, bit 1 light pen trigger, bit 2 light pen switch off,
			// bit 3 video, bit 4 IBM mode, bit 7 vertical retrace (active low, Hercules)
			if (se)
				m_video_toggle ^= 0x08;
			data = 0x74 | (m_hsync ? 0x01 : 0x00) | (m_lpen ? 0x02 : 0x00) | m_video_toggle | (m_vsync ? 0x00 : 0x80);
		}
		else
		{
			// bit 0 display inactive, bit 1 light pen trigger, bit 2 light pen switch off,
			// bit 3 vertical retrace, bit 4 IBM mode (0 = AT&T/M24 mode)
			data = 0xe4 | ((m_hsync || m_vsync) ? 0x01 : 0x00) | (m_lpen ? 0x02 : 0x00) | (m_vsync ? 0x08 : 0x00) | (att_400() ? 0x00 : 0x10);
		}
		break;

	case 0xb:
		if (se)
			m_lpen = false; // clear light pen latch
		break;

	case 0xc:
		if (!m_mono && se)
		{
			m_lpen = true; // 3DCh presets the light pen latch
			m_crtc->assert_light_pen_input();
		}
		break;
	}

	if (se)
		m_unlock = unlock;
	return data;
}

void pc10iii_video_device::io_w(offs_t offset, u8 data)
{
	// register changes take effect from the current line on, e.g. software that turns the
	// video off while scrolling only blanks the lines drawn in the meantime
	m_screen->update_partial(m_screen->vpos());

	unsigned const reg = offset & 0x0f;
	bool const unlocked = m_unlock == 2;
	m_unlock = 0;

	switch (reg)
	{
	case 0x0: case 0x2: case 0x4: case 0x6:
		crtc_address_w(data);
		break;

	case 0x1: case 0x3: case 0x5: case 0x7:
		crtc_register_w(data);
		break;

	case 0x8:
		if (m_mono)
		{
			LOGMASKED(LOG_REGS, "mono mode %02x\n", data);
			if (!(m_hgc_config & HCFG_GFXEN))
				data &= ~MMODE_GFX;
			if (!(m_hgc_config & HCFG_PG1EN))
				data &= ~MMODE_PG1;
		}
		else
		{
			LOGMASKED(LOG_REGS, "color mode %02x\n", data);
			if (!(data & CMODE_GFX))
				m_plantronics = 0; // cleared by alpha mode
		}
		m_mode = data;
		update_geometry();
		break;

	case 0x9:
		if (m_mono)
		{
			m_lpen = true;
			m_crtc->assert_light_pen_input();
		}
		else
		{
			m_color_select = data;
		}
		break;

	case 0xa:
		if (unlocked)
		{
			LOGMASKED(LOG_REGS, "configuration register %02x\n", data);
			m_config = data;
			update_geometry();
		}
		else if (m_mono)
		{
			ext_w(data); // Commodore register
		}
		break;

	case 0xb:
		if (unlocked)
			set_paradise(data);
		else
			m_lpen = false;
		break;

	case 0xc:
		if (!m_mono)
		{
			m_lpen = true;
			m_crtc->assert_light_pen_input();
		}
		break;

	case 0xd:
		if (!m_mono && !(m_paradise & PAR_NOPLANT))
		{
			LOGMASKED(LOG_REGS, "Plantronics %02x\n", data);
			m_plantronics = data & 0x70;
		}
		break;

	case 0xe:
		if (!m_mono && !(m_paradise & PAR_NOPLANT))
		{
			LOGMASKED(LOG_REGS, "AT&T/M24 %02x\n", data);
			m_att = data & 0x4d;
		}
		break;

	case 0xf:
		if (m_mono)
		{
			LOGMASKED(LOG_REGS, "Hercules register %02x\n", data);
			m_hgc_config = data & 0x03;
		}
		else
		{
			ext_w(data >> 1); // Commodore register
		}
		break;
	}
}


void pc10iii_video_device::crtc_address_w(u8 data)
{
	m_crtc_index = data & 0x1f;
	m_crtc->address_w(data);
}

void pc10iii_video_device::crtc_register_w(u8 data)
{
	if ((m_paradise & PAR_CRTCLOCK) && (m_crtc_index <= 12))
		return; // write protected

	if (m_crtc_index < std::size(m_crtc_reg))
		m_crtc_reg[m_crtc_index] = data;
	m_crtc->register_w(data);
	if (m_crtc_index <= 9)
		update_geometry();
}

void pc10iii_video_device::ext_w(u8 data)
{
	LOGMASKED(LOG_REGS, "extended mode %02x\n", data);
	m_ext = data;
	update_geometry();
}


//**************************************************************************
//  DISPLAY
//**************************************************************************

std::array<u8, 4> pc10iii_video_device::gfx_palette() const
{
	u8 const intensity = BIT(m_color_select, 4) ? 8 : 0;
	if (m_mode & CMODE_BW)
		return { u8(m_color_select & 0x0f), u8(3 | intensity), u8(4 | intensity), u8(7 | intensity) };
	else if (BIT(m_color_select, 5))
		return { u8(m_color_select & 0x0f), u8(3 | intensity), u8(5 | intensity), u8(7 | intensity) };
	else
		return { u8(m_color_select & 0x0f), u8(2 | intensity), u8(4 | intensity), u8(6 | intensity) };
}

int pc10iii_video_device::cursor_column(u16 ma, u8 ra) const
{
	if ((m_crtc_reg[10] & 0x60) == 0x20)
		return -1; // cursor off

	u8 const start = m_crtc_reg[10] & 0x1f;
	u8 const end = m_crtc_reg[11] & 0x1f;
	bool const line = (start <= end) ? ((ra >= start) && (ra <= end)) : ((ra >= start) || (ra <= end));
	if (!line)
		return -1;

	u16 const pos = ((m_crtc_reg[14] << 8) | m_crtc_reg[15]) & 0x3fff;
	u16 const column = (pos - ma) & 0x3fff;
	return (column < m_crtc_reg[1]) ? column : -1;
}

u32 pc10iii_video_device::screen_update(screen_device &screen, bitmap_rgb32 &bitmap, const rectangle &cliprect)
{
	unsigned const rows = (m_crtc_reg[9] & 0x1f) + 1;
	unsigned const columns = m_crtc_reg[1];
	unsigned const displayed = (m_crtc_reg[6] & 0x7f) * rows;
	u16 const start = ((m_crtc_reg[12] << 8) | m_crtc_reg[13]) & 0x3fff;
	unsigned const width = std::min<unsigned>(cliprect.max_x + 1, m_line.size());
	unsigned const active = std::min<unsigned>(columns * m_hpixels, width);
	bool const on = video_on();

	// border: text color select in alpha and 320x200 modes, black otherwise
	u8 border = 0;
	if (!m_mono && (m_config & CNF_BORDER) && on && !((m_mode & CMODE_GFX) && (m_mode & CMODE_640)))
		border = m_color_select & 0x0f;

	for (int y = cliprect.min_y; y <= cliprect.max_y; y++)
	{
		u32 *const pixel = &bitmap.pix(y);
		unsigned const line = y / m_scan;
		unsigned const sub = y % m_scan;
		bool const display = on && (line < displayed) && columns;

		if (m_mono)
		{
			std::fill_n(pixel, width, pen_color(PEN_MONO));
			if (display)
			{
				u16 const ma = (start + (line / rows) * columns) & 0x3fff;
				u8 const ra = line % rows;
				if (m_mode & MMODE_GFX)
					hgc_gfx_line(pixel, ma, ra, active / m_hpixels);
				else
					mda_text_line(pixel, ma, ra, active / m_hpixels, cursor_column(ma, ra));
			}
		}
		else
		{
			std::fill_n(&m_line[0], width, border);
			if (display)
			{
				u16 const ma = (start + (line / rows) * columns) & 0x3fff;
				u8 const ra = line % rows;
				if (m_mode & CMODE_GFX)
				{
					cga_gfx_line(&m_line[0], ma, ra, active / m_hpixels, sub);
				}
				else
				{
					// AT&T 400 line mode: twice as many character rows from the font
					u8 const font_row = (m_scan == 2) ? (((ra << 1) | sub) & 0x0f) : (ra & 0x0f);
					bool const last_row = (ra == rows - 1) && (sub == m_scan - 1);
					cga_text_line(&m_line[0], ma, ra, font_row, last_row, active / m_hpixels, cursor_column(ma, ra));
				}
			}
			color_output(pixel, width);
		}
	}

	return 0;
}

void pc10iii_video_device::color_output(u32 *pixel, unsigned width)
{
	u8 const monitor = m_monitor->read();
	if (att_400() && (m_paradise & PAR_OLIMONO))
	{
		// monochrome Olivetti monitor: shades of the color brightness
		for (unsigned x = 0; x < width; x++)
		{
			rgb_t const c = pen_color(m_line[x]);
			u8 const l = (c.r() * 30 + c.g() * 59 + c.b() * 11) / 100;
			*pixel++ = rgb_t(l, l, l);
		}
	}
	else if ((monitor == MONITOR_RGBI) || (m_dotclock != CLOCK0.value()) || att_400())
	{
		// composite needs the 14.31818 MHz clock locked to the color carrier
		for (unsigned x = 0; x < width; x++)
			*pixel++ = pen_color(m_line[x]);
	}
	else
	{
		// one pixel lasts one or two periods of the 14.31818 MHz clock (four per color carrier cycle)
		unsigned const ticks = m_dots / m_hpixels;
		bool const color = (monitor == MONITOR_COMPOSITE_COLOR) && !(m_mode & CMODE_BW); // the BW bit turns off the color burst
		composite_line(pixel, width, std::max(ticks, 1U), color);
	}
}

// NTSC composite output: the CGA chroma generator outputs a square wave at
// the color carrier frequency whose phase depends on the RGB bits; together
// with the intensity bit it gives four signal levels.  The signal is sampled
// eight times per carrier cycle and decoded with a one cycle box filter,
// which also produces the artifact colors of the 640 pixel modes.
void pc10iii_video_device::composite_line(u32 *pixel, unsigned width, unsigned ticks, bool color)
{
	// chroma square waves for RGB 0-7, eight samples per color carrier cycle
	static constexpr u8 chroma[8] = { 0x00, 0x0f, 0x78, 0x3c, 0xc3, 0x87, 0xf0, 0xff };
	static constexpr float level[4] = { 0.0f, 0.71f, 0.28f, 1.0f }; // chroma off/on, intensity off/on
	static constexpr float HUE = 112.5f * std::numbers::pi_v<float> / 180.0f;     // turns blue onto the U axis
	static constexpr float SATURATION = 0.8f;

	width = std::min<unsigned>(width, (m_signal.size() - 8) / (ticks * 2));
	unsigned const samples = width * ticks * 2;
	for (unsigned n = 0; n < samples; n++)
	{
		u8 const c = m_line[n / (ticks * 2)];
		m_signal[n + 4] = level[BIT(chroma[c & 7], 7 - (n & 7)) | (BIT(c, 3) << 1)];
	}
	std::fill_n(&m_signal[0], 4, 0.0f);
	std::fill_n(&m_signal[samples + 4], 4, 0.0f);

	float const cos_hue = cosf(HUE), sin_hue = sinf(HUE);
	for (unsigned x = 0; x < width; x++)
	{
		unsigned const center = x * ticks * 2 + ticks; // sample index of the pixel center
		float y = 0.0f, ci = 0.0f, cq = 0.0f;
		for (unsigned k = 0; k < 8; k++)
		{
			unsigned const n = center + k - 4;
			float const s = m_signal[n + 4];
			y += s;
			ci += s * m_carrier_cos[n & 7];
			cq += s * m_carrier_sin[n & 7];
		}
		y /= 8.0f;

		float r = y, g = y, b = y;
		if (color)
		{
			float const u = (ci * cos_hue - cq * sin_hue) * (SATURATION / 4.0f);
			float const v = (ci * sin_hue + cq * cos_hue) * (SATURATION / 4.0f);
			r = y + 1.140f * v;
			g = y - 0.395f * u - 0.581f * v;
			b = y + 2.032f * u;
		}
		auto const clamp = [] (float c) { return u8(std::clamp(c * 255.0f + 0.5f, 0.0f, 255.0f)); };
		*pixel++ = rgb_t(clamp(r), clamp(g), clamp(b));
	}
}

void pc10iii_video_device::mda_text_line(u32 *pixel, u16 ma, u8 ra, unsigned columns, int cursor_x)
{
	// 80x25 characters in 9x14 (or 8x14) cells, or 132 columns in 8 pixel wide cells
	bool const blink = m_mode & MMODE_BLINK;
	bool const alpha132 = m_dotclock == CLOCK2.value();
	bool const ninth = m_hpixels == 9;
	offs_t const font = (alpha132 && ((m_crtc_reg[9] & 0x1f) < 8)) ? 0x800 : 0x000;
	offs_t const mask = alpha132 ? 0x7fff : 0x0fff;

	for (unsigned i = 0; i < columns; i++)
	{
		offs_t const offset = ((ma + i) << 1) & mask;
		u8 const chr = m_vram[offset + 0];
		u8 const att = m_vram[offset + 1];

		bool duplicate = (chr & 0xe0) == 0xc0; // line drawing characters extend into the 9th column
		u8 data = m_chargen[m_charbank | m_charset | (BIT(chr, 7) << 12) | font | ((chr & 0x7f) << 4) | (ra & 0x0f)];

		unsigned fg, bg;
		switch (att)
		{
		case 0x00: case 0x08: case 0x80: case 0x88:
			fg = bg = 0; // no display
			break;
		case 0x70: case 0x78:
			fg = 0; bg = 2; // reverse
			break;
		case 0xf0: case 0xf8:
			fg = 0; bg = blink ? 2 : 3;
			break;
		default:
			fg = BIT(att, 3) ? 3 : 2; bg = 0;
			break;
		}

		if ((ra == 12) && ((att & 0x07) == 1))
		{
			// underline
			duplicate = true;
			data = 0xff;
		}

		if ((m_frame & 0x10) && blink && BIT(att, 7))
			data = 0;

		if ((int(i) == cursor_x) && (m_frame & 0x08))
		{
			duplicate = true;
			data = 0xff;
		}

		for (unsigned bit = 0; bit < 8; bit++)
			*pixel++ = pen_color(PEN_MONO + (BIT(data, bit) ? fg : bg));
		if (ninth)
			*pixel++ = pen_color(PEN_MONO + ((duplicate && BIT(data, 7)) ? fg : bg));
	}
}

void pc10iii_video_device::hgc_gfx_line(u32 *pixel, u16 ma, u8 ra, unsigned columns)
{
	// 720x348 pixels, 2 pages of 32 KiB, 4 interleaved banks
	offs_t const base = ((m_mode & MMODE_PG1) ? 0x8000 : 0x0000) | ((ra & 0x03) << 13);

	for (unsigned i = 0; i < columns; i++)
	{
		offs_t const offset = base | (((ma + i) << 1) & 0x1fff);
		u16 const data = (m_vram[offset] << 8) | m_vram[offset + 1];
		for (int bit = 15; bit >= 0; bit--)
			*pixel++ = pen_color(PEN_MONO + (BIT(data, bit) ? 2 : 0));
	}
}

void pc10iii_video_device::cga_text_line(u8 *pixel, u16 ma, u8 ra, u8 font_row, bool last_row, unsigned columns, int cursor_x)
{
	// 40x25, 80x25 or 132x25 characters in 8x8 cells (8x16 in AT&T 400 line mode)
	bool const blink = m_mode & CMODE_BLINK;
	offs_t const font = m_charbank | m_charset | ((m_att & ATT_FONT) ? 0x2000 : 0) | 0x800;

	for (unsigned i = 0; i < columns; i++)
	{
		offs_t const offset = ((ma + i) << 1) & 0x3fff;
		u8 const chr = m_vram[offset + 0];
		u8 const att = m_vram[offset + 1];

		u8 data = m_chargen[font | (BIT(chr, 7) << 12) | ((chr & 0x7f) << 4) | font_row];
		u8 fg = att & 0x0f;
		u8 const bg = blink ? ((att >> 4) & 0x07) : (att >> 4);

		// AT&T/M24 underline: blue on black shows as white, underlined
		if ((m_att & ATT_UNDERLINE) && ((att & 0x7f) == 0x01))
		{
			fg = 7;
			if (last_row)
				data = 0xff;
		}

		if (blink && BIT(att, 7) && (m_frame & 0x10))
			data = 0;

		if ((int(i) == cursor_x) && (m_frame & 0x08))
			data = 0xff;

		for (unsigned bit = 0; bit < 8; bit++)
			*pixel++ = BIT(data, bit) ? fg : bg;
	}
}

void pc10iii_video_device::cga_gfx_line(u8 *pixel, u16 ma, u8 ra, unsigned columns, unsigned sub)
{
	std::array<u8, 4> const palette = gfx_palette();
	bool const m24 = (m_scan == 2) && (m_att & ATT_400) && (m_mode & CMODE_640);

	// two interleaved banks; the Plantronics modes add plane 1 at +4000h; AT&T 640x400 uses four banks
	offs_t base;
	if (m24)
		base = ((((ra & 1) << 1) | sub) & 3) << 13;
	else
		base = ((ra & 0x01) << 13) | (((m_scan == 2) && (m_att & ATT_PAGE)) ? 0x4000 : 0x0000);

	for (unsigned i = 0; i < columns; i++)
	{
		offs_t const offset = base | (((ma + i) << 1) & 0x1fff);
		u16 const plane0 = (m_vram[offset] << 8) | m_vram[offset + 1];
		u16 const plane1 = (m_vram[offset ^ 0x4000] << 8) | m_vram[(offset ^ 0x4000) + 1];

		if (m24)
		{
			// 640x400, 2 colors
			for (int bit = 15; bit >= 0; bit--)
				*pixel++ = BIT(plane0, bit) ? (m_color_select & 0x0f) : 0;
		}
		else if (m_mode & CMODE_640)
		{
			if (m_plantronics & PLANT_640X4)
			{
				// 640x200, 4 colors: one bit per plane
				for (int bit = 15; bit >= 0; bit--)
					*pixel++ = palette[(BIT(plane1, bit) << 1) | BIT(plane0, bit)];
			}
			else
			{
				// 640x200, 2 colors
				for (int bit = 15; bit >= 0; bit--)
					*pixel++ = BIT(plane0, bit) ? (m_color_select & 0x0f) : 0;
			}
		}
		else
		{
			for (int bit = 14; bit >= 0; bit -= 2)
			{
				if (m_plantronics & PLANT_320X16)
				{
					// 320x200, 16 colors: plane 0 holds c1/c0, plane 1 c3/c2; c2 = I, c1 = R, c0 = G, c3 = B
					u8 const c1 = BIT(plane0, bit + 1), c0 = BIT(plane0, bit);
					u8 const c3 = BIT(plane1, bit + 1), c2 = BIT(plane1, bit);
					*pixel++ = (c2 << 3) | (c1 << 2) | (c0 << 1) | c3;
				}
				else
				{
					// 320x200, 4 colors
					*pixel++ = palette[BIT(plane0, bit, 2)];
				}
			}
		}
	}
}

// license:BSD-3-Clause
// copyright-holders:rfka01
/**********************************************************************

HP Deskjet 540, Hewlett Packard, September 1994
Hardware Info By Guru
---------------------

HP Product#: C2162
PCB#: C2162-80151
Sticker: C2162-60157 3512 A-3505-32 S'PORE

Main components are....
- HP 1RM7-0001 QFP160 all-in-1 custom chip
- 4Mbit SOP40 mask ROM. Firmware check reveals the CPU core is 68000-based.
- Space for a SOP44 ROM but not populated
- 24C02 SOIC8 EEPROM. Dump reveals this is a Deskwriter which is the Apple version of the Deskjet series.
- Toshiba TC514260BJ-80 RAM
- Crystal 15CKSS5BT (maybe 15MHz?)
- UC3843 PWM power supply controller
- Motorola XC79185FN PLCC44 (possibly motor / head driver)
- Printer Port
- DC power jack
- Several connectors

---------------------

    HP DeskJet 540 inkjet printer (C2162A), 1994

    The firmware is the DeskJet 540's (device ID MFG:HEWLETT-PACKARD;
    MDL:DESKJET 540;CMD:MLC,PCL,PML, revision 2.39.1.12 of 94/09/13), with
    pSOS 4.1; it writes "DeskWriter" into the EEPROM itself as the default
    AppleTalk name.  Black printing is 600 x 300 dpi, colour 300 x 300 dpi
    with the optional colour cartridge, which takes the place of the black
    one.

    The custom chip as far as the firmware shows (68000 addresses; all of it
    worked out from the firmware, none of it documented):

      000000-07FFFF  ROM; RAM 512 KiB at 780000-7FFFFF, mirrored at 400000
      FFFFEF/ED/F1   interrupt enable, pending (active low), acknowledge
                     (bits written as 0 are cleared); vectors 64 + n: n = 1
                     system tick, 2 stepper timer, 3 encoder compare,
                     4 host interface (FFFFEB & FFFFDF), 5 carriage servo
                     (pending bit 4)
      FFFD04/06      system tick reload value and down counter (a write to
                     FFFD06 also sets FFFD04, 20000 counts = 10 ms), FFFE0F
                     bit 7 runs it
      FFFD0C/0E      stepper timer reload and start value (a write to
                     FFFD0E also sets FFFD0C), FFFE0D bit 7
      FFFD0A         carriage servo period (400 Hz), FFFE09 bit 7
      FFFD02         carriage encoder counter (600 per inch, writable)
      FFFD00         encoder compare: interrupt 3 when the counter reaches
                     it; a print pass runs from one match to the next
      FFFE03/07      carriage motor PWM and direction (1 up, 2 down)
      FFFE0B/11      steppers: paper feed and service station, half steps
                     1 9 8 A 2 6 4 5 forward
      FFF911-917     ports A-D, direction registers FFF919-91F (1 = output):
                     A bits 3/4 SDA/SCL of the 24C02, bits 6/7 pen ID pulses;
                     C bits 0/1 Power and Resume lamps (active low, read high
                     through the lamps), bit 3 Resume (high = pressed), bit 4
                     access door (high = closed), bit 5 paper sensor, bit 6
                     Power (low = pressed); D host status lines (bit 0 nAck,
                     1 BUSY, 2 nFault, 3 PError, 4 Select, bit 5 = hardware
                     handshake of the compatibility mode, bit 7 = ECP mode
                     with BUSY as PeriphAck)
      FFF900         host data latch; the host DMA stores bytes at FFF53C up
                     to FFF538 while FFFFE9 bit 1 is set; FFFFEB events are
                     active low (bit 0 ECP command byte in FFF900, bit 1 DMA
                     done, bit 2 byte in FFF900, bit 3 FFF905 differs from
                     FFF907), FFFFDF selects those that interrupt, writing 0
                     bits to FFFFDD acknowledges them
      FFF905         host control lines in bits 4-7 (nStrobe, nAutoFd, nInit,
                     nSelectIn); FFF907 the copy the firmware compares with.
                     The IEEE 1284 negotiation, the nibble mode (device ID)
                     and the ECP channel addresses run in the firmware on
                     these lines
      FFF600-60F     nozzles to fire on a write to FFFB0B (pen ID), the
                     answer is FFFB01 bit 1
      FFF800-81F     16 rows of 16 dots; writing FFFD12 stores them turned
                     into 16 columns of the print buffer at FFF524
      FFF400-47F     glyph engine, started by FFFA08 (see glyph_op)
      FFF500-517     print pass: three pairs of column pointers, FFFB03 bit 0
                     starts the pass at the next compare match, bit 3 runs
                     towards lower counts, bit 6 fires every other count

    Panel: Power and Resume keys and lamps, the access door.  Power held and
    Resume pressed n times: 1 self test (also Resume held while ready),
    2-4 demo pages (not in this ROM), 5 diagnostic test, 7 cartridge
    cleaning.  Resume alone prints a page that waits for a form feed.

    Not emulated: the REt edge smoothing of the glyph engine (dots are
    doubled across), ECP reverse transfers, the service station's effect
    on print quality.

**********************************************************************/

#include "emu.h"
#include "hp_dj540.h"

#include "hpdj540.lh"

#include <cmath>

//#define VERBOSE 1
#include "logmacro.h"


DEFINE_DEVICE_TYPE(HP_DJ540, hp_dj540_device, "hpdj540", "HP DeskJet 540")


ROM_START( hpdj540 )
	ROM_REGION16_BE(0x80000, "maincpu", 0)
	ROM_LOAD16_WORD_SWAP("1818-6057.u14", 0x00000, 0x80000, CRC(d5308d85) SHA1(486fd19f72864492bdf0e38441b9a93f755b72ba))

	ROM_REGION(0x100, "eeprom", 0)
	ROM_LOAD("24c02.u10", 0x000, 0x100, CRC(0b079058) SHA1(744d1baff9c28ecdb9adeb657ca6d623458fe29d))
ROM_END


hp_dj540_device::hp_dj540_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock) :
	device_t(mconfig, HP_DJ540, tag, owner, clock),
	m_maincpu(*this, "maincpu"),
	m_eeprom(*this, "eeprom"),
	m_bitmap_printer(*this, "bitmap_printer"),
	m_keys(*this, "KEYS"),
	m_config(*this, "CONFIG"),
	m_led(*this, "hpdj540_led%u", 0U),
	m_busy_cb(*this),
	m_ack_cb(*this),
	m_perror_cb(*this),
	m_fault_cb(*this),
	m_select_cb(*this),
	m_data(0),
	m_strobe(1),
	m_autofd(1),
	m_init(1),
	m_select_in(0),
	m_ack_pulse(false),
	m_ecp_ack(false)
{
}

const tiny_rom_entry *hp_dj540_device::device_rom_region() const
{
	return ROM_NAME(hpdj540);
}

void hp_dj540_device::mem_map(address_map &map)
{
	map.global_mask(0xffffff);
	map(0x000000, 0x07ffff).rom().region("maincpu", 0);
	map(0x400000, 0x47ffff).mirror(0x380000).ram();
	map(0xfff400, 0xffffff).rw(FUNC(hp_dj540_device::reg_r), FUNC(hp_dj540_device::reg_w));
}

void hp_dj540_device::cpu_space_map(address_map &map)
{
	map(0xfffff1 + 2 * IRQ_LEVEL, 0xfffff1 + 2 * IRQ_LEVEL).r(FUNC(hp_dj540_device::irq_vector_r));
}

// The views with the computer's screen name it as screen 0; the index of the
// computer's first screen is filled in here (see machine/printer_host_layout.h).
void hp_dj540_device::device_config_complete()
{
	m_layout.complete(*this);
}

void hp_dj540_device::device_add_mconfig(machine_config &config)
{
	m_layout.set(layout_hpdj540);   // device_config_complete fills in the computer's screen
	config.set_default_layout(m_layout.layout());

	M68000(config, m_maincpu, 15'000'000);    // crystal marked 15CKSS5BT (assumed 15 MHz)
	m_maincpu->set_addrmap(AS_PROGRAM, &hp_dj540_device::mem_map);
	m_maincpu->set_addrmap(m68000_base_device::AS_CPU_SPACE, &hp_dj540_device::cpu_space_map);

	I2C_24C02(config, m_eeprom);

	BITMAP_PRINTER(config, m_bitmap_printer, int(PAPER_WIDTH * HDPI), int(PAPER_HEIGHT * VDPI), HDPI, VDPI);
	printer_dot_style dots = printer_dot_style::inkjet(0.0050);
	dots.view_diameter = 0.9 / VDPI;
	m_bitmap_printer->set_dot_style(dots);
	m_bitmap_printer->set_paper_view(6.0);
	m_bitmap_printer->set_print_depth(40.0 / 25.4);   // the print line is about 40 mm inside the printer
	m_bitmap_printer->set_paper_formats(0x0c, bitmap_printer_device::PAPER_LETTER);   // A4 and Letter sheets
	m_bitmap_printer->set_sheet_top(0.0);
	// the cartridge in the paper view: 0.37 by 0.18 inch, moves with the carriage, marked
	// with ink dots as on the cartridge labels (update_head_marking)
	m_bitmap_printer->set_printhead_color(0x404040, 0x202020);
	m_bitmap_printer->set_printhead_size(220, 54, 4);
	m_bitmap_printer->set_head_marking_dots(true);
	m_bitmap_printer->set_led_state(0, 1);
}

INPUT_PORTS_START( hpdj540 )
	PORT_START("KEYS")
	PORT_BIT(0x01, IP_ACTIVE_HIGH, IPT_KEYPAD) PORT_NAME("Power")
	PORT_BIT(0x02, IP_ACTIVE_HIGH, IPT_KEYPAD) PORT_NAME("Resume")

	PORT_START("CONFIG")
	PORT_CONFNAME(0x03, 0x01, "Print cartridge") PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(hp_dj540_device::cartridge_changed), 0)
	PORT_CONFSETTING(0x00, DEF_STR(None))
	PORT_CONFSETTING(0x01, "Black (HP 51626A)")
	PORT_CONFSETTING(0x02, "Colour (HP 51625A)")
	PORT_CONFNAME(0x04, 0x00, "Paper in tray")
	PORT_CONFSETTING(0x00, DEF_STR(Yes))
	PORT_CONFSETTING(0x04, DEF_STR(No))
	PORT_CONFNAME(0x08, 0x00, "Access door")
	PORT_CONFSETTING(0x00, "Closed")
	PORT_CONFSETTING(0x08, "Open")
INPUT_PORTS_END

ioport_constructor hp_dj540_device::device_input_ports() const
{
	return INPUT_PORTS_NAME( hpdj540 );
}

void hp_dj540_device::device_start()
{
	m_tick_timer = timer_alloc(FUNC(hp_dj540_device::tick), this);
	m_step_timer = timer_alloc(FUNC(hp_dj540_device::step_tick), this);
	m_servo_timer = timer_alloc(FUNC(hp_dj540_device::servo_tick), this);
	m_encoder_timer = timer_alloc(FUNC(hp_dj540_device::encoder_tick), this);
	m_ack_timer = timer_alloc(FUNC(hp_dj540_device::ack_end), this);
	m_swap_timer = timer_alloc(FUNC(hp_dj540_device::swap_step), this);

	std::fill(std::begin(m_reg), std::end(m_reg), 0);
	m_irq_pending = 0;
	m_irq_vector = 24;
	m_host_irq = false;
	m_host_status = 0;
	m_byte_waiting = false;
	m_host_ready = false;
	m_pen_sense = false;
	m_pen = PEN_BLACK;
	m_swap_stage = 0;
	m_swap_door = false;
	m_phase[0] = m_phase[1] = -1;
	m_cr_pos = CR_PARK;
	m_cr_vel = 0.0;
	m_cr_offset = 0;
	m_cr_last = s32(CR_PARK);
	m_cr_time = attotime::zero;
	m_cmp_armed = false;
	m_printing = false;
	m_odd_count = false;
	m_sheet = false;
	m_sheet_lead = 0;
	m_sheet_len = 3300;
	m_out_steps = 0;
	m_paper_step_time = attotime::zero;
	m_widen_last = 0;
	m_glyph_carry = 0;

	save_item(NAME(m_reg));
	save_item(NAME(m_irq_pending));
	save_item(NAME(m_irq_vector));
	save_item(NAME(m_host_irq));
	save_item(NAME(m_data));
	save_item(NAME(m_strobe));
	save_item(NAME(m_autofd));
	save_item(NAME(m_init));
	save_item(NAME(m_select_in));
	save_item(NAME(m_ack_pulse));
	save_item(NAME(m_ecp_ack));
	save_item(NAME(m_host_status));
	save_item(NAME(m_byte_waiting));
	save_item(NAME(m_host_ready));
	save_item(NAME(m_pen_sense));
	save_item(NAME(m_pen));
	save_item(NAME(m_swap_stage));
	save_item(NAME(m_swap_door));
	save_item(NAME(m_phase));
	save_item(NAME(m_cr_pos));
	save_item(NAME(m_cr_vel));
	save_item(NAME(m_cr_offset));
	save_item(NAME(m_cr_last));
	save_item(NAME(m_cr_time));
	save_item(NAME(m_cmp_armed));
	save_item(NAME(m_printing));
	save_item(NAME(m_odd_count));
	save_item(NAME(m_sheet));
	save_item(NAME(m_sheet_lead));
	save_item(NAME(m_sheet_len));
	save_item(NAME(m_out_steps));
	save_item(NAME(m_paper_step_time));
	save_item(NAME(m_widen_last));
	save_item(NAME(m_glyph_carry));

	// the carriage is followed in steps of 0.1 ms while it moves (see
	// update_encoder_timer); it stands at power on
	m_encoder_timer->adjust(attotime::never);
}

void hp_dj540_device::device_reset()
{
	// at power on the configured cartridge is in the carriage
	m_pen = m_config->read() & 0x03;
	m_swap_stage = 0;
	m_swap_door = false;
	m_swap_timer->adjust(attotime::never);
	update_head_marking();
	m_irq_pending = 0;
	m_irq_vector = 24;
	m_tick_timer->adjust(attotime::never);
	m_step_timer->adjust(attotime::never);
	m_servo_timer->adjust(attotime::never);
	update_irq();

	m_ack_pulse = false;
	m_ecp_ack = false;
	update_status();

	// put the head in the paper view; the encoder steps start with the motor
	update_carriage();
}


//**************************************************************************
//  Interrupts and timers
//**************************************************************************

void hp_dj540_device::set_irq(int bit, bool state)
{
	if (state)
		m_irq_pending |= 1 << bit;
	else
		m_irq_pending &= ~(1 << bit);
	update_irq();
}

void hp_dj540_device::update_irq()
{
	bool const active = (m_irq_pending & m_reg[0xbef]) || m_host_irq;
	if (active)
		m_irq_vector = active_vector();
	m_maincpu->set_input_line(IRQ_LEVEL, active ? ASSERT_LINE : CLEAR_LINE);
}

// vectors: pending bits 1-3 give 64 + bit, the host interface 68, bit 4 (the
// carriage servo) 69, as the firmware installs its handlers
u8 hp_dj540_device::active_vector() const
{
	u8 const active = m_irq_pending & m_reg[0xbef];
	for (int bit = 0; bit < 4; bit++)
		if (BIT(active, bit))
			return 64 + bit;
	if (m_host_irq)
		return 68;
	for (int bit = 4; bit < 8; bit++)
		if (BIT(active, bit))
			return 65 + bit;
	return 24;      // spurious
}

// the CPU takes a request it has already seen even when the firmware masks the
// source in the same instruction (166C0 clears the servo enable while a tick
// is due); the vector of the request is kept, as a spurious interrupt would
// end in the firmware's fatal error handler with both lamps blinking
u8 hp_dj540_device::irq_vector_r()
{
	u8 const vector = active_vector();
	return (vector != 24) ? vector : m_irq_vector;
}

TIMER_CALLBACK_MEMBER(hp_dj540_device::tick)
{
	set_irq(1, true);
	u16 const n = reg16(0xfffd04);
	m_tick_timer->adjust(attotime::from_ticks(n ? n : 0x10000, TIMER_CLOCK));
}

// system tick: FFFD06 is the down counter (a write loads it and the reload
// value FFFD04, a read returns the count), interrupt 1 when it runs out;
// the firmware shortens single periods for its fine timers (2177E) and
// reads the count to keep the 10 ms grid
void hp_dj540_device::update_tick()
{
	if (BIT(m_reg[0xa0f], 7))
	{
		if (m_tick_timer->expire().is_never())
		{
			u16 const n = reg16(0xfffd06);
			m_tick_timer->adjust(attotime::from_ticks(n ? n : 0x10000, TIMER_CLOCK));
		}
	}
	else if (!m_tick_timer->expire().is_never())
	{
		// stopping freezes the count
		u16 const n = tick_count();
		m_reg[0x906] = n >> 8;
		m_reg[0x907] = n & 0xff;
		m_tick_timer->adjust(attotime::never);
	}
}

u16 hp_dj540_device::tick_count() const
{
	if (m_tick_timer->expire().is_never())
		return reg16(0xfffd06);
	u64 const n = m_tick_timer->remaining().as_ticks(TIMER_CLOCK);
	return std::min<u64>(n, 0xffff);
}

// stepper timer: interrupt 2 after FFFD0E counts, then every FFFD0C counts
void hp_dj540_device::update_step_timer()
{
	if (BIT(m_reg[0xa0d], 7))
	{
		if (m_step_timer->expire().is_never())
		{
			u16 const n = reg16(0xfffd0e);
			m_step_timer->adjust(attotime::from_ticks(n ? n : 0x10000, TIMER_CLOCK));
		}
	}
	else
		m_step_timer->adjust(attotime::never);
}

TIMER_CALLBACK_MEMBER(hp_dj540_device::step_tick)
{
	set_irq(2, true);
	u16 const n = reg16(0xfffd0c);
	m_step_timer->adjust(attotime::from_ticks(n ? n : 0x10000, TIMER_CLOCK));
}

// carriage servo timer: interrupt bit 4 every FFFD0A counts
void hp_dj540_device::update_servo_timer()
{
	if (BIT(m_reg[0xa09], 7))
	{
		if (m_servo_timer->expire().is_never())
		{
			u16 const n = reg16(0xfffd0a);
			m_servo_timer->adjust(attotime::from_ticks(n ? n : 0x10000, TIMER_CLOCK));
		}
	}
	else
		m_servo_timer->adjust(attotime::never);
}

TIMER_CALLBACK_MEMBER(hp_dj540_device::servo_tick)
{
	update_carriage();
	set_irq(4, true);
	u16 const n = reg16(0xfffd0a);
	m_servo_timer->adjust(attotime::from_ticks(n ? n : 0x10000, TIMER_CLOCK));
}

TIMER_CALLBACK_MEMBER(hp_dj540_device::encoder_tick)
{
	update_carriage();
}


//**************************************************************************
//  Carriage and print passes
//**************************************************************************

// the carriage motor is modelled as a speed that follows the PWM duty (high
// nibble * 13 + low nibble out of 208) and direction; the firmware homes by
// driving into the end stops and stops on the position error
double hp_dj540_device::carriage_drive() const
{
	if (!BIT(m_reg[0xa09], 7))
		return 0.0;
	u8 const pwm = m_reg[0xa03];
	double const duty = ((pwm >> 4) * 13 + (pwm & 0x0f)) / 208.0;
	return (m_reg[0xa07] == 1) ? duty : (m_reg[0xa07] == 2) ? -duty : 0.0;
}

void hp_dj540_device::update_carriage()
{
	attotime const now = machine().time();
	double dt = (now - m_cr_time).as_double();
	m_cr_time = now;
	double const drive = carriage_drive();
	if ((drive == 0.0) && (m_cr_vel == 0.0))
		dt = 0.0;   // standing: nothing to integrate over the idle time
	while (dt > 0.0)
	{
		double const h = std::min(dt, 0.0002);
		dt -= h;
		m_cr_vel += (drive * CR_VMAX - m_cr_vel) * h / CR_TAU;
		m_cr_pos += m_cr_vel * h;
		if (m_cr_pos < 0.0)
		{
			m_cr_pos = 0.0;
			m_cr_vel = 0.0;
		}
		if (m_cr_pos > CR_TRAVEL)
		{
			m_cr_pos = CR_TRAVEL;
			m_cr_vel = 0.0;
		}
		s32 const c = s32(m_cr_pos);
		while (c != m_cr_last)
		{
			m_cr_last += (c > m_cr_last) ? 1 : -1;
			encoder_count(u16(m_cr_last - m_cr_offset));
		}
	}
	// the head in the paper view (columns as in plot)
	m_bitmap_printer->follow_head(s32(m_cr_pos) - m_cr_offset - PAPER_LEFT + SHEET_LEFT, 4);
	update_encoder_timer();
}

// as on the real printer the encoder only gives counts while the carriage
// moves: the 0.1 ms steps that bring the compare interrupts and the columns of
// a pass at the right counts run only while the motor drives or the carriage
// still runs out; a standing carriage is brought up to date when the firmware
// reads the counter or changes the motor
void hp_dj540_device::update_encoder_timer()
{
	bool const moving = (carriage_drive() != 0.0) || (std::abs(m_cr_vel) >= CR_VSTOP);
	if (moving)
	{
		if (m_encoder_timer->expire().is_never())
			m_encoder_timer->adjust(attotime::from_usec(100), 0, attotime::from_usec(100));
	}
	else
	{
		m_cr_vel = 0.0;
		if (!m_encoder_timer->expire().is_never())
			m_encoder_timer->adjust(attotime::never);
	}
}

// the cartridge on the head in the paper view: black, or the three inks of the colour one
void hp_dj540_device::update_head_marking()
{
	switch (m_pen)
	{
	case 1:  m_bitmap_printer->set_head_marking({ 0x202020 }); break;
	case 2:  m_bitmap_printer->set_head_marking({ 0x00a0e0, 0xe0007f, 0xf0d000 }); break;   // cyan, magenta, yellow
	default: m_bitmap_printer->set_head_marking({ }); break;
	}
}

// changing the cartridge in the configuration goes through a swap as on the
// printer: the access door opens and the firmware brings the carriage to the
// middle, the old cartridge comes out and the firmware sees an empty carriage,
// the new one goes in and the door closes, after which the firmware identifies
// it.  Without the empty carriage the firmware keeps printing for the old
// cartridge: a black page then comes out in bands of the three inks.  The
// times are generous (assumed, not measured); a door already opened in the
// configuration stays open.
INPUT_CHANGED_MEMBER(hp_dj540_device::cartridge_changed)
{
	if (m_swap_stage || ((m_config->read() & 0x03) == m_pen))
		return;
	m_swap_door = true;
	m_swap_stage = 1;
	m_swap_timer->adjust(attotime::from_seconds(5));
}

TIMER_CALLBACK_MEMBER(hp_dj540_device::swap_step)
{
	int const wanted = m_config->read() & 0x03;
	switch (m_swap_stage)
	{
	case 1:     // the door is open and the carriage has come out: take out the cartridge
		m_pen = PEN_NONE;
		update_head_marking();
		m_swap_stage = 2;
		m_swap_timer->adjust(attotime::from_seconds(5));
		break;
	case 2:     // the carriage has been seen empty: put in the new cartridge
		m_pen = wanted;
		update_head_marking();
		m_swap_stage = 3;
		m_swap_timer->adjust(attotime::from_seconds(5));
		break;
	case 3:     // close the door, or swap again if the setting changed meanwhile
		if (wanted != m_pen)
		{
			m_swap_stage = 1;
			m_swap_timer->adjust(attotime::from_seconds(5));
			break;
		}
		m_swap_door = false;
		m_swap_stage = 0;
		break;
	}
}

void hp_dj540_device::encoder_count(u16 count)
{
	if (m_printing)
		print_column(count);
	if (m_cmp_armed && (count == reg16(0xfffd00)))
	{
		m_cmp_armed = false;
		set_irq(3, true);
		// the first match of a pass (FFFB03 bits 0-1 set) starts the nozzle data, the next ends it
		if (m_printing)
			m_printing = false;
		else if ((m_reg[0x703] & 0x03) == 0x03)
		{
			m_printing = true;
			m_odd_count = false;
		}
	}
}

// a pass: for each encoder count the head fires a column (600 dpi), in colour
// passes every other count (300 dpi).  Columns are 8 bytes, four words of 16
// nozzles; FFF500-FFF517 are three pairs of column pointers, one for each
// nozzle group, moved on by a column before each column.  The second pointer of
// a pair serves the other nozzle column, 20 columns behind; it also clears the
// printed column: the swath manager only writes the groups that have dots, and
// a buffer used two passes before would otherwise print again (fitted: without
// this, colour pages print a second time 32 rows lower)
void hp_dj540_device::print_column(u16 count)
{
	address_space &space = m_maincpu->space(AS_PROGRAM);
	bool const down = BIT(m_reg[0x703], 3);
	bool const half = BIT(m_reg[0x703], 6);
	if (half)
	{
		m_odd_count = !m_odd_count;
		if (!m_odd_count)
			return;
	}
	int const x = count + (down ? REVERSE_OFFSET : 0);
	bool const colour = pen() == PEN_COLOUR;
	for (int g = 0; g < 3; g++)
	{
		offs_t const a = 0xfff500 + 8 * g;
		u32 const pa = reg32(a) + (down ? -8 : 8);
		u32 const pb = reg32(a + 4) + (down ? -8 : 8);
		set_reg32(a, pa);
		set_reg32(a + 4, pb);
		u16 const w = space.read_word((pa + 2 * g) & 0xfffffe);
		space.write_word((pb + 2 * g) & 0xfffffe, 0);
		if (!m_sheet)
			continue;
		for (int b = 0; b < 16; b++)
		{
			if (BIT(w, 15 - b))
			{
				int const ink = colour ? (g + 1) : 0;
				int const row = 16 * g + b + (colour ? COLOUR_DY[g] : 0);
				int const cx = x + (colour ? COLOUR_DX[g] : 0);
				plot(cx, row, ink);
				if (half)
					plot(cx + (down ? -1 : 1), row, ink);
			}
		}
	}
}

void hp_dj540_device::plot(int x, int row, int ink)
{
	// ink 0 black, 1 yellow, 2 magenta, 3 cyan; overlapping inks mix
	static constexpr u32 INK[4] = { 0x000000, 0xffff00, 0xff00ff, 0x00ffff };
	int const px = x - PAPER_LEFT + SHEET_LEFT;
	int const y = sheet_row() + row;
	if ((px < 0) || (px >= int(PAPER_WIDTH * HDPI)) || (y < 0) || (y >= m_sheet_len))
		return;
	u32 &p = m_bitmap_printer->pix(y, px);
	u32 const c = INK[ink];
	p = (p & 0xff000000) | std::min(p & 0xff0000, c & 0xff0000) | std::min(p & 0xff00, c & 0xff00) | std::min(p & 0xff, c & 0xff);
}


//**************************************************************************
//  Glyph engine and column transposer
//**************************************************************************

// FFFA08 starts the glyph engine; the destination is FFF52C, the pitch
// FFF520 and the number of words FFFA0A:
//  010E: FFF40C-FFF433 hold 20 words, two rows of context, 16 rows, two rows of
//        context; the output turns them through 90 degrees with every dot
//        doubled across (16 rows give a word, 16 dots 32 words), two words
//        behind: a block begins with the last dot of the one before, the
//        first block of a glyph (FFFA0C set) skips those two words
//  014E: the 32 words of FFF440-FFF47F (see widen_window) go to memory
//  000E: FFF410-FFF42F, 16 words, turned through 90 degrees into 16 words
void hp_dj540_device::glyph_op()
{
	address_space &space = m_maincpu->space(AS_PROGRAM);
	u16 const op = reg16(0xfffa08);
	u32 dest = reg32(0xfff52c);
	u32 const pitch = reg32(0xfff520);
	int const rows = reg16(0xfffa0a);
	auto win = [this] (int i) { return reg16(0xfff40c + 2 * i); };

	if (op == 0x014e)
	{
		for (int i = 0; i < std::min(rows, 32); i++)
			space.write_word((dest + 2 * i) & 0xfffffe, reg16(0xfff440 + 2 * i));
	}
	else if (op == 0x010e)
	{
		// the output runs two columns behind: the first two words are the last
		// dot of the previous block, which the first block of a glyph skips
		u16 col[32];
		for (int c = 0; c < 32; c++)
		{
			u16 w = 0;
			for (int r = 0; r < 16; r++)
				if (BIT(win(r + 2), 15 - c / 2))
					w |= 0x8000 >> r;
			col[c] = w;
		}
		int start = 0;
		if (reg16(0xfffa0c))
		{
			start = 2;
			m_reg[0x60c] = m_reg[0x60d] = 0;
		}
		for (int i = start; (i < 32) && (i - start < rows); i++)
		{
			u16 const w = (i < 2) ? u16(m_glyph_carry >> (i ? 0 : 16)) : col[i - 2];
			space.write_word(dest & 0xfffffe, w);
			dest += pitch;
		}
		m_glyph_carry = (u32(col[30]) << 16) | col[31];
	}
	else
	{
		for (int i = 0; i < std::min(rows, 16); i++)
		{
			u16 w = 0;
			for (int r = 0; r < 16; r++)
				if (BIT(win(r + 2), 15 - i))
					w |= 0x8000 >> r;
			space.write_word(dest & 0xfffffe, w);
			dest += pitch;
		}
	}
}

// with FFF400 bit 1 set, writing the last of the 20 window words (FFF40C-FFF433)
// turns the 16 rows into 32 columns of 600 dpi, a word per column with the top
// row in bit 15.  The result lags by two columns: FFF440-FFF443 hold the last two
// columns of the window before, FFF444-FFF47F the first 30 of this one (fitted to
// the swath manager at 0x23CD4, which walks along a band of rows a word at a
// time).  The real engine smooths edges (REt) with the help of the rows of
// context; how is not known, so every dot is simply doubled.
void hp_dj540_device::widen_window()
{
	u16 col[32];
	for (int c = 0; c < 32; c++)
	{
		u16 w = 0;
		for (int r = 0; r < 16; r++)
			if (BIT(reg16(0xfff40c + 2 * (r + 2)), 15 - c / 2))
				w |= 0x8000 >> r;
		col[c] = w;
	}
	auto put = [this] (int i, u16 v) { m_reg[0x040 + 2 * i] = v >> 8; m_reg[0x041 + 2 * i] = v; };
	put(0, m_widen_last >> 16);
	put(1, m_widen_last);
	for (int c = 0; c < 30; c++)
		put(c + 2, col[c]);
	m_widen_last = (u32(col[30]) << 16) | col[31];
}

// FFF800-FFF81F take 16 rows of 16 dots; writing FFFD12 stores them turned
// through 90 degrees at FFF524 as 16 columns 8 bytes apart, and moves FFF524 on.
// With FFF860 bit 1 set the result is ANDed into memory: the firmware (0x22BD2)
// loads the inverted depletion pattern and repeats it over a band
// (ESC*o#D) to take dots out
void hp_dj540_device::transpose()
{
	address_space &space = m_maincpu->space(AS_PROGRAM);
	u32 const dest = reg32(0xfff524);
	for (int c = 0; c < 16; c++)
	{
		u16 w = 0;
		for (int r = 0; r < 16; r++)
			if (BIT(reg16(0xfff800 + 2 * r), 15 - c))
				w |= 0x8000 >> r;
		if (BIT(m_reg[0x460], 1))
			w &= space.read_word((dest + 8 * c) & 0xfffffe);
		space.write_word((dest + 8 * c) & 0xfffffe, w);
	}
	set_reg32(0xfff524, dest + 0x80);
}


//**************************************************************************
//  Pen, steppers and paper
//**************************************************************************

int hp_dj540_device::pen() const
{
	return m_pen;
}

// pen ID: the firmware fires nozzle addresses 2E/2F (FFF600-FFF60F, two words for
// each group of 16 addresses, odd addresses in the first) and reads FFFB01 bit 1
// (assumed: the black cartridge answers on address 31, the colour one on 30)
void hp_dj540_device::fire()
{
	auto bit = [this] (int n)
	{
		int const w = 0x200 + 4 * (n >> 4) + (BIT(n, 0) ? 0 : 2);
		return BIT((m_reg[w] << 8) | m_reg[w + 1], 15 - (n & 15));
	};
	m_pen_sense = ((pen() == PEN_BLACK) && bit(0x31)) || ((pen() == PEN_COLOUR) && bit(0x30));
}

void hp_dj540_device::step(int motor, u8 coils)
{
	static const u8 seq[8] = { 0x1, 0x9, 0x8, 0xa, 0x2, 0x6, 0x4, 0x5 };
	int ph = -1;
	for (int i = 0; i < 8; i++)
		if (seq[i] == coils)
			ph = i;
	if (ph < 0)
		return;
	if ((motor == 0) && (m_phase[0] >= 0))
	{
		int const d = (ph - m_phase[0]) & 7;
		if (d == 1)
			paper_step(1);
		else if (d == 7)
			paper_step(-1);
	}
	m_phase[motor] = ph;
}

// paper path: the paper motor feeds 300 half steps per inch.  A sheet is picked
// from the tray when the motor starts forward with the carriage at the right end
// and no sheet in the path, or when it keeps feeding forward there after a sheet
// has left (the firmware ejects a page and picks the next one in one run of the
// motor, about 3100 half steps); the sensor sees the sheet between its edges
void hp_dj540_device::paper_step(int dir)
{
	attotime const now = machine().time();
	bool const from_rest = (now - m_paper_step_time) > attotime::from_msec(50);
	m_paper_step_time = now;
	if (!m_sheet)
	{
		m_out_steps = (dir > 0) ? (from_rest ? 0 : m_out_steps + 1) : 0;
		if ((dir > 0) && (from_rest || (m_out_steps > EJECT_TAIL)) && !BIT(m_config->read(), 2) && (m_cr_pos > PICK_CARRIAGE))
		{
			m_out_steps = 0;
			m_bitmap_printer->page_started();   // the paper view runs with the new sheet
			m_sheet = true;
			m_sheet_lead = -PICK_DIST;
			m_sheet_len = ((m_bitmap_printer->ioport("PAPER")->read() & 0x07) == 3) ? 3508 : 3300;
			LOG("pick\n");
		}
		return;
	}
	m_sheet_lead += dir;
	// the paper view follows the lowest nozzle row; the page is filed when its
	// trailing edge has passed the nozzles
	m_bitmap_printer->m_ypos = std::max(sheet_row() + HEAD_ROWS, 0);
	if (m_bitmap_printer->check_new_page())
	{
		// the view stays at the top of the next sheet, where the paper
		// printer put it, until that sheet is picked
		m_sheet = false;
		LOG("sheet out\n");
		return;
	}
	m_bitmap_printer->m_ypos = std::max(sheet_row() + HEAD_ROWS, 0);
}

bool hp_dj540_device::paper_sensor() const
{
	return m_sheet && (m_sheet_lead >= 0) && (m_sheet_lead < m_sheet_len);
}


//**************************************************************************
//  Registers and ports
//**************************************************************************

u8 hp_dj540_device::reg_r(offs_t offset)
{
	u8 data = m_reg[offset];
	switch (offset + 0xfff400)
	{
	case 0xffffed: data = ~m_irq_pending; break;    // active low
	case 0xffffeb: data = host_status(); break;
	case 0xfffb01: data = (data & ~0x02) | (m_pen_sense ? 0x02 : 0x00); break;
	case 0xfffd06: case 0xfffd07:
		{
			u16 const n = tick_count();
			data = (offset & 1) ? (n & 0xff) : (n >> 8);
		}
		break;
	case 0xfffd02: case 0xfffd03:
		{
			if (!machine().side_effects_disabled())
				update_carriage();
			u16 const c = s32(m_cr_pos) - m_cr_offset;
			data = (offset & 1) ? (c & 0xff) : (c >> 8);
		}
		break;
	case 0xfff905: data = control_lines(); break;
	case 0xfff900:
		if (!machine().side_effects_disabled())
		{
			m_byte_waiting = false;
			update_host();
		}
		break;
	case 0xfff917:      // the host status lines read back as written
		data = m_reg[offset];
		break;
	case 0xfff911: case 0xfff913: case 0xfff915:
		{
			int const port = (offset - 0x511) >> 1;
			u8 const dir = m_reg[0x519 + 2 * port];
			data = (m_reg[offset] & dir) | (port_in(port) & ~dir);
		}
		break;
	}
	return data;
}

void hp_dj540_device::reg_w(offs_t offset, u8 data)
{
	bool const motor = (offset == 0xa03) || (offset == 0xa07) || (offset == 0xa09);
	if (motor)
		update_carriage();
	m_reg[offset] = data;
	if (motor)
		update_encoder_timer();
	switch (offset + 0xfff400)
	{
	case 0xffffef: update_irq(); break;
	case 0xfffff1: m_irq_pending &= data; update_irq(); break;
	case 0xffffdf: update_host(); break;
	case 0xffffdd:
		// acknowledge host events (0 bits); PeriphAck of an ECP command
		// cycle drops now
		if (!BIT(data, 0) && BIT(m_host_status, 0))
		{
			m_host_status &= ~0x01;
			if (m_ecp_ack && m_strobe)
			{
				m_ecp_ack = false;
				update_status();
			}
		}
		update_host();
		break;
	case 0xfff907: update_host(); break;
	case 0xffffe9: if (BIT(data, 1)) m_host_ready = true; dma_waiting(); update_host(); break;
	case 0xfffd0e: case 0xfffd0f:
		// the start value also becomes the reload value: the microstep
		// routine at 19902 writes only FFFD0E and expects that period
		// for every step, the ramp ISR changes FFFD0C after the start
		m_reg[offset - 2] = data;
		break;
	case 0xfffe0d: update_step_timer(); break;
	case 0xfffe09: update_servo_timer(); break;
	case 0xfffd06: case 0xfffd07:
		m_reg[offset - 2] = data;   // the start value also becomes the reload value
		if (!m_tick_timer->expire().is_never())
		{
			u16 const n = reg16(0xfffd06);
			m_tick_timer->adjust(attotime::from_ticks(n ? n : 0x10000, TIMER_CLOCK));
		}
		break;
	case 0xfffe0f: update_tick(); break;
	case 0xfffd13: transpose(); break;
	case 0xfffa09: glyph_op(); break;
	case 0xfff433: if (BIT(m_reg[0x001], 1)) widen_window(); break;
	case 0xfffd01:
		update_carriage();
		m_cmp_armed = true;
		break;
	case 0xfffd03:
		update_carriage();
		m_cr_offset = s32(m_cr_pos) - reg16(0xfffd02);
		break;
	case 0xfffb0b: fire(); break;
	case 0xfffe0b: step(0, data & 0x0f); break;
	case 0xfffe11: step(1, data & 0x0f); break;
	case 0xfff538: case 0xfff539: case 0xfff53a: case 0xfff53b:
	case 0xfff53c: case 0xfff53d: case 0xfff53e: case 0xfff53f:
		m_host_status &= ~0x02;   // new pointers: the DMA is no longer done
		if ((offset == 0x13b) || (offset == 0x13f))
			dma_waiting();
		update_host();
		break;
	case 0xfff911: case 0xfff913: case 0xfff915: case 0xfff917:
		port_changed((offset - 0x511) >> 1);
		break;
	case 0xfff919: case 0xfff91b: case 0xfff91d: case 0xfff91f:
		port_changed((offset - 0x519) >> 1);
		break;
	}
}

u8 hp_dj540_device::port_in(int port)
{
	switch (port)
	{
	case 0:     // bit 3 SDA of the 24C02
		return m_eeprom->read_sda() ? 0xff : 0xf7;
	case 2:
		{
			u8 const keys = m_keys->read();
			u8 const cfg = m_config->read();
			u8 r = 0x43;        // lamp lines read high, Power released
			// Power is held for a moment at power on, as when the printer is switched on
			if (BIT(keys, 0) || (machine().time() < attotime::from_msec(300)))
				r &= ~0x40;
			if (BIT(keys, 1))
				r |= 0x08;
			if (!BIT(cfg, 3) && !m_swap_door)
				r |= 0x10;  // access door closed
			if (paper_sensor())
				r |= 0x20;
			return r;
		}
	default:
		return 0x00;
	}
}

void hp_dj540_device::port_changed(int port)
{
	u8 const dir = m_reg[0x519 + 2 * port];
	u8 const out = m_reg[0x511 + 2 * port] | ~dir;     // inputs float high
	switch (port)
	{
	case 0:
		m_eeprom->write_scl(BIT(out, 4));
		m_eeprom->write_sda(BIT(out, 3));
		// pen ID pulses: the black cartridge answers on bit 7, the colour one on bit 6 (assumed)
		if (BIT(dir, 6) && BIT(m_reg[0x511], 6))
			m_pen_sense = pen() == PEN_COLOUR;
		if (BIT(dir, 7) && BIT(m_reg[0x511], 7))
			m_pen_sense = pen() == PEN_BLACK;
		break;
	case 2:
		m_led[0] = BIT(out, 0) ? 0 : 1;     // Power
		m_led[1] = BIT(out, 1) ? 0 : 1;     // Resume
		break;
	case 3:
		update_status();
		break;
	}
}


//**************************************************************************
//  Host interface
//**************************************************************************

// a byte is stored by DMA at FFF53C (counting up) while FFFFE9 bit 1 is set and
// FFF53C differs from FFF538; otherwise it waits in FFF900 until
// the firmware reads it or the DMA can take it
// one host byte at the falling edge of nStrobe: in compatibility mode the
// DMA takes it (nAck pulse) or it waits in FFF900; in ECP mode a command
// byte (HostAck = nAutoFd low) goes to FFF900 with event 0, and PeriphAck
// stays high until the firmware has acknowledged that event
void hp_dj540_device::host_byte()
{
	bool const ecp = BIT(m_reg[0x517], 7);
	m_reg[0x500] = m_data;
	u32 const cur = reg32(0xfff53c), end = reg32(0xfff538);
	if (ecp && !m_autofd)
	{
		m_host_status |= 0x01;
		m_ecp_ack = true;
		update_status();
	}
	else if (BIT(m_reg[0xbe9], 1) && (cur != end))
	{
		m_maincpu->space(AS_PROGRAM).write_byte(cur & 0xffffff, m_data);
		set_reg32(0xfff53c, cur + 1);
		if (cur + 1 == end)
			m_host_status |= 0x02;
		if (ecp)
			m_ecp_ack = true;
		else
		{
			m_ack_pulse = true;
			m_ack_timer->adjust(attotime::from_usec(5));
		}
		update_status();
	}
	else
	{
		m_byte_waiting = true;
	}
	update_host();
}

void hp_dj540_device::strobe_w(int state)
{
	if (m_strobe && !state)
	{
		host_byte();
	}
	if (!m_strobe && state)
	{
		// end of an ECP cycle: PeriphAck drops for the next byte, after a
		// command byte only when the firmware has taken it
		if (m_ecp_ack && !BIT(m_host_status, 0))
		{
			m_ecp_ack = false;
			update_status();
		}
	}
	if (m_strobe != state)
	{
		m_strobe = state;
		control_changed();
	}
}

void hp_dj540_device::dma_waiting()
{
	u32 const cur = reg32(0xfff53c), end = reg32(0xfff538);
	if (m_byte_waiting && BIT(m_reg[0xbe9], 1) && (cur != end))
	{
		m_maincpu->space(AS_PROGRAM).write_byte(cur & 0xffffff, m_reg[0x500]);
		set_reg32(0xfff53c, cur + 1);
		if (cur + 1 == end)
			m_host_status |= 0x02;
		m_byte_waiting = false;
		if (BIT(m_reg[0x517], 7))
			m_ecp_ack = !m_strobe;
		else
		{
			m_ack_pulse = true;
			m_ack_timer->adjust(attotime::from_usec(5));
		}
		update_status();
	}
}

TIMER_CALLBACK_MEMBER(hp_dj540_device::ack_end)
{
	m_ack_pulse = false;
	update_status();
}

// FFFFEB events, active low: bit 1 DMA done, bit 2 byte waiting in FFF900,
// bit 3 the control lines differ from the copy in FFF907 (the firmware
// writes the lines it has seen to FFF907, or their inverse to force a check)
u8 hp_dj540_device::host_status() const
{
	u8 status = m_host_status & 0x03;
	if (m_byte_waiting)
		status |= 0x04;
	if ((control_lines() ^ m_reg[0x507]) & 0xf0)
		status |= 0x08;
	return ~status;
}

void hp_dj540_device::update_host()
{
	m_host_irq = (u8(~host_status()) & m_reg[0xbdf]) != 0;
	update_irq();
	update_busy();
}

// BUSY: a byte waiting, or the firmware's busy line (port D bit 1).  BUSY also
// stays high from reset until the firmware first starts the host DMA: a byte
// waiting while the printer starts up hangs the firmware (assumed: the host
// interface holds BUSY during the power on reset)
void hp_dj540_device::update_busy()
{
	update_status();
}

// FFF905 bits 4-7 = nStrobe, nAutoFd, nInit, nSelectIn as on the cable
// (from the IEEE 1284 code at 0x179C-0x1F3C); the low nibble is not used
u8 hp_dj540_device::control_lines() const
{
	return (m_strobe << 4) | (m_autofd << 5) | (m_init << 6) | (m_select_in << 7) | 0x0f;
}

void hp_dj540_device::control_changed()
{
	update_host();
}

// status lines from port D: bit 0 nAck, bit 1 BUSY, bit 2 nFault, bit 3
// PError, bit 4 Select (the nibble mode code at 0x1BDA puts data bits
// 0-3 on nFault, Select, PError and BUSY). With bit 5 set (compatibility
// mode) the chip adds its own handshake: BUSY while no DMA can take a
// byte and an nAck pulse for each byte (assumed from the mode settings)
void hp_dj540_device::update_status()
{
	u8 const d = m_reg[0x517];
	if (!m_host_ready)
	{
		// before the firmware has set up the interface (assumed idle levels)
		m_busy_cb(1);
		m_ack_cb(1);
		m_fault_cb(1);
		m_perror_cb(0);
		m_select_cb(1);
		return;
	}
	if (BIT(d, 7))
	{
		// ECP forward: BUSY is PeriphAck, nAck (PeriphClk) stays high
		m_busy_cb(m_ecp_ack ? 1 : 0);
		m_ack_cb(1);
	}
	else if (BIT(d, 5))
	{
		m_busy_cb((m_byte_waiting || BIT(d, 1)) ? 1 : 0);
		m_ack_cb(m_ack_pulse ? 0 : 1);
	}
	else
	{
		m_busy_cb(BIT(d, 1));
		m_ack_cb(BIT(d, 0) && !m_ack_pulse);
	}
	m_fault_cb(BIT(d, 2));
	m_perror_cb(BIT(d, 3));
	m_select_cb(BIT(d, 4));
}

void hp_dj540_device::init_w(int state)
{
	if (m_init != state)
	{
		m_init = state;
		control_changed();
	}
}

void hp_dj540_device::autofd_w(int state)
{
	if (m_autofd != state)
	{
		m_autofd = state;
		control_changed();
	}
}

void hp_dj540_device::select_in_w(int state)
{
	if (m_select_in != state)
	{
		m_select_in = state;
		control_changed();
	}
}

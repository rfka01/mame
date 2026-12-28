// license:BSD-3-Clause
// copyright-holders:rfka01
/**********************************************************************

    DEC LA50 9-pin dot matrix printer (serial), made by TEC

    8085A (6.144 MHz), 2x 2764 ROM, 2x 2K RAM, 8155 (I/O, 256 bytes RAM,
    baud rate), 8253 (carriage steps, dot and line feed steps, 20 ms),
    8251A (serial port).

    Sources: LA50 Printer Technical Manual (EK-0LA50-TM), LA50 Printer
    Programmer Reference Manual (EK-0LA50-RM) and the firmware.  There is no
    schematic, so the meaning of the port bits comes from the firmware.

    The chip selects are decoded from A15-A10 and used for memory and I/O:
      0000-3fff   ROM
      7800-87ff   RAM (the second half at 8000 is optional)
      a0/a1       8251A
      c0-c3       8253: 0 carriage step (RST 7.5), 1 dot or line feed step
                  (RST 6.5), 2 every 20 ms (RST 5.5), all from the 3.072 MHz
                  clock of the 8085
      c4/c5       DIP switches SW1 and SW2
      c8          printhead wires 1-8
      cc          clear RST 6.5
      d0          clear RST 5.5
      d4          not ready
      d8          ready
      dc          fire the printhead
      e0-e5       8155 (the RAM is at e000 in memory space)

      8155 PA0    form feed key (low = pressed)
           PA1    line feed key (low = pressed)
           PA2    ready key ? (the firmware waits for 0 after the reset)
           PA3    0 = ready
           PA4    0 = carriage at the right end
           PA5    1 = cover open
           PA6    1 = out of paper
           PA7    1 = carriage at the left end
           PB0-3  carriage motor phases, latched by PB4
           PB7    fault lamp
           PC0-3  line feed motor phases, latched by PC4
           PC5    printhead wire 9 (low = fire)

    TODO:
    - The position of the end switches is a guess.
    - The ready/busy output (pin 11) is connected to CTS.

**********************************************************************/

#include "emu.h"
#include "la50.h"

#include "cpu/i8085/i8085.h"
#include "machine/bitmap_printer.h"
#include "machine/i8155.h"
#include "machine/i8251.h"
#include "machine/pit8253.h"

#include "la50.lh"

#define LOG_MOTOR (1U << 1)
#define LOG_DOTS  (1U << 2)

//#define VERBOSE (LOG_GENERAL | LOG_MOTOR | LOG_DOTS)
#include "logmacro.h"


namespace {

constexpr XTAL MAIN_CLOCK = 6.144_MHz_XTAL;

// a half step of the carriage motor is 1/160 inch
constexpr int UNITS_PER_INCH = 160;

constexpr int LEFT_SWITCH = 68;         // the firmware counts 68 steps from the switch to position 0
constexpr int RIGHT_SWITCH = 1440;      // beyond an 8 inch line, which starts at 64
constexpr int CARRIAGE_MIN = -8;
constexpr int CARRIAGE_MAX = 1460;

// paper
constexpr double PAPER_WIDTH = 10.0;    // inches
constexpr double PAPER_HEIGHT = 11.0;
constexpr int HDPI = 360;
constexpr int VDPI = 144;
constexpr int ROWS_PER_DOT = VDPI / 72;
constexpr double LEFT_OFFSET = 0.6;     // from the edge to carriage position 0, inches: an 8" line is centered

class la50_device : public device_t, public device_rs232_port_interface
{
public:
	la50_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock);

	virtual void input_txd(int state) override { m_usart->write_rxd(state); }

	DECLARE_INPUT_CHANGED_MEMBER(power_switch);
	DECLARE_INPUT_CHANGED_MEMBER(ready_switch);

protected:
	virtual void device_start() override ATTR_COLD;
	virtual void device_reset() override ATTR_COLD;
	virtual const tiny_rom_entry *device_rom_region() const override ATTR_COLD;
	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD;
	virtual ioport_constructor device_input_ports() const override ATTR_COLD;

private:
	void mem_map(address_map &map) ATTR_COLD;
	void io_map(address_map &map) ATTR_COLD;

	void set_power(bool on);
	void set_ready(bool ready);

	u8 dip_r(offs_t offset);
	void head_w(u8 data);
	u8 clear_step_r();
	u8 clear_tick_r();
	void clear_tick_w(u8 data);
	u8 not_ready_r();
	u8 ready_r();
	u8 fire_r();

	void step_timer_w(int state);
	void tick_timer_w(int state);

	u8 pa_r();
	void pb_w(u8 data);
	void pc_w(u8 data);

	void carriage_step(u8 pattern);
	void paper_step(u8 pattern);
	double head_position() const;
	void update_head();

	required_device<i8085a_cpu_device> m_maincpu;
	required_device<i8155_device> m_pio;
	required_device<pit8253_device> m_pit;
	required_device<i8251_device> m_usart;
	required_device<bitmap_printer_device> m_bitmap_printer;
	required_ioport m_panel;
	required_ioport_array<2> m_sw;
	required_ioport m_sensors;
	output_finder<> m_ready_led;
	output_finder<> m_fault_led;
	output_finder<> m_power_led;

	bool m_power;
	bool m_ready;
	u8 m_head;
	u8 m_pb;
	u8 m_pc;
	int m_step_timer;
	int m_tick_timer;
	int m_cr_phase;         // carriage motor half step
	int m_cr_pos;           // carriage position, half steps
	int m_cr_last;          // position before the last step
	attotime m_cr_time;     // time of the last step
	attotime m_cr_period;   // time between the last two steps
	int m_pf_phase;         // line feed motor step
};


ROM_START( la50 )
	ROM_REGION( 0x4000, "maincpu", 0 )
	ROM_LOAD( "7229-0854.ic19", 0x0000, 0x2000, CRC(919cc432) SHA1(0907cb0cbeb54d34c2175d553a8630009148ee7e) )
	ROM_LOAD( "7229-0855.ic15", 0x2000, 0x2000, CRC(cc2e4e51) SHA1(4e1bbce7ab3836319e5dd5bcf3fb14ce3dfa3c0a) )
ROM_END

const tiny_rom_entry *la50_device::device_rom_region() const
{
	return ROM_NAME( la50 );
}


INPUT_PORTS_START( la50 )
	PORT_START("PANEL")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_OTHER ) PORT_NAME("LA50 Form Feed")
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_OTHER ) PORT_NAME("LA50 Line Feed")
	PORT_BIT( 0x04, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("LA50 Ready") PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(la50_device::ready_switch), 0)
	PORT_BIT( 0x08, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("LA50 Power") PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(la50_device::power_switch), 0)

	PORT_START("SENSORS")
	PORT_CONFNAME( 0x20, 0x00, "Access cover" )
	PORT_CONFSETTING(    0x00, "Closed" )
	PORT_CONFSETTING(    0x20, "Open" )
	PORT_CONFNAME( 0x40, 0x00, "Paper" )
	PORT_CONFSETTING(    0x00, "Loaded" )
	PORT_CONFSETTING(    0x40, "Out" )

	// open = 1, the defaults are the factory settings
	PORT_START("SW1")
	PORT_DIPNAME( 0x0f, 0x0f, "Character set" )             PORT_DIPLOCATION("SW1:1,2,3,4")
	PORT_DIPSETTING(    0x0f, "United States" )
	PORT_DIPSETTING(    0x0e, "Britain" )
	PORT_DIPSETTING(    0x0d, "Finland" )
	PORT_DIPSETTING(    0x0c, "France" )
	PORT_DIPSETTING(    0x0b, "French Canada" )
	PORT_DIPSETTING(    0x0a, "Germany" )
	PORT_DIPSETTING(    0x09, "Italy" )
	PORT_DIPSETTING(    0x08, "Japan" )
	PORT_DIPSETTING(    0x07, "Norway/Denmark" )
	PORT_DIPSETTING(    0x06, "Spain" )
	PORT_DIPSETTING(    0x05, "Sweden" )
	PORT_DIPNAME( 0x10, 0x10, "Graphics aspect ratio" )     PORT_DIPLOCATION("SW1:5")
	PORT_DIPSETTING(    0x10, "2:1 (144 dpi)" )
	PORT_DIPSETTING(    0x00, "2.5:1 (180 dpi)" )
	PORT_DIPNAME( 0x20, 0x20, "Protocol" )                  PORT_DIPLOCATION("SW1:6")
	PORT_DIPSETTING(    0x20, "XON/XOFF" )
	PORT_DIPSETTING(    0x00, "Ready/Busy" )
	PORT_DIPNAME( 0x40, 0x40, "Ready/Busy polarity" )       PORT_DIPLOCATION("SW1:7")
	PORT_DIPSETTING(    0x40, "Busy = high" )
	PORT_DIPSETTING(    0x00, "Busy = low" )
	PORT_DIPNAME( 0x80, 0x80, "Right margin" )              PORT_DIPLOCATION("SW1:8")
	PORT_DIPSETTING(    0x80, "Truncate" )
	PORT_DIPSETTING(    0x00, "Wrap" )

	PORT_START("SW2")
	PORT_DIPNAME( 0x07, 0x07, "Baud rate" )                 PORT_DIPLOCATION("SW2:1,2,3")
	PORT_DIPSETTING(    0x00, "110" )
	PORT_DIPSETTING(    0x04, "200" )
	PORT_DIPSETTING(    0x02, "300" )
	PORT_DIPSETTING(    0x06, "600" )
	PORT_DIPSETTING(    0x01, "1200" )
	PORT_DIPSETTING(    0x05, "2400" )
	PORT_DIPSETTING(    0x07, "4800" )
	PORT_DIPNAME( 0x38, 0x38, "Data format" )               PORT_DIPLOCATION("SW2:4,5,6")
	PORT_DIPSETTING(    0x08, "7 bits, odd parity" )
	PORT_DIPSETTING(    0x00, "7 bits, even parity" )
	PORT_DIPSETTING(    0x18, "7 bits, 8th bit mark" )
	PORT_DIPSETTING(    0x10, "7 bits, 8th bit space" )
	PORT_DIPSETTING(    0x28, "8 bits, odd parity" )
	PORT_DIPSETTING(    0x20, "8 bits, even parity" )
	PORT_DIPSETTING(    0x38, "8 bits, no parity" )
	PORT_DIPUNKNOWN_DIPLOC( 0x40, 0x40, "SW2:7" )
	PORT_DIPUNKNOWN_DIPLOC( 0x80, 0x80, "SW2:8" )
INPUT_PORTS_END

ioport_constructor la50_device::device_input_ports() const
{
	return INPUT_PORTS_NAME( la50 );
}


la50_device::la50_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock) :
	device_t(mconfig, DEC_LA50, tag, owner, clock),
	device_rs232_port_interface(mconfig, *this),
	m_maincpu(*this, "maincpu"),
	m_pio(*this, "pio"),
	m_pit(*this, "pit"),
	m_usart(*this, "usart"),
	m_bitmap_printer(*this, "bitmap_printer"),
	m_panel(*this, "PANEL"),
	m_sw(*this, "SW%u", 1U),
	m_sensors(*this, "SENSORS"),
	m_ready_led(*this, "la50_ready_led"),
	m_fault_led(*this, "la50_fault_led"),
	m_power_led(*this, "la50_power_led"),
	m_power(true),
	m_ready(false),
	m_head(0),
	m_pb(0),
	m_pc(0),
	m_step_timer(0),
	m_tick_timer(0),
	m_cr_phase(0),
	m_cr_pos(200),
	m_cr_last(200),
	m_pf_phase(0)
{
}

void la50_device::mem_map(address_map &map)
{
	map(0x0000, 0x3fff).rom().region("maincpu", 0);
	map(0x7800, 0x87ff).ram();
	map(0xc400, 0xc7ff).r(FUNC(la50_device::dip_r));
	map(0xe000, 0xe0ff).rw(m_pio, FUNC(i8155_device::memory_r), FUNC(i8155_device::memory_w));
}

void la50_device::io_map(address_map &map)
{
	map.global_mask(0xff);
	map(0x54, 0x5f).noprw();    // accessed by the firmware, nothing known there
	map(0xa0, 0xa1).rw(m_usart, FUNC(i8251_device::read), FUNC(i8251_device::write));
	map(0xc0, 0xc3).rw(m_pit, FUNC(pit8253_device::read), FUNC(pit8253_device::write));
	map(0xc4, 0xc7).r(FUNC(la50_device::dip_r));
	map(0xc8, 0xc8).w(FUNC(la50_device::head_w));
	map(0xcc, 0xcc).r(FUNC(la50_device::clear_step_r));
	map(0xd0, 0xd0).rw(FUNC(la50_device::clear_tick_r), FUNC(la50_device::clear_tick_w));
	map(0xd4, 0xd4).r(FUNC(la50_device::not_ready_r));
	map(0xd8, 0xd8).r(FUNC(la50_device::ready_r));
	map(0xdc, 0xdc).r(FUNC(la50_device::fire_r));
	map(0xe0, 0xe7).rw(m_pio, FUNC(i8155_device::io_r), FUNC(i8155_device::io_w));
}

void la50_device::device_add_mconfig(machine_config &config)
{
	I8085A(config, m_maincpu, MAIN_CLOCK);
	m_maincpu->set_addrmap(AS_PROGRAM, &la50_device::mem_map);
	m_maincpu->set_addrmap(AS_IO, &la50_device::io_map);
	m_maincpu->in_inta_func().set_constant(0xff);   // RST 7
	m_maincpu->out_sod_func().set([this] (int state) { output_cts(state); });

	I8155(config, m_pio, MAIN_CLOCK / 2);
	m_pio->in_pa_callback().set(FUNC(la50_device::pa_r));
	m_pio->out_pb_callback().set(FUNC(la50_device::pb_w));
	m_pio->out_pc_callback().set(FUNC(la50_device::pc_w));
	m_pio->out_to_callback().set(m_usart, FUNC(i8251_device::write_txc));
	m_pio->out_to_callback().append(m_usart, FUNC(i8251_device::write_rxc));

	PIT8253(config, m_pit);
	m_pit->set_clk<0>(MAIN_CLOCK / 2);
	m_pit->set_clk<1>(MAIN_CLOCK / 2);
	m_pit->set_clk<2>(MAIN_CLOCK / 2);
	m_pit->out_handler<0>().set_inputline(m_maincpu, I8085_RST75_LINE);
	m_pit->out_handler<1>().set(FUNC(la50_device::step_timer_w));
	m_pit->out_handler<2>().set(FUNC(la50_device::tick_timer_w));

	I8251(config, m_usart, MAIN_CLOCK / 2);
	m_usart->txd_handler().set([this] (int state) { output_rxd(state); });
	m_usart->dtr_handler().set([this] (int state) { output_dsr(state); });
	m_usart->rts_handler().set([this] (int state) { output_dcd(state); });
	m_usart->rxrdy_handler().set_inputline(m_maincpu, I8085_INTR_LINE);

	BITMAP_PRINTER(config, m_bitmap_printer, int(PAPER_WIDTH * HDPI), int(PAPER_HEIGHT * VDPI), HDPI, VDPI);
	m_bitmap_printer->set_dot_style(printer_dot_style::impact_9pin());
	m_bitmap_printer->set_paper_view(3.0);
	m_bitmap_printer->set_paper_formats(0x0f, bitmap_printer_device::PAPER_FANFOLD_11);

	config.set_default_layout(layout_la50);
}

void la50_device::device_start()
{
	save_item(NAME(m_power));
	save_item(NAME(m_ready));
	save_item(NAME(m_head));
	save_item(NAME(m_pb));
	save_item(NAME(m_pc));
	save_item(NAME(m_step_timer));
	save_item(NAME(m_tick_timer));
	save_item(NAME(m_cr_phase));
	save_item(NAME(m_cr_pos));
	save_item(NAME(m_cr_last));
	save_item(NAME(m_cr_time));
	save_item(NAME(m_cr_period));
	save_item(NAME(m_pf_phase));
}

void la50_device::device_reset()
{
	m_usart->write_cts(0);
	set_power(m_power);
}

INPUT_CHANGED_MEMBER(la50_device::power_switch)
{
	// the printer is on when the machine starts
	if (newval)
		set_power(!m_power);
}

INPUT_CHANGED_MEMBER(la50_device::ready_switch)
{
	if (newval && m_power)
		set_ready(!m_ready);
}

void la50_device::set_power(bool on)
{
	m_power = on;
	m_power_led = on;
	set_ready(false);
	m_maincpu->set_input_line(INPUT_LINE_RESET, on ? CLEAR_LINE : ASSERT_LINE);
	m_maincpu->set_input_line(I8085_RST55_LINE, CLEAR_LINE);
	m_maincpu->set_input_line(I8085_RST65_LINE, CLEAR_LINE);
	m_pio->reset();
	m_usart->reset();
	if (!on)
	{
		m_fault_led = 0;
		output_cts(1);
		output_dsr(1);
		output_dcd(1);
	}
}

void la50_device::set_ready(bool ready)
{
	m_ready = ready;
	m_ready_led = ready;
}

u8 la50_device::dip_r(offs_t offset)
{
	return m_sw[BIT(offset, 0)]->read();
}

void la50_device::head_w(u8 data)
{
	m_head = data;
}

u8 la50_device::clear_step_r()
{
	if (!machine().side_effects_disabled())
		m_maincpu->set_input_line(I8085_RST65_LINE, CLEAR_LINE);
	return 0xff;
}

u8 la50_device::clear_tick_r()
{
	if (!machine().side_effects_disabled())
		m_maincpu->set_input_line(I8085_RST55_LINE, CLEAR_LINE);
	return 0xff;
}

void la50_device::clear_tick_w(u8 data)
{
	m_maincpu->set_input_line(I8085_RST55_LINE, CLEAR_LINE);
}

u8 la50_device::not_ready_r()
{
	if (!machine().side_effects_disabled())
		set_ready(false);
	return 0xff;
}

u8 la50_device::ready_r()
{
	if (!machine().side_effects_disabled())
		set_ready(true);
	return 0xff;
}

void la50_device::step_timer_w(int state)
{
	if (state && !m_step_timer)
		m_maincpu->set_input_line(I8085_RST65_LINE, ASSERT_LINE);
	m_step_timer = state;
}

void la50_device::tick_timer_w(int state)
{
	if (state && !m_tick_timer)
		m_maincpu->set_input_line(I8085_RST55_LINE, ASSERT_LINE);
	m_tick_timer = state;
}

u8 la50_device::pa_r()
{
	return (m_panel->read() & 0x07)
			| (m_ready ? 0x00 : 0x08)
			| ((m_cr_pos < RIGHT_SWITCH) ? 0x10 : 0x00)
			| m_sensors->read()
			| (m_bitmap_printer->paper_present() ? 0x00 : 0x40)
			| ((m_cr_pos <= LEFT_SWITCH) ? 0x80 : 0x00);
}

void la50_device::pb_w(u8 data)
{
	if (BIT(data, 4) && !BIT(m_pb, 4))
		carriage_step(data & 0x0f);
	m_fault_led = m_power && BIT(data, 7);
	m_pb = data;
}

void la50_device::pc_w(u8 data)
{
	if (BIT(data, 4) && !BIT(m_pc, 4))
		paper_step(data & 0x0f);
	m_pc = data;
}

void la50_device::carriage_step(u8 pattern)
{
	static constexpr u8 phases[8] = { 0x0e, 0x0c, 0x0d, 0x09, 0x0b, 0x03, 0x07, 0x06 };
	auto const found = std::find(std::begin(phases), std::end(phases), pattern);
	if (found == std::end(phases))
		return;     // motor off

	int const phase = found - std::begin(phases);
	int delta = (phase - m_cr_phase) & 7;
	if (delta > 4)
		delta -= 8;
	m_cr_phase = phase;
	if (!delta || (delta == 4))
		return;     // the motor does not turn

	m_cr_last = m_cr_pos;
	m_cr_pos = std::clamp(m_cr_pos + delta, CARRIAGE_MIN, CARRIAGE_MAX);
	m_cr_period = machine().time() - m_cr_time;
	m_cr_time = machine().time();
	LOGMASKED(LOG_MOTOR, "carriage %d (%d)\n", m_cr_pos, delta);
	update_head();
}

void la50_device::paper_step(u8 pattern)
{
	static constexpr u8 phases[4] = { 0x06, 0x03, 0x09, 0x0c };
	auto const found = std::find(std::begin(phases), std::end(phases), pattern);
	if (found == std::end(phases))
		return;

	int const phase = found - std::begin(phases);
	int const delta = (phase - m_pf_phase) & 3;
	m_pf_phase = phase;
	if (delta == 1)
		m_bitmap_printer->m_ypos += ROWS_PER_DOT;
	else if (delta == 3)
		m_bitmap_printer->m_ypos = std::max(m_bitmap_printer->min_ypos(), m_bitmap_printer->m_ypos - ROWS_PER_DOT);
	else
		return;
	LOGMASKED(LOG_MOTOR, "paper %d\n", m_bitmap_printer->m_ypos);
	m_bitmap_printer->check_new_page();
	update_head();
}

// the carriage moves evenly between two steps
double la50_device::head_position() const
{
	double const period = m_cr_period.as_double();
	double const elapsed = (machine().time() - m_cr_time).as_double();
	double const part = (period > 0.0) ? std::min(elapsed / period, 1.0) : 1.0;
	return m_cr_last + (m_cr_pos - m_cr_last) * part;
}

void la50_device::update_head()
{
	m_bitmap_printer->setheadpos(int((m_cr_pos / double(UNITS_PER_INCH) + LEFT_OFFSET) * HDPI), m_bitmap_printer->m_ypos);
}

u8 la50_device::fire_r()
{
	if (machine().side_effects_disabled())
		return 0xff;

	u16 const wires = m_head | (BIT(~m_pc, 5) << 8);
	double const pos = head_position();
	int const x = int((pos / UNITS_PER_INCH + LEFT_OFFSET) * HDPI);
	if (wires)
		LOGMASKED(LOG_DOTS, "fire %03x at %.2f\n", wires, pos);
	for (int i = 0; i < 9; i++)
	{
		if (BIT(wires, i))
			m_bitmap_printer->draw_pixel(x, m_bitmap_printer->m_ypos + i * ROWS_PER_DOT, 0);
	}
	return 0xff;
}

} // anonymous namespace


DEFINE_DEVICE_TYPE_PRIVATE(DEC_LA50, device_rs232_port_interface, la50_device, "la50", "DEC LA50 Printer")

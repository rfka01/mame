// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    König Farbgenerator F 444 C (PAL colour test pattern generator, c. 1980)

    Fully discrete, no CPU: TTL timebase from a 4.433619 MHz crystal
    (284 clocks/line, 312 lines/frame, 50 Hz), pattern logic, circle
    generator with CA3401E/MC3401 (Norton op-amps) and uA711, TBA520 chroma
    modulator, RF modulator with channel display (UAA170).

    The video signal is emulated as a netlist. Timebase and circle generator
    follow the schematics (ET-3/ET-4, 7-10-80), corrected by measurements on
    a real unit. Pattern mixing and colour are reconstructed from the data
    sheet and photos of the screen; output goes to fixfreq as R/G/B + sync
    instead of PAL chroma.

    Two netlists are available:
      f444c        fast (default, nl_f444c.cpp): WINCOMP window comparator,
                   fixed 1 us time step
      f444c_accurate  accurate (nl_f444c_accurate.cpp): uA711 macro model, analog
                   C315, dynamic time step, about 0.7 % speed;
                   select it in f444c() below

    Not emulated: RF section, sound, channel display (the LEDs only follow
    the TUNING control), DEM button, CHROMA LEVEL.

***************************************************************************/

#include "emu.h"

#include "machine/netlist.h"
#include "video/fixfreq.h"

#include "netlist/devices/net_lib.h"

#include "nl_f444c.h"

#include "screen.h"

#include "f444c.lh"


namespace {

static constexpr uint32_t FSC = 4'433'619;   // crystal CC300

class f444c_state : public driver_device
{
public:
	f444c_state(const machine_config &mconfig, device_type type, const char *tag)
		: driver_device(mconfig, type, tag)
		, m_maincpu(*this, "maincpu")
		, m_video(*this, "fixfreq")
		, m_tuning(*this, "TUNING")
		, m_leds(*this, "led%u", 0U)
	{
	}

	void f444c(machine_config &config);

	DECLARE_INPUT_CHANGED_MEMBER(tuning_changed);

protected:
	virtual void machine_reset() override ATTR_COLD;

private:
	void update_leds();

	required_device<netlist_mame_device> m_maincpu;
	required_device<fixedfreq_device> m_video;
	required_ioport m_tuning;
	output_finder<16> m_leds;
};

void f444c_state::machine_reset()
{
	update_leds();
}

void f444c_state::update_leds()
{
	// The real display (UAA170) shows the tuning voltage of the RF oscillator.
	// Here it only reflects the position of the TUNING control.
	const int led = std::min(15, int(m_tuning->read()) * 16 / 101);
	for (int i = 0; i < 16; i++)
		m_leds[i] = (i == led) ? 1 : 0;
}

INPUT_CHANGED_MEMBER(f444c_state::tuning_changed)
{
	update_leds();
}


// Pattern buttons latch (toggle). Bits as used in layout f444c.lay.
static INPUT_PORTS_START( f444c )
	PORT_START("PATTERN")
	PORT_BIT( 0x001, 0x001, IPT_OTHER ) PORT_TOGGLE PORT_NAME("COLOUR")       PORT_CODE(KEYCODE_1)     NETLIST_LOGIC_PORT_CHANGED("maincpu", "btn_color")
	PORT_BIT( 0x002, 0x000, IPT_OTHER ) PORT_TOGGLE PORT_NAME("Circle")       PORT_CODE(KEYCODE_2)     NETLIST_LOGIC_PORT_CHANGED("maincpu", "btn_circle")
	PORT_BIT( 0x004, 0x000, IPT_OTHER ) PORT_TOGGLE PORT_NAME("DEM")          PORT_CODE(KEYCODE_3)     // not emulated
	PORT_BIT( 0x008, 0x000, IPT_OTHER ) PORT_TOGGLE PORT_NAME("AXIS")         PORT_CODE(KEYCODE_4)     NETLIST_LOGIC_PORT_CHANGED("maincpu", "btn_vec")
	PORT_BIT( 0x010, 0x000, IPT_OTHER ) PORT_TOGGLE PORT_NAME("Green Field")  PORT_CODE(KEYCODE_5)     NETLIST_LOGIC_PORT_CHANGED("maincpu", "btn_green")
	PORT_BIT( 0x020, 0x000, IPT_OTHER ) PORT_TOGGLE PORT_NAME("Red Field")    PORT_CODE(KEYCODE_6)     NETLIST_LOGIC_PORT_CHANGED("maincpu", "btn_red")
	PORT_BIT( 0x040, 0x040, IPT_OTHER ) PORT_TOGGLE PORT_NAME("Colour Bars")  PORT_CODE(KEYCODE_7)     NETLIST_LOGIC_PORT_CHANGED("maincpu", "btn_bars")
	PORT_BIT( 0x080, 0x000, IPT_OTHER ) PORT_TOGGLE PORT_NAME("Checkerboard") PORT_CODE(KEYCODE_8)     NETLIST_LOGIC_PORT_CHANGED("maincpu", "btn_check")
	PORT_BIT( 0x100, 0x000, IPT_OTHER ) PORT_TOGGLE PORT_NAME("Dots")         PORT_CODE(KEYCODE_9)     NETLIST_LOGIC_PORT_CHANGED("maincpu", "btn_dots")
	PORT_BIT( 0x200, 0x000, IPT_OTHER ) PORT_TOGGLE PORT_NAME("Centre Cross") PORT_CODE(KEYCODE_0)     NETLIST_LOGIC_PORT_CHANGED("maincpu", "btn_cross")
	PORT_BIT( 0x400, 0x000, IPT_OTHER ) PORT_TOGGLE PORT_NAME("Grid")         PORT_CODE(KEYCODE_MINUS) NETLIST_LOGIC_PORT_CHANGED("maincpu", "btn_grid")

	// RF section, not emulated; only present for the layout
	PORT_START("FRONT2")
	PORT_BIT( 0x01, 0x00, IPT_OTHER ) PORT_TOGGLE PORT_NAME("SOUND")    PORT_CODE(KEYCODE_Q)
	PORT_BIT( 0x02, 0x00, IPT_OTHER ) PORT_TOGGLE PORT_NAME("Band UHF") PORT_CODE(KEYCODE_W)
	PORT_BIT( 0x04, 0x00, IPT_OTHER ) PORT_TOGGLE PORT_NAME("Band I")   PORT_CODE(KEYCODE_E)
	PORT_BIT( 0x08, 0x00, IPT_OTHER ) PORT_TOGGLE PORT_NAME("Band III") PORT_CODE(KEYCODE_R)

	PORT_START("POWER")
	PORT_BIT( 0x01, 0x01, IPT_OTHER ) PORT_TOGGLE PORT_NAME("POWER ON") PORT_CODE(KEYCODE_P)

	PORT_START("TUNING")
	PORT_ADJUSTER( 50, "TUNING" ) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(f444c_state::tuning_changed), 0)
INPUT_PORTS_END


void f444c_state::f444c(machine_config &config)
{
	// use NETLIST_NAME(f444c_accurate) for the accurate (slow) netlist
	NETLIST_CPU(config, m_maincpu, netlist::config::DEFAULT_CLOCK()).set_source(NETLIST_NAME(f444c));

	// Initial TTL_INPUT values in the netlist match the port defaults
	// (COLOUR and Colour Bars pressed).
	NETLIST_LOGIC_INPUT(config, "maincpu:btn_color",  "BTN_COLOR.IN",  0);
	NETLIST_LOGIC_INPUT(config, "maincpu:btn_circle", "BTN_CIRCLE.IN", 0);
	NETLIST_LOGIC_INPUT(config, "maincpu:btn_vec",    "BTN_VEC.IN",    0);
	NETLIST_LOGIC_INPUT(config, "maincpu:btn_green",  "BTN_GREEN.IN",  0);
	NETLIST_LOGIC_INPUT(config, "maincpu:btn_red",    "BTN_RED.IN",    0);
	NETLIST_LOGIC_INPUT(config, "maincpu:btn_bars",   "BTN_BARS.IN",   0);
	NETLIST_LOGIC_INPUT(config, "maincpu:btn_check",  "BTN_CHECK.IN",  0);
	NETLIST_LOGIC_INPUT(config, "maincpu:btn_dots",   "BTN_DOTS.IN",   0);
	NETLIST_LOGIC_INPUT(config, "maincpu:btn_cross",  "BTN_CROSS.IN",  0);
	NETLIST_LOGIC_INPUT(config, "maincpu:btn_grid",   "BTN_GRID.IN",   0);

	NETLIST_ANALOG_OUTPUT(config, "maincpu:vid_r").set_params("VID_R", "fixfreq", FUNC(fixedfreq_device::update_red));
	NETLIST_ANALOG_OUTPUT(config, "maincpu:vid_g").set_params("VID_G", "fixfreq", FUNC(fixedfreq_device::update_green));
	NETLIST_ANALOG_OUTPUT(config, "maincpu:vid_b").set_params("VID_B", "fixfreq", FUNC(fixedfreq_device::update_blue));
	NETLIST_ANALOG_OUTPUT(config, "maincpu:vid_s").set_params("VID_SYNC", "fixfreq", FUNC(fixedfreq_device::update_sync));

	// Timebase in fsc clocks: line 284 (visible 0..223, sync 232..255),
	// frame 312 lines (288 visible, vertical sync in lines 292/293).
	SCREEN(config, "screen");
	FIXFREQ(config, m_video)
		.set_monitor_clock(FSC)
		.set_horz_params(224, 232, 256, 284)
		.set_vert_params(288, 292, 294, 312)
		.set_fieldcount(1)
		.set_threshold(0.05)      // black level and sync threshold (VID_SYNC low about 0.01 V)
		.set_gain(2.2)            // white about 0.50 V -> 255
		.set_horz_scale(4)
		.set_screen("screen");

	config.set_default_layout(layout_f444c);
}


ROM_START( f444c )
ROM_END

} // anonymous namespace


//    YEAR  NAME   PARENT  COMPAT  MACHINE  INPUT  CLASS        INIT        COMPANY  FULLNAME                 FLAGS
SYST( 1980, f444c, 0,      0,      f444c,   f444c, f444c_state, empty_init, "König", "Farbgenerator F 444 C", MACHINE_NO_SOUND | MACHINE_IMPERFECT_GRAPHICS )

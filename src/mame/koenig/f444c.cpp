// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    König Farbgenerator F 444 C (PAL-Testbildgenerator, um 1980)

    Komplett diskret aufgebaut, keine CPU: TTL-Zeitbasis aus einem
    4,433619-MHz-Quarz (284 Takte/Zeile, 312 Zeilen/Bild, 50 Hz),
    Musterlogik, Kreisgenerator mit CA3401E/MC3401 (Norton-Opamps) und
    µA711, Chroma-Modulator TBA520, HF-Modulator mit Kanalanzeige (UAA170).

    Emuliert wird das Videosignal als Netlist (nl_f444c.cpp). Zeitbasis und
    Kreisgenerator folgen dem Schaltbild (ET-3/ET-4, 7-10-80), korrigiert
    durch Messungen am Gerät. Die Mustermischung und Farbe sind aus Datenblatt
    und Bildschirmfotos rekonstruiert; die Ausgabe geht als R/G/B + Sync an
    fixfreq statt über PAL-Chroma.

    Nicht emuliert: HF-Teil, Ton, Kanalanzeige (die LEDs folgen nur dem
    TUNING-Regler), DEM-Taste, CHROMA LEVEL.

***************************************************************************/

#include "emu.h"

#include "machine/netlist.h"
#include "video/fixfreq.h"

#include "netlist/devices/net_lib.h"

#include "nl_f444c.h"

#include "screen.h"

#include "f444c.lh"


namespace {

static constexpr uint32_t FSC = 4'433'619;   // Quarz CC300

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
	// Die echte Anzeige (UAA170) zeigt die Abstimmspannung des HF-Oszillators.
	// Hier bildet sie nur die Stellung des TUNING-Reglers ab.
	const int led = std::min(15, int(m_tuning->read()) * 16 / 101);
	for (int i = 0; i < 16; i++)
		m_leds[i] = (i == led) ? 1 : 0;
}

INPUT_CHANGED_MEMBER(f444c_state::tuning_changed)
{
	update_leds();
}


// Mustertasten rasten ein (Toggle). Bits wie im Layout f444c.lay.
static INPUT_PORTS_START( f444c )
	PORT_START("PATTERN")
	PORT_BIT( 0x001, 0x001, IPT_OTHER ) PORT_TOGGLE PORT_NAME("COLOUR")            PORT_CODE(KEYCODE_1)     NETLIST_LOGIC_PORT_CHANGED("maincpu", "btn_color")
	PORT_BIT( 0x002, 0x000, IPT_OTHER ) PORT_TOGGLE PORT_NAME("Kreis")             PORT_CODE(KEYCODE_2)     NETLIST_LOGIC_PORT_CHANGED("maincpu", "btn_kreis")
	PORT_BIT( 0x004, 0x000, IPT_OTHER ) PORT_TOGGLE PORT_NAME("DEM")               PORT_CODE(KEYCODE_3)     // nicht emuliert
	PORT_BIT( 0x008, 0x000, IPT_OTHER ) PORT_TOGGLE PORT_NAME("AXIS")              PORT_CODE(KEYCODE_4)     NETLIST_LOGIC_PORT_CHANGED("maincpu", "btn_vec")
	PORT_BIT( 0x010, 0x000, IPT_OTHER ) PORT_TOGGLE PORT_NAME("Grünfläche")        PORT_CODE(KEYCODE_5)     NETLIST_LOGIC_PORT_CHANGED("maincpu", "btn_green")
	PORT_BIT( 0x020, 0x000, IPT_OTHER ) PORT_TOGGLE PORT_NAME("Rotfläche")         PORT_CODE(KEYCODE_6)     NETLIST_LOGIC_PORT_CHANGED("maincpu", "btn_red")
	PORT_BIT( 0x040, 0x040, IPT_OTHER ) PORT_TOGGLE PORT_NAME("Farbbalken")        PORT_CODE(KEYCODE_7)     NETLIST_LOGIC_PORT_CHANGED("maincpu", "btn_bars")
	PORT_BIT( 0x080, 0x000, IPT_OTHER ) PORT_TOGGLE PORT_NAME("Schachbrett")       PORT_CODE(KEYCODE_8)     NETLIST_LOGIC_PORT_CHANGED("maincpu", "btn_check")
	PORT_BIT( 0x100, 0x000, IPT_OTHER ) PORT_TOGGLE PORT_NAME("Punkte")            PORT_CODE(KEYCODE_9)     NETLIST_LOGIC_PORT_CHANGED("maincpu", "btn_dots")
	PORT_BIT( 0x200, 0x000, IPT_OTHER ) PORT_TOGGLE PORT_NAME("Zentrierkreuz")     PORT_CODE(KEYCODE_0)     NETLIST_LOGIC_PORT_CHANGED("maincpu", "btn_cross")
	PORT_BIT( 0x400, 0x000, IPT_OTHER ) PORT_TOGGLE PORT_NAME("Gitter")            PORT_CODE(KEYCODE_MINUS) NETLIST_LOGIC_PORT_CHANGED("maincpu", "btn_grid")

	// HF-Teil, nicht emuliert; nur für das Layout vorhanden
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
	NETLIST_CPU(config, m_maincpu, netlist::config::DEFAULT_CLOCK()).set_source(NETLIST_NAME(f444c));

	// Startwerte der TTL_INPUTs in der Netlist entsprechen den Port-Vorgaben
	// (COLOUR und Farbbalken gedrückt).
	NETLIST_LOGIC_INPUT(config, "maincpu:btn_color", "BTN_COLOR.IN", 0);
	NETLIST_LOGIC_INPUT(config, "maincpu:btn_kreis", "BTN_KREIS.IN", 0);
	NETLIST_LOGIC_INPUT(config, "maincpu:btn_vec",   "BTN_VEC.IN",   0);
	NETLIST_LOGIC_INPUT(config, "maincpu:btn_green", "BTN_GREEN.IN", 0);
	NETLIST_LOGIC_INPUT(config, "maincpu:btn_red",   "BTN_RED.IN",   0);
	NETLIST_LOGIC_INPUT(config, "maincpu:btn_bars",  "BTN_BARS.IN",  0);
	NETLIST_LOGIC_INPUT(config, "maincpu:btn_check", "BTN_CHECK.IN", 0);
	NETLIST_LOGIC_INPUT(config, "maincpu:btn_dots",  "BTN_DOTS.IN",  0);
	NETLIST_LOGIC_INPUT(config, "maincpu:btn_cross", "BTN_CROSS.IN", 0);
	NETLIST_LOGIC_INPUT(config, "maincpu:btn_grid",  "BTN_GRID.IN",  0);

	NETLIST_ANALOG_OUTPUT(config, "maincpu:vid_r").set_params("VID_R", "fixfreq", FUNC(fixedfreq_device::update_red));
	NETLIST_ANALOG_OUTPUT(config, "maincpu:vid_g").set_params("VID_G", "fixfreq", FUNC(fixedfreq_device::update_green));
	NETLIST_ANALOG_OUTPUT(config, "maincpu:vid_b").set_params("VID_B", "fixfreq", FUNC(fixedfreq_device::update_blue));
	NETLIST_ANALOG_OUTPUT(config, "maincpu:vid_s").set_params("VID_SYNC", "fixfreq", FUNC(fixedfreq_device::update_sync));

	// Zeitbasis in Takten von fsc: Zeile 284 (sichtbar 0..223, Sync 232..255),
	// Bild 312 Zeilen (sichtbar 288, V-Sync in Zeile 292/293).
	SCREEN(config, "screen");
	FIXFREQ(config, m_video)
		.set_monitor_clock(FSC)
		.set_horz_params(224, 232, 256, 284)
		.set_vert_params(288, 292, 294, 312)
		.set_fieldcount(1)
		.set_threshold(0.05)      // Schwarzwert und Sync-Schwelle (VID_SYNC low ca. 0.01 V)
		.set_gain(2.2)            // Weiß ca. 0.50 V -> 255
		.set_horz_scale(4)
		.set_screen("screen");

	config.set_default_layout(layout_f444c);
}


ROM_START( f444c )
ROM_END

} // anonymous namespace


//    YEAR  NAME   PARENT  COMPAT  MACHINE  INPUT  CLASS        INIT        COMPANY  FULLNAME                      FLAGS
SYST( 1980, f444c, 0,      0,      f444c,   f444c, f444c_state, empty_init, "König", "Farbgenerator F 444 C", MACHINE_NO_SOUND | MACHINE_IMPERFECT_GRAPHICS )

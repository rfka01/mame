// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    HP LaserJet 4 and LaserJet 4 Plus on their own

    The printers (machine/hp_lj4.cpp) without a computer: the control
    panel and the paper view; the self test and the other test pages
    print from the TEST MENU.  Print jobs come from a computer with the
    printer on its Centronics port (options hplj4, hplj4p and hplj4mp).
    The 4M Plus is the 4 Plus with the PostScript SIMM and 6 MB.

***************************************************************************/

#include "emu.h"

#include "machine/hp_lj4.h"


namespace {

class laserjet4_state : public driver_device
{
public:
	laserjet4_state(const machine_config &mconfig, device_type type, const char *tag) :
		driver_device(mconfig, type, tag),
		m_printer(*this, "printer")
	{
	}

	void laserjet4(machine_config &config) ATTR_COLD { HP_LJ4(config, m_printer); }
	void laserjet4p(machine_config &config) ATTR_COLD { HP_LJ4P(config, m_printer); }
	void laserjet4mp(machine_config &config) ATTR_COLD { HP_LJ4MP(config, m_printer); }

private:
	required_device<hp_lj4_device> m_printer;
};


ROM_START( laserjet4 )
ROM_END

ROM_START( laserjet4p )
ROM_END

ROM_START( laserjet4mp )
ROM_END

} // anonymous namespace


//    YEAR  NAME         PARENT      COMPAT  MACHINE      INPUT  CLASS            INIT        COMPANY            FULLNAME           FLAGS
SYST( 1992, laserjet4,   0,          0,      laserjet4,   0,     laserjet4_state, empty_init, "Hewlett-Packard", "LaserJet 4",      MACHINE_NOT_WORKING | MACHINE_NO_SOUND_HW )
SYST( 1994, laserjet4p,  0,          0,      laserjet4p,  0,     laserjet4_state, empty_init, "Hewlett-Packard", "LaserJet 4 Plus", MACHINE_NOT_WORKING | MACHINE_NO_SOUND_HW )
SYST( 1994, laserjet4mp, laserjet4p, 0,      laserjet4mp, 0,     laserjet4_state, empty_init, "Hewlett-Packard", "LaserJet 4M Plus", MACHINE_NOT_WORKING | MACHINE_NO_SOUND_HW )

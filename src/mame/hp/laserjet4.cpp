// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    HP LaserJet 4, LaserJet 4 Plus and LaserJet 4ML on their own

    The printers (machine/hp_lj4.cpp) with a computer's RS-232 port on
    their serial interface: the control panel and the paper view; the
    self test and the other test pages print from the TEST MENU.  By
    default a null modem takes print jobs from a file or a network
    socket, e.g.

        mame laserjet4mplus -bitb page.ps
        mame laserjet4plus -bitb socket.127.0.0.1:2000

    Set the same baud rate in the printer's SERIAL MENU and in the null
    modem (9600 by default); the null modem stops on the printer's DTR.
    The printer answers on the serial port (PostScript sends ^D at the
    end of each job and its error messages); with a file the answers go
    into the same file and overwrite the data still to come, so send
    PostScript through a socket.
    The paper in the upper cassette (A4, Letter, Legal, Executive) is set
    in the machine configuration; the SIMMs (RAM, font SIMMs, on the 4
    Plus and 4M Plus PostScript) are slot options, e.g.
    -printer:simm1 ram8m.
    On a computer's Centronics or RS-232 port the printers are the
    options hplj4, hplj4plus and hplj4mplus.
    The 4M Plus is the 4 Plus with the PostScript SIMM and 6 MB.
    Test files for PostScript: the examples by Ivan Sostarko,
    https://github.com/ivansostarko/postscript-examples

    The LaserJet 4ML has only a parallel port and LocalTalk:
    on its own it prints its PostScript demo page (press the
    button briefly while the Ready light is on); print jobs come from a
    computer that has it on its Centronics port or, a Macintosh, on its
    printer port (option hplj4ml).

***************************************************************************/

#include "emu.h"

#include "bus/rs232/rs232.h"
#include "machine/hp_lj4.h"


namespace {

class laserjet4_state : public driver_device
{
public:
	laserjet4_state(const machine_config &mconfig, device_type type, const char *tag) :
		driver_device(mconfig, type, tag),
		m_printer(*this, "printer"),
		m_host(*this, "host")
	{
	}

	void laserjet4ml(machine_config &config) ATTR_COLD { HP_LJ4ML(config, m_printer); }

	void laserjet4(machine_config &config) ATTR_COLD { HP_LJ4(config, m_printer); host(config); }
	void laserjet4plus(machine_config &config) ATTR_COLD { HP_LJ4PLUS(config, m_printer); host(config); }
	void laserjet4mplus(machine_config &config) ATTR_COLD { HP_LJ4MPLUS(config, m_printer); host(config); }

private:
	required_device<hp_lj4_device> m_printer;
	optional_device<rs232_port_device> m_host;

	void host(machine_config &config) ATTR_COLD;
};

DEVICE_INPUT_DEFAULTS_START( null_modem )
	DEVICE_INPUT_DEFAULTS( "FLOW_CONTROL", 0x07, 0x02 )  // DTR
DEVICE_INPUT_DEFAULTS_END

void laserjet4_state::host(machine_config &config)
{
	RS232_PORT(config, m_host, default_rs232_devices, "null_modem");
	m_host->set_option_device_input_defaults("null_modem", DEVICE_INPUT_DEFAULTS_NAME(null_modem));
	m_host->rxd_handler().set(m_printer, FUNC(hp_lj4_device::rxd_w));

	m_printer->txd_cb().set(m_host, FUNC(rs232_port_device::write_txd));
	m_printer->dtr_cb().set(m_host, FUNC(rs232_port_device::write_dtr));
}


ROM_START( laserjet4 )
ROM_END

ROM_START( laserjet4plus )
ROM_END

ROM_START( laserjet4mplus )
ROM_END

ROM_START( laserjet4ml )
ROM_END

} // anonymous namespace


//    YEAR  NAME         PARENT      COMPAT  MACHINE      INPUT  CLASS            INIT        COMPANY            FULLNAME           FLAGS
SYST( 1992, laserjet4,   0,          0,      laserjet4,   0,     laserjet4_state, empty_init, "Hewlett-Packard", "LaserJet 4",      MACHINE_NOT_WORKING | MACHINE_NO_SOUND_HW )
SYST( 1994, laserjet4plus,  0,          0,      laserjet4plus,  0,     laserjet4_state, empty_init, "Hewlett-Packard", "LaserJet 4 Plus", MACHINE_NOT_WORKING | MACHINE_NO_SOUND_HW )
SYST( 1994, laserjet4mplus, laserjet4plus, 0,      laserjet4mplus, 0,     laserjet4_state, empty_init, "Hewlett-Packard", "LaserJet 4M Plus", MACHINE_NOT_WORKING | MACHINE_NO_SOUND_HW )
SYST( 1993, laserjet4ml, 0,          0,      laserjet4ml, 0,     laserjet4_state, empty_init, "Hewlett-Packard", "LaserJet 4ML",    MACHINE_NOT_WORKING | MACHINE_NO_SOUND_HW )

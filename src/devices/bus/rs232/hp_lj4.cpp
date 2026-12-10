// license:BSD-3-Clause
// copyright-holders:rfka01
/**********************************************************************

    HP LaserJet 4, 4 Plus and 4M Plus on an RS-232 port, and the
    LaserJet 4ML on a Macintosh printer port (LocalTalk)

    The printers themselves are machine/hp_lj4.cpp.  Set the computer's
    baud rate in the printer's SERIAL MENU (9600 by default) and keep
    PACING=DTR/DSR: the printer's DTR goes to the computer as DSR and CTS.
    The printers answer on their TxD (PostScript sends ^D at the end of
    each job and its error messages).

    The 4ML is connected by LocalTalk: the TxD and RxD lines carry the
    data bits of the SDLC frames as MAME's z80scc sends and receives them
    in SDLC mode (no FM0 coding, no transceiver); only the computer and
    the printer are on this network.  Choose LocalTalk for the printer
    port in the Macintosh's Control Panel (or PRAM).

**********************************************************************/

#include "emu.h"
#include "hp_lj4.h"

#include "machine/hp_lj4.h"


namespace {

template <class Printer>
class rs232_hp_lj4_device_base : public device_t, public device_rs232_port_interface
{
protected:
	rs232_hp_lj4_device_base(const machine_config &mconfig, device_type type, const char *tag, device_t *owner, u32 clock) :
		device_t(mconfig, type, tag, owner, clock),
		device_rs232_port_interface(mconfig, *this),
		m_printer(*this, "printer")
	{
	}

	// device_rs232_port_interface implementation: data from the computer arrives on the
	// printer's RxD
	virtual void input_txd(int state) override { m_printer->rxd_w(state); }

	// device_t implementation
	virtual void device_start() override ATTR_COLD { }

	virtual void device_reset() override ATTR_COLD
	{
		output_dcd(0);
	}

	void printer_lines()
	{
		m_printer->txd_cb().set(FUNC(rs232_hp_lj4_device_base::output_rxd));
		// the printer's DTR goes to the computer as DSR and CTS
		m_printer->dtr_cb().set(FUNC(rs232_hp_lj4_device_base::output_dsr));
		m_printer->dtr_cb().append(FUNC(rs232_hp_lj4_device_base::output_cts));
	}

	required_device<Printer> m_printer;
};

class rs232_hp_lj4_device : public rs232_hp_lj4_device_base<hp_lj4_device>
{
public:
	rs232_hp_lj4_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock) :
		rs232_hp_lj4_device_base<hp_lj4_device>(mconfig, RS232_HP_LJ4, tag, owner, clock)
	{
	}

protected:
	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD { HP_LJ4(config, m_printer); printer_lines(); }
};

class rs232_hp_lj4plus_device : public rs232_hp_lj4_device_base<hp_lj4plus_device>
{
public:
	rs232_hp_lj4plus_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock) :
		rs232_hp_lj4_device_base<hp_lj4plus_device>(mconfig, RS232_HP_LJ4PLUS, tag, owner, clock)
	{
	}

protected:
	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD { HP_LJ4PLUS(config, m_printer); printer_lines(); }
};

class rs232_hp_lj4mp_device : public rs232_hp_lj4_device_base<hp_lj4mp_device>
{
public:
	rs232_hp_lj4mp_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock) :
		rs232_hp_lj4_device_base<hp_lj4mp_device>(mconfig, RS232_HP_LJ4MPLUS, tag, owner, clock)
	{
	}

protected:
	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD { HP_LJ4MPLUS(config, m_printer); printer_lines(); }
};

class rs232_hp_lj4ml_device : public device_t, public device_rs232_port_interface
{
public:
	rs232_hp_lj4ml_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock) :
		device_t(mconfig, RS232_HP_LJ4ML, tag, owner, clock),
		device_rs232_port_interface(mconfig, *this),
		m_printer(*this, "printer")
	{
	}

	virtual void input_txd(int state) override { m_printer->lt_rxd_w(state); }

protected:
	virtual void device_start() override ATTR_COLD { }

	virtual void device_reset() override ATTR_COLD
	{
		output_rxd(1);
		output_dcd(0);
		output_dsr(0);
		output_cts(0);
	}

	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD
	{
		HP_LJ4ML(config, m_printer);
		m_printer->lt_txd_cb().set(FUNC(rs232_hp_lj4ml_device::output_rxd));
	}

private:
	required_device<hp_lj4ml_device> m_printer;
};

} // anonymous namespace


DEFINE_DEVICE_TYPE_PRIVATE(RS232_HP_LJ4, device_rs232_port_interface, rs232_hp_lj4_device, "rs232_hplj4", "HP LaserJet 4 (RS-232)")
DEFINE_DEVICE_TYPE_PRIVATE(RS232_HP_LJ4PLUS, device_rs232_port_interface, rs232_hp_lj4plus_device, "rs232_hplj4plus", "HP LaserJet 4 Plus (RS-232)")
DEFINE_DEVICE_TYPE_PRIVATE(RS232_HP_LJ4MPLUS, device_rs232_port_interface, rs232_hp_lj4mp_device, "rs232_hplj4mplus", "HP LaserJet 4M Plus (RS-232)")
DEFINE_DEVICE_TYPE_PRIVATE(RS232_HP_LJ4ML, device_rs232_port_interface, rs232_hp_lj4ml_device, "rs232_hplj4ml", "HP LaserJet 4ML (LocalTalk)")

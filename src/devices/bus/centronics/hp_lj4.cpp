// license:BSD-3-Clause
// copyright-holders:rfka01
/**********************************************************************

    HP LaserJet 4, LaserJet 4 Plus and LaserJet 4ML on a Centronics port

    The printers themselves are machine/hp_lj4.cpp.  The printer's views
    (paper and control panel) are added to the computer's views.

**********************************************************************/

#include "emu.h"
#include "hp_lj4.h"

#include "machine/hp_lj4.h"


namespace {

template <typename Printer>
class centronics_hp_lj4_device_base : public device_t, public device_centronics_peripheral_interface
{
protected:
	centronics_hp_lj4_device_base(const machine_config &mconfig, device_type type, const char *tag, device_t *owner, u32 clock) :
		device_t(mconfig, type, tag, owner, clock),
		device_centronics_peripheral_interface(mconfig, *this),
		m_printer(*this, "printer"),
		m_data(0)
	{
	}

	// device_centronics_peripheral_interface implementation
	virtual void input_strobe(int state) override { m_printer->strobe_w(state); }
	virtual void input_init(int state) override { m_printer->init_w(state); }
	virtual void input_data0(int state) override { data_bit(0, state); }
	virtual void input_data1(int state) override { data_bit(1, state); }
	virtual void input_data2(int state) override { data_bit(2, state); }
	virtual void input_data3(int state) override { data_bit(3, state); }
	virtual void input_data4(int state) override { data_bit(4, state); }
	virtual void input_data5(int state) override { data_bit(5, state); }
	virtual void input_data6(int state) override { data_bit(6, state); }
	virtual void input_data7(int state) override { data_bit(7, state); }
	virtual bool supports_pin35_5v() override { return true; }

	// device_t implementation
	virtual void device_start() override ATTR_COLD
	{
		save_item(NAME(m_data));
	}

	void printer_lines()
	{
		m_printer->busy_cb().set(FUNC(centronics_hp_lj4_device_base::output_busy));
		m_printer->ack_cb().set(FUNC(centronics_hp_lj4_device_base::output_ack));
		m_printer->perror_cb().set(FUNC(centronics_hp_lj4_device_base::output_perror));
		m_printer->fault_cb().set(FUNC(centronics_hp_lj4_device_base::output_fault));
		m_printer->select_cb().set(FUNC(centronics_hp_lj4_device_base::output_select));
	}

	required_device<Printer> m_printer;

private:
	u8 m_data;

	void data_bit(int bit, int state)
	{
		if (state)
			m_data |= 1 << bit;
		else
			m_data &= ~(1 << bit);
		m_printer->data_w(m_data);
	}
};

class centronics_hp_lj4_device : public centronics_hp_lj4_device_base<hp_lj4_device>
{
public:
	centronics_hp_lj4_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock) :
		centronics_hp_lj4_device_base<hp_lj4_device>(mconfig, CENTRONICS_HP_LJ4, tag, owner, clock)
	{
	}

protected:
	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD { HP_LJ4(config, m_printer); printer_lines(); }
};

class centronics_hp_lj4plus_device : public centronics_hp_lj4_device_base<hp_lj4plus_device>
{
public:
	centronics_hp_lj4plus_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock) :
		centronics_hp_lj4_device_base<hp_lj4plus_device>(mconfig, CENTRONICS_HP_LJ4PLUS, tag, owner, clock)
	{
	}

protected:
	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD { HP_LJ4PLUS(config, m_printer); printer_lines(); }
};

class centronics_hp_lj4mp_device : public centronics_hp_lj4_device_base<hp_lj4mp_device>
{
public:
	centronics_hp_lj4mp_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock) :
		centronics_hp_lj4_device_base<hp_lj4mp_device>(mconfig, CENTRONICS_HP_LJ4MPLUS, tag, owner, clock)
	{
	}

protected:
	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD { HP_LJ4MPLUS(config, m_printer); printer_lines(); }
};

class centronics_hp_lj4ml_device : public centronics_hp_lj4_device_base<hp_lj4ml_device>
{
public:
	centronics_hp_lj4ml_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock) :
		centronics_hp_lj4_device_base<hp_lj4ml_device>(mconfig, CENTRONICS_HP_LJ4ML, tag, owner, clock)
	{
	}

protected:
	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD { HP_LJ4ML(config, m_printer); printer_lines(); }
};

} // anonymous namespace


DEFINE_DEVICE_TYPE_PRIVATE(CENTRONICS_HP_LJ4, device_centronics_peripheral_interface, centronics_hp_lj4_device, "centronics_hplj4", "HP LaserJet 4 (Centronics)")
DEFINE_DEVICE_TYPE_PRIVATE(CENTRONICS_HP_LJ4PLUS, device_centronics_peripheral_interface, centronics_hp_lj4plus_device, "centronics_hplj4plus", "HP LaserJet 4 Plus (Centronics)")
DEFINE_DEVICE_TYPE_PRIVATE(CENTRONICS_HP_LJ4MPLUS, device_centronics_peripheral_interface, centronics_hp_lj4mp_device, "centronics_hplj4mplus", "HP LaserJet 4M Plus (Centronics)")
DEFINE_DEVICE_TYPE_PRIVATE(CENTRONICS_HP_LJ4ML, device_centronics_peripheral_interface, centronics_hp_lj4ml_device, "centronics_hplj4ml", "HP LaserJet 4ML (Centronics)")

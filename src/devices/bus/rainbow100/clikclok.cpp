// license:GPL-2.0+
// copyright-holders:Miodrag Milanovic,Karl-Ludwig Deisenhofer
/***************************************************************************

    Suitable Solutions ClikClok for the DEC Rainbow 100

    Battery-backed Dallas phantom clock.  It has no address of its own: a
    pattern of 64 bits opens it for the next 64 accesses, which replace those
    to the memory chip.  There are two versions that are not interchangeable:

    PC100-A     between the system module and the NVRAM.  The bits are written
                as D0.
    PC100-B,    between the system module and the upper firmware ROM.  The bits
    PC100+      are written with read accesses, A2 selects the direction and
                A0 is the data.

    Programs, all for MS-DOS:
    CLIKA.COM       V1.03A  PC100-A
    CLIKCLOK.COM    V1.01   PC100-B
    CLIKF4.COM      V1.00   PC100-B, with the clock at F4000h
    RBCLIK21.COM            PC100-B, by Vincent Esser, with four-digit years

    Start them without parameters to read the clock, or with a date (mm/dd/yy)
    and/or a time (hh:mm:ss) to set it.

    The time is the one of the host after each start of the emulation, a
    changed time is lost.

    TODO:
    - CLIKF4.COM needs the add-on in the socket of the lower firmware ROM.

***************************************************************************/

#include "emu.h"
#include "clikclok.h"

#include "machine/ds1215.h"


namespace {

//**************************************************************************
//  PC100-A
//**************************************************************************

class rainbow_clikclok_a_device : public device_t, public device_rainbow_clock_interface
{
public:
	rainbow_clikclok_a_device(machine_config const &mconfig, char const *tag, device_t *owner, u32 clock = 0)
		: device_t(mconfig, RAINBOW_CLIKCLOK_A, tag, owner, clock)
		, device_rainbow_clock_interface(mconfig, *this)
		, m_rtc(*this, "rtc")
	{
	}

	virtual u8 read(offs_t offset, u8 data) override
	{
		bool const selected = m_rtc->ceo_r();
		u8 const bit = m_rtc->read();
		return selected ? ((data & 0xfe) | bit) : data;
	}

	virtual bool write(offs_t offset, u8 data) override
	{
		bool const selected = m_rtc->ceo_r();
		m_rtc->write(BIT(data, 0));
		return !selected;
	}

protected:
	virtual void device_start() override ATTR_COLD { }

	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD
	{
		DS1215(config, m_rtc);
	}

private:
	required_device<ds1215_device> m_rtc;
};


//**************************************************************************
//  PC100-B
//**************************************************************************

class rainbow_clikclok_b_device : public device_t, public device_rainbow_clock_interface
{
public:
	rainbow_clikclok_b_device(machine_config const &mconfig, char const *tag, device_t *owner, u32 clock = 0)
		: device_t(mconfig, RAINBOW_CLIKCLOK_B, tag, owner, clock)
		, device_rainbow_clock_interface(mconfig, *this)
		, m_rtc(*this, "rtc")
	{
	}

	virtual u8 read(offs_t offset, u8 data) override
	{
		bool const selected = m_rtc->ceo_r();
		u8 const bit = m_rtc->read(offset);
		return selected ? ((data & 0xfe) | bit) : data;
	}

protected:
	virtual void device_start() override ATTR_COLD { }

	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD
	{
		DS1216E(config, m_rtc);
	}

private:
	required_device<ds1216e_device> m_rtc;
};

} // anonymous namespace


DEFINE_DEVICE_TYPE_PRIVATE(RAINBOW_CLIKCLOK_A, device_rainbow_clock_interface, rainbow_clikclok_a_device, "rainbow_clikclok_a", "Suitable Solutions ClikClok (Rainbow 100-A)")
DEFINE_DEVICE_TYPE_PRIVATE(RAINBOW_CLIKCLOK_B, device_rainbow_clock_interface, rainbow_clikclok_b_device, "rainbow_clikclok_b", "Suitable Solutions ClikClok (Rainbow 100-B)")

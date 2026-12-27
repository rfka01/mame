// license:GPL-2.0+
// copyright-holders:Miodrag Milanovic,Karl-Ludwig Deisenhofer
/***************************************************************************

    Corvus flat cable interface for the DEC Rainbow 100

    Connects up to four Corvus disk drives (Rev. B/H) with their own
    controllers.

    Port 20h   data
    Port 21h   status (read only)
               bit 0   READY  0 = the controller is ready
               bit 1   DIRC   0 = controller to host, 1 = host to controller

    The register layout is taken from the drivers on the Corvus Constellation
    II disks for the Rainbow.  CLINK86F waits until both bits are clear before
    it reads an answer, but only checks bit 0 before it writes.

    Usage: -bundle corvus -hard1 corvus11.chd

    Create an empty 11 MB drive with
      chdman createhd -c none -chs 306,4,20 -ss 512 -o corvus11.chd
    The 6 MB drive has 2 heads, the 20 MB drive has 6.

    To set up the drive for CP/M 2.x with the Constellation II disks:
    1) Boot CP/M with disk 3 in drive B, change to drive B and start CLINK86F,
       then DIAG.  Insert disk 2 in drive A when asked for it.
    2) Choose D (disk diagnostic), slot 1, F (format) and accept all defaults.
       The format switch does not exist here.  This also writes the firmware.
    3) Boot again, start CLINK86F and SYSGEN, insert disk 1 in drive A.  The
       password is HAI.  Choose I (initialize) and accept all defaults.
    4) From now on CLINK86F and LOGON with the name DRBCPUSER mount the CP/M
       volume as drive E.

    TODO:
    - No picture or schematic of the card has been found.  The ports are those
      of BDL SEL 1 L, which is only available on the bundle option connectors.
      It is not known if the card grounds BDL PRES L; the firmware takes a card
      that does for a hard disk controller or a communications option.
    - The Constellation II disks also support an Omninet transporter card.

***************************************************************************/

#include "emu.h"
#include "corvus.h"

#include "imagedev/harddriv.h"
#include "machine/corvushd.h"


namespace {

class rainbow_corvus_device : public device_t, public device_rainbow_bundle_interface
{
public:
	rainbow_corvus_device(machine_config const &mconfig, char const *tag, device_t *owner, u32 clock = 0);

	virtual bool present() const override { return false; }
	virtual u8 sel1_r(offs_t offset) override;
	virtual void sel1_w(offs_t offset, u8 data) override;

protected:
	virtual void device_start() override ATTR_COLD { }
	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD;

private:
	required_device<corvus_hdc_device> m_hdc;
};

rainbow_corvus_device::rainbow_corvus_device(machine_config const &mconfig, char const *tag, device_t *owner, u32 clock)
	: device_t(mconfig, RAINBOW_CORVUS, tag, owner, clock)
	, device_rainbow_bundle_interface(mconfig, *this)
	, m_hdc(*this, "hdc")
{
}

void rainbow_corvus_device::device_add_mconfig(machine_config &config)
{
	CORVUS_HDC(config, m_hdc, 0);
	HARDDISK(config, "harddisk1", "corvus_hdd");
	HARDDISK(config, "harddisk2", "corvus_hdd");
	HARDDISK(config, "harddisk3", "corvus_hdd");
	HARDDISK(config, "harddisk4", "corvus_hdd");
}

u8 rainbow_corvus_device::sel1_r(offs_t offset)
{
	switch (offset)
	{
	case 0:
		if (!machine().side_effects_disabled())
		{
			activity_w(1);
			return m_hdc->read();
		}
		break;

	case 1:
		{
			u8 const status = m_hdc->status_r();
			return 0xfc | (BIT(~status, 6) << 1) | BIT(status, 7);
		}
	}
	return 0xff;
}

void rainbow_corvus_device::sel1_w(offs_t offset, u8 data)
{
	if (offset == 0)
	{
		activity_w(1);
		m_hdc->write(data);
	}
}

} // anonymous namespace


DEFINE_DEVICE_TYPE_PRIVATE(RAINBOW_CORVUS, device_rainbow_bundle_interface, rainbow_corvus_device, "rainbow_corvus", "Corvus flat cable interface (DEC Rainbow)")

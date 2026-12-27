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
    II disks for the Rainbow and from the source of the older CP/M 1.x driver
    (CLINK86.A86 in drcdutil.td0).  Both wait until the two bits are clear
    before they read an answer, but only check bit 0 before they write.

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

    To set up the 11 MB drive for CP/M 1.0 with drcdutil.td0:
    1) Boot CP/M 1.0 with drcdutil in drive A and a copy of the CP/M disk in
       drive B, and enter B:SUBMIT A:HINSTALL.  The last PIP command does not
       work because it lacks the drive; use PIP B:PRMTVPVT.SYS=A:HPRMTVPV.SYS
    2) The drive must have been formatted.  Boot the new CP/M disk and start
       PUTGET.  Choose F (fill), drive 1, byte E5, and write 64 sectors at 2320
       and 64 sectors at 48592.  This clears the two directories.
    3) CLINK2TN mounts the two volumes as drives E and F.  It is needed after
       each start.  CLINK2FV and CLINK2TW are for 6 MB and 20 MB drives.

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

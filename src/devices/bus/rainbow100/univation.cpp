// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    Univation hard disk host adapter and memory board (HBA/MEM) for the
    Rainbow 100

    Memory extension of 256K, 512K or 768K with a SASI interface.  The board
    plugs into J6, a clip on the 74LS138 of the system module (tap-in
    connector) provides the option select signal.  Jumper E5 selects the
    start address of the memory (in for the PC100-A, out for the PC100-B).

    The drive controller is a standard board in the external drive cabinet.
    An Adaptec ACB-4000A was found in one unit.

    Option Select 4
    70      R/W data, with REQ/ACK handshake
    71      R   status: 0 REQ, 1 BSY, 2 MSG, 3 C/D, 4 I/O
    71      W   any write resets the bus
    72      W   bit 0 is SEL

    There is no ROM and no interrupt.  The Rainbow boots from a diskette with
    the Univation driver in IO.SYS, the driver reads the partitions from the
    first block of the disk ("ho" or "hi" block) and makes drive E: the
    default.  Univation's own setup programs are not available.

    A 10 MB disk, as the one in the manual:
    >chdman createhd -c none -chs 306,4,17 -ss 512 -o univation.chd
    >mame rainbow -memopt univation -hard1 univation.chd -flop1 dos211.img

    The controller formats 17 sectors of 512 bytes per track with an
    interleave of 1, and 18 with any other.  The image needs the same number.

    Sources: Univation manual of April 1986 and the DOS 2.11 driver.  Warner
    Losh recovered the driver from the hard disk of a used unit and
    disassembled it (https://github.com/bsdimp/rainbow100, 3rdparty/univation:
    univ211.bin, patch.211 for IO.SYS, src/univdrv.S).

    The registers are only known from the driver.  Assumptions:
    - The unused status bits read as 1.
    - Only A0 and A1 are decoded.
    - Length of the reset pulse.

***************************************************************************/

#include "emu.h"
#include "univation.h"

#include "bus/nscsi/devices.h"
#include "machine/nscsi_bus.h"
#include "machine/nscsi_cb.h"


namespace {

class rainbow_univation_device : public device_t, public device_rainbow_memopt_interface
{
public:
	rainbow_univation_device(machine_config const &mconfig, char const *tag, device_t *owner, u32 clock)
		: device_t(mconfig, RAINBOW_UNIVATION, tag, owner, clock)
		, device_rainbow_memopt_interface(mconfig, *this)
		, m_sasi(*this, "sasi:7:host")
		, m_reset_timer(nullptr)
		, m_latch(0)
	{
	}

	virtual u8 sel4_r(offs_t offset) override;
	virtual void sel4_w(offs_t offset, u8 data) override;

protected:
	virtual void device_start() override ATTR_COLD;
	virtual void device_reset() override ATTR_COLD;
	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD;

private:
	required_device<nscsi_callback_device> m_sasi;
	emu_timer *m_reset_timer;
	u8 m_latch;

	TIMER_CALLBACK_MEMBER(reset_off) { m_sasi->rst_w(0); }

	void req_w(int state);
	void io_w(int state);
};

void rainbow_univation_device::device_add_mconfig(machine_config &config)
{
	NSCSI_BUS(config, "sasi");
	NSCSI_CONNECTOR(config, "sasi:0", default_scsi_devices, "acb4000a");
	for (int i = 1; i < 7; i++)
		NSCSI_CONNECTOR(config, util::string_format("sasi:%d", i).c_str(), default_scsi_devices, nullptr);
	NSCSI_CONNECTOR(config, "sasi:7").option_set("host", NSCSI_CB).machine_config(
			[this] (device_t *device)
			{
				auto &host = downcast<nscsi_callback_device &>(*device);
				host.req_callback().set(*this, FUNC(rainbow_univation_device::req_w));
				host.io_callback().set(*this, FUNC(rainbow_univation_device::io_w));
			});
}

void rainbow_univation_device::device_start()
{
	m_reset_timer = timer_alloc(FUNC(rainbow_univation_device::reset_off), this);

	save_item(NAME(m_latch));
}

void rainbow_univation_device::device_reset()
{
	m_latch = 0;
	m_sasi->write(0);
	m_sasi->ack_w(0);
	m_sasi->sel_w(0);
	m_sasi->rst_w(1);
	m_reset_timer->adjust(attotime::from_usec(25));
}

void rainbow_univation_device::req_w(int state)
{
	if (!state)
		m_sasi->ack_w(0);
}

void rainbow_univation_device::io_w(int state)
{
	// the target drives the data lines
	m_sasi->write(state ? 0 : m_latch);
}

u8 rainbow_univation_device::sel4_r(offs_t offset)
{
	u8 data = 0xff;
	switch (offset & 3)
	{
	case 0:
		data = m_sasi->read();
		if (!machine().side_effects_disabled() && m_sasi->req_r())
			m_sasi->ack_w(1);
		break;

	case 1:
		data = 0xe0
				| (m_sasi->req_r() << 0)
				| (m_sasi->bsy_r() << 1)
				| (m_sasi->msg_r() << 2)
				| (m_sasi->cd_r() << 3)
				| (m_sasi->io_r() << 4);
		break;
	}
	return data;
}

void rainbow_univation_device::sel4_w(offs_t offset, u8 data)
{
	switch (offset & 3)
	{
	case 0:
		m_latch = data;
		if (!m_sasi->io_r())
			m_sasi->write(data);
		if (m_sasi->req_r())
			m_sasi->ack_w(1);
		break;

	case 1:
		m_sasi->rst_w(1);
		m_reset_timer->adjust(attotime::from_usec(25));
		break;

	case 2:
		m_sasi->sel_w(BIT(data, 0));
		break;
	}
}

} // anonymous namespace


DEFINE_DEVICE_TYPE_PRIVATE(RAINBOW_UNIVATION, device_rainbow_memopt_interface, rainbow_univation_device, "rainbow_univation", "Univation Hard Disk Host Adapter and Memory Board")

// license:GPL-2.0+
// copyright-holders:Dirk Best, Carl
/***************************************************************************

    Siemens PC-D and PC-X

    PC-D (MS-DOS)
    - mainboard SYBAC S26361-D359: 80186 at 8 MHz, 2 x 8259A, 3 x 2661
      (SCN2661B, MC2661PB or SCN2661C), WD2793A, MC146818, 16 MHz and
      4.9152 MHz oscillators, empty sockets for a 2Kx8 SRAM and an 8087
    - graphics card UDCAA S26361-D321: SCN2674B, D8741A for the mouse,
      21.333 MHz oscillator, 32 KB video RAM, 8 KB character RAM
    - OMTI 5100 hard disk controller

    PC-X (SINIX)
    - mainboard W26361-D270 with memory board W26361-D273: like the PC-D, but
      with MMU, WD2791 (inverted data bus, behind inverting buffers) and a
      MK48Z02 in the SRAM socket
    - alphanumeric card ADCAB S26361-D282: SCN2672A, SCB2673B, SAB8031,
      24 MHz oscillator
    - for the PC-X the hard disk should have 306,4,9 chs at 1024Bps or 18 at
      512Bps

    PROMs and PALs seen on the boards but not dumped:
    - PC-D V3 GS4 mainboard: PALs 361D0359D022, 361D0359D056, 361D0359D060,
      361D0359D062, 361D0359D066 and 361D0359D082
    - PC-D graphics card: attribute PROM 014D38 011802 at D38
    - PC-X mainboard: PROM 015D89 011801 at D89

    References:
    - Siemens PC-D Servicehandbuch, L22957-A4430-P201-1-92 and P202-1-92
    - https://www.geekdot.com/siemens-pc-x/ (PC-X, SINIX, the X8 jumper that
      selects the MMU type for SINIX before or from 1.2A)

    TODO:
    - parity error and bus timeout address register
    - DEBUG button (sets a status bit and triggers NMI)
    - drive speed select for the TEAC FD-55GFV
    - 8087

***************************************************************************/

#include "emu.h"
#include "pcd_kbd.h"
#include "pcd.h"

#include "bus/nscsi/devices.h"
#include "bus/rs232/rs232.h"
#include "cpu/i86/i186.h"
#include "imagedev/floppy.h"
#include "machine/mc146818.h"
#include "machine/nscsi_bus.h"
#include "machine/nscsi_cb.h"
#include "machine/nvram.h"
#include "machine/pic8259.h"
#include "machine/scn_pci.h"
#include "machine/ram.h"
#include "machine/timer.h"
#include "machine/wd_fdc.h"
#include "sound/spkrdev.h"

#include "softlist_dev.h"
#include "speaker.h"

#define LOG_UNMAPPED (1U << 1)
#define LOG_LED      (1U << 2)
#define LOG_MMU      (1U << 3)

#define VERBOSE (0)

#include "logmacro.h"


namespace {

//**************************************************************************
//  TYPE DEFINITIONS
//**************************************************************************

class pcd_state : public driver_device
{
public:
	pcd_state(const machine_config &mconfig, device_type type, const char *tag)
		: driver_device(mconfig, type, tag)
		, m_maincpu(*this, "maincpu")
		, m_pic1(*this, "pic1")
		, m_pic2(*this, "pic2")
		, m_speaker(*this, "speaker")
		, m_fdc(*this, "fdc")
		, m_rtc(*this, "rtc")
		, m_usart(*this, "usart%u", 1U)
		, m_scsi(*this, "scsi:7:scsicb")
		, m_ram(*this, RAM_TAG)
		, m_s5(*this, "S5")
		, m_mmu_type(*this, "MMU")
	{ }

	void pcx(machine_config &config) ATTR_COLD;
	void pcd(machine_config &config) ATTR_COLD;

protected:
	virtual void machine_start() override ATTR_COLD;
	virtual void machine_reset() override ATTR_COLD;

private:
	uint8_t irq_callback(offs_t offset);
	TIMER_DEVICE_CALLBACK_MEMBER( timer0_tick );
	void i186_timer1_w(int state);

	void bus_timeout();
	uint8_t unmapped_mem_r(offs_t offset);
	void unmapped_mem_w(offs_t offset, uint8_t data);
	uint8_t unmapped_io_r(offs_t offset);
	void unmapped_io_w(offs_t offset, uint8_t data);
	uint8_t stat_r();
	void stat_w(uint8_t data);
	uint8_t led_r();
	void led_w(uint8_t data);
	uint16_t dskctl_r();
	void dskctl_w(offs_t offset, uint16_t data, uint16_t mem_mask = ~0);

	uint8_t scsi_r(offs_t offset);
	void scsi_w(offs_t offset, uint8_t data);
	uint16_t mmu_r(offs_t offset);
	void mmu_w(offs_t offset, uint16_t data);
	bool translate(offs_t &offset, uint16_t access) const;
	uint16_t mem_r(offs_t offset);
	void mem_w(offs_t offset, uint16_t data, uint16_t mem_mask = ~0);

	void write_scsi_bsy(int state);
	void write_scsi_cd(int state);
	void write_scsi_io(int state);
	void write_scsi_req(int state);

	void pcd_io(address_map &map) ATTR_COLD;
	void pcd_map(address_map &map) ATTR_COLD;
	void pcx_io(address_map &map) ATTR_COLD;

	required_device<i80186_cpu_device> m_maincpu;
	required_device<pic8259_device> m_pic1;
	required_device<pic8259_device> m_pic2;
	required_device<speaker_sound_device> m_speaker;
	required_device<wd2793_device> m_fdc;
	required_device<mc146818_device> m_rtc;
	required_device_array<scn2661b_device, 3> m_usart;
	required_device<nscsi_callback_device> m_scsi;
	required_device<ram_device> m_ram;
	required_ioport m_s5;
	optional_ioport m_mmu_type;

	uint8_t m_stat = 0, m_led = 0;
	int m_bsy = 0, m_io = 0, m_cd = 0, m_req = 0, m_rst = 0;
	uint16_t m_dskctl = 0;

	struct
	{
		uint16_t ctl = 0;
		uint16_t regs[1024]{};
		uint8_t type = 0;
		bool sc = false;
	} m_mmu;

	void check_scsi_irq();
};


//**************************************************************************
//  MACHINE EMULATION
//**************************************************************************

void pcd_state::machine_start()
{
	save_item(NAME(m_mmu.ctl));
	save_item(NAME(m_mmu.regs));
	save_item(NAME(m_mmu.type));
	save_item(NAME(m_mmu.sc));
	save_item(NAME(m_stat));
	save_item(NAME(m_led));
	save_item(NAME(m_dskctl));
	save_item(NAME(m_bsy));
	save_item(NAME(m_io));
	save_item(NAME(m_cd));
	save_item(NAME(m_req));
	save_item(NAME(m_rst));
}

void pcd_state::machine_reset()
{
	m_stat = 0;
	m_led = 0;
	m_dskctl = 0;
	m_bsy = 0;
	m_io = 0;
	m_cd = 0;
	m_req = 0;
	m_rst = 0;
	m_mmu.ctl = 0;
	m_mmu.sc = false;
	m_mmu.type = m_mmu_type.read_safe(0);
}

uint8_t pcd_state::irq_callback(offs_t offset)
{
	return (offset ? m_pic2 : m_pic1)->acknowledge();
}

TIMER_DEVICE_CALLBACK_MEMBER( pcd_state::timer0_tick )
{
	m_maincpu->tmrin0_w(0);
	m_maincpu->tmrin0_w(1);
}

void pcd_state::i186_timer1_w(int state)
{
	if(m_dskctl & 0x20)
		m_speaker->level_w(state);
}

// nothing answers: the bus monitor ends the cycle after 128us and triggers NMI
void pcd_state::bus_timeout()
{
	if(machine().side_effects_disabled())
		return;

	m_stat |= 0xfd;
	m_maincpu->pulse_input_line(INPUT_LINE_NMI, attotime::zero);
}

uint8_t pcd_state::unmapped_mem_r(offs_t offset)
{
	if(!machine().side_effects_disabled())
	{
		LOGMASKED(LOG_UNMAPPED, "%s: unmapped memory read %05x\n", machine().describe_context(), offset);
		bus_timeout();
	}
	return 0;
}

void pcd_state::unmapped_mem_w(offs_t offset, uint8_t data)
{
	LOGMASKED(LOG_UNMAPPED, "%s: unmapped memory write %05x = %02x\n", machine().describe_context(), offset, data);
	bus_timeout();
}

uint8_t pcd_state::unmapped_io_r(offs_t offset)
{
	if(!machine().side_effects_disabled())
	{
		LOGMASKED(LOG_UNMAPPED, "%s: unmapped I/O read %04x\n", machine().describe_context(), offset);
		bus_timeout();
	}
	return 0;
}

void pcd_state::unmapped_io_w(offs_t offset, uint8_t data)
{
	LOGMASKED(LOG_UNMAPPED, "%s: unmapped I/O write %04x = %02x\n", machine().describe_context(), offset, data);
	bus_timeout();
}

uint8_t pcd_state::stat_r()
{
	return m_stat;
}

void pcd_state::stat_w(uint8_t data)
{
	m_stat &= ~data;
}

uint16_t pcd_state::dskctl_r()
{
	return m_dskctl;
}

void pcd_state::dskctl_w(offs_t offset, uint16_t data, uint16_t mem_mask)
{
	floppy_image_device *floppy0 = m_fdc->subdevice<floppy_connector>("0")->get_device();
	floppy_image_device *floppy1 = m_fdc->subdevice<floppy_connector>("1")->get_device();

	COMBINE_DATA(&m_dskctl);

	if((m_dskctl & 1) && floppy0)
		m_fdc->set_floppy(floppy0);
	if((m_dskctl & 2) && floppy1)
		m_fdc->set_floppy(floppy1);

	if(floppy0)
	{
		floppy0->mon_w(!(m_dskctl & 4));
		floppy0->ss_w((m_dskctl & 8) != 0);
	}
	if(floppy1)
	{
		floppy1->mon_w(!(m_dskctl & 4));
		floppy1->ss_w((m_dskctl & 8) != 0);
	}
	m_fdc->dden_w((m_dskctl & 0x10) ? 1 : 0);
}

uint8_t pcd_state::led_r()
{
	return m_s5->read();
}

void pcd_state::led_w(uint8_t data)
{
	if(data != m_led)
	{
		LOGMASKED(LOG_LED, "diagnostic LEDs %c%c%c%c%c%c\n",
				BIT(data, 0) ? '-' : '*', BIT(data, 1) ? '-' : '*', BIT(data, 2) ? '-' : '*',
				BIT(data, 3) ? '-' : '*', BIT(data, 4) ? '-' : '*', BIT(data, 5) ? '-' : '*');
	}
	m_led = data;
}

uint16_t pcd_state::mmu_r(offs_t offset)
{
	uint16_t data = m_mmu.regs[((m_mmu.ctl & 0x1f) << 5) | ((offset >> 2) & 0x1f)];
	if(!machine().side_effects_disabled())
		LOGMASKED(LOG_MMU, "%s: mmu read %04x %04x\n", machine().describe_context(), (offset << 1) + 0x8000, data);
	if(!offset)
		return m_mmu.ctl;
	else if((offset >= 0x200) && (offset < 0x400) && !(offset & 3))
		return (data << 4) | (data >> 12) | (m_mmu.sc && (offset == 0x200) ? 0xc0 : 0);
	else if((offset == 0x400) && !machine().side_effects_disabled())
	{
		m_mmu.sc = false;
		m_pic1->ir0_w(CLEAR_LINE);
	}
	return 0;
}

void pcd_state::mmu_w(offs_t offset, uint16_t data)
{
	LOGMASKED(LOG_MMU, "%s: mmu write %04x %04x\n", machine().describe_context(), (offset << 1) + 0x8000, data);
	if(!offset)
		m_mmu.ctl = data;
	else if((offset >= 0x200) && (offset < 0x400) && !(offset & 3))
		m_mmu.regs[((m_mmu.ctl & 0x1f) << 5) | ((offset >> 2) & 0x1f)] = (data >> 4) | (data << 12);
	else if(offset == 0x400)
	{
		m_mmu.sc = true;
		m_pic1->ir0_w(ASSERT_LINE);
	}
}

uint8_t pcd_state::scsi_r(offs_t offset)
{
	uint8_t ret = 0;

	switch(offset)
	{
		case 0:
		case 2:
			ret = m_scsi->read();
			if(machine().side_effects_disabled())
				break;
			// DRQ goes first: the target can raise REQ for the next byte inside the ACK
			if(!offset)
				m_maincpu->drq0_w(0);
			m_scsi->ack_w(1);
			break;

		case 1:
			ret = (m_scsi->cd_r() << 7) | (m_scsi->req_r() << 5) | (m_scsi->bsy_r() << 4);
			break;
	}

	return ret;
}

void pcd_state::scsi_w(offs_t offset, uint8_t data)
{
	switch(offset)
	{
		case 0:
			m_scsi->write(data);
			m_maincpu->drq0_w(0);
			m_scsi->ack_w(1);
			break;
		case 1:
			if(data & 4)
			{
				m_rst = 1;
				m_scsi->rst_w(1);
				break;
			}
			if(m_rst)
			{
				m_rst = 0;
				m_scsi->rst_w(0);
				break;
			}

			if(!m_scsi->bsy_r())
			{
				// the controller is at ID 0
				m_scsi->write(1 << 0);
				m_scsi->sel_w(1);
			}
			break;
	}
}

// nscsi_callback_device reports every line on every bus change, so the
// handlers below only act when their own line changes

void pcd_state::check_scsi_irq()
{
	m_pic1->ir5_w(m_io && m_cd && m_req);
}

void pcd_state::write_scsi_bsy(int state)
{
	if(state == m_bsy)
		return;
	m_bsy = state;
	m_scsi->sel_w(0);
}
void pcd_state::write_scsi_cd(int state)
{
	if(state == m_cd)
		return;
	m_cd = state;
	check_scsi_irq();
}
void pcd_state::write_scsi_io(int state)
{
	if(state == m_io)
		return;
	m_io = state;
	if(state)
		m_scsi->write(0);
	check_scsi_irq();
}

void pcd_state::write_scsi_req(int state)
{
	if(state == m_req)
		return;
	m_req = state;
	check_scsi_irq();
	if(state)
	{
		if(!m_scsi->cd_r())
		{
			m_maincpu->drq0_w(1);
		}
		else if(m_scsi->msg_r())
		{
			// message in is acknowledged without the CPU; the target can drop REQ inside the ACK
			m_scsi->read();
			m_scsi->ack_w(1);
		}
	}
	else
	{
		m_scsi->ack_w(0);
	}
}

// returns false if the page can't be accessed or there is no RAM at the address
bool pcd_state::translate(offs_t &offset, uint16_t access) const
{
	if((m_mmu.ctl & 0x20) && m_mmu.type)
	{
		uint16_t reg;
		if(m_mmu.type == 2)
			reg = m_mmu.regs[((offset >> 10) & 0xff) | ((m_mmu.ctl & 0x18) << 5)];
		else
			reg = m_mmu.regs[((offset >> 10) & 0x7f) | ((m_mmu.ctl & 0x1c) << 5)];

		if(!(reg & access))
			return false;

		offset = ((reg << 3) & 0x7fc00) | (offset & 0x3ff);
	}
	return offset < (m_ram->size() >> 1);
}

uint16_t pcd_state::mem_r(offs_t offset)
{
	offs_t address = offset;
	if(!translate(address, 2))
		return unmapped_mem_r(offset << 1);

	return reinterpret_cast<uint16_t const *>(m_ram->pointer())[address];
}

void pcd_state::mem_w(offs_t offset, uint16_t data, uint16_t mem_mask)
{
	offs_t address = offset;
	if(!translate(address, 1))
	{
		unmapped_mem_w(offset << 1, data);
		return;
	}

	COMBINE_DATA(&reinterpret_cast<uint16_t *>(m_ram->pointer())[address]);
}


//**************************************************************************
//  ADDRESS MAPS
//**************************************************************************

void pcd_state::pcd_map(address_map &map)
{
	// with 1 MB, the video card and the EPROMs disable the RAM behind them
	map(0x00000, 0xfbfff).rw(FUNC(pcd_state::mem_r), FUNC(pcd_state::mem_w));
	map(0xfc000, 0xfffff).rom().region("bios", 0);
}

void pcd_state::pcd_io(address_map &map)
{
	map.unmap_value_high();
	map(0x0000, 0xefff).rw(FUNC(pcd_state::unmapped_io_r), FUNC(pcd_state::unmapped_io_w));
	map(0xf000, 0xf7ff).ram().share("nvram");
	map(0xf800, 0xf801).rw(m_pic1, FUNC(pic8259_device::read), FUNC(pic8259_device::write));
	map(0xf820, 0xf821).rw(m_pic2, FUNC(pic8259_device::read), FUNC(pic8259_device::write));
	map(0xf840, 0xf840).rw(FUNC(pcd_state::stat_r), FUNC(pcd_state::stat_w));
	map(0xf841, 0xf841).rw(FUNC(pcd_state::led_r), FUNC(pcd_state::led_w));
	map(0xf880, 0xf8bf).rw(m_rtc, FUNC(mc146818_device::read_direct), FUNC(mc146818_device::write_direct));
	map(0xf900, 0xf903).rw(m_fdc, FUNC(wd2793_device::read), FUNC(wd2793_device::write));
	map(0xf904, 0xf905).rw(FUNC(pcd_state::dskctl_r), FUNC(pcd_state::dskctl_w));
	map(0xf940, 0xf943).rw(FUNC(pcd_state::scsi_r), FUNC(pcd_state::scsi_w));
	map(0xf980, 0xf9bf).m("video", FUNC(pcdx_video_device::map));
	map(0xf9c0, 0xf9c3).rw(m_usart[0], FUNC(scn2661b_device::read), FUNC(scn2661b_device::write));  // UARTs
	map(0xf9d0, 0xf9d3).rw(m_usart[1], FUNC(scn2661b_device::read), FUNC(scn2661b_device::write));
	map(0xf9e0, 0xf9e3).rw(m_usart[2], FUNC(scn2661b_device::read), FUNC(scn2661b_device::write));
//  map(0xfa00, 0xfa7f) // pcs4-n (peripheral chip select)
	map(0xfb00, 0xfb00).rw(FUNC(pcd_state::unmapped_io_r), FUNC(pcd_state::unmapped_io_w));
	map(0xfb02, 0xffff).rw(FUNC(pcd_state::unmapped_io_r), FUNC(pcd_state::unmapped_io_w));
}

void pcd_state::pcx_io(address_map &map)
{
	map.unmap_value_high();
	pcd_io(map);
	map(0x8000, 0x8fff).rw(FUNC(pcd_state::mmu_r), FUNC(pcd_state::mmu_w));
	map(0xfb01, 0xfb01).rw(FUNC(pcd_state::unmapped_io_r), FUNC(pcd_state::unmapped_io_w));
}

//**************************************************************************
//  MACHINE DRIVERS
//**************************************************************************

static void pcd_floppies(device_slot_interface &device)
{
	device.option_add("55f", TEAC_FD_55F); // 80 tracks
	device.option_add("55g", TEAC_FD_55G); // 77 tracks
}

static INPUT_PORTS_START(pcd)
	// an open switch reads as 1; S5:1 is not described in the manual, the EPROMs test for an MMU if it is closed
	PORT_START("S5")
	PORT_DIPNAME(0x01, 0x01, "MMU Test")                      PORT_DIPLOCATION("S5:1")
	PORT_DIPSETTING(   0x00, DEF_STR(On))
	PORT_DIPSETTING(   0x01, DEF_STR(Off))
	PORT_DIPNAME(0x02, 0x00, "Static RAM Test")               PORT_DIPLOCATION("S5:2")
	PORT_DIPSETTING(   0x00, DEF_STR(On))
	PORT_DIPSETTING(   0x02, DEF_STR(Off))
	PORT_DIPUNUSED_DIPLOC(0x04, 0x00, "S5:3")
	PORT_DIPUNUSED_DIPLOC(0x08, 0x00, "S5:4")
	PORT_DIPNAME(0x10, 0x00, "Enter Monitor After Self-Test") PORT_DIPLOCATION("S5:5")
	PORT_DIPSETTING(   0x00, DEF_STR(No))
	PORT_DIPSETTING(   0x10, DEF_STR(Yes))
	PORT_DIPNAME(0x20, 0x00, "Enter Monitor Without Self-Test") PORT_DIPLOCATION("S5:6")
	PORT_DIPSETTING(   0x00, DEF_STR(No))
	PORT_DIPSETTING(   0x20, DEF_STR(Yes))
	PORT_DIPNAME(0x40, 0x00, "Skip Self-Test")                PORT_DIPLOCATION("S5:7")
	PORT_DIPSETTING(   0x00, DEF_STR(No))
	PORT_DIPSETTING(   0x40, DEF_STR(Yes))
	PORT_DIPUNUSED_DIPLOC(0x80, 0x00, "S5:8")
INPUT_PORTS_END

static INPUT_PORTS_START(pcx)
	PORT_INCLUDE(pcd)

	// The emulated machine is a later board, built for the SINIX that came
	// with version 1.2A; its X8 jumper selects the 1.2 MMU.  See
	// https://www.geekdot.com/siemens-pc-x/ .  "None" leaves SINIX stalled
	// while loading from the hard disk.
	PORT_START("MMU")
	PORT_CONFNAME(0x03, 0x02, "MMU Type")
	PORT_CONFSETTING(   0x00, DEF_STR(None))
	PORT_CONFSETTING(   0x01, "SINIX 1.0")
	PORT_CONFSETTING(   0x02, "SINIX 1.2")
INPUT_PORTS_END

void pcd_state::pcd(machine_config &config)
{
	I80186(config, m_maincpu, 16_MHz_XTAL);
	m_maincpu->set_addrmap(AS_PROGRAM, &pcd_state::pcd_map);
	m_maincpu->set_addrmap(AS_IO, &pcd_state::pcd_io);
	m_maincpu->tmrout1_handler().set(FUNC(pcd_state::i186_timer1_w));
	m_maincpu->read_slave_ack_callback().set(FUNC(pcd_state::irq_callback));

	TIMER(config, "timer0_tick").configure_periodic(FUNC(pcd_state::timer0_tick), attotime::from_hz(16_MHz_XTAL / 24)); // adjusted to pass post

	PIC8259(config, m_pic1);
	m_pic1->out_int_callback().set(m_maincpu, FUNC(i80186_cpu_device::int0_w));

	PIC8259(config, m_pic2);
	m_pic2->out_int_callback().set(m_maincpu, FUNC(i80186_cpu_device::int1_w));

	pcd_video_device &video(PCD_VIDEO(config, "video"));
	video.set_maincpu(m_maincpu);
	video.irq_handler().set(m_pic2, FUNC(pic8259_device::ir7_w));

	// 36 x 64 kbit, 18 x 256 kbit or 36 x 256 kbit, selected with S2 to S4
	RAM(config, RAM_TAG).set_default_size("1M").set_extra_options("256K,512K");

	// nvram
	NVRAM(config, "nvram", nvram_device::DEFAULT_ALL_1);

	// floppy disk controller
	WD2793(config, m_fdc, 16_MHz_XTAL / 8);
	m_fdc->intrq_wr_callback().set(m_pic1, FUNC(pic8259_device::ir6_w));
	m_fdc->drq_wr_callback().set(m_maincpu, FUNC(i80186_cpu_device::drq1_w));
	m_fdc->enmf_rd_callback().set_constant(0);

	// floppy drives
	FLOPPY_CONNECTOR(config, "fdc:0", pcd_floppies, "55f", floppy_image_device::default_pc_floppy_formats);
	FLOPPY_CONNECTOR(config, "fdc:1", pcd_floppies, "55f", floppy_image_device::default_pc_floppy_formats);

	// usart
	SCN2661B(config, m_usart[0], 4.9152_MHz_XTAL);
	m_usart[0]->rxrdy_handler().set(m_pic1, FUNC(pic8259_device::ir3_w));
	m_usart[0]->txrdy_handler().set(m_pic1, FUNC(pic8259_device::ir3_w));
	m_usart[0]->txd_handler().set("rs232_1", FUNC(rs232_port_device::write_txd));

	SCN2661B(config, m_usart[1], 4.9152_MHz_XTAL);
	m_usart[1]->rxrdy_handler().set(m_pic1, FUNC(pic8259_device::ir2_w));
	//m_usart[1]->.txrdy_handler().set(m_pic1, FUNC(pic8259_device::ir2_w)); // this gets stuck high causing the keyboard to not work
	m_usart[1]->txd_handler().set("keyboard", FUNC(pcd_keyboard_device::t0_w));

	SCN2661B(config, m_usart[2], 4.9152_MHz_XTAL);
	m_usart[2]->rxrdy_handler().set(m_pic1, FUNC(pic8259_device::ir4_w));
	m_usart[2]->txrdy_handler().set(m_pic1, FUNC(pic8259_device::ir4_w));
	m_usart[2]->txd_handler().set("rs232_2", FUNC(rs232_port_device::write_txd));

	rs232_port_device &rs232_1(RS232_PORT(config, "rs232_1", default_rs232_devices, nullptr));
	rs232_1.rxd_handler().set(m_usart[0], FUNC(scn2661b_device::rxd_w));
	rs232_port_device &rs232_2(RS232_PORT(config, "rs232_2", default_rs232_devices, nullptr));
	rs232_2.rxd_handler().set(m_usart[2], FUNC(scn2661b_device::rxd_w));

	// sound hardware
	SPEAKER(config, "mono").front_center();
	SPEAKER_SOUND(config, m_speaker).add_route(ALL_OUTPUTS, "mono", 0.50);

	// rtc
	MC146818(config, m_rtc, 32.768_kHz_XTAL);
	m_rtc->irq().set(m_pic1, FUNC(pic8259_device::ir7_w));
	m_rtc->set_binary(true);
	m_rtc->set_epoch(1900);
	m_rtc->set_24hrs(true);

	pcd_keyboard_device &keyboard(PCD_KEYBOARD(config, "keyboard"));
	keyboard.out_tx_handler().set(m_usart[1], FUNC(scn2661b_device::rxd_w));

	NSCSI_BUS(config, "scsi");
	NSCSI_CONNECTOR(config, "scsi:0", default_scsi_devices, "omti5100");
	NSCSI_CONNECTOR(config, "scsi:7", default_scsi_devices, "scsicb", true)
		.option_add_internal("scsicb", NSCSI_CB)
		.machine_config([this] (device_t *device)
		{
			nscsi_callback_device &scsicb = downcast<nscsi_callback_device &>(*device);
			scsicb.bsy_callback().set(*this, FUNC(pcd_state::write_scsi_bsy));
			scsicb.cd_callback().set(*this, FUNC(pcd_state::write_scsi_cd));
			scsicb.io_callback().set(*this, FUNC(pcd_state::write_scsi_io));
			scsicb.req_callback().set(*this, FUNC(pcd_state::write_scsi_req));
		});

	SOFTWARE_LIST(config, "flop_list").set_original("pcd_flop");
}

void pcd_state::pcx(machine_config &config)
{
	pcd(config);
	m_maincpu->set_addrmap(AS_IO, &pcd_state::pcx_io);

	pcx_video_device &video(PCX_VIDEO(config.replace(), "video"));
	video.set_maincpu(m_maincpu);
	video.irq_handler().set(m_pic2, FUNC(pic8259_device::ir0_w));
	video.txd_handler().set("keyboard", FUNC(pcd_keyboard_device::t0_w));

	subdevice<pcd_keyboard_device>("keyboard")->out_tx_handler().set("video", FUNC(pcx_video_device::rx_w));

	m_usart[1]->txd_handler().set_nop();

	config.device_remove("flop_list");
	SOFTWARE_LIST(config, "flop_ls").set_original("pcx_flop");
}

//**************************************************************************
//  ROM DEFINITIONS
//**************************************************************************

ROM_START( pcd )
	ROM_REGION16_LE(0x4000, "bios", 0)
	ROM_SYSTEM_BIOS(0, "v2", "V2 GS") // from mainboard SYBAC S26361-D359 V2 GS
	ROMX_LOAD("p26361_d359_a1_1.d42", 0x0001, 0x2000, CRC(e20244dd) SHA1(0ebc5ddb93baacd9106f1917380de58aac64fe73), ROM_SKIP(1) | ROM_BIOS(0))
	ROMX_LOAD("p26361_d359_a2_1.d43", 0x0000, 0x2000, CRC(e03db2ec) SHA1(fcae8b0c9e7543706817b0a53872826633361fda), ROM_SKIP(1) | ROM_BIOS(0))
	ROM_SYSTEM_BIOS(1, "v3", "V3 GS4") // from mainboard SYBAC S26361-D359 V3 GS4
	ROMX_LOAD("361d0359d042_ec8504.d42", 0x0001, 0x2000, CRC(5b4461e4) SHA1(db6756aeabb2e6d3921dc7571a5bed3497b964bf), ROM_SKIP(1) | ROM_BIOS(1))
	ROMX_LOAD("361d0359d043_ec8604.d43", 0x0000, 0x2000, CRC(71c3189d) SHA1(e8dd6c632bfc833074d3a833ea7f59bb5460f313), ROM_SKIP(1) | ROM_BIOS(1))
ROM_END

// same contents as the PC-D V2 GS
ROM_START( pcx )
	ROM_REGION16_LE(0x4000, "bios", 0) // from mainboard W26361-D270
	ROM_LOAD16_BYTE("017_d94_0118_01_hb.d94", 0x0001, 0x2000, CRC(e20244dd) SHA1(0ebc5ddb93baacd9106f1917380de58aac64fe73))
	ROM_LOAD16_BYTE("016_d93_0118_01_lb.d93", 0x0000, 0x2000, CRC(e03db2ec) SHA1(fcae8b0c9e7543706817b0a53872826633361fda))
ROM_END

} // anonymous namespace


//**************************************************************************
//  GAME DRIVERS
//**************************************************************************

COMP( 1984, pcd, 0,   0, pcd, pcd, pcd_state, empty_init, "Siemens", "PC-D", MACHINE_SUPPORTS_SAVE )
COMP( 1984, pcx, pcd, 0, pcx, pcx, pcd_state, empty_init, "Siemens", "PC-X", MACHINE_NOT_WORKING )

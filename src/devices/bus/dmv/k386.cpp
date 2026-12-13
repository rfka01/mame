// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    K386 386SX processor module with 16 MB (homebrew, not an NCR product)

    What NCR might have built had the Decision Mate V not been dropped for
    IBM compatibility: an Intel Inboard 386 counterpart on the footprint of
    the K235, for slot J7A.  Concept document "k386_konzept.md".

    - 386SX at 25 MHz (CLK2 50 MHz), optional 387SX in a PLCC-68 socket
    - 16 MB SRAM on the card (4x 2Mx16), 16 bit flash for the firmware
    - 82C59A at 90h/91h, interrupt routing and S1/S2 as on the K235
    - MM58167 clock at the ports of the K803 (IFSEL by DIP switch)
    - 32 KB I2C FRAM for the configuration, no battery

    ---- THE ONLY SUPPORTED CONFIGURATION -----------------------------

    8203 removed with XACK/ bridged (dmv CONFIG "DRAM controller 8203"),
    no memory card in J1, no K0815, no K803.  The K386 then is the memory
    of the whole machine: like the K0815 it holds TRAMD/ low on every cycle
    and answers BA0-BA19 (1 MB) from its SRAM for every bus master.  Z80
    and DMA see the lower 512 KB as their eight banks (bank latch on
    BA16-BA18), a K234 512 KB, a K238 the full megabyte.

    The boot ROM switch of the mainboard is rebuilt as on the K0815 (IC1):
    RAMDIS is set by RESET and by I/O to 11h, cleared by 10h (18h/19h
    mirror), and while it is set the card stays off the bus in x0000-x1FFF
    of every bank.  There is no EPROM hole on the bus: the flash is local.

    ---- 386 ADDRESS MAP -----------------------------------------------

      000000-0FFFFF  machine memory, the same bytes the bus masters see;
                     with RAMDIS set x0000-x1FFF go to the bus
      0F0000-0FFFFF  firmware window (top 64 KB of the flash), 386 only:
                     F000:0000-EFFF the K386 extension, FF00:0000 the
                     K235 core with the entries FF00:0000 and FF00:0003;
                     DOS gets 960 KB, the other bus masters RAM there
      100000-FDFFFF  SRAM, local only (extended memory)
      FE0000-FFFFFF  flash (128 KB window), reset vector FFFFF0

    ---- I/O ----------------------------------------------------------

    Every 386 I/O cycle goes to the DMV bus (BA0-BA7, the 386 port number
    mirrors every 256), except the ports decoded on the card:

      90h/91h  82C59A
      92h      bit 0: reset the 386 (as port 92h of the PS/2)
               bit 1: A20 enabled
      94h      CTRL  bit 0: RUN (0 = halt on HOLD or SWITCH16 off like the
                     K235, 1 = keep running, only bus cycles wait)
                     bit 1: A20 (mirror of 92h bit 1)
      97h      STATUS (read)  bit 0 SWITCH16, bit 1 HOLD, bit 2 RAMDIS,
                     bit 3 387 fitted
      9Ah      I2C  bit 0 SCL, bit 1 SDA (1 = released); read bit 1 = SDA
      9Eh/9Fh  revision / ID 86h (read)

    D0h-D7h (SWITCH16) and D8h-DFh (doorbell of K234/K238) always go to
    the bus.  70h/71h are left alone: that is IFSEL 1 on the DMV.

    ---- NOT EMULATED / OPEN ------------------------------------------

    - RUN = 1 lets the 386 run on while the Z80, the DMA or a slot 7 card
      own the bus; its bus cycles are not held back here (functional, not
      cycle accurate).  THOLD from slot 7 does not reach this slot, as for
      the K235.
    - wait states beyond a fixed ~1 us per DMV bus cycle (I/O and the
      boot ROM area), flash programming, HLDA16 on P107-b13
    - mailbox between Z80 and 386 (not specified yet)

***************************************************************************/

#include "emu.h"
#include "k386.h"


namespace {

constexpr uint8_t K386_ID       = 0x86;
constexpr uint8_t K386_REVISION = 0x01;

constexpr uint8_t CTRL_RUN = 0x01;
constexpr uint8_t CTRL_A20 = 0x02;

} // anonymous namespace


/***************************************************************************
    IMPLEMENTATION
***************************************************************************/

ROM_START( dmv_k386 )
	ROM_REGION16_LE(0x20000, "flash", ROMREGION_ERASEFF)
	ROM_DEFAULT_BIOS("fw03")
	// K386 firmware 0.3 (dmv_hardware/K386/K386FW): extension at F000:0000
	// with the test above 1 MB and the monitor header, K235 core 2.5/1M at
	// FF00:0000 whose reset vector enters the extension and whose DELAY is
	// stretched for the 386
	ROM_SYSTEM_BIOS(0, "fw03", "K386 firmware 0.3 (homebrew)")
	ROMX_LOAD( "k386_fw03.bin", 0x00000, 0x20000, CRC(d7dc0ce3) SHA1(45abfaf34f9591078065d9de5da3a9d8c8a3e368), ROM_BIOS(0) )
	// bring-up: the K235+ firmware alone in the top 4 KB of the flash; the
	// reset vector FFFFF0 and FF000-FFFFF in the real mode window both hit it
	ROM_SYSTEM_BIOS(1, "fw25_1m", "K235+ firmware 2.5/1M (homebrew, bring-up)")
	ROMX_LOAD( "k235_fw25_1m.bin", 0x1f000, 0x1000, CRC(bebd156a) SHA1(324638579c11f49c26eb074606d4e58c7f464d5b), ROM_BIOS(1) )
	ROM_SYSTEM_BIOS(2, "33473f", "K235+ 33473, 1 MB patch (bring-up)")
	ROMX_LOAD( "k235p_33473f.bin", 0x1f000, 0x1000, CRC(eade560f) SHA1(1b56ad4a205bda83e1c95b8dd21c8ae6c9d0b0c4), ROM_BIOS(2) )
ROM_END

static INPUT_PORTS_START( dmv_k386 )
	PORT_START("DSW")
	PORT_DIPNAME( 0x01, 0x00, "INT7 (S1)" )  PORT_DIPLOCATION("S1:1")
	PORT_DIPSETTING( 0x00, "Slot 5 (IRQ5)" )
	PORT_DIPSETTING( 0x01, "Slot 6 (IRQ6)" )
	PORT_DIPNAME( 0x02, 0x00, "INT5 (S2)" )  PORT_DIPLOCATION("S2:1")
	PORT_DIPSETTING( 0x00, "Slot 2a (IRQ2A)" )
	PORT_DIPSETTING( 0x02, "Slot 2 (IRQ2)" )

	PORT_START("RTC")
	PORT_DIPNAME( 0x0f, 0x09, "Clock IFSEL (as K803)" )  PORT_DIPLOCATION("S3:!4,S3:!3,S3:!2,S3:!1")
	PORT_DIPSETTING( 0x00, "0A" )
	PORT_DIPSETTING( 0x01, "0B" )
	PORT_DIPSETTING( 0x02, "1A" )
	PORT_DIPSETTING( 0x03, "1B" )
	PORT_DIPSETTING( 0x04, "2A" )
	PORT_DIPSETTING( 0x05, "2B" )
	PORT_DIPSETTING( 0x06, "3A" )
	PORT_DIPSETTING( 0x07, "3B" )
	PORT_DIPSETTING( 0x08, "4A" )
	PORT_DIPSETTING( 0x09, "4B" )   // default, C8h-CFh

	// CLK2 divider jumper; the 386SX is static, so slower clocks are fine.
	// For DMV software whose timeouts are counting loops made for the 5 MHz
	// V20 (e.g. waiting for the 8741 of the K806).  Read at reset.
	PORT_START("CLK")
	PORT_CONFNAME( 0x03, 0x00, "CPU clock (jumper J1)" )
	PORT_CONFSETTING( 0x00, "25 MHz" )
	PORT_CONFSETTING( 0x01, "12.5 MHz" )
	PORT_CONFSETTING( 0x02, "8.33 MHz" )
	PORT_CONFSETTING( 0x03, "5 MHz (speed of the K235)" )
INPUT_PORTS_END


//**************************************************************************
//  GLOBAL VARIABLES
//**************************************************************************

DEFINE_DEVICE_TYPE(DMV_K386, dmv_k386_device, "dmv_k386", "K386 386SX module with 16MB (homebrew)")


//**************************************************************************
//  LIVE DEVICE
//**************************************************************************

dmv_k386_device::dmv_k386_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock)
	: device_t(mconfig, DMV_K386, tag, owner, clock)
	, device_dmvslot_interface(mconfig, *this)
	, m_maincpu(*this, "maincpu")
	, m_fpu(*this, "fpu")
	, m_pic(*this, "pic8259")
	, m_rtc(*this, "rtc")
	, m_fram(*this, "fram")
	, m_flash(*this, "flash")
	, m_dsw(*this, "DSW")
	, m_rtc_dsw(*this, "RTC")
	, m_clk(*this, "CLK")
	, m_lowview(*this, "lowview")
	, m_reset_timer(nullptr)
	, m_switch16(0)
	, m_hold(0)
	, m_ramdis(1)
	, m_a20(1)
	, m_ctrl(CTRL_A20)
	, m_rtc_latch(0)
	, m_rtc_int(CLEAR_LINE)
	, m_scl(1)
	, m_sda(1)
	, m_bus_cycles(25)
{
}

void dmv_k386_device::k386_mem(address_map &map)
{
	map.unmap_value_high();
	map(0x000000, 0x0fffff).view(m_lowview);
	// RAMDIS clear: SRAM and the firmware window, installed in device_start
	m_lowview[0](0x000000, 0x0fffff).noprw();
	// RAMDIS set (after RESET until OUT 10h): boot ROM area of every bank on the bus
	m_lowview[1](0x000000, 0x0fffff).rw(FUNC(dmv_k386_device::ramdis_r), FUNC(dmv_k386_device::ramdis_w));
}

void dmv_k386_device::k386_io(address_map &map)
{
	map.unmap_value_high();
	map(0x0000, 0xffff).rw(FUNC(dmv_k386_device::io_r), FUNC(dmv_k386_device::io_w));
}

void dmv_k386_device::device_start()
{
	// battery-less SRAM: random at power-on, zero is close enough
	m_ram = make_unique_clear<uint16_t[]>(RAM_SIZE / 2);

	address_space &program = m_maincpu->space(AS_PROGRAM);
	m_lowview[0].install_ram(0x000000, 0x0effff, &m_ram[0]);
	m_lowview[0].install_rom(0x0f0000, 0x0fffff, &m_flash[0x10000 / 2]);
	program.install_ram(0x100000, 0xfdffff, &m_ram[0x100000 / 2]);
	program.install_rom(0xfe0000, 0xffffff, &m_flash[0]);

	// RAMDIS listens to 10h/11h (and the 18h/19h mirrors) on the system bus,
	// for the Z80 and for the 386, whose I/O cycles go there as well
	m_io_tap = iospace().install_readwrite_tap(0x10, 0x19, "k386_ramdis",
			[this] (offs_t offset, uint8_t &data, uint8_t mem_mask) { ramsel_tap(offset); },
			[this] (offs_t offset, uint8_t &data, uint8_t mem_mask) { ramsel_tap(offset); },
			&m_io_tap);

	m_reset_timer = timer_alloc(FUNC(dmv_k386_device::cpu_reset), this);

	save_pointer(NAME(m_ram), RAM_SIZE / 2);
	save_item(NAME(m_switch16));
	save_item(NAME(m_hold));
	save_item(NAME(m_ramdis));
	save_item(NAME(m_a20));
	save_item(NAME(m_ctrl));
	save_item(NAME(m_rtc_latch));
	save_item(NAME(m_rtc_int));
	save_item(NAME(m_scl));
	save_item(NAME(m_sda));
	save_item(NAME(m_bus_cycles));
}

void dmv_k386_device::device_reset()
{
	static const uint32_t clocks[4] = { 25'000'000, 12'500'000, 8'333'333, 5'000'000 };
	uint32_t const clock = clocks[m_clk->read() & 3];
	m_maincpu->set_unscaled_clock(clock);
	// a cycle on the DMV bus takes about 1 us (8088 timing of the K235 at
	// 5 MHz, generated by the bus CPLD), whatever the 386 runs at
	m_bus_cycles = clock / 1'000'000;

	m_switch16 = 0;
	m_hold = 0;
	m_ramdis = 1;          // RESET sets the boot ROM switch
	m_ctrl = CTRL_A20;     // K235 behaviour, A20 enabled as after a 386 reset
	m_rtc_latch = 0;
	m_rtc_int = CLEAR_LINE;
	m_scl = 1;
	m_sda = 1;

	m_lowview.select(1);
	set_a20(1);
	update_halt();
	update_rtc_int();
}

void dmv_k386_device::device_add_mconfig(machine_config &config)
{
	I386SX(config, m_maincpu, XTAL(50'000'000) / 2);
	m_maincpu->set_addrmap(AS_PROGRAM, &dmv_k386_device::k386_mem);
	m_maincpu->set_addrmap(AS_IO, &dmv_k386_device::k386_io);
	m_maincpu->set_irq_acknowledge_callback("pic8259", FUNC(pic8259_device::inta_cb));

	// optional, the socket is empty unless the slot option is chosen
	I387SX_SLOT(config, m_fpu, m_maincpu, false);

	PIC8259(config, m_pic);
	m_pic->out_int_callback().set_inputline(m_maincpu, 0);

	MM58167(config, m_rtc, XTAL(32'768));
	m_rtc->irq().set(FUNC(dmv_k386_device::rtc_irq_w));

	// MB85RC256V FRAM: behaves like a 24C256 without write delay
	I2C_24C256(config, m_fram);
}

const tiny_rom_entry *dmv_k386_device::device_rom_region() const
{
	return ROM_NAME( dmv_k386 );
}

ioport_constructor dmv_k386_device::device_input_ports() const
{
	return INPUT_PORTS_NAME( dmv_k386 );
}


//-------------------------------------------------
//  processor control
//-------------------------------------------------

void dmv_k386_device::update_halt()
{
	bool const halt = !(m_ctrl & CTRL_RUN) && (m_hold || !m_switch16);
	m_maincpu->set_input_line(INPUT_LINE_HALT, halt ? ASSERT_LINE : CLEAR_LINE);
}

void dmv_k386_device::hold_w(int state)
{
	m_hold = state;
	update_halt();
}

void dmv_k386_device::switch16_w(int state)
{
	m_switch16 = state;
	update_halt();
}

void dmv_k386_device::set_a20(int state)
{
	m_a20 = state ? 1 : 0;
	if (m_a20)
		m_ctrl |= CTRL_A20;
	else
		m_ctrl &= ~CTRL_A20;
	m_maincpu->set_input_line(INPUT_LINE_A20, m_a20 ? ASSERT_LINE : CLEAR_LINE);
}

void dmv_k386_device::bus_cycle()
{
	if (!machine().side_effects_disabled())
		m_maincpu->adjust_icount(-m_bus_cycles);
}

TIMER_CALLBACK_MEMBER(dmv_k386_device::cpu_reset)
{
	// port 92h bit 0, deferred so the OUT retires first; A20 is left as set
	m_maincpu->reset();
	m_maincpu->set_input_line(INPUT_LINE_A20, m_a20 ? ASSERT_LINE : CLEAR_LINE);
}

bool dmv_k386_device::fpu_present() const
{
	return m_fpu->get_card_device() != nullptr;
}


//-------------------------------------------------
//  memory of the machine, bus side
//-------------------------------------------------

void dmv_k386_device::ramsel_tap(offs_t offset)
{
	// DMA cycles never come through here
	if (machine().side_effects_disabled())
		return;

	// BA7-BA5 = 0, BA4 = 1, BA2 = BA1 = 0, BA3 don't care
	if ((offset & 0xf6) != 0x10)
		return;

	m_ramdis = (offset & 1) ? 1 : 0;   // 11h/19h ROMSEL/, 10h/18h RAMSEL/
	m_lowview.select(m_ramdis);
}

bool dmv_k386_device::mem_read(offs_t offset, offs_t ba, uint8_t &data)
{
	ba &= 0xfffff;
	if (!m_ramdis || (ba & 0xe000))
		data = ram8(ba);

	// TRAMD/ is held low on every cycle: the mainboard never drives the bus
	return true;
}

bool dmv_k386_device::mem_write(offs_t offset, offs_t ba, uint8_t data)
{
	ba &= 0xfffff;
	if (!m_ramdis || (ba & 0xe000))
		ram8(ba) = data;

	return true;
}


//-------------------------------------------------
//  memory of the machine, 386 side with RAMDIS set
//-------------------------------------------------

uint8_t dmv_k386_device::ramdis_byte_r(offs_t addr)
{
	if (addr >= 0x0f0000)
		return flash8(addr - 0x0f0000 + 0x10000);
	if (!(addr & 0xe000))
	{
		bus_cycle();
		return prog_read(addr);   // mainboard boot ROM in bank 0
	}
	return ram8(addr);
}

void dmv_k386_device::ramdis_byte_w(offs_t addr, uint8_t data)
{
	if (addr >= 0x0f0000)
		return;                   // firmware window, read only
	if (!(addr & 0xe000))
	{
		bus_cycle();
		prog_write(addr, data);   // runs a bus cycle, nobody takes it
	}
	else
		ram8(addr) = data;
}

uint16_t dmv_k386_device::ramdis_r(offs_t offset, uint16_t mem_mask)
{
	offs_t const addr = offset << 1;
	uint16_t data = 0;
	if (ACCESSING_BITS_0_7)
		data |= ramdis_byte_r(addr);
	if (ACCESSING_BITS_8_15)
		data |= uint16_t(ramdis_byte_r(addr | 1)) << 8;
	return data;
}

void dmv_k386_device::ramdis_w(offs_t offset, uint16_t data, uint16_t mem_mask)
{
	offs_t const addr = offset << 1;
	if (ACCESSING_BITS_0_7)
		ramdis_byte_w(addr, data & 0xff);
	if (ACCESSING_BITS_8_15)
		ramdis_byte_w(addr | 1, data >> 8);
}


//-------------------------------------------------
//  I/O
//-------------------------------------------------

uint8_t dmv_k386_device::port_r(uint8_t port)
{
	switch (port)
	{
	case 0x90:
	case 0x91:
		return m_pic->read(port & 1);

	case 0x92:
		return m_a20 ? 0x02 : 0x00;

	case 0x94:
		return m_ctrl;

	case 0x97:
		return (m_switch16 ? 0x01 : 0x00) | (m_hold ? 0x02 : 0x00) | (m_ramdis ? 0x04 : 0x00) | (fpu_present() ? 0x08 : 0x00);

	case 0x9a:
		return (m_scl ? 0x01 : 0x00) | ((m_sda && m_fram->read_sda()) ? 0x02 : 0x00);

	case 0x9e:
		return K386_REVISION;

	case 0x9f:
		return K386_ID;

	default:
		bus_cycle();
		return iospace().read_byte(port);
	}
}

void dmv_k386_device::port_w(uint8_t port, uint8_t data)
{
	switch (port)
	{
	case 0x90:
	case 0x91:
		m_pic->write(port & 1, data);
		break;

	case 0x92:
		set_a20(BIT(data, 1));
		if (BIT(data, 0))
			m_reset_timer->adjust(attotime::zero);
		break;

	case 0x94:
		m_ctrl = (m_ctrl & ~CTRL_RUN) | (data & CTRL_RUN);
		set_a20(BIT(data, 1));
		update_halt();
		break;

	case 0x9a:
		m_scl = BIT(data, 0);
		m_sda = BIT(data, 1);
		m_fram->write_sda(m_sda);
		m_fram->write_scl(m_scl);
		break;

	case 0x97:
	case 0x9e:
	case 0x9f:
		break;    // read only, decoded on the card

	default:
		bus_cycle();
		iospace().write_byte(port, data);
		break;
	}
}

uint16_t dmv_k386_device::io_r(offs_t offset, uint16_t mem_mask)
{
	offs_t const port = offset << 1;
	uint16_t data = 0;
	if (ACCESSING_BITS_0_7)
		data |= port_r(port & 0xff);
	if (ACCESSING_BITS_8_15)
		data |= uint16_t(port_r((port | 1) & 0xff)) << 8;
	return data;
}

void dmv_k386_device::io_w(offs_t offset, uint16_t data, uint16_t mem_mask)
{
	offs_t const port = offset << 1;
	if (ACCESSING_BITS_0_7)
		port_w(port & 0xff, data & 0xff);
	if (ACCESSING_BITS_8_15)
		port_w((port | 1) & 0xff, data >> 8);
}


//-------------------------------------------------
//  K803 compatible clock
//-------------------------------------------------

void dmv_k386_device::io_read(int ifsel, offs_t offset, uint8_t &data)
{
	uint8_t const dsw = m_rtc_dsw->read() & 0x0f;
	if ((dsw >> 1) == ifsel && BIT(offset, 3) == BIT(dsw, 0))
	{
		if (offset & 0x04)
			data = m_rtc->read(((m_rtc_latch & 0x07) << 2) | (offset & 0x03));
	}
}

void dmv_k386_device::io_write(int ifsel, offs_t offset, uint8_t data)
{
	uint8_t const dsw = m_rtc_dsw->read() & 0x0f;
	if ((dsw >> 1) == ifsel && BIT(offset, 3) == BIT(dsw, 0))
	{
		if (offset & 0x04)
			m_rtc->write(((m_rtc_latch & 0x07) << 2) | (offset & 0x03), data);
		else
		{
			m_rtc_latch = data;
			update_rtc_int();
		}
	}
}

void dmv_k386_device::rtc_irq_w(int state)
{
	m_rtc_int = state;
	update_rtc_int();
}

void dmv_k386_device::update_rtc_int()
{
	out_int(((m_rtc_latch & 0x80) && m_rtc_int) ? ASSERT_LINE : CLEAR_LINE);
}

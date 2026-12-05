// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    Faraday FE2010 / FE2010A PC/XT bus, CPU and peripheral controller

    Single-chip implementation of the IBM PC/XT motherboard logic: 8237 DMA,
    8259 PIC, 8253 PIT, the 8255 PPI functions, 8284 clock generator,
    8288 bus controller, DRAM controller, keyboard interface and NMI logic.
    Faraday Electronics was bought by Western Digital in 1987; the FE2010A
    adds selectable CPU speeds ("turbo") over the FE2010.

    Documentation: FE2010 datasheet, and Sergey Kiselev's FE2010A notes
    https://github.com/skiselev/micro_8088/blob/master/Documentation/Faraday-XT_Controller-FE2010A.md

    I/O map (only the low 10 address bits are decoded, PC compatible):
    00-0F   DMA controller
    20-21   interrupt controller
    40-43   timer (hardwired PC/XT connections, see FE2010_PIT)
    60      keyboard data (read)
    61      control register ("port B", read back as written)
            bit 0  timer 2 gate          bit 4  disable parity check
            bit 1  speaker enable        bit 5  disable I/O channel check
            bit 2  switch select (!)     bit 6  enable keyboard clock
            bit 3  unused (!)            bit 7  clear keyboard data
            (!) bits 2 and 3 are swapped against the IBM PC/XT
    62      switch register ("port C")
            write: emulated configuration switches SW1-SW8 (SW5/6 ignored)
            read, switch select = 0: SW5/SW6 (VID0/VID1 pins), SW7/SW8
            read, switch select = 1: SW1-SW4
            bits 4,5: timer 2 output, bit 6: I/O channel check,
            bit 7: RAM parity error
    63      configuration register (write only)
            bit 0  disable parity checker   bit 4  on-board RAM size 1
            bit 1  enable 8087 NMI          bit 5  fast mode (no wait states)
            bit 2  on-board RAM size 0      bit 6  7.15 MHz  (FE2010A)
            bit 3  lock bits 0-4 and 62h    bit 7  9.54 MHz  (FE2010A)
            the lock is cleared by reset only
    81-83   DMA page registers
    A0      NMI mask (bit 7 = enable)

    The FE2010A selects the CPU clock from the crystal on X1/X2; the XSEL pin
    tells it whether a 14.31818 MHz or 28.63636 MHz crystal is fitted.  The
    device clock is the crystal frequency.
      14.31818 MHz: 4.77 MHz, 7.15 MHz
      28.63636 MHz: 4.77 MHz, 7.15 MHz, 9.54 MHz

    TODO:
    - wait states (I/O and bus memory) and the 50% duty cycle at 9.54 MHz
    - on-board DRAM bank decoding (configuration bits 2 and 4)
    - RAM parity

***************************************************************************/

#include "emu.h"
#include "fe2010.h"


DEFINE_DEVICE_TYPE(FE2010,  fe2010_device,  "fe2010",  "Faraday FE2010 PC/XT controller")
DEFINE_DEVICE_TYPE(FE2010A, fe2010a_device, "fe2010a", "Faraday FE2010A PC/XT controller")


fe2010_device::fe2010_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock) :
	fe2010_device(mconfig, FE2010, tag, owner, clock, false)
{
}

fe2010_device::fe2010_device(const machine_config &mconfig, device_type type, const char *tag, device_t *owner, uint32_t clock, bool turbo) :
	pc_noppi_mb_device(mconfig, type, tag, owner, clock),
	m_vid(*this, "VID"),
	m_vid_cb(*this, 0x03),
	m_turbo(turbo),
	m_config(0),
	m_switches(0),
	m_portb(0),
	m_iochck(false),
	m_npu_int(false)
{
}

fe2010a_device::fe2010a_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock) :
	fe2010_device(mconfig, FE2010A, tag, owner, clock, true)
{
}


static INPUT_PORTS_START( fe2010 )
	PORT_START("VID")
	PORT_CONFNAME( 0x03, 0x02, "VID0/VID1: Display type")
	PORT_CONFSETTING(    0x00, "EGA/VGA or none" )
	PORT_CONFSETTING(    0x01, "Color 40x25" )
	PORT_CONFSETTING(    0x02, "Color 80x25" )
	PORT_CONFSETTING(    0x03, "Monochrome" )
INPUT_PORTS_END

ioport_constructor fe2010_device::device_input_ports() const
{
	return m_vid_cb.isunset() ? INPUT_PORTS_NAME( fe2010 ) : nullptr;
}


void fe2010_device::device_add_mconfig(machine_config &config)
{
	pc_noppi_mb_device::device_add_mconfig(config);

	// the timer modes are hardwired, which shows in mode 3 counter reads and reloads
	// FE2010A: a latch command on counter 1 stops refresh (Sergey Kiselev's observation, used by his BIOS to detect the chip)
	FE2010_PIT(config.replace(), m_pit8253).set_refresh_latch_stops(m_turbo);
	m_pit8253->set_clk<0>(XTAL(14'318'181)/12.0); // heartbeat IRQ
	m_pit8253->out_handler<0>().set(m_pic8259, FUNC(pic8259_device::ir0_w));
	m_pit8253->set_clk<1>(XTAL(14'318'181)/12.0); // DRAM refresh
	m_pit8253->out_handler<1>().set(FUNC(fe2010_device::pc_pit8253_out1_changed));
	m_pit8253->set_clk<2>(XTAL(14'318'181)/12.0); // speaker and port 62h bits 4/5
	m_pit8253->out_handler<2>().set(FUNC(fe2010_device::pc_pit8253_out2_changed));

	m_isabus.lookup()->iochck_callback().set(FUNC(fe2010_device::fe_iochck_w));
}


void fe2010_device::device_start()
{
	pc_noppi_mb_device::device_start();

	save_item(NAME(m_config));
	save_item(NAME(m_switches));
	save_item(NAME(m_npu_int));
	save_item(NAME(m_portb));
	save_item(NAME(m_iochck));
}

void fe2010_device::device_reset()
{
	pc_noppi_mb_device::device_reset();

	m_config = 0;
	m_switches = 0;
	m_npu_int = false;
	m_portb = 0;
	m_iochck = false;
	update_cpu_clock();
}


void fe2010_device::map(address_map &map)
{
	pc_noppi_mb_device::map(map);

	map(0x0061, 0x0061).rw(FUNC(fe2010_device::portb_r), FUNC(fe2010_device::portb_w));
	map(0x0062, 0x0062).rw(FUNC(fe2010_device::portc_r), FUNC(fe2010_device::portc_w));
	map(0x0063, 0x0063).w(FUNC(fe2010_device::config_w));
}


uint32_t fe2010_device::cpu_clock() const
{
	bool const xtal28 = clock() > 20'000'000;
	u32 const osc = xtal28 ? clock() / 2 : clock(); // normalised to 14.31818 MHz

	if (!m_turbo)
		return osc / 3;

	if (m_config & CFG_9MHZ)
		return xtal28 ? clock() / 3 : osc / 2; // 9.54 MHz needs the 28.63636 MHz crystal
	if (m_config & CFG_7MHZ)
		return osc / 2;
	return osc / 3;
}

void fe2010_device::update_cpu_clock()
{
	u32 const newclock = cpu_clock();
	if (m_maincpu->unscaled_clock() != newclock)
	{
		logerror("CPU clock %.2f MHz\n", newclock / 1e6);
		m_maincpu->set_unscaled_clock(newclock);
	}
}


u8 fe2010_device::portb_r()
{
	return m_portb;
}

void fe2010_device::portb_w(u8 data)
{
	m_portb = data;

	// gate 2, speaker and keyboard bits are where the IBM PC has them
	pc_ppi_portb_w(data);

	if (BIT(data, 5))
		m_iochck = false;
}

u8 fe2010_device::portc_r()
{
	u8 data;

	if (BIT(m_portb, 2))
		data = m_switches & 0x0f;
	else
		data = ((m_vid_cb.isunset() ? m_vid->read() : m_vid_cb()) & 0x03) | ((m_switches >> 4) & 0x0c);

	if (m_pit_out2)
		data |= 0x30;
	if (m_iochck)
		data |= 0x40;

	return data;
}

void fe2010_device::portc_w(u8 data)
{
	if (!(m_config & CFG_LOCK))
		m_switches = data;
}

void fe2010_device::config_w(u8 data)
{
	if (m_config & CFG_LOCK)
		data = (m_config & 0x1f) | (data & 0xe0);
	if (!m_turbo)
		data &= 0x1f;

	m_config = data;
	update_cpu_clock();
}


void fe2010_device::npu_int_w(int state)
{
	m_npu_int = state;
	if (state && (m_config & CFG_NMI_8087) && nmi_enabled())
		m_nmi_callback(ASSERT_LINE);
}

void fe2010_device::fe_iochck_w(int state)
{
	if (!state && !BIT(m_portb, 5))
	{
		m_iochck = true;
		iochck_w(state);
	}
}

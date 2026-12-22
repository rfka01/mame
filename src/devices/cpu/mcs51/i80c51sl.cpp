// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    Intel 80C51SL keyboard controller

    80C51 core with 256 bytes of RAM, an 8042 style host interface (with a
    second register set for power management on the 8XC51SL-AH), a 16x8
    keyboard scan matrix, four LED drivers, a four channel 8 bit A/D
    converter and five additional interrupt sources. The ROMless 80C51SL
    runs from external program memory.

    The 51SL Hardware Description with the register map (Intel 272268) has
    not been found. The register map below is reconstructed from three
    firmwares (Highscreen 486-25 "Nethan Lin PMU", Siemens Nixdorf PCD-4ND
    DK9Q3C11 and PCD-5ND DK5Q3E21) and the 8042 behaviour the host expects:

    Port 0 has no pins: writes select the scan line KSO0-15 (bits 3-0) and
    drive LED0-3 (bits 7-4), reads return KSI0-7 of the selected line.

    SFRs
      C8  A/D control: bits 1-0 channel, bit 3 starts a conversion
      C9  A/D result
      CA  A/D status: bit 0 conversion done, cleared by writing 0
      E8  interrupt expansion enable (bit addressable), bit 7 global
          enable, bits 0-4 the sources at vectors 43h-63h:
            0 (43h) key pressed (any KSI line low), level
            1 (4Bh) host input buffer full (either register set), level
            2 (53h) unknown
            3 (5Bh) SIF0 (P3.0 external keyboard clock), falling edge
            4 (63h) unknown

    Internal external-data registers (the RDL/WRL strobes stay inactive)
      7FEE  second register set: input data (read) / output data (write)
      7FEF  second register set: status
      7FF1  input data (read, clears IBF) / output data with PCOBF (write)
      7FF2  status: bits 0 OBF, 1 IBF and 3 A2 are hardware, the others
            belong to the firmware
      7FF6  output data with AUXOBF1 (mouse)
      7FF7  output data without interrupt
      7FF8  configuration, bit 6 enables the second register set (A1)
      7FFA  bit 0: RCL, host reset, active low
      7FFB  bit 0: GATEA20
      7FF0, 7FF3-7FF5, 7FF9, 7FFE: written by the firmwares, function
      unknown, kept as plain registers

***************************************************************************/

#include "emu.h"
#include "i80c51sl.h"

#define LOG_HOST    (1U << 1)
#define LOG_REGS    (1U << 2)

//#define VERBOSE (LOG_GENERAL | LOG_HOST | LOG_REGS)
#include "logmacro.h"

#define LOGHOST(...)    LOGMASKED(LOG_HOST, __VA_ARGS__)
#define LOGREGS(...)    LOGMASKED(LOG_REGS, __VA_ARGS__)


DEFINE_DEVICE_TYPE(I80C51SL, i80c51sl_device, "i80c51sl", "Intel 80C51SL")

i80c51sl_device::i80c51sl_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock)
	: i80c51_device(mconfig, I80C51SL, tag, owner, clock, 0, 8)
	, m_sl_xdata_config("xdata", ENDIANNESS_LITTLE, 8, 16, 0, address_map_constructor(FUNC(i80c51sl_device::xdata_internal_map), this))
	, m_ksi_cb(*this, 0xff)
	, m_led_cb(*this)
	, m_ain_cb(*this, 0xff)
	, m_pcobf_cb(*this)
	, m_auxobf1_cb(*this)
	, m_auxobf2_cb(*this)
	, m_gatea20_cb(*this)
	, m_rcl_cb(*this)
{
	// INT0, TF0, INT1, TF1, RI/TI, unused, unused, unused, expansion 0-4
	m_num_interrupts = 13;
}

device_memory_interface::space_config_vector i80c51sl_device::memory_space_config() const
{
	space_config_vector spaces = i80c51_device::memory_space_config();
	for (auto &space : spaces)
		if (space.first == AS_DATA)
			space.second = &m_sl_xdata_config;
	return spaces;
}

void i80c51sl_device::xdata_internal_map(address_map &map)
{
	map(0x7fee, 0x7fff).rw(FUNC(i80c51sl_device::xreg_r), FUNC(i80c51sl_device::xreg_w));
}

void i80c51sl_device::sfr_map(address_map &map)
{
	i80c51_device::sfr_map(map);
	map(0x80, 0x80).rw(FUNC(i80c51sl_device::p0_sl_r), FUNC(i80c51sl_device::p0_sl_w));
	map(0xc8, 0xc8).rw(FUNC(i80c51sl_device::adcon_r), FUNC(i80c51sl_device::adcon_w));
	map(0xc9, 0xc9).r(FUNC(i80c51sl_device::addat_r));
	map(0xca, 0xca).rw(FUNC(i80c51sl_device::adstat_r), FUNC(i80c51sl_device::adstat_w));
	map(0xe8, 0xe8).rw(FUNC(i80c51sl_device::ien1_r), FUNC(i80c51sl_device::ien1_w));
}

void i80c51sl_device::device_start()
{
	i80c51_device::device_start();

	for (auto &h : m_host)
		h = host_regs{ 0, 0, 0, OBF_NONE };
	std::fill(std::begin(m_xreg), std::end(m_xreg), 0);
	m_ien1 = 0;
	m_exp_pending = 0;
	m_adcon = 0;
	m_addat = 0;
	m_adstat = 0;
	m_sif0 = 1;

	save_item(STRUCT_MEMBER(m_host, in));
	save_item(STRUCT_MEMBER(m_host, out));
	save_item(STRUCT_MEMBER(m_host, status));
	save_item(STRUCT_MEMBER(m_host, obf_line));
	save_item(NAME(m_xreg));
	save_item(NAME(m_ien1));
	save_item(NAME(m_exp_pending));
	save_item(NAME(m_adcon));
	save_item(NAME(m_addat));
	save_item(NAME(m_adstat));
	save_item(NAME(m_sif0));
}

void i80c51sl_device::device_reset()
{
	i80c51_device::device_reset();

	for (auto &h : m_host)
		h = host_regs{ 0, 0, 0, OBF_NONE };
	std::fill(std::begin(m_xreg), std::end(m_xreg), 0);
	m_xreg[0x1a] = 0x01; // host reset inactive
	m_xreg[0x1b] = 0x01; // A20 enabled
	m_ien1 = 0;
	m_exp_pending = 0;
	m_adcon = 0;
	m_adstat = 0;

	update_obf();
	m_rcl_cb(1);
	m_gatea20_cb(1);
}


/***************************************************************************
    Host interface
***************************************************************************/

int i80c51sl_device::host_set(offs_t offset) const
{
	// A1 only decodes the second register set when it is enabled, so the
	// part stays compatible with the 80C51SL-BG
	return (BIT(offset, 1) && BIT(m_xreg[0x18], 6)) ? 1 : 0;
}

u8 i80c51sl_device::host_r(offs_t offset)
{
	host_regs &h = m_host[host_set(offset)];

	if (BIT(offset, 0))
		return h.status;

	if (!machine().side_effects_disabled())
	{
		LOGHOST("%s: host read data %d %02x\n", machine().describe_context(), host_set(offset), h.out);
		h.status &= ~ST_OBF;
		update_obf();
	}
	return h.out;
}

void i80c51sl_device::host_w(offs_t offset, u8 data)
{
	host_regs &h = m_host[host_set(offset)];

	LOGHOST("%s: host write %s %d %02x\n", machine().describe_context(), BIT(offset, 0) ? "command" : "data", host_set(offset), data);
	h.in = data;
	h.status |= ST_IBF;
	if (BIT(offset, 0))
		h.status |= ST_A2;
	else
		h.status &= ~ST_A2;
}

void i80c51sl_device::kbc_out(int set, u8 data, u8 line)
{
	LOGHOST("%s: kbc output %d %02x (line %d)\n", machine().describe_context(), set, data, line);
	m_host[set].out = data;
	m_host[set].status |= ST_OBF;
	m_host[set].obf_line = line;
	update_obf();
}

void i80c51sl_device::update_obf()
{
	host_regs const &h = m_host[0];
	bool const obf = h.status & ST_OBF;
	m_pcobf_cb(obf && (h.obf_line == OBF_PCOBF));
	m_auxobf1_cb(obf && (h.obf_line == OBF_AUX1));

	host_regs const &h2 = m_host[1];
	m_auxobf2_cb((h2.status & ST_OBF) && (h2.obf_line == OBF_AUX2));
}

u8 i80c51sl_device::xreg_r(offs_t offset)
{
	offset += 0x0e;
	switch (offset)
	{
	case 0x0e:
		if (!machine().side_effects_disabled())
			m_host[1].status &= ~ST_IBF;
		return m_host[1].in;

	case 0x0f:
		return m_host[1].status;

	case 0x11:
		if (!machine().side_effects_disabled())
			m_host[0].status &= ~ST_IBF;
		return m_host[0].in;

	case 0x12:
		return m_host[0].status;

	default:
		return m_xreg[offset];
	}
}

void i80c51sl_device::xreg_w(offs_t offset, u8 data)
{
	offset += 0x0e;
	u8 const old = m_xreg[offset];
	m_xreg[offset] = data;

	switch (offset)
	{
	case 0x0e:
		kbc_out(1, data, OBF_NONE);
		break;

	case 0x0f:
		m_host[1].status = (m_host[1].status & ST_HW) | (data & ~ST_HW);
		break;

	case 0x11:
		kbc_out(0, data, OBF_PCOBF);
		break;

	case 0x12:
		m_host[0].status = (m_host[0].status & ST_HW) | (data & ~ST_HW);
		break;

	case 0x16:
		kbc_out(0, data, OBF_AUX1);
		break;

	case 0x17:
		kbc_out(0, data, OBF_NONE);
		break;

	case 0x1a:
		if (BIT(old ^ data, 0))
			m_rcl_cb(BIT(data, 0));
		break;

	case 0x1b:
		if (BIT(old ^ data, 0))
			m_gatea20_cb(BIT(data, 0));
		break;

	default:
		LOGREGS("%s: register %04x = %02x\n", machine().describe_context(), 0x7fe0 + offset, data);
		break;
	}
}


/***************************************************************************
    Keyboard scan, A/D
***************************************************************************/

u8 i80c51sl_device::p0_sl_r()
{
	if (m_rwm)
		return m_p0;
	return m_ksi_cb(m_p0 & 0x0f);
}

void i80c51sl_device::p0_sl_w(u8 data)
{
	u8 const old = m_p0;
	m_p0 = data;
	if ((old ^ data) & 0xf0)
		m_led_cb(data >> 4);
}

u8 i80c51sl_device::adcon_r()
{
	return m_adcon;
}

void i80c51sl_device::adcon_w(u8 data)
{
	m_adcon = data;
	if (BIT(data, 3))
	{
		// the real conversion takes about 20 microseconds, the firmwares
		// poll the done flag
		m_addat = m_ain_cb[data & 3]();
		m_adstat |= 0x01;
		m_adcon &= ~0x08;
	}
}

u8 i80c51sl_device::addat_r()
{
	return m_addat;
}

u8 i80c51sl_device::adstat_r()
{
	return m_adstat;
}

void i80c51sl_device::adstat_w(u8 data)
{
	m_adstat = data;
}


/***************************************************************************
    Interrupts
***************************************************************************/

u8 i80c51sl_device::ien1_r()
{
	return m_ien1;
}

void i80c51sl_device::ien1_w(u8 data)
{
	m_ien1 = data;
}

void i80c51sl_device::sif0_w(int state)
{
	if (m_sif0 && !state)
		m_exp_pending |= 0x08;
	m_sif0 = state;
}

u16 i80c51sl_device::expansion_pending()
{
	u8 pending = m_exp_pending;

	if (BIT(m_ien1, 0))
	{
		// any key down while the scan lines are driven
		for (int line = 0; line < 16; line++)
			if (m_ksi_cb(line) != 0xff)
			{
				pending |= 0x01;
				break;
			}
	}

	if ((m_host[0].status & ST_IBF) || (BIT(m_xreg[0x18], 6) && (m_host[1].status & ST_IBF)))
		pending |= 0x02;

	return u16(pending) << 8;
}

u16 i80c51sl_device::interrupt_mask()
{
	u16 mask = i80c51_device::interrupt_mask();
	if (BIT(m_ien1, 7))
		mask |= u16(m_ien1 & 0x1f) << 8;
	return mask;
}

void i80c51sl_device::irqs_complete_and_mask(u16 &ints, u16 int_mask)
{
	if (int_mask & 0x1f00)
		ints |= expansion_pending();
	ints &= int_mask;
}

void i80c51sl_device::interrupt_taken()
{
	// edge triggered expansion requests are cleared by the vector
	if (m_pc >= 0x43 && m_pc <= 0x63)
		m_exp_pending &= ~(1 << ((m_pc - 0x43) >> 3));
	i80c51_device::interrupt_taken();
}

bool i80c51sl_device::manage_idle_on_interrupt(u16 ints)
{
	// any enabled interrupt ends idle mode
	set_idl(0);
	if (ints & 0x1f00)
		set_pd(0);
	return i80c51_device::manage_idle_on_interrupt(ints);
}

// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    ISA Plug and Play (Plug and Play ISA Specification 1.0a)

    Ports:
    0279h       W   ADDRESS (shared with the status port of LPT2)
    0A79h       W   WRITE_DATA
    0203h-03FFh R   READ_DATA, set with register 00h

    The ports are implemented as taps.  A write to 0279h still reaches the
    printer port and READ_DATA leaves the bus alone unless a card drives it,
    so neither hides whatever else is mapped there.

    TODO:
    - memory descriptors are only stored, no card uses them yet
    - 32-bit memory descriptors (76h, 80h-A8h)

***************************************************************************/

#include "emu.h"
#include "isapnp.h"

#define LOG_STATE   (1U << 1)
#define LOG_CONFIG  (1U << 2)

//#define VERBOSE (LOG_GENERAL | LOG_STATE | LOG_CONFIG)
#include "logmacro.h"

#define LOGSTATE(...)   LOGMASKED(LOG_STATE, __VA_ARGS__)
#define LOGCONFIG(...)  LOGMASKED(LOG_CONFIG, __VA_ARGS__)


//**************************************************************************
//  CARD INTERFACE
//**************************************************************************

device_isapnp_card_interface::device_isapnp_card_interface(const machine_config &mconfig, device_t &device, unsigned logical_devices)
	: device_interface(device, "isapnp")
	, m_ld_count(logical_devices)
	, m_state(STATE_WAIT_FOR_KEY)
	, m_csn(0)
	, m_ld(0)
	, m_key_lfsr(KEY_SEED)
	, m_key_count(0)
	, m_alt_key_lfsr(ALT_KEY_SEED)
	, m_alt_key_count(0)
	, m_isolation_pos(0)
	, m_isolation_second(0)
	, m_isolation_lost(0)
	, m_rom_pos(0)
{
	assert(logical_devices && logical_devices <= PNP_MAX_LD);
	for (unsigned ld = 0; ld < PNP_MAX_LD; ld++)
		clear_ld(ld);
}

device_isapnp_card_interface::~device_isapnp_card_interface()
{
}

void device_isapnp_card_interface::interface_post_start()
{
	device().save_item(NAME(m_state));
	device().save_item(NAME(m_csn));
	device().save_item(NAME(m_ld));
	device().save_item(NAME(m_key_lfsr));
	device().save_item(NAME(m_key_count));
	device().save_item(NAME(m_alt_key_lfsr));
	device().save_item(NAME(m_alt_key_count));
	device().save_item(NAME(m_isolation_pos));
	device().save_item(NAME(m_isolation_second));
	device().save_item(NAME(m_isolation_lost));
	device().save_item(NAME(m_rom_pos));
	device().save_item(NAME(m_regs));
}

void device_isapnp_card_interface::interface_pre_reset()
{
	// RESET DRV: the card forgets its CSN and waits for the initiation key,
	// the card itself calls pnp_load_defaults() once its EEPROM is readable
	m_state = STATE_WAIT_FOR_KEY;
	m_csn = 0;
	m_ld = 0;
	m_key_lfsr = KEY_SEED;
	m_key_count = 0;
	m_alt_key_lfsr = ALT_KEY_SEED;
	m_alt_key_count = 0;
	m_isolation_pos = 0;
	m_isolation_second = 0;
	m_isolation_lost = 0;
	m_rom_pos = 0;
}

void device_isapnp_card_interface::clear_ld(u8 ld)
{
	std::fill(std::begin(m_regs[ld]), std::end(m_regs[ld]), 0);
	m_regs[ld][PNP_DMA_SELECT] = PNP_NO_DMA;
	m_regs[ld][PNP_DMA_SELECT + 1] = PNP_NO_DMA;
}

void device_isapnp_card_interface::pnp_load_defaults()
{
	for (unsigned ld = 0; ld < m_ld_count; ld++)
	{
		clear_ld(ld);
		pnp_ld_defaults(ld);
		pnp_ld_changed(ld);
	}
}

void device_isapnp_card_interface::pnp_set_io_base(u8 ld, unsigned n, u16 base)
{
	m_regs[ld][PNP_IO_BASE + n * 2] = base >> 8;
	m_regs[ld][PNP_IO_BASE + n * 2 + 1] = base & 0xff;
}

u8 device_isapnp_card_interface::pnp_serial_checksum(const u8 *id)
{
	u8 lfsr = KEY_SEED;
	for (unsigned bit = 0; bit < 64; bit++)
		lfsr = (lfsr >> 1) | ((BIT(lfsr, 0) ^ BIT(lfsr, 1) ^ BIT(id[bit >> 3], bit & 7)) << 7);
	return lfsr;
}

// ADDRESS port writes while waiting for the key

void device_isapnp_card_interface::key_w(u8 data)
{
	// 32 bytes from an LFSR, any mismatch starts over
	if (data == m_key_lfsr)
	{
		m_key_lfsr = (m_key_lfsr >> 1) | ((BIT(m_key_lfsr, 0) ^ BIT(m_key_lfsr, 1)) << 7);
		m_key_count++;
	}
	else
	{
		m_key_lfsr = KEY_SEED;
		m_key_count = 0;
	}

	// Realtek's key uses the inverted feedback and another start value
	if (data == m_alt_key_lfsr)
	{
		m_alt_key_lfsr = (m_alt_key_lfsr >> 1) | ((BIT(m_alt_key_lfsr, 0) ^ BIT(m_alt_key_lfsr, 1) ^ 1) << 7);
		m_alt_key_count++;
	}
	else
	{
		m_alt_key_lfsr = ALT_KEY_SEED;
		m_alt_key_count = 0;
	}

	const bool key = m_key_count == 32;
	const bool alt_key = m_alt_key_count == 32;
	if (key || alt_key)
	{
		m_key_lfsr = KEY_SEED;
		m_key_count = 0;
		m_alt_key_lfsr = ALT_KEY_SEED;
		m_alt_key_count = 0;

		if ((key && pnp_key_enabled()) || (alt_key && pnp_alt_key_enabled()))
		{
			LOGSTATE("PnP: %s key received, CSN %02x\n", key ? "initiation" : "alternate", m_csn);
			m_state = STATE_SLEEP;
		}
	}
}

// Serial isolation: for a 1 a card drives 55h, then AAh.  For a 0 it stays off
// the bus and watches: seeing 55h and AAh from another card, it drops out.

bool device_isapnp_card_interface::isolation_bit()
{
	return (m_isolation_pos < 72) && BIT(pnp_rom_r(m_isolation_pos >> 3), m_isolation_pos & 7);
}

void device_isapnp_card_interface::isolation_next(bool bus_driven)
{
	const bool lost = bus_driven && !isolation_bit();

	if (!m_isolation_second)
	{
		m_isolation_lost = lost;
		m_isolation_second = 1;
	}
	else
	{
		m_isolation_second = 0;
		if (lost && m_isolation_lost)
		{
			LOGSTATE("PnP: isolation lost at bit %d\n", m_isolation_pos);
			m_state = STATE_SLEEP;
		}
		else if (m_isolation_pos < 72)
		{
			m_isolation_pos++;
		}
	}
}

// READ_DATA, returns whether the card drives the bus

bool device_isapnp_card_interface::reg_r(u8 reg, u8 &data, bool side_effects)
{
	if (m_state != STATE_CONFIG)
		return false;

	switch (reg)
	{
	case 0x04: // resource data
		data = pnp_rom_r(m_rom_pos);
		if (side_effects)
			m_rom_pos++;
		return true;

	case 0x05: // status: resource data byte is ready
		data = 0x01;
		return true;

	case 0x06:
		data = m_csn;
		return true;

	case 0x07:
		data = m_ld;
		return true;
	}

	if (reg >= 0x20 && reg <= 0x2f)
	{
		data = pnp_vendor_r(reg);
		return true;
	}

	if (reg >= 0x30)
	{
		data = (m_ld < m_ld_count) ? m_regs[m_ld][reg] : 0;
		return true;
	}

	return false;
}

// WRITE_DATA, returns whether the card accepts a new READ_DATA port

bool device_isapnp_card_interface::reg_w(u8 reg, u8 data)
{
	if (m_state == STATE_WAIT_FOR_KEY)
		return false;

	switch (reg)
	{
	case 0x00: // set READ_DATA port
		return m_state == STATE_ISOLATION;

	case 0x02: // configuration control
		if (BIT(data, 0))
			pnp_load_defaults();
		if (BIT(data, 2))
			m_csn = 0;
		if (BIT(data, 1))
			m_state = STATE_WAIT_FOR_KEY;
		return false;

	case 0x03: // Wake[CSN]
		m_rom_pos = 0;
		m_isolation_pos = 0;
		m_isolation_second = 0;
		m_isolation_lost = 0;
		if (data == m_csn)
			m_state = m_csn ? STATE_CONFIG : STATE_ISOLATION;
		else
			m_state = STATE_SLEEP;
		return false;

	case 0x06: // card select number
		if (m_state == STATE_ISOLATION)
		{
			LOGSTATE("PnP: isolated, CSN %02x\n", data);
			m_csn = data;
			m_ld = 0;
			m_rom_pos = 9; // the serial identifier has been read
			m_state = STATE_CONFIG;
			pnp_csn_changed(m_csn);
		}
		else if (m_state == STATE_CONFIG)
		{
			m_csn = data;
			pnp_csn_changed(m_csn);
		}
		return false;
	}

	if (m_state != STATE_CONFIG)
		return false;

	if (reg == 0x07)
	{
		m_ld = data;
	}
	else if (reg >= 0x20 && reg <= 0x2f)
	{
		pnp_vendor_w(reg, data);
	}
	else if (reg >= 0x30 && m_ld < m_ld_count)
	{
		if (reg == PNP_ACTIVATE)
			data &= 0x01;
		else if (reg == PNP_RANGE_CHECK)
			data &= 0x03;

		data = pnp_ld_write(m_ld, reg, data);
		LOGCONFIG("PnP: LD %x reg %02x = %02x\n", m_ld, reg, data);
		if (data != m_regs[m_ld][reg])
		{
			m_regs[m_ld][reg] = data;
			pnp_ld_changed(m_ld);
		}
	}

	return false;
}


//**************************************************************************
//  BUS SIDE
//**************************************************************************

isapnp_host::isapnp_host(device_t &bus, address_space &iospace)
	: m_bus(bus)
	, m_iospace(iospace)
	, m_installing(false)
	, m_address(0)
	, m_read_port(0)
{
	m_bus.save_item(NAME(m_address));
	m_bus.save_item(NAME(m_read_port));

	// installing handlers over a tap removes it, and chipsets and Super I/Os
	// regenerate the I/O map at any time
	m_notifier = m_iospace.add_change_notifier(
			[this] (read_or_write mode)
			{
				install_taps(mode);
			});
}

void isapnp_host::add_card(device_isapnp_card_interface &card)
{
	m_cards.push_back(&card);
}

void isapnp_host::remap()
{
	install_taps(read_or_write::READWRITE);
}

void isapnp_host::post_load()
{
	for (device_isapnp_card_interface *card : m_cards)
		for (unsigned ld = 0; ld < card->m_ld_count; ld++)
			card->pnp_ld_changed(ld);
	install_taps(read_or_write::READWRITE);
}

template <typename T> void isapnp_host::install_taps_width(read_or_write mode)
{
	constexpr offs_t LANES = sizeof(T) - 1;
	const bool big = m_iospace.endianness() == ENDIANNESS_BIG;
	const auto shift = [big] (offs_t port) -> unsigned { return 8 * (big ? (LANES - (port & LANES)) : (port & LANES)); };

	if (u32(mode) & u32(read_or_write::WRITE))
	{
		const unsigned address_shift = shift(ADDRESS_PORT);
		m_address_tap.remove();
		m_address_tap = m_iospace.install_write_tap(
				ADDRESS_PORT & ~LANES, ADDRESS_PORT | LANES,
				"isapnp_address",
				[this, address_shift] (offs_t offset, T &data, T mem_mask)
				{
					if (BIT(mem_mask, address_shift))
						address_w(u8(data >> address_shift));
				},
				&m_address_tap);

		const unsigned write_shift = shift(WRITE_DATA_PORT);
		m_write_tap.remove();
		m_write_tap = m_iospace.install_write_tap(
				WRITE_DATA_PORT & ~LANES, WRITE_DATA_PORT | LANES,
				"isapnp_write_data",
				[this, write_shift] (offs_t offset, T &data, T mem_mask)
				{
					if (BIT(mem_mask, write_shift))
						write_data_w(u8(data >> write_shift));
				},
				&m_write_tap);
	}

	if (m_read_port && (u32(mode) & u32(read_or_write::READ)))
	{
		m_read_tap.remove();
		const unsigned read_shift = shift(m_read_port);
		m_read_tap = m_iospace.install_read_tap(
				m_read_port & ~LANES, m_read_port | LANES,
				"isapnp_read_data",
				[this, read_shift] (offs_t offset, T &data, T mem_mask)
				{
					u8 value;
					if (BIT(mem_mask, read_shift) && read_data_r(value))
						data = (data & ~(T(0xff) << read_shift)) | (T(value) << read_shift);
				},
				&m_read_tap);
	}
}

void isapnp_host::install_taps(read_or_write mode)
{
	// installing and removing taps triggers the notifier again
	if (m_installing)
		return;
	m_installing = true;

	switch (m_iospace.data_width())
	{
	case 8:  install_taps_width<u8>(mode); break;
	case 16: install_taps_width<u16>(mode); break;
	case 32: install_taps_width<u32>(mode); break;
	case 64: install_taps_width<u64>(mode); break;
	}

	m_installing = false;
}

void isapnp_host::address_w(u8 data)
{
	if (m_bus.machine().side_effects_disabled())
		return;

	m_address = data;
	for (device_isapnp_card_interface *card : m_cards)
		if (card->m_state == device_isapnp_card_interface::STATE_WAIT_FOR_KEY)
			card->key_w(data);
}

void isapnp_host::write_data_w(u8 data)
{
	if (m_bus.machine().side_effects_disabled())
		return;

	bool set_read_port = false;
	for (device_isapnp_card_interface *card : m_cards)
		set_read_port |= card->reg_w(m_address, data);

	if (set_read_port)
	{
		const u16 port = (data << 2) | 0x003;
		if (port != m_read_port)
		{
			LOGSTATE("PnP: READ_DATA port %04x\n", port);
			m_read_port = port;
			install_taps(read_or_write::READ);
		}
	}
}

bool isapnp_host::read_data_r(u8 &data)
{
	const bool side_effects = !m_bus.machine().side_effects_disabled();

	if (m_address == 0x01)
	{
		// all cards in isolation answer at the same time and see each other
		bool driven = false;
		for (device_isapnp_card_interface *card : m_cards)
		{
			if (card->m_state == device_isapnp_card_interface::STATE_ISOLATION && card->isolation_bit())
			{
				driven = true;
				data = card->m_isolation_second ? 0xaa : 0x55;
			}
		}

		if (side_effects)
			for (device_isapnp_card_interface *card : m_cards)
				if (card->m_state == device_isapnp_card_interface::STATE_ISOLATION)
					card->isolation_next(driven);

		return driven;
	}

	bool driven = false;
	for (device_isapnp_card_interface *card : m_cards)
		driven |= card->reg_r(m_address, data, side_effects);
	return driven;
}

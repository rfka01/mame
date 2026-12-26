// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    ISA Plug and Play (Plug and Play ISA Specification 1.0a)

    device_isapnp_card_interface
        The Plug and Play logic of one card: initiation key, serial
        isolation, card select number, resource data and the configuration
        registers of its logical devices.  A card derives from it in
        addition to device_isa8/16_card_interface, supplies its serial
        identifier and resource data and maps its hardware according to the
        configuration registers.

    isapnp_host
        The bus side, owned by the ISA bus and created when the first PnP
        card registers.  The ADDRESS and WRITE_DATA ports are seen by all
        cards at once and READ_DATA is relocatable and shared, so these
        cannot be mapped by the individual cards.

***************************************************************************/

#ifndef MAME_BUS_ISA_ISAPNP_H
#define MAME_BUS_ISA_ISAPNP_H

#pragma once

#include <vector>


class isapnp_host;

class device_isapnp_card_interface : public device_interface
{
	friend class isapnp_host;

public:
	virtual ~device_isapnp_card_interface();

protected:
	static constexpr unsigned PNP_MAX_LD = 8;

	// standard configuration registers
	enum : u8
	{
		PNP_ACTIVATE    = 0x30,
		PNP_RANGE_CHECK = 0x31,
		PNP_MEM_BASE    = 0x40, // 4 descriptors, 8 bytes each
		PNP_IO_BASE     = 0x60, // 8 descriptors, high byte first
		PNP_IRQ_SELECT  = 0x70, // 2 descriptors: level, type
		PNP_DMA_SELECT  = 0x74  // 2 descriptors, 4 = no DMA
	};

	static constexpr u8 PNP_NO_DMA = 4;

	device_isapnp_card_interface(const machine_config &mconfig, device_t &device, unsigned logical_devices);

	virtual void interface_post_start() override ATTR_COLD;
	virtual void interface_pre_reset() override ATTR_COLD;

	// to be supplied by the card:

	// serial identifier (bytes 0-8, including the checksum), followed by the resource data
	virtual u8 pnp_rom_r(offs_t offset) = 0;

	// load the power-up configuration of a logical device, the registers are cleared before
	virtual void pnp_ld_defaults(u8 ld) { }

	// filter a configuration register write, returns the value the register takes
	virtual u8 pnp_ld_write(u8 ld, u8 reg, u8 data) { return data; }

	// the configuration of a logical device has changed, map the hardware accordingly
	virtual void pnp_ld_changed(u8 ld) = 0;

	// a card select number has been assigned
	virtual void pnp_csn_changed(u8 csn) { }

	// card level vendor defined registers 20h-2Fh
	virtual u8 pnp_vendor_r(u8 reg) { return 0; }
	virtual void pnp_vendor_w(u8 reg, u8 data) { }

	// does the card react to the initiation key / to Realtek's alternate key?
	virtual bool pnp_key_enabled() { return true; }
	virtual bool pnp_alt_key_enabled() { return false; }

	// configuration access for the card
	u8 pnp_reg(u8 ld, u8 reg) const { return m_regs[ld][reg]; }
	void pnp_set_reg(u8 ld, u8 reg, u8 data) { m_regs[ld][reg] = data; }
	bool pnp_active(u8 ld) const { return BIT(m_regs[ld][PNP_ACTIVATE], 0); }
	bool pnp_range_check(u8 ld) const { return !pnp_active(ld) && BIT(m_regs[ld][PNP_RANGE_CHECK], 1); }
	u8 pnp_range_check_r(u8 ld) const { return BIT(m_regs[ld][PNP_RANGE_CHECK], 0) ? 0x55 : 0xaa; }
	u16 pnp_io_base(u8 ld, unsigned n) const { return (m_regs[ld][PNP_IO_BASE + n * 2] << 8) | m_regs[ld][PNP_IO_BASE + n * 2 + 1]; }
	u8 pnp_irq(u8 ld, unsigned n) const { return m_regs[ld][PNP_IRQ_SELECT + n * 2] & 0x0f; }
	u8 pnp_dma(u8 ld, unsigned n) const { return m_regs[ld][PNP_DMA_SELECT + n] & 0x07; }
	void pnp_set_io_base(u8 ld, unsigned n, u16 base);
	u8 pnp_csn() const { return m_csn; }
	void pnp_clear_csn() { m_csn = 0; }

	// reload the power-up configuration of all logical devices
	void pnp_load_defaults();

	// checksum of the first eight bytes of the serial identifier
	static u8 pnp_serial_checksum(const u8 *id);

private:
	enum : u8
	{
		STATE_WAIT_FOR_KEY,
		STATE_SLEEP,
		STATE_ISOLATION,
		STATE_CONFIG
	};

	static constexpr u8 KEY_SEED = 0x6a;
	static constexpr u8 ALT_KEY_SEED = 0xda;

	void key_w(u8 data);
	bool isolation_bit();
	void isolation_next(bool bus_driven);
	bool reg_r(u8 reg, u8 &data, bool side_effects);
	bool reg_w(u8 reg, u8 data);
	void clear_ld(u8 ld);

	const u8 m_ld_count;

	u8 m_state;
	u8 m_csn;
	u8 m_ld;
	u8 m_key_lfsr, m_key_count;
	u8 m_alt_key_lfsr, m_alt_key_count;
	u8 m_isolation_pos;     // bit 0-71, 72 = finished
	u8 m_isolation_second;  // second read of the pair
	u8 m_isolation_lost;    // another card drove the bus during the first read
	u16 m_rom_pos;
	u8 m_regs[PNP_MAX_LD][0x100];
};


class isapnp_host
{
public:
	isapnp_host(device_t &bus, address_space &iospace);

	void add_card(device_isapnp_card_interface &card);
	void remap();
	void post_load();

	device_t &device() const { return m_bus; }

private:
	static constexpr offs_t ADDRESS_PORT = 0x0279;
	static constexpr offs_t WRITE_DATA_PORT = 0x0a79;

	void address_w(u8 data);
	void write_data_w(u8 data);
	bool read_data_r(u8 &data);

	void install_taps(read_or_write mode);
	template <typename T> void install_taps_width(read_or_write mode);

	device_t &m_bus;
	address_space &m_iospace;
	std::vector<device_isapnp_card_interface *> m_cards;

	memory_passthrough_handler m_address_tap, m_write_tap, m_read_tap;
	util::notifier_subscription m_notifier;
	bool m_installing;

	u8 m_address;
	u16 m_read_port;
};

#endif // MAME_BUS_ISA_ISAPNP_H

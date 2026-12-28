// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    DEC Rainbow 100 memory option connector (J6) and 8088 socket

***************************************************************************/

#ifndef MAME_BUS_RAINBOW100_MEMOPT_H
#define MAME_BUS_RAINBOW100_MEMOPT_H

#pragma once


class device_rainbow_memopt_interface;


// ======================> rainbow_memopt_slot_device

class rainbow_memopt_slot_device : public device_t,
								   public device_single_card_slot_interface<device_rainbow_memopt_interface>
{
public:
	template <typename T>
	rainbow_memopt_slot_device(machine_config const &mconfig, char const *tag, device_t *owner, u32 clock, T &&opts, char const *dflt)
		: rainbow_memopt_slot_device(mconfig, tag, owner, clock)
	{
		set_options(std::forward<T>(opts), dflt, false);
	}
	rainbow_memopt_slot_device(machine_config const &mconfig, char const *tag, device_t *owner, u32 clock);

	bool present() const { return m_card != nullptr; }

	// memory space of the 8088
	template <typename T> void set_memspace(T &&tag, int spacenum) { m_space.set_tag(std::forward<T>(tag), spacenum); }

	// to the 8088
	auto nmi_callback() { return m_nmi_cb.bind(); }
	auto ready_callback() { return m_ready_cb.bind(); }

	// from the 8088
	void esc_opcode_w(u32 data);
	void esc_data_w(u32 data);

	// Option Select 4 (70h-7Fh)
	u8 sel4_r(offs_t offset);
	void sel4_w(offs_t offset, u8 data);

protected:
	virtual void device_start() override ATTR_COLD;

private:
	friend class device_rainbow_memopt_interface;

	required_address_space m_space;
	devcb_write_line m_nmi_cb;
	devcb_write_line m_ready_cb;

	device_rainbow_memopt_interface *m_card;
};


// ======================> device_rainbow_memopt_interface

class device_rainbow_memopt_interface : public device_interface
{
public:
	virtual void esc_opcode_w(u32 data) { }
	virtual void esc_data_w(u32 data) { }
	virtual u8 sel4_r(offs_t offset) { return 0xff; }
	virtual void sel4_w(offs_t offset, u8 data) { }

protected:
	device_rainbow_memopt_interface(machine_config const &mconfig, device_t &device);

	bool has_slot() const { return m_slot != nullptr; }
	required_address_space const &memspace() const { return m_slot->m_space; }

	void nmi_w(int state) { m_slot->m_nmi_cb(state); }

	// 0 keeps the 8088 in its WAIT instruction
	void ready_w(int state) { m_slot->m_ready_cb(state); }

private:
	rainbow_memopt_slot_device *const m_slot;
};


DECLARE_DEVICE_TYPE(RAINBOW_MEMOPT_SLOT, rainbow_memopt_slot_device)

void rainbow_memopt_cards(device_slot_interface &device);

#endif // MAME_BUS_RAINBOW100_MEMOPT_H

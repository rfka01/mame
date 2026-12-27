// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    DEC Rainbow 100 color/graphics option connector (J7)

***************************************************************************/

#ifndef MAME_BUS_RAINBOW100_GRAPHICS_H
#define MAME_BUS_RAINBOW100_GRAPHICS_H

#pragma once


class device_rainbow_graphics_interface;


// ======================> rainbow_graphics_slot_device

class rainbow_graphics_slot_device : public device_t,
									 public device_single_card_slot_interface<device_rainbow_graphics_interface>
{
public:
	// monitor configuration, see the MONITOR_CONFIGURATION setting of the driver
	enum : u8
	{
		MONITOR_MONO = 1,
		MONITOR_COLOR = 2,
		MONITOR_DUAL = 3,
		MONITOR_AUTODETECT = 4
	};

	template <typename T>
	rainbow_graphics_slot_device(machine_config const &mconfig, char const *tag, device_t *owner, T &&opts, char const *dflt)
		: rainbow_graphics_slot_device(mconfig, tag, owner, u32(0))
	{
		set_options(std::forward<T>(opts), dflt, false);
	}
	rainbow_graphics_slot_device(machine_config const &mconfig, char const *tag, device_t *owner, u32 clock);

	// to the system module
	auto irq_callback() { return m_irq_cb.bind(); }

	// settings of the attached monitor(s)
	auto monitor_config_callback() { return m_monitor_config_cb.bind(); }
	auto mono_type_callback() { return m_mono_type_cb.bind(); }

	// PC100-A system module: GRF VID 3 and 4 are not used, the monochrome output has four levels
	void set_mono_2bit(bool state) { m_mono_2bit = state; }

	// GRAPHICS PRES L is grounded by the card
	bool present() const { return m_card != nullptr; }

	// ports 50h to 57h
	u8 read(offs_t offset);
	void write(offs_t offset, u8 data);

	// port 0Ah bit 2 on the system module: 1 = monochrome output is taken from the option
	void graph_en_w(int state);

	// monitor configuration in use (never MONITOR_AUTODETECT)
	u8 monitor() const;

protected:
	virtual void device_start() override ATTR_COLD;

private:
	friend class device_rainbow_graphics_interface;

	devcb_write_line m_irq_cb;
	devcb_read8 m_monitor_config_cb;
	devcb_read8 m_mono_type_cb;

	device_rainbow_graphics_interface *m_card;
	bool m_mono_2bit;
};


// ======================> device_rainbow_graphics_interface

class device_rainbow_graphics_interface : public device_interface
{
public:
	virtual u8 read(offs_t offset) { return 0xff; }
	virtual void write(offs_t offset, u8 data) { }
	virtual void graph_en_w(int state) { }
	virtual u8 monitor() const { return rainbow_graphics_slot_device::MONITOR_COLOR; }

protected:
	device_rainbow_graphics_interface(machine_config const &mconfig, device_t &device);

	void irq_w(int state) { m_slot->m_irq_cb(state); }
	u8 monitor_config() { return m_slot->m_monitor_config_cb(); }
	u8 mono_type() { return m_slot->m_mono_type_cb(); }
	bool mono_2bit() const { return m_slot->m_mono_2bit; }

private:
	rainbow_graphics_slot_device *const m_slot;
};


DECLARE_DEVICE_TYPE(RAINBOW_GRAPHICS_SLOT, rainbow_graphics_slot_device)

void rainbow_graphics_cards(device_slot_interface &device);

#endif // MAME_BUS_RAINBOW100_GRAPHICS_H

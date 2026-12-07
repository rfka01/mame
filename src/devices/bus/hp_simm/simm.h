// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    72 pin SIMM sockets of the HP LaserJet 4, 4 Plus and 4M Plus

    A SIMM holds one or two banks of RAM or ROM.  The printer identifies
    it by its presence detect lines: the formatter reads 4 bits per bank,
    eight times (nibbles 0 to 7; see machine/hp_lj4.cpp), and maps the
    banks with its bank registers.

***************************************************************************/

#ifndef MAME_BUS_HP_SIMM_SIMM_H
#define MAME_BUS_HP_SIMM_SIMM_H

#pragma once


class device_hp_simm_interface : public device_interface
{
public:
	virtual ~device_hp_simm_interface();

	// presence detect of bank 0 or 1, nibble 0 to 7 (f: no bank)
	virtual u8 pd(int bank, int n) const = 0;

	// a bank's memory (nullptr: no bank), its size in bytes and whether it is ROM
	virtual u32 *bank_base(int bank) = 0;
	virtual u32 bank_size(int bank) const = 0;
	virtual bool rom() const = 0;

protected:
	device_hp_simm_interface(const machine_config &mconfig, device_t &device);
};


class hp_simm_slot_device : public device_t, public device_single_card_slot_interface<device_hp_simm_interface>
{
public:
	template <typename T>
	hp_simm_slot_device(machine_config const &mconfig, char const *tag, device_t *owner, T &&opts, char const *dflt)
		: hp_simm_slot_device(mconfig, tag, owner)
	{
		option_reset();
		opts(*this);
		set_default_option(dflt);
		set_fixed(false);
	}
	hp_simm_slot_device(machine_config const &mconfig, char const *tag, device_t *owner, u32 clock = 0);

	u8 pd(int bank, int n) const { return m_card ? m_card->pd(bank, n) : 0xf; }
	u32 *bank_base(int bank) { return m_card ? m_card->bank_base(bank) : nullptr; }
	u32 bank_size(int bank) const { return m_card ? m_card->bank_size(bank) : 0; }
	bool rom() const { return m_card && m_card->rom(); }

protected:
	virtual void device_start() override ATTR_COLD;

private:
	device_hp_simm_interface *m_card;
};


DECLARE_DEVICE_TYPE(HP_SIMM_SLOT, hp_simm_slot_device)

// the SIMMs of the LaserJet 4, of the LaserJet 4 Plus and 4M Plus
void hp_lj4_simms(device_slot_interface &device);
void hp_lj4plus_simms(device_slot_interface &device);

#endif // MAME_BUS_HP_SIMM_SIMM_H

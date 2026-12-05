// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    RAM SIMMs for the HP LaserJet 4 Plus and 4M Plus

    Presence detect as the formatter firmware decodes it (nibble 0 of
    bank 0; the other nibbles read f): bits 0-1 the size (0 4 MB, 1 2 MB,
    2 1 MB, 3 8 MB as two banks of 4 MB), bits 2-3 the speed (0 here).
    SIMMs of 1 and 2 MB are not emulated: the firmware maps them with a
    bank register bit not understood and stops with 53.11.03.

***************************************************************************/

#include "emu.h"
#include "ram.h"


namespace {

class hp_simm_ram_device : public device_t, public device_hp_simm_interface
{
public:
	hp_simm_ram_device(machine_config const &mconfig, device_type type, char const *tag, device_t *owner, u32 clock, int banks) :
		device_t(mconfig, type, tag, owner, clock),
		device_hp_simm_interface(mconfig, *this),
		m_banks(banks)
	{
	}

	virtual u8 pd(int bank, int n) const override
	{
		if (bank || n)
			return 0xf;
		return (m_banks == 2) ? 0x3 : 0x0;
	}

	virtual u32 *bank_base(int bank) override { return (bank < m_banks) ? &m_ram[bank * BANK / 4] : nullptr; }
	virtual u32 bank_size(int bank) const override { return (bank < m_banks) ? BANK : 0; }
	virtual bool rom() const override { return false; }

protected:
	virtual void device_start() override ATTR_COLD
	{
		m_ram = make_unique_clear<u32 []>(m_banks * BANK / 4);
		save_pointer(NAME(m_ram), m_banks * BANK / 4);
	}

private:
	static constexpr u32 BANK = 0x400000;

	int const m_banks;
	std::unique_ptr<u32 []> m_ram;
};

class hp_simm_ram4m_device : public hp_simm_ram_device
{
public:
	hp_simm_ram4m_device(machine_config const &mconfig, char const *tag, device_t *owner, u32 clock) :
		hp_simm_ram_device(mconfig, HP_SIMM_RAM4M, tag, owner, clock, 1)
	{
	}
};

class hp_simm_ram8m_device : public hp_simm_ram_device
{
public:
	hp_simm_ram8m_device(machine_config const &mconfig, char const *tag, device_t *owner, u32 clock) :
		hp_simm_ram_device(mconfig, HP_SIMM_RAM8M, tag, owner, clock, 2)
	{
	}
};

} // anonymous namespace


DEFINE_DEVICE_TYPE_PRIVATE(HP_SIMM_RAM4M, device_hp_simm_interface, hp_simm_ram4m_device, "hp_simm_ram4m", "HP LaserJet 4 MB RAM SIMM")
DEFINE_DEVICE_TYPE_PRIVATE(HP_SIMM_RAM8M, device_hp_simm_interface, hp_simm_ram8m_device, "hp_simm_ram8m", "HP LaserJet 8 MB RAM SIMM")

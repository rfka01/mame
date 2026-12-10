// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    72 pin SIMM sockets of the HP LaserJet 4, 4 Plus and 4M Plus

***************************************************************************/

#include "emu.h"
#include "simm.h"

#include "c3129.h"
#include "font.h"
#include "ram.h"


DEFINE_DEVICE_TYPE(HP_SIMM_SLOT, hp_simm_slot_device, "hp_simm_slot", "HP LaserJet SIMM socket")


device_hp_simm_interface::device_hp_simm_interface(const machine_config &mconfig, device_t &device) :
	device_interface(device, "hpsimm")
{
}

device_hp_simm_interface::~device_hp_simm_interface()
{
}


hp_simm_slot_device::hp_simm_slot_device(machine_config const &mconfig, char const *tag, device_t *owner, u32 clock) :
	device_t(mconfig, HP_SIMM_SLOT, tag, owner, clock),
	device_single_card_slot_interface<device_hp_simm_interface>(mconfig, *this),
	m_card(nullptr)
{
}

void hp_simm_slot_device::device_start()
{
	m_card = get_card_device();
}


void hp_lj4_simms(device_slot_interface &device)
{
	// the C3129 PostScript SIMM is code for the 4 Plus (linked for 0ee00000); the
	// LaserJet 4 maps it at 08000000 and reports W2 INVALID PERS
	device.option_add("ram4m", HP_SIMM_RAM4M);
	device.option_add("ram8m", HP_SIMM_RAM8M);
	device.option_add("92286x602", HP_SIMM_92286X602);
	device.option_add("92286x702", HP_SIMM_92286X702);
	device.option_add("c2026a", HP_SIMM_C2026A);
}

void hp_lj4plus_simms(device_slot_interface &device)
{
	// the C2026A is not offered: the 4 Plus has the Latin 2 and Latin 5 typefaces built in
	device.option_add("ram4m", HP_SIMM_RAM4M);
	device.option_add("ram8m", HP_SIMM_RAM8M);
	device.option_add("c3129", HP_SIMM_C3129);
	device.option_add("92286x602", HP_SIMM_92286X602);
	device.option_add("92286x702", HP_SIMM_92286X702);
}

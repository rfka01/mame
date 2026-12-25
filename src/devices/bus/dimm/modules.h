// license: BSD-3-Clause
// copyright-holders: Dirk Best
/***************************************************************************

    DIMM "Dual In-line Memory Module"

***************************************************************************/

#ifndef MAME_BUS_DIMM_MODULES_H
#define MAME_BUS_DIMM_MODULES_H

#pragma once


DECLARE_DEVICE_TYPE(DIMM_VANGUARD_32MB_PC100, spd_dimm_device)
DECLARE_DEVICE_TYPE(DIMM_MICRON_128MB_PC133, spd_dimm_device)
DECLARE_DEVICE_TYPE(DIMM_INFINEON_256MB_PC333, spd_dimm_device)
DECLARE_DEVICE_TYPE(DIMM_SDRAM_16MB, device_t)
DECLARE_DEVICE_TYPE(DIMM_SDRAM_32MB, device_t)
DECLARE_DEVICE_TYPE(DIMM_SDRAM_64MB, device_t)
DECLARE_DEVICE_TYPE(DIMM_SDRAM_128MB, device_t)


void sdr_sdram_modules(device_slot_interface &device);

// SPD EEPROM contents (256 bytes) of a generic unbuffered PC100 SDRAM module
void sdram_spd_generate(uint8_t *spd, unsigned rows, unsigned cols, unsigned banks, unsigned ranks);
void ddr_sdram_modules(device_slot_interface &device);


#endif // MAME_BUS_DIMM_MODULES_H

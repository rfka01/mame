// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    Adaptec ACB-4000A SCSI/SASI to ST-506 disk controller

***************************************************************************/

#ifndef MAME_BUS_NSCSI_ACB4000_H
#define MAME_BUS_NSCSI_ACB4000_H

#pragma once

#include "imagedev/mfmhd.h"
#include "machine/aic010.h"
#include "machine/aic300.h"
#include "machine/nscsi_bus.h"


class nscsi_acb4000a_device : public device_t, public nscsi_device_interface, public nscsi_slot_card_interface
{
public:
	nscsi_acb4000a_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock = 0);

	virtual void scsi_ctrl_changed() override;

protected:
	virtual void device_start() override ATTR_COLD;
	virtual void device_reset() override ATTR_COLD;
	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD;
	virtual const tiny_rom_entry *device_rom_region() const override ATTR_COLD;
	virtual ioport_constructor device_input_ports() const override ATTR_COLD;

private:
	required_device<cpu_device> m_cpu;
	required_device<aic010_device> m_controller;
	required_device<aic300_device> m_buffer;
	required_device_array<mfm_harddisk_connector, 2> m_connector;
	required_ioport m_jumpers;
	output_finder<> m_led;

	mfm_harddisk_device *m_drive[2];
	emu_timer *m_index_timer;
	emu_timer *m_host_reset_timer;

	u8 m_ram[0x400];
	u8 m_drive_control;
	u8 m_phase;
	u8 m_bus_latch;
	bool m_bus_enable;
	bool m_target_enable;
	bool m_req;
	bool m_host_reset;
	bool m_scsi_rst;
	bool m_last_bit;
	attotime m_disk_time;

	void mem_map(address_map &map) ATTR_COLD;
	void io_map(address_map &map) ATTR_COLD;

	u8 aic_r(offs_t offset);
	void aic_w(offs_t offset, u8 data);

	u8 config_r();
	void drive_control_w(u8 data);
	u8 drive_status_r();

	void update_ctrl();
	void update_data();

	u16 nrz_r();
	void nrz_w(u16 data);
	mfm_harddisk_device *selected_drive() const;
	void sync_disk_time();
	void index_callback(mfm_harddisk_device *drive, int state);

	TIMER_CALLBACK_MEMBER(index_off);
	TIMER_CALLBACK_MEMBER(host_reset_off);
};


DECLARE_DEVICE_TYPE(NSCSI_ACB4000A, nscsi_acb4000a_device)

#endif // MAME_BUS_NSCSI_ACB4000_H

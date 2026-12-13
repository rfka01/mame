// license:BSD-3-Clause
// copyright-holders:rfka01
#ifndef MAME_BUS_DMV_K386_H
#define MAME_BUS_DMV_K386_H

#pragma once

#include "dmvbus.h"

#include "cpu/i386/i386.h"
#include "cpu/i386/x87slot.h"
#include "machine/i2cmem.h"
#include "machine/mm58167.h"
#include "machine/pic8259.h"

#include "endianness.h"


// ======================> dmv_k386_device

class dmv_k386_device :
		public device_t,
		public device_dmvslot_interface
{
public:
	// construction/destruction
	dmv_k386_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock);

protected:
	// device-level overrides
	virtual void device_start() override ATTR_COLD;
	virtual void device_reset() override ATTR_COLD;
	virtual const tiny_rom_entry *device_rom_region() const override ATTR_COLD;
	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD;
	virtual ioport_constructor device_input_ports() const override ATTR_COLD;

	// dmvcart_interface overrides: memory of the whole machine (TRAMD/ held low)
	virtual bool mem_read(offs_t offset, offs_t ba, uint8_t &data) override;
	virtual bool mem_write(offs_t offset, offs_t ba, uint8_t data) override;

	// K803 compatible clock on the bus
	virtual void io_read(int ifsel, offs_t offset, uint8_t &data) override;
	virtual void io_write(int ifsel, offs_t offset, uint8_t data) override;

	// processor slot
	virtual bool av16bit() override { return true; }
	virtual void hold_w(int state) override;
	virtual void switch16_w(int state) override;

	// interrupt routing as on the K235
	virtual void timint_w(int state) override  { m_pic->ir0_w(state); }
	virtual void keyint_w(int state) override  { m_pic->ir1_w(state); }
	virtual void busint_w(int state) override  { m_pic->ir2_w(state); }
	virtual void flexint_w(int state) override { m_pic->ir6_w(state); }
	virtual void irq2a_w(int state) override   { if (!(m_dsw->read() & 0x02)) m_pic->ir5_w(state); }
	virtual void irq2_w(int state) override    { if ( (m_dsw->read() & 0x02)) m_pic->ir5_w(state); }
	virtual void irq3_w(int state) override    { m_pic->ir3_w(state); }
	virtual void irq4_w(int state) override    { m_pic->ir4_w(state); }
	virtual void irq5_w(int state) override    { if (!(m_dsw->read() & 0x01)) m_pic->ir7_w(state); }
	virtual void irq6_w(int state) override    { if ( (m_dsw->read() & 0x01)) m_pic->ir7_w(state); }

private:
	static constexpr uint32_t RAM_SIZE = 0x1000000;   // 16 MB

	void k386_mem(address_map &map) ATTR_COLD;
	void k386_io(address_map &map) ATTR_COLD;

	uint8_t &ram8(offs_t addr) { return reinterpret_cast<uint8_t *>(m_ram.get())[BYTE_XOR_LE(addr)]; }
	uint8_t flash8(offs_t addr) const { return reinterpret_cast<const uint8_t *>(&m_flash[0])[BYTE_XOR_LE(addr)]; }

	uint16_t ramdis_r(offs_t offset, uint16_t mem_mask);
	void ramdis_w(offs_t offset, uint16_t data, uint16_t mem_mask);
	uint8_t ramdis_byte_r(offs_t addr);
	void ramdis_byte_w(offs_t addr, uint8_t data);

	uint16_t io_r(offs_t offset, uint16_t mem_mask);
	void io_w(offs_t offset, uint16_t data, uint16_t mem_mask);
	uint8_t port_r(uint8_t port);
	void port_w(uint8_t port, uint8_t data);

	void bus_cycle();
	void ramsel_tap(offs_t offset);
	void set_a20(int state);
	void update_halt();
	void update_rtc_int();
	void rtc_irq_w(int state);
	bool fpu_present() const;
	TIMER_CALLBACK_MEMBER(cpu_reset);

	required_device<i386sx_device>      m_maincpu;
	required_device<i387sx_slot_device> m_fpu;
	required_device<pic8259_device>     m_pic;
	required_device<mm58167_device>     m_rtc;
	required_device<i2cmem_device>      m_fram;
	required_region_ptr<uint16_t>       m_flash;
	required_ioport                     m_dsw;
	required_ioport                     m_rtc_dsw;
	required_ioport                     m_clk;
	memory_view                         m_lowview;

	std::unique_ptr<uint16_t[]> m_ram;
	memory_passthrough_handler  m_io_tap;
	emu_timer                  *m_reset_timer;

	int     m_switch16;
	int     m_hold;
	int     m_ramdis;
	int     m_a20;
	uint8_t m_ctrl;
	uint8_t m_rtc_latch;
	int     m_rtc_int;
	int     m_scl;
	int     m_sda;
	int     m_bus_cycles;   // CPU clocks per cycle on the DMV bus
};

// device type definition
DECLARE_DEVICE_TYPE(DMV_K386, dmv_k386_device)

#endif // MAME_BUS_DMV_K386_H

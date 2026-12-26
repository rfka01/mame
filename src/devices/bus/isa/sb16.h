// license:BSD-3-Clause
// copyright-holders:Carl

#ifndef MAME_BUS_ISA_SB16_H
#define MAME_BUS_ISA_SB16_H

#pragma once

#include "isa.h"
#include "isapnp.h"
#include "bus/pc_joy/pc_joy.h"
#include "machine/input_merger.h"
#include "sound/ct1741.h"
#include "sound/ct1745.h"
#include "sound/dac.h"
#include "sound/ymopl.h"

//*********************************************************************
//   TYPE DEFINITIONS
//*********************************************************************

// ====================> sb16_device

class sb16_lle_device : public device_t, public device_isa16_card_interface
{
public:
	// construction/destruction
	sb16_lle_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock);

protected:
	sb16_lle_device(const machine_config &mconfig, device_type type, const char *tag, device_t *owner, uint32_t clock);

	// device-level overrides
	virtual void device_start() override ATTR_COLD;
	virtual void device_reset() override ATTR_COLD;

	// optional information overrides
	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD;

	uint8_t dack_r(int line) override;
	void dack_w(int line, uint8_t data) override;
	uint16_t dack16_r(int line) override;
	void dack16_w(int line, uint16_t data) override;

	virtual void remap(int space_id, offs_t start, offs_t end) override;

	// interrupt and DMA lines on the bus
	virtual void card_irq_w(int state);
	virtual void card_drq8_w(int state);
	virtual void card_drq16_w(int state);

	enum
	{
		IRQS_IRQ8,
		IRQS_IRQ16,
		IRQS_IRQ_MIDI
	};

	uint8_t mpu401_r(offs_t offset);
	void mpu401_w(offs_t offset, uint8_t data);

	void host_io(address_map &map) ATTR_COLD;

	required_device<ymf262_device> m_opl3;
	required_device<ct1741_dsp_device> m_dsp;
	required_device<ct1745_mixer_device> m_mixer;
	required_device<dac_16bit_r2r_device> m_ldac;
	required_device<dac_16bit_r2r_device> m_rdac;
	required_device<input_merger_device> m_irqs;
	required_device<pc_joy_device> m_joy;

	// internal state
	uint8_t m_mpu_byte;
	uint8_t m_irq_sel, m_dma_sel;
};

// ====================> sb16_pnp_device

class sb16_pnp_device : public sb16_lle_device, public device_isapnp_card_interface
{
public:
	sb16_pnp_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock);

protected:
	virtual void device_start() override ATTR_COLD;
	virtual void device_reset() override ATTR_COLD;
	virtual void device_reset_after_children() override ATTR_COLD;

	virtual const tiny_rom_entry *device_rom_region() const override ATTR_COLD;

	virtual void remap(int space_id, offs_t start, offs_t end) override;

	virtual void card_irq_w(int state) override;
	virtual void card_drq8_w(int state) override;
	virtual void card_drq16_w(int state) override;

	virtual u8 pnp_rom_r(offs_t offset) override;
	virtual u8 pnp_ld_write(u8 ld, u8 reg, u8 data) override;
	virtual void pnp_ld_changed(u8 ld) override;

private:
	enum : u8
	{
		LD_AUDIO,
		LD_RESERVED1,
		LD_RESERVED2,
		LD_GAME,
		LD_COUNT
	};

	void install_audio();
	void install_game();

	required_region_ptr<u8> m_pnp_rom;

	// what is currently installed, 0 or -1 = nothing
	u16 m_sb_base, m_mpu_base, m_opl_base, m_game_base;
	s8 m_irq, m_dma8, m_dma16;
	u8 m_irq_state, m_drq8_state, m_drq16_state;
};

// device type definition

DECLARE_DEVICE_TYPE(ISA16_SB16, sb16_lle_device)
DECLARE_DEVICE_TYPE(ISA16_SB16_PNP, sb16_pnp_device)

#endif // MAME_BUS_ISA_SB16_H

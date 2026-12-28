// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    Adaptec AIC-300 Dual-Port Buffer Controller

***************************************************************************/

#ifndef MAME_MACHINE_AIC300_H
#define MAME_MACHINE_AIC300_H

#pragma once


class aic300_device : public device_t
{
public:
	aic300_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock);

	// buffer memory
	auto ram_in_callback() { return m_ram_in_cb.bind(); }
	auto ram_out_callback() { return m_ram_out_cb.bind(); }

	// host bus
	auto host_in_callback() { return m_host_in_cb.bind(); }     // BIE
	auto host_out_callback() { return m_host_out_cb.bind(); }   // LO
	auto boe_callback() { return m_boe_cb.bind(); }
	auto breq_callback() { return m_breq_cb.bind(); }
	auto bsy_callback() { return m_bsy_cb.bind(); }
	auto sel_callback() { return m_sel_cb.bind(); }
	auto et_callback() { return m_et_cb.bind(); }               // enable target
	auto ei_callback() { return m_ei_cb.bind(); }               // enable initiator

	void back_w(int state);
	void bsy_w(int state) { m_bsy_in = state; }
	void sel_w(int state) { m_sel_in = state; }

	// RST pin, 0 resets the chip
	void rst_w(int state);

	// port A, to the disk controller
	u8 porta_r();
	void porta_w(u8 data);

	// registers 50h-5Fh and 70h
	u8 read(offs_t offset);
	void write(offs_t offset, u8 data);

protected:
	virtual void device_start() override ATTR_COLD;
	virtual void device_reset() override ATTR_COLD;

private:
	enum : u8
	{
		HOST_ARBITRATION    = 0x01,
		HOST_BIE            = 0x04,
		HOST_BOE            = 0x08,
		HOST_SEL_IN         = 0x10,
		HOST_BSY_IN         = 0x20,
		HOST_SEL_OUT        = 0x40,
		HOST_BSY_OUT        = 0x80
	};

	enum : u8
	{
		DMA_WRITE_LATCH     = 0x04,
		DMA_READ_LATCH      = 0x08,
		DMA_ROP             = 0x10,
		DMA_DONE            = 0x20,
		DMA_EI              = 0x40,
		DMA_ET              = 0x80
	};

	enum : u8 { DMA_IDLE = 0, DMA_REQUEST, DMA_WAIT_ACK, DMA_WAIT_RELEASE };

	devcb_read8 m_ram_in_cb;
	devcb_write8 m_ram_out_cb;
	devcb_read8 m_host_in_cb;
	devcb_write8 m_host_out_cb;
	devcb_write_line m_boe_cb;
	devcb_write_line m_breq_cb;
	devcb_write_line m_bsy_cb;
	devcb_write_line m_sel_cb;
	devcb_write_line m_et_cb;
	devcb_write_line m_ei_cb;

	emu_timer *m_dma_timer;

	u8 m_host_control;
	u8 m_dma_control;
	u8 m_size;
	bool m_reset;
	bool m_done;
	u8 m_dma_state;
	u16 m_rap;
	u16 m_wap;
	u16 m_stop;
	int m_back;
	int m_bsy_in;
	int m_sel_in;

	bool rop() const { return m_dma_control & DMA_ROP; }
	u16 mask() const { return (u16(m_size) << 8) | 0xff; }
	bool dma_enabled() const { return !m_done && (m_dma_control & (rop() ? DMA_READ_LATCH : DMA_WRITE_LATCH)); }

	TIMER_CALLBACK_MEMBER(dma_step);

	void host_control_w(u8 data);
	void dma_control_w(u8 data);
	void check_dma();
	void next_dma();
	void clear();
};


DECLARE_DEVICE_TYPE(AIC300, aic300_device)

#endif // MAME_MACHINE_AIC300_H

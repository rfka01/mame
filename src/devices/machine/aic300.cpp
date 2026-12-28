// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    Adaptec AIC-300 Dual-Port Buffer Controller

    Address generator for a sector buffer of up to 64K.  Port A is the disk
    controller (AIC-010), port B the host bus with a REQ/ACK handshake.

    Reference: Adaptec, AIC-300F Dual-Port Buffer Controller

    Registers
    50      R/W host data bus
    51      R/W host data bus, high byte (16-bit applications, not emulated)
    52      R/W host interface control
    53      R/W DMA control
    54      W   buffer size
    59      W   reset, any write clears the pointers
    5A/5B   R/W read address pointer
    5C/5D   R/W write address pointer
    5E/5F   R/W stop pointer
    70      R/W buffer memory

    The byte at the stop pointer is transferred, then DMA DONE is set.

    TODO:
    - arbitration
    - priority of port A over port B

***************************************************************************/

#include "emu.h"
#include "aic300.h"

#define LOG_REGS    (1U << 1)
#define LOG_DMA     (1U << 2)

#define VERBOSE (0)
#include "logmacro.h"


DEFINE_DEVICE_TYPE(AIC300, aic300_device, "aic300", "Adaptec AIC-300 Dual-Port Buffer Controller")


aic300_device::aic300_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock)
	: device_t(mconfig, AIC300, tag, owner, clock)
	, m_ram_in_cb(*this, 0xff)
	, m_ram_out_cb(*this)
	, m_host_in_cb(*this, 0xff)
	, m_host_out_cb(*this)
	, m_boe_cb(*this)
	, m_breq_cb(*this)
	, m_bsy_cb(*this)
	, m_sel_cb(*this)
	, m_et_cb(*this)
	, m_ei_cb(*this)
	, m_dma_timer(nullptr)
	, m_back(0)
	, m_bsy_in(0)
	, m_sel_in(0)
{
}

void aic300_device::device_start()
{
	m_dma_timer = timer_alloc(FUNC(aic300_device::dma_step), this);

	m_host_control = 0;
	m_dma_control = 0;
	m_dma_state = DMA_IDLE;

	save_item(NAME(m_host_control));
	save_item(NAME(m_dma_control));
	save_item(NAME(m_size));
	save_item(NAME(m_reset));
	save_item(NAME(m_done));
	save_item(NAME(m_dma_state));
	save_item(NAME(m_rap));
	save_item(NAME(m_wap));
	save_item(NAME(m_stop));
	save_item(NAME(m_back));
	save_item(NAME(m_bsy_in));
	save_item(NAME(m_sel_in));

	clear();
}

void aic300_device::device_reset()
{
	rst_w(0);
	rst_w(1);
}

void aic300_device::rst_w(int state)
{
	if (!state)
		clear();
}

void aic300_device::clear()
{
	m_reset = true;
	m_size = 0;
	m_rap = m_wap = m_stop = 0;
	m_done = false;
	host_control_w(0);
	dma_control_w(0);
}


//**************************************************************************
//  PORT A
//**************************************************************************

u8 aic300_device::porta_r()
{
	if (rop())
		logerror("port A read request in read operation mode\n");

	u8 const data = m_ram_in_cb(m_rap & mask());
	m_rap++;
	return data;
}

void aic300_device::porta_w(u8 data)
{
	if (!rop())
		logerror("port A write request in write operation mode\n");

	m_ram_out_cb(m_wap & mask(), data);
	m_wap++;
}


//**************************************************************************
//  PORT B
//**************************************************************************

void aic300_device::check_dma()
{
	if (m_dma_state == DMA_IDLE && dma_enabled())
		next_dma();
}

void aic300_device::next_dma()
{
	m_dma_state = DMA_REQUEST;
	m_dma_timer->adjust(clocks_to_attotime(1));
}

TIMER_CALLBACK_MEMBER(aic300_device::dma_step)
{
	switch (m_dma_state)
	{
	case DMA_REQUEST:
		if (!dma_enabled())
		{
			m_dma_state = DMA_IDLE;
			break;
		}
		if (rop())
		{
			m_host_out_cb(m_ram_in_cb(m_rap & mask()));
			m_boe_cb(1);
		}
		m_dma_state = DMA_WAIT_ACK;
		m_breq_cb(1);
		if (m_back)
			back_w(1);
		break;

	case DMA_WAIT_ACK:
		{
			u16 &pointer = rop() ? m_rap : m_wap;
			if (!rop())
				m_ram_out_cb(m_wap & mask(), m_host_in_cb());
			LOGMASKED(LOG_DMA, "DMA %s %04x = %02x, stop %04x\n", rop() ? "read" : "write", pointer & mask(), m_ram_in_cb(pointer & mask()), m_stop & mask());
			if (!((pointer ^ m_stop) & mask()))
				m_done = true;
			pointer++;

			m_dma_state = DMA_WAIT_RELEASE;
			m_breq_cb(0);
			if (!m_back)
				back_w(0);
		}
		break;

	case DMA_WAIT_RELEASE:
		if (!(m_host_control & HOST_BOE))
			m_boe_cb(0);
		m_dma_state = DMA_IDLE;
		check_dma();
		break;
	}
}

void aic300_device::back_w(int state)
{
	m_back = state;
	if ((m_dma_state == DMA_WAIT_ACK && state) || (m_dma_state == DMA_WAIT_RELEASE && !state))
		m_dma_timer->adjust(clocks_to_attotime(1));
}


//**************************************************************************
//  REGISTERS
//**************************************************************************

void aic300_device::host_control_w(u8 data)
{
	u8 const changed = data ^ m_host_control;
	m_host_control = data;
	if (data & HOST_ARBITRATION)
		logerror("arbitration is not emulated\n");
	if (changed & HOST_BOE)
		m_boe_cb((data & HOST_BOE) ? 1 : 0);
	if (changed & HOST_SEL_OUT)
		m_sel_cb((data & HOST_SEL_OUT) ? 1 : 0);
	if (changed & HOST_BSY_OUT)
		m_bsy_cb((data & HOST_BSY_OUT) ? 1 : 0);
}

void aic300_device::dma_control_w(u8 data)
{
	u8 const changed = data ^ m_dma_control;
	m_dma_control = data;
	if (changed & DMA_ET)
		m_et_cb((data & DMA_ET) ? 1 : 0);
	if (changed & DMA_EI)
		m_ei_cb((data & DMA_EI) ? 1 : 0);

	// a request that has not been acknowledged is withdrawn
	if (m_dma_state != DMA_IDLE && !(data & (DMA_READ_LATCH | DMA_WRITE_LATCH)))
	{
		m_dma_timer->adjust(attotime::never);
		m_dma_state = DMA_IDLE;
		m_breq_cb(0);
		if (!(m_host_control & HOST_BOE))
			m_boe_cb(0);
	}
	check_dma();
}

u8 aic300_device::read(offs_t offset)
{
	switch (offset & 0xff)
	{
	case 0x50:
		return m_host_in_cb();

	case 0x52:
		return (m_host_control & ~(HOST_SEL_IN | HOST_BSY_IN)) | (m_sel_in ? HOST_SEL_IN : 0) | (m_bsy_in ? HOST_BSY_IN : 0);

	case 0x53:
		// done when both REQ and ACK are inactive
		return (m_dma_control & ~DMA_DONE) | ((m_done && m_dma_state == DMA_IDLE) ? DMA_DONE : 0);

	case 0x5a: return m_rap & 0xff;
	case 0x5b: return m_rap >> 8;
	case 0x5c: return m_wap & 0xff;
	case 0x5d: return m_wap >> 8;
	case 0x5e: return m_stop & 0xff;
	case 0x5f: return m_stop >> 8;

	case 0x70:
		return m_ram_in_cb((rop() ? m_wap : m_rap) & mask());
	}

	if (!machine().side_effects_disabled())
		LOGMASKED(LOG_REGS, "%s: read from register %02x\n", machine().describe_context(), offset);
	return 0xff;
}

void aic300_device::write(offs_t offset, u8 data)
{
	offset &= 0xff;
	LOGMASKED(LOG_REGS, "%s: register %02x = %02x\n", machine().describe_context(), offset, data);

	if (offset == 0x59)
	{
		m_reset = BIT(data, 0);
		m_rap = m_wap = m_stop = 0;
		m_done = false;
		if (m_reset)
			clear();
		return;
	}

	if (offset == 0x50)
	{
		m_host_out_cb(data);
		return;
	}
	if (offset == 0x70)
	{
		m_ram_out_cb((rop() ? m_wap : m_rap) & mask(), data);
		return;
	}
	if (m_reset)
		return;

	switch (offset)
	{
	case 0x52: host_control_w(data); break;
	case 0x53: dma_control_w(data); break;
	case 0x54: m_size = data; break;
	case 0x5a: m_rap = (m_rap & 0xff00) | data; break;
	case 0x5b: m_rap = (m_rap & 0x00ff) | (data << 8); break;
	case 0x5c: m_wap = (m_wap & 0xff00) | data; break;
	case 0x5d: m_wap = (m_wap & 0x00ff) | (data << 8); break;
	case 0x5e: m_stop = (m_stop & 0xff00) | data; break;
	case 0x5f:
		m_stop = (m_stop & 0x00ff) | (data << 8);
		m_done = false;
		check_dma();
		break;
	}
}

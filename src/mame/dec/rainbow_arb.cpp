// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    Shared memory arbiter of the DEC Rainbow 100

    A 6308 PROM (256 x 8, 23-090B1) and two 74LS175 decide who gets the
    shared memory: 8088, Z80, refresh or the bundle option (DMA).  They are
    clocked by the 8088 clock.

    PROM inputs                         PROM outputs
    A0  BDL REQ L                       D0  lock out the Z80
    A1  DO RFSH H                       D1  bundle option acknowledge
    A2  SHMUX88 ENB H                   D2  do refresh
    A3  PRECHARGE H                     D3  shared memory cycle of the 8088
    A4  non-shared cycle of the 8088    D4  precharge
    A5  BDL ACK L                       D5  non-shared cycle of the 8088
    A6  always 1                        D6  refresh done
    A7  RFSH REQ H                      D7  not used

    D3 and D5 have open collector outputs and are pulled down unless the 8088
    starts a bus cycle: D3 is only high for the shared memory, D5 for
    everything else.

    - A refresh is requested every 64 clocks.  It has priority and delays all
      bus cycles of the 8088, even those to the ROM.
    - The Z80 is not part of the state machine.  It takes the memory as soon
      as nobody else uses or requests it (a latch of two gates), which clears
      the second 74LS175 until the end of its memory request.  An opcode fetch
      always has one more wait state, that one is added by the driver.
    - Without contention the 8088 has no wait states.
    - The 8088 requests the memory with ALE, some time after the clock edge that
      ends its last cycle.  So a waiting Z80 gets the memory between two cycles
      of the 8088 ("the Z80A wins all ties", PC100 System Module Specification).

    Sources: PC100-A schematic MP01491, sheet 2 (PC-100 clock); redrawn
    schematic of the PC100-B (https://github.com/bsdimp/rainbow100,
    datasheets/motherboard.pdf), sheets 7, 8 and 11; EK-RB100-TM.

    The processors do not run at the same time in the emulation, one is always
    up to a time slice ahead of the other.  If a processor turns out to have
    used the memory when the other one had it already, it gets the missing wait
    states with its next bus cycle.

    TODO:
    - the length of the DMA request (6 clocks) is that of a single transfer of
      an 8237 with normal timing

***************************************************************************/

#include "emu.h"
#include "rainbow_arb.h"

#include <algorithm>


DEFINE_DEVICE_TYPE(RAINBOW_ARBITER, rainbow_arbiter_device, "rainbow_arbiter", "DEC Rainbow 100 Shared Memory Arbiter")


void rainbow_arbiter_device::history::push(u64 s, u64 e)
{
	if (!empty() && end[(write - 1) % HISTORY] == s)
	{
		end[(write - 1) % HISTORY] = e;
		return;
	}
	if (write - read == HISTORY)
		read++;
	start[write % HISTORY] = s;
	end[write % HISTORY] = e;
	write++;
}


rainbow_arbiter_device::rainbow_arbiter_device(machine_config const &mconfig, char const *tag, device_t *owner, u32 clock)
	: device_t(mconfig, RAINBOW_ARBITER, tag, owner, clock)
	, m_prom(*this, finder_base::DUMMY_TAG)
{
}

void rainbow_arbiter_device::device_start()
{
	m_edge = 0;
	m_mux_enable = false;
	m_nonshared = false;
	m_precharge = false;
	m_do_refresh = false;
	m_refresh_done = false;
	m_refresh_request = false;
	m_bundle_ack = false;
	m_z80_locked = false;
	m_i8088_free = 0;
	m_bundle_start = 0;
	m_bundle_end = 0;
	m_shared_busy = history();
	m_z80_busy = history();
	m_z80_owner = false;
	m_z80_owner_end = 0;
	m_z80_blocked = false;
	m_i8088_debt = 0;
	m_z80_debt = 0;

	save_item(NAME(m_edge));
	save_item(NAME(m_mux_enable));
	save_item(NAME(m_nonshared));
	save_item(NAME(m_precharge));
	save_item(NAME(m_do_refresh));
	save_item(NAME(m_refresh_done));
	save_item(NAME(m_refresh_request));
	save_item(NAME(m_bundle_ack));
	save_item(NAME(m_z80_locked));
	save_item(NAME(m_i8088_free));
	save_item(NAME(m_bundle_start));
	save_item(NAME(m_bundle_end));
	save_item(NAME(m_shared_busy.start));
	save_item(NAME(m_shared_busy.end));
	save_item(NAME(m_shared_busy.write));
	save_item(NAME(m_shared_busy.read));
	save_item(NAME(m_z80_busy.start));
	save_item(NAME(m_z80_busy.end));
	save_item(NAME(m_z80_busy.write));
	save_item(NAME(m_z80_busy.read));
	save_item(NAME(m_z80_owner));
	save_item(NAME(m_z80_owner_end));
	save_item(NAME(m_z80_blocked));
	save_item(NAME(m_i8088_debt));
	save_item(NAME(m_z80_debt));
}

u8 rainbow_arbiter_device::prom_output(bool request, bool shared) const
{
	u64 const now = (m_edge + 1) * I8088_CLOCK;
	bool const bundle_request = now > m_bundle_start && now <= m_bundle_end;
	u8 data = m_prom[(bundle_request ? 0x00 : 0x01)
			| (m_do_refresh ? 0x02 : 0x00)
			| (m_mux_enable ? 0x04 : 0x00)
			| (m_precharge ? 0x08 : 0x00)
			| (m_nonshared ? 0x10 : 0x00)
			| (m_bundle_ack ? 0x00 : 0x20)
			| 0x40
			| (m_refresh_request ? 0x80 : 0x00)];

	if (!request || !shared)
		data &= ~0x08;
	if (!request || BIT(data, 3))
		data &= ~0x20;
	return data;
}

// one clock of the state machine
void rainbow_arbiter_device::step(bool request, bool shared, bool t1)
{
	u8 const data = prom_output(request, shared);
	u64 const begin = m_edge * I8088_CLOCK;
	m_edge++;
	u64 const end = m_edge * I8088_CLOCK;

	bool const lock = BIT(data, 0) || BIT(data, 3);
	bool const busy = m_z80_locked || lock;

	// ALE starts the request some time after the clock edge, a waiting Z80 is faster
	u64 const busy_begin = (t1 && !m_z80_locked && !BIT(data, 0)) ? (begin + ALE_DELAY) : begin;

	// has the Z80 taken the memory?
	while (true)
	{
		if (m_z80_owner)
		{
			if (m_z80_owner_end >= end)
				break;
			m_z80_owner = false;
		}
		while (!m_z80_busy.empty() && m_z80_busy.first_end() <= begin)
		{
			m_z80_busy.read++;
			m_z80_blocked = false;
		}
		if (m_z80_busy.empty() || m_z80_busy.first_start() >= end)
			break;
		if (busy && (busy_begin == begin || m_z80_busy.first_start() > busy_begin))
		{
			m_z80_blocked = true;
			break;
		}

		m_z80_owner = true;
		m_z80_owner_end = m_z80_busy.first_end();
		if (m_z80_blocked)
		{
			int const wait = (begin - m_z80_busy.first_start() + Z80_CLOCK - 1) / Z80_CLOCK;
			m_z80_debt += wait;
			m_z80_owner_end += wait * Z80_CLOCK;
			m_z80_blocked = false;
		}
		m_z80_busy.read++;
	}

	if (busy && !m_z80_owner)
		m_shared_busy.push(busy_begin, end);

	m_nonshared = BIT(data, 5);
	m_precharge = BIT(data, 4);
	m_refresh_done = BIT(data, 6);
	m_mux_enable = !m_z80_owner && BIT(data, 3);
	m_do_refresh = !m_z80_owner && BIT(data, 2);
	m_bundle_ack = !m_z80_owner && BIT(data, 1);
	m_z80_locked = !m_z80_owner && lock;

	if (m_refresh_done)
		m_refresh_request = false;
	else if (!(m_edge % REFRESH_CLOCKS))
		m_refresh_request = true;
}

// the 8088 does not use the bus until this clock edge
void rainbow_arbiter_device::advance(u64 edge)
{
	while (m_edge < edge)
	{
		bool const idle = !(m_mux_enable || m_nonshared || m_precharge || m_do_refresh || m_refresh_done || m_refresh_request || m_bundle_ack || m_z80_locked);
		if (idle && m_edge * I8088_CLOCK >= m_bundle_end)
		{
			// nothing happens before the next refresh request
			u64 const refresh = (m_edge / REFRESH_CLOCKS + 1) * REFRESH_CLOCKS;
			if (refresh > edge)
			{
				m_edge = edge;
				return;
			}
			m_edge = refresh - 1;
		}
		step(false, false, false);
	}
}

int rainbow_arbiter_device::i8088_cycle(attotime const &now, bool shared, int min_wait)
{
	// falling edge of the clock at the beginning of T1
	u64 const t1 = std::max<u64>((now.as_ticks(clock()) + I8088_CLOCK / 2) / I8088_CLOCK, m_i8088_free);
	advance(t1);

	int wait = -1;
	do
	{
		step(true, shared, wait < 0);
		wait++;
	}
	while (((!m_mux_enable && !m_nonshared) || wait < min_wait) && wait < 10000);

	// the request is active for the whole cycle of the memory
	step(true, shared, false);
	step(true, shared, false);
	m_i8088_free = t1 + 4 + wait;

	wait += m_i8088_debt;
	m_i8088_debt = 0;
	return wait;
}

int rainbow_arbiter_device::z80_cycle(attotime const &now, bool m1)
{
	u64 const t1 = (now.as_ticks(clock()) + Z80_CLOCK / 2) / Z80_CLOCK * Z80_CLOCK;
	u64 const t2 = t1 + Z80_CLOCK;

	// MREQ becomes active in the middle of T1, wait until the memory is free
	u64 start = t1 + Z80_CLOCK / 2;
	while (!m_shared_busy.empty() && m_shared_busy.first_end() <= start)
		m_shared_busy.read++;
	if (!m_shared_busy.empty() && m_shared_busy.first_start() <= start)
	{
		start = m_shared_busy.first_end();
		m_shared_busy.read++;
	}

	// the 8088 is not that far yet, look for the other users
	if (start >= m_edge * I8088_CLOCK)
	{
		if (start >= m_bundle_start && start < m_bundle_end)
			start = m_bundle_end;
		u64 const edge = start / I8088_CLOCK;
		if (edge % REFRESH_CLOCKS < 3)
			start = (edge - edge % REFRESH_CLOCKS + 3) * I8088_CLOCK;
	}

	// the cycle continues with the next rising edge of the clock
	u64 const cycle = std::max(t2, (start + Z80_CLOCK - 1) / Z80_CLOCK * Z80_CLOCK);
	u64 const end = cycle + (m1 ? (2 * Z80_CLOCK) : (Z80_CLOCK + Z80_CLOCK / 2));
	m_z80_busy.push(start, end);

	// the 8088 started too early
	if (!m_shared_busy.empty() && m_shared_busy.first_start() < end)
		m_i8088_debt += (end - m_shared_busy.first_start() + I8088_CLOCK - 1) / I8088_CLOCK;

	int const wait = (cycle - t2) / Z80_CLOCK + m_z80_debt;
	m_z80_debt = 0;
	return wait;
}

void rainbow_arbiter_device::bundle_cycle(attotime const &now)
{
	u64 const start = std::max(now.as_ticks(clock()), m_edge * I8088_CLOCK);
	if (start > m_bundle_end)
		m_bundle_start = start;
	m_bundle_end = std::max(start, m_bundle_end) + 6 * I8088_CLOCK;
}

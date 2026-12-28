// license:BSD-3-Clause
// copyright-holders:rfka01
#ifndef MAME_DEC_RAINBOW_ARB_H
#define MAME_DEC_RAINBOW_ARB_H

#pragma once


// Shared memory arbiter of the DEC Rainbow 100
class rainbow_arbiter_device : public device_t
{
public:
	template <typename T>
	rainbow_arbiter_device(machine_config const &mconfig, char const *tag, device_t *owner, u32 clock, T &&prom)
		: rainbow_arbiter_device(mconfig, tag, owner, clock)
	{
		m_prom.set_tag(std::forward<T>(prom));
	}
	rainbow_arbiter_device(machine_config const &mconfig, char const *tag, device_t *owner, u32 clock);

	// a bus cycle starts now, the result is the number of wait states;
	// min_wait are those that the addressed device needs
	int i8088_cycle(attotime const &now, bool shared, int min_wait = 0);
	int z80_cycle(attotime const &now, bool m1);

	// a DMA transfer of the bundle option
	void bundle_cycle(attotime const &now);

protected:
	virtual void device_start() override ATTR_COLD;

private:
	// all times are in periods of the master clock
	static constexpr u32 I8088_CLOCK = 5;
	static constexpr u32 Z80_CLOCK = 6;
	static constexpr u32 REFRESH_CLOCKS = 64;
	static constexpr u32 ALE_DELAY = 2;
	static constexpr u32 HISTORY = 256;

	// periods in which the shared memory was in use, in the order of their start
	struct history
	{
		u64 start[HISTORY];
		u64 end[HISTORY];
		u32 write;
		u32 read;

		bool empty() const { return read == write; }
		u64 first_start() const { return start[read % HISTORY]; }
		u64 first_end() const { return end[read % HISTORY]; }
		void push(u64 s, u64 e);
	};

	u8 prom_output(bool request, bool shared) const;
	void step(bool request, bool shared, bool t1);
	void advance(u64 edge);

	required_region_ptr<u8> m_prom;

	// state of the arbiter after the clock edge m_edge
	u64 m_edge;
	bool m_mux_enable;      // SHMUX88 ENB: the 8088 has the shared memory
	bool m_nonshared;       // NONSHRCYC: the 8088 has its own memory
	bool m_precharge;
	bool m_do_refresh;
	bool m_refresh_done;
	bool m_refresh_request;
	bool m_bundle_ack;
	bool m_z80_locked;      // ZARB: the Z80 has to wait

	u64 m_i8088_free;       // first clock edge after the last bus cycle of the 8088
	u64 m_bundle_start;
	u64 m_bundle_end;

	history m_shared_busy;  // shared memory used by the 8088, the refresh or the bundle option
	history m_z80_busy;     // shared memory used by the Z80
	bool m_z80_owner;
	u64 m_z80_owner_end;
	bool m_z80_blocked;

	// wait states found out too late, because the processors do not run at the same time
	int m_i8088_debt;
	int m_z80_debt;
};

DECLARE_DEVICE_TYPE(RAINBOW_ARBITER, rainbow_arbiter_device)

#endif // MAME_DEC_RAINBOW_ARB_H

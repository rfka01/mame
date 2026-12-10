// license:BSD-3-Clause
// copyright-holders:rfka01
/*
 * nld_wincomp.cpp
 *
 *  Window comparator with sub-step edge interpolation.
 *
 *  Q is low while L <= S <= H, otherwise high (open-collector wired-OR
 *  comparator pair such as one uA711 with both outputs tied).
 *
 *  Analog inputs are only evaluated at solver time steps. With a coarse
 *  fixed step (e.g. 1 us) a comparator would quantise all edges to the
 *  step grid. This device interpolates the input linearly between the last
 *  two steps, computes the crossing times and emits the edges DELAY after
 *  the interpolated crossing. DELAY must be at least one solver step; all
 *  edges are therefore late by exactly DELAY, but correctly spaced.
 *  Pulses shorter than one step (window crossed within a step) are kept.
 *
 *  Use for video comparators driven by slow analog ramps where the
 *  analog part may run at a low solver frequency.
 */

#include "nl_base.h"

#include <array>

namespace netlist::devices {

	NETLIB_OBJECT(wincomp)
	{
		static constexpr const std::size_t QSIZE = 16;

		NETLIB_CONSTRUCTOR(wincomp)
		, m_S(*this, "S", NETLIB_DELEGATE(input))
		, m_L(*this, "L", NETLIB_DELEGATE(input))
		, m_H(*this, "H", NETLIB_DELEGATE(input))
		, m_Q(*this, "Q")
		, m_TQ(*this, "TQ")
		, m_TFB(*this, "TFB", NETLIB_DELEGATE(timer))
		, m_DELAY(*this, "DELAY", nlconst::magic(1e-6))
		, m_t0(*this, "m_t0", 0)
		, m_a0(*this, "m_a0", nlconst::zero())
		, m_b0(*this, "m_b0", nlconst::zero())
		, m_state(*this, "m_state", 0)
		, m_out(*this, "m_out", 1)
		, m_armed(*this, "m_armed", 0)
		, m_qt(*this, "m_qt", 0)
		, m_qv(*this, "m_qv", 0)
		, m_qr(*this, "m_qr", 0)
		, m_qw(*this, "m_qw", 0)
		, m_supply(*this)
		{
			connect("TFB", "TQ");
		}

	private:
		NETLIB_RESETI()
		{
			m_t0 = 0;
			m_a0 = nlconst::zero();
			m_b0 = nlconst::zero();
			m_state = 0;
			m_out = 1;
			m_armed = 0;
			m_qr = 0;
			m_qw = 0;
			m_Q.initial(1);
			m_TQ.initial(0);
		}

		static bool inside(nl_fptype a, nl_fptype b) noexcept
		{
			return a >= nlconst::zero() && b >= nlconst::zero();
		}

		void enqueue(netlist_time t, netlist_sig_t v) noexcept
		{
			if (m_qw - m_qr >= QSIZE)
				return; // overflow: drop (should not happen)
			m_qt[m_qw % QSIZE] = t.as_raw();
			m_qv[m_qw % QSIZE] = static_cast<std::uint8_t>(v);
			m_qw = m_qw + 1;
		}

		void arm() noexcept
		{
			if (m_armed || m_qr == m_qw)
				return;
			const netlist_time now(exec().time());
			const netlist_time te(netlist_time::from_raw(m_qt[m_qr % QSIZE]));
			const netlist_time d(te > now ? te - now : netlist_time::quantum());
			m_armed = 1;
			m_TQ.push(m_TFB() ^ 1, d);
		}

		NETLIB_HANDLERI(input)
		{
			const netlist_time t1(exec().time());
			const nl_fptype s(m_S());
			const nl_fptype a1(s - m_L());
			const nl_fptype b1(m_H() - s);
			const netlist_time t0(netlist_time::from_raw(m_t0));
			const nl_fptype dly(m_DELAY());

			if (t1 > t0 && m_t0 != 0)
			{
				const nl_fptype a0(m_a0);
				const nl_fptype b0(m_b0);
				// crossing fractions within (0,1]
				std::array<nl_fptype, 2> f{};
				std::size_t n = 0;
				if ((a0 >= nlconst::zero()) != (a1 >= nlconst::zero()))
					f[n++] = a0 / (a0 - a1);
				if ((b0 >= nlconst::zero()) != (b1 >= nlconst::zero()))
					f[n++] = b0 / (b0 - b1);
				if (n == 2 && f[1] < f[0])
					std::swap(f[0], f[1]);
				const nl_fptype dt((t1 - t0).as_fp<nl_fptype>());
				int st = m_state;
				for (std::size_t i = 0; i < n; i++)
				{
					const nl_fptype fn = (i + 1 < n) ? f[i + 1] : nlconst::one();
					const nl_fptype fm = (f[i] + fn) * nlconst::half();
					const int ns = inside(a0 + (a1 - a0) * fm, b0 + (b1 - b0) * fm) ? 1 : 0;
					if (ns != st)
					{
						st = ns;
						enqueue(t0 + netlist_time::from_fp(f[i] * dt + dly), ns ? 0 : 1);
					}
				}
				m_state = st;
			}
			else
			{
				// same time step (several inputs changed) or first call
				const int ns = inside(a1, b1) ? 1 : 0;
				if (ns != m_state)
				{
					m_state = ns;
					enqueue(t1 + netlist_time::from_fp(dly), ns ? 0 : 1);
				}
			}
			m_t0 = t1.as_raw();
			m_a0 = a1;
			m_b0 = b1;
			arm();
		}

		NETLIB_HANDLERI(timer)
		{
			m_armed = 0;
			const netlist_time now(exec().time());
			netlist_sig_t v = m_out;
			while (m_qr != m_qw && netlist_time::from_raw(m_qt[m_qr % QSIZE]) <= now)
			{
				v = m_qv[m_qr % QSIZE];
				m_qr = m_qr + 1;
			}
			if (v != m_out)
			{
				m_out = v;
				m_Q.push(v, netlist_time::quantum());
			}
			arm();
		}

		analog_input_t m_S;
		analog_input_t m_L;
		analog_input_t m_H;
		logic_output_t m_Q;
		logic_output_t m_TQ;
		logic_input_t m_TFB;
		param_fp_t m_DELAY;

		state_var<netlist_time::internal_type> m_t0;
		state_var<nl_fptype> m_a0;
		state_var<nl_fptype> m_b0;
		state_var<int> m_state;
		state_var<netlist_sig_t> m_out;
		state_var<int> m_armed;
		state_container<std::array<netlist_time::internal_type, QSIZE>> m_qt;
		state_container<std::array<std::uint8_t, QSIZE>> m_qv;
		state_var<std::size_t> m_qr;
		state_var<std::size_t> m_qw;
		NETLIB_NAME(power_pins) m_supply;
	};

	NETLIB_DEVICE_IMPL(wincomp, "WINCOMP", "")

} // namespace netlist::devices

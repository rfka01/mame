// license:BSD-3-Clause
// copyright-holders:rfka01
/*********************************************************************

    upd7210.cpp

    NEC uPD7210 Intelligent GPIB Controller

    Reference: NEC Electronics, uPD7210 Intelligent GPIB Controller
    data sheet (pages 6-153 to 6-164).

    Interface functions: SH1, AH1, T5/TE5, L3/LE3, SR1, RL1, PP1/PP2,
    DC1, DT1, C1-C5.  The state machines follow IEEE 488-1978; their
    structure is taken from the TMS9914 emulation (machine/tms9914.cpp).

    Unlike the TMS9914, the acceptor handshake of the uPD7210 stays
    active while the chip itself is controller in charge: it takes part
    in the handshake of its own commands and reacts to them, so a
    controller can address itself with its own MTA/MLA and sees DEC
    after sending DCL.  NCR's K804 diagnostic (V1K804, "PHASE:7
    REN:DEC:EOI") depends on that.

    Remote parallel poll configuration (PPC followed by PPE/PPD, PPU)
    is done by the chip; the result lands in the parallel poll register,
    which the CPU can also write for local configuration.

    Not emulated:
    - T/R1-T/R3 transceiver control outputs and the TRIG pulse
    - the data sheet timing of the state change prohibit times beyond
      T1 (2 us, 500 ns in high speed mode) and T6 (2 us)

**********************************************************************/

#include "emu.h"
#include "upd7210.h"

#define LOG_REG   (1U << 1)
#define LOG_BUS   (1U << 2)

//#define VERBOSE (LOG_GENERAL | LOG_REG | LOG_BUS)
#include "logmacro.h"

#define LOGREG(...)  LOGMASKED(LOG_REG, __VA_ARGS__)
#define LOGBUS(...)  LOGMASKED(LOG_BUS, __VA_ARGS__)


namespace {

// read registers
enum : unsigned { R_DIR = 0, R_ISR1, R_ISR2, R_SPSR, R_ADSR, R_CPTR, R_ADR0, R_ADR1 };
// write registers
enum : unsigned { W_CDOR = 0, W_IMR1, W_IMR2, W_SPMR, W_ADMR, W_AUXMR, W_ADR, W_EOSR };

// interrupt status/mask 1
constexpr unsigned ISR1_DI  = 0;
constexpr unsigned ISR1_DO  = 1;
constexpr unsigned ISR1_ERR = 2;
constexpr unsigned ISR1_DEC = 3;
constexpr unsigned ISR1_END = 4;
constexpr unsigned ISR1_DET = 5;
constexpr unsigned ISR1_APT = 6;
constexpr unsigned ISR1_CPT = 7;

// interrupt status 2 (mask 2 uses bits 4/5 for DMAI/DMAO)
constexpr unsigned ISR2_ADSC = 0;
constexpr unsigned ISR2_REMC = 1;
constexpr unsigned ISR2_LOKC = 2;
constexpr unsigned ISR2_CO   = 3;
constexpr unsigned ISR2_REM  = 4;
constexpr unsigned ISR2_LOK  = 5;
constexpr unsigned ISR2_SRQI = 6;
constexpr unsigned ISR2_INT  = 7;
constexpr uint8_t ISR2_INT_BITS = 0x4f;
constexpr unsigned IMR2_DMAI = 4;
constexpr unsigned IMR2_DMAO = 5;

// address status
constexpr unsigned ADSR_MJMN = 0;
constexpr unsigned ADSR_TA   = 1;
constexpr unsigned ADSR_LA   = 2;
constexpr unsigned ADSR_TPAS = 3;
constexpr unsigned ADSR_LPAS = 4;
constexpr unsigned ADSR_SPMS = 5;
constexpr unsigned ADSR_NATN = 6;
constexpr unsigned ADSR_CIC  = 7;
constexpr uint8_t ADSR_CHANGE_BITS = (1 << ADSR_TA) | (1 << ADSR_LA) | (1 << ADSR_CIC);

// address registers
constexpr unsigned ADR_DL  = 5;
constexpr unsigned ADR_DT  = 6;
constexpr unsigned ADR_ARS = 7;

// auxiliary registers
constexpr unsigned AUXRA_REOS = 2;
constexpr unsigned AUXRA_XEOS = 3;
constexpr unsigned AUXRA_BIN  = 4;
constexpr unsigned AUXRB_CPTE  = 0;
constexpr unsigned AUXRB_SPEOI = 1;
constexpr unsigned AUXRB_TRI   = 2;
constexpr unsigned AUXRB_INV   = 3;
constexpr unsigned AUXRB_ISS   = 4;
constexpr unsigned AUXRE_DCAS  = 0;
constexpr unsigned AUXRE_DTAS  = 1;
constexpr unsigned PPR_S = 3;
constexpr unsigned PPR_U = 4;

// interface commands
constexpr uint8_t IFC_GTL = 0x01;
constexpr uint8_t IFC_SDC = 0x04;
constexpr uint8_t IFC_PPC = 0x05;
constexpr uint8_t IFC_GET = 0x08;
constexpr uint8_t IFC_TCT = 0x09;
constexpr uint8_t IFC_LLO = 0x11;
constexpr uint8_t IFC_DCL = 0x14;
constexpr uint8_t IFC_PPU = 0x15;
constexpr uint8_t IFC_SPE = 0x18;
constexpr uint8_t IFC_SPD = 0x19;
constexpr uint8_t IFC_UNL = 0x3f;
constexpr uint8_t IFC_UNT = 0x5f;

} // anonymous namespace


DEFINE_DEVICE_TYPE(UPD7210, upd7210_device, "upd7210", "NEC uPD7210 GPIB Controller")

upd7210_device::upd7210_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock)
	: device_t(mconfig, UPD7210, tag, owner, clock)
	, m_dio_read_func(*this, 0xff)
	, m_dio_write_func(*this)
	, m_signal_wr_fns(*this)
	, m_int_write_func(*this)
	, m_drq_write_func(*this)
	, m_sh_timer(nullptr)
	, m_ah_timer(nullptr)
	, m_c_timer(nullptr)
{
}

void upd7210_device::device_start()
{
	m_sh_timer = timer_alloc(FUNC(upd7210_device::fsm_tick), this);
	m_ah_timer = timer_alloc(FUNC(upd7210_device::fsm_tick), this);
	m_c_timer = timer_alloc(FUNC(upd7210_device::fsm_tick), this);

	m_dio = 0;
	std::fill(std::begin(m_signals), std::end(m_signals), false);
	std::fill(std::begin(m_ext_signals), std::end(m_ext_signals), false);
	m_in_fsm = false;
	m_ext_state_change = false;
	m_int_line = -1;
	m_drq_line = -1;
	m_adr[0] = m_adr[1] = 0;
	m_eosr = 0;
	m_dir = 0;
	m_cdor = 0;
	m_cptr = 0;

	save_item(NAME(m_dio));
	save_item(NAME(m_signals));
	save_item(NAME(m_ext_signals));
	save_item(NAME(m_ext_state_change));
	save_item(NAME(m_int_line));
	save_item(NAME(m_drq_line));
	save_item(NAME(m_dir));
	save_item(NAME(m_cdor));
	save_item(NAME(m_isr1));
	save_item(NAME(m_isr2));
	save_item(NAME(m_imr1));
	save_item(NAME(m_imr2));
	save_item(NAME(m_spmr));
	save_item(NAME(m_admr));
	save_item(NAME(m_adr));
	save_item(NAME(m_eosr));
	save_item(NAME(m_cptr));
	save_item(NAME(m_ppr));
	save_item(NAME(m_auxra));
	save_item(NAME(m_auxrb));
	save_item(NAME(m_auxre));
	save_item(NAME(m_icr));
	save_item(NAME(m_eoi_flag));
	save_item(NAME(m_mjmn));
	save_item(NAME(m_adsr_prev));
	save_item(NAME(m_pon));
	save_item(NAME(m_rsc));
	save_item(NAME(m_sic));
	save_item(NAME(m_sre));
	save_item(NAME(m_gts));
	save_item(NAME(m_tcs));
	save_item(NAME(m_tcse));
	save_item(NAME(m_epp));
	save_item(NAME(m_seoi));
	save_item(NAME(m_ltn));
	save_item(NAME(m_lcm));
	save_item(NAME(m_rpp_ist));
	save_item(NAME(m_pend));
	save_item(NAME(m_dir_full));
	save_item(NAME(m_cdor_full));
	save_item(NAME(m_cdor_eoi));
	save_item(NAME(m_hold_rrfd));
	save_item(NAME(m_tct_sent));
	save_item(NAME(m_high_speed));
	save_item(NAME(m_ah_state));
	save_item(NAME(m_ah_anhs));
	save_item(NAME(m_ah_adhs));
	save_item(NAME(m_sh_state));
	save_item(NAME(m_t_state));
	save_item(NAME(m_t_tpas));
	save_item(NAME(m_t_spms));
	save_item(NAME(m_l_state));
	save_item(NAME(m_l_lpas));
	save_item(NAME(m_pacs));
	save_item(NAME(m_sr_state));
	save_item(NAME(m_rl_state));
	save_item(NAME(m_pp_ppas));
	save_item(NAME(m_c_state));
	save_item(NAME(m_sec_pending));
}

void upd7210_device::device_reset()
{
	chip_reset();
}

// RESET pin and the crst auxiliary command: everything idle, the chip
// stays in the pon state until the CPU issues iepon
void upd7210_device::chip_reset()
{
	m_pon = true;
	m_rsc = true;
	m_sic = false;
	m_sre = false;
	m_gts = false;
	m_tcs = false;
	m_tcse = false;
	m_epp = false;
	m_seoi = false;
	m_ltn = false;
	m_lcm = false;
	m_rpp_ist = false;
	m_pend = false;
	m_dir_full = false;
	m_cdor_full = false;
	m_cdor_eoi = false;
	m_hold_rrfd = false;
	m_tct_sent = false;
	m_high_speed = false;
	m_eoi_flag = false;
	m_mjmn = false;

	m_isr1 = 0;
	m_isr2 = 0;
	m_imr1 = 0;
	m_imr2 = 0;
	m_spmr = 0;
	m_admr = 0;     // TRM0 = TRM1 = 0 after reset
	m_ppr = 0;
	m_auxra = 0;
	m_auxrb = 0;
	m_auxre = 0;
	m_icr = 8;

	m_ah_state = AH_AIDS;
	m_ah_anhs = false;
	m_ah_adhs = false;
	m_sh_state = SH_SIDS;
	m_t_state = T_TIDS;
	m_t_tpas = false;
	m_t_spms = false;
	m_l_state = L_LIDS;
	m_l_lpas = false;
	m_pacs = false;
	m_sr_state = SR_NPRS;
	m_rl_state = RL_LOCS;
	m_pp_ppas = false;
	m_c_state = C_CIDS;
	m_sec_pending = 0;

	m_sh_timer->reset();
	m_ah_timer->reset();
	m_c_timer->reset();

	m_adsr_prev = adsr();
	set_signal(SIG_IFC, false);
	set_signal(SIG_REN, false);
	update_fsm();
	update_int();
}

TIMER_CALLBACK_MEMBER(upd7210_device::fsm_tick)
{
	update_fsm();
}


//**************************************************************************
//  GPIB lines
//**************************************************************************

void upd7210_device::set_ext_signal(signal_t signal, int state)
{
	bool const asserted = !state;
	if (m_ext_signals[signal] != asserted)
	{
		m_ext_signals[signal] = asserted;
		if (m_in_fsm)
			m_ext_state_change = true;
		else
			update_fsm();
	}
}

void upd7210_device::srq_w(int state)
{
	bool const prev = get_signal(SIG_SRQ);
	set_ext_signal(SIG_SRQ, state);
	if (!prev && get_signal(SIG_SRQ) && cic() && !m_pon)
		set_isr2(ISR2_SRQI);
}

void upd7210_device::set_signal(signal_t signal, bool state)
{
	if (m_signals[signal] != state)
	{
		m_signals[signal] = state;
		m_signal_wr_fns[signal](state ? 0 : 1);
	}
}

void upd7210_device::set_dio(uint8_t data)
{
	if (data != m_dio)
	{
		m_dio = data;
		m_dio_write_func(~data);
	}
}

bool upd7210_device::ist() const
{
	if (BIT(m_auxrb, AUXRB_ISS))
		return m_sr_state == SR_SRQS;
	return m_rpp_ist;
}

attotime upd7210_device::t1() const
{
	if (BIT(m_auxrb, AUXRB_TRI) && m_high_speed)
		return attotime::from_nsec(500);
	return attotime::from_usec(2);
}

uint8_t upd7210_device::adsr() const
{
	uint8_t res = 0;
	if (m_mjmn)
		res |= 1 << ADSR_MJMN;
	if (m_t_state != T_TIDS)
		res |= 1 << ADSR_TA;
	if (m_l_state != L_LIDS)
		res |= 1 << ADSR_LA;
	if (m_t_tpas)
		res |= 1 << ADSR_TPAS;
	if (m_l_lpas)
		res |= 1 << ADSR_LPAS;
	if (m_t_spms)
		res |= 1 << ADSR_SPMS;
	if (!get_signal(SIG_ATN))
		res |= 1 << ADSR_NATN;
	if (cic())
		res |= 1 << ADSR_CIC;
	return res;
}


//**************************************************************************
//  CPU interface
//**************************************************************************

uint8_t upd7210_device::read(offs_t offset)
{
	uint8_t res = 0;

	switch (offset & 7)
	{
	case R_DIR:
		res = dack_r();
		break;

	case R_ISR1:
		res = m_isr1;
		if (!machine().side_effects_disabled())
		{
			m_isr1 = 0;
			update_int();
		}
		break;

	case R_ISR2:
		res = m_isr2 & ISR2_INT_BITS;
		if (m_rl_state == RL_REMS || m_rl_state == RL_RWLS)
			res |= 1 << ISR2_REM;
		if (m_rl_state == RL_RWLS || m_rl_state == RL_LWLS)
			res |= 1 << ISR2_LOK;
		if (m_int_line >= 0 && (m_int_line ^ BIT(m_auxrb, AUXRB_INV)))
			res |= 1 << ISR2_INT;
		if (!machine().side_effects_disabled())
		{
			m_isr2 = 0;
			update_int();
		}
		break;

	case R_SPSR:
		res = (m_spmr & 0xbf) | (m_pend ? 0x40 : 0);
		break;

	case R_ADSR:
		res = adsr();
		break;

	case R_CPTR:
		res = m_cptr;
		break;

	case R_ADR0:
		res = m_adr[0] & 0x7f;
		break;

	case R_ADR1:
		res = (m_adr[1] & 0x7f) | (m_eoi_flag ? 0x80 : 0);
		break;
	}

	if (!machine().side_effects_disabled())
		LOGREG("%s: R%u = %02x\n", machine().describe_context(), offset & 7, res);
	return res;
}

void upd7210_device::write(offs_t offset, uint8_t data)
{
	LOGREG("%s: W%u = %02x\n", machine().describe_context(), offset & 7, data);

	switch (offset & 7)
	{
	case W_CDOR:
		dack_w(data);
		break;

	case W_IMR1:
		m_imr1 = data;
		update_int();
		break;

	case W_IMR2:
		m_imr2 = data & 0x7f;
		update_int();
		break;

	case W_SPMR:
		m_spmr = data;
		if (BIT(data, 6))
			m_pend = true;
		update_fsm();
		break;

	case W_ADMR:
		{
			uint8_t const old = m_admr;
			m_admr = data;
			if (BIT(old, 7) && !ton())
				m_t_state = T_TIDS;
			if (BIT(old, 6) && !lon() && !m_ltn)
				m_l_state = L_LIDS;
			update_fsm();
		}
		break;

	case W_AUXMR:
		switch (data >> 5)
		{
		case 0: aux_cmd(data & 0x1f); break;
		case 1: m_icr = data & 0x0f; break;
		case 3: m_ppr = data & 0x1f; break;
		case 4: m_auxra = data & 0x1f; break;
		case 5: m_auxrb = data & 0x1f; update_int(); break;
		case 6: m_auxre = data & 0x03; break;
		default: break;
		}
		break;

	case W_ADR:
		m_adr[BIT(data, ADR_ARS)] = data & 0x7f;
		break;

	case W_EOSR:
		m_eosr = data;
		break;
	}
}

uint8_t upd7210_device::dack_r()
{
	uint8_t const res = m_dir;
	if (!machine().side_effects_disabled())
	{
		m_dir_full = false;
		m_isr1 &= ~(1 << ISR1_DI);
		if (m_ah_anhs && !m_hold_rrfd)
			m_ah_anhs = false;
		update_int();
		update_fsm();
	}
	return res;
}

void upd7210_device::dack_w(uint8_t data)
{
	m_cdor = data;
	m_cdor_full = true;

	uint8_t const mask = BIT(m_auxra, AUXRA_BIN) ? 0xff : 0x7f;
	m_cdor_eoi = m_seoi || (BIT(m_auxra, AUXRA_XEOS) && ((data ^ m_eosr) & mask) == 0);
	m_seoi = false;

	m_isr1 &= ~(1 << ISR1_DO);
	m_isr2 &= ~(1 << ISR2_CO);
	update_int();
	update_fsm();
}

void upd7210_device::aux_cmd(uint8_t cmd)
{
	switch (cmd)
	{
	case 0x00:  // iepon
		m_pon = false;
		break;

	case 0x02:  // crst
		chip_reset();
		return;

	case 0x03:  // rrfd
		m_ah_anhs = false;
		m_hold_rrfd = false;
		break;

	case 0x04:  // trig
		LOG("trig\n");
		break;

	case 0x05:  // rtl
		if (m_rl_state == RL_REMS)
			rem_change(RL_LOCS);
		break;

	case 0x06:  // seoi
		m_seoi = true;
		break;

	case 0x07:  // nvld: release DAC holdoff, secondary address not valid
		m_ah_adhs = false;
		if (m_sec_pending == 2 && m_t_state != T_TIDS && !ton())
			m_t_state = T_TIDS;
		m_sec_pending = 0;
		break;

	case 0x0f:  // vld: release DAC holdoff, secondary address valid
		m_ah_adhs = false;
		if (m_sec_pending == 1)
			do_laf(m_mjmn);
		else if (m_sec_pending == 2)
			do_taf(m_mjmn);
		m_sec_pending = 0;
		break;

	case 0x01:  // cppf
	case 0x09:  // sppf
		m_rpp_ist = BIT(cmd, 3);
		break;

	case 0x10:  // gts
		if (m_c_state == C_CACS)
			m_gts = true;
		break;

	case 0x11:  // tca
		if (m_c_state == C_CSBS)
		{
			m_c_state = C_CSHS;
			m_c_timer->adjust(attotime::from_usec(1));
		}
		break;

	case 0x12:  // tcs
		if (m_c_state == C_CSBS)
			m_c_state = C_CWAS;
		break;

	case 0x1a:  // tcse
		m_tcse = true;
		break;

	case 0x13:  // ltn
		m_ltn = true;
		break;

	case 0x1b:  // ltnc
		m_ltn = true;
		m_lcm = true;
		break;

	case 0x1c:  // lun
		m_ltn = false;
		m_lcm = false;
		if (!lon())
			m_l_state = L_LIDS;
		break;

	case 0x1d:  // epp
		if (m_c_state == C_CACS)
			m_epp = true;
		break;

	case 0x14:  // dsc
		m_rsc = false;
		m_sic = false;
		m_sre = false;
		set_signal(SIG_IFC, false);
		set_signal(SIG_REN, false);
		break;

	case 0x16:  // cifc
	case 0x1e:  // sifc
		if (m_rsc)
		{
			m_sic = BIT(cmd, 3);
			set_signal(SIG_IFC, m_sic);
			if (m_sic && !m_pon && m_c_state == C_CIDS)
			{
				m_c_state = C_CADS;
				m_ext_state_change = true;
			}
		}
		break;

	case 0x17:  // cren
	case 0x1f:  // sren
		if (m_rsc)
		{
			m_sre = BIT(cmd, 3);
			set_signal(SIG_REN, m_sre);
		}
		break;

	default:
		LOG("unknown auxiliary command %02x\n", cmd);
		break;
	}

	update_fsm();
}


//**************************************************************************
//  interrupts and DMA
//**************************************************************************

void upd7210_device::set_isr1(unsigned bit)
{
	m_isr1 |= 1 << bit;
	update_int();
}

void upd7210_device::set_isr2(unsigned bit)
{
	m_isr2 |= 1 << bit;
	update_int();
}

void upd7210_device::update_int()
{
	bool const active = (m_isr1 & m_imr1) || (m_isr2 & m_imr2 & ISR2_INT_BITS);
	int const pin = active ^ BIT(m_auxrb, AUXRB_INV);
	if (pin != m_int_line)
	{
		m_int_line = pin;
		m_int_write_func(pin);
	}

	bool const drq =
			(BIT(m_imr2, IMR2_DMAO) && m_t_state == T_TACS && m_sh_state == SH_SGNS && !m_cdor_full) ||
			(BIT(m_imr2, IMR2_DMAI) && m_dir_full);
	if (int(drq) != m_drq_line)
	{
		m_drq_line = drq;
		m_drq_write_func(drq);
	}
}

void upd7210_device::update_adsr_change()
{
	uint8_t const now = adsr();
	if ((now ^ m_adsr_prev) & ADSR_CHANGE_BITS)
		m_isr2 |= 1 << ISR2_ADSC;
	m_adsr_prev = now;
}

void upd7210_device::rem_change(int new_state)
{
	auto const rem = [] (int s) { return s == RL_REMS || s == RL_RWLS; };
	auto const lok = [] (int s) { return s == RL_RWLS || s == RL_LWLS; };
	if (rem(new_state) != rem(m_rl_state))
		m_isr2 |= 1 << ISR2_REMC;
	if (lok(new_state) != lok(m_rl_state))
		m_isr2 |= 1 << ISR2_LOKC;
	m_rl_state = new_state;
	update_int();
}


//**************************************************************************
//  received messages
//**************************************************************************

// returns 0 for the major, 1 for the minor primary address, -1 for no match
int upd7210_device::match_primary(uint8_t cmd, bool talk)
{
	unsigned const disable = talk ? ADR_DT : ADR_DL;
	uint8_t const addr = cmd & 0x1f;

	switch (addr_mode())
	{
	case 1:     // major and minor primary addresses
	case 3:     // major and minor primary addresses, secondary via CPU
		if (!BIT(m_adr[0], disable) && (m_adr[0] & 0x1f) == addr)
			return 0;
		if (!BIT(m_adr[1], disable) && (m_adr[1] & 0x1f) == addr)
			return 1;
		break;

	case 2:     // primary in ADR0, secondary in ADR1
		if (!BIT(m_adr[0], disable) && (m_adr[0] & 0x1f) == addr)
			return 0;
		break;
	}
	return -1;
}

// L3/LE3: addressed to listen; T5/TE5 "unaddress if MLA" drops the talker
void upd7210_device::do_laf(bool minor)
{
	m_mjmn = minor;
	if (m_l_state == L_LIDS)
	{
		m_l_state = L_LADS;
		m_ext_state_change = true;
	}
	if (m_t_state != T_TIDS && !ton())
	{
		m_t_state = T_TIDS;
		m_ext_state_change = true;
	}
	if (m_rl_state == RL_LWLS)
		rem_change(RL_RWLS);
	else if (m_rl_state == RL_LOCS && get_signal(SIG_REN))
		rem_change(RL_REMS);
}

// addressed to talk; L3 "unaddress if MTA" drops the listener
void upd7210_device::do_taf(bool minor)
{
	m_mjmn = minor;
	if (m_t_state == T_TIDS)
	{
		m_t_state = T_TADS;
		m_ext_state_change = true;
	}
	if (m_l_state != L_LIDS && !lon() && !m_ltn)
	{
		m_l_state = L_LIDS;
		m_ext_state_change = true;
	}
}

void upd7210_device::if_cmd_received(uint8_t cmd)
{
	cmd &= 0x7f;
	LOGBUS("%s: command %02x\n", machine().time().as_string(), cmd);

	bool const listener = m_l_state != L_LIDS;
	bool undefined = false;
	bool holdoff = false;

	if ((cmd & 0x60) != 0x60)
	{
		// primary command group: secondary address states end
		m_l_lpas = false;
		m_t_tpas = false;
		if (cmd != IFC_PPC)
			m_pacs = false;
	}

	switch (cmd)
	{
	case IFC_GTL:
		if (listener)
		{
			if (m_rl_state == RL_REMS)
				rem_change(RL_LOCS);
			else if (m_rl_state == RL_RWLS)
				rem_change(RL_LWLS);
		}
		break;

	case IFC_SDC:
	case IFC_DCL:
		if (cmd == IFC_DCL || listener)
		{
			m_isr1 |= 1 << ISR1_DEC;
			holdoff = BIT(m_auxre, AUXRE_DCAS);
		}
		break;

	case IFC_PPC:
		if (listener)
			m_pacs = true;
		break;

	case IFC_GET:
		if (listener)
		{
			m_isr1 |= 1 << ISR1_DET;
			holdoff = BIT(m_auxre, AUXRE_DTAS);
		}
		break;

	case IFC_TCT:
		if (m_t_state == T_TADS && !cic())
		{
			m_c_state = C_CADS;
			m_ext_state_change = true;
		}
		else if (cic())
			m_tct_sent = true;
		break;

	case IFC_LLO:
		if (m_rl_state == RL_LOCS && get_signal(SIG_REN))
			rem_change(RL_LWLS);
		else if (m_rl_state == RL_REMS)
			rem_change(RL_RWLS);
		break;

	case IFC_PPU:
		m_ppr |= 1 << PPR_U;
		break;

	case IFC_SPE:
		m_t_spms = true;
		break;

	case IFC_SPD:
		m_t_spms = false;
		break;

	case IFC_UNL:
		if (m_l_state != L_LIDS && !lon() && !m_ltn)
		{
			m_l_state = L_LIDS;
			m_ext_state_change = true;
		}
		break;

	case IFC_UNT:
		if (m_t_state != T_TIDS && !ton())
		{
			m_t_state = T_TIDS;
			m_ext_state_change = true;
		}
		break;

	default:
		switch (cmd & 0x60)
		{
		case 0x00:  // addressed and universal command groups
			if ((cmd & 0x10) || listener)
				undefined = true;
			break;

		case 0x20:  // listen addresses
			{
				int const m = match_primary(cmd, false);
				if (m >= 0)
				{
					if (addr_mode() == 1)
						do_laf(m);
					else
					{
						m_l_lpas = true;
						m_mjmn = m;
					}
				}
			}
			break;

		case 0x40:  // talk addresses
			{
				int const m = match_primary(cmd, true);
				if (m >= 0)
				{
					if (addr_mode() == 1)
						do_taf(m);
					else
					{
						m_t_tpas = true;
						m_mjmn = m;
					}
				}
				else if (m_t_state != T_TIDS && !ton() && addr_mode() == 1)
				{
					// OTA
					m_t_state = T_TIDS;
					m_ext_state_change = true;
				}
			}
			break;

		case 0x60:  // secondary command group
			if (m_pacs)
			{
				if (cmd < 0x70)
					m_ppr = cmd & 0x0f;             // PPE
				else
					m_ppr |= 1 << PPR_U;            // PPD
			}
			else if (addr_mode() == 2 && (m_l_lpas || m_t_tpas))
			{
				bool const msa = (cmd & 0x1f) == (m_adr[1] & 0x1f);
				if (m_l_lpas && msa && !BIT(m_adr[1], ADR_DL))
					do_laf(false);
				if (m_t_tpas)
				{
					if (msa && !BIT(m_adr[1], ADR_DT))
						do_taf(false);
					else if (m_t_state != T_TIDS && !ton())
					{
						// OSA
						m_t_state = T_TIDS;
						m_ext_state_change = true;
					}
				}
			}
			else if (addr_mode() == 3 && (m_l_lpas || m_t_tpas))
			{
				m_cptr = cmd;
				m_sec_pending = m_l_lpas ? 1 : 2;
				m_isr1 |= 1 << ISR1_APT;
				holdoff = true;
			}
			else
				undefined = true;
			break;
		}
		break;
	}

	if (undefined && BIT(m_auxrb, AUXRB_CPTE))
	{
		m_cptr = cmd;
		m_isr1 |= 1 << ISR1_CPT;
		holdoff = true;
	}

	if (holdoff)
		m_ah_adhs = true;

	update_int();
}

void upd7210_device::dab_received(uint8_t dab, bool eoi)
{
	LOGBUS("%s: data %02x%s\n", machine().time().as_string(), dab, eoi ? " EOI" : "");

	uint8_t const mask = BIT(m_auxra, AUXRA_BIN) ? 0xff : 0x7f;
	bool const end = eoi || (BIT(m_auxra, AUXRA_REOS) && ((dab ^ m_eosr) & mask) == 0);
	unsigned const mode = m_lcm ? 3 : (m_auxra & 0x03);

	m_dir = dab;
	m_eoi_flag = eoi;
	m_dir_full = true;

	if (mode != 3)
	{
		m_isr1 |= 1 << ISR1_DI;
		m_ah_anhs = true;
		m_hold_rrfd = (mode == 1) || (mode == 2 && end);
	}
	else if (end)
	{
		m_ah_anhs = true;
		m_hold_rrfd = true;
	}

	if (end)
	{
		m_isr1 |= 1 << ISR1_END;
		if (m_tcse && m_c_state == C_CSBS)
		{
			m_tcse = false;
			m_c_state = C_CWAS;
			m_ext_state_change = true;
		}
	}

	update_int();
}


//**************************************************************************
//  interface function state machines
//**************************************************************************

void upd7210_device::update_fsm()
{
	if (m_in_fsm)
	{
		m_ext_state_change = true;
		return;
	}
	m_in_fsm = true;

	bool changed = true;
	while (changed)
	{
		changed = m_ext_state_change;
		m_ext_state_change = false;

		bool const atn = get_signal(SIG_ATN);
		int prev;

		// C function
		prev = m_c_state;
		if (m_pon || ifc_in())
		{
			m_c_state = C_CIDS;
			m_gts = m_epp = m_tcse = m_tct_sent = false;
			m_c_timer->reset();
		}
		else
		{
			switch (m_c_state)
			{
			case C_CIDS:
				break;

			case C_CADS:
				if (!atn && !m_sic)
					m_c_state = C_CACS;
				break;

			case C_CACS:
				if (m_epp)
				{
					m_c_state = C_CPWS;
					m_c_timer->adjust(attotime::from_usec(2));
				}
				else if (m_gts && !sh_active())
				{
					m_gts = false;
					m_sh_state = SH_SIDS;
					m_c_state = m_tct_sent && m_t_state == T_TIDS ? C_CIDS : C_CSBS;
					m_tct_sent = false;
				}
				break;

			case C_CSBS:
				break;

			case C_CWAS:
				if (m_ah_state == AH_ANRS || m_ah_state == AH_AIDS)
				{
					m_c_state = C_CSHS;
					m_c_timer->adjust(attotime::from_usec(1));
				}
				break;

			case C_CSHS:
				if (!m_c_timer->enabled())
				{
					m_c_state = C_CAWS;
					m_c_timer->adjust(attotime::from_usec(1));
				}
				break;

			case C_CAWS:
				if (!m_c_timer->enabled())
					m_c_state = C_CACS;
				break;

			case C_CPWS:
				if (!m_c_timer->enabled())
				{
					m_cptr = get_dio();
					m_epp = false;
					m_c_state = C_CAWS;
					m_c_timer->adjust(attotime::from_nsec(500));
					m_isr2 |= 1 << ISR2_CO;
				}
				break;
			}
		}
		if (m_c_state != prev)
			changed = true;

		// SH function
		prev = m_sh_state;
		bool const talker = m_t_state == T_TACS || m_t_state == T_SPAS;
		if (m_pon || (atn && m_c_state != C_CACS) || (!atn && !talker))
		{
			m_sh_state = SH_SIDS;
			m_sh_timer->reset();
		}
		else
		{
			switch (m_sh_state)
			{
			case SH_SIDS:
				m_sh_state = SH_SGNS;
				break;

			case SH_SGNS:
				if (m_cdor_full || m_t_state == T_SPAS)
				{
					m_sh_state = SH_SDYS;
					m_sh_timer->adjust(t1());
				}
				break;

			case SH_SDYS:
				if (!m_sh_timer->enabled() && !get_signal(SIG_NRFD))
				{
					if (!get_signal(SIG_NDAC))
						m_isr1 |= 1 << ISR1_ERR;    // nobody listening
					m_sh_state = SH_STRS;
				}
				break;

			case SH_STRS:
				if (!get_signal(SIG_NDAC))
				{
					m_sh_state = SH_SGNS;
					if (m_t_state != T_SPAS)
					{
						m_cdor_full = false;
						m_high_speed = !atn;
					}
				}
				break;
			}
		}
		if (m_sh_state != prev)
		{
			changed = true;
			if (m_sh_state == SH_SGNS && !m_cdor_full && m_t_state != T_SPAS)
			{
				if (m_c_state == C_CACS)
					m_isr2 |= 1 << ISR2_CO;
				else if (m_t_state == T_TACS)
					m_isr1 |= 1 << ISR1_DO;
			}
		}

		uint8_t dio = 0;
		bool eoi = false;
		if (sh_active())
		{
			if (m_t_state == T_SPAS)
			{
				dio = (m_spmr & 0xbf) | (m_sr_state == SR_APRS ? 0x40 : 0);
				eoi = BIT(m_auxrb, AUXRB_SPEOI);
			}
			else
			{
				dio = m_cdor;
				eoi = !atn && m_cdor_eoi;
			}
		}
		set_signal(SIG_DAV, m_sh_state == SH_STRS);

		// AH function: stays active for the chip's own commands
		prev = m_ah_state;
		if (m_pon || (!atn && m_l_state == L_LIDS))
		{
			m_ah_state = AH_AIDS;
			m_ah_timer->reset();
		}
		else
		{
			switch (m_ah_state)
			{
			case AH_AIDS:
				m_ah_state = AH_ANRS;
				break;

			case AH_ANRS:
				if (!get_signal(SIG_DAV) && (atn || !m_ah_anhs) && m_c_state != C_CWAS)
				{
					m_ah_state = AH_ACRS;
					m_ah_timer->adjust(attotime::from_nsec(200));
				}
				break;

			case AH_ACRS:
				if (!atn && m_ah_anhs)
					m_ah_state = AH_ANRS;
				else if (!m_ah_timer->enabled() && get_signal(SIG_DAV))
				{
					m_ah_state = AH_ACDS;
					if (atn)
						if_cmd_received(get_dio());
					else
						dab_received(get_dio(), get_signal(SIG_EOI));
				}
				break;

			case AH_ACDS:
				if (!m_ah_adhs || !atn)
					m_ah_state = AH_AWNS;
				break;

			case AH_AWNS:
				if (!get_signal(SIG_DAV))
					m_ah_state = AH_ANRS;
				break;
			}
		}
		if (m_ah_state != prev)
			changed = true;
		set_signal(SIG_NRFD, m_ah_state != AH_AIDS && m_ah_state != AH_ACRS);
		set_signal(SIG_NDAC, m_ah_state != AH_AIDS && m_ah_state != AH_AWNS);

		// T function
		prev = m_t_state;
		if (m_pon || ifc_in())
		{
			m_t_state = T_TIDS;
			m_t_tpas = false;
			m_t_spms = false;
		}
		else
		{
			switch (m_t_state)
			{
			case T_TIDS:
				if (ton())
					m_t_state = T_TADS;
				break;

			case T_TADS:
				if (!atn)
					m_t_state = m_t_spms ? T_SPAS : T_TACS;
				break;

			case T_TACS:
			case T_SPAS:
				if (atn)
					m_t_state = T_TADS;
				break;
			}
		}
		if (m_t_state != prev)
			changed = true;

		// L function
		prev = m_l_state;
		if (m_pon || ifc_in())
		{
			m_l_state = L_LIDS;
			m_l_lpas = false;
			m_pacs = false;
		}
		else
		{
			switch (m_l_state)
			{
			case L_LIDS:
				if (lon() || m_ltn)
					m_l_state = L_LADS;
				break;

			case L_LADS:
				if (!atn)
					m_l_state = L_LACS;
				break;

			case L_LACS:
				if (atn)
					m_l_state = L_LADS;
				break;
			}
		}
		if (m_l_state != prev)
			changed = true;

		// SR function
		prev = m_sr_state;
		bool const rsv = BIT(m_spmr, 6);
		if (m_pon)
			m_sr_state = SR_NPRS;
		else
		{
			switch (m_sr_state)
			{
			case SR_NPRS:
				if (rsv && m_t_state != T_SPAS)
					m_sr_state = SR_SRQS;
				break;

			case SR_SRQS:
				if (m_t_state == T_SPAS)
					m_sr_state = SR_APRS;
				else if (!rsv)
					m_sr_state = SR_NPRS;
				break;

			case SR_APRS:
				if (!rsv && m_t_state != T_SPAS)
					m_sr_state = SR_NPRS;
				break;
			}
		}
		if (m_sr_state != prev)
			changed = true;
		if (m_sr_state == SR_NPRS && !rsv)
			m_pend = false;
		set_signal(SIG_SRQ, m_sr_state == SR_SRQS);

		// RL function
		if (m_rl_state != RL_LOCS && (m_pon || !get_signal(SIG_REN)))
			rem_change(RL_LOCS);

		// PP function
		bool const ppas = !m_pon && atn && get_signal(SIG_EOI) && !cic();
		if (ppas != m_pp_ppas)
		{
			m_pp_ppas = ppas;
			changed = true;
		}
		if (m_pp_ppas && !BIT(m_ppr, PPR_U) && ist() == BIT(m_ppr, PPR_S))
			dio |= 1 << (m_ppr & 0x07);

		// C outputs
		set_signal(SIG_ATN, m_c_state == C_CACS || m_c_state == C_CAWS || m_c_state == C_CPWS);
		set_signal(SIG_EOI, eoi || m_c_state == C_CPWS);
		set_signal(SIG_IFC, m_sic);
		set_signal(SIG_REN, m_sre);
		set_dio(dio);
	}

	update_adsr_change();
	m_in_fsm = false;
	update_int();
}

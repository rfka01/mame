// license:BSD-3-Clause
// copyright-holders:rfka01
/*********************************************************************

    upd7210.h

    NEC uPD7210 Intelligent GPIB Controller

                            _____   _____
                  T/R1   1 |*    \_/     | 40  Vcc
                  T/R2   2 |             | 39  EOI/
                   CLK   3 |             | 38  NDAC/
                 RESET   4 |             | 37  NRFD/
                  T/R3   5 |             | 36  DAV/
                   DRQ   6 |             | 35  DIO8/
                 DACK/   7 |             | 34  DIO7/
                   CS/   8 |             | 33  DIO6/
                   RD/   9 |   uPD7210   | 32  DIO5/
                   WR/  10 |             | 31  DIO4/
                   INT  11 |             | 30  DIO3/
                    D0  12 |             | 29  DIO2/
                    D1  13 |             | 28  DIO1/
                    D2  14 |             | 27  SRQ/
                    D3  15 |             | 26  ATN/
                    D4  16 |             | 25  REN/
                    D5  17 |             | 24  IFC/
                    D6  18 |             | 23  RS2
                    D7  19 |             | 22  RS1
                   GND  20 |_____________| 21  RS0

**********************************************************************/

#ifndef MAME_MACHINE_UPD7210_H
#define MAME_MACHINE_UPD7210_H

#pragma once

class upd7210_device : public device_t
{
public:
	upd7210_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock);

	// GPIB side, same convention as ieee488.h: 0 = line asserted
	auto dio_read_cb() { return m_dio_read_func.bind(); }
	auto dio_write_cb() { return m_dio_write_func.bind(); }
	auto eoi_write_cb() { return m_signal_wr_fns[SIG_EOI].bind(); }
	auto dav_write_cb() { return m_signal_wr_fns[SIG_DAV].bind(); }
	auto nrfd_write_cb() { return m_signal_wr_fns[SIG_NRFD].bind(); }
	auto ndac_write_cb() { return m_signal_wr_fns[SIG_NDAC].bind(); }
	auto ifc_write_cb() { return m_signal_wr_fns[SIG_IFC].bind(); }
	auto srq_write_cb() { return m_signal_wr_fns[SIG_SRQ].bind(); }
	auto atn_write_cb() { return m_signal_wr_fns[SIG_ATN].bind(); }
	auto ren_write_cb() { return m_signal_wr_fns[SIG_REN].bind(); }

	void eoi_w(int state) { set_ext_signal(SIG_EOI, state); }
	void dav_w(int state) { set_ext_signal(SIG_DAV, state); }
	void nrfd_w(int state) { set_ext_signal(SIG_NRFD, state); }
	void ndac_w(int state) { set_ext_signal(SIG_NDAC, state); }
	void ifc_w(int state) { set_ext_signal(SIG_IFC, state); }
	void srq_w(int state);
	void atn_w(int state) { set_ext_signal(SIG_ATN, state); }
	void ren_w(int state) { set_ext_signal(SIG_REN, state); }

	// CPU side: INT pin (level as programmed by AUXRB B3), DRQ pin (active high)
	auto int_write_cb() { return m_int_write_func.bind(); }
	auto drq_write_cb() { return m_drq_write_func.bind(); }

	// CS/ with RD/ or WR/, RS0-RS2 = offset
	uint8_t read(offs_t offset);
	void write(offs_t offset, uint8_t data);

	// DACK/ with RD/ or WR/: data-in and byte-out registers
	uint8_t dack_r();
	void dack_w(uint8_t data);

protected:
	virtual void device_start() override ATTR_COLD;
	virtual void device_reset() override ATTR_COLD;

private:
	enum signal_t { SIG_EOI, SIG_DAV, SIG_NRFD, SIG_NDAC, SIG_IFC, SIG_SRQ, SIG_ATN, SIG_REN, SIG_COUNT };

	// interface function states (IEEE 488-1978)
	enum { AH_AIDS, AH_ANRS, AH_ACRS, AH_ACDS, AH_AWNS };
	enum { SH_SIDS, SH_SGNS, SH_SDYS, SH_STRS };
	enum { T_TIDS, T_TADS, T_TACS, T_SPAS };
	enum { L_LIDS, L_LADS, L_LACS };
	enum { SR_NPRS, SR_SRQS, SR_APRS };
	enum { RL_LOCS, RL_REMS, RL_RWLS, RL_LWLS };
	enum { C_CIDS, C_CADS, C_CACS, C_CSBS, C_CWAS, C_CSHS, C_CAWS, C_CPWS };

	devcb_read8 m_dio_read_func;
	devcb_write8 m_dio_write_func;
	devcb_write_line::array<SIG_COUNT> m_signal_wr_fns;
	devcb_write_line m_int_write_func;
	devcb_write_line m_drq_write_func;

	emu_timer *m_sh_timer;
	emu_timer *m_ah_timer;
	emu_timer *m_c_timer;

	// lines
	uint8_t m_dio;
	bool m_signals[SIG_COUNT];      // driven by this chip, true = asserted
	bool m_ext_signals[SIG_COUNT];  // seen on the bus, true = asserted
	bool m_in_fsm;
	bool m_ext_state_change;
	int m_int_line;
	int m_drq_line;

	// registers
	uint8_t m_dir;
	uint8_t m_cdor;
	uint8_t m_isr1;
	uint8_t m_isr2;                 // ADSC, REMC, LOKC, CO, SRQI
	uint8_t m_imr1;
	uint8_t m_imr2;
	uint8_t m_spmr;
	uint8_t m_admr;
	uint8_t m_adr[2];
	uint8_t m_eosr;
	uint8_t m_cptr;
	uint8_t m_ppr;
	uint8_t m_auxra;
	uint8_t m_auxrb;
	uint8_t m_auxre;
	uint8_t m_icr;
	bool m_eoi_flag;                // ADR1 bit 7: EOI came with the last byte
	bool m_mjmn;                    // ADSR bit 0: minor address matched
	uint8_t m_adsr_prev;

	// local messages and flags
	bool m_pon;
	bool m_rsc;                     // system controller
	bool m_sic;
	bool m_sre;
	bool m_gts;
	bool m_tcs;
	bool m_tcse;
	bool m_epp;
	bool m_seoi;
	bool m_ltn;
	bool m_lcm;                     // ltnc: listen in continuous mode
	bool m_rpp_ist;                 // parallel poll flag
	bool m_pend;
	bool m_dir_full;
	bool m_cdor_full;
	bool m_cdor_eoi;                // send the byte in CDOR with EOI
	bool m_hold_rrfd;               // RFD holdoff only released by rrfd
	bool m_tct_sent;
	bool m_high_speed;              // first byte gone, T1 may be shortened

	// interface functions
	int m_ah_state;
	bool m_ah_anhs;                 // RFD holdoff
	bool m_ah_adhs;                 // DAC holdoff
	int m_sh_state;
	int m_t_state;
	bool m_t_tpas;
	bool m_t_spms;
	int m_l_state;
	bool m_l_lpas;
	bool m_pacs;                    // parallel poll addressed to configure
	int m_sr_state;
	int m_rl_state;
	bool m_pp_ppas;
	int m_c_state;
	int m_sec_pending;              // 1 = listener, 2 = talker waiting for vld/nvld (mode 3)

	TIMER_CALLBACK_MEMBER(fsm_tick);

	void set_ext_signal(signal_t signal, int state);
	void set_signal(signal_t signal, bool state);
	bool get_signal(signal_t signal) const { return m_ext_signals[signal]; }
	bool ifc_in() const { return get_signal(SIG_IFC) && !m_sic; }
	uint8_t get_dio() { return ~m_dio_read_func(); }
	void set_dio(uint8_t data);

	void chip_reset();
	bool cic() const { return m_c_state != C_CIDS && m_c_state != C_CADS; }
	bool sh_active() const { return m_sh_state == SH_SDYS || m_sh_state == SH_STRS; }
	unsigned addr_mode() const { return m_admr & 0x03; }
	bool ton() const { return BIT(m_admr, 7); }
	bool lon() const { return BIT(m_admr, 6); }
	bool ist() const;
	attotime t1() const;

	void update_fsm();
	void update_int();
	void update_adsr_change();
	void set_isr1(unsigned bit);
	void set_isr2(unsigned bit);

	int match_primary(uint8_t cmd, bool talk);
	void do_laf(bool minor);
	void do_taf(bool minor);
	void if_cmd_received(uint8_t cmd);
	void dab_received(uint8_t dab, bool eoi);
	void aux_cmd(uint8_t data);
	void rem_change(int new_state);
	uint8_t adsr() const;
};

DECLARE_DEVICE_TYPE(UPD7210, upd7210_device)

#endif // MAME_MACHINE_UPD7210_H

// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    Intel 8088, cycle exact

    Runs the 8088 one clock at a time: the bus interface unit with its
    four byte prefetch queue and the execution unit, whose instructions
    take the clocks of the microcode routines behind them.

***************************************************************************/

#ifndef MAME_CPU_I86_I8088CX_H
#define MAME_CPU_I86_I8088CX_H

#pragma once

#include "cpu/i386/i386dasm.h"

#include <vector>


class i8088cx_device : public cpu_device, public i386_disassembler::config
{
public:
	enum
	{
		I8088CX_IP = 1, I8088CX_AX, I8088CX_CX, I8088CX_DX, I8088CX_BX, I8088CX_SP, I8088CX_BP, I8088CX_SI, I8088CX_DI,
		I8088CX_ES, I8088CX_CS, I8088CX_SS, I8088CX_DS, I8088CX_FLAGS, I8088CX_HALT
	};

	// bus state for one clock, as seen on the pins (for testing against recorded traces)
	enum : uint8_t { BS_PASV, BS_CODE, BS_MEMR, BS_MEMW, BS_IOR, BS_IOW, BS_INTA, BS_HALT };
	enum : uint8_t { TS_TI, TS_T1, TS_T2, TS_T3, TS_TW, TS_T4 };
	enum : uint8_t { QS_IDLE, QS_FIRST, QS_SUBSEQUENT, QS_FLUSH };
	struct cycle_state
	{
		uint32_t addr;
		uint8_t bus, tstate, qop, qbyte;
		bool ale;
		uint8_t ta, fetch_state, fetch_delay, q_len; // internal, for debugging
	};

	i8088cx_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock);

	// wait states the motherboard adds to every I/O bus cycle (one on the IBM PC/XT)
	void set_io_wait_states(int n) { m_io_wait_cfg = n; }

	// Logic on the motherboard that works with the bus clock, like the DMA arbitration of
	// the IBM PC/XT.  It is called on every clock with what it sees of the 8088 then:
	//   bits 0-2  the status lines S2-S0 (0 INTA, 1 IOR, 2 IOW, 3 HALT, 4 code, 5 MEMR,
	//             6 MEMW, 7 passive)
	//   bit 3     the bus cycle is in T3, Tw or T4
	//   bit 4     the READY of the addressed device is up from the next clock
	// and returns its DMA WAIT: while it is 1 the 8088's READY goes low (through the
	// 8284, one clock later).
	using bus_clock_delegate = delegate<int (uint8_t)>;
	void set_bus_clock(bus_clock_delegate cb) { m_bus_clock = cb; }
	enum : uint8_t { BCS_DATA_PHASE = 0x08, BCS_READY_NEXT = 0x10 };

	// clocks since the start of the machine, of the clock running now
	uint64_t bus_clocks() const { return m_clock; }

	// register access for tests: ax cx dx bx sp bp si di es cs ss ds, then ip and flags
	void test_setup(const uint16_t *regs, uint16_t ip, uint16_t flags, const uint8_t *queue, int queue_len);
	void test_step();          // one instruction (or one iteration of a repeated string instruction)
	void test_finish();        // what follows an instruction: interrupts or fetching the next opcode
	bool test_in_rep() const { return m_in_rep; }
	void test_get(uint16_t *regs, uint16_t &ip, uint16_t &flags) const;
	void set_trace(std::vector<cycle_state> *trace) { m_trace = trace; }

	// i386_disassembler::config
	virtual int get_mode() const override { return 16; }

protected:
	i8088cx_device(const machine_config &mconfig, device_type type, const char *tag, device_t *owner, uint32_t clock);

	virtual void device_start() override ATTR_COLD;
	virtual void device_reset() override ATTR_COLD;

	virtual uint32_t execute_min_cycles() const noexcept override { return 1; }
	virtual uint32_t execute_max_cycles() const noexcept override { return 400; }
	virtual bool execute_input_edge_triggered(int inputnum) const noexcept override { return inputnum == INPUT_LINE_NMI; }
	virtual void execute_run() override;
	virtual void execute_set_input(int inputnum, int state) override;

	virtual space_config_vector memory_space_config() const override;

	virtual void state_string_export(const device_state_entry &entry, std::string &str) const override;

	virtual std::unique_ptr<util::disasm_interface> create_disassembler() override;

	// memory and I/O; virtual so test harnesses can watch the bus
	virtual uint8_t bus_read(uint8_t status, uint32_t addr);
	virtual void bus_write(uint8_t status, uint32_t addr, uint8_t data);

private:
	enum { AX, CX, DX, BX, SP, BP, SI, DI, ES, CS, SS, DS };
	enum : uint8_t { T_I, T_1, T_2, T_3, T_W, T_4, T_INIT };
	enum : uint8_t { TA_R, TA_S, TA_0, TA_D, TA_A };
	enum : uint8_t { FS_NORMAL, FS_DELAYED, FS_PAUSED_FULL, FS_SUSPENDED, FS_HALTED };
	enum : uint8_t { BP_NONE, BP_EU_EARLY, BP_EU_LATE };
	enum : uint8_t { SEG_NONE = 0xff };

	struct operand
	{
		uint8_t type;   // OPR_xxx
		uint8_t reg;
	};

	struct decode_entry;
	static const decode_entry s_decode[352];

	address_space_config m_program_config;
	address_space_config m_io_config;
	memory_access<20, 0, 0, ENDIANNESS_LITTLE>::specific m_program;
	memory_access<16, 0, 0, ENDIANNESS_LITTLE>::specific m_io;

	// registers
	uint16_t m_r[12];
	uint16_t m_flags;
	uint16_t m_pc;          // prefetch address in CS
	int m_icount;

	// prefetch queue
	uint8_t m_queue[4];
	uint8_t m_q_len, m_q_back;
	bool m_preload_valid;
	uint8_t m_preload;

	// bus interface
	uint8_t m_t;            // T_xxx
	uint8_t m_ta;           // TA_xxx, address phase
	uint8_t m_bus_status;   // status driven on the pins, passive after T3
	uint8_t m_bus_latch;    // status of the current bus cycle
	uint8_t m_pl_status;    // bus cycle waiting for the address phase
	uint8_t m_bus_pending;
	uint8_t m_fetch_state;
	uint8_t m_fetch_delay;
	uint8_t m_bus_segment;
	bool m_pl_slot;
	bool m_final_transfer;
	uint8_t m_transfer_n;
	uint32_t m_address;
	uint16_t m_data;
	bool m_ale;
	int m_wait_states;      // memory wait states of the current bus cycle
	int m_io_wait;          // I/O wait states of the current bus cycle
	int m_io_wait_cfg;
	bool m_dma_wait, m_dma_wait_last;   // DMA WAIT from the motherboard, this clock and the last one
	bus_clock_delegate m_bus_clock;
	uint64_t m_clock;       // clocks since start
	uint8_t m_queue_op, m_last_queue_op;
	uint8_t m_queue_byte, m_last_queue_byte;

	// execution unit
	uint8_t m_opcode;
	uint8_t m_modrm;
	uint16_t m_disp;
	const decode_entry *m_inst;
	bool m_word;
	operand m_op1, m_op2;
	uint8_t m_seg_override;
	uint8_t m_rep_prefix;   // 0, 0xf2 or 0xf3
	uint16_t m_ea_opr;
	uint16_t m_last_ea;
	bool m_in_rep, m_rep_init;
	uint8_t m_rep_type;
	bool m_intr_pending;
	bool m_jumped;
	bool m_halted;
	bool m_interrupt_inhibit;
	uint8_t m_trap_enable_delay, m_trap_disable_delay;
	bool m_divide_error;
	uint16_t m_instr_ip;

	// pins
	bool m_intr;
	bool m_nmi, m_nmi_pending;

	std::vector<cycle_state> *m_trace;

	// clocking
	void cycle();
	void cycles(int n) { while (n--) cycle(); }

	// bus interface
	bool have_wait_states() const { return m_wait_states > 0 || m_io_wait > 0 || m_dma_wait; }
	bool q_has_room() const { return m_q_len <= 3; }
	bool q_at_policy_len() const { return m_q_len == 3; }
	void q_push(uint8_t data);
	uint8_t q_pop();
	void q_flush();
	void biu_make_fetch_decision();
	void biu_fetch_start();
	void biu_address_start(uint8_t status);
	void biu_bus_begin_fetch();
	void biu_do_bus_transfer();
	void biu_fetch_on_queue_read();
	void biu_fetch_next();
	void biu_fetch_suspend();
	void biu_queue_flush();
	void biu_bus_wait_finish();
	bool biu_bus_wait_delay();
	void biu_bus_wait_address();
	void biu_bus_wait_until_tx();
	void biu_bus_begin(uint8_t status, uint8_t seg, uint32_t addr, uint16_t data, bool word_op, bool first);
	void biu_halt();
	void biu_inta();
	uint8_t biu_read_u8(uint8_t seg, uint16_t offset);
	uint16_t biu_read_u16(uint8_t seg, uint16_t offset);
	void biu_write_u8(uint8_t seg, uint16_t offset, uint8_t data);
	void biu_write_u16(uint8_t seg, uint16_t offset, uint16_t data);
	uint8_t biu_io_read_u8(uint16_t port);
	uint16_t biu_io_read_u16(uint16_t port);
	void biu_io_write_u8(uint16_t port, uint8_t data);
	void biu_io_write_u16(uint16_t port, uint16_t data);
	uint8_t queue_read(bool first, bool eu);
	uint32_t linear(uint8_t seg, uint16_t offset) const { return ((uint32_t(seg == SEG_NONE ? 0 : m_r[seg]) << 4) + offset) & 0xfffff; }
	uint16_t ip() const { return m_pc - m_q_len - (m_preload_valid ? 1 : 0); }
	void corr();

	// decoding and operands
	void decode();
	void read_modrm();
	void resolve(uint8_t tmpl, operand &op);
	void load_operand();
	std::pair<uint8_t, uint16_t> calc_ea(uint8_t seg_override);
	uint16_t get_reg8(int r) const { return (r & 4) ? (m_r[r & 3] >> 8) : (m_r[r & 3] & 0xff); }
	void set_reg8(int r, uint8_t v);
	uint16_t read_operand(const operand &op);
	uint16_t read_operand16(const operand &op);
	void write_operand(const operand &op, uint16_t value);
	void write_operand16(const operand &op, uint16_t value);
	std::pair<uint16_t, uint16_t> read_operand_farptr(const operand &op);
	std::pair<uint16_t, uint16_t> read_operand_faraddr();
	void set_acc(uint16_t value) { if (m_word) m_r[AX] = value; else set_reg8(0, value); }

	// flags
	bool cf() const { return m_flags & 0x0001; }
	void set_flag(uint16_t mask, bool state) { if (state) m_flags |= mask; else m_flags &= ~mask; }
	void set_szp8(uint8_t v);
	void set_szp16(uint16_t v);
	void set_szp(uint16_t v, bool word) { if (word) set_szp16(v); else set_szp8(v); }
	uint16_t alu(uint8_t op, uint16_t a, uint16_t b);
	uint16_t shift(uint8_t op, uint16_t a, uint8_t count);

	// microcode subroutines
	void execute();
	void step();
	void step_finish();
	void reljmp(int16_t rel, bool jump);
	void farcall(uint16_t cs, uint16_t ip, bool jump);
	void farcall2(uint16_t cs, uint16_t ip);
	void nearcall(uint16_t ip);
	void farret(bool far);
	void push_u16(uint16_t data);
	void push_sized(uint16_t data);
	uint16_t pop_u16();
	void pop_flags();
	void intr_routine(uint8_t vector, bool skip_first);
	void hw_interrupt();
	void int0();
	void int1();
	void int2();
	void int3();
	bool rep_start();
	void rep_end();
	void rep_interrupt();
	void string_op();
	bool interrupts_enabled() const { return (m_flags & 0x0200) && !m_interrupt_inhibit; }
	bool trap_enabled() const { return ((m_flags & 0x0100) || m_trap_disable_delay) && !m_trap_enable_delay; }

	// multiply and divide microcode
	std::pair<uint16_t, uint16_t> corx(bool word, uint16_t b, uint16_t c, bool carry);
	bool cord(bool word, uint16_t a, uint16_t b, uint16_t c, uint16_t &quot, uint16_t &rem, bool &carry);
	void cor_negate(bool word, uint16_t &a, uint16_t &b, uint16_t &c, bool &carry, bool &neg, bool skip);
	void mul(bool word, bool sign, bool negate, uint16_t op, uint16_t &hi, uint16_t &lo);
	bool div(bool word, bool sign, bool negate, uint16_t hi, uint16_t lo, uint16_t op, uint16_t &quot, uint16_t &rem);
};

DECLARE_DEVICE_TYPE(I8088CX, i8088cx_device)

#endif // MAME_CPU_I86_I8088CX_H

// license:BSD-3-Clause
// copyright-holders:rfka01
#ifndef MAME_CPU_NEC_VX0MC_H
#define MAME_CPU_NEC_VX0MC_H

#pragma once

#include "nec.h"
#include "necdasm.h"

#include <vector>


DECLARE_DEVICE_TYPE(V20MC, v20mc_device)
DECLARE_DEVICE_TYPE(V30MC, v30mc_device)

class vx0mc_device : public cpu_device, public nec_disassembler::config
{
public:
	enum
	{
		VX0MC_IP, VX0MC_AW, VX0MC_CW, VX0MC_DW, VX0MC_BW, VX0MC_SP, VX0MC_BP, VX0MC_IX, VX0MC_IY,
		VX0MC_DS1, VX0MC_PS, VX0MC_SS, VX0MC_DS0, VX0MC_PSW,
		VX0MC_TMPA, VX0MC_TMPB, VX0MC_TMPC, VX0MC_LC, VX0MC_DP, VX0MC_OPR, VX0MC_UPC
	};

	// bus status lines BS2-BS0
	enum : uint8_t { BS_INTA, BS_IOR, BS_IOW, BS_HALT, BS_CODE, BS_MEMR, BS_MEMW, BS_PASV };

	// T-states, for tracing
	enum : uint8_t { TS_TI, TS_T1, TS_T2, TS_T3, TS_T4, TS_TW };

	// queue status lines QS1-QS0
	enum : uint8_t { QS_IDLE, QS_FIRST, QS_EMPTY, QS_SUBSEQUENT };

	// one clock, for tracing
	struct cycle_state
	{
		uint32_t addr;
		uint16_t data;      // valid at the end of the last T3 or TW
		uint8_t bus;        // status lines during T1/T2 of a bus cycle, else passive
		uint8_t tstate;
		uint8_t qop;
		uint8_t qbyte;
		bool ale;
		bool ube;           // UBE (BHE on the 8086) is active
		uint16_t upc;       // microaddress executed, or 0xffff
	};

	// wait states the motherboard adds to every I/O bus cycle
	void set_io_wait_states(int n) { m_io_wait_cfg = n; }

	// logic on the motherboard that works with the bus clock, see i8088mc.h
	using bus_clock_delegate = delegate<int (uint8_t)>;
	void set_bus_clock(bus_clock_delegate cb) { m_bus_clock = cb; }
	enum : uint8_t { BCS_DATA_PHASE = 0x08, BCS_READY_NEXT = 0x10 };
	uint64_t bus_clocks() const { return m_board_clock; }

	// 8087 hookup, same as i8086_cpu_device
	auto esc_opcode_handler() { return m_esc_opcode_handler.bind(); }
	auto esc_data_handler() { return m_esc_data_handler.bind(); }

	// for tests: aw cw dw bw sp bp ix iy ds1 ps ss ds0, pc and psw; the queue holds the bytes from PS:PC on
	void test_setup(const uint16_t *regs, uint16_t pc, uint16_t psw, const uint8_t *queue, int queue_len);
	void test_clock() { cycle(); }
	void test_finish() { finish_psw(); }
	void test_get(uint16_t *regs, uint16_t &pc, uint16_t &psw) const;
	void set_trace(std::vector<cycle_state> *trace) { m_trace = trace; }

	// nec_disassembler::config
	virtual int get_mode() const override { return (m_r[R_PSW] & PSW_MD) ? 1 : 0; }

protected:
	vx0mc_device(const machine_config &mconfig, device_type type, const char *tag, device_t *owner, uint32_t clock, bool is_v30);

	virtual const tiny_rom_entry *device_rom_region() const override ATTR_COLD;
	virtual void device_start() override ATTR_COLD;
	virtual void device_reset() override ATTR_COLD;

	virtual uint32_t execute_min_cycles() const noexcept override { return 1; }
	virtual uint32_t execute_max_cycles() const noexcept override { return 1; }
	virtual bool execute_input_edge_triggered(int inputnum) const noexcept override { return inputnum == INPUT_LINE_NMI; }
	virtual void execute_run() override;
	virtual void execute_set_input(int inputnum, int state) override;

	virtual space_config_vector memory_space_config() const override;

	virtual void state_string_export(const device_state_entry &entry, std::string &str) const override;

	virtual std::unique_ptr<util::disasm_interface> create_disassembler() override;

	// the bus transfers, for test machines that watch them; two bytes only at even addresses
	virtual uint16_t bus_read(uint8_t status, uint32_t addr, int bytes);
	virtual void bus_write(uint8_t status, uint32_t addr, uint16_t data, int bytes);

private:
	static constexpr uint16_t PSW_CY = 0x0001, PSW_P = 0x0004, PSW_AC = 0x0010, PSW_Z = 0x0040, PSW_S = 0x0080;
	static constexpr uint16_t PSW_BRK = 0x0100, PSW_IE = 0x0200, PSW_DIR = 0x0400, PSW_V = 0x0800, PSW_MD = 0x8000;
	static constexpr uint16_t PSW_ALU = PSW_CY | PSW_P | PSW_AC | PSW_Z | PSW_S | PSW_V;
	static constexpr uint16_t PSW_ONES = 0x7002;

	// registers, numbered like the first source and destination fields of the microcode
	enum : uint8_t
	{
		R_DS1 = 0x00, R_PS = 0x01, R_SS = 0x02, R_DS0 = 0x03, R_PC = 0x04, R_DP = 0x05, R_OPR = 0x06,
		R_TMPA = 0x0c, R_TMPB = 0x0d, R_TMPC = 0x0e, R_PSW = 0x0f, R_LC = 0x11,
		R_AW = 0x18, R_CW, R_DW, R_BW, R_SP, R_BP, R_IX, R_IY
	};

	// ALU operations, numbered like the field of the microcode
	enum : uint8_t
	{
		ALU_ADD, ALU_OR, ALU_ADC, ALU_SBB, ALU_AND, ALU_SUB, ALU_XOR, ALU_CMP,
		ALU_ROL, ALU_ROR, ALU_RCL, ALU_RCR, ALU_SHL, ALU_SHR, ALU_SAR = 0x0f,
		ALU_ROL12, ALU_DIV = 0x12, ALU_MUL, ALU_ADJD, ALU_ADJA, ALU_XI, ALU_BITM,
		ALU_INC, ALU_DEC, ALU_NOT, ALU_NEG, ALU_INC2, ALU_DEC2, ALU_ABS, ALU_PASS
	};

	// decoded opcode
	enum : uint8_t { OD_WORD = 0x01, OD_MODRM = 0x02, OD_READ_EA = 0x04, OD_WRITE_EA = 0x08, OD_DIRECTION = 0x10, OD_ACCUMULATOR = 0x20, OD_SEGMENT = 0x40, OD_MISC = 0x80 };
	struct opcode_info
	{
		uint16_t entry;     // microaddress
		uint8_t flags;
		uint8_t group;      // operation of the miscellaneous logic or instruction family
		uint8_t alu[8];     // operation for XI by bits 3-5 of the opcode or the ModRM byte
	};

	// decoded microinstruction
	enum : uint8_t { W_ALU, W_JUMP, W_CONTROL };
	struct microword
	{
		uint8_t src1, dst1, src2, dst2;
		uint8_t type;
		uint8_t op, arg;    // ALU operation and temporary, jump condition and target, or internal control and CALL target
		uint8_t ec, sr;     // external control and its segment
		bool f, w, e, repeat, sigma, opr;
		uint8_t queue;      // bytes taken from the queue
	};

	// where the loader is
	enum : uint8_t { L_OPCODE, L_PREFIX_DELAY, L_MODRM, L_DISP_DELAY, L_DISP, L_EA_DELAY, L_EA_READ, L_EXECUTE, L_FINISH };
	// what the microinstruction waits for
	enum : uint8_t { M_RUNNING, M_WAIT_QUEUE, M_WAIT_OPERAND, M_WAIT_SLOT, M_WAIT_PREFETCH };
	// operands
	enum : uint8_t { OP_WORD, OP_BYTE, OP_SEGMENT, OP_MEMORY };
	// FLUSH waiting for the bus unit
	enum : uint8_t { F_NONE, F_ARBITRATION, F_EARLY, F_SUSPEND };
	// interrupts, in place of a microaddress
	static constexpr uint16_t INT_NONE = 0x0000, INT_TRAP = 0x7000, INT_NMI = 0x7002, INT_INTR = 0x7020, MC_RESET = 0x7030;

	static constexpr uint8_t SEG_NONE = 0xff;

	// a transfer the execution unit has asked for
	struct request
	{
		uint16_t segment;   // contents of the segment register
		uint16_t offset;
		uint8_t bytes;
		bool write, io, inta;
	};

	void build_tables() ATTR_COLD;
	opcode_info decode_opcode(int cls, uint8_t opcode) const ATTR_COLD;
	void reset_state();

	// clocking
	void cycle();
	void finish_psw() { if (m_psw_pending) { m_r[R_PSW] = m_psw_next; m_psw_pending = false; } }

	// queue
	uint8_t queue_byte() const { return m_queue[m_q_head]; }
	void enqueue(uint8_t data);
	void publish_prefetch();
	uint8_t read_queue(bool first, bool microcode);
	uint8_t read_queue_microcode();
	int microcode_queue_len() const { return m_q_len + ((m_publish_delay == 1) ? m_pending_len : 0); }
	int transfer_width(uint32_t addr, int bytes) const { return (m_is_v30 && !(addr & 1) && (bytes >= 2)) ? 2 : 1; }
	int prefetch_limit(uint32_t addr) const { return (m_is_v30 ? 6 : 4) - transfer_width(addr, 2); }
	void suspend_prefetch();
	bool flush_ready(bool end, bool operand);
	void sample_flush_interrupt(bool end);
	void flush_prefetch(bool from_operand, bool from_alu, bool end);
	void complete_flush(uint16_t target, bool from_operand, bool from_alu);

	// bus unit
	void tick_biu();
	void start_bus_cycle(bool fetch_ready, int request_delay);
	void complete_bus_cycle();
	void tick_halt();
	bool ea_reserves_bus() const;
	bool bus_ready() const { return !m_wait_states && !m_io_wait && !m_dma_wait; }
	void drive(uint16_t data);
	uint16_t transfer_data();

	// operand transfers
	void latch_opr();
	void write_opr(uint16_t data);
	uint16_t read_opr() { m_opr_valid = false; return m_r[R_OPR]; }
	void write_dp(uint16_t data) { m_r[R_DP] = data; m_dp_clock = m_clock; m_dp_pending = true; }
	void request_transfer(int seg, bool write, int delay = 2);
	void request_inta();
	void begin_request(request const &r, int delay);
	void supply_write_data();
	bool operand_ready();
	bool slot_ready();
	void commit_operand();

	// registers
	uint8_t reg8(int r) const { return m_r[R_AW + (r & 3)] >> ((r & 4) ? 8 : 0); }
	void set_reg8(int r, uint8_t data);
	void set_segment(int r, uint16_t data, bool from_operand);
	void set_psw(uint16_t data);
	uint16_t read_operand(uint8_t kind, uint8_t index);
	void write_operand(uint8_t kind, uint8_t index, uint16_t data);
	uint16_t &forwarded_psw() { return m_psw_pending ? m_psw_next : m_r[R_PSW]; }
	bool native() const { return m_r[R_PSW] & PSW_MD; }

	// interrupts
	bool interrupt_pending() const { return !m_segment_shadow && (m_instruction_trap || m_nmi_sampled || (m_intr_line && (m_r[R_PSW] & PSW_IE))); }
	uint16_t select_interrupt(bool nmi, bool intr, bool trap) const;
	uint16_t boundary_interrupt(bool trap) const;
	bool boundary_has_interrupt() const { return m_boundary_valid && (m_boundary != INT_NONE); }
	void latch_boundary(uint16_t entry);
	void sample_boundary(bool opcode_ready);
	bool decode_trap() const { return native() && (m_boundary_valid ? m_boundary_brk : (m_decode_psw & PSW_BRK) != 0); }
	void begin_interrupt(uint16_t entry);
	void enter_halt();
	void sample_halt_wake(bool nmi_at_decode);
	bool halt_wake_ready();

	// execution unit
	void tick_eu();
	bool load();
	void clear_instruction();
	void start_instruction();
	void configure_operands();
	void configure_operands_8080();
	void set_reg_operand(uint8_t &kind, uint8_t &index, int r) const;
	void prepare_ea();
	void coprocessor(bool memory);
	bool miscellaneous();
	void retire();
	void finish_instruction();
	bool resume_microcode();
	bool execute_word();
	uint16_t read_source(int src);
	bool condition(int cond);
	bool repeat_flags_match() const;
	bool opcode_condition() const;
	bool short_immediate() const;

	// ALU
	void setup_alu(uint8_t op, uint8_t tmp, bool repeat, bool flags);
	uint16_t do_alu();
	uint16_t adjust_constant();
	uint32_t word_mask() const { return m_word ? 0xffff : 0xff; }
	uint32_t word_sign() const { return m_word ? 0x8000 : 0x80; }

	// configuration, tables and callbacks
	required_region_ptr<uint32_t> m_rom_microcode;
	required_region_ptr<uint16_t> m_rom_activation;
	required_region_ptr<uint16_t> m_rom_group;
	std::unique_ptr<microword []> m_words;
	std::unique_ptr<uint16_t []> m_columns;     // by the top 13 bits of the microaddress
	std::unique_ptr<opcode_info []> m_opcodes;  // native, 0F, 8080, ED

	address_space_config m_program_config;
	address_space_config m_io_config;
	memory_access<20, 0, 0, ENDIANNESS_LITTLE>::specific m_program8;
	memory_access<20, 1, 0, ENDIANNESS_LITTLE>::specific m_program16;
	memory_access<16, 0, 0, ENDIANNESS_LITTLE>::specific m_io8;
	memory_access<16, 1, 0, ENDIANNESS_LITTLE>::specific m_io16;

	devcb_write32 m_esc_opcode_handler;
	devcb_write32 m_esc_data_handler;

	bool const m_is_v30;
	int m_icount;
	bus_clock_delegate m_bus_clock;
	int m_io_wait_cfg;
	std::vector<cycle_state> *m_trace;
	uint64_t m_clock;               // for the delays inside the chip
	uint64_t m_board_clock;         // since the start of the machine
	cycle_state m_pins;             // only while tracing

	// registers
	uint16_t m_r[32];
	uint16_t m_psw_next, m_decode_psw;
	bool m_psw_pending;
	bool m_md_writable;             // MD can be written by POP PSW and RETI

	// instruction
	uint8_t m_opcode, m_modrm;
	uint16_t m_opcode_index;        // into m_opcodes
	bool m_extended, m_native, m_word;
	uint8_t m_repeat_prefix, m_segment_override, m_default_segment;
	uint8_t m_prefix_count;
	bool m_locked;
	uint8_t m_op1_kind, m_op1, m_op2_kind, m_op2;
	uint8_t m_xi;                   // ALU operation decoded from the instruction
	uint8_t m_disp_bytes, m_disp_read, m_ea_delay;
	bool m_disp_stalled, m_ea_write_prepared;
	uint16_t m_disp, m_ea;
	bool m_started, m_end;
	uint16_t m_debug_ip;

	// execution unit
	uint8_t m_loader, m_micro_state;
	bool m_suspended;               // nothing to do until the bus unit has done something
	bool m_branch_delay, m_repeat_delay, m_group_delay;
	bool m_busy_at_end;
	uint8_t m_wait_bytes;
	uint16_t m_upc, m_next_upc, m_last_upc;

	// ALU
	uint8_t m_alu, m_alu_tmp, m_adjust;
	bool m_alu_repeat_flags, m_adjust_carry, m_adjust_aux;
	bool m_alu_zero, m_div_negative, m_abs_negative, m_positive;
	int32_t m_div_high;
	uint16_t m_alu_flags, m_alu_mask, m_alu_old_tmpb;

	// interrupts and standby
	bool m_nmi_pending, m_nmi_sampled, m_nmi_at_retirement;
	bool m_intr, m_intr_line, m_intr_sampled, m_poll;
	bool m_segment_shadow, m_instruction_trap, m_trap_pending, m_interrupt_entry;
	bool m_boundary_valid, m_boundary_brk, m_boundary_ie;
	uint16_t m_boundary;
	uint64_t m_boundary_clock;
	bool m_halted, m_halt_bus, m_halt_wake, m_halt_nmi_wait;
	uint64_t m_halt_bus_clock, m_halt_wake_clock;
	uint8_t m_halt_phase, m_halt_fetch_clocks, m_halt_refill_delay;
	bool m_vector_access, m_second_inta;

	// queue
	uint8_t m_queue[6];
	uint8_t m_q_head, m_q_len;
	uint8_t m_qop, m_qbyte, m_next_qop, m_next_qbyte;
	uint16_t m_pending_data;
	uint8_t m_pending_len, m_publish_delay;
	uint16_t m_pfp;                 // address of the next prefetch
	uint8_t m_fetch_delay, m_suspend_delay;
	bool m_prefetch_suspended;
	uint8_t m_flush_wait, m_flush_delay;
	uint16_t m_flush_target;
	bool m_flush_from_operand, m_flush_from_alu, m_flush_overlap, m_suspend_after_flush;

	// bus unit
	uint8_t m_tstate;
	uint8_t m_status;               // status lines as the motherboard sees them
	bool m_bus_fetch, m_bus_write, m_bus_io, m_bus_inta;
	uint32_t m_fetch_generation, m_bus_generation;     // a FLUSH makes the fetch in progress useless
	uint8_t m_bus_bytes, m_bus_idle;
	uint32_t m_bus_address;
	uint16_t m_bus_data, m_ad;      // m_ad: what is on the multiplexed bus
	bool m_ube, m_accessed;
	int m_wait_states, m_io_wait;
	bool m_dma_wait, m_dma_wait_last;

	// operand transfers
	request m_active, m_queued;
	bool m_request, m_request_queued;
	uint8_t m_request_delay, m_reserve_delay, m_queued_delay;
	uint8_t m_bytes_done;
	uint16_t m_request_data;
	bool m_write_accepted, m_write_waited, m_write_lookahead;
	uint16_t m_write_data, m_queued_data;
	bool m_write_ready, m_queued_ready, m_queued_forward;
	bool m_supplying;               // a write waits for the microcode to load OPR
	bool m_opr_valid, m_opr_latch;
	uint16_t m_results[4];
	uint8_t m_result_head, m_result_count;
	bool m_dp_pending, m_ps_pending;
	uint64_t m_dp_clock, m_opr_clock, m_ps_clock, m_pc_clock;
	uint16_t m_previous_ps;
};

class v20mc_device : public vx0mc_device
{
public:
	v20mc_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock);

protected:
	v20mc_device(const machine_config &mconfig, device_type type, const char *tag, device_t *owner, uint32_t clock);
};

class v30mc_device : public vx0mc_device
{
public:
	v30mc_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock);

protected:
	v30mc_device(const machine_config &mconfig, device_type type, const char *tag, device_t *owner, uint32_t clock);
};

#endif // MAME_CPU_NEC_VX0MC_H

// license:BSD-3-Clause
// copyright-holders:rfka01
#ifndef MAME_CPU_I86_I8088MC_H
#define MAME_CPU_I86_I8088MC_H

#pragma once

#include "cpu/i386/i386dasm.h"


DECLARE_DEVICE_TYPE(I8088MC, i8088mc_device)
DECLARE_DEVICE_TYPE(I8086MC, i8086mc_device)

class i8088mc_device : public cpu_device, public i386_disassembler::config
{
public:
	enum
	{
		I8088MC_IP, I8088MC_AX, I8088MC_CX, I8088MC_DX, I8088MC_BX, I8088MC_SP, I8088MC_BP, I8088MC_SI, I8088MC_DI,
		I8088MC_ES, I8088MC_CS, I8088MC_SS, I8088MC_DS, I8088MC_FLAGS,
		I8088MC_TMPA, I8088MC_TMPB, I8088MC_TMPC, I8088MC_IND, I8088MC_OPR, I8088MC_UPC
	};

	// bus status lines S2-S0
	enum : uint8_t { BS_INTA, BS_IOR, BS_IOW, BS_HALT, BS_CODE, BS_MEMR, BS_MEMW, BS_PASV };

	// T-states, for tracing
	enum : uint8_t { TS_TI, TS_T1, TS_T2, TS_T3, TS_T4, TS_TW };

	// queue status lines QS1-QS0
	enum : uint8_t { QS_IDLE, QS_FIRST, QS_EMPTY, QS_SUBSEQUENT };

	// one clock, for tracing
	struct cycle_state
	{
		uint32_t addr;      // valid in T1
		uint16_t data;      // valid at the end of the last T3 or Tw
		uint8_t bus;        // status lines, passive from T3 on if READY is up in T2
		uint8_t tstate;
		uint8_t qop;        // queue operation of the last clock
		uint8_t qbyte;
		bool ale;
		bool ube;           // BHE is active
		uint16_t upc;       // microcode address executed, or 0xffff
	};

	i8088mc_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock);

	// wait states the motherboard adds to every I/O bus cycle (one on the IBM PC/XT)
	void set_io_wait_states(int n) { m_io_wait_cfg = n; }

	// Logic on the motherboard that works with the bus clock, like the DMA arbitration of
	// the IBM PC/XT.  It is called at the end of every clock with what it sees of the 8088:
	//   bits 0-2  the status lines S2-S0 (0 INTA, 1 IOR, 2 IOW, 3 HALT, 4 code, 5 MEMR,
	//             6 MEMW, 7 passive)
	//   bit 3     S2-S0 are still passive at the rising edge that ends this clock (the next
	//             clock is T1, T4 or Ti) and LOCK is not asserted
	// and returns whether READY is low for the next clock.
	using bus_clock_delegate = delegate<int (uint8_t)>;
	void set_bus_clock(bus_clock_delegate cb) { m_bus_clock = cb; }
	enum : uint8_t { BCS_HOLD_EDGE = 0x08 };

	// clocks since the start of the machine, of the clock running now
	uint64_t bus_clocks() const { return m_clock; }

	// for tests: ax cx dx bx sp bp si di es cs ss ds, ip and flags; the queue holds the
	// bytes from CS:IP on and the next clock takes the first opcode byte from it
	void test_setup(const uint16_t *regs, uint16_t ip, uint16_t flags, const uint8_t *queue, int queue_len);
	void test_clock() { cycle(); }
	void test_finish() { finish_flags(); }
	bool test_instruction_started() const { return m_new_instruction; }
	void test_get(uint16_t *regs, uint16_t &ip, uint16_t &flags) const;
	void set_trace(std::vector<cycle_state> *trace) { m_trace = trace; }

	// i386_disassembler::config
	virtual int get_mode() const override { return 16; }

protected:
	i8088mc_device(const machine_config &mconfig, device_type type, const char *tag, device_t *owner, uint32_t clock, bool is_8086);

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

	// the bus transfers, for test machines that watch them; two bytes only at even addresses on the 8086
	virtual uint16_t bus_read(uint8_t status, uint32_t addr, int bytes);
	virtual void bus_write(uint8_t status, uint32_t addr, uint16_t data, int bytes);

private:
	// microcode, its address decoder, the translation ROM and the group decode PLA,
	// as transcribed from the die, and the tables built from them
	required_region_ptr<uint32_t> m_rom_microcode;
	required_region_ptr<uint32_t> m_rom_decoder;
	required_region_ptr<uint8_t> m_rom_translation;
	required_region_ptr<uint32_t> m_rom_group;
	uint8_t s_microcode[512][4];
	uint8_t s_microcode_row[2048];
	uint16_t s_translation[256];
	uint32_t s_group[257];
	void build_tables();

	// microcode registers (numbering of the source and destination fields)
	enum : uint8_t
	{
		R_RA, R_RC, R_RS, R_RD, R_PC, R_IND, R_OPR, R_Q,
		R_A, R_C, R_E, R_L, R_TMPA, R_TMPB, R_TMPC, R_F,
		R_X, R_B, R_M, R_R, R_SIGMA, R_ONES, R_CR, R_ZERO,
		R_XA, R_BC, R_DE, R_HL, R_SP, R_MP, R_IJ, R_IK
	};

	// execution unit states
	enum : uint8_t
	{
		ST_RUNNING, ST_WAIT_QUEUE_DATA, ST_WAIT_QUEUE_IDLE, ST_IO_DELAY2, ST_IO_DELAY1,
		ST_WAIT_FIRST_CAN_START, ST_WAIT_FIRST_DONE, ST_WAIT_SECOND_DONE, ST_SINGLE_CYCLE_WAIT,
		ST_HALTING_START, ST_HALTED, ST_SUSPENDING
	};

	// bus unit T-states
	enum : uint8_t { B_T1, B_T2, B_T3, B_TW, B_T4, B_TI };

	address_space_config m_program_config;
	address_space_config m_io_config;
	memory_access<20, 0, 0, ENDIANNESS_LITTLE>::specific m_program;
	memory_access<16, 0, 0, ENDIANNESS_LITTLE>::specific m_io;
	memory_access<20, 1, 0, ENDIANNESS_LITTLE>::specific m_program16;
	memory_access<16, 1, 0, ENDIANNESS_LITTLE>::specific m_io16;
	bool const m_is_8086;

	// clocking
	void cycle();
	void execute_microcode();
	void loader(bool int_enabled);
	bool bus_ready() const { return !m_wait_states && !m_io_wait && !m_dma_wait; }

	// registers
	uint16_t &sr(int r) { return m_r[r & 3]; }
	uint16_t &rw(int r) { return m_r[R_XA + (r & 7)]; }
	uint8_t rb(int r) const { return (r & 4) ? (m_r[R_XA + (r & 3)] >> 8) : (m_r[R_XA + (r & 3)] & 0xff); }
	void set_rb(int r, uint8_t v);
	uint16_t &flags() { return m_r[R_F]; }
	uint16_t flags() const { return m_r[R_F]; }
	bool cf() const { return flags() & 0x001; }
	bool pf() const { return flags() & 0x004; }
	bool af() const { return flags() & 0x010; }
	bool zf() const { return flags() & 0x040; }
	bool sf() const { return flags() & 0x080; }
	bool tf() const { return flags() & 0x100; }
	bool intf() const { return flags() & 0x200; }
	bool df() const { return flags() & 0x400; }
	bool of() const { return flags() & 0x800; }
	uint16_t &flags_input() { if (!m_flags_pending) { m_flags_next = flags(); m_flags_pending = true; } return m_flags_next; }
	void finish_flags() { if (m_flags_pending) { flags() = m_flags_next; m_flags_pending = false; } }
	bool clock_flags();
	uint16_t real_ip() const { return m_r[R_PC] - m_q_len; }
	uint32_t physical(int seg, uint16_t offset) const;

	// execution unit
	uint8_t queue_read();
	uint16_t register_operand(int r) const;
	uint16_t get_mem_or_reg(bool mem);
	void set_mem_or_reg(bool mem, uint16_t v);
	void load_alu_flags(uint16_t f);
	void start_instruction();
	void start_microcode_instruction();
	void start_non_microcode_instruction();
	void set_next_microcode(int state, int address);
	bool accept_interrupt(int state, bool int_enabled);
	void read_opcode(int state, bool int_enabled);
	uint32_t read_source();
	void write_destination(uint32_t v);
	void bus_access_done(uint8_t high);
	void second_misc();
	void second_half();
	void start_io();
	void bus_start();
	bool condition(int n);

	// ALU
	uint16_t do_alu();
	uint16_t word_mask() const { return m_word ? 0xffff : 0xff; }
	bool top_bit(uint16_t v) const { return v & (m_word ? 0x8000 : 0x80); }
	void set_alu_carry(bool v);
	uint16_t set_pzs(uint16_t v);
	uint16_t bitwise(uint16_t v);
	uint16_t add(uint16_t a, uint16_t b, bool c);
	uint16_t sub(uint16_t a, uint16_t b, bool c);
	uint16_t rotate(uint16_t v, uint16_t a, bool carry);
	uint16_t shift(uint16_t v, uint16_t a, bool carry, bool aux);
	uint16_t shift_right(uint16_t v, bool in) const;
	uint8_t adjust(uint8_t a, bool decimal);

	// bus unit
	bool can_start_prefetch() const;
	uint8_t complete_io(bool write);
	void bus_transfer();

	// configuration and callbacks
	int m_icount;
	bus_clock_delegate m_bus_clock;
	int m_io_wait_cfg;
	std::vector<cycle_state> *m_trace;

	// registers
	uint16_t m_r[32];

	// execution unit
	uint32_t m_group, m_next_group;
	uint16_t m_upc, m_next_upc, m_upc_return, m_last_upc;
	int8_t m_counter;
	uint8_t m_alu, m_alu_input;
	int8_t m_segment_override;
	bool m_f1, m_repne, m_lock, m_locking;
	uint8_t m_opcode, m_modrm, m_next_modrm;
	bool m_carry, m_zero, m_auxiliary, m_sign, m_overflow, m_parity;
	bool m_super_zero;          // the zero of all 16 bits, also for a byte
	bool m_carry_latch;         // the ALU may change the carry
	uint16_t m_flags_next;      // written at the end of the clock
	bool m_flags_pending;
	uint8_t m_flag_opcode;      // CMC, CLC, ... to be done
	uint8_t m_loader_state;
	bool m_rni, m_nx;
	uint8_t m_state;
	uint8_t m_source, m_destination, m_type, m_operands;
	bool m_update_flags;
	bool m_m_is_m, m_skip_rni, m_use_memory, m_word;
	uint8_t m_segment;
	bool m_new_instruction;

	// interrupts
	bool m_trap, m_interrupt_shadow;
	bool m_boundary_valid, m_boundary_ie, m_boundary_inhibited;

	// bus unit
	uint8_t m_bus_state;
	uint8_t m_io_type, m_last_io_type;
	uint8_t m_status;           // status lines as the motherboard sees them
	uint32_t m_io_address;
	uint32_t m_transfer_address;    // of the bus cycle running, the execution unit may have prepared the next
	uint32_t m_ad;              // what is on the multiplexed bus
	uint16_t m_io_read_data, m_io_write_data, m_io_data;
	bool m_bus_word, m_last_bus_word, m_ube, m_second_inta;
	bool m_halt_blocks_prefetch, m_aborted_prefetch;
	uint8_t m_io_segment;
	uint64_t m_queue;
	uint8_t m_q_len;
	bool m_prefetching, m_io_requested, m_queue_filled, m_queue_flushing, m_dequeueing;
	bool m_t4, m_t5, m_t6;
	uint8_t m_qop, m_qbyte;

	// READY: wait states of the device, of the motherboard for I/O, and the DMA arbitration
	// of the motherboard
	int m_wait_states, m_io_wait;
	bool m_dma_wait;
	bool m_ready, m_ready_at_t2;
	uint64_t m_clock;

	// pins
	bool m_intr, m_interrupt_pending;
	bool m_nmi_requested;
	uint8_t m_nmi_samples;
	bool m_test;

	// debugger
	uint16_t m_debug_ip;
	bool m_after_prefix;
};

class i8086mc_device : public i8088mc_device
{
public:
	i8086mc_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock);

protected:
	i8086mc_device(const machine_config &mconfig, device_type type, const char *tag, device_t *owner, uint32_t clock);

	virtual const tiny_rom_entry *device_rom_region() const override ATTR_COLD;
};

#endif // MAME_CPU_I86_I8088MC_H

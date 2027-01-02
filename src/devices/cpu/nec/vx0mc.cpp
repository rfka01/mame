// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    NEC V20 (uPD70108) and V30 (uPD70116), running their microcode

    The execution unit runs the microcode of the chip, one microinstruction
    per clock, from the contents transcribed from the die: the microcode ROM,
    the activation PLA that selects a column of it, and the group decode PLA.
    They are loaded as ROMs; vx0mc_rom.py makes the ROM files from the
    transcriptions.  The V20 and the V30 have the same ROMs, a metal option
    selects the microcode of the hardware interrupt.  The bus interface unit
    is clocked one T-state at a time.  All state lives in the device between
    clocks, so the core can stop on any clock.

    A microinstruction (29 bits) has two transfers (the second one is shorter
    and gives way to a 5-bit constant), the flags F (wait for the operand
    read before and take it over), W (write the flags of the ALU) and E (end
    of the instruction) and one of these:
    - an ALU operation for the next SIGMA, which can repeat until LC is zero
    - a conditional jump to another of the 16 words of the sequence
    - an internal control operation or a jump to a common routine, together
      with a memory or I/O request

    The microaddress is made from the opcode, so no table of entry points is
    needed: 0/1 (REP), opcode; 2/3, ModRM byte for F6/F7 and FE/FF; 4 0F;
    5 ED; 6 8080 emulation; 7 common routines, 4 bits for the word each.

    Sources: the microcode and PLA transcriptions with the description of the
    fields by Daniel Balsom and others (github.com/dbalsom/x86_microcode).
    What is not in the ROMs (the loader, the bus interface unit, the delays
    between the units and the operations of the ALU) follows XTCE-Blue by
    Andrew Jenner and Daniel Balsom (github.com/dbalsom/XTCE-Blue), which is
    under the MIT license:

    Copyright 2025-2026 Andrew Jenner
    Copyright 2025-2026 Daniel Balsom

    Permission is hereby granted, free of charge, to any person obtaining a
    copy of this software and associated documentation files (the "Software"),
    to deal in the Software without restriction, including without limitation
    the rights to use, copy, modify, merge, publish, distribute, sublicense,
    and/or sell copies of the Software, and to permit persons to whom the
    Software is furnished to do so, subject to the following conditions:

    The above copyright notice and this permission notice shall be included in
    all copies or substantial portions of the Software.

    THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
    IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
    FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL
    THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
    LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
    FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
    DEALINGS IN THE SOFTWARE.

    Not yet: BUSLOCK output, HLDRQ, the queue status outputs.

    Known differences to the V30: POP with a register in the ModRM byte (8F C0
    to 8F FF, not documented) starts the next instruction before its stack
    read is complete; MOV to segment register 5 (8E E8) disturbs the address
    of the prefetch after it.

***************************************************************************/

#include "emu.h"
#include "vx0mc.h"

#include <algorithm>
#include <bit>


DEFINE_DEVICE_TYPE(V20MC, v20mc_device, "v20mc", "NEC V20 (microcode)")
DEFINE_DEVICE_TYPE(V30MC, v30mc_device, "v30mc", "NEC V30 (microcode)")


namespace {

constexpr int MICROCODE_COLUMNS = 258;
constexpr int ACTIVATION_TERMS = 257;
constexpr int GROUP_TERMS = 59;
constexpr uint16_t NO_COLUMN = 0xffff;

// columns of the ROM and terms of the activation PLA that are special
constexpr int COLUMN_DEAD = 128;        // not connected to the PLA
constexpr int TERM_INTR_V20 = 119;
constexpr int TERM_INTR_V30 = 120;

// operations of the miscellaneous logic
enum : uint8_t
{
	MISC_SEGMENT, MISC_EXTENDED, MISC_STD, MISC_CLD, MISC_STI, MISC_CLI, MISC_STC, MISC_CLC,
	MISC_REPC, MISC_REPNC, MISC_CMC, MISC_HLT, MISC_REPE, MISC_REPNE, MISC_LOCK_F1, MISC_LOCK
};

// instruction families
enum : uint8_t { FAMILY_SEGMENT = 0x1, FAMILY_BITFIELD = 0x3, FAMILY_MODRM_ENTRY = 0xb, FAMILY_INCDEC = 0xc, FAMILY_DAD = 0xd };

// first and second source and destination fields that are not a register
enum : uint8_t
{
	S1_Q = 0x07, S1_DIRSZ = 0x08, S1_ZERO = 0x09, S1_PFXCNT = 0x0a, S1_AWSWAP = 0x10, S1_OP2 = 0x12, S1_OP1 = 0x13,
	S1_SIGMA = 0x14, S1_K = 0x15, S1_OPC38 = 0x16, S1_CONST = 0x17,
	D1_NULL = 0x07, D1_AL = 0x08, D1_AH = 0x10, D1_OP2 = 0x12, D1_OP1 = 0x13,
	D1_TMPAL = 0x14, D1_TMPBL = 0x15, D1_TMPAH = 0x16, D1_TMPBH = 0x17,
	S1_ONES = 0x20,             // only in the second source field, moved out of the way
	D2_TMPA = 0, D2_TMPB = 1, D2_DP = 2, D2_NULL = 3
};

// jump conditions
enum : uint8_t { J_C, J_NC, J_Z, J_NZ, J_NWO, J_LCNZ, J_L, J_NW, J_UNC, J_POS, J_O, J_NS, J_REP, J_BUSY, J_INT, J_OPC };

// internal control
enum : uint8_t
{
	IC_LEAVE_EM = 0x0, IC_CIFTF = 0x1, IC_SETEM = 0x2, IC_MFS = 0x3, IC_BCD_INIT = 0x4, IC_CCOF = 0x6, IC_SCOF = 0x7,
	IC_SUSP = 0x8, IC_FLUSH = 0x9, IC_SIGN = 0xc, IC_BCD_ZERO = 0xd, IC_CALL = 0xe
};

// external control and segments
enum : uint8_t { EC_MR = 1, EC_MW = 2, EC_INTV = 3, EC_INTA = 5, EC_COMMIT = 6, EC_NONE = 7 };
enum : uint8_t { SR_DS1 = 0, SR_NONE = 1, SR_SS = 2, SR_DEFAULT = 3 };

} // anonymous namespace


ROM_START( vx0mc )
	ROM_REGION32_LE( 0x1020, "microcode", 0 )
	ROM_LOAD( "vx0_microcode.bin", 0x0000, 0x1020, CRC(fc07fb34) SHA1(6543b0aa136368f813156f6063d525b6aed8ebd0) )

	ROM_REGION16_LE( 0x404, "activation", 0 )
	ROM_LOAD( "vx0_activation.bin", 0x000, 0x404, CRC(57f2ef9e) SHA1(346a4c1e0db5850438fd390ec5e01d69a975f68b) )

	ROM_REGION16_LE( 0x162, "group", 0 )
	ROM_LOAD( "vx0_group.bin", 0x000, 0x162, CRC(fc02e5f2) SHA1(01bfe7641826ceabc57963a8bd1ef273cd6a8a1f) )
ROM_END

const tiny_rom_entry *vx0mc_device::device_rom_region() const
{
	return ROM_NAME(vx0mc);
}


vx0mc_device::vx0mc_device(const machine_config &mconfig, device_type type, const char *tag, device_t *owner, uint32_t clock, bool is_v30)
	: cpu_device(mconfig, type, tag, owner, clock)
	, m_rom_microcode(*this, "microcode")
	, m_rom_activation(*this, "activation")
	, m_rom_group(*this, "group")
	, m_program_config("program", ENDIANNESS_LITTLE, is_v30 ? 16 : 8, 20, 0)
	, m_io_config("io", ENDIANNESS_LITTLE, is_v30 ? 16 : 8, 16, 0)
	, m_esc_opcode_handler(*this)
	, m_esc_data_handler(*this)
	, m_is_v30(is_v30)
	, m_io_wait_cfg(0)
	, m_trace(nullptr)
{
}

v20mc_device::v20mc_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock)
	: v20mc_device(mconfig, V20MC, tag, owner, clock)
{
}

v20mc_device::v20mc_device(const machine_config &mconfig, device_type type, const char *tag, device_t *owner, uint32_t clock)
	: vx0mc_device(mconfig, type, tag, owner, clock, false)
{
}

v30mc_device::v30mc_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock)
	: v30mc_device(mconfig, V30MC, tag, owner, clock)
{
}

v30mc_device::v30mc_device(const machine_config &mconfig, device_type type, const char *tag, device_t *owner, uint32_t clock)
	: vx0mc_device(mconfig, type, tag, owner, clock, true)
{
}

device_memory_interface::space_config_vector vx0mc_device::memory_space_config() const
{
	return space_config_vector {
		std::make_pair(AS_PROGRAM, &m_program_config),
		std::make_pair(AS_IO, &m_io_config)
	};
}

std::unique_ptr<util::disasm_interface> vx0mc_device::create_disassembler()
{
	return std::make_unique<nec_disassembler>(this);
}


//**************************************************************************
//  Tables
//**************************************************************************

// The signals of the group decode PLA for an opcode.  Class 0 are the native opcodes, 1 those after 0F, 2 those of
// the 8080 emulation and 3 those after ED there.
vx0mc_device::opcode_info vx0mc_device::decode_opcode(int cls, uint8_t opcode) const
{
	static const uint8_t classes[4] = { 1, 3, 0, 3 };
	uint16_t const input = (classes[cls] << 8) | opcode;
	uint16_t out = 0;
	for (int i = 0; i < GROUP_TERMS; i++)
	{
		if ((input & m_rom_group[i * 3]) == m_rom_group[i * 3 + 1])
			out |= m_rom_group[i * 3 + 2];
	}
	// the first output is the top bit
	auto const output = [out] (int n) { return bool(BIT(out, 13 - n)); };

	static const uint16_t blocks[4] = { 0x0000, 0x4000, 0x6000, 0x5000 };
	opcode_info info;
	info.entry = blocks[cls] | (opcode << 4);
	info.group = out & 0x0f;
	info.flags = 0;
	if (!output(0) && (!output(1) || BIT(opcode, 0)))
		info.flags |= OD_WORD;
	if (output(2))
		info.flags |= OD_MISC;
	if (output(3))
		info.flags |= OD_ACCUMULATOR;
	if (output(4))
		info.flags |= OD_SEGMENT;
	if (output(7) && BIT(opcode, 1))
		info.flags |= OD_DIRECTION;
	// the PLA has no output for the ModRM byte of all instructions
	if ((cls == 0) && output(5))
		info.flags |= OD_MODRM;
	if ((cls == 1) && (((opcode & 0xf0) == 0x10) || ((opcode & 0xf8) == 0x28) || ((opcode & 0xf0) == 0x30)))
		info.flags |= OD_MODRM;
	// the operand is read before the microcode starts; ROL4 and ROR4 do that as well
	if (!output(6) || ((cls == 1) && ((opcode & 0xfd) == 0x28)))
		info.flags |= OD_READ_EA;
	else if ((cls == 0) && (info.flags & OD_SEGMENT) && !(info.flags & OD_DIRECTION))
		info.flags |= OD_WRITE_EA;

	// XI is only defined for the instructions that use it; the others must not look like CMP, which writes nothing
	static const uint8_t alu[8] = { ALU_ADD, ALU_OR, ALU_ADC, ALU_SBB, ALU_AND, ALU_SUB, ALU_XOR, ALU_CMP };
	static const uint8_t shift[8] = { ALU_ROL, ALU_ROR, ALU_RCL, ALU_RCR, ALU_SHL, ALU_SHR, ALU_SHL, ALU_SAR };
	static const uint8_t unary[8] = { ALU_AND, ALU_AND, ALU_NOT, ALU_NEG, ALU_MUL, ALU_MUL, ALU_DIV, ALU_DIV };
	static const uint8_t incdec[8] = { ALU_INC, ALU_DEC, ALU_INC, ALU_DEC, ALU_INC, ALU_DEC, ALU_INC, ALU_DEC };
	uint8_t const *bank = nullptr;
	if (cls == 0)
	{
		if (((opcode < 0x40) && ((opcode & 7) < 6)) || ((opcode & 0xfc) == 0x80))
			bank = alu;
		else if (((opcode & 0xfe) == 0xc0) || ((opcode & 0xfc) == 0xd0))
			bank = shift;
		else if ((opcode & 0xfe) == 0xf6)
			bank = unary;
		else if (((opcode & 0xf0) == 0x40) || ((opcode & 0xfe) == 0xfe))
			bank = incdec;
	}
	for (int i = 0; i < 8; i++)
		info.alu[i] = bank ? bank[i] : uint8_t(ALU_PASS);
	return info;
}

void vx0mc_device::build_tables()
{
	// the fields are stored inverted except for F, W, E and the type; here the numbers of the field descriptions
	m_words = std::make_unique<microword []>(MICROCODE_COLUMNS * 4);
	for (int i = 0; i < MICROCODE_COLUMNS * 4; i++)
	{
		uint32_t const data = m_rom_microcode[i];
		auto const field = [data] (int first, int bits) { return uint8_t(BIT(~data, 29 - first - bits, bits)); };
		static const uint8_t sources[16] =
		{
			S1_ONES, S1_ZERO, S1_ZERO, S1_ZERO, S1_SIGMA, S1_Q, S1_ZERO, S1_OP2,
			R_AW, R_CW, R_DW, R_BW, R_SP, R_BP, R_IX, R_IY
		};

		microword &w = m_words[i];
		w.src1 = field(0, 5);
		w.dst1 = field(5, 5);
		if (w.src1 == S1_CONST)
		{
			// the constant takes the place of the second transfer
			w.src2 = field(11, 5);
			w.dst2 = D2_NULL;
		}
		else
		{
			w.src2 = sources[field(10, 4)];
			w.dst2 = field(14, 2);
		}
		w.f = BIT(data, 12);
		w.w = BIT(data, 11);
		w.e = BIT(data, 10);
		w.repeat = false;
		w.op = w.arg = 0;
		w.ec = EC_NONE;
		w.sr = SR_DEFAULT;
		if (!BIT(data, 9))
		{
			w.type = W_CONTROL;
			w.op = field(20, 4);
			if (w.op == IC_CALL)
			{
				w.arg = field(24, 5);
			}
			else
			{
				w.ec = field(24, 3);
				w.sr = field(27, 2);
			}
		}
		else if (!BIT(data, 8))
		{
			w.type = W_JUMP;
			w.op = field(21, 4);
			w.arg = field(25, 4);
		}
		else
		{
			w.type = W_ALU;
			w.op = field(21, 5);
			w.arg = R_TMPA + field(26, 2);
			w.repeat = !BIT(data, 0);
		}

		// a word of zeros moves IY to itself
		if ((w.src1 == R_IY) && (w.dst1 == R_IY))
			w.dst1 = D1_NULL;
		w.sigma = (w.src1 == S1_SIGMA) || ((w.src1 != S1_CONST) && (w.src2 == S1_SIGMA));
		w.opr = (w.src1 == R_OPR) || (w.dst1 == R_OPR);
		w.queue = ((w.src1 == S1_Q) ? 1 : 0) + (((w.src1 != S1_CONST) && (w.src2 == S1_Q)) ? 1 : 0);
	}

	m_columns = std::make_unique<uint16_t []>(0x2000);
	std::fill_n(&m_columns[0], 0x2000, NO_COLUMN);
	for (int term = 0; term < ACTIVATION_TERMS; term++)
	{
		if (term == (m_is_v30 ? TERM_INTR_V20 : TERM_INTR_V30))
			continue;
		uint16_t const mask = m_rom_activation[term * 2], match = m_rom_activation[term * 2 + 1];
		for (int i = 0; i < 0x2000; i++)
		{
			if ((i & mask) == match)
				m_columns[i] = term + ((term >= COLUMN_DEAD) ? 1 : 0);
		}
	}

	m_opcodes = std::make_unique<opcode_info []>(0x400);
	for (int i = 0; i < 0x400; i++)
		m_opcodes[i] = decode_opcode(i >> 8, i & 0xff);
}


//**************************************************************************
//  Device
//**************************************************************************

void vx0mc_device::device_start()
{
	build_tables();
	if (m_is_v30)
	{
		space(AS_PROGRAM).specific(m_program16);
		space(AS_IO).specific(m_io16);
	}
	else
	{
		space(AS_PROGRAM).specific(m_program8);
		space(AS_IO).specific(m_io8);
	}

	std::fill(std::begin(m_r), std::end(m_r), 0);
	std::fill(std::begin(m_queue), std::end(m_queue), 0);
	std::fill(std::begin(m_results), std::end(m_results), 0);
	m_r[R_PSW] = PSW_MD | PSW_ONES;
	m_icount = 0;
	m_intr = m_nmi_pending = false;
	m_poll = true;
	m_clock = 16;       // so that everything was long ago
	m_board_clock = 0;
	m_active = m_queued = request{ 0, 0, 0, false, false, false };
	reset_state();

	auto const set_ip = [this] (uint16_t value) { m_r[R_PC] = m_pfp = value; m_q_len = 0; m_debug_ip = value; };
	state_add<uint16_t>(VX0MC_IP, "IP", [this] () { return m_debug_ip; }, set_ip).formatstr("%04X");
	static char const *const names[] = { "AW", "CW", "DW", "BW", "SP", "BP", "IX", "IY" };
	static char const *const snames[] = { "DS1", "PS", "SS", "DS0" };
	for (int i = 0; i < 8; i++)
		state_add(VX0MC_AW + i, names[i], m_r[R_AW + i]).formatstr("%04X");
	for (int i = 0; i < 4; i++)
		state_add(VX0MC_DS1 + i, snames[i], m_r[R_DS1 + i]).formatstr("%04X");
	state_add(VX0MC_PSW, "PSW", m_r[R_PSW]).formatstr("%04X");
	state_add(VX0MC_TMPA, "TMPA", m_r[R_TMPA]).formatstr("%04X");
	state_add(VX0MC_TMPB, "TMPB", m_r[R_TMPB]).formatstr("%04X");
	state_add(VX0MC_TMPC, "TMPC", m_r[R_TMPC]).formatstr("%04X");
	state_add(VX0MC_LC, "LC", m_r[R_LC]).formatstr("%04X");
	state_add(VX0MC_DP, "DP", m_r[R_DP]).formatstr("%04X");
	state_add(VX0MC_OPR, "OPR", m_r[R_OPR]).formatstr("%04X");
	state_add(VX0MC_UPC, "UPC", m_upc).formatstr("%04X");
	state_add<uint32_t>(STATE_GENPC, "GENPC", [this] () { return ((m_r[R_PS] << 4) + m_debug_ip) & 0xfffff; }, [set_ip, this] (uint32_t value) { set_ip(value - (m_r[R_PS] << 4)); }).noshow();
	state_add<uint32_t>(STATE_GENPCBASE, "CURPC", [this] () { return ((m_r[R_PS] << 4) + m_debug_ip) & 0xfffff; }, [] (uint32_t) { }).noshow();
	state_add(STATE_GENFLAGS, "GENFLAGS", m_r[R_PSW]).formatstr("%10s").noshow();

	save_item(NAME(m_clock));
	save_item(NAME(m_io_wait_cfg));
	save_item(NAME(m_r));
	save_item(NAME(m_psw_next));
	save_item(NAME(m_decode_psw));
	save_item(NAME(m_psw_pending));
	save_item(NAME(m_md_writable));
	save_item(NAME(m_opcode));
	save_item(NAME(m_modrm));
	save_item(NAME(m_opcode_index));
	save_item(NAME(m_extended));
	save_item(NAME(m_native));
	save_item(NAME(m_word));
	save_item(NAME(m_repeat_prefix));
	save_item(NAME(m_segment_override));
	save_item(NAME(m_default_segment));
	save_item(NAME(m_prefix_count));
	save_item(NAME(m_locked));
	save_item(NAME(m_op1_kind));
	save_item(NAME(m_op1));
	save_item(NAME(m_op2_kind));
	save_item(NAME(m_op2));
	save_item(NAME(m_xi));
	save_item(NAME(m_disp_bytes));
	save_item(NAME(m_disp_read));
	save_item(NAME(m_ea_delay));
	save_item(NAME(m_disp_stalled));
	save_item(NAME(m_ea_write_prepared));
	save_item(NAME(m_disp));
	save_item(NAME(m_ea));
	save_item(NAME(m_started));
	save_item(NAME(m_end));
	save_item(NAME(m_debug_ip));
	save_item(NAME(m_loader));
	save_item(NAME(m_micro_state));
	save_item(NAME(m_suspended));
	save_item(NAME(m_branch_delay));
	save_item(NAME(m_repeat_delay));
	save_item(NAME(m_group_delay));
	save_item(NAME(m_busy_at_end));
	save_item(NAME(m_wait_bytes));
	save_item(NAME(m_upc));
	save_item(NAME(m_next_upc));
	save_item(NAME(m_last_upc));
	save_item(NAME(m_alu));
	save_item(NAME(m_alu_tmp));
	save_item(NAME(m_adjust));
	save_item(NAME(m_alu_repeat_flags));
	save_item(NAME(m_adjust_carry));
	save_item(NAME(m_adjust_aux));
	save_item(NAME(m_alu_zero));
	save_item(NAME(m_div_negative));
	save_item(NAME(m_abs_negative));
	save_item(NAME(m_positive));
	save_item(NAME(m_div_high));
	save_item(NAME(m_alu_flags));
	save_item(NAME(m_alu_mask));
	save_item(NAME(m_alu_old_tmpb));
	save_item(NAME(m_nmi_pending));
	save_item(NAME(m_nmi_sampled));
	save_item(NAME(m_nmi_at_retirement));
	save_item(NAME(m_intr));
	save_item(NAME(m_intr_line));
	save_item(NAME(m_intr_sampled));
	save_item(NAME(m_poll));
	save_item(NAME(m_segment_shadow));
	save_item(NAME(m_instruction_trap));
	save_item(NAME(m_trap_pending));
	save_item(NAME(m_interrupt_entry));
	save_item(NAME(m_boundary_valid));
	save_item(NAME(m_boundary_brk));
	save_item(NAME(m_boundary_ie));
	save_item(NAME(m_boundary));
	save_item(NAME(m_boundary_clock));
	save_item(NAME(m_halted));
	save_item(NAME(m_halt_bus));
	save_item(NAME(m_halt_wake));
	save_item(NAME(m_halt_nmi_wait));
	save_item(NAME(m_halt_bus_clock));
	save_item(NAME(m_halt_wake_clock));
	save_item(NAME(m_halt_phase));
	save_item(NAME(m_halt_fetch_clocks));
	save_item(NAME(m_halt_refill_delay));
	save_item(NAME(m_vector_access));
	save_item(NAME(m_second_inta));
	save_item(NAME(m_queue));
	save_item(NAME(m_q_head));
	save_item(NAME(m_q_len));
	save_item(NAME(m_qop));
	save_item(NAME(m_qbyte));
	save_item(NAME(m_next_qop));
	save_item(NAME(m_next_qbyte));
	save_item(NAME(m_pending_data));
	save_item(NAME(m_pending_len));
	save_item(NAME(m_publish_delay));
	save_item(NAME(m_pfp));
	save_item(NAME(m_fetch_delay));
	save_item(NAME(m_suspend_delay));
	save_item(NAME(m_prefetch_suspended));
	save_item(NAME(m_flush_wait));
	save_item(NAME(m_flush_delay));
	save_item(NAME(m_flush_target));
	save_item(NAME(m_flush_from_operand));
	save_item(NAME(m_flush_from_alu));
	save_item(NAME(m_flush_overlap));
	save_item(NAME(m_suspend_after_flush));
	save_item(NAME(m_tstate));
	save_item(NAME(m_status));
	save_item(NAME(m_bus_fetch));
	save_item(NAME(m_bus_write));
	save_item(NAME(m_bus_io));
	save_item(NAME(m_bus_inta));
	save_item(NAME(m_fetch_generation));
	save_item(NAME(m_bus_generation));
	save_item(NAME(m_bus_bytes));
	save_item(NAME(m_bus_idle));
	save_item(NAME(m_bus_address));
	save_item(NAME(m_bus_data));
	save_item(NAME(m_ad));
	save_item(NAME(m_ube));
	save_item(NAME(m_accessed));
	save_item(NAME(m_wait_states));
	save_item(NAME(m_io_wait));
	save_item(NAME(m_dma_wait));
	save_item(NAME(m_dma_wait_last));
	save_item(NAME(m_active.segment));
	save_item(NAME(m_active.offset));
	save_item(NAME(m_active.bytes));
	save_item(NAME(m_active.write));
	save_item(NAME(m_active.io));
	save_item(NAME(m_active.inta));
	save_item(NAME(m_queued.segment));
	save_item(NAME(m_queued.offset));
	save_item(NAME(m_queued.bytes));
	save_item(NAME(m_queued.write));
	save_item(NAME(m_queued.io));
	save_item(NAME(m_queued.inta));
	save_item(NAME(m_request));
	save_item(NAME(m_request_queued));
	save_item(NAME(m_request_delay));
	save_item(NAME(m_reserve_delay));
	save_item(NAME(m_queued_delay));
	save_item(NAME(m_bytes_done));
	save_item(NAME(m_request_data));
	save_item(NAME(m_write_accepted));
	save_item(NAME(m_write_waited));
	save_item(NAME(m_write_lookahead));
	save_item(NAME(m_write_data));
	save_item(NAME(m_queued_data));
	save_item(NAME(m_write_ready));
	save_item(NAME(m_queued_ready));
	save_item(NAME(m_queued_forward));
	save_item(NAME(m_supplying));
	save_item(NAME(m_opr_valid));
	save_item(NAME(m_opr_latch));
	save_item(NAME(m_results));
	save_item(NAME(m_result_head));
	save_item(NAME(m_result_count));
	save_item(NAME(m_dp_pending));
	save_item(NAME(m_ps_pending));
	save_item(NAME(m_dp_clock));
	save_item(NAME(m_opr_clock));
	save_item(NAME(m_ps_clock));
	save_item(NAME(m_pc_clock));
	save_item(NAME(m_previous_ps));

	set_icountptr(m_icount);
}

// everything but the registers and the pins
void vx0mc_device::reset_state()
{
	m_psw_next = 0;
	m_decode_psw = m_r[R_PSW];
	m_psw_pending = m_md_writable = false;

	m_opcode = m_modrm = 0;
	m_opcode_index = 0;
	m_native = m_word = true;
	m_op1_kind = m_op2_kind = OP_WORD;
	m_op1 = m_op2 = 0;
	m_disp_bytes = m_disp_read = m_ea_delay = 0;
	m_disp_stalled = false;
	m_disp = m_ea = 0;
	m_debug_ip = m_r[R_PC];

	m_branch_delay = m_repeat_delay = m_group_delay = false;
	m_wait_bytes = 0;
	m_upc = m_next_upc = 0;
	m_last_upc = 0xffff;

	m_adjust = ALU_PASS;
	m_adjust_carry = m_adjust_aux = false;
	m_alu_zero = m_div_negative = m_abs_negative = false;
	m_div_high = 0;
	m_alu_flags = m_alu_mask = m_alu_old_tmpb = 0;

	m_nmi_pending = m_nmi_sampled = m_nmi_at_retirement = false;
	m_intr_line = m_intr_sampled = false;
	m_segment_shadow = m_instruction_trap = m_trap_pending = m_interrupt_entry = false;
	m_boundary_valid = m_boundary_brk = false;
	m_boundary_ie = true;
	m_boundary = INT_NONE;
	m_boundary_clock = 0;
	m_halted = m_halt_bus = m_halt_wake = m_halt_nmi_wait = false;
	m_halt_bus_clock = m_halt_wake_clock = 0;
	m_halt_phase = TS_TI;
	m_halt_fetch_clocks = m_halt_refill_delay = 0;
	m_second_inta = false;

	m_q_head = m_q_len = 0;
	m_qop = m_next_qop = QS_IDLE;
	m_qbyte = m_next_qbyte = 0;
	m_pending_data = 0;
	m_pending_len = m_publish_delay = 0;
	m_pfp = m_r[R_PC];
	m_fetch_delay = m_suspend_delay = 0;
	m_prefetch_suspended = false;
	m_flush_wait = F_NONE;
	m_flush_delay = 0;
	m_flush_target = 0;
	m_flush_from_operand = m_flush_from_alu = m_flush_overlap = m_suspend_after_flush = false;

	m_tstate = TS_TI;
	m_status = BS_PASV;
	m_bus_fetch = m_bus_write = m_bus_io = m_bus_inta = false;
	m_fetch_generation = m_bus_generation = 0;
	m_bus_bytes = m_bus_idle = 0;
	m_bus_address = 0;
	m_bus_data = m_ad = 0;
	m_ube = m_accessed = false;
	m_wait_states = m_io_wait = 0;
	m_dma_wait = m_dma_wait_last = false;

	m_request = m_request_queued = false;
	m_request_delay = m_reserve_delay = m_queued_delay = 0;
	m_bytes_done = 0;
	m_request_data = 0;
	m_write_accepted = m_write_waited = m_write_lookahead = false;
	m_write_data = m_queued_data = 0;
	m_queued_ready = m_queued_forward = false;
	m_ps_pending = false;
	m_dp_clock = m_opr_clock = m_ps_clock = m_pc_clock = m_clock - 16;
	m_previous_ps = m_r[R_PS];

	clear_instruction();
}

void vx0mc_device::device_reset()
{
	reset_state();

	// the microcode sets the registers
	m_alu = ALU_PASS;
	m_prefetch_suspended = true;
	m_started = m_interrupt_entry = true;
	m_upc = MC_RESET;
	m_loader = L_EXECUTE;
	m_r[R_PC] = m_debug_ip = 0;
}

void vx0mc_device::execute_set_input(int inputnum, int state)
{
	switch (inputnum)
	{
	case INPUT_LINE_NMI:
		if (state != CLEAR_LINE)
			m_nmi_pending = true;
		break;
	case INPUT_LINE_IRQ0:
		m_intr = state != CLEAR_LINE;
		break;
	case NEC_INPUT_LINE_POLL:
		m_poll = state != CLEAR_LINE;
		break;
	}
}

void vx0mc_device::state_string_export(const device_state_entry &entry, std::string &str) const
{
	if (entry.index() == STATE_GENFLAGS)
	{
		uint16_t const f = m_r[R_PSW];
		str = string_format("%c%c%c%c%c%c%c%c%c%c",
				(f & PSW_MD) ? 'N' : 'E', (f & PSW_V) ? 'V' : '.', (f & PSW_DIR) ? 'D' : '.', (f & PSW_IE) ? 'I' : '.',
				(f & PSW_BRK) ? 'B' : '.', (f & PSW_S) ? 'S' : '.', (f & PSW_Z) ? 'Z' : '.',
				(f & PSW_AC) ? 'A' : '.', (f & PSW_P) ? 'P' : '.', (f & PSW_CY) ? 'C' : '.');
	}
}


//**************************************************************************
//  Registers and operands
//**************************************************************************

void vx0mc_device::set_reg8(int r, uint8_t data)
{
	// CMP A in 8080 mode writes to A
	if (!m_native && (m_xi == ALU_CMP) && !r)
		return;
	uint16_t &reg = m_r[R_AW + (r & 3)];
	reg = (r & 4) ? ((reg & 0x00ff) | (data << 8)) : ((reg & 0xff00) | data);
}

void vx0mc_device::set_segment(int r, uint16_t data, bool from_operand)
{
	if (r == R_PS)
	{
		// the bus unit sees it a clock later
		m_previous_ps = m_r[R_PS];
		m_ps_clock = m_clock;
		m_ps_pending = from_operand;
	}
	m_r[r] = data;
}

void vx0mc_device::set_psw(uint16_t data)
{
	m_psw_next = (data & (PSW_ALU | PSW_BRK | PSW_IE | PSW_DIR)) | PSW_ONES | (m_md_writable ? (data & PSW_MD) : PSW_MD);
	m_psw_pending = true;
}

uint16_t vx0mc_device::read_operand(uint8_t kind, uint8_t index)
{
	switch (kind)
	{
	case OP_WORD:
		return m_r[R_AW + index];
	case OP_BYTE:
		return reg8(index);
	case OP_SEGMENT:
		return m_r[index & 3];
	default:
		{
			// a completed read is visible before F takes it over
			uint16_t const opr = read_opr();
			return m_result_count ? m_results[m_result_head] : opr;
		}
	}
}

void vx0mc_device::write_operand(uint8_t kind, uint8_t index, uint16_t data)
{
	if (m_xi == ALU_CMP)
		return;
	switch (kind)
	{
	case OP_WORD:
		m_r[R_AW + index] = data;
		break;
	case OP_BYTE:
		set_reg8(index, data);
		break;
	case OP_SEGMENT:
		set_segment(index & 3, data, false);
		break;
	default:
		write_opr(data);
		break;
	}
}


//**************************************************************************
//  Queue
//**************************************************************************

void vx0mc_device::enqueue(uint8_t data)
{
	m_suspended = false;
	m_queue[(m_q_head + m_q_len) % std::size(m_queue)] = data;
	m_q_len++;
}

void vx0mc_device::publish_prefetch()
{
	for (int i = 0; i < m_pending_len; i++)
		enqueue(m_pending_data >> (i * 8));
	m_pending_len = m_publish_delay = 0;
}

uint8_t vx0mc_device::read_queue(bool first, bool microcode)
{
	uint8_t const data = queue_byte();
	m_q_head = (m_q_head + 1) % std::size(m_queue);
	m_q_len--;

	// The bytes in the queue, those on their way to it and those of a fetch in progress.  When the read makes room for
	// another fetch, that starts when the queue status has reached the bus unit and the queue has got its data.
	int const reserved = ((m_tstate != TS_TI) && m_bus_fetch && (m_bus_generation == m_fetch_generation)) ? m_bus_bytes : 0;
	if ((m_q_len + m_pending_len + reserved) == prefetch_limit(m_pfp + reserved))
	{
		bool const qs_at_t4 = microcode && reserved && (m_tstate == TS_T4);
		int const publish = qs_at_t4 ? 3 : m_publish_delay;
		m_fetch_delay = std::max<int>(m_fetch_delay, std::max(microcode ? 1 : 0, publish) + 1);
	}

	m_r[R_PC]++;
	m_qop = first ? QS_FIRST : QS_SUBSEQUENT;
	m_qbyte = data;
	return data;
}

// the microcode gets the data a clock before the loader, and its reads show up on the queue status a clock later
uint8_t vx0mc_device::read_queue_microcode()
{
	if (!m_q_len && (m_publish_delay == 1))
		publish_prefetch();
	uint8_t const qop = m_qop, qbyte = m_qbyte;
	uint8_t const data = read_queue(false, true);
	m_next_qop = m_qop;
	m_next_qbyte = m_qbyte;
	m_qop = qop;
	m_qbyte = qbyte;
	return data;
}

// The bus unit sees SUSP after two clocks and acknowledges it a clock later.  A fetch that has been selected starts.
void vx0mc_device::suspend_prefetch()
{
	m_halt_bus = false;
	if ((m_flush_wait != F_NONE) && m_flush_overlap)
		m_suspend_after_flush = true;
	else
		m_suspend_delay = 3;
}

void vx0mc_device::sample_flush_interrupt(bool end)
{
	if (end && !m_request && !m_vector_access)
		sample_boundary(false);
}

bool vx0mc_device::flush_ready(bool end, bool operand)
{
	sample_flush_interrupt(end);
	if (m_flush_wait == F_NONE)
	{
		if (!operand && (!end || boundary_has_interrupt()))
			return true;
		// a conditional branch reads PC together with SUSP, so an idle bus unit is ready early
		if (end && !operand && (m_suspend_delay == 1) && (m_bus_idle >= 2) && ((m_clock - m_pc_clock) == 2))
			return true;
		if (!m_suspend_delay && (!m_prefetch_suspended || (m_tstate == TS_TI) || !m_bus_fetch))
			return true;
	}
	m_micro_state = M_WAIT_PREFETCH;
	return false;
}

void vx0mc_device::flush_prefetch(bool from_operand, bool from_alu, bool end)
{
	bool const needs_suspend = !m_suspend_delay && !m_prefetch_suspended;
	bool const posted = !end && !from_operand;
	bool const fetching = (m_tstate != TS_TI) && m_bus_fetch;
	bool const overlap = end && !from_operand && boundary_has_interrupt() && (!needs_suspend || fetching || (m_boundary != INT_INTR));
	bool const wait_for_suspend = !needs_suspend && overlap && (m_suspend_delay || fetching);
	if (needs_suspend || posted || wait_for_suspend)
	{
		if (needs_suspend)
			suspend_prefetch();
		// keep the target until the old fetch is over
		m_flush_overlap = overlap;
		if (wait_for_suspend)
		{
			m_flush_wait = F_SUSPEND;
			m_flush_delay = m_suspend_delay;
		}
		else
		{
			bool const early = (!from_operand && m_bus_idle) || (end && from_alu && !fetching && !m_pending_len);
			m_flush_wait = early ? F_EARLY : F_ARBITRATION;
			m_flush_delay = end ? 2 : 3;
		}
		m_flush_target = m_r[R_PC];
		m_flush_from_operand = from_operand;
		m_flush_from_alu = from_alu;
		return;
	}
	complete_flush(m_r[R_PC], from_operand, from_alu);
}

void vx0mc_device::complete_flush(uint16_t target, bool from_operand, bool from_alu)
{
	m_suspended = false;
	from_operand = from_operand || (m_ps_pending && ((m_clock - m_ps_clock) < 3));
	m_ps_pending = false;
	m_q_head = m_q_len = 0;
	m_pending_len = m_publish_delay = 0;
	m_pfp = target;
	m_fetch_generation++;
	m_prefetch_suspended = false;
	m_suspend_delay = 0;

	// a target from OPR reaches the bus unit a clock later, one from the ALU that needed PC goes through the adder
	bool const late_pc = from_alu && ((m_clock - m_pc_clock) < 3);
	m_fetch_delay = from_operand ? 2 : late_pc ? 1 : 0;
	if (from_operand || (late_pc && (m_bus_idle <= 1)))
		m_next_qop = QS_EMPTY;
	else
		m_qop = QS_EMPTY;
}


//**************************************************************************
//  Operand transfers
//**************************************************************************

// takes over the data of the oldest read
void vx0mc_device::latch_opr()
{
	if (m_result_count)
	{
		m_opr_latch = false;
		m_r[R_OPR] = m_results[m_result_head];
		m_opr_valid = true;
		m_opr_clock = m_clock;
		m_result_head = (m_result_head + 1) % std::size(m_results);
		m_result_count--;
	}
}

void vx0mc_device::write_opr(uint16_t data)
{
	m_r[R_OPR] = data;
	m_opr_valid = true;
	m_opr_clock = m_clock;
	if (m_request && m_active.write && !m_write_ready)
		supply_write_data();
}

void vx0mc_device::supply_write_data()
{
	m_suspended = false;
	m_write_data = m_r[R_OPR];
	m_write_ready = true;
	m_opr_valid = false;
	m_supplying = false;
}

// seg = SR field of the microinstruction
void vx0mc_device::request_transfer(int seg, bool write, int delay)
{
	// an address and data that have been ready for a while have reached the bus unit already
	if ((delay == 2) && write && m_dp_pending && ((m_clock - m_dp_clock) >= 2) && m_opr_valid && ((m_clock - m_opr_clock) >= 2))
		delay--;
	m_dp_pending = false;

	request r;
	r.offset = m_r[R_DP];
	r.bytes = m_word ? 2 : 1;
	r.write = write;
	r.io = (seg == SR_NONE) && !m_vector_access;
	r.inta = false;
	switch (seg)
	{
	case SR_DS1: r.segment = m_r[R_DS1]; break;
	case SR_NONE: r.segment = 0; break;
	case SR_SS: r.segment = m_r[R_SS]; break;
	default: r.segment = m_r[(m_segment_override != SEG_NONE) ? m_segment_override : m_default_segment]; break;
	}

	if (m_request)
	{
		m_queued = r;
		m_queued_delay = delay;
		m_queued_data = m_r[R_OPR];
		m_queued_ready = write && m_opr_valid;
		m_queued_forward = write && !m_active.write && !m_opr_valid;
		if (write)
			m_opr_valid = false;
		m_request_queued = true;
		m_supplying = false;
		return;
	}
	begin_request(r, delay);
}

void vx0mc_device::request_inta()
{
	m_word = true;
	begin_request(request{ 0, 0, 2, false, false, true }, 2);
}

void vx0mc_device::begin_request(request const &r, int delay)
{
	m_active = r;
	// a write right behind another one keeps the bus
	bool const reserve_early = r.write && m_write_accepted && m_write_lookahead;
	m_request_delay = delay;
	m_reserve_delay = (delay && !reserve_early) ? (delay - 1) : delay;
	m_write_accepted = false;
	m_bytes_done = 0;
	m_request_data = 0;
	m_write_ready = false;
	m_request = true;
	if (!r.write)
		m_supplying = false;
	else if (m_opr_valid)
		supply_write_data();
	else
		m_supplying = true;
}

// F waits for the data of a read or until the bus unit has taken a write
bool vx0mc_device::operand_ready()
{
	if (m_result_count || (!m_request_queued && (!m_request || m_write_accepted)) || m_supplying)
		return true;
	m_micro_state = M_WAIT_OPERAND;
	m_suspended = true;
	return false;
}

bool vx0mc_device::slot_ready()
{
	if (!m_request_queued)
		return true;
	m_micro_state = M_WAIT_SLOT;
	m_suspended = true;
	return false;
}

// writes the result back if the destination is in memory
void vx0mc_device::commit_operand()
{
	if (!m_native)
	{
		if (m_op2_kind == OP_MEMORY)
			request_transfer(SR_DEFAULT, true);
		return;
	}
	bool const memory = (m_op1_kind == OP_MEMORY) || (!(m_opcodes[m_opcode_index].flags & OD_DIRECTION) && (m_op2_kind == OP_MEMORY));
	if (!memory || (m_xi == ALU_CMP))
		return;
	if (m_ea_write_prepared)
	{
		m_ea_write_prepared = false;
		return;
	}
	write_dp(m_ea);
	request_transfer(SR_DEFAULT, true);
}


//**************************************************************************
//  Bus unit
//**************************************************************************

uint16_t vx0mc_device::bus_read(uint8_t status, uint32_t addr, int bytes)
{
	if (status == BS_IOR)
	{
		if (!m_is_v30)
			return m_io8.read_byte(addr & 0xffff);
		return (bytes == 2) ? m_io16.read_word(addr & 0xffff) : m_io16.read_byte(addr & 0xffff);
	}
	if (!m_is_v30)
		return m_program8.read_byte(addr);
	return (bytes == 2) ? m_program16.read_word(addr) : m_program16.read_byte(addr);
}

void vx0mc_device::bus_write(uint8_t status, uint32_t addr, uint16_t data, int bytes)
{
	if (status == BS_IOW)
	{
		if (!m_is_v30)
			m_io8.write_byte(addr & 0xffff, data);
		else if (bytes == 2)
			m_io16.write_word(addr & 0xffff, data);
		else
			m_io16.write_byte(addr & 0xffff, data);
	}
	else
	{
		if (!m_is_v30)
			m_program8.write_byte(addr, data);
		else if (bytes == 2)
			m_program16.write_word(addr, data);
		else
			m_program16.write_byte(addr, data);
	}
}

// puts data on the byte lanes of the bus cycle; the other lane keeps the address
void vx0mc_device::drive(uint16_t data)
{
	int const shift = (m_is_v30 && (m_bus_address & 1)) ? 8 : 0;
	uint16_t const mask = (m_bus_bytes == 2) ? 0xffff : (0xff << shift);
	m_ad = (m_ad & ~mask) | ((data << shift) & mask);
}

// does the bus cycle in the address space
uint16_t vx0mc_device::transfer_data()
{
	if (m_bus_inta)
	{
		// the second of the two acknowledge cycles reads the vector; on the V20 they are the two bytes of one transfer
		bool const second = m_second_inta;
		m_second_inta = !second;
		return second ? (0xff00 | (standard_irq_callback(0, ((m_r[R_PS] << 4) + m_debug_ip) & 0xfffff) & 0xff)) : 0xffff;
	}
	if (m_bus_write)
	{
		uint16_t const data = m_write_data >> (m_bytes_done * 8);
		bus_write(m_bus_io ? BS_IOW : BS_MEMW, m_bus_address, data, m_bus_bytes);
		return data;
	}
	return bus_read(m_bus_fetch ? BS_CODE : m_bus_io ? BS_IOR : BS_MEMR, m_bus_address, m_bus_bytes);
}

bool vx0mc_device::ea_reserves_bus() const
{
	if ((m_loader != L_EA_DELAY) || !(m_opcodes[m_opcode_index].flags & (OD_READ_EA | OD_WRITE_EA)))
		return false;
	return m_ea_delay <= (((m_disp_bytes == 1) && !m_disp_stalled) ? 1 : 2);
}

void vx0mc_device::start_bus_cycle(bool fetch_ready, int request_delay)
{
	if (m_request && !request_delay && (m_bus_idle != 1))
	{
		m_bus_fetch = false;
		m_bus_write = m_active.write;
		m_bus_io = m_active.io;
		m_bus_inta = m_active.inta;
		m_bus_address = ((m_active.segment << 4) + uint16_t(m_active.offset + m_bytes_done)) & (m_bus_io ? 0xffff : 0xfffff);
		m_bus_bytes = transfer_width(m_bus_address, m_active.bytes - m_bytes_done);
		m_status = m_bus_inta ? BS_INTA : m_bus_io ? (m_bus_write ? BS_IOW : BS_IOR) : (m_bus_write ? BS_MEMW : BS_MEMR);
		m_tstate = TS_T1;
	}
	else if (fetch_ready && !m_prefetch_suspended && !(m_request && (request_delay <= m_reserve_delay))
			&& ((m_q_len + m_pending_len) <= prefetch_limit(m_pfp)) && !ea_reserves_bus())
	{
		m_bus_fetch = true;
		m_bus_write = m_bus_io = m_bus_inta = false;
		m_bus_address = ((((m_clock - m_ps_clock) == 1) ? m_previous_ps : m_r[R_PS]) << 4) + m_pfp;
		m_bus_address &= 0xfffff;
		m_bus_bytes = transfer_width(m_pfp, 2);
		m_bus_generation = m_fetch_generation;
		m_status = BS_CODE;
		m_tstate = TS_T1;
	}
}

// HALT is on the status lines for a clock, followed by the rest of a bus cycle without a transfer
void vx0mc_device::tick_halt()
{
	if (m_halt_bus && (m_clock >= m_halt_bus_clock) && m_bus_idle)
	{
		m_halt_bus = false;
		m_halt_phase = TS_T1;
		m_ube = false;
	}
	if (m_halt_phase == TS_TI)
	{
		m_status = BS_PASV;
		return;
	}
	m_status = (m_halt_phase == TS_T1) ? BS_HALT : BS_PASV;
	if (m_trace)
	{
		m_pins.tstate = m_halt_phase;
		m_pins.ale = m_halt_phase == TS_T1;
		m_pins.bus = m_status;
		m_pins.ube = m_ube;
	}
	m_halt_phase = (m_halt_phase == TS_T4) ? uint8_t(TS_TI) : (m_halt_phase + 1);
}

void vx0mc_device::tick_biu()
{
	if (m_suspend_delay && (--m_suspend_delay <= 1))
		m_prefetch_suspended = true;
	bool const fetch_ready = !m_fetch_delay;
	if (m_fetch_delay)
		m_fetch_delay--;
	if (m_request_queued && m_queued_delay)
		m_queued_delay--;
	int const request_delay = m_request_delay;
	if (m_request_delay)
		m_request_delay--;

	if (m_tstate == TS_TI)
	{
		start_bus_cycle(fetch_ready, request_delay);
		if (m_tstate == TS_TI)
		{
			tick_halt();
			if (m_bus_idle < 2)
				m_bus_idle++;
			return;
		}
		m_halt_phase = TS_TI;
		m_ube = m_is_v30 && ((m_bus_bytes == 2) || (m_bus_address & 1));
	}
	m_bus_idle = 0;

	if (m_trace)
	{
		m_pins.tstate = m_tstate;
		m_pins.ale = m_tstate == TS_T1;
		m_pins.addr = m_bus_address;
		m_pins.bus = ((m_tstate == TS_T1) || (m_tstate == TS_T2)) ? m_status : uint8_t(BS_PASV);
		m_pins.ube = m_ube;
	}

	switch (m_tstate)
	{
	case TS_T1:
		m_ad = m_bus_address;
		m_tstate = TS_T2;
		break;

	case TS_T2:
		m_accessed = false;
		m_wait_states = m_io_wait = 0;
		m_tstate = TS_T3;
		break;

	case TS_T3:
	case TS_TW:
		// Memory is accessed at the start of the data phase, to learn its wait states: a device asks for them with
		// adjust_icount(), which advances total_cycles().  I/O devices see the access at the end of the last T3 or
		// TW, like on i8088mc.
		if (!m_accessed)
		{
			if (m_bus_write && !m_write_ready)
				supply_write_data();
			if (m_bus_io)
			{
				m_io_wait = m_io_wait_cfg;
			}
			else
			{
				u64 const total = total_cycles();
				m_bus_data = transfer_data();
				int const waits = int(total_cycles() - total);
				if (waits > 0)
				{
					m_wait_states = waits;
					m_icount += waits;
				}
			}
			m_accessed = true;
		}
		if (!bus_ready())
		{
			if (m_wait_states)
				m_wait_states--;
			if (m_io_wait && !m_dma_wait && !m_dma_wait_last)
				m_io_wait--;
			m_tstate = TS_TW;
			break;
		}
		if (m_bus_io)
			m_bus_data = transfer_data();
		if (m_bus_write)
		{
			m_write_accepted = (m_bytes_done + m_bus_bytes) == m_active.bytes;
			m_suspended = false;
		}
		drive(m_bus_data);
		if (m_trace)
			m_pins.data = m_ad;
		m_status = BS_PASV;
		m_tstate = TS_T4;
		break;

	case TS_T4:
		complete_bus_cycle();
		break;
	}
}

void vx0mc_device::complete_bus_cycle()
{
	m_tstate = TS_TI;
	m_suspended = false;
	if (m_bus_fetch)
	{
		if (m_bus_generation == m_fetch_generation)
		{
			m_pending_data = m_bus_data;
			m_pending_len = m_bus_bytes;
			m_publish_delay = 2;
			m_pfp += m_bus_bytes;
		}
		return;
	}

	if (!m_bus_write)
	{
		// a byte from memory comes with what is on the other half of the bus
		if ((m_active.bytes == 1) && !m_bus_io && !m_bus_inta)
			m_request_data = !m_is_v30 ? (0xff00 | m_bus_data) : (m_bus_address & 1) ? swapendian_int16(m_ad) : m_ad;
		else
			m_request_data |= ((m_bus_bytes == 2) ? m_bus_data : (m_bus_data & 0xff)) << (m_bytes_done * 8);
	}
	m_bytes_done += m_bus_bytes;
	if (m_bytes_done != m_active.bytes)
		return;

	if (!m_bus_write && (m_result_count < std::size(m_results)))
	{
		m_results[(m_result_head + m_result_count) % std::size(m_results)] = m_request_data;
		m_result_count++;
	}
	m_request = false;
	if (m_request_queued)
	{
		m_request_queued = false;
		if (m_queued_forward)
		{
			// the data read is written to another place (MOVBK, INM, OUTM)
			latch_opr();
			m_queued_data = m_r[R_OPR];
			m_queued_ready = true;
		}
		begin_request(m_queued, m_queued_delay);
		m_reserve_delay = 1;
		if (m_active.write && m_queued_ready)
		{
			m_write_data = m_queued_data;
			m_write_ready = true;
			m_opr_valid = false;
			m_supplying = false;
		}
	}
}


//**************************************************************************
//  ALU
//**************************************************************************

// K: ones, the mask of a bit or the correction of the decimal adjustments
uint16_t vx0mc_device::adjust_constant()
{
	if (m_alu == ALU_BITM)
		return do_alu();
	if ((m_alu != ALU_ADJD) && (m_alu != ALU_ADJA))
		return 0xffff;

	m_adjust = m_alu;
	bool const decimal = m_alu == ALU_ADJD;
	uint8_t const data = m_r[m_native ? R_TMPB : R_TMPA];
	uint16_t const psw = m_r[R_PSW];
	m_adjust_aux = (psw & PSW_AC) || ((data & 0x0f) > 9);
	m_adjust_carry = decimal ? ((psw & PSW_CY) || (data > ((psw & PSW_AC) ? 0x9f : 0x99))) : m_adjust_aux;
	return (m_adjust_aux ? 0x06 : 0x00) | ((decimal && m_adjust_carry) ? 0x60 : 0x00);
}

void vx0mc_device::setup_alu(uint8_t op, uint8_t tmp, bool repeat, bool flags)
{
	if (op == ALU_XI)
		op = m_xi;

	uint32_t const mask = word_mask();
	if ((op == ALU_MUL) && repeat)
	{
		// The partial sum (SIGMA) or the old partial product, depending on the lowest bit of tmpa, goes to tmpb,
		// and both are shifted right.  A byte multiplication shifts the halves of tmpa independently.
		uint32_t const high = (m_r[R_TMPA] & 1) ? ((m_r[R_TMPB] & mask) | ((m_alu_flags & PSW_CY) ? (mask + 1) : 0)) : (m_alu_old_tmpb & mask);
		m_r[R_TMPA] = ((m_r[R_TMPA] >> 1) & (m_word ? 0x7fff : 0x7f7f)) | ((high & 1) ? (m_word ? 0x8000 : 0x8080) : 0);
		m_r[R_TMPB] = high >> 1;
	}
	else if (op == ALU_DIV)
	{
		m_div_negative = m_alu_flags & PSW_CY;
		uint16_t quotient_bit = m_div_negative ? 0 : 1;
		if (repeat)
		{
			if (m_alu == ALU_PASS)
			{
				// INS shifts with DIV; the first step shifts in a zero
				m_r[R_TMPB] = m_alu_old_tmpb;
				quotient_bit = 0;
			}
			int32_t const partial = int32_t(m_r[R_TMPB] & mask) - (m_div_negative ? int32_t(mask + 1) : 0);
			int32_t const shifted = partial * 2 + ((m_r[R_TMPA] & word_sign()) ? 1 : 0);
			m_r[R_TMPB] = shifted & mask;
			m_div_high = shifted - int32_t(shifted & mask);
		}
		else if (m_div_negative)
		{
			// corrects the remainder
			m_r[R_TMPB] = (m_r[R_TMPB] + m_r[tmp]) & mask;
		}
		m_r[R_TMPA] = ((m_r[R_TMPA] << 1) | quotient_bit) & mask;
	}

	m_alu = op;
	m_alu_tmp = tmp;
	m_alu_repeat_flags = repeat && flags;
	if (repeat)
	{
		if (--m_r[R_LC])
			m_next_upc = m_upc;
		else if ((op == ALU_ROL12) || (!flags && (op >= ALU_ROL) && (op <= ALU_SAR)))
			m_r[tmp] = do_alu();
		if (!m_r[R_LC])
			m_repeat_delay = true;
	}
}

// SIGMA
uint16_t vx0mc_device::do_alu()
{
	bool const word = m_word || (m_alu == ALU_INC2) || (m_alu == ALU_DEC2);
	uint32_t const mask = word ? 0xffff : 0xff;
	uint32_t const sign = word ? 0x8000 : 0x80;
	uint32_t const a = m_r[R_TMPB];
	uint32_t const b = m_r[m_alu_tmp];
	uint32_t const cy = m_r[R_PSW] & PSW_CY;
	bool carry = false, overflow = false, aux = false;
	uint32_t result = b;

	m_alu_old_tmpb = a;
	m_alu_mask = PSW_ALU;

	auto const add =
			[&] (uint32_t c)
			{
				result = a + b + c;
				carry = ((a & mask) + (b & mask) + c) > mask;
				overflow = ~(a ^ b) & (a ^ result) & sign;
				aux = (a ^ b ^ result) & 0x10;
			};
	auto const sub =
			[&] (uint32_t c)
			{
				result = a - b - c;
				carry = (a & mask) < ((b & mask) + c);
				overflow = (a ^ b) & (a ^ result) & sign;
				aux = (a ^ b ^ result) & 0x10;
			};
	auto const step =
			[&] (int n)
			{
				result = b + n;
				overflow = (b & mask) == ((n > 0) ? (sign - 1) : sign);
				aux = (b ^ result ^ std::abs(n)) & 0x10;
				carry = (n > 0) ? (((b & mask) + n) > mask) : ((b & mask) < uint32_t(-n));
				m_alu_mask &= ~PSW_CY;
			};
	auto const rotate_left =
			[&] (bool in)
			{
				carry = b & sign;
				result = (b << 1) | (in ? 1 : 0);
				overflow = bool(result & sign) != carry;
			};
	auto const rotate_right =
			[&] (bool in)
			{
				carry = b & 1;
				result = ((b & mask) >> 1) | (in ? sign : 0);
				overflow = (result ^ (result << 1)) & sign;
			};

	switch (m_alu)
	{
	case ALU_ADD:
	case ALU_MUL:
		add(0);
		break;
	case ALU_ADC:
		add(cy);
		break;
	case ALU_SUB:
	case ALU_CMP:
		sub(0);
		break;
	case ALU_SBB:
		sub(cy);
		break;
	case ALU_OR:
		result = a | b;
		break;
	case ALU_AND:
		result = a & b;
		break;
	case ALU_XOR:
		result = a ^ b;
		break;
	case ALU_INC:
		step(1);
		break;
	case ALU_INC2:
		step(2);
		break;
	case ALU_DEC:
		step(-1);
		break;
	case ALU_DEC2:
		step(-2);
		break;
	case ALU_NOT:
		result = ~b;
		m_alu_mask = 0;
		break;
	case ALU_NEG:
		result = 0 - b;
		carry = b & mask;
		overflow = (b & mask) == sign;
		aux = (b ^ result) & 0x10;
		break;
	case ALU_ROL:
		rotate_left(b & sign);
		m_alu_mask = PSW_CY | PSW_V;
		break;
	case ALU_ROR:
		rotate_right(b & 1);
		m_alu_mask = PSW_CY | PSW_V;
		break;
	case ALU_RCL:
		rotate_left(cy);
		m_alu_mask = PSW_CY | PSW_V;
		break;
	case ALU_RCR:
		rotate_right(cy);
		m_alu_mask = PSW_CY | PSW_V;
		break;
	case ALU_SHL:
		rotate_left(false);
		break;
	case ALU_SHR:
		// a byte shift works on both halves
		carry = b & 1;
		result = (b >> 1) & (word ? 0x7fff : 0x7f7f);
		overflow = b & sign;
		break;
	case ALU_SAR:
		carry = b & 1;
		result = ((b & mask) >> 1) | (b & sign);
		break;
	case ALU_ROL12:
		result = (b << 1) | BIT(b, 11);
		m_alu_mask = 0;
		break;
	case ALU_ABS:
		m_abs_negative = b & sign;
		result = (m_abs_negative ? (0 - b) : b) & mask;
		break;
	case ALU_ADJA:
		m_r[m_alu_tmp] &= 0x0f;
		result = m_r[m_alu_tmp];
		break;
	case ALU_DIV:
		{
			int32_t const partial = int32_t(a & mask) + m_div_high;
			int32_t const candidate = partial + (m_div_negative ? int32_t(b & mask) : -int32_t(b & mask));
			result = candidate;
			carry = candidate < 0;
		}
		break;
	case ALU_BITM:
		result = 1 << (b & (word ? 15 : 7));
		break;
	default: // PASS, ADJD
		break;
	}

	// the addition or subtraction of a correction has the flags of the adjustment
	bool const ascii = m_adjust == ALU_ADJA;
	if (m_adjust != ALU_PASS)
	{
		carry = m_adjust_carry;
		aux = m_adjust_aux;
		m_adjust = ALU_PASS;
	}

	// PASS tests all 16 bits, for CW in the repeated byte instructions
	uint32_t const masked = result & mask;
	m_alu_zero = !((m_alu == ALU_PASS) ? (result & 0xffff) : masked);
	m_alu_flags = (carry ? PSW_CY : 0) | (aux ? PSW_AC : 0) | (overflow ? PSW_V : 0) | (masked ? 0 : PSW_Z)
			| ((masked & sign) ? PSW_S : 0) | ((std::popcount(masked & 0xff) & 1) ? 0 : PSW_P);

	if (!m_native)
	{
		m_alu_mask &= ~PSW_V;
		opcode_info const &info = m_opcodes[m_opcode_index];
		if (!m_extended && !(info.flags & OD_MISC) && (info.group == FAMILY_DAD))
			m_r[R_PSW] = (m_r[R_PSW] & ~PSW_CY) | (m_alu_flags & PSW_CY);
	}
	if (m_alu_repeat_flags)
		m_r[R_PSW] = (m_r[R_PSW] & ~m_alu_mask) | (m_alu_flags & m_alu_mask);

	return ascii ? (result & 0x0f) : result;
}


//**************************************************************************
//  Microcode
//**************************************************************************

// the condition decoder PLA
bool vx0mc_device::opcode_condition() const
{
	uint16_t const f = m_r[R_PSW];
	if (!native())
	{
		static const uint16_t masks[4] = { PSW_Z, PSW_CY, PSW_P, PSW_S };
		return bool(f & masks[(m_opcode >> 4) & 3]) == bool(BIT(m_opcode, 3));
	}
	bool result;
	switch ((m_opcode >> 1) & 7)
	{
	case 0: result = f & PSW_V; break;
	case 1: result = f & PSW_CY; break;
	case 2: result = f & PSW_Z; break;
	case 3: result = f & (PSW_CY | PSW_Z); break;
	case 4: result = f & PSW_S; break;
	case 5: result = f & PSW_P; break;
	case 6: result = bool(f & PSW_S) != bool(f & PSW_V); break;
	default: result = (f & PSW_Z) || (bool(f & PSW_S) != bool(f & PSW_V)); break;
	}
	return result != bool(BIT(m_opcode, 0));
}

// a repeated comparison goes on
bool vx0mc_device::repeat_flags_match() const
{
	if (((m_opcode & 0xfe) != 0xa6) && ((m_opcode & 0xfe) != 0xae))
		return true;
	if ((m_repeat_prefix == 0x64) || (m_repeat_prefix == 0x65))
		return bool(m_r[R_PSW] & PSW_CY) == (m_repeat_prefix == 0x65);
	return bool(m_r[R_PSW] & PSW_Z) == (m_repeat_prefix == 0xf3);
}

bool vx0mc_device::short_immediate() const
{
	return !m_word || (!m_extended && ((m_opcode == 0x83) || (m_opcode == 0x6a) || (m_opcode == 0x6b)));
}

bool vx0mc_device::condition(int cond)
{
	switch (cond)
	{
	case J_C:       return m_r[R_PSW] & PSW_CY;
	case J_NC:      return !(m_alu_flags & PSW_CY);
	case J_NZ:      return !m_alu_zero;
	case J_NWO:     return !m_word;
	case J_LCNZ:    return --m_r[R_LC];
	case J_L:       return bool(m_alu_flags & PSW_S) != bool(m_alu_flags & PSW_V);
	case J_NW:      return short_immediate();
	case J_POS:     return m_positive;
	case J_O:       return m_r[R_PSW] & PSW_V;
	case J_NS:      return !(m_r[R_TMPB] & word_sign());
	case J_BUSY:    return !m_poll;
	case J_OPC:     return opcode_condition();
	default:        return true;
	}
}

uint16_t vx0mc_device::read_source(int src)
{
	switch (src)
	{
	case R_PC:
		m_pc_clock = m_clock;
		return m_r[R_PC];
	case R_OPR:
		return read_opr();
	case S1_DIRSZ:
		return (m_r[R_PSW] & PSW_DIR) ? (m_word ? -2 : -1) : (m_word ? 2 : 1);
	case S1_ZERO:
		return 0;
	case S1_ONES:
		return 0xffff;
	case S1_PFXCNT:
		return m_prefix_count;
	case S1_AWSWAP:
		return swapendian_int16(m_r[R_AW]);
	case S1_OP1:
		return read_operand(m_op1_kind, m_op1);
	case S1_OP2:
		return read_operand(m_op2_kind, m_op2);
	case S1_K:
		return adjust_constant();
	case S1_OPC38:
		return m_opcode & 0x38;
	default:
		return m_r[src & 0x1f];
	}
}

// returns false if the microinstruction has to wait
bool vx0mc_device::execute_word()
{
	uint16_t const column = m_columns[(m_upc >> 2) & 0x1fff];
	if (column == NO_COLUMN)
		return true;
	microword const &w = m_words[(column << 2) + (m_upc & 3)];

	// what has to be ready
	bool const control = w.type == W_CONTROL;
	bool const flush = control && (w.op == IC_FLUSH);
	if (flush && !flush_ready(w.e, w.f))
		return false;
	if (w.f)
	{
		if (w.opr)
		{
			if (!operand_ready())
				return false;
			latch_opr();
		}
		else if (m_result_count)
		{
			latch_opr();
		}
		else if ((m_request && !m_active.write) || (m_request_queued && !m_queued.write))
		{
			// nothing uses OPR, so it is loaded when the data comes
			m_opr_latch = true;
		}
	}
	if (w.queue && (microcode_queue_len() < w.queue))
	{
		m_wait_bytes = w.queue;
		m_micro_state = M_WAIT_QUEUE;
		m_suspended = true;
		return false;
	}
	bool const bus = (w.ec == EC_MR) || (w.ec == EC_MW) || (w.ec == EC_INTA) || (w.ec == EC_COMMIT);
	if (bus && !slot_ready())
		return false;

	// conditions that look at the state before SIGMA
	bool const interrupt = interrupt_pending();
	bool const zero = m_alu_zero;

	// transfers
	uint16_t const sigma = w.sigma ? do_alu() : 0;
	uint16_t data1;
	if (w.src1 == S1_SIGMA)
		data1 = sigma;
	else if (w.src1 == S1_CONST)
		data1 = w.src2;
	else if (w.src1 == S1_Q)
		data1 = read_queue_microcode() << (((w.dst1 == D1_TMPAH) || (w.dst1 == D1_TMPBH)) ? 8 : 0);
	else
		data1 = (w.dst1 == D1_NULL) ? 0 : read_source(w.src1);
	uint16_t data2 = 0;
	if (w.dst2 != D2_NULL)
	{
		if (w.src2 == S1_SIGMA)
			data2 = sigma;
		else if (w.src2 == S1_Q)
			data2 = read_queue_microcode();
		else
			data2 = read_source(w.src2);
	}

	switch (w.dst1)
	{
	case R_DS1: case R_SS: case R_DS0: case R_PS:
		set_segment(w.dst1, data1, w.src1 == R_OPR);
		break;
	case R_DP:
		write_dp(data1);
		break;
	case R_OPR:
		write_opr(data1);
		break;
	case D1_NULL:
		break;
	case D1_AL:
		set_reg8(0, data1);
		break;
	case D1_AH:
		set_reg8(4, data1);
		break;
	case R_PSW:
		set_psw(data1);
		break;
	case D1_OP1:
		write_operand(m_op1_kind, m_op1, data1);
		break;
	case D1_OP2:
		write_operand(m_op2_kind, m_op2, data1);
		break;
	case D1_TMPAL:
		m_r[R_TMPA] = data1 & 0xff;
		break;
	case D1_TMPBL:
		m_r[R_TMPB] = int16_t(int8_t(data1));
		break;
	case D1_TMPAH:
		m_r[R_TMPA] = (m_r[R_TMPA] & 0x00ff) | (data1 & 0xff00);
		break;
	case D1_TMPBH:
		m_r[R_TMPB] = (m_r[R_TMPB] & 0x00ff) | (data1 & 0xff00);
		break;
	default:
		m_r[w.dst1] = data1;
		break;
	}
	switch (w.dst2)
	{
	case D2_TMPA:
		m_r[R_TMPA] = data2;
		break;
	case D2_TMPB:
		m_r[R_TMPB] = data2;
		break;
	case D2_DP:
		write_dp(data2);
		break;
	}
	if (w.w && !w.repeat)
		m_r[R_PSW] = (m_r[R_PSW] & ~m_alu_mask) | (m_alu_flags & m_alu_mask);

	switch (w.type)
	{
	case W_ALU:
		setup_alu(w.op, w.arg, w.repeat, w.w);
		break;

	case W_JUMP:
		{
			bool jump;
			if (w.op == J_Z)
			{
				jump = zero;
			}
			else if (w.op == J_INT)
			{
				// a repeated comparison that is over doesn't go on after the interrupt
				jump = repeat_flags_match() && interrupt;
			}
			else if (w.op == J_REP)
			{
				if (!--m_r[R_LC])
					jump = false;
				else if ((m_opcode & 0xfe) == 0xe0)
					jump = bool(m_r[R_PSW] & PSW_Z) == bool(BIT(m_opcode, 0));
				else
					jump = !interrupt && repeat_flags_match();
			}
			else
			{
				jump = condition(w.op);
			}
			if (jump)
			{
				m_next_upc = (m_upc & 0x7ff0) | w.arg;
				m_branch_delay = true;
			}
		}
		break;

	case W_CONTROL:
		switch (w.op)
		{
		case IC_LEAVE_EM:
			m_md_writable = false;
			m_r[R_PSW] |= PSW_MD;
			break;
		case IC_CIFTF:
			m_r[R_PSW] &= ~(PSW_BRK | PSW_IE);
			break;
		case IC_SETEM:
			m_md_writable = true;
			m_r[R_PSW] &= ~PSW_MD;
			break;
		case IC_MFS:
			m_r[R_PSW] |= PSW_MD;
			break;
		case IC_BCD_INIT:
			m_r[R_PSW] &= ~PSW_CY;
			m_positive = false;
			break;
		case IC_CCOF:
			m_r[R_PSW] &= ~(PSW_CY | PSW_V);
			break;
		case IC_SCOF:
			m_r[R_PSW] |= PSW_CY | PSW_V;
			break;
		case IC_SUSP:
			suspend_prefetch();
			break;
		case IC_FLUSH:
			flush_prefetch(w.f, (w.src1 == S1_SIGMA) && (w.dst1 == R_PC), w.e);
			break;
		case IC_SIGN:
			m_positive = m_abs_negative == bool(m_r[R_TMPB] & word_sign());
			break;
		case IC_BCD_ZERO:
			m_positive = m_positive || !(m_r[R_PSW] & PSW_Z);
			break;
		case IC_CALL:
			// the choice of the target overlaps the wait for a write
			m_next_upc = 0x7000 | (w.arg << 7);
			m_branch_delay = !m_write_waited;
			break;
		}
		switch (w.ec)
		{
		case EC_MR:
			request_transfer(w.sr, false);
			break;
		case EC_MW:
			{
				bool const forward = m_result_count;
				latch_opr();
				m_opr_valid = m_opr_valid || forward;
				request_transfer(w.sr, true);
			}
			break;
		case EC_INTV:
			m_vector_access = true;
			m_word = true;
			break;
		case EC_INTA:
			request_inta();
			break;
		case EC_COMMIT:
			commit_operand();
			break;
		}
		break;
	}

	if (w.e)
		m_end = true;
	return true;
}


//**************************************************************************
//  Interrupts and standby
//**************************************************************************

uint16_t vx0mc_device::select_interrupt(bool nmi, bool intr, bool trap) const
{
	if (nmi)
		return INT_NMI;
	if (intr && m_boundary_ie && (m_decode_psw & PSW_IE))
		return INT_INTR;
	return trap ? INT_TRAP : INT_NONE;
}

uint16_t vx0mc_device::boundary_interrupt(bool trap) const
{
	if (m_halted && !trap)
		return select_interrupt(m_nmi_pending, m_intr_line, false);
	return m_boundary_valid ? m_boundary : select_interrupt(m_nmi_at_retirement, m_intr_sampled, trap);
}

void vx0mc_device::latch_boundary(uint16_t entry)
{
	m_boundary_valid = true;
	m_boundary = entry;
	m_boundary_brk = m_decode_psw & PSW_BRK;
	m_boundary_clock = m_clock;
}

// an interrupt can be selected while the loader waits, the next instruction only when its first byte is there
void vx0mc_device::sample_boundary(bool opcode_ready)
{
	if (m_boundary_valid || m_segment_shadow)
		return;
	uint16_t const entry = select_interrupt(m_nmi_sampled, m_intr_line, m_instruction_trap);
	if ((entry != INT_NONE) || opcode_ready)
		latch_boundary(entry);
}

void vx0mc_device::begin_interrupt(uint16_t entry)
{
	clear_instruction();
	m_started = m_interrupt_entry = true;
	m_boundary_ie = true;
	m_native = true;
	// BRK is sampled before the entry clears it, so its trap comes before the first instruction of the handler
	m_instruction_trap = (entry != INT_TRAP) && decode_trap();
	m_trap_pending = false;
	m_boundary_valid = false;
	if (entry == INT_NMI)
		m_nmi_pending = m_nmi_sampled = m_nmi_at_retirement = false;
	m_halted = false;
	m_word = true;
	m_upc = entry;
	m_loader = L_EXECUTE;
}

void vx0mc_device::enter_halt()
{
	m_halted = true;
	if (!m_instruction_trap)
	{
		m_halt_bus = true;
		m_halt_bus_clock = m_clock + 2;
	}
	// a fetch that has been selected can still start
	bool const publishing = m_pending_len && (m_tstate == TS_TI);
	bool const back_to_back = !m_bus_idle && !m_fetch_delay;
	m_halt_fetch_clocks = (publishing && !back_to_back) ? 1 : 3;
	m_halt_refill_delay = 0;
	m_halt_wake = false;
	retire();
	sample_halt_wake(m_nmi_sampled);
}

void vx0mc_device::sample_halt_wake(bool nmi_at_decode)
{
	if (m_intr_line && !m_halt_refill_delay)
	{
		m_halt_nmi_wait = m_nmi_pending && !m_nmi_sampled && !(m_r[R_PSW] & PSW_IE) && !m_trap_pending;
		// INT starts the bus unit even if it is masked
		if ((m_tstate == TS_T3) || (m_tstate == TS_TW))
			m_halt_refill_delay = 3;
		else if ((m_tstate == TS_T4) || ((m_tstate == TS_TI) && !m_bus_idle))
			m_halt_refill_delay = 2;
		else
			m_halt_refill_delay = 1;
	}
	if (m_halt_refill_delay || m_trap_pending || m_nmi_pending)
	{
		uint64_t const wake = m_clock + ((m_halt_refill_delay || m_trap_pending || nmi_at_decode) ? 2 : 3);
		if (!m_halt_wake || (wake < m_halt_wake_clock))
		{
			m_halt_wake = true;
			m_halt_wake_clock = wake;
		}
	}
}

bool vx0mc_device::halt_wake_ready()
{
	if (!m_trap_pending)
		sample_halt_wake(false);
	if (!m_halt_wake || (m_clock < m_halt_wake_clock))
		return false;
	if (m_halt_refill_delay)
	{
		m_halt_bus = false;
		m_halt_fetch_clocks = 0;
		if (m_prefetch_suspended)
		{
			m_prefetch_suspended = false;
			int delay = m_halt_refill_delay;
			if ((delay > 1) && m_pending_len && ((m_q_len + m_pending_len) < 3))
				delay--;
			m_fetch_delay = std::max<int>(m_fetch_delay, delay);
		}
		if (m_halt_nmi_wait && !microcode_queue_len())
		{
			m_halt_nmi_wait = false;
			return false;
		}
	}
	return true;
}


//**************************************************************************
//  Loader
//**************************************************************************

void vx0mc_device::set_reg_operand(uint8_t &kind, uint8_t &index, int r) const
{
	// INS and EXT have byte registers for the offset and the length
	opcode_info const &info = m_opcodes[m_opcode_index];
	bool const bitfield = !(info.flags & OD_MISC) && (info.group == FAMILY_BITFIELD);
	kind = (m_word && !bitfield) ? OP_WORD : OP_BYTE;
	index = r;
}

void vx0mc_device::configure_operands()
{
	opcode_info const &info = m_opcodes[m_opcode_index];
	m_word = info.flags & OD_WORD;
	if (!m_native)
	{
		configure_operands_8080();
		return;
	}

	// no interrupt between loading a segment register and the next instruction
	if (info.group == FAMILY_SEGMENT)
		m_segment_shadow = true;

	set_reg_operand(m_op1_kind, m_op1, (info.flags & OD_ACCUMULATOR) ? 0 : (m_opcode & 7));
	m_op2_kind = OP_SEGMENT;
	m_op2 = (m_opcode >> 3) & 3;
	if (info.flags & OD_MODRM)
	{
		if ((m_modrm & 0xc0) == 0xc0)
			set_reg_operand(m_op1_kind, m_op1, m_modrm & 7);
		else
			m_op1_kind = OP_MEMORY;
		if (info.flags & OD_SEGMENT)
			m_op2 = (m_modrm >> 3) & 3;
		else
			set_reg_operand(m_op2_kind, m_op2, (m_modrm >> 3) & 7);
		if (info.flags & OD_DIRECTION)
		{
			std::swap(m_op1_kind, m_op2_kind);
			std::swap(m_op1, m_op2);
		}
	}

	int const operation = (((m_opcode & 0x80) ? m_modrm : m_opcode) >> 3) & 7;
	m_xi = info.alu[operation];
	m_upc = info.entry;
	if (info.group == FAMILY_MODRM_ENTRY)
	{
		// CALL, BR and PUSH after FE use the whole register
		if ((m_opcode == 0xfe) && (operation >= 2) && (m_op1_kind == OP_BYTE))
		{
			m_op1_kind = OP_WORD;
			m_op1 = m_modrm & 3;
		}
		m_upc = (BIT(m_opcode, 3) ? 0x3000 : 0x2000) | (m_modrm << 4);
		m_group_delay = true;
	}
	else if (!m_extended && m_repeat_prefix)
	{
		m_upc |= 0x1000;
	}
}

void vx0mc_device::configure_operands_8080()
{
	m_upc = m_opcodes[m_opcode_index].entry;
	if (m_extended)
		return;

	// B C D E H L M A are CH CL DH DL BH BL (BW) AL
	static const uint8_t registers[8] = { 5, 1, 6, 2, 7, 3, 0, 0 };
	auto const operand =
			[] (uint8_t &kind, uint8_t &index, int r)
			{
				kind = (r == 6) ? OP_MEMORY : OP_BYTE;
				index = registers[r];
			};
	operand(m_op1_kind, m_op1, m_opcode & 7);
	operand(m_op2_kind, m_op2, (m_opcode >> 3) & 7);

	// BC DE HL SP are CW DW BW BP
	bool const pair = ((m_opcode < 0x40) && (((m_opcode & 7) == 1) || ((m_opcode & 7) == 3) || ((m_opcode & 0xe7) == 0x02)))
			|| ((m_opcode & 0xcf) == 0xc1) || ((m_opcode & 0xcf) == 0xc5);
	if (pair)
	{
		static const uint8_t pairs[4] = { 1, 2, 3, 5 };
		m_op2_kind = OP_WORD;
		m_op2 = pairs[(m_opcode >> 4) & 3];
	}

	static const uint8_t arithmetic[8] = { ALU_ADD, ALU_ADC, ALU_SUB, ALU_SBB, ALU_AND, ALU_XOR, ALU_OR, ALU_CMP };
	static const uint8_t rotate[4] = { ALU_ROL, ALU_ROR, ALU_RCL, ALU_RCR };
	if ((m_opcode < 0x20) && ((m_opcode & 7) == 7))
		m_xi = rotate[(m_opcode >> 3) & 3];
	else if ((m_opcode < 0x80) || (((m_opcode & 0xc7) != 0xc6) && (m_opcode >= 0xc0)))
		m_xi = ALU_PASS;
	else
		m_xi = arithmetic[(m_opcode >> 3) & 7];
}

void vx0mc_device::start_instruction()
{
	configure_operands();
	m_loader = L_EXECUTE;
	if (!m_native && !m_extended)
	{
		opcode_info const &info = m_opcodes[m_opcode_index];
		bool const source = (m_opcode >= 0x40) && (m_opcode < 0xc0) && ((m_opcode & 7) == 6);
		bool const incdec = !(info.flags & OD_MISC) && (info.group == FAMILY_INCDEC) && (m_op2_kind == OP_MEMORY);
		if (source || incdec)
		{
			write_dp(m_r[R_BW]);
			request_transfer(SR_DEFAULT, false);
			m_loader = L_EA_READ;
		}
	}
	else if (m_native && !m_extended && ((m_opcode & 0xf8) == 0xd8))
	{
		coprocessor(false);
	}
}

// the coprocessor watches the bus; tell it the addresses of the instruction and of its operand
void vx0mc_device::coprocessor(bool memory)
{
	if (m_esc_opcode_handler.isunset())
		return;
	uint32_t const base = m_r[R_PS] << 4;
	m_esc_opcode_handler((base + uint16_t(m_r[R_PC] - 2 - m_disp_bytes)) & 0xfffff);
	int const segment = (m_segment_override != SEG_NONE) ? m_segment_override : m_default_segment;
	m_esc_data_handler(memory ? (((m_r[segment] << 4) + m_ea) & 0xfffff) : 0);
}

void vx0mc_device::prepare_ea()
{
	int const mod = m_modrm >> 6, rm = m_modrm & 7;
	bool const direct = !mod && (rm == 6);
	uint16_t base = 0;
	switch (rm)
	{
	case 0: base = m_r[R_BW] + m_r[R_IX]; break;
	case 1: base = m_r[R_BW] + m_r[R_IY]; break;
	case 2: base = m_r[R_BP] + m_r[R_IX]; break;
	case 3: base = m_r[R_BP] + m_r[R_IY]; break;
	case 4: base = m_r[R_IX]; break;
	case 5: base = m_r[R_IY]; break;
	case 6: base = m_r[R_BP]; break;
	case 7: base = m_r[R_BW]; break;
	}
	m_default_segment = (!direct && ((rm == 2) || (rm == 3) || (rm == 6))) ? R_SS : R_DS0;
	m_ea = direct ? m_disp : uint16_t(base + m_disp);
	write_dp(m_ea);

	// LEA and the instructions with a far pointer take the address from SIGMA
	m_r[R_TMPA] = m_ea;
	m_alu = ALU_PASS;
	m_alu_tmp = R_TMPA;
	configure_operands();
	if (m_native && !m_extended && ((m_opcode & 0xf8) == 0xd8))
		coprocessor(true);

	uint8_t const flags = m_opcodes[m_opcode_index].flags;
	if (flags & OD_READ_EA)
	{
		request_transfer(SR_DEFAULT, false, 0);
		m_loader = L_EA_READ;
	}
	else
	{
		if (flags & OD_WRITE_EA)
		{
			// keeps the bus before the microcode has the data
			request_transfer(SR_DEFAULT, true, 0);
			m_ea_write_prepared = true;
		}
		m_loader = L_EXECUTE;
	}
}

// opcodes without microcode; returns true for a prefix
bool vx0mc_device::miscellaneous()
{
	switch (m_opcodes[m_opcode_index].group)
	{
	case MISC_SEGMENT:
		m_segment_override = (m_opcode >> 3) & 3;
		break;
	case MISC_EXTENDED:
		m_extended = true;
		break;
	case MISC_STD:
		forwarded_psw() |= PSW_DIR;
		return false;
	case MISC_CLD:
		forwarded_psw() &= ~PSW_DIR;
		return false;
	case MISC_STI:
		m_psw_next = forwarded_psw() | PSW_IE;
		m_psw_pending = true;
		return false;
	case MISC_CLI:
		forwarded_psw() &= ~PSW_IE;
		return false;
	case MISC_STC:
		forwarded_psw() |= PSW_CY;
		return false;
	case MISC_CLC:
		forwarded_psw() &= ~PSW_CY;
		return false;
	case MISC_CMC:
		forwarded_psw() ^= PSW_CY;
		return false;
	case MISC_HLT:
		enter_halt();
		return false;
	case MISC_REPC:
	case MISC_REPNC:
	case MISC_REPE:
	case MISC_REPNE:
		m_repeat_prefix = m_opcode;
		break;
	case MISC_LOCK_F1:
	case MISC_LOCK:
		m_locked = true;
		break;
	}
	// kinds of prefixes, an interrupted instruction starts again with the last of each
	m_prefix_count = (m_locked ? 1 : 0) + (m_repeat_prefix ? 1 : 0) + ((m_segment_override != SEG_NONE) ? 1 : 0);
	return true;
}

void vx0mc_device::clear_instruction()
{
	m_suspended = false;
	m_loader = L_OPCODE;
	m_supplying = false;
	m_micro_state = M_RUNNING;
	m_extended = m_locked = m_vector_access = false;
	m_repeat_prefix = m_prefix_count = 0;
	m_segment_override = SEG_NONE;
	m_default_segment = R_DS0;
	m_end = m_started = false;
	m_busy_at_end = false;
	m_ea_write_prepared = false;
	m_opr_valid = m_write_ready = false;
	m_opr_latch = false;
	m_dp_pending = false;
	m_result_count = m_result_head = 0;
	m_xi = ALU_PASS;
	m_positive = false;
	// TRANS starts with this
	m_alu = ALU_ADD;
	m_alu_tmp = R_TMPA;
	m_alu_repeat_flags = false;
}

void vx0mc_device::retire()
{
	m_trap_pending = m_instruction_trap;
	if (m_segment_shadow)
		m_boundary_valid = false;
	clear_instruction();
}

void vx0mc_device::finish_instruction()
{
	if (m_request || ((m_flush_wait != F_NONE) && !m_flush_overlap))
		m_suspended = true;
	else
		retire();
}

// returns true if the first microinstruction can execute in the same clock
bool vx0mc_device::load()
{
	switch (m_loader)
	{
	case L_OPCODE:
		if (!m_q_len || (m_qop != QS_IDLE))
		{
			m_suspended = !m_q_len;
			return false;
		}
		if (!m_started)
		{
			m_debug_ip = m_r[R_PC];
			if (machine().debug_enabled())
				debugger_instruction_hook(((m_r[R_PS] << 4) + m_debug_ip) & 0xfffff);
			m_started = true;
			m_segment_shadow = false;
			m_boundary_ie = true;
			m_native = native();
			m_instruction_trap = decode_trap();
			m_boundary_valid = false;
			m_interrupt_entry = false;
			m_disp_bytes = 0;
		}
		m_opcode = read_queue(!m_extended, false);
		m_opcode_index = m_opcode | (m_extended ? 0x100 : 0) | (m_native ? 0 : 0x200);
		if (m_opcodes[m_opcode_index].flags & OD_MISC)
		{
			if (miscellaneous())
				m_loader = L_PREFIX_DELAY;
			else if (!m_halted)
				m_loader = L_FINISH;
		}
		else if (m_opcodes[m_opcode_index].flags & OD_MODRM)
		{
			m_loader = L_MODRM;
		}
		else
		{
			start_instruction();
		}
		return false;

	case L_PREFIX_DELAY:
		m_loader = L_OPCODE;
		return false;

	case L_MODRM:
		if (!m_q_len)
		{
			m_suspended = true;
			return false;
		}
		m_modrm = read_queue(false, false);
		if ((m_modrm & 0xc0) == 0xc0)
		{
			start_instruction();
			return true;
		}
		m_disp_bytes = ((m_modrm >> 6) == 1) ? 1 : (((m_modrm >> 6) == 2) || ((m_modrm & 7) == 6)) ? 2 : 0;
		m_disp = m_disp_read = 0;
		m_disp_stalled = false;
		m_loader = (m_disp_bytes == 1) ? L_DISP_DELAY : L_DISP;
		if (!m_disp_bytes)
		{
			if (m_opcodes[m_opcode_index].flags & (OD_READ_EA | OD_WRITE_EA))
			{
				m_ea_delay = (m_publish_delay == 1) ? 3 : 4;
				m_loader = L_EA_DELAY;
			}
			else
			{
				prepare_ea();
			}
		}
		return false;

	case L_DISP_DELAY:
		if (!m_q_len)
			m_suspended = m_disp_stalled = true;
		else
			m_loader = L_DISP;
		return false;

	case L_DISP:
		if (!m_q_len)
		{
			m_suspended = m_disp_stalled = true;
			return false;
		}
		m_disp |= read_queue(false, false) << (8 * m_disp_read++);
		if (m_disp_read != m_disp_bytes)
		{
			m_loader = L_DISP_DELAY;
			return false;
		}
		if (m_disp_bytes == 1)
			m_disp = int16_t(int8_t(m_disp));
		if (m_opcodes[m_opcode_index].flags & (OD_READ_EA | OD_WRITE_EA))
		{
			m_ea_delay = m_disp_stalled ? 3 : 2;
			m_loader = L_EA_DELAY;
			return false;
		}
		prepare_ea();
		return true;

	case L_EA_DELAY:
		if (!--m_ea_delay)
			prepare_ea();
		return false;

	case L_EA_READ:
		if (m_request)
		{
			m_suspended = true;
		}
		else
		{
			latch_opr();
			m_loader = L_EXECUTE;
		}
		return false;

	case L_FINISH:
		if ((m_opcodes[m_opcode_index].flags & OD_MISC) && !m_interrupt_entry && !m_halted)
		{
			m_boundary_ie = m_decode_psw & PSW_IE;
			sample_boundary(m_q_len);
		}
		finish_instruction();
		return false;

	default:
		return true;
	}
}


//**************************************************************************
//  Execution unit
//**************************************************************************

bool vx0mc_device::resume_microcode()
{
	switch (m_micro_state)
	{
	case M_WAIT_QUEUE:
		if (microcode_queue_len() < m_wait_bytes)
			return false;
		break;
	case M_WAIT_OPERAND:
		if (m_request && !m_result_count && !m_write_accepted && !m_supplying)
			return false;
		break;
	case M_WAIT_SLOT:
		if (m_request_queued)
			return false;
		break;
	}
	m_write_waited = (m_micro_state == M_WAIT_OPERAND) && m_write_accepted;
	m_micro_state = M_RUNNING;
	return true;
}

void vx0mc_device::tick_eu()
{
	if (m_suspended)
		return;
	// with a second request waiting, the microcode goes on in T2 of the last bus cycle of the first
	if (m_request_queued && (m_bus_fetch || (m_tstate < TS_T3) || ((m_bytes_done + m_bus_bytes) < m_active.bytes)))
		return;
	if (m_repeat_delay)
	{
		m_repeat_delay = false;
		return;
	}
	if (m_branch_delay)
	{
		m_branch_delay = false;
		return;
	}
	if (m_micro_state == M_RUNNING)
	{
		m_write_waited = false;
	}
	else if (!resume_microcode())
	{
		m_suspended = true;
		return;
	}

	if ((m_loader != L_EXECUTE) && !load())
		return;
	if (m_group_delay)
	{
		m_group_delay = false;
		return;
	}

	m_next_upc = (m_upc + 1) & 0x7fff;
	bool const retiring = m_end;
	m_last_upc = m_upc;
	if (!execute_word())
		return;
	m_write_lookahead = m_write_waited && (m_next_upc == (m_upc + 1));
	m_upc = m_next_upc;

	if (!retiring && m_end)
	{
		m_busy_at_end = m_request || (!m_is_v30 && m_write_accepted);
		if (!m_busy_at_end && (m_flush_wait == F_NONE))
			sample_boundary(m_q_len);
	}
	if (retiring)
	{
		// the loader starts with the next instruction during the last microinstruction, unless there is a write
		bool const overlap = !m_busy_at_end && !m_request && !m_write_accepted && (m_qop == QS_IDLE) && (m_next_qop == QS_IDLE);
		if (overlap && m_q_len && (m_flush_wait == F_NONE) && !m_boundary_valid && !m_segment_shadow)
			latch_boundary(boundary_interrupt(m_instruction_trap));
		m_loader = L_FINISH;
		if (!m_write_accepted)
			finish_instruction();
		if (overlap && (m_segment_shadow || (boundary_interrupt(m_trap_pending) == INT_NONE)))
			tick_eu();
	}
}


//**************************************************************************
//  Clocking
//**************************************************************************

void vx0mc_device::cycle()
{
	// The clock is counted first, so devices accessed during it see the time of its end
	m_icount--;

	m_decode_psw = m_r[R_PSW];
	finish_psw();
	m_intr_line = m_intr;
	if (m_trace)
		m_pins = cycle_state{ 0, 0, BS_PASV, TS_TI, 0, 0, false, m_ube, 0xffff };
	m_last_upc = 0xffff;

	bool defer = false;
	if (m_halt_fetch_clocks && !--m_halt_fetch_clocks)
		m_prefetch_suspended = true;
	if (!m_started && (!m_halted || halt_wake_ready()))
	{
		if (!m_segment_shadow)
		{
			uint16_t const entry = boundary_interrupt(m_trap_pending);
			if (entry != INT_NONE)
			{
				// one selected only in the last clock has to be decoded
				defer = !m_boundary_valid || ((m_clock - m_boundary_clock) == 1);
				begin_interrupt(entry);
			}
		}
		// a masked INT ends the standby mode without an acknowledge
		if (m_halted && m_halt_refill_delay)
			m_halted = m_prefetch_suspended = false;
	}

	m_qop = m_next_qop;
	m_qbyte = m_next_qbyte;
	m_next_qop = QS_IDLE;
	m_next_qbyte = 0;

	// a byte fetched is in the queue two clocks after T4
	if (m_publish_delay)
	{
		m_suspended = false;
		if (!--m_publish_delay)
			publish_prefetch();
	}

	uint8_t const phase = m_tstate;
	tick_biu();
	if (m_opr_latch && m_result_count)
		latch_opr();

	bool const acknowledging = m_request && m_active.inta;
	if (m_flush_wait != F_NONE)
	{
		sample_flush_interrupt(m_end);
		bool const arbitrate = m_flush_wait != F_SUSPEND;
		bool const fetching = m_bus_fetch && (m_tstate != TS_TI);

		// the entry of an interrupt can overlap the last fetch
		bool const window = (m_tstate == TS_T2) || ((m_tstate == TS_T3) && m_boundary_valid && (m_boundary == INT_NMI));
		if (arbitrate && m_end && !m_flush_from_operand && fetching && window && boundary_has_interrupt())
		{
			m_flush_overlap = true;
			if (m_loader == L_FINISH)
				m_suspended = false;
		}

		if (m_flush_delay)
			m_flush_delay--;
		bool const adjacent_inta = m_bus_fetch && !m_bus_idle && !m_request_delay;
		bool const wait_for_bus = acknowledging ? (!adjacent_inta && (m_bus_idle < 2)) : (arbitrate && m_request && (m_bus_idle == 1));
		if ((!m_flush_delay || (m_flush_wait == F_EARLY)) && !fetching && !wait_for_bus)
		{
			m_flush_wait = F_NONE;
			complete_flush(m_flush_target, m_flush_from_operand, m_flush_from_alu);
			if (arbitrate)
				m_fetch_delay = std::max(m_fetch_delay, m_flush_delay);
		}
	}
	if (m_suspend_after_flush && (m_flush_wait == F_NONE) && !acknowledging)
	{
		suspend_prefetch();
		m_suspend_after_flush = false;
	}

	if (!m_halted && !defer)
		tick_eu();

	if (m_trace)
	{
		m_pins.qop = m_qop;
		m_pins.qbyte = m_qbyte;
		m_pins.upc = m_last_upc;
		m_trace->push_back(m_pins);
	}

	if (!m_request)
		m_write_accepted = false;
	m_nmi_at_retirement = m_nmi_sampled;
	m_nmi_sampled = m_nmi_pending;
	m_intr_sampled = m_intr_line;
	m_clock++;

	if (!m_bus_clock.isnull())
	{
		uint8_t status = m_status;
		if ((phase == TS_T3) || (phase == TS_TW) || (phase == TS_T4))
			status |= BCS_DATA_PHASE;
		if (m_wait_states < 2)
			status |= BCS_READY_NEXT;
		m_dma_wait_last = m_dma_wait;
		m_dma_wait = m_bus_clock(status) != 0;
	}
	m_board_clock++;
}

void vx0mc_device::execute_run()
{
	// clocks since the start of the machine, for the motherboard logic
	m_board_clock = attotime_to_cycles(local_time() + attotime::from_ticks(1, clock() * 2));

	while (m_icount > 0)
		cycle();
}


//**************************************************************************
//  Test interface
//**************************************************************************

void vx0mc_device::test_setup(const uint16_t *regs, uint16_t pc, uint16_t psw, const uint8_t *queue, int queue_len)
{
	for (int i = 0; i < 8; i++)
		m_r[R_AW + i] = regs[i];
	for (int i = 0; i < 4; i++)
		m_r[R_DS1 + i] = regs[8 + i];
	m_r[R_TMPA] = m_r[R_TMPB] = m_r[R_TMPC] = m_r[R_LC] = m_r[R_DP] = m_r[R_OPR] = 0;
	m_r[R_PC] = pc;
	m_r[R_PSW] = (psw & (PSW_MD | PSW_ALU | PSW_BRK | PSW_IE | PSW_DIR)) | PSW_ONES;
	reset_state();
	m_md_writable = !(psw & PSW_MD);
	for (int i = 0; i < queue_len; i++)
	{
		enqueue(queue[i]);
		m_pfp++;
	}
	m_fetch_delay = queue_len ? 2 : 0;
	m_poll = true;
	m_intr = false;
}

void vx0mc_device::test_get(uint16_t *regs, uint16_t &pc, uint16_t &psw) const
{
	for (int i = 0; i < 8; i++)
		regs[i] = m_r[R_AW + i];
	for (int i = 0; i < 4; i++)
		regs[8 + i] = m_r[R_DS1 + i];
	pc = m_debug_ip;
	psw = m_r[R_PSW];
}

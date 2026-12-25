// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    i386fe.cpp

    Front-end for the i386 recompiler: decodes the instructions of a block,
    finds the branches in it and works out which flags are looked at.

    A block never leaves the 4 KiB page it starts in.  An instruction that
    does is left to the interpreter, which takes the page fault as well if
    there is one.

***************************************************************************/

#include "emu.h"
#include "i386fe.h"
#include "i386priv.h"

#include "cpu/drcfe.ipp"

#include <algorithm>
#include <vector>


namespace {

// immediate operands
enum : uint8_t
{
	IMM_NONE = 0,
	IMM_8,          // byte
	IMM_V,          // word or doubleword by operand size
	IMM_16,         // word
	IMM_16_8,       // word and byte (ENTER)
	IMM_FAR,        // far pointer
	IMM_OFFS,       // offset by address size
	IMM_MASK = 0x07,
	MODRM = 0x08
};

constexpr uint8_t M = MODRM;
constexpr uint8_t B = IMM_8;
constexpr uint8_t V = IMM_V;

const uint8_t one_byte_forms[256] =
{
//  0      1      2      3      4      5      6      7      8      9      a      b      c      d      e      f
	M,     M,     M,     M,     B,     V,     0,     0,     M,     M,     M,     M,     B,     V,     0,     0,     // 0
	M,     M,     M,     M,     B,     V,     0,     0,     M,     M,     M,     M,     B,     V,     0,     0,     // 1
	M,     M,     M,     M,     B,     V,     0,     0,     M,     M,     M,     M,     B,     V,     0,     0,     // 2
	M,     M,     M,     M,     B,     V,     0,     0,     M,     M,     M,     M,     B,     V,     0,     0,     // 3
	0,     0,     0,     0,     0,     0,     0,     0,     0,     0,     0,     0,     0,     0,     0,     0,     // 4
	0,     0,     0,     0,     0,     0,     0,     0,     0,     0,     0,     0,     0,     0,     0,     0,     // 5
	0,     0,     M,     M,     0,     0,     0,     0,     V,     M|V,   B,     M|B,   0,     0,     0,     0,     // 6
	B,     B,     B,     B,     B,     B,     B,     B,     B,     B,     B,     B,     B,     B,     B,     B,     // 7
	M|B,   M|V,   M|B,   M|B,   M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     // 8
	0,     0,     0,     0,     0,     0,     0,     0,     0,     0,     IMM_FAR, 0,   0,     0,     0,     0,     // 9
	IMM_OFFS, IMM_OFFS, IMM_OFFS, IMM_OFFS, 0, 0, 0,  0,     B,     V,     0,     0,     0,     0,     0,     0,     // a
	B,     B,     B,     B,     B,     B,     B,     B,     V,     V,     V,     V,     V,     V,     V,     V,     // b
	M|B,   M|B,   IMM_16, 0,    M,     M,     M|B,   M|V,   IMM_16_8, 0,  IMM_16, 0,    0,     B,     0,     0,     // c
	M,     M,     M,     M,     B,     B,     0,     0,     M,     M,     M,     M,     M,     M,     M,     M,     // d
	B,     B,     B,     B,     B,     B,     B,     B,     V,     V,     IMM_FAR, B,   0,     0,     0,     0,     // e
	0,     0,     0,     0,     0,     0,     M,     M,     0,     0,     0,     0,     0,     0,     M,     M      // f
};

const uint8_t two_byte_forms[256] =
{
//  0      1      2      3      4      5      6      7      8      9      a      b      c      d      e      f
	M,     M,     M,     M,     0,     0,     0,     0,     0,     0,     0,     0,     0,     M,     0,     M|B,   // 0
	M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     // 1
	M,     M,     M,     M,     M,     0,     M,     0,     M,     M,     M,     M,     M,     M,     M,     M,     // 2
	0,     0,     0,     0,     0,     0,     0,     0,     0,     0,     0,     0,     0,     0,     0,     0,     // 3
	M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     // 4
	M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     // 5
	M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     // 6
	M|B,   M|B,   M|B,   M|B,   M,     M,     M,     0,     0,     0,     0,     0,     0,     0,     M,     M,     // 7
	V,     V,     V,     V,     V,     V,     V,     V,     V,     V,     V,     V,     V,     V,     V,     V,     // 8
	M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     // 9
	0,     0,     0,     M,     M|B,   M,     0,     0,     0,     0,     0,     M,     M|B,   M,     M,     M,     // a
	M,     M,     M,     M,     M,     M,     M,     M,     0,     0,     M|B,   M,     M,     M,     M,     M,     // b
	M,     M,     M|B,   M,     M|B,   M|B,   M|B,   M,     0,     0,     0,     0,     0,     0,     0,     0,     // c
	M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     // d
	M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     // e
	M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     M,     0      // f
};

// instructions that load segment or control registers, or the flags that are not arithmetic
bool changes_system_state(uint16_t opcode)
{
	switch (opcode)
	{
	case 0x07: case 0x17: case 0x1f:                                    // POP segment
	case 0x8e: case 0xc4: case 0xc5:                                    // MOV segment, LES, LDS
	case 0x9a: case 0xca: case 0xcb: case 0xea: case 0xff:              // far transfers
	case 0x9d: case 0xcc: case 0xcd: case 0xce: case 0xcf:              // POPF, INT, IRET
	case 0xf4: case 0xfa: case 0xfb:                                    // HLT, CLI, STI
	case 0x0fa1: case 0x0fa9: case 0x0faa:                              // POP FS, POP GS, RSM
	case 0x0fb2: case 0x0fb4: case 0x0fb5:                              // LSS, LFS, LGS
		return true;
	default:
		return opcode >= 0x0f00 && opcode < 0x0f40;                     // descriptor tables, control registers, MSRs
	}
}

} // anonymous namespace


i386_device::frontend::frontend(i386_device &cpu, uint32_t window_start, uint32_t window_end, uint32_t max_sequence)
	: drc_frontend_base(0, window_start, window_end, max_sequence)
	, m_cpu(cpu)
	, m_code(nullptr)
	, m_overrun(false)
{
}


i386_device::frontend::~frontend()
{
}


const i386_device::opcode_desc *i386_device::frontend::describe_code(offs_t startpc, const uint8_t *code)
{
	m_code = code;
	const opcode_desc *const desclist = do_describe_code(
			[this] (opcode_desc &desc, const opcode_desc *prev) { return describe(desc, prev); },
			startpc);
	compute_flag_liveness(desclist);
	return desclist;
}


// the next bytes of the instruction, little Endian
uint32_t i386_device::frontend::fetch(opcode_desc &desc, int bytes)
{
	const uint32_t offset = (desc.pc & 0xfff) + desc.length;
	if (offset + bytes > 0x1000)
	{
		m_overrun = true;
		return 0;
	}
	uint32_t result = 0;
	for (int i = 0; i < bytes; i++)
		result |= uint32_t(m_code[offset + i]) << (8 * i);
	desc.length += bytes;
	return result;
}


// the registers and the displacement of a modrm memory operand; returns true if the stack segment is the default
bool i386_device::frontend::decode_address(opcode_desc &desc)
{
	const uint8_t mod = BIT(desc.modrm, 6, 2);
	const uint8_t rm = desc.rm();

	if (desc.address32)
	{
		desc.base = rm;
		if (rm == ESP)
		{
			const uint8_t sib = fetch(desc, 1);
			desc.base = sib & 7;
			desc.scale = BIT(sib, 6, 2);
			if (BIT(sib, 3, 3) != ESP)
				desc.index = BIT(sib, 3, 3);
		}
		if (desc.base == EBP && mod == 0)
		{
			desc.base = opcode_desc::REG_NONE;
			desc.disp = fetch(desc, 4);
		}
		if (mod == 1)
			desc.disp = int8_t(fetch(desc, 1));
		else if (mod == 2)
			desc.disp = fetch(desc, 4);
		return desc.base == ESP || desc.base == EBP;
	}
	else
	{
		static constexpr uint8_t bases[8] = { EBX, EBX, EBP, EBP, ESI, EDI, EBP, EBX };
		static constexpr uint8_t indexes[8] = { ESI, EDI, ESI, EDI, opcode_desc::REG_NONE, opcode_desc::REG_NONE, opcode_desc::REG_NONE, opcode_desc::REG_NONE };

		desc.base = bases[rm];
		desc.index = indexes[rm];
		if (rm == 6 && mod == 0)
		{
			desc.base = opcode_desc::REG_NONE;
			desc.disp = fetch(desc, 2);
		}
		if (mod == 1)
			desc.disp = int8_t(fetch(desc, 1));
		else if (mod == 2)
			desc.disp = int16_t(fetch(desc, 2));
		return desc.base == EBP;
	}
}


bool i386_device::frontend::describe(opcode_desc &desc, const opcode_desc *prev)
{
	m_overrun = false;
	desc.operand32 = desc.address32 = m_cpu.m_sreg[CS].d != 0;

	// prefixes; like in the interpreter, repeated size prefixes count once
	int segment = -1;
	bool operand_prefix = false, address_prefix = false;
	bool interpret = false;
	for (bool prefix = true; prefix && !m_overrun; )
	{
		desc.opcode = fetch(desc, 1);
		switch (desc.opcode)
		{
		case 0x26: segment = ES; desc.prefix_cycles += m_cpu.drc_cycles(0); break;
		case 0x2e: segment = CS; break;
		case 0x36: segment = SS; desc.prefix_cycles += m_cpu.drc_cycles(0); break;
		case 0x3e: segment = DS; desc.prefix_cycles += m_cpu.drc_cycles(0); break;
		case 0x64: segment = FS; desc.prefix_cycles += m_cpu.drc_cycles(1); break;
		case 0x65: segment = GS; desc.prefix_cycles += m_cpu.drc_cycles(1); break;
		case 0x66:
			if (!operand_prefix)
				desc.operand32 = !desc.operand32;
			operand_prefix = true;
			break;
		case 0x67:
			if (!address_prefix)
				desc.address32 = !desc.address32;
			address_prefix = true;
			break;
		case 0xf0:
		case 0xf2:
		case 0xf3:
			interpret = true;
			break;
		default:
			prefix = false;
			break;
		}
		// too long: the interpreter keeps going, but nobody writes code like that
		if (desc.length > 15)
			m_overrun = true;
	}

	uint8_t form;
	if (desc.opcode == 0x0f)
	{
		const uint8_t second = fetch(desc, 1);
		desc.opcode = 0x0f00 | second;
		form = two_byte_forms[second];
		if (second == 0x38 || second == 0x3a)
		{
			fetch(desc, 1);
			form = (second == 0x38) ? M : (M | B);
		}
	}
	else
	{
		form = one_byte_forms[desc.opcode];
	}

	desc.io = ((desc.opcode & 0xfff4) == 0x00e4) || ((desc.opcode & 0xfffc) == 0x006c) ;
	desc.system = changes_system_state(desc.opcode);

	bool stack = false;
	if (form & MODRM)
	{
		desc.has_modrm = true;
		desc.modrm = fetch(desc, 1);
		if ((desc.opcode & 0xfffc) == 0x0f20)
			desc.memory = false;    // control and debug register moves ignore the mode bits
		else if (desc.modrm < 0xc0)
		{
			desc.memory = true;
			stack = decode_address(desc);
		}
		if ((desc.opcode & 0xfffe) == 0x00f6 && desc.reg() < 2)
			form |= (desc.opcode & 1) ? V : B;
	}
	desc.segment = (segment >= 0) ? segment : stack ? SS : DS;

	const int vbytes = desc.operand32 ? 4 : 2;
	switch (form & IMM_MASK)
	{
	case IMM_8:
		desc.imm = int8_t(fetch(desc, 1));
		break;
	case IMM_V:
		desc.imm = fetch(desc, vbytes);
		break;
	case IMM_16:
		desc.imm = fetch(desc, 2);
		break;
	case IMM_16_8:
		fetch(desc, 3);
		break;
	case IMM_FAR:
		fetch(desc, vbytes);
		fetch(desc, 2);
		break;
	case IMM_OFFS:
		desc.memory = true;
		desc.disp = fetch(desc, desc.address32 ? 4 : 2);
		break;
	}

	desc.flags_used = opcode_desc::FLAG_ALL;
	if (m_overrun)
	{
		// the page ends before the instruction does (or it is nothing but prefixes)
		desc.length = std::min<uint32_t>(0x1000 - (desc.pc & 0xfff), 15);
		desc.set_end_sequence();
		return true;
	}
	if (!interpret)
		describe_native(desc);
	if (((desc.pc & 0xfff) + desc.length) == 0x1000)
		desc.set_end_sequence();
	return true;
}


void i386_device::frontend::describe_branch(opcode_desc &desc, bool conditional, offs_t target)
{
	desc.target = target;
	if (!((target ^ desc.pc) & 0xfffff000))
		desc.targetpc = target;
	if (conditional)
	{
		desc.set_is_conditional_branch();
	}
	else
	{
		desc.set_is_unconditional_branch();
		desc.set_end_sequence();
	}
}


// decides if there is a generator for the instruction; has to match i386_device::generate_opcode()
void i386_device::frontend::describe_native(opcode_desc &desc)
{
	constexpr uint8_t ALL = opcode_desc::FLAG_ALL;
	const offs_t next = desc.pc + desc.length;
	const uint8_t op = desc.opcode & 0xff;

	desc.native = true;
	desc.flags_used = 0;

	if (desc.opcode < 0x100)
	{
		if (op < 0x40 && (op & 7) < 6)
		{
			// ALU operations; ADC and SBB need the carry
			if ((op & 0x38) == 0x10 || (op & 0x38) == 0x18)
				desc.flags_used = opcode_desc::FLAG_CF;
			desc.flags_written = ALL;
		}
		else if (op >= 0x40 && op < 0x50)
		{
			desc.flags_written = ALL & ~opcode_desc::FLAG_CF;
		}
		else if (op >= 0x50 && op < 0x60)
		{
			desc.flags_used = ALL;
		}
		else if (op >= 0x70 && op < 0x80)
		{
			desc.flags_used = ALL;
			describe_branch(desc, true, next + desc.imm);
		}
		else if ((op >= 0x91 && op < 0x98) || (op >= 0xb0 && op < 0xc0))
		{
			// XCHG and MOV without flags
		}
		else switch (op)
		{
		case 0x68: case 0x6a:                       // PUSH immediate
			desc.flags_used = ALL;
			break;

		case 0x69: case 0x6b:                       // IMUL with immediate
			desc.flags_written = ALL;
			break;

		case 0x80: case 0x81: case 0x82: case 0x83: // ALU operations with immediate
			if (op == 0x82)
				desc.native = false;
			if (desc.reg() == 2 || desc.reg() == 3)
				desc.flags_used = opcode_desc::FLAG_CF;
			desc.flags_written = ALL;
			break;

		case 0x84: case 0x85: case 0xa8: case 0xa9: // TEST
			desc.flags_written = ALL;
			break;

		case 0x86: case 0x87:                       // XCHG, locks the bus with a memory operand
			desc.native = !desc.memory;
			break;

		case 0x88: case 0x89: case 0x8a: case 0x8b: // MOV
		case 0xa0: case 0xa1: case 0xa2: case 0xa3:
		case 0xc6: case 0xc7:
			break;

		case 0x8d:                                  // LEA
			desc.native = desc.memory;
			desc.memory = false;
			return;

		case 0x90: case 0x98: case 0x99:            // NOP, CBW, CWD
		case 0xfc: case 0xfd:                       // CLD, STD
			break;

		case 0xf8: case 0xf9:                       // CLC, STC
			desc.flags_used = ALL & ~opcode_desc::FLAG_CF;
			desc.flags_written = opcode_desc::FLAG_CF;
			break;

		case 0xc0: case 0xc1: case 0xd0: case 0xd1: // shifts by a constant
			if (op >= 0xd0)
				desc.imm = 1;
			desc.imm &= 0x1f;
			desc.native = desc.reg() >= 4 && desc.imm != 0;
			desc.flags_written = ALL;
			break;

		case 0xc2: case 0xc3:                       // RET
			desc.flags_used = ALL;
			describe_branch(desc, false, BRANCH_TARGET_DYNAMIC);
			break;

		case 0xc9:                                  // LEAVE
			desc.flags_used = ALL;
			desc.native = desc.operand32 == (m_cpu.m_sreg[SS].d != 0);
			break;

		case 0xe2: case 0xe3:                       // LOOP, JCXZ
			desc.flags_used = ALL;
			describe_branch(desc, true, next + desc.imm);
			break;

		case 0xe8: case 0xe9:                       // CALL, JMP
			desc.flags_used = ALL;
			describe_branch(desc, false, next + (desc.operand32 ? desc.imm : int16_t(desc.imm)));
			break;

		case 0xeb:                                  // JMP short
			desc.flags_used = ALL;
			describe_branch(desc, false, next + desc.imm);
			break;

		case 0xf6: case 0xf7:                       // TEST, NOT, NEG
			desc.native = desc.reg() == 0 || desc.reg() == 2 || desc.reg() == 3;
			if (desc.reg() != 2)
				desc.flags_written = ALL;
			break;

		case 0xfe:                                  // INC, DEC
			desc.native = desc.reg() < 2;
			desc.flags_written = ALL & ~opcode_desc::FLAG_CF;
			break;

		case 0xff:
			switch (desc.reg())
			{
			case 0: case 1:                         // INC, DEC
				desc.flags_written = ALL & ~opcode_desc::FLAG_CF;
				break;
			case 2: case 4:                         // CALL, JMP indirect
				desc.flags_used = ALL;
				describe_branch(desc, false, BRANCH_TARGET_DYNAMIC);
				break;
			case 6:                                 // PUSH
				desc.flags_used = ALL;
				break;
			default:
				desc.native = false;
				break;
			}
			break;

		default:
			desc.native = false;
			break;
		}
	}
	else
	{
		if (op >= 0x40 && op < 0x50)                // CMOV, on the Pentium Pro and later
		{
			desc.native = m_cpu.m_opcode_table2_32[op] != &i386_device::i386_invalid;
			desc.flags_used = ALL;
		}
		else if (op >= 0x80 && op < 0x90)           // Jcc near
		{
			desc.flags_used = ALL;
			describe_branch(desc, true, next + (desc.operand32 ? desc.imm : int16_t(desc.imm)));
		}
		else if (op >= 0x90 && op < 0xa0)           // SETcc
		{
			desc.flags_used = ALL;
		}
		else if (op == 0xaf)                        // IMUL
		{
			desc.flags_written = ALL;
		}
		else if (op == 0xb6 || op == 0xb7 || op == 0xbe || op == 0xbf)  // MOVZX, MOVSX
		{
			// 66 0f b7/bf have a word destination and are not worth it
			desc.native = desc.operand32 || !(op & 1);
		}
		else
		{
			desc.native = false;
		}
	}

	// a memory access can fault, and the handler finds the flags on its stack
	if (!desc.native || desc.memory)
		desc.flags_used = ALL;
	if (!desc.native)
		desc.flags_written = 0;
}


void i386_device::frontend::compute_flag_liveness(const opcode_desc *desclist)
{
	std::vector<opcode_desc *> sequence;
	for (const opcode_desc *desc = desclist; desc != nullptr; desc = desc->next())
	{
		sequence.push_back(const_cast<opcode_desc *>(desc));
		if (desc->end_sequence() || desc->next() == nullptr)
		{
			uint8_t live = opcode_desc::FLAG_ALL;
			for (auto it = sequence.rbegin(); it != sequence.rend(); ++it)
			{
				// a write can end the block after the instruction
				(*it)->flags_live = (*it)->memory ? uint8_t(opcode_desc::FLAG_ALL) : live;
				live = (live & ~(*it)->flags_written) | (*it)->flags_used;
			}
			sequence.clear();
		}
	}
}

// license:BSD-3-Clause
// copyright-holders:rfka01
#ifndef MAME_CPU_I386_I386FE_H
#define MAME_CPU_I386_I386FE_H

#pragma once

#include "i386.h"

#include "cpu/drcfe.h"

// the linear address of the current instruction, the cycles accumulated in the sequence before it, and its last byte
#define MAPVAR_PC                       uml::M0
#define MAPVAR_CYCLES                   uml::M1
#define MAPVAR_LAST                     uml::M2

class i386_device::opcode_desc : public opcode_desc_base<opcode_desc, 1>
{
public:
	// the arithmetic flags, for the liveness analysis
	enum : uint8_t
	{
		FLAG_CF = 0x01,
		FLAG_PF = 0x02,
		FLAG_AF = 0x04,
		FLAG_ZF = 0x08,
		FLAG_SF = 0x10,
		FLAG_OF = 0x20,
		FLAG_ALL = 0x3f
	};

	static constexpr uint8_t REG_NONE = 0xff;

	offs_t target;          // branch target, also when it is outside the code window
	uint16_t opcode;        // 0x00-0xff, or 0x0f00-0x0fff for the two-byte opcodes
	uint8_t modrm;
	uint8_t base;           // address registers of the memory operand, REG_NONE if not used
	uint8_t index;
	uint8_t scale;
	uint8_t segment;        // segment of the memory operand, overrides applied
	uint32_t disp;
	uint32_t imm;           // immediate operand, sign-extended where the instruction does that
	uint32_t prefix_cycles; // cost of the segment prefixes
	bool operand32;
	bool address32;
	bool has_modrm;
	bool memory;            // has a memory operand (by modrm or by offset)
	bool native;            // there is a generator for it; the interpreter executes it otherwise
	bool system;            // can change something that compiled code relies on without causing a fault
	bool io;                // accesses a port, which may change the memory map
	uint8_t flags_used;     // flags that have to be right before the instruction
	uint8_t flags_written;
	uint8_t flags_live;     // flags that somebody may look at after the instruction

	uint8_t reg() const { return BIT(modrm, 3, 3); }
	uint8_t rm() const { return modrm & 7; }

	void reset(offs_t curpc, bool in_delay_slot)
	{
		opcode_desc_base::reset(curpc, in_delay_slot);

		target = 0;
		opcode = 0;
		modrm = 0;
		base = index = REG_NONE;
		scale = 0;
		segment = 0;
		disp = 0;
		imm = 0;
		prefix_cycles = 0;
		operand32 = address32 = false;
		has_modrm = false;
		memory = false;
		native = false;
		system = false;
		io = false;
		flags_used = flags_written = 0;
		flags_live = FLAG_ALL;
	}
};


class i386_device::frontend : public drc_frontend_base<opcode_desc>
{
public:
	// construction/destruction
	frontend(i386_device &cpu, uint32_t window_start, uint32_t window_end, uint32_t max_sequence);
	~frontend();

	// code is the page of host memory that holds startpc
	const opcode_desc *describe_code(offs_t startpc, const uint8_t *code);

private:
	bool describe(opcode_desc &desc, const opcode_desc *prev);
	bool decode_address(opcode_desc &desc);
	void describe_native(opcode_desc &desc);
	void describe_branch(opcode_desc &desc, bool conditional, offs_t target);
	void compute_flag_liveness(const opcode_desc *desclist);
	uint32_t fetch(opcode_desc &desc, int bytes);

	i386_device &m_cpu;
	const uint8_t *m_code;  // host memory of the page being described
	bool m_overrun;         // the instruction leaves the page
};

#endif // MAME_CPU_I386_I386FE_H

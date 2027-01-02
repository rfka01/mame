// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    Intel 8088 and 8086, running their microcode

    The execution unit runs the chip's own microcode, one microinstruction
    per clock, from the contents transcribed from the die: the microcode
    ROM, its address decoder, the translation ROM for jumps and calls, and
    the group decode PLA.  They are loaded as ROMs; the ROM files are made
    from the transcriptions with i8088mc_rom.py.  The loader takes the
    opcode and ModRM bytes from the queue as on the chip, and the bus
    interface unit is clocked one T-state at a time.  All state lives in
    the device between clocks, so the core can stop on any clock.

    The 8086 has the same address decoder and group decode PLA; its
    microcode and translation ROM differ in the interrupt acknowledge and
    in where they put jump targets.  Its bus is 16 bits wide and its queue
    holds 6 bytes instead of 4.

    Sources: the microcode and ROM transcriptions and the description of
    the microinstruction fields by reenigne (Andrew Jenner), his XTCE
    emulator and its successor XTCE-Blue (github.com/dbalsom/XTCE-Blue) by
    him and Daniel Balsom for the semantics of the fields and the bus unit,
    and Ken Shirriff's articles on the 8086 microcode engine.  XTCE-Blue is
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

    Bus transfers: a device asking for wait states during an access takes
    them from the cycle counter (adjust_icount); they become Tw states.
    Motherboard logic that works with the bus clock (the DMA arbitration of
    the IBM PC/XT) is called on every clock (set_bus_clock).

    Not yet: LOCK output, the 8087 queue status, RQ/GT.

***************************************************************************/

#include "emu.h"
#include "i8088mc.h"

#include "i86.h"

#include <bit>


DEFINE_DEVICE_TYPE(I8088MC, i8088mc_device, "i8088mc", "Intel 8088 (microcode)")
DEFINE_DEVICE_TYPE(I8086MC, i8086mc_device, "i8086mc", "Intel 8086 (microcode)")


namespace {

// group decode ROM outputs
enum : uint32_t
{
	G_MEMORY                = 0x0000001,
	G_INITIAL_EA_READ       = 0x0000002,
	G_UPC_FROM_OPCODE       = 0x0000004,
	G_NON_PREFIX            = 0x0000008,
	G_EFFECTIVE_ADDRESS     = 0x0000010,
	G_ADD_SUB_BOOL_ROTATE   = 0x0000020,
	G_NON_FLAG_SET          = 0x0000040,
	G_M_NOT_ACCUMULATOR     = 0x0000080,
	G_NON_SEGREG_EA         = 0x0000100,
	G_NO_DIRECTION_BIT      = 0x0000200,
	G_MICROCODED            = 0x0000400,
	G_NO_WIDTH_IN_BIT0      = 0x0000800,
	G_BYTE_OR_WORD_ACCESS   = 0x0001000,
	G_F1ZZ_FROM_PREFIX      = 0x0002000,
	G_INC_DEC               = 0x0004000,
	G_LOAD_REG_IMMEDIATE    = 0x0010000,
	G_WIDTH_IN_BIT3         = 0x0020000,
	G_CMC                   = 0x0040000,
	G_HLT                   = 0x0080000,
	G_REP                   = 0x0100000,
	G_SEGMENT_OVERRIDE      = 0x0200000,
	G_LOCK                  = 0x0400000,
	G_CLI                   = 0x0800000,
	G_LOAD_SEGMENT_REGISTER = 0x1000000
};

// a segment that is all zeros (D0: interrupt vectors and I/O ports)
constexpr int SEG_ZERO = 4;

} // anonymous namespace


ROM_START( i8088mc )
	ROM_REGION32_LE( 0x800, "microcode", 0 )
	ROM_LOAD( "i8088_microcode.bin", 0x000, 0x800, CRC(93266533) SHA1(5bda5b50b101e425da0e1708c2d5184cf2859b0e) )

	ROM_REGION32_LE( 0x200, "decoder", 0 )
	ROM_LOAD( "i8088_decoder.bin", 0x000, 0x200, CRC(3701f3bd) SHA1(93d3e789ee28248f809356ff1c94af565e2ace17) )

	ROM_REGION( 0x84, "translation", 0 )
	ROM_LOAD( "i8088_trans.bin", 0x00, 0x84, CRC(843fa9d9) SHA1(0a0cbb1316209f592a8e53fcfdc9fa2d15c53d77) )

	ROM_REGION32_LE( 0x130, "group", 0 )
	ROM_LOAD( "i8088_group.bin", 0x000, 0x130, CRC(af1096f3) SHA1(7ff1951e15d16c04591a1eda6424e9ea01604fe2) )
ROM_END

ROM_START( i8086mc )
	ROM_REGION32_LE( 0x800, "microcode", 0 )
	ROM_LOAD( "i8086_microcode.bin", 0x000, 0x800, CRC(8adbd9c4) SHA1(ad488acd97d0b92d04b9719a93d9a21764a11b9e) )

	ROM_REGION32_LE( 0x200, "decoder", 0 )
	ROM_LOAD( "i8088_decoder.bin", 0x000, 0x200, CRC(3701f3bd) SHA1(93d3e789ee28248f809356ff1c94af565e2ace17) )

	ROM_REGION( 0x84, "translation", 0 )
	ROM_LOAD( "i8086_trans.bin", 0x00, 0x84, CRC(2a7bf17d) SHA1(6c8e793011184d6f5164869762b94c55f8f4427f) )

	ROM_REGION32_LE( 0x130, "group", 0 )
	ROM_LOAD( "i8088_group.bin", 0x000, 0x130, CRC(af1096f3) SHA1(7ff1951e15d16c04591a1eda6424e9ea01604fe2) )
ROM_END

const tiny_rom_entry *i8088mc_device::device_rom_region() const
{
	return ROM_NAME(i8088mc);
}

const tiny_rom_entry *i8086mc_device::device_rom_region() const
{
	return ROM_NAME(i8086mc);
}


i8088mc_device::i8088mc_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock)
	: i8088mc_device(mconfig, I8088MC, tag, owner, clock, false)
{
}

i8086mc_device::i8086mc_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock)
	: i8086mc_device(mconfig, I8086MC, tag, owner, clock)
{
}

i8086mc_device::i8086mc_device(const machine_config &mconfig, device_type type, const char *tag, device_t *owner, uint32_t clock)
	: i8088mc_device(mconfig, type, tag, owner, clock, true)
{
}

i8088mc_device::i8088mc_device(const machine_config &mconfig, device_type type, const char *tag, device_t *owner, uint32_t clock, bool is_8086)
	: cpu_device(mconfig, type, tag, owner, clock)
	, m_rom_microcode(*this, "microcode")
	, m_rom_decoder(*this, "decoder")
	, m_rom_translation(*this, "translation")
	, m_rom_group(*this, "group")
	, m_program_config("program", ENDIANNESS_LITTLE, is_8086 ? 16 : 8, 20, 0)
	, m_io_config("io", ENDIANNESS_LITTLE, is_8086 ? 16 : 8, 16, 0)
	, m_is_8086(is_8086)
	, m_io_wait_cfg(0)
	, m_trace(nullptr)
{
}

device_memory_interface::space_config_vector i8088mc_device::memory_space_config() const
{
	return space_config_vector {
		std::make_pair(AS_PROGRAM, &m_program_config),
		std::make_pair(AS_IO, &m_io_config)
	};
}

std::unique_ptr<util::disasm_interface> i8088mc_device::create_disassembler()
{
	return std::make_unique<i386_disassembler>(this);
}

// The tables the core runs from: the fields of each microcode word, the row of
// the ROM each microcode address selects, the jump target for each input of the
// translation ROM, and the outputs of the group decode PLA for each opcode
// (0x100: the interrupt sequences).
void i8088mc_device::build_tables()
{
	for (int i = 0; i < 512; i++)
	{
		uint32_t const d = m_rom_microcode[i];
		uint8_t const s = BIT(d, 13) | ((d >> 10) & 0x06) | ((d >> 11) & 0x18);
		uint8_t const dd = BIT(d, 20) | ((d >> 18) & 0x02) | ((d >> 16) & 0x04) | ((d >> 14) & 0x08) | ((d >> 12) & 0x10);
		uint8_t typ = (d >> 7) & 7;
		if (!(typ & 4))
			typ >>= 1;
		s_microcode[i][0] = dd;
		s_microcode[i][1] = s;
		s_microcode[i][2] = (BIT(d, 10) << 3) | typ;
		s_microcode[i][3] = d & 0xff;
	}

	// each input bit of the decoder: which term bits look at it
	static const int inputs[11] = { 7, 2, 1, 0, 5, 6, 8, 9, 10, 3, 4 };
	for (int i = 0; i < 2048; i++)
	{
		s_microcode_row[i] = 0;
		for (int j = 0; j < 128; j++)
		{
			uint32_t const term = m_rom_decoder[j];
			if (!term)
				continue;
			bool match = true;
			for (int b = 0; (b < 11) && match; b++)
			{
				int const x = (term >> (inputs[b] * 2)) & 3;
				int const in = BIT(i, 10 - b);
				match = (x == 0) || ((x == 1) && in) || ((x == 2) && !in);
			}
			if (match)
			{
				s_microcode_row[i] = j;
				break;
			}
		}
	}

	std::fill(std::begin(s_translation), std::end(s_translation), 0);
	for (int r = 0; r < 33; r++)
	{
		uint8_t const mask = m_rom_translation[r * 4];
		uint8_t const match = m_rom_translation[r * 4 + 1];
		uint16_t const target = m_rom_translation[r * 4 + 2] | (m_rom_translation[r * 4 + 3] << 8);
		for (int j = 0; j < 256; j++)
			if ((j & mask) == match)
				s_translation[j] = target;
	}

	// the input plane rows that look at each opcode bit (one for 1, one for 0), and
	// the group signals of the columns without an output row
	static const int rows[18] = { 1, 0, 3, 2, 4, 6, 5, 7, 11, 10, 12, 13, 8, 9, 15, 14, 16, 17 };
	std::fill(std::begin(s_group), std::end(s_group), 0);
	for (int x = 0; x < 38; x++)
	{
		if ((x == 11) || (x == 35))
			continue;
		uint32_t const in = m_rom_group[x * 2], out = m_rom_group[x * 2 + 1];
		uint32_t extra = 0;
		switch (x)
		{
		case 10: extra = G_LOAD_REG_IMMEDIATE; break;
		case 12: extra = G_WIDTH_IN_BIT3; break;
		case 13: extra = G_CMC; break;
		case 14: extra = G_HLT; break;
		case 31: extra = G_REP; break;
		case 32: extra = G_SEGMENT_OVERRIDE; break;
		case 33: extra = G_LOCK; break;
		case 34: extra = G_CLI; break;
		// loading a segment register (no interrupt before the next instruction)
		case 36: case 37: extra = G_LOAD_SEGMENT_REGISTER; break;
		}
		for (int i = 0; i < 0x101; i++)
		{
			bool match = true;
			for (int j = 0; (j < 9) && match; j++)
			{
				bool const b = BIT(i, j);
				if ((BIT(in, rows[j * 2]) && b) || (BIT(in, rows[j * 2 + 1]) && !b))
					match = false;
			}
			if (match)
				s_group[i] |= (out & 0x7fff) | extra;
		}
	}
}

void i8088mc_device::device_start()
{
	build_tables();
	if (m_is_8086)
	{
		space(AS_PROGRAM).specific(m_program16);
		space(AS_IO).specific(m_io16);
	}
	else
	{
		space(AS_PROGRAM).specific(m_program);
		space(AS_IO).specific(m_io);
	}

	std::fill(std::begin(m_r), std::end(m_r), 0);
	m_r[R_ONES] = 0xffff;
	m_r[R_F] = 0xf002;
	m_icount = 0;
	m_intr = m_interrupt_pending = m_nmi_requested = false;
	m_nmi_samples = 0;
	m_test = true;
	m_clock = 0;
	m_debug_ip = 0;

	static char const *const names[] = { "AX", "CX", "DX", "BX", "SP", "BP", "SI", "DI" };
	static char const *const snames[] = { "ES", "CS", "SS", "DS" };
	auto const set_ip = [this] (uint16_t value) { m_r[R_PC] = value; m_queue = 0; m_q_len = 0; m_debug_ip = value; };
	state_add<uint16_t>(I8088MC_IP, "IP", [this] () { return m_debug_ip; }, set_ip).formatstr("%04X");
	for (int i = 0; i < 8; i++)
		state_add(I8088MC_AX + i, names[i], m_r[R_XA + i]).formatstr("%04X");
	for (int i = 0; i < 4; i++)
		state_add(I8088MC_ES + i, snames[i], m_r[R_RA + i]).formatstr("%04X");
	state_add(I8088MC_FLAGS, "F", m_r[R_F]).formatstr("%04X");
	state_add(I8088MC_TMPA, "TMPA", m_r[R_TMPA]).formatstr("%04X");
	state_add(I8088MC_TMPB, "TMPB", m_r[R_TMPB]).formatstr("%04X");
	state_add(I8088MC_TMPC, "TMPC", m_r[R_TMPC]).formatstr("%04X");
	state_add(I8088MC_IND, "IND", m_r[R_IND]).formatstr("%04X");
	state_add(I8088MC_OPR, "OPR", m_r[R_OPR]).formatstr("%04X");
	state_add(I8088MC_UPC, "UPC", m_upc).formatstr("%04X");
	state_add<uint32_t>(STATE_GENPC, "GENPC", [this] () { return physical(1, m_debug_ip); }, [this] (uint32_t value) { m_r[R_PC] = m_debug_ip = value - (m_r[R_RC] << 4); m_queue = 0; m_q_len = 0; }).noshow();
	state_add<uint32_t>(STATE_GENPCBASE, "CURPC", [this] () { return physical(1, m_debug_ip); }, [] (uint32_t) { }).noshow();
	state_add(STATE_GENFLAGS, "GENFLAGS", m_r[R_F]).formatstr("%9s").noshow();

	save_item(NAME(m_r));
	save_item(NAME(m_group));
	save_item(NAME(m_next_group));
	save_item(NAME(m_upc));
	save_item(NAME(m_next_upc));
	save_item(NAME(m_upc_return));
	save_item(NAME(m_last_upc));
	save_item(NAME(m_counter));
	save_item(NAME(m_alu));
	save_item(NAME(m_alu_input));
	save_item(NAME(m_segment_override));
	save_item(NAME(m_f1));
	save_item(NAME(m_repne));
	save_item(NAME(m_lock));
	save_item(NAME(m_locking));
	save_item(NAME(m_opcode));
	save_item(NAME(m_modrm));
	save_item(NAME(m_next_modrm));
	save_item(NAME(m_carry));
	save_item(NAME(m_zero));
	save_item(NAME(m_auxiliary));
	save_item(NAME(m_sign));
	save_item(NAME(m_overflow));
	save_item(NAME(m_parity));
	save_item(NAME(m_loader_state));
	save_item(NAME(m_rni));
	save_item(NAME(m_nx));
	save_item(NAME(m_state));
	save_item(NAME(m_source));
	save_item(NAME(m_destination));
	save_item(NAME(m_type));
	save_item(NAME(m_operands));
	save_item(NAME(m_update_flags));
	save_item(NAME(m_m_is_m));
	save_item(NAME(m_skip_rni));
	save_item(NAME(m_use_memory));
	save_item(NAME(m_word));
	save_item(NAME(m_segment));
	save_item(NAME(m_new_instruction));
	save_item(NAME(m_trap));
	save_item(NAME(m_interrupt_shadow));
	save_item(NAME(m_boundary_valid));
	save_item(NAME(m_boundary_ie));
	save_item(NAME(m_boundary_inhibited));
	save_item(NAME(m_carry_latch));
	save_item(NAME(m_super_zero));
	save_item(NAME(m_flags_next));
	save_item(NAME(m_flags_pending));
	save_item(NAME(m_flag_opcode));
	save_item(NAME(m_bus_state));
	save_item(NAME(m_io_type));
	save_item(NAME(m_last_io_type));
	save_item(NAME(m_status));
	save_item(NAME(m_io_address));
	save_item(NAME(m_io_read_data));
	save_item(NAME(m_io_write_data));
	save_item(NAME(m_io_data));
	save_item(NAME(m_io_segment));
	save_item(NAME(m_transfer_address));
	save_item(NAME(m_ad));
	save_item(NAME(m_bus_word));
	save_item(NAME(m_last_bus_word));
	save_item(NAME(m_ube));
	save_item(NAME(m_second_inta));
	save_item(NAME(m_ready_at_t2));
	save_item(NAME(m_halt_blocks_prefetch));
	save_item(NAME(m_aborted_prefetch));
	save_item(NAME(m_queue));
	save_item(NAME(m_q_len));
	save_item(NAME(m_prefetching));
	save_item(NAME(m_io_requested));
	save_item(NAME(m_queue_filled));
	save_item(NAME(m_queue_flushing));
	save_item(NAME(m_dequeueing));
	save_item(NAME(m_t4));
	save_item(NAME(m_t5));
	save_item(NAME(m_t6));
	save_item(NAME(m_qop));
	save_item(NAME(m_qbyte));
	save_item(NAME(m_wait_states));
	save_item(NAME(m_io_wait));
	save_item(NAME(m_io_wait_cfg));
	save_item(NAME(m_dma_wait));
	save_item(NAME(m_ready));
	save_item(NAME(m_clock));
	save_item(NAME(m_intr));
	save_item(NAME(m_interrupt_pending));
	save_item(NAME(m_nmi_requested));
	save_item(NAME(m_nmi_samples));
	save_item(NAME(m_test));
	save_item(NAME(m_debug_ip));
	save_item(NAME(m_after_prefix));

	set_icountptr(m_icount);
}

void i8088mc_device::device_reset()
{
	std::fill(std::begin(m_r), std::end(m_r), 0);
	m_r[R_RC] = 0xffff;
	m_r[R_ONES] = 0xffff;
	m_r[R_F] = 0xf002;

	m_group = m_next_group = 0;
	m_upc = 0x1800;
	m_next_upc = m_upc_return = 0;
	m_last_upc = 0xffff;
	m_counter = 0;
	m_alu = m_alu_input = 0;
	m_segment_override = -1;
	m_f1 = m_repne = m_lock = m_locking = false;
	m_opcode = m_modrm = m_next_modrm = 0;
	m_carry = m_zero = m_auxiliary = m_sign = m_overflow = false;
	m_parity = 0;
	m_loader_state = 0;
	m_rni = m_nx = false;
	m_state = ST_RUNNING;
	m_source = m_destination = m_type = m_operands = 0;
	m_update_flags = false;
	m_m_is_m = m_skip_rni = m_use_memory = m_word = false;
	m_segment = 3; // DS
	m_new_instruction = false;
	m_trap = m_interrupt_shadow = false;
	m_boundary_valid = m_boundary_ie = m_boundary_inhibited = false;
	m_carry_latch = m_super_zero = false;
	m_flags_next = 0;
	m_flags_pending = false;
	m_flag_opcode = 0;

	m_bus_state = B_TI;
	m_io_type = m_last_io_type = BS_PASV;
	m_status = BS_PASV;
	m_io_address = 0;
	m_io_read_data = m_io_write_data = m_io_data = 0;
	m_io_segment = 1;
	m_queue = 0;
	m_q_len = 0;
	m_prefetching = true;
	m_io_requested = m_queue_filled = m_queue_flushing = m_dequeueing = false;
	m_t4 = m_t5 = m_t6 = false;
	m_qop = QS_IDLE;
	m_qbyte = 0;
	m_transfer_address = m_ad = 0;
	m_bus_word = m_last_bus_word = m_ube = m_second_inta = false;
	m_ready_at_t2 = true;
	m_halt_blocks_prefetch = m_aborted_prefetch = false;

	m_wait_states = m_io_wait = 0;
	m_dma_wait = false;
	m_ready = true;
	m_nmi_requested = false;
	m_nmi_samples = 0;
	m_interrupt_pending = false;
	m_debug_ip = 0;
	m_after_prefix = false;
}

void i8088mc_device::execute_set_input(int inputnum, int state)
{
	if (inputnum == INPUT_LINE_NMI)
	{
		// NMI has to be high for two clocks
		if (state != CLEAR_LINE)
			m_nmi_samples = 2;
	}
	else if (inputnum == INPUT_LINE_IRQ0)
		m_intr = state != CLEAR_LINE;
	else if (inputnum == INPUT_LINE_TEST)
		m_test = state != CLEAR_LINE;
}

void i8088mc_device::state_string_export(const device_state_entry &entry, std::string &str) const
{
	if (entry.index() == STATE_GENFLAGS)
	{
		uint16_t const f = flags();
		str = string_format("%c%c%c%c%c%c%c%c%c",
				(f & 0x800) ? 'O' : '.', (f & 0x400) ? 'D' : '.', (f & 0x200) ? 'I' : '.',
				(f & 0x100) ? 'T' : '.', (f & 0x080) ? 'S' : '.', (f & 0x040) ? 'Z' : '.',
				(f & 0x010) ? 'A' : '.', (f & 0x004) ? 'P' : '.', (f & 0x001) ? 'C' : '.');
	}
}


//**************************************************************************
//  Registers
//**************************************************************************

void i8088mc_device::set_rb(int r, uint8_t v)
{
	uint16_t &w = m_r[R_XA + (r & 3)];
	if (r & 4)
		w = (w & 0x00ff) | (v << 8);
	else
		w = (w & 0xff00) | v;
}

uint32_t i8088mc_device::physical(int seg, uint16_t offset) const
{
	uint16_t const base = (seg == SEG_ZERO) ? 0 : m_r[seg & 3];
	return ((base << 4) + offset) & 0xfffff;
}

// The execution unit writes the flags at the end of the clock.  The next one still sees the old ones when it starts,
// which delays the effect of STI and CLI on INTR.  The flag instructions are not microcoded and work on the flags
// directly.  Returns if INTR is enabled.
bool i8088mc_device::clock_flags()
{
	finish_flags();
	bool const enabled = intf() && !(m_group & G_CLI);
	switch (m_flag_opcode)
	{
	case 0xf5: flags() ^= 0x001; break; // CMC
	case 0xf8: flags() &= ~0x001; break; // CLC
	case 0xf9: flags() |= 0x001; break; // STC
	case 0xfa: flags() &= ~0x200; break; // CLI
	case 0xfb: flags() |= 0x200; break; // STI
	case 0xfc: flags() &= ~0x400; break; // CLD
	case 0xfd: flags() |= 0x400; break; // STD
	}
	m_flag_opcode = 0;
	return enabled;
}


//**************************************************************************
//  Bus unit
//**************************************************************************

uint16_t i8088mc_device::bus_read(uint8_t status, uint32_t addr, int bytes)
{
	if (status == BS_IOR)
	{
		if (!m_is_8086)
			return m_io.read_byte(addr & 0xffff);
		return (bytes == 2) ? m_io16.read_word(addr & 0xffff) : m_io16.read_byte(addr & 0xffff);
	}
	if (!m_is_8086)
		return m_program.read_byte(addr);
	return (bytes == 2) ? m_program16.read_word(addr) : m_program16.read_byte(addr);
}

void i8088mc_device::bus_write(uint8_t status, uint32_t addr, uint16_t data, int bytes)
{
	if (status == BS_IOW)
	{
		if (!m_is_8086)
			m_io.write_byte(addr & 0xffff, data);
		else if (bytes == 2)
			m_io16.write_word(addr & 0xffff, data);
		else
			m_io16.write_byte(addr & 0xffff, data);
	}
	else
	{
		if (!m_is_8086)
			m_program.write_byte(addr, data);
		else if (bytes == 2)
			m_program16.write_word(addr, data);
		else
			m_program16.write_byte(addr, data);
	}
}

// The start of the data phase of a bus cycle, in T2.  A memory device asking for wait
// states takes them from the cycle counter (adjust_icount), which advances total_cycles();
// a timer adjusted during the access may abort the timeslice instead, which zeroes the
// counter but leaves total_cycles() alone.  Only the former become wait states.
// An I/O cycle only learns its wait states here: peripherals take written data at the
// rising edge of WR and the 8088 takes read data at the end of the last T3 or Tw, so
// the device is accessed at the end of that clock (complete_io).  This decides where
// timer latch and load commands fall between the counter's clock edges (8088 MPH checks
// that to a timer clock) and where CRTC writes fall in the character (Area 5150).
void i8088mc_device::bus_transfer()
{
	u64 const total = total_cycles();
	int const bytes = m_bus_word ? 2 : 1;
	m_wait_states = 0;
	m_io_wait = 0;
	switch (m_io_type)
	{
	case BS_CODE:
	case BS_MEMR:
		m_io_data = bus_read(m_io_type, m_transfer_address, bytes);
		break;
	case BS_IOR:
	case BS_IOW:
		m_io_wait = m_io_wait_cfg;
		break;
	case BS_MEMW:
		bus_write(m_io_type, m_transfer_address, m_io_write_data, bytes);
		break;
	case BS_INTA:
		// the second of the two acknowledge cycles reads the vector
		if (!m_second_inta)
			m_io_data = standard_irq_callback(0, physical(1, real_ip())) & 0xff;
		else
			m_io_data = 0xff;
		break;
	default:
		break;
	}
	int const waits = int(total_cycles() - total);
	if (waits > 0)
	{
		m_wait_states += waits;
		m_icount += waits;
	}
}

bool i8088mc_device::can_start_prefetch() const
{
	if (!m_prefetching || m_halt_blocks_prefetch)
		return false;
	if (m_io_requested || (m_io_type != BS_PASV) || m_t4)
		return false;
	return !m_queue_filled;
}

uint8_t i8088mc_device::complete_io(bool write)
{
	if (!m_ready)
	{
		if (m_wait_states)
			m_wait_states--;
		if (m_io_wait && !m_dma_wait)
			m_io_wait--;
		return B_TW;
	}
	if (m_io_type == BS_IOR)
		m_io_data = bus_read(m_io_type, m_transfer_address, m_bus_word ? 2 : 1);
	else if (m_io_type == BS_IOW)
		bus_write(m_io_type, m_transfer_address, m_io_write_data, m_bus_word ? 2 : 1);
	uint16_t const data = write ? m_io_write_data : m_io_data;
	if (m_is_8086)
	{
		// a byte lane that nothing drives keeps what was on the multiplexed bus
		if (m_bus_word)
			m_ad = (m_ad & 0xf0000) | data;
		else if (m_transfer_address & 1)
			m_ad = (m_ad & 0xf00ff) | ((data & 0xff) << 8);
		else
			m_ad = (m_ad & 0xfff00) | (data & 0xff);
		m_io_read_data = (m_transfer_address & 1) ? swapendian_int16(m_ad) : uint16_t(m_ad);
	}
	else
	{
		m_ad = (m_ad & 0xfff00) | (data & 0xff);
		m_io_read_data = data & 0xff;
	}
	m_last_bus_word = m_bus_word;
	m_status = BS_PASV;
	m_last_io_type = m_io_type;
	m_io_type = BS_PASV;
	return B_T4;
}


//**************************************************************************
//  Execution unit
//**************************************************************************

uint8_t i8088mc_device::queue_read()
{
	m_dequeueing = true;
	return m_queue & 0xff;
}

// both bytes of the register go to the execution unit, a selected high byte in the low half
uint16_t i8088mc_device::register_operand(int r) const
{
	if (m_word)
		return m_r[R_XA + r];
	uint16_t const w = m_r[R_XA + (r & 3)];
	return (r & 4) ? swapendian_int16(w) : w;
}

uint16_t i8088mc_device::get_mem_or_reg(bool mem)
{
	if (mem)
	{
		if (m_use_memory)
			return m_r[R_OPR];
		return register_operand(m_modrm & 7);
	}
	int const reg = (m_modrm >> 3) & 7;
	if (!(m_group & G_NON_SEGREG_EA))
		return sr(reg);
	return register_operand(reg);
}

void i8088mc_device::set_mem_or_reg(bool mem, uint16_t v)
{
	if (mem)
	{
		if (m_use_memory)
			m_r[R_OPR] = v;
		else if (!m_word)
			set_rb(m_modrm & 7, v);
		else
			rw(m_modrm & 7) = v;
	}
	else
	{
		int const reg = (m_modrm >> 3) & 7;
		if (!(m_group & G_NON_SEGREG_EA))
			sr(reg) = v;
		else if (!m_word)
			set_rb(reg, v);
		else
			rw(reg) = v;
	}
}

void i8088mc_device::load_alu_flags(uint16_t f)
{
	m_carry = f & 0x001;
	m_parity = f & 0x004;
	m_auxiliary = f & 0x010;
	m_zero = f & 0x040;
	m_sign = f & 0x080;
	m_overflow = f & 0x800;
}

void i8088mc_device::start_instruction()
{
	if (m_group & G_NON_PREFIX)
	{
		m_segment_override = -1;
		m_f1 = false;
		m_repne = false;
		m_lock = false;
	}
	m_opcode = m_next_upc >> 4;
	m_group = m_next_group;
}

void i8088mc_device::start_microcode_instruction()
{
	m_loader_state = 2;
	m_after_prefix = false;
	start_instruction();
	m_upc = m_next_upc;
	m_word = true;
	if (!(m_group & G_NO_WIDTH_IN_BIT0) && !BIT(m_opcode, 0))
		m_word = false;
	if (!(m_group & G_BYTE_OR_WORD_ACCESS))
		m_word = false;
	load_alu_flags(m_flags_pending ? m_flags_next : flags());
	m_alu = 0; // ADD tmpa, assumed by the effective address calculation
	m_alu_input = 0;
	m_m_is_m = (m_group & G_NO_DIRECTION_BIT) || !BIT(m_opcode, 1);
	m_rni = false;
	m_nx = false;
	m_skip_rni = false;
	m_state = ST_RUNNING;

	if (m_is_8086)
	{
		m_modrm = 0;
		m_use_memory = m_carry_latch = false;
	}
	if (m_group & G_EFFECTIVE_ADDRESS)
	{
		// the address arithmetic leaves the carry alone
		m_carry_latch = false;
		// the effective address routines return with RTN
		m_modrm = m_next_modrm;
		if (!(m_group & G_UPC_FROM_OPCODE))
		{
			m_upc = ((m_modrm << 1) & 0x70) | 0xf00 | ((m_opcode & 1) << 12) | ((m_opcode & 8) << 4);
			m_state = ST_SINGLE_CYCLE_WAIT;
		}
		m_use_memory = (m_modrm & 0xc0) != 0xc0;
		if (m_use_memory)
		{
			uint16_t const t = s_translation[2 + ((m_modrm & 7) << 3) + (m_modrm & 0xc0)];
			m_segment = BIT(t, 0) ? 2 : 3;
			m_upc_return = m_upc;
			m_upc = t >> 1;
			m_state = ST_SINGLE_CYCLE_WAIT;
		}
	}
	if (m_group & G_LOAD_SEGMENT_REGISTER)
		m_interrupt_shadow = true;
}

void i8088mc_device::start_non_microcode_instruction()
{
	m_loader_state = 0;
	start_instruction();
	m_after_prefix = !(m_group & G_NON_PREFIX);
	if (m_group & G_LOCK)
	{
		m_locking = true;
	}
	else if (m_group & G_REP)
	{
		m_f1 = true;
		m_repne = !BIT(m_opcode, 0);
	}
	else if (m_group & G_SEGMENT_OVERRIDE)
	{
		m_segment_override = (m_opcode >> 3) & 3;
	}
	else if (m_group & G_HLT)
	{
		m_loader_state = 2;
		m_rni = false;
		m_nx = false;
		m_state = ST_HALTING_START;
	}
	else if ((m_group & G_CMC) || !(m_group & G_NON_FLAG_SET))
	{
		m_flag_opcode = m_opcode;
	}
}

void i8088mc_device::set_next_microcode(int state, int address)
{
	m_boundary_valid = false;
	m_next_upc = address;
	m_loader_state = state | 1;
	m_next_group = s_group[address >> 4];
}

// Interrupts are selected once per instruction, with INTR as it was when the instruction before ended, and not after
// a segment register has been loaded.
bool i8088mc_device::accept_interrupt(int state, bool int_enabled)
{
	if (!m_boundary_valid)
	{
		m_boundary_valid = true;
		m_boundary_ie = int_enabled;
		m_boundary_inhibited = m_interrupt_shadow;
		m_interrupt_shadow = false;
	}
	if (m_boundary_inhibited)
		return false;

	int address;
	if (m_nmi_requested)
	{
		m_nmi_requested = false;
		address = 0x1001;
	}
	else if (m_boundary_ie && m_interrupt_pending)
		address = 0x1002;
	else if (m_trap)
		address = 0x1000;
	else
		return false;
	set_next_microcode(state, address);
	m_trap = tf() && (address != 0x1000);
	return true;
}

void i8088mc_device::read_opcode(int state, bool int_enabled)
{
	// a prefix belongs to the instruction
	if (!m_after_prefix && accept_interrupt(state, int_enabled))
		return;

	if (m_q_len)
	{
		uint16_t const ip = real_ip();
		uint8_t const opcode = queue_read();
		m_qop = QS_FIRST;
		m_qbyte = opcode;
		if (!m_after_prefix)
		{
			// a trap follows the instruction that started with TF
			m_trap = tf();
			m_debug_ip = ip;
			m_new_instruction = true;
			if (machine().debug_enabled())
				debugger_instruction_hook(physical(1, ip));
		}
		set_next_microcode(state, opcode << 4);
		return;
	}
	m_loader_state = state & 2;
}

bool i8088mc_device::condition(int n)
{
	switch (n)
	{
	case 0x00: // F1ZZ
		if (m_group & G_F1ZZ_FROM_PREFIX)
			return zf() == (m_f1 && m_repne);
		return zf() != BIT(m_opcode, 0);
	case 0x01: // MOD1: short displacement
		return m_modrm & 0x40;
	case 0x02: // L8: short immediate
		if (m_group & G_LOAD_REG_IMMEDIATE)
			return !(m_opcode & 8);
		return !BIT(m_opcode, 0) || ((m_opcode & 6) == 2);
	case 0x03: // Z
		return zf();
	case 0x04: // NCZ
		--m_counter;
		return m_counter != -1;
	case 0x05: // TEST pin inactive
		return !m_test;
	case 0x06: // OF
		return of();
	case 0x07: // CY
		return m_carry;
	case 0x08: // UNC
		return true;
	case 0x09: // NF1
		return !m_f1;
	case 0x0a: // NZ, of all 16 bits
		return !m_super_zero;
	case 0x0b: // X0: bit 3 of the opcode or of the ModRM byte
		if (!(m_group & G_UPC_FROM_OPCODE))
			return m_modrm & 8;
		return m_opcode & 8;
	case 0x0c: // NCY
		return !m_carry;
	case 0x0d: // F1
		return m_f1;
	case 0x0e: // INT
		return m_nmi_requested || m_trap || (intf() && m_interrupt_pending && !m_interrupt_shadow);
	}

	// XC: the condition of a conditional jump opcode
	bool jump = false;
	switch (m_opcode & 0x0e)
	{
	case 0x00: jump = of(); break;
	case 0x02: jump = cf(); break;
	case 0x04: jump = zf(); break;
	case 0x06: jump = cf() || zf(); break;
	case 0x08: jump = sf(); break;
	case 0x0a: jump = pf(); break;
	case 0x0c: jump = sf() != of(); break;
	case 0x0e: jump = (sf() != of()) || zf(); break;
	}
	return BIT(m_opcode, 0) ? !jump : jump;
}

uint32_t i8088mc_device::read_source()
{
	switch (m_source)
	{
	case R_Q:
		if (!m_q_len)
		{
			m_state = ST_WAIT_QUEUE_DATA;
			return 0;
		}
		m_qop = QS_SUBSEQUENT;
		m_qbyte = m_queue & 0xff;
		return queue_read();
	case R_A: case R_C: case R_E: case R_L:
		return rb(m_source & 3);
	case R_X: case R_B:
		return rb((m_source & 3) + 4);
	case R_M:
		if (!(m_group & G_M_NOT_ACCUMULATOR))
			return (m_word || m_is_8086) ? m_r[R_XA] : (m_r[R_XA] & 0xff);
		if (!(m_group & G_EFFECTIVE_ADDRESS))
			return rw(m_opcode & 7);
		return get_mem_or_reg(m_m_is_m);
	case R_R:
		if (!(m_group & G_EFFECTIVE_ADDRESS))
			return sr((m_opcode >> 3) & 7);
		return get_mem_or_reg(!m_m_is_m);
	case R_SIGMA:
	{
		uint16_t const v = do_alu();
		if (m_update_flags)
		{
			flags_input() = (flags() & 0xf702) | (m_overflow ? 0x800 : 0) | (m_sign ? 0x80 : 0) | (m_zero ? 0x40 : 0)
					| (m_auxiliary ? 0x10 : 0) | (m_parity ? 0x04 : 0) | (m_carry ? 1 : 0);
		}
		return v;
	}
	case R_CR:
		// the low bits of the microcode address: the interrupt number of INT0..INT3
		m_word = true;
		return m_upc & 0xf;
	}
	return m_r[m_source];
}

void i8088mc_device::write_destination(uint32_t v)
{
	switch (m_destination)
	{
	case R_A: case R_C: case R_E: case R_L:
		set_rb(m_destination & 3, v);
		break;
	case R_F:
		flags_input() = (v & 0x0fd5) | 0xf002;
		break;
	case R_X: case R_B:
		set_rb((m_destination & 3) + 4, v);
		break;
	case R_M:
		if (m_alu == 7) // CMP writes nothing
			break;
		if (!(m_group & G_M_NOT_ACCUMULATOR))
		{
			if (!m_word)
				set_rb(0, v);
			else
				m_r[R_XA] = v;
			break;
		}
		if (!(m_group & G_EFFECTIVE_ADDRESS))
		{
			// bit 3 of the opcode selects the width of MOV r,imm
			if (((m_group & G_LOAD_REG_IMMEDIATE) && !(m_opcode & 8)) || ((m_group & G_WIDTH_IN_BIT3) && (m_opcode & 8)))
				set_rb(m_opcode & 7, v);
			else
				rw(m_opcode & 7) = v;
		}
		else
		{
			set_mem_or_reg(m_m_is_m, v);
			m_skip_rni = m_m_is_m && m_use_memory;
		}
		break;
	case R_R:
		if (!(m_group & G_EFFECTIVE_ADDRESS))
			sr((m_opcode >> 3) & 7) = v;
		else
			set_mem_or_reg(!m_m_is_m, v);
		break;
	case 20: // tmpaL
		m_r[R_TMPA] = (m_r[R_TMPA] & 0xff00) | (v & 0xff);
		break;
	case 21: // tmpbL, sign extended into tmpb
		m_r[R_TMPB] = ((v & 0x80) ? 0xff00 : 0) | (v & 0xff);
		break;
	case 22: // tmpaH
		m_r[R_TMPA] = (m_r[R_TMPA] & 0xff) | (v << 8);
		break;
	case 23: // tmpbH
		m_r[R_TMPB] = (m_r[R_TMPB] & 0xff) | (v << 8);
		break;
	default:
		m_r[m_destination] = v;
		break;
	}
}

void i8088mc_device::bus_access_done(uint8_t high)
{
	m_r[R_OPR] |= high << 8;
	if (m_operands & 0x10)
		m_rni = true;
	switch (m_operands & 3)
	{
	case 0: m_r[R_IND] += 2; break;
	case 1: m_r[R_IND] += m_word ? (df() ? -2 : 2) : (df() ? -1 : 1); break;
	case 2: m_r[R_IND] -= 2; break;
	}
	m_state = ST_RUNNING;
}

void i8088mc_device::second_misc()
{
	switch (m_operands & 7)
	{
	case 0: // RNI
		if (!m_skip_rni)
			m_rni = true;
		break;
	case 1: // WB,NX
		if (!m_m_is_m || !m_use_memory || (m_alu == 7))
			m_nx = true;
		break;
	case 2: // CORR
		m_state = ST_WAIT_QUEUE_IDLE;
		break;
	case 3: // SUSP
		m_prefetching = false;
		if ((m_bus_state != B_T4) && (m_bus_state != B_TI))
		{
			m_state = ST_SUSPENDING;
			break;
		}
		m_io_type = BS_PASV;
		break;
	case 4: // RTN
		flags_input() = (flags_input() & ~0x001) | (m_carry ? 1 : 0);
		m_upc = m_upc_return;
		m_state = ST_SINGLE_CYCLE_WAIT;
		break;
	case 5: // NX
		m_nx = true;
		break;
	}
}

void i8088mc_device::start_io()
{
	m_aborted_prefetch = m_is_8086 && (m_bus_state == B_TI) && can_start_prefetch();
	m_state = ST_IO_DELAY1;
	if ((m_bus_state == B_T3) || (m_bus_state == B_TW) || can_start_prefetch())
		m_state = ST_IO_DELAY2;
	if ((m_bus_state == B_T4) || (m_bus_state == B_TI))
		m_io_type = BS_PASV;
	m_io_requested = true;
}

void i8088mc_device::second_half()
{
	switch (m_type)
	{
	case 0: // short jump
		if (!condition(m_operands >> 4))
			break;
		m_upc = (m_upc & 0x1ff0) + (m_operands & 0xf);
		m_state = ST_SINGLE_CYCLE_WAIT;
		break;
	case 1: // ALU operation for the next SIGMA
		m_alu = m_operands >> 3;
		m_carry_latch = true;
		m_nx = BIT(m_operands, 0);
		if (m_m_is_m && m_use_memory && (m_alu != 7) && (m_group & G_EFFECTIVE_ADDRESS))
			m_nx = false;
		m_alu_input = (m_operands >> 1) & 3;
		if (m_alu == 0x11) // XI: from the opcode or the ModRM byte
		{
			load_alu_flags(flags());
			m_alu = ((((m_opcode & 0x80) ? m_modrm : m_opcode) >> 3) & 7) | ((m_opcode >> 3) & 8)
					| ((m_group & G_ADD_SUB_BOOL_ROTATE) ? 0 : 0x10);
		}
		break;
	case 4:
		switch ((m_operands >> 3) & 0x0f)
		{
		case 0: // MAXC
			m_counter = m_word ? 15 : 7;
			break;
		case 1: // FLUSH
			m_queue = 0;
			m_q_len = 0;
			m_qop = QS_EMPTY;
			m_queue_flushing = true;
			break;
		case 2: // CF1
			m_f1 = !m_f1;
			break;
		case 3: // CITF
			flags_input() &= ~0x300;
			break;
		case 4: // RCY
			m_carry = m_carry_latch = false;
			break;
		case 6: // CCOF
			m_carry = false;
			flags_input() &= ~0x801;
			break;
		case 7: // SCOF
			m_carry = true;
			flags_input() |= 0x801;
			break;
		}
		second_misc();
		break;
	case 6:
		start_io();
		break;
	case 5: // long jump
	case 7: // call
		if (!condition(m_operands >> 4))
			break;
		m_skip_rni = false;
		if (m_type == 7)
			m_upc_return = m_upc;
		m_upc = s_translation[((m_type & 2) << 6) + ((m_operands << 3) & 0x78)
				+ ((m_group & G_INITIAL_EA_READ) ? 0 : 4) + (((m_modrm & 0xc0) == 0) ? 1 : 0)] >> 1;
		m_state = ST_SINGLE_CYCLE_WAIT;
		break;
	}
}

void i8088mc_device::bus_start()
{
	bool const memory = m_group & G_MEMORY;
	switch ((m_operands >> 5) & 3)
	{
	case 0: m_io_type = memory ? BS_MEMR : BS_IOR; break;
	case 1: m_io_type = BS_INTA; break;
	case 2: m_io_type = memory ? BS_MEMW : BS_IOW; break;
	case 3: m_io_type = BS_HALT; break;
	}
}

void i8088mc_device::execute_microcode()
{
	switch (m_state)
	{
	case ST_RUNNING:
	{
		m_last_upc = m_upc;
		uint8_t const *const m = s_microcode[(s_microcode_row[m_upc >> 2] << 2) + (m_upc & 3)];
		m_upc = (m_upc & 0xfff0) | ((m_upc + 1) & 0xf);
		m_destination = m[0];
		m_source = m[1];
		m_type = m[2] & 7;
		m_update_flags = BIT(m[2], 3);
		m_operands = m[3];
		uint32_t const v = read_source();
		if (m_state == ST_WAIT_QUEUE_DATA)
			break;
		write_destination(v);
		second_half();
		break;
	}
	case ST_WAIT_QUEUE_DATA:
		if (!m_q_len)
			break;
		m_state = ST_RUNNING;
		write_destination(read_source());
		second_half();
		break;

	case ST_SUSPENDING:
		if (m_bus_state != B_T4)
			break;
		m_state = ST_RUNNING;
		break;

	case ST_WAIT_QUEUE_IDLE:
		if ((m_io_type != BS_PASV) || (m_bus_state == B_T4) || m_t4)
			break;
		m_r[R_PC] -= m_q_len;
		m_q_len = 0;
		m_queue = 0;
		m_state = ST_RUNNING;
		break;

	case ST_IO_DELAY2:
		if (!m_ready && ((m_bus_state == B_T3) || (m_bus_state == B_TW)))
			break;
		m_state = ST_IO_DELAY1;
		break;
	case ST_IO_DELAY1:
		if (m_bus_state == B_T4)
			break;
		m_state = ST_WAIT_FIRST_CAN_START;
		break;
	case ST_WAIT_FIRST_CAN_START:
		if (m_io_type != BS_PASV)
			break;
		m_io_write_data = m_r[R_OPR];
		m_io_segment = (m_operands >> 2) & 3;
		if (m_io_segment == 3)
			m_io_segment = (m_segment_override >= 0) ? m_segment_override : (m_group & G_EFFECTIVE_ADDRESS) ? m_segment : 3;
		else if (m_io_segment == 1)
			m_io_segment = SEG_ZERO;
		m_io_address = physical(m_io_segment, m_r[R_IND]);
		m_bus_word = m_is_8086 && m_word && !(m_io_address & 1);
		m_state = ST_WAIT_FIRST_DONE;
		bus_start();
		break;
	case ST_WAIT_FIRST_DONE:
		if (!m_word || m_bus_word)
			m_io_requested = false;
		if (m_io_type != BS_PASV)
			break;
		m_io_write_data = swapendian_int16(m_r[R_OPR]);
		m_r[R_OPR] = m_io_read_data;
		if (!m_word || m_bus_word)
		{
			// a byte from memory has ones in the high half on the 8088
			bus_access_done((!m_is_8086 && (m_last_io_type == BS_MEMR)) ? 0xff : 0x00);
		}
		else
		{
			m_r[R_OPR] &= 0xff;
			m_io_address = physical(m_io_segment, m_r[R_IND] + 1);
			m_state = ST_WAIT_SECOND_DONE;
			bus_start();
		}
		break;
	case ST_WAIT_SECOND_DONE:
		m_io_requested = false;
		if (m_io_type != BS_PASV)
			break;
		bus_access_done(m_io_read_data);
		break;

	case ST_SINGLE_CYCLE_WAIT:
		m_state = ST_RUNNING;
		break;

	case ST_HALTING_START:
	case ST_HALTED:
		break;
	}
}

void i8088mc_device::loader(bool int_enabled)
{
	switch (m_loader_state)
	{
	case 0:
		read_opcode(0, int_enabled);
		break;
	case 1:
	case 3:
		if (m_group & G_NON_PREFIX)
		{
			m_segment_override = -1;
			m_f1 = false;
			m_repne = false;
			m_lock = false;
		}
		if (!(m_next_group & G_MICROCODED))
			start_non_microcode_instruction();
		else if (!(m_next_group & G_EFFECTIVE_ADDRESS))
			start_microcode_instruction();
		else
		{
			m_loader_state = 1;
			if (m_q_len)
			{
				m_qop = QS_SUBSEQUENT;
				m_qbyte = m_queue & 0xff;
				m_next_modrm = queue_read();
				start_microcode_instruction();
			}
		}
		break;
	case 2:
		if (m_group & G_HLT)
			accept_interrupt(0, int_enabled);
		else if (m_rni)
			read_opcode(0, int_enabled);
		else if (m_nx)
			read_opcode(2, int_enabled);
		break;
	}
}


//**************************************************************************
//  ALU
//**************************************************************************

// the carry only changes after the microcode has selected an ALU operation, and not for INC and DEC
void i8088mc_device::set_alu_carry(bool v)
{
	if (m_carry_latch && !(m_group & G_INC_DEC))
		m_carry = v;
}

uint16_t i8088mc_device::set_pzs(uint16_t v)
{
	m_parity = !(std::popcount(v & 0xffU) & 1);
	m_zero = !(v & word_mask());
	m_super_zero = !v;
	m_sign = top_bit(v);
	return v;
}

uint16_t i8088mc_device::bitwise(uint16_t v)
{
	m_carry = m_overflow = m_auxiliary = false;
	return set_pzs(v);
}

uint16_t i8088mc_device::add(uint16_t a, uint16_t b, bool c)
{
	uint32_t const r = a + b + (c ? 1 : 0);
	m_overflow = top_bit((r ^ a) & (r ^ b));
	m_auxiliary = (a ^ b ^ r) & 0x10;
	set_alu_carry((a ^ b ^ r) & (word_mask() + 1));
	return set_pzs(r);
}

uint16_t i8088mc_device::sub(uint16_t a, uint16_t b, bool c)
{
	uint32_t const r = a - b - (c ? 1 : 0);
	m_overflow = top_bit((a ^ b) & (r ^ a));
	m_auxiliary = (a ^ b ^ r) & 0x10;
	set_alu_carry((a ^ b ^ r) & (word_mask() + 1));
	return set_pzs(r);
}

// a is the operand, for the overflow
uint16_t i8088mc_device::rotate(uint16_t v, uint16_t a, bool carry)
{
	m_carry = carry;
	m_overflow = top_bit(v ^ a);
	return v;
}

uint16_t i8088mc_device::shift(uint16_t v, uint16_t a, bool carry, bool aux)
{
	m_auxiliary = aux;
	return rotate(set_pzs(v), a, carry);
}

uint16_t i8088mc_device::shift_right(uint16_t v, bool in) const
{
	// a byte operation shifts both halves on the 8086
	if (m_is_8086)
		return ((v >> 1) & (m_word ? 0xffff : 0xff7f)) | (in ? (m_word ? 0x8000 : 0x8080) : 0);
	return ((v & word_mask()) >> 1) | (in ? (m_word ? 0x8000 : 0x80) : 0);
}

// the decimal adjustments, all on the low byte; returns the correction
uint8_t i8088mc_device::adjust(uint8_t a, bool decimal)
{
	bool const low = (a & 0x0f) > 9;
	if (decimal)
		m_carry = m_carry || (a > (m_auxiliary ? 0x9f : 0x99));
	m_auxiliary = m_auxiliary || low;
	if (!decimal)
		m_carry = m_auxiliary;
	return (m_auxiliary ? 0x06 : 0) | ((decimal && m_carry) ? 0x60 : 0);
}

uint16_t i8088mc_device::do_alu()
{
	uint16_t const a = m_r[R_TMPA + m_alu_input];
	uint16_t const b = m_r[R_TMPB];
	uint16_t v;
	switch (m_alu)
	{
	case 0x00: // ADD
	case 0x02: // ADC
		return add(a, b, m_carry && m_alu);
	case 0x01: // OR
		return bitwise(a | b);
	case 0x03: // SBB
	case 0x05: // SUBT
	case 0x07: // CMP
		return sub(a, b, m_carry && (m_alu == 3));
	case 0x04: // AND
		return bitwise(a & b);
	case 0x06: // XOR
		return bitwise(a ^ b);
	case 0x08: // ROL
		return rotate((a << 1) | (top_bit(a) ? 1 : 0), a, top_bit(a));
	case 0x09: // ROR
		return rotate(shift_right(a, BIT(a, 0)), a, BIT(a, 0));
	case 0x0a: // LRCY
		return rotate((a << 1) | (m_carry ? 1 : 0), a, top_bit(a));
	case 0x0b: // RRCY
		return rotate(shift_right(a, m_carry), a, BIT(a, 0));
	case 0x0c: // SHL
		return shift(a << 1, a, top_bit(a), a & 0x08);
	case 0x0d: // SHR
		return shift(shift_right(a, false), a, BIT(a, 0), false);
	case 0x0e: // SETMO
		return bitwise(0xffff);
	case 0x0f: // SAR
		return shift(shift_right(a, top_bit(a)), a, BIT(a, 0), false);
	case 0x10: // PASS
		m_auxiliary = false;
		return set_pzs(a);
	case 0x14: // DAA
		v = (a + adjust(a, true)) & 0xff;
		m_overflow = ~a & v & 0x80;
		return set_pzs(v);
	case 0x15: // DAS
		v = (a - adjust(a, true)) & 0xff;
		m_overflow = a & ~v & 0x80;
		return set_pzs(v);
	case 0x16: // AAA
		v = a + adjust(a, false);
		m_overflow = ~a & v & 0x80;
		return set_pzs(v) & 0x0f;
	case 0x17: // AAS
		v = a - adjust(a, false);
		m_overflow = a & ~v & 0x80;
		return set_pzs(v) & 0x0f;
	case 0x18: // INC
		v = a + 1;
		m_overflow = top_bit(v & ~a);
		m_auxiliary = (v ^ a ^ 1) & 0x10;
		return set_pzs(v);
	case 0x19: // DEC
		v = a - 1;
		m_overflow = top_bit(a & ~v);
		m_auxiliary = (v ^ a ^ 1) & 0x10;
		return set_pzs(v);
	case 0x1a: // COM1
		m_carry = m_overflow = false;
		return ~a;
	case 0x1b: // NEG
		return sub(0, a, false);
	case 0x1c: // INC2, no flags
		return a + 2;
	case 0x1d: // DEC2, no flags
		return a - 2;
	}
	return 0;
}


//**************************************************************************
//  Clocking
//**************************************************************************

void i8088mc_device::cycle()
{
	// The clock is counted first, so devices accessed during it see the time of its end:
	// the CLK edge at which the 8088 samples data and the 8288 ends its commands.
	m_icount--;

	bool const int_enabled = clock_flags();
	if (m_nmi_samples && !--m_nmi_samples)
		m_nmi_requested = true;

	uint8_t next = m_bus_state;
	uint8_t const io_type = m_io_type;
	bool const write = (io_type == BS_MEMW) || (io_type == BS_IOW);
	// a new CS only counts from the next clock, and a word fetched is told by its own bus cycle
	uint16_t const fetch_segment = m_r[R_RC];
	int const fetched = m_last_bus_word ? 2 : 1;
	m_t6 = m_t5;
	m_t5 = m_t4;
	m_t4 = false;
	m_ready = bus_ready();
	m_new_instruction = false;
	uint8_t const qop = m_qop, qbyte = m_qbyte;
	m_qop = QS_IDLE;

	// a full queue has no room for the next fetch, which is a word on the 8086
	int const queue_limit = m_is_8086 ? 4 : 3;

	bool prefetch_completing = false;
	uint8_t const phase = m_bus_state;
	switch (m_bus_state)
	{
	case B_T1:
		if (io_type == BS_HALT)
		{
			// only on the status lines, for one clock
			if (m_state == ST_HALTING_START)
				m_state = ST_HALTED;
			m_last_io_type = io_type;
			m_io_type = m_status = BS_PASV;
			m_ube = false;
			next = B_TI;
			break;
		}
		m_transfer_address = m_ad = m_io_address;
		m_ube = m_is_8086 && (m_bus_word || (m_io_address & 1));
		next = B_T2;
		break;
	case B_T2:
	{
		m_ready_at_t2 = m_ready;
		int const status = (m_io_segment == 0) ? 0 : (m_io_segment == 2) ? 1 : (m_io_segment == 3) ? 3 : 2;
		m_ad = (m_ad & 0xffff) | (status << 16) | (intf() ? 0x40000 : 0);
		if (write && m_is_8086)
			m_ad = (m_ad & 0xf0000) | ((m_transfer_address & 1) ? swapendian_int16(m_io_write_data) : m_io_write_data);
		else if (write)
			m_ad = (m_ad & 0xfff00) | (m_io_write_data & 0xff);
		if (io_type == BS_INTA)
			m_second_inta = !m_second_inta;
		bus_transfer();
		next = B_T3;
		break;
	}
	case B_T3:
	case B_TW:
		if ((io_type == BS_CODE) && ((m_q_len - (m_dequeueing ? 1 : 0) + (m_bus_word ? 2 : 1)) > queue_limit))
			m_queue_filled = true;
		next = complete_io(write);
		break;
	case B_T4:
		if (m_last_io_type == BS_CODE)
			prefetch_completing = true;
		next = B_TI;
		m_t4 = true;
		break;
	case B_TI:
		if (m_aborted_prefetch && (m_state == ST_IO_DELAY1))
		{
			// BHE already has the size of the transfer that takes the place of a prefetch
			m_ube = m_word;
			m_aborted_prefetch = false;
		}
		break;
	}

	if (m_trace)
	{
		static const uint8_t tstates[6] = { TS_T1, TS_T2, TS_T3, TS_TW, TS_T4, TS_TI };
		bool const data_phase = (phase == B_T3) || (phase == B_TW);
		cycle_state s;
		s.addr = m_ad;
		s.data = m_ad;
		s.ale = phase == B_T1;
		s.ube = m_ube;
		s.bus = ((phase == B_T1) || (phase == B_T2) || (data_phase && !m_ready_at_t2)) ? io_type : uint8_t(BS_PASV);
		s.tstate = tstates[phase];
		s.qop = qop;
		s.qbyte = qbyte;
		s.upc = 0xffff;
		m_trace->push_back(s);
	}

	if (m_dequeueing)
	{
		m_dequeueing = false;
		m_queue >>= 8;
		m_q_len--;
	}

	bool const refill_delay = m_t4 || (m_t5 && (m_q_len >= 3));
	if ((phase == B_TI) && (m_q_len <= queue_limit) && ((m_last_io_type != BS_CODE) || !refill_delay))
		m_queue_filled = false;

	// the bus unit sees HLT until an interrupt takes its place in the decoder
	bool const halt = m_group & G_HLT;
	bool const start_halt = halt && (m_state == ST_HALTING_START) && (phase == B_TI) && (m_io_type == BS_PASV);
	m_halt_blocks_prefetch = halt || (m_halt_blocks_prefetch && (refill_delay || (m_t6 && (io_type == BS_HALT))));

	if ((m_loader_state & 2) && !halt)
	{
		execute_microcode();
		if (m_trace && (m_last_upc != 0xffff))
			m_trace->back().upc = m_last_upc;
		m_last_upc = 0xffff;
	}
	if (m_locking)
	{
		m_locking = false;
		m_lock = true;
	}
	loader(int_enabled);

	if (prefetch_completing)
	{
		for (int i = 0; i < fetched; i++)
		{
			m_queue |= uint64_t((m_io_read_data >> (i * 8)) & 0xff) << (m_q_len << 3);
			m_q_len++;
			m_r[R_PC]++;
		}
	}
	if (start_halt)
		m_io_type = BS_HALT;
	if ((next == B_TI) && (m_io_type != BS_PASV))
	{
		next = B_T1;
		if (m_io_type == BS_CODE)
		{
			m_io_address = ((fetch_segment << 4) + m_r[R_PC]) & 0xfffff;
			m_bus_word = m_is_8086 && !(m_io_address & 1);
		}
		m_status = m_io_type;
	}
	if (can_start_prefetch())
	{
		m_io_type = BS_CODE;
		m_io_segment = 1;
	}
	if (m_queue_flushing)
	{
		m_queue_flushing = false;
		m_prefetching = true;
	}

	if (!m_bus_clock.isnull())
	{
		// S2-S0 turn active after the rising edge that starts T1 and passive again in T3,
		// so the mainboard sees them passive at the edges that start T1, T4 and Ti
		uint8_t status = m_status;
		if (((next == B_T1) || (next == B_T4) || (next == B_TI)) && !m_lock && !m_second_inta)
			status |= BCS_HOLD_EDGE;
		m_dma_wait = m_bus_clock(status) != 0;
	}

	m_bus_state = next;
	m_interrupt_pending = m_intr;
	m_clock++;
}

void i8088mc_device::execute_run()
{
	// clocks since the start of the machine, for the motherboard logic
	m_clock = attotime_to_cycles(local_time() + attotime::from_ticks(1, clock() * 2));

	while (m_icount > 0)
		cycle();
}


//**************************************************************************
//  Test interface
//**************************************************************************

void i8088mc_device::test_setup(const uint16_t *regs, uint16_t ip, uint16_t flags, const uint8_t *queue, int queue_len)
{
	device_reset();
	for (int i = 0; i < 8; i++)
		m_r[R_XA + i] = regs[i];
	for (int i = 0; i < 4; i++)
		m_r[R_RA + i] = regs[8 + i];
	m_r[R_F] = (flags & 0x0fd5) | 0xf002;

	// the queue holds the bytes from CS:IP on; the next clock reads the opcode
	for (int i = 0; i < queue_len; i++)
		m_queue |= uint64_t(queue[i]) << (m_q_len++ * 8);
	m_r[R_PC] = ip + m_q_len;
	m_queue_filled = m_q_len > (m_is_8086 ? 4 : 3); // a full queue stops the prefetch
	m_loader_state = 0;
	m_test = true;
	m_intr = false;
	m_group = G_NON_PREFIX;
	m_bus_state = B_TI;
	m_io_type = BS_PASV;
	m_prefetching = true;
	m_after_prefix = false;
}

void i8088mc_device::test_get(uint16_t *regs, uint16_t &ip, uint16_t &flags) const
{
	for (int i = 0; i < 8; i++)
		regs[i] = m_r[R_XA + i];
	for (int i = 0; i < 4; i++)
		regs[8 + i] = m_r[R_RA + i];
	ip = m_debug_ip;
	flags = m_r[R_F];
}

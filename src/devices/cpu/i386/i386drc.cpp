// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    i386drc.cpp

    Universal machine language-based recompiler for the 386 and its
    successors up to the Pentium II.

****************************************************************************

    What is compiled

    The integer instructions compilers use most have generators.  All the
    others - string instructions, I/O, the FPU and MMX, everything that
    touches segment, control or debug registers - are executed by the
    interpreter from within the block (cfunc_interpret), so the recompiler
    has no gaps and no second implementation of the complicated parts.

    The same goes for faults: an accessor that finds that an access would
    fault leaves the block, and the interpreter executes the instruction
    again and takes the fault.  The generators change registers only after
    the last access that can fault.

    State

    The general registers and the cycle counter are in the near area of the
    code cache and never held in host registers across instructions.  EIP
    and the linear PC are only up to date outside of generated code.

    The flags of the last arithmetic operation are not computed; its kind
    and operands are stored (flag_op) and evaluated when they are needed.
    INC and DEC leave the carry in m_CF.  Flags the manuals call undefined
    can differ from the interpreter.

    Changes to the code

    x86 has no instruction to make code changes known, so every sequence
    compares the memory it was compiled from when it is entered.  A write
    into compiled code also ends the current block after the instruction, which
    is what the Pentium does.  The 386 and the 486 go on executing what is in the
    prefetch queue; that is left to the interpreter.

    Code is tied to the host memory it was compiled from.  When the address
    map, the page tables or A20 change, that is looked up again, and code
    compiled earlier for the same memory is used again.

***************************************************************************/

#include "emu.h"
#include "i386fe.h"
#include "i386priv.h"

#include "cpu/drcumlsh.h"

#include <algorithm>
#include <bit>
#include <cstring>
#include <limits>
#include <sstream>

using namespace uml;


/***************************************************************************
    CONSTANTS
***************************************************************************/

namespace {

constexpr size_t DRC_CACHE_SIZE = 128 * 1024 * 1024;

// compilation boundaries: how far back and forward the analysis extends
constexpr uint32_t COMPILE_BACKWARDS_BYTES = 128;
constexpr uint32_t COMPILE_FORWARDS_BYTES = 512;
constexpr uint32_t COMPILE_MAX_SEQUENCE = 64;
constexpr uint32_t COMPILE_MAX_INSTRUCTIONS = 32768;

// code that has changed this often is left to the interpreter
constexpr uint32_t DRC_VOLATILE_MISSES = 16;

// instructions to interpret in a row when code can't be compiled
constexpr int INTERPRET_RUN = 16;

// exit codes
enum : int
{
	EXECUTE_OUT_OF_CYCLES = 0,
	EXECUTE_MISSING_CODE,
	EXECUTE_VERIFY_FAILED,      // the code has changed
	EXECUTE_CODE_REMAPPED,      // the code page has to be looked up, or is not the one the code was compiled for
	EXECUTE_LEAVE,              // a reason to stop after an instruction
	EXECUTE_INTERPRET,          // the interpreter has to execute the instruction
	EXECUTE_INTERPRETED         // the interpreter has executed the instruction and set the state
};

// kinds of flag operations, combined with the operand size as FLAGOP_x * 4 + size
enum : uint32_t
{
	FLAGOP_NONE = 0,             // the flags are up to date
	FLAGOP_ADD,
	FLAGOP_SUB,
	FLAGOP_LOGIC,
	FLAGOP_ADC,
	FLAGOP_SBB,
	FLAGOP_SHL,
	FLAGOP_SHR,
	FLAGOP_SAR,
	FLAGOP_MUL,
	FLAGOP_INC,                  // from here on, the carry is up to date
	FLAGOP_DEC
};
constexpr int FLAGOP_UNKNOWN = -1;

constexpr int flag_op(uint32_t kind, int size) { return kind * 4 + size; }

// ALU operations as encoded in the opcodes, plus TEST
enum : uint8_t
{
	ALU_ADD = 0,
	ALU_OR,
	ALU_ADC,
	ALU_SBB,
	ALU_AND,
	ALU_SUB,
	ALU_XOR,
	ALU_CMP,
	ALU_TEST
};

inline void alloc_handle(drcuml_state &drcuml, code_handle *&handleptr, const char *name)
{
	if (!handleptr)
		handleptr = drcuml.handle_alloc(name);
}

// the bytes of an instruction for the disassembler when logging
class opcode_buffer : public util::disasm_interface::data_buffer
{
public:
	opcode_buffer(const uint8_t *code, offs_t pc) : m_code(code), m_pc(pc) { }

	virtual u8 r8(offs_t pc) const override { return m_code[(pc - m_pc) & 0xf]; }
	virtual u16 r16(offs_t pc) const override { return r8(pc) | (u16(r8(pc + 1)) << 8); }
	virtual u32 r32(offs_t pc) const override { return r16(pc) | (u32(r16(pc + 2)) << 16); }
	virtual u64 r64(offs_t pc) const override { return r32(pc) | (u64(r32(pc + 4)) << 32); }

private:
	const uint8_t *m_code;
	offs_t m_pc;
};

} // anonymous namespace


struct i386_device::compiler_state
{
	uint32_t mode;                                  // hash mode
	uint32_t cycles = 0;                            // accumulated cycles
	int flags = FLAGOP_UNKNOWN;                      // what is in flag_op, if it is known
	bool wrote = false;                             // the instruction has written to memory
	uint32_t labelnum = 1;
	const std::unordered_map<offs_t, uint32_t> *heads = nullptr;    // labels of the sequences

	bool cs32() const { return mode & DRC_MODE_CS32; }
	bool ss32() const { return mode & DRC_MODE_SS32; }
	bool user() const { return mode & DRC_MODE_USER; }
	bool flat() const { return mode & DRC_MODE_FLAT; }
	bool segmented() const { return (mode & (DRC_MODE_PROTECTED | DRC_MODE_V86)) == DRC_MODE_PROTECTED; }
};


/***************************************************************************
    CORE CALLBACKS
***************************************************************************/

// creates the cache and the back-end; the register file is in the cache
void i386_device::drc_initialize()
{
	m_drcuml = std::make_unique<drcuml_state>(*this, DRC_CACHE_SIZE);
	m_drcuml->initialize(0, DRC_MODES, 32, 0, COMPILE_FORWARDS_BYTES);
	m_core = m_drcuml->cache_alloc_near<core_state>();
	m_drc_tlb = m_drcuml->cache_alloc_near<drc_tlb_entry []>(4 * DRC_TLB_SIZE);
	m_drc_code_tlb = m_drcuml->cache_alloc_near<drc_tlb_entry []>(2 * DRC_CODE_TLB_SIZE);
	if (!m_core || !m_drc_tlb || !m_drc_code_tlb)
		fatalerror("%s: no room for the CPU state in the recompiler cache's near area\n", tag());
}


void i386_device::drc_start()
{
	static const char *const names[8] = { "eax", "ecx", "edx", "ebx", "esp", "ebp", "esi", "edi" };
	for (int i = 0; i < 8; i++)
		m_drcuml->symbol_add(&m_core->reg.d[i], sizeof(m_core->reg.d[i]), names[i]);
	m_drcuml->symbol_add(&m_core->cycles, sizeof(m_core->cycles), "cycles");
	m_drcuml->symbol_add(&m_core->mode, sizeof(m_core->mode), "mode");
	m_drcuml->symbol_add(&m_core->pc, sizeof(m_core->pc), "pc");
	m_drcuml->symbol_add(&m_core->stop, sizeof(m_core->stop), "stop");
	m_drcuml->symbol_add(&m_core->arg0, sizeof(m_core->arg0), "arg0");
	m_drcuml->symbol_add(&m_core->arg1, sizeof(m_core->arg1), "arg1");
	m_drcuml->symbol_add(&m_core->arg2, sizeof(m_core->arg2), "arg2");
	m_drcuml->symbol_add(&m_core->result, sizeof(m_core->result), "result");
	m_drcuml->symbol_add(&m_core->flag_op, sizeof(m_core->flag_op), "flag_op");
	m_drcuml->symbol_add(&m_core->flag_dst, sizeof(m_core->flag_dst), "flag_dst");
	m_drcuml->symbol_add(&m_core->flag_src, sizeof(m_core->flag_src), "flag_src");
	m_drcuml->symbol_add(&m_core->flag_carry, sizeof(m_core->flag_carry), "flag_carry");
	m_drcuml->symbol_add(&m_core->flag_result, sizeof(m_core->flag_result), "flag_result");

	m_drcfe = std::make_unique<frontend>(*this, COMPILE_BACKWARDS_BYTES, COMPILE_FORWARDS_BYTES, COMPILE_MAX_SEQUENCE);
	for (auto &recent : m_drc_recent_pages)
		recent.page = ~offs_t(0);
	m_drc_code_map = std::make_unique<uint64_t []>(1 << 20);
	drc_reset();
}


void i386_device::drc_reset()
{
	m_core->flag_op = flag_op(FLAGOP_NONE, 0);
	m_core->stop = 0;
	m_drc_nmi = false;
	m_drc_queue = false;
	m_drc_queue_size = m_pq_size;
	m_drc_cache_dirty = true;
	drc_tlb_flush();
}


void i386_device::execute_run_drc()
{
	// the interpreter, with what the 386 and 486 had in the prefetch queue before memory changed kept for later
	const auto step =
			[this] ()
			{
				pq_flush();
				execute_one();
				m_drc_queue = drc_queue_stale();
				if (!m_drc_queue)
					pq_flush();
			};

	while (m_core->cycles > 0)
	{
		if (m_drc_nmi)
		{
			m_drc_nmi = false;
			i386_trap_with_error(2, 1, 0, 0);
		}
		i386_check_irq_line();

		if (m_drc_queue)
		{
			if (drc_queue_stale())
			{
				execute_one();
				continue;
			}
			m_drc_queue = false;
			pq_flush();
		}
		if (drc_special())
		{
			step();
			continue;
		}

		if (m_drc_cache_dirty)
			code_flush_cache();
		drc_check_translation();

		m_core->mode = drc_mode();
		m_core->pc = m_pc;
		m_core->stop = 0;
		m_drc_native = true;
		const int result = m_drcuml->execute(*m_entry);
		m_drc_native = false;

		if (result == EXECUTE_INTERPRETED)
			continue;
		drc_leave(m_core->pc);

		switch (result)
		{
		case EXECUTE_INTERPRET:
			step();
			break;

		case EXECUTE_CODE_REMAPPED:
			{
				const uint8_t *code;
				if (drc_map_code(m_pc, code) && drc_find_variant(m_core->mode, m_pc))
					break;
			}
			[[fallthrough]];

		case EXECUTE_VERIFY_FAILED:
		case EXECUTE_MISSING_CODE:
			if (result == EXECUTE_VERIFY_FAILED)
				m_drc_verify_misses[m_pc]++;
			if (!code_compile_block(m_core->mode, m_pc))
			{
				for (int i = 0; i < INTERPRET_RUN && m_core->cycles > 0 && !m_drc_queue; i++)
				{
					i386_check_irq_line();
					step();
				}
			}
			break;
		}
	}
}


// brings the state up to date after leaving generated code
void i386_device::drc_leave(offs_t pc)
{
	drc_sync_flags();
	m_pc = pc;
	m_eip = pc - m_sreg[CS].base;
}


bool i386_device::drc_segments_flat() const
{
	const auto flat = [] (const I386_SREG &seg) { return seg.valid && seg.base == 0 && seg.limit == 0xffffffff; };
	const auto writable = [&flat] (const I386_SREG &seg) { return flat(seg) && (seg.flags & 0x0e) == 0x02; };
	return flat(m_sreg[CS]) && (m_sreg[CS].flags & 0x0a) == 0x0a && writable(m_sreg[DS]) && writable(m_sreg[ES]) && writable(m_sreg[SS]);
}


uint32_t i386_device::drc_mode() const
{
	uint32_t mode = 0;
	if (m_sreg[CS].d)
		mode |= DRC_MODE_CS32;
	if (m_sreg[SS].d)
		mode |= DRC_MODE_SS32;
	if (m_cr[0] & CR0_PE)
	{
		mode |= DRC_MODE_PROTECTED;
		if (m_VM)
			mode |= DRC_MODE_V86;
		else if (drc_segments_flat())
			mode |= DRC_MODE_FLAT;
	}
	if (m_CPL == 3)
		mode |= DRC_MODE_USER;
	return mode;
}


// states that the interpreter looks at before or after every instruction
bool i386_device::drc_special() const
{
	return m_halted || m_TF || m_RF || m_delayed_interrupt_enable || m_lock || (m_dr[7] & 0xff);
}


// flushes the TLBs if one of the registers they depend on has changed
bool i386_device::drc_check_translation()
{
	const uint32_t cr0 = m_cr[0] & (CR0_PG | CR0_WP | CR0_PE);
	if (m_drc_translation[0] == cr0 && m_drc_translation[1] == m_cr[3] && m_drc_translation[2] == m_cr[4] && m_drc_translation[3] == m_a20_mask)
		return false;
	m_drc_translation[0] = cr0;
	m_drc_translation[1] = m_cr[3];
	m_drc_translation[2] = m_cr[4];
	m_drc_translation[3] = m_a20_mask;
	drc_tlb_flush();
	return true;
}


// true if the prefetch queue holds something else than memory at the current instruction
bool i386_device::drc_queue_stale()
{
	const uint32_t offset = m_pc - m_pq_base;
	if (!m_pq_len || offset >= m_pq_len)
		return false;

	const uint8_t *host = nullptr;
	for (uint32_t i = offset; i < m_pq_len; i++)
	{
		const offs_t linear = m_pq_base + i;
		if (i == offset || !(linear & 0xfff))
		{
			offs_t physical = linear;
			uint32_t error;
			if (!translate_address(m_CPL, TR_FETCH, &physical, &error))
				return true;
			physical &= m_a20_mask;
			host = drc_get_host_page(physical >> 12).read;
			if (!host)
			{
				// not plain memory; reading could have side effects
				if (mem_pr8(physical) != m_pq[linear & 63])
					return true;
				continue;
			}
		}
		if (host && host[linear & 0xfff] != m_pq[linear & 63])
			return true;
	}
	return false;
}


/***************************************************************************
    MEMORY
***************************************************************************/

// the address map has changed
void i386_device::drc_remapped()
{
	m_drc_host_pages.clear();
	for (auto &recent : m_drc_recent_pages)
		recent.page = ~offs_t(0);
	drc_tlb_flush();
}


void i386_device::drc_tlb_flush()
{
	m_core->stop |= STOP_EXIT;      // the code may be affected as well
	if (m_drc_tlb)
	{
		std::fill_n(m_drc_tlb, 4 * DRC_TLB_SIZE, drc_tlb_entry{ DRC_TLB_INVALID, 0 });
		std::fill_n(m_drc_code_tlb, 2 * DRC_CODE_TLB_SIZE, drc_tlb_entry{ DRC_TLB_INVALID, 0 });
	}
}


void i386_device::drc_tlb_flush_writes()
{
	std::fill_n(&m_drc_tlb[2 * DRC_TLB_SIZE], 2 * DRC_TLB_SIZE, drc_tlb_entry{ DRC_TLB_INVALID, 0 });
}


// host memory of a page, if all of it is plain memory; the contents of banks can change without notice
const i386_device::drc_host_page &i386_device::drc_get_host_page(offs_t page)
{
	auto &recent = m_drc_recent_pages[page & (DRC_RECENT_PAGES - 1)];
	if (recent.page == page)
		return recent.host;
	recent.page = page;

	const auto found = m_drc_host_pages.find(page);
	if (found != m_drc_host_pages.end())
	{
		recent.host = found->second;
		return recent.host;
	}

	const offs_t physical = page << 12;
	const auto direct =
			[this, physical] (read_or_write mode) -> uint8_t *
			{
				const auto pointer = [this, mode] (offs_t address) { return reinterpret_cast<uint8_t *>((mode == read_or_write::READ) ? m_program->get_read_ptr(address) : m_program->get_write_ptr(address)); };
				uint8_t *const base = pointer(physical);
				if (!base || m_program->get_handler_string(mode, physical).compare(0, 7, "memory@"))
					return nullptr;
				const offs_t step = m_program->data_width() / 8;
				for (offs_t offset = step; offset < 0x1000; offset += step)
				{
					if (pointer(physical + offset) != base + offset)
						return nullptr;
				}
				return base;
			};
	drc_host_page result{ nullptr, nullptr, 0 };
	if constexpr (std::endian::native == std::endian::little)
	{
		result.read = direct(read_or_write::READ);
		result.write = direct(read_or_write::WRITE);
	}
	if (result.read)
		result.id = m_drc_host_ids.emplace(result.read, uint32_t(m_drc_host_ids.size() + 1)).first->second;
	m_drc_host_pages.emplace(page, result);
	recent.host = result;
	return recent.host;
}


void i386_device::drc_tlb_fill(offs_t address, bool iswrite)
{
	offs_t physical = address;
	uint32_t error;
	if (!translate_address(m_CPL, iswrite ? TR_WRITE : TR_READ, &physical, &error))
		return;
	physical &= m_a20_mask;

	const offs_t page = physical >> 12;
	const drc_host_page &host = drc_get_host_page(page);
	uint8_t *const memory = iswrite ? host.write : host.read;
	if (!memory)
		return;
	if (iswrite && m_drc_code_map[page])
		return;     // writes to compiled code have to be noticed

	if (!m_drc_base)
	{
		// the accessors have the address compiled in
		if (host.write)
		{
			m_drc_base = host.write;
			m_drc_cache_dirty = true;
			m_core->stop |= STOP_EXIT;
		}
		return;
	}

	// UML can only index with 32 bits
	const ptrdiff_t delta = memory - m_drc_base;
	if (delta < std::numeric_limits<int32_t>::min() || delta > std::numeric_limits<int32_t>::max() - 0x1000)
		return;

	const uint32_t table = (iswrite ? 2 : 0) + ((m_CPL == 3) ? 1 : 0);
	drc_tlb_entry &entry = m_drc_tlb[(table * DRC_TLB_SIZE) + ((address >> 12) & (DRC_TLB_SIZE - 1))];
	entry.page = address & 0xfffff000;
	entry.value = uint32_t(delta) - entry.page;
}


// looks up the page of host memory that holds pc; returns false if the code has to be left to the interpreter
bool i386_device::drc_map_code(offs_t pc, const uint8_t *&code)
{
	offs_t physical = pc;
	uint32_t error;
	if (!translate_address(m_CPL, TR_FETCH, &physical, &error))
		return false;
	physical &= m_a20_mask & 0xfffff000;
	const drc_host_page &host = drc_get_host_page(physical >> 12);
	if (!host.read)
		return false;

	code = host.read;
	m_drc_code_physical = physical;
	m_drc_code_id = host.id;
	drc_code_tlb(pc, m_CPL == 3) = { pc & 0xfffff000, host.id };

	// the code may have been compiled at another physical address
	if (host.id < m_drc_host_code.size())
	{
		uint64_t &map = m_drc_code_map[physical >> 12];
		if (m_drc_host_code[host.id] & ~map)
		{
			if (!map)
			{
				m_drc_code_pages.push_back(physical >> 12);
				drc_tlb_flush_writes();
			}
			map |= m_drc_host_code[host.id];
		}
	}
	return true;
}


// points the hash table at code compiled earlier from the memory that is at pc now; needs drc_map_code() before
bool i386_device::drc_find_variant(uint32_t mode, offs_t pc)
{
	const auto found = m_drc_variants.find(drc_variant_key(mode, pc, m_drc_code_id));
	return found != m_drc_variants.end() && m_drcuml->hash_set_codeptr(mode, pc, found->second);
}


// notes that code from this part of a page has been compiled; id is the number of its host memory
void i386_device::drc_mark_code(offs_t physical, uint32_t id, uint32_t length)
{
	uint64_t lines = 0;
	for (uint32_t line = (physical & 0xfff) >> 6; line <= ((physical & 0xfff) + length - 1) >> 6; line++)
		lines |= uint64_t(1) << line;

	if (m_drc_host_code.size() <= id)
		m_drc_host_code.resize(id + 1, 0);
	m_drc_host_code[id] |= lines;

	uint64_t &map = m_drc_code_map[physical >> 12];
	if (!map)
	{
		m_drc_code_pages.push_back(physical >> 12);
		drc_tlb_flush_writes();
	}
	map |= lines;
}


bool i386_device::drc_is_code(offs_t physical, uint32_t length) const
{
	const uint64_t map = m_drc_code_map[physical >> 12];
	return map && (BIT(map, (physical >> 6) & 63) || BIT(map, ((physical + length - 1) >> 6) & 63));
}


// the interpreter's accessors write to a page with compiled code
void i386_device::drc_code_written(offs_t physical)
{
	// 8 bytes for the longest access; ending a block without need does no harm
	const uint32_t length = std::min<uint32_t>(8, 0x1000 - (physical & 0xfff));
	if (drc_is_code(physical, length))
	{
		if (!m_pq_size && m_drc_queue_size)
			drc_fill_queue(m_pc - 1);
		m_core->stop |= STOP_EXIT;
	}
}


// what the CPU has prefetched when it executes the instruction with its last byte at pc
void i386_device::drc_fill_queue(offs_t pc)
{
	uint8_t dummy;
	m_pq_size = m_drc_queue_size;
	pq_flush();
	pq_read(pc, dummy);
}


/***************************************************************************
    C FUNCTION CALLBACKS
***************************************************************************/

// arg0 = linear address
template <typename T>
void i386_device::drc_read()
{
	const offs_t address = m_core->arg0;
	const uint32_t cr2 = m_cr[2];
	try
	{
		if constexpr (sizeof(T) == 1)
			m_core->result = READ8PL(address, m_CPL);
		else if constexpr (sizeof(T) == 2)
			m_core->result = READ16PL(address, m_CPL);
		else
			m_core->result = READ32PL(address, m_CPL);
	}
	catch (uint64_t)
	{
		// the interpreter does it again, and may come to a different fault first
		m_cr[2] = cr2;
		m_core->stop |= STOP_FAULT;
		return;
	}
	if (((address & 0xfff) + sizeof(T)) <= 0x1000)
		drc_tlb_fill(address, false);
}


// arg0 = linear address, arg1 = data; returns with arg2 = 1 and without having done anything if it needs the PC
template <typename T>
void i386_device::drc_write()
{
	const offs_t address = m_core->arg0;
	const uint32_t first = std::min<uint32_t>(0x1000 - (address & 0xfff), sizeof(T));

	// translate all of it before writing anything
	bool code = false;
	for (uint32_t done = 0; done < sizeof(T); done += (done ? sizeof(T) : first))
	{
		offs_t physical = address + done;
		uint32_t error;
		if (!translate_address(m_CPL, TR_WRITE, &physical, &error))
		{
			m_core->arg2 = 0;
			m_core->stop |= STOP_FAULT;
			return;
		}
		code = code || drc_is_code(physical & m_a20_mask, done ? (sizeof(T) - first) : first);
	}

	if (code)
	{
		if (m_pq_size)
		{
			if (!m_core->arg2)
			{
				m_core->arg2 = 1;
				return;
			}

			// what the CPU has prefetched stays as it is; the last byte of the instruction is in result
			drc_fill_queue(m_core->result);
			m_drc_queue = true;
		}
		m_core->stop |= STOP_EXIT;
	}
	m_core->arg2 = 0;

	try
	{
		if constexpr (sizeof(T) == 1)
			WRITE8PL(address, m_CPL, m_core->arg1);
		else if constexpr (sizeof(T) == 2)
			WRITE16PL(address, m_CPL, m_core->arg1);
		else
			WRITE32PL(address, m_CPL, m_core->arg1);
	}
	catch (uint64_t)
	{
		m_core->stop |= STOP_FAULT;
		return;
	}
	if (!code && first == sizeof(T))
		drc_tlb_fill(address, true);

	// a device may have pulled an interrupt line
	if ((m_irq_state && m_IF) || (m_smi && !m_smm))
		m_core->stop |= STOP_EXIT;
}


// the same with segment checks: arg0 = offset, arg2 = segment
template <typename T>
void i386_device::drc_read_segment()
{
	try
	{
		m_core->arg0 = i386_translate(m_core->arg2, m_core->arg0, 0, sizeof(T));
	}
	catch (uint64_t)
	{
		m_core->stop |= STOP_FAULT;
	}
}


template <typename T>
void i386_device::drc_write_segment()
{
	try
	{
		m_core->arg0 = i386_translate(m_core->arg2, m_core->arg0, 1, sizeof(T));
	}
	catch (uint64_t)
	{
		m_core->stop |= STOP_FAULT;
	}
}


// executes the instruction at pc with the interpreter; arg0 = address of the next one
void i386_device::drc_interpret(bool system, bool io)
{
	m_drc_native = false;
	drc_leave(m_core->pc);
	pq_flush();

	// filling the prefetch queue takes time, so that is put off until the instruction writes to compiled code; if
	// it can remap memory, that would be too late
	if (!io)
		m_pq_size = 0;
	execute_one();
	m_pq_size = m_drc_queue_size;
	if (m_pq_len)
	{
		m_drc_queue = drc_queue_stale();
		if (!m_drc_queue)
			pq_flush();
	}
	m_drc_native = true;

	// is there anything that keeps the block from going on?  (a write to compiled code has set the stop word already)
	if (m_pc != m_core->arg0 || m_core->cycles <= 0 || m_drc_queue || (m_irq_state && m_IF) || (m_smi && !m_smm)
			|| (system && (drc_special() || drc_check_translation() || drc_mode() != m_core->mode)))
	{
		m_core->stop |= STOP_EXIT;
	}
}


// evaluates the flags of the last operation
void i386_device::drc_sync_flags()
{
	const uint32_t kind = m_core->flag_op >> 2;
	if (kind == FLAGOP_NONE)
		return;

	const int bits = 8 << (m_core->flag_op & 3);
	const uint32_t mask = 0xffffffff >> (32 - bits);
	const uint32_t dst = m_core->flag_dst & mask;
	const uint32_t src = m_core->flag_src & mask;
	const auto szp =
			[this, bits, mask] (uint32_t result)
			{
				m_SF = BIT(result, bits - 1);
				m_ZF = (result & mask) == 0;
				m_PF = i386_parity_table[result & 0xff];
			};
	const auto add =
			[this, &szp, bits, dst, src] (uint32_t carry)
			{
				const uint64_t result = uint64_t(dst) + src + carry;
				szp(result);
				m_AF = BIT(result ^ dst ^ src, 4);
				m_OF = BIT((result ^ dst) & (result ^ src), bits - 1);
				return BIT(result, bits);
			};
	const auto sub =
			[this, &szp, bits, dst, src] (uint32_t carry)
			{
				const uint64_t result = uint64_t(dst) - src - carry;
				szp(result);
				m_AF = BIT(result ^ dst ^ src, 4);
				m_OF = BIT((dst ^ src) & (dst ^ result), bits - 1);
				return BIT(result, bits);
			};

	switch (kind)
	{
	case FLAGOP_ADD:
		m_CF = add(0);
		break;
	case FLAGOP_ADC:
		m_CF = add(m_core->flag_carry);
		break;
	case FLAGOP_SUB:
		m_CF = sub(0);
		break;
	case FLAGOP_SBB:
		m_CF = sub(m_core->flag_carry);
		break;
	case FLAGOP_INC:
		add(0);
		break;
	case FLAGOP_DEC:
		sub(0);
		break;
	case FLAGOP_LOGIC:
		szp(m_core->flag_result);
		m_CF = m_OF = m_AF = 0;
		break;
	case FLAGOP_SHL:
		szp(m_core->flag_result);
		m_CF = (src <= bits) ? BIT(dst, bits - src) : 0;
		m_OF = m_CF ^ m_SF;
		m_AF = 0;
		break;
	case FLAGOP_SHR:
		szp(m_core->flag_result);
		m_CF = BIT(dst, src - 1);
		m_OF = BIT(dst, bits - 1);
		m_AF = 0;
		break;
	case FLAGOP_SAR:
		szp(m_core->flag_result);
		m_CF = BIT(util::sext(dst, bits), src - 1);
		m_OF = 0;
		m_AF = 0;
		break;
	case FLAGOP_MUL:
		m_CF = m_OF = m_core->flag_src;
		break;
	}
	m_core->flag_op = flag_op(FLAGOP_NONE, 0);
}


/***************************************************************************
    CACHE MANAGEMENT
***************************************************************************/

void i386_device::code_flush_cache()
{
	m_drcuml->reset();
	for (const uint32_t page : m_drc_code_pages)
		m_drc_code_map[page] = 0;
	m_drc_code_pages.clear();
	m_drc_host_code.clear();
	m_drc_variants.clear();
	m_drc_verify_misses.clear();
	m_drc_cache_dirty = false;

	try
	{
		drcuml_block &block(m_drcuml->begin_block(1024));
		uint32_t label = 1;

		static_generate_exits(block);
		for (int size = 0; size < 3; size++)
		{
			for (int user = 0; user < 2; user++)
			{
				static_generate_memory_accessor(block, label, size, false, user != 0);
				static_generate_memory_accessor(block, label, size, true, user != 0);
			}
			static_generate_segment_accessor(block, size, false);
			static_generate_segment_accessor(block, size, true);
		}
		static_generate_entry_point(block);
		block.end();
	}
	catch (drcuml_block::abort_compilation &)
	{
		fatalerror("%s: unrecoverable error generating static code\n", tag());
	}
}


// returns false if the code can't be compiled
bool i386_device::code_compile_block(uint32_t mode, offs_t pc)
{
	auto profile = g_profiler.start(PROFILER_DRC_COMPILE);

	const auto misses = m_drc_verify_misses.find(pc);
	if (misses != m_drc_verify_misses.end() && misses->second >= DRC_VOLATILE_MISSES)
		return false;
	if (!drc_map_code(pc, m_drc_code))
		return false;

	const opcode_desc *const desclist = m_drcfe->describe_code(pc, m_drc_code);

	bool override = false;
	while (true)
	{
		try
		{
			drcuml_block &block(m_drcuml->begin_block(COMPILE_MAX_INSTRUCTIONS));

			std::unordered_map<offs_t, uint32_t> heads;
			compiler_state compiler;
			compiler.mode = mode;
			compiler.heads = &heads;
			bool head = true;
			for (const opcode_desc *desc = desclist; desc != nullptr; desc = desc->next())
			{
				if (head)
					heads.emplace(desc->pc, compiler.labelnum++);
				head = desc->end_sequence();
			}

			std::vector<offs_t> compiled;
			const opcode_desc *seqlast;
			for (const opcode_desc *seqhead = desclist; seqhead != nullptr; seqhead = seqlast->next())
			{
				if (m_drcuml->logging())
					block.append_comment("-------------------------");

				// determine the last instruction in this sequence
				for (seqlast = seqhead; !seqlast->end_sequence() && seqlast->next() != nullptr; seqlast = seqlast->next()) { }

				UML_LABEL(block, heads[seqhead->pc]);                              // head:

				// existing code for the first sequence means that the code has changed
				if (m_drc_variants.count(drc_variant_key(mode, seqhead->pc, m_drc_code_id)))
				{
					if (seqhead == desclist)
						override = true;
					if (!override)
					{
						UML_HASHJMP(block, mode, seqhead->pc, *m_nocode);                   // hashjmp mode,pc,nocode
						continue;
					}
				}
				UML_HASH(block, mode, seqhead->pc);                                         // hash    mode,pc
				compiled.push_back(seqhead->pc);

				compiler.cycles = 0;
				compiler.flags = FLAGOP_UNKNOWN;
				UML_MAPVAR(block, MAPVAR_CYCLES, 0);                                        // mapvar  CYCLES,0
				generate_checksum_block(block, compiler, seqhead, seqlast);

				for (const opcode_desc *desc = seqhead; ; desc = desc->next())
				{
					generate_sequence_instruction(block, compiler, desc);
					if (desc == seqlast)
						break;
				}

				// go on behind the sequence
				if (!seqlast->native || !seqlast->is_unconditional_branch())
				{
					const offs_t nextpc = seqlast->pc + seqlast->length;
					if (compiler.cycles)
						generate_update_cycles(block, compiler, nextpc);
					if (seqlast->next() == nullptr || seqlast->next()->pc != nextpc)
						generate_jump(block, compiler, nextpc);
				}
			}

			block.end();
			for (const offs_t head : compiled)
			{
				const drcuml_state::hash_codeptr codeptr = m_drcuml->hash_get_codeptr(mode, head);
				if (codeptr)
					m_drc_variants[drc_variant_key(mode, head, m_drc_code_id)] = codeptr;
			}
			return true;
		}
		catch (drcuml_block::abort_compilation &)
		{
			// the cache is full; the descriptions stay valid
			code_flush_cache();
			override = false;
		}
	}
}


/***************************************************************************
    STATIC CODEGEN
***************************************************************************/

void i386_device::static_generate_entry_point(drcuml_block &block)
{
	alloc_handle(*m_drcuml, m_entry, "entry");
	UML_HANDLE(block, *m_entry);                                                            // handle  entry
	UML_HASHJMP(block, mem(&m_core->mode), mem(&m_core->pc), *m_nocode);                    // hashjmp [mode],[pc],nocode
}


void i386_device::static_generate_exits(drcuml_block &block)
{
	// between sequences: the cycles have been taken, the exception parameter is the PC
	const auto simple =
			[this, &block] (code_handle *&handle, const char *name, int result)
			{
				alloc_handle(*m_drcuml, handle, name);
				UML_HANDLE(block, *handle);                                                 // handle  name
				UML_GETEXP(block, mem(&m_core->pc));                                        // getexp  [pc]
				UML_EXIT(block, result);                                                    // exit    result
			};
	simple(m_nocode, "nocode", EXECUTE_MISSING_CODE);
	simple(m_verify_failed, "verify_failed", EXECUTE_VERIFY_FAILED);
	simple(m_code_remapped, "code_remapped", EXECUTE_CODE_REMAPPED);
	simple(m_out_of_cycles, "out_of_cycles", EXECUTE_OUT_OF_CYCLES);

	// after an instruction; the exception parameter is the address of the next one
	alloc_handle(*m_drcuml, m_leave, "leave");
	UML_HANDLE(block, *m_leave);                                                            // handle  leave
	UML_GETEXP(block, mem(&m_core->pc));                                                    // getexp  [pc]
	UML_RECOVER(block, I0, MAPVAR_CYCLES);                                                  // recover i0,CYCLES
	UML_SUB(block, mem(&m_core->cycles), mem(&m_core->cycles), I0);                         // sub     [cycles],[cycles],i0
	UML_EXIT(block, EXECUTE_LEAVE);                                                         // exit    EXECUTE_LEAVE

	// instead of an instruction that has not changed anything yet
	alloc_handle(*m_drcuml, m_interpret, "interpret");
	UML_HANDLE(block, *m_interpret);                                                        // handle  interpret
	UML_RECOVER(block, mem(&m_core->pc), MAPVAR_PC);                                        // recover [pc],PC
	UML_RECOVER(block, I0, MAPVAR_CYCLES);                                                  // recover i0,CYCLES
	UML_SUB(block, mem(&m_core->cycles), mem(&m_core->cycles), I0);                         // sub     [cycles],[cycles],i0
	UML_EXIT(block, EXECUTE_INTERPRET);                                                     // exit    EXECUTE_INTERPRET
}


// i0 = linear address, i1 = data to write; returns data in i0 and changes i0-i2, i5 and i6
void i386_device::static_generate_memory_accessor(drcuml_block &block, uint32_t &label, int size, bool iswrite, bool user)
{
	static constexpr void (*const functions[2][3])(void *) = { { &cfunc_read8, &cfunc_read16, &cfunc_read32 }, { &cfunc_write8, &cfunc_write16, &cfunc_write32 } };
	const operand_size opsize = operand_size(SIZE_BYTE + size);

	code_handle *&handle = iswrite ? m_write[user ? 1 : 0][size] : m_read[user ? 1 : 0][size];
	alloc_handle(*m_drcuml, handle, util::string_format("%s%d%s", iswrite ? "write" : "read", 8 << size, user ? "_user" : "").c_str());
	UML_HANDLE(block, *handle);                                                             // handle  name

	if (m_drc_base)
	{
		const drc_tlb_entry *const table = &m_drc_tlb[((iswrite ? 2 : 0) + (user ? 1 : 0)) * DRC_TLB_SIZE];
		const code_label miss = label++;

		// comparing with the page of the last byte catches accesses to two pages
		UML_ROLAND(block, I2, I0, 20, DRC_TLB_SIZE - 1);                                    // roland  i2,i0,20,DRC_TLB_SIZE - 1
		UML_LOAD(block, I5, &table->page, I2, SIZE_DWORD, SCALE_x8);                        // load    i5,table.page,i2,dword_x8
		UML_ADD(block, I6, I0, (1 << size) - 1);                                            // add     i6,i0,size - 1
		UML_AND(block, I6, I6, 0xfffff000);                                                 // and     i6,i6,0xfffff000
		UML_CMP(block, I5, I6);                                                             // cmp     i5,i6
		UML_JMPc(block, COND_NE, miss);                                                     // jne     miss
		UML_LOAD(block, I2, &table->value, I2, SIZE_DWORD, SCALE_x8);                       // load    i2,table.value,i2,dword_x8
		if (iswrite)
		{
			UML_ADD(block, I2, I2, I0);                                                     // add     i2,i2,i0
			UML_STORE(block, m_drc_base, I2, I1, opsize, SCALE_x1);                         // store   base,i2,i1,size
		}
		else
		{
			UML_ADD(block, I0, I0, I2);                                                     // add     i0,i0,i2
			UML_LOAD(block, I0, m_drc_base, I0, opsize, SCALE_x1);                          // load    i0,base,i0,size
		}
		UML_RET(block);                                                                     // ret
		UML_LABEL(block, miss);                                                             // miss:
	}

	UML_MOV(block, mem(&m_core->arg0), I0);                                                 // mov     [arg0],i0
	if (iswrite)
	{
		UML_MOV(block, mem(&m_core->arg1), I1);                                             // mov     [arg1],i1
		UML_MOV(block, mem(&m_core->arg2), 0);                                              // mov     [arg2],0
	}
	if (machine().allow_logging())
	{
		// devices log the PC with their accesses
		UML_RECOVER(block, mem(&m_core->pc), MAPVAR_LAST);                                  // recover [pc],LAST
		UML_CALLC(block, &cfunc_log_pc, this);                                              // callc   log_pc
	}
	UML_CALLC(block, functions[iswrite ? 1 : 0][size], this);                               // callc   access
	if (iswrite && m_pq_size)
	{
		// it changes compiled code, and the prefetch queue has to be filled before that
		const code_label done = label++;
		UML_CMP(block, mem(&m_core->arg2), 0);                                              // cmp     [arg2],0
		UML_JMPc(block, COND_E, done);                                                      // je      done
		UML_RECOVER(block, mem(&m_core->result), MAPVAR_LAST);                              // recover [result],LAST
		UML_CALLC(block, functions[1][size], this);                                         // callc   access
		UML_LABEL(block, done);                                                             // done:
	}
	UML_TEST(block, mem(&m_core->stop), STOP_FAULT);                                        // test    [stop],STOP_FAULT
	UML_EXHc(block, COND_NZ, *m_interpret, 0);                                              // exnz    interpret
	if (!iswrite)
		UML_MOV(block, I0, mem(&m_core->result));                                           // mov     i0,[result]
	UML_RET(block);                                                                         // ret
}


// i0 = offset, i1 = data to write, i2 = segment; returns with the linear address in i0
void i386_device::static_generate_segment_accessor(drcuml_block &block, int size, bool iswrite)
{
	static constexpr void (*const functions[2][3])(void *) =
	{
		{ &cfunc_read_segment8, &cfunc_read_segment16, &cfunc_read_segment32 },
		{ &cfunc_write_segment8, &cfunc_write_segment16, &cfunc_write_segment32 }
	};

	code_handle *&handle = iswrite ? m_write_segment[size] : m_read_segment[size];
	alloc_handle(*m_drcuml, handle, util::string_format("%s_segment%d", iswrite ? "write" : "read", 8 << size).c_str());
	UML_HANDLE(block, *handle);                                                             // handle  name
	UML_MOV(block, mem(&m_core->arg0), I0);                                                 // mov     [arg0],i0
	UML_MOV(block, mem(&m_core->arg2), I2);                                                 // mov     [arg2],i2
	UML_CALLC(block, functions[iswrite ? 1 : 0][size], this);                               // callc   translate
	UML_TEST(block, mem(&m_core->stop), STOP_FAULT);                                        // test    [stop],STOP_FAULT
	UML_EXHc(block, COND_NZ, *m_interpret, 0);                                              // exnz    interpret
	UML_MOV(block, I0, mem(&m_core->arg0));                                                 // mov     i0,[arg0]
	UML_RET(block);                                                                         // ret
}


/***************************************************************************
    CODE GENERATION
***************************************************************************/

// compares the memory a sequence was compiled from, and where it is
void i386_device::generate_checksum_block(drcuml_block &block, compiler_state &compiler, const opcode_desc *seqhead, const opcode_desc *seqlast)
{
	if (m_drcuml->logging())
		block.append_comment("[Validation for %08X]", seqhead->pc);

	const drc_tlb_entry &entry = drc_code_tlb(seqhead->pc, compiler.user());
	UML_CMP(block, mem(&entry.page), seqhead->pc & 0xfffff000);                             // cmp     [entry.page],page
	UML_EXHc(block, COND_NE, *m_code_remapped, seqhead->pc);                                // exne    code_remapped,pc
	UML_CMP(block, mem(&entry.value), m_drc_code_id);                                       // cmp     [entry.value],id
	UML_EXHc(block, COND_NE, *m_code_remapped, seqhead->pc);                                // exne    code_remapped,pc

	uint32_t length = seqlast->pc + seqlast->length - seqhead->pc;
	const uint8_t *code = m_drc_code + (seqhead->pc & 0xfff);
	length = std::min<uint32_t>(length, 0x1000 - (seqhead->pc & 0xfff));
	drc_mark_code(m_drc_code_physical | (seqhead->pc & 0xfff), m_drc_code_id, length);
	if (m_pq_size)
	{
		// writes to what will be in the prefetch queue are of interest too
		const offs_t end = seqhead->pc + length;
		if (end & 0xfff)
			drc_mark_code(m_drc_code_physical | (end & 0xfff), m_drc_code_id, std::min<uint32_t>(m_pq_size, 0x1000 - (end & 0xfff)));
		if ((end & 0xfff) == 0 || (end & 0xfff) + m_pq_size > 0x1000)
		{
			offs_t physical = (seqhead->pc | 0xfff) + 1;
			uint32_t error;
			if (translate_address(m_CPL, TR_FETCH, &physical, &error))
			{
				physical &= m_a20_mask;
				const drc_host_page &host = drc_get_host_page(physical >> 12);
				if (host.read)
					drc_mark_code(physical, host.id, m_pq_size);
			}
		}
	}

	for ( ; length >= 8; code += 8, length -= 8)
	{
		uint64_t data;
		std::memcpy(&data, code, sizeof(data));
		UML_DLOAD(block, I0, code, 0, SIZE_QWORD, SCALE_x1);                                // dload   i0,code,0,qword
		UML_DCMP(block, I0, data);                                                          // dcmp    i0,data
		UML_EXHc(block, COND_NE, *m_verify_failed, seqhead->pc);                            // exne    verify_failed,pc
	}
	for (int size = 2; size >= 0; size--)
	{
		if (length & (1 << size))
		{
			uint32_t data = 0;
			std::memcpy(&data, code, 1 << size);
			UML_LOAD(block, I0, code, 0, operand_size(SIZE_BYTE + size), SCALE_x1);         // load    i0,code,0,size
			UML_CMP(block, I0, data);                                                       // cmp     i0,data
			UML_EXHc(block, COND_NE, *m_verify_failed, seqhead->pc);                        // exne    verify_failed,pc
			code += 1 << size;
		}
	}
}


void i386_device::generate_sequence_instruction(drcuml_block &block, compiler_state &compiler, const opcode_desc *desc)
{
	if (m_drcuml->logging())
		log_add_disasm_comment(block, desc);

	UML_MAPVAR(block, MAPVAR_PC, desc->pc);                                                 // mapvar  PC,pc
	UML_MAPVAR(block, MAPVAR_CYCLES, compiler.cycles);                                      // mapvar  CYCLES,cycles
	if (m_pq_size || machine().allow_logging())
		UML_MAPVAR(block, MAPVAR_LAST, desc->pc + desc->length - 1);                        // mapvar  LAST,pc + length - 1

	if (!desc->native)
	{
		generate_interpret(block, compiler, desc);
		return;
	}

	if (debugger_enabled())
	{
		UML_MOV(block, mem(&m_core->pc), desc->pc);                                         // mov     [pc],pc
		UML_CALLC(block, &cfunc_debug, this);                                               // callc   debug
		UML_DEBUG(block, desc->pc);                                                         // debug   pc
		compiler.flags = flag_op(FLAGOP_NONE, 0);
	}

	compiler.wrote = false;
	generate_opcode(block, compiler, desc);

	if (compiler.wrote && !desc->is_unconditional_branch())
	{
		UML_MAPVAR(block, MAPVAR_CYCLES, compiler.cycles);                                  // mapvar  CYCLES,cycles
		UML_CMP(block, mem(&m_core->stop), 0);                                              // cmp     [stop],0
		UML_EXHc(block, COND_NE, *m_leave, desc->pc + desc->length);                        // exne    leave,nextpc
	}
}


void i386_device::generate_interpret(drcuml_block &block, compiler_state &compiler, const opcode_desc *desc)
{
	if (compiler.cycles)
	{
		UML_SUB(block, mem(&m_core->cycles), mem(&m_core->cycles), compiler.cycles);        // sub     [cycles],[cycles],cycles
		UML_MAPVAR(block, MAPVAR_CYCLES, 0);                                                // mapvar  CYCLES,0
		compiler.cycles = 0;
	}
	UML_MOV(block, mem(&m_core->pc), desc->pc);                                             // mov     [pc],pc
	UML_MOV(block, mem(&m_core->arg0), desc->pc + desc->length);                            // mov     [arg0],nextpc
	UML_CALLC(block, desc->io ? &cfunc_interpret_io : desc->system ? &cfunc_interpret_system : &cfunc_interpret, this);  // callc   interpret
	UML_CMP(block, mem(&m_core->stop), 0);                                                  // cmp     [stop],0
	UML_EXITc(block, COND_NE, uint32_t(EXECUTE_INTERPRETED));                                       // exitne  EXECUTE_INTERPRETED
	compiler.flags = flag_op(FLAGOP_NONE, 0);
}


// takes the cycles and leaves if there is a reason to; pc is where to go on
void i386_device::generate_update_cycles(drcuml_block &block, compiler_state &compiler, uml::parameter pc)
{
	UML_SUB(block, mem(&m_core->cycles), mem(&m_core->cycles), compiler.cycles);            // sub     [cycles],[cycles],cycles
	UML_MAPVAR(block, MAPVAR_CYCLES, 0);                                                    // mapvar  CYCLES,0
	UML_EXHc(block, COND_LE, *m_out_of_cycles, pc);                                         // exle    out_of_cycles,pc
	UML_CMP(block, mem(&m_core->stop), 0);                                                  // cmp     [stop],0
	UML_EXHc(block, COND_NE, *m_leave, pc);                                                 // exne    leave,pc
	compiler.cycles = 0;
}


void i386_device::generate_jump(drcuml_block &block, compiler_state &compiler, offs_t target)
{
	const auto head = compiler.heads->find(target);
	if (head != compiler.heads->end())
		UML_JMP(block, head->second);                                                       // jmp     head
	else
		UML_HASHJMP(block, compiler.mode, target, *m_nocode);                               // hashjmp mode,target,nocode
}


// target = register with the new EIP, which is changed
void i386_device::generate_jump_dynamic(drcuml_block &block, compiler_state &compiler, uml::parameter target)
{
	if (!compiler.flat())
	{
		UML_LOAD(block, I0, &m_sreg[CS].base, 0, SIZE_DWORD, SCALE_x1);                     // load    i0,cs.base
		UML_ADD(block, target, target, I0);                                                 // add     target,target,i0
	}
	generate_update_cycles(block, compiler, target);
	UML_HASHJMP(block, compiler.mode, target, *m_nocode);                                   // hashjmp mode,target,nocode
}


// 16-bit branches wrap at 64K; that happens so rarely that the interpreter can do it
void i386_device::generate_check_wrap(drcuml_block &block, compiler_state &compiler, const opcode_desc *desc)
{
	if (!compiler.cs32() && !desc->operand32)
	{
		UML_LOAD(block, I0, &m_sreg[CS].base, 0, SIZE_DWORD, SCALE_x1);                     // load    i0,cs.base
		UML_SUB(block, I0, desc->target, I0);                                               // sub     i0,target,i0
		UML_TEST(block, I0, 0xffff0000);                                                    // test    i0,0xffff0000
		UML_EXHc(block, COND_NZ, *m_interpret, 0);                                          // exnz    interpret
	}
}


void i386_device::generate_eip(drcuml_block &block, compiler_state &compiler, uml::parameter dst, offs_t pc)
{
	if (compiler.flat())
	{
		UML_MOV(block, dst, pc);                                                            // mov     dst,pc
	}
	else
	{
		UML_LOAD(block, dst, &m_sreg[CS].base, 0, SIZE_DWORD, SCALE_x1);                    // load    dst,cs.base
		UML_SUB(block, dst, pc, dst);                                                       // sub     dst,pc,dst
	}
}


// loads a register zero-extended
void i386_device::generate_load_reg(drcuml_block &block, uml::parameter dst, int size, int reg)
{
	if (size == 2)
		UML_MOV(block, dst, drc_reg(reg));                                                  // mov     dst,reg
	else if (size == 1)
		UML_AND(block, dst, drc_reg(reg), 0xffff);                                          // and     dst,reg,0xffff
	else if (reg < 4)
		UML_AND(block, dst, drc_reg(reg), 0xff);                                            // and     dst,reg,0xff
	else
		UML_BFXU(block, dst, drc_reg(reg & 3), 8, 8);                                       // bfxu    dst,reg,8,8
}


void i386_device::generate_store_reg(drcuml_block &block, int size, int reg, uml::parameter src)
{
	if (size == 2)
		UML_MOV(block, drc_reg(reg), src);                                                  // mov     reg,src
	else if (size == 1)
		UML_ROLINS(block, drc_reg(reg), src, 0, 0xffff);                                    // rolins  reg,src,0,0xffff
	else if (reg < 4)
		UML_ROLINS(block, drc_reg(reg), src, 0, 0xff);                                      // rolins  reg,src,0,0xff
	else
		UML_ROLINS(block, drc_reg(reg & 3), src, 8, 0xff00);                                // rolins  reg,src,8,0xff00
}


// computes the offset of the memory operand in i0
void i386_device::generate_ea(drcuml_block &block, const opcode_desc *desc)
{
	const uint32_t mask = desc->address32 ? 0xffffffff : 0xffff;
	if (desc->base == opcode_desc::REG_NONE && desc->index == opcode_desc::REG_NONE)
	{
		UML_MOV(block, I0, desc->disp & mask);                                              // mov     i0,disp
		return;
	}

	if (desc->index != opcode_desc::REG_NONE)
	{
		if (desc->scale)
			UML_SHL(block, I0, drc_reg(desc->index), desc->scale);                          // shl     i0,index,scale
		else
			UML_MOV(block, I0, drc_reg(desc->index));                                       // mov     i0,index
		if (desc->base != opcode_desc::REG_NONE)
			UML_ADD(block, I0, I0, drc_reg(desc->base));                                    // add     i0,i0,base
	}
	else
	{
		UML_MOV(block, I0, drc_reg(desc->base));                                            // mov     i0,base
	}
	if (desc->disp)
		UML_ADD(block, I0, I0, desc->disp);                                                 // add     i0,i0,disp
	if (!desc->address32)
		UML_AND(block, I0, I0, 0xffff);                                                     // and     i0,i0,0xffff
}


// turns the offset in i0 into a linear address, with the segment checks; changes i2
void i386_device::generate_translate(drcuml_block &block, compiler_state &compiler, int size, int segment, bool iswrite)
{
	if (!compiler.segmented())
	{
		UML_LOAD(block, I2, &m_sreg[segment].base, 0, SIZE_DWORD, SCALE_x1);                // load    i2,segment.base
		UML_ADD(block, I0, I0, I2);                                                         // add     i0,i0,i2
	}
	else if (!compiler.flat() || segment == FS || segment == GS || (segment == CS && iswrite))
	{
		UML_MOV(block, I2, segment);                                                        // mov     i2,segment
		UML_CALLH(block, iswrite ? *m_write_segment[size] : *m_read_segment[size]);         // callh   segment
	}
}


// reads from the linear address in i0 to i0; changes i2, i5 and i6
void i386_device::generate_read(drcuml_block &block, compiler_state &compiler, int size)
{
	UML_CALLH(block, *m_read[compiler.user() ? 1 : 0][size]);                               // callh   read
}


// writes i1 to the linear address in i0; changes i0, i2, i5 and i6
void i386_device::generate_write(drcuml_block &block, compiler_state &compiler, int size)
{
	UML_CALLH(block, *m_write[compiler.user() ? 1 : 0][size]);                              // callh   write
	compiler.wrote = true;
}


// loads the register or memory operand zero-extended; changes i0-i2, i5 and i6
void i386_device::generate_load_rm(drcuml_block &block, compiler_state &compiler, const opcode_desc *desc, uml::parameter dst, int size)
{
	if (desc->memory)
	{
		generate_ea(block, desc);
		generate_translate(block, compiler, size, desc->segment, false);
		generate_read(block, compiler, size);
		if (dst != I0)
			UML_MOV(block, dst, I0);                                                        // mov     dst,i0
	}
	else
	{
		generate_load_reg(block, dst, size, desc->rm());
	}
}


// value can be anything but i0-i2, i5 and i6
void i386_device::generate_push(drcuml_block &block, compiler_state &compiler, int size, uml::parameter value)
{
	UML_SUB(block, I0, drc_reg(ESP), 1 << size);                                            // sub     i0,esp,size
	if (!compiler.ss32())
		UML_AND(block, I0, I0, 0xffff);                                                     // and     i0,i0,0xffff
	generate_translate(block, compiler, size, SS, true);
	UML_MOV(block, I1, value);                                                              // mov     i1,value
	generate_write(block, compiler, size);
	generate_stack_adjust(block, compiler, -(1 << size));
}


// reads the top of the stack to i0, without popping it
void i386_device::generate_stack_top(drcuml_block &block, compiler_state &compiler, int size)
{
	generate_load_reg(block, I0, compiler.ss32() ? 2 : 1, ESP);
	generate_translate(block, compiler, size, SS, false);
	generate_read(block, compiler, size);
}


// changes i2
void i386_device::generate_stack_adjust(drcuml_block &block, compiler_state &compiler, int amount)
{
	if (compiler.ss32())
	{
		UML_ADD(block, drc_reg(ESP), drc_reg(ESP), amount);                                 // add     esp,esp,amount
	}
	else
	{
		UML_ADD(block, I2, drc_reg(ESP), amount);                                           // add     i2,esp,amount
		UML_ROLINS(block, drc_reg(ESP), I2, 0, 0xffff);                                     // rolins  esp,i2,0,0xffff
	}
}


void i386_device::log_add_disasm_comment(drcuml_block &block, const opcode_desc *desc)
{
	std::ostringstream stream;
	uint8_t bytes[16] = { };
	std::copy_n(m_drc_code + (desc->pc & 0xfff), std::min<uint32_t>(16, 0x1000 - (desc->pc & 0xfff)), bytes);
	const opcode_buffer buffer(bytes, desc->pc);
	create_disassembler()->disassemble(stream, desc->pc, buffer, buffer);
	block.append_comment("%08X: %s%s", desc->pc, stream.str(), desc->native ? "" : " (interpreted)");
}


/***************************************************************************
    FLAGS
***************************************************************************/

// notes an operation for the flags; dst, src and result are whatever its kind needs
void i386_device::generate_flags(drcuml_block &block, compiler_state &compiler, const opcode_desc *desc, uint32_t kind, int size, uml::parameter dst, uml::parameter src, uml::parameter result)
{
	if (!(desc->flags_live & desc->flags_written))
		return;
	const int op = flag_op(kind, size);
	if (kind != FLAGOP_LOGIC && kind != FLAGOP_MUL)
		UML_MOV(block, mem(&m_core->flag_dst), dst);                                        // mov     [flag_dst],dst
	if (kind != FLAGOP_LOGIC)
		UML_MOV(block, mem(&m_core->flag_src), src);                                        // mov     [flag_src],src
	if (kind == FLAGOP_LOGIC || kind == FLAGOP_SHL || kind == FLAGOP_SHR || kind == FLAGOP_SAR)
		UML_MOV(block, mem(&m_core->flag_result), result);                                  // mov     [flag_result],result
	if (compiler.flags != op)
		UML_MOV(block, mem(&m_core->flag_op), op);                                          // mov     [flag_op],op
	compiler.flags = op;
}


// makes sure that the flags are in m_CF and so on
void i386_device::generate_sync_flags(drcuml_block &block, compiler_state &compiler)
{
	if (compiler.flags == flag_op(FLAGOP_NONE, 0))
		return;
	if (compiler.flags == FLAGOP_UNKNOWN)
	{
		UML_CMP(block, mem(&m_core->flag_op), flag_op(FLAGOP_NONE, 0));                      // cmp     [flag_op],FLAGOP_NONE
		UML_CALLCc(block, COND_NE, &cfunc_sync_flags, this);                                // callcne sync_flags
	}
	else
	{
		UML_CALLC(block, &cfunc_sync_flags, this);                                          // callc   sync_flags
	}
	compiler.flags = flag_op(FLAGOP_NONE, 0);
}


// the carry as 0 or 1; changes i5
void i386_device::generate_carry(drcuml_block &block, compiler_state &compiler, uml::parameter dst)
{
	const int shift = 32 - (8 << (compiler.flags & 3));
	switch ((compiler.flags == FLAGOP_UNKNOWN) ? ~0U : (compiler.flags >> 2))
	{
	case FLAGOP_ADD:
	case FLAGOP_SUB:
		UML_SHL(block, I5, mem(&m_core->flag_dst), shift);                                  // shl     i5,[flag_dst],shift
		UML_SHL(block, dst, mem(&m_core->flag_src), shift);                                 // shl     dst,[flag_src],shift
		if ((compiler.flags >> 2) == FLAGOP_ADD)
			UML_ADD(block, I5, I5, dst);                                                    // add     i5,i5,dst
		else
			UML_CMP(block, I5, dst);                                                        // cmp     i5,dst
		UML_SETc(block, COND_C, dst);                                                       // setc    dst
		break;

	case FLAGOP_LOGIC:
		UML_MOV(block, dst, 0);                                                             // mov     dst,0
		break;

	case FLAGOP_INC:
	case FLAGOP_DEC:
		UML_LOAD(block, dst, &m_CF, 0, SIZE_BYTE, SCALE_x1);                                // load    dst,CF
		break;

	default:
		generate_sync_flags(block, compiler);
		UML_LOAD(block, dst, &m_CF, 0, SIZE_BYTE, SCALE_x1);                                // load    dst,CF
		break;
	}
}


// INC and DEC don't change the carry, so it has to be in m_CF before they note their operands; changes i2 and i5
void i386_device::generate_keep_carry(drcuml_block &block, compiler_state &compiler, const opcode_desc *desc)
{
	// nothing to do if the flags of the INC are not noted
	if (!(desc->flags_live & opcode_desc::FLAG_CF) || !(desc->flags_live & desc->flags_written))
		return;

	if (compiler.flags == FLAGOP_UNKNOWN)
	{
		const code_label skip = compiler.labelnum++;
		UML_CMP(block, mem(&m_core->flag_op), flag_op(FLAGOP_INC, 0));                       // cmp     [flag_op],FLAGOP_INC
		UML_JMPc(block, COND_AE, skip);                                                     // jae     skip
		UML_CMP(block, mem(&m_core->flag_op), flag_op(FLAGOP_NONE, 0));                      // cmp     [flag_op],FLAGOP_NONE
		UML_CALLCc(block, COND_NE, &cfunc_sync_flags, this);                                // callcne sync_flags
		UML_LABEL(block, skip);                                                             // skip:
	}
	else if (compiler.flags != flag_op(FLAGOP_NONE, 0) && (compiler.flags >> 2) < FLAGOP_INC)
	{
		generate_carry(block, compiler, I2);
		if (compiler.flags != flag_op(FLAGOP_NONE, 0))
			UML_STORE(block, &m_CF, 0, I2, SIZE_BYTE, SCALE_x1);                            // store   CF,i2
	}
}


// sets the UML flags so that the returned condition is that of the x86 condition code; changes i1 and i2
condition_t i386_device::generate_condition(drcuml_block &block, compiler_state &compiler, uint8_t cc)
{
	static constexpr condition_t conditions[16] =
	{
		COND_V, COND_NV, COND_C, COND_NC, COND_Z, COND_NZ, COND_BE, COND_A,
		COND_S, COND_NS, COND_MAX, COND_MAX, COND_L, COND_GE, COND_LE, COND_G
	};
	const uint8_t group = cc >> 1;      // O, B, E, BE, S, P, L, LE

	// do the operation again, at the top of the registers
	if (compiler.flags != FLAGOP_UNKNOWN && group != 5)
	{
		const int shift = 32 - (8 << (compiler.flags & 3));
		const uint32_t kind = compiler.flags >> 2;
		const auto operand =
				[&block, shift] (uml::parameter dst, uint32_t &src)
				{
					if (!shift)
						return mem(&src);
					UML_SHL(block, dst, mem(&src), shift);                                  // shl     dst,[src],shift
					return dst;
				};

		switch (kind)
		{
		case FLAGOP_ADD:
		case FLAGOP_SUB:
			{
				const uml::parameter dst = operand(I1, m_core->flag_dst);
				const uml::parameter src = operand(I2, m_core->flag_src);
				if (kind == FLAGOP_ADD)
					UML_ADD(block, I1, dst, src);                                           // add     i1,dst,src
				else
					UML_CMP(block, dst, src);                                               // cmp     dst,src
				return conditions[cc];
			}

		case FLAGOP_INC:
		case FLAGOP_DEC:
			if (group != 1 && group != 3)
			{
				const uml::parameter dst = operand(I1, m_core->flag_dst);
				if (kind == FLAGOP_INC)
					UML_ADD(block, I1, dst, 1U << shift);                                   // add     i1,dst,1 << shift
				else
					UML_CMP(block, dst, 1U << shift);                                       // cmp     dst,1 << shift
				return conditions[cc];
			}
			break;

		case FLAGOP_SHL:
		case FLAGOP_SHR:
		case FLAGOP_SAR:
			if (group != 2 && group != 4)
				break;
			[[fallthrough]];

		case FLAGOP_LOGIC:
			{
				const uml::parameter result = operand(I1, m_core->flag_result);
				UML_CMP(block, result, 0);                                                  // cmp     result,0
				return conditions[cc];
			}
		}
	}

	// look at the evaluated flags
	generate_sync_flags(block, compiler);
	const auto load = [&block] (uml::parameter dst, const uint8_t &flag) { UML_LOAD(block, dst, &flag, 0, SIZE_BYTE, SCALE_x1); };
	switch (group)
	{
	case 0: load(I1, m_OF); break;
	case 1: load(I1, m_CF); break;
	case 2: load(I1, m_ZF); break;
	case 3:
		load(I1, m_CF);
		load(I2, m_ZF);
		UML_OR(block, I1, I1, I2);                                                          // or      i1,i1,i2
		break;
	case 4: load(I1, m_SF); break;
	case 5: load(I1, m_PF); break;
	case 6:
	case 7:
		load(I1, m_SF);
		load(I2, m_OF);
		UML_XOR(block, I1, I1, I2);                                                         // xor     i1,i1,i2
		if (group == 7)
		{
			load(I2, m_ZF);
			UML_OR(block, I1, I1, I2);                                                      // or      i1,i1,i2
		}
		break;
	}
	UML_CMP(block, I1, 0);                                                                  // cmp     i1,0
	return BIT(cc, 0) ? COND_E : COND_NE;
}


/***************************************************************************
    OPCODES
***************************************************************************/

// i4 = i7 op src, with the carry in i9; then notes the operation for the flags
void i386_device::generate_alu_op(drcuml_block &block, compiler_state &compiler, const opcode_desc *desc, uint8_t op, int size, uml::parameter src)
{
	switch (op)
	{
	case ALU_ADD:
		UML_ADD(block, I4, I7, src);                                                        // add     i4,i7,src
		break;
	case ALU_ADC:
		UML_ADD(block, I4, I7, src);                                                        // add     i4,i7,src
		UML_ADD(block, I4, I4, I9);                                                         // add     i4,i4,i9
		break;
	case ALU_SUB:
		UML_SUB(block, I4, I7, src);                                                        // sub     i4,i7,src
		break;
	case ALU_SBB:
		UML_SUB(block, I4, I7, src);                                                        // sub     i4,i7,src
		UML_SUB(block, I4, I4, I9);                                                         // sub     i4,i4,i9
		break;
	case ALU_OR:
		UML_OR(block, I4, I7, src);                                                         // or      i4,i7,src
		break;
	case ALU_AND:
	case ALU_TEST:
		UML_AND(block, I4, I7, src);                                                        // and     i4,i7,src
		break;
	case ALU_XOR:
		UML_XOR(block, I4, I7, src);                                                        // xor     i4,i7,src
		break;
	}
}


static constexpr uint32_t alu_flags[9] =
{
	FLAGOP_ADD, FLAGOP_LOGIC, FLAGOP_ADC, FLAGOP_SBB, FLAGOP_LOGIC, FLAGOP_SUB, FLAGOP_LOGIC, FLAGOP_SUB, FLAGOP_LOGIC
};


// register = register op src; changes i4, i5, i7 and i9; src can be i0 or i8
bool i386_device::generate_alu_reg(drcuml_block &block, compiler_state &compiler, const opcode_desc *desc, uint8_t op, int size, int reg, uml::parameter src)
{
	const uint32_t kind = alu_flags[op];
	const bool carry = (op == ALU_ADC) || (op == ALU_SBB);

	generate_load_reg(block, I7, size, reg);
	if (op != ALU_CMP)
		generate_alu_op(block, compiler, desc, op, size, src);
	generate_flags(block, compiler, desc, kind, size, I7, src, I4);
	if (carry)
		UML_MOV(block, mem(&m_core->flag_carry), I9);                                       // mov     [flag_carry],i9
	if (op != ALU_CMP && op != ALU_TEST)
		generate_store_reg(block, size, reg, I4);
	return true;
}


// register or memory = register or memory op src; src can be i8, a register or an immediate
bool i386_device::generate_alu(drcuml_block &block, compiler_state &compiler, const opcode_desc *desc, uint8_t op, int size, uml::parameter src)
{
	const bool carry = (op == ALU_ADC) || (op == ALU_SBB);
	if (carry)
		generate_carry(block, compiler, I9);
	if (!desc->memory)
		return generate_alu_reg(block, compiler, desc, op, size, desc->rm(), src);

	generate_ea(block, desc);
	generate_translate(block, compiler, size, desc->segment, op != ALU_CMP && op != ALU_TEST);
	UML_MOV(block, I3, I0);                                                                 // mov     i3,i0
	generate_read(block, compiler, size);
	UML_MOV(block, I7, I0);                                                                 // mov     i7,i0
	if (op != ALU_CMP)
		generate_alu_op(block, compiler, desc, op, size, src);
	if (op != ALU_CMP && op != ALU_TEST)
	{
		UML_MOV(block, I0, I3);                                                             // mov     i0,i3
		UML_MOV(block, I1, I4);                                                             // mov     i1,i4
		generate_write(block, compiler, size);
	}
	generate_flags(block, compiler, desc, alu_flags[op], size, I7, src, I4);
	if (carry)
		UML_MOV(block, mem(&m_core->flag_carry), I9);                                       // mov     [flag_carry],i9
	return true;
}


void i386_device::generate_incdec(drcuml_block &block, compiler_state &compiler, const opcode_desc *desc, bool dec, int size, int reg)
{
	const int amount = dec ? -1 : 1;
	const uint32_t kind = dec ? FLAGOP_DEC : FLAGOP_INC;
	if (!desc->memory)
	{
		generate_keep_carry(block, compiler, desc);
		generate_flags(block, compiler, desc, kind, size, drc_reg((size || reg < 4) ? reg : 0), 1, 0);
		if (!size && reg >= 4 && (desc->flags_live & desc->flags_written))
		{
			generate_load_reg(block, I0, 0, reg);
			UML_MOV(block, mem(&m_core->flag_dst), I0);                                     // mov     [flag_dst],i0
		}
		if (size == 2)
		{
			UML_ADD(block, drc_reg(reg), drc_reg(reg), amount);                             // add     reg,reg,amount
		}
		else
		{
			generate_load_reg(block, I0, size, reg);
			UML_ADD(block, I0, I0, amount);                                                 // add     i0,i0,amount
			generate_store_reg(block, size, reg, I0);
		}
		return;
	}

	generate_ea(block, desc);
	generate_translate(block, compiler, size, desc->segment, true);
	UML_MOV(block, I3, I0);                                                                 // mov     i3,i0
	generate_read(block, compiler, size);
	UML_MOV(block, I4, I0);                                                                 // mov     i4,i0
	UML_ADD(block, I1, I0, amount);                                                         // add     i1,i0,amount
	UML_MOV(block, I0, I3);                                                                 // mov     i0,i3
	generate_write(block, compiler, size);
	generate_keep_carry(block, compiler, desc);
	generate_flags(block, compiler, desc, kind, size, I4, 1, 0);
}


// NOT and NEG
void i386_device::generate_unary(drcuml_block &block, compiler_state &compiler, const opcode_desc *desc, int size)
{
	const bool neg = desc->reg() == 3;
	if (desc->memory)
	{
		generate_ea(block, desc);
		generate_translate(block, compiler, size, desc->segment, true);
		UML_MOV(block, I3, I0);                                                             // mov     i3,i0
		generate_read(block, compiler, size);
	}
	else
	{
		generate_load_reg(block, I0, size, desc->rm());
	}
	UML_MOV(block, I4, I0);                                                                 // mov     i4,i0
	if (neg)
		UML_SUB(block, I1, 0, I0);                                                          // sub     i1,0,i0
	else
		UML_XOR(block, I1, I0, 0xffffffff);                                                 // xor     i1,i0,0xffffffff
	if (desc->memory)
	{
		UML_MOV(block, I0, I3);                                                             // mov     i0,i3
		generate_write(block, compiler, size);
	}
	else
	{
		generate_store_reg(block, size, desc->rm(), I1);
	}
	if (neg)
		generate_flags(block, compiler, desc, FLAGOP_SUB, size, 0, I4, 0);
	compiler.cycles += drc_cycles(desc->memory ? (neg ? CYCLES_NEG_MEM : CYCLES_NOT_MEM) : (neg ? CYCLES_NEG_REG : CYCLES_NOT_REG));
}


// SHL, SHR and SAR by a constant that is not 0
void i386_device::generate_shift(drcuml_block &block, compiler_state &compiler, const opcode_desc *desc, int size)
{
	uint32_t kind = FLAGOP_SHL;
	if (desc->memory)
	{
		generate_ea(block, desc);
		generate_translate(block, compiler, size, desc->segment, true);
		UML_MOV(block, I3, I0);                                                             // mov     i3,i0
		generate_read(block, compiler, size);
	}
	else
	{
		generate_load_reg(block, I0, size, desc->rm());
	}
	UML_MOV(block, I7, I0);                                                                 // mov     i7,i0
	switch (desc->reg())
	{
	case 4:
	case 6:
		UML_SHL(block, I4, I0, desc->imm);                                                  // shl     i4,i0,count
		break;
	case 5:
		kind = FLAGOP_SHR;
		UML_SHR(block, I4, I0, desc->imm);                                                  // shr     i4,i0,count
		break;
	case 7:
		kind = FLAGOP_SAR;
		if (size < 2)
			UML_SEXT(block, I0, I0, operand_size(SIZE_BYTE + size));                        // sext    i0,i0,size
		UML_SAR(block, I4, I0, desc->imm);                                                  // sar     i4,i0,count
		break;
	}
	if (desc->memory)
	{
		UML_MOV(block, I0, I3);                                                             // mov     i0,i3
		UML_MOV(block, I1, I4);                                                             // mov     i1,i4
		generate_write(block, compiler, size);
	}
	else
	{
		generate_store_reg(block, size, desc->rm(), I4);
	}
	generate_flags(block, compiler, desc, kind, size, I7, desc->imm, I4);
	compiler.cycles += drc_cycles(desc->memory ? CYCLES_ROTATE_MEM : CYCLES_ROTATE_REG);
}


// two and three operand IMUL
void i386_device::generate_imul(drcuml_block &block, compiler_state &compiler, const opcode_desc *desc, bool immediate)
{
	const int size = desc->operand32 ? 2 : 1;
	generate_load_rm(block, compiler, desc, I3, size);
	if (size == 2)
	{
		UML_MULS(block, I4, I5, I3, immediate ? uml::parameter(desc->imm) : drc_reg(desc->reg()));   // muls    i4,i5,i3,src
		UML_SAR(block, I6, I4, 31);                                                         // sar     i6,i4,31
		UML_CMP(block, I5, I6);                                                             // cmp     i5,i6
	}
	else
	{
		UML_SEXT(block, I3, I3, SIZE_WORD);                                                 // sext    i3,i3,word
		if (immediate)
			UML_MOV(block, I4, int16_t(desc->imm));                                         // mov     i4,imm
		else
			UML_SEXT(block, I4, drc_reg(desc->reg()), SIZE_WORD);                           // sext    i4,reg,word
		UML_MULSLW(block, I4, I3, I4);                                                      // mulslw  i4,i3,i4
		UML_SEXT(block, I6, I4, SIZE_WORD);                                                 // sext    i6,i4,word
		UML_CMP(block, I6, I4);                                                             // cmp     i6,i4
	}
	UML_SETc(block, COND_NE, I6);                                                           // setne   i6
	generate_store_reg(block, size, desc->reg(), I4);
	generate_flags(block, compiler, desc, FLAGOP_MUL, size, 0, I6, 0);
}


void i386_device::generate_opcode(drcuml_block &block, compiler_state &compiler, const opcode_desc *desc)
{
	compiler.cycles += desc->prefix_cycles;
	if (desc->opcode >= 0x100)
	{
		generate_opcode_0f(block, compiler, desc);
		return;
	}

	const uint8_t op = desc->opcode;
	const int vsize = desc->operand32 ? 2 : 1;
	const int size = (op & 1) ? vsize : 0;      // for the many opcodes that have the operand size in bit 0
	const offs_t next = desc->pc + desc->length;
	const auto cycles = [this, &compiler] (int x) { compiler.cycles += drc_cycles(x); };
	const auto cycles_rm = [&cycles, desc] (int reg, int memory) { cycles(desc->memory ? memory : reg); };

	if (op < 0x40)
	{
		const uint8_t alu = BIT(op, 3, 3);
		const bool cmp = alu == ALU_CMP;
		if ((op & 7) < 2)
		{
			// register or memory = register or memory op register
			generate_load_reg(block, I8, size, desc->reg());
			generate_alu(block, compiler, desc, alu, size, I8);
			cycles_rm(cmp ? CYCLES_CMP_REG_REG : CYCLES_ALU_REG_REG, cmp ? CYCLES_CMP_REG_MEM : CYCLES_ALU_REG_MEM);
		}
		else if ((op & 7) < 4)
		{
			// register = register op register or memory
			if (alu == ALU_ADC || alu == ALU_SBB)
				generate_carry(block, compiler, I9);
			generate_load_rm(block, compiler, desc, I8, size);
			generate_alu_reg(block, compiler, desc, alu, size, desc->reg(), I8);
			cycles_rm(cmp ? CYCLES_CMP_REG_REG : CYCLES_ALU_REG_REG, cmp ? CYCLES_CMP_MEM_REG : CYCLES_ALU_MEM_REG);
		}
		else
		{
			// accumulator = accumulator op immediate
			if (alu == ALU_ADC || alu == ALU_SBB)
				generate_carry(block, compiler, I9);
			generate_alu_reg(block, compiler, desc, alu, size, EAX, desc->imm);
			cycles(cmp ? CYCLES_CMP_IMM_ACC : CYCLES_ALU_IMM_ACC);
		}
		return;
	}

	switch (op)
	{
	case 0x40: case 0x41: case 0x42: case 0x43: case 0x44: case 0x45: case 0x46: case 0x47:     // INC reg
	case 0x48: case 0x49: case 0x4a: case 0x4b: case 0x4c: case 0x4d: case 0x4e: case 0x4f:     // DEC reg
		generate_incdec(block, compiler, desc, BIT(op, 3), vsize, op & 7);
		cycles(BIT(op, 3) ? CYCLES_DEC_REG : CYCLES_INC_REG);
		break;

	case 0x50: case 0x51: case 0x52: case 0x53: case 0x54: case 0x55: case 0x56: case 0x57:     // PUSH reg
		generate_push(block, compiler, vsize, drc_reg(op & 7));
		cycles(CYCLES_PUSH_REG_SHORT);
		break;

	case 0x58: case 0x59: case 0x5a: case 0x5b: case 0x5c: case 0x5d: case 0x5e: case 0x5f:     // POP reg
		generate_stack_top(block, compiler, vsize);
		generate_stack_adjust(block, compiler, 1 << vsize);
		generate_store_reg(block, vsize, op & 7, I0);
		cycles(CYCLES_POP_REG_SHORT);
		break;

	case 0x68: case 0x6a:                                                                       // PUSH imm
		generate_push(block, compiler, vsize, desc->imm);
		cycles(CYCLES_PUSH_IMM);
		break;

	case 0x69: case 0x6b:                                                                       // IMUL reg,rm,imm
		generate_imul(block, compiler, desc, true);
		if (vsize == 2)
			cycles_rm(CYCLES_IMUL32_REG_IMM_REG, CYCLES_IMUL32_MEM_IMM_REG);
		else
			cycles_rm(CYCLES_IMUL16_REG_IMM_REG, CYCLES_IMUL16_MEM_IMM_REG);
		break;

	case 0x70: case 0x71: case 0x72: case 0x73: case 0x74: case 0x75: case 0x76: case 0x77:     // Jcc
	case 0x78: case 0x79: case 0x7a: case 0x7b: case 0x7c: case 0x7d: case 0x7e: case 0x7f:
		{
			const code_label skip = compiler.labelnum++;
			const condition_t condition = generate_condition(block, compiler, (op & 0xf) ^ 1);
			UML_JMPc(block, condition, skip);                                               // jncc    skip
			compiler_state taken = compiler;
			taken.cycles += drc_cycles(CYCLES_JCC_DISP8);
			generate_update_cycles(block, taken, desc->target);
			generate_jump(block, taken, desc->target);
			UML_LABEL(block, skip);                                                         // skip:
			cycles(CYCLES_JCC_DISP8_NOBRANCH);
		}
		break;

	case 0x80: case 0x81: case 0x83:                                                            // ALU rm,imm
		generate_alu(block, compiler, desc, desc->reg(), size, desc->imm);
		if (desc->reg() == ALU_CMP)
			cycles_rm(CYCLES_CMP_REG_REG, CYCLES_CMP_REG_MEM);
		else
			cycles_rm(CYCLES_ALU_REG_REG, CYCLES_ALU_REG_MEM);
		break;

	case 0x84: case 0x85:                                                                       // TEST rm,reg
		generate_load_reg(block, I8, size, desc->reg());
		generate_alu(block, compiler, desc, ALU_TEST, size, I8);
		cycles_rm(CYCLES_TEST_REG_REG, CYCLES_TEST_REG_MEM);
		break;

	case 0x86: case 0x87:                                                                       // XCHG reg,reg
		generate_load_reg(block, I0, size, desc->rm());
		generate_load_reg(block, I1, size, desc->reg());
		generate_store_reg(block, size, desc->reg(), I0);
		generate_store_reg(block, size, desc->rm(), I1);
		cycles(CYCLES_XCHG_REG_REG);
		break;

	case 0x88: case 0x89:                                                                       // MOV rm,reg
		if (desc->memory)
		{
			generate_ea(block, desc);
			generate_translate(block, compiler, size, desc->segment, true);
			generate_load_reg(block, I1, size, desc->reg());
			generate_write(block, compiler, size);
		}
		else if (size == 2)
		{
			UML_MOV(block, drc_reg(desc->rm()), drc_reg(desc->reg()));                      // mov     rm,reg
		}
		else
		{
			generate_load_reg(block, I0, size, desc->reg());
			generate_store_reg(block, size, desc->rm(), I0);
		}
		cycles_rm(CYCLES_MOV_REG_REG, CYCLES_MOV_REG_MEM);
		break;

	case 0x8a: case 0x8b:                                                                       // MOV reg,rm
		generate_load_rm(block, compiler, desc, I0, size);
		generate_store_reg(block, size, desc->reg(), I0);
		cycles_rm(CYCLES_MOV_REG_REG, CYCLES_MOV_MEM_REG);
		break;

	case 0x8d:                                                                                  // LEA
		generate_ea(block, desc);
		generate_store_reg(block, vsize, desc->reg(), I0);
		cycles(CYCLES_LEA);
		break;

	case 0x90:                                                                                  // NOP
		cycles(CYCLES_NOP);
		break;

	case 0x91: case 0x92: case 0x93: case 0x94: case 0x95: case 0x96: case 0x97:                // XCHG acc,reg
		generate_load_reg(block, I0, vsize, op & 7);
		generate_load_reg(block, I1, vsize, EAX);
		generate_store_reg(block, vsize, EAX, I0);
		generate_store_reg(block, vsize, op & 7, I1);
		cycles(CYCLES_XCHG_REG_REG);
		break;

	case 0x98:                                                                                  // CBW, CWDE
		UML_SEXT(block, I0, drc_reg(EAX), (vsize == 2) ? SIZE_WORD : SIZE_BYTE);            // sext    i0,eax,size
		generate_store_reg(block, vsize, EAX, I0);
		cycles(CYCLES_CBW);
		break;

	case 0x99:                                                                                  // CWD, CDQ
		if (vsize == 2)
		{
			UML_SAR(block, drc_reg(EDX), drc_reg(EAX), 31);                                 // sar     edx,eax,31
		}
		else
		{
			UML_SEXT(block, I0, drc_reg(EAX), SIZE_WORD);                                   // sext    i0,eax,word
			UML_SAR(block, I0, I0, 31);                                                     // sar     i0,i0,31
			generate_store_reg(block, 1, EDX, I0);
		}
		cycles(CYCLES_CWD);
		break;

	case 0xa0: case 0xa1:                                                                       // MOV acc,mem
		generate_load_rm(block, compiler, desc, I0, size);
		generate_store_reg(block, size, EAX, I0);
		cycles((op == 0xa0) ? CYCLES_MOV_IMM_MEM : CYCLES_MOV_MEM_ACC);
		break;

	case 0xa2: case 0xa3:                                                                       // MOV mem,acc
		generate_ea(block, desc);
		generate_translate(block, compiler, size, desc->segment, true);
		generate_load_reg(block, I1, size, EAX);
		generate_write(block, compiler, size);
		cycles((op == 0xa2) ? CYCLES_MOV_MEM_ACC : CYCLES_MOV_ACC_MEM);
		break;

	case 0xa8: case 0xa9:                                                                       // TEST acc,imm
		generate_alu_reg(block, compiler, desc, ALU_TEST, size, EAX, desc->imm);
		cycles((op == 0xa8) ? CYCLES_ALU_IMM_ACC : CYCLES_TEST_IMM_ACC);
		break;

	case 0xb0: case 0xb1: case 0xb2: case 0xb3: case 0xb4: case 0xb5: case 0xb6: case 0xb7:     // MOV reg,imm
		generate_store_reg(block, 0, op & 7, desc->imm & 0xff);
		cycles(CYCLES_MOV_IMM_REG);
		break;

	case 0xb8: case 0xb9: case 0xba: case 0xbb: case 0xbc: case 0xbd: case 0xbe: case 0xbf:
		generate_store_reg(block, vsize, op & 7, desc->imm);
		cycles(CYCLES_MOV_IMM_REG);
		break;

	case 0xc0: case 0xc1: case 0xd0: case 0xd1:                                                 // SHL, SHR, SAR
		generate_shift(block, compiler, desc, size);
		break;

	case 0xc2: case 0xc3:                                                                       // RET
		generate_stack_top(block, compiler, vsize);
		UML_MOV(block, I3, I0);                                                             // mov     i3,i0
		generate_stack_adjust(block, compiler, 1 << vsize);
		if (op == 0xc2)
		{
			// goes by operand size here, like in the interpreter
			UML_ADD(block, I0, drc_reg(ESP), int16_t(desc->imm));                           // add     i0,esp,imm
			generate_store_reg(block, vsize, ESP, I0);
		}
		cycles((op == 0xc2) ? CYCLES_RET_IMM : CYCLES_RET);
		generate_jump_dynamic(block, compiler, I3);
		break;

	case 0xc6: case 0xc7:                                                                       // MOV rm,imm
		if (desc->memory)
		{
			generate_ea(block, desc);
			generate_translate(block, compiler, size, desc->segment, true);
			UML_MOV(block, I1, desc->imm);                                                  // mov     i1,imm
			generate_write(block, compiler, size);
		}
		else
		{
			generate_store_reg(block, size, desc->rm(), size ? desc->imm : (desc->imm & 0xff));
		}
		cycles_rm(CYCLES_MOV_IMM_REG, CYCLES_MOV_IMM_MEM);
		break;

	case 0xc9:                                                                                  // LEAVE
		generate_load_reg(block, I0, vsize, EBP);
		generate_translate(block, compiler, vsize, SS, false);
		generate_read(block, compiler, vsize);
		UML_ADD(block, I1, drc_reg(EBP), 1 << vsize);                                       // add     i1,ebp,size
		generate_store_reg(block, vsize, ESP, I1);
		generate_store_reg(block, vsize, EBP, I0);
		cycles(CYCLES_LEAVE);
		break;

	case 0xe2: case 0xe3:                                                                       // LOOP, JCXZ
		{
			const bool loop = op == 0xe2;
			const code_label skip = compiler.labelnum++;
			generate_check_wrap(block, compiler, desc);
			if (loop)
			{
				UML_SUB(block, I0, drc_reg(ECX), 1);                                        // sub     i0,ecx,1
				generate_store_reg(block, desc->address32 ? 2 : 1, ECX, I0);
			}
			UML_TEST(block, drc_reg(ECX), desc->address32 ? 0xffffffff : 0xffff);           // test    ecx,mask
			UML_JMPc(block, loop ? COND_Z : COND_NZ, skip);                                 // jz/jnz  skip
			compiler_state taken = compiler;
			taken.cycles += drc_cycles(loop ? CYCLES_LOOP : CYCLES_JCXZ);
			generate_update_cycles(block, taken, desc->target);
			generate_jump(block, taken, desc->target);
			UML_LABEL(block, skip);                                                         // skip:
			cycles(loop ? CYCLES_LOOP : CYCLES_JCXZ_NOBRANCH);
		}
		break;

	case 0xe8:                                                                                  // CALL
		generate_check_wrap(block, compiler, desc);
		generate_eip(block, compiler, I4, next);
		generate_push(block, compiler, vsize, I4);
		cycles(CYCLES_CALL);
		generate_update_cycles(block, compiler, desc->target);
		generate_jump(block, compiler, desc->target);
		break;

	case 0xe9: case 0xeb:                                                                       // JMP
		if (op == 0xe9)
			generate_check_wrap(block, compiler, desc);
		cycles((op == 0xe9) ? CYCLES_JMP : CYCLES_JMP_SHORT);
		generate_update_cycles(block, compiler, desc->target);
		generate_jump(block, compiler, desc->target);
		break;

	case 0xf6: case 0xf7:                                                                       // TEST, NOT, NEG
		if (desc->reg() == 0)
		{
			generate_alu(block, compiler, desc, ALU_TEST, size, desc->imm);
			cycles_rm(CYCLES_TEST_IMM_REG, CYCLES_TEST_IMM_MEM);
		}
		else
		{
			generate_unary(block, compiler, desc, size);
		}
		break;

	case 0xf8: case 0xf9:                                                                       // CLC, STC
		generate_sync_flags(block, compiler);
		UML_STORE(block, &m_CF, 0, op & 1, SIZE_BYTE, SCALE_x1);                            // store   CF,x
		cycles((op & 1) ? CYCLES_STC : CYCLES_CLC);
		break;

	case 0xfc: case 0xfd:                                                                       // CLD, STD
		UML_STORE(block, &m_DF, 0, op & 1, SIZE_BYTE, SCALE_x1);                            // store   DF,x
		cycles((op & 1) ? CYCLES_STD : CYCLES_CLD);
		break;

	case 0xfe: case 0xff:
		switch (desc->reg())
		{
		case 0: case 1:                                                                         // INC, DEC
			generate_incdec(block, compiler, desc, desc->reg() == 1, size, desc->rm());
			if (desc->reg() == 1)
				cycles_rm(CYCLES_DEC_REG, CYCLES_DEC_MEM);
			else
				cycles_rm(CYCLES_INC_REG, CYCLES_INC_MEM);
			break;

		case 2: case 4:                                                                         // CALL, JMP
			generate_load_rm(block, compiler, desc, I3, vsize);
			if (desc->reg() == 2)
			{
				generate_eip(block, compiler, I4, next);
				generate_push(block, compiler, vsize, I4);
				cycles_rm(CYCLES_CALL_REG, CYCLES_CALL_MEM);
			}
			else
			{
				cycles_rm(CYCLES_JMP_REG, CYCLES_JMP_MEM);
			}
			generate_jump_dynamic(block, compiler, I3);
			break;

		case 6:                                                                                 // PUSH
			generate_load_rm(block, compiler, desc, I3, vsize);
			generate_push(block, compiler, vsize, I3);
			cycles(CYCLES_PUSH_RM);
			break;
		}
		break;

	default:
		fatalerror("%s: no generator for opcode %02X at %08X\n", tag(), op, desc->pc);
	}
}


void i386_device::generate_opcode_0f(drcuml_block &block, compiler_state &compiler, const opcode_desc *desc)
{
	const uint8_t op = desc->opcode & 0xff;
	const int vsize = desc->operand32 ? 2 : 1;
	const auto cycles = [this, &compiler] (int x) { compiler.cycles += drc_cycles(x); };
	const auto cycles_rm = [&cycles, desc] (int reg, int memory) { cycles(desc->memory ? memory : reg); };

	switch (op & 0xf0)
	{
	case 0x40:                                                                                  // CMOVcc
		{
			// like in the interpreter, there is no access if the condition is false, but the segment is checked
			const code_label skip = compiler.labelnum++;
			if (desc->memory)
			{
				generate_ea(block, desc);
				generate_translate(block, compiler, vsize, desc->segment, false);
				UML_MOV(block, I3, I0);                                                     // mov     i3,i0
			}
			const condition_t condition = generate_condition(block, compiler, (op & 0xf) ^ 1);
			UML_JMPc(block, condition, skip);                                               // jncc    skip
			if (desc->memory)
			{
				UML_MOV(block, I0, I3);                                                     // mov     i0,i3
				generate_read(block, compiler, vsize);
			}
			else
			{
				generate_load_reg(block, I0, vsize, desc->rm());
			}
			generate_store_reg(block, vsize, desc->reg(), I0);
			UML_LABEL(block, skip);                                                         // skip:
			cycles(1);
		}
		return;

	case 0x80:                                                                                  // Jcc
		{
			const code_label skip = compiler.labelnum++;
			const condition_t condition = generate_condition(block, compiler, (op & 0xf) ^ 1);
			UML_JMPc(block, condition, skip);                                               // jncc    skip
			generate_check_wrap(block, compiler, desc);
			compiler_state taken = compiler;
			taken.cycles += drc_cycles(CYCLES_JCC_FULL_DISP);
			generate_update_cycles(block, taken, desc->target);
			generate_jump(block, taken, desc->target);
			UML_LABEL(block, skip);                                                         // skip:
			cycles(CYCLES_JCC_FULL_DISP_NOBRANCH);
		}
		return;

	case 0x90:                                                                                  // SETcc
		{
			const condition_t condition = generate_condition(block, compiler, op & 0xf);
			UML_SETc(block, condition, I3);                                                 // setcc   i3
			if (desc->memory)
			{
				generate_ea(block, desc);
				generate_translate(block, compiler, 0, desc->segment, true);
				UML_MOV(block, I1, I3);                                                     // mov     i1,i3
				generate_write(block, compiler, 0);
			}
			else
			{
				generate_store_reg(block, 0, desc->rm(), I3);
			}
			cycles_rm(CYCLES_SETCC_REG, CYCLES_SETCC_MEM);
		}
		return;
	}

	switch (op)
	{
	case 0xaf:                                                                                  // IMUL reg,rm
		generate_imul(block, compiler, desc, false);
		if (vsize == 2)
			cycles(CYCLES_IMUL32_REG_REG);
		else
			cycles_rm(CYCLES_IMUL16_REG_REG, CYCLES_IMUL16_REG_MEM);
		break;

	case 0xb6: case 0xb7:                                                                       // MOVZX
		generate_load_rm(block, compiler, desc, I0, op & 1);
		generate_store_reg(block, vsize, desc->reg(), I0);
		cycles_rm(CYCLES_MOVZX_REG_REG, CYCLES_MOVZX_MEM_REG);
		break;

	case 0xbe: case 0xbf:                                                                       // MOVSX
		generate_load_rm(block, compiler, desc, I0, op & 1);
		UML_SEXT(block, I0, I0, (op & 1) ? SIZE_WORD : SIZE_BYTE);                          // sext    i0,i0,size
		generate_store_reg(block, vsize, desc->reg(), I0);
		cycles_rm(CYCLES_MOVSX_REG_REG, CYCLES_MOVSX_MEM_REG);
		break;

	default:
		fatalerror("%s: no generator for opcode 0F %02X at %08X\n", tag(), op, desc->pc);
	}
}

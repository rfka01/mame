// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    Intel 8088, cycle exact

    The bus interface unit is clocked one T-state at a time.  It runs the
    four byte prefetch queue with the 8088's rules for when a code fetch
    starts, waits or is aborted in favour of a bus cycle of the execution
    unit, and drives the bus status of each clock (T1..T4, Tw, Ti).

    The execution unit runs each instruction as the microcode does: every
    microcode line is one clock, and the clocks of jumps, returns from
    subroutines and the effective address calculation are counted where
    they fall, so bus cycles and queue reads happen on the same clock as
    on a real 8088.  Multiplication and division run the microcode loops
    bit by bit, which gives their timing and their undefined flags.

    Timing sources: the 8086 microcode disassembly by reenigne (Andrew
    Jenner) and Ken Shirriff, and the clock-by-clock traces of a real 8088
    published as SingleStepTests (Daniel Balsom), which this core is
    checked against.  MartyPC (Daniel Balsom) was used as a reference for
    the prefetch rules.

    Wait states: a device that takes cycles with adjust_icount during an
    access gets them as Tw states.  The DRAM refresh DMA of the IBM PC/XT
    is run by the core itself (refresh_w), so it steals the bus on the
    right clock.

    Not yet: other DMA, LOCK, the 8087 queue status and RQ/GT.

***************************************************************************/

#include "emu.h"
#include "i8088cx.h"


DEFINE_DEVICE_TYPE(I8088CX, i8088cx_device, "i8088cx", "Intel 8088 (cycle exact)")


namespace {

// microcode routines
enum : uint8_t
{
	R_AAA_AAS, R_AAD, R_AAM, R_ALU_ACC_IMM, R_ALU_RM, R_ALU_RM_IMM, R_CALLF_IMM, R_CALLF_RM, R_CALL_REL, R_CALL_RM,
	R_CBW, R_CMPS_SCAS, R_CWD, R_DAA_DAS, R_DIV16, R_DIV8, R_ESC, R_INCDEC_REG, R_INCDEC_RM, R_INT3, R_INTO, R_INT_IMM,
	R_IN_DX, R_IN_IMM, R_IRET, R_JCC, R_JCXZ, R_JMPF_IMM, R_JMPF_RM, R_JMP_REL, R_JMP_RM, R_LAHF, R_LDS, R_LEA, R_LES,
	R_LODS, R_LOOP, R_LOOPZ, R_MISC, R_MOVS, R_MOV_ACC_MOFS, R_MOV_MOFS_ACC, R_MOV_REG_IMM, R_MOV_RM, R_MOV_RM_IMM,
	R_MOV_SREG, R_MUL16, R_MUL8, R_NEG, R_NOT, R_OUT_DX, R_OUT_IMM, R_POPF, R_POP_REG, R_POP_RM, R_POP_SREG, R_PUSHF,
	R_PUSH_REG, R_PUSH_RM, R_PUSH_SREG, R_RET, R_RETF, R_RET_IMM, R_SAHF, R_SALC, R_SHIFT1, R_SHIFTCL, R_STOS,
	R_TEST_ACC_IMM, R_TEST_RM, R_TEST_RM_IMM, R_WAIT, R_XCHG_ACC, R_XCHG_RM, R_XLAT
};

// ALU operations
enum : uint8_t
{
	X_NONE, X_ADD, X_OR, X_ADC, X_SBB, X_AND, X_SUB, X_XOR, X_CMP,
	X_ROL, X_ROR, X_RCL, X_RCR, X_SHL, X_SHR, X_SETMO, X_SETMOC, X_SAR,
	X_INC, X_DEC, X_NOT, X_NEG, X_DAA, X_DAS, X_AAA, X_AAS,
	X_MUL, X_IMUL, X_DIV, X_IDIV
};

// operand templates
enum : uint8_t
{
	OT_NONE, OT_RM8, OT_RM16, OT_REG8, OT_REG16, OT_SREG, OT_IMM8, OT_IMM16, OT_IMM8S, OT_REL8, OT_REL16,
	OT_OFS8, OT_OFS16, OT_FAR,
	OT_R8_AL, OT_R8_CL, OT_R8_DL, OT_R8_BL, OT_R8_AH, OT_R8_CH, OT_R8_DH, OT_R8_BH,
	OT_R16_AX, OT_R16_CX, OT_R16_DX, OT_R16_BX, OT_R16_SP, OT_R16_BP, OT_R16_SI, OT_R16_DI,
	OT_R16_ES, OT_R16_CS, OT_R16_SS, OT_R16_DS
};

// resolved operands
enum : uint8_t
{
	OPR_NONE, OPR_REG8, OPR_REG16, OPR_MEM8, OPR_MEM16, OPR_IMM8, OPR_IMM8S, OPR_IMM16, OPR_REL8, OPR_REL16,
	OPR_OFS8, OPR_OFS16, OPR_FAR
};

// group decode ROM bits
constexpr uint16_t GDR_NO_LOAD_EA = 0x0002;
constexpr uint16_t GDR_NO_MODRM   = 0x0010;
constexpr uint16_t GDR_W_VALID    = 0x0800;
constexpr uint16_t GDR_FORCE_BYTE = 0x1000;

enum : uint8_t { REP_NONE, REP_REP, REP_REPNE, REP_REPE, REP_MULDIV };

constexpr uint16_t F_CF = 0x0001, F_PF = 0x0004, F_AF = 0x0010, F_ZF = 0x0040, F_SF = 0x0080;
constexpr uint16_t F_TF = 0x0100, F_IF = 0x0200, F_DF = 0x0400, F_OF = 0x0800;

bool parity(uint8_t v) { v ^= v >> 4; v ^= v >> 2; v ^= v >> 1; return !(v & 1); }

} // anonymous namespace


struct i8088cx_device::decode_entry
{
	uint8_t grp;        // 1-12: the reg field of the ModRM byte selects the entry
	uint16_t gdr;       // group decode ROM bits
	uint16_t mc;        // first microcode address
	uint8_t routine;
	uint8_t xi;
	uint8_t op1, op2;
};

// 256 opcodes, then 12 groups of 8 entries selected by the reg field
const i8088cx_device::decode_entry i8088cx_device::s_decode[352] =
{
	{  0, 0x4a00, 0x008, R_ALU_RM,      X_ADD,   OT_RM8,    OT_REG8    }, // 0x00 ADD
	{  0, 0x4a00, 0x008, R_ALU_RM,      X_ADD,   OT_RM16,   OT_REG16   }, // 0x01 ADD
	{  0, 0x4a00, 0x008, R_ALU_RM,      X_ADD,   OT_REG8,   OT_RM8     }, // 0x02 ADD
	{  0, 0x4a00, 0x008, R_ALU_RM,      X_ADD,   OT_REG16,  OT_RM16    }, // 0x03 ADD
	{  0, 0x4892, 0x018, R_ALU_ACC_IMM, X_ADD,   OT_R8_AL,  OT_IMM8    }, // 0x04 ADD
	{  0, 0x4892, 0x018, R_ALU_ACC_IMM, X_ADD,   OT_R16_AX, OT_IMM16   }, // 0x05 ADD
	{  0, 0x4032, 0x02c, R_PUSH_SREG,   X_NONE,  OT_R16_ES, OT_NONE    }, // 0x06 PUSH
	{  0, 0x4032, 0x038, R_POP_SREG,    X_NONE,  OT_R16_ES, OT_NONE    }, // 0x07 POP
	{  0, 0x4a00, 0x008, R_ALU_RM,      X_OR,    OT_RM8,    OT_REG8    }, // 0x08 OR
	{  0, 0x4a00, 0x008, R_ALU_RM,      X_OR,    OT_RM16,   OT_REG16   }, // 0x09 OR
	{  0, 0x4a00, 0x008, R_ALU_RM,      X_OR,    OT_REG8,   OT_RM8     }, // 0x0A OR
	{  0, 0x4a00, 0x008, R_ALU_RM,      X_OR,    OT_REG16,  OT_RM16    }, // 0x0B OR
	{  0, 0x4892, 0x018, R_ALU_ACC_IMM, X_OR,    OT_R8_AL,  OT_IMM8    }, // 0x0C OR
	{  0, 0x4892, 0x018, R_ALU_ACC_IMM, X_OR,    OT_R16_AX, OT_IMM16   }, // 0x0D OR
	{  0, 0x4032, 0x02c, R_PUSH_SREG,   X_NONE,  OT_R16_CS, OT_NONE    }, // 0x0E PUSH
	{  0, 0x4032, 0x038, R_POP_SREG,    X_NONE,  OT_R16_CS, OT_NONE    }, // 0x0F POP
	{  0, 0x4a00, 0x008, R_ALU_RM,      X_ADC,   OT_RM8,    OT_REG8    }, // 0x10 ADC
	{  0, 0x4a00, 0x008, R_ALU_RM,      X_ADC,   OT_RM16,   OT_REG16   }, // 0x11 ADC
	{  0, 0x4a00, 0x008, R_ALU_RM,      X_ADC,   OT_REG8,   OT_RM8     }, // 0x12 ADC
	{  0, 0x4a00, 0x008, R_ALU_RM,      X_ADC,   OT_REG16,  OT_RM16    }, // 0x13 ADC
	{  0, 0x4892, 0x018, R_ALU_ACC_IMM, X_ADC,   OT_R8_AL,  OT_IMM8    }, // 0x14 ADC
	{  0, 0x4892, 0x018, R_ALU_ACC_IMM, X_ADC,   OT_R16_AX, OT_IMM16   }, // 0x15 ADC
	{  0, 0x4032, 0x02c, R_PUSH_SREG,   X_NONE,  OT_R16_SS, OT_NONE    }, // 0x16 PUSH
	{  0, 0x4032, 0x038, R_POP_SREG,    X_NONE,  OT_R16_SS, OT_NONE    }, // 0x17 POP
	{  0, 0x4a00, 0x008, R_ALU_RM,      X_SBB,   OT_RM8,    OT_REG8    }, // 0x18 SBB
	{  0, 0x4a00, 0x008, R_ALU_RM,      X_SBB,   OT_RM16,   OT_REG16   }, // 0x19 SBB
	{  0, 0x4a00, 0x008, R_ALU_RM,      X_SBB,   OT_REG8,   OT_RM8     }, // 0x1A SBB
	{  0, 0x4a00, 0x008, R_ALU_RM,      X_SBB,   OT_REG16,  OT_RM16    }, // 0x1B SBB
	{  0, 0x4892, 0x018, R_ALU_ACC_IMM, X_SBB,   OT_R8_AL,  OT_IMM8    }, // 0x1C SBB
	{  0, 0x4892, 0x018, R_ALU_ACC_IMM, X_SBB,   OT_R16_AX, OT_IMM16   }, // 0x1D SBB
	{  0, 0x4032, 0x02c, R_PUSH_SREG,   X_NONE,  OT_R16_DS, OT_NONE    }, // 0x1E PUSH
	{  0, 0x4032, 0x038, R_POP_SREG,    X_NONE,  OT_R16_DS, OT_NONE    }, // 0x1F POP
	{  0, 0x4a00, 0x008, R_ALU_RM,      X_AND,   OT_RM8,    OT_REG8    }, // 0x20 AND
	{  0, 0x4a00, 0x008, R_ALU_RM,      X_AND,   OT_RM16,   OT_REG16   }, // 0x21 AND
	{  0, 0x4a00, 0x008, R_ALU_RM,      X_AND,   OT_REG8,   OT_RM8     }, // 0x22 AND
	{  0, 0x4a00, 0x008, R_ALU_RM,      X_AND,   OT_REG16,  OT_RM16    }, // 0x23 AND
	{  0, 0x4892, 0x018, R_ALU_ACC_IMM, X_AND,   OT_R8_AL,  OT_IMM8    }, // 0x24 AND
	{  0, 0x4892, 0x018, R_ALU_ACC_IMM, X_AND,   OT_R16_AX, OT_IMM16   }, // 0x25 AND
	{  0, 0x443a, 0x1ff, R_MISC,        X_NONE,  OT_NONE,   OT_NONE    }, // 0x26 Prefix
	{  0, 0x5032, 0x144, R_DAA_DAS,     X_DAA,   OT_NONE,   OT_NONE    }, // 0x27 DAA
	{  0, 0x4a00, 0x008, R_ALU_RM,      X_SUB,   OT_RM8,    OT_REG8    }, // 0x28 SUB
	{  0, 0x4a00, 0x008, R_ALU_RM,      X_SUB,   OT_RM16,   OT_REG16   }, // 0x29 SUB
	{  0, 0x4a00, 0x008, R_ALU_RM,      X_SUB,   OT_REG8,   OT_RM8     }, // 0x2A SUB
	{  0, 0x4a00, 0x008, R_ALU_RM,      X_SUB,   OT_REG16,  OT_RM16    }, // 0x2B SUB
	{  0, 0x4892, 0x018, R_ALU_ACC_IMM, X_SUB,   OT_R8_AL,  OT_IMM8    }, // 0x2C SUB
	{  0, 0x4892, 0x018, R_ALU_ACC_IMM, X_SUB,   OT_R16_AX, OT_IMM16   }, // 0x2D SUB
	{  0, 0x443a, 0x1ff, R_MISC,        X_NONE,  OT_NONE,   OT_NONE    }, // 0x2E Prefix
	{  0, 0x5032, 0x144, R_DAA_DAS,     X_DAS,   OT_NONE,   OT_NONE    }, // 0x2F DAS
	{  0, 0x4a00, 0x008, R_ALU_RM,      X_XOR,   OT_RM8,    OT_REG8    }, // 0x30 XOR
	{  0, 0x4a00, 0x008, R_ALU_RM,      X_XOR,   OT_RM16,   OT_REG16   }, // 0x31 XOR
	{  0, 0x4a00, 0x008, R_ALU_RM,      X_XOR,   OT_REG8,   OT_RM8     }, // 0x32 XOR
	{  0, 0x4a00, 0x008, R_ALU_RM,      X_XOR,   OT_REG16,  OT_RM16    }, // 0x33 XOR
	{  0, 0x4892, 0x018, R_ALU_ACC_IMM, X_XOR,   OT_R8_AL,  OT_IMM8    }, // 0x34 XOR
	{  0, 0x4892, 0x018, R_ALU_ACC_IMM, X_XOR,   OT_R16_AX, OT_IMM16   }, // 0x35 XOR
	{  0, 0x443a, 0x1ff, R_MISC,        X_NONE,  OT_NONE,   OT_NONE    }, // 0x36 Prefix
	{  0, 0x5032, 0x148, R_AAA_AAS,     X_AAA,   OT_NONE,   OT_NONE    }, // 0x37 AAA
	{  0, 0x4a00, 0x008, R_ALU_RM,      X_CMP,   OT_RM8,    OT_REG8    }, // 0x38 CMP
	{  0, 0x4a00, 0x008, R_ALU_RM,      X_CMP,   OT_RM16,   OT_REG16   }, // 0x39 CMP
	{  0, 0x4a00, 0x008, R_ALU_RM,      X_CMP,   OT_REG8,   OT_RM8     }, // 0x3A CMP
	{  0, 0x4a00, 0x008, R_ALU_RM,      X_CMP,   OT_REG16,  OT_RM16    }, // 0x3B CMP
	{  0, 0x4892, 0x018, R_ALU_ACC_IMM, X_CMP,   OT_R8_AL,  OT_IMM8    }, // 0x3C CMP
	{  0, 0x4892, 0x018, R_ALU_ACC_IMM, X_CMP,   OT_R16_AX, OT_IMM16   }, // 0x3D CMP
	{  0, 0x443a, 0x1ff, R_MISC,        X_NONE,  OT_NONE,   OT_NONE    }, // 0x3E Prefix
	{  0, 0x5032, 0x148, R_AAA_AAS,     X_AAS,   OT_NONE,   OT_NONE    }, // 0x3F AAS
	{  0, 0x0032, 0x17c, R_INCDEC_REG,  X_INC,   OT_R16_AX, OT_NONE    }, // 0x40 INC
	{  0, 0x0032, 0x17c, R_INCDEC_REG,  X_INC,   OT_R16_CX, OT_NONE    }, // 0x41 INC
	{  0, 0x0032, 0x17c, R_INCDEC_REG,  X_INC,   OT_R16_DX, OT_NONE    }, // 0x42 INC
	{  0, 0x0032, 0x17c, R_INCDEC_REG,  X_INC,   OT_R16_BX, OT_NONE    }, // 0x43 INC
	{  0, 0x0032, 0x17c, R_INCDEC_REG,  X_INC,   OT_R16_SP, OT_NONE    }, // 0x44 INC
	{  0, 0x0032, 0x17c, R_INCDEC_REG,  X_INC,   OT_R16_BP, OT_NONE    }, // 0x45 INC
	{  0, 0x0032, 0x17c, R_INCDEC_REG,  X_INC,   OT_R16_SI, OT_NONE    }, // 0x46 INC
	{  0, 0x0032, 0x17c, R_INCDEC_REG,  X_INC,   OT_R16_DI, OT_NONE    }, // 0x47 INC
	{  0, 0x0032, 0x17c, R_INCDEC_REG,  X_DEC,   OT_R16_AX, OT_NONE    }, // 0x48 DEC
	{  0, 0x0032, 0x17c, R_INCDEC_REG,  X_DEC,   OT_R16_CX, OT_NONE    }, // 0x49 DEC
	{  0, 0x0032, 0x17c, R_INCDEC_REG,  X_DEC,   OT_R16_DX, OT_NONE    }, // 0x4A DEC
	{  0, 0x0032, 0x17c, R_INCDEC_REG,  X_DEC,   OT_R16_BX, OT_NONE    }, // 0x4B DEC
	{  0, 0x0032, 0x17c, R_INCDEC_REG,  X_DEC,   OT_R16_SP, OT_NONE    }, // 0x4C DEC
	{  0, 0x0032, 0x17c, R_INCDEC_REG,  X_DEC,   OT_R16_BP, OT_NONE    }, // 0x4D DEC
	{  0, 0x0032, 0x17c, R_INCDEC_REG,  X_DEC,   OT_R16_SI, OT_NONE    }, // 0x4E DEC
	{  0, 0x0032, 0x17c, R_INCDEC_REG,  X_DEC,   OT_R16_DI, OT_NONE    }, // 0x4F DEC
	{  0, 0x0032, 0x028, R_PUSH_REG,    X_NONE,  OT_R16_AX, OT_NONE    }, // 0x50 PUSH
	{  0, 0x0032, 0x028, R_PUSH_REG,    X_NONE,  OT_R16_CX, OT_NONE    }, // 0x51 PUSH
	{  0, 0x0032, 0x028, R_PUSH_REG,    X_NONE,  OT_R16_DX, OT_NONE    }, // 0x52 PUSH
	{  0, 0x0032, 0x028, R_PUSH_REG,    X_NONE,  OT_R16_BX, OT_NONE    }, // 0x53 PUSH
	{  0, 0x0032, 0x028, R_PUSH_REG,    X_NONE,  OT_R16_SP, OT_NONE    }, // 0x54 PUSH
	{  0, 0x0032, 0x028, R_PUSH_REG,    X_NONE,  OT_R16_BP, OT_NONE    }, // 0x55 PUSH
	{  0, 0x0032, 0x028, R_PUSH_REG,    X_NONE,  OT_R16_SI, OT_NONE    }, // 0x56 PUSH
	{  0, 0x0032, 0x028, R_PUSH_REG,    X_NONE,  OT_R16_DI, OT_NONE    }, // 0x57 PUSH
	{  0, 0x0032, 0x034, R_POP_REG,     X_NONE,  OT_R16_AX, OT_NONE    }, // 0x58 POP
	{  0, 0x0032, 0x034, R_POP_REG,     X_NONE,  OT_R16_CX, OT_NONE    }, // 0x59 POP
	{  0, 0x0032, 0x034, R_POP_REG,     X_NONE,  OT_R16_DX, OT_NONE    }, // 0x5A POP
	{  0, 0x0032, 0x034, R_POP_REG,     X_NONE,  OT_R16_BX, OT_NONE    }, // 0x5B POP
	{  0, 0x0032, 0x034, R_POP_REG,     X_NONE,  OT_R16_SP, OT_NONE    }, // 0x5C POP
	{  0, 0x0032, 0x034, R_POP_REG,     X_NONE,  OT_R16_BP, OT_NONE    }, // 0x5D POP
	{  0, 0x0032, 0x034, R_POP_REG,     X_NONE,  OT_R16_SI, OT_NONE    }, // 0x5E POP
	{  0, 0x0032, 0x034, R_POP_REG,     X_NONE,  OT_R16_DI, OT_NONE    }, // 0x5F POP
	{  0, 0x0032, 0x0e8, R_JCC,         X_NONE,  OT_REL8,   OT_NONE    }, // 0x60 JO
	{  0, 0x0032, 0x0e8, R_JCC,         X_NONE,  OT_REL8,   OT_NONE    }, // 0x61 JNO
	{  0, 0x0032, 0x0e8, R_JCC,         X_NONE,  OT_REL8,   OT_NONE    }, // 0x62 JB
	{  0, 0x0032, 0x0e8, R_JCC,         X_NONE,  OT_REL8,   OT_NONE    }, // 0x63 JNB
	{  0, 0x0032, 0x0e8, R_JCC,         X_NONE,  OT_REL8,   OT_NONE    }, // 0x64 JZ
	{  0, 0x0032, 0x0e8, R_JCC,         X_NONE,  OT_REL8,   OT_NONE    }, // 0x65 JNZ
	{  0, 0x0032, 0x0e8, R_JCC,         X_NONE,  OT_REL8,   OT_NONE    }, // 0x66 JBE
	{  0, 0x0032, 0x0e8, R_JCC,         X_NONE,  OT_REL8,   OT_NONE    }, // 0x67 JNBE
	{  0, 0x0032, 0x0e8, R_JCC,         X_NONE,  OT_REL8,   OT_NONE    }, // 0x68 JS
	{  0, 0x0032, 0x0e8, R_JCC,         X_NONE,  OT_REL8,   OT_NONE    }, // 0x69 JNS
	{  0, 0x0032, 0x0e8, R_JCC,         X_NONE,  OT_REL8,   OT_NONE    }, // 0x6A JP
	{  0, 0x0032, 0x0e8, R_JCC,         X_NONE,  OT_REL8,   OT_NONE    }, // 0x6B JNP
	{  0, 0x0032, 0x0e8, R_JCC,         X_NONE,  OT_REL8,   OT_NONE    }, // 0x6C JL
	{  0, 0x0032, 0x0e8, R_JCC,         X_NONE,  OT_REL8,   OT_NONE    }, // 0x6D JNL
	{  0, 0x0032, 0x0e8, R_JCC,         X_NONE,  OT_REL8,   OT_NONE    }, // 0x6E JLE
	{  0, 0x0032, 0x0e8, R_JCC,         X_NONE,  OT_REL8,   OT_NONE    }, // 0x6F JNLE
	{  0, 0x0032, 0x0e8, R_JCC,         X_NONE,  OT_REL8,   OT_NONE    }, // 0x70 JO
	{  0, 0x0032, 0x0e8, R_JCC,         X_NONE,  OT_REL8,   OT_NONE    }, // 0x71 JNO
	{  0, 0x0032, 0x0e8, R_JCC,         X_NONE,  OT_REL8,   OT_NONE    }, // 0x72 JB
	{  0, 0x0032, 0x0e8, R_JCC,         X_NONE,  OT_REL8,   OT_NONE    }, // 0x73 JNB
	{  0, 0x0032, 0x0e8, R_JCC,         X_NONE,  OT_REL8,   OT_NONE    }, // 0x74 JZ
	{  0, 0x0032, 0x0e8, R_JCC,         X_NONE,  OT_REL8,   OT_NONE    }, // 0x75 JNZ
	{  0, 0x0032, 0x0e8, R_JCC,         X_NONE,  OT_REL8,   OT_NONE    }, // 0x76 JBE
	{  0, 0x0032, 0x0e8, R_JCC,         X_NONE,  OT_REL8,   OT_NONE    }, // 0x77 JNBE
	{  0, 0x0032, 0x0e8, R_JCC,         X_NONE,  OT_REL8,   OT_NONE    }, // 0x78 JS
	{  0, 0x0032, 0x0e8, R_JCC,         X_NONE,  OT_REL8,   OT_NONE    }, // 0x79 JNS
	{  0, 0x0032, 0x0e8, R_JCC,         X_NONE,  OT_REL8,   OT_NONE    }, // 0x7A JP
	{  0, 0x0032, 0x0e8, R_JCC,         X_NONE,  OT_REL8,   OT_NONE    }, // 0x7B JNP
	{  0, 0x0032, 0x0e8, R_JCC,         X_NONE,  OT_REL8,   OT_NONE    }, // 0x7C JL
	{  0, 0x0032, 0x0e8, R_JCC,         X_NONE,  OT_REL8,   OT_NONE    }, // 0x7D JNL
	{  0, 0x0032, 0x0e8, R_JCC,         X_NONE,  OT_REL8,   OT_NONE    }, // 0x7E JLE
	{  0, 0x0032, 0x0e8, R_JCC,         X_NONE,  OT_REL8,   OT_NONE    }, // 0x7F JNLE
	{  1, 0x6800, 0x00c, R_ALU_RM_IMM,  X_ADD,   OT_NONE,   OT_NONE    }, // 0x80 Group
	{  2, 0x6800, 0x00c, R_ALU_RM_IMM,  X_CMP,   OT_NONE,   OT_NONE    }, // 0x81 Group
	{  3, 0x6800, 0x00c, R_ALU_RM_IMM,  X_ADD,   OT_NONE,   OT_NONE    }, // 0x82 Group
	{  4, 0x6800, 0x00c, R_ALU_RM_IMM,  X_CMP,   OT_NONE,   OT_NONE    }, // 0x83 Group
	{  0, 0x6800, 0x094, R_TEST_RM,     X_NONE,  OT_RM8,    OT_REG8    }, // 0x84 TEST
	{  0, 0x6800, 0x094, R_TEST_RM,     X_NONE,  OT_RM16,   OT_REG16   }, // 0x85 TEST
	{  0, 0x6800, 0x0a4, R_XCHG_RM,     X_NONE,  OT_REG8,   OT_RM8     }, // 0x86 XCHG
	{  0, 0x6800, 0x0a4, R_XCHG_RM,     X_NONE,  OT_REG16,  OT_RM16    }, // 0x87 XCHG
	{  0, 0x4a22, 0x000, R_MOV_RM,      X_NONE,  OT_RM8,    OT_REG8    }, // 0x88 MOV
	{  0, 0x4a22, 0x000, R_MOV_RM,      X_NONE,  OT_RM16,   OT_REG16   }, // 0x89 MOV
	{  0, 0x4a20, 0x000, R_MOV_RM,      X_NONE,  OT_REG8,   OT_RM8     }, // 0x8A MOV
	{  0, 0x4a20, 0x000, R_MOV_RM,      X_NONE,  OT_REG16,  OT_RM16    }, // 0x8B MOV
	{  0, 0x4322, 0x0ec, R_MOV_SREG,    X_NONE,  OT_RM16,   OT_SREG    }, // 0x8C MOV
	{  0, 0x4022, 0x004, R_LEA,         X_NONE,  OT_REG16,  OT_RM16    }, // 0x8D LEA
	{  0, 0x4320, 0x0ec, R_MOV_SREG,    X_NONE,  OT_SREG,   OT_RM16    }, // 0x8E MOV
	{  0, 0x4022, 0x040, R_POP_RM,      X_NONE,  OT_RM16,   OT_NONE    }, // 0x8F POP
	{  0, 0x4032, 0x084, R_XCHG_ACC,    X_NONE,  OT_R16_AX, OT_R16_AX  }, // 0x90 NOP
	{  0, 0x4032, 0x084, R_XCHG_ACC,    X_NONE,  OT_R16_CX, OT_R16_AX  }, // 0x91 XCHG
	{  0, 0x4032, 0x084, R_XCHG_ACC,    X_NONE,  OT_R16_DX, OT_R16_AX  }, // 0x92 XCHG
	{  0, 0x4032, 0x084, R_XCHG_ACC,    X_NONE,  OT_R16_BX, OT_R16_AX  }, // 0x93 XCHG
	{  0, 0x4032, 0x084, R_XCHG_ACC,    X_NONE,  OT_R16_SP, OT_R16_AX  }, // 0x94 XCHG
	{  0, 0x4032, 0x084, R_XCHG_ACC,    X_NONE,  OT_R16_BP, OT_R16_AX  }, // 0x95 XCHG
	{  0, 0x4032, 0x084, R_XCHG_ACC,    X_NONE,  OT_R16_SI, OT_R16_AX  }, // 0x96 XCHG
	{  0, 0x4032, 0x084, R_XCHG_ACC,    X_NONE,  OT_R16_DI, OT_R16_AX  }, // 0x97 XCHG
	{  0, 0x4032, 0x054, R_CBW,         X_NONE,  OT_NONE,   OT_NONE    }, // 0x98 CBW
	{  0, 0x4032, 0x058, R_CWD,         X_NONE,  OT_NONE,   OT_NONE    }, // 0x99 CWD
	{  0, 0x4032, 0x070, R_CALLF_IMM,   X_NONE,  OT_FAR,    OT_NONE    }, // 0x9A CALLF
	{  0, 0x4032, 0x0f8, R_WAIT,        X_NONE,  OT_NONE,   OT_NONE    }, // 0x9B WAIT
	{  0, 0x4032, 0x030, R_PUSHF,       X_NONE,  OT_NONE,   OT_NONE    }, // 0x9C PUSHF
	{  0, 0x4032, 0x03c, R_POPF,        X_NONE,  OT_NONE,   OT_NONE    }, // 0x9D POPF
	{  0, 0x4032, 0x100, R_SAHF,        X_NONE,  OT_NONE,   OT_NONE    }, // 0x9E SAHF
	{  0, 0x4032, 0x104, R_LAHF,        X_NONE,  OT_NONE,   OT_NONE    }, // 0x9F LAHF
	{  0, 0x48b2, 0x060, R_MOV_ACC_MOFS, X_NONE,  OT_R8_AL,  OT_OFS8    }, // 0xA0 MOV
	{  0, 0x48b2, 0x060, R_MOV_ACC_MOFS, X_NONE,  OT_R16_AX, OT_OFS16   }, // 0xA1 MOV
	{  0, 0x48b2, 0x064, R_MOV_MOFS_ACC, X_NONE,  OT_OFS8,   OT_R8_AL   }, // 0xA2 MOV
	{  0, 0x48b2, 0x064, R_MOV_MOFS_ACC, X_NONE,  OT_OFS16,  OT_R16_AX  }, // 0xA3 MOV
	{  0, 0x48b2, 0x12c, R_MOVS,        X_NONE,  OT_NONE,   OT_NONE    }, // 0xA4 MOVSB
	{  0, 0x48b2, 0x12c, R_MOVS,        X_NONE,  OT_NONE,   OT_NONE    }, // 0xA5 MOVSW
	{  0, 0x48b2, 0x120, R_CMPS_SCAS,   X_NONE,  OT_NONE,   OT_NONE    }, // 0xA6 CMPSB
	{  0, 0x48b2, 0x120, R_CMPS_SCAS,   X_NONE,  OT_NONE,   OT_NONE    }, // 0xA7 CMPSW
	{  0, 0x48b2, 0x09c, R_TEST_ACC_IMM, X_NONE,  OT_R8_AL,  OT_IMM8    }, // 0xA8 TEST
	{  0, 0x48b2, 0x09c, R_TEST_ACC_IMM, X_NONE,  OT_R16_AX, OT_IMM16   }, // 0xA9 TEST
	{  0, 0x48b2, 0x11c, R_STOS,        X_NONE,  OT_NONE,   OT_NONE    }, // 0xAA STOSB
	{  0, 0x48b2, 0x11c, R_STOS,        X_NONE,  OT_NONE,   OT_NONE    }, // 0xAB STOSW
	{  0, 0x48b2, 0x12c, R_LODS,        X_NONE,  OT_NONE,   OT_NONE    }, // 0xAC LODSB
	{  0, 0x48b2, 0x12c, R_LODS,        X_NONE,  OT_NONE,   OT_NONE    }, // 0xAD LODSW
	{  0, 0x48b2, 0x120, R_CMPS_SCAS,   X_NONE,  OT_NONE,   OT_NONE    }, // 0xAE SCASB
	{  0, 0x48b2, 0x120, R_CMPS_SCAS,   X_NONE,  OT_NONE,   OT_NONE    }, // 0xAF SCASW
	{  0, 0x4032, 0x01c, R_MOV_REG_IMM, X_NONE,  OT_R8_AL,  OT_IMM8    }, // 0xB0 MOV
	{  0, 0x4032, 0x01c, R_MOV_REG_IMM, X_NONE,  OT_R8_CL,  OT_IMM8    }, // 0xB1 MOV
	{  0, 0x4032, 0x01c, R_MOV_REG_IMM, X_NONE,  OT_R8_DL,  OT_IMM8    }, // 0xB2 MOV
	{  0, 0x4032, 0x01c, R_MOV_REG_IMM, X_NONE,  OT_R8_BL,  OT_IMM8    }, // 0xB3 MOV
	{  0, 0x4032, 0x01c, R_MOV_REG_IMM, X_NONE,  OT_R8_AH,  OT_IMM8    }, // 0xB4 MOV
	{  0, 0x4032, 0x01c, R_MOV_REG_IMM, X_NONE,  OT_R8_CH,  OT_IMM8    }, // 0xB5 MOV
	{  0, 0x4032, 0x01c, R_MOV_REG_IMM, X_NONE,  OT_R8_DH,  OT_IMM8    }, // 0xB6 MOV
	{  0, 0x4032, 0x01c, R_MOV_REG_IMM, X_NONE,  OT_R8_BH,  OT_IMM8    }, // 0xB7 MOV
	{  0, 0x4032, 0x01c, R_MOV_REG_IMM, X_NONE,  OT_R16_AX, OT_IMM16   }, // 0xB8 MOV
	{  0, 0x4032, 0x01c, R_MOV_REG_IMM, X_NONE,  OT_R16_CX, OT_IMM16   }, // 0xB9 MOV
	{  0, 0x4032, 0x01c, R_MOV_REG_IMM, X_NONE,  OT_R16_DX, OT_IMM16   }, // 0xBA MOV
	{  0, 0x4032, 0x01c, R_MOV_REG_IMM, X_NONE,  OT_R16_BX, OT_IMM16   }, // 0xBB MOV
	{  0, 0x4032, 0x01c, R_MOV_REG_IMM, X_NONE,  OT_R16_SP, OT_IMM16   }, // 0xBC MOV
	{  0, 0x4032, 0x01c, R_MOV_REG_IMM, X_NONE,  OT_R16_BP, OT_IMM16   }, // 0xBD MOV
	{  0, 0x4032, 0x01c, R_MOV_REG_IMM, X_NONE,  OT_R16_SI, OT_IMM16   }, // 0xBE MOV
	{  0, 0x4032, 0x01c, R_MOV_REG_IMM, X_NONE,  OT_R16_DI, OT_IMM16   }, // 0xBF MOV
	{  0, 0x4030, 0x0cc, R_RET_IMM,     X_NONE,  OT_IMM16,  OT_NONE    }, // 0xC0 RETN
	{  0, 0x4030, 0x0bc, R_RET,         X_NONE,  OT_NONE,   OT_NONE    }, // 0xC1 RETN
	{  0, 0x4030, 0x0cc, R_RET_IMM,     X_NONE,  OT_IMM16,  OT_NONE    }, // 0xC2 RETN
	{  0, 0x4030, 0x0bc, R_RET,         X_NONE,  OT_NONE,   OT_NONE    }, // 0xC3 RETN
	{  0, 0x4020, 0x0f0, R_LES,         X_NONE,  OT_REG16,  OT_RM16    }, // 0xC4 LES
	{  0, 0x4020, 0x0f4, R_LDS,         X_NONE,  OT_REG16,  OT_RM16    }, // 0xC5 LDS
	{  0, 0x4822, 0x014, R_MOV_RM_IMM,  X_NONE,  OT_RM8,    OT_IMM8    }, // 0xC6 MOV
	{  0, 0x4822, 0x014, R_MOV_RM_IMM,  X_NONE,  OT_RM16,   OT_IMM16   }, // 0xC7 MOV
	{  0, 0x4030, 0x0cc, R_RET_IMM,     X_NONE,  OT_IMM16,  OT_NONE    }, // 0xC8 RETF
	{  0, 0x4030, 0x0c0, R_RETF,        X_NONE,  OT_NONE,   OT_NONE    }, // 0xC9 RETF
	{  0, 0x4030, 0x0cc, R_RET_IMM,     X_NONE,  OT_IMM16,  OT_NONE    }, // 0xCA RETF
	{  0, 0x4030, 0x0c0, R_RETF,        X_NONE,  OT_NONE,   OT_NONE    }, // 0xCB RETF
	{  0, 0x4030, 0x1b0, R_INT3,        X_NONE,  OT_NONE,   OT_NONE    }, // 0xCC INT3
	{  0, 0x4030, 0x1a8, R_INT_IMM,     X_NONE,  OT_IMM8,   OT_NONE    }, // 0xCD INT
	{  0, 0x4030, 0x1ac, R_INTO,        X_NONE,  OT_NONE,   OT_NONE    }, // 0xCE INTO
	{  0, 0x4030, 0x0c8, R_IRET,        X_NONE,  OT_NONE,   OT_NONE    }, // 0xCF IRET
	{  5, 0x4800, 0x088, R_SHIFT1,      X_ROL,   OT_NONE,   OT_NONE    }, // 0xD0 Group
	{  6, 0x4800, 0x088, R_SHIFT1,      X_SAR,   OT_NONE,   OT_NONE    }, // 0xD1 Group
	{  7, 0x4800, 0x08c, R_SHIFTCL,     X_ROL,   OT_NONE,   OT_NONE    }, // 0xD2 Group
	{  8, 0x4800, 0x08c, R_SHIFTCL,     X_SAR,   OT_NONE,   OT_NONE    }, // 0xD3 Group
	{  0, 0x5030, 0x174, R_AAM,         X_NONE,  OT_IMM8,   OT_NONE    }, // 0xD4 AAM
	{  0, 0x5030, 0x170, R_AAD,         X_NONE,  OT_IMM8,   OT_NONE    }, // 0xD5 AAD
	{  0, 0x5030, 0x0a0, R_SALC,        X_NONE,  OT_NONE,   OT_NONE    }, // 0xD6 SALC
	{  0, 0x5030, 0x10c, R_XLAT,        X_NONE,  OT_NONE,   OT_NONE    }, // 0xD7 XLAT
	{  0, 0x4020, 0x108, R_ESC,         X_NONE,  OT_RM16,   OT_NONE    }, // 0xD8 ESC
	{  0, 0x4020, 0x108, R_ESC,         X_NONE,  OT_RM16,   OT_NONE    }, // 0xD9 ESC
	{  0, 0x4020, 0x108, R_ESC,         X_NONE,  OT_RM16,   OT_NONE    }, // 0xDA ESC
	{  0, 0x4020, 0x108, R_ESC,         X_NONE,  OT_RM16,   OT_NONE    }, // 0xDB ESC
	{  0, 0x4020, 0x108, R_ESC,         X_NONE,  OT_RM16,   OT_NONE    }, // 0xDC ESC
	{  0, 0x4020, 0x108, R_ESC,         X_NONE,  OT_RM16,   OT_NONE    }, // 0xDD ESC
	{  0, 0x4020, 0x108, R_ESC,         X_NONE,  OT_RM16,   OT_NONE    }, // 0xDE ESC
	{  0, 0x4020, 0x108, R_ESC,         X_NONE,  OT_RM16,   OT_NONE    }, // 0xDF ESC
	{  0, 0x6030, 0x138, R_LOOPZ,       X_NONE,  OT_REL8,   OT_NONE    }, // 0xE0 LOOPNE
	{  0, 0x6030, 0x138, R_LOOPZ,       X_NONE,  OT_REL8,   OT_NONE    }, // 0xE1 LOOPE
	{  0, 0x6030, 0x140, R_LOOP,        X_NONE,  OT_REL8,   OT_NONE    }, // 0xE2 LOOP
	{  0, 0x6030, 0x134, R_JCXZ,        X_NONE,  OT_REL8,   OT_NONE    }, // 0xE3 JCXZ
	{  0, 0x48b3, 0x0ac, R_IN_IMM,      X_NONE,  OT_R8_AL,  OT_IMM8    }, // 0xE4 IN
	{  0, 0x48b3, 0x0ac, R_IN_IMM,      X_NONE,  OT_R16_AX, OT_IMM8    }, // 0xE5 IN
	{  0, 0x48b3, 0x0b0, R_OUT_IMM,     X_NONE,  OT_IMM8,   OT_R8_AL   }, // 0xE6 OUT
	{  0, 0x48b3, 0x0b0, R_OUT_IMM,     X_NONE,  OT_IMM8,   OT_R16_AX  }, // 0xE7 OUT
	{  0, 0x6030, 0x07c, R_CALL_REL,    X_NONE,  OT_REL16,  OT_NONE    }, // 0xE8 CALL
	{  0, 0x6030, 0x0d0, R_JMP_REL,     X_NONE,  OT_REL16,  OT_NONE    }, // 0xE9 JMP
	{  0, 0x6030, 0x0e0, R_JMPF_IMM,    X_NONE,  OT_FAR,    OT_NONE    }, // 0xEA JMPF
	{  0, 0x6030, 0x0d0, R_JMP_REL,     X_NONE,  OT_REL8,   OT_NONE    }, // 0xEB JMP
	{  0, 0x48b3, 0x0b4, R_IN_DX,       X_NONE,  OT_R8_AL,  OT_R16_DX  }, // 0xEC IN
	{  0, 0x48b3, 0x0b4, R_IN_DX,       X_NONE,  OT_R16_AX, OT_R16_DX  }, // 0xED IN
	{  0, 0x48b3, 0x0b8, R_OUT_DX,      X_NONE,  OT_R16_DX, OT_R8_AL   }, // 0xEE OUT
	{  0, 0x48b3, 0x0b8, R_OUT_DX,      X_NONE,  OT_R16_DX, OT_R16_AX  }, // 0xEF OUT
	{  0, 0x443a, 0x1ff, R_MISC,        X_NONE,  OT_NONE,   OT_NONE    }, // 0xF0 LOCK
	{  0, 0x443a, 0x1ff, R_MISC,        X_NONE,  OT_NONE,   OT_NONE    }, // 0xF1 LOCK
	{  0, 0x443a, 0x1ff, R_MISC,        X_NONE,  OT_NONE,   OT_NONE    }, // 0xF2 Prefix
	{  0, 0x443a, 0x1ff, R_MISC,        X_NONE,  OT_NONE,   OT_NONE    }, // 0xF3 Prefix
	{  0, 0x4432, 0x1ff, R_MISC,        X_NONE,  OT_NONE,   OT_NONE    }, // 0xF4 HLT
	{  0, 0x4432, 0x1ff, R_MISC,        X_NONE,  OT_NONE,   OT_NONE    }, // 0xF5 CMC
	{  9, 0x4824, 0x098, R_TEST_RM_IMM, X_NONE,  OT_NONE,   OT_NONE    }, // 0xF6 Group
	{ 10, 0x4824, 0x160, R_DIV8,        X_NONE,  OT_NONE,   OT_NONE    }, // 0xF7 Group
	{  0, 0x4472, 0x1ff, R_MISC,        X_NONE,  OT_NONE,   OT_NONE    }, // 0xF8 CLC
	{  0, 0x4472, 0x1ff, R_MISC,        X_NONE,  OT_NONE,   OT_NONE    }, // 0xF9 STC
	{  0, 0x4472, 0x1ff, R_MISC,        X_NONE,  OT_NONE,   OT_NONE    }, // 0xFA CLI
	{  0, 0x4472, 0x1ff, R_MISC,        X_NONE,  OT_NONE,   OT_NONE    }, // 0xFB STI
	{  0, 0x4472, 0x1ff, R_MISC,        X_NONE,  OT_NONE,   OT_NONE    }, // 0xFC CLD
	{  0, 0x4472, 0x1ff, R_MISC,        X_NONE,  OT_NONE,   OT_NONE    }, // 0xFD STD
	{ 11, 0x0824, 0x020, R_INCDEC_RM,   X_NONE,  OT_NONE,   OT_NONE    }, // 0xFE Group
	{ 12, 0x0824, 0x026, R_PUSH_RM,     X_NONE,  OT_NONE,   OT_NONE    }, // 0xFF Group
	{  1, 0x6800, 0x00c, R_ALU_RM_IMM,  X_ADD,   OT_RM8,    OT_IMM8    }, // 0x80 ADD
	{  1, 0x6800, 0x00c, R_ALU_RM_IMM,  X_OR,    OT_RM8,    OT_IMM8    }, // 0x80 OR
	{  1, 0x6800, 0x00c, R_ALU_RM_IMM,  X_ADC,   OT_RM8,    OT_IMM8    }, // 0x80 ADC
	{  1, 0x6800, 0x00c, R_ALU_RM_IMM,  X_SBB,   OT_RM8,    OT_IMM8    }, // 0x80 SBB
	{  1, 0x6800, 0x00c, R_ALU_RM_IMM,  X_AND,   OT_RM8,    OT_IMM8    }, // 0x80 AND
	{  1, 0x6800, 0x00c, R_ALU_RM_IMM,  X_SUB,   OT_RM8,    OT_IMM8    }, // 0x80 SUB
	{  1, 0x6800, 0x00c, R_ALU_RM_IMM,  X_XOR,   OT_RM8,    OT_IMM8    }, // 0x80 XOR
	{  1, 0x6800, 0x00c, R_ALU_RM_IMM,  X_CMP,   OT_RM8,    OT_IMM8    }, // 0x80 CMP
	{  1, 0x6800, 0x00c, R_ALU_RM_IMM,  X_ADD,   OT_RM16,   OT_IMM16   }, // 0x81 ADD
	{  1, 0x6800, 0x00c, R_ALU_RM_IMM,  X_OR,    OT_RM16,   OT_IMM16   }, // 0x81 OR
	{  1, 0x6800, 0x00c, R_ALU_RM_IMM,  X_ADC,   OT_RM16,   OT_IMM16   }, // 0x81 ADC
	{  1, 0x6800, 0x00c, R_ALU_RM_IMM,  X_SBB,   OT_RM16,   OT_IMM16   }, // 0x81 SBB
	{  1, 0x6800, 0x00c, R_ALU_RM_IMM,  X_AND,   OT_RM16,   OT_IMM16   }, // 0x81 AND
	{  1, 0x6800, 0x00c, R_ALU_RM_IMM,  X_SUB,   OT_RM16,   OT_IMM16   }, // 0x81 SUB
	{  1, 0x6800, 0x00c, R_ALU_RM_IMM,  X_XOR,   OT_RM16,   OT_IMM16   }, // 0x81 XOR
	{  1, 0x6800, 0x00c, R_ALU_RM_IMM,  X_CMP,   OT_RM16,   OT_IMM16   }, // 0x81 CMP
	{  1, 0x6800, 0x00c, R_ALU_RM_IMM,  X_ADD,   OT_RM8,    OT_IMM8    }, // 0x82 ADD
	{  1, 0x6800, 0x00c, R_ALU_RM_IMM,  X_OR,    OT_RM8,    OT_IMM8    }, // 0x82 OR
	{  1, 0x6800, 0x00c, R_ALU_RM_IMM,  X_ADC,   OT_RM8,    OT_IMM8    }, // 0x82 ADC
	{  1, 0x6800, 0x00c, R_ALU_RM_IMM,  X_SBB,   OT_RM8,    OT_IMM8    }, // 0x82 SBB
	{  1, 0x6800, 0x00c, R_ALU_RM_IMM,  X_AND,   OT_RM8,    OT_IMM8    }, // 0x82 AND
	{  1, 0x6800, 0x00c, R_ALU_RM_IMM,  X_SUB,   OT_RM8,    OT_IMM8    }, // 0x82 SUB
	{  1, 0x6800, 0x00c, R_ALU_RM_IMM,  X_XOR,   OT_RM8,    OT_IMM8    }, // 0x82 XOR
	{  1, 0x6800, 0x00c, R_ALU_RM_IMM,  X_CMP,   OT_RM8,    OT_IMM8    }, // 0x82 CMP
	{  1, 0x6800, 0x00c, R_ALU_RM_IMM,  X_ADD,   OT_RM16,   OT_IMM8S   }, // 0x83 ADD
	{  1, 0x6800, 0x00c, R_ALU_RM_IMM,  X_OR,    OT_RM16,   OT_IMM8S   }, // 0x83 OR
	{  1, 0x6800, 0x00c, R_ALU_RM_IMM,  X_ADC,   OT_RM16,   OT_IMM8S   }, // 0x83 ADC
	{  1, 0x6800, 0x00c, R_ALU_RM_IMM,  X_SBB,   OT_RM16,   OT_IMM8S   }, // 0x83 SBB
	{  1, 0x6800, 0x00c, R_ALU_RM_IMM,  X_AND,   OT_RM16,   OT_IMM8S   }, // 0x83 AND
	{  1, 0x6800, 0x00c, R_ALU_RM_IMM,  X_SUB,   OT_RM16,   OT_IMM8S   }, // 0x83 SUB
	{  1, 0x6800, 0x00c, R_ALU_RM_IMM,  X_XOR,   OT_RM16,   OT_IMM8S   }, // 0x83 XOR
	{  1, 0x6800, 0x00c, R_ALU_RM_IMM,  X_CMP,   OT_RM16,   OT_IMM8S   }, // 0x83 CMP
	{  2, 0x4800, 0x088, R_SHIFT1,      X_ROL,   OT_RM8,    OT_NONE    }, // 0xD0 ROL
	{  2, 0x4800, 0x088, R_SHIFT1,      X_ROR,   OT_RM8,    OT_NONE    }, // 0xD0 ROR
	{  2, 0x4800, 0x088, R_SHIFT1,      X_RCL,   OT_RM8,    OT_NONE    }, // 0xD0 RCL
	{  2, 0x4800, 0x088, R_SHIFT1,      X_RCR,   OT_RM8,    OT_NONE    }, // 0xD0 RCR
	{  2, 0x4800, 0x088, R_SHIFT1,      X_SHL,   OT_RM8,    OT_NONE    }, // 0xD0 SHL
	{  2, 0x4800, 0x088, R_SHIFT1,      X_SHR,   OT_RM8,    OT_NONE    }, // 0xD0 SHR
	{  2, 0x4800, 0x088, R_SHIFT1,      X_SETMO, OT_RM8,    OT_NONE    }, // 0xD0 SETMO
	{  2, 0x4800, 0x088, R_SHIFT1,      X_SAR,   OT_RM8,    OT_NONE    }, // 0xD0 SAR
	{  2, 0x4800, 0x088, R_SHIFT1,      X_ROL,   OT_RM16,   OT_NONE    }, // 0xD1 ROL
	{  2, 0x4800, 0x088, R_SHIFT1,      X_ROR,   OT_RM16,   OT_NONE    }, // 0xD1 ROR
	{  2, 0x4800, 0x088, R_SHIFT1,      X_RCL,   OT_RM16,   OT_NONE    }, // 0xD1 RCL
	{  2, 0x4800, 0x088, R_SHIFT1,      X_RCR,   OT_RM16,   OT_NONE    }, // 0xD1 RCR
	{  2, 0x4800, 0x088, R_SHIFT1,      X_SHL,   OT_RM16,   OT_NONE    }, // 0xD1 SHL
	{  2, 0x4800, 0x088, R_SHIFT1,      X_SHR,   OT_RM16,   OT_NONE    }, // 0xD1 SHR
	{  2, 0x4800, 0x088, R_SHIFT1,      X_SETMO, OT_RM16,   OT_NONE    }, // 0xD1 SETMO
	{  2, 0x4800, 0x088, R_SHIFT1,      X_SAR,   OT_RM16,   OT_NONE    }, // 0xD1 SAR
	{  3, 0x4800, 0x08c, R_SHIFTCL,     X_ROL,   OT_RM8,    OT_R8_CL   }, // 0xD2 ROL
	{  3, 0x4800, 0x08c, R_SHIFTCL,     X_ROR,   OT_RM8,    OT_R8_CL   }, // 0xD2 ROR
	{  3, 0x4800, 0x08c, R_SHIFTCL,     X_RCL,   OT_RM8,    OT_R8_CL   }, // 0xD2 RCL
	{  3, 0x4800, 0x08c, R_SHIFTCL,     X_RCR,   OT_RM8,    OT_R8_CL   }, // 0xD2 RCR
	{  3, 0x4800, 0x08c, R_SHIFTCL,     X_SHL,   OT_RM8,    OT_R8_CL   }, // 0xD2 SHL
	{  3, 0x4800, 0x08c, R_SHIFTCL,     X_SHR,   OT_RM8,    OT_R8_CL   }, // 0xD2 SHR
	{  3, 0x4800, 0x08c, R_SHIFTCL,     X_SETMOC, OT_RM8,    OT_R8_CL   }, // 0xD2 SETMOC
	{  3, 0x4800, 0x08c, R_SHIFTCL,     X_SAR,   OT_RM8,    OT_R8_CL   }, // 0xD2 SAR
	{  3, 0x4800, 0x08c, R_SHIFTCL,     X_ROL,   OT_RM16,   OT_R8_CL   }, // 0xD3 ROL
	{  3, 0x4800, 0x08c, R_SHIFTCL,     X_ROR,   OT_RM16,   OT_R8_CL   }, // 0xD3 ROR
	{  3, 0x4800, 0x08c, R_SHIFTCL,     X_RCL,   OT_RM16,   OT_R8_CL   }, // 0xD3 RCL
	{  3, 0x4800, 0x08c, R_SHIFTCL,     X_RCR,   OT_RM16,   OT_R8_CL   }, // 0xD3 RCR
	{  3, 0x4800, 0x08c, R_SHIFTCL,     X_SHL,   OT_RM16,   OT_R8_CL   }, // 0xD3 SHL
	{  3, 0x4800, 0x08c, R_SHIFTCL,     X_SHR,   OT_RM16,   OT_R8_CL   }, // 0xD3 SHR
	{  3, 0x4800, 0x08c, R_SHIFTCL,     X_SETMOC, OT_RM16,   OT_R8_CL   }, // 0xD3 SETMOC
	{  3, 0x4800, 0x08c, R_SHIFTCL,     X_SAR,   OT_RM16,   OT_R8_CL   }, // 0xD3 SAR
	{  4, 0x4824, 0x098, R_TEST_RM_IMM, X_NONE,  OT_RM8,    OT_IMM8    }, // 0xF6 TEST
	{  4, 0x4824, 0x098, R_TEST_RM_IMM, X_NONE,  OT_RM8,    OT_IMM8    }, // 0xF6 TEST
	{  4, 0x4824, 0x098, R_NOT,         X_NOT,   OT_RM8,    OT_NONE    }, // 0xF6 NOT
	{  4, 0x4824, 0x098, R_NEG,         X_NEG,   OT_RM8,    OT_NONE    }, // 0xF6 NEG
	{  4, 0x4824, 0x098, R_MUL8,        X_MUL,   OT_RM8,    OT_NONE    }, // 0xF6 MUL
	{  4, 0x4824, 0x098, R_MUL8,        X_IMUL,  OT_RM8,    OT_NONE    }, // 0xF6 IMUL
	{  4, 0x4824, 0x098, R_DIV8,        X_DIV,   OT_RM8,    OT_NONE    }, // 0xF6 DIV
	{  4, 0x4824, 0x098, R_DIV8,        X_IDIV,  OT_RM8,    OT_NONE    }, // 0xF6 IDIV
	{  4, 0x4824, 0x160, R_TEST_RM_IMM, X_NONE,  OT_RM16,   OT_IMM16   }, // 0xF7 TEST
	{  4, 0x4824, 0x160, R_TEST_RM_IMM, X_NONE,  OT_RM16,   OT_IMM16   }, // 0xF7 TEST
	{  4, 0x4824, 0x160, R_NOT,         X_NOT,   OT_RM16,   OT_NONE    }, // 0xF7 NOT
	{  4, 0x4824, 0x160, R_NEG,         X_NEG,   OT_RM16,   OT_NONE    }, // 0xF7 NEG
	{  4, 0x4824, 0x160, R_MUL16,       X_MUL,   OT_RM16,   OT_NONE    }, // 0xF7 MUL
	{  4, 0x4824, 0x160, R_MUL16,       X_IMUL,  OT_RM16,   OT_NONE    }, // 0xF7 IMUL
	{  4, 0x4824, 0x160, R_DIV16,       X_DIV,   OT_RM16,   OT_NONE    }, // 0xF7 DIV
	{  4, 0x4824, 0x160, R_DIV16,       X_IDIV,  OT_RM16,   OT_NONE    }, // 0xF7 IDIV
	{  5, 0x0824, 0x020, R_INCDEC_RM,   X_INC,   OT_RM8,    OT_NONE    }, // 0xFE INC
	{  5, 0x0824, 0x020, R_INCDEC_RM,   X_DEC,   OT_RM8,    OT_NONE    }, // 0xFE DEC
	{  5, 0x0824, 0x020, R_CALL_RM,     X_NONE,  OT_RM8,    OT_NONE    }, // 0xFE CALL
	{  5, 0x0824, 0x020, R_CALLF_RM,    X_NONE,  OT_RM8,    OT_NONE    }, // 0xFE CALLF
	{  5, 0x0824, 0x020, R_JMP_RM,      X_NONE,  OT_RM8,    OT_NONE    }, // 0xFE JMP
	{  5, 0x0824, 0x020, R_JMPF_RM,     X_NONE,  OT_RM8,    OT_NONE    }, // 0xFE JMPF
	{  5, 0x0824, 0x020, R_PUSH_RM,     X_NONE,  OT_RM8,    OT_NONE    }, // 0xFE PUSH
	{  5, 0x0824, 0x020, R_PUSH_RM,     X_NONE,  OT_RM8,    OT_NONE    }, // 0xFE PUSH
	{  5, 0x0824, 0x026, R_INCDEC_RM,   X_INC,   OT_RM16,   OT_NONE    }, // 0xFF INC
	{  5, 0x0824, 0x026, R_INCDEC_RM,   X_DEC,   OT_RM16,   OT_NONE    }, // 0xFF DEC
	{  5, 0x0824, 0x026, R_CALL_RM,     X_NONE,  OT_RM16,   OT_NONE    }, // 0xFF CALL
	{  5, 0x0824, 0x026, R_CALLF_RM,    X_NONE,  OT_RM16,   OT_NONE    }, // 0xFF CALLF
	{  5, 0x0824, 0x026, R_JMP_RM,      X_NONE,  OT_RM16,   OT_NONE    }, // 0xFF JMP
	{  5, 0x0824, 0x026, R_JMPF_RM,     X_NONE,  OT_RM16,   OT_NONE    }, // 0xFF JMPF
	{  5, 0x0824, 0x026, R_PUSH_RM,     X_NONE,  OT_RM16,   OT_NONE    }, // 0xFF PUSH
	{  5, 0x0824, 0x026, R_PUSH_RM,     X_NONE,  OT_RM16,   OT_NONE    }, // 0xFF PUSH
};


i8088cx_device::i8088cx_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock)
	: i8088cx_device(mconfig, I8088CX, tag, owner, clock)
{
}

i8088cx_device::i8088cx_device(const machine_config &mconfig, device_type type, const char *tag, device_t *owner, uint32_t clock)
	: cpu_device(mconfig, type, tag, owner, clock)
	, m_program_config("program", ENDIANNESS_LITTLE, 8, 20, 0)
	, m_io_config("io", ENDIANNESS_LITTLE, 8, 16, 0)
	, m_trace(nullptr)
{
}

device_memory_interface::space_config_vector i8088cx_device::memory_space_config() const
{
	return space_config_vector {
		std::make_pair(AS_PROGRAM, &m_program_config),
		std::make_pair(AS_IO, &m_io_config)
	};
}

std::unique_ptr<util::disasm_interface> i8088cx_device::create_disassembler()
{
	return std::make_unique<i386_disassembler>(this);
}

void i8088cx_device::device_start()
{
	space(AS_PROGRAM).specific(m_program);
	space(AS_IO).specific(m_io);

	std::fill(std::begin(m_r), std::end(m_r), 0);
	m_flags = 0xf002;
	m_pc = 0;
	m_icount = 0;
	m_intr = false;
	m_nmi = m_nmi_pending = false;
	m_io_wait_cfg = 0;
	m_clock = 0;
	m_refresh_line = false;
	m_refresh_on = false;
	m_refresh_period = m_refresh_candidate = 0;
	m_refresh_next = m_refresh_last_edge = m_refresh_last_trigger = 0;
	m_wait_states = m_io_wait = m_dma_wait = 0;
	m_dma_state = m_dma_count = 0;
	m_dma_req = m_dma_holda = false;

	static char const *const names[12] = { "AX", "CX", "DX", "BX", "SP", "BP", "SI", "DI", "ES", "CS", "SS", "DS" };
	auto const set_ip = [this] (uint16_t value) { q_flush(); m_in_rep = false; m_pc = value; };
	state_add<uint16_t>(I8088CX_IP, "IP", [this] () { return ip(); }, set_ip).formatstr("%04X");
	for (int i = 0; i < 12; i++)
		state_add(I8088CX_AX + i, names[i], m_r[i]).formatstr("%04X");
	state_add(I8088CX_FLAGS, "F", m_flags).formatstr("%04X");
	state_add(I8088CX_HALT, "HALT", m_halted).mask(1);
	state_add<uint32_t>(STATE_GENPC, "GENPC", [this] () { return linear(CS, ip()); },
			[this, set_ip] (uint32_t value) { set_ip(uint16_t(value - (m_r[CS] << 4))); }).noshow();
	state_add<uint32_t>(STATE_GENPCBASE, "CURPC", [this] () { return linear(CS, m_instr_ip); },
			[this, set_ip] (uint32_t value) { set_ip(uint16_t(value - (m_r[CS] << 4))); }).noshow();
	state_add(STATE_GENFLAGS, "GENFLAGS", m_flags).formatstr("%9s").noshow();

	save_item(NAME(m_r));
	save_item(NAME(m_flags));
	save_item(NAME(m_pc));
	save_item(NAME(m_queue));
	save_item(NAME(m_q_len));
	save_item(NAME(m_q_back));
	save_item(NAME(m_preload_valid));
	save_item(NAME(m_preload));
	save_item(NAME(m_t));
	save_item(NAME(m_ta));
	save_item(NAME(m_bus_status));
	save_item(NAME(m_bus_latch));
	save_item(NAME(m_pl_status));
	save_item(NAME(m_bus_pending));
	save_item(NAME(m_fetch_state));
	save_item(NAME(m_fetch_delay));
	save_item(NAME(m_bus_segment));
	save_item(NAME(m_pl_slot));
	save_item(NAME(m_final_transfer));
	save_item(NAME(m_transfer_n));
	save_item(NAME(m_address));
	save_item(NAME(m_data));
	save_item(NAME(m_ale));
	save_item(NAME(m_wait_states));
	save_item(NAME(m_io_wait));
	save_item(NAME(m_io_wait_cfg));
	save_item(NAME(m_dma_wait));
	save_item(NAME(m_clock));
	save_item(NAME(m_dma_state));
	save_item(NAME(m_dma_count));
	save_item(NAME(m_dma_req));
	save_item(NAME(m_dma_holda));
	save_item(NAME(m_refresh_line));
	save_item(NAME(m_refresh_on));
	save_item(NAME(m_refresh_period));
	save_item(NAME(m_refresh_candidate));
	save_item(NAME(m_refresh_next));
	save_item(NAME(m_refresh_last_edge));
	save_item(NAME(m_refresh_last_trigger));
	save_item(NAME(m_queue_op));
	save_item(NAME(m_last_queue_op));
	save_item(NAME(m_queue_byte));
	save_item(NAME(m_last_queue_byte));
	save_item(NAME(m_ea_opr));
	save_item(NAME(m_last_ea));
	save_item(NAME(m_in_rep));
	save_item(NAME(m_rep_init));
	save_item(NAME(m_rep_type));
	save_item(NAME(m_intr_pending));
	save_item(NAME(m_halted));
	save_item(NAME(m_interrupt_inhibit));
	save_item(NAME(m_trap_enable_delay));
	save_item(NAME(m_trap_disable_delay));
	save_item(NAME(m_intr));
	save_item(NAME(m_nmi));
	save_item(NAME(m_nmi_pending));
	// an instruction always completes inside execute_run, so its decoded form needs no saving,
	// except for the string instruction being repeated
	save_item(NAME(m_opcode));
	save_item(NAME(m_word));
	save_item(NAME(m_seg_override));
	save_item(NAME(m_rep_prefix));

	set_icountptr(m_icount);
}

void i8088cx_device::device_reset()
{
	std::fill(std::begin(m_r), std::end(m_r), 0);
	m_r[CS] = 0xffff;
	m_flags = 0xf002;
	m_pc = 0;

	q_flush();
	m_t = T_I;
	m_ta = TA_D;
	m_bus_status = m_bus_latch = m_pl_status = BS_PASV;
	m_bus_pending = BP_NONE;
	m_fetch_state = FS_NORMAL;
	m_fetch_delay = 0;
	m_bus_segment = SEG_NONE;
	m_pl_slot = false;
	m_final_transfer = false;
	m_transfer_n = 0;
	m_address = 0;
	m_data = 0;
	m_ale = false;
	m_wait_states = 0;
	m_io_wait = 0;
	m_dma_wait = 0;
	m_dma_state = 0;
	m_dma_count = 0;
	m_dma_req = m_dma_holda = false;
	m_queue_op = m_last_queue_op = QS_IDLE;
	m_queue_byte = m_last_queue_byte = 0;

	m_opcode = 0;
	m_modrm = 0;
	m_disp = 0;
	m_inst = &s_decode[0x90];
	m_word = false;
	m_op1 = m_op2 = operand{ OPR_NONE, 0 };
	m_seg_override = SEG_NONE;
	m_rep_prefix = 0;
	m_ea_opr = m_last_ea = 0;
	m_in_rep = m_rep_init = false;
	m_rep_type = REP_NONE;
	m_intr_pending = false;
	m_jumped = false;
	m_halted = false;
	m_interrupt_inhibit = false;
	m_trap_enable_delay = m_trap_disable_delay = 0;
	m_divide_error = false;
	m_instr_ip = 0;
	m_nmi_pending = false;

	// the reset sequence takes six clocks before the first code fetch
	cycle();
	biu_fetch_suspend();
	cycles(2);
	biu_queue_flush();
	cycles(3);
}

void i8088cx_device::execute_set_input(int inputnum, int state)
{
	if (inputnum == INPUT_LINE_NMI)
	{
		if (state != CLEAR_LINE && !m_nmi)
			m_nmi_pending = true;
		m_nmi = state != CLEAR_LINE;
	}
	else if (inputnum == INPUT_LINE_IRQ0)
		m_intr = state != CLEAR_LINE;
}

void i8088cx_device::state_string_export(const device_state_entry &entry, std::string &str) const
{
	if (entry.index() == STATE_GENFLAGS)
	{
		str = string_format("%c%c%c%c%c%c%c%c%c",
				(m_flags & F_OF) ? 'O' : '.', (m_flags & F_DF) ? 'D' : '.', (m_flags & F_IF) ? 'I' : '.',
				(m_flags & F_TF) ? 'T' : '.', (m_flags & F_SF) ? 'S' : '.', (m_flags & F_ZF) ? 'Z' : '.',
				(m_flags & F_AF) ? 'A' : '.', (m_flags & F_PF) ? 'P' : '.', (m_flags & F_CF) ? 'C' : '.');
	}
}


//**************************************************************************
//  Bus and memory
//**************************************************************************

uint8_t i8088cx_device::bus_read(uint8_t status, uint32_t addr)
{
	if (status == BS_IOR)
		return m_io.read_byte(addr & 0xffff);
	return m_program.read_byte(addr);
}

void i8088cx_device::bus_write(uint8_t status, uint32_t addr, uint8_t data)
{
	if (status == BS_IOW)
		m_io.write_byte(addr & 0xffff, data);
	else
		m_program.write_byte(addr, data);
}


//**************************************************************************
//  Prefetch queue
//**************************************************************************

void i8088cx_device::q_push(uint8_t data)
{
	if (m_q_len < 4)
	{
		m_queue[(m_q_back + m_q_len) & 3] = data;
		m_q_len++;
	}
}

uint8_t i8088cx_device::q_pop()
{
	uint8_t const data = m_queue[m_q_back];
	m_q_back = (m_q_back + 1) & 3;
	m_q_len--;
	return data;
}

void i8088cx_device::q_flush()
{
	m_q_len = 0;
	m_q_back = 0;
	m_preload_valid = false;
}


//**************************************************************************
//  Bus interface unit
//**************************************************************************

// one clock
void i8088cx_device::cycle()
{
	if (m_t == T_INIT)
		m_t = T_1;

	if (m_bus_latch == BS_PASV)
	{
		m_transfer_n = 0;
		if (m_fetch_state == FS_DELAYED && !m_fetch_delay)
		{
			m_fetch_state = FS_NORMAL;
			biu_make_fetch_decision();
		}
		else if (m_fetch_state == FS_PAUSED_FULL && q_has_room())
			biu_make_fetch_decision();
	}
	else if (m_bus_latch != BS_HALT)
	{
		switch (m_t)
		{
		case T_I:
			biu_make_fetch_decision();
			break;
		case T_2:
			m_ale = false;
			m_wait_states = 0;
			m_io_wait = (m_bus_latch == BS_IOR || m_bus_latch == BS_IOW) ? m_io_wait_cfg : 0;
			biu_do_bus_transfer();
			if (m_final_transfer)
				biu_make_fetch_decision();
			break;
		case T_3:
		case T_W:
			// the data is transferred in the last of these; the status goes passive
			if (!have_wait_states())
				m_bus_status = BS_PASV;
			break;
		case T_4:
			if (m_bus_latch == BS_CODE)
			{
				q_push(uint8_t(m_data));
				m_pc++;
			}
			if (m_final_transfer)
				biu_make_fetch_decision();
			break;
		default:
			break;
		}
	}

	bool const ready = !have_wait_states();
	tick_dma();

	if (m_trace)
	{
		cycle_state s;
		s.addr = m_address;
		s.ale = m_ale;
		s.bus = (m_t == T_1 || m_t == T_2) ? m_bus_latch : BS_PASV;
		switch (m_t)
		{
		case T_2: s.tstate = TS_T2; break;
		case T_3: s.tstate = TS_T3; break;
		case T_W: s.tstate = TS_TW; break;
		case T_4: s.tstate = TS_T4; break;
		default: s.tstate = (s.bus == BS_PASV) ? TS_TI : TS_T1; break;
		}
		s.qop = m_last_queue_op;
		s.qbyte = m_last_queue_byte;
		s.ta = m_ta;
		s.fetch_state = m_fetch_state;
		s.fetch_delay = m_fetch_delay;
		s.q_len = m_q_len;
		m_trace->push_back(s);
	}

	if (m_fetch_state == FS_DELAYED && m_t != T_W && m_fetch_delay)
		m_fetch_delay--;

	// address phase of the next bus cycle
	switch (m_ta)
	{
	case TA_R:
		m_ta = TA_S;
		break;
	case TA_S:
		m_ta = TA_0;
		break;
	case TA_0:
		if (m_pl_status == BS_CODE && m_bus_pending == BP_NONE)
		{
			if ((m_t == T_I || m_t == T_4) && m_fetch_state != FS_SUSPENDED && m_fetch_state != FS_HALTED)
			{
				biu_bus_begin_fetch();
				m_ta = TA_D;
			}
		}
		else if (m_pl_status == BS_CODE && m_bus_pending == BP_EU_LATE)
		{
			if (m_t == T_I || m_t == T_4)
				m_ta = TA_A; // the code fetch is aborted for the execution unit's bus cycle
		}
		else if (m_t == T_I || m_t == T_4)
		{
			m_t = T_INIT;
			m_ta = TA_D;
		}
		break;
	default:
		break;
	}

	switch (m_t)
	{
	case T_INIT:
		m_t = T_1;
		break;
	case T_I:
	case T_1:
		if (m_bus_latch == BS_HALT)
		{
			m_bus_status = m_bus_latch = BS_PASV;
			m_ale = false;
			m_t = T_I;
		}
		else if (m_bus_latch != BS_PASV)
			m_t = (m_t == T_I) ? T_1 : T_2;
		break;
	case T_2:
		m_t = T_3;
		break;
	case T_3:
	case T_W:
		if (ready)
			m_t = T_4;
		else
		{
			if (m_wait_states)
				m_wait_states--;
			if (m_io_wait && !m_dma_wait)
				m_io_wait--;
			m_t = T_W;
		}
		break;
	case T_4:
		m_bus_latch = BS_PASV;
		m_t = T_I;
		break;
	}

	m_last_queue_op = m_queue_op;
	m_last_queue_byte = m_queue_byte;
	m_queue_op = QS_IDLE;
	if (m_dma_wait)
		m_dma_wait--;
	m_clock++;
	m_icount--;
}

// the DRAM refresh DMA of the IBM PC/XT: DREQ0, the 8237 asks for the bus (HRQ), the
// motherboard logic grants it (HLDA) when the 8088's status is passive, and the DMA
// cycle holds READY low for the CPU's bus cycle in the meantime
void i8088cx_device::tick_dma()
{
	enum { DMA_IDLE, DMA_DREQ, DMA_HRQ, DMA_HOLDA, DMA_OPERATING };

	if (m_refresh_on && m_clock >= m_refresh_next)
	{
		// the refresh timer is predicted from the period of the DREQ edges seen so far; it
		// stops when the edges do
		if (m_clock - m_refresh_last_edge > 2 * uint64_t(m_refresh_period) + 1000)
			m_refresh_on = false;
		else
		{
			m_refresh_last_trigger = m_refresh_next;
			do
				m_refresh_next += m_refresh_period;
			while (m_refresh_next <= m_clock);
			if (!m_dma_holda)
				m_dma_req = true;
		}
	}

	switch (m_dma_state)
	{
	case DMA_IDLE:
		if (m_dma_req)
			m_dma_state = DMA_DREQ;
		break;
	case DMA_DREQ:
		m_dma_state = DMA_HRQ;
		break;
	case DMA_HRQ:
		if (m_bus_status == BS_PASV || m_t == T_3 || m_t == T_W || m_t == T_4)
		{
			m_dma_state = DMA_HOLDA;
			m_dma_holda = true;
		}
		break;
	case DMA_HOLDA:
		if (m_wait_states < 2)
		{
			m_dma_state = DMA_OPERATING;
			m_dma_count = 0;
		}
		break;
	case DMA_OPERATING:
		switch (++m_dma_count)
		{
		case 1: m_dma_wait = 7; break;           // DMA WAIT after S1
		case 2: m_dma_req = false; break;        // DACK0 after S2
		case 4: m_dma_holda = false; break;
		case 5: m_dma_state = DMA_IDLE; break;
		}
		break;
	}
}

void i8088cx_device::refresh_w(int state)
{
	bool const rising = state && !m_refresh_line;
	m_refresh_line = state;
	if (!rising)
		return;

	// The clock of the edge, counted from the start of the machine like m_clock.  This
	// core may have run ahead of the machine time by an instruction; the edge may also
	// be reported late, when the timer is brought up to date by an access to it, so a
	// changed period is only taken once two edges agree on it.
	uint64_t const edge = attotime_to_cycles(machine().time() + attotime::from_ticks(1, clock() * 2));
	uint64_t const period = edge - m_refresh_last_edge;
	bool const known = m_refresh_last_edge && (edge > m_refresh_last_edge) && (period < 0x40000);
	m_refresh_last_edge = edge;
	if (!known)
		return;

	if (m_refresh_on && (period == m_refresh_period))
	{
		uint64_t const off = (m_refresh_next + 4 * period - edge) % period;
		if (!off)
			return; // on schedule
	}

	if (period != m_refresh_candidate)
	{
		// a single edge does not change the schedule yet
		m_refresh_candidate = uint32_t(period);
		if (m_refresh_on)
			return;
	}

	// (re)start the schedule; if the request for this edge has passed already, it is late
	// by the clocks run ahead
	if (!m_refresh_on && !m_dma_holda)
		m_dma_req = true;
	m_refresh_period = uint32_t(period);
	m_refresh_next = edge + period;
	while (m_refresh_next <= m_clock)
	{
		m_refresh_next += period;
		if (!m_dma_holda)
			m_dma_req = true;
	}
	m_refresh_last_trigger = edge;
	m_refresh_on = true;
}

void i8088cx_device::biu_make_fetch_decision()
{
	if (!q_has_room())
		m_fetch_state = FS_PAUSED_FULL;
	else if (m_bus_pending != BP_EU_EARLY && m_fetch_state != FS_SUSPENDED && m_fetch_state != FS_HALTED)
	{
		if (q_at_policy_len() && m_bus_latch == BS_CODE)
		{
			// the queue is about to fill up: the next fetch waits three clocks
			if (m_ta == TA_D && (m_fetch_state != FS_DELAYED || !m_fetch_delay))
			{
				// a delay that restarts after running out lasts a clock longer (measured)
				m_fetch_delay = (m_fetch_state == FS_DELAYED) ? 4 : 3;
				m_fetch_state = FS_DELAYED;
			}
		}
		else if (m_ta == TA_D)
			biu_fetch_start();
	}
}

void i8088cx_device::biu_fetch_start()
{
	if (m_bus_pending != BP_EU_EARLY && m_pl_status != BS_CODE && m_fetch_state != FS_DELAYED)
	{
		m_fetch_state = FS_NORMAL;
		biu_address_start(BS_CODE);
	}
}

void i8088cx_device::biu_address_start(uint8_t status)
{
	if (m_t != T_I)
	{
		if (m_ta != TA_A)
			m_pl_slot = !m_pl_slot;
	}
	else
		m_pl_slot = false;
	m_ta = (m_ta == TA_A) ? TA_S : TA_R;
	m_pl_status = status;
}

void i8088cx_device::biu_bus_begin_fetch()
{
	if (q_has_room())
	{
		m_fetch_state = FS_NORMAL;
		m_pl_status = BS_PASV;
		m_bus_status = m_bus_latch = BS_CODE;
		m_bus_segment = CS;
		m_t = T_INIT;
		m_address = linear(CS, m_pc);
		m_ale = true;
		m_data = 0;
		m_transfer_n = 1;
		m_final_transfer = true;
	}
}

// the memory or I/O access of a bus cycle, made in T2 so that a device can ask for wait states:
// it takes them from the cycle counter during the access (as with the other cores), and they
// become Tw states between T3 and T4
void i8088cx_device::biu_do_bus_transfer()
{
	// A device asking for wait states takes them from the cycle counter
	// (adjust_icount), which advances total_cycles(); a timer adjusted during the
	// access may abort the timeslice instead, which zeroes the counter but leaves
	// total_cycles() alone.  Only the former become wait states.
	u64 const total = total_cycles();
	switch (m_bus_latch)
	{
	case BS_CODE:
	case BS_MEMR:
	case BS_IOR:
		m_data = bus_read(m_bus_latch, m_address);
		break;
	case BS_MEMW:
	case BS_IOW:
		bus_write(m_bus_latch, m_address, uint8_t(m_data));
		break;
	case BS_INTA:
		if (m_transfer_n == 2)
			m_data = standard_irq_callback(0, linear(CS, ip())) & 0xff;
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

void i8088cx_device::biu_fetch_on_queue_read()
{
	if (m_bus_status == BS_PASV && q_has_room())
	{
		if (m_fetch_state == FS_SUSPENDED)
			m_ta = TA_D;
		else if (m_fetch_state == FS_PAUSED_FULL)
		{
			if (m_t == T_I)
				m_ta = TA_D;
			else
				return;
		}
		biu_fetch_start();
	}
}

// take the first byte of the next instruction from the queue
void i8088cx_device::biu_fetch_next()
{
	if (m_in_rep)
		return;
	while (!m_q_len)
		cycle();
	m_preload = q_pop();
	m_preload_valid = true;
	m_queue_op = QS_FIRST;
	m_queue_byte = m_preload;
	biu_fetch_on_queue_read();
	cycle();
}

void i8088cx_device::biu_fetch_suspend()
{
	m_fetch_state = FS_SUSPENDED;
	if (m_bus_latch == BS_CODE)
		biu_bus_wait_finish();
	m_ta = TA_D;
	m_pl_status = BS_PASV;
}

void i8088cx_device::biu_queue_flush()
{
	q_flush();
	m_queue_op = QS_FLUSH;
	m_fetch_state = FS_NORMAL;
	biu_fetch_start();
}

void i8088cx_device::biu_bus_wait_finish()
{
	if (m_bus_latch != BS_PASV)
		while (m_t != T_4)
			cycle();
}

bool i8088cx_device::biu_bus_wait_delay()
{
	if (m_fetch_state != FS_DELAYED)
		return false;
	if (!m_fetch_delay)
		m_ta = TA_D;
	else
	{
		cycles(m_fetch_delay);
		m_ta = TA_A;
	}
	return true;
}

void i8088cx_device::biu_bus_wait_address()
{
	while (m_ta != TA_D && m_ta != TA_A)
		cycle();
}

void i8088cx_device::biu_bus_wait_until_tx()
{
	switch (m_bus_latch)
	{
	case BS_MEMR:
	case BS_MEMW:
	case BS_IOR:
	case BS_IOW:
	case BS_CODE:
		while (!((m_t == T_3 || m_t == T_W) && !have_wait_states()))
			cycle();
		break;
	default:
		break;
	}
}

// start a bus cycle of the execution unit; word_op: first or second byte of a word
void i8088cx_device::biu_bus_begin(uint8_t status, uint8_t seg, uint32_t addr, uint16_t data, bool word_op, bool first)
{
	bool fetch_abort = false;
	switch (m_t)
	{
	case T_I:
		biu_address_start(status);
		break;
	case T_1:
	case T_2:
		m_bus_pending = BP_EU_EARLY;
		biu_address_start(status);
		break;
	default:
		if (m_pl_status == BS_CODE)
		{
			m_bus_pending = BP_EU_LATE;
			fetch_abort = true;
		}
		else if (!m_final_transfer)
			m_bus_pending = BP_EU_EARLY;
		break;
	}

	biu_bus_wait_finish();
	bool const was_delay = biu_bus_wait_delay();
	biu_bus_wait_address();
	if (was_delay || fetch_abort)
	{
		biu_address_start(status);
		biu_bus_wait_address();
	}
	if (m_t == T_4 && m_bus_latch != BS_CODE)
		cycle();

	if (first)
	{
		m_transfer_n = 1;
		m_final_transfer = !word_op;
	}
	else
	{
		m_transfer_n = 2;
		m_final_transfer = true;
	}

	m_bus_pending = BP_NONE;
	m_pl_status = BS_PASV;
	m_bus_status = m_bus_latch = status;
	m_bus_segment = seg;
	m_t = T_INIT;
	m_address = addr;
	m_ale = true;
	m_data = data;
}

void i8088cx_device::biu_halt()
{
	m_fetch_state = FS_HALTED;
	biu_bus_wait_finish();
	if (m_t == T_4)
		cycle();
	m_t = T_I;
	cycle();
	m_bus_status = m_bus_latch = BS_HALT;
	m_bus_segment = CS;
	m_t = T_1;
	m_ale = true;
	m_data = 0;
	m_transfer_n = 1;
	m_final_transfer = true;
	cycle();
}

void i8088cx_device::biu_inta()
{
	biu_bus_begin(BS_INTA, SEG_NONE, 0, 0, true, true);
	biu_bus_wait_finish();
	biu_bus_begin(BS_INTA, SEG_NONE, 0, 0, true, false);
	biu_bus_wait_finish();
}

uint8_t i8088cx_device::biu_read_u8(uint8_t seg, uint16_t offset)
{
	biu_bus_begin(BS_MEMR, seg, linear(seg, offset), 0, false, true);
	biu_bus_wait_finish();
	return uint8_t(m_data);
}

uint16_t i8088cx_device::biu_read_u16(uint8_t seg, uint16_t offset)
{
	biu_bus_begin(BS_MEMR, seg, linear(seg, offset), 0, true, true);
	biu_bus_wait_finish();
	uint16_t const lo = m_data & 0xff;
	biu_bus_begin(BS_MEMR, seg, linear(seg, offset + 1), 0, true, false);
	biu_bus_wait_finish();
	return lo | ((m_data & 0xff) << 8);
}

void i8088cx_device::biu_write_u8(uint8_t seg, uint16_t offset, uint8_t data)
{
	biu_bus_begin(BS_MEMW, seg, linear(seg, offset), data, false, true);
	biu_bus_wait_until_tx();
}

void i8088cx_device::biu_write_u16(uint8_t seg, uint16_t offset, uint16_t data)
{
	biu_bus_begin(BS_MEMW, seg, linear(seg, offset), data & 0xff, true, true);
	biu_bus_wait_finish();
	biu_bus_begin(BS_MEMW, seg, linear(seg, offset + 1), data >> 8, true, false);
	biu_bus_wait_until_tx();
}

uint8_t i8088cx_device::biu_io_read_u8(uint16_t port)
{
	biu_bus_begin(BS_IOR, SEG_NONE, port, 0, false, true);
	biu_bus_wait_finish();
	return uint8_t(m_data);
}

uint16_t i8088cx_device::biu_io_read_u16(uint16_t port)
{
	biu_bus_begin(BS_IOR, SEG_NONE, port, 0, true, true);
	biu_bus_wait_finish();
	uint16_t const lo = m_data & 0xff;
	biu_bus_begin(BS_IOR, SEG_NONE, uint16_t(port + 1), 0, true, false);
	biu_bus_wait_finish();
	return lo | ((m_data & 0xff) << 8);
}

void i8088cx_device::biu_io_write_u8(uint16_t port, uint8_t data)
{
	biu_bus_begin(BS_IOW, SEG_NONE, port, data, false, true);
	biu_bus_wait_until_tx();
}

void i8088cx_device::biu_io_write_u16(uint16_t port, uint16_t data)
{
	biu_bus_begin(BS_IOW, SEG_NONE, port, data & 0xff, true, true);
	biu_bus_wait_finish();
	biu_bus_begin(BS_IOW, SEG_NONE, uint16_t(port + 1), data >> 8, true, false);
	biu_bus_wait_until_tx();
}

// read a byte from the queue: first byte of an instruction, or a later one; eu: taken by the
// execution unit (immediate data) rather than the decoder
uint8_t i8088cx_device::queue_read(bool first, bool eu)
{
	if (m_fetch_state == FS_DELAYED && m_q_len == 3)
		m_fetch_delay = 0;

	if (m_preload_valid)
	{
		m_preload_valid = false;
		m_last_queue_op = QS_FIRST;
		m_last_queue_byte = m_preload;
		biu_fetch_on_queue_read();
		return m_preload;
	}

	uint8_t data;
	if (m_q_len)
	{
		data = q_pop();
		biu_fetch_on_queue_read();
	}
	else
	{
		while (!m_q_len)
			cycle();
		data = q_pop();
	}
	m_queue_byte = data;
	m_queue_op = first ? QS_FIRST : QS_SUBSEQUENT;
	cycle();
	return data;
}

// correct the prefetch pointer back to the address of the next instruction byte
void i8088cx_device::corr()
{
	m_pc -= m_q_len;
	cycle();
}


//**************************************************************************
//  Decoding
//**************************************************************************

void i8088cx_device::decode()
{
	m_seg_override = SEG_NONE;
	m_rep_prefix = 0;
	m_opcode = queue_read(true, false);
	for (;;)
	{
		switch (m_opcode)
		{
		case 0x26: m_seg_override = ES; break;
		case 0x2e: m_seg_override = CS; break;
		case 0x36: m_seg_override = SS; break;
		case 0x3e: m_seg_override = DS; break;
		case 0xf2: case 0xf3: m_rep_prefix = m_opcode; break;
		case 0xf0: case 0xf1: break;
		default:
			goto done;
		}
		cycle();
		m_opcode = queue_read(true, false);
	}
done:
	m_inst = &s_decode[m_opcode];
	bool have_modrm = false;
	if (m_inst->grp)
	{
		read_modrm();
		have_modrm = true;
		m_inst = &s_decode[256 + (m_inst->grp - 1) * 8 + ((m_modrm >> 3) & 7)];
	}
	if (!(m_inst->gdr & GDR_NO_MODRM) && !have_modrm)
		read_modrm();

	m_word = !(((m_inst->gdr & GDR_W_VALID) && !(m_opcode & 1)) || (m_inst->gdr & GDR_FORCE_BYTE) || (m_opcode >= 0xb0 && m_opcode <= 0xb7));
	resolve(m_inst->op1, m_op1);
	resolve(m_inst->op2, m_op2);
}

void i8088cx_device::read_modrm()
{
	m_modrm = queue_read(false, false);
	m_disp = 0;
	if (m_modrm >= 0xc0)
		return;

	static const uint8_t pre_cost[8] = { 4, 5, 5, 4, 2, 2, 2, 2 };
	int const mod = m_modrm >> 6, rm = m_modrm & 7;
	cycle();
	if (!(mod == 0 && rm == 6))
		cycles(pre_cost[rm]);
	if (mod == 1)
		m_disp = int8_t(queue_read(false, false));
	else if (mod == 2 || rm == 6)
	{
		m_disp = queue_read(false, false);
		m_disp |= queue_read(false, false) << 8;
	}
	cycles((mod == 0) ? ((rm == 6) ? 1 : 0) : (mod == 1) ? 3 : 2);
}

void i8088cx_device::resolve(uint8_t tmpl, operand &op)
{
	bool const mem = m_modrm < 0xc0;
	switch (tmpl)
	{
	case OT_NONE: op = { OPR_NONE, 0 }; break;
	case OT_RM8: op = mem ? operand{ OPR_MEM8, 0 } : operand{ OPR_REG8, uint8_t(m_modrm & 7) }; break;
	case OT_RM16: op = mem ? operand{ OPR_MEM16, 0 } : operand{ OPR_REG16, uint8_t(m_modrm & 7) }; break;
	case OT_REG8: op = { OPR_REG8, uint8_t((m_modrm >> 3) & 7) }; break;
	case OT_REG16: op = { OPR_REG16, uint8_t((m_modrm >> 3) & 7) }; break;
	case OT_SREG: op = { OPR_REG16, uint8_t(ES + ((m_modrm >> 3) & 3)) }; break;
	case OT_IMM8: op = { OPR_IMM8, 0 }; break;
	case OT_IMM16: op = { OPR_IMM16, 0 }; break;
	case OT_IMM8S: op = { OPR_IMM8S, 0 }; break;
	case OT_REL8: op = { OPR_REL8, 0 }; break;
	case OT_REL16: op = { OPR_REL16, 0 }; break;
	case OT_OFS8: op = { OPR_OFS8, 0 }; break;
	case OT_OFS16: op = { OPR_OFS16, 0 }; break;
	case OT_FAR: op = { OPR_FAR, 0 }; break;
	default:
		if (tmpl >= OT_R8_AL && tmpl <= OT_R8_BH)
			op = { OPR_REG8, uint8_t(tmpl - OT_R8_AL) };
		else
			op = { OPR_REG16, uint8_t(tmpl - OT_R16_AX) };
		break;
	}
}

std::pair<uint8_t, uint16_t> i8088cx_device::calc_ea(uint8_t seg_override)
{
	int const mod = m_modrm >> 6, rm = m_modrm & 7;
	uint16_t offset;
	uint8_t seg = DS;
	switch (rm)
	{
	case 0: offset = m_r[BX] + m_r[SI]; break;
	case 1: offset = m_r[BX] + m_r[DI]; break;
	case 2: offset = m_r[BP] + m_r[SI]; seg = SS; break;
	case 3: offset = m_r[BP] + m_r[DI]; seg = SS; break;
	case 4: offset = m_r[SI]; break;
	case 5: offset = m_r[DI]; break;
	case 6:
		if (mod == 0)
			offset = 0;
		else
		{
			offset = m_r[BP];
			seg = SS;
		}
		break;
	default: offset = m_r[BX]; break;
	}
	offset += m_disp;
	m_last_ea = offset;
	return std::make_pair(seg_override != SEG_NONE ? seg_override : seg, offset);
}

// the effective address operand is read before the microcode routine starts
void i8088cx_device::load_operand()
{
	operand const *mem = nullptr;
	if (m_op1.type == OPR_MEM8 || m_op1.type == OPR_MEM16)
		mem = &m_op1;
	else if (m_op2.type == OPR_MEM8 || m_op2.type == OPR_MEM16)
		mem = &m_op2;

	if (!(m_inst->gdr & GDR_NO_LOAD_EA))
	{
		if (!mem)
			return;
		auto const [seg, offset] = calc_ea(m_seg_override);
		if (mem->type == OPR_MEM16)
			m_ea_opr = biu_read_u16(seg, offset);
		else
			m_ea_opr = biu_read_u8(seg, offset);
		cycles(2);
	}
	else if (!(m_inst->gdr & GDR_NO_MODRM) && mem)
		cycles(2);
}

void i8088cx_device::set_reg8(int r, uint8_t v)
{
	if (r & 4)
		m_r[r & 3] = (m_r[r & 3] & 0x00ff) | (v << 8);
	else
		m_r[r & 3] = (m_r[r & 3] & 0xff00) | v;
}

uint16_t i8088cx_device::read_operand(const operand &op)
{
	switch (op.type)
	{
	case OPR_IMM8:
		return queue_read(false, true);
	case OPR_IMM8S:
	case OPR_REL8:
		return uint16_t(int16_t(int8_t(queue_read(false, true))));
	case OPR_IMM16:
	case OPR_REL16:
	{
		uint16_t const lo = queue_read(false, true);
		return lo | (queue_read(false, true) << 8);
	}
	case OPR_OFS8:
	case OPR_OFS16:
	{
		uint16_t offset = queue_read(false, true);
		offset |= queue_read(false, true) << 8;
		uint8_t const seg = m_seg_override != SEG_NONE ? m_seg_override : DS;
		return (op.type == OPR_OFS8) ? biu_read_u8(seg, offset) : biu_read_u16(seg, offset);
	}
	case OPR_REG8:
		return get_reg8(op.reg);
	case OPR_REG16:
		return m_r[op.reg];
	case OPR_MEM8:
	case OPR_MEM16:
		return m_ea_opr;
	default:
		return 0;
	}
}

uint16_t i8088cx_device::read_operand16(const operand &op)
{
	switch (op.type)
	{
	case OPR_REG8:
		return (op.reg & 4) ? swapendian_int16(m_r[op.reg & 3]) : m_r[op.reg & 3];
	case OPR_MEM8:
		return m_ea_opr | 0xff00;
	default:
		return read_operand(op);
	}
}

void i8088cx_device::write_operand(const operand &op, uint16_t value)
{
	switch (op.type)
	{
	case OPR_OFS8:
	case OPR_OFS16:
	{
		uint16_t offset = queue_read(false, true);
		offset |= queue_read(false, true) << 8;
		cycle();
		uint8_t const seg = m_seg_override != SEG_NONE ? m_seg_override : DS;
		if (op.type == OPR_OFS8)
			biu_write_u8(seg, offset, value);
		else
			biu_write_u16(seg, offset, value);
		break;
	}
	case OPR_REG8:
		set_reg8(op.reg, value);
		break;
	case OPR_REG16:
		m_r[op.reg] = value;
		if (op.reg == SS)
			m_interrupt_inhibit = true;
		break;
	case OPR_MEM8:
	case OPR_MEM16:
	{
		auto const [seg, offset] = calc_ea(m_seg_override);
		if (op.type == OPR_MEM8)
			biu_write_u8(seg, offset, value);
		else
			biu_write_u16(seg, offset, value);
		break;
	}
	default:
		break;
	}
}

void i8088cx_device::write_operand16(const operand &op, uint16_t value)
{
	switch (op.type)
	{
	case OPR_MEM8:
	case OPR_MEM16:
	{
		auto const [seg, offset] = calc_ea(m_seg_override);
		biu_write_u16(seg, offset, value);
		break;
	}
	case OPR_OFS8:
		write_operand(operand{ OPR_OFS16, 0 }, value);
		break;
	default:
		write_operand(op, value);
		break;
	}
}

// returns segment, offset
std::pair<uint16_t, uint16_t> i8088cx_device::read_operand_farptr(const operand &op)
{
	if (op.type == OPR_MEM8 || op.type == OPR_MEM16)
	{
		uint16_t const offset = m_ea_opr;
		auto const [seg, ea] = calc_ea(m_seg_override);
		return std::make_pair(biu_read_u16(seg, ea + 2), offset);
	}
	// a register operand: the microcode uses the last effective address calculated
	uint8_t const seg = m_seg_override != SEG_NONE ? m_seg_override : DS;
	uint16_t const offset = biu_read_u16(seg, m_last_ea);
	return std::make_pair(biu_read_u16(seg, m_last_ea + 2), offset);
}

std::pair<uint16_t, uint16_t> i8088cx_device::read_operand_faraddr()
{
	uint16_t offset = queue_read(false, true);
	offset |= queue_read(false, true) << 8;
	uint16_t segment = queue_read(false, true);
	segment |= queue_read(false, true) << 8;
	return std::make_pair(segment, offset);
}


//**************************************************************************
//  ALU
//**************************************************************************

void i8088cx_device::set_szp8(uint8_t v)
{
	set_flag(F_SF, v & 0x80);
	set_flag(F_ZF, !v);
	set_flag(F_PF, parity(v));
}

void i8088cx_device::set_szp16(uint16_t v)
{
	set_flag(F_SF, v & 0x8000);
	set_flag(F_ZF, !v);
	set_flag(F_PF, parity(v & 0xff));
}

uint16_t i8088cx_device::alu(uint8_t op, uint16_t a, uint16_t b)
{
	uint32_t const mask = m_word ? 0xffff : 0xff;
	uint32_t const msb = m_word ? 0x8000 : 0x80;
	a &= mask;
	b &= mask;
	uint32_t r;
	switch (op)
	{
	case X_ADD:
	case X_ADC:
	case X_INC:
	{
		if (op == X_INC)
			b = 1;
		uint32_t const cin = (op == X_ADC && cf()) ? 1 : 0;
		r = a + b + cin;
		if (op != X_INC)
			set_flag(F_CF, r > mask);
		set_flag(F_OF, (a ^ r) & (b ^ r) & msb);
		set_flag(F_AF, (a ^ b ^ r) & 0x10);
		break;
	}
	case X_SUB:
	case X_SBB:
	case X_CMP:
	case X_DEC:
	case X_NEG:
	{
		if (op == X_DEC)
			b = 1;
		else if (op == X_NEG)
		{
			b = a;
			a = 0;
		}
		uint32_t const cin = (op == X_SBB && cf()) ? 1 : 0;
		r = a - b - cin;
		if (op == X_NEG)
			set_flag(F_CF, b != 0);
		else if (op != X_DEC)
			set_flag(F_CF, r > mask);
		set_flag(F_OF, (a ^ b) & (a ^ r) & msb);
		set_flag(F_AF, (a ^ b ^ r) & 0x10);
		break;
	}
	case X_AND:
	case X_OR:
	case X_XOR:
		r = (op == X_AND) ? (a & b) : (op == X_OR) ? (a | b) : (a ^ b);
		m_flags &= ~(F_CF | F_OF | F_AF);
		break;
	case X_NOT:
		return ~a & mask;
	default:
		return a;
	}
	r &= mask;
	set_szp(r, m_word);
	return (op == X_CMP) ? a : r;
}

uint16_t i8088cx_device::shift(uint8_t op, uint16_t a, uint8_t count)
{
	if (!count)
		return a;
	uint32_t const mask = m_word ? 0xffff : 0xff;
	uint32_t const msb = m_word ? 0x8000 : 0x80;
	uint32_t v = a & mask, prev = v;
	bool c = cf();

	switch (op)
	{
	case X_SETMO:
	case X_SETMOC:
		if (op == X_SETMOC && !(m_r[CX] & 0xff))
			return a;
		m_flags &= ~(F_CF | F_AF | F_OF);
		set_szp(mask, m_word);
		return mask;
	default:
		break;
	}

	for (int i = 0; i < count; i++)
	{
		prev = v;
		switch (op)
		{
		case X_ROL: c = v & msb; v = ((v << 1) | (c ? 1 : 0)) & mask; break;
		case X_ROR: c = v & 1; v = (v >> 1) | (c ? msb : 0); break;
		case X_RCL: { bool const n = v & msb; v = ((v << 1) | (c ? 1 : 0)) & mask; c = n; break; }
		case X_RCR: { bool const n = v & 1; v = (v >> 1) | (c ? msb : 0); c = n; break; }
		case X_SHL: c = v & msb; v = (v << 1) & mask; break;
		case X_SHR: c = v & 1; v >>= 1; break;
		case X_SAR: c = v & 1; v = (v >> 1) | (v & msb); break;
		default: break;
		}
	}
	set_flag(F_CF, c);
	set_flag(F_OF, (prev ^ v) & msb);
	switch (op)
	{
	case X_SHL:
		set_flag(F_AF, v & 0x10);
		set_szp(v, m_word);
		break;
	case X_SHR:
	case X_SAR:
		m_flags &= ~F_AF;
		set_szp(v, m_word);
		break;
	default:
		break;
	}
	return v;
}


//**************************************************************************
//  Microcode subroutines
//**************************************************************************

void i8088cx_device::reljmp(int16_t rel, bool jump)
{
	if (jump)
		cycle();
	biu_fetch_suspend();
	cycles(2);
	corr();
	m_pc += rel;
	cycle();
	biu_queue_flush();
	cycle();
}

void i8088cx_device::farcall(uint16_t cs, uint16_t ip, bool jump)
{
	if (jump)
		cycle();
	biu_fetch_suspend();
	cycles(2);
	corr();
	push_u16(m_r[CS]);
	cycle();
	m_r[CS] = cs;
	cycles(2);
	nearcall(ip);
}

void i8088cx_device::farcall2(uint16_t cs, uint16_t ip)
{
	cycles(2);
	corr();
	push_u16(m_r[CS]);
	cycle();
	m_r[CS] = cs;
	cycles(2);
	nearcall(ip);
}

void i8088cx_device::nearcall(uint16_t ip)
{
	uint16_t const ret = m_pc;
	cycle();
	m_pc = ip;
	biu_queue_flush();
	cycles(3);
	push_u16(ret);
}

void i8088cx_device::farret(bool far)
{
	cycle();
	m_pc = pop_u16();
	biu_fetch_suspend();
	cycles(2);
	if (far)
	{
		cycle();
		m_r[CS] = pop_u16();
		biu_queue_flush();
		cycles(2);
	}
	else
	{
		biu_queue_flush();
		cycles(2);
	}
}

void i8088cx_device::push_u16(uint16_t data)
{
	m_r[SP] -= 2;
	biu_write_u16(SS, m_r[SP], data);
}

void i8088cx_device::push_sized(uint16_t data)
{
	m_r[SP] -= 2;
	if (m_word)
		biu_write_u16(SS, m_r[SP], data);
	else
		biu_write_u8(SS, m_r[SP], data);
}

uint16_t i8088cx_device::pop_u16()
{
	uint16_t const data = biu_read_u16(SS, m_r[SP]);
	m_r[SP] += 2;
	return data;
}

void i8088cx_device::pop_flags()
{
	uint16_t const data = biu_read_u16(SS, m_r[SP]);
	bool const trap_was = m_flags & F_TF;
	bool const int_was = m_flags & F_IF;
	m_flags = (data & 0x0fd5) | 0xf002;
	if (!int_was && (m_flags & F_IF))
		m_interrupt_inhibit = true;
	if (!trap_was && (m_flags & F_TF))
		m_trap_enable_delay = 1;
	if (trap_was && !(m_flags & F_TF))
		m_trap_disable_delay = 1;
	m_r[SP] += 2;
}

void i8088cx_device::intr_routine(uint8_t vector, bool skip_first)
{
	if (!skip_first)
		cycle();
	cycles(2);
	uint16_t const new_ip = biu_read_u16(SEG_NONE, vector * 4);
	cycle();
	uint16_t const new_cs = biu_read_u16(SEG_NONE, vector * 4 + 2);
	biu_fetch_suspend();
	cycles(2);
	push_u16(m_flags);
	cycle();
	m_flags &= ~(F_IF | F_TF);
	cycle();
	farcall2(new_cs, new_ip);
}

void i8088cx_device::hw_interrupt()
{
	biu_inta();
	uint8_t const vector = uint8_t(m_data);
	biu_fetch_suspend();
	cycles(2);
	intr_routine(vector, false);
}

void i8088cx_device::int0() { cycles(2); intr_routine(0, true); }
void i8088cx_device::int1() { cycles(2); intr_routine(1, true); }
void i8088cx_device::int2() { cycles(2); intr_routine(2, true); }
void i8088cx_device::int3() { cycles(3); intr_routine(3, false); }

bool i8088cx_device::rep_start()
{
	if (!m_rep_init)
	{
		cycle();
		if (m_in_rep)
		{
			if (!m_r[CX])
			{
				cycles(4);
				rep_end();
				return false;
			}
			cycles(7);
		}
	}
	m_rep_init = true;
	return true;
}

void i8088cx_device::rep_end()
{
	m_rep_init = false;
	m_in_rep = false;
	m_rep_type = REP_NONE;
}

// an interrupt during a repeated string instruction: return to its last prefix byte
void i8088cx_device::rep_interrupt()
{
	biu_fetch_suspend();
	cycles(2);
	corr();
	cycle();
	biu_queue_flush();
	m_pc -= 2;
	rep_end();
}

void i8088cx_device::string_op()
{
	uint8_t const seg = m_seg_override != SEG_NONE ? m_seg_override : DS;
	int const step = (m_flags & F_DF) ? (m_word ? -2 : -1) : (m_word ? 2 : 1);
	switch (m_opcode & 0xfe)
	{
	case 0xaa: // STOS
		if (m_word)
			biu_write_u16(ES, m_r[DI], m_r[AX]);
		else
			biu_write_u8(ES, m_r[DI], m_r[AX]);
		m_r[DI] += step;
		break;
	case 0xac: // LODS
		if (m_word)
			m_r[AX] = biu_read_u16(seg, m_r[SI]);
		else
			set_reg8(0, biu_read_u8(seg, m_r[SI]));
		m_r[SI] += step;
		break;
	case 0xa4: // MOVS
	{
		uint16_t const data = m_word ? biu_read_u16(seg, m_r[SI]) : biu_read_u8(seg, m_r[SI]);
		cycle();
		if (m_word)
			biu_write_u16(ES, m_r[DI], data);
		else
			biu_write_u8(ES, m_r[DI], data);
		m_r[SI] += step;
		m_r[DI] += step;
		break;
	}
	case 0xae: // SCAS
	{
		cycles(2);
		uint16_t const data = m_word ? biu_read_u16(ES, m_r[DI]) : biu_read_u8(ES, m_r[DI]);
		cycles(3);
		alu(X_CMP, m_r[AX], data);
		m_r[DI] += step;
		break;
	}
	case 0xa6: // CMPS
	{
		cycle();
		uint16_t const src = m_word ? biu_read_u16(seg, m_r[SI]) : biu_read_u8(seg, m_r[SI]);
		cycles(2);
		uint16_t const dst = m_word ? biu_read_u16(ES, m_r[DI]) : biu_read_u8(ES, m_r[DI]);
		cycles(3);
		alu(X_CMP, src, dst);
		m_r[SI] += step;
		m_r[DI] += step;
		break;
	}
	}
}


//**************************************************************************
//  Multiplication and division, bit by bit as in the microcode
//**************************************************************************

namespace {

struct alu_res { uint16_t r; bool c, o, a; };

alu_res w_sub(bool word, uint16_t a, uint16_t b)
{
	uint32_t const mask = word ? 0xffff : 0xff, msb = word ? 0x8000 : 0x80;
	a &= mask;
	b &= mask;
	uint32_t const r = (a - b) & mask;
	return { uint16_t(r), a < b, bool((a ^ b) & (a ^ r) & msb), bool((a ^ b ^ r) & 0x10) };
}

alu_res w_add(bool word, uint16_t a, uint16_t b, bool cin)
{
	uint32_t const mask = word ? 0xffff : 0xff, msb = word ? 0x8000 : 0x80;
	a &= mask;
	b &= mask;
	uint32_t const r = a + b + (cin ? 1 : 0);
	return { uint16_t(r & mask), r > mask, bool((a ^ r) & (b ^ r) & msb), bool((a ^ b ^ r) & 0x10) };
}

// rotate through carry by one; returns the new value and sets carry to the bit shifted out
uint16_t w_rcl(bool word, uint16_t v, bool &carry)
{
	uint32_t const mask = word ? 0xffff : 0xff, msb = word ? 0x8000 : 0x80;
	v &= mask;
	bool const out = v & msb;
	v = ((v << 1) | (carry ? 1 : 0)) & mask;
	carry = out;
	return v;
}

uint16_t w_rcr(bool word, uint16_t v, bool &carry)
{
	uint32_t const mask = word ? 0xffff : 0xff, msb = word ? 0x8000 : 0x80;
	v &= mask;
	bool const out = v & 1;
	v = (v >> 1) | (carry ? msb : 0);
	carry = out;
	return v;
}

} // anonymous namespace

// CORX: multiply tmpb by tmpc, giving tmpa:tmpc
std::pair<uint16_t, uint16_t> i8088cx_device::corx(bool word, uint16_t b, uint16_t c, bool carry)
{
	uint16_t tmpa = 0, tmpc = w_rcr(word, c, carry);
	int counter = (word ? 16 : 8) - 1;
	cycles(2);
	for (;;)
	{
		cycle();
		if (carry)
		{
			alu_res const s = w_add(word, tmpa, b, false);
			tmpa = s.r;
			carry = s.c;
			cycles(2);
		}
		else
			cycle();
		tmpa = w_rcr(word, tmpa, carry);
		tmpc = w_rcr(word, tmpc, carry);
		cycles(3);
		if (!counter)
			break;
		counter--;
		cycle();
	}
	cycles(2);
	return std::make_pair(tmpa, tmpc);
}

// CORD: divide tmpa:tmpc by tmpb; false on overflow
bool i8088cx_device::cord(bool word, uint16_t a, uint16_t b, uint16_t c, uint16_t &quot, uint16_t &rem, bool &carry)
{
	uint16_t const mask = word ? 0xffff : 0xff;
	uint16_t tmpa = a & mask, tmpc = c & mask;
	b &= mask;
	int counter = word ? 16 : 8;

	auto const sub_flags = [this, word, b] (uint16_t x)
	{
		alu_res const s = w_sub(word, x, b);
		set_flag(F_AF, s.a);
		set_flag(F_OF, s.o);
		set_flag(F_CF, s.c);
		set_szp(s.r, word);
		return s;
	};

	alu_res s = sub_flags(tmpa);
	carry = s.c;
	cycles(3);
	if (!carry)
	{
		cycle();
		return false;
	}
	while (counter > 0)
	{
		tmpc = w_rcl(word, tmpc, carry);
		tmpa = w_rcl(word, tmpa, carry);
		cycles(4);
		if (carry)
		{
			cycles(3);
			carry = false;
			tmpa = w_sub(word, tmpa, b).r;
			if (--counter > 0)
			{
				cycle();
				continue;
			}
			cycles(2);
		}
		else
		{
			s = sub_flags(tmpa);
			carry = s.c;
			cycles(2);
			if (!carry)
			{
				cycles(2);
				tmpa = s.r;
				if (--counter > 0)
				{
					cycle();
					continue;
				}
				cycles(2);
			}
			else
			{
				cycle();
				if (--counter > 0)
				{
					cycle();
					continue;
				}
			}
		}
	}
	tmpc = w_rcl(word, tmpc, carry);
	w_rcl(word, tmpc, carry);
	set_flag(F_CF, carry);
	cycles(4);
	quot = tmpc;
	rem = tmpa;
	return true;
}

// NEGATE: make the operands positive, counting the sign changes in neg
void i8088cx_device::cor_negate(bool word, uint16_t &a, uint16_t &b, uint16_t &c, bool &carry, bool &neg, bool skip)
{
	uint16_t const msb = word ? 0x8000 : 0x80;
	a &= word ? 0xffff : 0xff;
	if (!skip)
	{
		bool const cc = c != 0;
		c = uint16_t(-c);
		a = cc ? uint16_t(~a) : uint16_t(-a);
		cycles(5);
		neg = !neg;
	}
	carry = b & msb;
	set_flag(F_CF, carry);
	cycles(3);
	if (!carry)
		cycles(3);
	else
	{
		b = uint16_t(-b);
		neg = !neg;
		cycles(2);
	}
}

void i8088cx_device::mul(bool word, bool sign, bool negate, uint16_t op, uint16_t &hi, uint16_t &lo)
{
	uint16_t const msb = word ? 0x8000 : 0x80;
	uint16_t tmpc = word ? m_r[AX] : (m_r[AX] & 0xff);
	bool carry = tmpc & msb;
	uint16_t tmpb = op;
	uint16_t tmpa;
	cycles(2);
	if (sign)
	{
		uint16_t const sigma = uint16_t(-tmpc);
		cycles(3);
		if (carry)
		{
			tmpc = sigma;
			negate = !negate;
			cycles(3);
		}
		else
			cycle();
		uint16_t zero = 0;
		cor_negate(word, zero, tmpb, tmpc, carry, negate, true);
	}
	cycles(2);
	std::tie(tmpa, tmpc) = corx(word, tmpb, tmpc, carry);
	cycle();
	if (negate)
	{
		cycle();
		uint16_t b2 = tmpb;
		bool c2, n2 = negate;
		cor_negate(word, tmpa, b2, tmpc, c2, n2, false);
	}
	cycle();
	if (sign)
	{
		cycle();
		carry = tmpc & msb;
		alu_res const s = w_add(true, tmpa, 0, carry);
		cycles(3);
		set_flag(F_AF, s.a);
		set_szp16(s.r);
		if (!s.r)
		{
			m_flags &= ~(F_CF | F_OF);
			cycles(4);
		}
		else
		{
			m_flags |= F_CF | F_OF;
			cycles(3);
		}
		cycles(2);
	}
	else
	{
		cycles(6);
		if (!tmpa)
		{
			m_flags &= ~(F_CF | F_OF);
			cycles(4);
		}
		else
		{
			m_flags |= F_CF | F_OF;
			cycles(3);
		}
	}
	hi = tmpa;
	lo = tmpc;
}

// false on divide error
bool i8088cx_device::div(bool word, bool sign, bool negate, uint16_t hi, uint16_t lo, uint16_t op, uint16_t &quot, uint16_t &rem)
{
	uint16_t const msb = word ? 0x8000 : 0x80;
	uint16_t tmpa = hi, tmpc = lo, tmpb = op;
	bool carry;
	cycles(3);
	if (sign)
	{
		cycle();
		// PREIDIV
		carry = tmpa & msb;
		cycles(2);
		if (!carry)
		{
			cycle();
			cor_negate(word, tmpa, tmpb, tmpc, carry, negate, true);
		}
		else
			cor_negate(word, tmpa, tmpb, tmpc, carry, negate, false);
	}
	cycles(2);
	uint16_t q, r;
	if (!cord(word, tmpa, tmpb, tmpc, q, r, carry))
		return false;
	tmpc = q;
	tmpa = r;
	uint16_t sigma = ~tmpc;
	tmpb = hi;
	cycles(2);
	if (sign)
	{
		cycle();
		// POSTIDIV
		tmpa &= word ? 0xffff : 0xff;
		cycle();
		if (!carry)
		{
			cycle();
			return false;
		}
		carry = tmpb & msb;
		uint16_t const neg = uint16_t(-tmpa);
		cycles(3);
		if (carry)
			tmpa = neg;
		cycle();
		sigma = tmpc + 1;
		cycles(2);
		if (!negate)
			sigma = ~tmpc;
		cycle();
		m_flags &= ~(F_CF | F_OF);
		cycles(2);
	}
	quot = sigma;
	rem = tmpa;
	return true;
}


//**************************************************************************
//  Execution
//**************************************************************************

void i8088cx_device::execute()
{
	m_jumped = false;
	m_divide_error = false;
	if (m_trap_enable_delay)
		m_trap_enable_delay--;
	if (m_trap_disable_delay)
		m_trap_disable_delay--;

	if (m_last_queue_op == QS_FIRST)
		cycle();

	if (m_rep_prefix)
	{
		uint8_t type = REP_NONE;
		switch (m_inst->routine)
		{
		case R_STOS: case R_LODS: case R_MOVS:
			type = REP_REP;
			break;
		case R_CMPS_SCAS:
			type = (m_rep_prefix == 0xf2) ? REP_REPNE : REP_REPE;
			break;
		case R_MUL8: case R_MUL16: case R_DIV8: case R_DIV16:
			type = REP_MULDIV;
			break;
		}
		if (type != REP_NONE)
		{
			m_in_rep = true;
			m_rep_type = type;
		}
	}

	m_interrupt_inhibit = false;
	uint8_t const xi = m_inst->xi;
	auto const is_mem = [] (const operand &op) { return op.type == OPR_MEM8 || op.type == OPR_MEM16; };

	switch (m_inst->routine)
	{
	case R_MOV_RM:
	{
		uint16_t const v = read_operand(m_op2);
		if (is_mem(m_op1))
			cycles(2);
		write_operand(m_op1, v);
		break;
	}

	case R_LEA:
		if (is_mem(m_op2))
			write_operand16(m_op1, calc_ea(SEG_NONE).second);
		else
			write_operand16(m_op1, m_last_ea);
		break;

	case R_ALU_RM:
	{
		uint16_t const a = read_operand(m_op1);
		uint16_t const b = read_operand(m_op2);
		cycle();
		uint16_t const r = alu(xi, a, b);
		if (xi != X_CMP)
		{
			if (is_mem(m_op1))
				cycles(2);
			write_operand(m_op1, r);
		}
		break;
	}

	case R_ALU_RM_IMM:
	{
		uint16_t const a = read_operand(m_op1);
		uint16_t const b = read_operand(m_op2);
		if (!m_word || m_opcode == 0x83)
			cycle();
		uint16_t const r = alu(xi, a, b);
		if (is_mem(m_op1))
			cycle();
		if (xi != X_CMP)
			write_operand(m_op1, r);
		break;
	}

	case R_MOV_RM_IMM:
	{
		uint16_t const v = read_operand(m_op2);
		if (!m_word)
			cycle();
		if (is_mem(m_op1))
			cycle();
		write_operand(m_op1, v);
		break;
	}

	case R_ALU_ACC_IMM:
	{
		uint16_t const a = read_operand(m_op1);
		uint16_t const b = read_operand(m_op2);
		if (!m_word)
			cycle();
		set_acc(alu(xi, a, b));
		break;
	}

	case R_MOV_REG_IMM:
	{
		uint16_t const v = read_operand(m_op2);
		if (!(m_opcode & 8))
			cycle();
		write_operand(m_op1, v);
		break;
	}

	case R_INCDEC_RM:
	{
		uint16_t const r = alu(xi, read_operand(m_op1), 0);
		cycle();
		if (is_mem(m_op1))
			cycle();
		write_operand(m_op1, r);
		break;
	}

	case R_PUSH_RM:
	{
		uint16_t v = read_operand(m_op1);
		cycles(3);
		if (m_op1.type == OPR_REG16 && m_op1.reg == SP)
			v -= 2;
		push_sized(v);
		break;
	}

	case R_PUSH_REG:
		cycles(3);
		m_r[SP] -= 2;
		biu_write_u16(SS, m_r[SP], m_r[m_opcode & 7]);
		break;

	case R_PUSH_SREG:
		cycles(3);
		push_u16(m_r[ES + ((m_opcode >> 3) & 3)]);
		break;

	case R_PUSHF:
		cycles(3);
		push_u16(m_flags);
		break;

	case R_POP_REG:
	{
		uint16_t const v = biu_read_u16(SS, m_r[SP]);
		if ((m_opcode & 7) == SP)
			m_r[SP] = v;
		else
		{
			m_r[m_opcode & 7] = v;
			m_r[SP] += 2;
		}
		break;
	}

	case R_POP_SREG:
		write_operand16(m_op1, pop_u16());
		break;

	case R_POPF:
		pop_flags();
		break;

	case R_POP_RM:
	{
		cycle();
		uint16_t const v = pop_u16();
		cycle();
		if (is_mem(m_op1))
			cycles(2);
		write_operand16(m_op1, v);
		break;
	}

	case R_NOT:
	case R_NEG:
	{
		uint16_t const r = alu(xi, read_operand(m_op1), 0);
		cycles(is_mem(m_op1) ? 2 : 1);
		write_operand(m_op1, r);
		break;
	}

	case R_CBW:
		m_r[AX] = uint16_t(int16_t(int8_t(m_r[AX] & 0xff)));
		break;

	case R_CWD:
		cycles(3);
		if (m_r[AX] & 0x8000)
		{
			cycle();
			m_r[DX] = 0xffff;
		}
		else
			m_r[DX] = 0;
		break;

	case R_MOV_ACC_MOFS:
		set_acc(read_operand(m_op2));
		break;

	case R_MOV_MOFS_ACC:
		write_operand(m_op1, m_r[AX]);
		break;

	case R_CALLF_RM:
		if (is_mem(m_op1))
		{
			cycle();
			auto const [segment, offset] = read_operand_farptr(m_op1);
			farcall(segment, offset, true);
		}
		else
		{
			uint8_t const seg = m_seg_override != SEG_NONE ? m_seg_override : DS;
			cycle();
			uint16_t const segment = biu_read_u16(seg, 4);
			cycle();
			biu_fetch_suspend();
			cycles(2);
			corr();
			cycle();
			push_u16(m_r[CS]);
			uint16_t const next = m_pc;
			m_r[CS] = segment;
			cycles(3);
			biu_queue_flush();
			cycles(3);
			push_u16(next);
		}
		m_jumped = true;
		break;

	case R_CALLF_IMM:
	{
		auto const [segment, offset] = read_operand_faraddr();
		farcall(segment, offset, true);
		m_jumped = true;
		break;
	}

	case R_CALL_RM:
	{
		uint16_t const target = read_operand16(m_op1);
		if (!is_mem(m_op1))
			cycle();
		biu_fetch_suspend();
		cycles(2);
		corr();
		cycle();
		uint16_t const ret = m_pc;
		m_pc = target;
		biu_queue_flush();
		cycles(3);
		push_sized(ret);
		m_jumped = true;
		break;
	}

	case R_CALL_REL:
	{
		uint16_t const rel = read_operand16(m_op1);
		biu_fetch_suspend();
		cycles(2);
		corr();
		cycle();
		uint16_t const ret = m_pc;
		m_pc = ret + rel;
		biu_queue_flush();
		cycles(3);
		push_u16(ret);
		m_jumped = true;
		break;
	}

	case R_XCHG_ACC:
	{
		int const reg = m_opcode & 7;
		uint16_t const v = m_r[reg];
		uint16_t const ax = m_r[AX];
		cycle();
		m_r[AX] = v;
		m_r[reg] = ax;
		break;
	}

	case R_SHIFT1:
	{
		uint16_t const r = shift(xi, read_operand(m_op1), 1);
		if (is_mem(m_op1))
			cycles(2);
		write_operand(m_op1, r);
		break;
	}

	case R_SHIFTCL:
	{
		uint16_t const v = read_operand(m_op1);
		uint8_t const count = m_r[CX] & 0xff;
		cycles(6);
		cycles(4 * count);
		if (is_mem(m_op1))
			cycle();
		write_operand(m_op1, shift(xi, v, count));
		break;
	}

	case R_TEST_RM:
	{
		uint16_t const a = read_operand(m_op1);
		uint16_t const b = read_operand(m_op2);
		alu(X_AND, a, b);
		cycle();
		break;
	}

	case R_TEST_RM_IMM:
	{
		// with a register operand, the immediate data is read a clock later
		bool const mem = is_mem(m_op1);
		if (!mem)
			cycle();
		uint16_t const a = read_operand(m_op1);
		uint16_t const b = read_operand(m_op2);
		if (!m_word)
			cycle();
		if (mem)
			cycle();
		alu(X_AND, a, b);
		break;
	}

	case R_TEST_ACC_IMM:
	{
		uint16_t const a = m_r[AX];
		uint16_t const b = read_operand(m_op2);
		if (!m_word)
			cycle();
		alu(X_AND, a, b);
		break;
	}

	case R_SALC:
		cycle();
		if (cf())
		{
			cycle();
			set_reg8(0, 0xff);
		}
		else
			set_reg8(0, 0);
		break;

	case R_XCHG_RM:
	{
		uint16_t const a = read_operand(m_op1);
		uint16_t const b = read_operand(m_op2);
		cycles(2);
		if (is_mem(m_op2))
			cycles(2);
		write_operand(m_op2, a);
		write_operand(m_op1, b);
		break;
	}

	case R_IN_IMM:
	{
		uint8_t const port = read_operand(m_op2);
		cycle();
		set_acc(m_word ? biu_io_read_u16(port) : biu_io_read_u8(port));
		break;
	}

	case R_OUT_IMM:
	{
		uint8_t const port = read_operand(m_op1);
		uint16_t const v = read_operand(m_op2);
		cycles(2);
		if (m_word)
			biu_io_write_u16(port, v);
		else
			biu_io_write_u8(port, v);
		break;
	}

	case R_IN_DX:
		set_acc(m_word ? biu_io_read_u16(m_r[DX]) : biu_io_read_u8(m_r[DX]));
		break;

	case R_OUT_DX:
	{
		uint16_t const v = read_operand(m_op2);
		cycle();
		if (m_word)
			biu_io_write_u16(m_r[DX], v);
		else
			biu_io_write_u8(m_r[DX], v);
		break;
	}

	case R_RET:
		m_pc = pop_u16();
		biu_fetch_suspend();
		cycle();
		biu_queue_flush();
		cycles(2);
		m_jumped = true;
		break;

	case R_RETF:
		cycle();
		farret(true);
		m_jumped = true;
		break;

	case R_IRET:
		cycle();
		farret(true);
		pop_flags();
		cycle();
		m_jumped = true;
		break;

	case R_RET_IMM:
	{
		uint16_t const disp = read_operand16(m_op1);
		farret(m_opcode & 0x08);
		cycle();
		m_r[SP] += disp;
		m_jumped = true;
		break;
	}

	case R_JMP_REL:
	{
		uint16_t const rel = read_operand(m_op1);
		reljmp(int16_t(rel), !m_word);
		m_jumped = true;
		break;
	}

	case R_JMP_RM:
	{
		uint16_t const target = read_operand16(m_op1);
		if (!is_mem(m_op1))
			cycle();
		biu_fetch_suspend();
		cycle();
		m_pc = target;
		biu_queue_flush();
		m_jumped = true;
		break;
	}

	case R_JMPF_RM:
		if (is_mem(m_op1))
		{
			cycle();
			biu_fetch_suspend();
			cycle();
			auto const [segment, offset] = read_operand_farptr(m_op1);
			m_r[CS] = segment;
			m_pc = offset;
			biu_queue_flush();
		}
		else
		{
			uint8_t const seg = m_seg_override != SEG_NONE ? m_seg_override : DS;
			cycle();
			biu_fetch_suspend();
			cycle();
			m_r[CS] = biu_read_u16(seg, 4);
			biu_queue_flush();
		}
		m_jumped = true;
		break;

	case R_JMPF_IMM:
	{
		auto const [segment, offset] = read_operand_faraddr();
		biu_fetch_suspend();
		cycles(2);
		m_r[CS] = segment;
		m_pc = offset;
		biu_queue_flush();
		cycle();
		m_jumped = true;
		break;
	}

	case R_JCC:
	{
		bool const o = m_flags & F_OF, c = m_flags & F_CF, z = m_flags & F_ZF, s = m_flags & F_SF, p = m_flags & F_PF;
		bool taken;
		switch ((m_opcode >> 1) & 7)
		{
		case 0: taken = o; break;
		case 1: taken = c; break;
		case 2: taken = z; break;
		case 3: taken = c || z; break;
		case 4: taken = s; break;
		case 5: taken = p; break;
		case 6: taken = s != o; break;
		default: taken = z || (s != o); break;
		}
		if (m_opcode & 1)
			taken = !taken;
		uint8_t const rel = read_operand(m_op1);
		cycle();
		if (taken)
		{
			reljmp(int8_t(rel), true);
			m_jumped = true;
		}
		break;
	}

	case R_MOV_SREG:
		if (is_mem(m_op1))
			cycle();
		write_operand(m_op1, read_operand(m_op2));
		break;

	case R_LES:
	case R_LDS:
	{
		cycles(2);
		auto const [segment, offset] = read_operand_farptr(m_op2);
		write_operand16(m_op1, offset);
		m_r[(m_inst->routine == R_LES) ? ES : DS] = segment;
		break;
	}

	case R_WAIT:
		break;

	case R_SAHF:
		cycles(2);
		m_flags = (m_flags & ~(F_CF | F_PF | F_AF | F_ZF | F_SF)) | ((m_r[AX] >> 8) & (F_CF | F_PF | F_AF | F_ZF | F_SF));
		break;

	case R_LAHF:
		set_reg8(4, m_flags & 0xff);
		break;

	case R_ESC:
		break;

	case R_XLAT:
	{
		uint8_t const seg = m_seg_override != SEG_NONE ? m_seg_override : DS;
		uint16_t const offset = m_r[BX] + (m_r[AX] & 0xff);
		cycles(3);
		set_reg8(0, biu_read_u8(seg, offset));
		break;
	}

	case R_STOS:
		if (rep_start())
		{
			string_op();
			cycles(2);
			if (m_in_rep)
			{
				cycle();
				if (m_intr_pending || (m_flags & F_TF))
				{
					cycle();
					rep_interrupt();
				}
				cycle();
				m_r[CX]--;
				if (!m_r[CX])
					rep_end();
				else
					cycle();
			}
			else
				cycle();
		}
		break;

	case R_CMPS_SCAS:
		if (rep_start())
		{
			string_op();
			if (m_in_rep)
			{
				bool end = false;
				cycle();
				m_r[CX]--;
				if ((m_rep_type == REP_REPNE && (m_flags & F_ZF)) || (m_rep_type == REP_REPE && !(m_flags & F_ZF)))
				{
					rep_end();
					cycle();
					end = true;
				}
				if (!end)
				{
					cycle();
					if (m_intr_pending || (m_flags & F_TF))
					{
						cycle();
						rep_interrupt();
					}
					cycle();
					if (!m_r[CX])
						rep_end();
					else
						cycle();
				}
			}
			else
				cycle();
		}
		break;

	case R_MOVS:
		if (rep_start())
		{
			string_op();
			cycles(2);
			if (m_in_rep)
			{
				m_r[CX]--;
				if (m_intr_pending || (m_flags & F_TF))
				{
					cycles(2);
					rep_interrupt();
				}
				else
				{
					cycles(2);
					if (!m_r[CX])
						rep_end();
					else
						cycle();
				}
			}
			else
				cycle();
		}
		break;

	case R_LODS:
		if (rep_start())
		{
			string_op();
			cycles(3);
			if (m_in_rep)
			{
				cycles(2);
				m_r[CX]--;
				if (m_intr_pending || (m_flags & F_TF))
				{
					cycle();
					rep_interrupt();
				}
				else
				{
					cycle();
					if (!m_r[CX])
						rep_end();
					else
						cycle();
				}
			}
		}
		break;

	case R_JCXZ:
	{
		cycles(2);
		uint8_t const rel = read_operand(m_op1);
		cycle();
		if (!m_r[CX])
		{
			reljmp(int8_t(rel), true);
			m_jumped = true;
		}
		break;
	}

	case R_LOOPZ:
	{
		m_r[CX]--;
		cycles(2);
		bool const ne = m_opcode & 1;
		uint8_t const rel = read_operand(m_op1);
		if (ne != bool(m_flags & F_ZF))
			cycle();
		else if (m_r[CX])
		{
			cycle();
			reljmp(int8_t(rel), true);
			m_jumped = true;
		}
		break;
	}

	case R_LOOP:
	{
		m_r[CX]--;
		cycles(2);
		uint8_t const rel = read_operand(m_op1);
		if (m_r[CX])
		{
			reljmp(int8_t(rel), true);
			m_jumped = true;
		}
		else
			cycle();
		break;
	}

	case R_DAA_DAS:
	{
		cycles(2);
		uint8_t const al = m_r[AX] & 0xff;
		bool const old_cf = cf(), old_af = m_flags & F_AF;
		uint8_t const check = old_af ? 0x9f : 0x99;
		bool of;
		uint8_t v = al;
		if (xi == X_DAA)
		{
			of = old_cf ? (al >= 0x1a && al <= 0x7f) : (al >= 0x7a && al <= 0x7f);
			bool const af = ((al & 0x0f) > 9) || old_af;
			if (af)
				v += 6;
			bool const c = (al > check) || old_cf;
			if (c)
				v += 0x60;
			set_flag(F_AF, af);
			set_flag(F_CF, c);
		}
		else
		{
			if (!old_af && !old_cf)
				of = al >= 0x9a && al <= 0xdf;
			else if (old_af && !old_cf)
				of = (al >= 0x80 && al <= 0x85) || (al >= 0xa0 && al <= 0xe5);
			else if (!old_af)
				of = al >= 0x80 && al <= 0xdf;
			else
				of = al >= 0x80 && al <= 0xe5;
			bool const af = ((al & 0x0f) > 9) || old_af;
			if (af)
				v -= 6;
			bool const c = (al > check) || old_cf;
			if (c)
				v -= 0x60;
			set_flag(F_AF, af);
			set_flag(F_CF, c);
		}
		set_flag(F_OF, of);
		set_reg8(0, v);
		set_szp8(v);
		break;
	}

	case R_AAA_AAS:
	{
		cycles(6);
		uint8_t const al = m_r[AX] & 0xff;
		bool const old_af = m_flags & F_AF;
		uint8_t new_al;
		if (((al & 0x0f) > 9) || old_af)
		{
			new_al = (xi == X_AAA) ? uint8_t(al + 6) : uint8_t(al - 6);
			set_reg8(4, (m_r[AX] >> 8) + ((xi == X_AAA) ? 1 : -1));
			m_flags |= F_AF | F_CF;
		}
		else
		{
			new_al = al;
			m_flags &= ~(F_AF | F_CF);
			cycle();
		}
		set_reg8(0, new_al & 0x0f);
		set_flag(F_ZF, !new_al);
		set_flag(F_PF, parity(new_al));
		if (xi == X_AAA)
		{
			set_flag(F_OF, al >= 0x7a && al <= 0x7f);
			set_flag(F_SF, al >= 0x7a && al <= 0xf9);
		}
		else
		{
			set_flag(F_OF, old_af && al >= 0x80 && al <= 0x85);
			set_flag(F_SF, (!old_af && al >= 0x80) || (old_af && (al <= 0x05 || al >= 0x86)));
		}
		break;
	}

	case R_MUL8:
	case R_MUL16:
	{
		uint16_t const v = read_operand(m_op1);
		uint16_t hi, lo;
		mul(m_word, xi == X_IMUL, m_rep_prefix != 0, v, hi, lo);
		if (m_word)
		{
			m_r[AX] = lo;
			m_r[DX] = hi;
		}
		else
			m_r[AX] = (hi << 8) | (lo & 0xff);
		if (xi != X_IMUL)
		{
			if (m_word)
				set_szp16(m_r[DX]);
			else
				set_szp8(m_r[AX] >> 8);
			m_flags &= ~F_AF;
		}
		if (!is_mem(m_op1))
			cycle();
		break;
	}

	case R_DIV8:
	case R_DIV16:
	{
		uint16_t const v = read_operand(m_op1);
		if (!is_mem(m_op1))
			cycle();
		uint16_t quot, rem;
		bool ok;
		if (m_word)
			ok = div(true, xi == X_IDIV, m_rep_prefix != 0, m_r[DX], m_r[AX], v, quot, rem);
		else
			ok = div(false, xi == X_IDIV, m_rep_prefix != 0, m_r[AX] >> 8, m_r[AX] & 0xff, v, quot, rem);
		if (ok)
		{
			if (m_word)
			{
				m_r[AX] = quot;
				m_r[DX] = rem;
			}
			else
				m_r[AX] = ((rem & 0xff) << 8) | (quot & 0xff);
		}
		else
		{
			int0();
			m_divide_error = true;
		}
		break;
	}

	case R_AAD:
	{
		uint8_t const imm = read_operand(m_op1);
		cycles(3);
		uint16_t const product = corx(false, m_r[AX] >> 8, imm, false).second;
		uint8_t const al = alu(X_ADD, m_r[AX] & 0xff, product);
		m_r[AX] = al;
		cycles(2);
		set_szp8(al);
		break;
	}

	case R_AAM:
	{
		uint8_t const imm = read_operand(m_op1);
		cycles(3);
		uint16_t quot, rem;
		bool carry;
		if (cord(false, 0, imm, m_r[AX] & 0xff, quot, rem, carry))
		{
			m_r[AX] = ((~quot & 0xff) << 8) | (rem & 0xff);
			cycle();
			set_szp8(rem);
			m_flags &= ~(F_CF | F_AF | F_OF);
		}
		else
		{
			set_szp8(0);
			m_flags &= ~(F_CF | F_AF | F_OF);
			int0();
			m_jumped = true;
			m_divide_error = true;
		}
		break;
	}

	case R_INCDEC_REG:
		m_r[m_opcode & 7] = alu(xi, m_r[m_opcode & 7], 0);
		break;

	case R_INT_IMM:
		intr_routine(read_operand(m_op1), false);
		m_jumped = true;
		break;

	case R_INTO:
		cycles(2);
		if (m_flags & F_OF)
		{
			cycles(2);
			intr_routine(4, false);
			m_jumped = true;
		}
		break;

	case R_INT3:
		int3();
		m_jumped = true;
		break;

	case R_MISC:
		switch (m_opcode)
		{
		case 0xf4: // HLT
			if (m_bus_latch == BS_PASV && m_t == T_1)
				cycle();
			m_fetch_state = FS_HALTED;
			biu_bus_wait_finish();
			if (m_intr && interrupts_enabled())
				cycles(2);
			else
			{
				m_halted = true;
				biu_halt();
			}
			break;
		case 0xf5: m_flags ^= F_CF; break;
		case 0xf8: m_flags &= ~F_CF; break;
		case 0xf9: m_flags |= F_CF; break;
		case 0xfa: m_flags &= ~F_IF; break;
		case 0xfb: m_flags |= F_IF; break;
		case 0xfc: m_flags &= ~F_DF; break;
		case 0xfd: m_flags |= F_DF; break;
		default: break;
		}
		break;
	}

	if (!m_in_rep)
		m_rep_init = false;
	else if (m_rep_type == REP_MULDIV)
		m_in_rep = false;
}

// one instruction, or one iteration of a repeated string instruction
void i8088cx_device::step()
{
	if (!m_in_rep)
	{
		m_instr_ip = ip();
		decode();
		load_operand();
	}
	execute();
	m_intr_pending = false;
}

// between instructions: interrupts, then the first byte of the next instruction
void i8088cx_device::step_finish()
{
	if (m_nmi_pending && !m_in_rep)
	{
		m_nmi_pending = false;
		m_halted = false;
		int2();
	}
	else if ((m_intr || m_nmi_pending) && (interrupts_enabled() || m_nmi_pending))
	{
		if (m_in_rep)
			m_intr_pending = true;
		else
		{
			m_halted = false;
			hw_interrupt();
			biu_fetch_next();
		}
	}
	else if (!m_in_rep && trap_enabled())
	{
		m_halted = false;
		int1();
	}
	else if (!m_halted)
		biu_fetch_next();
}

void i8088cx_device::execute_run()
{
	// clocks since the start of the machine, for the refresh schedule
	m_clock = attotime_to_cycles(local_time() + attotime::from_ticks(1, clock() * 2));

	while (m_icount > 0)
	{
		if (m_halted)
		{
			if (m_nmi_pending || (m_intr && interrupts_enabled()))
				step_finish();
			else
				cycle();
			continue;
		}
		if (!m_in_rep)
			debugger_instruction_hook(linear(CS, ip()));
		step();
		step_finish();
	}
}


//**************************************************************************
//  Test interface
//**************************************************************************

void i8088cx_device::test_setup(const uint16_t *regs, uint16_t ip, uint16_t flags, const uint8_t *queue, int queue_len)
{
	device_reset();
	std::copy_n(regs, 12, m_r);
	m_flags = flags;

	// the reset sequence, starting at CS:IP with the given bytes already in the queue
	m_pc = ip;
	q_flush();
	m_t = T_I;
	m_ta = TA_D;
	m_bus_status = m_bus_latch = m_pl_status = BS_PASV;
	m_fetch_state = FS_NORMAL;
	m_queue_op = m_last_queue_op = QS_IDLE;
	m_ale = false;
	cycle();
	biu_fetch_suspend();
	cycles(2);
	if (queue_len)
	{
		for (int i = 0; i < queue_len && i < 4; i++)
		{
			q_push(queue[i]);
			m_pc++;
		}
	}
	else
		biu_queue_flush();
	cycles(3);
}

void i8088cx_device::test_step()
{
	step();
}

void i8088cx_device::test_finish()
{
	step_finish();
}

void i8088cx_device::test_get(uint16_t *regs, uint16_t &ip_out, uint16_t &flags) const
{
	std::copy_n(m_r, 12, regs);
	ip_out = ip();
	flags = m_flags;
}

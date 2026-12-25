// license: BSD-3-Clause
// copyright-holders: Dirk Best
/***************************************************************************

    DIMM "Dual In-line Memory Module"

***************************************************************************/

#include "emu.h"
#include "modules.h"
#include "dimm.h"


//**************************************************************************
//  SDR SDRAM
//**************************************************************************

// Vanguard VS46417801BTGC-8L
// 32 MB (2 MB x8), 2 Ranks, 64-bit Non-ECC
// PC100 3-2-2-5
// PC66 2-2-2-4

class vanguard_vs46417801btgc_8l_device : public spd_dimm_device
{
public:
	vanguard_vs46417801btgc_8l_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock);

	virtual unsigned rank_count() const override { return 2; }
	virtual uint8_t *rank_base(unsigned rank) override { return rank ? m_rank1.target() : m_rank0.target(); }
	virtual uint32_t rank_size(unsigned rank) const override { return rank ? m_rank1.bytes() : m_rank0.bytes(); }

protected:
	virtual const tiny_rom_entry *device_rom_region() const override ATTR_COLD;

private:
	memory_share_creator<uint8_t> m_rank0;
	memory_share_creator<uint8_t> m_rank1;
};

vanguard_vs46417801btgc_8l_device::vanguard_vs46417801btgc_8l_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock) :
	spd_dimm_device(mconfig, DIMM_VANGUARD_32MB_PC100, tag, owner, clock),
	m_rank0(*this, "^rank0", 16 * 1024 * 1024, ENDIANNESS_NATIVE),
	m_rank1(*this, "^rank1", 16 * 1024 * 1024, ENDIANNESS_NATIVE)
{
}

ROM_START( vanguard_vs46417801btgc_8l )
	ROM_REGION( 0x100, "spd", 0 )
	ROM_LOAD( "vanguard_vs46417801btgc_8l.bin", 0x000, 0x100, CRC(de37a12d) SHA1(fa9df8861e3e5f12aa1e3851c3ace7f025ff0648) )
ROM_END

const tiny_rom_entry *vanguard_vs46417801btgc_8l_device::device_rom_region() const
{
	return ROM_NAME(vanguard_vs46417801btgc_8l);
}

DEFINE_DEVICE_TYPE_PRIVATE(DIMM_VANGUARD_32MB_PC100, spd_dimm_device, vanguard_vs46417801btgc_8l_device, "vanguard_vs46417801btgc_8l", "Vanguard VS46417801BTGC-8L (SDR, 32 MB, PC100)")

// Micron MT18LSDT1664AG-133D2
// 128 MB (16 MB x8), 1 Rank, 64-bit Non-ECC
// PC133 3-3-3-6
// PC100 2-2-2-5

class micron_mt18lsdt1664ag_133d2_device : public spd_dimm_device
{
public:
	micron_mt18lsdt1664ag_133d2_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock);

	virtual unsigned rank_count() const override { return 1; }
	virtual uint8_t *rank_base(unsigned rank) override { return rank ? nullptr : m_rank0.target(); }
	virtual uint32_t rank_size(unsigned rank) const override { return rank ? 0 : m_rank0.bytes(); }

protected:
	virtual const tiny_rom_entry *device_rom_region() const override ATTR_COLD;

private:
	memory_share_creator<uint8_t> m_rank0;
};

micron_mt18lsdt1664ag_133d2_device::micron_mt18lsdt1664ag_133d2_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock) :
	spd_dimm_device(mconfig, DIMM_MICRON_128MB_PC133, tag, owner, clock),
	m_rank0(*this, "^rank0", 128 * 1024 * 1024, ENDIANNESS_NATIVE)
{
}

ROM_START( micron_mt18lsdt1664ag_133d2 )
	ROM_REGION( 0x100, "spd", 0 )
	ROM_LOAD( "micron_mt18lsdt1664ag_133d2.bin", 0x000, 0x100, CRC(bc46f925) SHA1(e3092577622729ca9ca13de17cdbde8cb5e26666) )
ROM_END

const tiny_rom_entry *micron_mt18lsdt1664ag_133d2_device::device_rom_region() const
{
	return ROM_NAME(micron_mt18lsdt1664ag_133d2);
}

DEFINE_DEVICE_TYPE_PRIVATE(DIMM_MICRON_128MB_PC133, spd_dimm_device, micron_mt18lsdt1664ag_133d2_device, "micron_mt18lsdt1664ag_133d2", "Micron MT18LSDT1664AG-133D2 (SDR, 128 MB, PC133)")



// SPD contents of an unbuffered PC100 SDRAM module (Intel PC SDRAM SPD specification 1.2,
// also good for 66 MHz, CL2 at 15 ns), from its organisation: row and column address bits,
// internal banks and ranks (sides)
void sdram_spd_generate(uint8_t *spd, unsigned rows, unsigned cols, unsigned banks, unsigned ranks)
{
	const uint32_t rank_bytes = (uint32_t(1) << (rows + cols)) * banks * 8;
	std::fill_n(spd, 256, 0);
	spd[0] = 0x80;          // 128 bytes used
	spd[1] = 0x08;          // 256 bytes EEPROM
	spd[2] = 0x04;          // SDRAM
	spd[3] = rows;          // row address bits
	spd[4] = cols;          // column address bits
	spd[5] = ranks;         // module rows
	spd[6] = 64;            // data width
	spd[8] = 0x01;          // LVTTL
	spd[9] = 0xa0;          // tCK 10 ns at highest CL
	spd[10] = 0x60;         // tAC 6 ns
	spd[11] = 0x00;         // non-ECC
	spd[12] = 0x80;         // refresh 15.625 us, self refresh
	spd[13] = (cols == 8) ? 16 : 8; // chip width: the 32 MB module uses x16 chips
	spd[15] = 0x01;         // tCCD 1 clock
	spd[16] = 0x8f;         // burst 1, 2, 4, 8, page
	spd[17] = banks;        // internal banks
	spd[18] = 0x06;         // CL 2, 3
	spd[19] = 0x01;         // CS latency 0
	spd[20] = 0x01;         // WE latency 0
	spd[22] = 0x0e;         // write/read burst, precharge all, auto precharge
	spd[23] = 0xf0;         // tCK 15 ns at CL-1
	spd[24] = 0x70;         // tAC 7 ns at CL-1
	spd[27] = 20;           // tRP
	spd[28] = 15;           // tRRD
	spd[29] = 20;           // tRCD
	spd[30] = 45;           // tRAS
	spd[31] = (rank_bytes >> 22) & 0xff; // rank density in 4 MB units, one bit
	spd[32] = 0x20;         // address/command setup/hold
	spd[33] = 0x10;
	spd[34] = 0x20;         // data setup/hold
	spd[35] = 0x10;
	spd[62] = 0x12;         // SPD revision 1.2
	uint8_t sum = 0;
	for (int i = 0; i < 63; i++)
		sum += spd[i];
	spd[63] = sum;
	spd[126] = 0x64;        // 100 MHz
	spd[127] = 0x87;        // CL2/CL3, clock 0-3
}

// Generic unbuffered PC100 SDRAM modules without a dumped SPD EEPROM: the
// contents follow the Intel PC SDRAM SPD specification 1.2 for the
// organisation of the module (also good for 66 MHz, CL2 at 15 ns)

class generic_sdram_dimm_device : public device_t, public device_dimm_interface
{
public:
	virtual uint8_t read_data(uint16_t offset) override { return offset < 256 ? m_spd[offset] : 0xff; }

	virtual unsigned rank_count() const override { return m_ranks; }
	virtual uint8_t *rank_base(unsigned rank) override { return rank < m_ranks ? &m_ram[rank][0] : nullptr; }
	virtual uint32_t rank_size(unsigned rank) const override { return rank < m_ranks ? m_rank_bytes : 0; }

protected:
	// row and column address bits, internal banks and ranks
	generic_sdram_dimm_device(const machine_config &mconfig, device_type type, const char *tag, device_t *owner, uint32_t clock,
			unsigned rows, unsigned cols, unsigned banks, unsigned ranks) :
		device_t(mconfig, type, tag, owner, clock),
		device_dimm_interface(mconfig, *this),
		m_rows(rows), m_cols(cols), m_banks(banks), m_ranks(ranks),
		m_rank_bytes((uint32_t(1) << (rows + cols)) * banks * 8)
	{
	}

	virtual void device_start() override ATTR_COLD
	{
		sdram_spd_generate(m_spd, m_rows, m_cols, m_banks, m_ranks);

		for (unsigned i = 0; i < m_ranks; i++)
		{
			m_ram[i].resize(m_rank_bytes);
			save_item(NAME(m_ram[i]), i);
		}
	}

private:
	const unsigned m_rows, m_cols, m_banks, m_ranks;
	const uint32_t m_rank_bytes;
	uint8_t m_spd[256];
	std::vector<uint8_t> m_ram[2];
};

template <unsigned Rows, unsigned Cols, unsigned Banks, unsigned Ranks>
class generic_sdram_dimm_t : public generic_sdram_dimm_device
{
public:
	generic_sdram_dimm_t(const machine_config &mconfig, device_type type, const char *tag, device_t *owner, uint32_t clock) :
		generic_sdram_dimm_device(mconfig, type, tag, owner, clock, Rows, Cols, Banks, Ranks)
	{
	}
};

#define GENERIC_SDRAM(name, rows, cols, banks, ranks) \
	class name##_device : public generic_sdram_dimm_t<rows, cols, banks, ranks> \
	{ \
	public: \
		name##_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock); \
	};

GENERIC_SDRAM(sdram_16mb, 11, 9, 2, 1)
GENERIC_SDRAM(sdram_32mb, 12, 8, 4, 1)
GENERIC_SDRAM(sdram_64mb, 12, 9, 4, 1)
GENERIC_SDRAM(sdram_128mb, 12, 9, 4, 2)

sdram_16mb_device::sdram_16mb_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock) :
	generic_sdram_dimm_t(mconfig, DIMM_SDRAM_16MB, tag, owner, clock) { }
sdram_32mb_device::sdram_32mb_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock) :
	generic_sdram_dimm_t(mconfig, DIMM_SDRAM_32MB, tag, owner, clock) { }
sdram_64mb_device::sdram_64mb_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock) :
	generic_sdram_dimm_t(mconfig, DIMM_SDRAM_64MB, tag, owner, clock) { }
sdram_128mb_device::sdram_128mb_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock) :
	generic_sdram_dimm_t(mconfig, DIMM_SDRAM_128MB, tag, owner, clock) { }

DEFINE_DEVICE_TYPE_PRIVATE(DIMM_SDRAM_16MB,  device_t, sdram_16mb_device,  "dimm_sdram_16mb",  "Generic SDRAM DIMM (SDR, 16 MB, 16 Mbit, 1 rank, PC100)")
DEFINE_DEVICE_TYPE_PRIVATE(DIMM_SDRAM_32MB,  device_t, sdram_32mb_device,  "dimm_sdram_32mb",  "Generic SDRAM DIMM (SDR, 32 MB, 64 Mbit x16, 1 rank, PC100)")
DEFINE_DEVICE_TYPE_PRIVATE(DIMM_SDRAM_64MB,  device_t, sdram_64mb_device,  "dimm_sdram_64mb",  "Generic SDRAM DIMM (SDR, 64 MB, 64 Mbit x8, 1 rank, PC100)")
DEFINE_DEVICE_TYPE_PRIVATE(DIMM_SDRAM_128MB, device_t, sdram_128mb_device, "dimm_sdram_128mb", "Generic SDRAM DIMM (SDR, 128 MB, 64 Mbit x8, 2 ranks, PC100)")

//**************************************************************************
//  DDR SDRAM
//**************************************************************************

// Infineon HYS64D32309GU-6
// 256 MB (32 MB x8), 1 Rank, 64-bit Non-ECC
// PC2700/DDR333 2.5-3-3-7
// PC2100/DDR266 2-3-3-6

class infineon_hys64d32309gu_6_device : public spd_dimm_device
{
public:
	infineon_hys64d32309gu_6_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock);

	virtual unsigned rank_count() const override { return 1; }
	virtual uint8_t *rank_base(unsigned rank) override { return rank ? nullptr : m_rank0.target(); }
	virtual uint32_t rank_size(unsigned rank) const override { return rank ? 0 : m_rank0.bytes(); }

protected:
	virtual const tiny_rom_entry *device_rom_region() const override ATTR_COLD;

private:
	memory_share_creator<uint8_t> m_rank0;
};

infineon_hys64d32309gu_6_device::infineon_hys64d32309gu_6_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock) :
	spd_dimm_device(mconfig, DIMM_INFINEON_256MB_PC333, tag, owner, clock),
	m_rank0(*this, "^rank0", 256 * 1024 * 1024, ENDIANNESS_NATIVE)
{
}

ROM_START( infineon_hys64d32309gu_6 )
	ROM_REGION( 0x100, "spd", 0 )
	ROM_LOAD( "infineon_hys64d32309gu_6.bin", 0x000, 0x100, CRC(f47cf389) SHA1(90e2d649f76d9f36eaa41559498d3eea8f223cf6) )
ROM_END

const tiny_rom_entry *infineon_hys64d32309gu_6_device::device_rom_region() const
{
	return ROM_NAME(infineon_hys64d32309gu_6);
}

DEFINE_DEVICE_TYPE_PRIVATE(DIMM_INFINEON_256MB_PC333, spd_dimm_device, infineon_hys64d32309gu_6_device, "infineon_hys64d32309gu_6", "Infineon HYS64D32309GU-6 (DDR, 256 MB, PC333)")


//**************************************************************************
//  SLOT OPTION LISTS
//**************************************************************************

void sdr_sdram_modules(device_slot_interface &device)
{
	device.option_add("vanguard_32mb_pc100", DIMM_VANGUARD_32MB_PC100);
	device.option_add("micron_128mb_pc133", DIMM_MICRON_128MB_PC133);
	device.option_add("sdram_16mb", DIMM_SDRAM_16MB);
	device.option_add("sdram_32mb", DIMM_SDRAM_32MB);
	device.option_add("sdram_64mb", DIMM_SDRAM_64MB);
	device.option_add("sdram_128mb", DIMM_SDRAM_128MB);
}

void ddr_sdram_modules(device_slot_interface &device)
{
	device.option_add("infineon_256mb_pc333", DIMM_INFINEON_256MB_PC333);
}

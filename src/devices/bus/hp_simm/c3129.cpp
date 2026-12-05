// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

HP Postscript SIMM for LaserJet 4 / 4 Plus, Hewlett Packard, 1993
Hardware Info By Guru
---------------------

HP Product#: C3129
PCB#: C3129-80001 REV A
Sticker: C3129-60001 A-3406

Adding this Postscript Level 2 SIMM to a HP LaserJet 4 Plus makes it a LaserJet 4M Plus.

Main components are....
- 4x 4Mbit SOP40 mask ROM
  Note ROMs are interleaved in WORD-WIDE mode u2+u3+u4+u5 then swap bytes 1<>2, 5<>6 across the entire
  image. Other bytes 0,3,4,7 remain as-is.
- 74F821 SOP24 10-Bit D-Type Flip-Flop. Compatible with AMD AM29821
- 1x PAL16V8H PLCC20 PAL
- 8x 74F257
- 1x 74F00


Additional notes
----------------

    PostScript Level 2, version 2013.111.  The code is linked for
    0ee00000, where the LaserJet 4 Plus firmware maps it.  The SIMM's
    presence detect is not known; the one used here (nibbles c, 0, 1, f,
    0, 0, 0: ROM, 2 MB, 70 ns) is accepted by the firmware (placeholder).

***************************************************************************/

#include "emu.h"
#include "c3129.h"


namespace {

ROM_START( hp_c3129 )
	// four word wide mask ROMs, put together in device_start
	ROM_REGION16_LE( 0x200000, "rom", 0 )
	ROM_LOAD( "1818-5743.u2", 0x000000, 0x080000, CRC(5e195751) SHA1(aee583e89b47960d305614e1eb3319db0aaec70b) )
	ROM_LOAD( "1818-5741.u3", 0x080000, 0x080000, CRC(aacafeac) SHA1(8e4aa32c17a22929b4cec8d6818fd1be720187a5) )
	ROM_LOAD( "1818-5742.u4", 0x100000, 0x080000, CRC(2ef3a3f0) SHA1(07e3b2f15ff498f022f9b5ca2146a28fe6f347d7) )
	ROM_LOAD( "1818-5740.u5", 0x180000, 0x080000, CRC(6f50dd63) SHA1(056b6980e34b680e96ac8adda9a70b122cbe89b4) )
ROM_END

class hp_simm_c3129_device : public device_t, public device_hp_simm_interface
{
public:
	hp_simm_c3129_device(machine_config const &mconfig, char const *tag, device_t *owner, u32 clock) :
		device_t(mconfig, HP_SIMM_C3129, tag, owner, clock),
		device_hp_simm_interface(mconfig, *this),
		m_rom_region(*this, "rom")
	{
	}

	virtual u8 pd(int bank, int n) const override
	{
		static u8 const id[7] = { 0xc, 0x0, 0x1, 0xf, 0x0, 0x0, 0x0 };
		return (!bank && (n < 7)) ? id[n] : 0xf;
	}

	virtual u32 *bank_base(int bank) override { return !bank ? m_rom.get() : nullptr; }
	virtual u32 bank_size(int bank) const override { return !bank ? 0x200000 : 0; }
	virtual bool rom() const override { return true; }

protected:
	virtual tiny_rom_entry const *device_rom_region() const override ATTR_COLD { return ROM_NAME(hp_c3129); }

	virtual void device_start() override ATTR_COLD
	{
		// the four ROMs are word wide; a 64 bit group holds u2 bytes 0 and 2, u4 1 and 3,
		// u3 4 and 6, u5 5 and 7 (word interleaved u2-u5, bytes 1/2 and 5/6 swapped)
		u16 const *const src = &m_rom_region->as_u16();
		m_rom = std::make_unique<u32 []>(0x200000 / 4);
		for (offs_t i = 0; i < 0x40000; i++)
		{
			u16 const u2 = src[0x00000 + i], u3 = src[0x40000 + i], u4 = src[0x80000 + i], u5 = src[0xc0000 + i];
			m_rom[i * 2 + 0] = (u2 & 0xff) | ((u4 & 0xff) << 8) | ((u2 & 0xff00) << 8) | (u32(u4 & 0xff00) << 16);
			m_rom[i * 2 + 1] = (u3 & 0xff) | ((u5 & 0xff) << 8) | ((u3 & 0xff00) << 8) | (u32(u5 & 0xff00) << 16);
		}
	}

private:
	required_memory_region m_rom_region;
	std::unique_ptr<u32 []> m_rom;
};

} // anonymous namespace


DEFINE_DEVICE_TYPE_PRIVATE(HP_SIMM_C3129, device_hp_simm_interface, hp_simm_c3129_device, "hp_c3129", "HP C3129 PostScript SIMM")

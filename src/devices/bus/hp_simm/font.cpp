// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

HP Font SIMM for LaserJet 4, 4P and Deskjet 1200C, Hewlett Packard, 1993/1994
Hardware Info By Guru
---------------------

HP Product#: 92286-X602
PCB#: 5081-9456 REV A
Sticker: 026-82031 MADE IN USA 9414/503972
Sticker: 92286-X602 Cyrillic Font SIMM for DJ 1200C, LJ4P and LJ4
         Contains fonts in CP-852; ISO-8859/2; ISO-8859/5 and Windows 3.1 Symbolsets

72-pin Font SIMM for HP LaserJet 4P, LaserJet 4 and DeskJet 1200C. This adds cyrillic fonts for
languages like Russian.
Fonts included: Line Printer, Courier, CG Times, CG Times Bold, CG Times Italic, Univers, Univers Bold,
                Univers Italic, Univers Bold Italic.

Main components are....
- 2x Hitachi HN27C4096CP-15 OTP PLCC44 EPROM.
  There is space for two more PLCC ROMs on back side of PCB which are not populated.
  Note ROMs are interleaved in WORD-WIDE mode. The top of the ROM image looks strange with duplicated
  characters but when interleaved correctly there is readable plain text for the font names so the dump
  is correct.
- AMD AM29C821A/BLA SOP24 High-Performance CMOS Bus Interface Registers
- 2x PAL16V8H PLCC20 PAL


HP Font SIMM for LaserJet 4 Plus and LaserJet 4M Plus, Hewlett Packard, 1996
Hardware Info By Guru
---------------------

HP Product#: 92286-X702
PCB#: 5081-9456 REV A
Sticker: 002686-82037 MADE IN USA 9652/524032
Sticker: 92286-X702 Cyrillic Font SIMM for LJ4+ and LJ4M+
         Contains fonts in CP-852; ISO-8859/2; ISO-8859/5 and Windows 3.1 Symbolsets

72-pin Font SIMM for HP LaserJet 4 Plus and LaserJet 4M Plus. This adds cyrillic fonts for
languages like Russian.
Fonts included: Line Printer, Courier, CG Times, CG Times Bold, CG Times Italic, Univers, Univers Bold,
                Univers Italic, Univers Bold Italic.

Main components are....
- 2x AMD AM27C4096 OTP PLCC44 EPROM.
  There is space for two more PLCC ROMs on back side of PCB which are not populated.
  Note ROMs are interleaved in WORD-WIDE mode. The top of the ROM image looks strange with duplicated
  characters but when interleaved correctly there is readable plain text for the font names so the dump
  is correct.
- AMD AM29C821A/BLA SOP24 High-Performance CMOS Bus Interface Registers
- 2x PAL16V8H PLCC20 PAL


HP Font SIMM for LaserJet 4
Hardware Info By Guru
---------------------

HP Product#: C2026A
PCB#: 5081-9456 REV A
Sticker: 02686-82031 MADE IN USA 9407/503500
Sticker: C2026A LATIN2/5 SIMM FOR LJ4

72-pin Font SIMM for HP LaserJet 4. This adds support for Latin 2 (Central European) and Latin 5 (Turkish) character sets.

Main components are....
- 2x AMD AM27C4096-150JC OTP PLCC44 EPROM
  There is space for two more PLCC ROMs on back side of PCB which are not populated (the C2026A stickers covers the back side).
  Note ROMs are interleaved in WORD-WIDE mode U4+U5. When interleaved correctly there is readable plain text.
- AMD AM29C821A/BLA SOP24 High-Performance CMOS Bus Interface Registers
- 2x PAL16V8H PLCC20 PAL


Additional notes
----------------

    All three SIMMs hold 1 MB, u4 the low and u5 the high word of each 32
    bit word.  The Cyrillic SIMMs start with "MCRO" (fonts only); the
    C2026A starts with "CRCH" like the printer's own program ROM and holds
    the Polish and Turkish panel messages besides the fonts.  The presence detect is not known;
    the one used here (nibbles c, 0, 0, f, 0, 0, 0: ROM, 1 MB, 70 ns) is a
    placeholder.

***************************************************************************/

#include "emu.h"
#include "font.h"


namespace {

ROM_START( hp_92286x602 )
	ROM_REGION32_LE( 0x100000, "rom", 0 )
	ROM_LOAD32_WORD( "hn27c4096.u4", 0x000000, 0x080000, CRC(cd95bbca) SHA1(a39d9d7f2b49bdc8aae891ea1d810856e0c86817) )
	ROM_LOAD32_WORD( "hn27c4096.u5", 0x000002, 0x080000, CRC(d2b12502) SHA1(05e5f23b61c47103da031db7d6e9ad97d95f01e8) )
ROM_END

ROM_START( hp_92286x702 )
	ROM_REGION32_LE( 0x100000, "rom", 0 )
	ROM_LOAD32_WORD( "hn27c4096.u4", 0x000000, 0x080000, CRC(ed802712) SHA1(dae9bb6a03c52cb531f459b6fe4707f625fbafc0) )
	ROM_LOAD32_WORD( "hn27c4096.u5", 0x000002, 0x080000, CRC(f2a4b9da) SHA1(e7c51e40af411d32b6e7ce8359c1737fd1762a9f) )
ROM_END

ROM_START( hp_c2026a )
	ROM_REGION32_LE( 0x100000, "rom", 0 )
	ROM_LOAD32_WORD( "c2026a.u4", 0x000000, 0x080000, CRC(8cc8a53e) SHA1(b50c30ac954f891d6aeb2352c50c9d99e99b6d1d) )
	ROM_LOAD32_WORD( "c2026a.u5", 0x000002, 0x080000, CRC(f08c0fb0) SHA1(35de70cbb68ef2f6d9ccef41f1f28b34db79d65c) )
ROM_END

class hp_simm_font_device : public device_t, public device_hp_simm_interface
{
public:
	virtual u8 pd(int bank, int n) const override
	{
		static u8 const id[7] = { 0xc, 0x0, 0x0, 0xf, 0x0, 0x0, 0x0 };
		return (!bank && (n < 7)) ? id[n] : 0xf;
	}

	virtual u32 *bank_base(int bank) override { return !bank ? &m_rom->as_u32() : nullptr; }
	virtual u32 bank_size(int bank) const override { return !bank ? 0x100000 : 0; }
	virtual bool rom() const override { return true; }

protected:
	hp_simm_font_device(machine_config const &mconfig, device_type type, char const *tag, device_t *owner, u32 clock) :
		device_t(mconfig, type, tag, owner, clock),
		device_hp_simm_interface(mconfig, *this),
		m_rom(*this, "rom")
	{
	}

	virtual void device_start() override ATTR_COLD { }

private:
	required_memory_region m_rom;
};

class hp_simm_92286x602_device : public hp_simm_font_device
{
public:
	hp_simm_92286x602_device(machine_config const &mconfig, char const *tag, device_t *owner, u32 clock) :
		hp_simm_font_device(mconfig, HP_SIMM_92286X602, tag, owner, clock)
	{
	}

protected:
	virtual tiny_rom_entry const *device_rom_region() const override ATTR_COLD { return ROM_NAME(hp_92286x602); }
};

class hp_simm_92286x702_device : public hp_simm_font_device
{
public:
	hp_simm_92286x702_device(machine_config const &mconfig, char const *tag, device_t *owner, u32 clock) :
		hp_simm_font_device(mconfig, HP_SIMM_92286X702, tag, owner, clock)
	{
	}

protected:
	virtual tiny_rom_entry const *device_rom_region() const override ATTR_COLD { return ROM_NAME(hp_92286x702); }
};

class hp_simm_c2026a_device : public hp_simm_font_device
{
public:
	hp_simm_c2026a_device(machine_config const &mconfig, char const *tag, device_t *owner, u32 clock) :
		hp_simm_font_device(mconfig, HP_SIMM_C2026A, tag, owner, clock)
	{
	}

protected:
	virtual tiny_rom_entry const *device_rom_region() const override ATTR_COLD { return ROM_NAME(hp_c2026a); }
};

} // anonymous namespace


DEFINE_DEVICE_TYPE_PRIVATE(HP_SIMM_92286X602, device_hp_simm_interface, hp_simm_92286x602_device, "hp_92286x602", "HP 92286-X602 Cyrillic Font SIMM (LaserJet 4)")
DEFINE_DEVICE_TYPE_PRIVATE(HP_SIMM_92286X702, device_hp_simm_interface, hp_simm_92286x702_device, "hp_92286x702", "HP 92286-X702 Cyrillic Font SIMM (LaserJet 4 Plus)")
DEFINE_DEVICE_TYPE_PRIVATE(HP_SIMM_C2026A, device_hp_simm_interface, hp_simm_c2026a_device, "hp_c2026a", "HP C2026A Latin 2/Latin 5 SIMM (LaserJet 4)")

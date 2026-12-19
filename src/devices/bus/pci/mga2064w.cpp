// license:BSD-3-Clause
// copyright-holders:Olivier Galibert, Angelo Salese

#include "emu.h"
#include "mga2064w.h"

#define LOG_WARN      (1U << 1)
#define LOG_ALIAS     (1U << 2) // log mgabase1 index setups thru the back door
#define LOG_DRAW      (1U << 3) // log drawing engine accesses
#define LOG_PIXELXFER (1U << 4) // log drawing pixel writes

#define VERBOSE (LOG_GENERAL | LOG_WARN | LOG_DRAW)
//#define LOG_OUTPUT_FUNC osd_printf_info
#include "logmacro.h"

#include <cstdlib>
#include <vector>

#define LOGWARN(...)            LOGMASKED(LOG_WARN, __VA_ARGS__)
#define LOGALIAS(...)           LOGMASKED(LOG_ALIAS, __VA_ARGS__)
#define LOGDRAW(...)            LOGMASKED(LOG_DRAW, __VA_ARGS__)
#define LOGPIXELXFER(...)       LOGMASKED(LOG_PIXELXFER, __VA_ARGS__)

DEFINE_DEVICE_TYPE(MGA2064W, mga2064w_device, "mga2064w", "Matrox Millennium \"IS-STORM / MGA-2064W\"")

mga2064w_device::mga2064w_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock)
	: pci_card_device(mconfig, MGA2064W, tag, owner, clock)
	, device_memory_interface(mconfig, *this)
	, m_vga(*this, "vga")
	, m_bios(*this, "bios")
	, m_config(*this, "CONFIG")
{
	// TODO: class code strapped thru vgaboot strap pin MDQ<5>
	// i.e. can be 0x038000 if that's off
	set_ids(0x102b0519, 0x01, 0x030000, 0x00000000);
	m_mgabase1_real_space_config = address_space_config("mgabase1_regs", ENDIANNESS_LITTLE, 32, 14, 0, address_map_constructor(FUNC(mga2064w_device::mgabase1_map), this));
}

ROM_START( mga2064w )
	ROM_REGION32_LE( 0x10000, "bios", ROMREGION_ERASEFF )
	ROM_SYSTEM_BIOS( 0, "rev3", "Matrox Power Graphics Accelerator V2.4 IS-MGA-2064W R3" )
	ROMX_LOAD( "rev3.bin",     0x000000, 0x010000, CRC(cb623dab) SHA1(4dc10755613a8fa9599331d78995cfb15145440b), ROM_BIOS(0) )
	// TODO: verify label naming for these
	ROM_SYSTEM_BIOS( 1, "rev2", "Matrox Power Graphics Accelerator V1.9 IS-MGA-2064W R2 2MB" )
	ROMX_LOAD( "rev2_2mb.bin", 0x000000, 0x010000, CRC(253c352b) SHA1(a5cd7e1c4903fcc89ea04cc1911b8d010e6513d1), ROM_BIOS(1) )
	ROM_SYSTEM_BIOS( 2, "rev2_storm", "Matrox Power Graphics Accelerator V1.9 IS-STORM R2 (vbi)" )
	ROMX_LOAD( "rev2_storm4mb.vbi", 0x000000, 0x008000, CRC(35660abe) SHA1(36ec630507548e1ef5fa7fdd07852d936fb614e5), ROM_BIOS(2) )
	ROM_SYSTEM_BIOS( 3, "rev2_isstorm", "Matrox Power Graphics Accelerator V1.9 IS-STORM R2" )
	ROMX_LOAD( "matroxisstormr2.bin", 0x000000, 0x010000, CRC(0cfceda4) SHA1(26a4fe291c738b4b138b522beb37b7db1b639634), ROM_BIOS(3) )
	ROM_SYSTEM_BIOS( 4, "rev2_r2", "Matrox Power Graphics Accelerator V1.9 IS-MGA-2064W R2" )
	ROMX_LOAD( "matrox2064wr2.bin", 0x000000, 0x010000, CRC(79920e74) SHA1(d62d6a57c75f2266e3d0f85916f366d62ad56ce4), ROM_BIOS(4) )
ROM_END

const tiny_rom_entry *mga2064w_device::device_rom_region() const
{
	return ROM_NAME(mga2064w);
}

static INPUT_PORTS_START( mga2064w )
	PORT_START("CONFIG")
	// 2 or 4 MiB on the board; 8 MiB is a 4 MiB board with an MGA-MEM module on top
	PORT_CONFNAME( 0x03, 0x01, "Video RAM" )
	PORT_CONFSETTING(    0x00, "2 MB" )
	PORT_CONFSETTING(    0x01, "4 MB" )
	PORT_CONFSETTING(    0x02, "8 MB (with MGA-MEM)" )
INPUT_PORTS_END

ioport_constructor mga2064w_device::device_input_ports() const
{
	return INPUT_PORTS_NAME( mga2064w );
}

void mga2064w_device::device_add_mconfig(machine_config &config)
{
	screen_device &screen(SCREEN(config, "screen"));
	screen.set_raw(XTAL(25'174'800), 900, 0, 640, 526, 0, 480);
	screen.set_screen_update(m_vga, FUNC(matrox_vga_device::screen_update));

	MATROX_VGA(config, m_vga);
	m_vga->set_screen("screen");
	m_vga->set_vram_size(8*1024*1024);
}

void mga2064w_device::device_start()
{
	pci_card_device::device_start();

	save_item(NAME(m_option));
	save_item(NAME(m_ien));
	save_item(NAME(m_opmode));
	save_item(NAME(m_softreset));
	save_item(NAME(m_mgabase1_real_index));
	// NOTE: following is swapped on G400
	add_map(    16*1024, M_MEM, FUNC(mga2064w_device::mgabase1_map));
	add_map(8*1024*1024, M_MEM | M_PREF, FUNC(mga2064w_device::mgabase2_map));
	//  add_rom_from_region();

	add_rom((u8 *)m_bios->base(), 0x10000);
}

void mga2064w_device::device_reset()
{
	pci_card_device::device_reset();

	// bit 7 hardwired to 1 for continuous address/data stepping
	command = 0x0080;
	// I/O, memory and VGA palette snoop
	command_mask = 0x0023;
	// fast back-to-back capable, medium DEVSEL# (same as lspci shows for a real card)
	status = 0x0280;

	// INTA#
	intr_pin = 1;
	m_mgabase1_real_index = 0;
	m_dwgreg.state = DRAW_IDLE;
	// TODO: real reset values unknown; no clipping and all planes writable
	m_dwgreg.plnwt = ~0U;
	m_dwgreg.cxleft = 0;
	m_dwgreg.cxright = 0x7ff;
	m_dwgreg.cytop = 0;
	m_dwgreg.cybot = 0x7fffff;

	// read at reset, as the memory sizing of the BIOS only runs at boot
	static const u32 vram_sizes[] = { 2, 4, 8, 8 };
	m_vga->set_installed_vram(vram_sizes[m_config->read() & 3] * 1024 * 1024);

	// TODO: the reset values come from straps (VGA boot, BIOS enable);
	// assumed: VGA I/O and BIOS on as on a card that boots as VGA
	m_option = 0x40000100;
	m_ien = 0;
	m_opmode = 0;
	m_softreset = 0;
	m_vga->set_option_interleave(BIT(m_option, 12));
	remap_cb();
}

device_memory_interface::space_config_vector mga2064w_device::memory_space_config() const
{
	return space_config_vector {
		std::make_pair(AS_IO, &m_mgabase1_real_space_config)
	};
}

void mga2064w_device::config_map(address_map &map)
{
	pci_card_device::config_map(map);
	map(0x40, 0x43).rw(FUNC(mga2064w_device::option_r), FUNC(mga2064w_device::option_w));
	map(0x44, 0x47).rw(FUNC(mga2064w_device::mga_index_r), FUNC(mga2064w_device::mga_index_w));
	map(0x48, 0x4b).rw(FUNC(mga2064w_device::mga_data_r), FUNC(mga2064w_device::mga_data_w));
}

void mga2064w_device::mgabase1_map(address_map &map)
{
	map(0x0000, 0x1bff).rw(FUNC(mga2064w_device::dmawin_idump_r), FUNC(mga2064w_device::dmawin_iload_w));
	map(0x1c00, 0x1cff).m(FUNC(mga2064w_device::dwgreg_map));
	// same registers, a write here also starts the drawing engine
	map(0x1d00, 0x1dff).w(FUNC(mga2064w_device::dwgreg_go_w));
//  map(0x1e00, 0x1eff) HSTREG Host registers
	map(0x1e10, 0x1e13).r(FUNC(mga2064w_device::fifo_status_r));
	map(0x1e14, 0x1e17).r(FUNC(mga2064w_device::status_r));
	// ICLEAR: no interrupt sources are emulated yet, nothing to clear
	map(0x1e18, 0x1e1b).lw32(NAME([this] (offs_t offset, u32 data, u32 mem_mask) {
		LOG("ICLEAR %08x & %08x\n", data, mem_mask);
	}));
	// IEN, kept as written (TODO: VSYNC / drawing engine interrupts)
	map(0x1e1c, 0x1e1f).lrw32(
		NAME([this] (offs_t offset) { return m_ien; }),
		NAME([this] (offs_t offset, u32 data, u32 mem_mask) {
			COMBINE_DATA(&m_ien);
			LOG("IEN %08x & %08x -> %08x\n", data, mem_mask, m_ien);
		})
	);
	map(0x1e20, 0x1e23).r(m_vga, FUNC(matrox_vga_device::vcount_r));
	// RESET (bit 0 soft reset of the drawing engine), kept as written
	map(0x1e40, 0x1e43).lrw32(
		NAME([this] (offs_t offset) { return m_softreset; }),
		NAME([this] (offs_t offset, u32 data, u32 mem_mask) { COMBINE_DATA(&m_softreset); })
	);
	// OPMODE: dmamod (bits 3-2) selects how writes to the DMA window are taken;
	// only blit mode (ILOAD data) is emulated, the Win95 driver switches
	// between 0 and blit mode around every ILOAD
	// TODO: general purpose / vector DMA (register packets), dirdatasiz byte swapping
	map(0x1e54, 0x1e57).lrw32(
		NAME([this] (offs_t offset) { return m_opmode; }),
		NAME([this] (offs_t offset, u32 data, u32 mem_mask) { COMBINE_DATA(&m_opmode); })
	);
//  map(0x1f00, 0x1fff) VGA CRTC linear I/O
	map(0x1fb0, 0x1fdf).m(m_vga, FUNC(matrox_vga_device::io_map));
	map(0x3c00, 0x3c1f).m(m_vga, FUNC(matrox_vga_device::ramdac_ext_map));
//  map(0x3e00, 0x3fff) EXPDEV Expansion bus
}

void mga2064w_device::mgabase2_map(address_map &map)
{
	map(0x000000, 0x7fffff).rw(m_vga, FUNC(matrox_vga_device::mem_linear_r), FUNC(matrox_vga_device::mem_linear_w));
}

// assume all registers to work with dword accesses only
// all signed registers are in two's complement.
// Accessing 0x1dxx mirrors this map and starts the drawing engine (dwgreg_go_w),
// will otherwise treat iload / idump access as register access,
// it's also necessary for anything like BMONOLEF to work at least.
void mga2064w_device::dwgreg_map(address_map &map)
{
	// DWGCTL
	map(0x0000, 0x0003).w(FUNC(mga2064w_device::dwgctl_w));
	// MACCESS
	map(0x0004, 0x0007).w(FUNC(mga2064w_device::maccess_w));
//  map(0x0008, 0x000b) <reserved> MCTLWTST
	// ZORG
	map(0x000c, 0x000f).lw32(
		NAME([this] (offs_t offset, u32 data, u32 mem_mask) {
			// must be multiple of 512
			m_dwgreg.zorg = data & 0x7fffff;
			LOGDRAW("dwgreg: ZORG %08x & %08x\n", data, mem_mask);
		})
	);
	// PAT0 / PAT1
	map(0x0010, 0x0017).lw32(
		NAME([this] (offs_t offset, u32 data, u32 mem_mask) {
			LOGDRAW("dwgreg: PAT%d %08x & %08x\n", offset, data, mem_mask);
			// 8x8 mono pattern, one byte per row, leftmost pixel in bit 7
			// (X.org: BIT_ORDER_IN_BYTE_MSBFIRST); loads SRC0/SRC1
			COMBINE_DATA(&m_dwgreg.src[offset]);
		})
	);
	// PLNWT
	map(0x001c, 0x001f).lw32(
		NAME([this] (offs_t offset, u32 data, u32 mem_mask) {
			LOGDRAW("dwgreg: PLNWT %08x & %08x\n", data, mem_mask);
			COMBINE_DATA(&m_dwgreg.plnwt);
		})
	);
	// BCOL / backcol
	map(0x0020, 0x0023).lw32(
		NAME([this] (offs_t offset, u32 data, u32 mem_mask) {
			LOGDRAW("dwgreg: BCOL %08x & %08x\n", data, mem_mask);
			COMBINE_DATA(&m_dwgreg.bcol);
		})
	);
	// FCOL / forcol
	map(0x0024, 0x0027).lw32(
		NAME([this] (offs_t offset, u32 data, u32 mem_mask) {
			LOGDRAW("dwgreg: FCOL %08x & %08x\n", data, mem_mask);
			COMBINE_DATA(&m_dwgreg.fcol);
		})
	);
//  map(0x002c, 0x002f) <reserved> SRCBLT
	// SRC0-3
	map(0x0030, 0x003f).lw32(
		NAME([this] (offs_t offset, u32 data, u32 mem_mask) {
			LOGDRAW("dwgreg: SRC[%01d] -> %08x & %08x\n", offset, data, mem_mask);
			COMBINE_DATA(&m_dwgreg.src[offset]);
		})
	);
	// XYSTRT
	map(0x0040, 0x0043).lw32(
		NAME([this] (offs_t offset, u32 data, u32 mem_mask) {
			LOGDRAW("dwgreg: XYSTRT %08x & %08x\n", data, mem_mask);
			// loads XDST and AR5 with x, YDST and AR6 with y (signed 16-bit each)
			m_dwgreg.xdst = s16(data & 0xffff);
			m_dwgreg.ydst = s16(data >> 16);
			m_dwgreg.ar[5] = u32(s32(s16(data & 0xffff)));
			m_dwgreg.ar[6] = u32(s32(s16(data >> 16)));
		})
	);
	// XYEND
	map(0x0044, 0x0047).lw32(
		NAME([this] (offs_t offset, u32 data, u32 mem_mask) {
			LOGDRAW("dwgreg: XYEND %08x & %08x\n", data, mem_mask);
			// loads AR0 with the end x and AR2 with the end y (AUTOLINE only)
			m_dwgreg.ar[0] = u32(s32(s16(data & 0xffff)));
			m_dwgreg.ar[2] = u32(s32(s16(data >> 16)));
		})
	);
	// SHIFT
	map(0x0050, 0x0053).lw32(
		NAME([this] (offs_t offset, u32 data, u32 mem_mask) {
			LOGDRAW("dwgreg: SHIFT %08x & %08x\n", data, mem_mask);
			LOGDRAW("\tfuncnt %d|x_off %d|y_off %d|stylelen %d|funoff %d\n"
				, data & 0x7f
				// funcnt and x_off / y_off are shared, x_off must really be with bit 3 off
				, data & 0x0f
				, (data & 0x30) >> 4
				// stylelen and funoff are shared
				, (data >> 16) & 0x7f
				, (data >> 16) & 0x3f
			);
			// x_off (bits 2-0) and y_off (bits 6-4) shift the 8x8 pattern
			COMBINE_DATA(&m_dwgreg.shift);
		})
	);
	// SGN
	map(0x0058, 0x005b).lw32(
		NAME([this] (offs_t offset, u32 data, u32 mem_mask) {
			LOGDRAW("dwgreg: SGN %08x & %08x\n", data, mem_mask);
			COMBINE_DATA(&m_dwgreg.sgn);
			LOGDRAW("\tsdydxl %s|scanleft %d|sdxl %s|sdy %s|sdxr %d\n"
				, BIT(data, 0) ? "x major axis" : "y major axis"
				// sdydxl and scanleft are shared
				, BIT(data, 0)
				, BIT(data, 1) ? "-x delta" : "+x delta"
				, BIT(data, 2) ? "-y delta" : "+y delta"
				, BIT(data, 5) ? "-x delta" : "+x delta"
			);
		})
	);
	// LEN
	map(0x005c, 0x005f).lw32(
		NAME([this] (offs_t offset, u32 data, u32 mem_mask) {
			m_dwgreg.len = data & 0xffff;
			LOGDRAW("dwgreg: LEN %08x & %08x %d\n", data, mem_mask, m_dwgreg.len);
		})
	);
	// AR0-6
	// TODO: documentation for each reg
	map(0x0060, 0x007b).lw32(
		NAME([this] (offs_t offset, u32 data, u32 mem_mask) {
			LOGDRAW("dwgreg: AR[%01d] -> %08x & %08x\n", offset, data, mem_mask);
			COMBINE_DATA(&m_dwgreg.ar[offset]);
		})
	);
	// CXBNDRY
	map(0x0080, 0x0083).lw32(
		NAME([this] (offs_t offset, u32 data, u32 mem_mask) {
			m_dwgreg.cxleft = data & 0x7ff;
			m_dwgreg.cxright = (data >> 16) & 0x7ff;
			LOGDRAW("dwgreg: CXBNDRY %08x & %08x (CXLEFT %d|CXRIGHT %d)\n"
				, data, mem_mask
				, m_dwgreg.cxleft, m_dwgreg.cxright
			);
		})
	);
	// FXBNDRY
	map(0x0084, 0x0087).lw32(
		NAME([this] (offs_t offset, u32 data, u32 mem_mask) {
			// signed 16-bit
			m_dwgreg.fxleft = (s16)(data & 0xffff);
			m_dwgreg.fxright = (s16)(data >> 16);
			LOGDRAW("dwgreg: FXBNDRY %08x & %08x (FXLEFT %d|FXRIGHT %d)\n"
				, data, mem_mask
				, m_dwgreg.fxleft, m_dwgreg.fxright
			);
		})
	);
	// YDSTLEN
	map(0x0088, 0x008b).lw32(
		NAME([this] (offs_t offset, u32 data, u32 mem_mask) {
			// alternative way to access YDST (bits 31-16) and LEN (15-0) with a single dword
			m_dwgreg.len = data & 0xffff;
			m_dwgreg.ydst = util::sext(data >> 16, 16);
			LOGDRAW("dwgreg: YDSTLEN %08x & %08x (YDST %d|LEN %d)\n"
				, data, mem_mask
				, m_dwgreg.ydst, m_dwgreg.len
			);
		})
	);
	// PITCH
	map(0x008c, 0x008f).lw32(
		NAME([this] (offs_t offset, u32 data, u32 mem_mask) {
			m_dwgreg.pitch = data & 0xfff;
			m_dwgreg.ylin = BIT(data, 15);
			LOGDRAW("dwgreg: PITCH %08x & %08x %d|ylin %d %s\n"
				, data, mem_mask
				, m_dwgreg.pitch
				, BIT(data, 15), BIT(data, 15) ? "linear format" : "xy format"
			);
		})
	);
	// YDST
	map(0x0090, 0x0093).lw32(
		NAME([this] (offs_t offset, u32 data, u32 mem_mask) {
			// xy format (PITCH ylin = 0): signed 22-bit row
			// linear format (ylin = 1): address of the line in units of 32 pixels,
			// sellin then holds the low bits of y for the pattern row
			m_dwgreg.ydst = util::sext(data & 0x3fffff, 22);
			m_dwgreg.sellin = (data >> 29) & 7;
			LOGDRAW("dwgreg: YDST %08x & %08x|ydst %08x|sellin %d\n"
				, data, mem_mask
				, m_dwgreg.ydst
				, m_dwgreg.sellin
			);
		})
	);
	// YDSTORG
	map(0x0094, 0x0097).lw32(
		NAME([this] (offs_t offset, u32 data, u32 mem_mask) {
			// unsigned 23-bit
			m_dwgreg.ydstorg = data & 0x7fffff;
			LOGDRAW("dwgreg: YDSTORG %08x & %08x %d\n"
				, data, mem_mask
				, m_dwgreg.ydstorg
			);
		})
	);
	// YTOP / cytop
	map(0x0098, 0x009b).lw32(
		NAME([this] (offs_t offset, u32 data, u32 mem_mask) {
			// unsigned 23-bit
			m_dwgreg.cytop = data & 0x7fffff;
			LOGDRAW("dwgreg: YTOP %08x & %08x\n", data, mem_mask);
		})
	);
	// YBOT / cybot
	map(0x009c, 0x009f).lw32(
		NAME([this] (offs_t offset, u32 data, u32 mem_mask) {
			// unsigned 23-bit
			m_dwgreg.cybot = data & 0x7fffff;
			LOGDRAW("dwgreg: YBOT %08x & %08x\n", data, mem_mask);
		})
	);
	// CXLEFT
	map(0x00a0, 0x00a3).lw32(
		NAME([this] (offs_t offset, u32 data, u32 mem_mask) {
			m_dwgreg.cxleft = data & 0x7ff;
			LOGDRAW("dwgreg: CXLEFT %08x & %08x %d\n"
				, data, mem_mask
				, m_dwgreg.cxleft
			);
		})
	);
	// CXRIGHT
	map(0x00a4, 0x00a7).lw32(
		NAME([this] (offs_t offset, u32 data, u32 mem_mask) {
			m_dwgreg.cxright = data & 0x7ff;
			LOGDRAW("dwgreg: CXRIGHT %08x & %08x %d\n"
				, data, mem_mask
				, m_dwgreg.cxright
			);
		})
	);
	// FXLEFT
	map(0x00a8, 0x00ab).lw32(
		NAME([this] (offs_t offset, u32 data, u32 mem_mask) {
			// signed 16-bit
			m_dwgreg.fxleft = (s16)(data & 0xffff);
			LOGDRAW("dwgreg: FXLEFT %08x & %08x %d\n"
				, data, mem_mask
				, m_dwgreg.fxleft
			);
		})
	);
	// FXRIGHT
	map(0x00ac, 0x00af).lw32(
		NAME([this] (offs_t offset, u32 data, u32 mem_mask) {
			// signed 16-bit
			m_dwgreg.fxright = (s16)(data & 0xffff);
			LOGDRAW("dwgreg: FXRIGHT %08x & %08x %d\n"
				, data, mem_mask
				, m_dwgreg.fxright
			);
		})
	);
	// XDST
	map(0x00b0, 0x00b3).lw32(
		NAME([this] (offs_t offset, u32 data, u32 mem_mask) {
			// signed 16-bit
			m_dwgreg.xdst = (s16)(data & 0xffff);
			LOGDRAW("dwgreg: XDST %08x & %08x %d\n"
				, data, mem_mask
				, m_dwgreg.xdst
			);
		})
	);
	// DR0-DR15 (DR1-5-9-13 <reserved>)
	map(0x00c0, 0x00ff).lw32(
		NAME([this] (offs_t offset, u32 data, u32 mem_mask) {
			LOGDRAW("dwgreg: DR[%01d] -> %08x\n", offset, data, mem_mask);
			if ((offset & 3) == 1)
			{
				LOGWARN("dwgreg: attempt to setup reserved DR%01d (ignored)\n", offset);
				return;
			}
			COMBINE_DATA(&m_dwgreg.dr[offset]);
		})
	);
}

void mga2064w_device::dwgctl_w(offs_t offset, u32 data, u32 mem_mask)
{
	COMBINE_DATA(&m_dwgreg.dwgctl);
	LOGDRAW("dwgreg: DWGCTL -> %08x & %08x\n", data, mem_mask);
	// arzero/sgnzero/shftzero clear the registers when DWGCTL is written;
	// drivers write AR0-AR6/SGN afterwards and those values count (Win95 trapezoids,
	// Linux matroxfb sets SGN for upward copies after a DWGCTL with sgnzero)
	if (BIT(m_dwgreg.dwgctl, 12))
		std::fill(std::begin(m_dwgreg.ar), std::end(m_dwgreg.ar), 0);
	if (BIT(m_dwgreg.dwgctl, 13))
		m_dwgreg.sgn = 0;
	if (BIT(m_dwgreg.dwgctl, 14))
		m_dwgreg.shift = 0;
	const char *const opcode_mnemonics[16] = {
		"LINE_OPEN", "AUTOLINE_OPEN", "LINE_CLOSE", "AUTOLINE_CLOSE",
		"TRAP",      "TEXTURE_TRAP",  "<reserved>", "<reserved>",
		"BITBLT",    "ILOAD",         "IDUMP",      "<reserved>",
		"FBITBLIT",  "ILOAD_SCALE",   "<reserved>", "ILOAD_FILTER"
	};
	const char *const atype_mnemonics[8] = {
		"RPL", "RSTR",       "<reserved>", "ZI",
		"BLK", "<reserved>", "<reserved>", "I"
	};
	const char *const zmode_mnemonics[8] = {
		"NOZCMP", "<reserved>", "ZE",  "ZNE",
		"ZLT",    "ZLTE",       "ZGT", "ZGTE"
	};
	const char *const bop_mnemonics[16] = {
		"0",        "~(D | S)", "D & ~S", "~S",
		"(~D) & S", "~D",       "D ^ S",  "~(D & S)",
		"D & S",    "~(D ^ S)", "D",      "D | ~S",
		"S",        "(~D) | S", "D | S",  "1"
	};
	const char *const bltmod_mnemonics[16] = {
		"BMONOLEF",   "BPLAN",      "BFCOL",      "BU32BGR",
		"BMONOWF",    "<reserved>", "<reserved>", "BU32RGB",
		"<reserved>", "<reserved>", "<reserved>", "BU24BGR",
		"<reserved>", "<reserved>", "BUYUV",      "BU24RGB"
	};
	LOGDRAW("\topcod %02x %s|atype %02x %s|%s mode|zmode %02x %s|\n"
		, m_dwgreg.dwgctl & 0xf, opcode_mnemonics[m_dwgreg.dwgctl & 0xf]
		, (m_dwgreg.dwgctl >> 4) & 7, atype_mnemonics[(m_dwgreg.dwgctl >> 4) & 7]
		, BIT(m_dwgreg.dwgctl, 7) ? "linear bitblt" : "xy bitblt"
		, (m_dwgreg.dwgctl >> 8) & 7, zmode_mnemonics[(m_dwgreg.dwgctl >> 8) & 7]
	);
	LOGDRAW("\tbop %02x %s|bltmod %02x %s|pattern %d|transc %d|\n"
		, (m_dwgreg.dwgctl >> 16) & 0xf, bop_mnemonics[(m_dwgreg.dwgctl >> 16) & 0xf]
		, (m_dwgreg.dwgctl >> 25) & 0xf, bltmod_mnemonics[(m_dwgreg.dwgctl >> 25) & 0xf]
		, BIT(m_dwgreg.dwgctl, 29)
		, BIT(m_dwgreg.dwgctl, 30)
	);
	LOGDRAW("\tsolid %d|arzero %d|sgnzero %d|shftzero %d|trans %02x|\n"
		, BIT(m_dwgreg.dwgctl, 11)
		, BIT(m_dwgreg.dwgctl, 12)
		, BIT(m_dwgreg.dwgctl, 13)
		, BIT(m_dwgreg.dwgctl, 14)
		, (m_dwgreg.dwgctl >> 20) & 0xf
	);
}

void mga2064w_device::maccess_w(offs_t offset, u32 data, u32 mem_mask)
{
	const char *const pwidth_mnemonics[4] = {
		"PW8", "PW16", "PW32", "PW24"
	};
	COMBINE_DATA(&m_dwgreg.maccess);
	LOGDRAW("dwgreg: MACCESS %08x & %08x\n", data, mem_mask);
	LOGDRAW("\tpwidth %d %s|memreset %d|dither %d|dit555 %d\n"
		, m_dwgreg.maccess & 3, pwidth_mnemonics[m_dwgreg.maccess & 3]
		, BIT(m_dwgreg.maccess, 15)
		// nodither, flipped for convenience
		, !BIT(m_dwgreg.maccess, 30)
		, BIT(m_dwgreg.maccess, 31)
	);
}
/*
 * MGABASE1 + 1e10h FIFO Status (r/o)
 *
 * ---- -x-- ---- ---- BEMPTY Bus FIFO empty
 * ---- --x- ---- ---- BFULL Bus FIFO full
 * ---- ---- ---x xxxx FIFOCOUNT free locations in FIFO (max: 32)
 */
u32 mga2064w_device::fifo_status_r()
{
	return (1 << 9) | 32;
}

/*
 * MGABASE1 + 1e14h Status (r/o)
 *
 * ---- ---- ---- ---x ---- ---- ---- ---- DWGENGSTS
 * ---- ---- ---- ---- ---- ---- -x-- ---- EXTPEN
 * ---- ---- ---- ---- ---- ---- --x- ---- VLINEPEN
 * ---- ---- ---- ---- ---- ---- ---x ---- VSYNCPEN
 * ---- ---- ---- ---- ---- ---- ---- x--- VSYNCSTS
 * ---- ---- ---- ---- ---- ---- ---- -x-- PICKPEN
 */
u32 mga2064w_device::status_r()
{
	return m_vga->vsync_status() << 3;
}

void mga2064w_device::dwgreg_go_w(offs_t offset, u32 data, u32 mem_mask)
{
	space(AS_IO).write_dword(0x1c00 + offset * 4, data, mem_mask);
	draw_trigger();
}

/*
 * Drawing engine, pixel level
 *
 * In xy mode a pixel is at YDSTORG + y * PITCH + x (in pixels), MACCESS pwidth
 * gives its size. Clipping: CXLEFT <= x <= CXRIGHT, YTOP <= YDSTORG + y * PITCH <= YBOT
 * (YTOP/YBOT are pixel addresses, as X.org programs them). PLNWT masks the bits
 * written, the boolean op (bop) combines source S and destination D.
 */
int mga2064w_device::pixel_bytes() const
{
	static const int bytes[4] = { 1, 2, 4, 3 };
	return bytes[m_dwgreg.maccess & 3];
}

u32 mga2064w_device::read_pixel(u32 address)
{
	const int n = pixel_bytes();
	const u32 byte_address = address * n;
	u32 res = 0;
	for (int i = 0; i < n; i++)
		res |= m_vga->read_memory(byte_address + i) << (i * 8);
	return res;
}

void mga2064w_device::write_pixel(u32 address, u32 source, bool use_bop)
{
	const int n = pixel_bytes();
	const u32 byte_address = address * n;
	const u32 dest = read_pixel(address);
	u32 res = source;
	if (use_bop)
	{
		// bop is the truth table of S and D: bit (S << 1 | D)
		const u8 bop = (m_dwgreg.dwgctl >> 16) & 0xf;
		res = (BIT(bop, 0) ? (~source & ~dest) : 0)
			| (BIT(bop, 1) ? (~source & dest) : 0)
			| (BIT(bop, 2) ? (source & ~dest) : 0)
			| (BIT(bop, 3) ? (source & dest) : 0);
	}
	res = (dest & ~m_dwgreg.plnwt) | (res & m_dwgreg.plnwt);
	for (int i = 0; i < n; i++)
		m_vga->write_memory(byte_address + i, (res >> (i * 8)) & 0xff);
}

void mga2064w_device::plot(s32 x, s32 y, u32 source, bool use_bop)
{
	if (x < m_dwgreg.cxleft || x > m_dwgreg.cxright)
		return;
	// y is a row (xy format) or a line address in units of 32 pixels (linear format)
	const s64 line = s64(m_dwgreg.ydstorg) + s64(y) * (m_dwgreg.ylin ? 32 : m_dwgreg.pitch);
	// YTOP/YBOT hold the addresses of the first and last line (both included),
	// so the line address is compared, not the pixel address
	if (line < m_dwgreg.cytop || line > m_dwgreg.cybot)
		return;
	write_pixel(u32(line + x), source, use_bop);
}

// distance between two lines in the units of YDST
s32 mga2064w_device::row_step() const
{
	return m_dwgreg.ylin ? (m_dwgreg.pitch >> 5) : 1;
}

// 8x8 pattern from SRC0/SRC1 (PAT0/PAT1), screen origin, moved by SHIFT
bool mga2064w_device::pattern_bit(s32 x, s32 y) const
{
	const int col = (x + (m_dwgreg.shift & 7)) & 7;
	const int row = (y + ((m_dwgreg.shift >> 4) & 7)) & 7;
	const u32 word = m_dwgreg.src[row >> 2];
	return BIT(word, (row & 3) * 8 + (7 - col));
}

// colour of a monochrome source bit: FCOL for 1, BCOL for 0 unless transc
u32 mga2064w_device::mono_color(bool bit, bool &draw) const
{
	draw = bit || !BIT(m_dwgreg.dwgctl, 30);
	return bit ? m_dwgreg.fcol : m_dwgreg.bcol;
}

/*
 * TRAP: trapezoid fill, a rectangle when AR0-AR6 are zero (arzero)
 *
 * Each line fills FXLEFT up to FXRIGHT (excluded) if FXLEFT < FXRIGHT.
 * Left edge: AR0 = dy, AR1 = error term, AR2 = -|dx|, SGN sdxl (bit 1) x decreases
 * Right edge: AR6 = dy, AR4 = error term, AR5 = -|dx|, SGN sdxr (bit 5) x decreases
 * After a line the edge moves one step in x while the error term is negative,
 * adding dy each time, then the error term gets -|dx|. This is the stepping X.org
 * relies on (error term = -|dx| - e with its own Bresenham error e), and the
 * Win95 driver's values give the rounded edge positions with it.
 * SGN sdy (bit 2): the lines go upwards.
 * Solid uses FCOL, otherwise the 8x8 mono pattern (FCOL/BCOL, transc).
 * TODO: colour patterns, TRAP in linear mode
 */
static inline void trap_edge_step(s32 &x, s32 &err, s32 dy, s32 minor, s32 sx)
{
	if (err < 0 && dy > 0)
	{
		const s32 n = (-err + dy - 1) / dy;
		x += sx * n;
		err += n * dy;
	}
	err += minor;
}

void mga2064w_device::draw_trap()
{
	if (BIT(m_dwgreg.dwgctl, 7))
	{
		LOGWARN("\tTRAP in linear mode (unemulated)\n");
		return;
	}
	const bool solid = BIT(m_dwgreg.dwgctl, 11);
	const u8 bltmod = (m_dwgreg.dwgctl >> 25) & 0xf;
	if (!solid && bltmod != 0 && bltmod != 4)
		LOGWARN("\tTRAP pattern with bltmod %d unemulated (treated as mono)\n", bltmod);

	const u32 sgn = m_dwgreg.sgn;
	const s32 dyl = util::sext(m_dwgreg.ar[0], 18);
	s32 errl = util::sext(m_dwgreg.ar[1], 18);
	const s32 incl = util::sext(m_dwgreg.ar[2], 18);
	s32 errr = util::sext(m_dwgreg.ar[4], 18);
	const s32 incr = util::sext(m_dwgreg.ar[5], 18);
	const s32 dyr = util::sext(m_dwgreg.ar[6], 18);
	const s32 sxl = BIT(sgn, 1) ? -1 : 1;
	const s32 sxr = BIT(sgn, 5) ? -1 : 1;
	const s32 ystep = BIT(sgn, 2) ? -row_step() : row_step();
	s32 xl = m_dwgreg.fxleft;
	s32 xr = m_dwgreg.fxright;
	s32 y = m_dwgreg.ydst;

	for (int i = 0; i < m_dwgreg.len; i++)
	{
		// the pattern row comes from sellin in linear format
		const s32 prow = m_dwgreg.ylin ? (m_dwgreg.sellin + (BIT(sgn, 2) ? -i : i)) : y;
		for (s32 x = std::max<s32>(xl, m_dwgreg.cxleft); x < xr && x <= m_dwgreg.cxright; x++)
		{
			if (solid)
				plot(x, y, m_dwgreg.fcol);
			else
			{
				bool draw;
				const u32 color = mono_color(pattern_bit(x, prow), draw);
				if (draw)
					plot(x, y, color);
			}
		}
		trap_edge_step(xl, errl, dyl, incl, sxl);
		trap_edge_step(xr, errr, dyr, incr, sxr);
		y += ystep;
	}
	m_dwgreg.fxleft = s16(xl);
	m_dwgreg.fxright = s16(xr);
	m_dwgreg.ar[1] = u32(errl);
	m_dwgreg.ar[4] = u32(errr);
	m_dwgreg.ydst = y;
}

/*
 * LINE / AUTOLINE (Bresenham)
 *
 * a = max(|dx|, |dy|), b = min(|dx|, |dy|)
 * AR0 = 2b, AR1 = 2b - a - 1 + bias (error term), AR2 = 2b - 2a; the minor axis
 * steps while the error term is >= 0
 * bias (AUTOLINE): sdy, i.e. 1 for lines going up; a tie (exactly half a pixel)
 * then falls as in the Win95 GDI reference (GDITEST 16 bpp: the octant rule of
 * NT/Wine differed on the 2:1 rays to the lower left and upper right)
 * SGN: sdydxl (bit 0) x is the major axis, sdxl (bit 1) x decreases, sdy (bit 2) y decreases
 * LINE starts at XDST/YDST and steps LEN times; AUTOLINE works it out from
 * XDST/YDST (loaded by XYSTRT) and XYEND (AR0/AR2) and leaves the end point
 * as the next start. _OPEN leaves out the last pixel, _CLOSE draws it.
 */
void mga2064w_device::draw_line(bool autoinit, bool close)
{
	s32 x, y, err, inc_minor, inc_major;
	int steps;
	bool x_major, neg_x, neg_y;

	s32 end_x = 0, end_y = 0;
	if (autoinit)
	{
		// start at XDST/YDST: XYSTRT loads them (and AR5/AR6), a driver may also
		// write them directly or rely on the end of the previous line
		x = m_dwgreg.xdst;
		y = m_dwgreg.ydst;
		end_x = s32(m_dwgreg.ar[0]);
		end_y = s32(m_dwgreg.ar[2]);
		const s32 dx = end_x - x;
		const s32 dy = end_y - y;
		const s32 adx = std::abs(dx);
		const s32 ady = std::abs(dy);
		x_major = adx >= ady;
		neg_x = dx < 0;
		neg_y = dy < 0;
		const s32 a = x_major ? adx : ady;
		const s32 b = x_major ? ady : adx;
		inc_major = 2 * b;
		const s32 bias = neg_y ? 1 : 0;
		err = 2 * b - a - 1 + bias;
		inc_minor = 2 * b - 2 * a;
		steps = a;
		// the engine leaves its working values behind as with LINE
		m_dwgreg.ar[0] = u32(inc_major);
		m_dwgreg.ar[1] = u32(err);
		m_dwgreg.ar[2] = u32(inc_minor);
		m_dwgreg.sgn = (x_major ? 1 : 0) | (neg_x ? 2 : 0) | (neg_y ? 4 : 0);
		m_dwgreg.len = a;
	}
	else
	{
		if (BIT(m_dwgreg.dwgctl, 7))
		{
			LOGWARN("\tLINE in linear mode (unemulated)\n");
			return;
		}
		x = m_dwgreg.xdst;
		y = m_dwgreg.ydst;
		inc_major = util::sext(m_dwgreg.ar[0], 18);
		err = util::sext(m_dwgreg.ar[1], 18);
		inc_minor = util::sext(m_dwgreg.ar[2], 18);
		const u32 sgn = m_dwgreg.sgn;
		x_major = BIT(sgn, 0);
		neg_x = BIT(sgn, 1);
		neg_y = BIT(sgn, 2);
		steps = m_dwgreg.len;
	}

	if (!BIT(m_dwgreg.dwgctl, 11))
		LOGWARN("\tLINE without solid, line style unemulated (drawn solid)\n");

	const s32 sx = neg_x ? -1 : 1;
	const s32 sy = neg_y ? -1 : 1;
	for (int i = 0; i < steps + (close ? 1 : 0); i++)
	{
		plot(x, y, m_dwgreg.fcol);
		if (x_major)
			x += sx;
		else
			y += sy;
		if (err >= 0)
		{
			if (x_major)
				y += sy;
			else
				x += sx;
			err += inc_minor;
		}
		else
			err += inc_major;
	}
	m_dwgreg.ar[1] = u32(err);
	if (autoinit)
	{
		// the end point becomes the start of the next line (polylines)
		x = end_x;
		y = end_y;
		m_dwgreg.ar[5] = u32(x);
		m_dwgreg.ar[6] = u32(y);
	}
	m_dwgreg.xdst = x;
	m_dwgreg.ydst = y;
}

/*
 * BITBLT (BFCOL) and FBITBLT, xy mode
 *
 * AR3 source start, AR0 source end (pixel addresses), AR5 source y step (signed),
 * FXLEFT..FXRIGHT destination columns (right edge included), YDST/LEN rows.
 * SGN scanleft: AR3 is the right end of the line; sdy: the rows go upwards
 * (Linux matroxfb and X.org program it this way).
 * FBITBLT is the fast copy without boolean op and plane mask (always left to right).
 * Each line goes through a buffer, so overlapping copies on one line are right.
 */
void mga2064w_device::draw_bitblt_copy(bool fast)
{
	const s32 w = s32(m_dwgreg.fxright) - s32(m_dwgreg.fxleft) + 1;
	if (w <= 0)
		return;
	const u32 sgn = m_dwgreg.sgn;
	const bool scanleft = !fast && BIT(sgn, 0);
	const s32 dy = BIT(sgn, 2) ? -row_step() : row_step();
	const s32 src_step = util::sext(m_dwgreg.ar[5], 18);
	s32 src = util::sext(m_dwgreg.ar[3], 24);
	s32 y = m_dwgreg.ydst;
	const u32 plnwt = m_dwgreg.plnwt;
	if (fast)
		m_dwgreg.plnwt = ~0U;

	std::vector<u32> line(w);
	for (int i = 0; i < m_dwgreg.len; i++)
	{
		const s32 src_left = scanleft ? src - (w - 1) : src;
		for (s32 xi = 0; xi < w; xi++)
			line[xi] = read_pixel(u32(src_left + xi));
		for (s32 xi = 0; xi < w; xi++)
			plot(m_dwgreg.fxleft + xi, y, line[xi], !fast);
		src += src_step;
		y += dy;
	}
	m_dwgreg.plnwt = plnwt;
	m_dwgreg.ar[3] = u32(src);
	m_dwgreg.ar[0] = u32(s32(m_dwgreg.ar[0]) + src_step * m_dwgreg.len);
	m_dwgreg.ydst = y;
}

/*
 * BITBLT with the pattern bit: 8x8 colour pattern (Win95 dithered brushes at 256 colours)
 *
 * The pattern sits in off-screen memory, one row every AR5 pixels (32 from the
 * Win95C driver), the block aligned to 8 rows. AR3 points at the pattern pixel
 * for FXLEFT/YDST: bits 2-0 are the column, AR3 / AR5 mod 8 the row, both lined
 * up with the screen (x & 7, y & 7). The engine runs through the pattern
 * modulo 8 in x and y; AR0 (end of the row) and the scan direction don't change
 * which pattern pixel lands on a destination pixel.
 * Seen with LEN 1 per scanline (CorelDRAW fills) and whole rectangles with sdy.
 */
void mga2064w_device::draw_bitblt_pattern()
{
	const s32 w = s32(m_dwgreg.fxright) - s32(m_dwgreg.fxleft) + 1;
	if (w <= 0)
		return;
	s32 pitch = util::sext(m_dwgreg.ar[5], 18);
	if (pitch <= 0)
		pitch = 8;
	const u32 start = m_dwgreg.ar[3] & 0xffffff;
	const u32 x0 = start & 7;
	const u32 row_addr = start - x0;
	const u32 row0 = (row_addr / pitch) & 7;
	const u32 base = row_addr - row0 * pitch;
	const bool up = BIT(m_dwgreg.sgn, 2);
	const s32 dy = up ? -row_step() : row_step();

	u32 pat[8][8];
	for (int r = 0; r < 8; r++)
		for (int x = 0; x < 8; x++)
			pat[r][x] = read_pixel(base + r * pitch + x);

	s32 y = m_dwgreg.ydst;
	for (int i = 0; i < m_dwgreg.len; i++, y += dy)
	{
		const u32 r = (row0 + (up ? -i : i)) & 7;
		for (s32 xi = 0; xi < w; xi++)
			plot(m_dwgreg.fxleft + xi, y, pat[r][(x0 + xi) & 7], true);
	}
	m_dwgreg.ydst = y;
}

/*
 * BITBLT with a monochrome source (colour expansion)
 * AR3 start bit address in video memory (26 bits for 8 MB); BMONOLEF takes bit 0 of a byte first,
 * BMONOWF bit 7. xy (X.org): AR5 is the bit step from row to row; linear (Win95
 * text): the bits run on from row to row. 1 = FCOL, 0 = BCOL unless transc.
 * FXLEFT..FXRIGHT (included) and YDST/LEN give the area.
 */
void mga2064w_device::draw_bitblt_mono(bool linear)
{
	const bool lsb_first = ((m_dwgreg.dwgctl >> 25) & 0xf) == 0;
	const s32 w = s32(m_dwgreg.fxright) - s32(m_dwgreg.fxleft) + 1;
	if (w <= 0)
		return;
	const s32 step = linear ? w : util::sext(m_dwgreg.ar[5], 18);
	const s32 ystep = BIT(m_dwgreg.sgn, 2) ? -row_step() : row_step();
	// bit address: 8 MB need 26 bits (Win95 1024x768x24/32 keeps its font cache above 2 MB)
	u32 src = m_dwgreg.ar[3] & 0x3ffffff;
	s32 y = m_dwgreg.ydst;
	for (int i = 0; i < m_dwgreg.len; i++, src += step, y += ystep)
	{
		for (s32 xi = 0; xi < w; xi++)
		{
			const u32 bitaddr = (src + xi) & 0x3ffffff;
			const u8 byte = m_vga->read_memory(bitaddr >> 3);
			const bool bit = BIT(byte, lsb_first ? (bitaddr & 7) : (7 - (bitaddr & 7)));
			bool draw;
			const u32 color = mono_color(bit, draw);
			if (draw)
				plot(m_dwgreg.fxleft + xi, y, color);
		}
	}
	m_dwgreg.ar[3] = src & 0x3ffffff;
	m_dwgreg.ydst = y;
}

void mga2064w_device::draw_trigger()
{
	LOGDRAW("\tstart trigger\n");
	const u8 opcod = m_dwgreg.dwgctl & 0xf;
	const u8 bltmod = (m_dwgreg.dwgctl >> 25) & 0xf;

	if (m_dwgreg.state != DRAW_IDLE)
		LOGWARN("\t(in-flight! %d)\n", m_dwgreg.state);

	m_dwgreg.state = DRAW_IDLE;

	switch(opcod)
	{
		// LINE_OPEN / AUTOLINE_OPEN / LINE_CLOSE / AUTOLINE_CLOSE
		case 0: case 1: case 2: case 3:
			draw_line(BIT(opcod, 0), BIT(opcod, 1));
			break;
		// TRAP / RECT
		case 4:
			draw_trap();
			break;
		// BITBLT
		case 8:
		{
			if (BIT(m_dwgreg.dwgctl, 7))
			{
				// linear source: a mono bit stream from AR3 to AR0 without gaps
				// (Win95 text from the font cache: AR0 = AR3 + width * LEN - 1)
				if (bltmod != 0 && bltmod != 4)
				{
					LOGWARN("\tlinear BITBLT bltmod %d (unemulated)\n", bltmod);
					return;
				}
				draw_bitblt_mono(true);
			}
			else
			{
				if (bltmod == 0 || bltmod == 4)
				{
					draw_bitblt_mono(false);
					break;
				}
				if (bltmod != 2)
					LOGWARN("\txy BITBLT bltmod %d unemulated, copied as BFCOL\n", bltmod);
				if (BIT(m_dwgreg.dwgctl, 29))
					draw_bitblt_pattern();
				else
					draw_bitblt_copy(false);
			}
			break;
		}
		// ILOAD
		case 9:
			m_dwgreg.state = DRAW_ILOAD;
			m_dwgreg.current_x = 0;
			m_dwgreg.current_y = 0;
			m_iload.width = s32(m_dwgreg.fxright) - s32(m_dwgreg.fxleft) + 1;
			m_iload.rows = m_dwgreg.len;
			m_iload.acc = 0;
			m_iload.have = 0;
			m_iload.mono = (bltmod == 0 || bltmod == 4);
			m_iload.lsb_first = (bltmod == 0);
			m_iload.bltmod = bltmod;
			if (!m_iload.mono && bltmod != 2 && bltmod != 3 && bltmod != 7 && bltmod != 0xb && bltmod != 0xf)
				LOGWARN("\tILOAD bltmod %d unemulated, loaded as BFCOL\n", bltmod);
			if (m_iload.width <= 0 || m_iload.rows <= 0)
				m_dwgreg.state = DRAW_IDLE;
			break;
		// IDUMP
		case 0xa:
			m_dwgreg.state = DRAW_IDUMP;
			m_dwgreg.current_x = 0;
			m_dwgreg.current_y = 0;
			m_idump.row = util::sext(m_dwgreg.ar[3], 24);
			m_idump.step = BIT(m_dwgreg.dwgctl, 7) ? 0 : util::sext(m_dwgreg.ar[5], 18);
			m_idump.width = s32(m_dwgreg.fxright) - s32(m_dwgreg.fxleft) + 1;
			m_idump.rows = m_dwgreg.len;
			m_idump.x = 0;
			m_idump.acc = 0;
			m_idump.have = 0;
			if (!m_idump.step)
				m_idump.step = m_idump.width;   // linear: the rows follow each other
			if (bltmod != 2 && bltmod != 7)
				LOGWARN("\tIDUMP bltmod %d unemulated, dumped as BFCOL\n", bltmod);
			if (m_idump.width <= 0 || m_idump.rows <= 0)
				m_dwgreg.state = DRAW_IDLE;
			break;
		// FBITBLT
		case 0xc:
			if (BIT(m_dwgreg.dwgctl, 7))
			{
				LOGWARN("\tFBITBLT in linear mode (unemulated)\n");
				return;
			}
			draw_bitblt_copy(true);
			break;
		default:
			LOGWARN("\topcod %d unemulated\n", opcod);
			break;
	}

	LOGDRAW("\n");
}

/*
 * IDUMP: the host reads a screen area through the DMA window.
 * AR3 source start, AR5 source row step (pixel addresses, as BITBLT), the width
 * is FXRIGHT - FXLEFT + 1 and LEN the number of rows. Packed pixels in the frame
 * buffer format, each row padded to a dword (Win95 at 32 bpp reads exactly
 * width * LEN dwords for its BU32RGB dumps).
 */
u32 mga2064w_device::dmawin_idump_r(offs_t offset, u32 mem_mask)
{
	LOGPIXELXFER("dmawin_idump_r [%08x] & %08x %d %d (state %d)\n", offset * 4, mem_mask, m_idump.x, m_idump.rows, m_dwgreg.state);
	if (m_dwgreg.state != DRAW_IDUMP)
	{
		if (!machine().side_effects_disabled())
			LOGWARN("Unemulated IDUMP read state [%08x] mem_mask %08x\n", offset * 4, mem_mask);
		return 0;
	}
	if (machine().side_effects_disabled())
		return 0;

	// the pixel bytes run on within a row (24 bpp pixels may straddle two dwords)
	const int n = pixel_bytes();
	u32 res = 0;
	int b = 0;
	while (b < 4)
	{
		if (!m_idump.have)
		{
			if (m_idump.x >= m_idump.width)
				break;
			m_idump.acc = read_pixel(u32(m_idump.row + m_idump.x));
			m_idump.have = n;
			m_idump.x++;
		}
		res |= (m_idump.acc & 0xff) << (b * 8);
		m_idump.acc >>= 8;
		m_idump.have--;
		b++;
	}
	if (m_idump.x >= m_idump.width && !m_idump.have)
	{
		m_idump.x = 0;
		m_idump.row += m_idump.step;
		if (--m_idump.rows <= 0)
		{
			m_dwgreg.state = DRAW_IDLE;
			m_dwgreg.ar[3] = u32(m_idump.row);
		}
	}
	return res;
}

/*
 * Host colour formats of ILOAD: BU32RGB/BU24RGB hold 8:8:8 with red in the top
 * byte (as the 32 bpp frame buffer), the BGR forms have red and blue swapped.
 * They are reduced to the frame buffer format (16 bpp 5:6:5 or 5:5:5, no dither).
 * TODO: 8 bpp (palette) has no direct conversion
 */
u32 mga2064w_device::host_to_pixel(u32 data, u8 bltmod) const
{
	if (bltmod != 3 && bltmod != 7 && bltmod != 0xb && bltmod != 0xf)
		return data;
	u8 r = (data >> 16) & 0xff, g = (data >> 8) & 0xff, b = data & 0xff;
	if (bltmod == 3 || bltmod == 0xb)
		std::swap(r, b);
	switch (m_dwgreg.maccess & 3)
	{
		case 1:
			if (BIT(m_dwgreg.maccess, 31))   // dit555
				return ((r >> 3) << 10) | ((g >> 3) << 5) | (b >> 3);
			return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3);
		case 2:
		case 3:
			return (r << 16) | (g << 8) | b;
		default:
			return data & 0xff;
	}
}

// one pixel of an ILOAD stream; true at the end of a row
bool mga2064w_device::iload_pixel(u32 color, bool opaque)
{
	if (opaque)
		plot(m_dwgreg.fxleft + m_dwgreg.current_x, m_dwgreg.ydst + m_dwgreg.current_y * row_step(), color);
	if (++m_dwgreg.current_x < m_iload.width)
		return false;
	m_dwgreg.current_x = 0;
	m_dwgreg.current_y++;
	if (--m_iload.rows <= 0)
	{
		m_dwgreg.state = DRAW_IDLE;
		m_dwgreg.ydst += m_dwgreg.current_y * row_step();
	}
	return true;
}

/*
 * ILOAD: the host writes the image to the DMA window, one dword at a time.
 * Colour (BFCOL): packed pixels of the current width, each row padded to a dword.
 * Mono (BMONOLEF: bit 0 first, BMONOWF: bit 7 of each byte first): 1 = FCOL,
 * 0 = BCOL unless transc; in xy mode each row starts on a new dword, in linear
 * mode the bits run on (X.org pads the width to 32 anyway).
 * FXLEFT..FXRIGHT (included) and YDST/LEN give the area, CXBNDRY clips.
 */
void mga2064w_device::dmawin_iload_w(offs_t offset, u32 data, u32 mem_mask)
{
	LOGPIXELXFER("dmawin_iload_w [%08x] %08x & %08x %d %d (state %d)\n", offset * 4, data, mem_mask, m_dwgreg.current_x, m_dwgreg.current_y, m_dwgreg.state);
	if (m_dwgreg.state != DRAW_ILOAD)
	{
		LOGWARN("Unemulated ILOAD write state [%08x] %08x & %08x\n", offset * 4, data, mem_mask);
		return;
	}

	if (m_iload.mono)
	{
		const bool linear = BIT(m_dwgreg.dwgctl, 7);
		for (int b = 0; b < 4 && m_dwgreg.state == DRAW_ILOAD; b++)
		{
			const u8 byte = (data >> (b * 8)) & 0xff;
			for (int k = 0; k < 8; k++)
			{
				const bool bit = BIT(byte, m_iload.lsb_first ? k : (7 - k));
				bool draw;
				const u32 color = mono_color(bit, draw);
				if (iload_pixel(color, draw) && !linear)
					return;   // the next row starts with the next dword
				if (m_dwgreg.state != DRAW_ILOAD)
					return;
			}
		}
		return;
	}

	// BU32BGR/BU32RGB: one dword per pixel, BU24BGR/BU24RGB: three bytes, else frame buffer format
	const u8 bltmod = m_iload.bltmod;
	const int n = (bltmod == 3 || bltmod == 7) ? 4 : (bltmod == 0xb || bltmod == 0xf) ? 3 : pixel_bytes();
	for (int b = 0; b < 4; b++)
	{
		m_iload.acc |= ((data >> (b * 8)) & 0xff) << (m_iload.have * 8);
		if (++m_iload.have < n)
			continue;
		const u32 color = host_to_pixel(m_iload.acc, bltmod);
		m_iload.acc = 0;
		m_iload.have = 0;
		if (iload_pixel(color, true) || m_dwgreg.state != DRAW_ILOAD)
			return;   // rows are padded to a dword
	}
}

// TODO: this should really be a subclass of VGA
void mga2064w_device::legacy_memory_map(address_map &map)
{
	map(0xa0000, 0xbffff).rw(FUNC(mga2064w_device::vram_r), FUNC(mga2064w_device::vram_w));
}

void mga2064w_device::legacy_io_map(address_map &map)
{
	map(0x03b0, 0x03df).m(m_vga, FUNC(matrox_vga_device::io_map));
}

uint8_t mga2064w_device::vram_r(offs_t offset)
{
	return downcast<matrox_vga_device *>(m_vga.target())->mem_r(offset);
}

void mga2064w_device::vram_w(offs_t offset, uint8_t data)
{
	downcast<matrox_vga_device *>(m_vga.target())->mem_w(offset, data);
}

void mga2064w_device::map_extra(uint64_t memory_window_start, uint64_t memory_window_end, uint64_t memory_offset, address_space *memory_space,
							uint64_t io_window_start, uint64_t io_window_end, uint64_t io_offset, address_space *io_space)
{
	if (BIT(command, 1))
		memory_space->install_readwrite_handler(0xa0000, 0xbffff, read8sm_delegate(*this, FUNC(mga2064w_device::vram_r)), write8sm_delegate(*this, FUNC(mga2064w_device::vram_w)));

	if (BIT(command, 0) && BIT(m_option, 8))
		io_space->install_device(0x0000, 0xffff, *this, &mga2064w_device::legacy_io_map);
}

/*
 * PCI $40 OPTION
 *
 *    [31]    powerpc: Power PC mode
 *    [30]     biosen: BIOS enable (0 = makes the expansion ROM to disconnect)
 *    [29]    noretry: 1 = disables PCI retries on initial data transfers
 * [28:24]  productid: (r/o) strapped thru MDQ<4:0>
 *    [21]             set by the BIOS and Linux matroxfb, meaning unknown
 *    [20]   eepromwt: EEPROM write enable (for a flash ROM?)
 * [19:16]     rfhcnt: refresh counter (BIOS sets 0Ch)
 *    [12] interleave: enable memory interleave (0 = 32-bit RAMDAC, 1 = 64-bit)
 *                     effectively changes VRAM calcs in VGA core
 *     [8]    vgaioen: enables VGA I/O range
 *
 * TODO: biosen does not switch the expansion ROM off yet
 */
u32 mga2064w_device::option_r()
{
	return m_option;
}

void mga2064w_device::option_w(offs_t offset, u32 data, u32 mem_mask)
{
	u32 const old = m_option;
	// 28:24 are strapped
	mem_mask &= ~0x1f000000;
	COMBINE_DATA(&m_option);
	LOG("OPTION %08x & %08x -> %08x\n", data, mem_mask, m_option);
	// interleave (bit 12) sets the units of the CRTC offset and start address
	if (BIT(old ^ m_option, 12))
		m_vga->set_option_interleave(BIT(m_option, 12));
	if (BIT(old ^ m_option, 8))
		remap_cb();

	// TODO: matters for big endian hosts
	if (BIT(m_option, 31))
		popmessage("mga2064w.cpp: unemulated Power PC mode!");
}

/*
 * MGA_INDEX / MGA_DATA
 * aliases for accessing mgabase1 thru PCI config space
 * i.e. a backdoor for x86 in real mode
 */

u32 mga2064w_device::mga_index_r()
{
	if (!machine().side_effects_disabled())
		LOGALIAS("MGA_INDEX read\n");
	return m_mgabase1_real_index & 0x3ffc;
}

void mga2064w_device::mga_index_w(offs_t offset, u32 data, u32 mem_mask)
{
	// VESA BIOS sets up $3c0a while accessing with mask 0x00ff0000
	// bits 0-1 are reserved and don't respond, assume mistake
	LOGALIAS("MGA_INDEX write %08x %08x\n", data, mem_mask);
	COMBINE_DATA(&m_mgabase1_real_index);
	m_mgabase1_real_index &= 0x3ffc;
}

u32 mga2064w_device::mga_data_r(offs_t offset, u32 mem_mask)
{
	return space(AS_IO).read_dword(m_mgabase1_real_index, mem_mask);
}

void mga2064w_device::mga_data_w(offs_t offset, u32 data, u32 mem_mask)
{
	space(AS_IO).write_dword(m_mgabase1_real_index, data, mem_mask);
}

// license:BSD-3-Clause
// copyright-holders: Angelo Salese
/**************************************************************************************************

1st Generation Chips & Technologies VGA cores, up to F65548

(F65550+ "HiQVision" looks very different and will go in a separate file / structure,
where they ditched the exclusive $3d6/$3d7 address spacing for inheriting them in regular
VGA spaces)

**************************************************************************************************/

#include "emu.h"
#include "pc_vga_chips.h"

#include "screen.h"

#define LOG_XR (1U << 1) // log extended info about registers writes

#define VERBOSE (LOG_GENERAL)
//#define LOG_OUTPUT_FUNC osd_printf_info
#include "logmacro.h"

#define LOGXR(...)     LOGMASKED(LOG_XR,  __VA_ARGS__)

DEFINE_DEVICE_TYPE(F65535_VGA,  f65535_vga_device,  "f65535_vga",  "Chips and Technologies F65535 VGA i/f")

f65535_vga_device::f65535_vga_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock)
	: svga_device(mconfig, F65535_VGA, tag, owner, clock)
{
	m_main_if_space_config = address_space_config("io_regs", ENDIANNESS_LITTLE, 8, 4, 0, address_map_constructor(FUNC(f65535_vga_device::io_3bx_3dx_map), this));
	m_ext_space_config = address_space_config("ext_regs", ENDIANNESS_LITTLE, 8, 8, 0, address_map_constructor(FUNC(f65535_vga_device::ext_map), this));
}

device_memory_interface::space_config_vector f65535_vga_device::memory_space_config() const
{
	auto r = svga_device::memory_space_config();
	r.emplace_back(std::make_pair(EXT_REG,     &m_ext_space_config));
	return r;
}


void f65535_vga_device::device_start()
{
	svga_device::device_start();

	save_item(NAME(m_ext_index));
	save_item(NAME(m_cpu_interface_1));
	save_item(NAME(m_memory_control_1));
	save_item(NAME(m_memory_control_2));
	save_item(NAME(m_palette_control));
	save_item(NAME(m_cpu_paging));
	save_item(NAME(m_start_address_top));
	save_item(NAME(m_software_flags_0));
	save_item(NAME(m_horizontal_overflow));
	save_item(NAME(m_alt_h_panel_size));

	save_item(NAME(m_video_interface));
	save_item(NAME(m_software_flags_1));
	save_item(NAME(m_clock_control));
	save_item(NAME(m_software_flags_2));

	save_item(NAME(m_display_type));
	save_item(NAME(m_h_compensation));
	save_item(NAME(m_v_compensation));

	save_item(NAME(m_output_drive));

	// TODO: 0x04 part guessed, not provided in doc
	m_chip_version = 0xc0 | 0x04;
}

void f65535_vga_device::device_reset()
{
	svga_device::device_reset();

	m_ext_index = 0;
	m_cpu_interface_1 = 0;
	m_memory_control_1 = m_memory_control_2 = 0;
	m_palette_control = 0;
	m_cpu_paging = 0;
	m_start_address_top = 0;
	m_software_flags_0 = m_software_flags_1 = m_software_flags_2 = 0;
	m_horizontal_overflow = 0;
	m_alt_h_panel_size = 0;
	m_video_interface = 0;
	m_display_type = 0;
	m_h_compensation = 0;
	m_v_compensation = 0;
	m_v_line_replication = 0;
	m_output_drive = 0;
}

void f65535_vga_device::io_3bx_3dx_map(address_map &map)
{
	svga_device::io_3bx_3dx_map(map);
	map(0x06, 0x06).lrw8(
		NAME([this] (offs_t offset) { return m_ext_index; }),
		NAME([this] (offs_t offset, u8 data) { m_ext_index = data; })
	);
	map(0x07, 0x07).lrw8(
		NAME([this] (offs_t offset) { return space(EXT_REG).read_byte(m_ext_index); }),
		NAME([this] (offs_t offset, u8 data) { space(EXT_REG).write_byte(m_ext_index, data); })
	);
}

// XRnn
void f65535_vga_device::ext_map(address_map &map)
{
	map(0x00, 0x00).lr8(NAME([this] () { LOG("XR00: read version\n"); return m_chip_version; }));
	// Configuration
	// TODO: configurable via external pull-down
	map(0x01, 0x01).lr8(NAME([this] () { LOG("XR01: read configuration\n"); return 0x01; }));
	// CPU Interface Control 1
	map(0x02, 0x02).lrw8(
		NAME([this] () { return m_cpu_interface_1 | (vga.attribute.state << 7); }),
		NAME([this] (offs_t offset, u8 data) {
			LOG("XR02: CPU Interface Control 1 %02x\n", data);
			LOGXR("\tCPU i/f %d-bit | Clock Mode %s | Attribute %d | I/O Address Decoding %s | $83c6 enable %d\n"
				, BIT(data, 0) ? 16 : 8
				, BIT(data, 1) ? "Digital Monitor" : "Normal"
				, (data >> 3) & 3
				, BIT(data, 5) ? "10-bit only" : "16-bit"
				// Palette decoding, extra decoding at $83c6~$83c9 if enabled,
				// $3c6~$3c9 only otherwise
				, BIT(data, 6)
				// bit 7 read only, reads the Attribute f/f
			);
			m_cpu_interface_1 = data & 0x7f;
		})
	);
//  map(0x03, 0x03) CPU Interface Control 2 / ROM Interface (F64300, F65540+)
	// Memory Control 1
	map(0x04, 0x04).lrw8(
		NAME([this] () { return m_memory_control_1; }),
		NAME([this] (offs_t offset, u8 data) {
			LOG("XR04: Memory Control 1 %02x\n", data);
			LOGXR("\tMemory Configuration %d | Memory Wraparound %d | Write Buffer Enable %d\n"
				, data & 3
				, BIT(data, 2)
				, BIT(data, 5)
			);
			m_memory_control_1 = data;
		})
	);
	// Memory Control 2
	map(0x05, 0x05).lrw8(
		NAME([this] () { return m_memory_control_2; }),
		NAME([this] (offs_t offset, u8 data) {
			LOG("XR05: Memory Control 2 %02x\n", data);
			// RAS/CAS stuff + PC Video Interface Enable on bit 6
			m_memory_control_2 = data;
		})
	);
	// Palette Control
	map(0x06, 0x06).lrw8(
		NAME([this] () { return m_palette_control; }),
		NAME([this] (offs_t offset, u8 data) {
			LOG("XR06: Palette Control %02x\n", data);
			LOGXR("\tDisable Pixel Data Pins %d | Disable Internal DAC %d | Display Mode Color %d | PC Video Color Key Enable %d | Bypass Internal VGA Palette %d | Color Reduction Select %d\n"
				, BIT(data, 0)
				, BIT(data, 1)
				, (data >> 2) & 3
				, BIT(data, 4)
				, BIT(data, 5)
				, (data >> 6) & 3
			);

			m_palette_control = data;
			flush_true_color_mode();
		})
	);
//  map(0x07, 0x07) <reserved> (I/O Base)
//  map(0x08, 0x08) Linear Addressing Base L (F64300 only)
//  map(0x09, 0x09) <reserved> Linear Base H
//  map(0x0a, 0x0a) <reserved> XRAM Mode
	// CPU Paging
	map(0x0b, 0x0b).lrw8(
		NAME([this] () { return m_cpu_paging; }),
		NAME([this] (offs_t offset, u8 data) {
			LOG("XR0B: CPU Paging %02x\n", data);
			LOGXR("\tMemory Mapping Mode %d | %s Mapping | CPU Address /4 %d | Extended Text Mode %d | Linear Addressing Enable %d | Linear Address Size %d\n"
				, BIT(data, 0)
				, BIT(data, 1) ? "Dual" : "Single"
				, BIT(data, 2)
				, BIT(data, 3)
				, BIT(data, 4)
				, BIT(data, 5) ? 1024 : 512
			);
			m_cpu_paging = data;
		})
	);
	// Start Address Top
	map(0x0c, 0x0c).lrw8(
		NAME([this] () { return m_start_address_top; }),
		NAME([this] (offs_t offset, u8 data) {
			LOG("XR0C: Start Address Top %02x\n", data);
			m_start_address_top = data & 3;
			// TODO: assume latching in start_addr_latch
		})
	);
//  map(0x0d, 0x0d) Auxiliary Offset
//  map(0x0e, 0x0e) Text Mode Control
	// Software Flags 0
	// (defined by BIOS or driver, has no actual function)
	map(0x0f, 0x0f).lrw8(
		NAME([this] () { return m_software_flags_0; }),
		NAME([this] (offs_t offset, u8 data) {
			LOG("XR0F: Software Flags %02x\n", data);
			LOGXR("\tMemory Size %d | True Color %d | Packed-Pixel Mode Dot Clock %d | Interlace Select %d | Text Compensation %d\n"
				// 00 256KB
				// 01 512KB
				// 1x 1MB
				, data & 3
				, BIT(data, 4)
				, BIT(data, 5)
				, BIT(data, 6)
				, BIT(data, 7)
			);
			m_software_flags_0 = data;
		})
	);
//  map(0x10, 0x10) Single/Low Map
//  map(0x11, 0x11) High Map
//  map(0x14, 0x14) Emulation Mode
//  map(0x15, 0x15) Write Protect
//  map(0x16, 0x16) Vertical Overflow (F64300 only)
	// Horizontal Overflow (F64300 only)
	map(0x17, 0x17).lrw8(
		NAME([this] () { return m_horizontal_overflow; }),
		NAME([this] (offs_t offset, u8 data) {
			// TODO: as the comment claims this shouldn't exist in F65535
			// ptpc110 BIOS still writes with zeroes, left-over?
			if (data)
				popmessage("pc_vga_chips.cpp: XR17 actually written to %02x", data);
			m_horizontal_overflow = data;
		})
	);
//  map(0x18, 0x18) Alt H Disp End
//  map(0x19, 0x19) Alt H Sync Start
//  map(0x1a, 0x1a) Alt H Sync End
//  map(0x1b, 0x1b) Alt H Total
	// Alt H Blank Start / H Panel Size
	map(0x1c, 0x1c).lrw8(
		NAME([this] () { return m_alt_h_panel_size; }),
		NAME([this] (offs_t offset, u8 data) {
			// FP: Panel Size + 1 * 8 or 9
			// CRT: Alt Horizontal Blank Start in CGA/Hercules modes
			LOG("XR1C: H Panel Size %02x\n", data);
			m_alt_h_panel_size = data;
		})
	);
//  map(0x1d, 0x1d) Alt H Blank End
//  map(0x1e, 0x1e) Alt Offset
//  map(0x1f, 0x1f) Virtual EGA Switch

//  map(0x21, 0x21) Alt H Sync Start Ext Modes
//  map(0x22, 0x22) Alt H Sync End Ext Modes
//  map(0x23, 0x23) Alt H Total Ext
//  map(0x24, 0x24) FP Alt Max Scanline
//  map(0x25, 0x25) FP Alt Text Mode H Virtual Panel Size
//  map(0x26, 0x26) Alt H Sync Start

	// Video Interface
	map(0x28, 0x28).lrw8(
		NAME([this] () { return m_video_interface; }),
		NAME([this] (offs_t offset, u8 data) {
			LOG("XR28: Video Interface %02x\n", data);
			LOGXR("\tBlank / Display Enable Select %d | 256-Color Video Path %d | Interlace %d | 8-bit Video Pixel Panning %d | Tall Font Replication %d\n"
				// CRT mode only
				, BIT(data, 0)
				, BIT(data, 4)
				, BIT(data, 5)
				, BIT(data, 6)
				, BIT(data, 7)
			);
			// TODO: easy to implement but applies to CRT only
			if (BIT(data, 5))
				popmessage("pc_vga_chips.cpp: Interlace Enable");
			m_video_interface = data;
		})
	);
//  map(0x29, 0x29) Half Line Compare

	// Software Flags 1
	map(0x2b, 0x2b).lrw8(
		NAME([this] () { return m_software_flags_1; }),
		NAME([this] (offs_t offset, u8 data) {
			LOG("XR2B: Software Flags 1 (Current Display Mode) %02x\n", data);
			m_software_flags_1 = data;
		})
	);
//  map(0x2c, 0x2c) FLM Delay
//  map(0x2d, 0x2d) LP Delay (Comp Disabled)
//  map(0x2e, 0x2e) LP Delay (Comp Enabled)
//  map(0x2f, 0x2f) LP Width

	// Clock Control (F64300, F65540+)
	// Programmed in F65535 anyway (not on '30 really?)
	map(0x30, 0x33).lrw8(
		NAME([this] (offs_t offset) { return m_clock_control[offset]; }),
		NAME([this] (offs_t offset, u8 data) {
			LOG("XR%02x: Clock Control %02x\n", offset + 0x30, data);
			m_clock_control[offset] = data;
		})
	);

//  map(0x3a, 0x3c) Color Key (F64300, F65540+)
//  map(0x3d, 0x3f) Color Key Mask (F64300, F65540+)
//  map(0x40, 0x40) <reserved> BitBlt Config (F64300, F65540+)

	// Software Flag 2
	map(0x44, 0x44).lrw8(
		NAME([this] () { return m_software_flags_2; }),
		NAME([this] (offs_t offset, u8 data) {
			LOG("XR44: Software Flags 2 %02x\n", data);
			LOGXR("\tSet Panel Type #%d%s | Optimal Compensation Enable %d\n"
				, data & 0xf
				, BIT(data, 3) ? " <reserved>!" : ""
				, BIT(data, 4)
			);
			m_software_flags_2 = data;
		})
	);
//  map(0x45, 0x45) Software Flag 3 (F65540+)

//  map(0x4f, 0x4f) Panel Format 2 (F65540+)
//  map(0x50, 0x50) Panel Format 1
	// Display Type
	map(0x51, 0x51).lrw8(
		NAME([this] (offs_t offset) { return m_display_type; }),
		NAME([this] (offs_t offset, u8 data) {
			LOG("XR51: Display Type %02x\n", data);
			m_display_type = data;
		})
	);
//  map(0x52, 0x52) Power Down Control / Refresh Control
//  map(0x53, 0x53) Panel Format 3
//  map(0x54, 0x54) Panel Interface
	// H Compensation
	map(0x55, 0x55).lrw8(
		NAME([this] () { return m_h_compensation; }),
		NAME([this] (offs_t offset, u8 data) {
			LOG("XR55: H Compensation %02x\n", data);
			m_h_compensation = data;
		})
	);
//  map(0x56, 0x56) H Centering
	// V Compensation
	map(0x57, 0x57).lrw8(
		NAME([this] () { return m_v_compensation; }),
		NAME([this] (offs_t offset, u8 data) {
			LOG("XR57: V Compensation %02x\n", data);
			m_v_compensation = data;
		})
	);
//  map(0x58, 0x58) V Centering
//  map(0x59, 0x59) V Line Insertion
	// V Line Replication
	map(0x5a, 0x5a).lrw8(
		NAME([this] () { return m_v_line_replication; }),
		NAME([this] (offs_t offset, u8 data) {
			LOG("XR5A: V Line Replication %02x\n", data);
			m_v_line_replication = data;
		})
	);
//  map(0x5b, 0x5b) Power Sequencing Delay
//  map(0x5c, 0x5c) Activity Indicator Control (F65540+)
//  map(0x5d, 0x5d) FP Diag (F65540+)
//  map(0x5e, 0x5e) M(ACDCLK) Control
//  map(0x5f, 0x5f) Power Down Mode Refresh
//  map(0x60, 0x60) Blink Rate Control
//  map(0x61, 0x61) SmartMap Control
//  map(0x62, 0x62) SmartMap Shift Parameter
//  map(0x63, 0x63) SmartMap Color Mapping Control
//  map(0x64, 0x64) FP Alt Vertical Total
//  map(0x65, 0x65) FP Alt Overflow
//  map(0x66, 0x66) FP Alt Vertical Sync Start
//  map(0x67, 0x67) FP Alt Vertical Sync End
//  map(0x68, 0x68) FP V Panel Size

	// Programmable Output Drive
	map(0x6c, 0x6c).lrw8(
		NAME([this] () { return m_output_drive; }),
		NAME([this] (offs_t offset, u8 data) {
			LOG("XR6C: Programmable Output Drive %02x\n", data);
			// Double rate various interfaces
			m_output_drive = data;
		})
	);

//  map(0x6e, 0x6e) Polynomial FRC Control
//  map(0x6f, 0x6f) Frame Buffer Control
//  map(0x70, 0x70) Setup / Disable Control
//  map(0x71, 0x71) <reserved> GPIO Control (F64300 only)
//  map(0x72, 0x72) GPIO Data (F64300 only)
//  map(0x73, 0x73) DPMS Control / Misc Control (F64300, F65540+)
//  map(0x74, 0x74) <reserved> Configuration 2 (F64300 only)
//  map(0x75, 0x75) <reserved> Software Flags 3 (F64300 only)

//  map(0x7d, 0x7d) FP Compensation Diagnostic (r/o)
//  map(0x7e, 0x7e) CGA / Hercules Color Select
//  map(0x7f, 0x7f) Diagnostic
}

void f65535_vga_device::flush_true_color_mode()
{
	svga.rgb8_en = svga.rgb15_en = svga.rgb16_en = svga.rgb24_en = svga.rgb32_en = 0;
	const u8 display_mode = (m_palette_control >> 2) & 3;
	if (!display_mode)
	{
		LOG("\tVGA mode\n");
		return;
	}

	switch(display_mode)
	{
		case 1: LOG("\tSierra mode 5-5-5\n"); svga.rgb15_en = 1; break;
		// TODO: untested, should probably be rgb32_en
		case 2: LOG("\tTrue Color\n"); svga.rgb24_en = 1; break;
		case 3: LOG("\tXGA mode 5-6-5\n"); svga.rgb16_en = 1; break;
	}

	// TODO: may require that or segmented mode support in mem_r/_w
	popmessage("pc_vga_chips.cpp: needs mem_linear_r/_w");

	recompute_params();
}


/**************************************************************************************************

F65545 (VL-Bus/PCI, 1 MiB)

Superset of the F65540. Implements what the 284.x VGA BIOS and the DOS/Windows drivers need for
the flat panel models it sits in:
- XR register file (anything not explained below is simply stored and read back);
- CPU paging thru XR0B/XR10/XR11 (4 KiB granularity, single or dual 32 KiB windows);
- extended packed pixel modes (XR28 bit 4 for 256 colors, XR06 bits 3-2 for 15/16/24 bpp);
- flat panel output: when XR51 bit 2 is set the picture is placed on a panel whose size the BIOS
  programs in XR1C (width / 8 - 1) and XR68/XR65 (height - 1).
  Smaller modes are centered, vertical compensation (XR57 bit 0) stretches them to panel height.

TODO:
- BitBLT engine and hardware cursor ($83d0-$bfd0, DR00-DR0F), needed by the Windows driver;
- horizontal compensation, tall font (8x19) and line insertion modes are approximated;
- programmable clock synthesizer (XR30-XR33), refresh rate is guessed for CLK2;
- planar modes with more than 64 KiB per plane (1024x768x16).

**************************************************************************************************/

DEFINE_DEVICE_TYPE(F65545_VGA,  f65545_vga_device,  "f65545_vga",  "Chips and Technologies F65545 VGA i/f")

f65545_vga_device::f65545_vga_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock)
	: svga_device(mconfig, F65545_VGA, tag, owner, clock)
{
	m_main_if_space_config = address_space_config("io_regs", ENDIANNESS_LITTLE, 8, 4, 0, address_map_constructor(FUNC(f65545_vga_device::io_3bx_3dx_map), this));
	m_ext_space_config = address_space_config("ext_regs", ENDIANNESS_LITTLE, 8, 8, 0, address_map_constructor(FUNC(f65545_vga_device::ext_map), this));
}

device_memory_interface::space_config_vector f65545_vga_device::memory_space_config() const
{
	auto r = svga_device::memory_space_config();
	r.emplace_back(std::make_pair(EXT_REG,     &m_ext_space_config));
	return r;
}

void f65545_vga_device::device_start()
{
	svga_device::device_start();

	m_fp_bitmap.allocate(1280, 1024);

	save_item(NAME(m_ext_index));
	save_item(NAME(m_xr));
}

void f65545_vga_device::device_reset()
{
	svga_device::device_reset();

	m_ext_index = 0;
	std::fill(std::begin(m_xr), std::end(m_xr), 0);
}

// The XR index/data pair sits at $3d6/$3d7 regardless of the mono/colour I/O
// address select in the miscellaneous output register: the VGA BIOS programs
// the panel registers before it sets up a colour mode.
void f65545_vga_device::io_map(address_map &map)
{
	svga_device::io_map(map);
	map(0x26, 0x26).lrw8(
		NAME([this] (offs_t offset) { return m_ext_index; }),
		NAME([this] (offs_t offset, u8 data) { m_ext_index = data; })
	);
	map(0x27, 0x27).lrw8(
		NAME([this] (offs_t offset) { return space(EXT_REG).read_byte(m_ext_index); }),
		NAME([this] (offs_t offset, u8 data) { space(EXT_REG).write_byte(m_ext_index, data); })
	);
}

void f65545_vga_device::ext_map(address_map &map)
{
	map(0x00, 0x7f).rw(FUNC(f65545_vga_device::xr_r), FUNC(f65545_vga_device::xr_w));
}

u8 f65545_vga_device::xr_r(offs_t offset)
{
	switch (offset)
	{
		// Chip version, the 284.x BIOS checks for $d8 to tell a 65545 apart from a 65540
		case 0x00: return 0xd8;
		// Configuration, latched from the memory data pins at reset (VL-Bus, 1 MiB)
		// TODO: verify against a real board
		case 0x01: return 0x01;
		// CPU Interface Control 1, bit 7 reads back the attribute flip-flop
		case 0x02: return (m_xr[0x02] & 0x7f) | (vga.attribute.state << 7);
		default:   return m_xr[offset];
	}
}

void f65545_vga_device::xr_w(offs_t offset, u8 data)
{
	if (offset < 0x02)
		return;

	LOGXR("XR%02x = %02x\n", offset, data);
	const u8 old = m_xr[offset];
	m_xr[offset] = data;

	switch (offset)
	{
		case 0x06: // Palette Control (color depth in bits 3-2)
		case 0x0d: // Auxiliary Offset (offset bit 8)
		case 0x1c: // Horizontal panel size
		case 0x28: // Video Interface (256-color path in bit 4)
		case 0x51: // Display Type (flat panel enable in bit 2)
		case 0x54: // Panel Interface (clock select in flat panel mode)
		case 0x57: // Vertical compensation
		case 0x65: // Flat panel alternate overflow
		case 0x68: // Vertical panel size
			if (old != data)
				recompute_params();
			break;
	}
}

bool f65545_vga_device::flat_panel_enabled() const
{
	return BIT(m_xr[0x51], 2) && panel_width() && panel_height();
}

int f65545_vga_device::panel_width() const
{
	if (!m_xr[0x1c])
		return 0;
	return (m_xr[0x1c] + 1) * 8;
}

int f65545_vga_device::panel_height() const
{
	if (!m_xr[0x68])
		return 0;
	// same bit arrangement as CR07, vertical display end bits 8 and 9
	return (m_xr[0x68] | (BIT(m_xr[0x65], 1) << 8) | (BIT(m_xr[0x65], 6) << 9)) + 1;
}

bool f65545_vga_device::packed_mode() const
{
	if (!vga.gc.alpha_dis)
		return false;
	if ((m_xr[0x06] >> 2) & 3)
		return true;
	// mode 13h keeps using the normal VGA 256 color path
	return BIT(m_xr[0x28], 4) && !vga.gc.shift256;
}

u8 f65545_vga_device::packed_bytes_per_pixel() const
{
	switch ((m_xr[0x06] >> 2) & 3)
	{
		case 1: // 5-5-5
		case 3: // 5-6-5
			return 2;
		case 2: // 8-8-8
			return 3;
	}
	return 1;
}

offs_t f65545_vga_device::bank_offset(offs_t offset) const
{
	offset &= 0xffff;
	if (!BIT(m_xr[0x0b], 0))
		return offset;

	// 4 KiB granularity, dual mapping splits the window into two 32 KiB halves
	if (BIT(m_xr[0x0b], 1) && BIT(offset, 15))
		return (m_xr[0x11] << 12) + (offset & 0x7fff);

	return (m_xr[0x10] << 12) + (BIT(m_xr[0x0b], 1) ? (offset & 0x7fff) : offset);
}

uint8_t f65545_vga_device::mem_r(offs_t offset)
{
	if (packed_mode())
	{
		if (offset & 0x10000)
			return 0xff;
		return vga.memory[bank_offset(offset) % vga.svga_intf.vram_size];
	}

	if (BIT(m_xr[0x0b], 0) && vga.gc.alpha_dis && !(offset & 0x10000))
	{
		const offs_t banked = bank_offset(offset);
		// TODO: planes are 64 KiB apart in the VGA core
		if (banked >= 0x10000)
			return 0xff;
		return svga_device::mem_r(banked);
	}

	return svga_device::mem_r(offset);
}

void f65545_vga_device::mem_w(offs_t offset, uint8_t data)
{
	if (packed_mode())
	{
		if (!(offset & 0x10000))
			vga.memory[bank_offset(offset) % vga.svga_intf.vram_size] = data;
		return;
	}

	if (BIT(m_xr[0x0b], 0) && vga.gc.alpha_dis && !(offset & 0x10000))
	{
		const offs_t banked = bank_offset(offset);
		if (banked < 0x10000)
			svga_device::mem_w(banked, data);
		return;
	}

	svga_device::mem_w(offset, data);
}

void f65545_vga_device::display_size(int &width, int &height)
{
	const u8 hclock_m = !vga.gc.alpha_dis && !BIT(vga.sequencer.data[1], 0) ? 9 : 8;
	width = (vga.crtc.horz_disp_end + 1) * hclock_m;
	if (packed_mode())
		width /= packed_bytes_per_pixel();
	height = vga.crtc.vert_disp_end + 1;
}

void f65545_vga_device::recompute_params()
{
	// the truecolor paths are drawn here, keep the base renderers out of the way
	svga.rgb8_en = svga.rgb15_en = svga.rgb16_en = svga.rgb24_en = svga.rgb32_en = 0;

	if (!vga.crtc.horz_disp_end || !vga.crtc.vert_disp_end || !vga.crtc.horz_total || !vga.crtc.vert_total)
		return;

	const int divisor = packed_mode() ? packed_bytes_per_pixel() : 1;
	// in flat panel mode the clock comes from XR54 bits 3-2 rather than from the misc output
	const u8 clock_sel = (BIT(m_xr[0x51], 2) ? m_xr[0x54] : vga.miscellaneous_output) & 0x0c;
	int xtal;
	if (clock_sel == 0x00)
		xtal = XTAL(25'174'800).value();
	else if (clock_sel == 0x04)
		xtal = XTAL(28'322'000).value();
	else
	{
		// CLK2 comes from the synthesizer (XR30-XR33), aim for a 60 Hz refresh
		// TODO: derive from the VCO divisors instead
		const u8 hclock_m = !vga.gc.alpha_dis && !BIT(vga.sequencer.data[1], 0) ? 9 : 8;
		const int htotal = (vga.crtc.horz_total + 5) * hclock_m;
		const int vtotal = vga.crtc.vert_total + 2;
		xtal = std::max(htotal * vtotal * 60, 1);
	}

	recompute_params_clock(divisor, xtal);

	if (flat_panel_enabled())
	{
		// The panel always gets its native resolution, the CRTC picture is placed on it
		// in screen_update. Keep the frame period of the CRT timings for the vblank timer.
		const int pw = panel_width();
		const int ph = panel_height();
		const int htotal = std::max(screen().width(), pw + 16);
		const int vtotal = std::max(screen().height(), ph + 2);
		const attotime period = screen().frame_period();

		screen().configure(htotal, vtotal, rectangle(0, pw - 1, 0, ph - 1), period);
		m_vblank_timer->adjust(vga.crtc.sync_en ? screen().time_until_pos(vga.crtc.vert_blank_start) : attotime::never, 0);
	}
}

void f65545_vga_device::draw_packed(bitmap_rgb32 &bitmap, const rectangle &cliprect, int width, int height)
{
	const u8 bpp = packed_bytes_per_pixel();
	const u8 depth = (m_xr[0x06] >> 2) & 3;
	const u32 vram_size = vga.svga_intf.vram_size;
	// CR13 counts in 8 byte units in the extended modes (byte mode over the four planes)
	const u32 pitch = (vga.crtc.offset | (BIT(m_xr[0x0d], 0) << 8)) << 3;
	const u32 start = ((vga.crtc.start_addr_latch & 0xffff) | ((m_xr[0x0c] & 0x03) << 16)) << 2;

	for (int y = cliprect.min_y; y <= std::min(cliprect.max_y, height - 1); y++)
	{
		u32 *const dst = &bitmap.pix(y);
		const u32 line = start + y * pitch;

		for (int x = cliprect.min_x; x <= std::min(cliprect.max_x, width - 1); x++)
		{
			const u32 a = line + x * bpp;
			const u8 *const m = &vga.memory[0];
			switch (depth)
			{
				case 0:
					dst[x] = pen(m[a % vram_size]);
					break;
				case 1:
				{
					const u16 c = m[a % vram_size] | (m[(a + 1) % vram_size] << 8);
					dst[x] = rgb_t(pal5bit(c >> 10), pal5bit(c >> 5), pal5bit(c >> 0));
					break;
				}
				case 3:
				{
					const u16 c = m[a % vram_size] | (m[(a + 1) % vram_size] << 8);
					dst[x] = rgb_t(pal5bit(c >> 11), pal6bit(c >> 5), pal5bit(c >> 0));
					break;
				}
				case 2:
					dst[x] = rgb_t(m[(a + 2) % vram_size], m[(a + 1) % vram_size], m[a % vram_size]);
					break;
			}
		}
	}
}

uint32_t f65545_vga_device::screen_update(screen_device &screen, bitmap_rgb32 &bitmap, const rectangle &cliprect)
{
	int width, height;
	display_size(width, height);
	const bool screen_on = vga.crtc.sync_en && !BIT(vga.sequencer.data[1], 5);

	if (!flat_panel_enabled())
	{
		if (screen_on && packed_mode())
		{
			bitmap.fill(black_pen(), cliprect);
			draw_packed(bitmap, cliprect, width, height);
			return 0;
		}
		return svga_device::screen_update(screen, bitmap, cliprect);
	}

	bitmap.fill(black_pen(), cliprect);
	if (!screen_on)
		return 0;

	// Horizontal compensation (C&T BIOS function 5F5Fh), XR55 with XR51 bit 6:
	// bit 0 enables it, bit 2 compresses 9 dot text to 8 dots, bit 5 doubles
	// the picture when it is at most half the panel width. There is no
	// horizontal stretching, an 80 column text screen is 640 dots wide and
	// centred on an 800 dot panel.
	const bool h_comp = BIT(m_xr[0x51], 6) && BIT(m_xr[0x55], 0);
	const bool text = !vga.gc.alpha_dis;
	const u8 seq1 = vga.sequencer.data[1];
	if (h_comp && text && BIT(m_xr[0x55], 2))
		vga.sequencer.data[1] |= 0x01;
	display_size(width, height);

	width = std::min(width, m_fp_bitmap.width());
	height = std::min(height, m_fp_bitmap.height());
	const rectangle src(0, width - 1, 0, height - 1);
	m_fp_bitmap.fill(black_pen(), src);
	if (packed_mode())
		draw_packed(m_fp_bitmap, src, width, height);
	else
		svga_device::screen_update(screen, m_fp_bitmap, src);
	vga.sequencer.data[1] = seq1;

	// Vertical compensation (C&T BIOS function 5F5Ch): XR51 bit 6 enables
	// compensation at all, XR57 bit 0 the vertical part, bit 1 centres the
	// picture, bit 2 stretches text modes and bit 5 graphics modes (the SNI
	// BIOS uses bit 5 alone for its "Expanded Mode", also in text mode).
	// Stretching is approximated by line replication up to the panel height.
	const int pw = panel_width();
	const int ph = panel_height();
	const bool v_comp = BIT(m_xr[0x51], 6) && BIT(m_xr[0x57], 0);
	const bool h_double = h_comp && BIT(m_xr[0x55], 5) && (width * 2 <= pw);
	const int out_w = h_double ? width * 2 : width;
	const bool v_stretch = v_comp && (BIT(m_xr[0x57], 5) || (text && BIT(m_xr[0x57], 2))) && (height < ph);
	const int out_h = v_stretch ? ph : height;
	const int xoff = (pw - out_w) / 2;
	const int yoff = (v_comp && BIT(m_xr[0x57], 1)) ? (ph - out_h) / 2 : 0;

	for (int y = std::max(cliprect.min_y, std::max(yoff, 0)); y <= std::min(cliprect.max_y, yoff + out_h - 1); y++)
	{
		const int sy = v_stretch ? ((y - yoff) * height / ph) : (y - yoff);
		if (sy < 0 || sy >= height)
			continue;
		const u32 *const s = &m_fp_bitmap.pix(sy);
		u32 *const d = &bitmap.pix(y);
		for (int x = std::max(cliprect.min_x, std::max(xoff, 0)); x <= std::min(cliprect.max_x, xoff + out_w - 1); x++)
		{
			const int sx = h_double ? ((x - xoff) >> 1) : (x - xoff);
			if (sx >= 0 && sx < width)
				d[x] = s[sx];
		}
	}

	return 0;
}

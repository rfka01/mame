// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    Adaptec ACB-4000A SCSI/SASI to ST-506 disk controller

    Sources:
    - ACB-4000A schematic, redrawn, 2025 (ACB4000A_Schematic_ARD_2025.pdf)
    - Adaptec, ACB-4000 Series OEM manual and user's manual
    - Adaptec datasheets of the AIC-010, AIC-250 and AIC-300, and the chipset
      application note of August 1984 (bitsavers.org, pdf/adaptec)
    - track format: disassembly of firmware 410041-00 A

***************************************************************************/

#include "emu.h"
#include "acb4000.h"

#include "cpu/i8085/i8085.h"
#include "formats/mfm_hd.h"
#include "machine/i8155.h"

#include "chd.h"
#include "strformat.h"

#include <algorithm>
#include <array>
#include <utility>
#include <vector>

#define LOG_SCSI    (1U << 1)
#define LOG_DRIVE   (1U << 2)

#define VERBOSE (0)
#include "logmacro.h"


DEFINE_DEVICE_TYPE(NSCSI_ACB4000A, nscsi_acb4000a_device, "acb4000a", "Adaptec ACB-4000A SCSI Disk Controller")


namespace {

/*
    Track format of the ACB-4000.

    ID field: A1, FE, block number (3 bytes, big endian), flags, ECC
    Data field: A1, F8, data, ECC

    The flag byte has bit 7 set for the last block of a track, the other bits
    count the defects so far.  The first nine sectors after the index of the disk's
    first track hold the drive parameters in bits 0-6 instead:

    0/1     block size (without the lowest 7 bits), step code
    2/3     cylinders - 1, heads - 1
    4/5     reduced write current cylinder, heads - 1 (bits 2 and 3)
    6/7     write precompensation cylinder, landing zone (bit 7)
    8       landing zone

    The firmware reads the ID fields of track 0 to find out about the drive.
    They are not part of a CHD, so the parameters are kept as metadata.  A CHD
    without them gets defaults that fit its geometry.  The blocks are stored in
    the order of their numbers.

    TODO: defects.  The blocks of a disk that has been formatted with a defect
    list are in the CHD, but the skipped sectors are not.
*/
class acb4000_format : public mfmhd_image_format_t
{
public:
	acb4000_format() { m_devtag = "acb4000_format"; }

	virtual std::error_condition load(chd_file *chdfile, u16 *trackimage, int tracksize, int cylinder, int head) override;
	virtual std::error_condition save(chd_file *chdfile, u16 *trackimage, int tracksize, int cylinder, int head) override;
	virtual bool save_param(mfmhd_param_t type) override { return false; }

protected:
	virtual int get_default(mfmhd_param_t type) override { return 0; }

private:
	struct disk_layout
	{
		int cylinders = 0;
		int heads = 0;
		int sectors = 0;
		int size = 0;
		int interleave = 0;
		int rwc = 0;
		int precomp = 0;
		int landing = 0;
		int step = 0;

		auto operator<=>(disk_layout const &) const = default;
	};

	static constexpr chd_metadata_tag METADATA_TAG = CHD_MAKE_TAG('A','C','B','4');
	static constexpr char const *METADATA_FORMAT = "CYLS:%d,HEADS:%d,SECS:%d,BPS:%d,IL:%d,RWC:%d,WPCOM:%d,LZONE:%d,STEP:%d";

	static constexpr int GAP1 = 9;
	static constexpr int GAP3 = 17;
	static constexpr u16 MARK = 0x4489;

	disk_layout m_layout;

	void get_layout(chd_file *chdfile);
	bool layout_from_flags(chd_file *chdfile, std::vector<std::pair<u32, u8> > const &ids);
	std::array<u8, 9> parameter_flags() const;
	std::vector<int> sector_table() const;

	static u32 ecc(u32 value, u8 data);
	void encode_field(u16 *trackimage, int &position, u8 mark, u8 const *data, int length);
	bool decode_field(u16 const *trackimage, int tracksize, int position, u8 mark, u8 *data, int length);
};

// The controller uses the polynomial 41044185h, starting with zero after the A1
u32 acb4000_format::ecc(u32 value, u8 data)
{
	for (int i = 7; i >= 0; i--)
		value = (value << 1) ^ ((BIT(value, 31) ^ BIT(data, i)) ? 0x41044185 : 0);
	return value;
}

void acb4000_format::get_layout(chd_file *chdfile)
{
	if (m_layout.sectors)
		return;

	std::string metadata;
	disk_layout l;
	if (!chdfile->read_metadata(METADATA_TAG, 0, metadata)
			&& sscanf(metadata.c_str(), METADATA_FORMAT, &l.cylinders, &l.heads, &l.sectors, &l.size, &l.interleave, &l.rwc, &l.precomp, &l.landing, &l.step) == 9
			&& l.cylinders > 0 && l.heads > 0 && l.sectors > 0 && l.sectors <= 40 && l.size == m_param.sector_size
			&& l.interleave > 0 && l.interleave <= l.sectors)
	{
		m_layout = l;
		return;
	}

	l.cylinders = m_param.cylinders;
	l.heads = m_param.heads;
	l.sectors = m_param.sectors_per_track;
	l.size = m_param.sector_size;
	l.interleave = 1;
	l.rwc = l.precomp = m_param.cylinders;
	l.landing = 0;
	l.step = 1;             // 28 us, buffered
	m_layout = l;
}

std::array<u8, 9> acb4000_format::parameter_flags() const
{
	auto const low = [] (int value) -> u8 { return value & 0x7f; };
	auto const high = [] (int value, int extra) -> u8 { return ((value >> 7) & 0x1f) | ((extra & 3) << 5); };

	int const heads = m_layout.heads - 1;
	return std::array<u8, 9>{
			low(0), high(m_layout.size, m_layout.step),
			low(m_layout.cylinders - 1), high(m_layout.cylinders - 1, heads),
			low(m_layout.rwc), high(m_layout.rwc, heads >> 2),
			low(m_layout.precomp), high(m_layout.precomp, (m_layout.landing >> 6) & 2),
			low(m_layout.landing) };
}

// physical order of the blocks, as the firmware creates it
std::vector<int> acb4000_format::sector_table() const
{
	std::vector<int> table(m_layout.sectors, -1);
	int position = 0;
	for (int i = 0; i < m_layout.sectors; i++)
	{
		while (table[position] >= 0)
			position = (position + 1) % m_layout.sectors;
		table[position] = i;
		position = (position + m_layout.interleave) % m_layout.sectors;
	}
	return table;
}

void acb4000_format::encode_field(u16 *trackimage, int &position, u8 mark, u8 const *data, int length)
{
	mfm_encode_a1(trackimage, position);
	mfm_encode(trackimage, position, mark);
	u32 check = ecc(0, mark);
	for (int i = 0; i < length; i++)
	{
		mfm_encode(trackimage, position, data[i]);
		check = ecc(check, data[i]);
	}
	for (int i = 3; i >= 0; i--)
		mfm_encode(trackimage, position, u8(check >> (i * 8)));
}

// position is the byte after the A1
bool acb4000_format::decode_field(u16 const *trackimage, int tracksize, int position, u8 mark, u8 *data, int length)
{
	if (position + length + 5 > tracksize || mfm_decode(trackimage[position]) != mark)
		return false;

	u32 check = ecc(0, mark);
	position++;
	for (int i = 0; i < length + 4; i++)
	{
		u8 const byte = mfm_decode(trackimage[position++]);
		check = ecc(check, byte);
		if (i < length)
			data[i] = byte;
	}
	return check == 0;
}

std::error_condition acb4000_format::load(chd_file *chdfile, u16 *trackimage, int tracksize, int cylinder, int head)
{
	get_layout(chdfile);

	int position = 0;
	m_lastbit = false;

	int const needed = GAP1 + m_layout.sectors * (m_layout.size + 47 + GAP3);
	if (cylinder < m_layout.cylinders && head < m_layout.heads && needed <= tracksize)
	{
		mfm_encode(trackimage, position, 0x4e, GAP1);

		std::array<u8, 9> const parameters = parameter_flags();
		u32 const first = (cylinder * m_layout.heads + head) * m_layout.sectors;
		std::vector<u8> data(m_layout.size);
		unsigned index = 0;

		for (int const sector : sector_table())
		{
			u32 const block = first + sector;
			u8 flags = (!first && index < parameters.size()) ? parameters[index] : 0;
			index++;
			if (sector == m_layout.sectors - 1)
				flags |= 0x80;

			u8 const id[4] = { u8(block >> 16), u8(block >> 8), u8(block), flags };
			mfm_encode(trackimage, position, 0x00, 12);
			encode_field(trackimage, position, 0xfe, id, 4);

			// the blocks can go beyond the end of the image if the disk was formatted with more sectors
			if (block >= chdfile->unit_count() || chdfile->read_units(block, &data[0]))
				std::fill(data.begin(), data.end(), 0);
			mfm_encode(trackimage, position, 0x00, 15);
			encode_field(trackimage, position, 0xf8, &data[0], m_layout.size);

			mfm_encode(trackimage, position, 0x00, 2);
			mfm_encode(trackimage, position, 0x4e, GAP3 - 8);
		}
	}

	mfm_encode(trackimage, position, 0x4e, tracksize - position);
	return std::error_condition();
}

bool acb4000_format::layout_from_flags(chd_file *chdfile, std::vector<std::pair<u32, u8> > const &ids)
{
	std::array<u8, 9> flags;
	unsigned found = 0;
	disk_layout l;
	int position[2] = { 0, 0 };
	for (unsigned i = 0; i < ids.size(); i++)
	{
		if (i < flags.size())
		{
			flags[i] = ids[i].second & 0x7f;
			found |= 1 << i;
		}
		if (ids[i].first < 2)
			position[ids[i].first] = i;
		if (BIT(ids[i].second, 7))
			l.sectors = ids[i].first + 1;
	}
	if (found != 0x1ff || l.sectors <= 0 || position[1] <= position[0])
		return false;

	auto const value = [&flags] (int index) { return flags[index] | ((flags[index + 1] & 0x1f) << 7); };
	l.interleave = position[1] - position[0];
	l.size = value(0) & 0x0f80;
	l.step = flags[1] >> 5;
	l.cylinders = value(2) + 1;
	l.heads = ((flags[3] >> 5) | ((flags[5] >> 5) << 2)) + 1;
	l.rwc = value(4);
	l.precomp = value(6);
	l.landing = flags[8] | (BIT(flags[7], 6) << 7);

	if (l != m_layout)
	{
		if (l.size != m_param.sector_size)
			osd_printf_warning("%s: formatted with %d bytes per block, but the image has %d. The data can't be saved.\n", tag(), l.size, m_param.sector_size);
		else if (u32(l.cylinders) * l.heads * l.sectors > chdfile->unit_count())
			osd_printf_warning("%s: formatted with %d blocks, but the image has only %d\n", tag(), l.cylinders * l.heads * l.sectors, chdfile->unit_count());

		if (l.size == m_param.sector_size)
		{
			m_layout = l;
			std::error_condition const err = chdfile->write_metadata(METADATA_TAG, 0,
					util::string_format(METADATA_FORMAT, l.cylinders, l.heads, l.sectors, l.size, l.interleave, l.rwc, l.precomp, l.landing, l.step));
			if (err)
				osd_printf_error("%s: can't write the format metadata: %s\n", tag(), err.message());
		}
	}
	return true;
}

std::error_condition acb4000_format::save(chd_file *chdfile, u16 *trackimage, int tracksize, int cylinder, int head)
{
	std::vector<std::pair<u32, u8> > ids;
	std::vector<u8> data(m_param.sector_size);
	std::error_condition result;
	bool valid = false;
	u32 block = 0;

	for (int position = 0; position < tracksize - 1; position++)
	{
		if (trackimage[position] != MARK)
			continue;

		u8 id[4];
		if (decode_field(trackimage, tracksize, position + 1, 0xfe, id, 4))
		{
			block = (id[0] << 16) | (id[1] << 8) | id[2];
			valid = !BIT(id[0], 7);         // skipped because of a defect
			if (valid)
				ids.emplace_back(block, id[3]);
		}
		else if (valid)
		{
			if (!decode_field(trackimage, tracksize, position + 1, 0xf8, &data[0], m_param.sector_size))
				osd_printf_verbose("%s: block %d (cylinder %d, head %d) not saved, no valid data\n", tag(), block, cylinder, head);
			else if (block < chdfile->unit_count())
			{
				std::error_condition const err = chdfile->write_units(block, &data[0]);
				if (err)
				{
					osd_printf_error("%s: write error, block %d: %s\n", tag(), block, err.message());
					result = err;
				}
			}
			valid = false;
		}
	}

	if (cylinder == 0 && head == 0)
		layout_from_flags(chdfile, ids);
	return result;
}

const mfmhd_format_type MFMHD_ACB4000_FORMAT = &mfmhd_image_format_creator<acb4000_format>;


// All dumps are from bitsavers.org, pdf/adaptec/ACB-4000/firmware.  400108-00 is identical to the dump by
// BeebMaster (stardot.org.uk, topic 20554).  The version names come from the file names there, the ROM names
// of the versions without a part number are made up.
ROM_START( acb4000a )
	ROM_REGION( 0x2000, "cpu", 0 )
	ROM_DEFAULT_BIOS("410041")
	ROM_SYSTEM_BIOS( 0, "410041", "ACB-4000A, 410041-00 A" )
	ROMX_LOAD( "410041-00a.9d", 0x0000, 0x2000, CRC(ecf9334a) SHA1(d099d15a7c80c51071392e57e51c11f7192dc8b0), ROM_BIOS(0) )
	ROM_SYSTEM_BIOS( 1, "406301", "ACB-4000A, 406301-00 B" )
	ROMX_LOAD( "406301-00b.9d", 0x0000, 0x2000, CRC(30b0b501) SHA1(797f350e2ddc548ce432fe7737c3abb4ba34a875), ROM_BIOS(1) )
	ROM_SYSTEM_BIOS( 2, "revb", "ACB-4000A, rev. B" )
	ROMX_LOAD( "acb4000a_revb.9d", 0x0000, 0x2000, CRC(dfb88e6b) SHA1(2fe89dc61a646344c0776384248b797d920660c9), ROM_BIOS(2) )
	ROM_SYSTEM_BIOS( 3, "unk1", "ACB-4000A, unknown version 1" )
	ROMX_LOAD( "acb4000a_1.9d", 0x0000, 0x2000, CRC(54311818) SHA1(67281fae58ff794545fb86a607b640bb8520f0ec), ROM_BIOS(3) )
	ROM_SYSTEM_BIOS( 4, "unk2", "ACB-4000A, unknown version 2" )
	ROMX_LOAD( "acb4000a_2.9d", 0x0000, 0x2000, CRC(bdee5553) SHA1(fdc3210196c2805f8d68765f914e37be6aa775b1), ROM_BIOS(4) )
	ROM_SYSTEM_BIOS( 5, "400108", "ACB-4000, 400108-00" )
	ROMX_LOAD( "400108-00.9d", 0x0000, 0x2000, CRC(8f47a76e) SHA1(58f5aaaeaa20bd5c93dcd641fd0d69f3c0f5f7a8), ROM_BIOS(5) )
	ROM_SYSTEM_BIOS( 6, "400510", "ACB-4000, 400510-01 H" )
	ROMX_LOAD( "400510-01h.9d", 0x0000, 0x2000, CRC(4c37b0ac) SHA1(2602a5457d9c1ada2c4c8b479905cba673716cc0), ROM_BIOS(6) )
ROM_END


INPUT_PORTS_START( acb4000a )
	PORT_START("J5")
	PORT_DIPNAME( 0x08, 0x08, "Transfer Rate" )             PORT_DIPLOCATION("J5:!4")
	PORT_DIPSETTING(    0x08, "Normal" )
	PORT_DIPSETTING(    0x00, "Half" )
	PORT_DIPNAME( 0x10, 0x10, "Optional Command Set" )      PORT_DIPLOCATION("J5:!5")
	PORT_DIPSETTING(    0x10, DEF_STR( Off ) )
	PORT_DIPSETTING(    0x00, DEF_STR( On ) )
	PORT_DIPUNKNOWN_DIPLOC( 0x20, 0x20, "J5:!6" )
	PORT_DIPUNKNOWN_DIPLOC( 0x40, 0x40, "J5:!7" )
	PORT_DIPNAME( 0x80, 0x80, "Self Test Loop" )            PORT_DIPLOCATION("J5:!8")
	PORT_DIPSETTING(    0x80, DEF_STR( Off ) )
	PORT_DIPSETTING(    0x00, DEF_STR( On ) )
INPUT_PORTS_END


void mfm_drives(device_slot_interface &device)
{
	device.option_add("generic", MFMHD_GENERIC);
	device.option_add("st213", MFMHD_ST213);
	device.option_add("st225", MFMHD_ST225);
	device.option_add("st251", MFMHD_ST251);
}

} // anonymous namespace


nscsi_acb4000a_device::nscsi_acb4000a_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock)
	: device_t(mconfig, NSCSI_ACB4000A, tag, owner, clock)
	, nscsi_device_interface(mconfig, *this)
	, nscsi_slot_card_interface(mconfig, *this, DEVICE_SELF)
	, m_cpu(*this, "cpu")
	, m_controller(*this, "aic010")
	, m_buffer(*this, "aic300")
	, m_connector(*this, "%u", 0U)
	, m_jumpers(*this, "J5")
	, m_led(*this, "led")
	, m_index_timer(nullptr)
	, m_host_reset_timer(nullptr)
{
}

const tiny_rom_entry *nscsi_acb4000a_device::device_rom_region() const
{
	return ROM_NAME(acb4000a);
}

ioport_constructor nscsi_acb4000a_device::device_input_ports() const
{
	return INPUT_PORTS_NAME(acb4000a);
}

void nscsi_acb4000a_device::mem_map(address_map &map)
{
	map(0x0000, 0x1fff).mirror(0x2000).rom().region("cpu", 0);
	map(0x4000, 0x40ff).mirror(0x3f00).rw(FUNC(nscsi_acb4000a_device::aic_r), FUNC(nscsi_acb4000a_device::aic_w));
	map(0x8000, 0x80ff).mirror(0x7f00).rw("ram", FUNC(i8156_device::memory_r), FUNC(i8156_device::memory_w));
}

void nscsi_acb4000a_device::io_map(address_map &map)
{
	map.global_mask(0xff);
	map(0x80, 0x87).mirror(0x78).rw("ram", FUNC(i8156_device::io_r), FUNC(i8156_device::io_w));
}

void nscsi_acb4000a_device::device_add_mconfig(machine_config &config)
{
	i8085a_cpu_device &cpu(I8085A(config, m_cpu, 6_MHz_XTAL));
	cpu.set_addrmap(AS_PROGRAM, &nscsi_acb4000a_device::mem_map);
	cpu.set_addrmap(AS_IO, &nscsi_acb4000a_device::io_map);
	cpu.out_sod_func().set([this] (int state) { m_led = state; });

	i8156_device &ram(I8156(config, "ram", 6_MHz_XTAL / 2));
	ram.in_pa_callback().set(FUNC(nscsi_acb4000a_device::config_r));
	ram.out_pb_callback().set(FUNC(nscsi_acb4000a_device::drive_control_w));
	ram.in_pc_callback().set(FUNC(nscsi_acb4000a_device::drive_status_r));
	ram.out_to_callback().set_inputline(m_cpu, I8085_RST75_LINE);

	AIC010(config, m_controller, 10_MHz_XTAL / 2);
	m_controller->buffer_in_callback().set(m_buffer, FUNC(aic300_device::porta_r));
	m_controller->buffer_out_callback().set(m_buffer, FUNC(aic300_device::porta_w));
	m_controller->nrz_in_callback().set(FUNC(nscsi_acb4000a_device::nrz_r));
	m_controller->nrz_out_callback().set(FUNC(nscsi_acb4000a_device::nrz_w));
	m_controller->rg_callback().set([this] (int state) { sync_disk_time(); });
	m_controller->wg_callback().set([this] (int state) { sync_disk_time(); });
	m_controller->gpio_in_callback().set([this] () -> u8 { return 0x0e | ((m_scsi_bus && (m_scsi_bus->ctrl_r() & S_ATN)) ? 0x01 : 0x00); });
	m_controller->gpio_out_callback().set([this] (u8 data) { m_phase = data; update_ctrl(); });

	AIC300(config, m_buffer, 6_MHz_XTAL / 2);
	m_buffer->ram_in_callback().set([this] (offs_t offset) -> u8 { return m_ram[offset & 0x3ff]; });
	m_buffer->ram_out_callback().set([this] (offs_t offset, u8 data) { m_ram[offset & 0x3ff] = data; });
	m_buffer->host_in_callback().set([this] () -> u8 { return m_scsi_bus ? m_scsi_bus->data_r() : 0; });
	m_buffer->host_out_callback().set([this] (u8 data) { m_bus_latch = data; update_data(); });
	m_buffer->boe_callback().set([this] (int state) { m_bus_enable = state; update_data(); });
	m_buffer->breq_callback().set([this] (int state) { m_req = state; update_ctrl(); });
	m_buffer->et_callback().set([this] (int state) { m_target_enable = state; update_ctrl(); });
	m_buffer->bsy_callback().set([this] (int state) { if (m_scsi_bus) m_scsi_bus->ctrl_w(m_scsi_refid, state ? S_BSY : 0, S_BSY); });

	for (auto &connector : m_connector)
		MFM_HD_CONNECTOR(config, connector, mfm_drives, nullptr, MFM_BYTE, 1000, 20, MFMHD_ACB4000_FORMAT);
	m_connector[0]->set_default_option("generic");
}

void nscsi_acb4000a_device::device_start()
{
	m_index_timer = timer_alloc(FUNC(nscsi_acb4000a_device::index_off), this);
	m_host_reset_timer = timer_alloc(FUNC(nscsi_acb4000a_device::host_reset_off), this);

	for (int i = 0; i < 2; i++)
	{
		m_drive[i] = m_connector[i]->get_device();
		if (m_drive[i])
			m_drive[i]->setup_index_pulse_cb(mfm_harddisk_device::index_pulse_cb(&nscsi_acb4000a_device::index_callback, this));
	}

	std::fill(std::begin(m_ram), std::end(m_ram), 0);
	m_drive_control = 0;
	m_phase = 0;
	m_bus_latch = 0;
	m_bus_enable = false;
	m_target_enable = false;
	m_req = false;
	m_host_reset = false;
	m_scsi_rst = false;
	m_last_bit = false;
	m_disk_time = attotime::zero;

	save_item(NAME(m_ram));
	save_item(NAME(m_drive_control));
	save_item(NAME(m_phase));
	save_item(NAME(m_bus_latch));
	save_item(NAME(m_bus_enable));
	save_item(NAME(m_target_enable));
	save_item(NAME(m_req));
	save_item(NAME(m_host_reset));
	save_item(NAME(m_scsi_rst));
	save_item(NAME(m_last_bit));
	save_item(NAME(m_disk_time));
}

void nscsi_acb4000a_device::device_reset()
{
	m_scsi_bus->ctrl_wait(m_scsi_refid, S_SEL | S_BSY | S_ACK | S_RST, S_ALL);
}


//**************************************************************************
//  CPU SIDE
//**************************************************************************

// 50h, 51h and 70h are the data path between the two chips
u8 nscsi_acb4000a_device::aic_r(offs_t offset)
{
	if (offset <= 0x70)
		return m_buffer->read(offset);
	else
		return m_controller->read(offset);
}

void nscsi_acb4000a_device::aic_w(offs_t offset, u8 data)
{
	if (offset <= 0x70)
		m_buffer->write(offset, data);
	else
		m_controller->write(offset, data);
}

u8 nscsi_acb4000a_device::config_r()
{
	// an installed jumper is a 1 for the bus address and reads as 0
	return (m_jumpers->read() & 0xf8) | (~m_scsi_id & 0x07);
}


//**************************************************************************
//  SCSI
//**************************************************************************

void nscsi_acb4000a_device::scsi_ctrl_changed()
{
	u32 const ctrl = m_scsi_bus->ctrl_r();
	bool const rst = ctrl & S_RST;
	if (rst && !m_scsi_rst)
	{
		LOGMASKED(LOG_SCSI, "bus reset\n");
		m_host_reset = true;
		m_host_reset_timer->adjust(attotime::from_usec(2)); // 74LS123, 15K and 330pF
		m_controller->rst_w(0);
		m_buffer->rst_w(0);
		m_cpu->set_input_line(I8085_TRAP_LINE, ASSERT_LINE);
	}
	m_scsi_rst = rst;

	m_buffer->sel_w((ctrl & S_SEL) ? 1 : 0);
	m_buffer->bsy_w((ctrl & S_BSY) ? 1 : 0);
	m_buffer->back_w((ctrl & S_ACK) ? 1 : 0);
}

TIMER_CALLBACK_MEMBER(nscsi_acb4000a_device::host_reset_off)
{
	m_host_reset = false;
	m_controller->rst_w(1);
	m_buffer->rst_w(1);
	m_cpu->set_input_line(I8085_TRAP_LINE, CLEAR_LINE);
}

void nscsi_acb4000a_device::update_ctrl()
{
	if (!m_scsi_bus)
		return;

	u32 lines = 0;
	if (m_target_enable)
	{
		lines = (m_req ? S_REQ : 0)
				| (BIT(m_phase, 1) ? S_CTL : 0)
				| (BIT(m_phase, 2) ? S_INP : 0)
				| (BIT(m_phase, 3) ? S_MSG : 0);
	}
	m_scsi_bus->ctrl_w(m_scsi_refid, lines, S_REQ | S_CTL | S_INP | S_MSG);
}

void nscsi_acb4000a_device::update_data()
{
	if (m_scsi_bus)
		m_scsi_bus->data_w(m_scsi_refid, m_bus_enable ? m_bus_latch : 0);
}


//**************************************************************************
//  DISK DRIVES
//**************************************************************************

mfm_harddisk_device *nscsi_acb4000a_device::selected_drive() const
{
	if (BIT(m_drive_control, 0))
		return m_drive[0];
	else if (BIT(m_drive_control, 1))
		return m_drive[1];
	else
		return nullptr;
}

void nscsi_acb4000a_device::drive_control_w(u8 data)
{
	if (data != m_drive_control)
		LOGMASKED(LOG_DRIVE, "drive control %02x\n", data);
	m_drive_control = data;

	mfm_harddisk_device *const drive = selected_drive();
	if (drive)
	{
		// drives with more than 8 heads use RWC as the highest bit
		drive->headsel_w(BIT(data, 4, 2) | (BIT(data, 3) << 2));
		drive->direction_in_w(BIT(data, 7) ? ASSERT_LINE : CLEAR_LINE);
		drive->step_w(BIT(data, 6) ? ASSERT_LINE : CLEAR_LINE);
	}
}

u8 nscsi_acb4000a_device::drive_status_r()
{
	mfm_harddisk_device *const drive = selected_drive();
	u8 data = m_host_reset ? 0x20 : 0x00;
	if (drive)
	{
		data |= (drive->seek_complete_r() == ASSERT_LINE) ? 0x01 : 0x00;
		data |= (drive->trk00_r() == ASSERT_LINE) ? 0x02 : 0x00;
		data |= (drive->ready_r() == ASSERT_LINE) ? 0x08 : 0x00;
	}
	return data;
}

void nscsi_acb4000a_device::index_callback(mfm_harddisk_device *drive, int state)
{
	if (state == ASSERT_LINE && drive == selected_drive())
	{
		m_controller->index_w(1);
		m_index_timer->adjust(attotime::from_usec(200));
	}
}

TIMER_CALLBACK_MEMBER(nscsi_acb4000a_device::index_off)
{
	m_controller->index_w(0);
}

// The position on the track is kept in steps of one byte, so that a sector
// that is written after its ID field does not shift.
void nscsi_acb4000a_device::sync_disk_time()
{
	attotime const now = machine().time();
	attotime const cell = attotime::from_nsec(1600);
	if (m_disk_time > now)
		return;
	s64 const bytes = (now - m_disk_time).as_ticks(625'000);
	if (bytes > 20000)
		m_disk_time = now;
	else
		m_disk_time += cell * bytes;
}

u16 nscsi_acb4000a_device::nrz_r()
{
	mfm_harddisk_device *const drive = selected_drive();
	if (!drive)
		return 0;

	sync_disk_time();
	u16 cells = 0;
	drive->read(m_disk_time, attotime::never, cells);

	u8 data = 0;
	for (int i = 0; i < 8; i++)
		data |= BIT(cells, i * 2) << i;
	return data | ((cells == 0x4489) ? 0x100 : 0);
}

void nscsi_acb4000a_device::nrz_w(u16 data)
{
	mfm_harddisk_device *const drive = selected_drive();
	if (!drive)
		return;

	u16 cells = 0;
	if (BIT(data, 8) && u8(data) == 0xa1)
		cells = 0x4489;
	else
	{
		bool last = m_last_bit;
		for (int i = 7; i >= 0; i--)
		{
			bool const bit = BIT(data, i);
			cells = (cells << 2) | ((last || bit) ? 0 : 2) | (bit ? 1 : 0);
			last = bit;
		}
	}
	m_last_bit = BIT(data, 0);

	sync_disk_time();
	drive->write(m_disk_time, attotime::never, cells, false, BIT(m_drive_control, 2));
}

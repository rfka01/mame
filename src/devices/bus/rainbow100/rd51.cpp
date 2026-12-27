// license:GPL-2.0+
// copyright-holders:Miodrag Milanovic,Karl-Ludwig Deisenhofer
/***************************************************************************

    DEC Rainbow 100 RD51 hard disk controller

    Plugs into J4 and J5 on the system module.

    WD1010AL-00 (WDC '83), 10 MHz crystal (/2)
    2K x 8 sector buffer (SY2128-4 or Japan 8328, 21-17872-01)
    74(L)Sxxx glue logic (drive/head select, buffers etc.)

    Service jumpers (not to be removed for normal operation), missing on
    later boards (after week 28 of 1983?):
        W1  10 MHz master clock
        W2  SYNC within the read data circuit
        W3  read data from the drive

    Ports (8088):
        60h       sector buffer
        61h-67h   WD1010 task file
        68h       secondary command (W) / status (R)
        69h       drive status (R)

    DEC RD type  Capacity  Cyl.  Heads  Typical model
        RD50       5 MB     153    4    ST506
        RD51      10 MB     306    4    ST412
        RD31      20 MB     615    4    ST225
        RD52      32 MB     512    8    Q540    (*)
        RD32      40 MB     820    6    ST251   (*)
        RD53      67 MB    1024    8    1325    (*)
        (*) More than 4 heads. Prepare with WUTIL and / or DSKPREP.

    Size restrictions of the software:
    - The DEC boot loader (and FDISK from DOS 3.10) initially allowed a
      maximum size of 20 MB.
    - The boot loader that comes with WUTIL 3.2 allows 117 MB and 8 surfaces.
    - MS-DOS 2 allows a maximum partition size of 16 MB (sizes > 15 MB are
      incompatible with DOS 3), and no more than 4 partitions of 8 MB size on
      one hard disk.
    - MS-DOS 3 and Concurrent CP/M have a global 32 MB (1024 cylinder) limit.
    - A CP/M-86-80 partition can have up to 8 MB (all CP/M partitions
      together must not exceed 10 MB).

    References:
    - Rainbow Technical Manual Addendum (EK-RB100-TM), chapter 4
    - Redrawn schematics: https://github.com/bsdimp/rainbow100
      (datasheets/hard_disk_ctrl.pdf)

    TODO:
    - Use a real (flux level) drive. The sectors are exchanged with the image
      when the WD1010 toggles BCS or WG.
    - SEEK COMPLETE and TRACK 0 are not taken from the drive.
    - Only single sector transfers.

***************************************************************************/

#include "emu.h"
#include "rd51.h"

#include "imagedev/harddriv.h"
#include "machine/wd2010.h"


namespace {

class pc100_rd51_device : public device_t, public device_rainbow_bundle_interface
{
public:
	pc100_rd51_device(machine_config const &mconfig, char const *tag, device_t *owner, u32 clock);

	virtual u8 sel2_r(offs_t offset) override;
	virtual void sel2_w(offs_t offset, u8 data) override;

protected:
	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD;
	virtual void device_start() override ATTR_COLD;
	virtual void device_reset() override ATTR_COLD;

private:
	// Limits of the MFM format and the WD1010.  The smallest drive has 153 cylinders.
	static constexpr unsigned MAX_HEADS = 8;
	static constexpr unsigned MIN_CYLINDERS = 151;
	static constexpr unsigned MAX_CYLINDERS = 1024;
	static constexpr unsigned MAX_SECTORS = 17;

	// WD1010 task file
	enum : offs_t
	{
		REG_SECTOR_COUNT = 2,
		REG_SECTOR_NUMBER,
		REG_CYLINDER_LOW,
		REG_CYLINDER_HIGH,
		REG_SDH,
		REG_STATUS
	};

	std::error_condition image_load(device_image_interface &image);

	void initialize();
	void update_irq();
	void access_led() { activity_w(1); }

	u8 buffer_r();
	void buffer_w(u8 data);
	void csr_access();
	u8 status_r();
	void command_w(u8 data);
	u8 drive_status_r();

	void intrq_w(int state);
	void bdrq_w(int state);
	void bcs_w(u8 state);
	void bcr_w(int state);
	void wg_w(int state);
	void step_w(int state);
	void dirin_w(int state);

	TIMER_CALLBACK_MEMBER(brdy_tick);
	TIMER_CALLBACK_MEMBER(index_tick);

	bool drive_ready() const { return m_harddisk->exists(); }
	bool find_sector(u32 &lba);
	void read_sector();
	void write_sector();

	required_device<wd2010_device> m_hdc;
	required_device<harddisk_image_device> m_harddisk;

	emu_timer *m_brdy_timer;
	emu_timer *m_index_timer;

	u8 m_buffer[0x800];
	u16 m_buffer_offset;    // 11 bit counter

	bool m_intrq;
	bool m_bdrq;
	bool m_bdrq_latch;
	bool m_bcs;
	bool m_bcr;
	bool m_wg;
	bool m_dirin;
	bool m_step_latch;
	bool m_index_latch;
	bool m_write_fault;
};


pc100_rd51_device::pc100_rd51_device(machine_config const &mconfig, char const *tag, device_t *owner, u32 clock)
	: device_t(mconfig, PC100_RD51, tag, owner, clock)
	, device_rainbow_bundle_interface(mconfig, *this)
	, m_hdc(*this, "hdc")
	, m_harddisk(*this, "harddisk")
	, m_brdy_timer(nullptr)
	, m_index_timer(nullptr)
	, m_buffer_offset(0)
	, m_intrq(false)
	, m_bdrq(false)
	, m_bdrq_latch(false)
	, m_bcs(false)
	, m_bcr(false)
	, m_wg(false)
	, m_dirin(false)
	, m_step_latch(false)
	, m_index_latch(false)
	, m_write_fault(false)
{
}

void pc100_rd51_device::device_add_mconfig(machine_config &config)
{
	WD2010(config, m_hdc, 10_MHz_XTAL / 2);
	m_hdc->out_intrq_callback().set(FUNC(pc100_rd51_device::intrq_w));
	m_hdc->out_bdrq_callback().set(FUNC(pc100_rd51_device::bdrq_w));
	m_hdc->out_bcs_callback().set(FUNC(pc100_rd51_device::bcs_w));
	m_hdc->out_bcr_callback().set(FUNC(pc100_rd51_device::bcr_w));
	m_hdc->out_wg_callback().set(FUNC(pc100_rd51_device::wg_w));
	m_hdc->out_step_callback().set(FUNC(pc100_rd51_device::step_w));
	m_hdc->out_dirin_callback().set(FUNC(pc100_rd51_device::dirin_w));
	m_hdc->in_wf_callback().set([this] () { return m_write_fault ? 1 : 0; });
	m_hdc->in_drdy_callback().set([this] () { return drive_ready() ? 1 : 0; });
	m_hdc->in_sc_callback().set_constant(1);
	m_hdc->in_tk000_callback().set_constant(1);

	HARDDISK(config, m_harddisk).set_device_load(FUNC(pc100_rd51_device::image_load));
}

void pc100_rd51_device::device_start()
{
	m_brdy_timer = timer_alloc(FUNC(pc100_rd51_device::brdy_tick), this);
	m_index_timer = timer_alloc(FUNC(pc100_rd51_device::index_tick), this);
	m_index_timer->adjust(attotime::from_hz(60), 0, attotime::from_hz(60)); // 3600 RPM

	std::fill(std::begin(m_buffer), std::end(m_buffer), 0);

	save_item(NAME(m_buffer));
	save_item(NAME(m_buffer_offset));
	save_item(NAME(m_intrq));
	save_item(NAME(m_bdrq));
	save_item(NAME(m_bdrq_latch));
	save_item(NAME(m_bcs));
	save_item(NAME(m_bcr));
	save_item(NAME(m_wg));
	save_item(NAME(m_dirin));
	save_item(NAME(m_step_latch));
	save_item(NAME(m_index_latch));
	save_item(NAME(m_write_fault));
}

void pc100_rd51_device::device_reset()
{
	m_write_fault = false;
	initialize();
}

// Refuse images that no drive on this controller could have
std::error_condition pc100_rd51_device::image_load(device_image_interface &image)
{
	hard_disk_file::info const &info = m_harddisk->get_info();

	if ((info.sectors > MAX_SECTORS) || (info.heads < 1) || (info.heads > MAX_HEADS) ||
		(info.cylinders < MIN_CYLINDERS) || (info.cylinders > MAX_CYLINDERS))
	{
		osd_printf_error("%s: geometry %u/%u/%u not supported, the controller needs %u to %u cylinders, up to %u heads and up to %u sectors per track\n",
				tag(), info.cylinders, info.heads, info.sectors, MIN_CYLINDERS, MAX_CYLINDERS, MAX_HEADS, MAX_SECTORS);
		return image_error::INVALIDIMAGE;
	}

	return std::error_condition();
}


//**************************************************************************
//  HOST INTERFACE
//**************************************************************************

// INIT L and SOFTWARE INITIALIZE
void pc100_rd51_device::initialize()
{
	m_hdc->reset();
	m_hdc->buffer_ready(false);
	m_brdy_timer->adjust(attotime::never);

	m_buffer_offset = 0;
	m_intrq = false;
	m_bdrq_latch = false;
	m_wg = false;
	m_dirin = false;
	m_step_latch = false;
	m_index_latch = false;

	update_irq();
}

void pc100_rd51_device::update_irq()
{
	irq_w((m_intrq || m_bdrq_latch) ? ASSERT_LINE : CLEAR_LINE);
}

u8 pc100_rd51_device::sel2_r(offs_t offset)
{
	switch (offset)
	{
	case 0x0:
		return buffer_r();

	case 0x1: case 0x2: case 0x3: case 0x4: case 0x5: case 0x6:
		return m_hdc->read(offset);

	case 0x7:
		{
			u8 const data = m_hdc->read(REG_STATUS);
			if (!machine().side_effects_disabled())
				csr_access();
			return data;
		}

	case 0x8:
		return status_r();

	case 0x9:
		return drive_status_r();

	default:
		return 0xff;
	}
}

void pc100_rd51_device::sel2_w(offs_t offset, u8 data)
{
	switch (offset)
	{
	case 0x0:
		buffer_w(data);
		break;

	case 0x1: case 0x2: case 0x3: case 0x4: case 0x5: case 0x6:
		m_hdc->write(offset, data);
		break;

	case 0x7:
		csr_access();
		m_hdc->write(REG_STATUS, data);
		break;

	case 0x8:
		command_w(data);
		break;
	}
}

u8 pc100_rd51_device::buffer_r()
{
	u8 const data = m_buffer[m_buffer_offset];
	if (!machine().side_effects_disabled())
		m_buffer_offset = (m_buffer_offset + 1) & 0x7ff;
	return data;
}

void pc100_rd51_device::buffer_w(u8 data)
{
	m_buffer[m_buffer_offset] = data;
	m_buffer_offset = (m_buffer_offset + 1) & 0x7ff;
}

// Every access to the command / status register of the WD1010 clears the sector buffer counter and
// the BDRQ interrupt latch (E40, E48, E51, E57)
void pc100_rd51_device::csr_access()
{
	m_buffer_offset = 0;
	m_bdrq_latch = false;
	update_irq();
}

/*  Secondary status register (68h)

    7-5  Hard-wired identification of the controller module (101)
    4    SEEK COMPLETE - the heads have settled on the desired track
    3    DIRECTION - 1: step pulses move the heads towards the spindle, 0: towards track 0
    2    LATCHED STEP PULSE - the WD1010 issued a step pulse since the latch was cleared
    1    LATCHED INDEX - the drive found the index mark since the latch was cleared
    0    CTRL BUSY - the WD1010 is accessing the sector buffer, its registers are not accessible
*/
u8 pc100_rd51_device::status_r()
{
	// FIXME: the identification does not depend on the drive. With 111 the boot ROM reports "drive not ready".
	u8 data = drive_ready() ? 0xa0 : 0xe0;

	u8 const status = m_hdc->read(REG_STATUS);
	if (BIT(status, 4))
		data |= 0x10;
	if (m_dirin)
		data |= 0x08;
	if (m_step_latch)
		data |= 0x04;
	if (m_index_latch)
		data |= 0x02;
	if (BIT(status, 7))
		data |= 0x01;

	return data;
}

/*  Secondary command register (68h), see table 4-8

    7-4  Not used
    3    CLEAR STEP LATCH
    2    CLEAR INDEX LATCH
    1    SOFTWARE INITIALIZE - the controller cannot be accessed for 7 us
    0    SET BUFFER READY - the 8088 has emptied (read) or filled (write, format) the sector buffer
*/
void pc100_rd51_device::command_w(u8 data)
{
	if (BIT(data, 3))
		m_step_latch = false;

	if (BIT(data, 2))
		m_index_latch = false;

	if (BIT(data, 1))
		initialize();

	if (BIT(data, 0))
	{
		access_led();

		// The WD1010 does not end the command at once.  The boot ROM (F4000 + 088D) ends its READ
		// SECTOR this way, reads one byte to check it (0x90), and then reads all 512 bytes.  The
		// interrupt handler reads the status register, which clears the buffer counter.  The boot
		// sector is only loaded to the right place when the interrupt comes between the check and
		// the first of the 512 bytes, about 17 to 28 us after this.
		m_brdy_timer->adjust(attotime::from_usec(22));
	}
}

/*  Drive status register (69h)

    7    TRACK 0 - the heads are positioned over cylinder 0
    6    DRIVE READY - the drive is ready to read, write, or seek
    5    DRIVE WRITE FAULT - inhibits further writing until the error is corrected
    4    WRITE GATE - data is being written on the disk
    3-1  HEAD SELECT
    0    DRIVE SELECT - the controller supports one drive
*/
u8 pc100_rd51_device::drive_status_r()
{
	u8 const sdh = m_hdc->read(REG_SDH);
	u8 data = (sdh & 0x07) << 1;

	if (!BIT(sdh, 3)) // decoding both bits gives error R6 with the diagnostic disk
		data |= 0x01;
	if (m_wg)
		data |= 0x10;
	if (m_write_fault)
		data |= 0x20;
	if (drive_ready())
		data |= 0x40;
	if (!m_hdc->read(REG_CYLINDER_LOW) && !m_hdc->read(REG_CYLINDER_HIGH))
		data |= 0x80;

	return data;
}


//**************************************************************************
//  WD1010 INTERFACE
//**************************************************************************

void pc100_rd51_device::intrq_w(int state)
{
	m_intrq = state;
	update_irq();
}

// Buffer data request: the sector buffer is full (read) or has to be filled (write, format)
void pc100_rd51_device::bdrq_w(int state)
{
	if (state && !m_bdrq)
	{
		m_bdrq_latch = true;
		update_irq();
	}
	m_bdrq = state;
}

// The WD1010 has filled the sector buffer when it releases BCS while WG is inactive
void pc100_rd51_device::bcs_w(u8 state)
{
	if (!state && m_bcs && !m_wg)
		read_sector();
	m_bcs = state;
}

// Buffer counter reset, also clears BRDY
void pc100_rd51_device::bcr_w(int state)
{
	if (state && !m_bcr)
	{
		m_hdc->buffer_ready(false);
		m_buffer_offset = 0;
	}
	m_bcr = state;
}

// The sector has been written when WG is released
void pc100_rd51_device::wg_w(int state)
{
	bool const written = !state && m_wg;
	m_wg = state;
	if (written)
		write_sector();
}

void pc100_rd51_device::step_w(int state)
{
	m_step_latch = true;
	access_led();
}

void pc100_rd51_device::dirin_w(int state)
{
	m_dirin = state;
}

TIMER_CALLBACK_MEMBER(pc100_rd51_device::brdy_tick)
{
	m_hdc->buffer_ready(true);
}

TIMER_CALLBACK_MEMBER(pc100_rd51_device::index_tick)
{
	m_index_latch = true;
}


//**************************************************************************
//  DRIVE
//**************************************************************************

// Get the position in the image from the task file
bool pc100_rd51_device::find_sector(u32 &lba)
{
	static constexpr u16 SECTOR_SIZES[4] = { 256, 512, 1024, 128 };

	hard_disk_file::info const &info = m_harddisk->get_info();

	u8 const sdh = m_hdc->read(REG_SDH);
	u16 const cylinder = m_hdc->read(REG_CYLINDER_LOW) | (BIT(m_hdc->read(REG_CYLINDER_HIGH), 0, 3) << 8);
	u8 const head = BIT(sdh, 0, 3);
	u8 const sector = m_hdc->read(REG_SECTOR_NUMBER);
	u16 const size = SECTOR_SIZES[BIT(sdh, 5, 2)];

	if ((cylinder >= info.cylinders) || (head >= info.heads) || (sector < 1) || (sector > info.sectors) || (size != info.sectorbytes))
	{
		logerror("sector not found: cylinder %u, head %u, sector %u, %u bytes\n", cylinder, head, sector, size);
		return false;
	}

	lba = (cylinder * info.heads + head) * info.sectors + sector - 1;
	return true;
}

void pc100_rd51_device::read_sector()
{
	if (BIT(m_hdc->read(REG_SDH), 3, 2) || !drive_ready())
		return;

	access_led();

	u32 lba;
	if (find_sector(lba) && !m_harddisk->read(lba, m_buffer))
		logerror("error reading sector %u\n", lba);
}

void pc100_rd51_device::write_sector()
{
	if (BIT(m_hdc->read(REG_SDH), 3, 2) || !drive_ready())
		return;

	access_led();

	// WRITE FORMAT has the number of sectors here, the image needs no formatting
	if (m_hdc->read(REG_SECTOR_COUNT) != 1)
		return;

	u32 lba;
	if (find_sector(lba) && !m_harddisk->write(lba, m_buffer))
	{
		logerror("error writing sector %u\n", lba);
		m_write_fault = true;
	}
}

} // anonymous namespace


DEFINE_DEVICE_TYPE_PRIVATE(PC100_RD51, device_rainbow_bundle_interface, pc100_rd51_device, "pc100_rd51", "DEC Rainbow 100 RD51 Hard Disk Controller")

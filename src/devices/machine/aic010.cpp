// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    Adaptec AIC-010 Programmable Mass Storage Controller

    Serializer/deserializer for hard disks with a small sequencer.  The
    microprocessor loads 24 words of 4 bytes (next address, control, count,
    data) into the sequencer RAM.  Each word describes a field of the track.

    Reference: Adaptec, AIC-010 Programmable Mass Storage Controller
    (AIC-100 register names and numbers are the same)

    Registers
    50/51/70    data path to the buffer controller (not handled here)
    71      W   ECC control
    72/73   R   ECC bits 16-31
    74-77   W   ECC polynomial
    78      R/W branch address
    79      R/W status / start address
    7A      R/W operation control
    7B/7C   W   address mark control, write and detect
    7D/7E       general purpose I/O
    7F      R/W stack / clock control
    80-97       sequencer RAM, next address and branch condition
    A0-B7       control
    C0-D7       count and data type
    E0-F7       data

    The disk data are handled in bytes.  The bit ring is only started by an
    address mark, so all data that matter are aligned.

    The datasheet leaves some points open:
    - Write gate: the text says that it is reset after the ECC bytes "when
      NRZ control is off".  All sample programs have this bit off, but the
      timing diagrams show the write gate active throughout the whole format
      operation, and the ACB-4000 firmware has an extra step to reset it after
      a sector.  So it is only reset here if the bit is set.
    - The ECC starts with the byte after the address mark, as reading a match
      with register 7C starts the bit ring at zero.

    TODO:
    - decoding of external registers 6E and 6F
    - CLK A and CLK B timing
    - bit positions of the address mark (registers 7B and 7F)

***************************************************************************/

#include "emu.h"
#include "aic010.h"

#define LOG_STATE   (1U << 1)
#define LOG_REGS    (1U << 2)

#define VERBOSE (0)
#include "logmacro.h"


DEFINE_DEVICE_TYPE(AIC010, aic010_device, "aic010", "Adaptec AIC-010 Programmable Mass Storage Controller")


aic010_device::aic010_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock)
	: device_t(mconfig, AIC010, tag, owner, clock)
	, m_buffer_in_cb(*this, 0xff)
	, m_buffer_out_cb(*this)
	, m_nrz_in_cb(*this, 0)
	, m_nrz_out_cb(*this)
	, m_rg_cb(*this)
	, m_wg_cb(*this)
	, m_gpio_in_cb(*this, 0x0f)
	, m_gpio_out_cb(*this)
	, m_output_cb(*this)
	, m_byte_timer(nullptr)
	, m_index(0)
	, m_sector(0)
	, m_input(0)
{
}


void aic010_device::device_start()
{
	m_byte_timer = timer_alloc(FUNC(aic010_device::byte_clock), this);

	for (auto &field : m_ram)
		std::fill(std::begin(field), std::end(field), 0);
	std::fill(std::begin(m_poly), std::end(m_poly), 0);
	std::fill(std::begin(m_stack), std::end(m_stack), 0);

	m_ecc_control = ECC_CHIP_RESET;
	m_rg = m_wg = m_output = false;

	save_item(NAME(m_ram));
	save_item(NAME(m_poly));
	save_item(NAME(m_ecc_control));
	save_item(NAME(m_branch));
	save_item(NAME(m_opctl));
	save_item(NAME(m_wam));
	save_item(NAME(m_amd));
	save_item(NAME(m_gpio_control));
	save_item(NAME(m_gpio));
	save_item(NAME(m_clock_control));
	save_item(NAME(m_stack));
	save_item(NAME(m_ecc));
	save_item(NAME(m_address));
	save_item(NAME(m_count));
	save_item(NAME(m_branch_active));
	save_item(NAME(m_am_active));
	save_item(NAME(m_synced));
	save_item(NAME(m_equal));
	save_item(NAME(m_low));
	save_item(NAME(m_ecc_error));
	save_item(NAME(m_rg));
	save_item(NAME(m_wg));
	save_item(NAME(m_output));
	save_item(NAME(m_index));
	save_item(NAME(m_sector));
	save_item(NAME(m_input));

	chip_reset();
}

void aic010_device::device_reset()
{
	rst_w(0);
	rst_w(1);
}

void aic010_device::rst_w(int state)
{
	// sets the reset bit, which stays on until the microprocessor clears it
	if (!state)
	{
		m_ecc_control = ECC_CHIP_RESET;
		chip_reset();
	}
}

void aic010_device::chip_reset()
{
	m_byte_timer->adjust(attotime::never);
	m_address = STOP_ADDRESS;
	m_count = 0;
	m_branch = 0;
	m_opctl = 0;
	m_wam = 0;
	m_amd = 0;
	m_gpio_control = 0;
	m_gpio = 0;
	m_clock_control = 0;
	m_ecc = 0;
	m_branch_active = false;
	m_am_active = false;
	m_synced = false;
	m_equal = false;
	m_low = false;
	m_ecc_error = false;
	set_rg(false);
	set_wg(false);
	if (m_output)
	{
		m_output = false;
		m_output_cb(0);
	}
	update_gpio();
}


//**************************************************************************
//  ECC
//**************************************************************************

// first bit of the shift register that is in use
unsigned aic010_device::ecc_start() const
{
	switch (m_ecc_control >> 6)
	{
	case 0: return 16;
	case 1: return 8;
	default: return 0;
	}
}

void aic010_device::ecc_shift(int bit, bool feedback)
{
	unsigned const start = ecc_start();
	u32 const mask = u32(0xffffffff) << start;
	u32 const poly = (u32(m_poly[0]) << 1) | (u32(m_poly[1]) << 9) | (u32(m_poly[2]) << 17) | (u32(m_poly[3] & 0x7f) << 25);

	if (feedback)
	{
		bool const out = BIT(m_ecc, 31) ^ bit;
		m_ecc = (m_ecc << 1) & mask;
		if (out)
			m_ecc ^= (poly & mask) | (u32(1) << start);
	}
	else
		m_ecc = ((m_ecc << 1) & mask) | (u32(bit) << start);
}

void aic010_device::ecc_byte(u8 data)
{
	for (int i = 7; i >= 0; i--)
		ecc_shift(BIT(data, i), true);
}


//**************************************************************************
//  SEQUENCER
//**************************************************************************

void aic010_device::set_rg(bool state)
{
	if (m_rg != state)
	{
		m_rg = state;
		m_synced = false;
		m_rg_cb(state);
	}
}

void aic010_device::set_wg(bool state)
{
	if (m_wg != state)
	{
		m_wg = state;
		m_wg_cb(state);
	}
}

void aic010_device::index_w(int state)
{
	if (state && !m_index)
		m_opctl |= OP_INDEX_PAST;
	m_index = state;
}

void aic010_device::sector_w(int state)
{
	if (state && !m_sector)
		m_opctl |= OP_SECTOR_PAST;
	m_sector = state;
}

void aic010_device::enter_state(u8 address)
{
	m_address = address & 0x1f;
	if (stopped())
	{
		LOGMASKED(LOG_STATE, "%s stop, equal %d low %d ECC error %d\n", machine().time().to_string(), m_equal, m_low, m_ecc_error);
		m_address = STOP_ADDRESS;
		m_byte_timer->adjust(attotime::never);
		m_am_active = false;
		set_rg(false);
		set_wg(false);
		return;
	}

	u8 const control = field(SEQ_CONTROL);
	m_count = field(SEQ_COUNT);
	if (!data_transfer())
		m_count &= 0x1f;

	LOGMASKED(LOG_STATE, "%s state %02x: next %02x control %02x count %02x data %02x\n", machine().time().to_string(), m_address, field(SEQ_NEXT), control, field(SEQ_COUNT), field(SEQ_DATA));

	if ((control & CTL_SET_RG) && !m_wg)
		set_rg(true);
	if ((control & CTL_SET_WG) && !m_rg)
		set_wg(true);

	bool const output = control & CTL_OUTPUT;
	if (output != m_output)
	{
		m_output = output;
		m_output_cb(output);
	}
}

void aic010_device::branch()
{
	m_branch_active = true;
	enter_state(m_branch);
}

void aic010_device::compare(u8 operand, u8 data)
{
	// the first difference decides
	if (m_equal && operand != data)
	{
		m_equal = false;
		m_low = operand > data;
	}
}

TIMER_CALLBACK_MEMBER(aic010_device::byte_clock)
{
	if (stopped() || in_reset())
		return;

	u8 const control = field(SEQ_CONTROL);
	u8 const type = data_type();
	u8 const condition = field(SEQ_NEXT) >> 5;
	bool const transfer = data_transfer() && !(m_opctl & OP_SUPPRESS);
	bool const read_ecc = m_rg && (type & TYPE_ECC);

	// branches that do not wait for the end of the field
	if (!read_ecc)
	{
		bool const mark = m_index || (m_sector && (m_ecc_control & ECC_SECTOR_BRANCH));
		bool met = false;
		switch (condition & 3)
		{
		case 1: met = m_input; break;
		case 2: met = mark; break;
		case 3: met = !m_equal; break;
		}
		if (met)
		{
			if (condition & 4)
				branch();
			else
				enter_state(STOP_ADDRESS);
			return;
		}
	}

	if (m_wg)
	{
		u8 data;
		if (type & TYPE_ECC)
		{
			data = m_ecc >> 24;
			for (int i = 0; i < 8; i++)
				ecc_shift(0, false);
		}
		else
		{
			data = transfer ? m_buffer_in_cb() : field(SEQ_DATA);
			if (type & TYPE_AM)
			{
				m_am_active = true;
				m_ecc = 0;
			}
			else if (m_am_active)
				ecc_byte(data);
		}
		m_nrz_out_cb(((type & TYPE_AM) ? 0x100 : 0) | data);
	}
	else if (m_rg)
	{
		u16 nrz = m_nrz_in_cb();
		if (control & CTL_INVALID_NRZ)
			nrz = 0;
		u8 const data = nrz;
		if (data)
			m_opctl |= OP_NRZ_IN;

		if (type & TYPE_AM)
		{
			// wait for the address mark
			if (!(nrz & 0x100) || data != m_amd)
				return;
			m_synced = true;
			m_am_active = true;
			m_equal = true;
			m_low = false;
			m_ecc = 0;
		}
		else if (m_synced)
			ecc_byte(data);

		if (transfer)
		{
			if (m_opctl & OP_SEARCH)
			{
				if (control & CTL_COMPARE)
					compare(m_buffer_in_cb(), data);
			}
			else
				m_buffer_out_cb(data);
		}
		else if (control & CTL_COMPARE)
			compare(field(SEQ_DATA), data);

		if (control & CTL_STACK)
		{
			std::copy_backward(std::begin(m_stack), std::end(m_stack) - 1, std::end(m_stack));
			m_stack[0] = data;
		}
	}

	if (m_count--)
		return;

	// end of the field
	if (data_transfer() && (m_opctl & OP_INHIBIT_CARRY))
	{
		// the counter has wrapped around to 256 bytes
		m_opctl &= ~OP_INHIBIT_CARRY;
		return;
	}

	bool taken = condition == 4;
	bool stop = false;

	if (type & TYPE_ECC)
	{
		m_am_active = false;
		if (m_rg)
		{
			m_ecc_error = m_ecc != 0;
			switch (condition)
			{
			case 1: stop = m_ecc_error; break;
			case 2: stop = !m_equal; break;
			case 3: stop = !m_equal || m_ecc_error; break;
			case 4: taken = m_equal && !m_ecc_error; break;
			case 5: taken = m_ecc_error; break;
			case 6: taken = !m_equal; break;
			case 7: taken = !m_equal || m_ecc_error; break;
			}
			set_rg(false);
		}
		if (control & CTL_INVALID_NRZ)
			set_wg(false);
	}
	if (control & CTL_RESET_WG)
		set_wg(false);

	if (stop)
		enter_state(STOP_ADDRESS);
	else if (taken)
		branch();
	else
		enter_state(field(SEQ_NEXT));
}


//**************************************************************************
//  REGISTERS
//**************************************************************************

void aic010_device::update_gpio()
{
	// pins that are inputs float high
	m_gpio_out_cb(offs_t(0), (m_gpio | ~m_gpio_control) & 0x0f, m_gpio_control & 0x0f);
}

u8 aic010_device::read(offs_t offset)
{
	offset &= 0xff;
	if (offset & 0x80)
	{
		unsigned const address = offset & 0x1f;
		return address < 0x18 ? m_ram[BIT(offset, 5, 2)][address] : 0xff;
	}

	u8 data = 0xff;
	switch (offset)
	{
	case 0x72: // bit 0 is the OR of bits 0 to 16
		data = (BIT(m_ecc, 17, 7) << 1) | ((m_ecc & 0x1ffff) ? 1 : 0);
		break;

	case 0x73:
		data = m_ecc >> 24;
		break;

	case 0x78:
		data = field(SEQ_NEXT) & 0x1f;
		break;

	case 0x79:
		data = (m_equal ? 0x01 : 0)
				| (m_low ? 0x02 : 0)
				| (m_ecc_error ? 0x04 : 0)
				| (stopped() ? 0x10 : 0)
				| (m_branch_active ? 0x20 : 0)
				| (data_transfer() ? 0x40 : 0)
				| (m_am_active ? 0x80 : 0);
		if (!machine().side_effects_disabled())
			m_branch_active = false;
		break;

	case 0x7a:
		data = m_opctl | 0x08;
		if (!machine().side_effects_disabled())
		{
			m_opctl &= ~OP_NRZ_IN;
			if (!m_index)
				m_opctl &= ~OP_INDEX_PAST;
			if (!m_sector)
				m_opctl &= ~OP_SECTOR_PAST;
		}
		break;

	case 0x7e:
		data = (((m_gpio & m_gpio_control) | (m_gpio_in_cb() & ~m_gpio_control)) & 0x0f)
				| (m_input ? 0x10 : 0)
				| (m_output ? 0x20 : 0);
		break;

	case 0x7f:
		data = m_stack[0];
		if (!machine().side_effects_disabled())
			std::copy(std::begin(m_stack) + 1, std::end(m_stack), std::begin(m_stack));
		break;

	default:
		if (!machine().side_effects_disabled())
			LOGMASKED(LOG_REGS, "%s: read from register %02x\n", machine().describe_context(), offset);
		break;
	}
	return data;
}

void aic010_device::write(offs_t offset, u8 data)
{
	offset &= 0xff;
	if (offset & 0x80)
	{
		unsigned const address = offset & 0x1f;
		if (address < 0x18)
			m_ram[BIT(offset, 5, 2)][address] = data;
		return;
	}

	LOGMASKED(LOG_REGS, "%s: register %02x = %02x\n", machine().describe_context(), offset, data);

	if (offset == 0x71)
	{
		m_ecc_control = data & ~ECC_SHIFT;
		if (data & ECC_CHIP_RESET)
			chip_reset();
		if (data & ECC_CLEAR)
			m_ecc = 0;
		else if ((data & ECC_SHIFT) && !m_rg && !m_wg)
			ecc_shift((data & ECC_NO_FEEDBACK) ? (data & ECC_SERIAL_IN) : 0, !(data & ECC_NO_FEEDBACK));
		return;
	}
	if (offset >= 0x74 && offset <= 0x77)
	{
		m_poly[offset & 3] = data;
		return;
	}
	if (in_reset())
		return;

	switch (offset)
	{
	case 0x78:
		m_branch = data & 0x1f;
		break;

	case 0x79:
		enter_state(data & 0x1f);
		if (!stopped())
		{
			m_ecc_error = false;
			attotime const period = clocks_to_attotime(8);
			m_byte_timer->adjust(period, 0, period);
		}
		break;

	case 0x7a:
		m_opctl = (m_opctl & (OP_INDEX_PAST | OP_SECTOR_PAST | OP_NRZ_IN)) | (data & (OP_SEARCH | OP_SUPPRESS | OP_INHIBIT_CARRY));
		break;

	case 0x7b:
		m_wam = data;
		break;

	case 0x7c:
		m_amd = data;
		break;

	case 0x7d:
		m_gpio_control = data;
		update_gpio();
		break;

	case 0x7e:
		m_gpio = data & 0x0f;
		update_gpio();
		break;

	case 0x7f:
		m_clock_control = data;
		break;
	}
}

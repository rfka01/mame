// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    Adaptec AIC-010 Programmable Mass Storage Controller

***************************************************************************/

#ifndef MAME_MACHINE_AIC010_H
#define MAME_MACHINE_AIC010_H

#pragma once


class aic010_device : public device_t
{
public:
	// The clock is the RD/REF clock, one cycle for each bit of the disk data
	aic010_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock);

	// Port A of the sector buffer (D0-D7, CLK B)
	auto buffer_in_callback() { return m_buffer_in_cb.bind(); }
	auto buffer_out_callback() { return m_buffer_out_cb.bind(); }

	// NRZ data, one byte at a time.  Bit 8 is the address mark (WAM/AMD).
	auto nrz_in_callback() { return m_nrz_in_cb.bind(); }
	auto nrz_out_callback() { return m_nrz_out_cb.bind(); }

	auto rg_callback() { return m_rg_cb.bind(); }
	auto wg_callback() { return m_wg_cb.bind(); }

	// GPIO0-3
	auto gpio_in_callback() { return m_gpio_in_cb.bind(); }
	auto gpio_out_callback() { return m_gpio_out_cb.bind(); }

	// OUTPUT pin
	auto output_callback() { return m_output_cb.bind(); }

	void index_w(int state);
	void sector_w(int state);
	void input_w(int state) { m_input = state; }

	// RST pin, 0 resets the chip
	void rst_w(int state);

	// registers 71h-FFh, 50h/51h/70h belong to the buffer controller
	u8 read(offs_t offset);
	void write(offs_t offset, u8 data);

protected:
	virtual void device_start() override ATTR_COLD;
	virtual void device_reset() override ATTR_COLD;

private:
	// fields of the sequencer RAM
	enum : unsigned { SEQ_NEXT = 0, SEQ_CONTROL, SEQ_COUNT, SEQ_DATA };

	enum : u8
	{
		CTL_DATA_TRANSFER   = 0x01,
		CTL_COMPARE         = 0x02,
		CTL_OUTPUT          = 0x04,
		CTL_INVALID_NRZ     = 0x08,
		CTL_STACK           = 0x10,
		CTL_RESET_WG        = 0x20,
		CTL_SET_RG          = 0x40,
		CTL_SET_WG          = 0x80
	};

	enum : u8
	{
		TYPE_ECC            = 0x40,
		TYPE_AM             = 0x80
	};

	enum : u8
	{
		ECC_SERIAL_IN       = 0x01,
		ECC_SHIFT           = 0x02,
		ECC_NO_FEEDBACK     = 0x04,
		ECC_CLEAR           = 0x08,
		ECC_SECTOR_BRANCH   = 0x10,
		ECC_CHIP_RESET      = 0x20
	};

	enum : u8
	{
		OP_INDEX_PAST       = 0x01,
		OP_SECTOR_PAST      = 0x02,
		OP_NRZ_IN           = 0x04,
		OP_SEARCH           = 0x10,
		OP_SUPPRESS         = 0x20,
		OP_INHIBIT_CARRY    = 0x80
	};

	static constexpr u8 STOP_ADDRESS = 0x1f;

	devcb_read8 m_buffer_in_cb;
	devcb_write8 m_buffer_out_cb;
	devcb_read16 m_nrz_in_cb;
	devcb_write16 m_nrz_out_cb;
	devcb_write_line m_rg_cb;
	devcb_write_line m_wg_cb;
	devcb_read8 m_gpio_in_cb;
	devcb_write8 m_gpio_out_cb;
	devcb_write_line m_output_cb;

	emu_timer *m_byte_timer;

	u8 m_ram[4][0x18];
	u8 m_poly[4];
	u8 m_ecc_control;
	u8 m_branch;
	u8 m_opctl;
	u8 m_wam;
	u8 m_amd;
	u8 m_gpio_control;
	u8 m_gpio;
	u8 m_clock_control;
	u8 m_stack[8];
	u32 m_ecc;

	u8 m_address;
	u8 m_count;
	bool m_branch_active;
	bool m_am_active;
	bool m_synced;
	bool m_equal;
	bool m_low;
	bool m_ecc_error;
	bool m_rg;
	bool m_wg;
	bool m_output;
	int m_index;
	int m_sector;
	int m_input;

	bool stopped() const { return m_address >= 0x18; }
	bool in_reset() const { return m_ecc_control & ECC_CHIP_RESET; }
	u8 field(unsigned which) const { return stopped() ? 0 : m_ram[which][m_address]; }
	bool data_transfer() const { return field(SEQ_CONTROL) & CTL_DATA_TRANSFER; }
	u8 data_type() const { return data_transfer() ? 0 : (field(SEQ_COUNT) & 0xe0); }

	TIMER_CALLBACK_MEMBER(byte_clock);

	void chip_reset();
	void set_rg(bool state);
	void set_wg(bool state);
	void update_gpio();
	void enter_state(u8 address);
	void branch();
	void compare(u8 operand, u8 data);
	unsigned ecc_start() const;
	void ecc_shift(int bit, bool feedback);
	void ecc_byte(u8 data);
};


DECLARE_DEVICE_TYPE(AIC010, aic010_device)

#endif // MAME_MACHINE_AIC010_H

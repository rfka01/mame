// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    DEC memory adapter and 8087 memory adapter for the Rainbow 100

    PCB 50-16534-01.  The board plugs into the memory option connector (J6)
    and takes the 8088, a 40-pin cable goes to the CPU socket of the system
    module.  A memory card can be plugged into the board.

    54-16535-01 memory adapter for the PC100-A, without 8087 (PC1XX-AK)
    54-16535-02 memory adapter with 8087 (PC1XX-EA)

    From the schematic (D-CS-5416535-0-1, April 1984):
    - On a PC100-A, an adder (E10) moves the addresses up by 64K, as the
      memory cards of the PC100-B start at 128K.  These cards leave OPTION
      PRESENT high, so the firmware does not see a memory option.  A PC100-A
      memory card pulls it low, which turns the address conversion off.
    - The 8087 needs the maximum mode of the 8088.  TTL logic creates the
      bus signals of the minimum mode for the system module.
    - The 8087 interrupt is ORed with the NMI of the system module (E15).
      There is no mask other than the one in the 8087.
    - The board latches bit 4 (diagnostic loopback) of port 0Ah.  If it is
      clear, TEST is the BUSY output of the 8087, otherwise it is
      COMM/PRT INTR of the system module.  See update_test() in the driver.

    Software: MATH test of the "Design Maturity Diagnostics", AutoCAD,
    Turbo Pascal, Fortran.

***************************************************************************/

#include "emu.h"
#include "npu8087.h"

#include "machine/i8087.h"


namespace {

class rainbow_memory_adapter_device : public device_t, public device_rainbow_memopt_interface
{
public:
	rainbow_memory_adapter_device(machine_config const &mconfig, char const *tag, device_t *owner, u32 clock)
		: device_t(mconfig, RAINBOW_MEMORY_ADAPTER, tag, owner, clock)
		, device_rainbow_memopt_interface(mconfig, *this)
	{
	}

protected:
	virtual void device_start() override ATTR_COLD { }
};


class rainbow_npu8087_device : public device_t, public device_rainbow_memopt_interface
{
public:
	rainbow_npu8087_device(machine_config const &mconfig, char const *tag, device_t *owner, u32 clock)
		: device_t(mconfig, RAINBOW_NPU8087, tag, owner, clock)
		, device_rainbow_memopt_interface(mconfig, *this)
		, m_npu(*this, "npu")
	{
	}

	virtual void esc_opcode_w(u32 data) override { m_npu->insn_w(data); }
	virtual void esc_data_w(u32 data) override { m_npu->addr_w(data); }

protected:
	virtual void device_start() override ATTR_COLD { }

	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD
	{
		I8087(config, m_npu, DERIVED_CLOCK(1, 1));
		if (has_slot())     // not the case for -listxml
			m_npu->set_space_88(memspace(), AS_PROGRAM);
		m_npu->irq().set([this] (int state) { nmi_w(state); });
		m_npu->busy().set([this] (int state) { ready_w(state); });
	}

private:
	required_device<i8087_device> m_npu;
};

} // anonymous namespace


DEFINE_DEVICE_TYPE_PRIVATE(RAINBOW_MEMORY_ADAPTER, device_rainbow_memopt_interface, rainbow_memory_adapter_device, "rainbow_memory_adapter", "DEC Rainbow 100 Memory Adapter")
DEFINE_DEVICE_TYPE_PRIVATE(RAINBOW_NPU8087, device_rainbow_memopt_interface, rainbow_npu8087_device, "rainbow_npu8087", "DEC Rainbow 100 8087 Memory Adapter")

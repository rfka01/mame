// license:BSD-3-Clause
// copyright-holders:smf
/***************************************************************************

    Centronics printer interface

***************************************************************************/

#include "emu.h"
#include "ctronics.h"

// class centronics_device

DEFINE_DEVICE_TYPE(CENTRONICS, centronics_device, "centronics", "Centronics")

centronics_device::centronics_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock) :
	device_t(mconfig, CENTRONICS, tag, owner, clock),
	device_slot_interface(mconfig, *this),
	m_strobe_handler(*this),
	m_data0_handler(*this),
	m_data1_handler(*this),
	m_data2_handler(*this),
	m_data3_handler(*this),
	m_data4_handler(*this),
	m_data5_handler(*this),
	m_data6_handler(*this),
	m_data7_handler(*this),
	m_ack_handler(*this),
	m_busy_handler(*this),
	m_perror_handler(*this),
	m_select_handler(*this),
	m_autofd_handler(*this),
	m_fault_handler(*this),
	m_init_handler(*this),
	m_sense_handler(*this),
	m_select_in_handler(*this),
	m_dev(nullptr)
{
}

void centronics_device::device_config_complete()
{
	m_dev = dynamic_cast<device_centronics_peripheral_interface *>(get_card_device());
}

void centronics_device::device_reset()
{
	if (m_dev && m_dev->supports_pin35_5v())
		m_sense_handler(1);
}

void centronics_device::device_start()
{
	m_sense_handler(0);

	// pull up
	m_strobe_handler(1);
	m_data0_handler(1);
	m_data1_handler(1);
	m_data2_handler(1);
	m_data3_handler(1);
	m_data4_handler(1);
	m_data5_handler(1);
	m_data6_handler(1);
	m_data7_handler(1);
	m_ack_handler(1);
	m_busy_handler(1);
	m_perror_handler(1);
	m_select_handler(1);
	m_autofd_handler(1);
	m_fault_handler(1);
	m_init_handler(1);
	m_select_in_handler(1);
}

void centronics_device::set_output_latch(output_latch_device &latch)
{
	latch.bit_handler<0>().set(*this, FUNC(centronics_device::write_data0));
	latch.bit_handler<1>().set(*this, FUNC(centronics_device::write_data1));
	latch.bit_handler<2>().set(*this, FUNC(centronics_device::write_data2));
	latch.bit_handler<3>().set(*this, FUNC(centronics_device::write_data3));
	latch.bit_handler<4>().set(*this, FUNC(centronics_device::write_data4));
	latch.bit_handler<5>().set(*this, FUNC(centronics_device::write_data5));
	latch.bit_handler<6>().set(*this, FUNC(centronics_device::write_data6));
	latch.bit_handler<7>().set(*this, FUNC(centronics_device::write_data7));
}

void centronics_device::write_strobe(int state) { if (m_dev) m_dev->input_strobe(state); }
void centronics_device::write_data0(int state) { if (m_dev) m_dev->input_data0(state); }
void centronics_device::write_data1(int state) { if (m_dev) m_dev->input_data1(state); }
void centronics_device::write_data2(int state) { if (m_dev) m_dev->input_data2(state); }
void centronics_device::write_data3(int state) { if (m_dev) m_dev->input_data3(state); }
void centronics_device::write_data4(int state) { if (m_dev) m_dev->input_data4(state); }
void centronics_device::write_data5(int state) { if (m_dev) m_dev->input_data5(state); }
void centronics_device::write_data6(int state) { if (m_dev) m_dev->input_data6(state); }
void centronics_device::write_data7(int state) { if (m_dev) m_dev->input_data7(state); }
void centronics_device::write_ack(int state) { if (m_dev) m_dev->input_ack(state); }
void centronics_device::write_busy(int state) { if (m_dev) m_dev->input_busy(state); }
void centronics_device::write_perror(int state) { if (m_dev) m_dev->input_perror(state); }
void centronics_device::write_select(int state) { if (m_dev) m_dev->input_select(state); }
void centronics_device::write_autofd(int state) { if (m_dev) m_dev->input_autofd(state); }
void centronics_device::write_fault(int state) { if (m_dev) m_dev->input_fault(state); }
void centronics_device::write_init(int state) { if (m_dev) m_dev->input_init(state); }
void centronics_device::write_select_in(int state) { if (m_dev) m_dev->input_select_in(state); }


// class device_centronics_peripheral_interface

device_centronics_peripheral_interface::device_centronics_peripheral_interface(const machine_config &mconfig, device_t &device)
	: device_interface(device, "centronics")
{
	m_slot = dynamic_cast<centronics_device *>(device.owner());
}

device_centronics_peripheral_interface::~device_centronics_peripheral_interface()
{
}


#include "adaptator.h"
#include "cgp220.h"
#include "chessmec.h"
#include "comxpl80.h"
#include "covox.h"
#include "digiblst.h"
#include "eeprom_dongle.h"
#include "epson_ex800.h"
#include "epson_fx80.h"
#include "epson_mx80.h"
#include "citizen_200gx.h"
#include "bmc_bx80.h"
#include "epson_fx880.h"
#include "epson_ap3250.h"
#include "epson_lx800.h"
#include "epson_lx86.h"
#include "etibuffer.h"
#include "epson_lx810l.h"
#include "epson_rx80.h"
#include "hardlock.h"
#include "hasp_savquest.h"
#include "neomania_adapter.h"
#include "mz1p16.h"
#include "mcs820.h"
#include "hp_dj320.h"
#include "pt88s.h"
#include "hp_dj540.h"
#include "hp_dj550c.h"
#include "hp_lj3p.h"
#include "hp_lj4.h"
#include "hp_lj4l.h"
#include "nec_p72.h"
#include "nixdorf_md16.h"
#include "nlq401.h"
#include "pb642.h"
#include "pc6022.h"
#include "printer.h"
#include "samdac.h"
#include "sk203.h"
#include "smartboard.h"
#include "star_gem10x.h"
#include "star_nl10.h"
#include "bus/cbmiec/mps1000.h"
#include "bus/cbmiec/mps1200.h"
#include "bus/cbmiec/mps1224.h"
#include "bus/cbmiec/mps1230.h"
#include "bus/cbmiec/mps1270a.h"
#include "bus/cbmiec/nl10.h"

void centronics_devices(device_slot_interface &device)
{
	device.option_add("adaptator", ADAPTATOR_MULTITAP);
	device.option_add("cgp220", CENTRONICS_CGP220);
	device.option_add("pl80", COMX_PL80);
	device.option_add("eeprom_dongle", EEPROM_DONGLE);
	device.option_add("ex800", EPSON_EX800);
	device.option_add("fx80", EPSON_FX80);
	device.option_add("jx80", EPSON_JX80);
	device.option_add("mx80", EPSON_MX80);
	device.option_add("mx80dp", EPSON_MX80DP);
	device.option_add("c200gx", CITIZEN_200GX);
	device.option_add("bx80", BMC_BX80);
	device.option_add("fx880", EPSON_FX880);
	device.option_add("ap3250", EPSON_AP3250);
	device.option_add("lx800", EPSON_LX800);
	device.option_add("lx86", EPSON_LX86);
	device.option_add("fx85", EPSON_FX85);
	device.option_add("lx810l", EPSON_LX810L);
	device.option_add("ap2000", EPSON_AP2000);
	device.option_add("rx80", EPSON_RX80);
	device.option_add("p72", NEC_P72);
	device.option_add("hpdj320", CENTRONICS_HP_DJ320);
	device.option_add("pt88s", SIEMENS_PT88S);
	device.option_add("hpdj540", CENTRONICS_HP_DJ540);
	device.option_add("hpdj550c", CENTRONICS_HP_DJ550C);
	device.option_add("hplj3p", CENTRONICS_HP_LJ3P);
	device.option_add("hplj4", CENTRONICS_HP_LJ4);
	device.option_add("hplj4plus", CENTRONICS_HP_LJ4PLUS);
	device.option_add("hplj4mplus", CENTRONICS_HP_LJ4MPLUS);
	device.option_add("hplj4ml", CENTRONICS_HP_LJ4ML);
	device.option_add("hplj4l", HP_LJ4L);
	device.option_add("mcs820", MCS820);
	device.option_add("printer", CENTRONICS_PRINTER);
	device.option_add("pb642", CENTRONICS_PB642);
	device.option_add("etibuffer", ETIPRINTBUFFER);
	device.option_add("sk203", HEATHKIT_SK203);
	device.option_add("digiblst", CENTRONICS_DIGIBLASTER);
	device.option_add("covox", CENTRONICS_COVOX);
	device.option_add("covox_stereo", CENTRONICS_COVOX_STEREO);
	device.option_add("samdac", CENTRONICS_SAMDAC);
	device.option_add("chessmec", CENTRONICS_CHESSMEC);
	device.option_add("smartboard", CENTRONICS_SMARTBOARD);
	device.option_add("nlq401", NLQ401);
	device.option_add("mz1p16", MZ1P16);
	device.option_add("pc6022", PC6022);
	device.option_add("mps1000", MPS1000);
	device.option_add("mps1224", MPS1224);
	device.option_add("mps1230", MPS1230);
	device.option_add("mps1250", MPS1250);
	device.option_add("mps1270a", MPS1270A);
	device.option_add("gem10x", STAR_GEMINI10X);
	device.option_add("nl10", STAR_NL10_PARALLEL);
	device.option_add("nl10i", STAR_NL10I);
	device.option_add("md16", NIXDORF_MD16);

	device.option_add_internal("hardlock", HARDLOCK);
	device.option_add_internal("hasp_savquest", HASP_SAVQUEST);
	// TODO: will become option_add_internal when misc/neomania.cpp will have a working chipset
	device.option_add("neomania", NEOMANIA_ADAPTER);
}

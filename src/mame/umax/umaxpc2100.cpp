// license:BSD-3-Clause
// copyright-holders:rfka01
/*
    UMAX PC 2100 (Socket 7, Intel 430TX)

    Board "UMAX 2100 REV:X3", PCB 510337-02, P/N 910404-05, baby AT size with a
    single riser connector (J22) for the expansion slots. ROM provided by Guru.

    - CPU: Socket 7, Intel Pentium / Pentium MMX (JP3/JP4 multiplier 1.5/3.5,
      2.0, 2.5, 3.0; JP6-JP8 bus clock 50, 60, 66, 68, 75, 83 MHz)
    - Chipset: Intel 430TX PCIset, FW82439TX MTXC (U24) + FW82371AB PIIX4 (U19)
    - Cache: 256 KB pipelined burst, 2x Winbond W25P022AF-6 (U25, U26),
      tag RAM Winbond W24129AJ-12 (U23)
    - RAM: 2x DIMM (DIMM2, DIMM3), SDRAM, max 256 MB
    - Super I/O: Winbond W83977ATF-A (U1): FDC, 2x serial, parallel, KBC, RTC, IR
    - Video: ATI 3D Rage II+DVD 215GT2UB23 (U20), 2x EtronTech EM6353270 SGRAM
      (U14, U15, 2 MB), empty footprints U17/U18 for 2 MB more; VGA, S-Video and
      composite out. The ATI VGA BIOS (3.048T, "gug4b_tv") lives inside the
      system BIOS image.
    - Audio: Crystal CS4237B (U9), Philips TDA1517P amplifier, 24LC16B EEPROM,
      game/MIDI port
    - Clock: ICS9148BF-04 (U22)
    - BIOS: SST 29EE020 (U2), Award Modular v4.51PG, 256 KB, 10/27/97-i430TX-W977AF-2A59IU3AC-00,
      "(UMAX) PC 2100 Rev. 1.0", also carries a Symbios SDMS 8XX SCSI BIOS

    Riser card (J22): 1 ISA slot, 2 PCI slots (PCI devices 9 and 10). The
    $PIR table also lists a slot 4 at device 12, which this riser doesn't carry.

    TODO:
    - Intel 82371AB PIIX4: the 82371EB model stands in (USB and ACPI/SMBus
      functions are present, USB only as far as Windows 98 needs it)
    - CS4237B audio, joystick/MIDI port (no device in MAME yet)
    - W83977ATF-A vs. W83977TF differences (ACPI, IR)
*/

#include "emu.h"

#include "bus/isa/isa_cards.h"
#include "bus/pci/pci_slot.h"
#include "bus/rs232/hlemouse.h"
#include "bus/rs232/null_modem.h"
#include "bus/rs232/rs232.h"
#include "bus/rs232/sun_kbd.h"
#include "bus/rs232/terminal.h"
#include "cpu/i386/i386.h"
#include "machine/i82371eb_acpi.h"
#include "machine/i82371eb_ide.h"
#include "machine/i82371eb_isa.h"
#include "machine/i82371eb_usb.h"
#include "machine/i82371sb.h"
#include "machine/i82439tx.h"
#include "machine/intelfsh.h"
#include "machine/pci.h"
#include "machine/pci-smbus.h"
#include "machine/ram.h"
#include "machine/w83977tf.h"
#include "video/atirage.h"

#include "softlist_dev.h"


namespace {

class umaxpc2100_state : public driver_device
{
public:
	umaxpc2100_state(const machine_config &mconfig, device_type type, const char *tag)
		: driver_device(mconfig, type, tag)
		, m_maincpu(*this, "maincpu")
		, m_cpu_clock(*this, "CPU_CLOCK")
	{ }

	void umaxpc2100(machine_config &config) ATTR_COLD;

protected:
	virtual void machine_reset() override ATTR_COLD;

private:
	required_device<pentium_mmx_device> m_maincpu;
	required_ioport m_cpu_clock;

	void main_map(address_map &map) ATTR_COLD;
	void main_io(address_map &map) ATTR_COLD;

	static void winbond_superio_config(device_t *device);

	void boot_state_w(u8 data);
	u8 m_last_post = 0xff;
};

void umaxpc2100_state::machine_reset()
{
	// bus clock (JP6-JP8) x multiplier (JP3/JP4), a change takes effect on the next reset
	m_maincpu->set_unscaled_clock(m_cpu_clock->read() * 1'000'000 / 3);
}

void umaxpc2100_state::boot_state_w(u8 data)
{
	// Award POST codes (port 80h), one log line per change
	if (data != m_last_post)
	{
		logerror("POST %02x\n", data);
		m_last_post = data;
	}
}

void umaxpc2100_state::main_map(address_map &map)
{
	map.unmap_value_high();
}

void umaxpc2100_state::main_io(address_map &map)
{
	map.unmap_value_high();
}

static INPUT_PORTS_START(umaxpc2100)
	PORT_START("CPU_CLOCK")
	// value is three times the clock in MHz, so 66.67 MHz bus clocks come out exactly
	PORT_CONFNAME(0x3ff, 500, "CPU clock (JP3/JP4, JP6-JP8)")
	PORT_CONFSETTING(225, "75 MHz (50 MHz x 1.5)")
	PORT_CONFSETTING(270, "90 MHz (60 MHz x 1.5)")
	PORT_CONFSETTING(300, "100 MHz (66 MHz x 1.5)")
	PORT_CONFSETTING(360, "120 MHz (60 MHz x 2)")
	PORT_CONFSETTING(400, "133 MHz (66 MHz x 2)")
	PORT_CONFSETTING(450, "150 MHz (60 MHz x 2.5)")
	PORT_CONFSETTING(500, "166 MHz (66 MHz x 2.5)")
	PORT_CONFSETTING(600, "200 MHz (66 MHz x 3)")
	PORT_CONFSETTING(700, "233 MHz (66 MHz x 3.5)")
INPUT_PORTS_END

static void isa_internal_devices(device_slot_interface &device)
{
	device.option_add("w83977tf", W83977TF);
}

// onboard Rage II+DVD at device 11 (PCI scan of a real board). The BIOS disables it
// when it finds a PCI video card, so it sits in a slot that can be emptied.
static void umax_onboard_video(device_slot_interface &device)
{
	device.option_add("rageiidvd", ATI_RAGEIIDVD);
}

static void isa_com(device_slot_interface &device)
{
	device.option_add("microsoft_mouse", MSFT_HLE_SERIAL_MOUSE);
	device.option_add("logitech_mouse", LOGITECH_HLE_SERIAL_MOUSE);
	device.option_add("wheel_mouse", WHEEL_HLE_SERIAL_MOUSE);
	device.option_add("msystems_mouse", MSYSTEMS_HLE_SERIAL_MOUSE);
	device.option_add("rotatable_mouse", ROTATABLE_HLE_SERIAL_MOUSE);
	device.option_add("terminal", SERIAL_TERMINAL);
	device.option_add("null_modem", NULL_MODEM);
	device.option_add("sun_kbd", SUN_KBD_ADAPTOR);
}

void umaxpc2100_state::winbond_superio_config(device_t *device)
{
	// really W83977ATF-A
	w83977tf_device &fdc = *downcast<w83977tf_device *>(device);
	fdc.gp20_reset().set_inputline(":maincpu", INPUT_LINE_RESET);
	// A20GATE goes to the PIIX4, which ORs it with port 92h fast A20
	fdc.gp25_gatea20().set(":pci:01.0", FUNC(i82371eb_isa_device::a20gate_w));
	fdc.irq1().set(":pci:01.0", FUNC(i82371sb_isa_device::pc_irq1_w));
	fdc.irq8().set(":pci:01.0", FUNC(i82371sb_isa_device::pc_irq8n_w));
	fdc.txd1().set(":serport0", FUNC(rs232_port_device::write_txd));
	fdc.ndtr1().set(":serport0", FUNC(rs232_port_device::write_dtr));
	fdc.nrts1().set(":serport0", FUNC(rs232_port_device::write_rts));
	fdc.txd2().set(":serport1", FUNC(rs232_port_device::write_txd));
	fdc.ndtr2().set(":serport1", FUNC(rs232_port_device::write_dtr));
	fdc.nrts2().set(":serport1", FUNC(rs232_port_device::write_rts));
}

// PCI device numbers and PIRQ routing from a PCI scan of a real board
void umaxpc2100_state::umaxpc2100(machine_config &config)
{
	PENTIUM_MMX(config, m_maincpu, 166'666'666); // 66 MHz bus x 2.5
	m_maincpu->set_addrmap(AS_PROGRAM, &umaxpc2100_state::main_map);
	m_maincpu->set_addrmap(AS_IO, &umaxpc2100_state::main_io);
	m_maincpu->set_irq_acknowledge_callback("pci:01.0:pic8259_master", FUNC(pic8259_device::inta_cb));
	m_maincpu->smiact().set("pci:00.0", FUNC(i82439tx_host_device::smi_act_w));

	PCI_ROOT(config, "pci");
	// 2x DIMM, max 256 MB
	// the 430TX decodes up to 256 MB
	RAM(config, RAM_TAG).set_default_size("64M").set_extra_options("8M,16M,32M,128M,256M");
	I82439TX(config, "pci:00.0", m_maincpu, 0).set_ram_tag(RAM_TAG);

	// really 82371AB, the 'EB model stands in
	// the BIOS chip is writable, the BIOS keeps its ESCD (PnP configuration) there
	SST_29EE020(config, "bios");

	i82371eb_isa_device &isa(I82371EB_ISA(config, "pci:01.0", m_maincpu));
	isa.set_bios_flash("bios");
	isa.boot_state_hook().set(FUNC(umaxpc2100_state::boot_state_w));
	isa.smi().set_inputline(m_maincpu, INPUT_LINE_SMI);
	isa.a20m().set_inputline(m_maincpu, INPUT_LINE_A20);

	i82371eb_ide_device &ide(I82371EB_IDE(config, "pci:01.1", m_maincpu));
	ide.irq_pri().set("pci:01.0", FUNC(i82371eb_isa_device::pc_irq14_w));
	ide.irq_sec().set("pci:01.0", FUNC(i82371eb_isa_device::pc_irq15_w));

	I82371EB_USB (config, "pci:01.2");
	I82371EB_ACPI(config, "pci:01.3");
	ACPI_PIIX4   (config, "pci:01.3:acpi");
	SMBUS        (config, "pci:01.3:smbus", 0);

	// on-board video; empty this slot when using a PCI video card, as the BIOS
	// autodetection does (INTA# goes to PIRQC). The chip has no ROM of its own,
	// the BIOS shadows its embedded ATI VGA BIOS 3.048T to C0000.
	PCI_SLOT(config, "pci:onboard", umax_onboard_video, 11, 2, 3, 0, 1, "rageiidvd")
			.set_option_machine_config("rageiidvd", [] (device_t *device) { device->set_default_bios_tag("onboard"); });

	// ISA SYSCLK is PCICLK / 4 (PIIX4 datasheet)
	ISA16_SLOT(config, "board1", 33'333'333 / 4, "pci:01.0:isabus", isa_internal_devices, "w83977tf", true).set_option_machine_config("w83977tf", winbond_superio_config);

	// riser card (J22): 2 PCI slots, 1 ISA slot
	PCI_SLOT(config, "pci:1", pci_cards,  9, 0, 1, 2, 3, nullptr);
	PCI_SLOT(config, "pci:2", pci_cards, 10, 1, 2, 3, 0, nullptr);
	ISA16_SLOT(config, "isa1", 33'333'333 / 4, "pci:01.0:isabus", pc_isa16_cards, nullptr, false);

	rs232_port_device &serport0(RS232_PORT(config, "serport0", isa_com, nullptr));
	serport0.rxd_handler().set("board1:w83977tf", FUNC(w83977tf_device::rxd1_w));
	serport0.dcd_handler().set("board1:w83977tf", FUNC(w83977tf_device::ndcd1_w));
	serport0.dsr_handler().set("board1:w83977tf", FUNC(w83977tf_device::ndsr1_w));
	serport0.ri_handler().set("board1:w83977tf", FUNC(w83977tf_device::nri1_w));
	serport0.cts_handler().set("board1:w83977tf", FUNC(w83977tf_device::ncts1_w));

	rs232_port_device &serport1(RS232_PORT(config, "serport1", isa_com, nullptr));
	serport1.rxd_handler().set("board1:w83977tf", FUNC(w83977tf_device::rxd2_w));
	serport1.dcd_handler().set("board1:w83977tf", FUNC(w83977tf_device::ndcd2_w));
	serport1.dsr_handler().set("board1:w83977tf", FUNC(w83977tf_device::ndsr2_w));
	serport1.ri_handler().set("board1:w83977tf", FUNC(w83977tf_device::nri2_w));
	serport1.cts_handler().set("board1:w83977tf", FUNC(w83977tf_device::ncts2_w));

	// software lists
	SOFTWARE_LIST(config, "pc_disk_list").set_original("ibm5150");
	SOFTWARE_LIST(config, "at_disk_list").set_original("ibm5170");
	SOFTWARE_LIST(config, "at_cdrom_list").set_original("ibm5170_cdrom");
	SOFTWARE_LIST(config, "win_cdrom_list").set_original("generic_cdrom").set_filter("ibmpc");
	SOFTWARE_LIST(config, "at_hdd_list").set_original("ibm5170_hdd");
}


ROM_START(umaxpc2100)
	ROM_REGION(0x40000, "bios", 0)
	// Award 4.51PG, 10/27/97-i430TX-W977AF-2A59IU3AC-00
	ROM_LOAD("umaxpc2100_bios.bin", 0x00000, 0x40000, CRC(08ccf620) SHA1(041f1e3dc22b228ee04d55c5562c2051df93cc23))
ROM_END

} // anonymous namespace


COMP(1997, umaxpc2100, 0, 0, umaxpc2100, umaxpc2100, umaxpc2100_state, empty_init, "UMAX", "PC 2100 (i430TX)", MACHINE_NOT_WORKING | MACHINE_NO_SOUND)

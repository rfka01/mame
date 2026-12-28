// license:GPL-2.0+
// copyright-holders:Miodrag Milanovic,Karl-Ludwig Deisenhofer
/***************************************************************************************************
DEC Rainbow 100

Driver-in-progress by R. Belmont and Miodrag Milanovic.
Portions (2013 - 2018) by Karl-Ludwig Deisenhofer (Floppy, ClikClok RTC, NVRAM, DIPs, hard disk, Color Graphics).
Baud rate generator by AJR (2018) and Shattered (2016), keyboard & GDC fixes by Cracyc (June - Nov. 2016).

Native single sided 5.25" images with 80 tracks, 10 sectors are well tested (*.IMD / *.TD0=TeleDisk / *.IMG with 400 K).

FOREIGN DISK FORMATS
- VT180 images (184.320 bytes, 40 tracks) can be read in CP/M 2.1, which does not write to them.
- MS-DOS 3.10b reads and writes single sided PC disks (160 K, 40 tracks) in the standard drives.
- 720 K and 360 K PC disks need a PC drive in slot 3 or 4 and a driver on the hard disk, for example
  >mame rainbow -bundle rd51 -hard1 x.chd -fd1793x:2 35dd -flop3 pc720.img      (IMPDRV3.SYS)
  >mame rainbow -bundle rd51 -hard1 x.chd -fd1793x:2 525dd -flop3 pc360.img     (IMPDRV5.SYS)
  with DEVICE=\IMPDRV3.SYS C: in CONFIG.SYS. The driver adds a new drive letter (F: with one hard disk partition),
  C: does not work with these disks.
  There are two versions of the disk code in IO.SYS of DOS 3.10b. One of them never selects side 1, so it reads wrong
  data and DESTROYS FILES when it writes to a double sided disk. The directory looks right with both.

ALWAYS USE THE RIGHT SLOT AND SAVE YOUR DATA BEFORE MOUNTING FOREIGN DISK FORMATS!

SETUP is F3 on the emulated LK201. In partial emulation mode (UI controls enabled), F3 is the soft reset key of MAME
instead: the machine restarts without a warning.

The public domain file RBCONVERT.ZIP documents how model 'A' differs from version B.
NVRAM files from -A and -B machines are not interchangeable. If problems arise, delete the NVRAM file.

Installation of Venix 86-R (BSW): https://github.com/bsdimp/venix/blob/master/doc/MESS-RB-INSTALL.md
(the option of chdman is -chs, not -chd as written there).

CPM 2.1 / DOS2.11 / DOS 3.x / diag disks boot. UCSD systems (fort_sys, pas_sys) boot, but expect 4 QD drives
  loaded with disks (reassign slots, reset and mount three empty 400 K images before startup at #2, #3, #4).

It is possible to boot DOS 3.10 from floppy A: and later use a hard disk attached to E:.

NB.: a single hard disk (5 - 67 MB, 512 byte sectors) may be attached before startup. It should remain there
until shutdown. "Hot swapping" wasn't possible on the original system (our GUI just doesn't forbid it).

To create a DEC RD50/ST506 compatible image (153 cylinders, 4 heads, 16 sectors, standard 512 byte sectors) enter
>chdman createhd -c none -chs 153,4,16 -ss 512 -o RD50_ST506.chd
NOTE: use -c none parameter for no compression. No more than 8 heads or 1024 cylinders.

Booting from a properly formatted winchester with "W" works. To boot without the menu, choose the drive on the
AUTO-BOOT page of SETUP (Next Screen, then cursor up) and save it with SHIFT-S.

PRINTER: the default of SETUP and of the emulated printers is 4800 baud, 8N1. Example: -printer printer -prin out.txt
A DEC LA50 (needs its ROMs, prints pages into the snapshot folder): -printer la50

A restart with SETUP, CTRL-SETUP can show MESSAGE 16 -interrupts off- on the 100-B before the machine starts normally.
This is a race in the firmware: while it initializes the keyboard 8251, DTR is off for a moment and changes the
interrupt vectors. If the vertical interrupt arrives just then, it is not acknowledged and the MHFU watchdog
resets the 8088.


COLOR GRAPHICS OPTION: see bus/rainbow100/pc100gfx.cpp
RD51 HARD DISK CONTROLLER: see bus/rainbow100/rd51.cpp
CORVUS HARD DISKS: see bus/rainbow100/corvus.cpp
UNIVATION HARD DISK ADAPTER: see bus/rainbow100/univation.cpp
EXTENDED COMMUNICATIONS OPTION: see bus/rainbow100/extcomm.cpp
CLIKCLOK REAL TIME CLOCK: see bus/rainbow100/clikclok.cpp


CURRENTLY UNEMULATED
-------------------
The serial video output of the DC012, which the diagnostic loopback connects to the printer port.

HARDWARE UPGRADES WORTH EMULATING (should be implemented as SLOT DEVICES):
* ( NO DUMP YET ) PC CHARACTER SET (Suitable Solutions?). Supported by IBM PC software emulator named CodeBlue (see 3.1 patch)

* ( NO DUMP YET ) TECHNICAL CHARACTER SET (TCS; available for Rainbow 100, 100B, 100+; $95 from DEC)
Source: price list of a DEC reseller.
Contains 94 graphic characters from $A1 - $FE, including symbols and characters used in technical applications,
 see http://support.attachmate.com/techdocs/1184.html and http://vt100.net/charsets/technical.html
Option PC1XX-FA is for the 100-A, PC1XX-FB for the 100-B (illustrated parts breakdown SB-100IP-3). For the ROMs of the
latter see the ROM definition of the 100-B.

* ( NO DRIVER, NO DUMP YET ) MICRO CHS DUAL WINCHESTER DISK CONTROLLER (Micro CHS International, also sold by Suitable Solutions)
Replaces the RD51 controller. DISKPART, the partitioning program that came with it, works with both controllers.
Controls one or two hard disks: one 34 pin cable for both, one 20 pin cable for each. The auto-boot partition has to be on the first one.
The second one needs the MS-DOS driver XDRV.SYS, and WUTIL 3.1 or later also supports it.
The registers for the second drive are not documented, they would have to be found out from XDRV.SYS.
Sources: "Hard Disk Subsystems for the DEC Rainbow, Installation Guide" (Suitable Solutions, 1987/88),
 https://people.freebsd.org/~imp/HARD_DISK_SUBSYSTEM_for_the_DEC_Rainbow_88.pdf
 and WUTIL.MAN of WUTIL 3.2, https://github.com/bsdimp/rainbow100 (wutil/bin)

* Suitable Solutions TURBOW286: 12 Mhz, 68-pin, low power AMD N80L286-12 and WAYLAND/EDSUN EL286-88-10-B ( 80286 to 8088 Processor Signal Converter )
plus DC 7174 or DT 7174 (barely readable). Add-on card, replaces main 8088 cpu (via ribbon cable). Patched V5.03 BOOT ROM labeled 'TBSS1.3 - 3ED4'.

* NEC_V20 (requires modded BOOT ROM because of - at least 2 - hard coded timing loops):
100A:         100B/100+:                       100B+ ALTERNATE RECOMMENDATION (fixes RAM size auto-detection problems when V20 is in place.
Tested on a 30+ year old live machine. Your mileage may vary)

Location Data  Location Data                   Loc.|Data
....     ..    ....     ..  ------------------ 00C6 46 [ increases 'wait for Z80' from approx. 27,5 ms (old value 40) to 30,5 ms ]
....     ..    ....     ..  ------------------ 0303 00 [ disable CHECKSUM ]
043F     64    072F     64 <-----------------> 072F 73 [ increases minimum cycle time from 2600 (64) to 3000 ms (73) ]
067D     20    0B36     20 <-----------------> 0B36 20 [ USE A VALUE OF 20 FOR THE NEC - as in the initial patch! CHANGES CAUSE VFR-ERROR 10 ]
1FFE     2B    3FFE     1B  (BIOS CHECKSUM)
1FFF     70    3FFF     88  (BIOS CHECKSUM)

--------------------------------------------------------------
Meaning of Diagnostics LEDs (from PC100ESV1.PDF found, e.g.,
on ftp://ftp.update.uu.se/pub/rainbow/doc/rainbow-docs/

Internal Diagnostic Messages                               F
Msg Message                               Lights Display   A
No.                                       * = on o = off   T
..........................................- = on or off    A
..........................................1 2 3 4 5 6 7    L
--------------------------------------------------------------
.1  Main Board (Video)                    o * * o * o *   Yes
.2  Main Board* (unsolicited interrupt)   * * * * o * o   Yes
.3  Drive A or B (index)                  o o * o o * *
.4  Drive A or B (motor)                  * * o o o * *
.5  Drive A or B (seek)                   o * o o o * *
.6  Drive A or B (read)                   * o o o o * *
.7  Drive A or B (restore)                o * * o o * *
.8  Drive A or B (step)                   * o * o o * *
.9  System Load incomplete+ (System Load) o o o o o o o
10  Main Board (video, vfr)               * * * o * o *   Yes
11  System Load incomplete+ (Boot Load)   o o o o o o o
12  Drive A or B (not ready)              o o o o o * *
13  Keyboard                              * * o * o * o   Yes
14  Main Board (nvm data)                 * * * * o * *
15  (no msg. 15 in that table)
16  Interrupts off*                       * * * o o o o   Cond.
17  Main Board (video RAM)                * * * o * * o   Yes
18  Main Board (Z80 crc)                  * * * * o o *   Yes
19  Main Board RAM (0-64K)                - - - * * o *   Yes
20  Main Board (unsolicited int., Z80)    * * * o o o *   Yes
21  Drive Not Ready+                      o o o o o o o
22  Remove Card or Diskette               o * * o o o *
23  Non-System Diskette+                  o o o o o o o
24  new memory size = nnnK                o o o o o o o
25  Set Up Defaults stored                o o o o o o o
26  Main Board (RAM arbitration)          * * * o * o o   Yes
27  Main Board (RAM option)               - - - * * o o
28  RX50 controller board                 * * * o o * *
29  Main Board* (Z80 response)            * * * * o o o
30  Main Board (ROM crc, ROM 0)           * * * * * * *   Yes
31  Main Board (ROM crc, ROM 1)           * * * * * * o   Yes
-   Main Board (ROM crc, ROM 2)           * * * o * * *   Yes
33  Main Board (contention)               o o o o o * o   Yes
40  Main Board (printer port)             * o * * o * o
50  Main Board (keyboard port)            o o * * o * o   Yes
60  Main Board (comm port)                o * * * o * o
--------------------------------------------------------------
*   These errors can occur at any time because the circuits
are monitored constantly
+   These messages may occur during power-up if auto boot is
selected

PCB layout
==========

DEC-100 model B
= part no.70-19974-02 according to document EK-RB100-TM_001

PCB # 5416206 / 5016205-01C1:

7-6-5-4 |3-2-1
DIAGNOSTIC-LEDs |J3   | |J2     | |J1    |
|------|----8088|Z80-|--|VIDEO|-|PRINTER|-|SERIAL|----|
|  2 x 64 K             |/KBD.|                  !!!!!|
|  R  A  M              NEC D7201C            |P|!W90!|
|                                             |O|!!!!!|
|   [W6]    ROM 1       INTEL 8088            |W|     |
|           (23-020e5-00)                     |E|     |
|                                             |R|     |
| ...J5..   BOOT ROM 0      ...J4...          =J8     |
|           (23-022e5-00)                             |
| ...J6...                                            |
| [W5]                                                |
|                                                     |
|     INTEL 8251A   ZILOG Z 80A                       |
|                [W18]                                |
| A  4x                74 LS 244                      |
| M  S           [W15]                                |
| 9  -   DEC-DC011     74 LS 245                      |
| 1  R           [W14]                                |
| 2  A                  [W13]                         |
| 8  M   CHARGEN.-                                    |
|        ROM (4K)            ...J7...  | ...J9 = RX50 |
|                                                     |
|-------------PCB# 5416206 / 5016205-01C1-------------|

CONNECTORS ("J"):
    ...J5... ...J4... both: RD51 controller (hard disk)
    ...J5... ...J4... both: EXTENDED COMM. controller

    ...J6... is the MEMORY OPTION connector (52 pin)
    ...J7... is the GRAPHICS OPTION connector (40 pin)
    ...J9... RX50 FLOPPY CONTROLLER (40 pin; REQUIRED)

JUMPERS (labeled "W"):
  W5 + W6 are out when 16K x 8 EPROMS are used
/ W5 + W6 installed => 32 K x 8 EPROMs (pin 27 = A14)

W13, W14, W15, W18 = for manufacturing tests.
=> W13 - W15 affect diagnostic read register (port $0a)
=> W18 pulls DSR to ground and affects 8251A - port $11 (bit 7)

!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!
!! DO NOT SHORT JUMPER / CONNECTOR [W90] ON LIVE HARDWARE  !!
!!                                                         !!
!! WARNING:  CIRCUIT DAMAGE could occur if this jumper is  !!
!! set by end users.        See PDF document AA-V523A-TV.  !!
!!                                                         !!
!! W90 connects to pin 2 (Voltage Bias on PWR connector J8)!!
!! and is designed FOR ===> FACTORY TESTS OF THE PSU <===  !!
!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!

WIRE CONNECTORS - SEEN ON SCHEMATICS - NOT PRESENT ON DEC-100 B (-A only?):
W16 pulls J2 printer port pin 1 to GND when set (chassis to logical GND).
W17 pulls J1 serial  port pin 1 to GND when set (chassis to logical GND).
****************************************************************************/
#include "emu.h"

#include "cpu/i86/i86.h"
#include "cpu/z80/z80.h"
#include "rainbow_arb.h"
#include "vtvideo.h"

#include "machine/wd_fdc.h"
#include "formats/rx50_dsk.h"
#include "imagedev/floppy.h"

#include "imagedev/harddriv.h"

#include "machine/z80sio.h"
#include "bus/rainbow100/bundle.h"
#include "bus/rainbow100/clock.h"
#include "bus/rainbow100/graphics.h"
#include "bus/rainbow100/memopt.h"
#include "bus/rs232/rs232.h"
#include "machine/clock.h"
#include "machine/com8116.h"
#include "bus/rs232/hlemouse.h"

#include "machine/i8251.h"
#include "lk201.h"
#include "machine/nvram.h"
#include "machine/ripple_counter.h"
#include "machine/timer.h"
#include "machine/ram.h"

#include "emupal.h"
#include "screen.h"

#include "rainbow.lh" // BEZEL - LAYOUT with LEDs for diag 1-7, keyboard 8-11 and floppy 20-23


namespace {

class rainbow_base_state : public driver_device
{
public:
	rainbow_base_state(const machine_config &mconfig, device_type type, const char *tag) :
		driver_device(mconfig, type, tag),

		m_inp1(*this, "W13"),
		m_inp2(*this, "W14"),
		m_inp3(*this, "W15"),
		m_inp4(*this, "W18"),
		m_mono_type(*this, "MONO_MONITOR_TYPE"),
		m_inp10(*this, "J17"),
		m_monitor_config(*this, "MONITOR_CONFIGURATION"),

		m_crtc(*this, "vt100_video"),

		m_i8088(*this, "maincpu"),
		m_z80(*this, "subcpu"),
		m_ram(*this, "ram"),

		m_fdc(*this, "fd1793x"),
		m_floppies(*this, "fd1793x:%u", 0U),

		m_mpsc(*this, "mpsc"),
		m_dbrg(*this, "dbrg"),
		m_diag_clock(*this, "diag_clock"),
		m_comm_port(*this, "comm"),
		m_printer_port(*this, "printer"),

		m_kbd8251(*this, "kbdser"),
		m_lk201(*this, "lk201"),
		m_arbiter(*this, "arbiter"),

		m_p_ram(*this, "p_ram"),

		m_p_vol_ram(*this, "vol_ram"),
		m_p_nvram(*this, "nvram"),

		m_bundle(*this, "bundle"),
		m_clock(*this, "clock"),
		m_memopt(*this, "memopt"),
		m_graphics(*this, "graphics"),

		m_digits(*this, "digit%u", 0U),
		m_leds(*this, "led%u", 1U),
		m_driveleds(*this, "driveled%u", 0U)
	{
	}

	void rainbow_base(machine_config &config);

protected:
	virtual void machine_start() override ATTR_COLD;
	virtual void machine_reset() override ATTR_COLD;
	virtual void device_post_load() override ATTR_COLD;

	TIMER_CALLBACK_MEMBER(watchdog_tick);
	void update_watchdog();
	void dc012_w(offs_t offset, uint8_t data);
	TIMER_CALLBACK_MEMBER(head_load_tick);
	void hld_w(int state);
	void update_head_load();
	bool drive_ready() const;
	void update_drive_ready();
	void move_other_head();
	void update_motors();
	TIMER_CALLBACK_MEMBER(switch_off_tick);

	void rainbow8088_base_map(address_map &map) ATTR_COLD;
	void rainbow8088_base_io(address_map &map) ATTR_COLD;

	uint8_t ext_ram_r(offs_t offset);

	uint8_t read_video_ram_r(offs_t offset);
	void video_interrupt(int state);

	uint8_t diagnostic_r();
	void diagnostic_w(uint8_t data);

	uint8_t comm_control_r();
	void comm_control_w(uint8_t data);

	void i8088_bus_cycle(bool shared, bool screen_ram = false);
	void z80_bus_cycle(offs_t offset, bool m1);
	bool z80_sram(offs_t offset) const { return m_zflip ? ((offset & 0xf800) == 0x8000) : (offset < 0x800); }
	uint8_t share_z80_r(offs_t offset);
	uint8_t share_z80_data_r(offs_t offset);
	uint8_t share_z80_m1_r(offs_t offset);
	void share_z80_w(offs_t offset, uint8_t data);

	void bundle_irq(int state);
	void bundle_dmac_irq(int state);
	void bundle_activity(int state);


	uint8_t i8088_latch_r();
	void i8088_latch_w(uint8_t data);
	uint8_t z80_latch_r();
	void z80_latch_w(uint8_t data);

	void z80_diskdiag_read_w(uint8_t data);
	void z80_diskdiag_write_w(uint8_t data);

	uint8_t z80_generalstat_r();

	uint8_t z80_diskstatus_r();
	void z80_diskcontrol_w(uint8_t data);

	void kbd_tx(int state);
	void kbd_rxready_w(int state);
	void kbd_txready_w(int state);

	void mpsc_irq(int state);
	void comm_bitrate_w(uint8_t data);
	void printer_bitrate_w(uint8_t data);
	void bitrate_counter_w(uint8_t data);
	void diag_clock_w(int state);
	void update_diag_loopback();
	void update_test();
	void prt_rts_w(int state);
	void npu_ready_w(int state);

	void comm_txd_w(int state);
	void comm_rcv_w(int state);
	void prt_txd_w(int state);
	void prt_rcv_w(int state);
	void kbd_rcv_w(int state);
	void update_rxd();
	void update_txd();
	void dbrg_fr_w(int state);
	void dbrg_ft_w(int state);

	uint32_t screen_update_rainbow(screen_device &screen, bitmap_ind16 &bitmap, const rectangle &cliprect);
	IRQ_CALLBACK_MEMBER(irq_callback);
	IRQ_CALLBACK_MEMBER(z80_acknowledge_irq);

	TIMER_DEVICE_CALLBACK_MEMBER(motor_tick);

	static void floppy_formats(format_registration &fr);

	void graphics_irq(int state);

	void rainbowz80_io(address_map &map) ATTR_COLD;
	void rainbowz80_mem(address_map &map) ATTR_COLD;
	void rainbowz80_opcodes(address_map &map) ATTR_COLD;
	enum
	{   // LOWEST PRIORITY
		// Mnemonic - - - - - -  TYPE  ADDRESS - Source
		//                      [1][0]  [1][0] <= Depends on DTR(L) output of keyboard PUSART (on Rainbow-100 B)
		IRQ_8088_MAILBOX = 0, // 27/A7  9C/29C  - [built-in] Interrupt from Z80A
		IRQ_8088_KBD,         // 26/A6  98/298  - [built-in] KEYBOARD Interrupt - 8251A
		IRQ_BDL_INTR_L,       // 25/A5  94/294  - [ext. BUNDLE OPTION] Hard disk or Extended communication IRQ (no DMA)
		IRQ_COMM_PTR_INTR_L,  // 24/A4  90/290  - [built-in 7201] Communication/Printer interrupt
		IRQ_DMAC_INTR_L,      // 23/A3  8C/28C  - [ext. COMM.BOARD only] - external DMA Controller (8237) interrupt
		IRQ_GRF_INTR_L,       // 22/A2  88/288  - [ext. COLOR GRAPHICS]
		IRQ_BDL_INTR_1L,      // 21/A1  84/284  - [ext. COMM.BOARD only]
		IRQ_8088_VBL,         // 20/A0  80/280  - [built-in DC012] - VERT INTR L (= schematics)
		IRQ_8088_NMI          // 02/02  08/08   - [external MEMORY EXTENSION] - PARITY ERROR L
	};  // HIGHEST PRIORITY

	static constexpr int INVALID_DRIVE = 255;

	required_ioport m_inp1;
	required_ioport m_inp2;
	required_ioport m_inp3;
	required_ioport m_inp4;
	required_ioport m_mono_type;
	required_ioport m_inp10;
	required_ioport m_monitor_config;
	required_device<rainbow_video_device> m_crtc;
	required_device<i8088_cpu_device> m_i8088;
	required_device<cpu_device> m_z80;
	required_device<ram_device> m_ram;

	required_device<fd1793_device> m_fdc;
	required_device_array<floppy_connector, 4> m_floppies;

	required_device<upd7201_device> m_mpsc;
	required_device<com8116_003_device> m_dbrg;
	required_device<clock_device> m_diag_clock;
	required_device<rs232_port_device> m_comm_port;
	required_device<rs232_port_device> m_printer_port;

	required_device<i8251_device> m_kbd8251;
	required_device<lk201_device> m_lk201;
	required_device<rainbow_arbiter_device> m_arbiter;
	required_shared_ptr<uint8_t> m_p_ram;
	required_shared_ptr<uint8_t> m_p_vol_ram;
	required_shared_ptr<uint8_t> m_p_nvram;

	required_device<rainbow_bundle_slot_device> m_bundle;
	required_device<rainbow_clock_slot_device> m_clock;
	required_device<rainbow_memopt_slot_device> m_memopt;
	required_device<rainbow_graphics_slot_device> m_graphics;

	output_finder<2> m_digits;
	output_finder<7> m_leds;
	output_finder<4> m_driveleds;

	void raise_8088_irq(int ref);
	void lower_8088_irq(int ref);

	void update_mpsc_irq();
	int m_mpsc_irq;
	int m_prt_rts;
	int m_npu_ready;

	// inputs of the port loopback multiplexers
	uint8_t m_comm_txd = 1, m_comm_rcv = 1;
	uint8_t m_prt_txd = 1, m_prt_rcv = 1;
	uint8_t m_kbd_txd = 1, m_kbd_rcv = 1;
	void update_8088_irqs();

	bool m_onboard_video_selected;   // (internal switch, on board video to mono out)
	bool m_screen_blank;

	int m_int88;
	int m_intz80;

	bool m_zflip;                   // Z80 alternate memory map with A15 inverted
	bool m_z80_halted;
	int  m_z80_diskcontrol;         // retains values needed for status register

	uint8_t m_printer_bitrate;

	bool m_kbd_tx_ready, m_kbd_rx_ready;

	uint8_t m_diagnostic;

	uint8_t m_z80_private[0x800];     // Z80 private 2K
	uint32_t m_shared_size = 0x10000; // main memory that the 8088 gets from the arbiter
	uint8_t m_z80_mailbox, m_8088_mailbox;

	void update_kbd_irq();

	int m_present_drive;
	floppy_image_device *m_floppy;

	uint8_t m_irq_high;
	uint8_t m_i8088_int_vector;
	uint32_t m_irq_mask;

	emu_timer   *m_watchdog_timer;
	bool m_watchdog_enabled;
	bool m_watchdog_running;
	bool m_vert_int;
	emu_timer   *m_switch_off_timer;
	emu_timer   *m_head_load_timer;
	bool m_head_load;
	bool m_hld;

	static constexpr uint8_t VECTORS[9] = { 0x27, 0x26, 0x25, 0x24, 0x23, 0x22, 0x21, 0x20, 0x02 };

	static constexpr int COMM_RATES[16] = { 50,75,110,134,150,200,300,600,1200,1800,2000,2400,3600,4800,9600,19200 };
};

class rainbow_modela_state : public rainbow_base_state
{
public:
	rainbow_modela_state(const machine_config &mconfig, device_type type, const char *tag) :
		rainbow_base_state(mconfig, type, tag)
	{
	}

	void rainbow_modela(machine_config &config);

private:
	virtual void machine_start() override ATTR_COLD;
	virtual void machine_reset() override ATTR_COLD;

	void rainbow8088_map(address_map &map) ATTR_COLD;
	void rainbow8088_io(address_map &map) ATTR_COLD;

	uint8_t ext_ram_r(offs_t offset);
	void ext_ram_w(offs_t offset, uint8_t data);
	uint8_t vol_ram_r(offs_t offset);
	void vol_ram_w(offs_t offset, uint8_t data);

	uint32_t m_ram_size = 0; // reachable by the 8088
	void irq_hi_w(int state);
	uint8_t system_parameter_r();
};

class rainbow_modelb_state : public rainbow_base_state
{
public:
	rainbow_modelb_state(const machine_config &mconfig, device_type type, const char *tag) :
		rainbow_base_state(mconfig, type, tag)
	{
	}

	void rainbow_modelb(machine_config &config);

private:
	virtual void machine_start() override ATTR_COLD;
	virtual void machine_reset() override ATTR_COLD;

	void rainbow8088_map(address_map &map) ATTR_COLD;
	void rainbow8088_io(address_map &map) ATTR_COLD;

	void ext_ram_w(offs_t offset, uint8_t data);
	uint8_t rom_r(offs_t offset);
	void irq_hi_w(int state);
	uint8_t system_parameter_r();
};

void rainbow_base_state::floppy_formats(format_registration &fr)
{
	// this order is important as there is a DS 40track 400KB pc format that is the same size as the SS 80track rx50 format
	fr.add(FLOPPY_RX50IMG_FORMAT);
	fr.add_pc_formats();
}

// bit rate and format of the printer port after the Set-Up defaults have been loaded
static DEVICE_INPUT_DEFAULTS_START(printer)
	DEVICE_INPUT_DEFAULTS("RS232_RXBAUD", 0xff, RS232_BAUD_4800)
	DEVICE_INPUT_DEFAULTS("RS232_DATABITS", 0xff, RS232_DATABITS_8)
	DEVICE_INPUT_DEFAULTS("RS232_PARITY", 0xff, RS232_PARITY_NONE)
	DEVICE_INPUT_DEFAULTS("RS232_STOPBITS", 0xff, RS232_STOPBITS_1)
DEVICE_INPUT_DEFAULTS_END

static void rainbow_floppies(device_slot_interface &device)
{
	device.option_add("525qd", FLOPPY_525_QD); // QD means 80 tracks with DD data rate (single or double sided).
	device.option_add("525dd", FLOPPY_525_DD); // mimic a 5.25" PC (40 track) drive. Requires IDrive5.SYS.
	device.option_add("35dd", FLOPPY_35_DD); // mimic 3.5" PC drive (720K, double density). Use Impdrv3.SYS.
	device.option_add("525ssdd", FLOPPY_525_SSDD); // to read a single sided, (160K) PC-DOS 1 disk with MediaMaster
}

void rainbow_base_state::machine_start()
{
	m_watchdog_timer = timer_alloc(FUNC(rainbow_base_state::watchdog_tick), this);
	m_watchdog_enabled = m_watchdog_running = m_vert_int = false;
	save_item(NAME(m_watchdog_enabled));
	save_item(NAME(m_watchdog_running));
	save_item(NAME(m_vert_int));

	m_switch_off_timer = timer_alloc(FUNC(rainbow_base_state::switch_off_tick), this);
	m_switch_off_timer->adjust(attotime::from_msec(10));

	m_head_load_timer = timer_alloc(FUNC(rainbow_base_state::head_load_tick), this);
	m_floppy = nullptr;
	m_present_drive = INVALID_DRIVE;
	m_z80_diskcontrol = 0;

	// MS-DOS reads PC diskettes with 40 tracks in the RX50. It steps twice from track to track.
	for (floppy_connector *const connector : m_floppies)
	{
		floppy_image_device *const floppy = connector->get_device();
		if (floppy && (floppy->type() == FLOPPY_525_QD))
			floppy->set_48tpi_media_support(true);
	}

	m_head_load = false;
	m_hld = false;
	save_item(NAME(m_head_load));
	save_item(NAME(m_hld));

	m_screen_blank = false;
	m_onboard_video_selected = true;

	auto *printer_port = subdevice<rs232_port_device>("printer");
	printer_port->write_dtr(0);
	printer_port->write_rts(0);

	m_prt_rts = 1;
	m_npu_ready = 1;
	save_item(NAME(m_prt_rts));
	save_item(NAME(m_npu_ready));
	save_item(NAME(m_comm_txd));
	save_item(NAME(m_comm_rcv));
	save_item(NAME(m_prt_txd));
	save_item(NAME(m_prt_rcv));
	save_item(NAME(m_kbd_txd));
	save_item(NAME(m_kbd_rcv));
	save_item(NAME(m_z80_private));
	save_item(NAME(m_z80_mailbox));
	save_item(NAME(m_8088_mailbox));
	save_item(NAME(m_zflip));
	save_item(NAME(m_printer_bitrate));
	save_item(NAME(m_kbd_tx_ready));
	save_item(NAME(m_kbd_rx_ready));
	save_item(NAME(m_irq_high));
	save_item(NAME(m_irq_mask));
	save_item(NAME(m_i8088_int_vector));
	save_item(NAME(m_mpsc_irq));
	save_item(NAME(m_onboard_video_selected));
	save_item(NAME(m_screen_blank));
	save_item(NAME(m_int88));
	save_item(NAME(m_intz80));
	save_item(NAME(m_z80_halted));
	save_item(NAME(m_z80_diskcontrol));
	save_item(NAME(m_diagnostic));
	save_item(NAME(m_present_drive));

	// every bus cycle of the 8088 goes through the arbiter
	address_space &program = m_i8088->space(AS_PROGRAM);
	address_space &io = m_i8088->space(AS_IO);
	offs_t const shared_end = m_shared_size - 1;
	program.install_readwrite_tap(0, shared_end, "arbiter_shared",
			[this] (offs_t offset, u8 &data, u8 mem_mask) { i8088_bus_cycle(true); },
			[this] (offs_t offset, u8 &data, u8 mem_mask) { i8088_bus_cycle(true); });
	program.install_readwrite_tap(m_shared_size, 0xfffff, "arbiter",
			[this] (offs_t offset, u8 &data, u8 mem_mask) { i8088_bus_cycle(false, (offset & 0xfe000) == 0xee000); },
			[this] (offs_t offset, u8 &data, u8 mem_mask) { i8088_bus_cycle(false, (offset & 0xfe000) == 0xee000); });
	io.install_readwrite_tap(0, 0x1ff, "arbiter_io",
			[this] (offs_t offset, u8 &data, u8 mem_mask) { i8088_bus_cycle(false); },
			[this] (offs_t offset, u8 &data, u8 mem_mask) { i8088_bus_cycle(false); });
}

void rainbow_base_state::device_post_load()
{
	driver_device::device_post_load();

	// the floppy controller does not save which drive is connected to it
	m_floppy = (m_present_drive != INVALID_DRIVE) ? m_floppies[m_present_drive]->get_device() : nullptr;
	m_fdc->set_floppy(m_floppy);
}


void rainbow_base_state::rainbow8088_base_map(address_map &map)
{
	map.unmap_value_high();

	// There is a 2212 (256 x 4 bit) NVRAM from 0xed000 to 0xed0ff (*)
	// shadowed at $ec000 - $ecfff and from $ed100 - $edfff.

	// (*) ED000 - ED0FF is the area the DEC-100-B BIOS accesses and checks

	//  - Specs say that the CPU has direct access to volatile RAM only.
	//    So NVRAM is hidden and loads & saves are triggered within the
	//    'diagnostic_w' handler (similar to real hardware).

	//  - Address bits 8-12 are ignored (-> mirror()).
	map(0xed000, 0xed0ff).ram().share("vol_ram"); //.mirror(0x1f00);
	map(0xed100, 0xed1ff).ram().share("nvram");

	map(0xee000, 0xeffff).ram().share("p_ram");
	map(0xf0000, 0xfffff).rom();
}

void rainbow_modela_state::rainbow8088_map(address_map &map)
{
	rainbow8088_base_map(map);
	map(0x00000, 0xcffff).rw(FUNC(rainbow_modela_state::ext_ram_r), FUNC(rainbow_modela_state::ext_ram_w));
}

// DEC-100-B probes until a 'flaky' area is found (BOOT ROM around F400:0E04).
// It is no longer possible to key in the RAM size from within the 100-B BIOS.
void rainbow_modelb_state::rainbow8088_map(address_map &map)
{
	rainbow8088_base_map(map);
	map(0x00000, 0xdffff).rw(FUNC(rainbow_modelb_state::ext_ram_r), FUNC(rainbow_modelb_state::ext_ram_w));
}

void rainbow_base_state::rainbow8088_base_io(address_map &map)
{
	map.unmap_value_high();
	map.global_mask(0x1ff);
	map(0x00, 0x00).rw(FUNC(rainbow_base_state::i8088_latch_r), FUNC(rainbow_base_state::i8088_latch_w));
	map(0x02, 0x02).rw(FUNC(rainbow_base_state::comm_control_r), FUNC(rainbow_base_state::comm_control_w)); // Communication status / control register (8088)
	map(0x04, 0x04).w(m_crtc, FUNC(rainbow_video_device::dc011_w));

	map(0x06, 0x06).w(FUNC(rainbow_base_state::comm_bitrate_w));

	map(0x0a, 0x0a).rw(FUNC(rainbow_base_state::diagnostic_r), FUNC(rainbow_base_state::diagnostic_w));
	map(0x0c, 0x0c).select(0x100).w(FUNC(rainbow_base_state::dc012_w));

	map(0x0e, 0x0e).w(FUNC(rainbow_base_state::printer_bitrate_w));

	map(0x10, 0x11).rw(m_kbd8251, FUNC(i8251_device::read), FUNC(i8251_device::write));
	map(0x40, 0x43).rw(m_mpsc, FUNC(upd7201_device::cd_ba_r), FUNC(upd7201_device::cd_ba_w));

	// ===========================================================
	// There are 4 select lines for Option Select 1 to 4
	// Option Select ------------------- Bundle Option Present
	// 1 2 3 4:                          BDL PRES (L):
	// X X o o Communications Option---- X
	// o X o o RD51 hard disk controller X --------- (X = SELECT)
	// ===========================================================
	// 0x20 -> 0x2f ***** EXTENDED COMM. OPTION / Option Select 1.
	// See boot rom @1EA6: 0x27 (<- RESET EXTENDED COMM OPTION  )
	// 0x20 -> 0x21 ***** CORVUS FLAT CABLE INTERFACE / Option Select 1.

	map(0x20, 0x2f).mirror(0x100).rw(m_bundle, FUNC(rainbow_bundle_slot_device::sel1_r), FUNC(rainbow_bundle_slot_device::sel1_w));

	// ===========================================================
	// 0x30 -> 0x3f ***** Option Select 3
	// ===========================================================
	// 0x40  COMMUNICATIONS DATA REGISTER (MPSC)
	// 0x41  PRINTER DATA REGISTER (MPSC)
	// 0x42  COMMUNICATIONS CONTROL / STATUS REGISTER (MPSC)
	// 0x43  PRINTER CONTROL / STATUS REGISTER (MPSC)
	// ===========================================================
	// 0x50 - 0x57 ***** COLOR GRAPHICS OPTION:

	// * Color graphics option (NEC upd7220 GDC plus external hw.). See Programmer's Reference AA-AE36A-TV.
	// Either 384 x 240 x 16 or 800 x 240 x 4 colors (out of 4096). 8 x 64 K video RAM.
	// (Write Buffer, Pattern Register/Multiplier, ALU/PS, Color Map, readback and offset/scroll hardware):
	map(0x50, 0x57).rw(m_graphics, FUNC(rainbow_graphics_slot_device::read), FUNC(rainbow_graphics_slot_device::write));

	// ===========================================================
	// 0x60 -> 0x6f ***** EXTENDED COMM. OPTION / Option Select 2.
	// ===========================================================
	// 0x60 -> 0x6f ***** RD51 HD. CONTROLLER   / Option Select 2.
	map(0x60, 0x6f).mirror(0x100).rw(m_bundle, FUNC(rainbow_bundle_slot_device::sel2_r), FUNC(rainbow_bundle_slot_device::sel2_w));
	// ===========================================================
	// 0x70 -> 0x7f ***** Option Select 4 (Univation hard disk)
	map(0x70, 0x7f).mirror(0x100).rw(m_memopt, FUNC(rainbow_memopt_slot_device::sel4_r), FUNC(rainbow_memopt_slot_device::sel4_w));
	// ===========================================================
}

void rainbow_modela_state::rainbow8088_io(address_map &map)
{
	rainbow_base_state::rainbow8088_base_io(map);
	map(0x08, 0x08).r(FUNC(rainbow_modela_state::system_parameter_r));
}

void rainbow_modelb_state::rainbow8088_io(address_map &map)
{
	rainbow_base_state::rainbow8088_base_io(map);
	map(0x08, 0x08).r(FUNC(rainbow_modelb_state::system_parameter_r));
}

void rainbow_base_state::rainbowz80_mem(address_map &map)
{
	map.unmap_value_high();
	map(0x0000, 0xffff).rw(FUNC(rainbow_base_state::share_z80_data_r), FUNC(rainbow_base_state::share_z80_w));
}

void rainbow_base_state::rainbowz80_opcodes(address_map &map)
{
	map(0x0000, 0xffff).r(FUNC(rainbow_base_state::share_z80_m1_r));
}

void rainbow_base_state::rainbowz80_io(address_map &map)
{
	map.unmap_value_high();
	map.global_mask(0xff);
	map(0x00, 0x00).rw(FUNC(rainbow_base_state::z80_latch_r), FUNC(rainbow_base_state::z80_latch_w));
	map(0x20, 0x20).rw(FUNC(rainbow_base_state::z80_generalstat_r), FUNC(rainbow_base_state::z80_diskdiag_read_w)); // read to port 0x20 used by MS-DOS 2.x diskette loader.
	map(0x21, 0x21).rw(FUNC(rainbow_base_state::z80_generalstat_r), FUNC(rainbow_base_state::z80_diskdiag_write_w));
	map(0x40, 0x40).rw(FUNC(rainbow_base_state::z80_diskstatus_r), FUNC(rainbow_base_state::z80_diskcontrol_w));
	map(0x60, 0x63).rw(m_fdc, FUNC(fd1793_device::read), FUNC(fd1793_device::write));

	// Z80 I/O shadow area > $80
	map(0x80, 0x80).rw(FUNC(rainbow_base_state::z80_latch_r), FUNC(rainbow_base_state::z80_latch_w));
	map(0xA0, 0xA0).rw(FUNC(rainbow_base_state::z80_generalstat_r), FUNC(rainbow_base_state::z80_diskdiag_read_w)); // read to port 0x20 used by MS-DOS 2.x diskette loader.
	map(0xA1, 0xA1).rw(FUNC(rainbow_base_state::z80_generalstat_r), FUNC(rainbow_base_state::z80_diskdiag_write_w));
	map(0xC0, 0xC0).rw(FUNC(rainbow_base_state::z80_diskstatus_r), FUNC(rainbow_base_state::z80_diskcontrol_w));
	map(0xE0, 0xE3).rw(m_fdc, FUNC(fd1793_device::read), FUNC(fd1793_device::write));
}

/* Input ports */

/* DIP switches */
static INPUT_PORTS_START(rainbow100b_in)

	PORT_START("MONO_MONITOR_TYPE")
	PORT_DIPNAME(0x03, 0x03, "MONO MONITOR TYPE")
	PORT_DIPSETTING(0x01, "WHITE (VR201-A)")
	PORT_DIPSETTING(0x02, "GREEN (VR201-B)")
	PORT_DIPSETTING(0x03, "AMBER (VR201-C)")

	// FLOPPY, BUNDLE, GRAPHICS affect 'system_parameter_r':

	// W13 - W18 are used for factory tests and affect the boot process -
	PORT_START("W13")
	PORT_DIPNAME(0x02, 0x02, "W13 (FACTORY TEST A, LEAVE OFF)") PORT_TOGGLE
	PORT_DIPSETTING(0x02, DEF_STR(Off))
	PORT_DIPSETTING(0x00, DEF_STR(On))

	PORT_START("W14")
	PORT_DIPNAME(0x04, 0x04, "W14 (FACTORY TEST B, LEAVE OFF)") PORT_TOGGLE
	PORT_DIPSETTING(0x04, DEF_STR(Off))
	PORT_DIPSETTING(0x00, DEF_STR(On))
	PORT_START("W15")
	PORT_DIPNAME(0x08, 0x08, "W15 (FACTORY TEST C, LEAVE OFF)") PORT_TOGGLE
	PORT_DIPSETTING(0x08, DEF_STR(Off))
	PORT_DIPSETTING(0x00, DEF_STR(On))

	PORT_START("W18") // DSR = 1 when switch is OFF - see i8251.c
	PORT_DIPNAME(0x01, 0x00, "W18 (FACTORY TEST D, LEAVE OFF) (8251A: DSR)") PORT_TOGGLE
	PORT_DIPSETTING(0x00, DEF_STR(Off))
	PORT_DIPSETTING(0x01, DEF_STR(On))
	PORT_WRITE_LINE_DEVICE_MEMBER("kbdser", FUNC(i8251_device::write_dsr))

	// J17 jumper on FDC controller board shifts drive select (experimental) -
	PORT_START("J17")
	PORT_DIPNAME(0x02, 0x00, "J17 DRIVE SELECT (A => C and B => D)") PORT_TOGGLE
	PORT_DIPSETTING(0x00, DEF_STR(Off))
	PORT_DIPSETTING(0x02, DEF_STR(On))

	PORT_START("MONITOR_CONFIGURATION") // GDC
	PORT_DIPNAME(0x0F, 0x04, "MONITOR CONFIGURATION")
	PORT_DIPSETTING(0x04, "AUTODETECT")
	PORT_DIPSETTING(0x01, "MONO ONLY / 4 to 16 monochrome shades (single VR-201)")
	PORT_DIPSETTING(0x02, "COLOR ONLY (single VR-241 with BCC-17 cable)")
	PORT_DIPSETTING(0x03, "DUAL MONITOR (SCREEN 1: TEXT;  SCREEN 2: R-G-B)")
INPUT_PORTS_END

void rainbow_base_state::machine_reset()
{
	m_watchdog_enabled = false;
	update_watchdog();

	// *********** FLOPPY DISK CONTROLLER [ NOT OPTIONAL ]
	m_present_drive = INVALID_DRIVE;
	m_fdc->reset();
	m_fdc->set_floppy(nullptr);
	m_fdc->dden_w(0);

	// *********** Z80

	m_z80->set_input_line(INPUT_LINE_HALT, ASSERT_LINE);
	m_z80_halted = true;

	m_zflip = true; // ZRESET high on startup
	m_diagnostic = 0;   // DIAGNOSTIC_R/W registers (shouldn't it be 1?)

	m_intz80 = false;
	m_int88 = false;
	m_i8088_int_vector = 0;

	// *********** SERIAL COMM. (7201)
	m_mpsc->reset();
	m_mpsc_irq = 0;
	update_diag_loopback();
	m_printer_bitrate = 0;

	// *********** KEYBOARD + IRQ
	m_kbd_tx_ready = m_kbd_rx_ready = false;
	m_kbd8251->write_cts(0);

	m_irq_high = 0;
	m_irq_mask = 0;

	// The video timing already runs while the power supply holds the reset, so a vertical interrupt
	// is pending at the start.  The firmware measures the time until the MHFU detection fires.
	video_interrupt(ASSERT_LINE);

	// RESET RED LEDs
	m_leds[0] = 1;
	m_leds[1] = 1;
	m_leds[2] = 1;
	m_leds[3] = 1;
	m_leds[4] = 1;
	m_leds[5] = 1;
	m_leds[6] = 1;

	// GREEN KEYBOARD LEDs (see dec/lk201.cpp)
}

void rainbow_modela_state::machine_reset()
{
	rainbow_base_state::machine_reset();
	logerror("*** RAINBOW A MODEL ASSUMED (64 - 832 K RAM).\n");
}

void rainbow_modelb_state::machine_reset()
{
	rainbow_base_state::machine_reset();
	logerror("*** RAINBOW B MODEL ASSUMED (128 - 896 K RAM)\n");
}

// MHFU ("massive hardware failure") detection: two 74LS393 (E74, E83) count the RAM refresh cycles
// while a vertical interrupt is pending.  After 8192 of them (109 ms) the 8088, and nothing else,
// is held in reset for as long again.  The firmware tests this at power-up.
void rainbow_base_state::update_watchdog()
{
	bool const run = m_watchdog_enabled && m_vert_int;
	if (run == m_watchdog_running)
		return;

	m_watchdog_running = run;
	if (run)
	{
		// a refresh cycle every 64 clocks
		m_watchdog_timer->adjust(m_i8088->clocks_to_attotime(8192 * 64), 1);
	}
	else
	{
		m_watchdog_timer->adjust(attotime::never);
		m_i8088->set_input_line(INPUT_LINE_RESET, CLEAR_LINE);
	}
}

TIMER_CALLBACK_MEMBER(rainbow_base_state::watchdog_tick)
{
	if (param)
		logerror("MHFU: vertical interrupt not acknowledged, 8088 reset\n");
	m_i8088->set_input_line(INPUT_LINE_RESET, param ? ASSERT_LINE : CLEAR_LINE);
	m_watchdog_timer->adjust(m_i8088->clocks_to_attotime(8192 * 64), !param);
}

// address bit 8 disables the MHFU detection
void rainbow_base_state::dc012_w(offs_t offset, uint8_t data)
{
	m_watchdog_enabled = !BIT(offset, 8);
	m_crtc->dc012_w(offset, data);
	update_watchdog();
}

TIMER_CALLBACK_MEMBER(rainbow_base_state::switch_off_tick)
{
	m_driveleds[0] = 0; // DRIVE 0 (A)
	m_driveleds[1] = 0; // DRIVE 1 (B)
	m_driveleds[2] = 0; // DRIVE 2 (C)
	m_driveleds[3] = 0; // DRIVE 3 (D)

	m_leds[0] = 1;  // 1 = OFF (One of the CPU LEDs as drive LED for DEC hard disk)
}

uint32_t rainbow_base_state::screen_update_rainbow(screen_device &screen, bitmap_ind16 &bitmap, const rectangle &cliprect)
{
	uint8_t const monitor = m_graphics->monitor();

	int palette_selected;
	if (m_onboard_video_selected && (monitor == rainbow_graphics_slot_device::MONITOR_COLOR))
		 palette_selected = 2; // Color monitor; green text
	else
		 palette_selected = m_mono_type->read();

	m_crtc->palette_select(palette_selected);
	m_crtc->video_update(bitmap, cliprect);

	if (m_screen_blank || ((!m_onboard_video_selected) && (m_monitor_config->read() != rainbow_graphics_slot_device::MONITOR_DUAL))) // dual monitor: never blank all
		m_crtc->video_blanking(bitmap, cliprect);
	else
		m_crtc->video_update(bitmap, cliprect);
	return 0;
}

// Interrupt handling and arbitration.  See 3.1.3.8 OF PC-100 spec.
void rainbow_base_state::update_8088_irqs()
{
	if (m_irq_mask != 0)
	{
		for (int i = IRQ_8088_VBL; i >= 0; i--)
		{
			if (m_irq_mask & (1 << i))
			{
				m_i8088_int_vector = VECTORS[i] | m_irq_high;
				m_i8088->set_input_line(INPUT_LINE_INT0, ASSERT_LINE);
				break;
			}
		}
	}
	else
	{
		m_i8088->set_input_line(INPUT_LINE_INT0, CLEAR_LINE);
	}
}


void rainbow_base_state::raise_8088_irq(int ref)
{
	m_irq_mask |= (1 << ref);
	update_8088_irqs();
}

void rainbow_base_state::lower_8088_irq(int ref)
{
	m_irq_mask &= ~(1 << ref);
	update_8088_irqs();
}

// IRQ service for 7201 (commm / printer)
void rainbow_base_state::update_mpsc_irq()
{
	if (m_mpsc_irq == 0)
		lower_8088_irq(IRQ_COMM_PTR_INTR_L);
	else
		raise_8088_irq(IRQ_COMM_PTR_INTR_L);
}

void rainbow_base_state::mpsc_irq(int state)
{
	m_mpsc_irq = state;
	update_mpsc_irq();

	update_test();
}

// The diagnostics poll the interrupt output of the 7201 with WAIT to keep up with 500 kbit/s.
void rainbow_base_state::update_test()
{
	// The serial video output of the DC012 is not connected to the receiver. The video test (which does not
	// use the transmitter) would wait for it forever, so do not hold it up.
	bool const wait = !m_prt_rts && !m_mpsc_irq;

	// The 8087 card has its own copy of the loopback bit to select the source of TEST (READY without the card).
	bool const ready = BIT(m_diagnostic, 4) ? !wait : m_npu_ready;
	m_i8088->set_input_line(INPUT_LINE_TEST, ready ? 1 : 0);
}

void rainbow_base_state::npu_ready_w(int state)
{
	m_npu_ready = state;
	update_test();
}

void rainbow_base_state::prt_rts_w(int state)
{
	m_prt_rts = state;
	update_test();
}

// Diagnostic loopback (VIDTEST): the printer channel of the 7201 runs at 500 kHz, and its transmitted
// data goes to the data separator of the floppy controller in place of the data from the drive.
void rainbow_base_state::update_diag_loopback()
{
	bool const loopback = BIT(m_diagnostic, 4);
	update_test();
	m_fdc->set_raw_read_external(loopback);
	m_diag_clock->set_clock_scale(loopback ? 1.0 : 0.0);
}

void rainbow_base_state::diag_clock_w(int state)
{
	if (BIT(m_diagnostic, 4))
	{
		m_mpsc->rxcb_w(state);
		m_mpsc->txcb_w(state);
	}
}

// PORT 0x06 : Communication bit rates (see page 21 of PC 100 SPEC)
void rainbow_base_state::comm_bitrate_w(uint8_t data)
{
	m_dbrg->str_w(data & 0x0f);  // PDF is wrong, low nibble is RECEIVE clock (verified in SETUP).
	logerror("\n(COMM.) receive bitrate = %d ($%02x)\n", COMM_RATES[data & 0x0f] , data & 0x0f);

	m_dbrg->stt_w( ((data & 0xf0) >> 4) );
	logerror("(COMM.) transmit bitrate = %d ($%02x)\n", COMM_RATES[((data & 0xf0) >> 4)] ,(data & 0xf0) >> 4);
}

// PORT 0x0e : Printer bit rates
void rainbow_base_state::printer_bitrate_w(uint8_t data)
{
	m_printer_bitrate = data & 7;
	// bits 0 - 2 = 0: nominally 75 bps, actually 75.35 bps
	// bits 0 - 2 = 1: nominally 150 bps, actually 150.7 bps
	// bits 0 - 2 = 2: nominally 300 bps, actually 301.4 bps
	// bits 0 - 2 = 3: nominally 600 bps, actually 602.8 bps
	// bits 0 - 2 = 4: nominally 1200 bps, actually 1205.6 bps
	// bits 0 - 2 = 5: nominally 2400 bps, actually 2411.2 bps
	// bits 0 - 2 = 6: nominally 4800 bps, actually 4822.4 bps (keyboard is tied to this rate)
	// bits 0 - 2 = 7: nominally 9600 bps, actually 9644.8 bps
	// TX and RX rate cannot be programmed independently.
	logerror("\n(PRINTER) receive = transmit bitrate: %d ($%02x)", 9600 / ( 1 << (7 - (data & 7))) , data & 7);

	// "bit 3 controls the communications port clock (RxC,TxC). External clock when 1, internal when 0"
	logerror(" - CLOCK (0 = internal): %02x", data & 8);
}

void rainbow_base_state::dbrg_fr_w(int state)
{
	m_mpsc->rxca_w(state);
}

void rainbow_base_state::dbrg_ft_w(int state)
{
	m_mpsc->txca_w(state);
}

// Port loopback (bit 5 of the diagnostic register): COMM is connected to itself, the printer and
// keyboard ports are crossed, so that a wrong bit rate of one is noticed by the other.
void rainbow_base_state::update_rxd()
{
	bool const loopback = BIT(m_diagnostic, 5);
	m_mpsc->rxa_w(loopback ? m_comm_txd : m_comm_rcv);
	m_mpsc->rxb_w(loopback ? m_kbd_txd : m_prt_rcv);
	m_kbd8251->write_rxd(loopback ? m_prt_txd : m_kbd_rcv);
}

// The test data does not leave the machine, the outputs are idle during the loopback (E34, E86, E90)
void rainbow_base_state::update_txd()
{
	bool const loopback = BIT(m_diagnostic, 5);
	m_comm_port->write_txd(loopback || m_comm_txd);
	m_printer_port->write_txd(loopback || m_prt_txd);
	m_lk201->rx_w(loopback || m_kbd_txd);
}

void rainbow_base_state::comm_txd_w(int state)
{
	m_comm_txd = state;
	update_txd();
	if (BIT(m_diagnostic, 5))
		update_rxd();
}

void rainbow_base_state::comm_rcv_w(int state)
{
	m_comm_rcv = state;
	if (!BIT(m_diagnostic, 5))
		update_rxd();
}

void rainbow_base_state::prt_txd_w(int state)
{
	m_prt_txd = state;
	update_txd();
	m_fdc->raw_read_w(state);
	if (BIT(m_diagnostic, 5))
		update_rxd();
}

void rainbow_base_state::prt_rcv_w(int state)
{
	m_prt_rcv = state;
	if (!BIT(m_diagnostic, 5))
		update_rxd();
}

void rainbow_base_state::kbd_rcv_w(int state)
{
	m_kbd_rcv = state;
	if (!BIT(m_diagnostic, 5))
		update_rxd();
}

void rainbow_base_state::bitrate_counter_w(uint8_t data)
{
	bool prt_rxtxc = BIT(data, 7 - m_printer_bitrate);
	bool kbd_rxtxc = BIT(data, 1);

	if (!BIT(m_diagnostic, 4))
	{
		m_mpsc->rxcb_w(prt_rxtxc);
		m_mpsc->txcb_w(prt_rxtxc);
	}

	m_kbd8251->write_rxc(kbd_rxtxc);
	m_kbd8251->write_txc(kbd_rxtxc);
}

// Only Z80 * private SRAM * is wait state free
// (= fast enough to allow proper I/O to the floppy)

// Shared memory is contended by refresh, concurrent
//    8088 accesses and arbitration logic (DMA).
uint8_t rainbow_base_state::share_z80_m1_r(offs_t offset)
{
	z80_bus_cycle(offset, true);
	return share_z80_r(offset);
}

uint8_t rainbow_base_state::share_z80_data_r(offs_t offset)
{
	z80_bus_cycle(offset, false);
	return share_z80_r(offset);
}

void rainbow_base_state::z80_bus_cycle(offs_t offset, bool m1)
{
	if (machine().side_effects_disabled() || z80_sram(offset))
		return;

	int wait = m_arbiter->z80_cycle(m_z80->local_time(), m1);
	if (m1)
		wait++; // opcode fetches from shared memory have one extra wait state (PC100-B specification, 3.1.5.2)
	if (wait)
		m_z80->adjust_icount(-wait);
}

void rainbow_base_state::i8088_bus_cycle(bool shared, bool screen_ram)
{
	if (machine().side_effects_disabled())
		return;

	device_execute_interface *const exec = machine().scheduler().currently_executing();
	if (exec == static_cast<device_execute_interface *>(m_i8088.target()))
	{
		// the DC011 and DC012 lock the screen memory while they read a line
		// READY is needed two clocks after the beginning of the bus cycle
		int const video_wait = screen_ram ? (int(m_crtc->screen_ram_wait() + 4) / 5 - 2) : 0;
		int const wait = m_arbiter->i8088_cycle(m_i8088->local_time(), shared, video_wait);
		if (wait)
			m_i8088->insert_wait_states(wait);
	}
	else if (exec && shared)
	{
		// DMA of the bundle option
		m_arbiter->bundle_cycle(machine().time());
	}
}

uint8_t rainbow_base_state::share_z80_r(offs_t offset)
{
	if (m_zflip)
	{
		if (offset < 0x8000)
		{
			return m_ram->read(offset + 0x8000);
		}
		else if (offset < 0x8800)
		{
			return m_z80_private[offset & 0x7ff]; // SRAM
		}

		return m_ram->read(offset ^ 0x8000);
	}
	else
	{
		if (offset < 0x800)
		{
			return m_z80_private[offset]; // SRAM
		}

		return m_ram->read(offset);
	}
}

void rainbow_base_state::share_z80_w(offs_t offset, uint8_t data)
{
	z80_bus_cycle(offset, false);
	if (m_zflip)
	{
		if (offset < 0x8000)
		{
			m_ram->write(offset + 0x8000, data);
			return; // [!]
		}
		else if (offset < 0x8800)
		{
			m_z80_private[offset & 0x7ff] = data; // SRAM
			return; // [!]
		}

		m_ram->write(offset ^ 0x8000, data);
	}
	else
	{
		if (offset < 0x800)
			m_z80_private[offset] = data; // SRAM
		else
			m_ram->write(offset, data);
	}
	return;
}

uint8_t rainbow_base_state::ext_ram_r(offs_t offset)
{
	if (offset < m_ram->size())
		return m_ram->read(offset);
	return 0;
}

uint8_t rainbow_modela_state::ext_ram_r(offs_t offset)
{
	return (offset < m_ram_size) ? m_ram->read(offset) : 0;
}

void rainbow_modela_state::ext_ram_w(offs_t offset, uint8_t data)
{
	if (offset < m_ram_size)
		m_ram->write(offset, data);
}

// NMI logic (parity test)
void rainbow_modelb_state::ext_ram_w(offs_t offset, uint8_t data)
{
	if (offset < m_ram->size())
		m_ram->write(offset, data);

	if (m_diagnostic & 0x08)
		if (offset >= 0x10000)
			m_i8088->pulse_input_line(INPUT_LINE_NMI, attotime::zero);
}

// A clock add-on sits between the system module and the NVRAM (100-A) or the upper firmware ROM (100-B)
void rainbow_modela_state::machine_start()
{
	rainbow_base_state::machine_start();

	// more than 256K takes a memory card of the 100-B, which needs the memory adapter
	m_ram_size = m_ram->size();
	if (m_ram_size > 0x40000 && !m_memopt->present())
	{
		osd_printf_warning("Rainbow 100-A: more than 256K RAM needs -memopt adapter, 8087 or univation, using 256K\n");
		m_ram_size = 0x40000;
	}

	if (m_clock->present())
		m_i8088->space(AS_PROGRAM).install_readwrite_handler(0xed000, 0xed0ff,
				emu::rw_delegate(*this, FUNC(rainbow_modela_state::vol_ram_r)),
				emu::rw_delegate(*this, FUNC(rainbow_modela_state::vol_ram_w)));
}

uint8_t rainbow_modela_state::vol_ram_r(offs_t offset)
{
	return m_clock->read(offset, m_p_vol_ram[offset]);
}

void rainbow_modela_state::vol_ram_w(offs_t offset, uint8_t data)
{
	if (m_clock->write(offset, data))
		m_p_vol_ram[offset] = data;
}

void rainbow_modelb_state::machine_start()
{
	rainbow_base_state::machine_start();

	if (m_clock->present())
		m_i8088->space(AS_PROGRAM).install_read_handler(0xf8000, 0xfffff,
				emu::rw_delegate(*this, FUNC(rainbow_modelb_state::rom_r)));
}

uint8_t rainbow_modelb_state::rom_r(offs_t offset)
{
	return m_clock->read(offset & 0x3fff, memregion("maincpu")->base()[0xf8000 + offset]);
}


// Interrupt request from the RD51 controller or the extended communications option
void rainbow_base_state::bundle_irq(int state)
{
	if (state)
		raise_8088_irq(IRQ_BDL_INTR_L);
	else
		lower_8088_irq(IRQ_BDL_INTR_L);
}

// Interrupt request from the DMA controller of the extended communications option
void rainbow_base_state::bundle_dmac_irq(int state)
{
	if (state)
		raise_8088_irq(IRQ_DMAC_INTR_L);
	else
		lower_8088_irq(IRQ_DMAC_INTR_L);
}

void rainbow_base_state::bundle_activity(int state)
{
	m_leds[0] = 0; // 1 = OFF (one of the CPU LEDs as drive LED)
	m_switch_off_timer->adjust(attotime::from_msec(500));
}


uint8_t rainbow_modela_state::system_parameter_r()
{
	/*  Info about option boards is in bits 0 - 3:
	SYSTEM PARAMETER INFORMATION: see AA-P308A-TV page 92 section 14.0
	Bundle card (1) | Floppy (2) | Graphics (4) | Memory option (8)
	0 1 2 3 4 5 6 7
	B F G M
	(bit SET means NOT present; 4-7 reserved )

	B : no separation between the 2 available 'bundle cards' (HD controller / COMM.OPTION) ?

	M : old RAM extension (128 / 192 K ?) detected with OPTION_PRESENT bit, newer models 'by presence'.
	BIOS uses a separate IRQ vector for RAM board detection (at least on a 100-B).
	*/
	return ((m_bundle->present() ? 0 : 1) |
			(m_graphics->present() ? 0 : 4) | // Floppy is always present (bit 1 zero)
			((m_ram_size > 0x10000 && m_ram_size <= 0x40000) ? 0 : 8) | // not set by 100-B memory cards
			0xf0); // unverified
}

uint8_t rainbow_modelb_state::system_parameter_r()
{
	/*  Info about option boards is in bits 0 - 3:
	SYSTEM PARAMETER INFORMATION: see AA-P308A-TV page 92 section 14.0
	Bundle card (1) | Floppy (2) | Graphics (4) | Memory option (8)
	0 1 2 3 4 5 6 7
	B F G M
	(bit SET means NOT present; 4-7 reserved )

	B : no separation between the 2 available 'bundle cards' (HD controller / COMM.OPTION) ?

	M : old RAM extension (128 / 192 K ?) detected with OPTION_PRESENT bit, newer models 'by presence'.
	BIOS uses a separate IRQ vector for RAM board detection (at least on a 100-B).
	*/
	return ((m_bundle->present() ? 0 : 1) |
			(m_graphics->present() ? 0 : 4) | // Floppy is always present (bit 1 zero)
			0xf8); // unverified
}

//  [02] COMMUNICATIONS STATUS REGISTER - PAGE 154 (**** READ **** )
//  Used to read status of SERIAL port, IRQ line of each CPU, and MHFU logic enable signal.

// 0 COMM RI   (reflects status of RI line at COMM port)
// 1 COMM SI / SCF(reflects status of speed indicator line or
//                 the secondary receive line signal detect at COMM port)
// 2 COMM DSR  (reflects status of DSR at COMM)
// 3 COMM CTS  (reflects status of CTS at COMM)
// 4 COMM RLSD (receive line signal detect at COMM; also connected to DCDA on MPSC)
uint8_t rainbow_base_state::comm_control_r()
{
	return (m_comm_port->ri_r() ? 0x01 : 0x00) |
		   (m_comm_port->si_r() ? 0x02 : 0x00) |
		   (m_comm_port->dsr_r() ? 0x04 : 0x00) |
		   (m_comm_port->cts_r() ? 0x08 : 0x00) |
		   (m_comm_port->dcd_r() ? 0x10 : 0x00) |
		   (m_watchdog_enabled ? 0x00 : 0x20) |   // (L) status of MHFU flag => bit pos.5
		   (m_int88 ? 0x00 : 0x40) |           // (L)
		   (m_intz80 ? 0x00 : 0x80);           // (L)

}

//  Communication control register of -COMM- port (when written):
// (these 4 bits talk DIRECTLY to the COMM port according to schematics):
// 0 COMM SPD SEL H (controls speed select line of COMM port)
// 1 COMM SRTS H     (controls secondary request to send line of COMM)
// 2 COMM DTR L      (controls terminal ready line of COMM)
// 3 COMM RTS        (controls request to send line of COMM)
void rainbow_base_state::comm_control_w(uint8_t data)
{
	logerror("%02x to COMM.CONTROL REGISTER ", data);

	m_comm_port->write_spds(BIT(data, 0));
	// SRTS not currently emulated
	m_comm_port->write_dtr(BIT(data, 2));
	m_comm_port->write_rts(BIT(data, 3));

	/* 8088 LEDs:
	5  7  6  4    <- BIT POSITION
	D6 -D5-D4-D3  <- INTERNAL LED NUMBER (DEC PDF)
	-4--5--6--7-  <- NUMBERS EMBOSSED ON BACK OF PLASTIC HOUSING (see error chart)
	*/
	m_leds[3] = BIT(data, 5); // LED "D6"
	m_leds[4] = BIT(data, 7); // LED "D5"
	m_leds[5] = BIT(data, 6); // LED "D4"
	m_leds[6] = BIT(data, 4); // LED "D3"
}

// 8088 writes to port 0x00 (interrupts Z80)
// See page 133 (4-34)
void rainbow_base_state::i8088_latch_w(uint8_t data)
{
	m_z80->set_input_line(0, ASSERT_LINE);
	m_z80_mailbox = data;

	m_intz80 = true;
}

// Z80 reads port 0x00
// See page 134 (4-35)
uint8_t rainbow_base_state::z80_latch_r()
{
	m_z80->set_input_line(0, CLEAR_LINE);

	m_intz80 = false;
	return m_z80_mailbox;
}

// Z80 writes to port 0x00 (interrupts 8088)
// See page 134 (4-35)
void rainbow_base_state::z80_latch_w(uint8_t data)
{
	raise_8088_irq(IRQ_8088_MAILBOX);
	m_8088_mailbox = data;

	m_int88 = true;
}

// 8088 reads port 0x00. See page 133 (4-34)
uint8_t rainbow_base_state::i8088_latch_r()
{
	lower_8088_irq(IRQ_8088_MAILBOX);

	m_int88 = false;
	return m_8088_mailbox;
}

// (Z80) : WRITE to 0x20
void rainbow_base_state::z80_diskdiag_read_w(uint8_t data)
{
	m_zflip = true; //  "a write to 20H will _SET_ ZFLIP"
}

// (Z80) : PORT 21H * WRITE *
void rainbow_base_state::z80_diskdiag_write_w(uint8_t data)
{
	/*   Z80 LEDs:
	4   5   6  <- bit #
	D11 D10 -D9 <- INTERNAL LED NUMBER (see PDF)
	-1 --2-- 3  <- NUMBERS EMBOSSED ON BACK OF PLASTIC HOUSING (see error chart)
	*/
	m_leds[0] = BIT(data, 4); // LED "D11"
	m_leds[1] = BIT(data, 5); // LED "D10"
	m_leds[2] = BIT(data, 6); // LED "D9"

	m_zflip = false; // "a write to 21H will reset ZFLIP"
}

// (Z80) : PORT 20H / 21H  _READ_
uint8_t rainbow_base_state::z80_generalstat_r()
{
	/*
	General / diag.status register Z80 / see page 157 (table 4-18).
	---- BITS FROM RX50 CONTROLLER CARD:
	D7 : STEP L : reflects status of STEP signal _FROM FDC_
	(when this 2us output pulse is low, the stepper will move into DIR)
	D6 : WRITE GATE L :reflects status of WRITE GATE signal _FROM FDC_
	(asserted low before data can be written on the diskette)
	D5 : TR00: reflects status of TRACK 0 signal (= 1) * from the disk drive *
	D4 : DIR L: reflects status of DIRECTION signal * FROM FDC * to disk
	(when low, the head will step towards the center)
	D3 : READY L: reflects status of READY L signal * from the disk drive *
	(low active, asserts when disk is inserted and door is closed)
	---- BITS BELOW FROM MAINBOARD:
	D2 : INT88 L: (bit reads the INT88 bit sent by Z80 to interrupt 8088)
	D1 : INTZ80 L: (bit reads the INTZ80 bit sent by 8088 to interrupt Z80)
	D0 : ZFLIP L: (read from the diagnostic control register of Z80A)
	*/
	// The signals of the drive are only valid when it is selected.
	bool const track0 = m_floppy && !m_floppy->trk00_r();

	// comes from the drive, SET READY H does not matter here
	bool const ready = drive_ready();

	return (m_fdc->step_r() ? 0x00 : 0x80) |
			(m_fdc->wg_r() ? 0x00 : 0x40) |
			(track0 ? 0x20 : 0x00) | // ***** ALL LOW ACTIVE - EXCEPT TR00
			(m_fdc->dirc_r() ? 0x00 : 0x10) |
			(ready ? 0x00 : 0x08) |
			(m_int88 ? 0x00 : 0x04) |
			(m_intz80 ? 0x00 : 0x02) |
			(m_zflip ? 0x00 : 0x01);
}


// (Z80) : PORT 40H _READ_
// 40H diskette status Register **** READ ONLY *** ( 4-60 of TM100.pdf )
uint8_t rainbow_base_state::z80_diskstatus_r()
{
	int data = (m_z80_diskcontrol & 0x1b) ^ 0x18;

	// D7: DRQ: reflects status of DATA REQUEST signal from FDC.
	// '1' indicates that FDC has read data OR requires new write data.

	// D6: IRQ: indicates INTERRUPT REQUEST signal from FDC. Indicates that a
	//          status bit has changed. Set to 1 at the completion of any
	//          command (.. see page 207 or 5-25).
	data |= m_fdc->drq_r()   ? 0x80 : 0x00;
	data |= m_fdc->intrq_r() ? 0x40 : 0x00;

	// D2: TG43 * LOW ACTIVE * :  0 = INDICATES TRACK > 43 SIGNAL FROM FDC TO DISK DRIVE.
	// (asserted when writing data to tracks 44 through 79)
	int const track = m_fdc->track_r();
	data |= (track > 43) ? 0x00 : 0x04;  // ! LOW ACTIVE !

	// D5: SIDE 0 * HIGH ACTIVE *: status of side select signal at J2 + J3 of RX50 controller.
	//              For 1 sided drives, this bit will always read low (0).
	if (m_floppy != nullptr)
		data |= m_floppy->ss_r() ? 0x20 : 0x00;

	// *LOW ACTIVE *
	// D4: MOTOR 1 ON L: 0 = indicates MOTOR 1 ON bit is set in drive control reg.
	// D3: MOTOR 0 ON L: 0 = indicates MOTOR 0 ON bit is set in drive  "

	// Print HEX track number
	static constexpr uint8_t SEGMENTS[] = { 0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f, 0x77, 0x7c, 0x39, 0x5e, 0x79, 0x71 };
	// 0...9 ,A (0x77), b (0x7c), C (0x39) , d (0x5e), E (0x79), F (0x71)
	m_digits[0] = SEGMENTS[(track >> 4) & 0x0f];
	m_digits[1] = SEGMENTS[track & 0x0f];

	// D1: DS1 H: reflect status of bits 0 and 1 from disk.control reg.
	// D0: DS0 H: "
	return data;
}


// (Z80) : PORT 40H  * WRITE *
// NOTE: routine will accept invalid drive letters...

// ALL SIGNALS ARE HIGH ACTIVE (H), EXCEPT:
// BIT 5 : SIDE 0 L : For single sided drives, this bit is always set to 0 for side O.
void rainbow_base_state::z80_diskcontrol_w(uint8_t data)
{
	int selected_drive = INVALID_DRIVE;

	move_other_head();

	int drive = 0;
	if (m_inp10->read() && ((data & 3) < 2))
		drive = (data & 1) + 2;
	else
		drive = data & 3;

	m_floppy = m_floppies[drive]->get_device();
	if (m_floppy)
		selected_drive = drive;

	if (selected_drive == INVALID_DRIVE)
	{
		logerror("(m_present_drive = %i)   ** SELECTED DRIVE ** INVALID. (selected drive = %i)\n", m_present_drive, selected_drive);

		m_present_drive = INVALID_DRIVE;
		m_floppy = nullptr;
	}

	for (int i = 0; i < 4; i++)
		m_driveleds[i] = (selected_drive == i) ? 1 : 0;
	m_switch_off_timer->adjust(attotime::from_msec(500));

	if (m_floppy != nullptr)
	{
		m_fdc->set_floppy(m_floppy);  // Sets new  _image device_
		m_fdc->dden_w(0); // 0 = MFM
		m_floppy->ss_w((data & 0x20) ? 1 : 0); // RX50 board in Rainbow has 'side select'
		m_floppy->set_rpm(300.);
	}

	if (selected_drive != INVALID_DRIVE)
		m_present_drive = selected_drive;

	data = (data & (255 - 3)); // invalid drive = DRIVE 0 ?!

	if (m_present_drive == INVALID_DRIVE)
		logerror("**** INVALID DRIVE ****\n");
	else
		data = data | m_present_drive;

	m_z80_diskcontrol = data;

	update_drive_ready();
	update_motors();
	update_head_load();
}

// An RX50 is ready when a diskette is inserted and the door is closed, no matter if the motor runs.
bool rainbow_base_state::drive_ready() const
{
	return m_floppy && m_floppy->exists();
}

void rainbow_base_state::update_drive_ready()
{
	// SET READY H: asserts DRIVE READY on the FDC (diagnostic override)
	m_fdc->set_force_ready(BIT(m_z80_diskcontrol, 2) || drive_ready());
}

// The heads of the two drives of an RX50 unit are on the same carriage (EK-PC100-TM, 6.1.3).
// The firmware and CP/M rely on it: they do not look for the track again when they change the drive.
void rainbow_base_state::move_other_head()
{
	if (!m_floppy || (m_present_drive == INVALID_DRIVE))
		return;

	// single drives of other types can be attached instead
	floppy_image_device *const other = m_floppies[m_present_drive ^ 1]->get_device();
	if (!other || (m_floppy->type() != FLOPPY_525_QD) || (other->type() != FLOPPY_525_QD))
		return;

	int const steps = m_floppy->get_cyl() - other->get_cyl();
	other->dir_w((steps < 0) ? 1 : 0);
	for (int i = 0; i < std::abs(steps); i++)
	{
		other->stp_w(1);
		other->stp_w(0);
		other->stp_w(1);
	}
}

// Each RX50 unit has one motor for its two drives. It runs with MOTOR 0 ON H or MOTOR 1 ON H,
// and with HEAD LOAD when one of the drives is selected.
void rainbow_base_state::update_motors()
{
	for (int unit = 0; unit < 2; unit++)
	{
		bool const selected = (m_present_drive != INVALID_DRIVE) && ((m_present_drive >> 1) == unit);
		bool const motor = BIT(m_z80_diskcontrol, 3 + unit) || (m_hld && selected);

		for (int drive = 0; drive < 2; drive++)
		{
			floppy_image_device *const floppy = m_floppies[(unit << 1) + drive]->get_device();
			if (floppy)
				floppy->mon_w(motor ? 0 : 1);
		}
	}
}

void rainbow_base_state::hld_w(int state)
{
	m_hld = bool(state);
	update_motors();
	update_head_load();
}

// The head load timer starts with the first of MOTOR 0 ON, MOTOR 1 ON and HLD on a ready drive,
// and holds HLT back for 500 ms (PC100-B specification, 3.1.5.10.3).
void rainbow_base_state::update_head_load()
{
	bool const ready = BIT(m_z80_diskcontrol, 2) || drive_ready();
	bool const active = (m_z80_diskcontrol & 0x18) || m_hld;

	if (!active)
	{
		m_head_load = false;
	}
	else if (ready && !m_head_load)
	{
		m_head_load = true;
		m_fdc->hlt_w(0);
		m_head_load_timer->adjust(attotime::from_msec(500));
	}
}

TIMER_CALLBACK_MEMBER(rainbow_base_state::head_load_tick)
{
	m_fdc->hlt_w(1);
}
// --------- END OF Z80 --------------------

uint8_t rainbow_base_state::read_video_ram_r(offs_t offset)
{
	return m_p_ram[offset];
}


// **************************************************
// VIDEO INTERRUPT HANDLING
// **************************************************

IRQ_CALLBACK_MEMBER(rainbow_base_state::irq_callback)
{
	return m_i8088_int_vector;
}

IRQ_CALLBACK_MEMBER(rainbow_base_state::z80_acknowledge_irq)
{
	// The interrupt vector address(F7H) placed on the bus is hardwired into the Z80A interrupt vector encoder.
	// The F7H interrupt vector address causes the Z80A processor to perform an RST 30 instruction in
	// interrupt mode 0
	return 0xf7;
}


void rainbow_base_state::graphics_irq(int state)
{
	if (state)
		raise_8088_irq(IRQ_GRF_INTR_L);
	else
		lower_8088_irq(IRQ_GRF_INTR_L);
}

void rainbow_base_state::video_interrupt(int state)
{
	if (state == ASSERT_LINE)
		raise_8088_irq(IRQ_8088_VBL);
	else
		lower_8088_irq(IRQ_8088_VBL);

	m_vert_int = state == ASSERT_LINE;
	update_watchdog();
}

// Reflects bits from 'diagnostic_w' (1:1), except test jumpers
uint8_t rainbow_base_state::diagnostic_r() // 8088 (port 0A READ). Fig.4-29 + table 4-15
{
	return ((m_diagnostic & 0xf1) | m_inp1->read() | m_inp2->read() | m_inp3->read());
}

void rainbow_base_state::diagnostic_w(uint8_t data) // 8088 (port 0A WRITTEN). Fig.4-28 + table 4-15
{
	// ZRESET from 8088 to Z80 - - HIGH at powerup!
	if (!(data & 1))
	{
		m_z80->set_input_line(INPUT_LINE_HALT, ASSERT_LINE);
		m_z80_halted = true;
	}

	if ((data & 1) && (m_z80_halted))
	{
		m_zflip = true;
		m_z80_halted = false;

		m_z80->set_input_line(INPUT_LINE_HALT, CLEAR_LINE);
		m_z80->reset();
	}

	if ((m_diagnostic & 1) && !(data & 1)) // ZRESET goes LOW...
	{
		logerror("FDC ** RESET **\n");
		m_fdc->reset();
	}

	if (!(m_diagnostic & 1) && (data & 1)) // ZRESET goes HIGH...
	{
		logerror("FDC RESTORE\n");
		m_fdc->reset(); // See formatter description p.197 or 5-13
	}

	m_screen_blank = BIT(data, 1)? false : true; // inverse logic

	// Switch determines how the monochrome output pin is taken from:
	//    0  = M(ono) out from system module (DC011/DC012). Default, also used to setup dual monitors.
	//    1  = M(ono) output from GRAPHICS OPTION. (G)reen remains unused with a single COLOR monitor.
	m_onboard_video_selected = (data & 0x04) ? false : true;
	if (!m_onboard_video_selected)
	{
		if (m_graphics->present())
		{
			logerror("HINT: GRAPHICS OPTION ON. TEXT ONLY (DC011/DC012) OUTPUT NOW DISABLED.\n");
		}
		else
		{       logerror("ALARM: GRAPHICS OPTION NOT INSTALLED. TEXT OUTPUT STILL ENABLED!\n");
			m_onboard_video_selected = true;
		}
		logerror("DATA: %x (PC=%x)\n", data, m_i8088->pc());
	}
	m_graphics->graph_en_w(m_onboard_video_selected ? 0 : 1);

	// BIT 3: PARITY (1 enables parity test on memory board. Usually 64K per bank). -> ext_ram_w.
	if (data & 0x08)
		logerror("*** PARITY TEST [on RAM EXTENSION] - (bit 3 - diagnostic_w)\n");

	// MISSING BITS (* not vital for normal operation, see diag.disk) -
	// * BIT 4: DIAG LOOPBACK (0 at power-up; 1 directs RX50 and DC12 output to printer port)

	/* 2.1.7.3 DIAGNOSTIC LOOPBACK Maintenance Bit - The DIAGNOSTIC LOOPBACK bit is a
	maintenance bit that is cleared on power - up.This bit, when set to 1,
	allows the floppy data separator and the serial video output to be tested
	through the use of the printer port. The following table shows how signals are routed.

	DIAGNOSTIC LOOPBACK = 0     DIAGNOSTIC LOOPBACK = 1     SIGNAL INPUT
	SIGNAL SOURCE               SIGNAL SOURCE               TO
	FROM                        FROM
	PRT RDATA(J2)               VIDEO OUT                   PRT RXD(7201)
	PRT RXTXC                   500 KHZ                     PRT RXTXC(7201)
	MASTER CLK                  250 KHZ                     VIDEO CLK(DCO11)
	FLOPPY RAW DATA             PRT TXD(7201)               FLOPPY DATA SEPARATOR

	During Diagnostic Loopback, the - TEST input of the 8088 is connected to the
	interrupt output of the MPSC.Thus, using the 8088's WAIT instruction in a
	polled I / O loop, the diagnostic firmware will be able to keep up with the
	500 Kb data rate on the MPSC.
	*/
	// BIT 6: Transfer data from volatile memory to NVM  (PROGRAM: 1 => 0   BIT 6)
	if (!(data & 0x40) && (m_diagnostic & 0x40))
		memcpy(m_p_nvram, m_p_vol_ram, 256);

	// BIT 7: Transfer data from NVM to volatile memory (RECALL 0 => 1     BIT 7)
	if ((data & 0x80) && !(m_diagnostic & 0x80))
		memcpy(m_p_vol_ram, m_p_nvram, 256);

	uint8_t const changed = m_diagnostic ^ data;
	m_diagnostic = data;
	if (BIT(changed, 4))
		update_diag_loopback();
	if (BIT(changed, 5))
	{
		update_rxd();
		update_txd();
	}
}

// KEYBOARD
void rainbow_base_state::update_kbd_irq()
{
	if ((m_kbd_rx_ready) || (m_kbd_tx_ready))
		raise_8088_irq(IRQ_8088_KBD);
	else
		lower_8088_irq(IRQ_8088_KBD);
}

void rainbow_base_state::kbd_tx(int state)
{
	m_kbd_txd = state;
	update_txd();
	if (BIT(m_diagnostic, 5))
		update_rxd();
}

void rainbow_base_state::kbd_rxready_w(int state)
{
	m_kbd_rx_ready = state;
	update_kbd_irq();
}

void rainbow_base_state::kbd_txready_w(int state)
{
	m_kbd_tx_ready = state;
	update_kbd_irq();
}

TIMER_DEVICE_CALLBACK_MEMBER(rainbow_base_state::motor_tick)
{
	update_drive_ready(); // notice changed diskettes
}

void rainbow_modela_state::irq_hi_w(int state)
{
	m_irq_high = 0;
}

// on 100-B, DTR from the keyboard 8051 controls bit 7 of IRQ vectors
void rainbow_modelb_state::irq_hi_w(int state)
{
	m_irq_high = (state == ASSERT_LINE) ? 0x80 : 0;
}


/* F4 Character Displayer */
static const gfx_layout rainbow_charlayout =
{
	8, 10,          /* 8 x 16 characters */
	256,            /* 256 characters */
	1,              /* 1 bits per pixel */
	{ 0 },          /* no bitplanes */
			/* x offsets */
	{ 0, 1, 2, 3, 4, 5, 6, 7 },
	/* y offsets */
	{ 15 * 8, 0 * 8, 1 * 8, 2 * 8, 3 * 8, 4 * 8, 5 * 8, 6 * 8, 7 * 8, 8 * 8 },
	8 * 16      /* every char takes 16 bytes */
};

static GFXDECODE_START(gfx_rainbow)
	GFXDECODE_ENTRY("chargen", 0x0000, rainbow_charlayout, 0, 1)
GFXDECODE_END

void rainbow_base_state::rainbow_base(machine_config &config)
{
	config.set_default_layout(layout_rainbow);

	/* basic machine hardware */
	I8088(config, m_i8088, 24.0734_MHz_XTAL / 5); // approximately 4.815 MHz
	m_i8088->set_irq_acknowledge_callback(FUNC(rainbow_base_state::irq_callback));

	Z80(config, m_z80, 24.0734_MHz_XTAL / 6);
	m_z80->set_addrmap(AS_PROGRAM, &rainbow_base_state::rainbowz80_mem);
	m_z80->set_addrmap(AS_OPCODES, &rainbow_base_state::rainbowz80_opcodes);
	m_z80->set_addrmap(AS_IO, &rainbow_base_state::rainbowz80_io);
	m_z80->set_irq_acknowledge_callback(FUNC(rainbow_base_state::z80_acknowledge_irq));

	RAINBOW_ARBITER(config, m_arbiter, 24.0734_MHz_XTAL, "prom");
	config.set_maximum_quantum(attotime::from_usec(50)); // the arbiter keeps a short history of the bus cycles

	/* video hardware */
	screen_device &screen(SCREEN(config, "screen"));
	screen.set_raw(24.0734_MHz_XTAL / 6, 442, 0, 400, 264, 0, 240); // ~NTSC compatible video timing (?)
	screen.set_screen_update(FUNC(rainbow_base_state::screen_update_rainbow));
	screen.set_palette("vt100_video:palette");
	GFXDECODE(config, "gfxdecode", "vt100_video:palette", gfx_rainbow);

	RAINBOW_VIDEO(config, m_crtc, 24.0734_MHz_XTAL);
	m_crtc->set_screen("screen");
	m_crtc->set_chargen("chargen");
	m_crtc->ram_rd_callback().set(FUNC(rainbow_base_state::read_video_ram_r));
	m_crtc->vert_freq_intr_wr_callback().set(FUNC(rainbow_base_state::video_interrupt));

	// color/graphics option connector (J7)
	RAINBOW_GRAPHICS_SLOT(config, m_graphics, rainbow_graphics_cards, nullptr);
	m_graphics->irq_callback().set(FUNC(rainbow_base_state::graphics_irq));
	m_graphics->monitor_config_callback().set_ioport(m_monitor_config);
	m_graphics->mono_type_callback().set_ioport(m_mono_type);

	FD1793(config, m_fdc, 24.0734_MHz_XTAL / 24); // no separate 1 Mhz quartz
	m_fdc->hld_wr_callback().set(FUNC(rainbow_base_state::hld_w));
	for (auto &connector : m_floppies)
		FLOPPY_CONNECTOR(config, connector, rainbow_floppies, "525qd", rainbow_base_state::floppy_formats);
	SOFTWARE_LIST(config, "flop_list").set_original("rainbow");

	// memory option connector (J6)
	RAINBOW_MEMOPT_SLOT(config, m_memopt, 24.0734_MHz_XTAL / 5, rainbow_memopt_cards, nullptr);
	m_memopt->set_memspace(m_i8088, AS_PROGRAM);
	m_memopt->nmi_callback().set_inputline(m_i8088, INPUT_LINE_NMI);
	m_memopt->ready_callback().set(FUNC(rainbow_base_state::npu_ready_w));
	m_i8088->esc_opcode_handler().set(m_memopt, FUNC(rainbow_memopt_slot_device::esc_opcode_w));
	m_i8088->esc_data_handler().set(m_memopt, FUNC(rainbow_memopt_slot_device::esc_data_w));

	RAINBOW_BUNDLE_SLOT(config, m_bundle, rainbow_bundle_cards, nullptr);
	m_bundle->set_memspace(m_i8088, AS_PROGRAM);
	m_bundle->dmac_irq_callback().set(FUNC(rainbow_base_state::bundle_dmac_irq));
	m_bundle->irq_callback().set(FUNC(rainbow_base_state::bundle_irq));
	m_bundle->activity_callback().set(FUNC(rainbow_base_state::bundle_activity));


	COM8116_003(config, m_dbrg, 24.0734_MHz_XTAL / 4); // 6.01835 MHz (nominally 6 MHz)
	m_dbrg->fr_handler().set(FUNC(rainbow_base_state::dbrg_fr_w));
	m_dbrg->ft_handler().set(FUNC(rainbow_base_state::dbrg_ft_w));

	UPD7201(config, m_mpsc, 24.0734_MHz_XTAL / 5 / 2); // 2.4073 MHz (nominally 2.5 MHz)
	CLOCK(config, m_diag_clock, 24.0734_MHz_XTAL / 3 / 16); // 501.5 kHz (nominally 500 kHz)
	m_diag_clock->signal_handler().set(FUNC(rainbow_base_state::diag_clock_w));
	m_mpsc->out_int_callback().set(FUNC(rainbow_base_state::mpsc_irq));
	m_mpsc->out_txda_callback().set(FUNC(rainbow_base_state::comm_txd_w));
	m_mpsc->out_txdb_callback().set(FUNC(rainbow_base_state::prt_txd_w));
	m_mpsc->out_rtsb_callback().set(FUNC(rainbow_base_state::prt_rts_w)); // RTS and DTR outputs are not connected

	RS232_PORT(config, m_comm_port, default_rs232_devices, nullptr);
	m_comm_port->rxd_handler().set(FUNC(rainbow_base_state::comm_rcv_w));
	m_comm_port->cts_handler().set(m_mpsc, FUNC(upd7201_device::ctsa_w));
	m_comm_port->dcd_handler().set(m_mpsc, FUNC(upd7201_device::dcda_w));

	RS232_PORT(config, m_printer_port, default_rs232_devices, nullptr);
	m_printer_port->rxd_handler().set(FUNC(rainbow_base_state::prt_rcv_w));
	m_printer_port->dcd_handler().set(m_mpsc, FUNC(upd7201_device::ctsb_w)); // actually DTR

	m_comm_port->option_add("microsoft_mouse", MSFT_HLE_SERIAL_MOUSE);
	m_comm_port->option_add("logitech_mouse", LOGITECH_HLE_SERIAL_MOUSE);
	m_comm_port->set_default_option("logitech_mouse");

	m_printer_port->set_default_option("printer");
	m_printer_port->set_option_device_input_defaults("printer", DEVICE_INPUT_DEFAULTS_NAME(printer));

	I8251(config, m_kbd8251, 24.0734_MHz_XTAL / 5 / 2);
	m_kbd8251->txd_handler().set(FUNC(rainbow_base_state::kbd_tx));
	m_kbd8251->rxrdy_handler().set(FUNC(rainbow_base_state::kbd_rxready_w));
	m_kbd8251->txrdy_handler().set(FUNC(rainbow_base_state::kbd_txready_w));

	LK201(config, m_lk201);
	m_lk201->tx_handler().set(FUNC(rainbow_base_state::kbd_rcv_w));

	ripple_counter_device &prtbrg(RIPPLE_COUNTER(config, "prtbrg", 24.0734_MHz_XTAL / 6 / 13)); // 74LS393 at E17 (both halves)
	// divided clock should ideally be 307.2 kHz, but is actually approximately 308.6333 kHz
	prtbrg.set_stages(8);
	prtbrg.count_out_cb().set(FUNC(rainbow_base_state::bitrate_counter_w));

	TIMER(config, "motor").configure_periodic(FUNC(rainbow_base_state::motor_tick), attotime::from_hz(60));

	// all zeros would pass the CRC check, and the firmware would not store its defaults
	NVRAM(config, "nvram", nvram_device::DEFAULT_ALL_1);
}

void rainbow_modela_state::rainbow_modela(machine_config &config)
{
	rainbow_base(config);
	m_i8088->set_addrmap(AS_PROGRAM, &rainbow_modela_state::rainbow8088_map);
	m_i8088->set_addrmap(AS_IO, &rainbow_modela_state::rainbow8088_io);
	RAM(config, m_ram).set_default_size("64K").set_extra_options("64K,128K,192K,256K,320K,384K,448K,512K,576K,640K,704K,768K,832K");
	m_graphics->set_mono_2bit(true);

	m_kbd8251->dtr_handler().set(FUNC(rainbow_modela_state::irq_hi_w));

	RAINBOW_CLOCK_SLOT(config, m_clock, rainbow100a_clock_cards, nullptr);
}

void rainbow_modelb_state::rainbow_modelb(machine_config &config)
{
	rainbow_base(config);
	m_i8088->set_addrmap(AS_PROGRAM, &rainbow_modelb_state::rainbow8088_map);
	m_i8088->set_addrmap(AS_IO, &rainbow_modelb_state::rainbow8088_io);
	m_shared_size = 0x20000; // both banks are on the same bus
	RAM(config, m_ram).set_default_size("128K").set_extra_options("128K,192K,256K,320K,384K,448K,512K,576K,640K,704K,768K,832K,896K");
	m_kbd8251->dtr_handler().set(FUNC(rainbow_modelb_state::irq_hi_w));

	RAINBOW_CLOCK_SLOT(config, m_clock, rainbow100b_clock_cards, nullptr);
}

//----------------------------------------------------------------------------------------
// 'Rainbow 100-A' (system module 70-19974-00, PSU H7842-A)
// - first generation hardware (introduced May '82) with ROM 04.03.11
// - inability to boot from hard disc (mind the inadequate PSU)
//----------------------------------------------------------------------------------------
// AVAILABLE RAM: 64 K on board (versus 128 K on model 'B').

// Two compatible memory expansions were sold by DEC:
// (PCIXX-AA) : 64 K (usable on either Rainbow 100-A or 100-B) *
// (PCIXX-AB) : 192 K ( " )  *
// Totals to 256 K on a 100-A. A 100-B memory card does not fit directly.
// It needs the memory adapter 54-16535 (-memopt adapter, or -memopt 8087), for up to 832 K.
// The Univation board has a jumper for the 100-A.

// * DEC changed the way signals are handled on J6 (memory connector) later:
//  "Whether a PC100-A or PC100-B memory module is installed on the PC100-B system module
//   affects the functions the signals on 5 pins (29, 30, 32, 43, and 47) of the J6 connector
//   will perform." (from 'EK-RB100_TM_001 Addendum for PC100-A_PC100-B Dec.84' page 120).
//----------------------------------------------------------------------------------------
// KNOWN DIFFERENCES TO 100-B:
// - cannot control bit 7 of IRQ vector (MS-DOS 2.05 and 2.11 can handle both)
// - monochrome output of the graphics option has 4 levels (16 on later models); this is also green on a single color monitor
// - smaller ROMs (3 x 2764) with fewer routines (no documented way to beep...)
// - socketed NVRAM chip: X2212D 8238AES
ROM_START(rainbow100a)
	ROM_REGION(0x100000, "maincpu", 0)

	ROM_DEFAULT_BIOS("040311a")
	// machine boots
	ROM_SYSTEM_BIOS(0, "040311a", "Version 04.03.11A")
	ROMX_LOAD("23-176e4-00.e89", 0xfa000, 0x2000, CRC(405e9619) SHA1(86604dccea84b46e05d705abeda25b12f7cc8c59), ROM_BIOS(0)) // ROM (FA000-FBFFF) (E89) 8 K
	ROMX_LOAD("23-177e4-00.e90", 0xfc000, 0x2000, CRC(1ec72a66) SHA1(ed19944ae711e97d6bec34c885be04c4c3c95852), ROM_BIOS(0)) // ROM (FC000-FDFFF) (E90) 8 K

	// machine boots
	ROM_SYSTEM_BIOS(1, "010111a", "Version 01.01.11A")
	ROMX_LOAD("23-090e4-0_11-24.bin", 0xfa000, 0x2000, CRC(08d83c93) SHA1(ee26c3162071ccc3f7dce1c2afb9933329a287de), ROM_BIOS(1)) // ROM (FA000-FBFFF) (E89) 8 K
	ROMX_LOAD("23-091e4-0_11-24.bin", 0xfc000, 0x2000, CRC(387c50f2) SHA1(598f04ccbdf0e34826785992a56891d6674ac47e), ROM_BIOS(1)) // ROM (FC000-FDFFF) (E90) 8 K


	// SOCKETED LANGUAGE ROM (E91) with 1 single localization per ROM -
	ROM_LOAD("23-092e4-00.e91", 0xfe000, 0x2000, CRC(c269175a) SHA1(e82cf69b811f1e376621277f81db28e299fe06f0))  // ROM (FE000-FFFFF) (E91) 8 K - English (?)
	// See also MP-01491-00 - PC100A FIELD MAINTENANCE SET. Appendix A of EK-RB100 Rainbow
	// Technical Manual Addendum f.100A and 100B (Dec.84) lists 15 localizations / part numbers

	ROM_REGION(0x1000, "chargen", 0) // [E98] 2732 (4 K) EPROM
	ROM_LOAD("23-020e3-00.e98", 0x0000, 0x1000, CRC(b5ee2824) SHA1(8e940e32f39ec5c51cae0351ddd59ab06416d5c6))

	// Z80 ARBITRATION PROM
	ROM_REGION(0x100, "prom", 0)
	ROM_LOAD("23-090b1.mmi6308-ij.e11", 0x0000, 0x0100, CRC(cac3a7e3) SHA1(2d0468cda36fa287f705364c56dbf62f548d2e4c) ) // MMI 6308-IJ; Silkscreen stamp: "LM8413 // 090B1"; 256x8 Open Collector prom @E11, same prom is @E13 on 100-B
ROM_END


//----------------------------------------------------------------------------------------
// ROM definition for 100-B (system module 70-19974-02, PSU H7842-D)
// Built until ~ May 1986 (from MP-01491-00)
// - 32 K ROM (version 5.03)
// - 128 K base and 896 K max. mem.
ROM_START(rainbow)
	ROM_REGION(0x100000, "maincpu", 0)

	// The parts list of the CPU assembly 70-19974 (9 October 1985, in print set MP-01722-01) also has variation 07 with
	// 23-063e3-00 (chargen) and 23-074e5-00 / 23-073e5-00 (E5-01 / E5-02, it does not say which is which).
	// These are probably the ROMs of the Technical Character Set (PC1XX-FB): the variation has the label 36-23792-01
	// "Special Option Installed", which the illustrated parts breakdown SB-100IP-3 lists with that option.  No dump.

	// Part numbers 22E5, 20E5 and 37E3 verified to match revision "B" (FCC ID : A0994Q - PC100 - B).

	// BOOT ROM
	ROM_LOAD("23-022e5-00.bin", 0xf0000, 0x4000, CRC(9d1332b4) SHA1(736306d2a36bd44f95a39b36ebbab211cc8fea6e))
	ROM_RELOAD(0xf4000, 0x4000)
	// LANGUAGE ROM
	ROM_LOAD("23-020e5-00.bin", 0xf8000, 0x4000, CRC(8638712f) SHA1(8269b0d95dc6efbe67d500dac3999df4838625d8)) // German, French, English
	//ROM_LOAD( "23-015e5-00.bin", 0xf8000, 0x4000, NO_DUMP) // Dutch, French, English
	//ROM_LOAD( "23-016e5-00.bin", 0xf8000, 0x4000, NO_DUMP) // Finish, Swedish, English
	//ROM_LOAD( "23-017e5-00.bin", 0xf8000, 0x4000, NO_DUMP) // Danish, Norwegian, English
	//ROM_LOAD( "23-018e5-00.bin", 0xf8000, 0x4000, NO_DUMP) // Spanish, Italian, English
	ROM_RELOAD(0xfc000, 0x4000)

	// CHARACTER GENERATOR (E3-03)
	ROM_REGION(0x1000, "chargen", 0)
	ROM_LOAD("23-037e3.bin", 0x0000, 0x1000, CRC(1685e452) SHA1(bc299ff1cb74afcededf1a7beb9001188fdcf02f)) // the 'invalid character' symbol and the yen symbol were changed vs 23-020e3 from 100a

	// Z80 ARBITRATION PROM
	ROM_REGION(0x100, "prom", 0)
	ROM_LOAD("23-090b1.mmi6308-ij.e13", 0x0000, 0x0100, CRC(cac3a7e3) SHA1(2d0468cda36fa287f705364c56dbf62f548d2e4c) ) // MMI 6308-IJ; Silkscreen stamp: "LM8413 // 090B1"; 256x8 Open Collector prom @E13, same prom is @E11 on 100-A
ROM_END

//----------------------------------------------------------------------------------------
// 'Rainbow 190 B' (announced March 1985) is identical to 100-B, with alternate ROM v5.05.
// According to an article in Wall Street Journal it came with a 10 MB HD and 640 K RAM.

// All programs not dependent on specific ROM addresses should work. A first glance:
// - jump tables (F4000-F40083 and FC000-FC004D) were not extended
// - absolute addresses of some internal routines have changed (affects BOOT 2.x / 3.x dual boot)

// A Readme from January 1985 mentions 'recent ROM changes for MASS 11' (a VAX word processor).
// It is *likely* that the sole differences between 5.05 and 5.03 affect terminal emulation.

// The part numbers of the ROMs are unknown. They are not in the ROMs, in EK-RB100-TM, SB-100IP-3, the User's Service
// Guide EK-P100E-SV (April 1985) or print set MP-01722-01.
// A magazine notice on the Rainbow 190 ("DEC Offers Rainbow 190") says that the machine has technical character set ROMs
// with 96 letters and symbols. 23-073e5, 23-074e5 and the chargen 23-063e3 (see the 100-B) may therefore belong to the
// 190 as well. Against that, version 5.05 has the same table of selectable character sets as the 100-B ROMs, without the
// technical one. Only the labels of a real 190 can settle this.
// The character generator was not dumped, that of the 100-B is assumed.

ROM_START(rainbow190)
	ROM_REGION(0x100000, "maincpu", 0)
	ROM_LOAD("dec190rom0.bin", 0xf0000, 0x4000, CRC(fac191d2) SHA1(4aff5b1e031d3b5eafc568b23e68235270bb34de)) // FIXME: need correct rom name
	ROM_RELOAD(0xf4000, 0x4000)
	ROM_LOAD("dec190rom1.bin", 0xf8000, 0x4000, CRC(5ce59632) SHA1(d29793f7014c57a4e7cb77bbf6e84f9113635ed2)) // FIXME: need correct rom name

	ROM_RELOAD(0xfc000, 0x4000)
	ROM_REGION(0x1000, "chargen", 0)
	ROM_LOAD("23-037e3.bin", 0x0000, 0x1000, CRC(1685e452) SHA1(bc299ff1cb74afcededf1a7beb9001188fdcf02f))

	// Z80 ARBITRATION PROM
	ROM_REGION(0x100, "prom", 0)
	ROM_LOAD("23-090b1.mmi6308-ij.e13", 0x0000, 0x0100, CRC(cac3a7e3) SHA1(2d0468cda36fa287f705364c56dbf62f548d2e4c) ) // MMI 6308-IJ; Silkscreen stamp: "LM8413 // 090B1"; 256x8 Open Collector prom @E13, same prom is @E11 on 100-A
ROM_END
//----------------------------------------------------------------------------------------

} // anonymous namespace


/* Driver */

// IMPERFECT_COLORS: the brightness of dim, normal and bold text and the tints of the monitors are estimates

/*   YEAR  NAME         PARENT   COMPAT  MACHINE         INPUT           STATE                 INIT        COMPANY                          FULLNAME         FLAGS */
COMP(1982, rainbow100a, rainbow, 0,      rainbow_modela, rainbow100b_in, rainbow_modela_state, empty_init, "Digital Equipment Corporation", "Rainbow 100-A", MACHINE_NOT_WORKING | MACHINE_IMPERFECT_COLORS)
COMP(1983, rainbow,     0,       0,      rainbow_modelb, rainbow100b_in, rainbow_modelb_state, empty_init, "Digital Equipment Corporation", "Rainbow 100-B", MACHINE_IMPERFECT_COLORS)
COMP(1985, rainbow190,  rainbow, 0,      rainbow_modelb, rainbow100b_in, rainbow_modelb_state, empty_init, "Digital Equipment Corporation", "Rainbow 190-B", MACHINE_NOT_WORKING | MACHINE_IMPERFECT_COLORS)

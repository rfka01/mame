// license:GPL-2.0+
// copyright-holders:Miodrag Milanovic,Karl-Ludwig Deisenhofer
/***************************************************************************************************
DEC Rainbow 100

Driver-in-progress by R. Belmont and Miodrag Milanovic.
Portions (2013 - 2018) by Karl-Ludwig Deisenhofer (Floppy, ClikClok RTC, NVRAM, DIPs, hard disk, Color Graphics).
Baud rate generator by AJR (2018) and Shattered (2016), keyboard & GDC fixes by Cracyc (June - Nov. 2016).

Model B implementation has a workaround prevents a side effect of ERROR 13 to unlock floppy drives A-D.

Native single sided 5.25" images with 80 tracks, 10 sectors are well tested (*.IMD / *.TD0=TeleDisk / *.IMG with 400 K).
VT180 images (184.320 Bytes) are very unreliable in CP/M - though a real machine can read them.
5.25 MFM PC style drives and 720 K (3.5 " DS-DD MFM PC formatted disks) (on slots 3 + 4) show regressions / bugs
  as of Dec.2018 (file content bad while dir is OK, seek errors, write fault errors when copying _to_ hard disk).

ALWAYS USE THE RIGHT SLOT AND SAVE YOUR DATA BEFORE MOUNTING FOREIGN DISK FORMATS!

You * should * also reassign SETUP (away from F3, where it sits on a LK201).
DATA LOSS POSSIBLE: when in partial emulation mode, F3 performs a hard reset!

STATE AS OF DECEMBER 2018
-------------------------
Driver is based entirely on the DEC-100 'B' variant (DEC-190 and DEC-100 A models are treated as clones).
While this is OK for the compatible -190, it doesn't do justice to ancient '100 A' hardware.
The public domain file RBCONVERT.ZIP documents how model 'A' differs from version B.
NVRAM files from -A and -B machines are not interchangeable. If problems arise, delete the NVRAM file.

Venix 86-R (BSW) is working, just follow https://github.com/bsdimp/venix/blob/master/doc/MESS-RB-INSTALL.md

CPM 2.1 / DOS2.11 / DOS 3.x / diag disks boot. UCSD systems (fort_sys, pas_sys) boot, but expect 4 QD drives
  loaded with disks (reassign slots, reset and mount three empty 400 K images before startup at #2, #3, #4).

It is possible to boot DOS 3.10 from floppy A: and later use a hard disk attached to E:.

NB.: a single hard disk (5 - 67 MB, 512 byte sectors) may be attached before startup. It should remain there
until shutdown. "Hot swapping" wasn't possible on the original system (our GUI just doesn't forbid it).

To create a DEC RD50/ST506 compatible image (153 cylinders, 4 heads, 16 sectors, standard 512 byte sectors) enter
>chdman createhd -c none -chs 153,4,16 -ss 512 -o RD50_ST506.chd
NOTE: use -c none parameter for no compression. No more than 8 heads or 1024 cylinders.

Some BUGS remain: BIOS autoboot doesnt work at all. Booting from a properly formatted winchester with "W" works.

CTRL-SETUP (soft reboot) always triggers ERROR 19 (64 K RAM err.). One explanation is that ZFLIP/ZRESET is
handled wrongly, so shared mem. just below $8000 is tainted by Z80 stack data. A reentrance problem?

Occassionally, ERROR 13 -keyboard stuck- appears (for reasons yet unknown).


CORVUS HARD DISK
----------------
Up to 4 Corvus Disks with up to 20 MB each can be emulated (to be mounted as hard disks 2 - 5).
MS DOS 2.x and CP/M v2.x were once supported, but are untested (in part because no binary drivers have survived).

To get a Corvus 11 drive up and running under CP/M 1.x, you'll need drcdutil.td0 from Donald Maslin's Archive.

First, create a 11 MB hard disk:
>Chdman createhd -c none -chs 306,4,20 -ss 512 -o CORVUS11.chd
[ -chs 306,2,20 for the 6 MB model and  -chs 306,6,20 for the 20 MB type ]

Then make a copy of your CP/M 86-80 V1.x boot disk. This copy must be patched to make the Corvus hard drive usable!
With 'drcdutil.td0' mounted in A: and a write enabled (non TeleDisk) image of CPM 1.x in B: type:
b:>SUBMIT A:hinstall

This replaces the following CP/M files on B:
   B:Z80CCP.SYS  <- A:HZ80CCP.SYS
   B:Z80.SYS     <- A:HZ80.SYS
   B:PRMTVPV.SYS <- A:HPRMTVPV.SYS

Due to a missing drive specification in HINSTALL.SUB, the last PIP must be invoked manually:
b:>PIP B:PRMTVPVT.SYS=A:HPRMTVPV.SYS[V]

Finally, boot from the newly patched CP/M disk and type CLINK2TN (a step necessary after each cold boot).
CLINK2TN can only be used together with a Corvus 11 MB hard disk. It needs a patched CP/M 1.x disk and won't run on CP/M 2.x.
[ use CLINK2FV for the 6 MB model and CLINK2TW for the 20 MB type ]

Two steps are needed to initialize the new disk:
Step 1: invoke PUTGET, then press "f". Enter "Drive no: 1", "HEX BYTE? e5", "Starting disc address?  2320", "Number of Sectors? 64"
Step 2: invoke PUTGET, then press "f". Enter "Drive no: 1", "HEX BYTE? e5", "Starting disc address?  48592", "Number of Sectors? 64"
Done.

Required steps vary with 5 and 20 MB models (look into the *.DOC files in DRCDUTIL.TD0 / CLINK86.A86 / DRIVEL.COM).
Parameters for initialization can be taken from Chapter 2 of the Disk System Installion Guide for TRS-80 II (same type H drives).


COLOR GRAPHICS OPTION: see bus/rainbow100/pc100gfx.cpp


CURRENTY UNEMULATED
-------------------
(a) the serial printer on port B prints garbage. It is worth to mention that port B relies on XON/XOFF,
    while DTR_L (CTS B) means 'printer ready'. There is also a ROM patch in place...

(b1) LOOPBACK circuit not emulated (used in startup tests).

(b2) system interaction tests HALT Z80 CPU at location $0211 (forever). Boot the RX50 diag.disk
 to see what happens (key 3 - individual tests, then 12 - system interaction). Uses LOOPBACK too?

(c) arbitration chip (E11; in 100-A schematics or E13 in -B) is dumped, but yet unemulated.
It is a 6308 OTP ROM (2048 bit, 256 x 8) used as a lookup table (LUT) with the address pins (A)
used as inputs and the data pins (D) as output.

Plays a role in DMA access to lower memory (limited to 64 K; Extended communication option only).
Arbiter is also involved in refresh and shared memory contention (affects Z80/8088 CPU cycles).

=> INPUTS on E13 (PC-100 B):

SH5 RF SH REQ H   -> Pin 19 (A7) shared memory request / refresh ?
     1K -> +5 V   -> Pin 18 (A6) < UNUSED >
SH 2 BDL ACK (L)  -> Pin 17 (A5) BUNDLE OPTION: IRQ acknowledged
SH 2 NONSHRCYC H  -> Pin 5 (A4) unshared memory cycle is in progress
SH 2 PRECHARGE H  -> Pin 4 (A3)
SH 2 SHMUX 88 ENB -> Pin 3 (A2) shared memory
SH2 DO REFRESH H  -> Pin 2 (A1) indicates that extended memory must be refreshed -> on J6 as (L)
SH10 BDL REQ (L)  -> Pin 1 (A0) BUNDLE OPTION wishes to use shared memory

HARDWARE UPGRADES WORTH EMULATING (should be implemented as SLOT DEVICES):
* Extended communication option (occupies BUNDLE_OPTION 1 + 2)  REFERENCE: AA-V172A-TV + Addendum AV-Y890A-TV.
Two ports, a high-speed RS-422 half-duplex interface (port A) + lower-speed RS-423 full/half-duplex interface
with modem control (port B). A 5 Mhz. 8237 DMA controller transfers data into and out of shared memory (not: optional RAM).

Uses SHRAM, SHMA, BDL SH WR L, NONSHARED CYCLE. Implementation requires DMA and arbitration logic (using dump of E11/E13 ?).
Can't be added if RD51 hard disk controller present (J4 + J5). For programming info see NEWCOM1.DOC (-> RBETECDOC.ZIP).

* ( NO DUMP YET ) PC CHARACTER SET (Suitable Solutions?). Supported by IBM PC software emulator named CodeBlue (see 3.1 patch)

* ( NO DUMP YET ) TECHNICAL CHARACTER SET (TCS; available for Rainbow 100, 100B, 100+; $95 from DEC)
Source: price list of a DEC reseller.
Contains 94 graphic characters from $A1 - $FE, including symbols and characters used in technical applications,
 see http://support.attachmate.com/techdocs/1184.html and http://vt100.net/charsets/technical.html

* 8087  Numerical Data Coprocessor daughterboard.       REFERENCE: EK-PCNDP-IN-PRE
Daughterboard, to be plugged into the expansion port where the memory expansion card usually sits (J6).
If a memory adapter board is present, it has to be plugged into a connector atop the 8087 copro board.
The 8088 is put into the CPU socket on the coprocessor board.
SOFTWARE: MATH test on 'Design Maturity Diagnostics'; AutoCad, TurboPascal and Fortran.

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
#include "vtvideo.h"

#include "machine/wd_fdc.h"
#include "formats/rx50_dsk.h"
#include "imagedev/floppy.h"

#include "imagedev/harddriv.h"
#include "machine/wd2010.h"
#include "machine/corvushd.h"

#include "machine/z80sio.h"
#include "bus/rainbow100/graphics.h"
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

#include "machine/ds1215.h"
#include "emupal.h"
#include "screen.h"

#include "rainbow.lh" // BEZEL - LAYOUT with LEDs for diag 1-7, keyboard 8-11 and floppy 20-23


namespace {

#define RD51_MAX_HEAD 8
#define RD51_MAX_CYLINDER 1024
#define RD51_SECTORS_PER_TRACK 17

#define RTC_ENABLED
// Tested drivers (from Suitable Solutions distribution disk and Latrobe archive), preferred first -
// File.........Version / author ------------------- YY/YYYY ----- Read only RTC_BASE ---- Platform
// RBCLIK21.COM Author: Vincent Esser. With source.. 4 digits (Y2K)..Y.......$fc000/fe000..100-B (default cfg.)
// CLIKA.COM .. V1.03A (C) 1987 Suitable Solutions.. 2 digits........N (*)...$ed000........100-A
// CLIKCLOK.COM V1.01 (C) 1986,87 Suitable Solutions 2 digits........N (*)...$fc000/fe000..100-B (default   " )
// CLIKF4.COM . V1.0  (C) 1986 Suitable Solutions... 2 digits........N (*)...$f4000........100-B (alternate " )
// (*)   Time or date changes are not persistent in emulation. To prove the setter works, changes are logged.

// (Y2K) DS1315 unit only holds 2 digits, so Vincent Esser's freeware employs a windowing technique.
//       While Suitable's DOS 3.10 accepts dates > 2000, don't take that for granted with software from the 80s.
//  Model B can have an RTC mapped at 0xF4000 instead - ClikClok V1.0 / CLIKF4.COM

// ----------------------------------------------------------------------------------------------
// Power good signal from the PSU (AC_OK), a guess:
#define MS_TO_POWER_GOOD 350

// ----------------------------------------------------------------------------------------------
#define LK201_TAG   "lk201"
#define FD1793_TAG  "fd1793x"

#define INVALID_DRIVE 255
#define MAX_FLOPPIES 4


class rainbow_base_state : public driver_device
{
public:
	rainbow_base_state(const machine_config &mconfig, device_type type, const char *tag) :
		driver_device(mconfig, type, tag),

		m_inp1(*this, "W13"),
		m_inp2(*this, "W14"),
		m_inp3(*this, "W15"),
		m_inp4(*this, "W18"),
		m_inp5(*this, "DEC_HARD_DISK"), // DO NOT CHANGE ORDER
		m_inp6(*this, "CORVUS_HARD_DISKS"), // DO NOT CHANGE ORDER
		m_mono_type(*this, "MONO_MONITOR_TYPE"),
		m_inp10(*this, "J17"),
		m_inp11(*this, "CLIKCLOK"),
		m_monitor_config(*this, "MONITOR_CONFIGURATION"),

		m_crtc(*this, "vt100_video"),

		m_i8088(*this, "maincpu"),
		m_z80(*this, "subcpu"),
		m_ram(*this, "ram"),

		m_fdc(*this, FD1793_TAG),
		m_floppies(*this, FD1793_TAG ":%u", 0U),
		m_hdc(*this, "hdc"),
		m_corvus_hdc(*this, "corvus"),

		m_mpsc(*this, "mpsc"),
		m_dbrg(*this, "dbrg"),
		m_diag_clock(*this, "diag_clock"),
		m_comm_port(*this, "comm"),
		m_printer_port(*this, "printer"),

		m_kbd8251(*this, "kbdser"),
		m_lk201(*this, LK201_TAG),

		m_p_ram(*this, "p_ram"),

		m_p_vol_ram(*this, "vol_ram"),
		m_p_nvram(*this, "nvram"),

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

	TIMER_CALLBACK_MEMBER(command_tick);
	TIMER_CALLBACK_MEMBER(watchdog_tick);
	void update_watchdog();
	void dc012_w(offs_t offset, uint8_t data);
	TIMER_CALLBACK_MEMBER(head_load_tick);
	void hld_w(int state);
	void update_head_load();
	bool drive_ready() const;
	void update_drive_ready();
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

	uint8_t share_z80_r(offs_t offset);
	uint8_t share_z80_m1_r(offs_t offset);
	void share_z80_w(offs_t offset, uint8_t data);

	// 'RD51' MFM CONTROLLER (WD1010) *************************************
	uint8_t hd_csr_r();
	void hd_csr_w(uint8_t data);
	uint8_t hd_status_60_r(); // TRI STATE DATA PORT (R/W)
	void hd_status_60_w(uint8_t data);

	uint8_t hd_status_68_r(); // EXTRA REGISTER 0x68 (R/W 8088)
	void hd_status_68_w(uint8_t data);

	uint8_t hd_status_69_r(); // EXTRA REGISTER 0x69 (R/- 8088)

	void bundle_irq(int state);
	void hdc_bdrq(int state);  // BUFFER DATA REQUEST (FROM WD)
	void hdc_bcr(int state);   // BUFFER COUNTER RESET (FROM WD)

	void hdc_step(int state);
	void hdc_direction(int state);

	void hdc_read_sector(int state);
	void hdc_write_sector(int state);

	int hdc_drive_ready();
	int hdc_write_fault();

	uint8_t corvus_status_r();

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

	uint8_t rtc_reset();
	uint8_t rtc_enable();

	void mpsc_irq(int state);
	void comm_bitrate_w(uint8_t data);
	void printer_bitrate_w(uint8_t data);
	void bitrate_counter_w(uint8_t data);
	void diag_clock_w(int state);
	void update_diag_loopback();
	void update_test();
	void prt_rts_w(int state);

	void comm_txd_w(int state);
	void comm_rcv_w(int state);
	void prt_txd_w(int state);
	void prt_rcv_w(int state);
	void kbd_rcv_w(int state);
	void update_rxd();
	void dbrg_fr_w(int state);
	void dbrg_ft_w(int state);

	uint32_t screen_update_rainbow(screen_device &screen, bitmap_ind16 &bitmap, const rectangle &cliprect);
	IRQ_CALLBACK_MEMBER(irq_callback);
	IRQ_CALLBACK_MEMBER(z80_acknowledge_irq);

	TIMER_DEVICE_CALLBACK_MEMBER(hd_motor_tick);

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

	required_ioport m_inp1;
	required_ioport m_inp2;
	required_ioport m_inp3;
	required_ioport m_inp4;
	required_ioport m_inp5;
	required_ioport m_inp6;
	required_ioport m_mono_type;
	required_ioport m_inp10;
	required_ioport m_inp11;
	required_ioport m_monitor_config;
	required_device<rainbow_video_device> m_crtc;
	required_device<cpu_device> m_i8088;
	required_device<cpu_device> m_z80;
	required_device<ram_device> m_ram;

	required_device<fd1793_device> m_fdc;
	required_device_array<floppy_connector, 4> m_floppies;
	optional_device<wd2010_device> m_hdc;

	required_device<corvus_hdc_device> m_corvus_hdc;

	required_device<upd7201_device> m_mpsc;
	required_device<com8116_003_device> m_dbrg;
	required_device<clock_device> m_diag_clock;
	required_device<rs232_port_device> m_comm_port;
	required_device<rs232_port_device> m_printer_port;

	required_device<i8251_device> m_kbd8251;
	required_device<lk201_device> m_lk201;
	required_shared_ptr<uint8_t> m_p_ram;
	required_shared_ptr<uint8_t> m_p_vol_ram;
	required_shared_ptr<uint8_t> m_p_nvram;

	required_device<rainbow_graphics_slot_device> m_graphics;

	output_finder<2> m_digits;
	output_finder<7> m_leds;
	output_finder<4> m_driveleds;

	void raise_8088_irq(int ref);
	void lower_8088_irq(int ref);

	void update_mpsc_irq();
	int m_mpsc_irq;
	int m_prt_rts;

	// inputs of the port loopback multiplexers
	uint8_t m_comm_txd = 1, m_comm_rcv = 1;
	uint8_t m_prt_txd = 1, m_prt_rcv = 1;
	uint8_t m_kbd_txd = 1, m_kbd_rcv = 1;
	void update_8088_irqs();

	void update_bundle_irq(); // RD51 or COMM.OPTION!
	int do_write_sector();
	void hdc_buffer_counter_reset();
	void hdc_csr_access();
	TIMER_CALLBACK_MEMBER(hdc_brdy_tick);
	void hdc_reset();

	harddisk_image_device *rainbow_hdc_file(int ref);

	bool m_onboard_video_selected;   // (internal switch, on board video to mono out)
	bool m_screen_blank;

	int m_int88;
	int m_intz80;

	bool m_zflip;                   // Z80 alternate memory map with A15 inverted
	bool m_z80_halted;
	int  m_z80_diskcontrol;         // retains values needed for status register

	uint8_t m_printer_bitrate;

	bool m_kbd_tx_ready, m_kbd_rx_ready;
	int m_KBD;

	uint8_t m_diagnostic;

	uint8_t m_z80_private[0x800];     // Z80 private 2K
	uint8_t m_z80_mailbox, m_8088_mailbox;

	void update_kbd_irq();

	int m_present_drive;
	floppy_image_device *m_floppy;

	uint8_t m_irq_high;
	uint8_t m_i8088_int_vector;
	uint32_t m_irq_mask;

	int m_bdl_irq;
	int m_hdc_buf_offset;
	bool m_hdc_drq_latch;
	emu_timer *m_hdc_brdy_timer;

	bool m_hdc_index_latch;
	bool m_hdc_step_latch;
	int m_hdc_direction;
	bool m_hdc_write_gate;

	bool m_hdc_drive_ready;
	bool m_hdc_write_fault;

	uint8_t m_hdc_buffer[2048];

	bool m_power_good;
	emu_timer   *cmd_timer;
	emu_timer   *m_watchdog_timer;
	bool m_watchdog_enabled;
	bool m_watchdog_running;
	bool m_vert_int;
	emu_timer   *switch_off_timer;
	emu_timer   *m_head_load_timer;
	bool m_head_load;
	bool m_hld;

	const int vectors[9] = { 0x27, 0x26, 0x25, 0x24, 0x23, 0x22, 0x21, 0x20, 0x02 };

	const int comm_rates[16] = { 50,75,110,134,150,200,300,600,1200,1800,2000,2400,3600,4800,9600,19200 };
};

class rainbow_modela_state : public rainbow_base_state
{
public:
	rainbow_modela_state(const machine_config &mconfig, device_type type, const char *tag) :
		rainbow_base_state(mconfig, type, tag),
		m_rtc(*this, "rtc")
	{
	}

	void rainbow_modela(machine_config &config);

private:
	virtual void machine_reset() override ATTR_COLD;

	void rainbow8088_map(address_map &map) ATTR_COLD;
	void rainbow8088_io(address_map &map) ATTR_COLD;

	void ext_ram_w(offs_t offset, uint8_t data);
	uint8_t rtc_r(offs_t offset);
	void rtc_w(offs_t offset, uint8_t data);
	void irq_hi_w(int state);
	uint8_t system_parameter_r();

	required_device<ds1215_device> m_rtc;
};

class rainbow_modelb_state : public rainbow_base_state
{
public:
	rainbow_modelb_state(const machine_config &mconfig, device_type type, const char *tag) :
		rainbow_base_state(mconfig, type, tag),
		m_rtc(*this, "rtc")
	{
	}

	void rainbow_modelb(machine_config &config);

private:
	virtual void machine_reset() override ATTR_COLD;

	void rainbow8088_map(address_map &map) ATTR_COLD;
	void rainbow8088_io(address_map &map) ATTR_COLD;

	void ext_ram_w(offs_t offset, uint8_t data);
	uint8_t rtc_r(offs_t offset);
	void irq_hi_w(int state);
	uint8_t system_parameter_r();

	required_device<ds1216e_device> m_rtc;
};

void rainbow_base_state::floppy_formats(format_registration &fr)
{
	// this order is important as there is a DS 40track 400KB pc format that is the same size as the SS 80track rx50 format
	fr.add(FLOPPY_RX50IMG_FORMAT);
	fr.add_pc_formats();
}

static void rainbow_floppies(device_slot_interface &device)
{
	device.option_add("525qd", FLOPPY_525_QD); // QD means 80 tracks with DD data rate (single or double sided).
	device.option_add("525dd", FLOPPY_525_DD); // mimic a 5.25" PC (40 track) drive. Requires IDrive5.SYS.
	device.option_add("35dd", FLOPPY_35_DD); // mimic 3.5" PC drive (720K, double density). Use Impdrv3.SYS.
	device.option_add("525ssdd", FLOPPY_525_SSDD); // to read a single sided, (160K) PC-DOS 1 disk with MediaMaster
}

void rainbow_base_state::machine_start()
{
	m_power_good = false; // Simulate AC_OK signal from power supply.
	m_watchdog_timer = timer_alloc(FUNC(rainbow_base_state::watchdog_tick), this);
	m_watchdog_enabled = m_watchdog_running = m_vert_int = false;
	save_item(NAME(m_watchdog_enabled));
	save_item(NAME(m_watchdog_running));
	save_item(NAME(m_vert_int));

	cmd_timer = timer_alloc(FUNC(rainbow_base_state::command_tick), this);
	cmd_timer->adjust(attotime::from_msec(MS_TO_POWER_GOOD));

	switch_off_timer = timer_alloc(FUNC(rainbow_base_state::switch_off_tick), this);
	switch_off_timer->adjust(attotime::from_msec(10));

	m_hdc_brdy_timer = timer_alloc(FUNC(rainbow_base_state::hdc_brdy_tick), this);

	m_head_load_timer = timer_alloc(FUNC(rainbow_base_state::head_load_tick), this);
	m_floppy = nullptr;
	m_present_drive = INVALID_DRIVE;
	m_z80_diskcontrol = 0;
	m_head_load = false;
	m_hld = false;
	save_item(NAME(m_head_load));
	save_item(NAME(m_hld));

	m_screen_blank = false;

	auto *printer_port = subdevice<rs232_port_device>("printer");
	printer_port->write_dtr(0);
	printer_port->write_rts(0);

	m_prt_rts = 1;
	save_item(NAME(m_prt_rts));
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

#ifdef RTC_ENABLED
	// *********************************** / DS1315 'PHANTOM CLOCK' IMPLEMENTATION FOR 'DEC-100-A' ***************************************
	map(0xed000, 0xed000).r(FUNC(rainbow_modela_state::rtc_r));
	map(0xed0fe, 0xed0ff).w(FUNC(rainbow_modela_state::rtc_w));
	// *********************************** / DS1315 'PHANTOM CLOCK' IMPLEMENTATION FOR 'DEC-100-A' ***************************************
#endif
}

// DEC-100-B probes until a 'flaky' area is found (BOOT ROM around F400:0E04).
// It is no longer possible to key in the RAM size from within the 100-B BIOS.
void rainbow_modelb_state::rainbow8088_map(address_map &map)
{
	rainbow8088_base_map(map);
	map(0x00000, 0xdffff).rw(FUNC(rainbow_modelb_state::ext_ram_r), FUNC(rainbow_modelb_state::ext_ram_w));

#ifdef RTC_ENABLED
	// *********************************** / DS1315 'PHANTOM CLOCK' IMPLEMENTATION FOR 'DEC-100-B' ***************************************
	// No address space needed ( -> IRQs must be disabled to block ROM accesses during reads ).
	map(0xfc000, 0xfe104).r(FUNC(rainbow_modelb_state::rtc_r));
	// *********************************** / DS1315 'PHANTOM CLOCK' IMPLEMENTATION FOR 'DEC-100-B' ***************************************
#endif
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
	// X X o o Communication Option----- X
	// o X o o RD51 hard disk controller X --------- (X = SELECT)
	// ===========================================================
	// 0x20 -> 0x2f ***** EXTENDED COMM. OPTION / Option Select 1.
	// See boot rom @1EA6: 0x27 (<- RESET EXTENDED COMM OPTION  )

	// Corvus B/H harddisk controller (incompatible with EXT.COMM OPTION):
	map(0x20, 0x20).rw(m_corvus_hdc, FUNC(corvus_hdc_device::read), FUNC(corvus_hdc_device::write));
	map(0x21, 0x21).r(FUNC(rainbow_base_state::corvus_status_r));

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
	map(0x60, 0x67).rw(m_hdc, FUNC(wd2010_device::read), FUNC(wd2010_device::write)).mirror(0x100);
	map(0x68, 0x68).rw(FUNC(rainbow_base_state::hd_status_68_r), FUNC(rainbow_base_state::hd_status_68_w));
	map(0x69, 0x69).r(FUNC(rainbow_base_state::hd_status_69_r));
	// ===========================================================
	// THE RD51 CONTROLLER: WD1010AL - 00 (WDC '83)
	// + 2 K x 8 SRAM (SY2128-4 or Japan 8328) 21-17872-01
	// + 74(L)Sxxx glue logic (drive/head select, buffers etc.)
	// + 10 Mhz Quartz (/2)
	// SERVICE JUMPERS (not to be removed for normal operation):
	//   JUMPER "W1" : bridge between 10 Mhz master clock and board
	//   JUMPER "W2" : bridges SYNC within Read Data Circuit
	//   JUMPER "W3" : bridges 'drive read data' (from hard disk)
	// Later RD51 boards (> '83 week 28 ?) have no jumpers at all.
	// ===========================================================
	// DEC RD TYPE (MByte) CYL ---- HEADS ---- MODEL (typical)
	// DEC RD50 (5 Mbyte): 153 cyl. 4 heads -- ST506
	// DEC RD51(10 Mbyte); 306 cyl. 4 heads -- ST412
	// DEC RD31(20 Mbyte); 615 cyl. 4 heads -- ST225
	// DEC RD52(32 Mbyte); 512 cyl. 8 heads -- Q540  [!]
	// DEC RD32(40 Mbyte); 820 cyl. 6 heads -- ST251 [!]
	// DEC RD53(67 Mbyte); 1024 cyl.8 heads -- 1325  [!]
	// [!] More than 4 heads. Prepare with WUTIL and / or DSKPREP.

	// SIZE RESTRICTIONS
	// * HARDWARE:
	//      WD1010 controller has a built-in limit of 8 heads / 1024 cylinders.
	// * BOOT LOADERS:
	//   - the DEC boot loader (and FDISK from DOS 3.10) initially allowed a maximum hard disc size of 20 MB.
	//   - the custom boot loader that comes with 'WUTIL 3.2' allows 117 MB and 8 surfaces.
	// * SOFTWARE:
	//   - MS-DOS 2 allows a maximum partition size of 16 MB (sizes > 15 MB are incompatible to DOS 3)
	//     [ no more than 4 partitions of 8 MB size on one hard disk possible ]
	//   - MS-DOS 3 - and Concurrent CPM - have a global 32 MB (1024 cylinder) limit
	//   - a CP/M-86-80 partition can have up to 8 MB (all CP/M partitions together must not exceed 10 MB)
	// ===========================================================
	// 0x70 -> 0x7f ***** Option Select 4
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
	map(0x0000, 0xffff).rw(FUNC(rainbow_base_state::share_z80_r), FUNC(rainbow_base_state::share_z80_w));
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

	// EXT.COMM.card -or- RD51 HD. controller (marketed later).
	PORT_START("DEC_HARD_DISK") // BUNDLE_OPTION
	PORT_DIPNAME(0x01, 0x00, "DEC HARD DISK (#1)") PORT_TOGGLE
	PORT_DIPSETTING(0x00, DEF_STR(Off))
	PORT_DIPSETTING(0x01, DEF_STR(On))

	PORT_START("CORVUS_HARD_DISKS")
	PORT_DIPNAME(0x01, 0x00, "CORVUS HARD DISKS (#2 to #5)") PORT_TOGGLE
	PORT_DIPSETTING(0x00, DEF_STR(Off))
	PORT_DIPSETTING(0x01, DEF_STR(On))

	PORT_START("CLIKCLOK") // DS1315 RTC
	PORT_DIPNAME(0x01, 0x00, "REAL TIME CLOCK (CLIKCLOK)") PORT_TOGGLE
	PORT_DIPSETTING(0x00, DEF_STR(Off))
	PORT_DIPSETTING(0x01, DEF_STR(On))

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
	// 'F3' (in partial emulation) here replaces 'CTRL-SETUP' (soft reboot on an original Rainbow)
	// FIXME: BIOS reports error 19 when CTRL-SETUP is pressed (Z80 or flags aren't fully reset then?)
	popmessage("Reset");

	m_watchdog_enabled = false;
	update_watchdog();

	//  *********** HARD DISK CONTROLLERS...
	address_space &io = m_i8088->space(AS_IO);
	if (m_inp5->read() == 0x01) // ...PRESENT?
	{
		// Install 8088 read / write handler
		io.unmap_readwrite(0x60, 0x60);
		io.install_read_handler(0x60, 0x60, read8smo_delegate(*this, FUNC(rainbow_base_state::hd_status_60_r)));
		io.install_write_handler(0x60, 0x60, write8smo_delegate(*this, FUNC(rainbow_base_state::hd_status_60_w)));

		io.install_read_handler(0x67, 0x67, read8smo_delegate(*this, FUNC(rainbow_base_state::hd_csr_r)));
		io.install_write_handler(0x67, 0x67, write8smo_delegate(*this, FUNC(rainbow_base_state::hd_csr_w)));

		hdc_reset();
		m_hdc_drive_ready = true;
		m_hdc_write_fault = false;

		harddisk_image_device *local_hard_disk;
		local_hard_disk = rainbow_hdc_file(0); // one hard disk for now.

		m_leds[0] = 0;
		switch_off_timer->adjust(attotime::from_msec(500));

		if (local_hard_disk)
		{
			const auto &info = local_hard_disk->get_info();
			m_leds[0] = 1;

			uint32_t max_sector = (info.cylinders) * (info.heads) * (info.sectors);
			popmessage("DEC %u (%3.2f) MB HARD DISK MOUNTED.\nGEOMETRY: %d HEADS (1..%d ARE OK).\n%d CYLINDERS (151 to %d ARE OK).\n%d SECTORS / TRACK (up to %d ARE OK). \n%d BYTES / SECTOR (128 to 1024 ARE OK).\n",
					   max_sector * info.sectorbytes / 1000000,
					   (float)max_sector * (float)info.sectorbytes / 1048576.0f,
					   info.heads, RD51_MAX_HEAD,
					   info.cylinders, RD51_MAX_CYLINDER,
					   info.sectors, RD51_SECTORS_PER_TRACK,
					   info.sectorbytes);
		}
	}

	if (m_inp6->read() == 0x00) // Unmap port if Corvus not present
			io.unmap_readwrite(0x20, 0x20);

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
	m_KBD = 0;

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

// Simulate AC_OK signal (power good) and RESET after ~ 108 ms.
TIMER_CALLBACK_MEMBER(rainbow_base_state::command_tick)
{
	m_power_good = true;
	logerror("**** POWER GOOD ****\n");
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
	m_leds[1] = 1;  // 1 = OFF (One of the CPU LEDs as drive LED for Corvus HD)
}

uint32_t rainbow_base_state::screen_update_rainbow(screen_device &screen, bitmap_ind16 &bitmap, const rectangle &cliprect)
{
	static int old_monitor;

	uint8_t const monitor = m_graphics->monitor();

	if (monitor != old_monitor)
	{
		old_monitor = monitor;
		if (monitor == rainbow_graphics_slot_device::MONITOR_MONO)
			popmessage("MONOCHROME MONITOR");
		if (monitor == rainbow_graphics_slot_device::MONITOR_COLOR)
			popmessage("COLOR MONITOR");
		if (monitor == rainbow_graphics_slot_device::MONITOR_DUAL)
			popmessage("DUAL MONITOR");
	}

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
				m_i8088_int_vector = vectors[i] | m_irq_high;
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
	bool const wait = BIT(m_diagnostic, 4) && !m_prt_rts && !m_mpsc_irq;
	m_i8088->set_input_line(INPUT_LINE_TEST, wait ? 0 : 1);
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
	logerror("\n(COMM.) receive bitrate = %d ($%02x)\n", comm_rates[data & 0x0f] , data & 0x0f);

	m_dbrg->stt_w( ((data & 0xf0) >> 4) );
	logerror("(COMM.) transmit bitrate = %d ($%02x)\n", comm_rates[((data & 0xf0) >> 4)] ,(data & 0xf0) >> 4);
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

void rainbow_base_state::comm_txd_w(int state)
{
	m_comm_txd = state;
	m_comm_port->write_txd(state);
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
	m_printer_port->write_txd(state);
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
	// Opcode fetches from shared memory have one extra wait state (PC100-B specification, 3.1.5.2).
	// Those due to contention with the 8088 and the refresh are not emulated.
	bool const sram = m_zflip ? ((offset & 0xf800) == 0x8000) : (offset < 0x800);
	if (!sram && !machine().side_effects_disabled())
		m_z80->adjust_icount(-1);

	return share_z80_r(offset);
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

void rainbow_modela_state::ext_ram_w(offs_t offset, uint8_t data)
{
	if (offset < m_ram->size())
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

// ------------------------ClikClok (for 100-A; DS1315) ------------------------------------------
// Version for 100-A plugs into NVRAM chip socket. There is a socket on the ClikClok for the NVRAM

// Requires a short program from the Suitable Solutions ClikClok distribution disk (CLIKA.COM)
// - also needed to set time/date (*).                   Reads $ed000, writes ed0fe/ed0ff.
void rainbow_modela_state::rtc_w(offs_t offset, uint8_t data)
{
	if (m_inp11->read() == 0x01) // if enabled...
	{
		if (m_rtc->ceo_r())
		{
			m_rtc->write(offset & 0x01);

			return;
		}

		m_rtc->write(offset & 0x01);
	}

	m_p_vol_ram[0xfe + offset] = data;  // Poke value into VOL_RAM.
}

// ------------------------ClikClok (for 100-B; DS1315)  ------------------------------------------------
// Add-on hardware, occupies one of the EPROM sockets of the 100-B. TODO: check address decoders on board
// Requires CLIKCLOK.COM or RBCLIK21.COM (freeware from Latrobe).                       Uses FC000/FE000.
uint8_t rainbow_modela_state::rtc_r(offs_t offset)
{
	if (m_inp11->read() == 0x01) // if enabled...
	{
		if (offset == 0x00) // read time/date from 0xED000 (ClikClok for 100-A)
		{
			if (m_rtc->ceo_r())
				return m_rtc->read();
			else
				m_rtc->read();
		}
	}

	return m_p_vol_ram[offset];  // return volatile RAM
}

uint8_t rainbow_modelb_state::rtc_r(offs_t offset)
{
	if (m_inp11->read() == 0x01) // if enabled...
	{
		if (m_rtc->ceo_r())
			return m_rtc->read(offset);
		else
			m_rtc->read(offset);
	}

	uint8_t *rom = memregion("maincpu")->base();
	return rom[0xfc000 + offset];  // return ROM
}
// ------------------------/ ClikClok (for model B; DS1315)  -------------------------------


// --------------------------------- Corvus (B/H)  -----------------------------------------
// PORT 0x21 : Corvus status register (ready / direction)
uint8_t rainbow_base_state::corvus_status_r()
{
	if (m_inp6->read() == 0) // Corvus controller
	{
		popmessage("Corvus controller invoked - but switched OFF.\nCheck DIP and perform a reset.\n\nIncompatible software also triggers this warning (illegal access to port $21)");
		return 0;
	}
	else
	{
		m_leds[1] = 0;
		switch_off_timer->adjust(attotime::from_msec(500));

		uint8_t status = m_corvus_hdc->status_r();
		uint8_t data = BIT(status, 7); // 0x80 BUSY (Set = Busy, Clear = Ready)
		data |= BIT(status, 6) << 1; // 0x40 DIR. (Controller -> Host, or Host->Controller)
		return data;
	}
}
// ---------------------------------/ Corvus (B/H)  ----------------------------------------


// ---------------------------- RD51 HARD DISK CONTROLLER ----------------------------------
static const int SECTOR_SIZES[4] = { 256, 512, 1024, 128 };

void rainbow_base_state::hdc_reset()
{
//  logerror(">> HARD DISC CONTROLLER RESET <<\n");
	m_hdc->reset();

	m_hdc_brdy_timer->adjust(attotime::never);
	m_hdc_drq_latch = false;
	m_bdl_irq = 0;
	update_bundle_irq(); // reset INTRQ

	m_hdc_buf_offset = 0;
	m_hdc_direction = 0;

	m_hdc->buffer_ready(false);
	m_hdc_write_gate = false;

	m_hdc_step_latch = false;
	m_hdc_index_latch = false;
}

// Return 'hard_disk_file' object for harddisk 1 (fixed).
// < nullptr if geometry is insane or other errors occured >
harddisk_image_device *rainbow_base_state::rainbow_hdc_file(int drv)
{
	m_hdc_drive_ready = false;

	if (m_inp5->read() != 0x01) // ...PRESENT?
		return nullptr;

	if (drv != 0)
		return nullptr;

	harddisk_image_device *img = dynamic_cast<harddisk_image_device *>(subdevice("decharddisk1"));

	if (!img)
		return nullptr;

	if (!img->exists())
		return nullptr;

	const auto &info = img->get_info();

	// MFM ALLOWS UP TO 17 SECTORS / TRACK.
	// CYLINDERS: 151 (~ 5 MB) to 1024 (max. cylinders on WD1010 controller)
	if (((info.sectors <= RD51_SECTORS_PER_TRACK)) &&
		((info.heads >= 1) && (info.heads <= RD51_MAX_HEAD)) &&            // HEADS WITHIN 1...8
		((info.cylinders > 150) && (info.cylinders <= RD51_MAX_CYLINDER)))
	{
		m_hdc_drive_ready = true;
		return img;  // HAS SANE GEOMETRY
	}
	else
	{
		uint32_t max_sector = info.cylinders * info.heads * info.sectors;
		popmessage("DEC %u (%3.2f) MB HARD DISK REJECTED.\nGEOMETRY: %d HEADS (1..%d ARE OK).\n%d CYLINDERS (151 to %d ARE OK).\n%d SECTORS / TRACK (up to %d ARE OK). \n%d BYTES / SECTOR (128 to 1024 ARE OK).\n",
					max_sector * info.sectorbytes / 1000000,
					(float)max_sector * (float)info.sectorbytes / 1048576.0f,
					info.heads, RD51_MAX_HEAD,
					info.cylinders, RD51_MAX_CYLINDER,
					info.sectors, RD51_SECTORS_PER_TRACK,
					info.sectorbytes);
		logerror("<<< === HARD DISK IMAGE REJECTED = (invalid geometry) === >>>\n");
		return nullptr;
	}
}

// LBA sector from CHS
static uint32_t get_and_print_lbasector(device_t *device, const hard_disk_file::info &info, uint16_t cylinder, uint8_t head, uint8_t sector_number)
{
	// LBA_ADDRESS = (C * HEADS + H) * NUMBER_SECTORS + (S - 1)
	uint32_t lbasector = (double)cylinder * info.heads; // LBA : ( x 4 )
	lbasector += head;
	lbasector *= info.sectors;   // LBA : ( x 16 )
	lbasector += (sector_number - 1); // + (sector number - 1)

//  device->logerror(" CYLINDER %u - HEAD %u - SECTOR NUMBER %u (LBA-SECTOR %u) ", cylinder, head, sector_number, lbasector);
	return lbasector;
}

// READ SECTOR (on BCS 1 -> 0 transition)
void rainbow_base_state::hdc_read_sector(int state)
{
	static int last_state;
	int read_status = 1;

	if (!m_hdc_write_gate) // do not read when WRITE GATE is on
	{
		uint8_t sdh = (m_hdc->read(0x06));
		int drv = (sdh & (8 + 16)) >> 3; // get DRIVE from SDH register

		if ((state == 0) && (last_state == 1) && (drv == 0))
		{
			read_status = 2; //          logerror("\nTRYING TO READ");
			m_leds[0] = 0;
			switch_off_timer->adjust(attotime::from_msec(500));

			int hi = (m_hdc->read(0x05)) & 0x07;
			uint16_t cylinder = (m_hdc->read(0x04)) | (hi << 8);
			uint8_t sector_number = m_hdc->read(0x03);

			harddisk_image_device *local_hard_disk = rainbow_hdc_file(0); // one hard disk for now.

			if (local_hard_disk)
			{
				read_status = 3;

				const auto &info = local_hard_disk->get_info();
				read_status = 4;
				m_leds[0] = 1;

				// Pointer to info + C + H + S
				uint32_t lbasector = get_and_print_lbasector(this, info, cylinder, sdh & 0x07, sector_number);

				if ((cylinder <= info.cylinders) &&                          // filter invalid ranges
					(SECTOR_SIZES[(sdh >> 5) & 0x03] == info.sectorbytes)    // may not vary in image!
					)
				{
					read_status = 5;
					if (local_hard_disk->read(lbasector, m_hdc_buffer)) // accepts LBA sector (uint32_t) !
						read_status = 0; //  logerror("...success!\n");
				}
				m_hdc_buf_offset = 0;
				m_hdc->buffer_ready(true);
			} // if valid  (..)

			if (read_status != 0)
			{
				logerror("...** READ FAILED WITH STATUS %u ** (CYLINDER %u - HEAD %u - SECTOR # %u - SECTOR_SIZE %u ) ***\n",
					read_status, cylinder, sdh & 0x07, sector_number, SECTOR_SIZES[(sdh >> 5) & 0x03]
				);
			}

		} //   (on BCS 1 -> 0)

	} // do not read when WRITE GATE is on

	last_state = state;
}


// WRITE SECTOR
// ...IF WRITE_GATE (WG) TRANSITS FROM 1 -> 0

// NO PROVISIONS for  sector sizes != 512 or MULTIPLE DRIVES (> 0) !!!
void rainbow_base_state::hdc_write_sector(int state)
{
	int success = 0;
	static int wg_last;

	if (state == 0)
		m_hdc_write_gate = false;
	else
		m_hdc_write_gate = true;

	int drv = ((m_hdc->read(0x06)) & (8 + 16)) >> 3; // get DRIVE from SDH register

	if (state == 0 && wg_last == 1 && drv == 0)  // Check correct state transition and DRIVE 0 ....
	{
		m_leds[0] = 0;  // (1 = OFF ) =HARD DISK ACTIVITY =
		switch_off_timer->adjust(attotime::from_msec(500));

		if (rainbow_hdc_file(0) != nullptr)
		{
			success = do_write_sector();
			if (success < 88)
				logerror("! SECTOR WRITE (or FORMAT) FAULT !  ERROR CODE %i.\n", success);

			m_hdc_buf_offset = 0;
			m_hdc->buffer_ready(false);
		}

		// CHD WRITE FAILURES  or  UNMOUNTED HARDDSIK TRIGGER A PERMANENT ERROR.
		if (success < 50)
			m_hdc_write_fault = true; // reset only by HDC RESET!
	}

	wg_last = state;  // remember state
}


// Initiated by 'hdc_write_sector' (below)
// - in turn invoked by a WG: 1 -> 0 transit.
// STATUS CODES:
//   0 = DEFAULT ERROR (no HARD DISK FILE ?)
//   10 = CHD WRITE FAILURE (?)

//  50 = SANITY CHECK FAILED (cylinder limit / <> 512 sectors?)

//  88 = (LOW LEVEL) WRITE/FORMAT (sector_count != 1 IGNORED)
//  99 = SUCCESS : SECTOR WRITTEN

// * RELIES * ON THE FACT THAT THERE WILL BE NO MULTI SECTOR TRANSFERS (!)
int rainbow_base_state::do_write_sector()
{
	int feedback = 0; // no error
	m_leds[0] = 0; // ON
	switch_off_timer->adjust(attotime::from_msec(500));

	harddisk_image_device *local_hard_disk = rainbow_hdc_file(0); // one hard disk for now.

	if (local_hard_disk)
	{
		const auto &info = local_hard_disk->get_info();
		feedback = 10;
		m_leds[0] = 1; // OFF

		uint8_t sdh = (m_hdc->read(0x06));

		int hi = (m_hdc->read(0x05)) & 0x07;
		uint16_t cylinder = (m_hdc->read(0x04)) | (hi << 8);

		int sector_number = m_hdc->read(0x03);
		int sector_count = m_hdc->read(0x02); // (1 = single sector)

		if (!(cylinder <= info.cylinders &&                     // filter invalid cylinders
			  SECTOR_SIZES[(sdh >> 5) & 0x03] == info.sectorbytes // 512, may not vary
			  ))
		{
			logerror("...*** SANITY CHECK FAILED (CYLINDER %u vs. info.cylinders %u - - SECTOR_SIZE %u vs. info.sectorbytes %u) ***\n",
					 cylinder, info.cylinders, SECTOR_SIZES[(sdh >> 5) & 0x03], info.sectorbytes);
			return 50;
		}
		// Pointer to info + C + H + S
		uint32_t lbasector = get_and_print_lbasector(this, info, cylinder, sdh & 0x07, sector_number);

		if (sector_count != 1) // ignore all SECTOR_COUNTS != 1
			return 88; // logerror(" - ** IGNORED (SECTOR_COUNT !=1) **\n");

		if (local_hard_disk->write(lbasector, m_hdc_buffer))  // accepts LBA sector (uint32_t) !
			feedback = 99; // success
		else
			logerror("...FAILURE **** \n");

	} // IF hard disk present
	return feedback;
}


uint8_t rainbow_base_state::hd_status_60_r()
{
	int data = m_hdc_buffer[m_hdc_buf_offset];
	//logerror("HARD DISK DISK BUFFER: READ offset %04x | data = %02x\n", m_hdc_buf_offset, data); // ! DO NOT CHANGE ORDER !

	m_hdc_buf_offset = (m_hdc_buf_offset + 1) & 0x7ff; // 11 bit counter
	return data;
}

void rainbow_base_state::hd_status_60_w(uint8_t data)
{
	//logerror("HARD DISK BUFFER: WRITE offset %04x | data = %02x\n", m_hdc_buf_offset, data);

	m_hdc_buffer[m_hdc_buf_offset] = data;
	m_hdc_buf_offset = (m_hdc_buf_offset + 1) & 0x7ff;
}


// Secondary Command / Status Registers(68H) is...
//   (A) a write - only register for commands
//   (B) a read - only register for status signals
// Holds the status of the following signals:
// - 3 hard-wired controller module identification bits.
// - signals from the WD1010 chip,
// - disk drive(latched status signals)
uint8_t rainbow_base_state::hd_status_68_r()
{
	// (*) Bits 5-7 : HARD WIRED IDENTIFICATION BITS, bits 5+7 = 1 and bit 6 = 0  (= 101 f?r RD51 module)
	int data = 0xe0; // 111 gives DRIVE NOT READY (when W is pressed on boot screen)
	if (m_inp5->read() == 0x01 && rainbow_hdc_file(0) != nullptr)
		data = 0xa0; // A0 : OK, DRIVE IS READY (!)

	int my_offset = 0x07;
	int stat = m_hdc->read(my_offset);
//  logerror("(x68) WD1010 register %04x (STATUS) read, result : %04x\n", my_offset, stat);

	// NOTE: SEEK COMPLETE IS CURRENTLY HARD WIRED / NOT FULLY EMULATED -
	// Bit 4 : SEEK COMPLETE: This status bit indicates that the disk drive positioned the R/W heads over the desired track on the disk surface.

	// (ALT.TEXT): "Seek Complete - When this signal from the disk drive goes low(0), it indicates that the R /W heads settled on the correct track.
	// Writing is inhibited until this signal goes low(0).  Seek complete is high(1) during normal seek operation.
	if (stat & 16) // SEEK COMPLETE (bit 4)?
		data |= 16;

	// Bit 3 : DIRECTION : This bit indicates the direction the read/write heads in the disk
	//                     drive will move when the WD1010 chip issues step pulse(s). When high(1), the R / W heads will move toward the spindle.
	//                     When low (0), the heads will move away from the spindle, towards track O.
	if (m_hdc_direction)
		data |= 8;

	// Bit 2 :  LATCHED STEP PULSE: This status bit from the step pulse latch indicates if the WD1010
	//              chip issued a step pulse since the last time the 8088 processor cleared the step pulse latch.
	if (m_hdc_step_latch)
		data |= 4;

	// Bit 1 :  LATCHED INDEX : This status bit from the index latch indicates if the disk drive
	//                  encountered an index mark since the last time the 8088 processor cleared the index latch.
	if (m_hdc_index_latch)
		data |= 2;

	// Bit 0 :  CTRL BUSY : indicates that the WD 1010 chip is accessing the sector buffer. When this bit is set,
	//          the 8088 cannot access the WD 1010 registers.
	if (stat & 128) // BUSY (bit 7)?
		data |= 1;

	return data;
}


// 68 (WRITE): Secondary Command Registers (68H) - -  "write-only register for commands"
// - see TABLE 4.8 (4-24)
void rainbow_base_state::hd_status_68_w(uint8_t data)
{
	// Bit 4-7 : --- not used / reserved

	// Bit 3 :  CLEAR STEP LATCH : This bit BAD<3>H clears out the step pulse latch. The step pulse
	//latch is set every time the WD1010 chip issues a step pulse.The output of the step pulse latch is sent to the secondary status register.
	if (data & 0x08)
		m_hdc_step_latch = false;

	// Bit 2 :  CLEAR INDEX LATCH : This bit BAD<2>H clears out the index latch. The index latch is
	//set when the disk drive senses the index position on the disk.The index latch output is sent to the secondary status register.
	if (data & 0x04)
		m_hdc_index_latch = false;

	// * Bit 1 :  SOFTWARE INITIALIZE: The BAD<I>H bit sets this bit. This bit, when set, initializes the
	// controller. The controller cannot be accessed for 7 microseconds(us) after the 8088 issues the software initialize.
	if (data & 0x02)
		hdc_reset();

	// * Bit 0 :  SET BUFFER READY : READ SECTOR command: this bit, when set, tells the WDI010 chip that the sector buffer was emptied which would then end the
	//          command. WRITE SECTOR / FORMAT CMD: bit tells the WD1010 that the sector buffer now contains valid data for transfer to the disk drive.

	// * SET BY BIOS:  2 : (WD1010 IRQ based transfer operation?)  @ 0810
	//                 1 : see  @ 088D after 'READ_SECTOR_OK'
	if (data & 0x01)
	{
		m_leds[0] = 0;  // 1 = OFF (One of the CPU LEDs as DRIVE LED) = HARD DISK ACTIVITY =
		switch_off_timer->adjust(attotime::from_msec(500));

		// The WD1010 does not end the command at once.  The boot ROM (F4000 + 088D) ends its READ
		// SECTOR this way, reads one byte to check it (0x90), and then reads all 512 bytes.  The
		// interrupt handler reads the status register, which clears the buffer counter.  The boot
		// sector is only loaded to the right place when the interrupt comes between the check and
		// the first of the 512 bytes, about 17 to 28 us after this.
		m_hdc_brdy_timer->adjust(attotime::from_usec(22));
	}
}


/*
/ READ ONLY REGISTER (HEX 69)

The drive status register at I/O address 69H is a read-only register
that monitors the status of control and error signals to/from the disk drive.

0 Drive Select - high (1) indicates that the controller module is selecting the drive.

1-3 Head Select - These 3 bits are the binary head address of the R/W head
selected for the current read/write operation. The RD51 drive has 4 heads.

4 Write Gate - The WDlOI0 chip asserts this bit high (1) to inform the 8088 of
data being written on the disk. Signal also enables write current in disk drive.

5 Drive Write Fault - The disk drive asserts this bit high (1) to indicate that a condition
exists at the drive that may cause improper writing on the disk.
Inhibits further writing until the error is corrected (.. until RESET?) [Bavarese]

6 Drive Ready - When the disk drive together with SEEK COMPLETE asserts this
bit high (1), it indicates that the drive is ready to read, write, or
seek. When this bit is low (0), all reading, writing, and seeking are
inhibited.

7 Track 0 - The disk drive sets this bit high (1) when the R/W heads are
positioned over cylinder 0 (the data track furthest away from the spindle).
*/
uint8_t rainbow_base_state::hd_status_69_r()
{
	int hs = m_hdc->read(0x06) & (1 + 2 + 4); // SDH bits 0-2 = HEAD #
//  logerror("(x69 READ) %i = HEAD SELECT WD1010\n", hs);

	uint8_t data = (hs << 1);

	// DRIVE SELECT: 2 bits in SDH register of WDx010 could address 4 drives.
	// External circuit supports 1 drive here (DRIVE 0 selected or deselected)
	int drv = ((m_hdc->read(0x06) >> 3) & 0x01);  // 0x03 gives error R6 with DIAG.DISK
	if (drv == 0)
		data |= 1; //      logerror("(x69 READ) %i = _DRIVE # 0_ SELECT! \n", drv);

	if (m_hdc_write_gate) // WRITE GATE (cached here)
		data |= 16;

	if (m_hdc_write_fault)
		data |= 32;

	if (m_hdc_drive_ready)
		data |= 64;

	// Fake TRACK 0 signal  (normally FROM DRIVE)
	if ((m_hdc->read(0x04) == 0) && (m_hdc->read(0x05) == 0)) // CYL.LO - CYL.HI
		data |= 128; //      logerror("(x69 READ) TRACK 00 detected\n");

	return data;
}

// TREAT SIGNALS FROM / TO CONTROLLER
void rainbow_base_state::hdc_step(int state)
{
	m_hdc_step_latch = true;

	m_leds[0] = 0;  // 1 = OFF (One of the CPU LEDs as DRIVE LED)  = HARD DISK ACTIVITY =
	switch_off_timer->adjust(attotime::from_msec(500));
}

void rainbow_base_state::hdc_direction(int state)
{
	m_hdc_direction = state; // (0 = OUT)
}

int rainbow_base_state::hdc_drive_ready()
{
	return m_hdc_drive_ready;
}

int rainbow_base_state::hdc_write_fault()
{
	return m_hdc_write_fault;
}

// Buffer counter reset when BCR goes from 0 -> 1
void rainbow_base_state::hdc_bcr(int state)
{
	static int bcr_state;
	if (bcr_state == 0 && state == 1)
		hdc_buffer_counter_reset();
	bcr_state = state;
}

void rainbow_base_state::hdc_buffer_counter_reset()
{
	m_hdc->buffer_ready(false);
	m_hdc_buf_offset = 0;
}

TIMER_CALLBACK_MEMBER(rainbow_base_state::hdc_brdy_tick)
{
	m_hdc->buffer_ready(true);
}

// Every access to the command / status register of the WD1010 clears the sector buffer counter and
// the DRQ interrupt latch (E40, E48, E51, E57 on the controller board)
void rainbow_base_state::hdc_csr_access()
{
	m_hdc_buf_offset = 0;
	m_hdc_drq_latch = false;
	update_bundle_irq();
}

uint8_t rainbow_base_state::hd_csr_r()
{
	uint8_t const data = m_hdc->read(7);
	if (!machine().side_effects_disabled())
		hdc_csr_access();
	return data;
}

void rainbow_base_state::hd_csr_w(uint8_t data)
{
	hdc_csr_access();
	m_hdc->write(7, data);
}

// DATA REQUEST - When high (..) initiates data transfers
// to or from the sector buffer. On a READ, this signal
// goes high AFTER the sector buffer is filled.

// On a WRITE / FORMAT command, signal goes high when the WD1010
// chip is READY TO ACCESS the information in the sector buffer.
void rainbow_base_state::hdc_bdrq(int state)
{
	static int old_state;
//  logerror("BDRQ - BUFFER DATA REQUEST OBTAINED: %u\n", state);

	if (state == 1 && old_state == 0)
	{
		m_hdc_drq_latch = true;
		update_bundle_irq(); // TRIGGER AN INTERRUPT
	}
	old_state = state;
}
// ---------------------------- / RD51 HARD DISK CONTROLLER ----------------------------------


// IRQ service for both RD51 and COMM. OPTION
void rainbow_base_state::update_bundle_irq()
{
	if (m_bdl_irq == 0 && !m_hdc_drq_latch)
	{
		lower_8088_irq(IRQ_BDL_INTR_L);
	}
	else
	{
		raise_8088_irq(IRQ_BDL_INTR_L);
	}
}

void rainbow_base_state::bundle_irq(int state)
{
	m_bdl_irq = state;
	update_bundle_irq();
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
	return ((m_inp5->read() == 1 ? 0 : 1) |
			(m_graphics->present() ? 0 : 4) | // Floppy is always present (bit 1 zero)
			(m_ram->size() > 0x10000 ? 0 : 8) |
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
	return ((m_inp5->read() == 1 ? 0 : 1) |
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
	// logerror("%02x to Z80 mailbox\n", data);

	m_z80->set_input_line(0, ASSERT_LINE);
	m_z80_mailbox = data;

	m_intz80 = true;
}

// Z80 reads port 0x00
// See page 134 (4-35)
uint8_t rainbow_base_state::z80_latch_r()
{
	// logerror("Read %02x from Z80 mailbox\n", m_z80_mailbox);
	m_z80->set_input_line(0, CLEAR_LINE);

	m_intz80 = false;
	return m_z80_mailbox;
}

// Z80 writes to port 0x00 (interrupts 8088)
// See page 134 (4-35)
void rainbow_base_state::z80_latch_w(uint8_t data)
{
	// logerror("%02x to 8088 mailbox\n", data);
	raise_8088_irq(IRQ_8088_MAILBOX);
	m_8088_mailbox = data;

	m_int88 = true;
}

// 8088 reads port 0x00. See page 133 (4-34)
uint8_t rainbow_base_state::i8088_latch_r()
{
	// logerror("Read %02x from 8088 mailbox\n", m_8088_mailbox);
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
	int track = 0xEE;
	int data = (m_z80_diskcontrol & 0x1b) ^ 0x18;

	// D7: DRQ: reflects status of DATA REQUEST signal from FDC.
	// '1' indicates that FDC has read data OR requires new write data.

	// D6: IRQ: indicates INTERRUPT REQUEST signal from FDC. Indicates that a
	//          status bit has changed. Set to 1 at the completion of any
	//          command (.. see page 207 or 5-25).
	if (m_fdc)
	{
		data |= m_fdc->drq_r()   ? 0x80 : 0x00;
		data |= m_fdc->intrq_r() ? 0x40 : 0x00;
		track = m_fdc->track_r();

		// D2: TG43 * LOW ACTIVE * :  0 = INDICATES TRACK > 43 SIGNAL FROM FDC TO DISK DRIVE.
		// (asserted when writing data to tracks 44 through 79)
		data |= (track > 43) ? 0x00 : 0x04;  // ! LOW ACTIVE !
	}

	// D5: SIDE 0 * HIGH ACTIVE *: status of side select signal at J2 + J3 of RX50 controller.
	//              For 1 sided drives, this bit will always read low (0).
	if (m_floppy != nullptr)
		data |= m_floppy->ss_r() ? 0x20 : 0x00;

	// *LOW ACTIVE *
	// D4: MOTOR 1 ON L: 0 = indicates MOTOR 1 ON bit is set in drive control reg.
	// D3: MOTOR 0 ON L: 0 = indicates MOTOR 0 ON bit is set in drive  "

	// Print HEX track number
	static uint8_t bcd2hex[] = { 0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f, 0x77, 0x7c, 0x39, 0x5e, 0x79, 0x71 };
	// 0...9 ,A (0x77), b (0x7c), C (0x39) , d (0x5e), E (0x79), F (0x71)
	m_digits[0] = bcd2hex[(track >> 4) & 0x0f];
	m_digits[1] = bcd2hex[track & 0x0f];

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

	int drive = 0;
	if (m_inp10->read() && ((data & 3) < 2))
		drive = (data & 1) + 2;
	else
		drive = data & 3;

	if (m_floppies[drive])
	{
		m_floppy = m_floppies[drive]->get_device();
		if (m_floppy)
			selected_drive = drive;
	}

	if (selected_drive == INVALID_DRIVE)
	{
		logerror("(m_present_drive = %i)   ** SELECTED DRIVE ** INVALID. (selected drive = %i)\n", m_present_drive, selected_drive);

		m_present_drive = INVALID_DRIVE;
		m_floppy = nullptr;
	}

	for (int i = 0; i < 4; i++)
		m_driveleds[i] = (selected_drive == i) ? 1 : 0;
	switch_off_timer->adjust(attotime::from_msec(500));

	if (m_floppy != nullptr)
	{
		m_fdc->set_floppy(m_floppy);  // Sets new  _image device_
		m_fdc->dden_w(0); // 0 = MFM
		m_floppy->ss_w((data & 0x20) ? 1 : 0); // RX50 board in Rainbow has 'side select'
		m_floppy->set_rpm(300.);

		if ( !m_floppy->exists() && (selected_drive > 1) )
			popmessage("NO IMAGE ATTACHED TO %c\n", 65 + selected_drive );
	}

	if (selected_drive < MAX_FLOPPIES)
	{
		m_present_drive = selected_drive;
	}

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
	//    logerror("%02x to diag port (PC=%x)\n", data, m_i8088->pc());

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
		update_rxd();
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
	m_lk201->rx_w(state);
	if (BIT(m_diagnostic, 5))
		update_rxd();
}

void rainbow_base_state::kbd_rxready_w(int state)
{
	m_kbd_rx_ready = (state == 1) ? true : false;
	update_kbd_irq();
}

void rainbow_base_state::kbd_txready_w(int state)
{
	m_kbd_tx_ready = (state == 1) ? true : false;
	update_kbd_irq();
}

TIMER_DEVICE_CALLBACK_MEMBER(rainbow_base_state::hd_motor_tick)
{
	m_hdc_index_latch = true; // HDC drive index signal (not working ?)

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
	FLOPPY_CONNECTOR(config, FD1793_TAG ":0", rainbow_floppies, "525qd", rainbow_base_state::floppy_formats);
	FLOPPY_CONNECTOR(config, FD1793_TAG ":1", rainbow_floppies, "525qd", rainbow_base_state::floppy_formats);
	FLOPPY_CONNECTOR(config, FD1793_TAG ":2", rainbow_floppies, "525qd", rainbow_base_state::floppy_formats);
	FLOPPY_CONNECTOR(config, FD1793_TAG ":3", rainbow_floppies, "525qd", rainbow_base_state::floppy_formats);
	//FLOPPY_CONNECTOR(config, FD1793_TAG ":2", rainbow_floppies, "525dd", rainbow_base_state::floppy_formats);
	//FLOPPY_CONNECTOR(config, FD1793_TAG ":3", rainbow_floppies, "35dd", rainbow_base_state::floppy_formats);
	SOFTWARE_LIST(config, "flop_list").set_original("rainbow");

	/// ********************************* HARD DISK CONTROLLER *****************************************
	WD2010(config, m_hdc, 5000000); // 10 Mhz quartz on controller (divided by 2 for WCLK)
	m_hdc->out_intrq_callback().set(FUNC(rainbow_base_state::bundle_irq)); // FIRST IRQ SOURCE (OR'ed with DRQ)
	m_hdc->out_bdrq_callback().set(FUNC(rainbow_base_state::hdc_bdrq));  // BUFFER DATA REQUEST

	// SIGNALS -FROM- WD CONTROLLER:
	m_hdc->out_bcs_callback().set(FUNC(rainbow_base_state::hdc_read_sector)); // Problem: OUT_BCS_CB = WRITE8 ... (!)
	m_hdc->out_bcr_callback().set(FUNC(rainbow_base_state::hdc_bcr));         // BUFFER COUNTER RESET (pulses)

	m_hdc->out_wg_callback().set(FUNC(rainbow_base_state::hdc_write_sector));   // WRITE GATE
	m_hdc->out_step_callback().set(FUNC(rainbow_base_state::hdc_step));         // STEP PULSE
	m_hdc->out_dirin_callback().set(FUNC(rainbow_base_state::hdc_direction));

	// WF + DRDY are actually wired to a routine here:
	m_hdc->in_wf_callback().set(FUNC(rainbow_base_state::hdc_write_fault));   // WRITE FAULT (fatal until next reset)
	m_hdc->in_drdy_callback().set(FUNC(rainbow_base_state::hdc_drive_ready)); // DRIVE_READY (VCC = ready)

	// Always set seek complete and track 00 signal (not super clean, but does not affect operation):
	m_hdc->in_sc_callback().set_constant(1);                             // SEEK COMPLETE (VCC = complete)
	m_hdc->in_tk000_callback().set_constant(1);                  // TRACK 00 signal (= from drive)

	HARDDISK(config, "decharddisk1");
	/// ******************************** / HARD DISK CONTROLLER ****************************************

	CORVUS_HDC(config, m_corvus_hdc);
	HARDDISK(config, "harddisk1", "corvus_hdd");
	HARDDISK(config, "harddisk2", "corvus_hdd");
	HARDDISK(config, "harddisk3", "corvus_hdd");
	HARDDISK(config, "harddisk4", "corvus_hdd");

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

	TIMER(config, "motor").configure_periodic(FUNC(rainbow_base_state::hd_motor_tick), attotime::from_hz(60));

	// all zeros would pass the CRC check, and the firmware would not store its defaults
	NVRAM(config, "nvram", nvram_device::DEFAULT_ALL_1);
}

void rainbow_modela_state::rainbow_modela(machine_config &config)
{
	rainbow_base(config);
	m_i8088->set_addrmap(AS_PROGRAM, &rainbow_modela_state::rainbow8088_map);
	m_i8088->set_addrmap(AS_IO, &rainbow_modela_state::rainbow8088_io);
	RAM(config, m_ram).set_default_size("64K").set_extra_options("64K,128K,192K,256K,320K,384K,448K,512K,576K,640K,704K,768K");
	m_kbd8251->dtr_handler().set(FUNC(rainbow_modela_state::irq_hi_w));

	DS1215(config, m_rtc); // DS1315 (ClikClok for DEC-100 B)   * OPTIONAL *
}

void rainbow_modelb_state::rainbow_modelb(machine_config &config)
{
	rainbow_base(config);
	m_i8088->set_addrmap(AS_PROGRAM, &rainbow_modelb_state::rainbow8088_map);
	m_i8088->set_addrmap(AS_IO, &rainbow_modelb_state::rainbow8088_io);
	RAM(config, m_ram).set_default_size("128K").set_extra_options("128K,192K,256K,320K,384K,448K,512K,576K,640K,704K,768K,832K,896K");
	m_kbd8251->dtr_handler().set(FUNC(rainbow_modelb_state::irq_hi_w));

	DS1216E(config, m_rtc); // DS1315 (ClikClok for DEC-100 B)   * OPTIONAL *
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
// Totals to 256 K on a 100-A, while the RAM limit appears to be 832 K.

// * DEC changed the way signals are handled on J6 (memory connector) later:
//  "Whether a PC100-A or PC100-B memory module is installed on the PC100-B system module
//   affects the functions the signals on 5 pins (29, 30, 32, 43, and 47) of the J6 connector
//   will perform." (from 'EK-RB100_TM_001 Addendum for PC100-A_PC100-B Dec.84' page 120).
//----------------------------------------------------------------------------------------
// KNOWN DIFFERENCES TO 100-B:
// - cannot control bit 7 of IRQ vector (prevents DOS > 2.01 from booting on unmodified hardware)
// - 4 color palette with graphics option (instead of 16 colors on later models)
// - smaller ROMs (3 x 2764) with fewer routines (no documented way to beep...)
// - socketed NVRAM chip: X2212D 8238AES
ROM_START(rainbow100a)
	ROM_REGION(0x100000, "maincpu", 0)

	ROM_DEFAULT_BIOS("040311a")
	// printer and comm. port error messages, keyboard works, machine boots
	ROM_SYSTEM_BIOS(0, "040311a", "Version 04.03.11A")
	ROMX_LOAD("23-176e4-00.e89", 0xfa000, 0x2000, CRC(405e9619) SHA1(86604dccea84b46e05d705abeda25b12f7cc8c59), ROM_BIOS(0)) // ROM (FA000-FBFFF) (E89) 8 K
	ROMX_LOAD("23-177e4-00.e90", 0xfc000, 0x2000, CRC(1ec72a66) SHA1(ed19944ae711e97d6bec34c885be04c4c3c95852), ROM_BIOS(0)) // ROM (FC000-FDFFF) (E90) 8 K

	// printer, comm. and a third error message, no keyboard, doesn't boot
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

	// Note that the 'Field Maintenance Print Set 1984' also lists alternate revision 'A1' with
	//              23-063e3-00 (for chargen) and '23-074e5-00' / '23-073e5-00' for E5-01 / E5-02.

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

ROM_START(rainbow190)
	ROM_REGION(0x100000, "maincpu", 0)
	ROM_LOAD("dec190rom0.bin", 0xf0000, 0x4000, CRC(fac191d2) SHA1(4aff5b1e031d3b5eafc568b23e68235270bb34de)) //FIXME: need correct rom name
	ROM_RELOAD(0xf4000, 0x4000)
	ROM_LOAD("dec190rom1.bin", 0xf8000, 0x4000, CRC(5ce59632) SHA1(d29793f7014c57a4e7cb77bbf6e84f9113635ed2)) //FIXME: need correct rom name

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

/*   YEAR  NAME         PARENT   COMPAT  MACHINE         INPUT           STATE                 INIT        COMPANY                          FULLNAME         FLAGS */
COMP(1982, rainbow100a, rainbow, 0,      rainbow_modela, rainbow100b_in, rainbow_modela_state, empty_init, "Digital Equipment Corporation", "Rainbow 100-A", MACHINE_NO_SOUND | MACHINE_NOT_WORKING)
COMP(1983, rainbow,     0,       0,      rainbow_modelb, rainbow100b_in, rainbow_modelb_state, empty_init, "Digital Equipment Corporation", "Rainbow 100-B", MACHINE_IMPERFECT_GRAPHICS | MACHINE_IMPERFECT_COLORS)
COMP(1985, rainbow190,  rainbow, 0,      rainbow_modelb, rainbow100b_in, rainbow_modelb_state, empty_init, "Digital Equipment Corporation", "Rainbow 190-B", MACHINE_NOT_WORKING | MACHINE_IMPERFECT_COLORS)

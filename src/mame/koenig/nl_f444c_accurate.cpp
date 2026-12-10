// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    König F 444 C  -  PAL colour test pattern generator with circle
    (schematics ET-3/ET-4, 7-10-80)

    ACCURATE VERSION (NETLIST f444c_accurate), about 0.7 % speed:
      - C315 220p as a capacitor at B6
      - uA711 as a macro model after the data sheet (UA711_DIP)
      - dynamic time step down to 2 ns
    Reference for nltool comparisons. To use it in MAME, select
    NETLIST_NAME(f444c_accurate) instead of NETLIST_NAME(f444c) in the driver.

    Part letters as in the schematics (on the board, I and M are fitted
    swapped relative to the schematics):
      A  CI300 74LS04      G  CI307 74LS93   (fsc / 16)
      B  CI301 74LS20      H  CI310 74LS93   (line counter, clock G.QD)
      C  CI302 74LS00      I  CI312 74LS73   (FF1 = line bit 8, FF2 = fH/2)
      D  CI303 74LS02      J  CI314 74LS93   (/12, clock I.Q2)
      E  CI304 74LS00      K  CI317 74LS93   (/13, clock J.QD)
      F  CI305 74LS00      L  CI308 74LS93   (bar clock, reset C12 = B6)
                           M  CI311 74LS73   (FF2 = horizontal blanking)
      N, P, Q, R, F and the button matrix are not traced -> RECONSTRUCTION
      block (derived from the data sheet and photos of the screen).
      Circle (ET-4): CI404 CA3401E (= LM3900), CI403 uA711.

    Timing (fsc = 4.433619 MHz), measured in nltool:
      line    = 284 / fsc = 64.06 us  -> 15611 Hz (data sheet 15625 +-0.1 %)
      horizontal blanking M.Q2 = count 224..284 = 13.53 us (data sheet 13.5 us)
      frame   = 2 * 12 * 13 = 312 lines -> 50.0 Hz (K.3 = K.QA measured)
      vertical blanking = K count 12 = 24 lines, vertical sync = 2 lines

    Requires the CLRQ fix in nld_7473.cpp.

***************************************************************************/

#include "netlist/devices/net_lib.h"

#include "nl_f444c.h"

// ---------------------------------------------------------------------------
// uA711 dual voltage comparator - macro model after the Signetics data sheet
// (uA711-F,K,N; DC values at V+ = 12 V, V- = -6 V, 25 °C)
//
//          +----------+
//       NC |1  ++   14| NC
//    -IN 1 |2       13| STROBE 1
//    +IN 1 |3       12| GND
//       V- |4  711  11| V+
//    +IN 2 |5       10| OUTPUT
//    -IN 2 |6        9| STROBE 2
//       NC |7        8| NC
//          +----------+
//
// Modelled (data sheet typical values):
//   voltage gain 1500 (two limited stages 40 x 37.5)
//   input bias current 25 uA per input (flowing into the device)
//   output high 4.5 V, about 3.5 V with 5 mA load; output resistance 200 ohms
//   output low -0.5 V, sink current 0.8 mA (pull-down to V-)
//   strobe < 0.3 V -> output 0 V, strobe current about 1.2..2.5 mA
//   response time about 40 ns for a 100 mV step / 5 mV overdrive
//   both comparators wired-OR through diodes (pin 10)
// Offset voltage 0 (output = 1.4 V at 0 mV); typ. 1 mV, sign varies per part.
// Not modelled:
//   temperature drift, common-mode limits, supply currents.
// ---------------------------------------------------------------------------
static NETLIST_START(UA711_DIP)
{
	// internal references against GND (pin 12)
	VS(VCH, 4.5)        // high clamp: internal node max. ~5.1 V
	VS(VCL, 0.7)        // low clamp:  internal node min. ~0.1 V
	VS(VC2, 8.5)        // limit of the 2nd stage -> strobe current <= ~2.3 mA
	NET_C(VCH.N, VCL.N, VC2.N)

	// --- comparator 1: -IN pin 2, +IN pin 3, STROBE pin 13
	// --- comparator 2: -IN pin 6, +IN pin 5, STROBE pin 9
	NET_REGISTER_DEV(UA711_HALF, C1)
	NET_REGISTER_DEV(UA711_HALF, C2)
	NET_C(C1.G0, C2.G0, VCH.N)
	NET_C(C1.VCH, C2.VCH, VCH.P)
	NET_C(C1.VCL, C2.VCL, VCL.P)
	NET_C(C1.VC2, C2.VC2, VC2.P)
	NET_C(C1.VM, C2.VM)
	NET_C(C1.VP, C2.VP)

	// common output: 200 ohms, pull-down to V- (0.8 mA at -0.5 V)
	RES(RO, 200)
	RES(RPD, RES_K(6.8))
	NET_C(C1.O, C2.O, RO.1, RPD.1)
	NET_C(RPD.2, C1.VM)

	NC_PIN(NC)
	DIPPINS(
		NC.I,   NC.I,
		C1.INM, C1.STB,
		C1.INP, VCH.N,
		C1.VM,  C1.VP,
		C2.INP, RO.2,
		C2.INM, C2.STB,
		NC.I,   NC.I
	)
}

static NETLIST_START(UA711_HALF)
{
	// input bias current 25 uA to V-
	CS(IBP, 25e-6)
	CS(IBM, 25e-6)
	NET_C(IBP.N, IBM.N)

	// stage 1: gain 40, limited to +-0.6 V
	VCVS(E1, 40)
	PARAM(E1.RO, 1000)
	NET_C(E1.IP, IBP.P)
	NET_C(E1.IN, IBM.P)
	DIODE(D1A, "D(IS=1e-14 N=1)")
	DIODE(D1B, "D(IS=1e-14 N=1)")
	NET_C(E1.OP, D1A.A, D1B.K)
	NET_C(D1A.K, D1B.A, E1.ON)

	// stage 2: gain 37.5, limited upwards to ~9.1 V
	VCVS(E2, 37.5)
	PARAM(E2.RO, 1000)
	NET_C(E2.IP, E1.OP)
	NET_C(E2.ON, E1.ON)
	// shift: output reaches the TTL threshold 1.4 V at 0 mV difference
	// (the data sheet defines the offset voltage at VOUT = 1.4 V)
	VS(VSH, 0.05333)
	NET_C(VSH.P, E1.ON)
	NET_C(VSH.N, E2.IN)
	DIODE(D2, "D(IS=1e-14 N=1)")
	NET_C(E2.OP, D2.A)

	// internal node: 3.75 k / 33 pF, clamped to 0.1 .. 5.1 V
	RES(RA, RES_K(3.75))
	CAP(CA, CAP_P(33))
	NET_C(E2.OP, RA.1)
	NET_C(RA.2, CA.1)
	NET_C(CA.2, E1.ON)
	DIODE(DH, "D(IS=1e-14 N=1)")
	DIODE(DL, "D(IS=1e-14 N=1)")
	NET_C(RA.2, DH.A, DL.K)

	// strobe: diode from the internal node to the strobe pin, 1 M pull-up to V+
	DIODE(DS, "D(IS=1e-14 N=1)")
	RES(RSTB, RES_M(1))
	NET_C(RA.2, DS.A)
	NET_C(DS.K, RSTB.1)

	// output: buffer (emitter follower) + OR diode
	VCVS(EB, 1)
	PARAM(EB.RO, 1)
	NET_C(EB.IP, RA.2)
	NET_C(EB.IN, EB.ON, E1.ON)
	DIODE(DO, "D(IS=1e-14 N=1)")
	NET_C(EB.OP, DO.A)

	ALIAS(INP, IBP.P)
	ALIAS(INM, IBM.P)
	ALIAS(VM, IBP.N)
	ALIAS(VP, RSTB.2)
	ALIAS(STB, DS.K)
	ALIAS(O, DO.K)
	ALIAS(G0, E1.ON)
	ALIAS(VCH, DH.K)
	ALIAS(VCL, DL.A)
	ALIAS(VC2, D2.K)
}

static NETLIST_START(ua711_lib)
{
	LOCAL_LIB_ENTRY(UA711_HALF)
	LOCAL_LIB_ENTRY(UA711_DIP)
}


NETLIST_START(f444c_accurate)
{
	SOLVER(Solver, 48000)
	LOCAL_SOURCE(ua711_lib)
	INCLUDE(ua711_lib)
	PARAM(Solver.PARALLEL, 0)
	PARAM(Solver.DYNAMIC_TS, 1)               // for C315 (reset pulse stretcher)
	PARAM(Solver.DYNAMIC_MIN_TIMESTEP, 2e-9)
	PARAM(NETLIST.USE_DEACTIVATE, 1)

	ANALOG_INPUT(V5, 5)
	ALIAS(VCC, V5)
	TTL_INPUT(high, 1)
	TTL_INPUT(low, 0)
	NET_C(VCC, high.VCC, low.VCC)
	NET_C(GND, high.GND, low.GND)

	// Crystal oscillator CC300 4.43 MHz with A12/A10 - a clock source here.
	// Output A10 goes via A3->A4 to G.14; the inversion does not matter
	// for the counter logic.
	CLOCK(FSC, 4433619)
	NET_C(FSC.GND, GND)
	NET_C(FSC.VCC, VCC)

	TTL_7404_DIP(A)
	TTL_7420_DIP(B)
	TTL_7400_DIP(C)
	TTL_7402_DIP(D)
	TTL_7400_DIP(E)
	TTL_7493_DIP(G)
	TTL_7493_DIP(H)
	TTL_7473_DIP(I)
	TTL_7493_DIP(J)
	TTL_7493_DIP(K)
	TTL_7493_DIP(L)
	TTL_7473_DIP(M)

	NET_C(VCC, A.14, B.14, C.14, D.14, E.14, G.5, H.5, I.4, J.5, K.5, L.5, M.4)
	NET_C(GND, A.7,  B.7,  C.7,  D.7,  E.7,  G.10, H.10, I.11, J.10, K.10, L.10, M.11)

	// ---------------------------------------------------------------
	// Horizontal: G (/16) -> H (/16) -> I.FF1, reset at 284
	// ---------------------------------------------------------------
	NET_C(FSC.Q, A.3)                 // A3 -> A4 buffer
	NET_C(A.4, G.14)                  // G.CKA
	NET_C(G.12, G.1)                  // QA -> CKB  (/16)
	NET_C(G.11, H.14)                 // G.QD clocks H
	NET_C(H.12, H.1)                  // QA -> CKB  (/16)
	NET_C(H.11, I.1)                  // H.QD clocks I.FF1 (bit 8)
	NET_C(high, I.14, I.3)            // J1/K1 open = high -> toggle

	// B6 = NAND(G.QC, G.QD, H.QA, I.Q1) -> count 12+16+256 = 284
	NET_C(G.8,  B.1)
	NET_C(G.11, B.2)
	NET_C(H.12, B.4)
	NET_C(I.12, B.5)
	NET_C(B.6, A.1)
	// C315 220p at B6 stretches the reset pulse. Without it, the G/H outputs
	// falling at reset clock the following stages again and the line becomes
	// too short. Requires DYNAMIC_TS.
	CAP(C315, CAP_P(220))
	NET_C(C315.1, B.6)
	NET_C(C315.2, GND)
	NET_C(A.2, G.2, G.3, H.2, H.3)    // reset G and H (active high)
	NET_C(B.6, I.2)                   // I.CLR1 (active low)

	// ---------------------------------------------------------------
	// Horizontal blanking: M.FF2, clock C3 = NAND(H.QB, H.QC), J2 = H.QD
	// ---------------------------------------------------------------
	NET_C(H.8, C.1)
	NET_C(H.9, C.2)
	NET_C(C.3, M.5)                   // M.CLK2
	NET_C(H.11, M.7)                  // M.J2
	NET_C(high, M.10)                 // M.K2 open
	NET_C(B.6, M.6)                   // M.CLR2
	ALIAS(HBLANK, M.9)                // high = blanking (count 224..284)
	ALIAS(HBLANK_Q, M.8)

	NET_C(C.3, C.4, C.5)              // C6 = AND(H.QB, H.QC)
	NET_C(C.6, C.9)
	NET_C(H.12, C.10)                 // C8 = NAND(H.QA, H.QB, H.QC) - destination not traced

	// R320 100R + R321 1k (trimmer) + C318 2n7: RC delay at C3, probably
	// position/width of the horizontal sync or burst. Destination UNCERTAIN.
	// Not included yet (it would turn a logic net into an analog one).
	// To be added as a delay in the sync path once the destination is known.

	// ---------------------------------------------------------------
	// Vertical: I.FF2 (fH/2) -> J (/12) -> K (/13)
	// ---------------------------------------------------------------
	NET_C(M.9, I.5)                   // I.CLK2 = HBLANK (falling edge = line start), also CE2 -> 7ET4
	NET_C(high, I.7, I.10)            // J2/K2 open
	NET_C(I.6, high)                  // I.CLR2: not drawn in the schematics, not measured
	NET_C(I.9, J.14)                  // I.Q2 clocks J
	NET_C(J.12, J.1)                  // QA -> CKB
	NET_C(J.11, J.2)                  // R0(1) = QD
	NET_C(J.8,  J.3)                  // R0(2) = QC   -> /12
	NET_C(J.11, K.14)                 // J.QD clocks K
	NET_C(K.12, K.1)                  // QA -> CKB

	// K reset via E: E8 = NAND(K.QC, K.QD), E3 = NOT E8
	NET_C(K.8,  E.12, E.10)
	NET_C(K.11, E.9)
	NET_C(K.9,  E.13)                 // E11 = NAND(K.QB, K.QC) - destination not traced
	NET_C(E.8, E.1, E.2)
	NET_C(E.3, K.2)                   // also CE4 -> 6ET4 (circle generator), measured
	// Measured: K.3 is connected to K.1/K.12 (= K.QA), not to K.2 as in the
	// schematics -> reset at count 13, 13 x 24 = 312 lines = 50.0 Hz (data sheet).
	NET_C(K.12, K.3)

	// D13 = NOR(J.QD, E8);  D1 = NOT D13 -> M.J1
	NET_C(J.11, D.12)
	NET_C(E.8,  D.11)
	NET_C(D.13, D.2, D.3)
	NET_C(D.1,  M.14)                 // M.J1
	NET_C(high, M.3)                  // M.K1 open
	NET_C(I.13, M.1)                  // M.CLK1 = I.Q1' (falls at count 256)

	// ---------------------------------------------------------------
	// Bar clock: L (/14 at fsc/2 -> 8 bars of 6.32 us = 50.5 us active)
	// ---------------------------------------------------------------
	NET_C(G.12, L.14)
	NET_C(L.12, L.1)
	NET_C(L.8, B.12, B.13)
	NET_C(L.9, B.10)
	NET_C(L.11, B.9)                  // measured: junction dot missing in the schematics
	// Measured: C12 and C13 are separate (drawn connected in the schematics).
	// C13 = B8 (L count 14), C12 = B6 (end of line) -> L restarts every line,
	// which is why the colour bars stand still.
	NET_C(B.8, C.13)
	NET_C(B.6, C.12)
	NET_C(C.11, L.2, L.3)
	NET_C(L.11, A.5)                  // measured
	NET_C(A.6, M.2)                   // M.CLR1

	// gates/inputs not yet traced, tied to defined levels
	NET_C(low, A.11, A.13, D.5, D.6, D.8, D.9, E.4, E.5)

	// ===============================================================
	// RECONSTRUCTION
	// Everything below is NOT traced from the schematics but derived from
	// the data sheet and photos of the real unit's screen. It is driven by
	// the verified counters above and produces the same test patterns.
	// Real schematic signals are used where possible (C8, E11, M.Q2).
	// To be replaced once N, P, Q, R, F and the button matrix are traced.
	// ===============================================================

	// Buttons (1 = pressed). Numbers as the controls in the manual.
	TTL_INPUT(BTN_GRID,   0)          // 3  grid
	TTL_INPUT(BTN_CROSS,  0)          // 4  centre cross
	TTL_INPUT(BTN_DOTS,   0)          // 5  dots
	TTL_INPUT(BTN_CHECK,  0)          // 6  checkerboard
	TTL_INPUT(BTN_BARS,   1)          // 7  standard colour bars
	TTL_INPUT(BTN_RED,    0)          // 8  red field
	TTL_INPUT(BTN_GREEN,  0)          // 9  green field
	TTL_INPUT(BTN_VEC,    0)          // 10 four vectors
	TTL_INPUT(BTN_COLOR,  1)          // 13 colour (off = grey scale/grey field)
	TTL_INPUT(BTN_CIRCLE, 0)          // 12 circle
	NET_C(VCC, BTN_GRID.VCC, BTN_CROSS.VCC, BTN_DOTS.VCC, BTN_CHECK.VCC, BTN_BARS.VCC,
		BTN_RED.VCC, BTN_GREEN.VCC, BTN_VEC.VCC, BTN_COLOR.VCC, BTN_CIRCLE.VCC)
	NET_C(GND, BTN_GRID.GND, BTN_CROSS.GND, BTN_DOTS.GND, BTN_CHECK.GND, BTN_BARS.GND,
		BTN_RED.GND, BTN_GREEN.GND, BTN_VEC.GND, BTN_COLOR.GND, BTN_CIRCLE.GND)

	// --- inverters for counter bits ---
	TTL_7404_INVERT(NG3, G.11)
	TTL_7404_INVERT(NH3, H.11)
	TTL_7404_INVERT(NI2, I.9)
	TTL_7404_INVERT(NJ0, J.12)
	TTL_7404_INVERT(NJ2, J.8)
	TTL_7404_INVERT(NJ3, J.11)
	TTL_7404_INVERT(NK0, K.12)
	TTL_7404_INVERT(NK1, K.9)
	TTL_7404_INVERT(NK2, K.8)
	TTL_7404_INVERT(NK3, K.11)


	// --- bar counter (original: P 74LS76 + Q 7472), clock L.QD, reset during HBL
	TTL_7493_DIP(XB)
	NET_C(VCC, XB.5)
	NET_C(GND, XB.10)
	NET_C(L.11, XB.14)
	NET_C(XB.12, XB.1)
	NET_C(M.9, XB.2, XB.3)
	ALIAS(BAR0, XB.12)
	ALIAS(BAR1, XB.9)
	ALIAS(BAR2, XB.8)

	// --- vertical blanking: K == 12 (24 lines); visible K = 0..11,
	//     picture centre = start of K == 6, matches the centre cross at E11.
	// vertical blanking = K count 12 = E3 (schematic signal, 24 lines)
	TTL_7408_AND(X_VBL, E.3, high)
	TTL_7402_NOR(X_ACT, M.9, X_VBL.Q)                   // high = visible area

	// --- horizontal sync: H = 14 from G.QD up to count 256 -> 232..255 = 5.4 us,
	//     front porch 1.8 us. The original probably delays C3 via R320/R321/C318.
	TTL_7432_OR(X_HS0, H.12, G.11)
	TTL_7421_AND(X_HS, H.9, H.8, H.11, X_HS0.Q)
	// --- vertical sync: K == 12 and J == 2 -> 2 lines (128 us, data sheet)
	TTL_7430_NAND(X_VSQ, E.3, NJ0.Q, J.9, NJ2.Q, NJ3.Q, high, high, high)
	TTL_7404_INVERT(X_VS, X_VSQ.Q)
	// Composite sync without serration: vertical sync is solid (2 lines).
	// With inverted horizontal pulses inside the vertical sync (XOR), fixfreq
	// detects the vertical sync twice and selects 100 Hz (half pictures).
	TTL_7432_OR(X_CS, X_HS.Q, X_VS.Q)                   // high = sync
	TTL_7404_INVERT(X_CSQ, X_CS.Q)                      // low  = sync
	ALIAS(CSYNC_Q, X_CSQ.Q)
	// Sync output for fixfreq: divider 1k/100R -> high about 0.35 V, low about
	// 0.01 V, so the same threshold (0.05 V) works for sync and black level.
	RES(R_SY1, RES_K(1))
	RES(R_SY2, RES_R(100))
	NET_C(X_CSQ.Q, R_SY1.1)
	NET_C(R_SY1.2, R_SY2.1)
	NET_C(R_SY2.2, GND)
	ALIAS(VID_SYNC, R_SY1.2)

	// --- grid lines
	TTL_7427_NOR(X_G012, G.12, G.9, G.8)
	TTL_7408_AND(X_VL, X_G012.Q, NG3.Q)                 // G == 0: 14 vertical lines of 0.23 us
	TTL_7427_NOR(X_J012, J.12, J.9, J.8)
	TTL_7410_NAND(X_HLQ, X_J012.Q, NJ3.Q, NI2.Q)        // J == 0, first line: 12 horizontal lines
	TTL_7404_INVERT(X_HL, X_HLQ.Q)
	TTL_7404_INVERT(X_H7A, C.8)                         // C8 = NAND(H.QA,QB,QC) from the schematics
	TTL_7408_AND(X_H7, X_H7A.Q, NH3.Q)                  // H == 7: horizontal picture centre
	TTL_7427_NOR(X_K6, E.11, K.12, K.11)                // K == 6: vertical picture centre

	TTL_7432_OR(X_GRID, X_VL.Q, X_HL.Q)
	TTL_7408_AND(X_DOTS, X_VL.Q, X_HL.Q)
	TTL_7408_AND(X_CV, X_VL.Q, X_H7.Q)
	TTL_7408_AND(X_CH, X_HL.Q, X_K6.Q)
	TTL_7432_OR(X_CROSS, X_CV.Q, X_CH.Q)
	TTL_7408_AND(X_CDOT, X_CV.Q, X_CH.Q)                // dots + cross = centre dot only
	TTL_7486_XOR(X_CHK, H.9, K.9)                       // checkerboard 7 x 6

	// selection of the white overlay W
	TTL_7404_INVERT(X_NDOTS, BTN_DOTS)
	TTL_7404_INVERT(X_NCROSS, BTN_CROSS)
	TTL_7410_NAND(X_W1, BTN_GRID, X_GRID.Q, X_ACT.Q)
	TTL_7410_NAND(X_W2, BTN_CHECK, X_CHK.Q, X_ACT.Q)
	TTL_7420_NAND(X_W3, BTN_DOTS, X_NCROSS.Q, X_DOTS.Q, X_ACT.Q)
	TTL_7420_NAND(X_W4, BTN_CROSS, X_NDOTS.Q, X_CROSS.Q, X_ACT.Q)
	TTL_7420_NAND(X_W5, BTN_CROSS, BTN_DOTS, X_CDOT.Q, X_ACT.Q)
	// circle: 711 output via A9/A8 (schematic ET-3), low = circle line
	NET_C(CIRCLE_Q, A.9)
	TTL_7410_NAND(X_W6, BTN_CIRCLE, A.8, X_ACT.Q)
	TTL_7430_NAND(X_W, X_W1.Q, X_W2.Q, X_W3.Q, X_W4.Q, X_W5.Q, X_W6.Q, high, high)  // high = white

	// --- background colour (75 %), bar order white yellow cyan green magenta red blue black
	//     R = /BAR1, G = /BAR2, B = /BAR0. Four vectors (double width, photo):
	//     yellow cyan magenta blue -> R = /BAR1, G = /BAR2, B = BAR1 | BAR2.
	TTL_7404_INVERT(X_NB0, BAR0)
	TTL_7404_INVERT(X_NB1, BAR1)
	TTL_7404_INVERT(X_NB2, BAR2)
	TTL_7432_OR(X_COLB, BTN_BARS, BTN_VEC)
	TTL_7432_OR(X_B12, BAR1, BAR2)
	TTL_7400_NAND(X_R1, X_COLB.Q, X_NB1.Q)
	TTL_7404_INVERT(X_R2, BTN_RED)
	TTL_7410_NAND(X_RB, X_R1.Q, X_R2.Q, high)           // = COLB & /BAR1 | RED
	TTL_7400_NAND(X_G1, X_COLB.Q, X_NB2.Q)
	TTL_7404_INVERT(X_G2, BTN_GREEN)
	TTL_7400_NAND(X_GB, X_G1.Q, X_G2.Q)
	TTL_7400_NAND(X_B1, BTN_BARS, X_NB0.Q)
	TTL_7400_NAND(X_B2, BTN_VEC, X_B12.Q)
	TTL_7400_NAND(X_BB, X_B1.Q, X_B2.Q)

	// colour on / off, only in the visible area
	TTL_7404_INVERT(X_NCOL, BTN_COLOR)
	TTL_7411_AND(X_RC, X_RB.Q, X_ACT.Q, BTN_COLOR)
	TTL_7411_AND(X_GC, X_GB.Q, X_ACT.Q, BTN_COLOR)
	TTL_7411_AND(X_BC, X_BB.Q, X_ACT.Q, BTN_COLOR)
	TTL_7411_AND(X_RM, X_RB.Q, X_ACT.Q, X_NCOL.Q)
	TTL_7411_AND(X_GM, X_GB.Q, X_ACT.Q, X_NCOL.Q)
	TTL_7411_AND(X_BM, X_BB.Q, X_ACT.Q, X_NCOL.Q)


	// ===============================================================
	// CIRCLE (schematic ET-4): CI404 MC3401 (= LM3900), CI403 uA711
	// Part values from the schematics. Supplies: V+ = +12 V (7812),
	// V- of the 711 = -6.2 V (reference diode D407 1N825).
	// MC3401 pins: amp 1 = 1+/6-/5, 2 = 2+/3-/4, 3 = 13+/8-/9, 4 = 12+/11-/10
	// ===============================================================
	ANALOG_INPUT(V12, 12)
	ANALOG_INPUT(VM6, -6.2)           // measured: -6.19 V at LM711CN pin 4

	LM3900(U1)        // pins 1, 6, 5: horizontal parabola
	LM3900(U2)        // pins 2, 3, 4: horizontal ramp (from HBL)
	LM3900(U3)        // pins 13, 8, 9: vertical parabola
	LM3900(U4)        // pins 12, 11, 10: vertical ramp
	NET_C(V12, U1.VCC, U2.VCC, U3.VCC, U4.VCC)
	NET_C(GND, U1.GND, U2.GND, U3.GND, U4.GND)
	// Model addition: the netlist LM3900 model has no input clamp. According
	// to the data sheet (note 3), clamp transistors hold the inputs at about
	// -0.3 V. Without them the current mirror pulls U4.MINUS to -70 V at
	// reset and the integrator hangs. Substitute: diode GND -> input.
	DIODE(DCL1, "D(IS=1e-12 N=1)")
	DIODE(DCL2, "D(IS=1e-12 N=1)")
	DIODE(DCL3, "D(IS=1e-12 N=1)")
	DIODE(DCL4, "D(IS=1e-12 N=1)")
	NET_C(GND, DCL1.A, DCL2.A, DCL3.A, DCL4.A)
	NET_C(U1.MINUS, DCL1.K)
	NET_C(U2.MINUS, DCL2.K)
	NET_C(U3.MINUS, DCL3.K)
	NET_C(U4.MINUS, DCL4.K)

	// inputs from ET-3: 2ET3 = CE2 = I.5 = M.Q2 (HBL), 4ET3 = CE4 = E3 (K reset)
	RES(R439, RES_K(1))
	NET_C(M.9, R439.1)
	NET_C(R439.2, U2.PLUS)
	RES(R441, RES_K(220))
	NET_C(V12, R441.1)
	NET_C(R441.2, U2.MINUS)
	RES(R438, RES_K(1.2))
	NET_C(V12, R438.1)
	NET_C(R438.2, U2.OUT)
	// C427: drawn between U2.OUT and +12 V in the schematics (schematic
	// error). Measured on the unit: C427 sits between CA3401E pin 4 and
	// pin 3, so it is the integrator feedback OUT -> MINUS.
	CAP(C427, CAP_P(330))
	NET_C(U2.OUT, C427.1)
	NET_C(C427.2, U2.MINUS)

	RES(R436, RES_K(47))
	NET_C(U2.OUT, R436.1)
	NET_C(R436.2, U1.MINUS)
	RES(R435, RES_K(39))
	NET_C(M.9, R435.1)
	NET_C(R435.2, U1.PLUS)
	CAP(C421, CAP_P(150))
	NET_C(U1.OUT, C421.1)
	NET_C(C421.2, U1.MINUS)

	RES(R432, RES_K(27))
	POT(R431, RES_K(10))              // trimmer: circle horizontal
	POT(R430, RES_K(50))              // trimmer: circle vertical
	RES(R429, RES_K(100))
	CAP(C423, CAP_N(100))
	NET_C(U1.MINUS, R432.1)
	NET_C(R432.2, R431.1)
	NET_C(R431.2, R431.3, C423.1, R430.1, VM6)   // wiper is tied to V- (like R421/R422)
	NET_C(R430.2, R430.3, R429.1)
	NET_C(R429.2, U3.MINUS)
	NET_C(C423.2, GND)
	PARAM(R431.DIAL, 1.0)            // adjusted for 312 lines: horizontal vertex (at end stop)
	PARAM(R430.DIAL, 0.2)            // adjusted for 312 lines: vertical size/position

	// 4ET3 = K pin 2 = E3 (measured). With K.3 = K.QA, E3 is high for the
	// 24 lines of K count 12 and resets the vertical integrator.
	ALIAS(CIRCLE_V, E.3)
	RES(R437, RES_K(1))
	NET_C(CIRCLE_V, R437.1)
	NET_C(R437.2, U4.PLUS)
	RES(R433, RES_K(3.6))
	NET_C(CIRCLE_V, R433.1)
	NET_C(R433.2, U3.PLUS)
	RES(R440, RES_K(300))
	NET_C(V12, R440.1)
	NET_C(R440.2, U4.MINUS)
	CAP(C426, CAP_N(68))
	NET_C(U4.OUT, C426.1)
	NET_C(C426.2, U4.MINUS)
	CAP(C425, CAP_P(680))
	NET_C(U4.OUT, C425.1)
	NET_C(C425.2, GND)
	RES(R434, RES_K(100))
	NET_C(U4.OUT, R434.1)
	NET_C(R434.2, U3.MINUS)
	CAP(C420, CAP_N(22))
	NET_C(U3.OUT, C420.1)
	NET_C(C420.2, U3.MINUS)
	CAP(C422, CAP_P(330))
	NET_C(U3.MINUS, C422.1)
	NET_C(C422.2, GND)

	// mixing of both parabolas, R426 = centring trimmer
	RES(R425, RES_K(12))
	POT(R426, RES_K(2))
	RES(R427, RES_K(4.3))
	NET_C(U3.OUT, R425.1)
	NET_C(R425.2, R426.1)
	NET_C(R426.3, R427.1)
	NET_C(R427.2, U1.OUT)
	PARAM(R426.DIAL, 0.45)           // adjusted for 312 lines: horizontal/vertical ratio
	ALIAS(KS, R426.2)                 // summing node S
	CAP(C415, CAP_P(330))
	NET_C(KS, C415.1)
	NET_C(C415.2, GND)
	DIODE(D408, "1N914")
	NET_C(KS, D408.A)
	NET_C(D408.K, GND)
	// R422 (circle size trimmer) + R423 from V- to S
	POT(R422, RES_K(5))
	RES(R423, RES_K(3.3))
	NET_C(VM6, R422.1)
	NET_C(R422.2, R422.3, R423.1)
	NET_C(R423.2, KS)
	PARAM(R422.DIAL, 0.0)            // adjusted for 312 lines: size (at end stop)
	// second threshold T: R421 22k from V- to R417 150R -> about -40 mV
	RES(R421, RES_K(22))
	RES(R417, RES_R(150))
	NET_C(VM6, R421.1)
	NET_C(R421.2, R417.1)
	NET_C(R417.2, GND)
	ALIAS(KT, R417.1)
	DIODE(D409, "1N914")
	NET_C(KT, D409.A)
	NET_C(D409.K, KS)

	// CI403 uA711 (macro model above). Comparator 1: +IN (3) = S, -IN (2) = GND.
	// Comparator 2: +IN (5) = T, -IN (6) = S. Output (10) wired-OR,
	// low = S between T and 0 V = circle line. Strobes (9, 13) open.
	NET_REGISTER_DEV(UA711_DIP, C403)
	NET_C(V12, C403.11)
	NET_C(VM6, C403.4)
	NET_C(GND, C403.12, C403.2)
	NET_C(KS, C403.3, C403.6)
	NET_C(KT, C403.5)
	ALIAS(CIRCLE_Q, C403.10)          // 6ET3 -> ET-3 A9
	// Output DAC: one summing node per channel with a 100R load. Levels at 3.9 V logic:
	//   W 1.0, colour 0.75, grey from R/G/B with 0.299/0.587/0.114 * 0.75
	RES(R_RL, RES_R(100))
	NET_C(R_RL.2, GND)
	RES(R_RW, RES_R(150))
	NET_C(X_W.Q, R_RW.1)
	NET_C(R_RW.2, R_RL.1)
	RES(R_RC, RES_R(520))
	NET_C(X_RC.Q, R_RC.1)
	NET_C(R_RC.2, R_RL.1)
	RES(R_RMR, RES_R(1740))
	NET_C(X_RM.Q, R_RMR.1)
	NET_C(R_RMR.2, R_RL.1)
	RES(R_RMG, RES_R(886))
	NET_C(X_GM.Q, R_RMG.1)
	NET_C(R_RMG.2, R_RL.1)
	RES(R_RMB, RES_R(4560))
	NET_C(X_BM.Q, R_RMB.1)
	NET_C(R_RMB.2, R_RL.1)
	ALIAS(VID_R, R_RL.1)
	RES(R_GL, RES_R(100))
	NET_C(R_GL.2, GND)
	RES(R_GW, RES_R(150))
	NET_C(X_W.Q, R_GW.1)
	NET_C(R_GW.2, R_GL.1)
	RES(R_GC, RES_R(520))
	NET_C(X_GC.Q, R_GC.1)
	NET_C(R_GC.2, R_GL.1)
	RES(R_GMR, RES_R(1740))
	NET_C(X_RM.Q, R_GMR.1)
	NET_C(R_GMR.2, R_GL.1)
	RES(R_GMG, RES_R(886))
	NET_C(X_GM.Q, R_GMG.1)
	NET_C(R_GMG.2, R_GL.1)
	RES(R_GMB, RES_R(4560))
	NET_C(X_BM.Q, R_GMB.1)
	NET_C(R_GMB.2, R_GL.1)
	ALIAS(VID_G, R_GL.1)
	RES(R_BL, RES_R(100))
	NET_C(R_BL.2, GND)
	RES(R_BW, RES_R(150))
	NET_C(X_W.Q, R_BW.1)
	NET_C(R_BW.2, R_BL.1)
	RES(R_BC, RES_R(520))
	NET_C(X_BC.Q, R_BC.1)
	NET_C(R_BC.2, R_BL.1)
	RES(R_BMR, RES_R(1740))
	NET_C(X_RM.Q, R_BMR.1)
	NET_C(R_BMR.2, R_BL.1)
	RES(R_BMG, RES_R(886))
	NET_C(X_GM.Q, R_BMG.1)
	NET_C(R_BMG.2, R_BL.1)
	RES(R_BMB, RES_R(4560))
	NET_C(X_BM.Q, R_BMB.1)
	NET_C(R_BMB.2, R_BL.1)
	ALIAS(VID_B, R_BL.1)
}

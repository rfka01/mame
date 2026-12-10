// license:BSD-3-Clause
// copyright-holders:rfka01
/***************************************************************************

    König F 444 C  –  PAL-Farbbildgenerator mit Kreis (Schaltbilder ET-3/ET-4, 7-10-80)

    GENAUE FASSUNG (NETLIST f444c_genau), ca. 0.7 % Echtzeit:
      - C315 220p als Kondensator an B6
      - uA711 als Makromodell nach Datenblatt (UA711_DIP)
      - dynamische Schrittweite bis 2 ns
    Referenz für nltool-Vergleiche. Im Treiber statt NETLIST_NAME(f444c)
    NETLIST_NAME(f444c_genau) eintragen, um sie in MAME zu benutzen.

    Bauteilbuchstaben wie im Schaltbild (auf der Platine sind I und M
    gegenüber dem Schaltbild vertauscht bestückt):
      A  CI300 74LS04      G  CI307 74LS93   (fsc / 16)
      B  CI301 74LS20      H  CI310 74LS93   (Zeilenzähler, Takt G.QD)
      C  CI302 74LS00      I  CI312 74LS73   (FF1 = Bit 8 Zeile, FF2 = fH/2)
      D  CI303 74LS02      J  CI314 74LS93   (/12, Takt I.Q2)
      E  CI304 74LS00      K  CI317 74LS93   (/13, Takt J.QD)
      F  CI305 74LS00      L  CI308 74LS93   (Balkentakt, Reset C12 = B6)
                           M  CI311 74LS73   (FF2 = Zeilenaustastung)
      N, P, Q, R, F und Tastenfeld nicht verfolgt -> Block REKONSTRUKTION
      (aus Datenblatt und Bildschirmfotos).
      Kreis (ET-4): CI404 CA3401E (= LM3900), CI403 uA711.

    Zeiten (fsc = 4.433619 MHz), in nltool gemessen:
      Zeile   = 284 / fsc = 64.06 us  -> 15611 Hz (Datenblatt 15625 +-0.1 %)
      H-Austastung M.Q2 = Zählerstand 224..284 = 13.53 us (Datenblatt 13.5 us)
      Bild    = 2 * 12 * 13 = 312 Zeilen -> 50.0 Hz (K.3 = K.QA gemessen)
      V-Austastung = K-Stand 12 = 24 Zeilen, V-Sync = 2 Zeilen

    Braucht den CLRQ-Fix in nld_7473.cpp.

***************************************************************************/

#include "netlist/devices/net_lib.h"

#include "nl_f444c.h"

// ---------------------------------------------------------------------------
// uA711 Dual Voltage Comparator - Makromodell nach Signetics-Datenblatt
// (uA711-F,K,N; DC-Werte bei V+ = 12 V, V- = -6 V, 25 °C)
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
// Nachgebildet (Datenblatt typ.):
//   Spannungsverstärkung 1500 (zwei begrenzte Stufen 40 x 37.5)
//   Eingangsruhestrom 25 uA je Eingang (fließt in den Baustein)
//   Ausgang high 4.5 V, mit 5 mA Last ca. 3.5 V; Ausgangswiderstand 200 Ohm
//   Ausgang low -0.5 V, Senkstrom 0.8 mA (Pull-down nach V-)
//   Strobe < 0.3 V -> Ausgang 0 V, Strobestrom ca. 1.2..2.5 mA
//   Ansprechzeit ca. 40 ns bei 100 mV Sprung / 5 mV Übersteuerung
//   Beide Komparatoren über Dioden ODER-verknüpft (Pin 10)
// Offsetspannung 0 (Ausgang = 1.4 V bei 0 mV); typ. 1 mV, Vorzeichen exemplarabhängig.
// Nicht nachgebildet:
//   Temperaturgang, Gleichtaktgrenzen, Versorgungsströme.
// ---------------------------------------------------------------------------
static NETLIST_START(UA711_DIP)
{
	// interne Referenzen gegen GND (Pin 12)
	VS(VCH, 4.5)        // Klemme high: interner Knoten max. ~5.1 V
	VS(VCL, 0.7)        // Klemme low:  interner Knoten min. ~0.1 V
	VS(VC2, 8.5)        // Begrenzung der 2. Stufe -> Strobestrom <= ~2.3 mA
	NET_C(VCH.N, VCL.N, VC2.N)

	// --- Komparator 1: -IN Pin 2, +IN Pin 3, STROBE Pin 13
	// --- Komparator 2: -IN Pin 6, +IN Pin 5, STROBE Pin 9
	NET_REGISTER_DEV(UA711_HALF, C1)
	NET_REGISTER_DEV(UA711_HALF, C2)
	NET_C(C1.G0, C2.G0, VCH.N)
	NET_C(C1.VCH, C2.VCH, VCH.P)
	NET_C(C1.VCL, C2.VCL, VCL.P)
	NET_C(C1.VC2, C2.VC2, VC2.P)
	NET_C(C1.VM, C2.VM)
	NET_C(C1.VP, C2.VP)

	// gemeinsamer Ausgang: 200 Ohm, Pull-down nach V- (0.8 mA bei -0.5 V)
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
	// Eingangsruhestrom 25 uA nach V-
	CS(IBP, 25e-6)
	CS(IBM, 25e-6)
	NET_C(IBP.N, IBM.N)

	// Stufe 1: Gain 40, auf +-0.6 V begrenzt
	VCVS(E1, 40)
	PARAM(E1.RO, 1000)
	NET_C(E1.IP, IBP.P)
	NET_C(E1.IN, IBM.P)
	DIODE(D1A, "D(IS=1e-14 N=1)")
	DIODE(D1B, "D(IS=1e-14 N=1)")
	NET_C(E1.OP, D1A.A, D1B.K)
	NET_C(D1A.K, D1B.A, E1.ON)

	// Stufe 2: Gain 37.5, nach oben auf ~9.1 V begrenzt
	VCVS(E2, 37.5)
	PARAM(E2.RO, 1000)
	NET_C(E2.IP, E1.OP)
	NET_C(E2.ON, E1.ON)
	// Verschiebung: Ausgang erreicht die TTL-Schwelle 1.4 V bei 0 mV Differenz
	// (Datenblatt definiert die Offsetspannung bei VOUT = 1.4 V)
	VS(VSH, 0.05333)
	NET_C(VSH.P, E1.ON)
	NET_C(VSH.N, E2.IN)
	DIODE(D2, "D(IS=1e-14 N=1)")
	NET_C(E2.OP, D2.A)

	// interner Knoten: 3.75 k / 33 pF, geklemmt auf 0.1 .. 5.1 V
	RES(RA, RES_K(3.75))
	CAP(CA, CAP_P(33))
	NET_C(E2.OP, RA.1)
	NET_C(RA.2, CA.1)
	NET_C(CA.2, E1.ON)
	DIODE(DH, "D(IS=1e-14 N=1)")
	DIODE(DL, "D(IS=1e-14 N=1)")
	NET_C(RA.2, DH.A, DL.K)

	// Strobe: Diode vom internen Knoten zum Strobe-Pin, 1 M Pull-up nach V+
	DIODE(DS, "D(IS=1e-14 N=1)")
	RES(RSTB, RES_M(1))
	NET_C(RA.2, DS.A)
	NET_C(DS.K, RSTB.1)

	// Ausgang: Puffer (Emitterfolger) + ODER-Diode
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


NETLIST_START(f444c_genau)
{
	SOLVER(Solver, 48000)
	LOCAL_SOURCE(ua711_lib)
	INCLUDE(ua711_lib)
	PARAM(Solver.PARALLEL, 0)
	PARAM(Solver.DYNAMIC_TS, 1)               // für C315 (Resetpuls-Verlängerung)
	PARAM(Solver.DYNAMIC_MIN_TIMESTEP, 2e-9)
	PARAM(NETLIST.USE_DEACTIVATE, 1)

	ANALOG_INPUT(V5, 5)
	ALIAS(VCC, V5)
	TTL_INPUT(high, 1)
	TTL_INPUT(low, 0)
	NET_C(VCC, high.VCC, low.VCC)
	NET_C(GND, high.GND, low.GND)

	// Quarzoszillator CC300 4.43 MHz mit A12/A10 – in Netlist als Taktquelle.
	// Der Ausgang A10 geht über A3->A4 an G.14; die Invertierung spielt für
	// die Zählerlogik keine Rolle.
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
	// Horizontal: G (/16) -> H (/16) -> I.FF1, Rücksetzen bei 284
	// ---------------------------------------------------------------
	NET_C(FSC.Q, A.3)                 // A3 -> A4 Puffer
	NET_C(A.4, G.14)                  // G.CKA
	NET_C(G.12, G.1)                  // QA -> CKB  (/16)
	NET_C(G.11, H.14)                 // G.QD taktet H
	NET_C(H.12, H.1)                  // QA -> CKB  (/16)
	NET_C(H.11, I.1)                  // H.QD taktet I.FF1 (Bit 8)
	NET_C(high, I.14, I.3)            // J1/K1 offen = high -> Toggle

	// B6 = NAND(G.QC, G.QD, H.QA, I.Q1) -> Zählerstand 12+16+256 = 284
	NET_C(G.8,  B.1)
	NET_C(G.11, B.2)
	NET_C(H.12, B.4)
	NET_C(I.12, B.5)
	NET_C(B.6, A.1)
	// C315 220p an B6 verlängert den Resetpuls. Ohne ihn takten die beim
	// Rücksetzen fallenden G/H-Ausgänge die Folgestufen nach dem Reset weiter
	// und die Zeile wird zu kurz. Braucht DYNAMIC_TS.
	CAP(C315, CAP_P(220))
	NET_C(C315.1, B.6)
	NET_C(C315.2, GND)
	NET_C(A.2, G.2, G.3, H.2, H.3)    // Reset G und H (aktiv high)
	NET_C(B.6, I.2)                   // I.CLR1 (aktiv low)

	// ---------------------------------------------------------------
	// Zeilenaustastung: M.FF2, Takt C3 = NAND(H.QB, H.QC), J2 = H.QD
	// ---------------------------------------------------------------
	NET_C(H.8, C.1)
	NET_C(H.9, C.2)
	NET_C(C.3, M.5)                   // M.CLK2
	NET_C(H.11, M.7)                  // M.J2
	NET_C(high, M.10)                 // M.K2 offen
	NET_C(B.6, M.6)                   // M.CLR2
	ALIAS(HBLANK, M.9)                // high = Austastung (Stand 224..284)
	ALIAS(HBLANK_Q, M.8)

	NET_C(C.3, C.4, C.5)              // C6 = AND(H.QB, H.QC)
	NET_C(C.6, C.9)
	NET_C(H.12, C.10)                 // C8 = NAND(H.QA, H.QB, H.QC) – Ziel noch offen

	// R320 100R + R321 1k (Trimmer) + C318 2n7: RC-Verzögerung an C3,
	// vermutlich Lage/Breite des Zeilensyncs bzw. Burst. Ziel UNSICHER.
	// Noch nicht eingebaut, aus demselben Grund wie C315 (Logiknetz würde analog).
	// Wird beim Sync-Pfad als Verzögerung nachgebildet, sobald das Ziel klar ist.

	// ---------------------------------------------------------------
	// Vertikal: I.FF2 (fH/2) -> J (/12) -> K (/12)
	// ---------------------------------------------------------------
	NET_C(M.9, I.5)                   // I.CLK2 = HBLANK (fallende Flanke = Zeilenbeginn), auch CE2 -> 7ET4
	NET_C(high, I.7, I.10)            // J2/K2 offen
	NET_C(I.6, high)                  // I.CLR2: im Schaltbild nicht gezeichnet, nicht gemessen
	NET_C(I.9, J.14)                  // I.Q2 taktet J
	NET_C(J.12, J.1)                  // QA -> CKB
	NET_C(J.11, J.2)                  // R0(1) = QD
	NET_C(J.8,  J.3)                  // R0(2) = QC   -> /12
	NET_C(J.11, K.14)                 // J.QD taktet K
	NET_C(K.12, K.1)                  // QA -> CKB

	// K-Rücksetzen über E: E8 = NAND(K.QC, K.QD), E3 = NOT E8 -> /12
	NET_C(K.8,  E.12, E.10)
	NET_C(K.11, E.9)
	NET_C(K.9,  E.13)                 // E11 = NAND(K.QB, K.QC) – Ziel noch offen
	NET_C(E.8, E.1, E.2)
	NET_C(E.3, K.2)                   // auch CE4 -> 6ET4 (Kreisgenerator), gemessen
	// Gemessen: K.3 hängt an K.1/K.12 (= K.QA), nicht an K.2 wie im Schaltbild.
	// -> Reset bei Stand 13, 13 x 24 = 312 Zeilen = 50.0 Hz (Datenblatt).
	NET_C(K.12, K.3)

	// D13 = NOR(J.QD, E8);  D1 = NOT D13 -> M.J1
	NET_C(J.11, D.12)
	NET_C(E.8,  D.11)
	NET_C(D.13, D.2, D.3)
	NET_C(D.1,  M.14)                 // M.J1
	NET_C(high, M.3)                  // M.K1 offen
	NET_C(I.13, M.1)                  // M.CLK1 = I.Q1' (fällt bei Stand 256)

	// ---------------------------------------------------------------
	// Balkentakt: L (/14 an fsc/2 -> 8 Balken à 6.32 us = 50.5 us aktiv)
	// ---------------------------------------------------------------
	NET_C(G.12, L.14)
	NET_C(L.12, L.1)
	NET_C(L.8, B.12, B.13)
	NET_C(L.9, B.10)
	NET_C(L.11, B.9)                  // gemessen: fehlender Punkt im Schaltbild
	// Gemessen: C12 und C13 sind getrennt (im Schaltbild verbunden gezeichnet).
	// C13 = B8 (L-Stand 14), C12 = B6 (Zeilenende) -> L startet jede Zeile neu,
	// deshalb stehen die Farbbalken.
	NET_C(B.8, C.13)
	NET_C(B.6, C.12)
	NET_C(C.11, L.2, L.3)
	NET_C(L.11, A.5)                  // gemessen
	NET_C(A.6, M.2)                   // M.CLR1

	// noch nicht beschaltete Gatter/Eingänge auf definierte Pegel
	NET_C(low, A.11, A.13, D.5, D.6, D.8, D.9, E.4, E.5)

	// ===============================================================
	// REKONSTRUKTION
	// Alles ab hier ist NICHT aus dem Schaltbild verfolgt, sondern aus
	// Datenblatt und Bildschirmfotos des echten Geräts abgeleitet. Es hängt
	// an den verifizierten Zählern oben und erzeugt dieselben Testbilder.
	// Wo möglich werden echte Schaltbildsignale benutzt (C8, E11, M.Q2).
	// Ersetzen, sobald N, P, Q, R, F und das Tastenfeld verfolgt sind.
	// ===============================================================

	// Tasten (1 = gedrückt). Nummern wie Bedienelemente in der Anleitung.
	TTL_INPUT(BTN_GRID,  0)           // 3  Gitter
	TTL_INPUT(BTN_CROSS, 0)           // 4  Zentrierkreuz
	TTL_INPUT(BTN_DOTS,  0)           // 5  Punkte
	TTL_INPUT(BTN_CHECK, 0)           // 6  Schachbrett
	TTL_INPUT(BTN_BARS,  1)           // 7  Normfarbbalken
	TTL_INPUT(BTN_RED,   0)           // 8  Rotfläche
	TTL_INPUT(BTN_GREEN, 0)           // 9  Grünfläche
	TTL_INPUT(BTN_VEC,   0)           // 10 Viervektoren
	TTL_INPUT(BTN_COLOR, 1)           // 13 Color (aus = Grautreppe/Graufläche)
	TTL_INPUT(BTN_KREIS, 0)           // 12 Kreis
	NET_C(VCC, BTN_GRID.VCC, BTN_CROSS.VCC, BTN_DOTS.VCC, BTN_CHECK.VCC, BTN_BARS.VCC,
		BTN_RED.VCC, BTN_GREEN.VCC, BTN_VEC.VCC, BTN_COLOR.VCC, BTN_KREIS.VCC)
	NET_C(GND, BTN_GRID.GND, BTN_CROSS.GND, BTN_DOTS.GND, BTN_CHECK.GND, BTN_BARS.GND,
		BTN_RED.GND, BTN_GREEN.GND, BTN_VEC.GND, BTN_COLOR.GND, BTN_KREIS.GND)

	// --- Inverter für Zählerbits ---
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


	// --- Balkenzähler (Original: P 74LS76 + Q 7472), Takt L.QD, Reset in HBL
	TTL_7493_DIP(XB)
	NET_C(VCC, XB.5)
	NET_C(GND, XB.10)
	NET_C(L.11, XB.14)
	NET_C(XB.12, XB.1)
	NET_C(M.9, XB.2, XB.3)
	ALIAS(BAR0, XB.12)
	ALIAS(BAR1, XB.9)
	ALIAS(BAR2, XB.8)

	// --- Vertikale Austastung: K == 12 (24 Zeilen); sichtbar K = 0..11,
	//     Bildmitte = Beginn von K == 6, passt zum Zentrierkreuz an E11.
	// V-Austastung = K-Stand 12 = E3 (Schaltbild-Signal, 24 Zeilen)
	TTL_7408_AND(X_VBL, E.3, high)
	TTL_7402_NOR(X_ACT, M.9, X_VBL.Q)                   // high = sichtbarer Bereich

	// --- H-Sync: H = 14 ab G.QD bis Stand 256 -> 232..255 = 5.4 us, Schwarzschulter
	//     vorn 1.8 us. Original vermutlich C3 verzögert über R320/R321/C318.
	TTL_7432_OR(X_HS0, H.12, G.11)
	TTL_7421_AND(X_HS, H.9, H.8, H.11, X_HS0.Q)
	// --- V-Sync: K == 12 und J == 2 -> 2 Zeilen (128 us, Datenblatt)
	TTL_7430_NAND(X_VSQ, E.3, NJ0.Q, J.9, NJ2.Q, NJ3.Q, high, high, high)
	TTL_7404_INVERT(X_VS, X_VSQ.Q)
	// Composite-Sync ohne Trabanten: V-Sync durchgehend (2 Zeilen). Mit
	// invertiertem H-Puls im V-Sync (XOR) erkennt fixfreq den V-Sync doppelt
	// und stellt 100 Hz ein (halbe Bilder).
	TTL_7432_OR(X_CS, X_HS.Q, X_VS.Q)                   // high = Sync
	TTL_7404_INVERT(X_CSQ, X_CS.Q)                      // low  = Sync
	ALIAS(CSYNC_Q, X_CSQ.Q)
	// Sync-Ausgang für fixfreq: Teiler 1k/100R -> high ca. 0.35 V, low ca. 0.01 V,
	// damit dieselbe Schwelle (0.05 V) für Sync und Schwarzwert passt.
	RES(R_SY1, RES_K(1))
	RES(R_SY2, RES_R(100))
	NET_C(X_CSQ.Q, R_SY1.1)
	NET_C(R_SY1.2, R_SY2.1)
	NET_C(R_SY2.2, GND)
	ALIAS(VID_SYNC, R_SY1.2)

	// --- Gitterlinien
	TTL_7427_NOR(X_G012, G.12, G.9, G.8)
	TTL_7408_AND(X_VL, X_G012.Q, NG3.Q)                 // G == 0: 14 senkrechte Linien à 0.23 us
	TTL_7427_NOR(X_J012, J.12, J.9, J.8)
	TTL_7410_NAND(X_HLQ, X_J012.Q, NJ3.Q, NI2.Q)        // J == 0, erste Zeile: 12 waagerechte Linien
	TTL_7404_INVERT(X_HL, X_HLQ.Q)
	TTL_7404_INVERT(X_H7A, C.8)                         // C8 = NAND(H.QA,QB,QC) aus dem Schaltbild
	TTL_7408_AND(X_H7, X_H7A.Q, NH3.Q)                  // H == 7: Bildmitte waagerecht
	TTL_7427_NOR(X_K6, E.11, K.12, K.11)                // K == 6: Bildmitte senkrecht

	TTL_7432_OR(X_GRID, X_VL.Q, X_HL.Q)
	TTL_7408_AND(X_DOTS, X_VL.Q, X_HL.Q)
	TTL_7408_AND(X_CV, X_VL.Q, X_H7.Q)
	TTL_7408_AND(X_CH, X_HL.Q, X_K6.Q)
	TTL_7432_OR(X_CROSS, X_CV.Q, X_CH.Q)
	TTL_7408_AND(X_CDOT, X_CV.Q, X_CH.Q)                // Punkte + Kreuz = nur Mittelpunkt
	TTL_7486_XOR(X_CHK, H.9, K.9)                       // Schachbrett 7 x 6

	// Auswahl weiße Überlagerung W
	TTL_7404_INVERT(X_NDOTS, BTN_DOTS)
	TTL_7404_INVERT(X_NCROSS, BTN_CROSS)
	TTL_7410_NAND(X_W1, BTN_GRID, X_GRID.Q, X_ACT.Q)
	TTL_7410_NAND(X_W2, BTN_CHECK, X_CHK.Q, X_ACT.Q)
	TTL_7420_NAND(X_W3, BTN_DOTS, X_NCROSS.Q, X_DOTS.Q, X_ACT.Q)
	TTL_7420_NAND(X_W4, BTN_CROSS, X_NDOTS.Q, X_CROSS.Q, X_ACT.Q)
	TTL_7420_NAND(X_W5, BTN_CROSS, BTN_DOTS, X_CDOT.Q, X_ACT.Q)
	// Kreis: 711-Ausgang über A9/A8 (Schaltbild ET-3), low = Kreislinie
	NET_C(KREIS_Q, A.9)
	TTL_7410_NAND(X_W6, BTN_KREIS, A.8, X_ACT.Q)
	TTL_7430_NAND(X_W, X_W1.Q, X_W2.Q, X_W3.Q, X_W4.Q, X_W5.Q, X_W6.Q, high, high)  // high = weiß

	// --- Hintergrundfarbe (75 %), Balkenfolge weiß gelb cyan grün magenta rot blau schwarz
	//     R = /BAR1, G = /BAR2, B = /BAR0. Viervektoren (doppelte Breite, Foto):
	//     gelb cyan magenta blau -> R = /BAR1, G = /BAR2, B = BAR1 | BAR2.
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

	// Farbe an / aus, nur im sichtbaren Bereich
	TTL_7404_INVERT(X_NCOL, BTN_COLOR)
	TTL_7411_AND(X_RC, X_RB.Q, X_ACT.Q, BTN_COLOR)
	TTL_7411_AND(X_GC, X_GB.Q, X_ACT.Q, BTN_COLOR)
	TTL_7411_AND(X_BC, X_BB.Q, X_ACT.Q, BTN_COLOR)
	TTL_7411_AND(X_RM, X_RB.Q, X_ACT.Q, X_NCOL.Q)
	TTL_7411_AND(X_GM, X_GB.Q, X_ACT.Q, X_NCOL.Q)
	TTL_7411_AND(X_BM, X_BB.Q, X_ACT.Q, X_NCOL.Q)


	// ===============================================================
	// KREIS (Schaltbild ET-4): CI404 MC3401 (= LM3900), CI403 uA711
	// Bauteilwerte aus dem Schaltbild. Versorgung: V+ = +12 V (7812),
	// V- des 711 = -6.2 V (Referenzdiode D407 1N825, Annahme).
	// MC3401-Pins: Verst. 1 = 1+/6-/5, 2 = 2+/3-/4, 3 = 13+/8-/9, 4 = 12+/11-/10
	// ===============================================================
	ANALOG_INPUT(V12, 12)
	ANALOG_INPUT(VM6, -6.2)           // gemessen: -6.19 V an LM711CN Pin 4

	LM3900(U1)        // Pins 1, 6, 5: waagerechte Parabel
	LM3900(U2)        // Pins 2, 3, 4: HBL-Pulsformer
	LM3900(U3)        // Pins 13, 8, 9: senkrechte Parabel
	LM3900(U4)        // Pins 12, 11, 10: senkrechter Sägezahn
	NET_C(V12, U1.VCC, U2.VCC, U3.VCC, U4.VCC)
	NET_C(GND, U1.GND, U2.GND, U3.GND, U4.GND)
	// Modellergänzung: Das LM3900-Modell der Netlist hat keine Eingangsklemmung.
	// Laut Datenblatt (Note 3) halten Klemmtransistoren die Eingänge bei ca.
	// -0.3 V. Ohne sie zieht der Stromspiegel U4.MINUS beim Rücksetzen auf
	// -70 V und der Integrator hängt. Ersatz: Diode GND -> Eingang.
	DIODE(DCL1, "D(IS=1e-12 N=1)")
	DIODE(DCL2, "D(IS=1e-12 N=1)")
	DIODE(DCL3, "D(IS=1e-12 N=1)")
	DIODE(DCL4, "D(IS=1e-12 N=1)")
	NET_C(GND, DCL1.A, DCL2.A, DCL3.A, DCL4.A)
	NET_C(U1.MINUS, DCL1.K)
	NET_C(U2.MINUS, DCL2.K)
	NET_C(U3.MINUS, DCL3.K)
	NET_C(U4.MINUS, DCL4.K)

	// Eingänge von ET-3: 2ET3 = CE2 = I.5 = M.Q2 (HBL), 4ET3 = CE4 = E3 (K-Reset)
	RES(R439, RES_K(1))
	NET_C(M.9, R439.1)
	NET_C(R439.2, U2.PLUS)
	RES(R441, RES_K(220))
	NET_C(V12, R441.1)
	NET_C(R441.2, U2.MINUS)
	RES(R438, RES_K(1.2))
	NET_C(V12, R438.1)
	NET_C(R438.2, U2.OUT)
	// C427: im Schaltbild zwischen U2.OUT und +12 V gezeichnet (Fehler im
	// Schaltbild). Am Gerät gemessen 2026-12-10: C427 liegt zwischen CA3401E
	// Pin 4 und Pin 3, ist also die Integrator-Rückkopplung OUT -> MINUS.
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
	POT(R431, RES_K(10))              // Trimmer: Kreis waagerecht
	POT(R430, RES_K(50))              // Trimmer: Kreis senkrecht
	RES(R429, RES_K(100))
	CAP(C423, CAP_N(100))
	NET_C(U1.MINUS, R432.1)
	NET_C(R432.2, R431.1)
	NET_C(R431.2, R431.3, C423.1, R430.1, VM6)   // Abgriff liegt auf V- (wie R421/R422)
	NET_C(R430.2, R430.3, R429.1)
	NET_C(R429.2, U3.MINUS)
	NET_C(C423.2, GND)
	PARAM(R431.DIAL, 1.0)            // abgeglichen für 312 Zeilen: waagerechter Scheitel (am Anschlag)
	PARAM(R430.DIAL, 0.2)            // abgeglichen für 312 Zeilen: senkrechte Größe/Lage

	// 4ET3 = K Pin 2 = E3 (gemessen). Mit K.3 = K.QA ist E3 während K-Stand 12
	// 24 Zeilen lang high und setzt den senkrechten Integrator zurück.
	ALIAS(KREIS_V, E.3)
	RES(R437, RES_K(1))
	NET_C(KREIS_V, R437.1)
	NET_C(R437.2, U4.PLUS)
	RES(R433, RES_K(3.6))
	NET_C(KREIS_V, R433.1)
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

	// Mischung beider Parabeln, R426 = Trimmer Zentrierung
	RES(R425, RES_K(12))
	POT(R426, RES_K(2))
	RES(R427, RES_K(4.3))
	NET_C(U3.OUT, R425.1)
	NET_C(R425.2, R426.1)
	NET_C(R426.3, R427.1)
	NET_C(R427.2, U1.OUT)
	PARAM(R426.DIAL, 0.45)           // abgeglichen für 312 Zeilen: Verhältnis waagerecht/senkrecht
	ALIAS(KS, R426.2)                 // Summenknoten S
	CAP(C415, CAP_P(330))
	NET_C(KS, C415.1)
	NET_C(C415.2, GND)
	DIODE(D408, "1N914")
	NET_C(KS, D408.A)
	NET_C(D408.K, GND)
	// R422 (Trimmer Kreisgröße) + R423 von V- auf S
	POT(R422, RES_K(5))
	RES(R423, RES_K(3.3))
	NET_C(VM6, R422.1)
	NET_C(R422.2, R422.3, R423.1)
	NET_C(R423.2, KS)
	PARAM(R422.DIAL, 0.0)            // abgeglichen für 312 Zeilen: Größe (am Anschlag)
	// zweite Schwelle T: R421 22k von V- auf R417 150R -> ca. -40 mV
	RES(R421, RES_K(22))
	RES(R417, RES_R(150))
	NET_C(VM6, R421.1)
	NET_C(R421.2, R417.1)
	NET_C(R417.2, GND)
	ALIAS(KT, R417.1)
	DIODE(D409, "1N914")
	NET_C(KT, D409.A)
	NET_C(D409.K, KS)

	// CI403 uA711 (Makromodell oben). Komparator 1: +IN (3) = S, -IN (2) = GND.
	// Komparator 2: +IN (5) = T, -IN (6) = S. Ausgang (10) ODER-verknüpft,
	// low = S zwischen T und 0 V = Kreislinie. Strobes (9, 13) offen.
	NET_REGISTER_DEV(UA711_DIP, C403)
	NET_C(V12, C403.11)
	NET_C(VM6, C403.4)
	NET_C(GND, C403.12, C403.2)
	NET_C(KS, C403.3, C403.6)
	NET_C(KT, C403.5)
	ALIAS(KREIS_Q, C403.10)           // 6ET3 -> ET-3 A9
	// Ausgabe-DAC: je Kanal Summenknoten mit 100 R Last. Pegel bei 3.9 V Logik:
	//   W 1.0, Farbe 0.75, Grau aus R/G/B mit 0.299/0.587/0.114 * 0.75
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

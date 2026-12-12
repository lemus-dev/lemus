# SP-12 CPU section: clocks, memory map, I/O map, interrupts, front panel

Source: E-mu SP-12 Service Manual (`Emu_SP-12_Service_Manual.pdf`), main board doc S-7600-001
Rev 1.N, sheets 1-6 ("PAGE n OF 21"; sheet N = PDF page 62+N), followed into sheets 7, 8, 9,
10, 16, 17, 20, 21 where a chip select or clock goes. Front panel: doc S-7601-001 Rev 1.B
(PDF 56-57, pages 1-2 of 2, with the S-7611-001 Rev 1.A "TOUCH MOD" piggyback on PDF 58) and
Rev 2.A (PDF 59-61, pages 1-3 of 4, plus page 4 of 4 = ribbon-cable legend on PDF 62).
All sheets re-rendered at the scan's native 600 dpi (CCITT bilevel) and read in crops.

Cross-checks: theory of operation (PDF 16-30), debug EPROM text (PDF 38-47), net list
(PDF 51-55, read as images, OCR is incomplete), parts list (PDF 111-114, read as images),
the third-party GAL re-creation of IC62 (`SP12_IC62_from_PAL12H6.jed`) and, only where the
drawing cannot answer, the v2.6 program ROMs (`dl/x/Emu SP12 Turbo EPROM Firmware (v2.6)/
SP12A26.Bin` at 0000, `SP12B26.Bin` at 4000, disassembled with z80dasm).

Conventions
- Citations: `S4 IC61-15` = sheet 4, IC61 pin 15. `FP1` = front panel Rev 1.B, `FP2` = Rev 2.A,
  `TM` = touch-mod piggyback. `main CN1-n` / `panel CN1-n` = the two ends of the 50-way ribbon.
- **INFERENCE** = my deduction, evidence given. **FW** = seen in the v2.6 disassembly (address).
  **JED** = from the decoded GAL fuse map (see 3.2 for why it is not the factory part).
- Signal names keep the schematic spelling without the `.D` suffix (`-CSWPBL` = `-CSWPBL.D`).
- Port addresses are Z-80 A7..A0 (A15..A8 are not decoded by any I/O select).

---------------------------------------------------------------------------------------------

## 1. Clocks

### 1.1 Oscillator and dividers (sheet 1, "Clocks and CPU")

- Y1 XTAL **20 MHz** (S1, label "Y1 XTAL 20MHz"), in a two-inverter oscillator: IC78 74S04
  p1->p2, R19 (680 ohm, parts list) from p1 to p2, IC78 p3->p4 buffers; the 20 MHz node
  (IC78-4 / Y1-2) feeds IC79-3, IC79-11 and IC77-10.
- **Divide by 3**: IC79 74HCT74 (both halves clocked by 20 MHz: CLK p3, p11; /S, /R tied +5V).
  IC82 74HCT00 NAND p1 = IC79-9 (Q2), p2 = IC79-5 (Q1), out p3 -> IC79-2 (D1); IC79-5 -> IC79-12
  (D2). INFERENCE (state walk): (Q1,Q2) cycles 10 -> 11 -> 01 -> 10, so IC79-9 =
  **6.6667 MHz**, duty 2/3.
- **Divide by 10**: IC77 74LS290 (drawn "74LS290"; the debug-EPROM text says 74LS190, parts
  list says 74LS290): CLK0 p10 = 20 MHz, Q0 p9 -> CLK1 p11 (BCD), set/reset p1, p3, p12, p13
  grounded. Q3 p8 -> **+C2MHZ = 2.000 MHz** (INFERENCE: 74LS290 QD in BCD mode is high for 2 of
  10 counts, so 20 % duty).
- **Divide by 2..256**: IC80 + IC81 74HCT163 (all D inputs, /LD p9, /CLR p1 tied +5V; both
  CLK p2 = IC79-9 6.667 MHz). IC80 ET p10 = EP p7 = +5V; IC80 CO p15 -> IC81 EP p7; IC81
  ET p10 = +5V.

| Signal | Pin | Divide of 6.667 MHz | Frequency | Net list note |
|---|---|---|---|---|
| +C3MHZ | IC80-14 (QA) | /2 | 3.333 MHz | "Microcontroller Clock" -> sheets 4 (IC62), 7 |
| -UCK | IC80-13 (QB) | /4 | 1.667 MHz | "uC Main Clock Inverted" -> 4, 7, 16 |
| +UCNT0 | IC80-12 (QC) | /8 | 833.3 kHz | "uC State Counter Bit 0" -> 4, 7, 16 |
| +UCNT1 | IC80-11 (QD) | /16 | 416.7 kHz | bit 1 -> 4, 7, 16; also ADC + SAR clock |
| +UCNT2 | IC81-14 (QA) | /32 | 208.3 kHz | bit 2 -> 4, 7, 16 |
| +UCNL0 | IC81-13 (QB) | /64 | 104.2 kHz | "uC Channel Address 0" -> 7, 16 |
| +UCNL1 | IC81-12 (QC) | /128 | 52.08 kHz | channel address 1 |
| +UCNL2 | IC81-11 (QD) | /256 | 26.04 kHz | channel address 2 |
| +CNL7 | IC81-15 (CO) | /256 pulse | 26.04 kHz, high 2.4 us | "Channel 7 Clock for Sampling" -> 17 |
| +C2MHZ | IC77-8 | (20 MHz /10) | 2.000 MHz | "2 MHZ Clock" -> 2 |

INFERENCE from the counter chain: the µC has 8 states per channel (UCNT2..0 changes every
0.6 µs = one -UCK cycle), 8 channel slots (UCNL2..0, 4.8 µs each), so one full 8-channel frame
is 38.4 µs = **26.04 kHz**. CNL7 (IC81 CO, high when IC81 = 1111 i.e. channel 7, UCNT2 = 1)
starts the sampling SAR once per frame (S17 IC83-13 -> IC83-12 -> IC72 /SC p14), so the
hardware sampling rate on this drawing is also 26.04 kHz.

### 1.2 CPU clock

- +C3MHZ -> IC78 74S04 p13->p12 -> p11->p10 -> **Z-80 CLK IC107-6**, R32 330 ohm pull-up to
  +5V; the same node is **+PHI** (S1) -> SIO IC106-20 and CTC IC108-15 (S2).
- So the Z-80A, SIO and CTC run at **20 MHz / 6 = 3.3333 MHz** (theory text: "3.3 MHz"), in
  phase with +C3MHZ (two inversions; the PAL IC62 uses +C3MHZ and -UCK for timing).

### 1.3 SIO and CTC clocks (sheet 2)

- SIO channel A: RXCA IC106-13 and TXCA IC106-14 both = **+C2MHZ (2 MHz)**. FW 0x0EBD
  programs WR4 = 0xCC (x64 clock), so MIDI = 2 MHz / 64 = **31.25 kbaud**.
- SIO channel B: TXCB IC106-27 = IC105a Q p9 = **CTC ZC/TO2 / 2** (see 3.6);
  RXCB IC106-28 = IC94 /Q p12 (SMPTE/sync input one-shot; see 3.6, uncertain item U7).
- CTC: no external clock other than PHI; CLK/TRG1 and CLK/TRG3 are driven (3.5).

### 1.4 Derived clocks leaving the CPU sheets

+C2MHZ (-> S2), +C3MHZ (-> S4 IC62-1, S7), -UCK (-> S4 IC62-2, S7, S16 IC69-1),
+UCNT0..2 (-> S4 IC62-3..5, S7, S16), +UCNL0..2 (-> S7, S16), +CNL7 (-> S17), +PHI (-> S2),
+UCNT1 also clocks the slider ADC (S5 IC40-10) and the sampling SAR (S17 IC72-13).

---------------------------------------------------------------------------------------------

## 2. Memory map

### 2.1 Decoder (sheet 3, "Program Memory")

IC110 74HCT138: A p1 = +A13, B p2 = +A14, C p3 = +A15; G1 p6 = +5V, /G2A p4 = -MREQ,
/G2B p5 = GND. Outputs: Y0 p15, Y1 p14, Y2 p13, Y3 p12 used on sheet 3; Y4 p11 -> -MSEL4,
Y5 p10 -> -MSEL5, Y6 p9 -> -MSEL6, Y7 p7 -> -MSEL7 (to sheet 4). No PAL in the memory decode.
No -RD/-WR gating of chip enables; OE = -RD and WE = -WR on every part. Refresh cycles
(-MREQ with RFSH) also select a chip, without a strobe.

### 2.2 Map

| Range | Size | Part | Chip enable (evidence) | Other pins |
|---|---|---|---|---|
| 0000-3FFF | 16 KB | IC114 27128 EPROM, label "SP12 A" (parts list IP337) | /CE p20 = IC109 74HCT08 p3 = AND(IC110-Y0 p15 -> IC109-1, IC110-Y1 p14 -> IC109-2), i.e. low for A15..A13 = 000 or 001 | A0-A13 (A13 p26), /OE p22 = -RD; PGM p27 and VPP p1 tied +5V |
| 4000-5FFF | 8 KB | IC115 2764 EPROM, label "SP12 B2" (parts list IP338); early boards "B1" (see 5.6) | /CE p20 = IC110-Y2 p13 | A0-A12, /OE p22 = -RD; p27, p1 = +5V |
| 6000-7FFF | 8 KB | IC116 6264 RAM (standard) | /CE1 p20 = IC110-Y3 p12; CE2 p26 = +PWROK | /OE p22 = -RD (same node as IC115-22), /WE p27 = -WR |
| 8000-9FFF | 8 KB | IC120 6264 RAM (standard) | /CE1 p20 = -MSEL4 (IC110-Y4) | S4; CE2 p26 = +PWROK |
| A000-BFFF | 8 KB | IC119 6264 RAM (optional) | /CE1 p20 = -MSEL5 | S4; CE2 p26 = +PWROK |
| C000-DFFF | 8 KB | IC118 "SEQ-MEM (6264)" (optional) | /CE1 p20 = -MSEL6 | S4; CE2 p26 = +PWROK |
| E000-FFFF | 8 KB | IC117 "SEQ-MEM (6264)" (optional) | /CE1 p20 = -MSEL7 | S4; CE2 p26 = +PWROK |

- Totals match the theory text (PDF 18): "24K Bytes of EPROM program memory and 40K Bytes of
  battery backed RAM (16K standard, 24K optional)". Standard vs optional is from the parts list
  (PDF 112): 6264 listed for IC116 and IC120 only (plus the sound RAMs); IC117-IC119 are not.
  The drawing itself labels only IC117/IC118 "SEQ-MEM".
- FW (from the sound-memory transcription, `soundmem.md` 1.5): v2.6 sets the CPU RAM top to
  0x9FFF (standard) or 0xFFFF (Turbo), so an emulator should fill A000-FFFF only for the
  expanded configuration. Absent chips leave the data bus undriven (no pull-ups drawn).
- **Battery backing / write protection**: every CPU RAM has CE2 (p26) on **+PWROK**
  (S3 IC116-26, S4 IC117..IC120-26), so all five are deselected when power is not OK.
  Supply rail: S21 has "SEQUENCER MEMORY POWER SELECT" jumper TP9 choosing **VOL** (TP7 = +5V)
  or **NV** (TP8 = +5VW, the VR3 7805 + BA1 lithium battery rail via D11/D13) for the +5VS rail.
  The RAM power pins are not drawn, so which chips sit on +5VS is not shown (U10). Theory:
  "VR3 supplies the +5 volts to all the non-volatile RAMs"; power spec (PDF 37): +5V
  non-volatile >= 2.5 V with power off.

### 2.3 How the CPU reaches sound memory

Sound memory is **not** in the Z-80 memory space. The CPU reaches it only through I/O ports and
the µC (details in `soundmem.md`):

1. Write the sound-memory address (and other per-channel data) into the µC register file:
   port 0x94 (register-file address RA5..0), 0x98 (data low byte), 0x9C (data high byte, which
   also sets the request flag). See 3.4.
2. Bank (SMA18..16) comes from the per-channel byte written at ports 0x80-0x87 (bits D2..D0),
   see 3.4.
3. Read or write the data at port **0x00-0x07** (`-CSSM`, IC61-Y0; FW uses the mirror
   0x40/0x41): S16 IC69 PAL12L6 holds the Z-80 with **-WAIT** (IC69-18 -> IC78-9 -> IC78-8 ->
   -WAIT -> IC107-24) until the µC's CPU-access slot, enables bus driver IC71 74HCT245
   (/EN p19 = IC69-17; A side = SDB11..SDB4, B side = D7..D0; DIR p1 = -WR) or IC70 74HCT245
   (/EN p19 = IC69-16; A side DAH..DAE = SDB3A..SDB0A, DAD..DAA = SDB3B..SDB0B, B side
   = D7..D0; DIR p1 = -WR), and makes -SWEH/-SWEL/-SMOE (IC69-15/14/13).
   IC69 inputs: p19 -INPUT, p12 +A0, p11 -WR, p9 -IORQ, p8 -CSSM, p7..p5 UCNL2..0,
   p4..p2 UCNT2..0, p1 -UCK. **No -RD input**: a -CSSM cycle with -WR high is a read.
   INFERENCE: A0 selects which byte lane (IC71 = upper 8 of 12 bits, IC70 = the two low
   nibbles); the polarity and the wait length are inside IC69 (not in the manual, U2).
4. IC48 (S10) decodes SMA18..16 into ROM/RAM chip selects; its /G2A p4 = **-CESM** from IC62
   (sheet 4), G1 p6 = +PWROK, /G2B p5 = -PWROK.
5. During sampling (-INPUT low) the SAR output (S17 IC72 via IC73/IC74 74HCT244, /OE = -INPUT)
   drives the sound data bus instead of the CPU (theory PDF 28).

---------------------------------------------------------------------------------------------

## 3. I/O map

### 3.1 Decoders (sheet 4)

- **IC61 74HCT138**: A p1 = +A3, B p2 = +A4, C p3 = +A5; **G1 p6 = -M1** (high = not an
  M1 cycle, so interrupt acknowledge never selects it), /G2A p4 = **+A7**, /G2B p5 = -IORQ.
  A6 is **not** decoded (mirrors at +0x40). Y0 p15 -> -CSSM; Y1 p14 -> -CSCTC; Y2 p13 -> -CSSIO;
  Y3 p12 -> IC96 74HCT32 p5, IC96 p4 = -RD, IC96 p6 -> **-CSRPB** (read only);
  Y4..Y7 (p11, p10, p9, p7) drawn as stubs, unused.
- **IC62 PAL12H6** (parts list "12H6 PAL" IT390): inputs p19 +A7, p12 +A6, p11 +A5, p9 +A4,
  p8 -RD, p7 -WR, p6 -IORQ, p5 +UCNT2, p4 +UCNT1, p3 +UCNT0, p2 -UCK, p1 +C3MHZ.
  Outputs: p18 Q5 -> +SHSTB (sheet 18); p17 Q4 -> IC41 G1 p6; p16 Q3 -> +CSWADC; p15 Q2 ->
  +CSRADC; p14 Q1 -> +CSDISP; p13 Q0 -> -CESM. (The p17/p18 lines cross without a dot; p17
  goes up to IC41-6, p18 down to +SHSTB.)
- **IC41 74HCT138**: A p1 = +A2, B p2 = +A3, C p3 = +A4; G1 p6 = IC62-17; /G2A p4, /G2B p5 =
  GND. Y0 p15 -CSWLVL, Y1 p14 -CSWLVH, Y2 p13 -CSWPBL, Y3 p12 -CSWLD0, Y4 p11 -CSWLD1,
  Y5 p10 -CSWAD, Y6 p9 -CSWLO, Y7 p7 -CSWHI. All are write strobes (G1 includes WR, see 3.2).

### 3.2 IC62 equations (JED)

The manual has no PAL listing. `SP12_IC62_from_PAL12H6.jed` is a GAL16V8 re-creation (CUPL
header: Rev 4.0, 24-Oct-2025, signature "IC62") made for a third-party "Turbo" memory upgrade
(`Instructions.txt`: program it, add 16 x 8 KB RAMs, run OS 2.6). Decoded with the GAL16V8
simple-mode column map (MAME jedutil `pinfusecolumns_combinatorialsimple`; SYN=1, AC0=0;
AC1=1 on pins 12, 19 = inputs; XOR=1 on pins 13-18 = active-high outputs, as the 12H6 is):

```
IC41 G1 (p17) = A7 & /A6 & /A5 & IORQ & WR                          writes 0x80-0x9F
+CSWADC (p16) = A7 &  A6 & /A5 & /A4 & IORQ & WR                     OUT 0xC0-0xCF
+CSRADC (p15) = A7 &  A6 & /A5 & /A4 & IORQ & RD                     IN  0xC0-0xCF
+CSDISP (p14) = A7 & /A6 &  A5 & IORQ & (RD | WR)                    0xA0-0xBF
+SHSTB  (p18) = UCNT=000 | (UCNT2 & UCNT1) | (UCNT2 & UCNT0) | (UCNT2 & -UCK & C3MHZ)
-CESM   (p13) = /A7 & A6 & /A5 & /A4 & IORQ & WR & UCNT=101 & (-UCK == C3MHZ)
```
(IORQ/RD/WR = strobe asserted; in the SHSTB term "-UCK" means the -UCK net is high.)

Caveat: this is the Turbo part, not a read-out of the factory PAL. Q1-Q4 match the drawing
(inputs, output names, every port the firmware uses), so they are probably unchanged; Q0
(-CESM) is the output most likely altered by the Turbo kit (FW Turbo detection reads the LCD
back at 0xB3, which needs this +CSDISP equation; see `soundmem.md` 1.5). Without a factory
dump, -CESM and SHSTB of a stock board are open (U1).

### 3.3 Port table

| Port(s) | R/W | Decode | Device / function |
|---|---|---|---|
| 0x00-0x07 (mirror 0x40-0x47; FW uses 0x40/0x41) | R/W | IC61-Y0 -> -CSSM -> IC69 PAL | Sound memory data via IC70/IC71, A0 = byte lane, -WAIT stretched (2.3) |
| 0x08-0x0B (mirrors 0x0C-0x0F, 0x48-0x4F; FW uses 0x48-0x4B) | R/W | IC61-Y1 -> -CSCTC; CTC CS0 p18 = A0, CS1 p19 = A1, /CE p16 | CTC IC108 channel 0..3 |
| 0x10-0x13 (mirrors 0x14-0x17, 0x50-0x57; FW uses 0x50-0x53) | R/W | IC61-Y2 -> -CSSIO; SIO C/D p33 = A0, B/A p34 = A1, /CE p35 | SIO IC106: +0 A data, +1 A control, +2 B data, +3 B control |
| 0x18-0x1F (mirror 0x58-0x5F; FW uses 0x58) | R | IC61-Y3 OR -RD -> -CSRPB -> IC39 /OE p1 and p19 | Button columns D7..D3 + footswitches D2..D0 (3.7) |
| 0x20-0x3F, 0x60-0x7F | - | IC61 Y4-Y7 unconnected | nothing |
| 0x80-0x83 | W | IC41-Y0 -CSWLVL; A1,A0 = 670 word | Level/bank byte, channels 0-3 (3.4) |
| 0x84-0x87 | W | IC41-Y1 -CSWLVH | Level/bank byte, channels 4-7 |
| 0x88-0x8B | W | IC41-Y2 -CSWPBL -> IC31 74LS273 CLK p11 | Misc latch: row, SMPTE, gain, input, metronome (3.5) |
| 0x8C-0x8F | W | IC41-Y3 -CSWLD0 -> IC30 74HCT273 CLK p11 | LED latch 0 (5.3) |
| 0x90-0x93 | W | IC41-Y4 -CSWLD1 -> IC29 74HCT273 CLK p11 | LED latch 1 (5.3) |
| 0x94-0x97 | W | IC41-Y5 -CSWAD -> S7 IC63 74HCT174 CLK p9 | µC register-file address D5..D0 |
| 0x98-0x9B | W | IC41-Y6 -CSWLO -> S9 IC32 CLK p11 | µC register-file input latch, low byte |
| 0x9C-0x9F | W | IC41-Y7 -CSWHI -> S9 IC12 CLK p11 + S7 IC60-3 | µC input latch high byte + request flag |
| 0xA0-0xBF | R/W | IC62 +CSDISP -> LCD E | LCD module: A0 = RS, A1 = R/W (A2-A4 ignored) (3.8) |
| 0xC0-0xCF | W | IC62 +CSWADC -> IC40 ALE p22 + START p6 | Slider ADC: select input D2..D0 and start |
| 0xC0-0xCF | R | IC62 +CSRADC -> IC40 OE p9 | Slider ADC result |
| 0xD0-0xFF | - | none | nothing |

FW port census (immediate IN/OUT in v2.6): 0x40, 0x41, 0x48-0x4B, 0x50-0x53, 0x58, 0x88,
0x8C, 0x90, 0x94, 0x98, 0x9C, 0xA0, 0xA1, 0xB3, 0xC0 (plus a few stray hits in data areas:
0x03, 0x16, 0x2A, 0x39, 0xD6). Every used port lands on a decode above.

### 3.4 The five µC interface ports (sheets 7, 8, 9)

Theory (PDF 28-30) names five CPU -> µC interfaces; on the drawing they are:

1. **Register-file input latch** (theory "first"): S9 IC32 74HCT374 (CLK p11 = -CSWLO, port
   0x98) = low byte, S9 IC12 74HCT374 (CLK p11 = -CSWHI, port 0x9C) = high byte; D inputs
   = D7..D0, /OE p1 of both = -DOE (µC data-latch output enable). Parts list calls IC12/IC32
   74HCT373 (U11).
2. **Register-file RAM address latch**: S7 IC63 74HCT174 (CLK p9 = -CSWAD, port 0x94;
   /RST p1 = +5V): D5->QA p2, D4->QB p5, D3->QC p7, D2->QD p10, D1->QE p12, D0->QF p15.
   Through IC65/IC64 74HCT157 (select p1 = +UCK, /EN p15 = IC109-6 / GND) QA..QC -> DB1/DC1/
   DD1 of IC65 -> **RA5, RA4, RA3**; QD..QF -> IC64 DB1/DC1/DD1 -> **RA2, RA1, RA0**. So the CPU
   address (64 words) is put on RA5..0 while +UCK is high; the µC's own address while low.
3. **Sound level register** and 4. **bank select register** share the same bytes (S8):
   four 74HCT670 4x4 register files, write address WA1 p13 = **+A1**, WA0 p14 = **+A0**.
   - Port 0x80-0x83 (-CSWLVL -> /WE p12 of IC87 and IC84): IC87 DD..DA = D7..D4,
     IC84 DD..DA = D3..D0; read /OE p11 = +CNLS2, RA1/RA0 = CNLS1/CNLS0 -> **channels 0-3**.
   - Port 0x84-0x87 (-CSWLVH -> /WE of IC86 and IC85): IC86 = D7..D4, IC85 = D3..D0; read
     /OE = -CNLS2 -> **channels 4-7**.
   - Byte layout per channel: **D7..D4** (IC87/IC86 QD..QA) -> IC88 74S288 "D2LOG" A4..A1;
     **D3** (IC84/IC85 QD) -> IC88 A0; IC88 Q7..Q0 -> +LD7..+LD0 (8-bit level DAC data).
     **D2..D0** (IC84/IC85 QC, QB, QA) -> **+SMA18, +SMA17, +SMA16** (64 K bank).
   So `OUT (0x80 + ch), (level5 << 3) | bank3` for ch 0-3, `0x84 + (ch-4)` for ch 4-7.
   IC88 contents (5-bit code -> 8-bit level) are not in the manual (U3).
5. **Request latch**: S7 IC60a 74HCT74: D p2 = +5V, CLK p3 = **-CSWHI** (rising edge at the end
   of the 0x9C write), /R p1 = **-DOE** (cleared when the µC takes the data), Q p5 -> IC60b D
   p12; IC60b CLK p11 = /+UCK (IC78-5 -> IC78-6); IC60b Q p9 -> **IC67 74S288 "D2UC" A0 p10**
   (µC control PROM). **No read-back** of the request flag to the CPU is drawn; the CPU cannot
   poll it (INFERENCE: firmware must pace its writes, or rely on -WAIT in sound accesses).
   IC67 contents not in the manual (U3).

### 3.5 Misc latch, port 0x88 (sheet 5, IC31 74LS273, /CLR p1 tied +5V)

| Bit | IC31 pin | Signal | Destination / meaning |
|---|---|---|---|
| D7 | QH p19 | metronome | D12 1N914 (anode IC31-19) -> node with "KLUGE" 1k to GND -> R106 1.0k -> J10 METR OUT tip; via "KLUGE" 100k -> CN5-2 "TO MET ATTEN" (front-panel METRONOME VOL pot, then mixed into MIX OUT). A click = pulse D7 high. |
| D6 | QG p16 | **-INPUT** | Low = sampling. S6 IC102 4053 /ENB p6; S16 IC69-19 and IC109-10 (forces de-mux select); S17 IC73/IC74 74HCT244 /OE (SAR -> sound bus). Net list: "Sample Data Latch Output Enable". |
| D5 | QF p15 | **+GAIN1** | S6 IC102 A p11 (sample input gain range). Also S20: cathode of D9 -> R98 100 ohm -> C111 / SSM2044 IC125 FREQ network (channel-0 dynamic filter). |
| D4 | QE p12 | **-GAIN2** | S6 IC102 B p10 (sheet 6 prints "+GAIN2.D", sheets 5/20 and net list "-GAIN2.D", U12). Also S20: cathode of D8 -> R96 -> C109 / IC123 FREQ (channel-1 dynamic filter). |
| D3 | QD p9 | **+SMPTE** | S2 D10 1N914 / R115 100k into the CASS/SYNC/SMPTE input node: high = sensitive (~250 mV) input, low = logic-level input (theory PDF 20). |
| D2..D0 | QC p6, QB p5, QA p2 | row select | IC11 74HCT42 C p13, B p14, A p15 (D p12 = GND), outputs active low: row n = IC11 Qn (5.1). |

FW 0x28CD (CTC ch0 housekeeping ISR, ends 0x29A4): rebuilds this byte each tick as
`(flags & 0xF8) | next_row`; sets bit 7 for a metronome click, bits 5/4 when two countdowns
expire (filter trigger use of GAIN1/GAIN2). The latch has no reset: contents are random
until the first write after power-up.

### 3.6 SIO and CTC (sheet 2)

**SIO IC106 Z-80A SIO/2** (parts list IM344). D0-D7 p40,1,39,2,38,3,37,4; /M1 p8, /IORQ p36,
/RD p32, /INT p5 -> -INT, C/D p33 = +A0, B/A p34 = +A1, /CE p35 = -CSSIO, /RESET p21 = -RESET,
CLK p20 = +PHI, **IEI p6 = +5V**, **IEO p7 -> +SIOIEO** -> CTC IEI.

Channel A = MIDI + disk handshake:

| Pin | Connection |
|---|---|
| RXDA p12 | IC93 6N138 output p6 (R57 270 ohm pull-up); J4/J45 MIDI IN via R55 150 ohm, D2 |
| TXDA p15 | IC103 7407 p3 -> p4 -> R84 150 ohm -> J3-5 MIDI OUT (J3-4 via R90 to +5V) |
| RXCA p13, TXCA p14 | +C2MHZ |
| (MIDI THRU) | IC93-6 node -> IC103 p1 -> p2 -> R82 -> J2-5 (J2-4 via R77) |
| /RTSA p17 | IC103 p5 -> p6 (open collector) -> **DISK ATN** J1-3, R70 1.0k pull-up |
| /DTRA p16 | IC103 p9 -> p8 -> **DISK CLK** J1-4, R71 1.0k pull-up |
| /DCDA p19 | <- DISK CLK node (IC103-8 / J1-4): CLK read-back |
| /CTSA p18 | <- DISK DATA node (IC103-10 / J1-5): DATA read-back |
| /SYNCA p11 | <- **DISK SRQ** J1-1, R69 1.0k pull-up |
| W/RDYA p10 | stub, no connection |

Channel B = SMPTE / SYNC / CASS + DATA out + ADC EOC:

| Pin | Connection |
|---|---|
| TXDB p26 | IC96 74HCT32 p2 (bi-phase encoder, below) |
| /TXCB p27 | IC105a 74HCT112 Q p9 (= ZC/TO2 / 2); also IC96 p1 |
| RXDB p29 | IC95 74HCT74 Q p5 (decoded SMPTE data) |
| /RXCB p28 | IC94 74LS221 /Q p12 (one-shot end) - line has a gap near p12 (U7) |
| /RTSB p24 | IC103 p11 -> p10 -> **DISK DATA** J1-5, R73 1.0k pull-up |
| /DTRB p25 | R31 10k -> Q1 2N4121 (PNP) base (R35 10k to the emitter / +5V node): pin low -> Q1 on -> R37 226k in parallel with R41 (47.5k drawn, 48.7k in parts list) -> **shorter IC94 one-shot = the second SMPTE rate** (theory PDF 20; debug test 17: 250-305 µs vs 300-370 µs) |
| /DCDB p22 | <- **+ADCEOC** (S5 IC40 EOC p7) |
| /CTSB p23 | stub, no connection |
| W/RDYB p30 | stub, no connection |
| (no SYNCB pin on the SIO/2) | |

Disk J1 = DIN6: 1 SRQ, 2 GND, 3 ATN, 4 CLK, 5 DATA. All four lines are open-collector 7407
outputs with 1.0k pull-ups; setting RTS/DTR in the SIO pulls the pin low (line asserted).
INFERENCE (Z-80 SIO datasheet, not the drawing): RR0 shows the complement of the /DCD, /CTS,
/SYNC pins, so a low (asserted) line reads as 1; these inputs can raise external/status
interrupts.

SMPTE/SYNC/CASS input (J8, one jack for all three): AC-coupled (0.1 µF, R91 10k), R83 10k + C108
1000 pF, R74 1.0M hysteresis, squared by IC104 4070B p1/p2 -> p3 (p1 and p13 tied to +5V, so
two inverters), edge detector IC104 p12 -> p11 -> R72 47k / C107 1000 pF -> XOR p9/p8 -> p10
(~25 µs pulse per edge), buffered IC104 p6 -> p4 (p5 = GND). Edge pulse -> IC95 CLK p3 and
IC94 +CK p10 (via IC104-4); IC94 -CK p9 = GND, CLR p11 = +5V, CX/RCX = C81 0.01 µF with R41
(|| R37 when Q1 on). IC94 Q p5 -> IC95 D p2 and **CTC CLK/TRG3**; IC94 /Q p12 -> RXCB;
IC95 Q p5 -> RXDB.

SMPTE/SYNC/CASS output (J9): IC105a (J p11 = K p12 = /S p10 = /R p14 = +5V, CLK p13 =
ZC/TO2) toggles -> Q p9 = TXCB. IC96 OR p1 = TXCB, p2 = TXDB, p3 -> IC105b J p3 and K p2;
IC105b CLK p1 = ZC/TO2; Q p5 -> R100 1.0k -> J9 tip, R99 1.8k pull-up to +5V.
INFERENCE: IC105b toggles on every ZC/TO2 falling edge while (TXCB or TXDB) is high, i.e. a
bi-phase-mark encoder at bit rate ZC/TO2 / 2.

**CTC IC108 Z-80A CTC** (parts list IM346). D0-D7 p25,26,27,28,1,2,3,4; CS0 p18 = +A0,
CS1 p19 = +A1, /CE p16 = -CSCTC, /M1 p14, /IORQ p10, /RD p6, /INT p12 -> -INT,
/RESET p17 = -RESET, CLK p15 = +PHI, **IEI p13 = +SIOIEO**, **IEO p11 = stub (end of chain)**.

| Ch | CLK/TRG | ZC/TO | Use (drawing; FW where noted) |
|---|---|---|---|
| 0 | p23 stub, no connection | p7 stub | Timer only. FW 0x29DB: control 0xA7 (int, timer, prescale 256), TC 0x10 -> 3.3333 MHz / 4096 = **1.2288 ms** = the "housekeeping every 1.2 ms" interrupt (vector 0x50 -> 0x28CD) |
| 1 | p22 <- **ZC/TO2** (p9) | p8 stub | Cascade with ch 2 for sequencer timing (theory PDF 20). FW 0x2CCB: control 0xAF (int, timer, prescale 256, started by CLK/TRG) |
| 2 | p21 stub, no connection | p9 -> CLK/TRG1, IC105a CLK p13, IC105b CLK p1 | Bit clock for the SMPTE/sync/cass output (TXCB = ZC/TO2 / 2) and ch 1 |
| 3 | p20 <- **IC94 Q p5** (input one-shot) | (ch 3 has no ZC/TO pin) | Counts/measures input bit cells. FW 0x2CDB: control 0xC7 (int, counter mode) |

FW 0x2D2B writes 0x8F to ch 2 (timer, "CLK/TRG starts timer"), but CLK/TRG2 is drawn
unconnected (U9).

### 3.7 Buttons and footswitches (sheet 5)

- Row drive: port 0x88 D2..D0 -> IC11 74HCT42 -> Q0 p1 .. Q7 p9 -> main CN1-8 .. CN1-1
  (Q0 p1 -> CN1-8, Q1 p2 -> 7, Q2 p3 -> 6, Q3 p4 -> 5, Q4 p5 -> 4, Q5 p6 -> 3, Q6 p7 -> 2,
  Q7 p9 -> 1). Q8 p10, Q9 p11 unused (D input grounded).
- Column read, port 0x18 (FW 0x58), both halves of IC39 74C244 enabled by -CSRPB (p1, p19):

| Bit | IC39 out <- in | Source | Pull-up |
|---|---|---|---|
| D7 | QD p12 <- DD p8 | main CN1-36 (column) | RN3 pin 2, 4.7k |
| D6 | QC p14 <- DC p6 | CN1-37 | RN3-3 |
| D5 | QB p16 <- DB p4 | CN1-38 | RN3-4 |
| D4 | QA p18 <- DA p2 | CN1-39 | RN3-5 |
| D3 | QD p9 <- DD p11 | CN1-40 | RN3-9 |
| D2 | QC p7 <- DC p13 | FOOT3 J7 tip via R5 10k | RN3-8, 1000 pF "kluge" |
| D1 | QB p5 <- DB p15 | FOOT2 J6 tip via R4 10k | RN3-7 |
| D0 | QA p3 <- DA p17 | FOOT1 J5 tip via R3 10k | RN3-6 |

  Pressed key or closed footswitch = 0. Footswitch bits do not depend on the row.
- Footswitch names on the drawing are only FOOT1/2/3. FW 0x2946: when row 1 is read, D0 low
  is merged in as the REPEAT key (bit 4) and D2 low as RUN/STOP (bit 3). INFERENCE: FOOT1 =
  TAP/AUTO REPEAT jack, FOOT3 = RUN/STOP jack, FOOT2 = STEP/END REPEAT (by elimination, U5).

### 3.8 Display (sheet 6 + front panel)

- Main CN1-25..32 = D7..D0, CN1-33 = +A0, CN1-34 = +A1, CN1-35 = **+CSDISP** (S6). No -RD/-WR
  reach the panel.
- Front panel CN3 "LCD216" (FP1, FP2 page 1): CN3-1 GND, CN3-2 +5V, CN3-3 contrast from
  R1 10k / R2 523 ohm divider (FP1; R7/R6 on FP2), **CN3-4 = A0, CN3-5 = A1, CN3-6 = +CSDISP**,
  CN3-7..14 = D0..D7. Backlight: separate "LCD BACK LIGHTING VOLTAGE SUPPLY" (HV supply ZV300,
  inner wire + shielded cable).
- INFERENCE: the 14-pin pinout (VSS, VDD, VO, RS, R/W, E, DB0-7) is the HD44780-style
  character-module pinout, and "LCD216" with the service text "The display has 2 lines of 16
  characters" (PDF 32) makes it a **2 x 16 character LCD, 8-bit bus**. The controller part is
  not named anywhere (U14). Ports: **0xA0 write instruction, 0xA1 write data, 0xA2 read
  busy/address, 0xA3 read data** (A4..A2 ignored, so 0xB3 = 0xA3; FW uses 0xA0, 0xA1, 0xB3).
  E is the PAL pulse (IORQ & RD/WR window).

### 3.9 Slider ADC (sheet 5)

- **IC40 ADC0809** (parts list II336). IN0 p26 ... IN7 p5 <- main CN1-48 ... CN1-41 (IN0 p26
  CN1-48, IN1 p27 CN1-47, IN2 p28 CN1-46, IN3 p1 CN1-45, IN4 p2 CN1-44, IN5 p3 CN1-43, IN6 p4
  CN1-42, IN7 p5 CN1-41). C1..C7 0.1 µF to ground on IN0..IN6; none on IN7.
- ADD A p25 = D0, B p24 = D1, C p23 = D2. **ALE p22 and START p6 both = +CSWADC** (port 0xC0
  write; ALE drawn with a bubble). **OE p9 = +CSRADC** (port 0xC0 read). **CLK p10 = +UCNT1
  (416.7 kHz)**. REF+ p12 via R2 47 ohm to +5V, REF- p16 via R1 47 ohm to GND.
- **EOC p7 -> +ADCEOC -> SIO /DCDB p22** (read in SIO channel B RR0).
- Inputs: IN0-IN6 = sliders 1-7; IN7 = slider 8 or the dynamic (velocity) circuit through the
  front-panel 4053 (5.4).
- FW 0x2946-0x297F: each 1.2 ms tick reads the previous result (`IN 0xC0`) and starts the next
  conversion (`OUT 0xC0, n`), alternating slider n (0-7) with input 7 on every other tick; it
  does not wait for EOC there.

### 3.10 Sampling / SAR control (CPU view; detail in `soundmem.md`)

- The CPU does not start or read the SAR directly. S17 IC72 74HCT504 12-bit SAR: /SC p14 =
  /CNL7 (IC83 p13 -> p12), CLK p13 = +UCNT1, /ENB p1 = GND, DATA p11 = comparator IC91 LM311;
  EOC p3 -> IC83 p11 -> p10 -> IC75 LF398 S/H logic. It converts once per 26.04 kHz frame.
- CPU controls: port 0x88 **D6 = -INPUT** (sampling on), **D5/D4 = GAIN1/GAIN2** (input gain
  range via IC102 4053; the service functional test speaks of 0, 20 and 40 dB, the bit-to-gain
  mapping is not worked out here), and the -CSSM port write that stores the SAR word (2.3).
- +SHSTB (IC62-18) is a µC-timing strobe only (no address or CPU term).

### 3.11 Cassette, sync, SMPTE, metronome, footswitch summary

- Cassette, SYNC and SMPTE share J8 (in) and J9 (out) and SIO channel B (3.6). Input
  sensitivity: port 0x88 D3 (+SMPTE). SMPTE rate: SIO /DTRB. Output bit clock: CTC ch 2.
  FW 0x0EC6 programs channel B with WR4 = 0x10 (x1 clock, 16-bit sync mode).
- Metronome: port 0x88 D7 (3.5). Footswitches: port 0x18 D2..D0 (3.7).

---------------------------------------------------------------------------------------------

## 4. Interrupts, NMI, reset

- **Maskable**: -INT (IC107 /INT p16, R40 4.7k pull-up) is the wired-OR of SIO /INT p5 and
  CTC /INT p12. **Daisy chain: SIO (IEI p6 tied +5V, highest) -> IEO p7 -> +SIOIEO -> CTC
  IEI p13 -> CTC IEO p11 unconnected.** No other interrupt sources. Both peripherals see /M1
  and /IORQ, so they can supply IM2 vectors.
  FW 0x0EF2: `IM 2`, I = 0x00; SIO channel B WR2 = 0x40 with "status affects vector"
  (vectors 0x40-0x4E), CTC vector 0x50 (ch0 0x50, ch1 0x52, ch2 0x54, ch3 0x56). Table at
  0x0040: 0x40 B-Tx 0x4B7A, 0x42 B-ext 0x003D, 0x44 B-Rx 0x3AED, 0x46 B-special 0x3C0F,
  0x48 A-Tx 0x163C, 0x4A A-ext 0x003D, 0x4C A-Rx 0x16FD, 0x4E A-special 0x0037,
  0x50 CTC0 0x28CD, 0x52 CTC1 0x2D0A, 0x54 CTC2 0x2D38, 0x56 CTC3 0x2CF0.
- **NMI**: IC107 /NMI p17 with R33 4.7k pull-up; -NMI goes only to the **service connector
  CN4-3** (S6, net list "-NMI.D 1 -> 6"). Nothing on the board drives it in normal use.
- **WAIT**: IC107 /WAIT p24 = -WAIT from S16 (IC69-18 -> IC78 p9 -> p8), sound-memory accesses
  only. **BUSRQ** p25 tied +5V. HALT p18, RFSH p28, BUSAK p23 not connected.
- **Reset**: S21 power-OK: Q4 2N5172 senses the unregulated supply through D1 6.2 V zener
  (R49 10k, R47 12k); Q4 collector (R51 10k) -> R45 10k -> Q3 base; Q3 collector = Q2 base
  node with R42 10k to +5V and **-RSTPB** ("Force Reset Test Point", service connector CN4-14,
  S6); Q2 emitter = **+PWROK** (R38 10k to GND). +PWROK -> S1 IC83 74LS14 p1 -> p2 -> p3 -> p4
  -> **/RESET IC107-26** and -RESET (SIO p21, CTC p17). The IC83-2 node also feeds a "KLUGE"
  1k + 0.1 µF RC -> **-PWROK** (delayed inverse; S10 IC48 /G2B). +PWROK also: CPU RAM CE2
  (S3, S4), S10 IC48 G1 (net list adds page 10). Theory: PWROK drops when the unregulated
  +5 V source falls below about 6.2 V.
- Service connector CN4 (DIP16, S6): pin 3 -NMI, pin 14 -RSTPB, pins 1 and 12 GND, pin 5
  only C76 220 pF to GND (purpose not shown).

---------------------------------------------------------------------------------------------

## 5. Front panel

### 5.1 Ribbon cable

PDF 62 (front panel doc page 4 of 4, "Ribbon Cable Connection Legend") gives main CN1 pin n
= panel CN1 pin 51-n for all 50 pins: main 1-8 = IC11 p9, 7, 6, 5, 4, 3, 2, 1 (rows Q7..Q0);
9-16 = IC30 p19, 16, 15, 12, 9, 6, 5, 2; 17-24 = IC29 same pins; 25-32 = D7..D0; 33 A0; 34 A1;
35 +CSDISP; 36-40 = IC39 p8, 6, 4, 2, 11; 41-48 = IC40 p5, 4, 3, 2, 1, 28, 27, 26 (IN7..IN0);
49 +5V; 50 DGND. Every mapping below was traced on the panel sheets and agrees with this table.

### 5.2 Button matrix (FP1 page 1, FP2 page 1; same wiring on both revisions)

Row = value in port 0x88 D2..D0 (IC11 output). Column = bit of port 0x18, 0 = pressed. Each
switch has a 1N914 in series (cathode to the switch, anode to the column).

| Row (IC11 Q, main CN1 / panel CN1) | D7 (main 36 / panel 15) | D6 (37/14) | D5 (38/13) | D4 (39/12) | D3 (40/11) |
|---|---|---|---|---|---|
| 0 (Q0, 8/43) | PLAY 1 | PLAY 2 | PLAY 3 | PLAY 4 | PLAY 5 |
| 1 (Q1, 7/44) | PLAY 6 | PLAY 7 | PLAY 8 | REPEAT | RUN/STOP |
| 2 (Q2, 6/45) | INSERT | DELETE | TEMPO | MIX | RECORD |
| 3 (Q3, 5/46) | SND SEL | METRO | REP START | REP END | END |
| 4 (Q4, 4/47) | SYNC | CASS/DISK | SET-UP | SONG/SEG | TUNE/LEVEL |
| 5 (Q5, 3/48) | ENTER | > | < | TEMPO | SAMPLE |
| 6 (Q6, 2/49) | FIVE | SIX | SEVEN | EIGHT | NINE |
| 7 (Q7, 1/50) | ZERO | ONE | TWO | THREE | FOUR |

D2..D0 on every row = FOOT3, FOOT2, FOOT1 (3.7).

Switch and diode designators (FP1 Rev 1.B / FP2 Rev 2.A):
- Row 0: PLAY 1 SW12 D12 / SW5 D7; PLAY 2 SW11 D11 / SW6 D6; PLAY 3 SW10 D10 / SW7 D5;
  PLAY 4 SW9 D9 / SW8 D12; PLAY 5 SW8 D8 / SW9 D11.
- Row 1: PLAY 6 SW7 D7 / SW10 D10; PLAY 7 SW6 D6 / SW11 D9; PLAY 8 SW5 D5 / SW12 D8;
  REPEAT SW4 D2 (both); RUN/STOP SW3 D1 (both). Rows 0-1 switches are "ECG1300R".
- Row 2: INSERT SW27 D27; DELETE SW26 D26; TEMPO SW25 D32 (FP2 D25); MIX SW24 D25 (FP2 D24);
  RECORD SW1 D3.
- Row 3: SND SEL SW2 D4; METRO SW31 D31; REP START SW30 D30; REP END SW29 D29; END SW28 D28.
- Row 4: SYNC SW38 D38 (FP2 D40); CASS/DISK SW39 D39 (FP2 D41); SET-UP SW40 D40 (FP2 D38);
  SONG/SEG SW32 D32; TUNE/LEVEL SW17 D17.
- Row 5: ENTER SW33 D33; > SW34 D34; < SW35 D35; TEMPO SW36 D36; SAMPLE SW37 D37 (FP2 D39).
- Rows 6-7: FIVE SW19, SIX SW18, SEVEN SW16, EIGHT SW15, NINE SW14, ZERO SW13, ONE SW23,
  TWO SW22, THREE SW21, FOUR SW20 (diode number = switch number), both revisions.

**Play-pad mirror**: the schematic label -> matrix position is identical on both revisions,
but the play-switch designators are mirrored (PLAY 1 = SW12 on Rev 1.B, SW5 on Rev 2.A; PLAY 8
= SW5 vs SW12). The debug text (PDF 46) says early boards (with the dynamic-button piggyback)
have the play switch layout mirror-imaged and need a different IC115 ("B1"); the Rev 2.6
release note says "Some take a B1 ROM, some take a B2 ... or the play buttons will be
backwards". INFERENCE: on Rev 1.B the physical pad order is reversed relative to the matrix,
and the B1/B2 ROM corrects it in software. For an emulator: use the matrix table above with
the B2 ROM (Rev 2.A board).

### 5.3 LEDs (FP1 page 2, FP2 page 2)

LEDs TIL220, anode to +5V, cathode to the ribbon; main side 330 ohm in series (S6 RN2 for
IC30, RN1 for IC29) to the 74HCT273 output. **Write 0 = LED on** (theory PDF 23). Both latches
have /CLR tied +5V (no reset).

| Port 0x8C (IC30, -CSWLD0) | Pin -> RN2 -> main CN1 / panel CN1 | LED (FP1 / FP2 designator) |
|---|---|---|
| D7 | QH p19 -> RN2 1-16 -> 9 / 42 | SET-UP (LP16 / LP15) |
| D6 | QG p16 -> 2-15 -> 10 / 41 | CASS/DISK (LP15 / LP14) |
| D5 | QF p15 -> 3-14 -> 11 / 40 | SYNC (LP14 / LP13) |
| D4 | QE p12 -> 4-13 -> 12 / 39 | SAMPLE (LP13 / LP12) |
| D3 | QD p9 -> 5-12 -> 13 / 38 | **not an LED: S/PSELECT** (5.4) |
| D2 | QC p6 -> 6-11 -> 14 / 37 | SONG (LP11) |
| D1 | QB p5 -> 7-10 -> 15 / 36 | SEGMENT (LP10) |
| D0 | QA p2 -> 8-9 -> 16 / 35 | TUNING (LP9) |

| Port 0x90 (IC29, -CSWLD1) | Pin -> RN1 -> main CN1 / panel CN1 | LED |
|---|---|---|
| D7 | QH p19 -> RN1 1-16 -> 17 / 34 | LEVEL (LP8) |
| D6 | QG p16 -> 2-15 -> 18 / 33 | DECAY (LP7) |
| D5 | QF p15 -> 3-14 -> 19 / 32 | SND SEL A (LP6) |
| D4 | QE p12 -> 4-13 -> 20 / 31 | SND SEL B (LP3) |
| D3 | QD p9 -> 5-12 -> 21 / 30 | SND SEL C (LP2) |
| D2 | QC p6 -> 6-11 -> 22 / 29 | SND SEL D (LP1) |
| D1 | QB p5 -> 7-10 -> 23 / 28 | RUN/STOP (LP5) |
| D0 | QA p2 -> 8-9 -> 24 / 27 | RECORD (LP4) |

15 LEDs (parts list LP1-15). The debug LED test (PDF 41) names them Setup, RECORD/EDIT,
RUN/STOP, SELECT 1-4, MULTIMODE, MIX, TUNE/DECAY, SEGMENT, SONG, Sample, Sync, Cassette/Disk
(the panel legends); the schematic names above are the drawing's.

### 5.4 Sliders, pots, dynamic buttons, 4053

- **Sliders** (both revisions): eight 10k linear, CW end p1 to +5V, p3 to GND, wiper p2:
  slider 1 RT8 -> panel CN1-3 (main 48, ADC IN0); 2 RT7 -> 4 (IN1); 3 RT6 -> 5 (IN2);
  4 RT5 -> 6 (IN3); 5 RT4 -> 7 (IN4); 6 RT3 -> 8 (IN5); 7 RT2 -> 9 (IN6);
  **slider 8 RT1 wiper -> +SLIDER8.V** (FP1: "ORG WIRE FROM PIGGYBACK") -> 4053 A1.
  Panel CN1-10 (main 41, ADC IN7) <- **+ADCIN7.D** (FP1: "BLU WIRE FROM PIGGYBACK") = 4053 COMA.
- **Pure analog pots** (not on the ADC), wired to main CN5/CN6 via the 6-pin Molex CN3:
  SAMPLE / SAMPLE GAIN (FP1 RT11, FP2 RT12, 10k log, with two 10 µF tantalum caps; CN3-4,
  CN3-5, CN3-1), METRONOME VOL (FP1 RT10, FP2 RT9, 10k log; CN3-2, series R8 10k / R1 4.7k),
  MIX VOL (FP1 RT9, FP2 RT10, 10k log; CN3-3, CN3-6). (Small resistor values on these pot
  lines read at low confidence.) Theory: mix pot is in the mix-out
  feedback loop, metronome pot from the metronome output to ground, sample pot ahead of the
  input buffer.
- **Dynamic (velocity) circuit** (TM sheet = Rev 1.A piggyback; FP2 page 3 "TOUCH SENS" on
  the Rev 2.A panel, same circuit): piezo pickup (+PIEZOIN, parts list "Piezo Crystal ZX303")
  -> sensitivity trim RT1 100k (FP2 RT11) with R1 10k to GND -> TLC27M4 non-inverting amp,
  gain 11 (R3 100k / R2 10k) -> R4 10k -> TLC27M4 ideal-diode peak detector (R5 390k bias from
  +5V, C3 100 pF, D1 1N914 (FP2 D37), hold C4 0.02 µF with R6 2.2M discharge = ~44 ms) ->
  unity buffer -> gain-2 amp (R7 = R8 = 15k) -> 4053 A0.
- **4053** (TM IC1 "14053"; FP2 IC2 "4053P"): A p11 = **S/PSELECT** (LED latch 0 D3); B p10,
  C p9, /ENB p6, VEE p7 = GND; **A0 p12 = dynamic peak output, A1 p13 = +SLIDER8**,
  **COMA p14 -> ADCIN7 -> ADC IN7**. So **port 0x8C D3 = 1 reads slider 8, D3 = 0 reads the
  velocity peak** on ADC input 7. COMB, COMC and the B/C channels are grounded/unused.
  Debug test 16: the dynamic reading should span 20-200.

### 5.5 Revision differences (front panel)

- Same matrix, LEDs, sliders and pinout on Rev 1.B and Rev 2.A; designators differ (5.2, 5.3).
- Rev 1.B: dynamic circuit on a piggyback (doc S-7611-001), joined by orange (slider 8),
  blue (ADCIN7) and violet (S/PSELECT) wires. Rev 2.A: on the panel itself (page 3 of 4).
- Play-pad designators mirrored (5.2); program ROM B1 vs B2.

---------------------------------------------------------------------------------------------

## 6. Uncertain / unreadable / not on the drawing

- **U1 IC62 factory equations.** The manual has no PAL listing. All port ranges at 0x80-0xCF,
  +SHSTB and -CESM come from a third-party Turbo GAL (3.2). Q1-Q4 fit the drawing and
  firmware; -CESM (and possibly SHSTB) of a stock PAL12H6 may differ. A factory IC62 dump would
  settle it.
- **U2 IC69 PAL12L6** (sound-memory interface, S16): no equations anywhere. Unknown: which
  µC slot serves CPU accesses, which register-file word holds the CPU-access address, how long
  -WAIT is held, A0 polarity (which of IC70/IC71 is even/odd), timing of -SWEH/-SWEL/-SMOE.
- **U3 PROMs**: IC67 74S288 "D2UC" (µC control) and IC88 74S288 "D2LOG" (level curve) contents
  are not in the manual; needed for the µC and the 5-bit level code.
- **U4 Register-file word layout** (which RA5..0 words hold start/end/pitch/loop per channel,
  and the meaning of the 16 bits) is fixed by IC67, not by the drawing.
- **U5 Footswitch jack -> FOOT1/2/3**: not labelled. FW evidence gives FOOT1 = repeat, FOOT3 =
  run/stop; FOOT2 = STEP/END REPEAT by elimination.
- **U6 Two "TEMPO" keys** in the matrix (row 2 D5 SW25 and row 5 D4 SW36), transcribed as
  printed; one is probably a mislabel (the panel legends are not in the schematic).
- **U7 SIO /RXCB p28 <- IC94 /Q p12**: the vertical line stops just short of pin 12 in the scan
  (drawn dashed/broken here); no other candidate source. Treat as connected.
- **U8 Stubs drawn without connection**: CTC CLK/TRG0 p23, ZC/TO0 p7, ZC/TO1 p8, CLK/TRG2 p21,
  IEO p11; SIO W/RDYA p10, /CTSB p23, W/RDYB p30; IC61 Y4-Y7; IC11 Q8/Q9.
- **U9 CTC ch 2 trigger mode**: FW 0x2D2B loads ch 2 with 0x8F (timer started by a CLK/TRG2
  edge), but CLK/TRG2 is a stub. Either a connection is missing from the drawing, or that path
  depends on a floating NMOS input. Worth checking on a real board photo. INFERENCE (2026-12-12):
  CLK/TRG2 <- ZC/TO1 (p8, also drawn as a stub, U8). The firmware's sequencer tick (ch 1's ISR at
  2D0Ah, ch 2's at 2D38h, started at 2CC0h): ch 1 runs free (0xAF then 0xA1: prescale 256, TC1
  from the tempo at 646Ah); its ISR counts four zeros, on the 3rd loads ch 2 (0x8F: prescale 16,
  started by CLK/TRG2, TC2 from 6469h), on the 4th re-arms ch 1 to start on ZC/TO2 (CLK/TRG1);
  ch 2's ISR is the tick (it calls 2D48h) and turns ch 2's interrupt off (0x01, no reset). With
  ZC/TO1 on CLK/TRG2, ch 2 starts on ch 1's 4th zero and ch 1 restarts on ch 2's zero, so a tick
  is 16 x (64 TC1 + TC2) clocks, the theory text's cascade "for .1 BPM": the firmware's TCs then
  give its tempo exactly (TC1 40h, TC2 F4h: 20.832 ms a 24 ppqn tick at 120.0 BPM; 55h, DDh:
  27.173 ms at 92.0), and the model measures 120.008, 104.000, 92.003 and 85.494 BPM at 120.0,
  104.0, 92.0 and 85.5. With CLK/TRG2 dead the sequencer never moves on the internal clock.
- **U10 RAM power rails**: power pins are not drawn; which CPU RAMs are on +5VS (jumper TP9,
  VOL/NV) versus +5V is not shown.
- **U11 Part-type mismatches**: IC12/IC32 drawn 74HCT374, parts list 74HCT373 (an emulator
  latches the byte either way); IC77 drawn and listed 74LS290, debug text says 74LS190; the
  sound PAL is labelled "IC69" (the 6 and 8 glyphs look alike; parts list confirms IC69,
  IC89 is a 74HCT174 on S17); R41 47.5k drawn, 48.7k listed.
- **U12 GAIN2 polarity label**: "-GAIN2.D" on S5, S20 and the net list, "+GAIN2.D" at S6
  IC102 p10. Same net (IC31-12); only the name differs.
- **U13 Net list slips**: -CESM listed "4 -> 6" but it is used on S10 (IC48-4); -M1 dest
  omits page 4 (IC61-6). The OCR of net list pages 51, 53-55 is empty; they were read as images.
- **U14 LCD controller** not named (module "LCD216", parts list LP304 "LCD Display"). The
  HD44780-style command set is an inference from the pinout and the FW use of 0xA0/0xA1/0xB3.
- **U15 Debug text**: test 17 says to probe IC103 pin 3 (the MIDI OUT driver input) for the
  disk test; by the wiring it is probably pin 8 (DISK CLK, driven by /DTRA).
- **U16 C2MHZ duty** (20 %) and the /3 duty (2/3) are from part behaviour, not drawn.
- **U17 Sheet 3 "PWROK.D"** label at IC116 p26 has its sign hidden by the border; the net list
  ("+PWROK.D 20 -> 1,3,4,10") makes it +PWROK.
- **U18 Stray firmware port hits** (0x03, 0x16, 0x2A, 0x39, 0xD6) are from a linear
  disassembly through data; not checked further.

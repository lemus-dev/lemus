# SP-12 playback microcontroller (µC) — transcription of sheets 7, 8, 9

Source: E-mu SP-12 Service Manual (`Emu_SP-12_Service_Manual.pdf`), main board doc S-7600-001.
Sheets 7 "Control Sequencer" (PDF 69, 7-21), 8 "Register File LSBs" (PDF 70, 7-22),
9 "Register File MSBs" (PDF 71, 7-23), re-rendered at the scan's native 600 dpi.
Followed off-page: sheet 1 "Clocks and CPU" (PDF 63), 4 I/O decode (PDF 66), 11 sound RAM
(PDF 73), 16 Sound Memory Intfc (PDF 78), 17 Input ADC (PDF 79), 18 DACs and Demux (PDF 80).
Cross-checked: theory of operation PDF 28-30 incl. FIG 8 (PDF 29); net list PDF 51-55 (read
as images, the OCR is mostly empty); parts list PDF 111-112 (images); the third-party GAL
re-creation of IC62 (`SP12_IC62_from_PAL12H6.jed`); the v2.6 program ROMs (`SP12A26.Bin`,
`SP12B26.Bin`), used only as evidence for what the drawing cannot show.

Related: `soundmem.md` (sound memory, bank register, CPU memory access, IC62 decode, sheet 16),
`analog.md` (DAC, level MDAC, 4051 and hold caps). Facts shared with those files agree.

Conventions
- "S7 IC67-9" = sheet 7, IC67 pin 9. "as drawn" = read off the schematic. **INFERENCE** = my
  deduction, with its evidence. **FW** = seen in the v2.6 firmware (address given).
- Net names keep the drawing's spelling minus ".D": `-UCK`, `+UCNT0` -> UCNT0, etc.
- E-mu draws buses as a single line: several wires join one line with dots and leave it
  elsewhere, with no bit labels. Wherever a connection passes through such a bus line, the
  bit-to-bit mapping is not on the drawing; those places are marked "(bus)".
- The scan's font makes 6 and 8 look alike. IC numbers below are the ones that agree with the
  parts list (e.g. the 74HCT10 is IC66, the 74S288 µC PROM is IC67, the 74S288 log PROM IC88).

---------------------------------------------------------------------------------------------

## 0. Summary

- Clock: Y1 20 MHz / 3 = 6.667 MHz master, into an 8-bit synchronous counter (IC80+IC81).
  One µC state = 4 master clocks = 600 ns; 8 states (UCNT2..0) per channel slot = 4.8 µs;
  8 slots (UCNL2..0) per frame = 38.4 µs. **Every channel is updated once per frame:
  20 MHz / 3 / 256 = 26 041.67 Hz.** The owner's manual's 27 500 samples/s is not what the
  drawing gives (see §2.4).
- Z-80 clock = C3MHZ = counter bit 0 = 3.333 MHz, so one µC state = 2 Z-80 T-states and one
  frame = 128 T-states exactly; CPU and µC are locked to one counter.
- Register file: 64 words x 24 bits (six 2114, only A0-A5 used). Address = channel (3 bits)
  x 8 + field (3 bits). Fields 6 and 7 are global: when the sequencer selects field 6 or 7 the
  channel bits are forced to 0.
- Each word = 16-bit integer (bits 23..8, written by the Z-80 as hi/lo bytes) + 8-bit fraction
  (bits 7..0, never written by the Z-80: pulled down to 0 on every CPU write).
- One 24-bit adder (six 74LS283). It always adds the step to whatever word is being read:
  `sum = word + 2*IL + 2` in 1/256 units, IL = 8-bit "increment latch" loaded from bits 23..16
  of a field. **Step = (IL+1)/128 samples per frame** (IL=0x7F -> 1.0, 0xFF -> 2.0, 0x3F -> 0.5).
  The FW pitch table matches this exactly (§3.6).
- Results: a temp register catches the sum at the end of every state and can write it back;
  the sound-memory address latch catches the sum (bits 23..8) when the PROM says so; the carry
  out of bit 23 is caught in one flip-flop and fed back to the PROM.
- Sequencer: one 32x8 bipolar PROM (IC67 74S288 "D2UC") addressed by
  {UCNT2, UCNT1, UCNT0, carry flag, CPU write request}. Its 8 outputs are: RAM write, CPU-data
  select, carry-latch strobe, increment-latch enable, address-latch enable, field number (3).
  **The PROM contents are not printed anywhere in the manual, and no dump of it has been found.**
  The order of operations inside a slot therefore cannot be read; §4 gives what the hardware
  fixes, the FW evidence, and the constraints any program must meet.
- No status or interrupt goes back to the Z-80. The µC registers are write-only.

---------------------------------------------------------------------------------------------

## 1. Every IC on sheets 7-9, pin by pin

### 1.1 Sheet 7 (7-21) "Control Sequencer"

**IC67 74S288 "D2UC"** (32x8 PROM, parts list "74S288 Uc PROM", E-mu P/N IP326)

| pin | name | connection |
|---|---|---|
| 10 | A0 | IC60-9 (request, synchronised) |
| 11 | A1 | IC95-9 (latched carry) |
| 12 | A2 | +UCNT0 |
| 13 | A3 | +UCNT1 |
| 14 | A4 | +UCNT2 |
| 15 | /CE (drawn "OE") | GND |
| 1 | Q0 | IC64-11 (mux in, -> RA0) |
| 2 | Q1 | IC64-14 (-> RA1); IC109-5 |
| 3 | Q2 | IC64-5 (-> RA2); IC109-4 |
| 4 | Q3 | -MLE (S9 IC18-1, IC38-1; S7 IC68-1) — direct, not gated |
| 5 | Q4 | -ILE (S8 IC42-1) — direct, not gated |
| 6 | Q5 | IC82-5 (-> -CLE) |
| 7 | Q6 | IC82-9 (-> -DOE); IC66-3,4,5 (inverter); IC64-1 and IC65-1 (mux select) |
| 9 | Q7 | IC66-9 (-> -RWP); IC66-13 (-> -TOE) |

PROM address = UCNT2..0 x 4 + carry x 2 + request. Contents: not in the manual (searched the
OCR text and the parts list), not in `private/sp12` (only the IC62 JED is there).

**IC66 74HCT10** (triple 3-input NAND)
- 9 <- IC67-Q7; 10, 11 <- -UCK; 8 -> **-RWP** (register-file /WE, sheets 8, 9).
- 13 <- IC67-Q7; 1 <- -UCK; 2 <- IC66-6; 12 -> **-TOE** (temp-register output enable, S8, S9).
- 3, 4, 5 <- IC67-Q6; 6 -> IC66-2 (i.e. NOT Q6).

**IC82 74HCT00** (two gates here; gate 1-2-3 is the clock divider on S1, gate 12-13-11 on S16)
- 9 <- IC67-Q6; 10 <- -UCK; 8 -> **-DOE** (S9 IC12-1, IC32-1; S7 IC60-1).
- 4 <- -UCK; 5 <- IC67-Q5; 6 -> **-CLE** (S7 IC95-11; off-page to sheets 11-14, pin 1 "RFSH"
  of every sound-RAM socket, net list "7 -> 7,11-14 Carry Latch Enable").

**IC95 74HCT74** (one half drawn: pins 8-13) — carry flag
- 12 D <- +CARRY (S9 IC16-9); 11 CLK <- -CLE; 10 /S <- +5V; 13 /R <- +5V;
  9 Q -> IC67-11 (A1); 8 /Q not connected. Never reset.

**IC60 74HCT74** (both halves) — "request latch" (theory PDF 30: "IC 60")
- FF1: 2 D <- +5V; 3 CLK <- -CSWHI; 4 /S <- +5V; 1 /R <- -DOE; 5 Q -> IC60-12; 6 n.c.
- FF2: 12 D <- IC60-5; 11 CLK <- +UCK (IC78-6); 10 /S, 13 /R <- +5V; 9 Q -> IC67-10 (A0); 8 n.c.

**IC78 74S04** (one gate here; others on S1 and S16)
- 5 <- net labelled "+UCK.D" on the drawing (see §5: must be -UCK); 6 -> **+UCK**
  (IC60-11, IC68-9; off-page to S8 IC42-11, IC47-11; S9 IC17-11, IC37-11, IC18-11, IC38-11).

**IC68 74HCT379** (parts list: 74LS379) — channel-select latch, quad D with enable
- 1 /E <- -MLE; 9 CLK <- +UCK.
- 4 D1 (DA): short stub, no source drawn; 2 Q1, 3 /Q1: stubs, n.c.
- 5 D2 <- +UCNL2; 7 Q2 -> **+CNLS2**; 6 /Q2 -> **-CNLS2**.
- 12 D3 <- +UCNL1; 10 Q3 -> **+CNLS1**; 11 /Q3 n.c.
- 13 D4 <- +UCNL0; 15 Q4 -> **+CNLS0**; 14 /Q4 n.c.
- CNLS0-2 go to S8 (670 read address) and S18 (4051 A0-A2); -CNLS2 to S8 only.

**IC63 74HCT174** — register-file RAM address latch (theory: "register file RAM address latch")
- 1 /MR <- +5V; 9 CLK <- -CSWAD.
- 3 D1 <- D5 -> 2 Q1 -> IC65-6; 4 D2 <- D4 -> 5 Q2 -> IC65-13; 6 D3 <- D3 -> 7 Q3 -> IC65-10;
  11 D4 <- D2 -> 10 Q4 -> IC64-6; 13 D5 <- D1 -> 12 Q5 -> IC64-13; 14 D6 <- D0 -> 15 Q6 -> IC64-10.
  (Traced at 600 dpi, including the two jogged lines from Q5/Q6.)

**IC65 74HCT157** — high address mux (S = 1 picks the "1" inputs)
- 1 S <- IC67-Q6; 15 /E <- IC109-6 (when high, all outputs are forced to 0).
- 2, 3 (1I0, 1I1) <- +5V; 4 1Y n.c.
- 5 <- UCNL2, 6 <- IC63-Q1 (D5); 7 -> **+RA5**.
- 14 <- UCNL1, 13 <- IC63-Q2 (D4); 12 -> **+RA4**.
- 11 <- UCNL0, 10 <- IC63-Q3 (D3); 9 -> **+RA3**.

**IC64 74HCT157** — low address mux
- 1 S <- IC67-Q6; 15 /E <- GND.
- 2, 3 <- GND; 4 n.c.
- 5 <- IC67-Q2, 6 <- IC63-Q4 (D2); 7 -> **+RA2**.
- 14 <- IC67-Q1, 13 <- IC63-Q5 (D1); 12 -> **+RA1**.
- 11 <- IC67-Q0, 10 <- IC63-Q6 (D0); 9 -> **+RA0**.

**IC109 74HCT08** (one gate; another on S16): 4 <- IC67-Q2; 5 <- IC67-Q1; 6 -> IC65-15.

Off-sheet inputs on S7: -UCK, "+UCK" (IC78 input), +UCNT0-2, +UCNL0-2 (all from S1),
+CARRY (S9), -CSWHI, -CSWAD (S4), D0-D5 (S1). Outputs: -RWP, -DOE, -TOE, -CLE, -ILE, -MLE,
+UCK, +RA0-5, ±CNLS.

### 1.2 Sheet 8 (7-22) "Register File LSBs" (fraction byte, level/bank registers)

**IC42 74HCT377** — increment latch ("Inc Latch" in FIG 8)
- 1 /E <- -ILE; 11 CLK <- +UCK.
- D: 3 <- RDB16, 4 <- RDB17, 7 <- RDB18, 8 <- RDB19, 13 <- RDB20, 14 <- RDB21, 17 <- RDB22,
  18 <- RDB23 (RDB16-23 come from the S9 register data bus, net list "9 -> 8").
- 19 Q7 -> **+IL7** (S9 IC35-5). A ".." mark is drawn next to pin 19 (meaning unknown).
- 2, 5, 6, 9, 12, 15, 16 (Q0-Q6) -> one bus line -> IC45-3, 14, 12 (A1-A3) and IC46-5, 3, 14,
  12 (A0-A3) (bus).

**IC44, IC43 2114 (300 ns)** — bits 7..4 (IC44) and 3..0 (IC43)
- A0-A5 (5, 6, 7, 4, 3, 2) <- +RA0..+RA5; A6-A9 (1, 17, 16, 15) <- GND; 8 /CS <- GND;
  10 /WE <- -RWP. (IC43 is drawn plainly; IC44 through a bus line with the same nets.)
- I/O: IC44 14, 13, 12, 11 -> IC46-11, 15, 2, 6 (B3..B0); IC43 14, 13, 12, 11 -> IC45 B3..B0.
  Drawn as straight lines across the data bus line, which also carries IC47 Q and RN4.
- No /OE on a 2114: with /CS tied low the I/O pins drive whenever /WE is high.

**IC46, IC45 74LS283** — adder bits 7..4 (IC46), 3..0 (IC45)
- IC45: B3..B0 <- IC43; A1-A3 (3, 14, 12) <- IL bus; **A0 (5) <- +5V; CI (7) <- +5V**;
  CO (9) -> IC46-7; S0..S3 (4, 1, 13, 10) -> IC47 D (bus).
- IC46: B <- IC44; A0-A3 (5, 3, 14, 12) <- IL bus; CI (7) <- IC45-9; CO (9) -> **+C7**
  (S9 IC35-7); S -> IC47 D (bus).

**IC47 74HCT374** (parts list says 74HCT373, see §5) — temp register, fraction byte
- D (3, 4, 7, 8, 13, 14, 17, 18) <- IC45/IC46 sums (bus); 1 /OE <- -TOE; 11 CLK <- +UCK;
  Q (2, 5, 6, 9, 12, 15, 16, 19) -> register data bus bits 7..0 (bus).

**RN4 1.5 kΩ 5 % SIP** — pins 2-9 to the eight lines of the S8 register data bus, common to GND:
pull-downs on bits 7..0.

**IC87, IC86, IC84, IC85 74HCT670** — per-channel level/bank registers (detail in
`soundmem.md` §2; re-read here, same result)
- IC87: D1-D4 (15, 1, 2, 3) <- D4, D5, D6, D7; WA0 (14) <- A0; WA1 (13) <- A1;
  /GW (12) <- -CSWLVL; RA0 (5) <- +CNLS0; RA1 (4) <- +CNLS1; /GR (11) <- +CNLS2;
  Q1-Q4 (10, 9, 7, 6) -> IC88 A1, A2, A3, A4.
- IC86: as IC87 but /GW <- -CSWLVH, /GR <- -CNLS2; outputs bused with IC87.
- IC84: D1-D4 <- D0, D1, D2, D3; /GW <- -CSWLVL; /GR <- +CNLS2; Q4 (6) -> IC88 A0;
  Q3 (7) -> **+SMA18**; Q2 (9) -> **+SMA17**; Q1 (10) -> **+SMA16**.
- IC85: as IC84 but /GW <- -CSWLVH, /GR <- -CNLS2; outputs bused with IC84.

**IC88 74S288 "D2LOG"** (parts list "74S288 Log PROM", P/N IP327)
- A0 (10) <- level bit from D3; A1-A4 (11-14) <- D4-D7; 15 /CE <- GND;
  Q0-Q7 (1, 2, 3, 4, 5, 6, 7, 9) -> **+LD0..+LD7** (S18 IC97 AD7524, LD7 = MSB).
  Contents not printed anywhere.

### 1.3 Sheet 9 (7-23) "Register File MSBs" (integer bits 23..8)

**IC12 74HCT374** (parts list: 373) — Z-80 "hi byte" input latch
- D (3, 4, 7, 8, 13, 14, 17, 18) <- D0..D7; 1 /OE <- -DOE; 11 CLK <- -CSWHI;
  Q (2, 5, 6, 9, 12, 15, 16, 19) -> register data bus (bus).

**IC32 74HCT374** (parts list: 373) — Z-80 "lo byte" input latch
- same, 11 CLK <- -CSWLO.

The IC12 and IC32 outputs and the eight lines RDB16..RDB23 all join one bus line that becomes
the S9 register data bus; which Z-80 bit lands on which register bit is not drawn (bus).

**IC14, IC13, IC34, IC33 2114 (300 ns)** — all four: A0-A5 <- +RA0..+RA5, A6-A9 <- GND,
8 /CS <- GND, 10 /WE <- -RWP (same address bus line as S8). I/O pins 14, 13, 12, 11 run
straight across the data bus line to the B3..B0 inputs of the adder in the same row:
IC14 -> IC16, IC13 -> IC15, IC34 -> IC36, IC33 -> IC35 (checked by y position at 600 dpi).

**74LS283 adders** (row order top to bottom: IC16, IC15, IC36, IC35)

| IC | bits | A3-A0 (12, 14, 3, 5) | CI (7) | CO (9) |
|---|---|---|---|---|
| IC35 | 11..8 | A3, A2, A1 <- GND; **A0 <- +IL7** | +C7 (from S8 IC46) | IC36-7 |
| IC36 | 15..12 | all GND | IC35-9 | IC15-7 |
| IC15 | 19..16 | all GND | IC36-9 | IC16-7 |
| IC16 | 23..20 | all GND | IC15-9 | **+CARRY** (-> S7 IC95-12) |

Bit numbers follow the carry chain (C7 = carry out of bit 7) and the net names RDB16..23.
S outputs of all four -> one sum bus line -> D of IC17, IC37, IC18, IC38 (bus).

**IC17, IC37 74HCT374** (parts list: 373) — temp register, bits 23..8
- D <- sum bus; 1 /OE <- -TOE; 11 CLK <- +UCK; Q -> bus line -> register data bus.

**IC18, IC38 74HCT377** — sound-memory address latch ("Output Latch" in FIG 8)
- D <- sum bus (bus); 1 /E <- -MLE; 11 CLK <- +UCK.
- IC18 Q0..Q7 (2, 5, 6, 9, 12, 15, 16, 19) -> **+SMA8..+SMA15**;
  IC38 Q0..Q7 -> **+SMA0..+SMA7** (to sheets 10-14).
- The D inputs are on the adder-output bus, not on the temp-register output bus (the
  temp-register Q lines go to a separate bus line on the right). FIG 8 draws the output latch
  fed from the temp register; the schematic does not (see §5).

### 1.4 Off-page parts that close the loop

| sheet | IC | role here |
|---|---|---|
| 1 | Y1 "20MHz" XTAL, R19 680 Ω, IC78 74S04 (1-2, 3-4) | oscillator (two-inverter, crystal from IC78-4 back to IC78-1) |
| 1 | IC79 74HCT74 x2 + IC82 74HCT00 (1, 2 -> 3) | divide by 3 |
| 1 | IC80, IC81 74HCT163 | 8-bit state counter |
| 1 | IC77 74LS290 | 20 MHz / 10 = +C2MHZ (sheet 2), not µC |
| 1 | IC78 (13->12->11->10), R32 330 Ω | C3MHZ -> Z-80 CLK |
| 4 | IC41 74HCT138, IC62 PAL12H6 | I/O write strobes, +SHSTB |
| 11-14 | 6264-footprint sound RAM, pin 1 "RFSH" | driven by -CLE |
| 16 | IC69 PAL12L6, IC90 74HCT157 | sound memory strobes, -WAIT, nibble select |
| 17 | IC72 74HCT504 SAR | start = CNL7, clock = UCNT1 |
| 18 | IC100 AD7541, IC97 AD7524, IC112 4051 | DAC, level MDAC, demux (see `analog.md`) |

---------------------------------------------------------------------------------------------

## 2. Clocks and rates

### 2.1 Chain (sheet 1, as drawn)

- Y1 crystal, printed "20MHz" (zoomed: "20MHz"; the crystal is not in the main-board parts
  list). Oscillator IC78-1 -> 2 (R19 680 Ω from pin 1 to pin 2), IC78-3 -> 4, crystal between
  IC78-1 and IC78-4. Node IC78-4 = 20 MHz: to IC79-3, IC79-11 (CLKs) and IC77-10.
- IC79 FF1: D (2) <- IC82-3 = NAND(IC79-5, IC79-9); FF2: D (12) <- IC79-5. All /S, /R high.
  State (Q1, Q2) runs 10 -> 11 -> 01 -> 10: **divide by 3**. IC79-9 -> CLK of IC80-2, IC81-2.
- IC80, IC81 74HCT163: /LD (9), /CLR (1), data inputs A-D all at +5V. IC80 ET (10), EP (7)
  <- +5V; IC81 ET (10) <- +5V, EP (7) <- IC80 CO (15). Free-running mod 256.

| counter bit | pin | net | period |
|---|---|---|---|
| — | IC79-9 | master | 150 ns (6.6667 MHz) |
| 0 | IC80-14 QA | +C3MHZ | 300 ns (3.3333 MHz) |
| 1 | IC80-13 QB | -UCK | 600 ns (1.6667 MHz) |
| 2 | IC80-12 QC | +UCNT0 | |
| 3 | IC80-11 QD | +UCNT1 | |
| 4 | IC81-14 QA | +UCNT2 | 4.8 µs |
| 5 | IC81-13 QB | +UCNL0 | |
| 6 | IC81-12 QC | +UCNL1 | |
| 7 | IC81-11 QD | +UCNL2 | 38.4 µs |
| — | IC81-15 CO | +CNL7 | high while IC81 = 1111 (UCNT2 = 1, UCNL = 7): states 4-7 of slot 7, 2.4 µs per frame |

(IC81's CO is ET·QA·QB·QC·QD of IC81 alone, because IC81's ET is tied high and IC80's carry
goes into EP. So CNL7 is not a one-clock pulse.)

### 2.2 Arithmetic

```
master     = 20 MHz / 3                    = 6.666 667 MHz   (150 ns)
C3MHZ      = master / 2                    = 3.333 333 MHz   = Z-80 clock (manual: "3.3 Mhz")
UCK        = master / 4                    = 1.666 667 MHz   -> one µC state = 600 ns
slot       = 8 states (UCNT2..0)           = 4.8 µs          (208.333 kHz)
frame      = 8 slots (UCNL2..0) = 256 clk  = 38.4 µs
per-channel update (= S&H refresh) rate   = 20e6 / 3 / 256 = 26 041.667 Hz
SAR conversion rate (start = CNL7, once per frame) = 26 041.667 Hz
SAR bit clock UCNT1 = master / 16          = 416.667 kHz
```

Playback: each frame a channel's address advances by `step = (N+1)/128` samples
(N = pitch byte, §3.5). At N = 0x7F, step = 1.000 and the channel reads
**26 041.67 source samples per second**. The output is always refreshed at 26 041.67 Hz;
other pitches skip or repeat samples (address integer part only, no interpolation, §4.1).

### 2.3 Z-80 / µC lock

C3MHZ is counter bit 0 and also the Z-80 clock (through IC78-13..10). So one Z-80 T-state =
2 master clocks, one µC state = 2 T-states, one slot = 16 T-states, one frame = 128 T-states.
Exact for an emulator: run the µC 1 state per 2 Z-80 clocks.

### 2.4 27.5 kHz vs 26.04 kHz

The owner's manual (`SP-12_owners_7319536_djvu.txt` line 3118) says "each second requires
27,500 samples ... a total available memory space of 33,000 samples". The schematic gives
26 041.67 Hz (27 500 / 26 041.67 = 1.056, +0.94 semitone). With 20 MHz the Z-80 runs at
3.333 MHz, which matches the service manual's "3.3 Mhz"; 27.5 kHz would need a 21.12 MHz
crystal (3.52 MHz Z-80). `soundmem.md` also finds that 26 041.7 Hz reproduces the 1.2 s / 5 s
memory figures. INFERENCE: 27 500 is a rounded or marketing figure; the hardware runs at
26 041.67 Hz.

---------------------------------------------------------------------------------------------

## 3. Register file, CPU interface, adder

### 3.1 Storage

- Six 2114 (1K x 4): IC43 (bits 3..0), IC44 (7..4) on S8; IC33 (11..8), IC34 (15..12),
  IC13 (19..16), IC14 (23..20) on S9. A6-A9 grounded, /CS grounded: **64 words x 24 bits**.
- Address RA5..RA0:

| mode (IC67-Q6) | RA5..RA3 | RA2..RA0 |
|---|---|---|
| 0 = µC | UCNL2..UCNL0 (current slot's channel) | IC67 Q2..Q0 (field) |
| 1 = CPU write | IC63 = Z-80 D5..D3 | IC63 = Z-80 D2..D0 |

  plus: whenever IC67 Q2 = Q1 = 1, IC109 disables IC65 and RA5..RA3 = 000, in either mode.
  So in µC mode fields 6 and 7 always address words 6 and 7 (channel 0's slots): **two global
  words**. FW writes the CPU sound-memory address to word 7 (`OUT (94h),7`, FW A 0x223D,
  0x21B5), which only works if the µC reads it as "field 7, any slot".
- Word layout: bits 23..8 = integer part (16 bits), bits 7..0 = fraction. The integer part
  is what goes to the sound memory address (SMA15..0 <- sum bits 23..8).

### 3.2 The five CPU ports (I/O decode on sheet 4, details in `soundmem.md` §3.1-3.2)

IC41 is enabled by IC62-17 = A7·/A6·/A5·IORQ·WR (from the GAL re-creation); IC41 selects on
A4..A2. Write-only:

| port | strobe | does (sheets 7-9) |
|---|---|---|
| 0x80-0x83 | -CSWLVL | level/bank byte, channel A1:A0 = 0..3 (IC87 + IC84) |
| 0x84-0x87 | -CSWLVH | level/bank byte, channel 4 + A1:A0 (IC86 + IC85) |
| 0x94 | -CSWAD | IC63 <- D5..D0 = register-file address (channel x 8 + field) |
| 0x98 | -CSWLO | IC32 <- D7..D0 ("lo byte") |
| 0x9C | -CSWHI | IC12 <- D7..D0 ("hi byte"), **and sets the request flip-flop IC60 FF1** |

(0x88, 0x8C, 0x90 are push-button and LED latches, not µC.) The theory text lists the "sound
level register" and the "bank select register" as separate interfaces; on the drawing they
are the same 670 byte, written through 0x80-0x87: bits 7..3 = level (log PROM A4..A0),
bits 2..0 = bank (SMA18..16). FW uses OUT (C),r with C = 0x80 + channel (FW B 0x4730).

### 3.3 How a CPU write reaches the RAM (as drawn + timing)

1. Z-80 writes 0x94 (address), 0x98 (lo), 0x9C (hi) — hi must be last, because only -CSWHI
   requests the write. All three are plain edge-triggered latches (rising edge = end of the
   OUT cycle), not double-buffered.
2. Rising edge of -CSWHI clocks IC60 FF1 (D = 1) -> Q = 1.
3. Next +UCK rising edge (= next state boundary) copies it into IC60 FF2 -> PROM A0 = 1.
4. In a state whose PROM word (with A0 = 1) has Q7 = Q6 = 1: the muxes take RA from IC63;
   in the second half of the state -DOE enables IC12/IC32 onto the bus and -RWP writes.
   The S8 byte (bits 7..0) is not driven by anything (IC47 needs -TOE, which requires Q6 = 0),
   so RN4 pulls it to **0: every CPU write clears the fraction**. (INFERENCE from the wiring;
   no other driver exists on the S8 bus during -DOE.)
5. -DOE low also resets FF1 (async). FF2 drops at the next state boundary.

Consequences (INFERENCE): a -CSWHI edge that falls while -DOE is low is lost (reset wins);
the CPU has no way to read the request bit, so the firmware must space its writes. FW does:
in the voice-start routine (FW B 0x4734) consecutive 0x9C writes are 37 T-states (11.1 µs)
apart and the next 0x94 write comes 22 T (6.6 µs) after a 0x9C write, inside a DI/EI pair. That
only works if a CPU-write opportunity comes at least about once per slot (4.8 µs).

Bit mapping Z-80 -> register: not drawn (bus). INFERENCE: hi byte -> bits 23..16, lo byte ->
bits 15..8. Evidence: RDB16-23 (net names "Register File Data Bit 16-23") feed the increment
latch, and the FW writes the pitch byte to the hi byte of field 4 (§3.6); the FW writes the CPU
memory address as lo = L, hi = H into word 7 and `soundmem.md` finds SMA15..8 = H.

### 3.4 Adder

24 bits, ripple carry: IC45 (3..0) -> IC46 (7..4) -> C7 -> IC35 (11..8) -> IC36 (15..12) ->
IC15 (19..16) -> IC16 (23..20) -> CARRY.

- B operand = the register data bus = the word being read (or, during a write, the value
  being written).
- A operand (as drawn): bit 0 = 1 (IC45-5 to +5V); bits 7..1 = IL6..IL0 (bus, order
  inferred); bit 8 = IL7 (IC35-5, drawn directly); bits 23..9 = 0. Carry in = 1 (IC45-7).
- So `sum = word + (IL7·256 + 2·IL[6:0] + 1) + 1 = word + 2·(IL+1)` in 1/256 units,
  i.e. **word + (IL+1)/128 samples**.
- The A operand is never zero (minimum 2/256): every sum is at least word + 1/128. There is
  no path that copies a word unchanged; anything the µC writes back is "something + step".
- Bit 0 of a sum always equals bit 0 of the word (1 + 1 carries out). Since CPU writes clear
  bit 0, the fraction is effectively 7 bits (bits 7..1).
- CARRY = carry out of bit 23 -> IC95 D, clocked at the end of a -CLE state.

### 3.5 Latches around the adder

| latch | loads | when | output |
|---|---|---|---|
| IC42 increment latch | bus bits 23..16 (RDB16-23) | +UCK edge at the end of a state with IC67-Q4 = 0 (-ILE low) | adder A operand (IL7..IL0) |
| IC95 carry flag | CARRY | rising edge of -CLE = end of a state with IC67-Q5 = 1 | IC67 A1 |
| IC47, IC37, IC17 temp register | sum bits 7..0, 23..8 | every +UCK edge (end of every state), no enable | register data bus, while -TOE low |
| IC38, IC18 address latch | sum bits 15..8 -> SMA7..0, 23..16 -> SMA15..8 | +UCK edge at the end of a state with IC67-Q3 = 0 (-MLE low) | SMA0-15 (sound memory) |
| IC68 channel latch | UCNL2..0 | same edge as the address latch (/E = -MLE) | CNLS2..0, -CNLS2 |

Sum-bus to latch bit order: bus. INFERENCE: the temp register must return each bit to the same
position (otherwise write-back would scramble a word); SMA7..0 = sum bits 15..8 and SMA15..8
= sum bits 23..16 follow from the hi/lo inference in §3.3.

### 3.6 FW evidence for the field meanings and the step formula (outside the schematics)

Pitch table, FW B 0x47DA (33 entries, -16 .. +16 semitones; index 16 = no tuning):
```
32 35 38 3B 3F 43 47 4B 50 54 5A 5F 65 6B 71 78 | 7F | 87 8F 97 A0 AA B4 BF CA D6 E3 F1 FF FF FF FF
```
With step = (N+1)/128: 0x3F -> 0.5 (-12 st), 0x7F -> 1.0, 0x87 -> 1.0625 (+1 st, ideal 1.0595),
0xFF -> 2.0 (+12 st), 0x32 -> 0.398 (-16 st, ideal 0.397). Exact octaves at 0x3F/0x7F/0xFF
confirm the A-operand wiring and the IL bit order that §3.4 infers.

Voice start, FW B 0x4724-0x4799 (C = 0x80 + channel, H = channel x 8, inside DI/EI):
```
OUT (C),B        level/bank port <- bank only (level index 0)
word ch*8+3 <- IX[2..3]                 (lo, hi)
word ch*8+1 <- IX[2..3]                 (hi rewritten, lo latch still holds IX[2])
word ch*8+2 <- FFFD
word ch*8+0 <- FFFD                     (only hi written; lo latch still FD)
word ch*8+4 <- hi = pitch byte from the table, lo = FD (left over)
OUT (C),D        level/bank port <- level + bank
word ch*8+0 <- IX[4..5]
word ch*8+3 <- IX[6..7]
word ch*8+2 <- IX[8..9]
```
Init, FW A 0x10A8-0x10DC: for all 8 channels word 2 = FFFD, word 0 = FFFD, word 3 = 0000,
word 4 = 0000; then (0x223A) word 7 = 0000. Field 1 is never initialised; fields 5 and 6 are
never written by any routine found (all `OUT (94h)` sites were checked).
Before CPU sound-memory work, FW B 0x406F writes the same level/bank byte to all 8 channels
and hi byte 0 into field 4 of all 8 channels.

INFERENCE (field meanings, from the above plus the wiring):

| field | meaning | evidence |
|---|---|---|
| 1 | current sample address (16.8) | set = start address at voice start, never else written; the only field the FW leaves to the µC |
| 3 | loop / restart address | set = start, then IX[6..7]; init 0 |
| 0 | length counter, counts up by the step; carry out of bit 23 = end | FFFD (= -3) before the real value; only the carry can signal an end (§4.4) |
| 2 | counter reload (loop length, negative) | FFFD, then IX[8..9]; init FFFD |
| 4 | pitch: bits 23..16 = N, loaded into IL | pitch table byte goes to the hi byte; FW zeroes it before CPU memory access so that word 7 + step keeps its integer part |
| 5 | unknown (µC scratch or unused) | never written by FW |
| 6 | global, unknown | reachable only as word 6; never written by FW |
| 7 | global: CPU sound-memory address | FW writes word 7 before every IN/OUT 0x40/0x41 |

The zeroing of field 4 before CPU access fits the adder exactly: with IL = 0 the sum of word 7
is word 7 + 2/256, whose integer part is word 7. With any IL7 = 1 or IL[6:0] = 0x7F the CPU
address would come out 1 higher. So the µC reads word 7 through the same adder and latches
it into SMA, using the IL of whatever slot it is in.

---------------------------------------------------------------------------------------------

## 4. What happens in each state and each slot

### 4.1 One state (600 ns), as drawn — certain

Let a state be master ticks t0..t3 (150 ns each); the counter low bits (QB, QA) = 00, 01, 10, 11.

- t0: UCNT changes; +UCK rises (via IC78, a few ns after -UCK falls). Every latch clocked by
  +UCK catches its input **at this edge, i.e. at the end of the previous state**:
  temp register (always), increment latch (if -ILE was low), address latch + CNLS (if -MLE was
  low), IC60 FF2 (always). IC95 is clocked by the rising edge of -CLE, which is the same
  moment.
- t0..t1 (-UCK = 0, +UCK = 1): PROM output settles for the new UCNT (74S288 ~tens of ns), the
  muxes select RA, the 2114s read (300 ns grade), the adder ripples. No strobes.
- t2..t3 (-UCK = 1): the gated strobes are active:

| strobe | logic | effect |
|---|---|---|
| -RWP | NAND(-UCK, Q7) | 2114 write |
| -DOE | NAND(-UCK, Q6) | Z-80 latches IC12/IC32 drive the bus; resets IC60 FF1 |
| -TOE | NAND(-UCK, Q7, /Q6) | temp register drives the bus |
| -CLE | NAND(-UCK, Q5) | low for t2..t3; rising edge at the next t0 clocks the carry flag; also pin 1 "RFSH" of the sound RAMs |

- -ILE (Q4) and -MLE (Q3) are not gated; they are sampled at the closing +UCK edge.
- Meaning of (Q7, Q6): 00 = read only; 10 = write back the temp register (= the sum caught
  at the end of the previous state) into the word addressed in this state; 11 = write the CPU
  data to the CPU's address; 01 = -DOE with no write (bus fight with the RAM output, and
  the request is cleared with no write) — presumably never used.
- During a write the adder sees the value being written, so the temp register at the end of
  a write state catches (written value + step).

### 4.2 PROM control word (as drawn)

| bit | pin | active | function |
|---|---|---|---|
| Q7 | 9 | 1 | write register file (-RWP); with Q6 = 0 the data is the temp register (-TOE) |
| Q6 | 7 | 1 | CPU cycle: RA from IC63, -DOE (CPU data on bus, clear request) |
| Q5 | 6 | 1 | -CLE: latch carry at end of state; sound-RAM refresh strobe |
| Q4 | 5 | 0 | -ILE: increment latch <- bits 23..16 at end of state |
| Q3 | 4 | 0 | -MLE: SMA <- sum bits 23..8 and CNLS <- UCNL at end of state |
| Q2..Q0 | 3, 2, 1 | — | field number (RA2..RA0 in µC mode); Q2 = Q1 = 1 forces RA5..RA3 = 0 |

Inputs: A4..A2 = UCNT2..0, A1 = carry flag, A0 = CPU write request.

### 4.3 Operations the hardware can do (certain)

1. `IL <- field[f].bits23..16` (read state with -ILE).
2. `flag <- carry(field[f] + step)` (read state with -CLE).
3. `field[g] <- (word read in the previous state) + step` (read state f, then write state g;
   g may differ from f — that is how a reload works).
4. `SMA <- int(field[f] + step); CNLS <- current channel` (read state with -MLE).
5. `word[CPU address] <- CPU hi:lo:00` (Q7 = Q6 = 1 when request = 1).
6. Branch: any of the above can depend on the carry flag and on the request (PROM inputs).

The flag and IL are single latches shared by all channels, so a slot must load IL and test
the carry for its own channel inside its own 8 states.

### 4.4 End of sound and loops

There is no comparator and no "stop" bit anywhere on sheets 7-9. The only condition the
sequencer can see from the data path is the carry out of bit 23. INFERENCE (wiring + FW):
field 0 holds minus the remaining length and counts up by the step; when it overflows the PROM
takes the carry branch, which reloads field 1 from field 3 and field 0 from field 2 (each as
"value + step", because no other write path exists). A voice never stops: the FW parks idle
voices on a 3-sample loop (counts FFFD) at address 0 (field 3 = 0) of their bank, and sets
level 0 on the level/bank port. Whether the reload writes field3 + step or something else, and
whether the address latched in the overflow slot is the old address or the reloaded one, needs
the PROM.

### 4.5 Output side timing (sheets 4, 16, 18)

- SMA0-15 come from the address latch; SMA16-18 (bank) and LD0-7 (level, via IC88) come
  combinationally from the 670 word selected by CNLS. All three change together at the end of
  a -MLE state. The 12-bit sample data are **not latched**: SDB0-11 (with the low nibble chosen
  by SMA0 in IC90, sheet 16) go straight to the AD7541 (IC100, no latch), and LD0-7 go straight
  to the AD7524 (IC97, /CS and /WR grounded). The sound memory's output enable -SMOE comes from
  PAL IC69 (sheet 16), whose contents are not given.
- Level DAC: the AD7524 uses the 12-bit DAC output (+DACOUT) as its reference, so level x
  sample is formed in analog before the demux (`analog.md` §1.4).
- A CPU write to a channel's level/bank port changes LD/SMA16-18 immediately, asynchronously to
  the µC, if that channel is the one in CNLS at that moment.
- Demux: IC112 4051, A2..A0 = CNLS2..0, inhibit (pin 6, drawn "ENB" with a bubble) = +SHSTB.
  +SHSTB (IC62-18, from the GAL re-creation of PAL IC62; see `soundmem.md` §3.2):
  `SHSTB = UCNT=0 | UCNT=5 | UCNT=6 | UCNT=7 | (UCNT=4 & -UCK & C3MHZ)`.
  So the 4051 connects channel CNLS to its hold cap **from the start of UCNT 1 to the end of
  tick t2 of UCNT 4 (15 master clocks = 2.25 µs)** and holds for the other 17 clocks. Every
  slot opens the switch once, so each hold cap is refreshed once per frame (26 041.67 Hz).
- INFERENCE about where the two -MLE states sit (from SHSTB + the shared IL):
  the 4051 is switched off one tick before the end of UCNT 4 and stays off through UCNT 0,
  which is what you need if SMA/CNLS change at the end of UCNT 4 (the CPU-access latch of
  word 7, `soundmem.md` §3.4) and again at the end of UCNT 7 or UCNT 0 (playback latch), with
  UCNT 0 as settling time (memory access, DAC, MDAC) before the switch turns on again. Because IL must be loaded inside the slot before
  the playback address is summed, the playback -MLE for channel c is most likely late in slot
  c (UCNT 7), so the switch in slot c+1 samples channel c (CNLS = c). Not provable without
  the PROM.

### 4.6 Required operations per slot and an illustrative order (HYPOTHESIS)

Required each slot (from §3-4.5): load IL from field 4; add step to field 0 and latch the
carry; write field 0 back (or reload from field 2 on carry); add step to field 1 and write it
back (or reload from field 3 on carry); latch the playback address (-MLE); latch word 7 for
CPU sound-memory access (-MLE, outside the S&H window); offer a CPU write when requested
(about once per slot, §3.3). That is more than 8 single operations, so the PROM must overlap
or branch them; the real order is unknown. One order that fits every constraint found
(**illustration only, not from any document**):

| UCNT | carry = 0 | carry = 1 |
|---|---|---|
| 0 | read f4, -ILE | same |
| 1 | read f0, -CLE | same |
| 2 | write f0 (f0 + step) | read f2 |
| 3 | (none) | write f0 (f2 + step) |
| 4 | read word 7, -MLE (CPU address); CPU write if requested | same |
| 5 | read f1 | read f3 |
| 6 | write f1 | write f1 |
| 7 | read f1, -MLE (playback address) | same |

The CPU write sits in a state that reads only, in both columns: the 74LS670s have separate read
and write ports, so a write can share a read state. It must be offered in every slot, carry or
not. The firmware writes a voice's fields 37 T-states apart (a little over two slots) with nothing
to tell it a write has landed, and a new address or data byte replaces a waiting one. An earlier
version of this table had the write only in carry-0 slots: on a busy unit (two notes every 32nd)
that lost 277 of 2560 writes, which silenced voices or started them wrong (2026-11-25, accuracy
round 4).

An emulator built on this guess will be right about rates, pitch, level, bank and the
loop mechanism, but loop-point and first-sample details (± one step) depend on the real PROM.

### 4.7 Read-back and interrupts

None. Nothing on sheets 7-9 drives the Z-80 data bus except through IC12/IC32 the other
way; the 670s, the register file, the request and carry flags have no read path. -INT comes
from the CTC (sheet 2). The only CPU handshake with the µC timing is -WAIT from PAL IC69
during sound-memory port access (sheet 16).

---------------------------------------------------------------------------------------------

## 5. Uncertain / unreadable

1. **IC67 "D2UC" contents** (32 bytes): not printed in the manual, not in `private/`. The
   per-state program (§4.6) is therefore inference. Same for **IC88 "D2LOG"** (level curve,
   32 x 8 bits) and **IC69 PAL12L6** (sound memory strobes, -WAIT; sheet 16). A dump of these
   three from any working unit would settle §4.
2. **IC78-5 label**: the drawing labels the inverter's input "+UCK.D" and its output also
   +UCK. The net list says +UCK is made on sheet 7 (source 7) and -UCK comes from sheet 1 to
   sheet 7. Only IC78-6 can be the sheet-7 source, so its input must be -UCK; a +C3MHZ input
   would clock the temp register twice per state and break the write-back. Treated as
   -UCK (drafting error).
3. **-UCK label on S7** sits above its line (top left) rather than at its end; it is the only
   line there. Treated as -UCK.
4. **Bus lines without bit labels** (E-mu drafting): Z-80 latch outputs -> register bits;
   RDB16-23 -> which register bits; IC42 Q0-Q6 -> adder A inputs; adder sums -> temp
   register and address latch inputs; temp register outputs -> register bits. The mapping
   used (hi byte = bits 23..16, natural order elsewhere) is inferred from net names, the carry
   chain and the FW pitch table; it is not drawn.
5. **Parts list vs drawing**: parts list gives 74HCT373 for IC12, IC17, IC32, IC37, IC47; the
   drawing shows 74HCT374. A 373 (transparent, LE active high) clocked by -CSWHI/-CSWLO would
   pass the Z-80 bus whenever no write is happening, so the 374 on the drawing is the
   self-consistent one. Parts list gives 74LS379 for IC68, the drawing 74HCT379.
6. **Net list vs drawing**: net list has +RA6 and +RA7 (source 7, to 8, 9), but sheets 7-9
   show only RA0-RA5 and the 2114 A6-A9 grounded. The unused 1Y outputs of IC64/IC65 (inputs
   tied to GND / +5V) look like the remains of RA6/RA7 (inference). Net list has +C3MHZ going
   to sheet 7; no C3MHZ appears on sheet 7. Net list gives +CNLS1/+CNLS2 destination "8,17";
   the drawing uses them on 8 and 18. Net list gives -CSWHI destination 7 only; it also
   clocks IC12 on sheet 9. UCNT1 also goes to sheet 17 (SAR clock), not in the net list.
7. **IC68-4 (D1)** is drawn as a short stub with no source; Q1, /Q1 unused. With the LS part
   from the parts list the input floats high; harmless either way.
8. **".." marks** next to IC42-19 (sheet 8) and next to the crystal (sheet 1): meaning unknown
   (ECO or scan marks).
9. **Y1 frequency** read as "20MHz" from the drawing only; the main-board parts list has no
   crystal line. Consistent with "Z-80A running at 3.3 Mhz".
10. **27 500 samples/s** in the owner's manual vs 26 041.67 Hz from the drawing (§2.4).
11. **SHSTB equation** comes from a 2025 third-party GAL re-creation of IC62 (CUPL header
    "SP12_IC62_from_PAL12H6", for the Turbo upgrade), decoded with the GAL16V8 simple-mode
    column map; the I/O-decode outputs of the same file decode to sensible ports, which
    supports the map, but the original PAL12H6 fuse map is not available.
12. **FIG 8** (PDF 29) draws the output (address) latch fed from the temp register; the
    schematic feeds IC18/IC38 from the adder outputs (same bus line as the temp-register
    inputs). The schematic is taken as authoritative. FIG 8 is otherwise consistent
    (Inc Latch from the RAM bus, Carry Out and Request into the Control Sequencer, CNLS0-2 to
    Sound Level Reg and De-Mux).
13. **Which states carry -MLE, -ILE, -CLE, CPU write**: unknown (PROM). §4.5 gives the timing
    argument for -MLE at the end of UCNT 4 (CPU address) and late in the slot (playback).
14. **Fields 5 and 6**: no FW write found; purpose unknown.
15. **Bus contention**: 2114s have no /OE, so they drive the bus during the first half of
    every write state until -RWP falls together with -DOE/-TOE; same-edge timing, as drawn.

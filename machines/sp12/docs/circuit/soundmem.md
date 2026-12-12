# SP-12 sound memory and sampling path — transcription

Source: E-mu SP-12 Service Manual (Emu_SP-12_Service_Manual.pdf), main board doc S-7600-001.
Sheets read (sheet N = PDF page 62+N), all re-rendered at the native 600 dpi of the scan:
10 ROM Sound Memory (7-24), 11-14 RAM Sound Memory (7-25..7-28), 15 Sound RAM Expansion (7-29),
16 Sound Memory Intfc (7-30), 17 Input ADC (7-31); plus 1 Clocks and CPU (7-15), 3 Program
Memory (7-17), 4 Sequencer Memory / I/O decode (7-18), 5 PB and Slider Interface (7-19),
6 LED/Input/Display (7-20), 7 Control Sequencer (7-21), 8 Register File LSBs (7-22),
9 Register File MSBs (7-23), 18 DACs and Demux (7-32).
Cross-checked against: theory of operation (PDF 16-30, figs 5-8), net list (PDF 52-55, read as
images; the OCR text is empty), parts list (PDF 111-112, read as images), ECOs (PDF 88-107),
the third-party GAL re-creation of IC62 (`SP12_IC62_from_PAL12H6.jed`), the v2.6 program ROMs
(`sp12a26.bin` + `sp12b26.bin`, disassembled with z80dasm, used only as evidence for things
the drawing cannot show) and the six factory sound ROM images.

Conventions
- "as drawn" = read off the schematic, cited as `sheet N, ICx-pin`. "INFERENCE" = my deduction,
  evidence given. "FW" = observed in the v2.6 firmware disassembly (address given).
- Net names keep the schematic spelling: `+SMA0.D` is written SMA0, `-SMCS72.D` is -SMCS72 etc.
- SMA = Sound Memory Address bus SMA0..15 (from the µC address latch), bank bits SMA16..18
  (from the bank register). SDB = Sound Data Bus.

---------------------------------------------------------------------------------------------

## 0. Summary

- Sound memory is 64K-word banks selected by SMA18..16. Word = 12 bits = 8-bit "MS" byte
  (SDB11..4) + 4-bit nibble taken from a shared "LS" byte (two samples per LS byte).
- Banks: 0 = MS1/MS2/LS12 ROMs, 1 = MS3/MS4/LS34 ROMs, 2-5 = off-board expansion connector
  only (nothing on the board), 6 and 7 = battery-backed 6264 RAM.
- Standard: bank 7, SMA 0000-7FFF (32K words, 6 chips). Turbo: all of banks 6 and 7
  (128K words, 24 chips). 32768 / 26041.7 Hz = 1.26 s ("1.2 s"); 131072 / 26041.7 Hz = 5.03 s
  ("5 s"). Which physical chips are the standard six is contradictory in the manual (§1.5);
  the address ranges are not.
- Nibble: even SMA -> LS byte D3..D0, odd SMA -> LS byte D7..D4. Verified on the drawing
  (IC90/IC82/IC109), in the firmware, and on the ROM images (§5). The third-party description
  is confirmed.
- 12-bit word = MS<<4 | nibble, offset binary (silence = 0x800), SDB11 = DAC MSB.
- Bank register: one 8-bit register per playback channel, ports 0x80+ch (ch 0..7);
  bits 7..3 = level (to the log PROM), bits 2..0 = bank (SMA18..16).
- CPU access: Z-80 I/O port, A0=1 -> MS byte, A0=0 -> LS byte (firmware uses 0x41 / 0x40);
  address goes through the µC register file (ports 0x94/0x98/0x9C) and is put on SMA in
  the µC's CPU access slot; the PAL IC69 stretches the cycle with -WAIT.
- Sampling: OUT 0x88 bit 6 = 0 (-INPUT) selects sample mode; the SAR (IC72) converts once per
  38.4 µs frame by itself (start = CNL7, clock = UCNT1); each CPU IN from port 0x41 in sample
  mode writes the SAR word to memory at the current address and returns its top 8 bits.

---------------------------------------------------------------------------------------------

## 1. Memory chips and decode

### 1.1 Data bus split (as drawn)

| net | meaning | carried by |
|---|---|---|
| SDB11..SDB4 | sample bits 11..4 (MS byte) | MS ROM / high-byte RAM D7..D0 |
| SDB3A..SDB0A | LS-chip D7..D4 ("bus A") | LS ROM / low-byte RAM D7..D4 |
| SDB3B..SDB0B | LS-chip D3..D0 ("bus B") | LS ROM / low-byte RAM D3..D0 |
| SDB3..SDB0 | demuxed sample bits 3..0 | IC90 outputs to the DAC only |

Every memory chip: D7 = pin 19, D6 = 18, D5 = 17, D4 = 16, D3 = 15, D2 = 13, D1 = 12, D0 = 11.
MS/high chips: D7..D0 -> SDB11..SDB4. LS/low chips: D7..D4 -> SDB3A..SDB0A,
D3..D0 -> SDB3B..SDB0B (sheet 10 IC58/IC59; sheets 11-14 IC50-57 identical).
Net list (PDF 53): SDB0A..3A "Sound Data Buss A", SDB0B..3B "Sound Data Buss B",
SDB0..3 "Sound Data Bit (Demux'd A+B Buss)" source page 16 -> 18.

### 1.2 Factory sound ROMs (sheet 10, 7-24)

All drawn as "23256", pin 1 VPP tied to +5V, pin 22 OE, pin 20 CE.
Parts list (PDF 111-112) calls them "27256 EPROM prog" with the E-mu part numbers below.

| IC | drawn label | parts list | A0..A14 driven by | data | CE (pin 20) | OE (pin 22) |
|---|---|---|---|---|---|---|
| IC9  | D2MS1  | IP330 MS 1   | SMA0..SMA14 | SDB11..4 | IC48 Q0 (pin 15) | IC96-11 = -SMOE OR SMA15 |
| IC27 | D2MS2  | IP331 MS 2   | SMA0..SMA14 | SDB11..4 | IC48 Q0 (pin 15) | IC96-8 = -SMOE OR /SMA15 |
| IC10 | D2MS3  | IP332 MS 3   | SMA0..SMA14 | SDB11..4 | IC48 Q1 (pin 14) | IC96-11 |
| IC28 | D2MS4  | IP333 MS 4   | SMA0..SMA14 | SDB11..4 | IC48 Q1 (pin 14) | IC96-8 |
| IC58 | D2LS12 | IP334 LS 1,2 | SMA1..SMA15 | SDB3A..0A, SDB3B..0B | IC48 Q0 (pin 15) | -SMOE direct |
| IC59 | D2LS34 | IP335 LS 3,4 | SMA1..SMA15 | SDB3A..0A, SDB3B..0B | IC48 Q1 (pin 14) | -SMOE direct |

Pin map, MS chips (sheet 10, IC9 read pin by pin, others bused identically):
A14 p27 = SMA14, A13 p26 = SMA13, A12 p2 = SMA12, A11 p23 = SMA11, A10 p21 = SMA10,
A9 p24 = SMA9, A8 p25 = SMA8, A7 p3 = SMA7, A6 p4, A5 p5, A4 p6, A3 p7, A2 p8, A1 p9,
A0 p10 = SMA0.
LS chips (IC58 read pin by pin; IC59 joined through the bus line): A14 p27 = SMA15,
A13 p26 = SMA14, A12 p2 = SMA13, ... A0 p10 = SMA1. **No SMA0.**

MS pair select (sheet 10): IC83 (74LS14) pin 5 = SMA15 -> pin 6 = /SMA15.
IC96 (74HCT32) pins 9 (/SMA15), 10 (-SMOE) -> pin 8 -> OE of IC27 and IC28.
IC96 pins 12 (-SMOE), 13 (SMA15) -> pin 11 -> OE of IC9 and IC10.
So within a ROM bank, SMA15 = 0 reads MS1 / MS3, SMA15 = 1 reads MS2 / MS4; the LS chip
covers the whole 64K words because its A14 = SMA15.

Designators IC9/IC27/IC10/IC28/IC58/IC59 for MS1/MS2/MS3/MS4/LS12/LS34: confirmed by both
the drawing and the parts list (matches the third-party list).

### 1.3 Chip-select decode (as drawn)

IC48 74HCT138 (sheet 10): A0 p1 = SMA16, A1 p2 = SMA17, A2 p3 = SMA18.
Enables: G1 p6 = +PWROK, G2A p4 = -CESM (from PAL IC62, sheet 4), G2B p5 = -PWROK.

| SMA18..16 | IC48 output | net | goes to |
|---|---|---|---|
| 0 | Q0 p15 | (local) | IC9, IC27, IC58 CE |
| 1 | Q1 p14 | (local) | IC10, IC28, IC59 CE |
| 2 | Q2 p13 | -SMCS2 | sheet 15 expansion connector only |
| 3 | Q3 p12 | -SMCS3 | sheet 15 only |
| 4 | Q4 p11 | -SMCS4 | sheet 15 only |
| 5 | Q5 p10 | -SMCS5 | sheet 15 only |
| 6 | Q6 p9  | -SMCS6 | IC49A enable (sheet 13) |
| 7 | Q7 p7  | -SMCS7 | IC49B enable (sheet 11) |

Net list (PDF 54) agrees: -SMCS2..5 src 10 -> dest 15; -SMCS6 -> 13; -SMCS7 -> 11;
-SMCS62/63 src 13 -> 14; -SMCS72/73 src 11 -> 12.

IC49 74HCT139:
- half B (sheet 11): A1 p13 = SMA15, A0 p14 = SMA14, /G p15 = -SMCS7;
  Q0 p12 = -SMCS70, Q1 p11 = -SMCS71 (both local to sheet 11), Q2 p10 = -SMCS72,
  Q3 p9 = -SMCS73 (to sheet 12).
- half A (sheet 13): A1 p3 = SMA15, A0 p2 = SMA14, /G p1 = -SMCS6;
  Q0 p4 = -SMCS60, Q1 p5 = -SMCS61 (local), Q2 p6 = -SMCS62, Q3 p7 = -SMCS63 (to sheet 14).

-SMA13: IC83 (74LS14) pin 9 = SMA13 -> pin 8 = -SMA13 (sheet 11; net list "-SMA13.D src 11,
dest 12-14, RAM Sound Memory Chip Select").

### 1.4 Sound RAM chips (sheets 11-14)

All 6264-style 8Kx8 (28 pin). Common wiring on every RAM chip (as drawn):
OE p22 = -SMOE, RFSH p1 = -CLE (drawn as "RFSH", see §6), CE p20 (active low) = -SMCSxy.
High-byte chips: A0..A12 (p10,9,8,7,6,5,4,3,25,24,21,23,2) = SMA0..SMA12, WR p27 = -SWEH,
CS p26 (active high) = SMA13 or -SMA13, data -> SDB11..4.
Low-byte chips: A0..A12 = SMA1..SMA13, WR p27 = -SWEL, CS p26 = +5V, data -> SDB3A..0A
(D7..D4) and SDB3B..0B (D3..D0).

| bank | quarter (SMA15..14) | IC49 out | high byte, SMA13=0 (CS=-SMA13) | high byte, SMA13=1 (CS=+SMA13) | low byte | sheet | drawn label |
|---|---|---|---|---|---|---|---|
| 7 | 00 (SMA 0000-3FFF) | -SMCS70 | IC5  (0000-1FFF) | IC23 (2000-3FFF) | IC54 | 11 | "SM-EXP (6264)" |
| 7 | 01 (4000-7FFF) | -SMCS71 | IC6  (4000-5FFF) | IC24 (6000-7FFF) | IC55 | 11 | "SM-EXP (6264)" |
| 7 | 10 (8000-BFFF) | -SMCS72 | IC7  (8000-9FFF) | IC25 (A000-BFFF) | IC56 | 12 | "6264", IC7/IC25/IC56 marked "(*)" |
| 7 | 11 (C000-FFFF) | -SMCS73 | IC8  (C000-DFFF) | IC26 (E000-FFFF) | IC57 | 12 | "6264" |
| 6 | 00 (0000-3FFF) | -SMCS60 | IC1  | IC19 | IC50 | 13 | "SM-EXP (6264)" (IC20 printed "(2664)") |
| 6 | 01 (4000-7FFF) | -SMCS61 | IC2  | IC20 | IC51 | 13 | "SM-EXP" |
| 6 | 10 (8000-BFFF) | -SMCS62 | IC3  | IC21 | IC52 | 14 | "SM-EXP" |
| 6 | 11 (C000-FFFF) | -SMCS63 | IC4  | IC22 | IC53 | 14 | "SM-EXP" |

Traced wire by wire on each sheet: e.g. sheet 11 IC5 CE p20 and IC23 CE p20 join IC49 p12;
IC6/IC24 CE join IC49 p11; IC5/IC6 CS p26 join IC83 p8 (-SMA13); IC23/IC24 CS p26 join SMA13;
IC54 CE <- IC49 p12, IC55 CE <- IC49 p11. Sheets 12, 13, 14 follow the same pattern with
-SMCS72/73, -SMCS60/61, -SMCS62/63.

### 1.5 Standard vs Turbo population — the manual contradicts itself

- Theory text (PDF 18): "RAM can be expanded from the standard 1.2 seconds to 5 seconds. This
  requires the installation of 18 8kX8 CMOS low power static RAMs and a PAL ... change."
  24 RAM chips are drawn; 24 - 18 = 6 standard. Consistent with both readings below.
- Drawing labels: sheet 11 (bank 7 quarters 0,1) and sheets 13-14 (bank 6) chips say
  "SM-EXP"; sheet 12 (bank 7 quarters 2,3) chips say plain "6264". Read literally: standard =
  sheet 12 = bank 7 SMA 8000-FFFF.
- Parts list (PDF 112): "6264 8Kx8 SRAM IC344 — IC5-6, IC23-24, IC54-55, IC116, IC120".
  That is sheet 11 = bank 7 SMA 0000-7FFF (IC116, IC120 are CPU RAM on sheets 3/4).
- Firmware v2.6 (FW 0x27ED-0x2810, 0x4A37-0x4A5F): Turbo flag clear -> one region,
  bank 7, free space = 0x7FFF - pointer; flag set -> banks 6 and 7, each up to 0xFFFF.
- INFERENCE: standard = bank 7 SMA 0000-7FFF = IC5, IC6, IC23, IC24, IC54, IC55 (parts list
  + firmware agree; the drawing's "SM-EXP" labels look swapped between sheets 11 and 12, and
  the "(*)" on IC7/IC25/IC56 has no legend on the sheet). For emulation only the address
  range matters: standard = bank 7 0000-7FFF, Turbo = banks 6 + 7 complete.
- The parts list has the same pattern for CPU RAM: lists IC116 + IC120 (16K "standard"),
  not IC117/118/119 (24K "optional"), matching the theory's "16K standard, 24K optional";
  the drawing labels only IC117/IC118 "SEQ-MEM".
- Turbo detection (FW 0x0F78-0x0F9E): firmware writes 0x5A into the LCD (cmd 0x90, data via
  0xA1), reads it back through port 0xB3; equal -> Turbo (flag 0x64D0 = 1, CPU RAM top
  0xFFFF), else standard (top 0x9FFF). The re-created Turbo IC62 decodes +CSDISP for reads
  and writes on A7=1, A6=0, A5=1 with A4 ignored, so 0xB3 reaches the LCD. INFERENCE: the
  "PAL change" of the Turbo kit is (at least) this read-back path; the standard IC62
  equations are not available, so this cannot be confirmed.

### 1.6 Address map

Let SMA = 16-bit sound address, B = SMA18..16 (bank).

**Bank 0 (ROM)**: sample(SMA) = MS<<4 | nibble with
- MS = MS1[SMA] if SMA < 0x8000, else MS2[SMA - 0x8000]
- LS byte = LS12[SMA >> 1]  (LS12 0x0000-0x3FFF pairs with MS1, 0x4000-0x7FFF with MS2)
**Bank 1 (ROM)**: same with MS3/MS4/LS34.
**Banks 2-5**: no chip on the main board; selects go to the sheet 15 connector.
Reads return whatever the undriven bus gives (not modelled by the drawing).

**Bank 7 / bank 6 (RAM)**, q = SMA >> 14 (quarter):
- high-byte chip = (bank 7: IC5, IC23, IC6, IC24, IC7, IC25, IC8, IC26; bank 6: IC1, IC19,
  IC2, IC20, IC3, IC21, IC4, IC22)[SMA >> 13], offset SMA & 0x1FFF
- low-byte chip = (bank 7: IC54, IC55, IC56, IC57; bank 6: IC50, IC51, IC52, IC53)[q],
  offset (SMA >> 1) & 0x1FFF
- Standard machine: only bank 7 q = 0, 1 populated (§1.5). Turbo: everything.

Flat equivalents (convenient for an emulator; INFERENCE, equal to the above):
- ROM bank b (0/1): MSflat = MS(2b+1) ++ MS(2b+2) (64 KB), LSflat = LS(b) (32 KB),
  word(SMA) = MSflat[SMA]<<4 | (SMA&1 ? LSflat[SMA>>1]>>4 : LSflat[SMA>>1]&15).
- RAM bank 6/7: same formula with a 64 KB MS array and a 32 KB LS array per bank.

### 1.7 Nibble demux to the DAC (sheet 16)

IC90 74HCT157, /E p15 grounded. Inputs as drawn (E-mu labels "x0" = pins 2,5,11,14 =
selected when S = 0, "x1" = pins 3,6,10,13 = selected when S = 1):

| output | S = 0 input | S = 1 input |
|---|---|---|
| QA p4 -> SDB3 | DA0 p2 = SDB3A | DA1 p3 = SDB3B |
| QB p7 -> SDB2 | DB0 p5 = SDB2A | DB1 p6 = SDB2B |
| QC p12 -> SDB1 | DC0 p14 = SDB1A | DC1 p13 = SDB1B |
| QD p9 -> SDB0 | DD0 p11 = SDB0A | DD1 p10 = SDB0B |

Select S (p1, drawn "A0") = IC109 (74HCT08) p8 = IC109 p9 AND p10;
IC109 p9 = IC82 (74HCT00) p11 = NAND(SMA0, SMA0) = /SMA0; IC109 p10 = -INPUT.
So S = /SMA0 AND -INPUT:
- playback (-INPUT high): SMA0 = 0 -> S = 1 -> SDB3B..0B = LS D3..D0;
  SMA0 = 1 -> S = 0 -> SDB3A..0A = LS D7..D4.
- sampling (-INPUT low): S = 0 always -> SDB3A..0A (driven by the SAR, §4).

**Even SMA -> low nibble (D3..D0), odd SMA -> high nibble (D7..D4).** This matches the
theory text (PDF 23: "The first high byte and the low nibble of the low byte are sent to the
DAC. Then the second byte of the high memory and the high nibble of the low byte").

### 1.8 DAC (sheet 18)

IC100 AD7541: SDB11 -> MSB p4, SDB10 -> p5, ..., SDB1 -> p14, SDB0 -> LSB p15. No inversion.
(Analog side: see `analog.md`.)

---------------------------------------------------------------------------------------------

## 2. Bank select register (sheet 8, 7-22)

Four 74HCT670 (4 words x 4 bits, tri-state outputs):

| IC | data in | write enable p12 | write address WA1 p13 / WA0 p14 | read address RA1 p4 / RA0 p5 | /OE p11 | outputs |
|---|---|---|---|---|---|---|
| IC87 | D7..D4 (DD p3..DA p15) | -CSWLVL | A1 / A0 | CNLS1 / CNLS0 | CNLS2 | QD..QA -> IC88 A4..A1 |
| IC86 | D7..D4 | -CSWLVH | A1 / A0 | CNLS1 / CNLS0 | -CNLS2 | QD..QA -> IC88 A4..A1 (bused with IC87) |
| IC84 | D3..D0 | -CSWLVL | A1 / A0 | CNLS1 / CNLS0 | CNLS2 | bused with IC85 |
| IC85 | D3..D0 | -CSWLVH | A1 / A0 | CNLS1 / CNLS0 | -CNLS2 | QD p6 -> IC88 A0; QC p7 -> SMA18; QB p9 -> SMA17; QA p10 -> SMA16 |

IC88 = 74S288 "D2LOG" (32x8 log PROM, parts list "74S288 Log PROM"), Q7..Q0 -> LD7..LD0
(level MDAC IC97, sheet 18).

So there is one 8-bit register per playback channel:

| bit | 7 | 6 | 5 | 4 | 3 | 2 | 1 | 0 |
|---|---|---|---|---|---|---|---|---|
| use | level (log PROM A4) | A3 | A2 | A1 | A0 | bank SMA18 | SMA17 | SMA16 |

Ports (from IC41 decode, §3.1): -CSWLVL = writes to 0x80-0x83 (channel = A1:A0 = 0..3),
-CSWLVH = 0x84-0x87 (channels 4..7). i.e. port 0x80 + channel. Write only.
Read side: CNLS2..0 = IC68 (74HCT379, sheet 7) latch of UCNL2..0, i.e. the channel whose
µC time slot is running; CNLS2 picks the IC87/IC84 vs IC86/IC85 pair.

FW evidence: 0x10A8 writes the same value to ports 0x80..0x87 (OUT (C),A, C = 0x80..0x87);
called with A = bank (0, 1, 6, 7) before CPU memory work (so level index 0 on all channels).
0x29A6-0x29C4: per channel, `sub 8` then `out (c),a` — a level decrement that leaves bits
2..0 untouched, confirming level = bits 7..3, bank = bits 2..0.

The theory text (PDF 28) calls it "a bank select register for addressing memory beyond the
16 bits of the address latch output ... used to select which 64K byte block".

---------------------------------------------------------------------------------------------

## 3. CPU access to sound memory

### 3.1 I/O decode (sheet 4)

- IC61 74HCT138: A p1 = A3, B p2 = A4, C p3 = A5; G1 p6 = -M1, G2A p4 = A7, G2B p5 = -IORQ.
  Q0 p15 = -CSSM ("Sound RAM Chip Select" in the net list) -> ports with A7=0, A5..A3 = 000:
  0x00-0x07 and (A6 not decoded) 0x40-0x47. Q1 -CSCTC, Q2 -CSSIO, Q3 + -RD (IC98) -CSRPB.
- IC41 74HCT138: A p1 = A2, B p2 = A3, C p3 = A4; G1 p6 = IC62 pin 17; G2A/G2B grounded.
  Q0 -CSWLVL (0x80), Q1 -CSWLVH (0x84), Q2 -CSWPBL (0x88), Q3 -CSWLD0 (0x8C),
  Q4 -CSWLD1 (0x90), Q5 -CSWAD (0x94), Q6 -CSWLO (0x98), Q7 -CSWHI (0x9C).
  (Port values use the IC62 enable equation below; every one of them appears in the FW.)

### 3.2 IC62 (PAL12H6) — decoded from the third-party GAL16V8 JEDEC

The JEDEC is GAL16V8 simple mode (SYN=1, AC0=0; signature "IC62"); pins 12 and 19 are inputs
(AC1=1), outputs 13-18 active high (XOR=1). Column map used: GAL16V8 simple mode
(pin2,1,3,19,4,18,5,17,6,14,7,13,8,12,9,11 on columns 0,2,...,30). Inputs per sheet 4:
p1 +C3MHZ, p2 -UCK, p3 UCNT0, p4 UCNT1, p5 UCNT2, p6 -IORQ, p7 -WR, p8 -RD, p9 A4, p11 A5,
p12 A6, p19 A7. Outputs per sheet 4: p18 Q5 -> +SHSTB, p17 Q4 -> IC41 G1, p16 Q3 -> +CSWADC,
p15 Q2 -> +CSRADC, p14 Q1 -> +CSDISP, p13 Q0 -> -CESM. (Q5/Q4 lines cross on the drawing;
p17 goes to IC41 pin 6, p18 to +SHSTB — read at 600 dpi.)

```
IC41 G1 (p17) = A7 & /A6 & /A5 & IORQ & WR                      -> writes 0x80-0x9F
+CSWADC (p16) = A7 &  A6 & /A5 & /A4 & IORQ & WR                 -> OUT 0xC0-0xCF (slider ADC)
+CSRADC (p15) = A7 &  A6 & /A5 & /A4 & IORQ & RD                 -> IN  0xC0-0xCF
+CSDISP (p14) = A7 & /A6 &  A5 & IORQ & (RD | WR)                -> 0xA0-0xBF (LCD, A4 ignored)
+SHSTB  (p18) = UCNT=0 | UCNT=5 | UCNT=6 | UCNT=7 | (UCNT=4 & -UCK=1 & C3MHZ=1)
-CESM   (p13) = /A7 & A6 & /A5 & /A4 & IORQ & WR & UCNT=5 & (-UCK == C3MHZ)
```
(IORQ, RD, WR = the Z-80 strobes asserted, i.e. -IORQ etc. low. UCNT = UCNT2..0.)

-CESM disables IC48 (G2A), i.e. every sound ROM and RAM chip select, only during a CPU
**write** to ports 0x40-0x4F, only in µC state UCNT = 5, only in its first and last 150 ns
sub-phase (-UCK,C3MHZ = 0,0 or 1,1). The firmware writes sound memory through 0x40/0x41.
INFERENCE: this trims the chip-enable window around the CPU write strobe (address/data
setup and hold); whether the standard PAL has the same term is unknown.

### 3.3 Sound memory interface (sheet 16, 7-30)

- IC71 74HCT245: A side DAH..DAA (p9..p2) = SDB11..SDB4; B side p11..p18 = D7..D0;
  DIR p1 ("AtoB") = -WR; /EN p19 = IC69 Q4 (p17).
- IC70 74HCT245: A side p9..p2 = SDB3A, SDB2A, SDB1A, SDB0A, SDB3B, SDB2B, SDB1B, SDB0B;
  B side = D7..D0; DIR = -WR; /EN = IC69 Q3 (p16).
  So the CPU sees the LS byte exactly as stored: D7..D4 = odd sample's nibble,
  D3..D0 = even sample's nibble.
- IC69 PAL12L6 (contents not in the manual). Inputs: p19 -INPUT, p12 A0, p11 -WR,
  p9 -IORQ, p8 -CSSM, p7 UCNL2, p6 UCNL1, p5 UCNL0, p4 UCNT2, p3 UCNT1, p2 UCNT0, p1 -UCK.
  Outputs: p18 Q5 -> IC78 (74S04) p9 -> p8 -> -WAIT (Z-80 WAIT); p17 Q4 -> IC71 /EN;
  p16 Q3 -> IC70 /EN; p15 Q2 -> -SWEH; p14 Q1 -> -SWEL; p13 Q0 -> -SMOE.
  -SMOE is also the playback read enable, so IC69 makes all sound-memory strobes,
  for playback and CPU access, from the µC counters.
- No -RD input on IC69: a -CSSM cycle with -WR high is a read.

Port assignment (INFERENCE from FW; the drawing only shows A0 entering IC69):
- **port 0x41 (A0 = 1) = MS byte** (SDB11..4, IC71), **port 0x40 (A0 = 0) = LS byte**
  (IC70). Evidence: FW 0x2248 reads 0x41 -> D, 0x40 -> A, then `bit 0,l` -> odd: A>>4;
  `and 0Fh` -> nibble. FW 0x226B writes a sample: OUT 0x41 <- MS, IN 0x40, merge nibble into
  bits 3..0 (even) or 7..4 (odd), OUT 0x40. The 0x0FFE/0x1060 directory scans read 0x41 only.
- Mirrors: 0x00-0x07 also decode -CSSM (A6 is not decoded by IC61), but only 0x40-0x4F
  get the -CESM gating; the firmware uses 0x40/0x41.

### 3.4 How the address gets to SMA (µC "CPU access cycle")

As drawn: SMA15..8 = IC18, SMA7..0 = IC38 (74HCT377, /LE = -MLE, sheet 9), fed from the
74LS283 adders IC36/IC35 (register-file data + increment). -MLE = IC67 (74S288 "D2UC",
µC sequencer PROM) Q3 p4 (sheet 7). The CPU writes the register file through IC32
(-CSWLO, low byte) / IC12 (-CSWHI, high byte) and the RAM-address latch IC63 (-CSWAD,
D5..D0 -> RA5..RA0 via IC64/IC65 muxes); the request flip-flops IC60 are set by -CSWHI.
FW: every access sets the address with `OUT (0x94),7; OUT (0x98),L; OUT (0x9C),H`
(FW 0x223D), then does IN/OUT on 0x40/0x41; several accesses can follow one address load
(FW 0x21B9 copy loop).
Theory text (PDF 28): "The memory addresses are generated by the CPU but must be sent to the
microcontroller during its CPU to sound memory access cycle for the sound memory to be
addressed."
INFERENCE: register-file location 7 holds the CPU address; in its CPU slot the µC latches
it into IC18/IC38 and IC69 opens the 245s/strobes, holding the Z-80 on -WAIT until then.
The slot position (which UCNL/UCNT) cannot be read from the drawing (IC67 PROM and IC69 PAL
contents are not given). The bank used for a CPU access is the bank register of whichever
channel CNLS2..0 shows during that slot; the firmware avoids the question by writing the
same bank to all eight registers first (§2).

### 3.5 Frame timing (sheet 1)

Y1 20 MHz -> IC79 (2x 74HCT74) + IC82 NAND = divide by 3 (states 10 -> 11 -> 01) ->
6.667 MHz (IC79 p9) -> clock of IC80 + IC81 (74HCT163, cascaded: IC81 EP = IC80 CO).
Counter bits, LSB first: IC80 QA +C3MHZ, QB -UCK, QC UCNT0, QD UCNT1; IC81 QA UCNT2,
QB UCNL0, QC UCNL1, QD UCNL2; IC81 CO -> +CNL7 (high while IC81 = 1111).
- C3MHZ = 3.333 MHz = Z-80 clock (via IC78) — matches "Z-80A running at 3.3 Mhz".
- UCNT state = 4 clocks = 600 ns; channel slot (UCNL) = 8 UCNT = 4.8 µs;
  frame = 8 slots = 256 clocks = 38.4 µs -> **26 041.7 Hz** per channel.
  (INFERENCE: playback and sampling rate; it reproduces the 1.2 s / 5 s memory specs.)

---------------------------------------------------------------------------------------------

## 4. Sampling path (sheets 5, 6, 17; theory PDF 23-28)

### 4.1 Control port 0x88 (sheet 5)

IC31 74LS273 (ECO 147: was 74HCT273), CLK p11 = -CSWPBL (OUT 0x88-0x8B), /CLR = +5V.

| bit | Q | net | use |
|---|---|---|---|
| D7 | QH p19 | via D12 1N914 | metronome click out |
| D6 | QG p16 | **-INPUT** | 0 = sample mode ("Sample Data Latch Output Enable") |
| D5 | QF p15 | +GAIN1 | preamp gain (IC102 A select) |
| D4 | QE p12 | -GAIN2 | preamp gain (IC102 B select) |
| D3 | QD p9  | +SMPTE | SMPTE input sensitivity |
| D2..D0 | QC..QA | -> IC11 74HCT42 A2..A0 | button row select |

-INPUT goes to: IC73/IC74 /OE (SAR onto SDB), IC109 p10 (forces IC90 select to bus A),
IC69 p19, IC102 /ENB (gain switches on only while sampling).

### 4.2 Preamp (sheet 6)

IC101 (TL084, p12 + = GND, p13 -, p14 out = +SMPAMP). Input from the front-panel sample
attenuator (CN5) via R68 100K 5% to p13 always, and R67 11K 5% to IC102 (4053B) COMA p14.
IC102: A p11 = +GAIN1, B p10 = (-)GAIN2, C p9 = GND, /ENB p6 = -INPUT, VEE p7 = -15V.
A1 p13 = IC101 p13, A0 p12 = GND; COMB p15 = R81 110K 5% || C91 47pF ceramic to output,
B1 p1 = IC101 p13, B0 p2 = GND. Permanent feedback R84 1.0M 5% || C94 5pF ceramic.
Ideal gains (INFERENCE, matches the owner's manual 0/+20/+40 dB and FW 0x22F3-0x230B, which
sets (D5,D4) = (0,1) for setting <20, (1,1) for 20, (1,0) for 40):
(GAIN1, B) = (0,1): -99.1K/100K = 0 dB; (1,1): -99.1K/9.91K = +20 dB;
(1,0): -1M/9.91K = +40 dB.

### 4.3 Anti-alias filter (sheet 17), as drawn

+SMPAMP -> two 10 µF tantalum "kluge" caps in series, back to back (ECO 152) -> R36.
Three 2nd-order sections (summer + lossy integrator + integrator), each next summer fed by a
weighted sum of the previous section's three outputs, then an output summer. All R are 1 %,
all C 1000 pF polystyrene. Op amps TL084.

| section | summer (in -> out) | summer R | integrator 1 | integrator 2 | loop feedback |
|---|---|---|---|---|---|
| 1 | IC101 p9 -> p8 | in R36 10.0K, fb R40 10.0K | IC101 p6 -> p7: R44 19.1K, C84 1000p || R50 21.0K | IC92 p2 -> p1: R27 19.1K, C66 1000p | R34 10.0K (IC92 p1 -> IC101 p9) |
| 2 | IC92 p6 -> p7 | fb R18 10.0K; in R22 107K (sec1 summer), R23 118K (sec1 int1), R25 14.7K (sec1 int2) | IC92 p13 -> p14: R26 13.3K, C67 1000p || R28 43.2K | IC92 p9 -> p8: R24 13.3K, C65 1000p | R20 10.0K (IC92 p8 -> p6) |
| 3 | IC76 p13 -> p14 | fb R17 10.0K; in R16 124K (sec2 summer), R15 402K (sec2 int1), R13 47.5K (sec2 int2) | IC76 p9 -> p8: R9 12.1K, C53 1000p || R7 162K | IC76 p2 -> p1: R14 12.1K, C55 1000p | R11 10.0K (IC76 p1 -> p13) |
| out | IC76 p6 -> p7 | fb R6 31.6K || C51 1000p; in R8 6.9K (sec3 summer), R10 82.5K (sec3 int1), R12 3.92K (sec3 int2) | | | |

DC trim (ECO 128 "kluge"): 100K trimmer (1T) between +15V and -15V, wiper via 1.5M 5% into
IC76 p6. Output IC76 p7 -> IC75 LF398 IN p3.
Computed response (INFERENCE: ideal op amps, values as read, script
`(a working script, not kept)`): DC gain 1.15, ripple within 1 dB to 13 kHz, -3 dB at 13.3 kHz,
-30 dB at 15 kHz, notches near 17.5 / 19.3 / 22.5 kHz — an elliptic-type cut just above the
13.02 kHz Nyquist. Theory text: "on the order of 42 dB per octave".

### 4.4 Sample/hold, comparator, SAR, low-nibble latch (sheet 17)

- IC75 LF398: IN p3 = filter out; OUT p5; hold cap C54 1000pF poly on p6; p7 GND;
  logic p8 = IC83 p10 = NOT(IC72 /EOC p3) (IC83 p11 input). Samples while the SAR reports
  "complete", holds during conversion (INFERENCE from the LF398 logic sense).
- IC91 comparator (drawn LM311; parts list "LF311"): + p3 = IC75 OUT, - p2 = +DACOUT.V (the
  12-bit DAC IC100's output, sheet 18), out p7 with R21 4.7K pull-up to +5V -> IC72 DATA p11.
- IC72 "74HCT504" (drawn and parts list IT381; 12-bit successive-approximation register):
  CLK p13 = +UCNT1 (416.7 kHz), /SC p14 = IC83 p12 = NOT(+CNL7) (IC83 p13 input), /E p1 = GND,
  Q11 p21 .. Q4 p8, Q3 p7, Q2 p6, Q1 p5, Q0 p4; /Q11 p23 and SOUT p2 unused; /EOC p3 -> IC83 p11.
  Start is hardware: once per 38.4 µs frame, during CNL7 (UCNL = 7, UCNT2 = 1). There is no
  CPU start port and no status port; EOC only drives the S/H.
- IC73 74HCT244 (both halves, /OE p1, p19 = -INPUT): Q11..Q4 -> SDB11..SDB4.
- IC74 74HCT244 half 1 (/OE p1 = -INPUT): Q3, Q2, Q1, Q0 (DD p8..DA p2) -> SDB3A..SDB0A.
- IC89 74HCT174: /RST p1, D p3, D p4 = +5V; DC p6 = Q3, DD p11 = Q2, DE p13 = Q1, DF p14 = Q0;
  CLK p9 = **-SWEL** (rising edge = end of a low-byte write); QC p7, QD p10, QE p12, QF p15 ->
  IC74 half 2 (DD p11..DA p17, /OE p19 = -INPUT) -> SDB3B..SDB0B. QA/QB unused.

Write mechanics (as drawn + theory PDF 28): with -INPUT low, the SAR's current word is on
SDB11..4 and SDB3A..0A (= LS D7..D4), and the nibble captured at the end of the previous
LS write is on SDB3B..0B (= LS D3..D0). Writing samples at ascending SMA: at odd SMA 2k+1,
LS byte k gets (sample 2k+1 nibble, sample 2k nibble) = correct; the write at even SMA 2k
puts provisional data in LS byte k that the next write overwrites. "The first write of the
low byte is always garbage." This only works for strictly ascending writes.

### 4.5 Sampling sequence in the firmware (FW evidence)

- FW 0x22F3-0x230B: set gain bits, clear bit 6 -> OUT 0x88 (-INPUT low).
- Pre-trigger loop FW 0x2340: `IN A,(41h)`, |A-0x80| vs threshold -> reads the live SAR top
  byte through IC73 -> IC71 (VU / trigger level).
- Recording: `RST 08h` at FW 0x0008 = `IN B,(C)` with C = 0x41, then OUT 0x98/0x9C with
  HL+1 (next address), count in DE. The caller (FW 0x248C) spreads RST 08h through its
  meter code and reads B' for the meter.
- INFERENCE: in sample mode an **IN from port 0x41** is the memory write: IC69 (which has
  -INPUT as an input) asserts -SWEH and -SWEL while IC73/IC74 drive the bus, and -WAIT paces
  it to one access per frame, so samples land at 26.04 kHz, one per SMA.
- FW 0x2259/0x2261: afterwards bit 6 is set again (-INPUT high) and 0x800 is written at SMA
  1 and 0. At start-up FW 0x0FC8 writes 0x800 to SMA 0-4 of banks 6 and 7.

---------------------------------------------------------------------------------------------

## 5. Check against the ROM images

Script: `(a working script, not kept)`
(plots: `plot.py`, `plot2.py`, `wave2.png` in the same folder). Core:

```python
ms = MS1 + MS2            # bytes, 65536, index = SMA   (bank 1: MS3 + MS4)
ls = LS12                 # bytes, 32768                (bank 1: LS34)
lb = ls[sma >> 1]
word = ms[sma] * 16 + (lb >> 4 if sma & 1 else lb & 15)
```

Results (mean |second difference| on points where the MS byte alone is smooth, 12-bit units):

| hypothesis | bank 0 | bank 1 |
|---|---|---|
| even SMA -> D3..D0, odd -> D7..D4, LS addr = SMA>>1 (drawing) | **8.0** | **14.7** |
| even -> D7..D4 (swapped) | 14.1 | 19.2 |
| LS addr = SMA & 0x7FFF, low nibble with MS1/3, high with MS2/4 | 13.9 | 18.2 |
| random nibbles | 14.5 | 18.3 |
| constant nibble 8 | 9.2 | 15.3 |

Correlation of the nibble with the neighbour-interpolated fraction, per half bank
(drawing order vs swapped): MS1 0.73 vs 0.26, MS2 0.58 vs 0.14, MS3 0.54 vs 0.23,
MS4 0.26 vs 0.04. Decay tails plotted in the drawing order are smooth 12-bit curves;
swapped they show +-16-count spikes. Means: bank 0 0x804, bank 1 0x821 (mid-scale);
MS1 starts with 0x80 runs (silence = 0x800). The firmware's ROM directory scan (FW 0x0FFE,
SMA 0xFFFD down in 19-byte steps, MS bytes only) matches reversed-ASCII names at the top of
MS2 and MS4 ("1 ssaB", "1 eranS" ...), confirming MS2/MS4 = SMA 8000-FFFF of banks 0/1.

**Verdict:** the third-party description (MSB from MS, low nibble of the matching LS byte;
next MSB, high nibble of the same LS byte) is correct, and LS12 pairs with MS1+MS2 as one
64K-word bank (LS12 0000-3FFF with MS1, 4000-7FFF with MS2); LS34 likewise with MS3+MS4.

---------------------------------------------------------------------------------------------

## 6. Uncertain / unreadable

1. **Standard vs Turbo chip designators** (§1.5): drawing labels say sheet 12 chips are the
   standard set; parts list and firmware say sheet 11 chips (bank 7 SMA 0000-7FFF). I follow
   parts list + firmware. The "(*)" marks on IC7, IC25, IC56 have no legend anywhere I found.
2. **IC69 PAL12L6 equations are not in the manual.** Port 0x41 = MS / 0x40 = LS, write strobe
   timing, -WAIT behaviour and "IN 0x41 writes in sample mode" are inferred from firmware.
3. **IC67 74S288 µC PROM contents not given**: which UCNL/UCNT slot is the CPU access cycle,
   when -MLE latches, and therefore which channel's bank register applies to CPU accesses.
4. **IC62 standard PAL** is not available; only the Turbo GAL re-creation (third party). The
   0xB3 LCD read-back as the Turbo "key" and the purpose of the -CESM window are inferences.
   The GAL column map assumes GAL16V8 simple mode; every resulting equation matches the
   firmware's port use, which supports it.
5. Low-nibble latch timing: theory text says the low four bits "get latched at the beginning
   of the next conversion"; the drawing clocks IC89 from -SWEL. I follow the drawing.
6. IC72 printed "74HCT504" on sheet 17 and in the parts list; the drawn pin functions are
   those of a 12-bit SAR. I did not identify a catalogue part.
7. IC91: "LM311" on the drawing, "LF311 Comparator" in the parts list.
8. Sound ROMs: "23256" on the drawing, "27256 EPROM" in the parts list.
9. GAIN2 polarity: sheet 5 and the net list say -GAIN2.D; the sheet 6 label reads +GAIN2.D.
   Gain table in §4.2 assumes IC102 B = the latch bit D4 directly (it then matches the
   manual's 0/20/40 dB and the firmware's bit patterns).
10. R8 reads "6.9K 1%" (not an E96 value; could be 6.98K). Negligible effect on §4.3.
11. RAM pin 1 is drawn "RFSH" (active low) on -CLE.D although the parts list says 6264 SRAM.
    -CLE = IC82 p6 (sheet 7) from IC67 Q5. Its effect on a real 6264 is unknown from the drawing.
12. Sheet 15 expansion connector: signals SMA0..15, -SMA13, SDB11..4, SDB3A..0A, SDB3B..0B,
    -SMCS2..5, -CLE, -SWEH, -SWEL, -SMOE, +5VS and many grounds on "CN2"/"CN3" (part
    "PGYBK36"?). The connector designators and pin numbers are struck through by the drawn
    lines and only partly legible; not transcribed. Neither standard nor Turbo populates
    banks 2-5.
13. -PWROK (IC48 p5) source not traced (power-OK circuit, sheets 20/21).
14. Clock divide-by-3 and the 26.04 kHz frame are read from the drawn flip-flop/NAND wiring;
    no frequency is printed. They match the 3.3 MHz Z-80 and the 1.2 s / 5 s specs.
15. Anti-alias response in §4.3 is computed (ideal op amps), not stated in the manual.
16. Instructions.txt (third party) says the Turbo needs "16" extra 8 KB RAMs; the manual and
    the drawing give 18 for sound RAM (plus 3 for CPU RAM).

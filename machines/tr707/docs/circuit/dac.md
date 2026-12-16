# Multiplex sound section: address generator, ROMs, DAC, MUX/DMUX, sample-and-holds

This section covers eight voices: BD, SD, LT, MT, HT, HH, RIM/COW and HCP/TAMB. They share one
gate array, two sound ROMs, one 8-bit multiplying DAC and one buffer. Two 4051s split the work
by time: IC40 picks which voice's EG drives the DAC reference, and IC41 sends the DAC output to
that voice's JFET sample-and-hold.

**Sources**: p12/p13 = main schematic (shared grid, eg.md); p5-p6 = circuit description,
Table 1 and the timing chart; p15 = IC data; p2 and p7 = ROM part tables; MAME
`roland_tr707.cpp` and `mb63h114.cpp` (second reader).

## 1. RD63H114 (IC30) — MAME calls it MB63H114

**Pin table (p15)**

| Pin | Name | Pin | Name | Pin | Name | Pin | Name |
|---|---|---|---|---|---|---|---|
| 1 | INHO | 17 | ADR2 | 33 | XRES | 49 | TST2 |
| 2 | ADRC | 18 | ADR1 | 34 | OSCI | 50 | XSTA |
| 3 | A | 19 | ADR0 | 35 | SCO0 | 51 | MSEL |
| 4 | D | 20 | CST0 | 36 | SCO1 | 52 | CLK1 |
| 5 | B | 21 | CST2 | 37 | CLK0 | 53 | CLK2 |
| 6 | ADR7 | 22 | CST4 | 38 | XST0 | 54 | CLK3 |
| 7 | C | 23 | CST6 | 39 | XST1 | 55 | CLK4 |
| 8 | ADR6 | 24 | GATE7 | 40 | XST2 | 56 | XCK0 |
| 9 | ADR8 | 25 | GATE6 | 41 | XST3 | 57 | XCK1 |
| 10 | VSS | 26 | VDD | 42 | VSS | 58 | VDD |
| 11 | ADR9 | 27 | GATE5 | 43 | XOUT | 59 | XCK2 |
| 12 | ADR5 | 28 | GATE4 | 44 | XST4 | 60 | XCK3 |
| 13 | ADRB (the table prints "ADR8"; see Flags) | 29 | GATE3 | 45 | XST5 | 61 | XCK4 |
| 14 | ADR4 | 30 | GATE2 | 46 | XST6 | 62 | XCK5 |
| 15 | ADR3 | 31 | GATE1 | 47 | XST7 | 63 | XCK6 |
| 16 | ADRA | 32 | GATE0 | 48 | TST1 | 64 | XCK7 |

**What the pins do** (p15's description, paraphrased):

- **Outputs**
  - A, B, C, D: square waves at 100, 50, 25 and 12.5 kHz. ABC is the voice code.
  - SCO0/SCO1: master clock out, 1.6 MHz.
  - CLK1: 100 kHz, used as the MUX inhibit. CLK2: ROM chip enable. CLK3: not connected here.
    CLK4: data-latch clock.
  - INHO: DMUX inhibit.
  - ADR0-ADRC: a 13-bit address, time-shared between the eight counters.
  - GATE0-7: low while that counter runs.
- **Inputs**
  - XST0-7: start (reset to 0) for each counter. XSTA: enables the starts.
  - XCK0-7: each counter's count clock.
  - CST0-6: continue-start, pulled up.
  - XRES: reset, active low. OSCI: oscillator in. CLK0: system clock in.
  - MSEL: selects 12- or 13-bit counting, pulled down.
  - TST1/TST2: test.

**How it works** (p5-p6):

- Eight 13-bit counters.
- The CPU pulls a voice's XST line and XSTA low. That counter resets to 0000h and then counts its
  XCK clock up to 1FFFh, where it stops.
- Each counter is put on ADR0-ADRC once every 40 µs, in a 5 µs slot whose number is ABC (A is the
  LSB).

**On this board (p13 G-I 17-23)**

| Pins | Connection |
|---|---|
| VDD 26/58 | +5 V, with **C61 10µ/16** |
| CST0/2/4/6 | to VDD |
| XRES | via **R157 47K**, a diode and C63? 1µ/50 (power-on reset; designators partly illegible) |
| OSCI/SCO0 | **X2 CSA1.6MK** 1.6 MHz ceramic resonator, with **R160 10K**, a 1M (designator illegible) and two 47P caps (C59?, C60?) to ground (p13 I 23) |
| SCO1 → CLK0 | strapped together |
| XOUT, MSEL, TST1, TST2, VSS | ground |
| CLK4 | through IC29b then IC29a (40H000 NANDs used as inverters, 6 → 1/2 → 3) to IC36 CK (pin 11) |
| CLK2/CLK1 | into IC29c (9, 10 → 8), whose output drives CE (pin 27) of both IC34 and IC35. Which input takes which clock was not followed |
| INHO | to IC41 INH (pin 6) |
| A (pin 3) | also leaves the section, marked "to Q1" at grid C-2. It is the clock for the −10 V DC-DC converter (power.md) |

**XCK strapping**, traced pin by pin (p13 I 19-21):

| Clock | Pins | Counters | Voices |
|---|---|---|---|
| B | 56, 57, 63, 64 | XCK0, XCK1, XCK6, XCK7 | BD, SD, RIM/COW, HCP/TAMB |
| C | 62 | XCK5 | HH |
| D | 59, 60, 61 | XCK2, XCK3, XCK4 | LT, MT, HT |

This matches MAME's `xck_w` for the TR-707, where `xck2_input = 3` means D. No red (TR-727)
alternative for XCK2 could be seen in the scan, so MAME's TR-727 choice of C cannot be checked
here.

**Resulting sample rates**

- B, C and D run at 50, 25 and 12.5 kHz.
- BD, SD, RIM/COW and HCP/TAMB: ADR0 is replaced by the variation bit (§2). The counter steps twice
  per 40 µs visit, so the effective step is 2 samples of one variant: 25 kHz, 4096 samples, about
  164 ms.
- HH: 25 kHz, 8192 samples, about 328 ms.
- LT, MT, HT: 12.5 kHz, 8192 samples, about 655 ms.

## 2. ROMs and voice select (p13 I-K 15-23, p12 J 15-16)

- **IC34** HN61256PC71 (15179661): BD1/BD2, SD1/SD2, LT, MT. Its CS input is active low.
- **IC35** HN61256PC72 (15179662): HT, HH, RIM/COW, HCP/TAMB. Its CS input is active high.
- Both are 32K×8 mask ROMs.
- Address lines:
  - ADR0-ADRC feed A0-A12.
  - A and B feed the top two address bits.
  - C feeds the CS pins (pin 26), so C picks between the two ROMs.
  - CE (pin 27) comes from IC29c.
- Data D0-D7 (pins 11, 12, 13, 15, 16, 17, 18, 19) go to IC36.
- Memory layout, which MAME uses: voice code × 2000h + counter, with IC35 at 8000h.

**BD/SD and RIM/HCP variants.**

- **IC32** 40H174 latches the CPU's voice-select write at 7000h (CK from IC11 Y7).
- **IC33** 40H151, an 8-to-1 selector:
  - A/B/C = the voice code; data inputs D0-D7 come from IC32.
  - Output Y (pin 5) replaces ROM ADR0 in the BD, SD, RIM/COW and HCP/TAMB slots.
  - For the other voices its inputs follow the counter's own ADR0.
- The 2N/2N+1 interleave (variant 1 at even addresses, variant 2 at odd) is given in p6 Table 1.
- IC32 bit 5 is not a ROM bit: it is the open/closed hat select (hihat.md).
- MAME's bit use: bit 0 BD, bit 1 SD, bit 5 HH closed, bit 6 RIM/COW, bit 7 HCP/TAMB.

## 3. Data latch and DAC (p13 L-O 20-23)

**IC36** 40H273, an octal D flip-flop:

- CK is pin 11, from IC29a. It latches on the rising edge of CLK4.
- CL (pin 1) is tied high; VSS is pin 10.
- Wiring is straight through. Each ROM data bit goes to an IC36 input, out of the matching
  output, and on to the IC37 pin of the same weight:

| ROM data | IC36 D → Q | IC37 pin |
|---|---|---|
| D7 | 3 → 2 | 5 (MSB) |
| D6 | 4 → 5 | 6 |
| D5 | 17 → 16 | 7 |
| D4 | 8 → 9 | 8 |
| D3 | 13 → 12 | 9 |
| D2 | 14 → 15 | 10 |
| D1 | 7 → 6 | 11 |
| D0 | 18 → 19 | 12 (LSB) |

**IC37 µPC624C**, an 8-bit multiplying DAC with the DAC08 pinout (p15):

| Pin | Name | Pin | Name |
|---|---|---|---|
| 1 | VLC (threshold control) | 9 | 5th bit |
| 2 | /Iout | 10 | 6th |
| 3 | V− | 11 | 7th |
| 4 | Iout | 12 | LSB |
| 5 | MSB | 13 | V+ |
| 6 | 2nd | 14 | VREF(+) |
| 7 | 3rd | 15 | VREF(−) |
| 8 | 4th | 16 | COMP |

Iout = code/256 · Iref.

Netlist (+B4/−B4 from power.md; designators with "?" are partly illegible):

```
* reference
XIC40  ...  COM(pin 3) = egsel             ; selected EG voltage (eg.md)
R154   egsel 0       10K
Q44    +B4 egsel X   NPN (type not legible at this symbol)  ; emitter follower, node X
R153   X  vref       2.2K?   ; value illegible here, MAME 2.2K
R156   +B4 vref      12K
R15?   vrefn 0       2.2K    ; IC37 pin 15 to ground
XIC37  vref=14 vrefn=15 iout=4 ioutb=2(->0) vlc=1(->0) V+=13(+B4) V-=3(-B4)
C??    16 3          47P     ; COMP to V-
* output: pin 4 is pulled toward node X through two series resistors
R147   X  m          2.2K
R148   m  iout       2.2K
* buffer
Q43    +B4 iout e43  NPN     ; follower
D14,D15 e43 -> y     two diodes in series (bias spreader)
R152   y  -B4        10K
Q41    +B4 e43 z1    NPN     ; push-pull output
Q42    -B4 y   z2    PNP
R15?   z1 z          illegible
R15?   z2 z          illegible
z -> IC41 COM (pin 3)
```

**Transfer** (MAME's reading, which agrees with these connections):

- v_in = v_eg − VBE (Q44)
- Iref = 5/12K + v_in/2.2K
- v_dac = v_in − 4.4K · code/256 · Iref
- v_out = v_dac − 2·VBE

Writing the code as an offset from mid-scale, (code − 128)/128:

- v_dac = −(v_in + 0.92 V) · (code − 128)/128 − 0.92 V
- So the EG scales the wave about a 0.92 V offset, not about zero.

## 4. MUX, DMUX and sample-and-holds

**IC40 TC4051 (MUX)**

- COM (pin 3) goes to Q44. A/B/C come from the voice code; INH from CLK1 (p15).
- Channel to EG: CH0 HCP, CH1 BD, CH2 SD, CH3 LT, CH4 MT, CH5 HT, CH6 HH, CH7 RIM.
- Supplies: **R133 100** with C65 47µ/10, and **R1?? 100** with C68 47µ/16.

**IC41 TC4051 (DMUX)**, p13 M 23

- COM (pin 3) = buffer output. A, B, C are pins 11, 10, 9; INH is pin 6, from INHO.
- Channel to S/H: CH0 (13) HCP, CH1 (14) BD, CH2 (15) SD, CH3 (12) LT, CH4 (1) MT, CH5 (5) HT,
  CH6 (2) HH, CH7 (4) RIM.
- VEE (pin 7): R144 100 to −B, with C81? 47µ/16. VDD (pin 16): R134 100, with C84 47µ/16.

**One-slot lag.**

- ROM data read in slot n is latched at CLK4 and converted in slot n+1.
- Both 4051s therefore select CH(n+1) for voice n. That is why BD sits on CH1 of both.
- This matches p6's text and MAME's `advance_sample_w`.

**Sample-and-holds** (p13 J-O 24-26; Q numbers confirmed on p4)

Each is a 2SK30ATM-Y n-JFET source follower:

- gate = hold cap to ground, fed from the IC41 channel
- drain = +B1
- source = 10K to −B1; this node is the output

| Voice | JFET | Hold cap | Source R |
|---|---|---|---|
| HCP/TAMB | Q38 | C88 0.0022µ | R141 10K |
| RIM/COW | Q37 | C87 0.0022µ | R140 |
| HT | Q39 | C89 0.001µ | R142 |
| MT | Q33 | C82 0.001µ | R136 |
| LT | Q40 | C90 0.001µ | R143 |
| SD | Q34 | C83 0.0022µ | R137 |
| BD | Q36 | C86? 0.001µ? | R139 |
| HH | Q35 (box print reads like Q38) | C85? 0.001µ? | R138 |

The source resistors are all 10K where the value is printed. Some boxes print only the designator,
under the drawing's note that values equal to those above are not repeated.

## Flags

1. **R156 offset.** R156 (12K from +B4) gives a fixed 0.42 mA of reference current that does not
   depend on the EG. With Q44 cut off (EG below ~0.6 V), node X sits near 0 V, so the wave still
   comes out at about 0.92/(4.3 + 0.92) ≈ 18 % of full level.
   - MAME's `mux_dac_v()` contains this term. But its sound path does not use it per sample: it
     scales a DAC08 by the EG through a linear VCA (`mux_dac_scale`), so the offset is dropped.
   - This is a modelling disagreement, not a reading one. It affects decay tails and ghost level.
2. **Broken-print part at node X.** A broken-print (probably red, TR-727) resistor runs from node X
   to −B4 (p13 N 19). Value and designator are illegible ("R1??"). On a TR-727 it would pull node
   X negative when the EG is low and cancel the R156 current. The TR-707 probably lacks it, but
   that is not certain.
3. **R153.** The value is illegible (MAME 2.2K). Its label is printed broken, so a TR-727
   alternative may exist.
4. **Buffer emitter resistors.** Q41 and Q42's emitter resistors (p13 O 22-23, rotated labels)
   are illegible.
5. **ADR8 / ADRB.** p15's pin table prints ADR8 at both pin 9 and pin 13. The description list
   puts ADRB at pin 13.
6. **GATE pin numbers.** p15's description list gives GATE2 = 30 and GATE3 = 30, and GATE4 = 29,
   GATE5 = 28. The pin table gives 30/29/28/27 for GATE2-5. The pin table is consistent and is
   used above.
7. **ROM part numbers in MAME.** The service notes number the TR-707 sound ROMs 15179661-664 (p2,
   p7, the p13 IC labels). MAME's TR-707 file names use 15179694-697, which p7 lists as the TR-727
   cymbal ROMs (15179696/697) and p2 as TR-727 parts. The CRCs are what matter, so this is
   cosmetic only.
8. **ROM pin order not transcribed in full.** IC34/IC35 pin order (ADRn to An) is not taken down
   bit by bit. It is assumed that the dumps are in logical address order, as MAME's playback
   shows.

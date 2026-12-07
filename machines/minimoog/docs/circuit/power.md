# Power supply

The Minimoog's supply: the transformer and line wiring on the chassis, the rectifier and reservoir
board (PCB No. 5), the ±10 V regulators on the power supply board (PCB No. 3, Circuit No. 10), the
raw "+15 V" distribution, the contour board's own +9.3 V, and the voltages each board sees. Board
3's headphone amplifier (Circuit No. 11) is here too, briefly. There is no netlist (§7). Sources:

| Key | What | Where (all under `private/docs/`) |
|---|---|---|
| **SM** | Figure 9-8, "Circuit No. 10 - Board No. 3 Dual Voltage Regulator" and "Circuit No. 11 ... Headphone Amplifier" | `schematic/sm-fig9-08-power-supply-board3-schematic.png`; crops 0.03 0.00 0.34 0.46 (+10 V side), 0.32 0.00 0.60 0.46 (-10 V side), 0.13 0.22 0.27 0.42 at 1.6x (Q5 / R20 / R44 / R27), 0.46 0.12 0.56 0.36 at 1.6x (Q13, Q14, C27, C29, R51), 0.59 0.48 0.88 0.93 (headphone amplifier) |
| **B5** | Figure 9-13, rectifier board 5 schematic and assembly | `schematic/sm-fig9-13-rectifier-board5-schematic-assembly.png`, crop 0.00 0.52 0.62 0.92 |
| **TX** | Figure 9-15 (transformer wiring), Figure 9-17 (line, T1, fuses, board 5 to board 3) | `schematic/sm-fig9-15-lhc-assembly-transformer-wiring.png` (top half); `schematic/sm-fig9-17-interconnecting-wiring.png`, crops 0.03 0.48 0.24 0.75, 0.06 0.04 0.27 0.36, 0.06 0.30 0.27 0.50, 0.22 0.04 0.52 0.36 (sense lines) |
| **FP** | Figure 9-16, board 5's distribution list | `schematic/sm-fig9-16-front-panel-assembly-wiring.png`, crop 0.03 0.71 0.21 0.98 |
| **SM text** | §2.2.5, §2.7 POWER SUPPLY, §2.6 HEADPHONE AMPLIFIER, §5.6 POWER SUPPLY ADJUSTMENT | `service/minimoog-204d-service-manual-norlin-ocr.pdf` |
| **PL** | Table 7-7 (board 3), Table 7-9 (board 5) | `service/fjp-parts-lists-150dpi/replacement-parts-708.gif`, `-709.gif`; text layer of the Norlin PDF |
| **RAM** | R. A. Moog dwg 1435 "Power Supply, Min-D", 11-9-70, rev A 4/2/71; dwg 1447 "Mini Moog D Headphone Amplifier", 1/5/70 | `schematic/ram-10-board3-power-supply-circuit10-dwg1435.png` (crop 0.40 0.15 0.66 0.62); `schematic/ram-03-board3-headphone-amp-circuit11-dwg1447.png` |
| **FSM** | Field service manual 1973, Section XII "Modifications" | `service/minimoog-field-service-manual-1973-transcription.pdf` |

Designators are board 3's unless named otherwise ("board 5 C1", "panel R21").

## 1. Line, transformer, rectifier (TX, B5)

- Line: HOT through **F3** (A.C. fuse, 1/4 A slow) and **SW20** POWER; **B2**, a 110 V neon,
  across the switched primary. **SW21** 115/230 puts T1's two primaries
  (BLK-WHT, BLK/WHT-GRY) in parallel or in series. Older units without SW21 are wired for one
  voltage (Figure 9-15).
- **T1** (F-91X): secondary GRN - YEL (centre tap) - RED to board 5 pins 8, 7, 6; board 5 marks
  them 15 VAC - centre tap - 15 VAC.
- **Board 5**: CR1-CR4 1N4004 as a bridge on the two outer ends; the centre tap (pin 7) is the
  common. **C2** 1000 µF 35 V from the + rail to the common, **C1** 1000 µF 35 V from the common to
  the - rail, **C4** 470 µF 50 V across both rails, **C3** 0.01 µF from the + rail to pin 5.
  Outputs: **A** and **pin 4**, the + rail ("+20 V"); **B**, the - rail ("-20 V"); **C** and **pin
  5**, the centre tap ("DIRTY GND" in Figure 9-17). Board 5 also carries turret lugs that only
  distribute board 3's outputs: **D** = 1A/1B (+10 V), **E** = 2A/2B (ground), **F** = 3A/3B
  (-10 V).
- The raw rails: 15 V RMS peaks at 21.2 V, less a diode, so about +20 / -20 V light, less with
  ripple under load. The drawings call them "+20 V / -20 V" (B5, the headphone amplifier),
  "+15 / -15" (RAM, Figure 9-17's "-15V" on B, "+15 DISTRIB"), "+UNREG / -UNREG" (SM): one rail.
- **F1** (+10 V fuse, 1/2 A slow) from A to board 3 pin 22 (+UNREG); **F2** (-10 V fuse, 1/4 A
  slow) from B to board 3 pin 21 (-UNREG). Pin 4 (+15 DISTRIB) is not fused.

## 2. The ±10 V regulators (board 3, Circuit No. 10)

Both are series regulators with a common-emitter pass transistor; -10 V tracks +10 V; both sense
at the oscillator board (pins 13-16, 19, 20 run to board 1, Figure 9-17).

**+10 V.** Pass **Q1** MPS-U55 (PNP): emitter on +UNREG, collector the +10 V output (pins 11,
12), **R4 820** base to emitter. Driver **Q5** TIS92: collector through **R10 820** to Q1's base,
emitter **R18 33** to ground, **C6 100 pF** collector to base. Error pair **Q9**, **Q8** 2N4058
(PNP, heat-sunk together), emitters on **R31 560** from the +10 V output; Q9's collector drives
Q5's base through **R20 820** with **R27 300** to ground; Q8's collector to ground. Reference:
**CR3** 1N821 (6.2 V temperature-compensated zener) from the +10 V SENSE line (cathode) to Q9's
base, **R44 511 1 %** from there to GND SENSE, 7.4 mA ("7.5 mA", SM text). Q8's base is the wiper
of **R21** (25 Ω wirewound trimmer, +10 V ADJ) between **R39 590 1 %** from +10 V SENSE and **R34
332 1 %** to GND SENSE, with **C13 0.01 µF** to GND SENSE; **C30 47 pF** joins the two bases. The
loop holds V(SENSE) · (R39 + upper part of R21) / (R39 + R21 + R34) = V_CR3 (SM text: "To
provide 6.2 volts at the wiper of R21, 10 volts must appear across the total resistor string").
Start-up: **R5 12k** + **R14 12k** from +UNREG to Q5's base turn Q1 on; **Q2** TIS92 (base on
**R2 10k** from the output, **R11 820** to ground) shunts their junction once the output is up.
**C24** 80 µF 25 V on the output. **R45 10** from the output to the +10 V SENSE line ("in case the
internal sense lines to the oscillator open", SM text).

**-10 V.** Pass **Q20** MPS-U05 (NPN): emitter on -UNREG (pin 21), collector the -10 V output
(pins 17, 18), **R63 820** base to emitter. Driver **Q19** TIS93 (PNP): emitter through **R55 33**
from +10 V, collector through **R61 820** to Q20's base, **C23 100 pF** collector to base. Error
pair **Q13**, **Q14** TIS97 (NPN, heat-sunk together), emitters on **R43 910** to the -10 V output.
Q14's base is GND SENSE (pins 15, 16), its collector on +10 V. Q13's base is the wiper of **R58**
(10 Ω wirewound trimmer, -10 V ADJ) between **R65 909 1 %** from +10 V SENSE and **R52 909 1 %** to
-10 V SENSE (pins 19, 20); **C27 0.1 µF** from it to -10 V SENSE, **C29 47 pF** between the two
bases. Q13's collector: **R51 300** from +10 V and **R48 820** to Q19's base. **C26** 80 µF 25 V on
the output (+ to ground), **R66 10** from the output to -10 V SENSE.

**Ground.** GND (pins 9, 10) takes board 5's C (the centre tap) on pin 9 and E on pin 10. GND
SENSE (pins 15, 16) carries the references' feet (R44, R34, C13) and is wired to GND on the board
(a plain vertical from R44's foot to the GND line, crop at 1.6x); RAM has **R-1027 10 Ω** there.

Pins: 9, 10 GND; 11, 12 +10 V; 13, 14 +10 V SENSE; 15, 16 GND SENSE; 17, 18 -10 V; 19, 20 -10 V
SENSE; 21 -UNREG; 22 +UNREG.

### Trimmers (SM §5.6)

"Using at least a 3-1/2 digit DVM, [measure the +]10 volt line on the oscillator board. Adjust the
top trim potentiometer on the power supply board for +10.000 volts. Connect the DVM to the -10 volt
line on the oscillator board and adjust the bottom trim potentiometer ... for -10.000 volts. Be sure
to ground the DVM at the oscillator board since ground sensing is also accomplished." So the
calibrated rails are exactly ±10.000 V at board 1; every board netlist takes them as ideal sources.

- **R21** (+10 V ADJ): with the drawn R39 590 / R34 332 and a 6.20 V zener the +10 V output spans
  9.55 V (wiper at R34's end) to 9.95 V (at R39's end): 10.000 V needs a zener of 6.23-6.49 V.
  With PL's R39 511 / R34 301 (§6) it spans 9.68-10.16 V and 10.000 V sits 7.9 Ω from R21's R39
  end. 1N821 is 6.2 V ±5 %.
- **R58** (-10 V ADJ): with +10.000 V the -10 V output spans 9.891-10.110 V; 10.000 V is mid-track.

## 3. Raw "+15 V" distribution and the contour board's +9.3 V

Board 5 pin 4 (the + rail, unfused, "+15 DISTRIB") goes to board 2 (CO2B-4), board 4 (CO4-15) and
the OVERLOAD lamp B1; pin 5 (the centre tap, "DIRTY GND") to board 2 (CO2B-5) and board 4
(CO4-20) (FP). So the contour generators' ground pin (board 2 pin 5, "GND" in Figure 9-7) and the
lamp driver return to the transformer's centre tap, not to the regulated ground.

Board 2 makes **+9.3 V** for both contour generators (Figure 9-7, crop 0.0 0.78 0.2 0.95; read by
the contour transcription): pin 1 (+10 V) through **R62 330** to the base of **Q26** 2N3415,
pin 4 (+15 V raw) through **R63 15** to its collector; its emitter is the +9.3 V rail. No
capacitor is drawn. So +9.3 V = +10 V - V_BE(Q26) - I_B · 330 Ω: 9.27 V in `contour.cir`'s
model. The attack's "10 milliampere charging spikes" (SM text) are up to about 89 mA at ATTACK 0
(R7 100 Ω is all that limits them), which pull it to 9.02 V for a millisecond (contour.md §2). SM text: "Since the timing
capacitors can generate 10 milliampere charging spikes, the decoupling circuit keeps these spikes
off the regulated +10V."

The oscillator board makes its own -5 V reference from -10 V (the oscillator transcription).

## 4. The voltages each board sees (FP, Figure 9-17)

| Lug | Rail | Goes to |
|---|---|---|
| 1B | +10 V | CO1A-1 (board 1), CO2A-1, CO2B-1 (board 2), CO4-1 (board 4) |
| 1A | +10 V | R19-3 (panel pot), SO2-1 (REGULATED DC POWER OUT), SO4-4 (keyboard: its +10 V bar), SO5-4 (left-hand controller: the PITCH wheel) |
| 2B | ground | CO1A-2, CO2A-2, CO4-2 |
| 2A | ground | J7-3 (PHONES), SO2-2, SO4-3 (keyboard string's foot), SO5-5 |
| 3A | -10 V | CO1A-3, CO2A-3, CO2B-3, CO4-3 |
| 3B | -10 V | SO2-3, R11-1 (panel pot) |
| 4 | + raw ("+15") | CO4-15, CO2B-4, B1-1 |
| 5 | centre tap (dirty ground) | CO2B-5, CO4-20 |
| D, E, F | from board 3 pins 11 (+10), 10 (GND), 17 (-10) | (the lugs above) |
| C | centre tap | board 3 pin 9 (GND) |
| A, B | raw ± | board 3 pins 22, 21 through F1, F2 |

Board 1 also takes the three sense lines from board 3 (the regulators' feedback points).

## 5. Headphone amplifier (board 3, Circuit No. 11)

From the panel's headphone VOLUME pot (R21 5k on the panel, its wiper to pin 7) through **C19
2.5 µF** (PL 2.2) to **Q16** TIS93, an emitter follower biased by **R50 6.2k** from -10 V and **R53
24k** to ground (base about -7.9 V), its collector on -UNREG (pin 21, "-20V"). Its emitter feeds
**R36 390** to the base of **Q11** TIS93. **R49 1.2k** from ground and **CR1**, **CR2** 1N458A in
series (anodes toward R49) carry Q16's emitter current, so their R49 end sits 1.2 V above Q16's
emitter; it feeds **R35 390** to the base of **Q10** TIS92 (the class-AB bias). Q11 (emitter at
the output through **R33 4.7**, collector through a 10 Ω to -UNREG) pulls down; Q10 (emitter at
the output through **R32 4.7**, collector through **R40 10** to ground, **C15 220 pF** base to
collector) pulls up: complementary followers between ground and -20 V, idling near -7 V. **C21
400 µF** (PL 470) to pin 8 and the PHONES jack, **R56 390** to ground there. The drawing names
Q11's collector resistor **R44 10**, which is also the regulator's R44 511; PL's 10 Ω parts are R40, R41, R45, R66, and the assembly drawing shows R41
next to Q11 and CR2: it is **R41**. RAM 1447 has the same circuit (R1101-R1110, C1101-C1104) with
-15 V for the -UNREG rail and one more part, **C1102 220 pF** from Q1101's base to -15 V.

## 6. Disagreements

**SM drawing against PL (Table 7-7):**

| Part | SM | PL |
|---|---|---|
| R39 | 590 1 % | 511 1 % (with R44) |
| R34 | 332 1 % | 301 1 % |
| C24, C26 | 80 µF 25 V | 100 µF 25 V |
| C21 | 400 µF | 470 µF 50 V |
| C19 (and C1, C4, C8, C20) | 2.5 µF | 2.2 µF |
| "R44 10" (headphone) | R44 | R41 (§5) |
| CR1, CR2 | 1N458A | 1N458 |

PL's R39 / R34 pair is the one that brings +10.000 V to the middle of R21 with a 6.2 V zener
(§2); the drawing's (also RAM's) needs a high zener.

**SM against RAM 1435 (rev A, 1971):** RAM draws the rectifier on the same sheet: D-1001-D-1004 CL-1,
C-1001, C-1002 500 µF 50 V (board 5: 1000 µF 35 V each plus C4 470 µF 50 V across both), F-1001
1/2 A, F-1002 1/4 A, F-1003 1/4 A slow-blow, rails marked +15 / -15. Its C-1004 (Q1005's base, =
C13) is 0.1 µF where SM has 0.01 µF; it has no C29 and no C30 (the SM's 47 pF base-to-base
capacitors); it has **R-1027 10 Ω** between GND SENSE and GND where the SM has a wire. Other parts
map one to one (Q-1001 = Q1, Q-1002 = Q2, Q-1003 = Q5, Q-1004/1005 = Q9/Q8, Q-1006 = Q20, Q-1007 =
Q19, Q-1008/1009 = Q13/Q14; R-1001 10k = R2, R-1003 820 = R4, R-1004/1005 12k = R5/R14, R-1006 820
= R10, R-1007 33 = R18, R-1008 820 = R20, R-1009 511 1 % = R44, R-1010 300 = R27, R-1011 560 = R31,
R-1012 332 1 % = R34, R-1013 25 WW = R21, R-1014 590 1 % = R39, R-1015 820 = R63, R-1016 820 = R61,
R-1017 33 = R55, R-1019 909 1 % = R65, R-1020 10 WW = R58, R-1021 909 1 % = R52, R-1022 820 = R48,
R-1023 300 = R51, R-1024 910 = R43, R-1025 10 = R45, R-1026 10 = R66, C-1003 100 pF = C6, C-1005,
C-1008 80/25 = C24, C26, C-1006 100 pF = C23, C-1007 0.1 = C27).

**FSM 1973 modification** (board 3): "To reduce oscillator bleed through and cross modulation,
replace 10 ohm resistor next to the +10 V ADJ trimpot with a straight wire." Of the 10 Ω parts
only RAM's R-1027 (GND SENSE to GND) would carry the boards' return currents into the references,
and the SM drawing has a wire in its place: the modification is probably that one, already made on
the boards the SM draws. If it were R45 (+10 V SENSE to the output) the regulator would sense at
board 3 whenever the sense line's resistance matters.

## 7. Why no netlist

The regulators are calibrated to ±10.000 V at board 1 and have loop gains in the hundreds; their
output impedance is milliohms at audio frequencies (C24, C26 80 µF) and the boards draw nearly
constant currents (the oscillators, the filter's and VCAs' standing currents). The rails are
ideal sources in every board's netlist. What a rail does that could matter, none of it drawn or
measured: the cross-modulation the FSM mentions (oscillator currents through shared ground and
sense wiring, harness resistance not on any drawing); +9.3 V's sag for the contour's attack spikes
(a few tens of mV, through Q26's emitter resistance; the contour netlist can take R62 / Q26 if it
needs to); ripple on the raw rail (of the order of a volt peak to peak), which only the raw "+15"
users see (board 2's Q26 collector, board 4's external-input amplifier and lamp driver, the
headphone amplifier's -20 V).

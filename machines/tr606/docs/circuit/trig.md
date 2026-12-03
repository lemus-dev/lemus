# TR-606 common TRIG and ACCENT (trig.cir)

How the CPU's trigger pulse becomes the voice board's TRIG line, and how the accent sets its height.
Service notes S1 p.4 (CPU board), right side, grid K-U 25-37. Netlist: `core/netlists/trig.cir`.

Conventions are those of hats.md, with two differences:

- Brackets are pixels of the 300 dpi `sn-p-4.png`. Page 4's column 1 sits at x ≈ 375, so
  col = round((x − 375)/117) + 1, row = round((y − 258)/146.6).
- There is no stock crop of p.4.

Both scans were checked: S1's 600 dpi page 4, and the second scan `tr606-roland-archive-item.pdf`
p.5 (synthfool's GIF 5).

## 1. Result

- **TRIG is the emitter of Q11.** Q11 is an emitter follower on +15H whose base is driven from PI2
  through D6, and by the accent driver Q9 through AC LEVEL.
- **Polarity, level, width.** TRIG is a positive pulse as long as PI2's: about 1.15 ms per step. It
  idles at 0 V.
- **Plain height:** 4.76 V. **Accented height:** 4.83 V (AC LEVEL min) to 14.3 V (AC LEVEL max).
  All SIM.
- **No accent line.** There is no separate accent line to the voice board. p.4's right edge carries
  BD, SD, LT, HT, CY, TRIG, OH and CH only, and the accent is TRIG's height.
- **IC6 and Q412** (named in research.md §5 as the trigger path) are RAM control, not trigger
  parts (§4).

## 2. Interface

| Netlist node | What | Level |
|---|---|---|
| `pulse` (input) | PI2, IC4 pin 32 (p4 O-25). Pin numbers from the drawing: PI0 30, PI1 31, PI2 32 | 0/+B. About 1.15 ms high at each step (§5) |
| `dataac` (input) | PF3, IC4 pin 19: the AC instrument bit. The "AC" pointer (p4 P-26 [3306,2465]) hangs on the line that has a dot on PF3 (p4 G-26 [3307,1147]) | 0/+B, held through the pulse |
| `trig` (output) | Q11's emitter, the TRIG box (p4 N-37 [4565,2235]) | §1 |
| `accent` (control) | VR2 10kB, AC LEVEL (p4 S-34) | Rheostat: 1 = 0 Ω = most accent (assumed clockwise) |

Debug outputs: `s` (Q11's base), `n` (the AND node, Q10's base).

**Rails.**

- +B is +6V through Q13, a saturated PNP (p4 Q-22 [2822,2622]: emitter on +6V, R23 10k base to
  ground, C6 100/6.3 on the collector). It supplies the CPU (IC4 pins 20, 21: "+B", p4 B-25) and so
  the port lines. Modelled as 6 V.
- +15H is R54 and C15 from +15V (mix.md §6). Modelled as 15 V.

## 3. Parts

| Part | Value | Nodes | Grid [px] | Notes |
|---|---|---|---|---|
| D6 | 1S2473 | pulse → s | p4 P-28 [3590,2507] | Anode at PI2's corner (dot at [3409,2507]); its line runs right along row P to column 33 [4069], then down to Q11's base line |
| R43 | 4.7k | s – 0 | p4 T-34 [4262,3110] | |
| R41 | 47k | b – n | p4 P-28 [3524,2440] | From +B. **Its line crosses D6's at [3524,2507] with no dot** (S1 600 dpi, both scans). Joined, every step would be accented and D12 would short PI2 to AC |
| D7 | 1S2473 | n → pulse | p4 Q-27 [3457,2547] | Cathode on PI2 |
| D12 | 1S2473 | n → dataac | p4 Q-27 [3457,2587] | Cathode on the AC line |
| R42 | 33k | n – 0 | p4 U-32 [3991,3150] | N runs right along row Q and down column 32 [3991] to Q10's base |
| Q10 | 2SC945 | c q10c, b n, e 0 | p4 T-33 [4107,3090] | |
| R40 | 22k | q10c – q9b | p4 S-33 [4147,2950] | |
| R39 | 4.7k | b15h – q9b | p4 S-33 [4147,2830] | |
| Q9 | 2SA733 | c q9c, b q9b, e b15h | p4 S-34 [4220,2895] | PNP, emitter on +15H |
| VR2 | 10kB | q9c – (wiper) – s | p4 S-34 [4262,2970] | **Wiper tied to its lower end**, the end on Q11's base: a rheostat between Q9's collector and Q11's base |
| R53 | 100 | b15h – q11c | p4 S-35 [4380,2835] | |
| C14 | 47/16 | q11c – 0 | p4 S-36 [4415,2930] | |
| Q11 | 2SC945 | c q11c, b s, e trig | p4 T-35 [4342,3012] | The emitter goes right to column 36 [4457], up to row R, left to column 35 [4340], up to row O and right to the TRIG box |
| R44 | 4.7k | trig – 0 | p4 U-35 [4380,3182] | |

**How it works:**

- **Plain.** PI2 high pulls s up through D6 into R43: s = +B − V_D. Q11 follows:
  TRIG = +B − V_D − V_BE. SIM: s 5.41 V, TRIG 4.76 V, with +B 6 V and an ideal port.
- **The AND.** R41, D7 and D12 form a diode AND. N rises (Q10's base current through R41) only
  while both PI2 and PF3 are high. Otherwise N sits one diode above the low input: SIM 0.48 V. That
  is under Q10's turn-on, because the 1S2473 drops less at 100 µA than the 2SC945's junction. It is a
  small margin.
- **Accent.** When both are high, Q10 saturates (base ≈ 94 µA) and pulls Q9's base down through
  R40. Q9 saturates and drives s from +15H through VR2 into R43: s ≈ 15 · 4.7k/(4.7k + R_VR2).
  D6 stops conducting once s passes the plain level.
- COMPUTED: VR2 = 10k gives 4.8 V, under the plain 5.4 V. So at AC MIN an accented step is barely
  louder than a plain one. That is the specifications' 2 Vp-p at ACcent MIN against 6 Vp-p at MAX,
  a ratio of 3 (S1 p.1). SIM ratio: 14.30/4.76 = 3.0.

## 4. Parts named in the brief that are not in the trigger path

- **IC6, HD14011BP** (p4 N-31..N-33), with R70 15k (p4 O-32). Gate 1-2-3 takes two of the PE
  lines. Its output, through the inverter 12/13→11, feeds gate 9-8→10; pins 5-6→4 is the other
  output. PI1 (pin 31) goes to pins 6 and 8, with R70 to ground. Outputs 10 and 4 go up to the two
  RAMs' CE pins. So IC6 is the RAMs' chip-enable decoder (Machine::ramAddress implements it).
- **IC6's supply on the drawing is the BU line**, the battery back-up rail: the BU pointer and C27
  100/6.3 at p4 N-35 [4345,2195] are on the line that the gates' supply leads join. It is not +B.
  This makes sense, since the chip enables must stay off while the CPU is unpowered.
- **Q412** (switch board, p4 M-28 [3560,2035]), with R411 39k (base, from connector i/I) and R424
  10k (base to ground), emitter to ground. PI0 (pin 30) reaches it through connector i/I. Its
  collector goes out on connector 11/20 and up to both RAMs' WE pins. So Q412 inverts PI0 into the
  RAMs' /WE. There is no capacitor at Q412 on the drawing.
- **R49, R50, R81, R82 47k ×4** (p4 L-31..32) are pull-downs on PD0-PD3, the RAMs' address lines
  (IC4 pins 8-11). They are not on the instrument lines.

**The instrument lines.**

- They are the CPU's port pins with nothing in between: no gate, no series resistor on p.4.
- PF0 (pin 16) runs right to the LT box (p4 H-37). PE3 (pin 15) runs to the HT box (p4 J-37).
- PE2 (pin 14) drops at column 36 [4457] to the CY box. PE1 (pin 13) drops at [4420] to the OH box.
  PE0 (pin 12) drops at [4379] to the CH box.
- PF1 and PF2 go up to SD and BD at column 35/36.
- The same lines are the RAMs' address pins (PF0-PF3, PE0, and PE2 or Q12's output).
- On p.5 each line enters its voice's gate through 22k with 10k to ground (e.g. R88/R128 for OH).
  The voice's NPN turns on above about 2.1 V.

## 5. Timing (from the firmware)

Measured by running the ROM (`private/roms/tr606/d650c-128.ic4`) on the CPU-board model
(`tools/tr606seq` and a scratch port tracer, 1 µs resolution, 120 BPM at 24 clocks a quarter note).
The coordinator's runs give the same pulse.

- **PI2:** high 1.153-1.161 ms at each step. Steps 61.2/63.0 ms apart at 120 BPM: a 16th, quantised
  by the interrupt clock.
- **Data:**
  - About 0.7 ms before the pulse, the firmware reads the RAM: PI1 pulses with PE = 8, 0, 4.
  - It then sets the step's data on PE/PF 0.39-0.65 ms before PI2 rises and holds it through the
    pulse.
  - 0.16 ms after PI2 falls, PE returns to its idle value.
- **Between steps** (in this run, with no pattern data written):
  - PE idles at c, so PE2 (CY) and PE3 (HT) are high and PE0/PE1 low; PF is 0.
  - About 40 ms into each step the firmware reads the RAM again: PF = e/f (SD, BD, AC lines high)
    for ≈0.2 ms with PI1 pulses.
  - TRIG is 0 V the whole time, so these levels trigger nothing: every gate takes its emitter
    current from TRIG.
- **Edges:** CMOS port edges (the uPD650C data sheet gives ≤0.3 µs for its clock; the ports are
  of the same order). The netlist has no edge shaping.
- **Port drive:** the uPD650C data sheet (`private/tr808/docs/datasheets/nec-upd650c.txt`) gives
  VOH ≥ Vcc − 0.5 V at −1 mA and VOL ≤ 0.4 V at 1.2 mA. PI2 sources about 1.15 mA into D6/R43, so
  the plain TRIG may be up to ≈0.5 V lower than the ideal source's 4.76 V. The netlist takes the
  port as ideal.

## 6. TRIG levels (SIM, trig.cir, +B 6 V, +15H 15 V)

| AC LEVEL (`accent`) | Plain step | Accented step |
|---|---|---|
| 0 (VR2 10k) | 4.758 V | 4.833 V |
| 0.25 | 4.758 V | 5.112 V |
| 0.5 | 4.758 V | 6.591 V |
| 0.75 | 4.758 V | 9.102 V |
| 1 (VR2 0 Ω) | 4.758 V | 14.297 V |

Idle (PI2 low): 0.0000 V. At the operating points:

- PI2 low: N = 0.450 V, Q10 off, Q9's base at 15 V, Q11's collector 15 V.
- Both high at AC max: N 0.659 V, Q10's collector 0.023 V, Q9's base 14.3 V, s 14.98 V, Q11's
  collector 14.7 V.

COMPUTED: an accented TRIG ≈ 15 · 4.7/(4.7 + 10·(1 − accent)) − 0.68 V, when that is above the
plain level.

**ngspice** (`compare_circuit.py`, 96 kHz, a plain and an accented pulse) agrees exactly:

| accent | trig | s | n |
|---|---|---|---|
| 0.5 | max 35 µV, RMS 13 µV | max 18 µV | max 19 µV |
| 1 | max 37 µV, RMS 14 µV | max 17 µV | max 19 µV |

## 7. Loads on TRIG (not in the netlist)

The board treats TRIG as an ideal source. Q11 is stiff: R53 100 Ω with C14 47 µF on its collector,
about 1-15 Ω out. The loads it carries:

- Each playing voice's gate. Its PNP's emitter current includes C45's charging peak of ≈18 mA for
  the open hat (hats.md §2).
- R92 33k with R93 10k into Q20's base (p5 B-3..C-4). **Q20 looks like the TRIG OUT's trigger
  inverter, not a BD accent stage** (research.md §6 calls it the latter):
  - R122 6.8k from Q20's collector node (R94 47k to ground) runs along the top of p.5 to IC11's
    pins 5 and 7, with R123 47k to +15C.
  - So it is the reference the AN6912 compares the LT and HT lines against.
  - This is outside this block; the BD and TRIG OUT readings should confirm it.

## 8. Open questions

1. VR2's direction: the drawing doesn't say which end is clockwise. The netlist assumes clockwise =
   less resistance = more accent, which the panel's AC LEVEL implies.
2. +B's exact value (Q42's +6V less Q13's saturation, ≈5.9-6.1 V) and the port's drop set the plain
   TRIG within about ±0.5 V.
3. The data lines' idle state (PE = c between steps in my run) differs from "idle low" for CY and
   HT. It doesn't matter with TRIG at 0 V, but a board model that triggers on data edges must not
   use it.

# Research: Alesis 3630

Target: the Alesis 3630 Compressor (1991), main PCB revision C as drawn in Service Manual 1.00
(12/11/02: sheets MSTRSKE and SLVSKE rev D "beta changes" 3-26-91, PWRSKE rev C 1-25-91), with the
factory changes 6.11-6.13 of its section 6. Two THAT 2150A VCAs, two THAT 2252 rms detectors, LF347
op-amps, LM339 comparators, a 9 V AC adapter. No CPU, no firmware, no custom chips: a circuit model.
Files: sources.md. The circuit part by part: circuit.md.

An earlier model of this unit (2026-10-04, outside this repo) is the starting point: its stage
equations and measurements are carried over here and checked again below.

## Reference data

- **The service manual's QC procedure** (section 4.00, pages 5-8): every check is an LED reading at a
  stated input level and knob position (4.10 distortion trims, the I/O and GR ladders, the knee test,
  the gate, stereo mode). These are the service checks (`tools/service/check.py`).
- **The reference manual's specifications** (section 1.10, page 14): dynamic range > 118 dB(A); S/N
  > 100 dB(A); headroom +18 dBu; response 10 Hz-30 kHz 0/-0.5 dB; crosstalk < -85 dB at 10 kHz;
  threshold -40 to +20 dBu; ratio 1:1 to inf:1, hard or soft knee; peak attack 0.1-200 ms; peak
  release 50 ms-3 s; RMS attack and release program dependent; gate threshold continuously open to
  -10 dBu; gate rate 20 ms-2 s; output 470 ohm, side chain 2 kohm; output gain -20 to +20 dB;
  distortion < 0.05 % at +4 dBu, 20 Hz-20 kHz, A-weighted, 6 dB of compression; GR display -1 to -30
  dB, I/O display -30 to +6 dB.
- **Data sheets:** THAT 2150 series (gain constant 6.1 mV/dB, idle current 20 uA, noise -96 dBV at
  0 dB and -86 dBV at +15 dB into 20k), THAT 2252 (6.1 mV/dB, Iin0 = sqrt(IBIAS IT)/2.9, tau =
  0.026 CT/IT, crest factor and frequency limits), LM339 (sink 16 mA typ at 1.5 V, response 1.3 us),
  LF347 (swing +-13.5 V into 10k, 13 V/us, 3 MHz).
- **Recordings of real units:** none with known settings and a known input level. Found so far, all
  on YouTube (listed on Equipboard's 3630 page), not yet checked: AudioPilz "Bad Gear - Alesis 3630",
  AudioPilz "Modded Alesis 3630 - Before/After & Shootout Results", Zed Marty "Alesis 3630
  Compressor: Drums, Guitars, Vocals & Full Mix". GroupDIY's "Alesis 3630 measurement.pdf" (RMAA:
  response, noise, THD, crosstalk) sits behind the forum's free login. No published dynamic
  measurement (attack, release, static curve) of a real unit was found (Sound On Sound 8/1991, Tape
  Op, KVR, Gearspace via the Wayback Machine, GroupDIY: searched 2026-10-04 and again 2026-12-03).
- **What that means:** for this analog unit the target is "inside the spread of real units"; with no
  measured unit, accuracy rests on the schematic, the data sheets, ngspice of the schematic, and the
  manual's checks. A video with the knobs on camera and a bypassed pass gives per-hit gain-reduction
  envelopes to compare against (phase 5 and the accuracy rounds).

## Blocks

### Power supply and POWER (sheet 3)

- 9 V AC adapter (P3), C1 RF cap, S1 POWER, two half-wave doublers (C3/D3/D4/C4 positive, C2/D1/D2/C5
  negative, 1000 uF each), 7815/7915, C6/C7 4.7 uF and bypass caps. ECO 6.24 (C2 100 -> 220 uF) is
  the NanoCompressor's.
- **Recommendation:** rails at +-15 V when on. POWER: off drops the rails to zero (the regulators'
  input caps discharge into the circuit in tens of ms), on brings them up through the doublers' RC
  (each 1000 uF charged through the adapter's resistance) and the regulators' dropout; every
  coupling cap starts from the operating point the rails give. Hum: the regulators reject the 50/60
  Hz ripple and every audio stage has a ground reference; the earlier model left it out. An accuracy
  item if a recording shows it.

### Input stage (U2 8,9,10)

- J2 -> C12 150 pF to ground, R12 100k to ground (input impedance), R14 1k into U2 pin 10; R15 6.2k
  feedback, S2 (-10) adds R13 2.2k to ground: gain 1 at +4, 1 + 6.2/2.2 = 3.82 (+11.6 dB) at -10.
  The output pad R41 6.2k / R42 2.2k after U2 pin 14 undoes it (-11.6 dB). So -10 raises the level
  inside by 11.6 dB: the threshold and meter calibrations move with it, as -10 dBV is 11.8 dB under
  +4 dBu.
- U2 pin 8 feeds the side-chain send (R11 2k to the jack's ring), the monitor (T7) and the VCA. The
  side-chain return (tip) is normalled to the send; a plug in it feeds the detectors (2252 through
  C11/R8, gate through C24/R39) from outside.
- **Recommendation:** a unity (or x3.82) stage with the LF347's swing (+-13.5 V at 10k) as a soft
  clip; C12 against the source's impedance is a pole far above 30 kHz (the source is ideal here).

### VCA (U3 THAT 2150A) and output stage (U2 12,13,14)

- C16 10 uF and R23 20k into pin 1 (virtual ground); U2 converts the output current with R22 22k
  (C15 56 pF across: a 129 kHz pole): +0.83 dB at 0 V control. R25 5.1k and R29 100 / C18 1500 pF on
  the ground and V- pins; C17 1 uF on V+.
- Control: EC+ (pin 2) on the summing node with R79 33 ohm to ground; EC- (pin 3) R209 33 ohm to
  ground; SYM (pin 4) through R28 47 ohm to the EC+ node, and R24 50k (symmetry trim) through R27/R208
  150k into SYM and EC-. Gain rises 1 dB per 6.1 mV at EC+ (data sheet).
- The data sheet asks for a low-impedance drive at EC+/EC-: "even 100 ohms" spoils the distortion.
  Here the node is about 29 ohm (R79 with the summing resistors) and SYM sees 47 ohm more: the core's
  base currents follow the signal and modulate each half's gain, mostly even-order distortion rising
  with level. This is the unit's character, not a fault.
- **Recommendation:** the class-AB Blackmer core as the earlier model has it: each half's current
  antilogged by its own control voltage, the base currents (beta 300 NPN, 100 PNP) through the port
  resistances, an ohmic emitter resistance fitted to the data sheet's THD at +-15 dB, the symmetry
  trimmed as section 4.10 does (1 kHz, +4 dBu, minimum THD), noise from the data sheet split into a
  fixed and a gain-proportional part (always on). Output: R26 470 ohm series (the load is the DAW's
  input: unloaded), S2's pad at -10.

### Detector (U1 THAT 2252)

- C11 22 uF + R8 10k into pin 1 (current input). RT R10 1M from pin 6 to V-, IBIAS R3 560k from pin 2
  to ground (the schematic; pin 2 sits at V- + 2.1 V per the data sheet: 23 uA).
  CT by S4: PEAK C42 0.1 uF, RMS C43 22 uF. R4 22M (Rf) from pin 1 to pin 7 as the data sheet's
  application. R7 50k (with R6 22k, R9 47k, R5 20 ohm, C8 1 uF) trims the rectifier's symmetry
  (section 4.10: 100 Hz, PEAK, 7 GR LEDs, minimum THD).
- **Schematic error:** master C43 is printed 0.22 uF; the parts list (22 uF electrolytic, with C11,
  C29, C55) and the slave sheet's C55 say 22 uF. 22 uF is used.
- Time constants (tau = 0.026 CT / IT, IT = (V6 - V-) / R10): with pin 6 about two Vbe over ground
  (the data sheet's equivalent circuit), IT = 16.4 uA, so RMS 35 ms and PEAK 0.16 ms. The log-domain
  filter attacks faster than it releases on large steps only as far as its charging transistor can
  supply the current: limited (the data sheet's "Time Constants" section). Output 6.1 mV/dB, 0 V at
  Iin0 = sqrt(IBIAS IT)/2.9 = 6.9 uA (-21 dBu at the input through R8).
- **Recommendation:** the behavioural detector of the earlier model (mean square through a one-pole
  log-domain filter, the charge current capped), with the data sheet's frequency limits checked in
  the accuracy rounds. **Open:** pin 6's voltage (sets IT within about 10 %), and the charge limit.

### Threshold, knee and ratio (U2 5,6,7 and 1,2,3; D8; R119; R120)

- U2 pin 6 sums the 2252 output (R17 3k) and the THRESH wiper (R18 100k; R1 6.8k - R119 10k B - R74
  6.2k across the rails), R16 20k feedback with C10 56 pF: -6.67 x the detector, so -40.7 mV per dB
  at pin 7, offset by the knob.
- D8 runs from node A (anode) to pin 7 (cathode), outside the feedback loop: node A follows pin 7 a
  diode drop up once pin 7 goes negative. The "hard" knee is a diode's knee, a few dB wide. SOFT (S5)
  puts R83 1k across D8: reduction starts about 10 dB lower, at half the slope.
- RATIO: R120 1k B from node A to ground, R213 470 ohm across its upper section, wiper into U2 pin 3
  (gain 1 + R20/R21 = 3.2). Fully clockwise is slightly past inf:1 once D8 is fully on.
- **Recommendation:** pin 7 algebraic (the op-amp's loop is fast against the signal), D8 solved
  exactly against node A's load (Lambert W), the rails as limits.

### Envelope (U8, LM339 used linearly)

- The LM339 sections are open-collector comparators wired as followers: each pulls its node down
  hard (up to its sink current, 16 mA typ) and lets go through resistors.
- PEAK: R19 470 + R121 1M A (ATTACK) into C39 0.047 uF; U8 (1,6,7) sinks C40 0.47 uF to it; R78 30k
  + R122 2M A (RELEASE) let C40 go to 0 V. Attack 22 us-47 ms, release 14 ms-0.95 s as time constants.
- S4's second pole feeds U8 (2,4,5) from C40 (PEAK) or straight from U2 pin 1 (RMS: attack and
  release are the 2252's own, "program dependent").
- Both modes: U8 pin 2 (C71 0.047 uF, pulled up through R76 1.5k + R75 3k to a +0.22 V bias from
  R215 150 / R214 10k: the ECO 6.11 parts) -> R77 100k / C37 0.22 uF -> node N, which U8 (10,11,13)
  pulls down to the R76/R75 tap (2/3 of pin 2). So two thirds of any increase in reduction is
  instant and the last third and all of the release go through a 22 ms RC: in the path in PEAK mode
  too. U8 (8,9,14) follows N into C38 0.047 uF and R80 620 ohm to the EC+ node.
- **Recommendation:** each LM339 follower as a min() with its sink current as a slew limit and the
  pull-ups as RCs, as the earlier model. **Check against ngspice**, with a comparator model (finite
  gain, response time, sink limit): this is where the earlier model simplified most.

### EC+ node and OUTPUT

- The EC+ node (2150A pin 2) has R79 33 ohm to ground and no buffer: the compressor (R80 620), the
  OUTPUT pot (R81 3.3k from the R123 10k B wiper across the rails: about +-22 dB) and the gate (R30
  560) are current-summed into it. BYPASS (S10) grounds it, so OUTPUT does nothing in bypass. The
  GR LEDs read N (S10's other pole grounds their input in bypass).
- In DUAL, R205 4.7k joins the master's EC+ to the slave VCA's: about 0.7 % of one channel's control
  reaches the other. ECO 6.13 adds 1k from the slave VCA's EC+ (U7 pin 2) to ground.
- **Recommendation:** the node solved each sample from its currents, the C19 node integrated.

### Gate (U4, U9, Q1)

- C24 1 uF + R39 4.7k (a 34 Hz high-pass) into U4 (8,9,10), x21.3 (R37 100k). U9 (8,9,14) and (10,11,13)
  wired as a full-wave rectifier giving -|u4| on C44 0.1 uF, released through R90 + R91 (2 ms).
- U9 (1,6,7) compares it with the THRESH wiper (R124 10k A between R85 10k/R86 100 and R84 8.2k to
  V-), hysteresis through R88 18k from the output (R92 4.7k pull-up; "+10 V = OPEN" on the sheet).
- R93 4.7k and D9 charge C45 0.1 uF, R89 1M drains it towards V- (D10 clamps at -0.6 V): about 50 ms
  of hold. U9 (2,4,5) against 0 V drives Q1 (2N4403) through R31 4.7k: open, Q1 holds C20 1 uF at
  about 0 V through R33 270; closed, R125 1M A (RATE) and R95 10k / R87 30k ramp it towards -11.25 V
  (tau 7.5 ms-1 s). U4 (5,6,7) buffers C20; D5, R32 1k, C19 1 uF and R30 560 take it into EC+.
- **Recommendation:** as the earlier model (opens at -7.8 dBu fully clockwise against the printed
  -10 dBu; about 33 dB of depth), checked against ngspice.

### Stereo link (S6, slave sheet)

- STEREO joins the slave 2252's pin 6 to the master's (the master's S4 picks CT; both RTs on the
  node, so tau halves and the node holds the mean of the two channels' squares); joins the slave's
  gate rectifier outputs to the master's C44 (the gate sees the larger channel) and disconnects C57;
  ties the slave VCA's EC+ to the master's node (T5), so the master's controls drive both; the slave's
  GR LEDs read the master's (T4).
- **Recommendation:** as above; the earlier model has it.

### Metering

- **GR ladder:** twelve LM339s compare N with taps on R146-R134 (2k x6, 6.2k x3, 10k x3) from ground
  to a node fed by R135 20k from V- and R133 8.2k to ground (-3.98 V): taps -0.131 V (-1 dB) to
  -3.98 V (-30 dB). The LEDs are one series string from a current source (Q3/Q4, R147 100); each
  comparator shorts the string after its LED, so the LEDs lit are those whose tap N is under.
- **I/O ladder:** S9 picks the input (T7) or the output (T8); U18's two sections rectify it onto C66
  4.7 uF (-|x|, released through R168 + R167 20k: 94 ms), with R206 100k to ground. Taps on R151-R162
  between ground and a node fed by R164 47k from V- and R163 20k to ground (-3.48 V): 0 dB at
  -1.745 V, a +4 dBu sine's peak. -30 to +6 dB as printed.
- Gate LEDs: U4 pin 7 through R165/R166 2k to the bicolour LED (D21 5.1 V zener on the CLOSE side).
- **Recommendation:** each ladder from its own circuit (comparators against the taps, the rectifier
  with its sink limit), so the QC readings (20 Hz and 20 kHz read 2-3 yellow LEDs low) come from the
  meter, as on the unit.

### Noise

- 2150A: -96 dBV at 0 dB, -86 dBV at +15 dB (20k, 20 Hz-20 kHz). Spec S/N > 100 dB(A) re +4 dBu.
  The control path's noise (2252, LF347, LM339) into EC+ is about 3 uV rms at the node, 0.0005 dB of
  gain jitter: left out.
- **Recommendation:** VCA noise always on (no switch, RULES.md).

## Sample rate

The VCA's distortion is low, but its gain moves at up to the attack's rate (22 us), op-amps clip
at +-13.5 V, and the 2252's rectifier is a full-wave one: harmonics above 20 kHz. **Recommendation:**
run the whole model at twice the host rate (88.2/96 kHz) through the half-band oversampler other
machines use, and measure the aliasing against an 8x render in the first accuracy round.

## Constants

`core/circuit.h` holds every part value with its designator (master sheet; the slave's match),
marked where a value is not on the schematic: the 2252's IBIAS and pin 6 voltage (data sheet
equivalent circuit), its charge limit (estimated), the comparator's high level (+10 V, the sheet's
note), the 1N4148's saturation current and emission coefficient (data sheet curve).

## Open questions

1. The 2252's pin 6 voltage and charge-current limit: they set the RMS mode's time constant (within
   about 10 %) and how fast a large step is caught in PEAK mode.
2. Spread: pots +-20 %, the 2150A's and 2252's 6.1 mV/dB +-1.6 %, the trims. A real unit's static
   curve or attack would place this model; none is published.
3. The gate opens at -7.8 dBu fully clockwise against the printed -10 dBu: a model gap or the unit?
4. The minimum attack reads 0.3 ms to 63 % against the printed 0.1 ms, and the minimum release 39 ms
   against 50 ms: the R77/C37 stage slows the 90 % points. A recording would settle it.
5. Whether any later production (made in China, as the rear photo's unit) changed parts.

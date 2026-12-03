# TR-606 open and closed hi-hat (hats.cir)

The OPEN HIHAT and CLS'D HIHAT circuits of the voice board, from the service notes (S1) p.5,
grid O-U 20-31, and the tempo-clock diode D1 on p.4. Netlist: `core/netlists/hats.cir`.

Conventions:

- **Grid references.** "p5 Q-20" is page 5, row Q, column 20. Coordinates in brackets are pixels of
  the 300 dpi page renders (`private/tr606/docs/schematic/sn-p-N.png`).
- **Crops.** The crop named is `private/tr606/docs/schematic/crops/hats.png`, which covers sn-p-5
  x 2300-4700, y 2300-3350, unless another is named. Page 4 has no stock crop.
- **Two scans.** Every value was read on S1's 600 dpi page (`tr606-service-notes.pdf`, page 5) and
  checked on the second scan (`tr606-roland-archive-item.pdf` p.6, the same drawing as synthfool's
  GIF 6). They agree everywhere below unless a part says otherwise.
- **Kinds of number.** Read values come from the drawing. COMPUTED values are my arithmetic. SIM
  values come from `tr606circuitrun`. Op-amp parameters `{gbw29} {sat29} {sr29}` were set to
  0.6 MHz, 13.5 V and 0.5 V/us for the runs (the NJM2904 data sheet, `private/tr606/docs/
  datasheets/NJM2904.pdf`, gives 0.6 MHz unity-gain bandwidth and 0.5 V/us typical at ±15 V).

## 1. Interface

| Netlist node | What it is | Level |
|---|---|---|
| `trig` (input) | The common TRIG line, p5 left edge "TRIG" (p5 N-3). It runs up the bus at p5 column 5 and across at row P, above the cymbal, to the hats. It feeds Q27's and Q22's emitters through the dot at p5 P-20 [2505,2465] | p.4 Q11's emitter (trig.md): 0 V idle; a ~1.15 ms positive pulse at each step, 4.76 V plain and up to 14.3 V accented (SIM, trig.cir) |
| `dataoh`, `datach` (inputs) | The OH and CH instrument lines, p5 Q-20 "OH" and U-20 "CH" | CPU ports PE1 and PE0 at +B (0/≈6 V), set ≈0.4-0.65 ms before TRIG rises (trig.md) |
| `hi` (input) | IC15A pin 1, the high band of the metal source (§5) | 7.5 V bias plus the band-passed signal |
| `tclk` (input) | IC1 pin 10 on p.4, the tempo oscillator's HD14584B output (§4) | 0 V, with a ≈2.2 µs pulse to +5 V every 60/(48·BPM) s |
| `out` (output) | VR7's wiper | It drives R149 22k into the mix bus. R149 is in the netlist as the load to ground (the bus is a virtual ground at audio; mix.md §3 gives the limits) |
| `level` (control) | VR7 50kB O,C HIHAT LEVEL (p5 P-30) | B = linear |

There is no accent input. The accent is TRIG's height. Debug outputs: `env` (C45), `ch` (C42),
`t` (C41), `v`, `w` (the diodes' anodes), `c37` (Q37's collector), `o12` (IC12A pin 1).

## 2. Open-hat trigger and envelope (p5 O-P 20-26)

| Part | Value | Nodes (netlist) | Grid [px] | Notes |
|---|---|---|---|---|
| R88 | 22k | dataoh – q26b | p5 Q-20 [2560,2615] | |
| R128 | 10k | q26b – 0 | p5 R-21 [2620,2680] | |
| Q26 | 2SC945 | c q26c, b q26b, e 0 | p5 Q-21 [2657,2625] | Arrow on the grounded emitter |
| R129 | 10k | q27b – q26c | p5 P-22 [2700,2520] | |
| R130 | 4.7k | trig – q27b | p5 P-21 [2697,2445] | |
| Q27 | 2SA733 | c q27c, b q27b, e trig | p5 P-22 [2735,2480] | PNP, emitter on TRIG |
| D30 | 1S2473 | q27c → d30k | p5 P-23 [2820,2520] | Anode at Q27's collector |
| R140 | 220 | d30k – e | p5 P-23 [2910,2520] | |
| C45 | 1/50 | e – 0 | p5 Q-24 [2965,2585] | "+" up |
| R167 | 1M | e – 0 | p5 Q-24 [3017,2565] | |
| R137 | 100k | e – k | p5 Q-25 [3070,2570] | |
| C46 | 0.47/50 | k – l | p5 Q-25 [3145,2605] | "+" on the k side |
| R136 | 100k | l – 0 | p5 R-26 [3202,2685] | |
| R168 | 33k | e – q36b | p5 P-25 [3150,2515] | |
| Q36 | 2SC945 | c b15e, b q36b, e q36e | p5 P-26 [3200,2520] | Emitter follower, collector on +15E |
| R169 | 33k | q36e – 0 | p5 Q-26 [3242,2605] | |
| R170 | 33k | q36e – v | p5 R-26 [3282,2677] | |

**Trigger.** OH data turns Q26 on (R88/R128). Q26 pulls Q27's base to ground through R129, and
Q27 saturates, passing TRIG to its collector. COMPUTED, plain TRIG of 4.76 V: base current
(4.76−0.65)/10k − 0.65/4.7k ≈ 0.27 mA, enough for the C45 charging peak (≈18 mA through R140)
at β 280.

**Charge.** C45 charges through D30 and R140, τ = 220 Ω · 1 µF = 0.22 ms. Within the 1.15 ms
pulse it reaches TRIG − V_CE(sat) − V_D: SIM 4.11 V plain, about 13.5 V with TRIG at 14.3 V.

**Decay.** R137 + R136 (200k) then charge C46 from C45. This is charge sharing, COMPUTED τ =
200k · (1·0.47/1.47) µF = 64 ms, so C45 falls to about 1/1.47 = 68 % in the first ~0.15 s. After
that R167 discharges C45 and C46 together: COMPUTED τ ≈ 1M · 1.47 µF = 1.5 s. SIM: 4.11 V at
11 ms, 2.84 V at 0.1 s, 2.26 V at 0.25 s, 1.83 V at 0.5 s.

**Follower.** Q36 follows C45 (R168 33k in its base). Its emitter feeds the VCA through R170 and
D33 (§4).

## 3. Closed-hat trigger and envelope (p5 S-U 20-26)

| Part | Value | Nodes | Grid [px] | Notes |
|---|---|---|---|---|
| R84 | 22k | datach – q21b | p5 U-20 [2565,3127] | |
| R85 | 10k | q21b – 0 | p5 U-21 [2620,3190] | |
| Q21 | 2SC945 | c q21c, b q21b, e 0 | p5 U-21 [2657,3127] | |
| R86 | 10k | q22b – q21c | p5 T-21 [2697,3032] | |
| R87 | 4.7k | trig – q22b | p5 S-21 [2697,2955] | The TRIG line comes down p5 column 20 [2505] from the dot at P-20 |
| Q22 | 2SA733 | c q22c, b q22b, e trig | p5 T-22 [2735,2990] | |
| R132 | 22k | q22c – 0 | p5 U-22 [2775,3190] | |
| R133 | 220 | q22c – d31a | p5 T-23 [2835,3087] | |
| D31 | 1S2473 | d31a → ch | p5 T-23 [2920,3089] | |
| C42 | 0.47/50 | ch – 0 | p5 U-24 [3007,3150] | "+" up |
| R135 | 330k | ch – q25b | p5 T-24 [3007,3035] | Runs up column 24 [3007] to row R, then right and up to Q25's base (§4) |
| R134 | 33k | ch – w | p5 T-25 [3065,3089] | |

**Charge.** C42 charges through R133 and D31, τ = 0.1 ms, to TRIG − 0.1 − 0.6 V. SIM: 4.20 V plain.

**Decay.** C42 discharges into R134 (towards the VCA's ≈1.1 V, §5) and R135 (Q25's base). COMPUTED
τ ≈ 0.47 µF · (33k ∥ 330k) = 14 ms.

## 4. ENVELOPE SHUT OFF and the choke (p5 O-R 23-25; p.4 A-H 2-9)

| Part | Value | Nodes | Grid [px] | Notes |
|---|---|---|---|---|
| (connector) | ⊠ "to p.4 4-D" | – | p5 O-23 [2852,2385] | The same symbol on p.4 sits after D1 (p4 D-5 [900,722]) |
| D1 | 1S2473 (all diodes, p5 N-36) | tq → tc | p4 D-5 [815,722] | Anode on IC1 pin 10's line (dot at [732,722]) |
| RIC1 | 455 Ω | tclk – tq | (none) | IC1's output resistance, from the MC14584B data sheet (Motorola, `private/tr808/docs/datasheets/motorola-mc14584b.txt`): IOH −0.88 mA typical at VOH 4.6 V, VDD 5 V, so 0.4 V/0.88 mA. Not a drawn part |
| R6 | 15k | tc – t | p5 P-23 [2852,2440] | |
| C41 | 0.056 | t – 0 | p5 R-23 [2895,2705] | Reads "0.056" on both scans |
| R138 | 22k | q27c – q23b | p5 Q-22 [2775,2560] | |
| R139 | 10k | q23b – 0 | p5 R-22 [2775,2685] | |
| Q23 | 2SC945 | c t, b q23b, e 0 | p5 Q-22 [2815,2625] | The collector joins R6's line at the dot [2852,2570], then goes right to R131 and C41 |
| R131 | 100k | t – q24b | p5 Q-24 [2955,2660] | |
| Q24 | 2SC945 | c k, b q24b, e 0 | p5 Q-24 [3005,2665] | Q24 and Q25 share the emitter node (ground) and the collector node k, drawn as a pair with the collectors joined at the top |
| Q25 | 2SC945 | c k, b q25b, e 0 | p5 Q-25 [3127,2665] | Its base line runs down column 25/26 [3165] to row R, then left to R135's top at column 24 |

**Q23 resets C41.** At every OH trigger, Q27's collector turns Q23 on through R138/R139 (COMPUTED:
on once Q27's collector passes 0.65 · 32/10 ≈ 2.1 V). Q23 empties C41.

**The tempo clock charges C41.** IC1 pin 10 pulses high once per tempo-oscillator period. Each
pulse pushes a little charge through D1, R6 and the output resistance into C41. COMPUTED, 2.2 µs at
4.95 V: ΔV ≈ (4.95 − 0.53 − V_t) · 2.2 µs / (15.46k · 0.056 µF) ≈ 11 mV per pulse at V_t = 0.
SIM: 10.3 mV. Between pulses nothing drains C41: pin 10 is low, so D1 is reverse biased; Q23 is
off; Q24's base draws almost nothing below 0.5 V. So C41 counts the tempo pulses.

**Q24 cuts the open hat.** Near 0.5 V, Q24 conducts (through R131) and pulls k down, and C45 empties
through R137 (COMPUTED τ = 0.1 s). That takes about 45-50 pulses. There are 48 pulses per quarter
note (below), so the open hat lasts roughly one quarter note, whatever the tempo: the TEMPO knob
sets the open hat's length, as Roland says (research.md §4). SIM, 120 BPM, plain, 2.2 µs pulses:
C41 at 0.47 V at 0.5 s; the hat −20 dB at about 0.62 s and gone by 0.70 s. Without the tempo
pulses the same hit lasts 1.44 s to −40 dB (§7).

**The choke.** A CH trigger charges C42, which turns Q25 on through R135 (COMPUTED, while C42 >
≈0.6 V, ≈40 ms). Q25 also pulls k down. SIM, OH at 10 ms, CH at 135 ms: C45 2.63 V → 1.36 V at
0.2 s; the open hat's output falls from 0.65 to 0.05 V p-p (−23 dB) by 0.3 s. The rest is cut by the
tempo counter. So the choke is a fast fade, not an instant cut. **Research.md §9 says "CH chokes OH
through D33": wrong.** D33 is the open hat's feed into the shared VCA; the choke is R135/Q25.

**Where `tclk` comes from (p.4 A-H 2-9).** IC1 (HD14584B, "14 PIN: +5V, 7 PIN: GND", p4 D-7) is
the tempo oscillator.

- C8 0.039 µF (p4 D-2) sits on gate 11→10's input. R12 47k, TM2 (220kB from lot 84, p4 A-3 note)
  and VR1 1MC (TEMPO, a rheostat) discharge it to ground (p4 B-4..B-6).
- When C8 falls to the gate's lower threshold, pin 10 goes high and gate 13→12's output goes low.
  D4 (p4 C-6) then discharges C10 0.001 µF. This pulls Q2's base low through R13 47k (p4 C-7).
- Q2 is a PNP (p4 C-8 [1245,490]) with its emitter on +5V and R22 47k from its base to IC1 pin 2.
  It recharges C8 from +5V within microseconds, past the upper threshold, and pin 10 goes low again.
- So pin 10 is a train of short positive pulses, not a square wave. Pin 10 also clocks IC2a (p4 F-5),
  a toggle (D tied to Q̄). TP-3 (p4 F-2 [537,932]) is IC2a's Q̄: a square wave at half the rate.
- The adjustment (S1 p.8) sets TP-3 to 8 ms a cycle at FAST, so IC1's period is 4 ms at FAST (and
  32.5 ms at SLOW, from the 65 ms check).
- The firmware takes 24 clocks a quarter note from TP-3 (Machine.h; S1's 312 BPM at 8 ms), so IC1
  gives 48 pulses a quarter note. Period 60/(48·BPM): 10.42 ms at 120 BPM.

**Pulse width: COMPUTED, a scratch time-step model of the recharge.**

- The model uses the MC14584B typical figures at 5 V: VT+ 2.7 V, VT− 2.1 V, 125 ns delay, 100 ns
  rise. Q2 is the models.cir 2SA733 (BF 280).
- It gives about 2.2 µs at pin 10, the time Q2 takes to lift C8 by the hysteresis. Q2 delivers about
  17 mA, set by the base current through R13.
- Across the data-sheet spread (thresholds 1.9/1.6 to 3.4/3.2 V, β 150-400) the width runs
  1.4-3.4 µs.
- The charge per pulse, and with it the open hat's length at a given tempo, scales with this width.
  It is the least certain figure in this block.
- **Board note:** a 2.2 µs pulse is a fraction of a sample at 96-192 kHz. The board has to deliver
  its charge (sub-steps at the edges, or an equal-charge pulse). circuitrun at 1 MHz still misses
  10 % of it (§8).
- Vdd: IC1 runs on "+5V TO 14584", Q46 on p.5 C-29. The pulse's top is VOH ≈ 4.95 V (data sheet,
  "1" level at no load).

## 5. Swing VCA Q37 and the metal source (p5 S-U 25-29)

| Part | Value | Nodes | Grid [px] | Notes |
|---|---|---|---|---|
| D33 | 1S2473 | v → c37 | p5 T-26 [3240,3000] | Anode line from R170/C67 down column 26 [3280] |
| D32 | 1S2473 | w → c37 | p5 T-26 [3175,3089] | |
| C43 | 0.0022 | c37 – 0 | p5 U-26 [3202,3150] | |
| Q37 | 2SC945 | c c37, b q37b, e q37e | p5 T-27 [3322,3110] | Emitter arrow down to R171 |
| R171 | 100 | q37e – 0 | p5 U-26 [3282,3185] | |
| R173 | 1M | b15e – q37b | p5 T-27 [3357,3050] | |
| C66 | 1/50 | hi – q37b | p5 U-27 [3397,3120] | "+" on IC15A's side |

**Which band feeds the hats.**

- IC15A pin 1 (p5 T-29) goes left along row T through C66 to Q37's base. The same line drops at
  column 27 and runs left under the CLS'D HIHAT label along p5 row V to the cymbal's lower VCA:
  it reaches C65 1/50 and Q38's base at p5 U-10.
- IC15B pin 7 (p5 R-29) goes to the "✱" pointer (p5 S-28). The other "✱" (p5 S-17) feeds the
  cymbal's upper VCA, C76 0.047 into Q39 (p5 S-11).
- So the hats take **IC15A, the high band**: C94/C95 0.0033 µF, R212 82k, R223 560, input R211 22k
  and C96 0.001. The cymbal takes both bands. The netlist input `hi` is IC15A's output with its
  7.5 V bias (R215/R209 100k/100k from +15D, p5 T-29).
- The metal netlist owns IC15. For the runs here, a scratch copy of IC15A was fed by six 5 V squares
  at the RC frequencies (f ≈ 2.07/RC from the MC14584B typical thresholds; R226 680k). It gives
  about ±0.13 V of band-passed edges around 7.5 V, so `hi` is small.

**How the VCA works.**

- Q37's base is biased by R173 1M from +15E: COMPUTED 14 µA. That could sink ≈4 mA, but the
  envelopes supply at most (V_env − 1.1)/33k ≈ 0.1 mA through R170/D33 or R134/D32. So Q37 sits
  saturated (collector ≈ 0.5 V, SIM 5 mV at rest).
- The band-passed signal on its base (through C66) starves it on its negative excursions. The
  collector, and the diode's anode, then rise towards the envelope.
- So the swing at v (OH) or w (CH) is the metal signal chopped. Its size follows the envelope: the
  current through the 33k.
- C43, C67 and C44 (2.2 nF each) behind 33k slow the rise: COMPUTED τ ≈ 33k · 4.4 nF = 145 µs, a
  7 kHz period.
- The swing is taken on the anodes, as on the 808 (808 hats.cir: D13 noh → q27c, output from noh
  through C66).
- C66 with R173 has a 1 s time constant. The B-E junction rectifies the drive, so the base's mean
  settles over seconds; the metal source runs all the time, so it is in steady state.

## 6. High-pass amplifier IC12A and LEVEL (p5 O-S 26-31)

| Part | Value | Nodes | Grid [px] | Notes |
|---|---|---|---|---|
| C67 | 0.0022 | v – h | p5 R-27 [3337,2725] | |
| C44 | 0.0022 | w – h | p5 R-27 [3337,2777] | Its left end runs down column 26 [3202] to row S, left to column 25 [3125] and down to the R134/D32 node (w) |
| R172 | 12k | h – 0 | p5 S-27 [3397,2850] | |
| C69 | 0.001 | h – m | p5 Q-27 [3397,2575] | |
| C70 | 0.001 | m – p12 | p5 P-28 [3430,2490] | |
| R175 | 39k | b15e – p12 | p5 P-28 [3460,2445] | Its top is the +15E arrow drawn under R177 (an arrow up, not a wiper) |
| R176 | 39k | p12 – 0 | p5 Q-28 [3465,2605] | |
| R174 | 18k | m – o12 | p5 Q-29 [3575,2540] | |
| IC12A | JRC2904 | +3 p12, −2 n12, out 1 o12 | p5 P-29 [3545,2465] | Supply +15E (IC12B's pin 8 is drawn on +15E, p5 S-14) |
| R179 | 39k | o12 – n12 | p5 O-29 [3565,2345] | |
| R177 | 39k | n12 – c66b | p5 O-28 [3455,2345] | |
| C66 (second) | 1/50 | c66b – 0 | p5 P-27 [3352,2385] | **Drawing error: a second "C66"** (the first is at Q37's base). Named C66B in the netlist |
| C74 | 1/50 | o12 – vr7 | p5 O-30 [3700,2347] | "+" on IC12A's side |
| VR7 | 50kB | vr7 – out – 0 | p5 P-30 [3745,2400] | O,C HIHAT LEVEL |
| R149 | 22k | out – (mix bus) | p5 P-31 [3800,2400] | Up column 31 [3860] to the bus at row O (mix.md) |

**The filter.** It is a Sallen-Key high-pass:

- C69 and C70 in series, R174 from their junction to the output, R175∥R176 (19.5k, bias 7.5 V)
  from the + input to AC ground.
- Gain K = 1 + R179/R177 = 2 above C66B's corner (COMPUTED 1/(2π·39k·1µF) = 4.1 Hz). DC gain 1, so
  IC12A sits at 7.5 V (SIM 7.500 V).
- COMPUTED: ω0 = 1/√(R174·19.5k·C69·C70) gives f0 = 8.5 kHz. ω0/Q = (C69+C70)/(19.5k·C69·C70) +
  (1−K)/(R174·C69) gives Q = 1.13.
- Ahead of it, C67 (or C44) into R172 12k is another first-order high-pass: COMPUTED 6.0 kHz with
  one source driving.
- So the hats are cut steeply below about 6-8 kHz. SIM (scratch metal source): spectrum peak
  6.9 kHz, centroid 9-11 kHz, 0 % of the energy below 2 kHz.
- The unit's calibration sets C69/C70 10 % low (0.0009 uF, `hats.c69`/`hats.c70`; f0 9.4 kHz):
  every set's hats have more 14-20 kHz against their 6.2-8.5 kHz band than the printed values give,
  1.2-2.0 dB on Alex Ball's. Not the transistors' charge storage (ngspice with junction capacitances
  and 100-400 ns storage: under 0.1 dB), IC12A's slew rate or IC15A's band (docs/improvements.md,
  accuracy round 14).

**Swing.** In the runs IC12A swings ±2.3 V around 7.5 V at most (accented). That is far from 0 V
and 13.5 V, so the single-supply limits don't matter here unless `hi` is much larger than assumed.

## 7. Checks (SIM)

Settings for all runs:

- circuitrun with `--param gbw29=0.6meg --param sat29=13.5 --param sr29=0.5`.
- TRIG 1.15 ms at 4.7 V (plain) or 14 V (accented); data high from 0.5 ms before TRIG to 0.16 ms
  after it.
- level 0.8; the scratch metal source on `hi`.
- tclk: 2.2 µs pulses at 120 BPM (10.42 ms), at 2 MHz where they matter.

**DC operating point.** Everything is at rest:

- IC12A out 7.5004 V, + and − inputs 7.4999/7.4998 V.
- Q37 base 0.594 V, emitter 1.4 mV (14 µA), collector 5.4 mV (saturated, no supply).
- C45 2 µV, C42 2.6 mV, C41 0 V; Q36's emitter 0 V; out 0 V.

**Hits:**

| Hit | Peak at out | −20 dB | −40 dB | Notes |
|---|---|---|---|---|
| OH plain, no tempo pulses | 1.13 V p-p (rms 0.15 V) | 0.92 s | 1.44 s | Real units: 1.36 s plain, 1.91 s accented, to −40 dB (DS-606, `private/tr606/reference/real606/index.md`); other sets 1.07-1.72 s |
| OH accented (TRIG 14 V), no tempo pulses | 3.28 V p-p (rms 0.46 V) | 1.94 s | > 2 s | Accent/plain = 3.05 (9.7 dB), as the specifications' 2 and 6 Vp-p |
| OH plain, 120 BPM tempo pulses | 1.25 V p-p | ≈0.62 s | ≈0.66 s | Cut by the counter, gone by 0.70 s |
| CH plain | 1.40 V p-p (rms 0.17 V) | 0.05 s | 0.08 s | |
| CH accented | 2.96 V p-p (rms 0.41 V) | 0.06 s | 0.09 s | |

The real hits' lengths match this circuit's natural decay. So those recordings were made at a slow
tempo, or the charge per tempo pulse is smaller than estimated (§4). Recordings at known tempos
would settle the pulse width.

**ngspice** (`tools/spice/compare_circuit.py`, OH at 10 ms, CH at 60 ms, `hi` a 7.1 + 5.3 kHz
PWL around 7.5 V), max / RMS difference:

| Rate | Tempo pulses | out | env | ch | t (C41) | o12 |
|---|---|---|---|---|---|---|
| 4 MHz | yes | 6.9 mV / 0.57 mV (0.28 %) | 0.37 / 0.03 mV | 0.81 / 0.14 mV | 0.64 / 0.22 mV (0.5 %) | 11 / 0.9 mV |
| 1 MHz | yes | 24 / 1.2 mV (1.0 %) | 2.4 / 0.14 mV | 5.2 / 0.22 mV | 10.4 / 5.7 mV (8.5 %: the 2.2 µs pulses sampled at 1 µs) | 39 / 2.0 mV |
| 384 kHz | no | 54 / 3.3 mV (2.2 %) | 12 / 0.4 mV | 25 / 0.7 mV | – | 91 / 5.6 mV |
| 192 kHz | no | 79 / 8.0 mV (3.4 %) | 35 / 1.2 mV | 73 / 2.3 mV | – | 133 / 14 mV |
| 96 kHz | no | 369 / 34 mV (16 %) | 79 / 2.5 mV | 165 / 12 mV | – | 628 / 58 mV |

The switching VCA on a 7 kHz drive needs ≥192 kHz to agree with ngspice within a few per cent.

## 8. Open questions and flags

1. **The tempo pulse width** (§4) sets the open hat's length at a given tempo. It is COMPUTED at
   about 2.2 µs (1.4-3.4 µs spread). The board must integrate its charge correctly at audio rates.
2. **The `hi` level.** IC15A's output was estimated here at ±0.13 V from a scratch copy. The VCA is
   strongly nonlinear in it, so the metal netlist's real figure matters to the hats' timbre and
   level.
3. **Drawing error:** two parts named C66 (Q37's base coupling at p5 U-27, IC12A's feedback leg at
   p5 P-27), both 1/50.
4. **Crossing, not a junction:** R6's line crosses the D30-R140 line at p5 P-23 [2852,2520] with no
   dot on either scan. The netlist keeps them apart; joined, the tempo clock would charge C45
   directly and Q23 would short it.
5. **research.md §9** says the choke is through D33. It is through R135/Q25 (§4).
6. **TRIG loading:** the open hat draws up to ≈18 mA from TRIG while C45 charges. The board treats
   TRIG as an ideal source; p.4's Q11 follower (trig.md) is stiff enough (C14 holds its collector).

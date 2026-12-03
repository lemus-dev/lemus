# TR-606 CYMBAL: transcription

Netlist: `core/netlists/cy.cir`. Source: service notes (S1) p.5, "CYMBAL", rows P-U, columns 4-17
(the open hat starts at column 19). Crop: `private/tr606/docs/schematic/crops/cy.png` (S1p p.5 at
+550+2380, 1900x900). Values were read on S1's own 600 dpi page image (9921x7015; regions x
1100-4900, y 4700-6550) and checked on the second scan (S2 p.7, which is the same bitmap as
synthfool's sheet 6, S3): the same drawing, and it agrees on every value below. Grid references
are p.5's (columns 1-41, rows A-V), from each part's position against the printed scale, good to
about one cell. Plain values are read; COMPUTED is my arithmetic; SIM is `tr606circuitrun` or
ngspice on these netlists; UNCERTAIN marks what isn't settled.

Transistors: every NPN 2SC945(P), every PNP 2SA733(P), diodes 1S2473 (p.5 N-36); models in
`core/netlists/models.cir`. IC12 is a JRC2904 (p.5 N-36); IC12B is the cymbal's half, IC12A the
hats'. All the cymbal's supplies are **+15E**.

## 1. Inputs: how data, trig and the bands reach the cymbal

- **data**: the "CY" line enters p.5 at its left edge (L-2) and runs down column 3-4 to R89 (S-4).
  On p.4 it is one of the CPU's PE instrument lines (right edge, "CY"), CMOS at +B (about 6 V)
  while CY is on. Between steps the firmware leaves the line high with TRIG low (from the trigger
  transcription); with TRIG low Q29 is off and nothing moves (SIM: 0.3 s with data high, TRIG 0,
  the bands running: every envelope node stays under 50 µV, out under 10 µV).
- **trig**: the "TRIG" line (p.5 N-2) runs right and down column 5 to Q29's emitter and R127 (R-6);
  the same line goes on to the hats' and the sub board's gates. On p.4 (R..T-32..36) it is the accent
  driver Q11's emitter (R44 4.7K to ground; collector from +15H through R53 100 with C14 47/16):
  Q11's base gets the CPU's PI2 pulse through D6, and, when PI2 and AC are both high (D7, D12, R41
  47K: Q10 on), Q9 adds current through VR2 AC LEVEL (10KB) into R43 4.7K. So TRIG is a positive
  pulse as wide as PI2: about **4.7 V** unaccented and up to about **14 V** accented at AC LEVEL max
  (from the trigger transcription: PI2 about 1.15 ms). **There is no separate accent input**: the
  accent is TRIG's height, and the cymbal's envelopes charge to TRIG less about 1 V.
- **hi**: IC15A pin 1 (the metallic source's high band, 7.1 kHz), along the wire at the bottom of
  the page (row U) to C65 (U-10). The same node feeds the hats' Q37 through C66.
- **lo**: IC15B pin 7 (the low band, 3.4 kHz), through the "✱" flags (S-28 at IC15B, S-17 here) and
  down and along row U to C76 (S-12). See `metal.md` §4: the cymbal takes both bands, the hats only hi.

## 2. Parts, stage by stage

Node names are the netlist's.

**Gate (Q28, Q29).** Q28 turns on with CY data and pulls Q29's base down through R126; Q29's
emitter is on TRIG, so it passes the pulse to R141 (the TR-808's Q2/Q6 gate in miniature).

| Part | Value | Nodes | Grid |
|---|---|---|---|
| R89 | 22K | data, q28b | S-4 |
| R125 | 10K | q28b, 0 | T-5 |
| Q28 | 2SC945 | c q28c, b q28b, e 0 | S-5 |
| R126 | 10K | q28c, q29b | R-6 |
| R127 | 4.7K | trig, q29b | R-6 |
| Q29 | 2SA733 (PNP: arrow into the bar) | c q29c, b q29b, e trig | R-6 |
| R141 | 220 | q29c, t | S-7 |

**Envelopes.** From t, D28 charges C49 (the slow envelope) and D29 charges C47 (the fast one).

| Part | Value | Nodes | Grid |
|---|---|---|---|
| D28 | 1S2473 | anode t, cathode b35 (triangle up) | R-8 |
| C49 | 1/50 (1 µF) | b35, 0 | R-8 |
| R163 | 1M | b35, r163 | R-8 |
| R164 | 1M | r163, 0 (nothing else at the R163/R164 joint) | R-8 |
| Q35 | 2SC945 | c +15E, b b35, e e35 | Q-9 |
| R183 | 15K | e35, m | R-9 |
| R184 | 15K | m, 0 | R-9 |
| R185 | 33K | e35, f | R-9 |
| C61 | 2.2/50 (+ at f) | f, 0 | R-10 |
| R186 | 33K | f, w | R-10 |
| D29 | 1S2473 | anode t, cathode l (triangle down) | S-8 |
| C47 | 1/50 (+ at l) | l, 0 | T-8 |
| R165 | 68K | l, c48 | T-8 |
| C48 | 2.2/50 (+ at R165) | c48, 0 | U-8 |
| R166 | 22K | l, v | T-9 |
| R181 | 33K | m, v (from the R183/R184 joint, right and down) | S-9 |

**VCAs (Q38 high band, Q39 low band).** Each is a "swing" VCA like the TR-808's Q16-Q18: the band
drives the base through a capacitor, 1M from +15E biases it, the emitter has 100 Ω, and the
envelope's resistor feeds the collector through a diode, so the envelope node (v, w) carries the
envelope chopped by the band.

| Part | Value | Nodes | Grid |
|---|---|---|---|
| D34 | 1S2473 | anode v, cathode q38c | T-9 |
| C64 | 0.0022 | q38c, 0 | U-9 |
| C65 | 1/50 (+ toward IC15A) | hi, q38b | U-10 |
| R180 | 1M | +15E, q38b | T-10 |
| Q38 | 2SC945 | c q38c, b q38b, e q38e | T-10 |
| R179 | 100 | q38e, 0 | U-9 |
| D35 | 1S2473 | anode w, cathode q39c | R-11 |
| C77 | 0.0022 | q39c, 0 | S-11 |
| C76 | 0.047 | lo (the ✱ wire), q39b | S-12 |
| R202 | 1M | +15E, q39b | R-12 |
| Q39 | 2SC945 | c q39c, b q39b, e q39e | S-11 |
| R201 | 100 | q39e, 0 | S-11 |

**Low-band output path: Q40 high-pass, R198/C78 low-pass.**

| Part | Value | Nodes | Grid |
|---|---|---|---|
| C59 | 0.0022 | w, x | Q-11 |
| C60 | 0.0022 | x, q40b | Q-12 |
| R159 | 22K | x, e40 (its wire crosses R196/R195's lead without a dot) | R-12 |
| R196 | 100K | +15E, q40b | Q-12 |
| R195 | 100K | q40b, 0 | R-12 |
| Q40 | 2SC945 | c +15E, b q40b, e e40 | Q-13 |
| R197 | 22K | e40, 0 | R-13 |
| C79 | 0.01 | e40, c79 | R-13 |
| R198 | 47K | c79, z | Q-14 |
| C78 | 0.0033 | z, 0 | R-14 |
| R200 | 22K | z, vr (VR6's top) | Q-15 |

**High-band output path: IC12B high-pass with gain.**

| Part | Value | Nodes | Grid |
|---|---|---|---|
| C62 | 0.0022 | v, c62 | T-10 |
| C63 | 0.001 | c62, y (C76's lead crosses this wire without a dot) | T-12 |
| C73 | 0.001 | y, p12b (pin 5) | T-13 |
| R203 | 18K | y, o12b (pin 7) | T-14 |
| R207 | 39K | +15E, p12b | S-13 |
| R208 | 39K | p12b, 0 | T-13 |
| IC12B | JRC2904, pin 8 +15E | + pin 5 p12b, − pin 6 n12b, out pin 7 o12b | T-14 |
| R205 | 39K | n12b, o12b | S-14 |
| R206 | 39K | n12b, c71 | S-13 |
| C71 | 1/50 (+ at R206) | c71, 0 | S-12 |
| R204 | 5.6K | o12b, c75 | R-16 |
| C75 | 1/50 (+ at R204) | c75, vr | R-16 |

**Level.**

| Part | Value | Nodes | Grid |
|---|---|---|---|
| VR6 | 50KB "CY LEVEL" (linear) | top vr, wiper, bottom 0 | R-16 |
| R109 | 10K | wiper, the mixer's summing bus | R-17 |

The bus (the wire up the right of the cymbal to the mixer) reaches IC14A pin 2 through C56 2.2/50
(p.5 G-24): a virtual ground at audio, at 0 V DC. The netlist puts R109 from the wiper to ground as
the voice's load and outputs the wiper's voltage as `out`.

## 3. Nominal figures

- **Gate.** Data at 6 V gives Q28 (6 − 0.66)/22k − 0.66/10k = 0.18 mA of base current (COMPUTED;
  SIM q28c 4 mV). With TRIG at 4.7 V Q29 gets about 0.25 mA (COMPUTED), plenty for R141's current.
- **Charge.** R141 into C47 + C49 (2 µF through the two diodes): τ ≈ 0.44 ms (COMPUTED), so a
  1.15 ms pulse fills both. SIM peaks: b35 3.74 V and l 3.73 V at TRIG 4.7 V; 12.27 / 12.25 V at 14 V
  (TRIG less Q29's saturation, R141's drop and a diode).
- **Slow envelope (C49).** R163 + R164 = 2 MΩ: 2 s alone (COMPUTED); Q35's base current (emitter
  load R183 + R184 = 30k with R185 in parallel) shortens it: SIM 1/e in 1.6 s (1.5 s at 14 V).
  Q35's emitter follows b35 − V_BE; m is half of it (R183 = R184); C61 smooths and delays it into
  the low band's VCA (R185·C61 = 73 ms, COMPUTED): SIM, the envelope at w peaks about 100 ms
  after the hit (1.39 V at TRIG 4.7 V, 5.1 V at 14 V) and falls with C49.
- **Fast envelope (C47).** Discharged by R165 into C48 and by R166 into v (Q38's draw, and R181 to
  m). SIM: 1/2 in 18 ms, 1/e in 27 ms; then it settles onto the slow part (m through R181): v's
  peaks 2.70 V at the hit, 0.76 V at 0.1 s, 0.61 V at 0.5 s, 0.47 V at 1 s (TRIG 4.7 V).
- **Swing VCAs.** Base bias (15 − 0.6)/1M = 14.4 µA, enough for about 4 mA of collector current
  (β 300), while the envelope network supplies at most about 0.25 mA unaccented (3.7 V over R166 ∥
  R181): the transistor sits saturated (SIM DC: base 0.594 V, collector 5 mV) and clamps its node at
  about 0.45 V except while the band's swing at its base (about ±0.25 V) cuts it off. The node
  therefore carries pulses at the band's rate whose height follows the envelope; the band's DC
  (7.5 V) is blocked by C65 / C76.
- **Q40 high-pass.** Unity-gain Sallen-Key, C59 = C60 = 2.2 nF, R159 22k to the output, R195 ∥ R196
  = 50k at the base (bias 7.5 V; SIM 7.45 V at the base, 6.83 V at the emitter): f₀ = 2.18 kHz,
  Q = √(50k/22k)/2 = 0.75 (COMPUTED, ideal source). With w's 33k source (R186), SIM w → e40:
  −15.5 dB at 1 kHz, −5.7 dB at 3.43 kHz, −4.7 dB at 7.1 kHz.
- **R198/C78.** A low-pass at 1/(2π·47k·3.3n) = 1.03 kHz (COMPUTED) after C79 (with R198, a 340 Hz
  high-pass). Together with Q40 the low band's path is a band-pass around 2-3 kHz.
- **IC12B high-pass.** C62 in series with C63 = 0.6875 nF, then C73 1 nF, R203 18k to the output,
  R207 ∥ R208 = 19.5k at pin 5 (bias 7.5 V), gain 1 + R205/R206 = 2 above C71's corner (4.1 Hz;
  DC gain 1, so the output idles at 7.5 V). Ideal source: f₀ = 1/(2π√(18k·19.5k·0.6875n·1n)) =
  10.2 kHz (COMPUTED). With v's 13.2k source (R166 ∥ R181), SIM v → pin 7: −3 dB at 10.0 kHz, a
  +6.6 dB peak at 29.7 kHz (the gain of 2 lifts the Q), −0.7 dB at 7.09 kHz. The swing VCA's
  harmonics above 10 kHz come out louder than the band itself: the cymbal's sizzle.
- **The sum at VR6's top.** The high path drives it through R204 5.6k from an op-amp output; the low
  path through R200 22k from a 9k-ish node. At level 0.8 (wiper 10k below the top, 40k above
  ground, R109 10k load), SIM: v → wiper −11.5 dB at 7.09 kHz; w → wiper −41.5 dB at 3.43 kHz
  (peak −41.3 dB at 2.79 kHz). The low band's path is about 30 dB under the high one, because R204
  and IC12B's output hold VR6's top down for it. The recordings agree that the 3.4 kHz band is
  faint (§5).
- **Rail +15E.** +15V → R216 100 Ω → +15E with a 47 µF/16 V capacitor (C72 by position; the rail
  ladder p.5 K..N-30..32). Its loads (IC12, both halves; Q40 0.3 mA; the 39k/100k dividers; R180,
  R202; Q35 during a hit) are a few mA: COMPUTED sag 0.2-0.3 V. The netlist uses an ideal 15 V
  (VB15E).

**Op-amp and follower swings (SIM, level 0.8):** IC12B pin 7 swings 5.7-9.3 V at TRIG 4.7 V and
**2.8-13.1 V at TRIG 14 V**. That top is at the 2904's limit (about 1.5 V under its supply, so about
13.2 V on a sagged +15E): accented hits at high AC LEVEL clip IC12B's top in the real unit. The
netlist's `sat29` = 13.5 V clips symmetrically about ground, so the top is about right and the bottom
(never near 0 V here) doesn't matter. The 2904's 0.5 V/µs slew rate (`sr29`) can also act on the
accented hits' fast edges through the 30 kHz peak. Q40's emitter swings 6.0-7.3 V (3.5-9.0 V at 14 V).

## 4. Drawing errors and ambiguities

1. **C62 and C63 are in series with nothing at their junction** (T-10..12, both scans; the wire from
   C62 to C63 crosses C76's lead without a dot). As drawn the junction has no DC path: the solver
   holds it at 0 V through gmin, ngspice through rshunt, and both agree. Electrically it is one
   0.6875 nF coupling capacitor, as if C62 had been added in series to shrink C63's value; nothing on
   p.5 or p.8 says so. UNCERTAIN; the netlist keeps both, as drawn.
2. **C66 appears twice on p.5** (Q37's coupling capacitor from hi, U-27, and IC12A's gain leg, P-27):
   the hats' business, but one of them shares the hi node with this voice's C65.
3. C49 1/50 is drawn with the non-polar symbol, where its neighbours C47, C61, C48 (also
   electrolytic ratings) have the polar one. The value is clear; only the symbol differs.
4. R183's "3" is written like a "9" (R-9). R181-R186 are the cluster's numbers and there is another
   R189 elsewhere on p.5 (the mixer, F-25), so it is R183.
5. The "+15E" printed beside C62 belongs to R180's supply arrow, just right of it.
6. Wire crossings checked (no dots, so no joints): R159's wire across R196/R195's lead (R-12; a
   joint there would short Q40's base to its emitter) and C76's lead across the C62-C63 wire (T-12).
7. The cymbal spans columns 4-17, not 5-24 (the brief's range runs into the open hat).

## 5. Checks

Runs: `tr606circuitrun models.cir,cy.cir` (hi and lo held at 7.5 V) for the DC point and the
envelopes, and a scratch netlist joining `metal.cir` to `cy.cir` (cy's VHI/VLO lines removed, so the
real bands drive it, from PWL squares at the frequencies and duty of metal.md §1) for hits. Data
held at 6 V; TRIG a 1.15 ms pulse of 4.7 V or 14 V at 10 ms; level 0.8; 96 kHz.

**DC point** (data 0 or 6 V, TRIG 0): all envelope nodes 0 (≤ 40 µV); Q28 saturated with data high
(collector 4 mV), Q29 off; Q38, Q39 saturated (base 0.594 V, collector 5 mV); Q40 base 7.447 V,
emitter 6.826 V; IC12B pins 5, 6, 7 at 7.500 V; out 0.

**Hit** (out, the wiper):

| | TRIG 4.7 V | TRIG 14 V |
|---|---|---|
| peak | ±0.52 V (1.02 Vpp) | +1.60 / −1.39 V (2.99 Vpp) |
| 10 ms RMS peak | 0.168 V | 0.439 V |
| −6 dB | 20 ms | 50 ms |
| −10 dB | 50 ms | 440 ms |
| −20 dB | 520 ms | 1.67 s |
| −30 dB | 1.14 s | > 2.5 s |
| energy, first 50 ms (to 22 kHz): 2-4.5 / 4.5-6 / 6-8.5 / 8.5-12 / 12-22 kHz | 0.8 / 4.5 / 67.5 / 12.3 / 14.9 % | 0.9 / 5.3 / 73.6 / 11.6 / 8.6 % |

The early R226 (330k) gives the same envelope and a slightly different spectrum (SIM at 4.7 V:
−6 dB 30 ms, 6-8.5 kHz 64 %).

**Against recordings** (first look; `private/tr606/reference/real606`, 10 ms RMS from the onset):
bonedo_2016, ds606 (normal), vstplanet_1998, hyperreal and alexball cymbals reach −6 dB at 20-30 ms,
−10 dB at 40-50 ms, −20 dB at 110-270 ms (bpb cassette 440 ms), −30 dB at 430-710 ms; the ds606
accented one −20 dB at 1.07 s. Their first 50 ms: 6-8.5 kHz 54-75 %, 8.5-12 kHz 10-14 %, 4.5-6 kHz
5-9 %, 2-4.5 kHz 0.7-1.9 %. So the first 100 ms agree (shape and spectrum, the faint low band
included), but **the tail falls 2-3x slower in the netlist**: −18.9 dB at 0.5 s and −27 dB at 1 s
against −26..−28 and −41..−47 dB (unaccented). The tail is C49's slow envelope. A 1 MΩ leak across
C49 (a test, not in the netlist) gives −22 / −32 dB at 0.25 / 0.5 s but then cuts off too soon
(−51 dB at 0.75 s), so it is not just a leak. Open for the accuracy rounds: C49's real leakage, Q35's
hFE, and where the swing VCAs stop passing at a small envelope.

**ngspice** (`tools/spice/compare_circuit.py`):
- cy.cir alone, bands at DC, TRIG 14 V, 0.5 s at 96 kHz: envelopes b35, l, v within 0.04 % of range,
  w 0.007 %; out max 0.0039 V (2.9 % of a 0.135 V range: Q38's base step through C65), RMS 5e-5 V.
- Joined to metal.cir, 0.5 s: envelopes (b35, l) within 0.03-0.36 % everywhere. The chopped nodes
  and out differ more at 96 kHz: TRIG 4.7 V, out max 0.179 V (16 % of range), RMS 0.0123 V (1.1 %);
  v 17 % / 0.025 V; hp12 (IC12B) 17 % / 0.043 V. TRIG 14 V: out 14 % / 0.052 V RMS. At 192 kHz:
  out max 4.4 % (RMS 0.0030 V at 4.7 V, 0.013 V at 14 V); at 384 kHz (0.15 s, 14 V) 1.8 %, RMS
  0.0045 V. It converges with the rate: the swing VCAs switch within a sample, IC12B's 30 kHz peak
  is warped at 96 kHz, and the hi band lands 2 % low (metal.md §6). The board should run the cymbal
  at 192 kHz or more.

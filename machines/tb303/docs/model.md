# Voice model and validation

How `src/tb303/voice.cpp` models the TB-303 voice board, where each choice comes from, and how
the result compares with recordings of a real 303.
Component values and designators are from `docs/circuit.md` (service notes, Feb 1982, checked
against the 1986 printing, a cleaned redraw and the x0xb0x); the literature is digested in
`docs/research.md`.

## Rates

The audio path runs at the host rate x 4 (x 2 at 88.2/96 kHz, x 1 at 176.4/192 kHz) and is
decimated with linear-phase half-band FIRs. The VCO and square shaper run at twice that again,
with one more half-band. Control circuits (gate conditioning, MEG, VEG, accent, expo converter)
step once per host sample; the ladder current and the VCA bias current are interpolated per
internal sample (log-linear for the ladder current).

## Blocks

**CPU lines.** The firmware (see `docs/firmware.md`) latches a 6-bit DAC code and the accent
bit on PI1's rising edge; PI1's level is also SLIDE ON/OFF and PI2 is the gate. The R-2R
ladder's termination returns to the 5.333 V rail, so V = (code + 1)/12 V: the C key (code 23)
is 2.000 V = C2, the A key 2.75 V = 110 Hz as the service notes calibrate. MIDI notes map to
the same voltage (MIDI 36 = C2 = 2 V).

**Slide.** With SLIDE high, C35 (0.22 µF) charges from the ladder's 100 kΩ Thevenin source:
an exponential glide in volts, τ = 22 ms. With SLIDE low the follower sees the ladder directly.

**VCO.** 1 V/oct exponential converter (TM5 and TM4 calibrated: exactly 1 V/oct, A = 110 Hz;
SERVICE turns them, see "Service trimmers"),
TUNING ±700 cents (service notes). The saw core ramps from 10.85 V down to 5.6 V (Q28 source)
and resets in about 1 µs, which adds to each period. These levels come from a SPICE simulation of
the saw core (`tools/spice/vco.cir`; see "SPICE" below), not from the service notes' scope sketch,
which is labelled 12 V and 5.5 V: the reset can't charge C33 above the rail less Q27's saturation
voltage, D25 and Q25's V_BE. The reset is a 2-point polyBLEP step. What is left of its 1 µs at the next
sample is carried into the ramp (model 4; models 1-3 drop it, so some high notes ran up to 1.4 cents sharp).

**Square shaper.** Q8 (PNP) is solved per sample (backward Euler, 4x4 Newton, Ebers-Moll with
β_F 250 / β_R 5): emitter R45 22 k / C11 1 µF self-biasing, collector R36 10 k to 5.333 V,
base fed through R35 100 k in parallel with C10 10 nF + R34 10 k, and the VCF input's 222 k
load through C17 when SQUARE is selected. Duty cycle, the sloped top and the soft middle edge
come out of the circuit, not from a fitted curve.

**VCF input.** R62 220 k / C17 1 µF / R70 2.2 k: the 5.25 Vpp saw arrives as ~52 mVpp at Q12. R70 and
the feedback's R98 end on Q12's bias node, held by R68 2.2 k and C16 10 µF (7 Hz), so at the lowest notes the
node moves with them: model 4 solves it, which gives 0.2-0.5 dB more at 30 Hz with RESONANCE up. Models 1-3
hold the node still.

**Ladder.** Four caps, bottom to top C18 18 nF, C19, C24, C26 33 nF. State is the differential
voltage on each cap; each diode pair and the Q12 input pair pass I_f·tanh(ΔV/2V_T), the Q22
top pair I_f·tanh(u4/2V_T); du_n/dt = (ΔI_in − ΔI_out)/(2C_n). Solved with the trapezoidal rule
and Newton on all four states, including the feedback loop (zero delay).

**Output amp and resonance loop.** The top differential voltage reaches Q21 through C25/C27
0.1 µF into R113/R114 100 k in parallel with r_π (β and tail current from the calibration; the
schematic's own bias network gives 0.52 mA). The same network draws current from C26, which
damps the ladder at low cutoff. Q21 is a tanh pair with 22 k loads, then Q19 and C14 (3.2 Hz).
The RESONANCE pot (50 k B) feeds C15 (1.6 Hz), R67 into Q18, C23 (13 Hz) and
the R97 10 k / R98 2.2 k divider into Q12's other base. Its wiper is loaded by Q18's ~98 k and, through
C22 (156 Hz), by the VCA's R122: ~50 k at the highs, ~98 k at the lows, so part way up the loop takes
more of the fundamental away (model 4; models 1-3 load it with 50 k throughout). The real stages lose about 10 % of the
ideal loop gain, and the model includes it: Q21's output resistance (Early voltage ~100 V) and
Q19's input in parallel with R110, the Q19 and Q18 followers (0.994, 0.989) and R67 into Q18's
~94 k input (0.977). SPICE gives the Q21 stage a further 2.5 % less gain, flat across cutoff
(its source isn't pinned down): with it the passband level and the ring's decay at full
resonance match SPICE at every cutoff. Without these the loop runs hot and self-oscillates
where the circuit doesn't (see "SPICE" below).

**Cutoff.** The CUT OFF FREQ pot (50 k A, with R47 10 k to node E) sets Q10's emitter current
linearly through R73 100 k + TM3 into the reference node, one V_BE11 above node E; ENV MOD (50 k
A, R61 10 k to node E, R63 220 k) and the accent-sweep wiper (R72 100 k) set the voltage across
R71 2.2 k, which scales the ladder current exponentially. V_BE11 follows the ladder current (it
moves ~90 mV between 1 and 40 µA, taking headroom from the pot at high currents), the pot's
current also feeds Q11's base, and Q10's base current goes into the summing node (model 4); the
converter is solved by Newton on the ladder current. Node E
is Q9's emitter and moves with the current Q9 sinks: ~3.22 V at rest, ~40 mV higher at the top of an
env-mod sweep in models 1-3, higher still in model 4. Q9 is a PNP, so its base current flows out into R64
and R65 and lifts its base; models 1-3 had it pull the base down. TM3 is solved so the ring at cutoff
centre and full resonance has the calibration's nominal period; SERVICE turns it as the
rheostat it is (see "Service trimmers"). Q11 saturates near 0.63 mA, where R69 has brought its collector down to node E: model 4 solves it
(Ebers-Moll), so nothing below ~0.3 mA is touched. Models 1-3 soft-limit the current at 0.65 mA, a curve
that already takes 100 cents at half of that. With Q9's base as well they stay up to 500 cents under the circuit
at the top of the range, every knob full.

**Calibration.** The service notes' unit calibration:

| | TM3 ring | Q21 β | Q21 tail | What it is |
|---|---|---|---|---|
| Service notes | 2.0 ms | 300 | 0.52 mA | the service-notes trim, and the schematic's own operating point (SPICE: typical β, the bias network's tail current) |

**Service trimmers.** The plugin's SERVICE view turns the six trimmers, each as a rotation
(0-1, a linear track) wired so clockwise raises what the service notes measure with it
(`core/trims.h`). Their defaults are the unit: every adjustment on spec; TM3 at the notes' 2.0 ms
(model 1: 2.5 ms, the slow end of the tolerance, its fitted unit's; model 2's fits 2.65 ms).

| Trimmer | In the circuit | The model | Travel |
|---|---|---|---|
| TM1 TEMPO | R18 + TM1 beside the TEMPO pot in the IC6 oscillator | full-clockwise period × (0.6 + 0.8 p) | 5.0-11.7 ms at TP1 (assumed: ±40 %) |
| TM2 INT CLOCK | the CPU's interrupt oscillator | 1.8 ms × (0.6 + 0.8 p) | 1.08-2.52 ms (assumed: ±40 %) |
| TM3 FREQ | 470k rheostat in series with R73 100k into the cutoff expo's reference | ring ∝ 1/(R73 + TM3), 2 ms at mid travel (assumed) | 0.6-3.4 ms ring |
| TM4 TUNE | wiper between 5.333 V and +12 V, through R102 100k into the expo's reference collector, beside R103 220k from +12 V; 47k, its wiper resistance loading R102 | pitch ∝ I_ref, 43 µA = A at 110 Hz | 30-95 µA: −645 to +1369 cents |
| TM5 WIDTH | 4.7k rheostat in series with R106 27k from the CV into the expo's base, against R100 560R ∥ R118 100k | octaves per volt = (R100∥R118)/(R100∥R118 + R106 + TM5)/(V_T ln 2), pivoting about the 5.333 V reference (2.583 V above A) | 0.881-1.032 V per octave |
| TM6 CV | the 5.333 V reference (IC16b), which the DAC and +12 V follow | CV OUT and the expo's CV and reference scale together: width × k, pitch × k at the reference | ±5 % (assumed) |

TM5 turns the pitch about the reference level, not about A, so widening the octave also lowers
A: the notes set WIDTH first, then TUNE for 110 Hz, and a unit trimmed so has its octave pivot
at A. What isn't known: which trimmer TM1 and TM2 are (47k or 220k), TM6's range (the IC16b
network isn't worked out), and where in TM3's travel 2 ms falls; those ranges are assumptions.
TM6 moves only the pitch side (CV and the VCO's reference currents), not the VCF and VCA
biases that also hang off the reference. At their defaults the trims give the voice exactly the
calibration above (the plugin test checks A = 110 Hz and 2:1 to 10⁻⁵, and each trimmer's
effect against `core/trims.h`).

The view's instruments measure the running model: the counter reads the VCO, the meter CV OUT
(TM6's volts), and the scope taps the WAVEFORM switch's common (the saw at Q28's source, or the
square), TP6 (the VCF output, AC), TP1 (the tempo clock) and TP2 (the interrupt pulses, low for
0.15 ms). It triggers on the saw's reset (TP6 too), TP1's rise or TP2's fall, and times what the
notes ask: the period, the octave between the last two notes held an octave apart, A, or the
ring on TP6 (the median period between rising zero crossings after the reset, high-passed at
200 Hz, as `tools/service/check.py` does): 1.99 ms at the factory's 2.0 ms trim (model 1's 2.5 ms:
2.57).

**Loop stability.** The fit also rejects any calibration that is unstable over a long run.
Q21's r_π sets C25/C27's corner: about 86 Hz with the service-notes values. A high β or a low
tail current raises r_π and pulls that corner down, to 29 Hz at β 1000 / 0.44 mA. The loop
then keeps gain at a few Hz, where its four high-passes (C25, C14, C15, C23) turn the
feedback positive. At high resonance a ~6 Hz oscillation builds up over several loops and
modulates the filter, which is audible as "bubbling". The short static tests don't show it.
`specs/stability.json` plays eight loops of an acid line at high resonance, and the energy
under 12 Hz after the first loop must stay 30 dB under the total. Every calibration within
the parts' ranges passes (β up to 435; earlier fits outside them, β 1000 / 0.44 mA, did not).
The plugin test runs the same check through the plugin for both calibrations, its own acid line
held 20 dB under the total: there the stable calibrations read -30 to -32 dB (the notes' own low end,
flat from loop to loop) and unstable ones (Q21 β 600-1000) -7 to -11, rising 7-22 dB over the run.

**Gate conditioning.** Q37 pulls Q36's base down through R143 against R142 with C72 10 µF to
the rail; Q36 is modelled with its junction (I_S 3.3e-14, β 300, β_R 5), its base resistance
and R147 22 Ω in the emitter, solved by Newton. C72 takes ~5 ms to reach turn-on (the
note-start delay). After gate-off Q36 stays saturated for a few ms (C54 charging through R143
keeps pulling its base for ~1.5 ms), then GATE_INT falls, slowed by R147's degeneration: the
VCA current is under 10 % ~13 ms after gate-off, as SPICE gives (12.3–14.9 ms across the parts'
spread) and Whittle measured (~16 ms). A Q38 one-shot (~1.3 ms) fires on each rising gate edge
only, so tied and slid notes retrigger nothing.

**MEG.** C62 1 µF charged through D37/R152 during the pulse, discharged through R138 68 k + DECAY
(1 M A) into the D28/D27/D26 string (with R117's bias), buffered by the Darlington: τ 68 ms to
1.07 s. On accented notes IC12-B shorts DECAY. Model 4 runs the circuit: Q38 (Ebers-Moll) driven
through C54/R148 against R149, its emitter on C55 47 µF behind R150 22 Ω, its collector into R151,
D36/R134 and D37/R152 (~3 µs steps while it conducts); the fall into the string solved each sample;
Q41/Q40 into J39 (2SK30A Y, ~2 mA) with the ENV MOD pot's 60 k to node E and, on an accent, VR7's
50 k. So the peak follows the note before: C55 sags ~0.18 V refilling an empty C62, and D37's drop
keeps falling through the pulse unless DECAY or the accent loads C62 (in a run 11.31 V, a first
note 11.19, an accent 11.26 at DECAY 0.9). Models 1-3 charged C62 from an ideal 11.2 V, took four
fixed-point steps for the fall (2-5 % short) and the Darlington as 1.25 V with a floor at 0 V.

**Accent.** IC12-A passes the MEG to ACCENT (50 k B) only on accented notes. The wiper node is
solved implicitly against its two loads: R119 47 k / C36 33 nF / R120 22 k / D27 into the VCA
bias input, and D24 / R46 47 k into the sweep network on the RESONANCE pot's second gang with
C13 1 µF, whose wiper feeds the cutoff summing node through R72 100 k.

**VEG and VCA.** The pulse charges C41 through D36 and R134 and Q32 (Ebers-Moll, R130 and R132
as a collector-current limit) empties C42 1 µF; after the pulse C41 discharges only through
Q32's base, so Q32 keeps sinking a few µA for ~100 ms against R123 1.5 M, and the VEG starts to
fall about half as fast as τ 1.5 s alone. Q31 (Ebers-Moll, so it can saturate) is fed about
(GATE_INT − D35 − V_E)/222 k; its collector and the accent current through D27 meet at the
BA662's I_ABC input (pin 1: a diode-connected NPN with ~450 Ω in its emitter, ~0.7 V). The node
is solved each control step: early in a note Q31's base is below pin 1, its base-collector
junction conducts, and part of the accent current goes into C42 instead of the VCA. Both C41 and
C42 step implicitly. The BA662: 0.985·I_ABC·tanh(v_eff/2V_T) into ~52.5 k, where
v_eff = v_in/(1 + I_ABC/2.5 mA) (the pair's base currents through R124/R125 and its emitter
resistance), with the input from VCF OUT through R121 220 k + C21 10 nF and from the resonance
wiper through R122 100 k + C22 10 nF. Its output swings −4.5 V and up to what the buffer's 10 k
pull-up can drive into the VOLUME load (+4.7 V at full VOLUME, +5.5 V lower down), with sharp
knees (`tools/spice/ba662.lib`, from the reverse-engineered chip and its clones' data sheets).
From model 3 its mirrors turn on as the chip's do: the pair's halves reach pin 6 through the
lateral-PNP Wilson mirrors (one node for both, 20 pF) and the −IN side's on through the NPN Wilson
mirror (7 pF), each node passing I_S(e^{V/2V_T} − 1) of its current and keeping the rest, with a
leak (1 GΩ) that empties it between notes. At rest the nodes sit near 0 V; while the −IN side's
fill at a note's start the +IN side sources into pin 6 alone, the click a note starts with
("The VCA's turn-on click", below). Steady, the output is 0.985·I_ABC·tanh as before.

**Output.** C38, VOLUME (50 k A) into R155 47 k, the Q33/Q34 mixer, DC blocking. Q34's emitter
is not quite a virtual ground (~3.4 k at its few µA), so the mixer gains 1.98, not 2.13. Its
output idles at ~4.1 V on the 11.8 V rail and clips asymmetrically, ~6.9 V above and ~4.25 V
below (hard-knee limiters).
2.72 V peak at the OUTPUT jack is digital full scale.

## Validation

### Service notes

`tools/service/check.py` runs every adjustment and specification the service notes give
against the emulation, pass or fail (16 of 16 pass):
- TEMPO full clockwise: clock period 8.33 ms (notes: 8 ± 1 ms); TEMPO 40-300 BPM; internal
  clock 1.8 ms (notes: 1.8 ± 0.2 ms, set to nominal).
- CV, through the firmware in PATTERN WRITE pitch mode: low C to high C 1.000 V, and 1.000 V
  more with TRANSPOSE UP (notes: 1.000 V ± 3 mV); DAC codes 23, 35, 47.
- VCO: A = 110.03 Hz at TUNING centre; low C : high C 2.0006 : 1; with TRANSPOSE UP 4.0013 : 1
  (notes: 4 : 1 ± 0.5 %); TUNING ±700 cents (notes: approx. ±700 cents).
- VCF adjustment (C key, saw, CUT OFF centre, RES max, the rest min): ring period 1.97 ms
  (service-notes calibration), within 2 ± 0.5 ms.
- MEG: 176 ms to 2.46 s to 10 % (model 4); the notes print 200 ms to 2.5 s.
- Gate: 3 of 6 clocks per sixteenth (firmware), held across ties and slides.

### SPICE (the schematic)

Every block of the voice was simulated in ngspice from the transcribed schematic
(`tools/spice`, see its README) and run against the same block of the model with the same
input. Each comparison was made with device models set from the parts' data sheets at typical
values and at both ends of their spread (gain, V_BE, the JFETs' I_DSS), and for the VCO also
with an independent set of published models; a result counts only if it holds across them.
The BA662, which has no data sheet, is a transistor-level model (`tools/spice/ba662.lib`): the
circuit Open Music Labs reverse engineered from an original chip, with the values of Alfa's
AS662 clone; its gm at 500 µA (8430 µS) lands in the clone's published range. Its unknowns
(transistor gains, emitter resistors, pull-up) are run at both ends too. `tools/spice/suite.py` runs every
block through its knobs' range with typical parts and passes or fails each of its ~6000 figures; run it
after any change to the voice. Typical-part results:

| Block | Compared | Model against SPICE |
|---|---|---|
| Pitch DAC and slide | CV for all 64 codes; slide time constant | exact; 22.00 / 22.04 ms |
| Saw core and Q28 | levels, reset | 10.85-5.60 V / 10.85-5.61 V (spread 10.65-10.87 top, 5.34-6.08 bottom); reset ~1 µs |
| Q8 square shaper | levels, duty cycle, level, C1-C5 | within 0.03 dB (±0.3 dB across the spread), duty within 0.5 %; C5's 8th-16th harmonics within 0.2 dB |
| Pitch | the sound at the OUTPUT jack, DAC codes 24-84 at 44.1, 48 and 96 kHz, against 110 Hz at 2.75 V and 1 V an octave | within 0.2 cents (models 1-3: up to 1.4 cents sharp on some high notes, their saw's reset on whole samples) |
| VCF, small signal | gain VCO side of R62 to VCF OUT, 30 Hz-8 kHz, 6 ladder currents 4-250 µA × RES 0-1 | within 0.2 dB (models 1-3: up to 0.6); resonant peak within 0.2 dB and 13 cents, but 1.05 dB under at RES 1 and 33 µA, where 1 dB is 0.02 dB of loop gain |
| VCF, saw and square | C2/C4 × 3 cutoffs × RES 0/0.5/1: level, spectrum | levels and spectral distance within 0.2 dB, but 0.34 and 1.3 dB at full cutoff with full resonance (the self-oscillation threshold) |
| VCF, full resonance | ring after a kick: decay rate at cutoff 0 / 0.5 / 0.75 / 1, and what is left after 300 ms | −242 / −245 / −247 / −184 against −251 / −249 / −242 / −174 dB per 100 ms; neither self-oscillates with any parts in the spread. With Q21 at the top of its F rank (gain 435) SPICE's top of the range decays only ~5 dB per 100 ms, ours 26 |
| Gate conditioning | note-start delay (first note, later notes); release (VCA current under 10 % after gate-off) | 6.7 / 7.0 ms, 5.8 / 5.8 ms; 13.8 / 14.1 ms (SPICE 12.3-15.3 ms across the spread) |
| MEG | peak; fall to 10 % at DECAY min / mid / max | 9.96 / 10.04 V (megPeakV, a calibration, sets it); 176 / 173, 536 / 530, 2459 / 2437 ms (models 1-3: 10.00 V; 173, 530, 2469 ms) |
| MEG per note | C62's peak on a first note, after an accent, in a run, on an accent (16ths at 132 BPM, DECAY 0.9) | 11.173 / 11.210 / 11.299 / 11.243 against 11.193 / 11.225 / 11.313 / 11.258 V (models 1-3: 11.20 for all) |
| MEG into the filter | that pattern, ENV MOD 0-10: plain notes' ladder current; an accent's rise over them, 12-25 and 25-55 ms | −7 to −12 cents throughout; within 8 cents of SPICE's (models 1-3: plain −16 to −65, the accent up to 82 / 118 cents over) |
| VEG | VCA current peak; 240 ms into the note | 47.0 / 47.2 µA; 43.2 / 43.3 µA |
| Accent | VCA current boost at ACCENT half / full | +4.1 / +4.2 dB; +8.8 / +9.0 dB (SPICE +3.7 to +4.7, +8.3 to +9.8 dB across the spread; models 1-3 +4.1, +8.9) |
| Accent sweep | wiper excursion at RES full / 0 | 1.08 / 1.08 V; 2.56 / 2.63 V (models 1-3: 1.09, 2.53) |
| Cutoff converter | ladder current at 61 knob settings, at rest and through five notes | within 7 cents; within 25 cents but for a hard accent's first ms at full ENV MOD, 39 low (models 1-3: up to 500 low, every knob full) |
| VCA input, output, VOLUME | gain VCF OUT to output at 30 Hz / 100 Hz / 1 kHz, RES × VOLUME | within 0.0-0.4 dB (bass roll-off, resonance compensation, VOLUME law) |
| BA662 gain | gain against I_ABC, 5-300 µA | within 0.11 dB (at the ends of the chip's unknowns SPICE is 0.8 dB lower to 0.13 dB higher, 5-170 µA) |
| BA662 swing | pin 8 peaks driven hard, VOLUME 0.3 / full | +5.46 / −4.50 V against +5.54 / −4.50 V; +4.69 / −4.50 V against +4.97 / −4.50 V |
| BA662 pin 1 | voltage at 5-300 µA | within 1 mV (0.60-0.84 V) |
| Output clipping | peaks at full VOLUME, driven hard | +6.64 / -4.24 V against +6.71 / -4.14 V |
| **Whole voice** | the four netlists joined into one circuit (only the pitch expo is a fixed current), against the model through the plugin's own interface: 4 scenarios, 9 notes (plain, accented, saw and square, full resonance, a 1 s note) | note level within 0.1-0.3 dB; harmonic levels within 0.2-1.4 dB RMS; waveform, VCO phase lined up, −11 to −25 dB below the signal; DC step at note start within 1-6 mV (SPICE's BA662 adds its own: below) |

What the simulations changed in the model: the saw's levels and reset; the resonance loop's
real losses (~12 % less loop gain, so it no longer self-oscillates at full cutoff where the
circuit doesn't); Q36's emitter and base resistance and C54's pull after gate-off (the release
went from ~6 to ~13 ms); the converter's V_BE11 and node E (the env-mod peak was 12 % high); the
mixer's gain and its asymmetric clipping. The service-notes calibration now uses the
schematic's own operating point (Q21 tail 0.52 mA from its bias network, typical β 300).
The BA662 model then changed the VCA (gain 0.26 dB under the ideal at a plain note, 0.7 dB on
accents; swing −4.5 V / +4.7-5.5 V instead of an assumed ±4.6 V) and, through pin 1's voltage,
the VEG: Q31 saturating early in each note, Q32 letting go of C42 slowly. The accent boost fell
from +5.7 to +4.1 dB at half ACCENT, the note start moved from 5.3 to 6.7 ms (SPICE 7.0), and the
VEG decays more slowly over its first few hundred ms.

The whole-voice run (`compare_voice.py`) shows that nothing is lost between the blocks: the VCO,
filter, envelopes, VCA and output load and drive each other in the model as on the board. Its
one systematic difference is the DC step at each note's start: SPICE's BA662 shifts its output
by +4.3 mV at a plain note's I_ABC and +14 mV on an accent (its mirrors' base currents don't
cancel: ~90 µV of input offset), which the output stage turns into a −2 to −8 mV step. Real
chips have their own offsets (30-250 µV, either sign, measured), so this step is unit-specific;
the model's BA662 has none.

What it settles: the schematic gives about +4 dB of accent at half ACCENT, loses level at the same rate as the model as resonance rises (−2 dB to
−23.5 dB at 100 Hz between RES 0 and 0.85, at full cutoff), and puts full resonance just below
self-oscillation with typical parts.

### Real TB-303 recordings (acidvoice.com shootout)

The clips have no published patterns or knob settings except three accent tests
(`private/reference/shootout/index.md`), so they are used for behaviour rather than sample matching.

- Resonant peak at CUT OFF 60 %, RES 100 %: ~700 Hz in the real clip, ~700 Hz in ours with the
  service-notes calibration. At CUT OFF 100 % the real unit's clip rings above the model (unit
  trim and pot tolerance).
- Note end: the real unit drops ~25 dB within ~10 ms of gate-off and leaves a low-frequency
  step at −40 to −55 dB that decays over tens of ms. Ours has the same step (the VCA's DC shift
  through the output coupling) but now releases a few ms more slowly, as the schematic and
  Whittle's measurement give.
- Square: the same sharp falling edge, sloped top and soft rising edge as ours.

### Real TB-303 single notes (Din Sync reference set)

Din Sync's reference recordings for x0xb0x builders (2010, `private/reference/dinsync/index.md`):
400 low Cs from one real unit, 16-bit/44.1 kHz, in 25 sets. Each set sweeps one of CUT OFF,
RESONANCE, ENV MOD, DECAY and ACCENT through 25/50/75/100 % with the other four at 0, 25, 50, 75
or 100 %, plain and accented, saw and square. The unit's trims, TUNING and VOLUME aren't stated
and the knob positions are approximate (0 and 100 % aren't). `tools/compare/dinsync.py` renders
the same notes (168 distinct settings) through the model and compares every note; the same setting recorded in several sets gives the real unit's own repeatability.

**The unit is fitted to them** (`tools/compare/dinsync_fit.py`, `tb303::unitCalibration()`). The
score per note is the log-spectral distance on sixth-octave bands, the level error and the
resonant-peak error (200 cents counting as 1 dB), over all 400 notes; the search keeps each value
within its part's tolerance. The real unit against its own retakes scores 2.39.

| | Nominal (service notes) | Fitted | Range searched |
|---|---|---|---|
| TM3: ring at cutoff centre | 2.0 ms | 2.5 ms (the slow end of the tolerance) | 1.5-2.5 ms |
| Q21 β | 300 | 385 | 120-700 |
| MEG peak | 10 V | 9.3 V | 8-10.6 V |
| VR6 DECAY | 1M | 860k | 0.6-1.4M |
| C62 | 1 µF | 1 µF | 0.5-1.3 µF |
| CUT OFF, ENV MOD (50k A, one part) | exponential, 15 % at mid | two segments, 21.5 % at mid | |
| DECAY (1M A) | exponential, 15 % at mid | two segments, 14 % at mid | |
| BA662 pin 1 against Q31's V_EB | 0 | −80 mV | fitted to the attack (below), not the score |
| BA662 output swing | ±4.5-5.4 V | a fifth: ~±1 V | fitted to the accents' peaks (below) |
| VR4-B (RESONANCE's accent-sweep gang, 50k B) | 50k | 37.5k | fitted to the accent sweeps (below), not the score |
| Score | 9.76 | 4.89 | |

That is model 1 (to 0.2.8). **Model 2 (2026-12): the knobs against their dials.** On both measured
units the knobs act later in their turn than their scales say, and the accent and resonance more
steeply: Din Sync's ACCENT at 25 % gives no accent at all and at 75 % ~3 dB more than model 1's
(at 50 and 100 % the same), Adolf's at 30 % and 80 % the same way (`tools/compare/owner.py
accent`, each position matched to the model's ACCENT that gives its lift over 5-150 ms); Adolf's
CUT OFF ticks fit model 1's own law once its track starts later (`owner.py cutoff`: 79 → 44 cents
RMS). Each pot's track now runs between two points of the knob's turn (`Calibration::
cutoffDialLow` ..., before the pot's own law), fitted with the unit refitted around them
(`dinsync_fit.py`'s score, coordinate search):

| | Model 1 | Model 2 |
|---|---|---|
| CUT OFF's track | 0-100 % of the turn | 18-100 %. Model 4: its first 25 % a segment of its own, from the stop (below, "CUT OFF from the start") |
| ENV MOD's | 0-100 % | 16-90 % (from 2026-12-05, fitted on the A/B scan's measures) |
| DECAY's | 0-100 % | 0-100 % |
| RESONANCE's | 0-100 % | 18-90 %. Model 3: the same, its wipers stopping at 97 % of the track (below, "Full RESONANCE") |
| ACCENT's | 0-100 % | 16-84 % (both units' accents; Din Sync's notes alone: 18-82 %). Model 3: 5-95 % (below, "ACCENT's law") |
| CUT OFF, ENV MOD (50k A): share at mid | 21.5 % | CUT OFF 24.2 %, ENV MOD 15 % (the A law's printed share; 24.2 % to 2026-12-05) |
| DECAY (1M A): share at mid | 14 % | 17.8 % |
| TM3: ring at the knob's centre | 2.5 ms | 2.65 ms fitted (Adolf's: 2.80 ms); ships 2.0 ms |
| Full CUT OFF | 1.35 kHz | 1.37 kHz fitted (Adolf's: 1.42 kHz); ships 2.3 kHz |
| The resonance loop's loss at the top of the range | none | over 1 + (I_ladder / 1.1 mA)^2 |
| R72 (the accent sweep into the cutoff) | 100k | 86k |
| MEG peak | 9.3 V | 9.58 V |
| BA662 input noise (the hiss a note carries) | none | 16 nV/sqrt(Hz), white |
| Score | 4.89 | 3.68 fitted (its recordings' floor counts against the hiss) (model 1 as it shipped, 2.3 kHz: 9.88) |

The loss: both units' resonance at 10-16 kHz (every knob 100 %, the envelope's sweep) stands
4-6 dB under the schematic's, while SPICE agrees with the model there and full RESONANCE at low
cutoffs matches Din Sync's unit within 0.1 dB. What in a real unit takes it isn't known; the loss
is fitted to Din Sync's note and grows with the ladder current, so low cutoffs keep their
resonance. Both units' sweep there also starts ~2 semitones above ours.

Both units' TM3 sits past the service notes' 2.5 ms limit, read at the knob's centre as the notes
set it. The plugin ships TM3 at the notes' own 2.0 ms, a unit calibrated as Roland set it (decided
2026-12-06; from 2026-12-03 it was at the 2.5 ms limit): cutoff centre ~5 semitones above the fitted
unit's. The measured units are older and trimmed past the limit; a well-kept unit sits brighter.
Full CUT OFF ships at 2.3 kHz (decided 2026-12-07; a 16.3 % share at mid): each recorded unit's own
pot, with TM3 and FULL CUT OFF dialled in to it and then set to the notes' 2.0 ms, would reach 2.03
(Din Sync's), 2.06 (Adolf's), 2.16 (ADSR Sounds'), 2.4 and 2.7 kHz, mean 2.28.
`tb303render --unit` is the unit as fitted. Whether the dials are the pots' travel past their tracks or the knobs' scales against the
pots isn't known; a knob's travel measured against its scale would tell.

The pot laws carry most of it. With the nominal parts every model is an octave too bright with
CUT OFF, RESONANCE, ENV MOD and DECAY at 100 % (e.g. the resonant peak at 0.4 s: real 5.2 kHz,
nominal 10.3 kHz), mostly from DECAY's top end: going from 75 to 100 % raises the late cutoff by
0.57 octave on the real unit and by 1.5 octaves with an exponential 1M taper. Real A-taper
carbon pots are two straight resistive segments meeting at mid rotation; with that law and these
values the notes at 25, 50 and 75 % no longer show the S-shaped error (too bright at 25-50 %,
too dark at 75 %) the exponential law leaves.

Mean difference from the real unit (saw / square):

| | LSD | brightness 0-0.1 s | brightness 0.6-1.2 s | resonant peak | level |
|---|---|---|---|---|---|
| Real unit, retake | 2.5 / 2.2 dB | 41 / 60 c | 33 / 30 c | 95 / 43 c | 0.1 dB |
| Fitted unit, model 1 | 2.9 / 2.9 dB | 388 / 410 c | 184 / 174 c | 148 / 135 c | 0.8 dB |
| Fitted unit, model 2 | 2.6 / 2.6 dB | 242 / 272 c | 84 / 94 c | 152 / 98 c | 0.4 dB |
| Nominal parts | 4.6 / 4.7 dB | 495 / 508 c | 406 / 378 c | 619 / 513 c | 1.1 / 1.0 dB |

Median errors: LSD 2.7 dB, late brightness 9 %, resonant peak 6 %, level 0.4 dB. What remained in model 1: brightness in the first
100 ms (~25 %), and the sets with the other knobs at 25 % (resonant peak ~250 cents high); model 2
halves both (+121 cents at 25 %, −142 at 75 %).

**The attack.** Measured against the same point of the waveform three periods later (so the wave
shape cancels), the real unit's plain notes are within 1.3 dB of full level 1 ms after the sound
starts (16 notes with a still filter); with nominal parts ours was still 7.7 dB down then and took
~8 ms. acidvoice.com's unit opens as fast as Din Sync's. The slow climb is the schematic's: SPICE
gives it too (I_ABC 27 % of its peak 1 ms after it starts to rise, 83 % at 5 ms, with typical
parts), from Q31 starting each note saturated with C42 near 0 V and its base-collector junction
taking the emitter current until C42 has charged. How deep it saturates rests on pin 1's voltage
against Q31's V_EB, the two least certain figures in that path; 80 mV less (both within their
spreads) fits the real attack (RMS error over the first 5 ms 4.1 dB → 1.7 dB). The sound still
starts ~6 ms after the gate (Whittle: "a typical 4 ms delay and then a 3 ms attack") and now
reaches half level 1.7 ms later instead of 7.5 ms; the release, the accent's level (within 0.05 dB)
and the score are unchanged.

**The VCA's swing.** Both real units flatten their loudest accents: over the first 100 ms of a note,
peak against RMS is 13.5 dB on Din Sync's accented notes at full ACCENT and was 16.5 dB in ours,
and the deepest (negative, at the jack) spikes of an accent's first cycles stand 10.9 dB over its
positive peaks against 15.1 dB in ours; acidvoice.com's accents are 4-5 dB less peaky than ours
too. Plain notes match (13.1 / 13.1 dB at ACCENT 50 %), and so do accents at half ACCENT, so it
grows with the accent's level, after the VCA's gain: the VCO and the filter don't know a note is
accented. In the circuit as transcribed nothing comes near a limit there (the BA662's output peaks
at ~1.3 V on a full accent, its swing is −4.5 / +4.7-5.4 V; VOLUME doesn't move it), so the real
chip's output saturates far sooner than the reverse-engineered one. A fifth of its swing (~±1 V
about the bias, same knee) fits: Din Sync's accents 14.4 dB (real 14.1, ACCENT 75-100 %), spikes
+10.4 dB (real +10.9), acidvoice.com's accents 5.9 / 12.5 / 12.1 dB at CUT OFF 0 / 60 / 100 %
(real 6.2 / 9.6 / 11.3; ours were 10.6 / 14.9 / 15.7). Plain notes don't reach it; the score
moves from 4.90 to 4.89. Why the chip saturates there isn't known: its output stage as reverse
engineered swings much further. This is also what the comparisons used to put down to acidvoice.com's
recording chain (a soft clip on the plugins); it is the unit's.

**Model 3 (2026-12): VOLUME doesn't move it.** Models 1 and 2 took that fifth of the top the
output's load allows, which falls with VOLUME's load (5.4 V at VOLUME 7 and under, 4.7 V at 10): the
limit sat at 1.08 V and at 0.94 V, and a loud accent stood ~1 dB less over the plain notes at full
VOLUME. No unit shows that; a user's unit recorded at VOLUME 10 doesn't flatten at all. In model 3 it
is the chip's own, ahead of its load: 1.09 V (`Calibration::vcaSatV`), where it was fitted (Din
Sync's unit, VOLUME 6). The units differ in where they flatten, ~0.6 V to not at all
(`improvements.md`, Known inaccuracies); which part sets it isn't known, so SERVICE has no row
for it (one was tried and taken out before release: Declined, 2026-12-12).

**ACCENT's law (model 3, 2026-12).** Model 2's 16-84 % was fitted to the accents' level with
RESONANCE at 0 (Din Sync's every-knob-0 set, Adolf's A1-A5) and every unit at the shipped VCA. A
user's unit, recorded at every ACCENT position with RESONANCE at 10 (the knobs read off a photo of
its panel), keeps rising to 10: its accent's sweep peaks at 434 / 477 / 570 / 663 Hz at ACCENT 7 /
8 / 9 / 10, model 2's at 471 / 609 / 696 / 696 (+4.2 semitones at 8, +3.5 at 9). Din Sync's unit
agrees where its set has RESONANCE up: with every other knob at 75 or 100 %, its accent at ACCENT 75 %
is 8.0 / 6.9 semitones darker than at 100 % over the first 150 ms, model 2's 5.3 / 4.0. Scored on
the three units' accents together, each against its own full accent and with its own VCA side held
(where it flattens; the user's unit's ~15 % more accent current): model 2's law 1.48, 5-95 % 0.69
(RMS, dB and semitones; 6-100 % 0.98, 10-95 % 0.78, 12-92 % 0.83, 6-90 % 1.02). Model 3's ACCENT track runs from 5
to 95 % of the turn. The user's unit's sweep peak is then 0.3, 0.3 and 1.0 semitones over at ACCENT
7, 8 and 9, and the knobs fitted to its earlier clip (ACCENT 8.3 under model 2's law) read 9.3 under
this one; the unit's panel photo shows ~9.5-10. Din Sync's accent at ACCENT 75 % (its first 150 ms
against the plain notes'), with the other knobs at 75 / 100 %: brightness −636 / −1560 cents against
the unit's −598 / −1572 (model 2 −364 / −1339), lift +4.1 / +5.0 dB against +4.5 / +4.4 (+4.7 /
+5.5). The cost is at RESONANCE 0: with every knob at 0, ACCENT 75 % lifts the accent +9.7 dB
against the unit's +10.6 (model 2 +11.9) and leaves it 480 cents brighter than the unit's (model 2
290; a spectral centroid over 150 ms, which hiss pulls up on a dark note: in whole periods from the note's start it is 2-9 dB darker at 0.5-4 kHz, docs/improvements.md); ACCENT 25 % lifts it up to 1.3 dB more than the unit (model 2 0.9). Din Sync's 400 notes score
3.71 → 3.80. The A/B scan's long-term spectrum, dB from the recording (model 3 before → after): Din
Sync's 175 scenes 4.12 → 3.88, Adolf's 34 4.17 → 4.03, the RE-303's 32 2.77 → 2.79 (two of its
ACCENT 8 scenes 1.0 and 1.6 dB further), acidvoice.com's and ADSR Sounds' unchanged. The same
user's RESONANCE at every position sits within 0.06 of model 2's track at 6-10 (it hardly rings
below), its top as flat (Q 5.03 → 5.17 from 9 to 10), so RESONANCE's law stays.

**Full RESONANCE (model 3, 2026-12).** Model 2's RESONANCE reaches the end of its track, and there
the plain notes rang longer than on all three measured units. Measured as each note's ring Q (pi ×
f × the decay's time constant, cycle by cycle over its first 46 ms, 92 ms for C1), with ours
rendered at four TM3 rings and read at the unit's ring frequency (at low cutoffs ours' Q climbs ~12 %
a semitone of ring, so an unmatched ring misleads): a user's unit (its RESONANCE 10, its own pattern,
the other knobs fitted) +5 %, Din Sync's (every other knob 0) +8 %, Adolf's L3-L6 (CUT OFF 0, 3, 5, 8)
+9 to +41 %; RMS 22 %. Model 3 stops RESONANCE's wipers at 97 % of their track at the end of the turn:
-3 %, -1 % and -12 to +13 %, RMS 7 %, the user's RESONANCE 7-9 unchanged or closer (-3 / -1 / -1 %,
were -3 / -1 / +7) and both gangs together (VR4-B's accent sweep too). Which part does it isn't known:
the end of a 50k pot's track at 1.5k would. Tried and dropped: Q21's β down (300 / 250, in its parts'
range) keeps the top of the range but takes the lower positions' ring down 33-51 % at 7; a flat cut
in the loop's gain, or Q21's tail current, the same at 7 with Adolf's still 10 % over; a stop at
94 %, 12 % under. What it changes elsewhere: the accent check (the three units' accents, "ACCENT's
law") 0.69 → 0.61, the user's sweep at RESONANCE 10 0.57 → 0.45 semitones RMS and Adolf's A6-A7
1.34 → 0.93; Din Sync's 400 notes 3.795 → 3.806 (the resonant peak 131 → 119 cents, level 0.45 →
0.53 dB); Adolf's resonant peak on L3-L7 77 → 76 cents RMS (CUT OFF 3-8 closer, at 10 now
0.2-0.8 semitones under, inside what TM3 trims). The A/B scan's long-term spectrum, dB from the
recording: Din Sync's 168 scenes 3.89 → 3.80 (23 closer, 5 further), Adolf's 13 + 21 3.56 → 3.42
and 4.32 → 4.05 (none further), acidvoice.com's 3.79 → 3.55, the RE-303's 2.79 → 2.69, ADSR Sounds'
5.94 → 5.86. The cost is the whistle at the top of the range: with every knob at 100 %, 4-16 kHz
stands 3-5 dB under Din Sync's (model 2 within 0-2; whistle-check 2.54 → 3.08, its all-100 % square
+0.8). Without model 2's loss at the top (`resLossI`) that comes back ~1 dB, but Din Sync's 168
scenes go 3.80 → 3.85 (21 further) and ADSR Sounds' 5.86 → 6.09, so the loss stays.

**The VCA's turn-on click (model 3, 2026-12).** Every unit's plain notes open with a tick: a burst
at 5-16 kHz about 0.2 ms long at the onset, at every CUT OFF, so even where the filter passes no
highs (`private/tb303/reference/units/tools/clickscan.py`: that band from 0.5 ms before each note's
own onset to 1.5 ms after, against the note's whole band 15-25 ms in). The model had nothing there:

| Unit | CUT OFF 0 | 25 % | 50 % | 75-100 % |
|---|---|---|---|---|
| Din Sync's: real / without / with | −41.6 / −55.8 / −40.7 | −41.8 / −57.5 / −41.4 | −44.2 / −54.4 / −42.4 | −38.9 / −57.0 / −40.2 |
| Adolf's | −44.8 / −55.9 / −42.6 | | −47.7 / −55.7 / −44.5 | −46.3 / −53.1 / −46.5 |
| The RE-303 | −43.1 / −53.1 / −42.5 | | −42.4 / −49.7 / −43.8 | −40.4 / −49.0 / −43.5 |

Whittle met it in the Devil Fish (his ECO-07): a "small mid-to-high frequency click" heard with
nothing coming out of the filter, which "occurs inside the VCA chip when there is a sudden positive
change in its control signal on pin 1"; his fix damps pin 1 (10 M from +12 V, 220 k and 0.1 µF to
ground) and raises it from 0 to ~0.26 V between notes. SPICE's transistor-level BA662 makes the
same spike at the same moment: as I_ABC leaves zero (~0.1 µA), pin 6 jumps +2.9 mV for ~20 µs,
while the −IN side's NPN Wilson mirror charges its input node and the +IN side's current has
nowhere to go but out. Its area, the node's charge, is what the 5-16 kHz band hears; SPICE's generic
devices give about a tenth of the units'. Model 3 adds the nodes (Blocks, "VEG and VCA"), sized to
the three units together: 20 pF on the PNP mirrors' node and 7 pF on the NPN mirror's (a few times
the generic devices' capacitance, for a 1980 process's large devices), and a leak of about a
nanoamp (1 GΩ). Without the PNP node the click is right at CUT OFF 0 but ~0.3 ms wide and lost at
high CUT OFF; without the leak a pattern's notes find their nodes still charged and click 4-7 dB
under the units', which click as much in a pattern as on a single note. Not the chip's input
offset turned into a step by I_ABC (the other way an OTA clicks): a TB-303's selected BA662A
measures 30 µV (Open Music Labs), and even the data sheets' 3 mV maximum gives a burst 10 dB
short and 1 ms late, after I_ABC's ~1 ms rise. The nodes don't move a note's timing or its attack
(each note against its recording's, within 0.1 ms and 1 dB of the model without them); the CPU is ~4 % more.

**CUT OFF from the start (model 4, 2026-12-17).** Model 2's CUT OFF track starts 18 % into the turn,
fitted to recordings at 0, 25, 50, 75 and 100 %, which can't tell a dead start from a slow one: over
the first 18 % nothing moved. A unit recorded at every dial position (Kai Tracid's, CUT OFF 0-10 at
RESONANCE and ACCENT full, ENV MOD 0) opens from 0, its resonance at 285, 311 and 374 Hz at 0, 1 and
2. Model 4 gives the pot's first quarter a segment of its own (`Calibration::cutoffDialStart`),
straight from the stop to where the track is at 25 %: every position from 2.5 up plays as before,
and no recorded unit's score moves. Factory's resonance at CUT OFF 0, 1, 2 and 2.5: 449, 484, 518 and
533 Hz (model 3: 449, 449, 468, 533). Two segments alone can't open from 0 and keep the rest: the
best such law misses model 3 at 2.5-10 by 73 cents RMS (180 at 2.5), and the measured unit's pot
shape puts Din Sync's plain notes 1.28 dB off where their own law gives 0.53. So each unit keeps its
law above 2.5 and they share the first segment (the RE-303's ends at 2, where it is recorded on its
track). Sessions saved with model 3 load as Factory v3.

**The accent sweep.** Over an accent's first ~40 ms the resonant peak climbs as C13 charges
through D24, R46 and VR4-B (circuit.md §5.5). On acidvoice.com's "303_60" (RESONANCE and ACCENT
100 %, ENV MOD 0), at the settings that match its plain notes (FULL CUT OFF 2.05 kHz, CUT OFF 51 %,
DECAY 65 %, VOLUME 1), every accent topped out 1.3-2.3 semitones under the real unit's: A#2
~1310 Hz against 1420, A#1 ~1410 against 1600, the second of two accents in a row 1680 against
1850. The climb started the same and stopped short. Din Sync's accented notes are short the same
way where the accent's own sweep dominates (ENV MOD or DECAY at 25 %): 200-760 cents over the first
60 ms. A larger C62 (a slower MEG on accents) closes it but slows every short decay too (score
4.97-5.50 at 1.15-1.45 µF). VR4-B 25 % under its 50k (37.5k; carbon tracks are ±20-30 %) charges
C13 faster instead: acidvoice.com's accents now top out within −70 to +30 cents of the real ones
(mean error over each accent's first 60 ms 160 → 68 cents, its plain notes 108 → 86), Din Sync's
accented notes' resonant peak over their first 150 ms 200 → 180 cents, and the score 4.885 → 4.890.
The climb still gets halfway 2-3 ms sooner than the real unit's (10 / 13 ms against 13 / 15 ms on
A#2 / A#1), inside the measurement's resolution of one period.

**A second unit.** acidvoice.com's accent tests (`tools/compare/acidvoice_check.py`): the first
note of each clip holds a steady resonant peak, 702 Hz at CUT OFF 60 % and well above the fitted
unit's at 100 % (RESONANCE 100 %, no env mod). The fitted unit gives 622 Hz (-208 cents) and 1.4
kHz: Din Sync's unit tops out much lower than acidvoice's (its cutoff sweep with everything
else at 0 matches the fitted unit within 50 cents at every position, including 100 %). Whittle
gives ~2.5 kHz as the typical stock maximum. Units spread this far; TM3 moves the whole cutoff
law, not the top alone, so the FULL CUT OFF control (VR3 CUT OFF, under PARTS in SERVICE) sets the top,
1.2 to 3 kHz of ring at full CUT OFF: the CUT OFF pot's share of its track at mid rotation (TM3
holding cutoff centre) that reaches it, from a table of the model's own top against that share
(`fullCutOffHz`), within ~1 % in the running voice. Model 1's fitted law (21.5 %) gives 1.35
kHz at its 2.5 ms. In model 2 at the factory's 2.0 ms: the fitted law (24.2 %) 1.85 kHz;
the A law's printed 15 % 2.4 kHz (the PARTS row's tick); Whittle's typical ~2.5 kHz
takes 13.8 %, 3 kHz 8.8 %. Model 1 shipped at 2.3 kHz, a
typical unit's; model 2 ships 2.3 kHz too, at TM3 2.0 ms (the fitted unit's own law gives 1.85 there;
as fitted it reaches 1.37, Adolf's 1.42). `tb303render --unit` starts from the fitted unit.

A lower share at mid steepens the whole upper half of the pot, not only its end: at 2.5 kHz,
CUT OFF 60 % rings ~1040 Hz on acidvoice.com's "303_60" settings, where that unit's resonance
sits at ~700 Hz (ours at CUT OFF 54 % matches it). That unit is like
Din Sync's at 60 % but reaches more than twice as high at 100 %, which no single law of this kind
gives; comparisons with it set CUT OFF where its resonance is.

- Pitch: the real unit plays C2 + 5 cents (TUNING not stated); the comparison leaves TUNING centred.

## Open points

- The BA662 is modelled from Open Music Labs' reverse engineering of an original chip and its
  clones' data sheets (Alfa AS662, Rohm BA6110), not Rohm's own data. Its least certain figure is
  pin 1's diode drop (±0.04 V), which sets how much accent Q31 diverts (±0.5 dB) and, against
  Q31's V_EB, how fast the VCA opens: the unit takes it from the real attack. Its output swing
  is fitted too (a fifth of the reverse-engineered chip's), and the reason isn't known. Q32's β (the
  2SC945's rank is not known) sets how long it holds the VEG.
- TM3, Q21, the MEG peak, DECAY's pot and the pot laws come from the fit to Din Sync's unit; the
  other trims are on the service notes' spec. SERVICE turns all six; the ranges of TM1, TM2 and
  TM6, and where 2 ms falls in TM3's travel, are assumptions ("Service trimmers").
- One documented unit is not the spread: a second set of recordings at known settings (above
  all full CUT OFF with resonance and no env mod) would show how typical Din Sync's unit is.
- **Accented low notes have a notch the model doesn't.** On both real units, accented notes low
  in CUT OFF with no resonance lose a band around 260-330 Hz: acidvoice.com's accented A#1s at
  CUT OFF 0 (eight notes, all alike) have their 5th harmonic (291 Hz, a D) 16 dB under ours and
  the 10th-11th 7-8 dB under, against the 3rd, 6th and 12th (Fs) within 2-6 dB: ours has a D in
  it where the real one has an F. Din Sync's accented C2 at CUT OFF 0 dips at the 4th-5th harmonic where ours
  dips at the 6th. Plain notes match, and so do accented A#2s, whose harmonics fall between the
  notches. Notches ~300 Hz apart point at something about 3 ms long in every cycle of an accent,
  or a once-a-cycle wobble of the VCA's gain, on accents only. Nothing in the circuit as
  transcribed is that strong: the BA662's control mirror sees the input signal at ~0.05 % of
  I_ABC, the 5.333 V reference and the 12 V rail are regulated and decoupled, and the accent
  network (C36 with R119, R120: 0.5-1.5 ms) is fed only from the MEG. Tried and ruled out: the
  filter's cutoff and resonance (matched), a hotter VCO into the ladder, BA662 input overdrive
  (squashes plain notes 1-3.6 dB), the BA662's swing (fits the accents' peaks, not this), IC12-A's
  on-resistance (2 kΩ fixes the accent's brightness at full ACCENT, +98 → +20 cents, but not the
  notch, and the score gets worse). Wanted: recordings of single accented low notes, CUT OFF 0,
  RESONANCE 0, ENV MOD 0, ACCENT 25/50/75/100 %, at two or three pitches, from any unit.

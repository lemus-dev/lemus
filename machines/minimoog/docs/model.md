# The model as built

Every analog board runs from its netlist (`core/netlists/*.cir`, transcribed part by part:
`docs/circuit/`), solved sample by sample by the house circuit solver (`core/circuit.*`, the TR-909's:
the nodal DK method, Gummel-Poon BJTs without charge storage, trapezoidal companions, linear mode).
The oscillators are the exception (below). `core/board.*` wires the blocks together.

## Blocks and rates

| Block | Netlist | Rate | Notes |
|---|---|---|---|
| Keyboard circuit, GLIDE, PITCH wheel | `kbd.cir` (`keyboard.cir` with the string as the pitch bar's source) | host | the lowest key's tap voltage from 8.47 mA x 10 Ohm a key; contacts as controls; trigger contact 2 ms after the pitch contact |
| Contour generators | `contour.cir` | host | |
| Noise generator | `noise.cir` | half the internal rate | runs only while the MIXER's NOISE or a modulation switch with the noise end of MODULATION MIX takes it |
| Oscillators' control path: summer, scale divider, exponential converter, references, RANGE string, octave buffer | `oscctl.cir` (from `oscold.cir`), one per oscillator | internal | Qa's collector is the core's ramp (an input); its current is the output |
| Oscillators' core and waveshapers | `core/vco.*`, a block (below) | internal | |
| Oscillator 3's reverse sawtooth (Q37) | `revsaw.cir` | internal | runs while its WAVEFORM switch selects it |
| Modulation mix, MOD wheel | `modmix.cir` | internal | runs only while OSCILLATOR MODULATION or FILTER MODULATION is on (its load on oscillator 3 is static) |
| Filter board: MIXER, control sum, expo, ladder, buffer | `filter.cir`, partition vcf | internal | |
| Filter board: VCA, outputs | `filter.cir`, partition vca | internal | |
| A-440 | `filter.cir`, partition a440 | internal | stepped while on, and until settled after |
| PHONES amplifier, EXT SIGNAL INPUT, pre-amplifier, OVERLOAD lamp | `ext.cir` | internal | runs only while something is in EXT SIGNAL INPUT: the feedback cable, the host's audio (below) |

The internal rate is the host rate times 2^k, at least 170 kHz (176.4 or 192 kHz at 44.1/48 kHz),
decimated by half-band FIRs. Host-rate and half-rate signals are interpolated linearly to the
internal rate. Partitions exchange their cut nodes (R2 between the buffer and the VCA, the A-440's
output) a sample apart: the partitioned board against the whole netlist, a held note through
filter and contours, within 0.15 dB of envelope.

CPU (Apple Silicon, 48 kHz): a held note on two oscillators about 47 % of a core; the vcf partition
is most of it (1 us a step: all of it in linear mode, 0.53 rank updates a step). A loud 2'
sawtooth with the filter wide open, 89 % (271 % on the dense solve). Three oscillators at full
VOLUME with EMPHASIS at 10, 80 %: it was 127 % while a linear run had only to outlast 16 samples to
count as paying (the solver's `kLinPays`). There the vcf left linear mode every 20 samples or so,
and each return cost a linearisation of about 80 us, 40 of its Newton steps; now 48.
Driven hard it does full Newton every step; the vcf and vca partitions solve it on the sparse nodal
system, the dense solver's iterations at a quarter of the cost (docs/solver.md). So do the contour
generators (since 2026-11-24, for their guarded Newton's cost at a switch) and the EXT channel (half
the dense solve's time with the PHONES-to-EXT cable screaming).

**One thread** (since 2026-11-28). Everything above the filter board only feeds it: the keyboard
circuit, the contour generators, the drift, the noise generator, the oscillators and the modulation
mix take nothing back from the filter board, the A-440 or the EXT channel. Each host sample runs them
first (`Board::hostStep`, a host sample and its internal samples, into records the filter board
reads), then the filter board. From 2026-11-24 they ran on a worker thread a few samples ahead
(`core/ahead.h`, removed), the same to the bit; a plugin's own helper thread misses deadlines in a
host that doesn't hand it the host's audio workgroup, so the board runs on the host's thread alone.
The three noise generators (the noise source, the oscillators' noise and drift, the filter board's
hiss) are separate streams.

## Oscillators

The old board's core is a reset sawtooth: Qa's current discharges C1 (0.01 uF) from its top (Q10
saturated) to the Schmitt trigger's trip, Q10 dumps it and holds it until the trigger lets go.
Our solver can't run that discrete Schmitt trigger and Q10's nanosecond dump (osc-old.md section 9:
ngspice resolves it in nanosecond steps), and a sample-by-sample sawtooth would alias anyway. So the
core and the waveshapers are a block, `core/vco.*`, built on what the netlist gives:

- **The charging current** is the netlist's: `oscctl.cir` runs each oscillator's summer, scale
  divider, exponential converter (CA3046 Qa/Qb/Qc, IC3's reference loop, R42's high-end feedback),
  the -5 V and -4 V references, the RANGE string and the octave buffer, with Qa's collector held at
  the block's ramp voltage, so Qa's Early effect over the ramp's 4 V comes through.
- **The static transfers** come from the netlist at start-up (`VcoShape::get()`: `oscamp.cir` and
  `oscshape.cir`, oscold.cir's parts, through the solver): x = 2.0345 ramp + 3.906 V (straight to
  1.2 mV); the sawtooth 0.522 x; the triangle a table of x every 10 mV from -8 to +5 V (its fold:
  slopes -0.900 and +0.902, soft over about 0.35 V near x = 0); the rectangle's Schmitt trigger,
  falling at x = -pw + 0.002 V and rising at x = -pw + 0.415 V (slow sweeps).
- **The reset**: the trip at x = -4.125 V (C1 -3.95 V; ngspice), the ramp back to its top
  (-0.0135 V) and held for the dead time, 0.33 us (ngspice with the parts' DC models: their charge
  storage, which sets the real dead time, is being characterised).
- **Band-limiting**: each event (the trip, the triangle's fold, the rectangle's edges, the end of
  the dead time) is placed at its exact time within the sample and corrected with a windowed-sinc
  BLEP or BLAMP (`core/blep.h`, +-8 samples at the board's rate, pass band to 0.45 of it): a 5 kHz
  sawtooth's aliases at -64 dB against -30 naive. The tables hold the smooth band-limited step and
  ramp; the naive corner is taken off exactly (interpolating across the step's own jump put a
  wrong correction on about one event in 128: a one-sample spike, read as 0.3-1 us of jitter).
- **The WAVEFORM switch**: the sawtooth and triangle pins as sources behind their resistances, the
  panel's R30P 47K / R31P 10K between them on oscillator 1 (R36P/R37P on oscillator 2: the shark
  tooth at their junction, and each pin bleeding a little of the other; oscillator 3 has none,
  Table 7-2), the rectangle pin behind 2.67K (low) or 4.7K (high); the
  selected one loaded by the VOLUME pot and its 33K into the mixer (25K at 0 to 14.2K at 10).
  Oscillator 3's is loaded as well by R23 24K into the MODULATION MIX network (24K to 40K with
  that knob), up to 0.7 dB off its level. The load hardly moves the pitch: x's transfer changes by
  about 24 uV between the positions.

**Against real units** (C3, the filter open, mixer VOLUME 5; recordings/index.md):

| Wave | Model | Real |
|---|---|---|
| Sawtooth h2-h10 | -5.9 -9.2 -12.4 -13.8 -15.3 -17.6 -17.8 -18.9 -20.5 | SN 5529 (Legowelt): -6.3 -9.9 -12.4 -14.2 -15.7 -16.9 -18.0 -18.9 -19.7 |
| Triangle h3 h5 h7 h9 | -19.5 -28.8 -35.7 -39.3 | SN 5055 (Doty): -20 -29 -35 -40 |
| Triangle h2 | -38.1 at the oscillator's pin; at the output -35.2 (MIXER 2) to -32 (MIXER 5), flat from F3 to A#7 | SN 5055: -40/-41 from F3 to A#7; SN 5529: -36.2 to -37.3; #37 (1971 board): -30 |
| Shark tooth h2-h5 | -19.2 -18.3 -25.9 -26.3 | SN 5055: -21 -19 -27 -26 |
| Square odd h3-h9 | -9.2 -14.1 -18.4 -20.4 | SN 5055: -10 -14 -18 -20 |
| Square even | -23.3 to -24.5 | SN 5055: a steady -26 |
| Wide rectangle h2-h10 | -4.5 -17.5 -14.9 -12.1 -18.1 -25.6 -16.6 -18.9 -47.7 (duty 0.299-0.304) | SN 5055: -5 -19 -14 -12 -20 -23 -16 -20 -35 (0.30); #37 (1971 board): 1/3; seven restored units 0.304-0.326 |
| Narrow rectangle | duty 0.185-0.187 | SN 5529: 1/6; SN 5055: 1/5; #37: 1/4; seven restored units 0.190-0.229 |

The rectangles' widths (2026-11-24): the width voltage reaches Q11 through the panel's divider, whose
own resistance (1.275K, 1.875K) sits in series with R1 43K, so the width moves the thresholds 2-3 %
less than an ideal -1.5 or -2.5 V would. The block model had the ideal voltages (wide 0.296, narrow
0.176, both below every unit measured); it now sweeps `oscshape.cir` with the divider at each width
(within 1.3 mV of ngspice). Each rectangle's shift from the square (wide 0.175-0.180, narrow
0.292-0.294) now falls inside seven restored units' (0.154-0.180, 0.251-0.295).

The triangle's second harmonic sits inside the real units' spread at low MIXER levels and up to
6 dB above SN 5055's at higher ones (the recordings' levels aren't known). Two parts of the circuit
make it:
- **The oscillator** (-38.1 dB at its pin): its lower corner falls at 49.65 % of the period at C3
  (49.4 % at the top of the range), and its two peaks differ by 0.115 V (1.62 V just after the
  reset, 1.74 V just before), because x (+3.95 to -4.21 V with the reset's charge storage) is
  centred 64 mV below Q2's fold. The parts' tolerances cover that: 1 % in R3/R29 alone moves the
  fold 47 mV.
- **The filter board** adds an even-order term that grows with the MIXER's level (at the filter's
  output: -35.7 dB at MIXER 2, -32.9 at 5, -27.8 at 10). Its likely source is the output buffer:
  R20 100K against R24 220K (Fig. 9-11 and the parts list for these serial numbers; dwg 1446 of
  1970 has 220K for both) hold the Q7/Q5 pair 19.5 mV off balance (ngspice; 1.5 mV with both
  220K).

**Oscillator 3's reverse sawtooth** (its WAVEFORM switch's second position, `revsaw.cir`, run
while it is selected): Q37 is a shunt stage on a decoupled +10 V rail. Its collector is the rail's
node (R164 330 and C10 2.2 uF, R165 2.2K into it), R175 68K feeds the collector back to the base,
R171 33K brings the sawtooth in, R182 390K pulls the base to -10 V, and 7B is tapped off the
collector by R172 7.5K / R176 18K. Fig. 9-3, the 1972 drawing and the new board's Q20 all draw it so
(the first transcription had the collector on 7B, a stage that saturates). Into its load it runs
-1.7 to +1.8 V (the drawing: "+1.7 To -1.7V LOADED"), bowing 2 % of its swing as Q37's current
falls toward the reverse ramp's top. R171 loads oscillator 3's sawtooth pin too (33K to Q37's base,
near 0.58 V: 1.97 V instead of 2.06 V at the top). With OSC. 3 CONTROL off, FREQUENCY fully
counterclockwise on LO it clicks every 4.0 s (SM 5.36: two to five seconds), and LO's top (12.9
Hz) overlaps 32's bottom (6.6 Hz).

**Oscillator 2's FREQUENCY** (Fig. 9-3, traced: the R95/R87 line crosses IC4's summing-node line
with no dot and turns down into pin 3): the knob (R4P 5K, +10 V at its counterclockwise lug 1, R35P
5.1K to ground under lug 3) through R95 220K into IC4's + input, where R94 1K comes from -5 V, with
R87 91K from there to -10 V. A higher 12A lowers the pitch: clockwise raises it, -8.1 / +8.1
semitones about the knob's mid (the operation manual: "as much as a major sixth"). The trims are
fitted with the knob at mid.

**Oscillator 3's FREQUENCY and OSC. 3 CONTROL** (Fig. 9-3, its lower left, traced line by line;
the 1972 drawing 08-001 agrees):
- Its bend, TUNE, keyboard, MOD and EXT inputs and its frequency trimmer (R109 + R108, whose foot
  runs up to the -10 V line) meet on a bus that leaves the board at 16A "OSC 3 SUM" and comes back
  to IC6's summing node at 15A "OSC 3 CONTROL SW" through SW2's second pole. Off, the bus is cut
  off: the oscillator keeps only its RANGE (R179), the high-end feedback (R142) and IC8.
- **IC8** (741) sums the FREQUENCY knob's wiper through R181 51K, and through R180 15K as well when
  OSC. 3 CONTROL is off (SW2's first pole joins 10A to the wiper; the new board's text says the
  same of its R96/R97), with R170 15K feedback and R162 3.01K from +10 V. Its + input is at 7.51 V
  (R150 1K from +10 V, R155 3.01K to ground: R155's foot is the line that also feeds IC9's pin 7,
  and it meets ground at Q38's collector, C14 and R174). Its output reaches the summing node
  through R143 51.1K.
- The knob's centre (7.52 V) sits on IC8's + input, and R162 puts IC8's output at -4.92 V, on the
  summing node's -5 V. So the knob's centre gives the same pitch in both positions, and the switch
  only changes the knob's range (x4.4).
- R163 and R156 33K from +10 V onto the MOD and EXT lines feed the DC the three oscillators' 51.1K
  inputs draw to their -5 V summing nodes (0.30 against 0.29 mA): a source of some impedance on
  those lines isn't shifted by them. Left out: MOD's source is under 1K.
- In the model: FREQUENCY, on, +-8.4 semitones (56.2 / 92.0 / 147.2 Hz at low F, 8'); off,
  -3.13 / +2.58 octaves about 230.6 Hz at 8' (26.3 to 1376 Hz; the new board's drawing gives
  "+-2.75 OCT"). The clockwise end is the softer one: the pot's 2.5K there against the feed
  resistors. IC8 inverts, so the pot's clockwise end is taken to be its R41 end (its lugs weren't
  read; osc 2's knob, which enters without an inversion, has +10 V clockwise).

**Oscillator calibration** (`tools/service/calibrate.py --osc`, SM Table 5-3, updated for serial
numbers below 10175): at 4' the four A's 220.01 / 439.53 / 878.55 / 1760.16 Hz (oscillator 2, its
FREQUENCY at mid: 220.01 / 439.53 / 878.55 / 1760.17; oscillator 3, its FREQUENCY at mid and OSC. 3
CONTROL on: 220.01 / 439.49 / 878.46 / 1759.96).

**The reset with the parts' charge storage** (oscold.cir in ngspice with `models-dynamic.cir`, the
switching parts' capacitances, transit and storage times from their data sheets; the solver can't
take them): against Qa's current (1 uA to 1.2 mA), the dead time 1.38 us falling to 1.06 us, C1's
trip -3.986 to -4.086 V (the Schmitt trigger's reaction), its top +0.022 to -0.008 V, its step as Q10
lets go 0.1-0.7 mV: tables in `core/vco.cpp`. At each reset x overshoots to 4.39 V and settles in
0.8-2.9 us, and the triangle dips to -0.19 V for 0.15 us: as impulses of -0.74 uVs (sawtooth pin)
and -0.21 uVs (triangle pin) at the trip. The rectangle's rising edge comes 4.45 us after the trip (the square selected; 4.7 us with the sawtooth).
Halving the 2N4402's storage time cuts the dead time 0.28 us: these dead times are upper bounds, and
the calibration absorbs most of what they move. The WAVEFORM switch's position moves the pitch: the
OSC VOLUME pot's track on the selected pin loads x (oscamp.cir has every load per position).

## Calibration

The filter board's trims, set by `tools/service/calibrate.py` running the service manual's
adjustments in its order (5.12 REGEN CAL, 5.13 RANGE, 5.14 SCALE) until they settle (three rounds):

| Trim | Set to | By |
|---|---|---|
| R39 RANGE | 0.3917 | SM 5.13: EMPHASIS 10 at CUTOFF -1.1 oscillates at 440 Hz |
| R73 REGEN CAL | 0.6113 | SM 5.12: regeneration from EMPHASIS 7.75 (7.5-8.0) |
| R49 SCALE | 0.3794 | SM 5.14: KEYBOARD CONTROL 1+2 tracks the A's an octave apart |

**The EMPHASIS pot's law.** R14 is "50K ccw audio" (wiring.md); its law isn't published. A law of
two straight segments (the solver's `c<mid>`) can't reach the 7.5-8 threshold with REGEN CAL in
range. A reverse-log law, `r0.1` (the share an exponential of the rotation, 10 % of the track from
the clockwise end at mid rotation: a standard C taper), fits two independent facts at once: a
calibrated unit's threshold at 7.75 needs REGEN CAL 0.61, in range; and with REGEN CAL lower (0.35),
the same law gives a unit whose regeneration starts at 9 and dies at 150 Hz at EMPHASIS 10, which is
what Reid measured on his (s/n 11235; papers/DIGEST.md). The solver's pots got the law for it
(circuit.h, `l<mid>` / `r<mid>`). The contours' pots' type J law, mirrored (the same family, "Pots"
below), was tried and rejected: REGEN CAL 0.53 reaches the 7.75 threshold, but a unit set for
Reid's threshold of 9 barely self-oscillates at EMPHASIS 10 (r0.1: dies at 172 Hz).

**Against real units: the filter** (2026-10-26; recordings/index.md, measured from the free
recordings). A static sweep of CUTOFF on a C4 sawtooth (osc 1 at 10), with the resonant bump
measured as each harmonic's highest level against its level at full CUTOFF:

| EMPHASIS | | model | Leicht unit A | Leicht unit B | Alamo #37 (50 %) |
|---|---|---|---|---|---|
| 12 o'clock (5) | h1 at full CUTOFF re EMPHASIS 0 | -6.1 dB | -5.4 | -2.5 | -4.4 |
| | bump | +4.9 to +5.3 dB | +7 to +8 | +1 to +2 | +2 to +3 |
| | harmonic n at the peak, re h1: n2, n8, n32 | -2.6, -14.0, -25.4 | -3.7, -11.5, -26.3 | -3.4, -15.5, -27.7 | |
| 3 o'clock (8) | | self-oscillating (threshold 7.75), h1 -13.5 | on the edge (period doubling), h1 -9.7 | self-oscillating, h1 -13.8 | |
| 10 | h1 | -19.6 | -20.8 | -14.1 | -17.4 |

The model sits inside the units' spread. Like all three units, it loses less passband than an
ideal ladder with the same peak (+5 dB: ideal -8 dB, the model -6.1).

Self-oscillation:
- **Level.** At EMPHASIS 10 the model's tone is 0.7-1.9 dB below an open EMPHASIS 0 note. The real
  units: Alamo 1-1.5 dB below, Leicht 1-4.
- **Purity.** Measured just above the threshold, the model gives h2 -36 to -42 and h3 -47 to -62
  dB. At full EMPHASIS it gives -28 and -31 dB. Real units: BMF -37 to -42 and -51 to -53, Doty -34 to
  -39 and -49 to -53, synthpro -41 to -46 and -42 to -47.5; at a stated full, Leicht's free tone
  -34 to -39 and -36 to -43 (upper bounds). Eleven more (2026-11-24, EMPHASIS not stated): h2 -29.4
  (a December 1974 unit) to -51.9, h3 -34.3 (SN 5322, its chain coloured) to -45.8: the model's h2
  at full is at the edge of the units, its h3 3 dB past the most distorted.
- **Level against the A-440.** The model's tone at full EMPHASIS sits 11.6 dB above the A-440's;
  the units 6 to 16.6 dB.
- **Where full EMPHASIS's harmonics come from.** At the filter's buffer (`o`) the tone has h2 -30
  and h3 -43.5 dB, as clean as the real units. The VCA's output pair Q12/Q17 adds them. That pair
  has an 8 mA tail and 8.2 ohm emitter resistors into R29 680. The tone swings its output node
  2.1 V peak about 3 V, and h3 rises from -47 to -31 dB there. An open sawtooth at MIXER 10
  swings the same node from 1.0 to 6.0 V, near its ceiling.
- **Open.** Either the real output stage has more headroom (its tail current, or Q21's from the
  rear's loudness input) or the real ladder's tone reaches it lower. A scope on pin 21 at full
  EMPHASIS would settle it.

## Pots

The panel's audio pots are Allen-Bradley type J (Moog 925-040294: the 1M ATTACK, DECAY and EXTERNAL
INPUT VOLUME, the 50K MOD wheel; the 50K EMPHASIS is its reverse). No maker's curve is free, but
the panel prints one: the four ATTACK/DECAY TIME scales put 10 ms, 200 ms, 600 ms and 1 s at
rotations 0.103, 0.198, 0.397 and 0.603 on one straight line, and 1, 5 and 10 s at 0.603, 0.724 and
0.866 on another 17 times steeper: an element of two resistivities after a dead band. The solver's
`j<x0>/<at>/<share>` law: nothing to 0.098 of the rotation, 6.8 % of the track at 0.61, straight to
the end (0.014 decades rms against the scale; the two-segment `a0.15` it replaces was out by a
factor of 3.3).
- **ATTACK, DECAY** (`contour.cir`): the loudness attack reaches its peak in 17 ms, 160 ms, 0.46 s,
  0.77 s and 3.8 s at the scale's 10 ms, 200 ms, 600 ms, 1 s and 5 s; 11 s at full. The scale reads
  about 1.4 times the nominal parts (it fits a 1.2M pot, as these often measured, and C5 22 % high,
  within its +50/-10 %); the model keeps the nominal 1M and 10 uF.
- **EXTERNAL INPUT VOLUME** (`ext.cir`): the same law.
- **MOD wheel** (`modmix.cir`): the wheel turns R1402 through its first 90 degrees, so it does
  nothing for the first 32 % of its travel, then rises straight to 1.41K (the drawing: "1.2K").
  PROVISIONAL: where the wheel's back stop falls on the pot.
- **EMPHASIS**: `r0.1` (above). **GLIDE** (5M, "No. 1 taper", another family): `a0.15`, a guess.

## Oscillators' noise and drift

From the circuit (ngspice `.noise` and AC analyses of `oscctl.cir`; a cent at IC1's input is 13.5
uV):
- **Fast** (with the hiss): each summer's 741 input noise, 20 nV/sqrt(Hz) at IC1's + input
  (independent per oscillator), and the -10 V rail's, about 0.7 uV/sqrt(Hz) from the regulator's
  1N821 (the same on all three: the rail sets the -5 V reference, the RANGE string and the expo's
  bias). White frequency noise about 2.5e-6/sqrt(Hz): 0.11 us (0.05 cent) a cycle at C4, as the
  analysis predicts. The shot noise of Qa, the trip's noise and 1/f noise are smaller (the last
  levels off at 0.03 cent). Real units: SN 5055 (Doty) at or under 5e-6/sqrt(Hz) (YouTube's floor);
  SN 5529's plain one-shots (Legowelt) 20 times more, its vibrato patches about 2e-6.
- **Slow** (the drift; always on, no setting since 2026-11-24): temperature. The expo's scale moves 3.95 c/K an octave below its pivot (Qb's 99
  uA, about 2.5 kHz) where R20 doesn't follow it, IC1's offset drift +-0.4-1.1 c/K per oscillator,
  the trip's V_BE about +1 c/K; a few kelvin over a session is a few cents. Modelled as random walks
  pulled back to tuned, from tuned at power-on: a common offset (1.5 cents, 600 s), one per
  oscillator (0.5 cents, 600 s) and a common scale term (0.25 cents an octave below the pivot, 300
  s). About 0.7 cents rms after 30 s and 1.5 after 4 minutes: Doty's warmed-up SN 5055 moved 2.4
  cents in 4.2 minutes and stayed within 0.5 cent over 40 s; the Norlin manual's short-term
  stability spec is 0.25 % (4.3 cents). It never settles: once its spread is reached (10-20
  minutes) it goes on wandering about tuned for as long as the unit runs, and goes on while the
  processor sleeps (`Board::idle`, the same walks in closed form). Not modelled: warm-up after
  power-on (the manual's 30 minutes) and a cold room.

Each instance is its own unit: the hiss, the oscillators' noise and drift and the noise source run
from a seed of its own, a new one at each power-on (`Board::setSeed`), so two instances don't hiss or
wander alike. The tools use the fixed streams (`MinimoogProcessor::fixedSeeds`, `MOOG_SEED=0`; the
board alone always), so their renders repeat.

## Service checks

`tools/service/check.py` (docs/service.md), on the calibrated model:

| Para. | Model | Manual |
|---|---|---|
| 5.13 | EMPHASIS 10, CUTOFF -1.1: 439.9 Hz | 440 (RANGE) |
| 5.12 | regeneration from EMPHASIS 7.74 | 7.5-8.0 (REGEN CAL) |
| 5.13 | CUTOFF fully clockwise: 24.7 kHz, +1.0 dB | at least 16 kHz, within 2 dB |
| 5.13 | the lowest regeneration: 86 Hz | under 300 Hz |
| 5.14 | KEYBOARD CONTROL 1+2: the A's within +7 / -3 / 0 / 0 cents | three octaves (SCALE) |
| 5.15 | KEYBOARD CONTROL 1: high A 883 Hz | 880 +- 50 |
| 5.16 | +2.00 V into FILTER CONTROL: 1748 Hz | 1760 +- 100 |
| 5.17 | AMOUNT OF CONTOUR full: 34.7 kHz | 35 +- 10 kHz |
| 5.18 | 440 to 1760 Hz: 2.02 divisions | about 2 |
| 5.7 | A-440: 440.00 Hz, -7.6 dB (A-440 ADJ) | 440 +- 1 Hz, -8 +- 2 dB |
| 5.8 | each oscillator's triangle, MIXER 5, VOLUME full: -1.7 / -1.7 / -1.7 dB | 1 +- 3 |
| 5.10 | PHONES, its VOLUME full: -1.8 dB | -1 +- 3 |
| 5.11 | LOW MAIN OUTPUT: -32.3 dB | -30 +- 3 |
| 5.19 | FILTER MODULATION, oscillator 3's lowest square: 441 Hz low, 16.1 kHz high | 440; at least 2.4 kHz |
| 5.20 | filter contour: attack 13.6 ms to 7.0 s over the scale, falls in 1.9 ms; decay (to a half) 5.1 ms to 7.3 s; SUSTAIN 10 holds at 87 %, released in 11 ms | longer attacks, sudden fall; slow decays; holds; instant release |
| 5.22 | loudness contour: attack 16.5 ms to 10.7 s, falls in 1.5 ms; decay 4.5 ms to 6.5 s; holds at 87 %, released in 11 ms; DECAY switch on, DECAY at 1 s: released in 1.15 s | as 5.20; a gradual release |
| 5.23 | +2.00 V into EXT LOUDNESS: -8.6 dB | -10 +- 3 |
| 5.24 | the VCA open, nothing in the mixer: -72.8 dB | -65 at most |
| 5.24.1 | no trigger, 0 dB 1 kHz square into EXT LOUDNESS: -75.3 dB | -60 (2ND VCA BAL) |
| 5.25 | S-trigger, LOUDNESS SUSTAIN 10, the same: -74.9 dB | -55 at most (1ST VCA BAL) |
| 5.26 | -30 dB 1 kHz into EXT: the lamp lights at EXTERNAL INPUT VOLUME 8.73, the pre-amp's THD 0.14 % (HIGH OUTPUT 5.1 %); the mixer's noise at most -56.2 dB | the lamp before distortion; under -45 dB |
| 5.27 | NOISE at VOLUME 10: white -2.7 dB, pink -7.2 dB | -5 +- 3 (NOISE LEVEL) |
| 5.36 | OSC. 3 wide range: a click every 4.03 s; LO's top 12.9 Hz over 32's bottom 6.6 Hz | 2-5 s; overlap |
| 5.37 | OSCILLATOR MODULATION, oscillator 3's lowest square: 20.8 semitones (oscillators 1 and 2) | 13 to 23 |
| 5.38 | +2.00 V into OSCILLATOR: 1715 Hz from 440 (each oscillator) | 1760 +- 150 |

Fitted: the trimmers the manual adjusts (RANGE, REGEN CAL, SCALE, the VCA BALs, NOISE LEVEL, and the
oscillator board's, A-440 ADJ); the rest follow from the transcribed parts and
the data-sheet models. The VCA BALs: SM 5.24.1 then 5.25, each trimmer to the null of the square's
feedthrough (`calibrate.py --vca`; the output capacitor's slow settling taken out of the measure).
A cut in the runtime partitions had made the null shallow (-33 dB): the VCA's side of the A-440 is
now its output stage Q4 with R5, as on the board, not an ideal source.

**The A-440.** As Fig. 9-11 draws it, Q4 (the output buffer, 2N3392) has R1, "2.2 Megohm,
Selected" (Table 7-8; the drawing: 680K or 2.2M), in its collector. There it can't be a follower: it
saturates, and its base takes R5's 0.33 mA and R40's signal current off Q9's emitter. That raises
Q9's gain from 1.4 to about 3.5, the loop clips, and the tone runs at 386.7 Hz and +2.5 dB with h2
-9 dB re the tone, in our solver and in ngspice alike. No in-tolerance part brings it to 440 Hz
(R47 1 %, C13/C19 2.5 %). An earlier fit moved R47 to 41.8K and C13/C19 to 35.9 nF: 440 Hz at -6.7
dB, but with h2 -6.5 and h3 -16 dB at the output. With Q4's collector on the supply, as dwg 1443
(1971) has it through R1307 47 ohm, every other part as drawn gives 437.4 Hz (A-440 ADJ's range),
-8 dB and a near-sine. So the model takes that, fits nothing, and leaves where Fig. 9-11's R1 really
goes open.

| A-440 | Frequency | h2, h3 re the tone |
|---|---|---|
| model, R68 at mid | 437.4 Hz | -42.5, -33.8 dB |
| model, A-440 ADJ set (SM 5.7) | 440.00 Hz, -7.6 dB | |
| model, the plugin's default (A-440 ADJ set) | 440.00 Hz | -41.8, -33.5 |
| SN 5055 (Doty: "my a440 is not in tune") | 437.7 Hz | -44, -34 |
| a 1973 unit (TONELAB) | 440.2-440.3 Hz | -27, -39 |
| seven units just restored and calibrated (synthpro, 2023-2026) | 439.95-440.31 Hz | -33 to -46, -27.5 to -34.5 |
| the earlier fit | 440.06 Hz, -6.7 dB | -6.5, -15.9 |

## External input and the feedback cable

`ext.cir` is the rest of the audio path: the PHONES VOLUME pot and board 3's headphone amplifier
(Circuit 11), the EXT SIGNAL INPUT jack with EXTERNAL INPUT VOLUME (1M audio taper), the filter
board's pre-amplifier (Circuit 12, a gain of 201 set by R61/R63) and the OVERLOAD lamp's driver
(Q25 holding the output's peaks on C14, Q31/Q34 sinking the lamp). Against ngspice within 0.09 %.

The jack takes one plug: the owners' feedback patch, or the host's audio. The feedback patch, a
cable from the PHONES jack into EXT SIGNAL INPUT, is plugged in by clicking PHONES (or INPUT EXT.
SIGNAL on the drawn rear). The VCA's output then comes back through
PHONES VOLUME, the jack and EXTERNAL INPUT VOLUME into the pre-amplifier, and from its output (pin
17) into the MIXER's EXT channel a sample later (5 us at 192 kHz; the loop's own delay through the
boards' coupling is far longer). With the MIXER's EXT on and EXTERNAL INPUT VOLUME up the filter is
driven harder the louder the note: at 0.2, +4.5 dB and a thicker spectrum on a sawtooth; from about
0.5 the pre-amplifier clips and the OVERLOAD lamp lights. With the cable out the jack's normal
contact grounds the input, the block is skipped and the lamp stays dark, as on the unit. The loop
runs through the VCA, so it opens when the contour closes: release and sleep are unchanged.

The host's audio is the plugin's side-chain, INPUT EXT. SIGNAL (off until the host routes something
to it; read only then, its channels mixed). While it is routed and the cable is out it is a plug
in the jack: a source at the tip behind 600 ohm (as the tools' sine; against EXTERNAL INPUT VOLUME's
1M it hardly matters), 0 dBFS = 1 V peak, as the other machines' audio inputs. It reaches the
board's rate through the decimator's half-bands the other way (`core/oversampler.h`, Interpolator:
the first 32 odd taps a side, the rest 8): flat to 20 kHz within 0.0001 dB, images at least 100 dB
down, about 0.7 ms later at 48 kHz. With the cable in, the cable wins and the host's audio isn't
heard. Coming in (above -120 dBFS, EXTERNAL INPUT VOLUME up, the cable out) it keeps the board
awake with no key down: the OVERLOAD lamp follows it, and what leaks through the closed VCA. The
cost: the external input's block and the interpolators every sample, about 7 % of a core at 48 kHz
with a note held (`minimoogplugintest`, CPU).

The lamp (16ESB: 16 V, 40 mA) as its hot 400 ohm (no filament temperature); -UNREG at -20 V (the
transformer's 15-0-15 VAC gives about -18.5 to -20 V under load).

## Noise

The noise generator's two outputs carry the panel's real loads: the NOISE pot with R48 11K, and
the MODULATION MIX network. White's low-end roll-off follows the NOISE knob (high-pass at 41 Hz at
0, 134 Hz at 10). Against three real units' octave bands, white is within 0.4-1.7 dB below 250 Hz
(Freesound's two at NOISE 10, SN 5055 at 5) and pink within 0.2 dB (docs/circuit/noise.md).

The filter board's hiss is in the model, always on as on the unit (no setting since 2026-11-24;
the tools can run noiseless: `minimoogrender hiss=0`). An ngspice `.noise`
analysis of `filter.cir` (its transistors given 150 ohm of base resistance, which their data
sheets don't constrain) puts the floor at HIGH OUTPUT, VOLUME 10:
- VCA closed: 61 uV (-84.2 dBV, 20 Hz-20 kHz; -99.3 dBFS), white, whatever the MIXER, CUTOFF and
  EMPHASIS: most of it the second VCA pair (Q13/Q14's base resistance, R19/R23).
- VCA open, the filter open: 163 uV (-75.8 dBV): the VCA's input pair (R34, Q15/Q16), the buffer
  (Q5-Q8), the ladder's input (R54, R76 and REGEN CAL's leg, Q29/Q30), the second pair, in that
  order. EMPHASIS lifts it near the cutoff.
- Negligible: the oscillators' pins (30 dB under), the mixer's resistors, 1/f noise (under 0.1 dB
  A-weighted), the PHONES amplifier, the supply's ripple after the regulators (100/120 Hz 8-18 dB
  under the hiss).

Five lumped white sources in series with R54, Q8's base, R34, R19 and R23 reproduce that analysis
within 0.3 dB and run in the solver at the board's rate (the model: 64 uV closed, 162 uV open). With
the MIXER's EXT on, the external input's pre-amplifier adds its own (x201 on R66 100K and the
EXTERNAL INPUT VOLUME pot's wiper, 1.4-6.2 uV/sqrt(Hz) at its output): SM 5.26 asks for under -45
dB; the model gives -72 to -59 dBV, filter open.

Against real units: the service manual's "dynamic range of each amplifier: 80 dB" (the model: 81
dB from the largest clean output to the open floor). The SOS 2012 clips (24-bit, a vintage unit)
show a white floor 86.7 dB under a square-plus-sawtooth note between the notes; the model gives
88-91 dB under such a note at MIXER 5-10, so that unit (and its chain) is 1.5-4 dB noisier (about
what 300 ohm of base resistance would give). Legowelt's 16-bit samples have a floor set by his
chain. The recordings' hum (50, 150, 250 Hz: magnetic leakage or a ground loop) belongs to the
installations and isn't modelled.

**Sleep with the hiss**: the processor sleeps once the contours are at rest and the output's rms
has stayed at the closed floor (67 uV at HIGH OUTPUT at VOLUME 10, in proportion to VOLUME) for 0.1
s; asleep, it plays white noise at the rms just measured (the closed floor is white across the audio
band), so going to sleep can't be heard.

## Power

A new instance (a plugin load, a session's) is a unit that has been on a while: every circuit at its
operating point (`Board::prepare`), no thump, in tune at once, as the other machines load (since
2026-11-24; until then a load was a power-on). The POWER rocker, off and on again, is the unit
switched on (`Board::powerOn`). The rails are taken as up at once; what is heard is what the
capacitors do after that:
- **The filter board** (the vcf and vca partitions) starts with every capacitor discharged: the
  ladder's bias (C24 220 uF), the coupling and output capacitors charge, and HIGH OUTPUT thumps,
  about 2 V (0.32 of full scale) at 20 ms, gone by 0.3 s.
- **The oscillators** wait for the -5 V reference: C13 27 uF charging through R177 || R173 (5K,
  0.135 s). Until it passes about -4 V Qa's base sits above the trip level: Qa saturates, C1
  can't reach the trip and the oscillators stall (the solver can't follow the op-amps through
  that either, so they are held for that time, 0.217 s). Their control paths then start with C13
  at -4 V and the solver charges it on: the pitch comes in from below audio, A4 at 233 Hz at
  0.5 s, 433 Hz at 1.0 s, within a cent by about 1.5 s (the expo is that sensitive to the
  reference: 0.6 mV short is 6 cents).
- Not modelled: the rails' own rise, the contours, keyboard and noise boards (at their operating
  points; with no key down they are where a cold start leaves them), thermal warm-up.

The processor doesn't sleep until the reference has settled (about 2.1 s), so a power-on can't be
resumed later. POWER off silences the output and lets go of the keys.

The operating points a power-on starts from (`Board::reset`) cost 146 million instructions, 11 of a
held note's 128-sample blocks: each oscillator's control path 45 million (Newton from zero and gmin
stepping fail on its op-amps; gain stepping finds it, with seven failed steps of 200 iterations on
the way), the contour generators 11.5, the filter board's cut 14. While POWER is off nothing
reaches the board (no MIDI, keys, wheels or controls), so the processor works them out then, on a
thread of its own (the cold-start thread, as a firmware's boot thread), and the power-on is
`Board::powerOnPrepared`: the random streams from the new seed and the capacitors discharged, the
same to the bit as `powerOn` (plugintest checks it). Switched on again within that thread's time
(about 10 ms), the audio thread waits for it, or works them out itself if it hasn't started.

## Sleep

The processor sleeps once no key is down, the contours haven't moved 1 mV for 0.1 s and the output
has stayed at its floor ("Noise" above: the closed floor's hiss, which runs on while asleep; with
MAIN OUTPUT off, exact zeros). The oscillators' drift goes on while asleep. The floor is above the oscillators' bleed through the closed VCA
(-101 to -121 dBFS in the model, with the mixer's levels).

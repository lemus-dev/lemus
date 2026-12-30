# Pro-One model

What `core/` models, block by block, where each constant comes from, and what was fitted. The
circuit is `circuit/`; the firmware `firmware.md`. Marks: **[R]** read from the schematic or parts
list, **[D]** data sheet, **[T]** TM100A, **[F]** fitted (with what to), **[C]** chosen.

The analog board runs at 4x the host rate (176.4 or 192 kHz) and decimates with half-band filters.
Each block is solved from its circuit equations; the CEM chips, which have no transistor-level
decode, follow their data sheets.

## CPU board (`core/board.h`, `core/firmware.*`)

The 8021's ports as `circuit/cpu.md` wires them; our firmware (`firmware.md`). The DAC (AD558) is
taken as trimmed: code/12 V, C3 − C0 = 3.000 V at CV OUT [T 5-1].

## Keyboard CV and glide (`circuit/glide-cv.md`)

- The glide OTA (½ CA3280, no linearising diodes) into C141 .01 µF: dΔ/dt = −(I_ABC/C) tanh(Δ/2V_T),
  solved exactly per sample (sinh(Δ/2V_T) decays as exp(−I_ABC t/2V_T C)). Linear slew for large
  steps, exponential settling for the last ~50 mV [R, D].
- I_ABC from the Q105/Q106 PNP pair on R1164's 0.48 mA, Q105's base on the GLIDE RATE network
  (0–0.307 V): 0.24 mA at 0 down to ~3 nA at 10 [R]. GLIDE 10 takes 11.7 s for three octaves
  (TM: at least 3 s).
- AUTO: C149 couples −GATE into node N; D112 clamps it at +5.6 V [R].
- The 1 V subtractor (U115-7) is exact with the drawn ratios [R].

## Oscillators (`circuit/osc.md`, `core/vco.*`)

- CEM3340 exponential converter as machines/sh101 has it: f = I_REF/(10 V C_F)·exp(−V_B/V_T), V_B =
  R_S (0.572 V/R_T)(1 − I_C R_Z/3), with the comparator delay (1.1 µs per period) and pin 7's HF
  track [D, sh101 fit]. R_S 1.82k, R_T 5.62k, I_REF 15 V/2.21M, C_F 1000 pF [R].
- Trims as TM100A 5-2 sets them: SCALE for exactly 1 octave per 10 µA; HI TRIM to cancel the
  comparator delay to first order; OFFSET so A2 = 440 Hz at OCTAVE 1, FREQUENCY 0; OSC B's OFFSET
  to match OSC A with both FREQUENCY knobs at 0.
- **R123 = 270K** (parts list) rather than the drawing's 220K: only 270K lets OFFSET reach 440 Hz
  (`circuit/osc.md` 7.1).
- Waveforms band-limited (BLEP on steps, BLAMP on the triangle's corners): saw 0–10 V, triangle
  0–5 V [C: level], pulse from the comparator against pin 5 (0–5 V for 0–100 %).
- **R170/R178 = 110K** (parts list) rather than the drawing's 100K: with the PULSE WIDTH wiper loaded
  by 100K, only 110K puts 50 % between 5 and 6 on the dial as TM100A 1-3 says.
- OSC A SYNC: OSC B's wrap resets OSC A's core at once (Q101 pulling pin 10; the 2 µs pulse is not
  modelled).
- The waveform summers (U105-7, U105-1) with their switch wiring: S113/S115 leave their resistor
  open when off, so OSC B's levels depend on which waves are on [R].
- PITCH wheel: the 82k/100k/82k chain, the deadband diodes, 50k into the two pins 15 [R]. The stops
  are undocumented: the wheel turns the pot 0.17 either side of centre, which gives ±8 semitones
  [C; TM: at least a fourth].

## LFO and modulation (`circuit/lfo-mod.md`)

- A third CEM3340 with C_F 10 nF and no trims; as drawn 0.116–40.4 Hz over the knob [R, D]. The
  restored unit (uDYKXtQ7CAk, the knob at its stops) spans 0.0955–34 Hz, the same 8.5 octaves
  0.27 octave lower; owner's manual 0.1–30 Hz, TM ¼–25 Hz. The generator's current × 0.83
  [F: both ends of the unit's range; no single part's tolerance reaches it, so it stands for the
  chip's constants and the 5 % parts together] gives 0.096–33.5 Hz. Pin 5 at 2.43 V: a square of
  49 % (the unit: 47 %).
- Its summer like OSC B's; the AMOUNT wipers into three-input passive averages; WHEEL bus ×(1 +
  220K/43K) times the MOD wheel, DIRECT bus ×2 [R]. TM 1-9: an octave at AMOUNT 4.5, two at 8;
  the model gives 0.95 and 1.77.
- In SEQ or ARP, GATE's rising edge resets the LFO (Q102) [R].

## Mixer, noise and AUDIO IN (`circuit/mixer-noise.md`)

- Each MIX pot's wiper as a Thevenin source into 150k / 120k / 220k at IN A [R]. DC-coupled: the
  saws' average shifts stage A's operating point, as on the unit.
- Noise: a gaussian source at U107-14 of 0.106 mV/√Hz (≈15 mV in 20 kHz) [F: placeholder until
  fitted to recordings]; C137's 15.9 Hz high-pass; U108-1's transfer function (×214 mid-band, 30.8 Hz
  low shelf, 15.9 kHz roll-off) checked against ngspice; its ±13.2 V swing clips.
- AUDIO IN replaces the noise through J7's switch (0 dBFS = 1 V [C]); the envelope follower and the
  AGATE comparator with hysteresis [R]; with a plug in, the clock is AGATE.

## VCF (`circuit/vcf.md`, `core/cem3320.*`)

- Four current-in gain cells from the data sheet: I_out = (I_REF − I_in) A_IO exp(−V_C/V_T) into
  150 pF, I_in into the input diode's log law (its second-harmonic distortion), the cell's 1 MΩ
  reflected to its input, the buffers' 12 V p-p swing, no negative input current (the cell slews)
  [D]. R_F 100k, R_C 91k, R_B 240k [R].
- Pin 12 driven by the cutoff summer: V12 = −2k × Σ I, R1175's +0.15 V offset [R].
- The resonance loop: C143/R1145 (1 Hz), U110 ×3.4 with its rails, R1162/R1163 and pin 8's 3.6k,
  the OTA's tanh [R, D]. Solved per sample: the stages are linear for a given diode voltage, so OUT D
  is linear in the OTA's current and the loop is one scalar equation (Newton, at most 4 iterations
  over `tools/corners`' extremes; a sample that doesn't converge is done again in shorter steps).
- The chip's own noise: 16 pA/√Hz into IN A [D: "Low Noise: −86 dB typical", low pass at 20 kHz,
  re the 12 V p-p output]. Unheard under any signal (−97 dBFS with the VCA wide open), it is what a
  resonance with nothing at the input starts from (`Voice::setFilterNoise(false)` for tools).
- Control feedthrough: a constant 1.48 nA offset at stage D's cell output, so its DC sits iOs/G
  over I_REF and OUT D shifts with pin 12, the bottom octaves most: 60 mV over pin 12's
  −25..+155 mV [D: "Pole Frequency Control Feedthrough" 60 mV typical, 200 max, untrimmed; the
  Pro-One has no trim on pin 13], 50 mV over the CUTOFF knob's range, held past +155 mV [C]. Its
  sign is unknown [C: OUT D rises as the filter closes]. An envelope's step through C143 pings the
  resonance; past the onset with nothing in the mixer the oscillation starts from it.
- The rest point (power-on, a session, a sleep): the stages' DC with the oscillators' average at
  IN A (saw and triangle half their swing, a pulse its width, OSC A's saw under SYNC), C143
  charged to it, pin 12's part solved at the first sample; a note after a pause starts with no
  step through C143.
- **gm = 1.14 mS at I_CR = 100 µA** [F: so the oscillation stops at 5.5 on the RESONANCE dial, TM
  1-7 "between 5 and 6"; data sheet 0.8–1.2 mS].
- Against ngspice (a behavioural deck of the same equations, `tools/spice/suite.py`): the low-pass
  response within 0.08 dB, the onset within 0.2 %, the oscillation within 1.1 cents and 0.5 % in
  level.

## Envelopes (`circuit/env.md`, `core/cem3310.*`)

- CEM3310 as Alfa's AS3310 equations: RC segments, attack toward 7.0 V ending at 5.0 V, decay
  toward the sustain, release toward 0; τ = R_X C_X exp(−V_C/V_T) with R_X 24k, C_X 0.039 µF; the
  pots' dividers give 0 to −263 mV (A, R) and −238 mV (D) [R, D].
- Gate and trigger as U114 and S129/S130 route them: TRIG's positive edge (the end of P23's low
  pulse) through C157; REPEAT gates and triggers from the clock; DRONE holds GATE and triggers once
  [R].

## VCA and output (`circuit/vca-output.md`)

- ½ CA3280 with its linearising diodes: I_out = I_ABC·i/I_D while |i| < I_D, i the input current
  through R1142 + the diodes + R1140 (40k) [D: FN1174 Fig. 3A, its 68k I_D application]. I_D =
  (15 V − (−13.7 V))/68k = 0.42 mA, the I_D pin being a mirror input near V− [D: FN1174 Fig. 4].
- I_ABC: VOLUME × the amp envelope through U115-14 (×1.0213 + 0.319 V) and Q104's emitter into
  3.9k, the junction solved to convergence each sample; Q104 turns the VCA off exponentially as
  the envelope falls below about 0.3 V at VOLUME 10 [R].
- 10k load, the 5532 follower, its ±13 V swing; VCA BAL trimmed to no bleed-through.
- 0 dBFS = 7 V peak at AUDIO OUT [C: the Lemus level, RULES.md]: a note of the default sound (C4,
  velocity 100) at −18.3 dBFS RMS over its first second; a full saw at MIX 10, VOLUME 10 peaks at
  −3.2 dBFS.

## Drift (`core/machine.*`)

The slow wander with temperature, always on (no setting: no machine has a drift or noise-off
switch). One temperature walk for the board, 1 K rms with a 600 s time constant, pulled back to
tuned (an Ornstein-Uhlenbeck process, stepped once a render call in closed form, asleep too), from
tuned at power-on; the warm-up after power-on isn't modelled. Each plugin instance has its own
streams for the drift and the noise sources (`Machine::setSeed`); the tools use fixed ones.

- **Oscillators.** The CEM3340 compensates its exponential scale on chip ("full temperature
  compensation", the tempco generator in the precision multiplier, TM100A 2-2 and the data sheet),
  so what is left is linear in the frequency: the polystyrene timing capacitor (C105, about
  -125 ppm/K, so +0.22 cents a kelvin), the reference current (R137 2.21M 1 %, the +15 V rail) and
  the 15 V-derived currents into pin 15 against the DAC's: together +0.4 cents a kelvin for both
  [C: estimated from the parts' kinds; no part list gives their tempcos]. Each oscillator has a
  walk of its own on top (0.3 cents rms, 600 s): its parts' own tempcos and place. Over 20 minutes
  each moves within about 0.7 cents and the beat between them within about 0.9 cents (TM100A 5-2:
  "absolute zero-beat over more than a few seconds" can't be had; the short-term part of that, the
  converters' noise, isn't modelled).
- **Filter.** The CEM3320's cells are compensated except the control scale, q/kT (data sheet: "the
  only remaining first order temperature effect"), and the Pro-One has no tempco resistor before
  pin 12 (`circuit/vcf.md` 2.2): the poles move by V12/V_T times dT/T, nothing at V12 = 0 (CUTOFF
  near 5 with nothing else) and about 19 cents a kelvin at the ends of pin 12's range.
- Not modelled: the envelopes' and the glide's own control scales (the CEM3310's and the CA3280's
  V_T: a few per cent in time per kelvin at most), the LFO's rate.

## Not modelled

- The CEM chips' internals beyond their data sheets (above all the 3320's large-signal behaviour).
- Warm-up after power-on; component tolerances beyond the fitted parameters.
- J6 FILTER CV IN, J2 CV IN as inputs (no plugin jacks for them). J3 GATE/CLK IN takes only SYNC's clock.
- The VCA's offset (trimmed out), power-supply ripple, hum.

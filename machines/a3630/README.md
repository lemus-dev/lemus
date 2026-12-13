# Alesis 3630

Component-level emulation of the Alesis 3630 dual compressor/limiter with gate, main PCB rev C as the
Service Manual 1.00 (12/11/02) draws it with the factory ECOs 6.11-6.13: machine `a3630` in Lemus
FX, plugin `al-comp-3630`. It has no firmware: everything is the analog circuit, from the
schematic part by part (docs/circuit.md, docs/sources.md).

Each channel, at twice the host's rate (core/unit.h):
- the input buffer, with the rear's -10dBV/+4dBu switch (U2's gain and the output pad);
- the THAT 2252 RMS detector: its log-domain mean square, the timing cap's charge current and its
  ceiling, the PEAK switch's faster timing;
- the THRESHOLD, RATIO and soft/hard KNEE network, the ATTACK and RELEASE capacitors, the LM339
  open-collector followers that sink fast and let go through their resistors;
- the EC+ control node: the compression, the OUTPUT pot and the gate, summed into the THAT 2150A;
- the 2150A: its exponential gain, the transistors' base currents, the symmetry trim (set as the
  factory does, for least distortion at +4 dBu), and its noise, always on;
- the gate: its rectifier, comparator with hysteresis, and the RATE capacitor;
- the LEDs: the GAIN REDUCTION and INPUT/OUTPUT ladders from their comparator taps, and the gate's
  OPEN and CLOSE;
- STEREO LINK: the detectors' timing caps and the gate rectifiers joined, channel A's controls
  setting both (CHA MASTER);
- POWER: the 9 V AC adapter's doublers and the regulators: the rails come up, and fall on the
  reservoir caps when switched off.

## Artwork

The unit needs no ROM. Its maker's mark is an artwork place, filled from your own file when your
ROM folder has it (the host's Artwork pop-up lists it): `artwork/a3630/maker` (the ALESIS logo), an
SVG or a PNG drawn as it looks in the front's logo box and on the rear. Lemus ships none.

## Using it

The front is the unit's, both channels: THRESHOLD, RATIO, ATTACK, RELEASE, OUTPUT, GATE THRESHOLD and
RATE, the PEAK/RMS, HARD KNEE/SOFT KNEE, INPUT/OUTPUT and BYPASS/COMP switches, STEREO LINK, POWER,
and the LEDs. Click a switch to press it in or let it out. Channel A takes the left side, B the
right; a mono track goes through A. REAR (on the bar) shows the rear, where each channel's IN/OUT
LEVEL switch takes a click, and so does its SIDE CHAIN jack: a click puts a plug in or takes it out.

With a plug in, that channel's detector and gate hear the plugin's side-chain input instead of its
own input: channel A takes the side-chain's left, B its right, and a mono side-chain feeds both.
Route a track to the side-chain in the DAW and plug in A (and B, or STEREO LINK) to duck under it.
A plug with nothing routed to it hears silence, so nothing is compressed, as on the unit. The
return comes in at the jack's level: the -10dBV setting raises the input, not the return.

The level is Lemus's standard: 0 dBFS is a sine of +22 dBu, so -18 dBFS is +4 dBu (0 VU), at the
+4dBu setting. The unit passes about +0.8 dB at the knobs' start positions (its VCA's resistors).

## Building and tools

    cmake -S lemus -B build/a3630 -DLEMUS_MACHINES=a3630
    cmake --build build/a3630 -j --target a3630plugintest a3630render a3630bench a3630corners

- `a3630render`: a WAV through it; a sine's level, THD and gain reduction over time; the static
  curve against the model's own; the small-signal response; the noise; the gate's timing.
- `a3630bench time | golden DIR | check DIR`: the workloads' CPU, golden renders, bit-exact checks.
- `a3630corners`: every control's extremes, loud and silent, at 44.1 and 48 kHz, and POWER.
- `a3630plugintest [DIR]`: the processor headless; with DIR, PNGs of the view.
- `tools/panel/measure.py`: the panel's measurements from Alesis's photos into docs/panel.json.

## Status

Beta, 0.1.0 (2026-12-13). Rounds done (accuracy 1, CPU 1, UX 1): every control-path stage matches ngspice; the service manual's checks pass but for four meter readings; about 2.5 % of a core (an M5 Max performance core) at 48 kHz. Known gaps and what waits on data: docs/improvements.md.

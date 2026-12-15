# Teletronix LA-2A

Component-level emulation of the Teletronix LA-2A leveling amplifier as drawn on S-1014-1J (dated
12-21-65, revised 3-18-66), in the 1966 instruction manual: machine `la2a` in Lemus FX, plugin
`te-comp-2a`. It is built the way the TB-303 was (`../tb303`): research saved, a part-by-part model of
the schematic, a circuit simulator to check it against, and recordings of a real unit to fit what
the schematic can't say. It has no firmware.

The whole unit is one circuit, solved per sample at twice the host's rate with the nodal DK method
and Newton (core/circuit.h, the 909's solver with tubes, inductors and a light-controlled resistor
added). It covers:
- the input transformer (UTC HA-100X, referred to its secondary);
- the optical attenuator: R6, R7 and the T4A photocell across node B, GAIN after it;
- V1 (12AX7A), two stages with the overall feedback from the output stage;
- V2 (12BH7A), the totem pole, and the output transformer (UTC A-24) into the load;
- the side chain: R37 and C12, PEAK REDUCTION, V3 (12AX7A, both halves), R3, V4 (6AQ5A) driving the
  EL panel through C11;
- the power supply's sag through R29, its ripple, and the input's hiss;
- the heaters: at POWER on the tubes come up as their cathodes warm.

The T4A cell is a model of its own (core/t4.h): the EL panel's light from its voltage, and a CdS
photocell whose free carriers and traps give the fast and slow release and its memory of past
reduction, slightly non-ohmic (its own distortion). Its constants are fitted to recordings of a real
unit and to published measurements of three vintage ones (below).

## Artwork

The unit needs no ROM. Its brand marks are artwork places, filled from your own files when your ROM
folder has them (the host's Artwork pop-up lists them): `artwork/la2a/maker` (the TELETRONIX
ENGINEERING CO. logo with its stripes), `model` (the model legend), `meter` (the logo on the
meter's face), `rear_maker` (the maker's plate on the back),
`rear_model` (the model stamped on the back's type plate) and `utc` (the mark embossed on the
back's transformer cans), each an SVG or a PNG drawn as it looks, fitted to its box
(plugin/PanelData.h). Lemus ships none.

## Using it

The front is the unit's: GAIN, PEAK REDUCTION, the meter selector (OUTPUT +10, GAIN REDUCTION,
OUTPUT +4), POWER, and the VU meter. Click to the left or right of the selector to turn it. GAIN
starts at 29.75, where a -18 dBFS input comes out at -18 dBFS, and PEAK REDUCTION at 0 (it reduces
that input from about 29 up: 4 dB at 40, 7 dB at 50). REAR, on the bar under the panel, shows the
back, drawn from a grey unit's (serial 286): drag R37 and R3 with a screwdriver's turn, click TB2-6 and
the COMP / LIM switch.
- **R37** (LIM. RESP. ADJ., 0 to 1 MEG, default flat, fully clockwise): the gain reduction's frequency
  response. More resistance cuts the low frequencies the side chain sees, so the highs are reduced
  more (the manual, page 7).
- **R3** (STEREO ADJ., default full on): the side chain's level into the cell's driver.
- **TB2-6** (STEREO, default not joined): click to join it to the other unit's, so both sides are
  reduced together (the two units' STEREO PARALLEL).
- **COMP / LIM** (later units', in the place of this drawing's octal jumper socket; default LIMIT, as
  this drawing): COMPRESS shorts R7, a gentler ratio.

The bar also has what the unit doesn't:
- **INPUT** (-12 to +24 dB, default 0): a gain in front of the unit, to hit it harder or softer; the
  output isn't made up for it. 0 dBFS, a sine's peak, is +18 dBu (a studio interface's) at the
  output's terminals and from the source driving the input, a 600-ohm one as in the manual's tests
  (open circuit: the input's 526 ohms take its terminals 6.6 dB lower). The unit's +10 dBm nominal
  output is about -8 dBFS.

Stereo is two units, one a side.

## Building and tools

    cmake -S lemus -B build/la2a -DLEMUS_MACHINES=la2a
    cmake --build build/la2a -j --target la2aplugintest la2arender la2abench la2acorners la2acircuitrun la2afit

- `la2arender`: a WAV through it, a sine with its level, THD and gain reduction over time, the
  small-signal response, a benchmark.
- `la2abench time | golden DIR | check DIR`: the workloads' CPU, golden renders, bit-exact checks.
- `la2acorners`: every control's extremes, loud and silent, at 44.1 and 48 kHz.
- `la2acircuitrun` and `tools/spice/suite.py`: the netlist against ngspice.
- `tools/service/check.py`: the manual's specifications and the drawing's voltages;
  `tools/service/calibrate.py`: the factory trim (C4).
- `tools/models/fit_tubes.py`: the tubes' fits to their data sheets.
- `tools/fit/extract.py`, `la2afit`: the cell's fit to the SignalTrain recordings; `tools/fit/static.py`
  the static curves; `tools/fit/onsets.py` each hit in the A/B scenes' renders, the gain's swing
  against the real unit's; `tools/fit/bass.py` the same renders split by how bass-heavy each passage
  is; `tools/fit/moore_thd.py` the cell's distortion against Moore's units.

The analysis tools use the repo's Python environment (`../../.venv`) and ngspice.

## Status

Beta, 0.1.0 (2026-12-15). First playable 2026-11-25; nine accuracy rounds, three CPU and three UX since (to 2026-12-15). Numbers,
all at 48 kHz:
- **Against ngspice** (`tools/spice/suite.py`, at 384 kHz): the whole unit within 0.25 % of each
  output's range, the operating point to the microvolt.
- **The manual's checks** (`tools/service/check.py`): 14 of 15. Gain at full GAIN 40.7 dB, dBm to dBm
  (40 +-1 dB); THD 0.12 % at +10 dBu out (under 0.35 %); noise -72 dBu at full GAIN (-65 at most);
  the release 79 ms to half and 0.91 s to a tenth (about 60 ms and 0.5-5 s); the response 0.62 dB
  across 30 Hz-15 kHz (the manual says +-0.1 dB, Moore's six real units 0.50-1.34 dB); the drawing's
  voltages within 15 % but V3's cathode (0.87 V against 0.75: what one half of V3 would give,
  docs/improvements.md).
- **Against a real unit** (SignalTrain, a Universal Audio reissue): 10 ms envelopes over five
  excerpts within 0.83 dB rms overall: 0.4-0.8 dB at PEAK REDUCTION 40, 0.4-0.7 at 70, 0.6-1.8 at 100;
  the static curve within 0.62 dB rms over 12 settings; its Compress recordings, held out of the fit,
  1.26 dB; PEAK REDUCTION's taper measured from its recordings (docs/improvements.md).
- **Against Moore's three Teletronix units** (6 dB of reduction, +4 dBu in): the 3rd harmonic -37.5
  dBc at 500 Hz-1 kHz, rising to -31.5 at 63 Hz (theirs -28 to -43).
- **CPU**: 17 % of a core on a vocal under heavy reduction (`la2abench time`).

## Known differences

docs/improvements.md. Not emulated yet: the meter's own cell (it reads the gain cell).

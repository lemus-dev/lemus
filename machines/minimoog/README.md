# Moog Minimoog Model D

This is the Minimoog Model D, as machine `minimoog` in Lemus and as its own plugin, **mo-mono-mmd**.
We're not affiliated with Moog Music.

We model a mid-to-late-1970s Model D, serial numbers 5000 to 10174. That's the one with the old
oscillator board (CA3046 exponential converters and discrete FET-input cores, service manual Fig.
9-3), the filter board of Fig. 9-11 and the contour and keyboard board of Fig. 9-7. We copied each
board part by part from the service manual's schematics (`docs/circuit/`), and a circuit solver runs
it from its netlist (`core/netlists/`). The one exception is the oscillators' cores and
waveshapers, which run as a band-limited block built from the netlist's own transfers and an
ngspice model of the reset (`docs/model.md`, "Oscillators"). We set the trims with the service
manual's own procedures, run on the model.

It doesn't need a ROM.

## Artwork

We can't ship Moog's logos, so the nameplate stays blank unless you add your own artwork. Each of
its three places takes its own SVG or PNG, named after the plugin and the place and put anywhere in
the ROM folder (`mo-mono-mmd-maker.png`, say). `artwork/minimoog/maker.png` and
`artwork/minimoog.zip` work too, and they win over the plain name. The places are the nameplate's
logo boxes in `docs/panel.json`.

| Place | What goes there | Box |
|---|---|---|
| `maker` | the moog logo | 51.5 x 16.5 mm |
| `company` | MUSIC INC. under it | 23.0 x 3.4 mm |
| `name` | the minimoog logotype | 46.8 x 9.7 mm |

Draw each file as you want it to look. We fit what it draws into its box, centred and with its
proportions kept, so a page's margins or a PNG's transparent border don't count, and the plate shows
through anything transparent. A PNG at 7.2 px/mm stays sharp in the largest window. Artwork on the
bar opens the folder, and its Rescan picks up a change without a restart.

The older single-SVG pack still fills any place that has no file of its own. That's `minimoog.svg`
(or an SVG in `minimoog.zip`) anywhere in the folder, with the ids `moog`, `music_inc` and
`minimoog` in deck millimetres, and it draws as outlines in the print colour.

## Status

Beta, 0.1.0 (2026-12-08). It passes all 25 of the service manual's checks, and on most of what we could measure from
recordings it falls inside the spread of about twenty real units. The gaps we know about are under
"Known differences" below.

- **The service manual's checks** run in `tools/service/check.py`, and `docs/service.md` says which
  of the manual's paragraphs we don't check and why. The filter starts to oscillate at EMPHASIS 7.74
  (the manual asks for 7.5-8), and its range and keyboard tracking hold within 7 cents over three
  octaves. It reaches 24.7 kHz at full CUTOFF and follows 1 V/octave on FILTER CONTROL (1748 Hz for
  +2 V, against 1760). AMOUNT OF CONTOUR takes it to 34.7 kHz (35 +- 10), and FILTER MODULATION
  sweeps it from 441 Hz to 16 kHz where the manual wants at least 2.4 kHz. HIGH comes out at
  -1.7 dB, PHONES at -1.8 and LOW at -32.3. The contours, SUSTAIN and the DECAY switch behave as the
  manual describes, and so do the loudness input, the two VCA balances (-75 dB), the noise (-72.8 dB
  with the VCA open, and the noise source at -2.7 and -7.2 dB) and the OVERLOAD lamp. Oscillator
  modulation spans 20.8 semitones, and +2 V into OSCILLATOR takes 440 Hz to 1715. The A-440's
  buffer follows the 1971 drawing, because built as Fig. 9-11 draws it the tone runs at 387 Hz
  (`docs/model.md`).
- **The oscillators** we tuned with the manual's Table 5-3, so the A's at 4' sit within 3 cents
  and MIDI 69 at 8' plays 440.4 Hz. We compared their waveforms with recordings of twelve real units
  of this period, nine of them freshly restored. The sawtooth, triangle, shark tooth and square
  harmonics land within 1-2 dB, and the rectangles' widths and each waveform's level fall inside the
  units' spread. So does the triangle's second harmonic (-37 to -41 dB) at low MIXER levels, but at
  higher ones ours comes out up to 6 dB above it.
- **Every netlist** matches ngspice running the same circuit within 0.2 % (the oscillators'
  discrete reset runs only in ngspice).
- **Against real units** we only have free recordings, since there's no unit here
  (`docs/improvements.md`, "Reference data"). That's about twenty vintage units, nine of them
  freshly restored and calibrated, plus Marc Doty's SN 5055 recorded in 2006 and again in 2024. Ours
  falls inside their spread for the waveforms and their levels, the rectangles' widths, the A-440
  (440.00 Hz as calibrated), the filter's sweeps and the level of its self-oscillation, the noise,
  the loudness contour's attack and decay shapes and GLIDE at its top setting. We also have twelve
  A/B scenes against them for listening.
- **Three things are still our best guess** - the trigger's delay (a germanium diode's leakage,
  `docs/circuit/contour.md`), the MOD wheel's law (nothing for its first third, then in quickly,
  depending on where its back stop falls on the pot) and GLIDE's pot law.
- **CPU.** We measure at 48 kHz on an M-series Mac (`minimoogbench`), on one thread. A held note
  on two oscillators takes about 27 % of a core, or 38 % with the filter driven hard (the filter's
  Newton solve, `docs/solver.md`), and running the host's audio through EXT adds about 2 %. A key
  going down costs most: the worst 256-sample block takes up to about 58 % of its own duration. The
  heavy one is the feedback patch with EXTERNAL INPUT VOLUME, PHONES and EMPHASIS all at 10. That
  takes about 58 % of a core, with its slowest blocks at up to about 75 % of their duration, so
  with small buffers on a busy machine it can still crackle.

### Known differences

- **Self-oscillation at full EMPHASIS** comes out more distorted than on any of the sixteen units we
  measured, with its third harmonic 3 dB past the most distorted one. We think it's the VCA's output
  stage running out of room as drawn, and a scope trace from a real one would settle which part.
- **The loudness contour into the VCA.** As drawn, the VCA's tail saturates near the top of the
  contour, so full SUSTAIN is as loud as the peak. On the two units we could measure, the peak was
  0.5 and 1.3 dB above the sustain.
- **The contours' times** follow the nominal parts, so the times printed on the panel come out about
  1.4 times the model's. Old pots often measure high, which would explain it.
- **GLIDE up** is 17-29 % quicker than on the three units we measured with an up glide, though down
  glides fall either side.
- **The triangle's second harmonic** at high MIXER levels is up to 6 dB above SN 5055's.
- **The A-440's buffer** follows the 1971 drawing, because built as Fig. 9-11 draws it the tone runs
  at 387 Hz.
- **The oscillators' jitter and drift** are within SN 5055's, but SN 5529 (Legowelt's one-shots)
  wanders about ten times as much in pitch over a note.

### Not emulated

- On the rear, MAIN OUTPUT LOW, the EXT. CONTROL INPUTS and S-TRIG are drawn but not wired.
- The new oscillator board (serial 10175 on) is transcribed but not wired in.
- The power rails are ideal, so there's no cross-modulation through shared ground and wiring, no
  warm-up from cold and no ripple. The oscillators don't lock to each other either, and owners say
  the originals chorus at unison rather than lock.
- We don't model the keyboard board's leakage or the held voltage's drift, and the OVERLOAD lamp's
  filament doesn't take time to warm.

## Building and tools

    cmake -S . -B build/minimoog -DLEMUS_MACHINES=minimoog
    cmake --build build/minimoog -j --target plugin_minimoog_All minimoogplugintest minimoogrender minimoogcircuitrun minimoogsolvercheck minimoogcorners minimoogbench minimoogsparsegen

- **`minimoogplugintest`** runs the processor headless and checks pitch, release, sleep (exact
  zeros once idle), state and the editor's controls. `--panel OUT.png [SCALE] [--artwork PACK.svg |
  DIR]` renders the panel, with DIR holding a file per artwork place.
- **`minimoogbench`** runs the workloads every round measures through the processor. `time [N]`
  gives the share of a core, the worst block, the time asleep and the instructions and CPU cycles
  per second of audio, `golden DIR` writes the renders and `check DIR` gives the largest difference
  from them.
  `list` and `run CASE` do what they say.
- **`minimoogrender OUT.wav --note KEY,ON,OFF --set NAME=VALUE ...`** plays the boards' model to a
  WAV, and `MOOG_PROFILE=1` prints each block's time and solver statistics. For the service checks
  it also plugs the rear's inputs (`--filter-cv`, `--loudness-cv`, `--loudness-square`, `--strig`,
  `--osc-cv`), a sine into EXT SIGNAL INPUT (`--ext-sine`) and a monitor plug into PHONES
  (`--phones`), and `--probe` writes a board signal or any filter-board node instead.
- **`minimoogcircuitrun`** runs one netlist and writes its ngspice deck, and
  `tools/spice/compare_circuit.py` compares the two.
- **`minimoogsparsegen core/sparse_gen.cpp`** writes the sparse solve's straight-line code for each
  circuit that uses it. Run it again after changing the sparse solver's loops or a netlist;
  `minimoogplugintest` checks the generated code against the loops.
- **`minimoogsolvercheck`** renders 38 cases on the filter's sparse solve and the dense one
  (`MOOG_SOLVER=dk`) and compares them (`docs/solver.md`).
- **`minimoogcorners`** renders the controls' extremes through the processor, 1,939 renders a rate
  in about 35 s, including the trigger sweep that turns each contour's ATTACK through its rotation.
  It fails on any solve that didn't converge, on noise where nothing makes it, on a key that leaves
  a contour at rest, or on output out of bounds (`docs/solver.md`, "Samples that don't converge").
  It takes `--only`, `--rate` (any of 22.05-192 kHz), `--wav DIR` and `--blocks`.
  **`tools/corners/triggers.py`** sweeps the keys through `minimoogrender` (11,312 at 22.05-96 kHz,
  about 2 minutes), and that's the sweep that found keys left silent (`docs/solver.md`, "A converged
  sample on the wrong side").
- **`tools/service/check.py`** and **`calibrate.py`** (`--osc` for the oscillator board) run the
  service manual's checks and adjustments on the model.


## Using it

The editor shows the front panel above the keyboard deck, and we drew it from measurements of
straight-on photos (`docs/panel.md`).

- **Knobs** turn when you drag them (hold shift for fine moves), and a double-click resets one.
  RANGE and WAVEFORM step to their detents.
- **Rockers** flip with a click.
- **Keys** play with the mouse, and a right-click holds one down. The computer keyboard plays C4-F5
  (`A W S E D F T G Y H U J K O L P ; '`), Z and X shift the octave, Escape lets go of held keys and
  `?` shows the list. Space goes to the host.
- **The PITCH and MOD wheels** move when you drag them and stay where you leave them, because the
  originals have no spring. A double-click hands a wheel back to MIDI.
- **Drift and hiss** are always on, as on the unit. The oscillators wander slowly with temperature
  (a cent or two over minutes after tuning), and the circuits make their own noise (the filter
  board's hiss and the oscillators' jitter, about -98 dBFS with the VCA closed at VOLUME 10). Both
  carry on while the plugin sleeps, and each instance is its own unit, so two never hiss or wander
  alike.
- **EXT IN** on the bar says what goes into INPUT EXT. SIGNAL, the Minimoog's one audio input:
  DAW SIDECHAIN (the default) or PHONES. Click it, the PHONES jack, or INPUT EXT. SIGNAL on the
  rear (REAR on the bar turns the Minimoog round) to switch. Either way the MIXER's EXT and
  EXTERNAL INPUT VOLUME bring it in.
- **The feedback cable** (EXT IN: PHONES) is the owners' trick of patching PHONES into INPUT EXT.
  SIGNAL: an orange cable from the PHONES jack, off the case's right-hand end and round to the
  back, where REAR shows its other end. Turn on the MIXER's EXT and raise EXTERNAL INPUT VOLUME
  (and PHONES VOLUME) for drive. The OVERLOAD lamp lights once the pre-amp's output passes about
  1.2 V (`docs/model.md`).
- **Audio from your DAW** (EXT IN: DAW SIDECHAIN) goes in through the plugin's sidechain input,
  which is INPUT EXT. SIGNAL (once sound comes in, EXT IN lights and REAR shows its blue cable in
  the jack, until the DAW turns the side-chain off).
  Route a track to it and it runs through EXTERNAL INPUT VOLUME, the pre-amp and the MIXER's EXT
  into the filter and the VCA, the way owners ran guitars and drum machines through their
  Minimoogs. Hold a key (or send a MIDI note) to open the VCA. 0 dBFS is 1 V at the jack, and
  OVERLOAD lights when it's too hot. There's only one jack, so while the feedback cable is in you
  won't hear the DAW's audio.
- **The rear's other jacks** (MAIN OUTPUT LOW, the EXT. CONTROL INPUTS and S-TRIG) aren't in the
  plugin: MIDI already plays what S-TRIG would, a DAW has no control voltages to send, and the
  output is HIGH's.

**MIDI** notes play the keyboard with its own low-note priority and single triggering. MIDI 41 is
the low F, and notes past the 44 keys extend the string. Pitch bend turns the PITCH wheel and CC 1
the MOD wheel.

Sessions save the panel along with the model version (`kModelVersion`), so if we change the sound
later, your old projects can still sound as they did.

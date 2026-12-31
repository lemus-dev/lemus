# E-mu Drumulator: what we know is wrong, and the plan

What the model gets wrong or hasn't checked, as the transcription (`docs/circuit.md`), the firmware
(`docs/firmware.md`) and the comparisons with real units found it, and what is planned. "Real" is the
Wikimedia Commons unit (`docs/sources.md`) unless it says otherwise.

## Known inaccuracies

### Sound

- **Levels: the log PROM 9H.** Not dumped; the SM says only "a logarithmic (dB) coding". The model
  takes level 0 as off (owner's manual 1D) and 2.31 dB a step from 15 down (rounded to the AD7523's
  8 bits), fitted to one unit's LEVEL sweep: every level heard lies within 0.4 dB of that law
  (levels 3 and 2 weren't in the sweep). A dump of 9H would settle the steps exactly.
- **Tom filters (SSM2044).** The cutoff law (60 mV a decade), the transient's network and the SM's
  trim (the filter resonating at 1.2 kHz, now run on the model itself) are the unit's; the pole
  layout (three at the cutoff, the fourth at 12.2 times it, from the 820 pF), the input pair's linear
  range (tanh over 2 kT/q) and the overall gain (unity from the channel, inverted) are chosen. Waits
  on data: recordings of single toms on a real unit, their spectra over time.
- **Hats and ride: not compared by waveform.** The recordings are Opus-coded, which fills the high
  bands with noise of the right level: the hats and the ride's waveforms don't match (their spectra's
  shapes do, flat against the model within 1-1.5 dB). Waits on data: an uncompressed recording.
- **A faint repeat:** one recording (2X6_xQuxjj8) has a snare-shaped event at -35 dB 154 ms (the
  snare's length) after 42 of its 129 loud snares; the other units don't. Not explained; not modelled.
- **The multiplexed DAC's settling and the demultiplexer's crosstalk** are not modelled: each hold
  takes its sample exactly.
- **The metronome** is a 1.4 ms TTL pulse into the mixer; its edges and the 74LS32's levels are not
  measured.
- **The hiss** is from the data sheets (`core/hiss.h`), not measured: every recording's floor is its
  recording chain's. Their quietest stretches are flat to 20 kHz (an interface's noise, where the
  unit's held noise would fall off toward the 20.8 kHz frame rate), unit 2's at -79 dBFS, 76 dB
  under its accented snare; the model's hiss is about 100 dB under a full snare. Not modelled: hum,
  the digital board's noise, the DAC's glitches. Waits on data: a unit recorded idle into a quiet
  input with its levels known.

### Behaviour and features

- **Not emulated:** the cassette interface (SAVE/LOAD to tape), CLK/CASS OUT, the external computer
  interface (OS 830405; OS 3.00 replaces it with MIDI), the pad programmer.
- **The factory's demonstration segments** (owner's manual 1F: "Several segments were loaded into the
  Drumulator at the factory") come from the user: a recording of E-mu's tape
  (README, "ROMs"), loaded at a new instance's start. Without it a new instance has the memory the
  firmware's own clear (POOF) leaves.
- **LOAD's tolerance of uneven halves** is the model's: it rejects the factory tape's recording as it
  is (short pairs of 272 + 136 us) and reads it played back even. Owners report loading that recording
  into real units; if a real unit takes it as it is, the CTC's or the interrupts' timing is off. Waits
  on data: a real unit loading it, with the levels used.
- **MIDI.** The unit's own MIDI mode works through the MIDI IN board (OS 3.00). The plugin's MIDI
  plays the sounds directly, with the same note table and velocity levels, while the unit is not in
  that mode (decided 2026-11-25, as the TR-808 plays its voices from MIDI alongside its sequencer).
- **SYNC: PATTERN** (2026-12-31; `firmware.md`, "Playing segments from notes"). Before a note that starts its segment afresh the one before
  goes quiet, 30 to 50 ms early: the unit has to stop before it can start another. A note within about 50 ms of the last key's (a strummed
  chord, live) can start up to 30 ms late, once. If the count of external clocks for each of the unit's own (0x57FD) has been
  changed, segments run at that share of the DAW's tempo, as on HOST. 830405 hangs by itself after a few odd key presses with RUN/STOP
  (4 of 10,240 tried), as without the plugin's hand on it: POWER off and on. At very slow tempos (30 BPM) a second key tapped within the
  last two clocks of a held one's segment starts that one again early, once. A project saved right after SYNC leaves PATTERN under a note, or with the plugin bypassed then, can open as the note had it (playing, on EXTERNAL CLOCK): SYNC to
  PATTERN and back puts it right.

### UX

- **The panel's scale** rests on the key pitch taken as 0.9 in (`docs/panel.md`); every size and
  position scales with it.

### Reference data

| Unit | Where | What it has | Known settings |
|---|---|---|---|
| Wikimedia Commons, User:Superandi321 (the photographed unit) | `private/reference/commons/beispiel1.ogg`, `beispiel2.ogg` | a sequenced pattern (17 s), the unit in a piece (18 s) | unknown levels; Vorbis 160 kb/s |
| Unit 1: VintageSynthShop's demo (YouTube Uq_ebbFAo1A) | `private/reference/youtube/` | each of the twelve sounds tapped alone, 10-15 times; direct to a sound card, dry | levels as set, unknown; Opus |
| Unit 2: ohm-studi-ohm (qpMpgoNe2b0), E-mu's MIDI kit | same | a pad walk, a LEVEL sweep on the snare, MIDI velocity runs; dry | the sweep from 15 down |
| Units 3, 4 (k_EuRlCi_Vk, 2X6_xQuxjj8) | same | pad walks, factory patterns, a LEVEL sweep on the cowbell | |

## Budget

- **CPU:** `drumulatorbench`'s `kit` under 2.5 % of a core at 48 kHz. Last measured: 2.18 %
  (2026-11-30, after accuracy round 4, the hiss; `everything`, the nine jacks on, 3.59 %; `idle`
  0.96 %, the hiss 0.09 % of that).
- **Check set baseline:** 2026-11-25 (after accuracy round 1), golden renders
  `build/drumulator-golden-4` (after accuracy round 4, the hiss); plugintest, host tests, `drumulatorcorners` all pass; SPICE suite
  within 0.0001 dB (the fixed filters; the SSM2044 has no SPICE model); service checks all pass
  (`tools/service/check.py`); auval passes.

## Plan, in order

1. An uncompressed recording of a real unit's hats and ride, to compare their waveforms (accuracy;
   waits on data)
2. The MIDI velocity runs (unit 2) against OS 3.00's level = velocity / 8 (accuracy; the
   velocities sent aren't known)
3. The cassette interface: a recording into CLK/CASS IN (the firmware reads its edges through CTC
   channel 1, as SYNC already feeds it), so a tape's songs and segments load (behaviour, ux)
4. The resampler: two stages (a half-band first) (cpu; moves rounding; it is 0.2 % of a core)

Waits on data: the log PROM 9H; the microcode PROM 8D (modelled from its description); a measured
panel dimension.

## Tried and dropped

- 2026-11-27: the rear in depth (the top seen beyond it in perspective, the knobs standing up,
  textured paint, shading and shadows): decided against, the rear stays flat and straight on.
- 2026-11-28: SERVICE's tom filters' corner enlarged under the board: decided against; the
  corner is drawn in place on the whole board, which now spans the canvas.
- 2026-11-27: tags at the cables' ends naming each output, and a box of help under the rear (as the
  TR-808's and TR-909's rears have): no other control's help works that way, and the cables hung
  across the jacks' print to reach them. Replaced by the hover tooltip.

- 2026-11-25: a joint per-event fit of the Commons recordings (`tools/compare/joint.py`): bass, snare
  and the toms match the model at a normalised correlation of 0.95 over 200 ms, at the model's
  rate (no clock error) and polarity (the toms' inversion too), and isolated events fit with 15-58 %
  of their energy left over; but the recording's hi-hats hardly match the ROM's and 40 % of its
  energy stays unexplained, so its tilt above 1 kHz (+6 to +16 dB at 2 kHz against the model) can't
  be put on the filters. Kept as a tool; the toms and the levels wait on cleaner recordings.

## Declined

- 2026-11-30: the toms' cutoff coefficients once a 48 us frame instead of every 6 us step (kit
  2.18 % to 1.71 % of a core at 48 kHz, the sound moved by -77 dB on the mix): decided against; the
  kit is within its budget (1.92 % against 2.5 %).
- 2026-11-28: SERVICE's copper traces, traced by hand from the photographs (no drawing, gerbers or
  recreation of the board exists; in the one full-board photograph a trace is a pixel wide and
  extracting them automatically gives fragments): decided against.

## Done

- 2026-12-31, UX (the board's #45; unreleased): **SYNC: PATTERN, MIDI notes play the 36 stored segments.** SYNC's list has OFF, HOST,
  PATTERN; the app has it too, OFF and PATTERN. What it does: `README.md`; what the firmware needs of it, measured: `docs/firmware.md`,
  "Playing segments from notes". The notes and the DAW's clock under them are shared (`host/PatternNotes.h`), the hand on the panel is
  the Drumulator's own (`core/patternplayer.h`), for both OSes. PATTERN is a new parameter, "patterns", not automatable since it
  changes the latency (1.1 -> 59.1 ms); "sync" stays the switch it was. With it off the sound is the same to the bit (14 sessions of
  8 s, hashed). The checks every machine with it has are in `tests/patterns.h`. Lesson: pressing keys at fixed times needed 145 ms a
  note. Watching the CPU's own RAM for each key to have done its work takes 58.
- 2026-12-26, change (the board's #244; unreleased): **SYNC follows the DAW through the shared code** (`host/Follow.h`), as
  every machine with it; its own version is gone. Each block it takes the DAW's place
  as that begins and plays straight on from there; where the DAW went elsewhere, it is there with the next block, all the clocks since
  at once. No latency comes with it. Round a loop it goes with the DAW, also with one that does so inside a block (Bitwig and GarageBand do; Live and
  Reaper end a block there); a render plays straight through it, as theirs do. What those four told a plugin, recorded (`tests/daws`), is played to the unit.
  A DAW whose tempo changes at a
  loop's wrap, or that changes its block size while it plays, no longer leaves the steps off its 16ths. `tests/follow.cpp`, `lemustest_drumulator`.
- 2026-12-25, fix (found in a review; unreleased): **a session opened at another rate than it was
  saved at began too slowly**: its first 50 samples or so, 96 kHz to 48. The resampler took its count
  from the old rate's place in the ring; the place comes from the count now (`core/resampler.h`,
  `setCount`). `drumulatorplugintest`, "at its speed from the first sample".
- 2026-12-25, fix (found in a review; unreleased): **a session saved at 176.4 or 192 kHz and opened
  at a lower rate played far too slowly**, for longer the longer it had played. The resampler had
  counted more in than its position told and made that up a sample at a time. A load drops it now
  (`core/resampler.h`, `setCount`); at the same rate it plays on as before. `drumulatorplugintest`,
  "opened at 48 kHz".
- 2026-12-16, 0.1.4 (em-drums-d): **the output at the level standard** (RULES.md), Chris's go.
  The plugin adds 8.9 dB after the machine (`kLevelDb`), on every output: the kit's loudest sound now peaks at -6.0 dBFS (it was -14.9).
  This is model 2; a session saved with model 1 keeps its level exactly, and is saved again as model 1
  (plugintest checks both).
- 2026-12-10, fix (GitHub #9, a user's report; Chris's go, unreleased): **the panel draws nothing
  at rest.** Its timer repainted the whole editor 30 times a second: CPU on the message thread in
  every open window. It now repaints a display, an LED, a key and the bar on their own, and the
  whole panel only for POWER, the ROM, SYNC, an output or a parameter; SERVICE still sweeps its
  scope every tick. Lesson: a timer compares what it draws with the last tick before it repaints.
  `lemustest_instrument --idle drumulator` and drumulatorplugintest pass.
- 2026-12-07, fix, for the next version: SYNC when the host starts past a 16th. A host that
  compensates latency runs the track ahead of its timeline, so a start from a bar comes a few ms
  past it (Logic; the TR-909's forum t/67). A start more than a twentieth of a clock past a 24th
  skipped that clock, so the unit counted one behind: every step a clock (21 ms at 120 BPM) late,
  all 40 of 40 starts 3 ms past a bar (first sound 19-22 ms after the start; 1-4 ms for a start
  right on the bar). Now each of the song's 24ths goes out once; a start begins with the 16th the
  song is in, the 24ths of it already begun at once (a 1 ms pulse and 2 ms low each), and in a
  16th's last clock with the next 16th (`plugin/PluginProcessor.h`, kSyncLate). After: starts 3 and
  30 ms past a bar sound 2 ms after the start, their later sounds within 3 ms of a start on the bar
  (before: 21 and 15 ms, the later ones 23 and 43 ms off). A start on a 24th and the clock while it
  runs are as before. One new check in `drumulatorplugintest`; it and the host test pass (the bench
  renders the machine without the plugin). Not tried in a DAW.
- 2026-12-07, fix: an endless tail (`getTailLengthSeconds`: JUCE's kInfiniteTail; 0.9 s before), for
  the next version. Its own sequencer plays with no notes coming in, and a host that stops calling a
  plugin once its tail has passed with no notes in (Bitwig's default suspend, Cubase) stopped it for
  good unless its track was selected (found on ro-mono-303, a user in Bitwig). Idle, it still sleeps
  by itself. No sound change; a check in `drumulatorplugintest`, which passes. Not tried in Bitwig.
- 2026-12-01, Linux: `core/analog.h` used `size_t` without `<cstddef>`, which Apple's headers bring
  in and Linux's don't, so 0.1.0 didn't build there (found building the release tags for Linux).
  Now included.
- 2026-11-30, UX, for the next version (not released): the factory tape (`Drumulator Save3.wav`) is in
  the machine's ROM list as an extra (`RomSpec::extra`, new in host/Roms.h): the plugin's ROMs window
  and the Plugin Manager list it, optional, and say what's missing without it (the memory starts
  cleared), but a unit without it is whole: no reduced-mode badge, no "[~]", no first-start prompt.
  Before, only the README and the guide named it. `website/src/data/roms.json` gets it only once a
  Plugin Manager that reads `extra` is out: an older one would show every Drumulator without the tape
  as "[~]". Host test: without the tape the unit loads whole.
- 2026-11-30, accuracy round 4, the hiss: every output now hisses as the parts' data sheets say
  (`core/hiss.h`), always on and running on while the analog board sleeps, added at the host's rate
  as the SP-12's is. Each sample/hold holds 13.4 uV RMS of the level DAC's output stage's noise
  (6C LF356 and the AD7523's feedback resistor through the DMX-88's 220 ohm into 2000 pF, and
  kT/C), new each 48 us frame; the holds' followers, the fixed filters' parts (through the filters),
  the toms' SSM2044 (0.95 uV/rtHz at the channel's scale, through three poles at its cutoff now) and
  the I/V stage; the mixer's resistors and amp at its noise gain, with RT2's pole. MIX OUT at the
  default MIX: -115.9 dBFS RMS (peaks -103 dBFS), at full MIX -106.7; a full snare peaks 100 dB over
  it. The real units' floors (-65 to -79 dBFS) are their recording chains' (see "The hiss" above).
  - CPU: the hiss alone 19 ns a sample (0.09 % of a core at 48 kHz; Gaussian draws from a quantile
    table, four to a 64-bit draw: the first version's four uniforms a draw cost 84 ns). Bench at 48
    kHz: kit 2.18 % (budget 2.5 %), everything 3.59 %, idle 0.96 %.
  - Against golden-3 the outputs differ by the hiss alone, at most -88 dBFS (a tom jack with its
    filter swept open, where the SSM2044's noise is widest). New golden renders: golden-4.
  - Tests: plugintest's silence checks now take "under -90 dBFS" (only the modelled hiss), sleep
    checks that the hiss runs on; the state and corners checks turn it off (`Machine::setHiss`, tools
    only) to compare the board sample for sample. Service checks, corners, plugintest, the host test
    and auval pass. A/B scenes 101-114 reloaded with it.
- 2026-11-30, release check: the machine against `RULES.md`.
  - **Windows:** `long` was 32 bits there in three places. `PluginProcessor.h`'s `kNoTick = -(1L << 40)`
    wouldn't have compiled, the resampler's sample count would have wrapped after about 3.6 hours at
    the board's rate, and the session's saved resampler phase (a raw struct) had another size than on
    macOS. All are `int64_t` now, and macOS's state layout is unchanged.
  - **The audio thread:** the MIDI IN board's byte queue is reserved at 4 KB (1.3 s of the line), so
    a MIDI byte in the unit's MIDI mode no longer allocates.
  - **MIDI mode under a DAW:** 300 four-note chords sent back to back (as a DAW sends a step) play all
    1,200 notes, so the firmware's software UART keeps up and needs no pacing (the TR-909 lost 1 in
    1,200). `drumulatorseq --trace` missed a sound restarted while it still played (its size counts
    up to 0, so a restart is a drop) and counted the firmware's clearing write (FFFF): fixed.
  - **Level:** the beat scene at the default knobs peaks at -9.8 dBFS (the TR-808's -11.4, the
    TR-909's -2.4).
  - **Deadline,** paced: the worst block takes 5.9 % of its time at 128 samples, 9.2 % at 1024.
  - The README and the plugin's own text (the procedure, PART, the scope's hints, the status line,
    the key list) rewritten in `website/COPY.md`'s voice. The bar's tooltips stay as every machine has
    them. The key list's MIDI notes now include 40 (snare) and 44 (closed hi-hat).
  - Bit-exact against golden-3. plugintest, the host test, corners and auval pass.
- 2026-11-29, UX: MIX VOLUME, METRONOME VOLUME and the slider read their 0-10 scale to two decimals
  (one before), as every Lemus machine's printed-scale readouts now do; the trimmers keep their %.
  Plugin and host tests pass.
- 2026-11-29, fix: a value typed in a host for RT4 or RT3 was taken as the raw 0-1 wiper (50 % typed
  put it at the end of its travel); each float parameter now parses its own readout back, and
  plugintest checks every readout types back to its value.
- 2026-11-27, UX round 4 (bit-exact against golden-3; drawing only): the rear redrawn from the rear
  photograph, flat and straight on: the case's outline (the lid's rear face with the jack plates set
  in, the gap under it, the sloping bottom pan), each jack as its kind (black 1/4 in bushings,
  nickel RCAs), POWER's rocker in its opening, MIDI IN on its flange with its two screws. The print
  re-measured: caps 2.9 mm on a 4.3 mm pitch (it was 2.6 on 3.5). A plug is seen end-on, and its
  cable drops into the gap beside its jack's print, so no label is covered. The tags under the
  cables and the box of help below the rear are gone: the cable shows the output in use, the bar
  lists them, and hovering a jack or POWER shows a tooltip as the top's controls do. The front:
  tapered fluted knobs with the line on the cap and a tick on the skirt, each key in its dark well
  with the cap's bright ridge, the pads' curved lip, the panel's front edge below the frame. The
  rear's case is drawn once per screen scale. SERVICE laid out as the TB-303's, TR-808's and
  TR-909's: the whole main board from photographs, its 66 chips by the schematic's grid codes
  (pointing at one names it and what it does), the keys, LEDs, pads and pots placed from the panel
  (the board is the panel mirrored), with the tom filters' corner traced from a close-up, its
  trimmers and test points live (docs/panel.md, "SERVICE"); the parts drawn as the photographs
  show them (the teal mask, pads, legs, sockets, the print's outlines and grid codes). A wide scope
  under the board (its probe on LO TOM, H/M TOMS or MIX OUT, rendering that jack whether the host
  has its output on or not); cards for the frequency and peak to peak, the trimmers with SET UP,
  the procedure, and the part with a list of every chip by grid code. A fix found on the way: a jumpered
  filter at rest never started ringing (the model sat at exactly zero, where a circuit has noise);
  jumpering now starts it from a microvolt, and SET UP reads 1200.0 Hz, 3.6 Vp-p (a new plugintest
  check). SERVICE's slider resistor (SEL. VAL. RES.) is no
  longer a setting: its value isn't printed and nothing says how units differed, so it stays at the
  model's 165k (the top of the slider at the firmware's 240 BPM).
- 2026-11-25, UX: the rear shows a cable in each channel jack whose output the host has on, tagged
  with the output's name (MIX OUT always has its cable), as the TR-808's and TR-909's rears show
  theirs (the tags dropped in UX round 4); hovering a jack or POWER says what it does, and the bar
  lists the outputs on. Unlike the
  808's and 909's jacks, the Drumulator's aren't switched, so there is nothing to plug in by hand: the
  sound stays in MIX OUT (bit-exact with every output on or none, a new plugintest check). Clicking
  to plug cables in, as the 808 and 909 do, was tried and dropped: on this unit it was a second
  switch for the same output.
- 2026-11-25, the factory's segments (behaviour): a recording of E-mu's tape
  (`Drumulator Save3.wav`, README "ROMs") is loaded into a new instance's memory by the firmware's own
  LOAD, the tape into CLK/CASS IN (`Machine::factoryState`), kept only if the display shows GOOd.
  The recording's two channels are one tape a few samples apart, each with a dropout LOAD rejects
  ("bAd"), and short pairs as uneven as 272 + 136 us, where LOAD in the model takes nothing past
  230 + 160 (docs/firmware.md, "Cassette"); `core/tape.h` aligns and averages them, reads the halves
  through a comparator (51,217 halves, none breaking the format) and plays them back at 390 and 195 us. With them the firmware shows GOOd
  and all 36 segments hold patterns. Against unit 3's video, which plays every factory pattern in
  order: 25 of the 36 are the best match of all 36 at their place (rhythm, bass, snare and hat bands),
  6 more have every hit in time there, and 5 plain beats match 70-80 % of their hits, where the
  video's labels are uncertain (its other unit has LinnDrum sounds). Cost: a new instance's state
  takes 0.12 s more to make, once per process; the sound bit-exact against golden-3.
  `drumulatorplugintest` checks it (segment 51 plays; without the tape, or with one cut short, the
  memory is cleared); `drumulatorseq` takes `--tape` and a `tape` command.

- 2026-11-25, accuracy round 3 (checks only; the model unchanged, golden-3 stands): the tom filters
  against the units by their 2-8 kHz bands at a range of trimmer positions (`tools/compare/trimfit.py`
  for the energy, `single.py` per trim): unit 1's three toms sit within 0.5 dB of the model at the
  SM's 1.2 kHz trim, the default; unit 2's are brighter, as if its RT3 were trimmed to 1.4-1.5 kHz
  and its RT4 above that (the trimmers' spread; SERVICE reaches it). The energy left over hardly
  moves with the trim (the toms' energy lies below the filter's rest). The hats and ride by their
  band energies over time (`tools/compare/envelope.py`, which the recordings' codec keeps): the
  closed hat within 0.5 dB in every band above 2 kHz, frame by frame; the open hat within 0.5 dB for
  its first 80 ms (its later frames reach the recording's noise floor); the ride within 1 dB above
  4 kHz, 3-4 dB under the model at 1-4 kHz after its first frame (its one isolated hit).
- 2026-11-25, accuracy round 2: six free recordings of real units (`private/reference/youtube/README.md`,
  every hit identified by correlation with the model). Each sound's isolated hits against the model
  (`tools/compare/single.py`: aligned on the onset, one gain, the energy left over, octave bands),
  units 1 and 2: bass 1.0/1.4 %, snare 1.0/1.1 %, rim 1.6/1.3 %, clave 1.3/1.1 %, cowbell 2.3/1.6 %,
  claps 3.0/4.1 %, hi tom 4.5/1.2 %, mid tom 4.3/1.2 %, low tom 8.6/1.5 % of the hit's energy; the
  octave bands within 1 dB to 4 kHz (the clave's 125-500 Hz +2.5 dB, where it has little; unit 2's
  low tom +4 to +7 dB at 2-8 kHz, its trimmer's spread; 8-16 kHz is the recordings' noise floor).
  Changed: the level law, 2 dB a step (a guess) to 2.31 (fitted to unit 2's sweep, within 0.4 dB at
  every level; its everyday snare 6.9 dB under the top and the factory patterns' accents 7.3-7.9 dB
  apart agree); the toms' FILT pulse in direct play 5 ms (the SM's "about 5 msec") to 9.8 ms, what
  OS 3.00's MIDI mode holds (the pads' path: 9.0 ms), which brought the toms' 4 kHz band from +1.4
  to +0.5 dB. Found and fixed on the way: the PERC. and DRUMS LEDs were swapped (the unit starts in
  PERC., SM p.17). Against golden-2: -30.8 dBFS. CPU: kit 1.92 %. A/B scenes of the recordings
  against the model, sample-aligned (`private/reference/scenes/youtube/make_scenes.py`): unit 1's
  143 single hits, and unit 2's LEVEL sweep, where every one of its 30 hits lands within 0.5 dB of
  the model's level for it (the level-15 hits alone scatter by 0.3 dB).
- 2026-11-25, UX round 3 (bit-exact against golden-2): SERVICE on the bar (after REAR, as the other
  machines order it): RT4 and RT3, the tom filters' IF trimmers (host parameters, saved; drag,
  shift, wheel, double-click to the SM's trim), each with the frequency its filter resonates at, and
  their test points LT OSC and MT OSC to jumper (the filter rings, on its jack and the mix); the
  slider's select-on-test resistor (47k-470k, default 165k).
- 2026-11-25, UX round 2 (the machine bit-exact against golden-2): SYNC's lag measured, 0.52-0.85 ms
  from CLK/CASS IN's pulse to a step's sound in EXTERNAL CLOCK mode, 0.70 ms on average; the plugin
  reports 0.7 ms on top of the resampler's 18 samples and holds the host's MIDI back by as much (as
  the 303, 808, 909 and 101 do), so steps and MIDI notes both land on the host's grid. New plugintest
  checks: the lag against the reported latency; SYNC end to end through a host's playhead (waits,
  plays from the host's clock, stops with it).
- 2026-11-25, UX round 1 (bit-exact against golden-2): against CONTRIBUTING's list and the shipped
  machines' views. The rear measured from the Commons rear photograph (jacks, POWER, MIDI IN, the
  print, the notices, the marks) in place of a sketch; the knobs' and the slider's tooltips name the
  parameter as the host does ("Mix Volume  7.5"), as the TR-808's; "POWER OFF" as the others say it;
  A/B source and scenes (`host/`: every sound at two velocities, a beat), rendered through the
  installed plugin. Held: the bar (SYNC, REAR, ?) from PanelFrame.h, its tooltips; keys click,
  right-click latch, Escape; the knobs' drag, shift, double-click and wheel; a warm load, POWER's
  boot, the whole unit in the session; no reset button; the ROM prompt's text (host test); Space left
  to the host; keys by place (usKey); measured art.
- 2026-11-25, CPU round 1 (bit-exact against golden-2): the toms' cutoff coefficients only when pin
  13 moves; a filter with nothing in and nothing held skipped (exact zeros). The analog board idle
  0.99 % to 0.30 % of a core; at 48 kHz idle 0.77 % to 0.71 %, one hit 0.87 % to 0.78 %, sequencer
  1.07 % to 0.92 %, kit unchanged (2.18 %: both toms' transients need their coefficients every step;
  the once-a-frame option is plan item 3). Left: the Z-80 0.6 %, the resampler 0.2 %.
- 2026-11-25, accuracy round 1: the fixed filters discretised exactly for the held input (matrix
  exponential) in place of the trapezoidal rule: against ngspice, 2.8 dB off at 20 kHz before,
  0.0001 dB after. The controller in the SM's microcode order (the CPU's word after the channel's
  step): retriggered sounds used to end a sample past their zero every time; now only when the
  firmware's own stop/location race says so. The SSM2044's Q path and the SM's trim procedure run on
  the model: the default trim is where it reads 1.2 kHz (wiper 0.469, rest cutoff 795 Hz; the
  ideal-ratio estimate gave 764 Hz). Sleep on any settled output (a held DC included). New check
  set parts: `tools/spice/suite.py`, `tools/service/check.py` (power-up, POOF, the SM's whole button
  table, scan period, sound check, the metronome's 1.41 ms pulse, the tom trim), `drumulatorcorners`.
  Largest change against golden-1: -28.9 dBFS. CPU: kit 1.99 % to 2.09 %.
- 2026-11-25, build: phases 1-5. Z-80 and CTC from MAME 0.266 (ZEXDOC, ZEXALL 67/67), the board
  running OS 3.00 (boot, POOF, keys, display, slider calibrated 40-240 BPM, the sequencer records and
  plays, the MIDI mode), the sound generator and the analog board, the plugin (em-drums-d, Eddr) with
  its panel measured from the SM's drawing and a photograph. kit 2.0 % of a core at 48 kHz.

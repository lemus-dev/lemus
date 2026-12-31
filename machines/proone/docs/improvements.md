# Pro-One: what we know is wrong, and the plan

What the model gets wrong or hasn't checked, as the transcription and the comparisons with the real
units found it (`docs/circuit/`, `docs/model.md`, `docs/firmware.md`), and what is planned. The
target is Rev 1.2 as TM100A draws it. There is no unit to measure; the references are recordings
other people made (below).

## Known inaccuracies

### Sound

- **Self-oscillation's third harmonic: one unit, at one moment.** The restored unit
  (uDYKXtQ7CAk 22:37, 2.40 kHz, oscillators off, RESONANCE at its stop, CUTOFF about 5) has H2
  -39 dB, H3 -20 dB, H5 -43 dB re the fundamental, the same from 136 Hz to 6 kHz; the model at the
  same settings has H2 -50, H3 -45 dB. The H3/H5 pattern is a soft, tanh-like limit (a hard clip
  would put H5 about 10 dB under H3, not 23), and it can't come from the drawn circuit: the 4-pole
  low-pass bounds OUT D to about 2 V peak at the oscillation (stage A's buffer swings +-6 V and
  stages B-D each pass 1/sqrt(2) at the pole frequency), so U110 stays under about 7 V against its
  13.5 V rails and the CA3280's input under half its +-I_D (whose transfer has hard corners
  anyway). Against the open two-saw drone of the same take the unit's sine is +8.5 dB, the model's
  +6.3: the real oscillation is about 2 dB bigger (within the mixer knobs' reading), still far
  from U110's rails. The take is the loudest moment of the video (-5 dBFS RMS against -9 to -25
  elsewhere), so the recording chain's preamp is the likelier source. Two other units are clean
  nearer the onset (8T-moFbZ0tI 5:15-5:38: H3 -50 to -70 dB; qVz97c_4ywU 12:40, 65 Hz: H3 -51 dB),
  as the model is (H3 -53 to -63 dB at RESONANCE 5.8-6.5). Waits on data (below). (A note of
  2026-11-24's first round read this take's RESONANCE as 6.3: the knob's highlight taken for the
  pointer's end; it is at the stop, 9.6-9.7.)
- **The self-oscillation's floor: 45 Hz on one unit, 32 Hz here.** uDYKXtQ7CAk 22:31-22:34 sweeps
  CUTOFF down at RESONANCE 9.6 and holds 45 Hz for 2.5 s; the model's floor (CUTOFF 0, R1175's
  +0.150 V at pin 12, A_IO 0.9) is 0.5 octave lower. Within the parts' spread (the CEM3320's A_IO
  0.7-1.3; R1175 5 % is +-0.4 octave), so the printed values stand. Waits on data: a second unit's
  floor.
- **The open filter's top harmonics: 2-3 dB under one unit's.** A saw with the filter open
  (uDYKXtQ7CAk 5:58, 116.5 Hz) against the model at the same pitch: re the saw's 1/n, the unit's
  harmonics are -0.2 dB at 10 kHz and -1.4 dB at 16 kHz, the model's -1.9 and -4.2. Four poles at
  the cell's gain limit (gMax 3.0: 35 kHz) take 3.3 dB at 16 kHz; the data sheet's 3.6 would take
  2.4. Waits on data: the recording chain's own top end is unknown.
- **The CEM3320's large-signal behaviour is the data sheet's, not the chip's.** No die decode or
  transistor-level model exists; the cell's input diode, current limits and the buffers' swing are
  modelled from the data sheet. Overdrive from the mixer (all three MIX knobs high) is unchecked
  against a recording.
- **Noise level and spectrum: a placeholder.** 15 mV in 20 kHz at U107-14 (×3 of the junction),
  white. Not fitted; the clipping of the ×214 preamp at high MIX NOISE depends on it.
- **The CEM3340 triangle's level (0–5 V) is assumed**; it sets OSC B's and the LFO's triangle
  levels and the summers' offsets.
- **The PITCH wheel's range (±8 semitones) is chosen**: the stops aren't documented (TM: at least a
  fourth).
- **0 dBFS = 7 V at AUDIO OUT** is chosen to the Lemus level (RULES.md); no recording gives the
  unit's absolute level.
- **The 3340 comparator delay (1.1 µs) is the SH-101 machine's fit**, not this unit's.
- **AUDIO IN's level (0 dBFS = 1 V)** is chosen.

### Behaviour and features

- **MIDI notes are keys:** they go through the firmware's 10 ms key scan, so each sounds 5-10 ms
  after it comes in, as a key does on the unit; the plugin reports the 7.5 ms average as latency.
- **Firmware is ours** (`docs/firmware.md`): every documented behaviour holds (`tools/fwcheck`);
  these are chosen, to check against recordings: arp/sequencer gate = the clock's square (50 %),
  the step on its rising edge, the first note at once, UP/DOWN without repeated ends, RETRIG's
  return to the newest held key, the transposition lasting while the sequence plays, SEQ 1's
  power-up notes (SEQ 2's are measured), the 10 ms scan and 1 ms T1 poll.
- **AUDIO IN's cable is the DAW's side-chain**: it goes in when the host has the bus on and sound first comes in, and stays in through silence until the host turns the bus off; in, the side-chain feeds the jack and the noise is cut off, as J7's switch does, and AGATE is the clock. The bus being on isn't enough, since AU hosts (Logic, GarageBand) keep it on with nothing routed. REAR draws the cable in the jack.
- **SYNC is the DAW's clock in J3 GATE/CLK IN.** Known, none of it reported:
  - The clock and the DAW's notes come as they are. The firmware reads the clock each millisecond and the keys every 5 to 10, so
    on a grid line the clock is there first: an arpeggio's chord drawn on the grid plays its notes in order, but where it changes
    to another chord, or a sequence is transposed, that line's step is still the old one's. For the same reason a chord that ends
    on a line plays its next note too, for about 5 ms.
  - Its steps come 3 to 4 ms before the DAW's grid. The reported latency stays the notes' 7.5 ms, so turning SYNC on moves
    nothing in the DAW.
  - A sequence starts with its second note when Play is pressed after SEQ 1 or SEQ 2 is chosen, and later goes on from the
    step it stopped at. The first note comes as the switch is turned, before any clock, and is over within a millisecond while
    the DAW is stopped. A real one does this: stepped from an MC-4, Vince Clarke's never played the first note
    (One Two Testing, November 1982). An arpeggio held before Play does the same.
  - The LFO starts over with an arpeggio's first note, an outside clock doesn't. So a chord played by hand while the clock is low
    has its first note cut to a millisecond, and the next line plays its second.
  - With a plug in AUDIO IN its gate is the clock, SYNC or not, as on the unit.
  - A chord that comes in the last few ms before the clock falls plays its first note only that long. The ones after it are on
    the grid.
  - In a loop shorter than half of Sync Clock's step (a 16th at 1/4) the clock never falls, so it stays on one step.
  - GarageBand tells a place far off for a block after Play, 3 ms as recorded. There is no step for that (`host/StepClock.h`): a line the DAW
    leaves within 3.5 ms, as far ahead as the clock sees, isn't one. With a first block longer than that it would be a step too many (not recorded).
- **SYNC: PATTERN** (2026-12-31; `firmware.md`). A bank transposed with a panel key as its note plays, and saved right then, opens
  transposed: the first note after that plays as much higher, once.
  Where the DAW changes Sync Clock in the very block in which a held note is struck again, step 1 can come up to a step late, once. SYNC
  from PATTERN to HOST with RECORD on and a bank selected can open the gate for up to 1 ms, once.
- **Not emulated:** J6 FILTER CV IN and J2 CV IN as inputs; CV OUT and GATE OUT as
  outputs; the digital interface (TM100A 5-4); power-on transients; warm-up from cold.
- **Panel:** the legends use Michroma (OFL) squeezed into each measured ink box, a stand-in for
  the panel's Eurostile Heavy. The keys' depth is ±3 mm (`docs/panel.md`).
- Known (card #273): a session saved with a key held lets go of that key after it loads, unless the DAW
  holds it again then. Notes outside the keyboard fold onto its keys (24 and 36 both press the lowest),
  so the note-off can stop a different key held live. The bypass release does the same. Nothing done: no
  DAW or user shows it.

### Reference data

| Unit | Where | What it has | Known settings |
|---|---|---|---|
| A restored unit with a TM2 replacement keyboard | `private/reference/youtube/uDYKXtQ7CAk/` | every section in turn, dry, talk between takes; self-oscillation; sequencer power-up scale; arp NORMAL/RETRIG | spoken, partial |
| A J-wire unit "needing a service" | `T4LN3BZGrog`, `_0m4_5P4xFM`, `qVz97c_4ywU` | saw, pulse, triangle, sync, noise, filter, envelopes, A/B against clones and plugins (order not always stated) | spoken, partial |
| A third unit | `gmggShFrKFU` | A/B against the Behringer | partial |
| A fourth unit | `-0P_bdel2x0` | a dry, unclipped performance (arp, sequence) | none |
| Others | `private/reference/youtube/SOURCES.md` | demos with effects or stereo | none |

## Budget

- **CPU:** every workload under 6 % of a core, `drone-res-48k` under 4 % (proposed 2026-11-24 as
  the last measurements plus about 10 %; the first proposal, 14 %, was from 12.5 % before the
  2026-11-16 solver fix and on a busier machine; confirmed 2026-12-07). Last measured 2026-11-24
  after CPU round 1 (best of 5): `drone-res-48k` 3.21 %, `bass-48k` 4.5 %, `note-48k` 2.1 %,
  `sync-sweep-48k` 2.64 %, `everything-44k` 5.6 %, idle 0.07 % (asleep 97 %); worst 64-sample
  block 6-16 % of its duration between runs.
- **Check set baseline:** 2026-11-12, golden renders `build/proone-golden-1`; service checks 26/26
  (`tools/service/check.py`); SPICE suite 6/6 (`tools/spice/suite.py`: filter response within
  0.08 dB, resonance onset within 0.2 %, oscillation within 1.1 cents and 0.5 %, noise preamp
  within 0.02 dB); firmware checks 31/31; plugin test and host tests pass; auval passes.
  2026-11-16: golden renders `build/proone-golden-2` (after the solver fix below; the renders
  before it are `build/proone-golden-pre`); `proonecorners` 0 of 309 cases failing at 44.1 and
  48 kHz. 2026-11-24: golden renders `build/proone-golden-3` (the same as -2's state, rebuilt),
  `build/proone-golden-4` (after drift), `build/proone-golden-5` (after the LFO fit and the
  CEM3320 noise); every check passes. 2026-11-25: `build/proone-golden-6` (the filter envelope
  through a sleep: the same renders), `build/proone-golden-7` (the control feedthrough and the
  rest point); every check passes; bench best of 5: `drone-res-48k` 3.03 %, `bass-48k` 4.18 %,
  `everything-44k` 5.16 %. 2026-12-01: `build/proone-golden-8` (the Lemus level: -7's renders x 10/7).
- **Check set:** `proonecorners` (`tools/corners`: the controls' extremes at 44.1 and 48 kHz;
  fails on an unconverged solve, broadband noise with MIX NOISE at 0, output out of bounds;
  `--only`, `--rate`, `--wav`), `proonebench check`, `prooneplugintest`, `tools/service/check.py`,
  `tools/spice/suite.py`, `proonefwcheck`, `proonevcfcheck`, the host tests, auval.

## Plan, in order

1. ~~The full-resonance oscillation's shape~~ (2026-11-24: one unit, likely its recording chain;
   waits on data, below).
2. ~~Per-section comparisons~~ (done 2026-11-24 against uDYKXtQ7CAk read take by take, see Done;
   what the video couldn't settle is under "Waits on data"). T4LN3BZGrog's unit "needs a service"
   by its owner's account (PW vanishing at 8, MASTER TUNE at 2 o'clock): left out.
3. ~~The firmware's chosen behaviours against the arp and sequencer takes~~ (2026-11-24: all
   agree, see Done).
4. ~~CPU: bit-exact trimming~~ (done 2026-11-24, see Done). Left, none of it bit-exact: the
   CEM3320's four diode logs a sample (about a quarter of the time), the resonance Newton's tanh
   (6 %), the oscillators' BLEPs (10 %), the decimator (6 %); a faster log or tanh would move the
   rounding, fewer internal samples the sound. At 2-6 % of a core there is no call for them.
5. ~~Drift~~ (done 2026-11-24, see Done; each instance its own streams the same day). Left: a
   check against a long held note of a warmed-up unit (none found).
6. ~~The CEM3320's control feedthrough~~ (done 2026-11-25, see Done). Left: its sign and size on a
   real unit (an untrimmed chip's are its own; a recording of a filter pluck with nothing in the
   mixer would show both).
7. UX: the panel's mouse and keys against the shipped machines once more when one of them changes.

Waits on data: the 8021's ROM (part 1-039) would replace our firmware; raw recordings of a unit
(notes per octave, filter sweeps at RESONANCE 0/5/10, noise levels, envelope snaps, an arp) would
settle the level, noise and filter overdrive; a CEM3320 die photo the cell's large-signal law. A self-oscillation at
RESONANCE 10, oscillators off, recorded dry at a known moderate level (or a scope trace of U110-7)
would settle the third harmonic; the uDYKXtQ7CAk unit's -20 dB stands alone. From the uDYKXtQ7CAk
reading (2026-11-24), where its knobs were hidden or read only to +-0.5: the PW law (both
oscillators give a 1/3 duty at a pointer read 4.7-5.5, the model 42-46 % there; its sweep passes
50 % near the vertical pointer, which contradicts it), the LFO triangle's level (with LFO
AMOUNT fitted to the saw's and square's swings, the triangle's is 1423 cents on the unit, 1458 on
the model: 2.4 % under; the data sheet's 0-5 V is kept), the
CUTOFF pot's taper (the unit's middle sits 0.4-1 octave under the model's with the ends matching),
the envelope times (shapes match; times within a knob's reading), GLIDE's law (5.9 octaves a
second at a pointer read 3.2, the model's at 2.6), the noise level. A video with the knobs in
clear view at each setting would settle each.

## Tried and dropped

## Declined

## Done

- 2026-12-31, UX (the board's #45; unreleased): **SYNC: PATTERN, MIDI notes 24 and 25 play SEQ 1 and SEQ 2.** SYNC's list has OFF, HOST with
  its steps, PATTERN; the app has it too, OFF and PATTERN. What it does: `README.md`; how it works the unit: `docs/firmware.md`, "The
  sequences from notes". The notes and the DAW's clock under them are shared (`host/PatternNotes.h`), the hand on the switch is the
  Pro-One's own (`core/patternplayer.h`). PATTERN is a new parameter, "patterns", not automatable; "sync" stays the switch it was. The
  latency stays 7.5 ms. With it off the sound is the same to the bit (14 renders through the processor, SYNC off and on HOST). Known: a key held on the panel transposes
  the sequence, as on the unit; with a plug in AUDIO IN its gate is the clock, so the notes start the sequences but don't step them.

- 2026-12-30, fix (card #19, unreleased, shared `host/Roms.cpp`): **a big ROM folder no longer slows the start.** The Pro-One needs no
  ROMs, but every start looked through the whole ROM folder twice for artwork with JUCE's walk, which asks the system about every
  file several times: 3.8-4.0 s with 100,000 files on an M5 Max, 15 s for a user. One walker on `std::filesystem` now does every
  search of the ROM folder, every machine's: 0.07 s. What is found doesn't change. Things to know: JUCE keeps a drive's root as
  "D:", so the walk adds the separator; a link to something gone counts as a file, as before; a folder named only with dots and
  accented names on macOS are known differences (card #19's plan). Shared tests: testBigRomFolder, testRomFolderEdges.
- 2026-12-29, fix (card #272, unreleased): **recording a sequence goes where it should, and a project keeps it.** Recording went into
  the bank that last played, not the one just chosen. A project saved with RECORD on opened with that bank empty: our firmware took
  the switches, as it found them, for a new recording, and that begins by emptying the bank. Now none counts as moved when a session
  opens, so nothing is emptied, and a recording that was going on is over. It first went on, with the switches saved a second time beside
  the sequences: wherever those two differed (a switch the DAW moved as it saved), opening emptied a bank again.
  Tests in `prooneplugintest`, "Recording". The renders are the same.
- 2026-12-29, fix (card #270, unreleased): **the arpeggiator notices every time the keys come up.** Our firmware only did so while
  GATE was high. With the keys up between two notes, the next chord waited up to a step and went on where the last one had got to, and
  with SYNC on, chords shorter than a step fell silent after the first. The renders are the same (`proonebench check`).
- 2026-12-29, feature (card #269, unreleased): **SYNC, the DAW's clock in GATE/CLK IN**, as ro-mono-101 has it: a square at
  1/4 to 1/32 while the DAW plays, which steps the sequencer and the arpeggiator and gates REPEAT/EXT in the LFO's place. Off
  in a new instance and in a session from before it; none in the app. REAR shows the cable. With SYNC off it plays to the last
  bit as before (`proonebench check`, and 12 renders of the sequencer, arpeggiator, REPEAT and AUDIO IN). The square's code
  is ro-mono-101's, moved to `host/StepClock.h`. `lemustest_proone` plays the nine recorded DAWs to it, `prooneplugintest`
  chords and transpositions on the grid. It first held the clock up under an arpeggio's first note, and back until the keys
  were in, so that chords always came out tidy. A real one's jack doesn't do that. Taken out (Chris: as realistic as possible).
- 2026-12-09, ux: the panel repaints only when something it shows has moved (the keys, GATE, the
  wheels, POWER, AUDIO IN, IDLE, the status line, a control's value); it repainted the whole panel
  30 times a second at rest, which costs CPU on Linux (GitHub #9). Mouse and keyboard still
  repaint at once. Plugintest, the host tests and auval pass; no sound change.
- 2026-12-07, ux: AUDIO IN's pill first on the bar (host/PanelFrame.h's shared side-chain pill, as
  every machine with a side-chain has it): "AUDIO IN: DAW SIDECHAIN", dim until sound comes in on
  the side-chain, lit while the cable is in; report only (the DAW is its one source). Its tooltip
  and a line in the key list say to route a side-chain to it; the status line no longer repeats it.
  Plugintest, the host tests and auval pass; no sound change.
- 2026-12-07, ux: the rear is flat (RULES.md: rear views straight on, no perspective or shadows,
  textures allowed): the drop shadows, the lighting gradients and highlights went (jacks, rocker,
  fuse cap, screws, plug, cord, the cheeks' shaded edges); the wrinkle paint and the wood grain
  stay. The DAW's cable leaves the plug to the right and drops clear of AUDIO IN's legend.
- 2026-12-05, ux: the panel looks like the unit, and the DAW's side-chain is AUDIO IN's cable.
  - The view is the top as seen from above, as the photos are: the front rail's face (a strip under
    the keys, with the Sequential Circuits badge in deep shade) is gone, since it can't be seen from
    above; with it the badge's artwork place. The window is 417 mm tall, was 442.
  - The knobs as the knob set's photos show them: a soft shadow, 40 flutes round the skirt lit by
    where they face (the light from the upper left), a satin top, the white line from the centre to
    the top's edge. The wheels as rims rising out of their slots, lit in the middle and falling away
    at the ends, their grip ribs and raised bar turning with them. The wrinkle paint as a fine
    pebble (one tile), the print area's satin sheen and its step into the well, the fascia's lip
    over the keys, the white keys' shade under it and their front edges, domed screws, mahogany
    with grain, the badge's shadow on the deck.
  - REAR: the wrinkle paint and wood, the red FUSE/PRESS cap, the voltage selector between its
    screws, the rocker with its moulded I and O (the panel prints no legend: POWER, ON and OFF were
    ours), the mains cord, and the DAW's cable in AUDIO IN while its side-chain plays in.
  - AUDIO IN's cable is the DAW's side-chain, as on the other machines: in once the host has the bus
    on and sound comes in, out when the bus goes off; no click, not saved with the session (an old
    session's cable is dropped). `prooneplugintest` checks the bus on with nothing coming in (no
    cable, the noise sounds), sound putting the cable in (the noise cut off, through silence), the
    session not holding it, the bus off taking it out; `--panel --snapshot` saves the rear with and
    without the cable.
  - Artwork drawn as a PNG took the opacity of the last colour set (the host's `drawWithin`), so the
    badge was drawn at 45 %; fixed in `host/Artwork.h` for every machine.
  - Renders: `proonebench check` exact against golden-8; plugintest, the host tests and auval pass.
- 2026-12-05, ux: the artwork places never drew. The driver named the four marks
  `sequential_circuits`, `pro_one` and their rear twins while the panel draws each by its place
  (`maker`, `name`, `rear_maker`, `rear_name`, panel.json's "place"), so a file in
  `artwork/proone/` was found and loaded and then never shown; the boxes stayed empty. Each mark is
  named as its place now. `lemustest_instrument` checks that every place takes its file under the
  name the panel draws it by, and that the panel shows it (`PROONE_ART_PNG=out.png` saves the view).
- 2026-12-05, ux: an endless tail (RULES.md, "The shell"). The sequencer and arpeggiator play
  with no notes coming in, and Bitwig's default suspend and Cubase stop calling a plugin once its
  tail has passed with no notes in, except on the selected track: the sequence would stop for good.
  `getTailLengthSeconds()` was 110 s, now infinity (JUCE's kInfiniteTail); the machine still sleeps
  by itself when settled. `prooneplugintest` checks it and still checks that RELEASE 10 dies within
  110 s. No sound change.
- 2026-12-01, level: the Lemus level for a monophonic instrument (RULES.md: one note of the
  default sound, C4 at velocity 100, about -18 dBFS RMS over its first second, peaks around
  -6 dBFS). 0 dBFS was 10 V at AUDIO OUT, which put that note at -21.3 dBFS RMS; it is 7 V now,
  -18.3 dBFS (`prooneplugintest` checks it, within 1 dB of -18). Its peaks are at -10.9 dBFS, not
  -6: a filtered saw's crest is 7.4 dB, and peaks at -6 would put the RMS at -13.4, so the RMS
  decides (the same day the rule dropped its peak figure for monophonic instruments). Every render is the old one times 10/7 (+3.1 dB; `build/proone-golden-8` against -7,
  within float rounding). The loudest A/B scenes (self-oscillation, A/B 193-196) peak at
  -2.4 dBFS; every source at 10 with the filter open reaches +1.3 dBFS, as the unit's output stage
  would at its +-13 V. `proonecorners` bounds peaks by those rails in volts now, not by full scale.
  RELEASE 10 dies under -120 dBFS in 103 s at VOLUME 10 (stated tail 110 s). The A/B tests match
  levels, so they sound as before.
- 2026-11-30, ux: a key held on the panel through POWER is down when the firmware starts (RULES.md,
  a warm unit). The board's reset cleared the keys with the CPU's state, so a held key stayed silent
  until pressed again; the keys are the keyboard's contacts and now stay as they are. The Pro-One's
  manuals give no power-up key combinations, so this changes only what a held key does. Tested in
  `prooneplugintest`; renders exact against `build/proone-golden-7`; `proonefwcheck`,
  `proonecorners` and the host tests pass.
- 2026-11-30, ux: checked against RULES.md. Fixed: a NaN or infinite sample from the host at AUDIO
  IN went into the circuit, and the filter's state then stayed NaN until a reset; such samples are
  silence now (`prooneplugintest` feeds 50 ms of them and the machine plays on, within 0.1 dB).
  The controls were looked up by name on every block (54 lookups); their values are found once at
  construction and read by index. A test types every readout back. The renders are the same
  (`proonebench check build/proone-golden-7`: exact). `lemusdeadline_instrument proone --paced`
  misses no block: at 128 samples avg 3.6 %, worst 18.1 % of the block's time (OSC A OCTAVE's
  switch); at 1024 avg 12.5 %, worst 24.1 % (RESONANCE swept while notes play).
- 2026-11-29, ux: knob readouts to two decimals (one rule for every Lemus machine: a readout on
  the printed scale shows two decimals). The 0-10 knobs read 0.00-10.00, MASTER TUNE -5.00 to
  +5.00 with its sign; the switches and choices are unchanged. Tests in `prooneplugintest`. Sound
  unchanged.
- 2026-11-25, accuracy: the CEM3320's control feedthrough (plan item 6), and a thump after every
  pause. The data sheet's "Pole Frequency Control Feedthrough" is 60 mV typical, 200 max,
  untrimmed, over pin 12's -25..+155 mV (the plan's "-45 dB" was a misreading); the Pro-One has no
  trim on pin 13 (R1155 1.5K fixed). Modelled as a constant 1.48 nA offset at stage D's cell
  output (`Vcf3320::Parts::iOs`): stage D's DC sits iOs/G over I_REF, so OUT D shifts 60.6 mV over
  the data sheet's range and 49.9 mV over the CUTOFF knob's (`proonevcfcheck`), almost all in the
  bottom octaves; past +155 mV it holds (1/G would run without bound under heavy modulation). The
  sign is unknown and chosen (OUT D rises as the filter closes). Heard: a filter pluck from
  closed moves by -38 dB at most, a resonant one -47 dB; a resonance just past its onset with
  nothing in the mixer now starts at the envelope's step (-29 dB) where it crept up from the
  chip's noise (-56 dB). The filter's rest point now includes pin 12: it is solved at the first
  sample after any reset, for that sample's pin 12.
  Testing it turned up an older fault: every note after a pause started with a step of about
  0.28 FS under 40 Hz. A sleep (and a power-on, a session) reset the filter to rest with 0 V at
  IN A, while the running oscillators average several volts there (a saw's mean through a
  DC-coupled mixer), so C143 charged again at each note. The rest point now has the oscillators'
  average in (`Voice::Impl::restSIn`: saw and triangle half their swing, a pulse its width, OSC
  A's saw under SYNC the ramps OSC B's period leaves; the PW knobs alone): after a sleep 0.020
  under 40 Hz, kept awake 0.030 (a plugin test). Golden renders `build/proone-golden-7`: under
  30 Hz the first note's step is gone (`note-48k` 0.092 -> 0.010 peak, `sync-sweep-48k` 0.086 ->
  0.018); above 30 Hz every level within 0.04 dB. Bench unchanged (best of 5: `drone-res-48k`
  3.03 %, `bass-48k` 4.18 %, `everything-44k` 5.16 %, idle 0.06 %).
  Tests adjusted, both to what the circuit does: AUDIO IN's "cuts the noise off" now waits for
  the DC-coupled mixer to settle after its knobs and compares with nothing in the mixer (the
  filter's own feedthrough, -94 dB) instead of exact silence; `proonecorners`' "wheels" case (OSC
  B on its own frequency at full depth) is chaotic, broadband at 44.1 kHz (flatness 0.35) and
  tonal at 48 and 96 kHz, no solve unconverged: no flatness check (the old rest point's offset had
  hidden it). Check set: corners 0 failing, 0 unconverged; service 26/26, SPICE suite, firmware
  and VCF checks, plugin and host tests, auval pass. The A/B scenes: unchanged within 0.1 dB.
- 2026-11-25, accuracy: the filter envelope through a sleep, and the A/B scenes against their
  recordings. The A/B scenes (uDYKXtQ7CAk) had been built from the video's knob readings, and
  many sounded off: held notes with knob sweeps had become separate notes, keys were guessed
  (the LFO takes 20 semitones high), OSC B and the second saw of the filter drone were missing,
  REPEAT was off, the noise clicks had a saw under them. Each scene now follows its recording frame by
  frame: the key held while the unit sounds, and the control under test steered to the
  recording's pitch, brightness, resonant peak, self-oscillation frequency, retrigger period or
  click decay, ours calibrated against that control. After: pitch within 1 cent (median) where the
  oscillators are the subject, the self-oscillation sweeps within 0.14-0.43 octave of spectral
  centroid (they were 0.6-6 octaves off), the clicks' decay within 4 % and centroid within 1 %.
  This tests everything but the knobs' laws, which stay under "Waits on data". Three takes were
  cut down or left out where talk covers the unit.
  One model fault turned up: when a note had died away the machine slept and reset the whole
  voice, filter envelope included, so a note after a pause started its filter from 0 where the
  unit's starts from the last note's release (the CEM3310 goes on releasing behind the closed
  VCA). Three noise clicks 0.7 s apart with FILTER RELEASE about 8 came out with the third darker
  than the unit's by an octave of centroid. Now the filter envelope is kept through the sleep and
  released over the time asleep in one closed-form step on waking (`Voice::sleep`, `slept`,
  `Env3310::skipRelease`); sleep still costs nothing. A plugin test checks that the next note's
  filter envelope is the same after a sleep as with the voice kept awake (4.41446 V both; 0.0004 V
  before the fix). Golden renders `build/proone-golden-6` exact (no workload plays after a sleep
  with the filter releasing); bench unchanged (best of 5: `drone-res-48k` 3.16 %, `bass-48k`
  4.45 %, `everything-44k` 5.49 %, idle 0.07 %); `proonecorners` 0 failing, 0 unconverged; service
  26/26, SPICE suite, firmware and VCF checks, plugin and host tests, auval pass.
  Found and left (above, "Known inaccuracies"): the self-oscillation's floor (45 Hz on the unit, 32
  Hz here), the open filter's top harmonics (2-3 dB under the unit's at 10-16 kHz). Readings
  corrected: the self-oscillation at 16.0-16.4 kHz (uDYKXtQ7CAk 22:25) is CUTOFF about 6.6 on
  ours, not the 10 the video seemed to show; the model goes superaudio at about 7 as TM 1-7 says.
- 2026-11-24, UX round 2: the key scan's lag reported as latency. The forum's reports on the shipped
  machines read for what applies here (t/48: the 808's host-synced steps came late in Logic's
  bounces, fixed by reporting the firmware's lag): the Pro-One has no host sync, but a key reaches
  GATE 5-10 ms after it goes down (the firmware's scan, docs/firmware.md), and MIDI notes come in
  as keys: they sounded 5.1-10.0 ms after the host's grid, 7.5 ms on average. The plugin now
  reports 7.5 ms with the decimator's latency (`ProOneProcessor::kLatencySeconds`, as the SH-101
  reports its scan's), so a host puts notes on the grid on average: measured +0.03 ms, -2.4 to
  +2.5 ms (the scan's own spread, as on the unit). Nothing held back: there is no clock to align.
  The A/B scenes' onsets are the unit's audio onsets, so ours now lines up with them (it ran 7.5 ms
  behind). Plugin test, host tests, auval pass; golden renders untouched (the machine alone).
- 2026-11-24, UX round 1: CONTRIBUTING's list walked against the shipped machines' panels (the
  SH-101 the reference, the MS-20's and the Minimoog's rounds for the items). Found and fixed: the
  mouse wheel moved a knob 0.25 a notch (0.05 with shift) where every other machine moves 0.08
  (0.02), and did nothing over a switch, OCTAVE or the MOD wheel: now 0.08/0.02, it steps a switch
  up the panel and OCTAVE clockwise for a positive wheel, and moves the MOD wheel; OCTAVE took a
  click left or right of its pointer as down or up: now a click steps it clockwise and round,
  shift- or right-click back, a drag points it (the SH-101's rotaries); a drag moves a lever to the
  position nearest the mouse (a click as before: a two-position lever flips, a three-position one
  moves toward the click); the control's tooltip is the host's parameter name and value text, as
  on the others (it was the panel's label and a bare number); MASTER TUNE's value reads as printed,
  5..0..5 about its centre, -5.0 to +5.0 (it read 0-10; sessions unchanged underneath); a session
  keeps the wheels where they were left (it reopened them at rest); a session loads settled at its
  settings at the next block's start, as a new instance with them starts, rather than stepping
  there from the old operating point (the mixer is DC-coupled into the filter: a thump where DRONE
  holds the VCA open; done in the audio thread, the Lemus shell running this processBlock under its
  own lock), and prepareToPlay settles at the controls it will play with. The key list says the
  new clicks. Held: the frame from `host/PanelFrame.h` (bar, REAR, ?, status, latch, Escape, key
  list), keys by place (`usKey`), Space to the host, drag and shift-fine 1/5, double-click to the
  default, sliding along the keys, the latched keys' status in the accent colour, a plugin load as
  a unit that has been on (the voice at rest at its settings; POWER in REAR boots it), MIDI notes,
  pitch bend and CC 1 on the keys and wheels. Snapshots: `prooneplugintest --panel --snapshot DIR`
  (the panel, a knob's and a switch's tooltips, the key list). New plugin tests: the wheels in a
  session, the settled load, MASTER TUNE's text both ways. `proonecorners`: four cases with nothing
  at the input and the resonance just past its onset start from the arithmetic's residue now that
  the voice starts at their settings (no longer kicked by the defaults' DC), noise-like until they
  lock: exempt from the flatness check, the convergence counts still on them (plan 6). Golden
  renders exact; plugin test, `--panel`, host tests, `proonefwcheck`, `proonecorners` 0 of 309,
  service checks, auval pass.
- 2026-11-24, CPU round 1: bit-exact trimming. What the profile showed computed every sample though
  its input rarely changes is now cached on the exact input: each CEM3310 segment's step factor
  (two exp a sample per envelope), the CEM3320's cell gain (an exp and a pow), the three
  exponential converters' frequency (an exp each, before drift), the VCA's control current (four
  logs: kept while the envelope holds), the glide's slew (skipped once settled, where it is the DAC
  exactly). The probe's cutoff (an exp and a pow a sample, for the tools) is computed when asked
  for; the noise generator draws only while MIX NOISE or AUDIO IN can be heard, the noise preamp
  runs only off its rest state, D112's clamp and the follower's decay are constants. Golden renders
  `build/proone-golden-5` exact for every workload; instructions `note-48k` 1979 -> 1401 M (-29 %),
  `bass-48k` 3364 -> 2629 M (-22 %), `everything-44k` 4071 -> 3587 M (-12 %), `drone-res-48k`
  2422 -> 1676 M (-31 %); time `note-48k` 3.12 -> 2.1 %, `drone-res-48k` 5.26 -> 3.21 %,
  `everything-44k` 5.80 -> 5.6 %. A render whose MIX NOISE moves off and back to 0 draws its noise
  from a different place in the stream than before (the same noise, statistically). Check set:
  plugin test, host tests, `proonefwcheck`, `proonecorners` 0 of 309, service checks, SPICE suite
  pass. What is left is under Plan, 4.
- 2026-11-24, accuracy: each instance its own unit. The noise generator, the CEM3320's noise and
  the drift ran from fixed streams, so two Pro-Ones in a session hissed and wandered in step (their
  noise summing coherently, 6 dB rather than 3). `ProOneProcessor` now seeds each instance
  (`Machine::setSeed`, `Voice::setSeed`); `ProOneProcessor::fixedSeeds(true)` or `PROONE_SEED=0`
  gives the fixed streams (the plugin test, the host test, `proonecorners`; lemus-render for
  repeatable A/B renders); the tools that drive `Machine` directly keep seed 0 (`proonebench`:
  every golden render exact). New plugin test: two instances differ, two with fixedSeeds are
  bit-identical.
- 2026-11-24, accuracy: per-section comparisons (plan item 2). uDYKXtQ7CAk (a restored unit, dry)
  read take by take from its 1080p video against its audio: settings with their uncertainty,
  notes, moves and measurements in `private/proone/reference/scenes/uDYKXtQ7CAk/events/`; 29 A/B
  scenes of the steady takes, the unit's clip against ours sample-aligned with MASTER TUNE
  matched, in `private/proone/reference/scenes/ab/` (`make_real_scenes.py`; `compare_scene.py` and
  `env_compare.py` compare per note). Found and changed:
  - **The LFO's rate, x 0.83** (`core/voice.cpp`, model.md): the unit spans 0.0955-34 Hz between
    the knob's stops, the same 8.5 octaves as drawn (0.116-40.4 Hz) 0.27 octave lower; owner's
    manual 0.1-30 Hz. Now 0.096-33.5 Hz. The LFO has no trim: one factor stands for the chip's
    constants and its 5 % parts.
  - **The CEM3320's own noise** (16 pA/sqrt(Hz) into IN A, the data sheet's -86 dB at 20 kHz):
    a resonance with nothing at the input started from the arithmetic's residue, 200 dB further
    down, so it took tens of ms longer at RESONANCE 10 and near the onset didn't start (5.5: still
    silent after 1.5 s); now it starts from noise within 0.1 s, as the unit's does. The hiss is
    -97 dBFS with the VCA wide open. `proonecorners` turns it off (`Voice::setFilterNoise`): it
    measures noise as a solver's failure, and near the onset this noise is what the resonance
    grows from.
  Checked, no change: OSC A's FREQUENCY range 1488 cents (model 1500); the OCTAVE steps
  1.995-1.997 (5-7 cents short each: the unit's trim); the saw's harmonics within 0.3 dB of an
  ideal saw (the model's within 1 dB); the pulse's spectrum at the duty measured (H2..H5 -7/-28/
  -12/-16 dB, the model -6/-38/-12/-14); the LFO saw ramping up, its square at 47 % (model 49 %),
  saw-to-square depth 1.30 (model 1.35); the CUTOFF's span at full RESONANCE, 45.2 Hz (pointer
  0.4) to 7.73 kHz (6.0), 7.4 octaves as the model's (49.6 Hz to 8.57 kHz), a third unit "stuck
  around 50 Hz" at the bottom (qVz97c_4ywU 12:42); the oscillation's onset at about 6.3 on the
  dial (the model 5.5-6.0); GLIDE a constant rate in log pitch (5.9 octaves a second), AUTO only
  legato, NORMAL after a key-up too; the amplifier's decay shape (its dB slope steepening as Q104
  turns the VCA off, 150 to 220 dB/s on the unit). CPU: within noise (`everything-44k` 5.80 %).
  Golden renders `build/proone-golden-5`.
- 2026-11-24, accuracy: drift. The oscillators' and the filter's slow wander with temperature,
  always on (`core/machine.*`, docs/model.md "Drift"): one board temperature walk (1 K rms, 600 s,
  Ornstein-Uhlenbeck, pulled back to tuned, stepped per render call in closed form, asleep too,
  from tuned at power-on); the CEM3340s compensate their exponential scale, so the oscillators
  move linearly (+0.4 cents a kelvin, both, an estimate from the parts' kinds) plus a walk each
  (0.3 cents rms, 600 s); the CEM3320's control scale is q/kT with no tempco resistor, so the
  poles move by V12/V_T dT/T (to about 19 cents a kelvin at the ends of pin 12's range). Over 20
  minutes each oscillator stays within about 0.7 cents and their beat within 0.9 cents.
  `Machine::setDrift(false)` for tools. CPU unchanged (bench within noise: `everything-44k` 5.77 %,
  was 5.73 %). The golden renders move by the phase that builds up (`drone-res-48k` -4.7 dB at its
  largest); new golden `build/proone-golden-4`. Check set: plugintest (sleep still bit-identical:
  both sides step the same walks), host tests, `proonefwcheck`, `proonecorners` 0 of 309,
  service checks and SPICE suite pass.
- 2026-11-24, accuracy: the arpeggiator and sequencer takes (uDYKXtQ7CAk 10:53-16:03, read take by
  take from the video, `private/proone/reference/scenes/uDYKXtQ7CAk/events/seq-arp.json`) against
  the firmware's chosen behaviours (docs/firmware.md): the gate is half the step (0.49 +- 0.03 in
  the cleanest take; 0.50-0.51 in another); the first step sounds at once; UP/DOWN over 5 keys is
  an 8-step cycle, the ends not repeated; transposition lands on the next step; RETRIG re-attacks
  every step (+4 dB in 30-40 ms at 0.29 s steps), NORMAL triggers once; the power-up sequence falls
  a semitone a step and wraps (SEQ 2's measured scale). All as modelled; no change. The LFO as a
  clock reached 27 Hz in the video (a step of 35 ms) with the knob unread.
- 2026-11-24, accuracy: the self-oscillation's third harmonic (plan item 1), above under "Known
  inaccuracies": the unit's tanh-shaped H3 can't come from the drawn circuit and sits at the
  video's loudest moment; two other units are clean nearer the onset, as the model is. No change;
  waits on data. (This entry first said the take's RESONANCE read 6.3; it reads 9.6-9.7, corrected
  the same day.)
- 2026-11-16, fix: two fixed-count iterations took what they had. The VCA's control current
  (Q104's junction with R1143, four fixed-point passes) doesn't converge at all below about 0.62 V
  at U115-14 (I_ABC under 8 µA): it swung between 0 and v / 3.9k and ended on 0, so every release
  stopped dead about 40 dB under the sustain, and up to 0.7 V the gain was up to 2.6 dB short
  (RELEASE 10 at VOLUME 7: cut from about −60 dBFS to silence 61 s after the key was let go). The
  PITCH wheel's deadband diodes (30 passes) did the same within the first 16 % of the wheel's
  travel either way: the bend sat at 0 cents, then jumped 35.6 cents. Each now checks its own
  convergence (the error under 1e-9 of the current; four VCA passes settle only above about
  2.7 V) and, where it hasn't converged, solves by Newton on the junction's voltage (at most 8
  iterations). The release now fades on as Q104 turns off (under −120 dBFS 91 s after a RELEASE
  10 note at VOLUME 7, 105 s at full level: the stated tail is now 110 s, was 90), and the bend is
  smooth from the centre (1 cent at 5 % of the travel, 28 cents at 15 %). The wheel's current is
  now solved only when the wheel moves (it was solved every internal sample): 22-31 % fewer
  instructions per workload (`note-48k` 2861 → 1967 M, `drone-res-48k` 3512 → 2409 M). The
  CEM3320's Newton never needed more than 4 of its 6 iterations over the corners at 44.1, 48 or
  96 kHz; it now allows 10, and a sample that still doesn't converge is done again from where it
  started in 2, 4, 8, 16 steps. Capped at 3, millions of samples would be retried, and steps of
  two lengths mixed leave broadband noise (20 cases, median flatness up to 0.55): the retry is
  the safety net only. Every solve counts its unconverged samples (`SolverStats`, in the voice's
  probe), and `proonecorners` (`tools/corners`) renders 309 cases of the controls' extremes at
  44.1 and 48 kHz (46 s of CPU, 11 s on 18 cores) and fails on any unconverged solve, broadband
  noise with MIX NOISE at 0, or output out of bounds; the densest legitimate case (OSC B at audio
  rate on the filter, OSC A's frequency and width) measures 0.175 against the limit 0.2. With the
  old solves it fails all 618 (the VCA in every case, the wheel in the bends; the VCF none); now
  0, and none retried. Proved by crippling: the VCF at 3 iterations without the
  retry fails 278 cases; with it, 20 on noise; the junctions' Newton at 2, 618. `proonebench`
  against `build/proone-golden-pre`: the VCF bit-identical (24 M samples of random and extreme
  inputs, old against new), the renders differ only where the VCA was unconverged: release tails
  and attacks, at most −50 dBFS (`everything-44k`'s arpeggio), −59 dBFS (`note-48k`), and
  −140 dBFS idle (the VCA's leak at VOLUME 0 is now −150 dBFS, was exact zero); new golden
  `build/proone-golden-2`. Service checks, SPICE suite (unchanged to the digit), `proonevcfcheck`
  (unchanged), firmware checks, plugin test and host tests pass; auval not run (no install).
- 2026-11-12, build: first playable. Firmware to the manuals, the analog board at component level,
  the panel from panel.json, the check set.

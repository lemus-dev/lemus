# E-mu Proteus/1 XR: what we know is wrong, and the plan

What the model gets wrong or hasn't checked, as the firmware runs (`docs/research.md`), the circuit
(`docs/circuit.md`) and the comparisons with recordings of real units found it, and what is planned.
"Real" is a Proteus/1 or /1 XR in a recording unless it says otherwise; they share the wave ROM and
the factory presets.

## Known inaccuracies

### Sound

- **LSI #1 is MAME's model.** Its interpolation (the "tone" bits' kernels), envelope slew, level
  curve and pan law are MAME's reconstruction from the firmware and E-mu's patent, not measured.
  Against the recordings, the A/B scenes' notes rendered (`tools/compare/compare.py`, third-octave
  bands 20 Hz-16 kHz, rms, 2026-12-12): Stereo Piano 2.1 dB, Hall Strings 1.6 dB, Vibe n Me 3.5 dB,
  El. Piano 3.5 dB. abscan's whole-scene spectrum: 1.8, 1.3, 2.5, 2.0 dB.
- **Pan direction: MAME's, confirmed.** MAME takes nibble 15 as left, linear weights p/15 and
  (15-p)/15; the firmware writes 8 - pan (the manual's -7 = hard left). The "pop kit" clip on Rock
  Drums 1 (scene 1071) settles it: every lone hit's L/R balance matches the recording within
  0.1-0.5 dB, the kick on nibble 8 (+1.0 recorded, +1.1 ours: the linear law's 1.2 dB lean at
  centre) and the snare's two voices on nibbles 15 and 0 (-1.7, -1.6). Reversed, each would flip
  sign. MedicineDrum's hits agree too.
- **Multi-voice presets' pans.** Stereo Piano (voices on nibbles 7 and 13) and Hall Strings (9, 10,
  4) come out mirrored against the recordings, note by note (Stereo Piano: 68 at -4.5 dB recorded,
  +4.5 ours; 57 -3.0, +3.4), with the same width (L/R correlation 0.75 recorded, 0.77 ours). No
  layer levels explain it under the linear law: a voice on nibble 7 is at most 1.16 dB right. Vibe
  n Me (8, 11, 5) is one source in the recording (correlation 1.00, -1.3 dB on every note) and three
  in ours (0.94, +0.5 to +4.3). The same clip set's kits and single-voice presets agree, so the law
  holds and these presets differ: the recordist's unit is a Proteus/1, firmware unknown, ours the
  XR v2.30. Other pianos and strings of banks 128-190 and 384-511 fit worse (band rms 3.1-22 dB,
  near mono). Waits on data: another recording of Stereo Piano, Hall Strings or Vibe n Me, best
  from an XR.
- **Stereo Piano's bass.** Settled 2026-12-12: the +17 dB at 62-80 Hz was the transcription's
  timing (attacks up to 180 ms early, the bass notes held over the next ones). With the attacks
  timed on 23 ms frames the 50-80 Hz bands are -1.5 to +1.5 dB.
- **Under 125 Hz.** Ours holds 3-12 dB more than the recordings at 20-125 Hz in Vibe n Me and
  El. Piano, but 42-45 dB under the clip's total (Vibe n Me): the unit is DC-coupled (no capacitor
  on the sheet), so the recordist's interface or encoder likely cut it. Not audible.
- **El. Piano at 1 kHz.** +6.6 dB at the 1.0 kHz band, +4.3 at 1.3 kHz. One recording, one preset;
  the transcription's velocities (the loudest tenth taken as 112) or the preset's velocity filter
  could explain it. Waits on data.
- **Treble.** Ours is 3-5 dB brighter than the Stereo Piano recording at 6-10 kHz (4.9 dB at
  6.3 kHz) and within 1 dB of the Hall Strings and El. Piano recordings, +3 dB on Vibe n Me at
  8-13 kHz: not a general difference.
- **Output stage.** Modelled from the schematic and within 0.001 dB of ngspice
  (`tools/spice/suite.py`); the parts' tolerances (1 %) are not.
- **Level.** Set by Lemus's level standard (RULES.md, below in the README). The unit's own output
  level isn't recorded anywhere usable.

### Behaviour and features

- **The cursor blinks in software.** The firmware turns the LCD's underline cursor on and off
  every 256 ms (display control 0E, 0C) under the preset number: the panel repaints that cell four
  times a second at rest, as the unit's LCD does.
- **Factory initialization.** A blank battery RAM boots with every channel at volume 0 and no
  sound; a new instance runs the diagnostics' Initialize first (README).
- **VIEWING ANGLE after Initialize.** The firmware's latch copy holds angle 0 while the page reads
  -5 until the page is edited: the firmware's own.
- **User presets.** After Initialize, 064-127 and 191-255 come up "--Default--"; RAM 000-063 and
  128-190 hold copies of the ROM's 256-319 and 320-382, and the ROM has a second bank at 384-511.
  Units left the factory with E-mu's user bank, which the firmware can't restore: a new instance
  loads it from Proteus1XRPresets.syx (an extra in the ROM folder) when that file is there. The
  file's 064-127 match all 63 user presets the manual lists by slot; its 128-255 (Wave Orch4V*,
  Bender Pad, Film Score...) the manual doesn't list, and no second source was found.
- **400001.** Written 0D every main-loop pass (09 at 0x3182); nothing on the sheets found for it.
- **MIDI MODE Omni** after Initialize, as the firmware sets it: one part on every channel.
- **Not emulated:** the volume pot's taper (taken as linear: RT1 50 k).
- A session saved with a key or the pedal held opened still sounding, because the board's restore
  brings back the voices that were playing, and the DAW's note-off had gone out before the save
  (card #273, a user's report on the Korg M1). Since then the shell saves the notes and pedals the
  DAW holds, and lets go of them in the first block after a load, except those the DAW holds again
  then. A project saved before the fix has no such list and still opens sounding: a note-off for that
  key, or All Notes Off, stops it. `testHeldSession` in tests/plugin.cpp checks it.

### UX

- **Logos.** The PROTEUS/1 and E-mu Systems marks are the user's artwork (README, Artwork places);
  the panel draws the XR badge's frame and the subtitle, which are not brand marks.
- **Vents.** Two pairs of slots, as on the Proteus/1 XR units photographed; some Proteus units lack
  them (`docs/panel.json`, vents_note).
- **LED colour.** No photo shows a lit LED; the manual says red. `led_on` is a placeholder red.

### Reference data

| Unit | Where | What it has | Known settings |
|---|---|---|---|
| Proteus/1 (polynominal.com's clips) | `private/proteus/rec/polynominal/` | 15 single-preset clips (piano, El. piano, organ, strings, flute, choir, harpsichord, vibraphone, drums, FX, pads) and 5 mixes, 192-280 kbps MP3 | presets identified by fit: Stereo Piano, Hall Strings, El. Piano, Vibe n Me, B3 Mod->Lesl, ThaiBathHse., MedicineDrum; the rest unsure |

## Budget

- **CPU:** `proteusbench`'s busy workload (32 notes) under 2.2 % of a core at 48 kHz. Last measured:
  1.95 % (2026-12-12, load average 5); idle (asleep) 1.17 %. Paced (`lemusdeadline_instrument
  proteus --paced`): worst block 4.6 % at 128, 9.5 % at 1024, no misses.
- **Check set baseline:** 2026-12-12, golden renders `build/proteus-golden-1` (golden-0 predates
  the level constant and the summer's pole); SPICE suite 0.000 dB to 90 kHz; proteusplugintest all
  pass; lemustest_proteus and lemustest_instrument (the machine's own host checks) all pass; auval
  passes.

## Plan, in order

Nothing the free data can settle is left. Waits on data: the multi-voice presets' pans (another
recording); a second source for the factory bank's 128-255; El. Piano's 1 kHz; the volume pot's taper (a
recording of a VOLUME sweep); the knobs' exact facet count (a sharp photo). DAW pattern changes don't
apply: the unit has no sequencer.

## Tried and dropped

- 2026-12-12: identifying a clip's preset by how much of its attacks up to three templates explain:
  simple presets (Modern Harp, Wide Marimba) fit anything. One note per attack and the band
  comparison of the rendered transcription decide instead.

- 2026-12-12: A/B scenes for "drums: jungle" (MedicineDrum) and "ethnic: asia" (ThaiBathHse.): the
  jungle clip transcribes onto 43 keys (not a drum part; band rms 4.9 dB, +13 dB at 500 Hz), and 14
  of 44 asia notes stand 12-25 dB over the recording at their own pitch
  (`tools/compare/notecheck.py`), so the preset is probably another. Kept in
  `private/proteus/reference/scenes/unsure/`, not opened.
- 2026-12-12, cpu: the DAC kernel's loop without its edge tests once the ring is full: the same
  sums, but the compiler fuses them differently (-132.5 dB against the goldens). Left: it is 12 %
  of the busy workload; a fused or vectorized kernel is a sound change to ask about.
- 2026-12-12: weighting the drum fit by the templates' mean level per band (to find hats under
  kicks): the kit's cymbals make that mean bright, so it weighted the treble down. A second pass on
  the bands above 5 kHz instead.

## Declined

## Done

- **2026-12-25: the ProtoLogic expansion's eight wave ROMs, optional (board #217, #61).** v2.30 lists
  the expansion's instruments and presets 384-511 whether or not its ROMs are fitted, so 80 of the 128
  were silent. With them all 128 play; without them nothing changes. Check: proteusplugintest (by the
  DATA knob: the firmware ignores bank select 3). Not compared with a real unit: we have no recording.

- **2026-12-21, 0.1.4: a bank of preset dumps sent at once lost its last presets.** MIDI IN's
  queue held 65,536 bytes and the plugin hands a host's events over at once, so a .syx file bigger
  than that (E-mu's factory user bank is 67,840 bytes, 256 dumps) lost what didn't fit. The queue
  now holds 256 KB. A single message can't be bigger than 64 KB anyway: JUCE's MidiBuffer keeps an
  event's size in 16 bits. Found on the R-100, which had the same fault. Check: proteusplugintest
  (a note after 270 messages, 71,550 bytes, sounds 22.9 s in; with the old queue 21.0 s, about 23
  messages lost). The plugin's own factory load (Machine::loadUserBank) never went through it.

- 2026-12-16, ux: the LCD's dots even. Each dot was rounded to whole pixels on its own, so at 1x,
  1.5x and 2x dots came out one pixel here and two there (1-2, 2-3, 3-4 px), and at 1.25x whole
  2 px dots sat 11 or 12 px apart (common_gotchas.md, "Uneven LCD dots"). Drawn by area now at 1x
  to 1.5x, each character from a whole pixel, in the ink a 0.55 x 0.65 mm dot in its 0.585 x 0.70
  mm cell averages to; in whole pixels where they keep a character's width within a pixel (2x:
  3 x 4 a dot, 18 px a character), as machines/r100 draws its LCD. Snapshots checked at 100, 125,
  150 and 200 %; view only, plugin test passes.
- 2026-12-15, the MIDI LED blinks (GitHub #12). The firmware lights it for 1.3-2.7 ms a message
  (`proteusrun`), and the panel read the LEDs once a block, so it nearly always missed it. The board
  now keeps which LEDs were lit since the panel last looked, and a flash shows for one frame.
  plugintest checks that a note's flash reaches the panel, once. No sound change.

- 2026-12-12, phases 0-5: firmware v2.30 on Moira, the MFP, LCD, panel and jacks as wired; MAME's
  LSI; the output stage from the schematic; plugin em-digital-p1 (Ep1d); level standard -18.0 dBFS
  (mean of 16 chord starts); plugintest, host test, auval pass.
- 2026-12-12, accuracy 1 (A/B scenes): Lemus AB scenes 1067-1070 (Stereo Piano, Hall Strings, El.
  Piano, Vibe n Me) against polynominal.com's clips, the notes transcribed from each clip and lined
  up by attack. `transcribe.py` now times attacks on 23 ms frames and places each on a 1 ms
  envelope: on a render with known notes, 24 of 25 within 2 ms (before: 47-182 ms early).
  `notecheck.py` finds notes the recording doesn't play (7 at velocity 8, taken out). abscan:
  spectrum 1.8 / 1.3 / 2.0 / 2.5 dB off the recordings, frame by frame 7.8 / 20.1 / 12.1 / 7.7 dB.
  No CPU cost (tools only).
- 2026-12-12, accuracy 2 (drum transcription): `transcribe.py --drum LEN` for kits: hits hold LEN s
  (no end search); the spectrogram runs to 19.9 kHz; a second pass fits hats and cymbals to what is
  left above 5 kHz, timed on their own 5 kHz+ envelope (the clip's hat lands 15 ms after each
  kick). For every preset: onsets from the whole spectrum (was to 10 kHz: lone hats were missed),
  an attack at 0 when a clip starts on one, and each attack fitted only over frames that end before
  the next (a quiet hit took the next loud one's spectrum). "Pop kit" on Rock Drums 1: band rms
  6.3 -> 1.0 dB, per-hit level spread 7.2 -> 2.5 dB; scene 1071 (abscan 0.9 dB). The pitched
  scenes 1067-1070 retranscribed; make_scenes.py runs notecheck itself.
- 2026-12-12, accuracy 3 (the presets' pans): `proteusrun --preset N` selects any of the 512
  presets on the knob (a detent every 30 ms, unaccelerated) in a pre-roll; templates.py,
  velcurve.py and compare.py use it past 127, and compare.py takes `--preset` to render one
  transcription on another preset. Ranked the clips' presets against banks 128-190 and 384-511
  too: the 000-063 picks stand. The multi-voice pans waits on data (above). No change to the
  machine; no CPU cost.
- 2026-12-12, cpu 1: the 68000's ROM and RAM reads and writes straight from the board's arrays
  (no two virtual calls a word; `CpuBus::fastRom`, `fastRam`); the LSI's 8-tap interpolator with
  its kernel steps tabled, the tap positions worked out once a sample and the words read through
  a pointer (the same integer sums). Bit-exact against `build/proteus-golden-1`. Busy 2.10 -> 1.95
  %, idle 1.25 -> 1.17 % at 48 kHz; paced worst 11.6 -> 4.6 % at 128, 10.3 -> 9.5 % at 1024, no
  misses. Left: the 68000 is half the idle cost (Moira's own calls); the DAC kernel (above).
  `proteusrun --sleep` profiles the plugin's idle.
- 2026-12-12, ux 1: walked CONTRIBUTING's UX list against the panel and the shipped ones. Fixed:
  M and E by place (`usKey`, as the M1 and SP-12); DATA drags up and down, a detent every 6 px
  (24 with shift), as the QuadraVerb 2's encoder, instead of round its centre; the key list gave
  the shared mouse lines twice (`drawHelp` adds them) and split its own sentences across the 1U
  panel's two columns: one line each now, over the whole view as the QuadraVerb 2's; the lit LCD
  was far brighter than both lit photos: field and glyphs from each photo scaled by its own plate
  (docs/panel.json, colours_method). Bit-exact against `build/proteus-golden-1`; proteusplugintest,
  host test, auval pass. Holds as they were: the bar, latch and Escape from PanelFrame.h; the
  tooltips (VOLUME with its value); warm load, State -> Reset only (POWER did not boot: ux 4); the ROM prompt
  (name, size, SHA1, CRC); Space left to the host. Waits on data: the knobs are fluted with a
  rimmed face (Audiofanzine 6911578), but no free photo is sharp enough to count the flutes; drawn
  round until one is (ux 3: drawn faceted, about 8).
- 2026-12-12, ux 2: the brand marks never drew: the driver filed the places' files under "emu" and
  "proteus" while the panel looks them up by panel.json's "maker" and "name" (the Pro-One's and
  JP-8's fault); named as the panel does, with a host check (each place's file found under the
  panel's name). The name box was the Proteus/1's glossy ink, 0.6 mm short: x from both fronts'
  letters (agree to 0.3 mm), height from the sharp Proteus/2 XR (caps 6.7, the slash 7.1 mm), now
  39.8 x 7.1 mm. The LCD's glyphs drew at half the photo's brightness: the colour was set at
  VIEWING ANGLE 0, but Initialize leaves -5; set at -5 from the straight-on Commons Proteus/1
  alone (the phone photo's self-lit LCD against a daylit plate can't be scaled by the plate):
  glyphs a5c682 drawn against a6c783 wanted. Bit-exact; all checks and auval pass. The
  machine's host checks are in lemustest_instrument, not lemustest_proteus: ux 1's "host test"
  was the plugin check alone.
- 2026-12-12, ux 3: DATA didn't read as a knob (a flat disc, nothing moved when it turned). Both
  knobs drawn as on the unit: a body of flat facets (about 45 degrees each where Audiofanzine
  6911578 shows their edges: 8, kKnobFacets) turning with the knob and shaded from above, a flat
  face lighter at the top with a rim, a shadow in the well. The buttons drawn as glossy black
  domes. The power legend stretched 'I / O' across a box that held the push-button pictograms
  too: now I, / and O each in its ink box and the two pictograms as measured rectangles
  (docs/panel.json power_pictograms, P2 XR). Bit-exact; all checks and auval pass.
- 2026-12-12, ux 4: POWER came back on at once: it made the machine as a plugin load does, which
  runs the firmware's boot (2.5 s) before going live. POWER now powers on cold and the boot runs
  in real time: the LCD blank about 0.95 s (the firmware's tests), its banner (Proteus/1 XR,
  (c)1990 E-mu v2.30) typed out and held, the play screen at 2.25 s; a plugin load and a session
  stay warm. plugintest checks both (blank at 0.5 s, the banner at 1.5 s, the play screen at 2.5
  s; a new instance's play screen at once). ux 1 had listed "POWER boots" as holding without
  trying it. Bit-exact; all checks and auval pass.
- 2026-12-12, factory user presets: Proteus1XRPresets.syx (256 preset dumps, 000-255, checksums
  good) as an extra in the ROM folder. A new instance boots warm, then gets the file sent into
  MIDI IN at 31,250 baud with 100 ms after each dump, as the factory loaded it (Machine::
  loadUserBank); the RAM that leaves is made once per process (first instance about 0.85 s more,
  the next 0.09 s). A session keeps its own RAM; without the file, nothing changes. plugintest
  checks 064 FMstylePiano, 080 VibrantPiano, 110 Hall2Strgs**, 000 Stereo Piano, and 064
  --Default-- without the file. The host's first-start ROM prompt check (tests/instrument.cpp) now
  skips extras, which never prompt. Bit-exact against golden-1; all checks and auval pass.

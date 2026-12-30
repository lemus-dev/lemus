# QuadraVerb 2: what we know is wrong, and the plan

What the model gets wrong or hasn't checked, as the decode (`docs/dsp1.md`), the research
(`docs/research.md`) and the comparisons found it, and what is planned. "Real" is a QuadraVerb 2 on
firmware 2.01 unless it says otherwise.

## Known inaccuracies

### Sound

- **DSP1's number formats.** The accumulator (24 bits here), the 16-bit delay words (ACC's top 16,
  truncated), saturation and rounding are assumptions: they set the reverbs' low-level tails, the
  idle noise and how the overdrive presets clip. Nothing public settles them; the recordings' tails
  and clipping can.
- **The LFOs' fine detail.** The sine generator's form, the ramp's crossfade shape (the AL3201's
  crossfade fraction X, not found in DSP1's registers yet), the interpolation's precision (8 bits
  here), and the meaning of the rate's and depth's top bits beyond the sign and the pitch mode.
  Pitch intervals and chorus depths follow the AL3201's formulas and check out by measurement
  (`research.md`); the rest waits on recordings.
- **The D/A.** The A/D is from the SAA7360's data sheet (full scale 1.904 V peak at U26A/C's
  outputs through its 10K/12K buffer, the 1.7 Hz DC filter its HPEN pin enables, 97 dB dynamic
  range). The AK4318A's sheet wasn't found (only its sister parts'): its full scale is still taken
  from the maximum output (+17.5 dBu, 2.11 V at U26D/B's inputs) and its filter as flat. Against
  the Line 47 recording the whole chain is flat within 0.2 dB from 40 Hz to 12.7 kHz.
- **The A/D's word length.** The rev C schematic ties the SAA7360's WSEL high (16 bits); the
  firmware reads 18 bits from 1.02 (software history). Taken as 18 bits on rev E (97 dB); the rev E
  schematic would settle it (16 bits: 93 dB).
- **The INPUT LEVEL and OUTPUT pots' taper.** A 10K audio taper (15 % of the track at mid) is
  assumed; the service manual doesn't give it.
- **Idle noise.** -91.8 dBFS at the default knobs through Concert Hall, -95.7 on the Bypass preset:
  the A/D's 97 dB and the D/A's 98 dB as white noise. The Line 47 recording's floor (its own chain's,
  about 58 dB under its wet takes) can't check it.

### Behaviour and features

- **Not emulated:** the optical (ADAT) input and output and the 48 kHz word clock input (a plugin
  runs at the host's rate); the converters' group delay (the SAA7360's 1.25 ms, the AK4318A's
  unknown: a host would take it as latency and compensate it) and the A/D's band edge (flat to
  21.8 kHz, 0.454 fs); sampling (2.00's sampler: decoded words exist, untested).
- **MIDI program changes** are off after a reinitialization, as the firmware sets its globals
  ("MIDI PROGRAM CHANGE: OFF", MIDI page 2); turned on, they load the program.
- **The LCD's icons, their shapes.** Every icon is drawn from CGRAM (`firmware.md`, "The glass"),
  the routes with straight lines where the glass has short angled ones and a double bus line;
  the places +-1 mm. The DIG.IN flag isn't drawn (the optical input isn't emulated); page underlines
  6-9 weren't seen. Better shapes would come from a sharper photo of the lit glass.
- **The self-test** (PROGRAM and BLOCK right held through POWER on, `firmware.md`) reads MIDI JACK
  BAD and OPTICAL BAD, as a unit without loop cables would: the plugin's MIDI out doesn't come back
  to its MIDI in, and the optical I/O isn't emulated.

- **SYNC (host/TempoClock.h).** The DAW's tempo comes in as MIDI clock, and what the delay makes of it is the firmware's
  (`firmware.md`, "MIDI clock"), as on the unit:
  - A new tempo is taken when a beat is 5 ms longer or shorter than the last one taken: from 120 BPM, 121 isn't and 122 is.
  - A tap tempo delay gets the tempo only as it is taken. One chosen after that keeps its own time until the DAW's tempo moves
    that far.
  - It is taken in whole BPM: at 97.3 the delay is 97's, 2 ms a beat off. At 91.5 it is 102's and at 152.5 it is 183's, a slip in
    the firmware's sums.
  - All of a block's MIDI goes in at its start, as before SYNC: a lot of it can hold a clock there back a few ms.

### UX

- **The panel's measurements** come from 800-pixel listing photos (+-0.6 mm, `panel.json`); better
  photos would tighten them.

### Reference data

| Unit | Where | What it has | Known settings |
|---|---|---|---|
| Line 47's unit (YouTube 4X1cvoZA0ts) | `private/qv2/reference/recordings/youtube/` | per preset: an RD-8 take dry, then the same phrase through the unit; its RIGHT output only | firmware 1.0x (8 presets renamed, the rest may differ); presets read from the LCD and the captions (`private/qv2/reference/tools/`); knobs unknown; A/B scenes 276-362 |
| Nikolai Petrov's (uV1mB8_09xY) | `private/qv2/reference/recordings/youtube/` | Andromeda pads, all on preset 93 (its LCD, checked 2026-12-12), no dry reference | unknown |
| Gearfacts (fbT1UR9fpTY) | `private/qv2/reference/recordings/youtube/` | a 2.x unit (preset 65 is "Wack Stack") on Warm Med Hall and two others, over continuous guitar: no clean tail | unknown |

## Budget

- **CPU:** `qv2bench`'s `hall-44k` under 3.5 % of a core (the most of the workloads: the resamplers
  at 44.1 kHz). Last measured: 3.18 % (2026-11-27); at 48 kHz 2.0-2.8 %.
- **Check set baseline:** 2026-11-27, golden renders `build/qv2-golden-2` (8 workloads, exact on
  recheck); `qv2plugintest` all pass; `lemustest_fx` and `lemustest_qv2` pass; auval passes.

## Plan, in order

Nothing the data in hand can settle. Waits on data: DSP1's number formats and the LFOs' detail (a recording with a known input whose
tails reach below -60 dB, and an overdrive preset at a known level: Line 47's floor sits 58 dB under
its takes, and 2.00 changed the overdrives); the AK4318A's full scale and filter (its data sheet); the pots' taper
(a unit or a parts list with it); why four reverb presets ring longer on Line 47's video (a 1.0x
EPROM dump or factory preset bank, or a 2.x unit recorded on Concert Hall with a clean tail).

## Tried and dropped

- 2026-12-05, a reverb gain law fitted to the DECAY readouts: g = 0.25 + 0.75 C/256 for the +C
  instructions matches the readouts of nine reverb types to 17 % rms (C/256: 51 %), but makes the 13
  reverb presets whose tails match Line 47's video 24 % too long. The readout is nominal.
- 2026-12-05, the C register clocked by every +C instruction (the AL3201's C follows the
  accumulator when clocked): each tank section would carry the ones before it; it runs away above
  C = A0h.

## Declined

## Done

- 2026-12-29, feature (card #269, unreleased): **SYNC, the DAW's tempo as the unit's MIDI clock** (host/TempoClock.h),
  for its tap tempo delays. On in a new instance; a session from before it had SYNC loads with it off. The clock runs
  as the DAW does or doesn't play, with no START or STOP, so an echo never jumps at Play.
  - The clock waits while the self-test is on (`Board::selfTest`): the test took it for its MIDI loop, and left the MIDI
    program table at zeros (8C00h-8C7Fh).
  - It first had the firmware take the tempo anew after every change, by writing to its RAM, so that the delay always had the
    DAW's. A real one doesn't do that, and at some tempos the delay jumped while a controller moved. Taken out (Chris: as
    realistic as possible).
- 2026-12-16, ux: **the LCD's dots even.** At 1x each dot's edges were rounded to whole pixels on
  their own, so dots came out one pixel here and two there and the same letter differed with its
  place; at 1.25x to 2x the dots were even but the spaces between characters varied
  (common_gotchas.md, "Uneven LCD dots"). Drawn by area now at 1x to 1.5x, each character from a
  whole pixel, in whole pixels where they keep a character's width within a pixel (2x: 3 a dot,
  every character 19 from the next), as machines/r100 draws its LCD. The glass's icons are
  unchanged. Snapshots checked at 75 to 300 %; view only, plugin test passes.
- 2026-12-15, the panel works while the host is stopped (a user in Reaper: nothing happened until
  Play). The firmware ran only in the host's blocks, and the keys and the wheel waited for one. The
  shell now runs the machine on silence while its window is open and the host isn't calling
  (`LemusProcessor::runIdle`, every plugin). `lemustest_fx` turns the wheel and presses PARAMETER
  with no host: the next preset's name shows and the LED lights. The rendered sound is unchanged.

- 2026-12-12, POWER on with input playing (the qv and qvgt leaked their dry path for a few ms):
  not here. The dry signal is in DSP1's program, and the output amplifier's power-up mute (R116
  470K, C49 1 uF, sheet 2; service manual 2.10) opens about 0.07 s after reset, before the
  firmware loads its first program at 0.16 s, when the program's sound starts while the banner
  shows. qv2plugintest now plays a tone through the boot and checks the first sound's time. Not
  modelled: the reset's own delay before the CPU starts (R12 1M, C3 0.1 uF: about 70 ms).
- 2026-12-12, the release's check against common_gotchas.md: MIDI out no longer allocates on the
  audio thread (Board::takeMidiOut appends into the processor's reserved buffer; it swapped its
  own out each block, so the next byte reallocated). qv2plugintest now types each knob's readout
  back and checks the LCD address wraps both ways in both line modes. Golden renders exact.
- 2026-12-12, POWER boots in real time (ux): POWER on reused the load's path, which runs 1.5 s of
  the boot ahead on a thread, so the unit came back at once. It now only resets the unit and the
  audio thread runs the boot: the banner from 0.09 s, the program at 1.28 s (from the battery RAM),
  the output under -77 dBFS meanwhile (the converters' floor). A plugin load and a session reload
  still boot ahead (a load is not a power-on). The self-test and the reinitialization from the
  panel still work. qv2plugintest checks the time and the silence. Lesson: time a power cycle
  against the firmware's own boot, not just the screen it ends on.
- 2026-12-09, the panel at rest (ux): the view's 30 Hz tick repainted the whole panel, changed or
  not, which costs a share of a core where drawing isn't done by the GPU (Linux). A tick now repaints
  only what changed: the LCD's glass, the meter's LEDs, a key's LED, a knob the host turned; the
  whole view when the power, the boot or the ROMs change. At rest with silence playing: 0 repaints a
  second (was 30 of the whole editor; the shared idle-panel check in lemustest_fx). Sound untouched;
  tests and auval pass.
- 2026-12-05, the reverbs' decay (the A/B scene of Concert Hall sounded peakier than the video): the
  decode stands. On 13 of the 18 reverb presets with a clean tail in Line 47's video, the tail after
  the last hit (T60, 500 Hz-2 kHz) matches ours: median ratio 1.00, most within 10 % (Bright Room
  1.22/1.20 s, Goldfoil Plate 1.72/1.73, Warm Med Hall 2.68/2.63, Spacehall 1.99/2.02). The
  firmware's DECAY readout is nominal: the real unit decays in 0.6-0.9 of it, as ours does. Concert
  Hall, Large Hall, Medium Hall and Vocal Plate ring 1.4-1.8x longer on the video. The likely
  cause is that its 1.0x presets differ there (inferred, not confirmed): 2.01 loads Large Hall and
  Ballad Snare with the same decay coefficient (40h, 3Eh), as it does Vocal Plate and Long Plate,
  yet on the video each pair decays differently, which a fault in our decay gain can't do. A fault
  tied to another setting isn't excluded: the pairs also differ in density, diffusion, damping
  and predelay. No 1.0x firmware or preset bank is public (searched 2026-12-07, `research.md`). Raising our Concert Hall's DECAY until its T60 matches (5.18 s displayed) makes its
  hits 0.7 dB less peaky (the envelope's 95th percentile over its median); the 1.3 dB left is
  within what the takes give on presets whose decay matches (-6.8 to +3.7 dB). Two other decodes
  tried (below). The four scenes say so in their comments. No change to the model.
- 2026-12-03, the LCD controller's address counter (RULES.md's HD44780 line): it counted with a
  plain +1; now 27h runs on to 40h and 67h to 00h (and back) in 2-line mode, 4Fh to 00h in 1-line
  mode, and a cursor shift moves it. Firmware 2.01 never writes past a line's end (none in a walk
  through boot, every key with the wheel, all 100 programs and the self-test), so nothing showed;
  golden renders exact, all checks pass.
- 2026-12-01, the level standard (RULES.md: an effect at unity at the default knobs, a nominal input
  at -18 dBFS): `qv2plugintest --levels` now plays the riff at -18 dBFS RMS (peaks -8.8). All 100
  factory presets: median -0.6 dB out against in, Concert Hall -0.8, Bright Room 0.0; the quietest
  Spacehall -13.5, the loudest +5.5 (the presets' own levels, kept). Already at unity: no change.
- 2026-11-30, the self-test's entry (plan 1): the firmware reads PROGRAM and BLOCK right about 84 ms
  into a boot (1B2Ah) and skips the test when the RAM has just been initialized (20h.3, set at
  199Fh); the earlier tries booted from blank RAM. The plugin couldn't reach it either way: POWER
  booted a new board with every key up, and keys held on the panel arrived after the boot. Now keys
  held through POWER on are down from reset, so the self-test and the reinitialization (PROGRAM,
  COMPARE and BLOCK left) both work from the panel. 2.01's test: LEDs, switches and encoder, MIDI,
  processor SRAM, optical, sample hardware, checksum (OK); out of it on Preset 00, the programs kept.
  Plugintest checks (the test and its screens, the RAM kept, the reinitialization as a new unit's
  RAM); golden renders exact.
- 2026-11-27, build (phases 0-5): DSP1 decoded from firmware 2.01 (`docs/dsp1.md`), the board, the
  unit, the plugin, the panel; first playable.
- 2026-11-27, accuracy round 1: the Line 47 video read (presets from the LCD and captions by OCR,
  takes from the audio); 87 presets compared on the unit's right output: level re dry within -0.4 to
  +0.6 dB of the chain's 2.2 dB (interquartile), spectrum within 0.2 dB from 40 Hz to 12.7 kHz,
  envelope correlation 0.91 (medians); the outliers are 2.00's changes (the Leslies, the hard
  overdrive), a ducker's level and free LFO phases. The reverbs' decay stays open (above). Found
  and fixed: an offline render (a bounce) of a just-loaded instance began in silence while the
  firmware started; it now waits, as the QuadraVerb's does (a plugintest check). A/B scenes 276-362
  (`private/qv2/reference/scenes/line47/`). Golden renders exact; CPU unchanged (hall-44k 2.83 %).
- 2026-11-27, accuracy round 2 (DSP1's number formats): nothing to measure them against. Line 47's
  tails end in its chain's floor 58 dB down, and its overdrive presets are 2.00's changes or at an
  unknown level. Waits on data (above).
- 2026-11-29, checked against RULES.md (the QuadraVerb's fixes after a user's report): **NaN or
  Inf from the host is silence.** One NaN sample stayed in the input filters and held the A/D at 0
  until a reload (the reverb's tail hid it for seconds; the meter shows it: U25 FF). **The boot
  prepares at the host's newest rate**, again if prepareToPlay changed it meanwhile, and the latency
  reported during the boot is that rate's (it was 0 at 44.1 kHz until the boot ended; 52 samples).
  **System exclusive not Alesis's stays out of the firmware**: Logic's 420-byte tuning dump at each
  Play queued 388 bytes ahead of a program change (124 ms); Alesis's own goes in (a program dump
  request is answered, 301 bytes). **Level at the default knobs**, `qv2plugintest --levels` (the
  riff at -6 dBFS peak, all 100 factory presets): out against in median -0.6 dB, 80 % within -2.7
  to +1.7 dB, Concert Hall -0.8 dB, the quietest Spacehall -13.5; a full-scale sine lights -3 dB on
  both columns and never CLIP. The defaults already come out about level, so they stay. Plugintest
  checks for each; golden renders exact.
- 2026-11-29, the knobs' readouts to two decimals on their printed 0-10 scale (INPUT 3.33, OUTPUT
  5.45; was one decimal), the rule for every Lemus knob read on its printed scale: 0.1 steps were
  too coarse to set (a user's report on the MS-20). A plugintest check.
- 2026-11-28, the LCD's dots in whole screen pixels (a user's report on the QuadraVerb: its font
  looked uneven where the pixels didn't line up; this one drew its dots the same way). Each dot was
  a float rectangle, so at 100 %, 125 % or a resized window they blurred into greys, some columns
  darker than others. Now drawn into an image at the screen's resolution and put down 1:1: where
  same-sized dots fit with a pixel between the characters (125 % and up) every dot is the same size,
  with a pixel between dots from 200 %; at 100 % they touch, each edge on the nearest pixel. The
  image has a transparent border: its own edges are smoothed where it lands between pixels, which
  had greyed each character's top row at 125 %. `qv2plugintest --snapshot ... --scale S` draws the
  panel at any scale; checked at 1, 1.25, 1.5 and 2. Golden renders unaffected (panel only).
- 2026-11-27, UX round 3: the LCD's routes: the route bits mapped by setting routes on the ROUTING
  page (IN to a block over the buses, block to block, outputs up and down to the buses, OUT's
  arrows) and drawn; Concert Hall and Octal Process read as on the real unit's glass in Line 47's
  video. Golden renders exact; CPU unchanged (hall-44k 2.69 %).
- 2026-11-27, UX round 2: the LCD's icons, most of them: CGRAM as a 40 x 8 bitmap, the bits'
  meanings found by driving the firmware and checked against Line 47's video (preset 08 Octal
  Process: DLY M, DLY M, PCH M x3, DLY L M R, RVB M x2 on both). Drawn: each block's bracket,
  number, pointer, function, channels and input arrow; the page numbers and underline; PRESET,
  EDITED; the MIDI flag; IN and OUT. Left: the routes (plan 1). Golden renders exact.
- 2026-11-27, UX round 1: the walk against the shipped machines (the frame from host/PanelFrame.h,
  the controls' drag, Shift, double-click, wheel and tooltips as the QuadraVerb's, sessions keep the
  RAM as the QuadraVerb's do); found: no rear panel. Added: REAR in the bar, the rear measured from a
  straight-on photo (`panel.md`), BYPASS and ADVANCE as footswitches, the user's Alesis and adat
  marks on it. Golden renders exact. CPU round 1: none needed (hall-44k 2.63 % against 3.5 %; the
  rest of the budget is fidelity-neutral trimming nobody needs yet).
- 2026-11-27, accuracy round 4 (the meter, MIDI): U25 is active low with the left column on bits 7-4
  and the right on 3-0, each from -32 dB to CLIP (a left-only ramp lights bit 7 at -30 dBFS, 6 at
  -12, 5 at -3, 4 at 0); the panel had them the other way round (a plugintest check now). MIDI
  program changes: the firmware's own default after a reinitialization is OFF; ON works. The
  self-test wasn't reached (above). Golden renders exact.
- 2026-11-27, accuracy round 3 (the converters): the SAA7360's data sheet found. The A/D's full scale
  went from 5.66 V (inferred from the manual's "nominal level") to 1.904 V peak at U26A/C's outputs
  (1 V rms at its buffer = -1 dBFS; the buffer's 10K/12K), +9.5 dB into the A/D at the same knobs;
  its 1.7 Hz DC filter added; its noise 97 dB (was 93). Defaults moved to the QuadraVerb's
  convention: INPUT 3.33 (the stage's unity gain: the host's 0 dBFS reaches the A/D at -0.8 dBFS),
  OUTPUT 5.45 (a dry program comes out at its input level: the Bypass preset within 0.02 dB). Idle
  noise -91.8 dBFS through Concert Hall (was -83). Golden renders: 8 workloads differ by -35 to
  -72 dB (the noise, the DC filter); new set build/qv2-golden-2. CPU: hall-44k 2.63 %. The A/B
  clips rendered again (input at -6 dBFS).

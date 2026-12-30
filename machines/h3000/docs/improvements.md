# H3000-SE: what we know is wrong, and the plan

What the model gets wrong or hasn't checked, as the transcription and the comparisons with the real
units found it (`docs/circuit/`, `docs/model.md`), and what is planned. "Real" is the Vintage
Digital H3000 D/SE recordings (`docs/sources.md`) unless it says otherwise. There is no SE recording
with its dry signal, so every comparison below goes through the D/SE, whose copies of the factory
programs may hold other values than the SE's.

## Known inaccuracies

### Sound

- **The levels spread by up to 7 dB.** Measured on the effect alone, both sides made the same way:
  each clip less the mean of the clips of other programs, ours built as the real clips are (the
  same track with our whole output over it at the set's return level, through the same 128k MP3
  coding). The A/B scenes play the full mixes instead (below, 2026-12-15). Against the median of 22 guitar programs, the real one is louder on 231
  MICROPITCHSHIFT (+7.1 dB), 709 BIG CHORUS ROOM (+6.9) and 581 CANYON (+3.3), quieter on 642
  CRYSTAL ECHOES (-5.6), 723 HEAVEN (-4.6), 724 HELL (-4.0) and 708 BIG AND LONG (-3.7) (before
  the Reverb Factory fix of 2026-12-15, which changed 578, 581 and 717 too). The drum numbers
  from that measurement are void: 213, 230 and 248 made no reverb then. In the full mixes now,
  ours is as wet as the real one (the level between the hits against the level on them) on 213
  DARK ROOM (within 0.2 dB) and 248 SMALL ROOM (0.0 dB), and 2.1 dB drier on 230 LOCKER ROOM. The
  D/SE's own copies of the programs are the likeliest cause of what's left. Waits on data: an SE
  recording of any of these with its dry signal.
- **The Reverb Factory rooms' first echoes are 4 dB louder than the real one's.** On 213 DARK
  ROOM, 230 LOCKER ROOM and 248 SMALL ROOM (drum clips, both sides through the same chain) every
  early echo is at the same time to 0.1 ms, but ours is 4.0-4.3 dB louder over the first 25 ms
  after the first one, and level with the real one from 250 ms. The real room starts more evenly.
  On 563 EMPTY CLOSET the dry part of the return is 6.8 dB louder in ours (the program's "mix: 78
  % wet"), so the D/SE's copy may hold another mix. Waits on data: an SE recording of a Reverb
  Factory program, dry and wet.
- **214 DEATH FLANGE's flange is steady where the real one's comes and goes.** Second by second
  over the guitar clip, the real effect swings from -12 to 0 dB against the track (spread 2.7 dB)
  and is 4-5 dB weaker than ours at 1.7-3.7 s; ours stays within -7 to -2 dB (spread 0.9-1.3 dB)
  from any of six sweep starting points, so it isn't where the random sweep happens to be. Over
  the whole clip the two are level. The sweeps themselves match: the same speed (4.0 and 3.6 ms/s,
  left and right) and range (about 2.5-9 ms), both flanging the left input, the feedback alike.
  Heard on the A/B (scene 507) as more flange in ours. Ruled out (2026-12-16): the six sweeps run
  as the program sets them (delays 45-91 ms at master delay 0 %, depths 40 ms at master depth
  20 %, so 0.4-8.9 ms; rates 15-20 at master rate 6 %; glide on, 4 ms/s), each on its own, as the
  manual describes; fewer lines (one line alone swings 1.5 dB, still short of 2.7); a swing common
  to the recordings (most programs swing alike on both sides, 214 stands out, as do 246 and 578
  less). Left: the D/SE's copy of 214 (the six lines' levels, pans and feedback, which its pages
  don't show). Waits on data: an SE recording of a Swept Combs program.
- **The delay programs' echoes come 3.0 ms later than the real one's.** On 708 BIG AND LONG, 712,
  716 and 718 ECHO BOUND the real return lines up with ours 142 samples earlier than on the
  reverbs (578, 581, 717, 719, 246), whose lag is the page's chain. Could be the D/SE's copies of
  the programs or our model. Waits on data, as above.
- **Each program's return level against the D/SE clips spreads from 10 dB too loud to 10 dB too
  quiet** (2026-12-16; the clip less the track, less the MP3 coding's floor, against our return at
  the set's one level). Guitar: ours louder on 652 (10.3 dB), 642 (7.3), 723 (5.8), 724 (4.7);
  quieter on 709 (9.6), 231 (7.6), 581 (5.3), 519 (5.1), 712 (4.2); the rest within 3.6 dB.
  Drums within 1.8 dB but 555 take 2 (2.8), and 555 take 1 and 562, whose real clips hold no
  return above the coding floor (ours would be 23 and 19 dB down). The D/SE's copies most likely
  set other output levels; the A/B scenes carry a third source with each return matched, to hear
  the rest. Waits on data, as above.
- **652 PSYCHO-PANNER's effect is 7.3 dB louder against the dry than the real one's (scene 516),
  the most of the 22 guitar programs** (the rest within 3.2 dB but 709, 4.9 dB drier; the level
  in the track's gaps against its hits). Both mixes hold the same dry track, matching on the
  onsets within 1 dB; the real return carries no dry of its own (under -27 dB at the chain's
  28.2 ms), so the D/SE's program is fully wet too. Its effect is quieter and lasts longer: over
  the take's last second it holds at about -38 dBFS while the guitar fades 23 dB; ours is 6 to
  10 dB louder and falls 6 dB. The SE's program is Swept Combs at master fdback 95 %, mix 100 %
  wet, master delay 43 % patched to the function generator (continuous sine, amount 50, .54 Hz,
  range 96), so it sweeps 2 to 98 % (read off the display every 0.5 s; an earlier note here had
  it as the Flanger algorithm, swept down to a few percent). The D/SE's copy most likely holds
  other values. Waits on data, as above.
- **The spectral tilt is unmeasured.** The effect-alone measurement of the drum rooms' tilt was
  made while they had no reverb (2026-12-15), and the full mixes agree within 0.5 dB an octave on
  213, 230 and 248 because the kit dominates them. Waits on data, as above.
- **The analog feedback loop is 45 µs late.** The D/A's band-limited step is centred, so the
  wet signal is 8 analog points late. The dry mix and the bypass are delayed to match, but the
  feedback MDAC's path back to the A/D carries the extra 45 µs. It only matters on programs with
  analog feedback and a short digital delay (comb filters), and none of the reference clips has
  one.
- **Unpublished parts.** The Murata filters' responses (fitted to their type, `core/murata.h`), the
  AD7524s' Rfb (10K, their data sheet's typical) and the meter's release (0.3 s, the panel's load on
  C100 isn't on the schematic) are taken, not measured.
- **The THD+N is cleaner than the manual's typical figure.** The service check gives 0.003 % at
  1 dB under clipping, against the manual's ".007 % typical" (the spec is under .01 %), and the
  dynamic range 94.4 dB(A) against "greater than 92". The noise sources (1 LSB rms at the A/D, half
  an LSB at the D/A, 13.7 µV at the output) are estimates.

### Behaviour and features

- **Not emulated:** the -10 dBm input jumpers (the plugin runs at the factory's +4), MIDI THRU, and
  the expansion ports later units have on the back.
- **PEL boot PROMs:** nobody has dumped the six S288s, so the PELs boot from our own 14-word loader
  (`docs/firmware.md`). An owner's dump would replace it.

- **SYNC (host/TempoClock.h).** After a new tempo the echoes take about 7 s to be within 1 % of it, as the OS moves
  them. The unit stays awake for 40 s after a change (of the tempo, or on the unit) while the clock runs.
- **No host parameters but SYNC.** The unit's only controls are the keys and the knob, an encoder the OS
  reads, so a DAW has nothing to automate on the plugin itself. The unit is automated over MIDI, as
  the manual has it: program changes (by ID as reinitialized, or through the program change map)
  and MIDI controllers patched to parameters (FUNCTION, Modulation of Parameters).
- **The OS keeps its screen in the battery RAM.** A power-on comes back on the page it was left
  on, so even a session from before the whole board was saved reopens on its screen.

### Reference data

| Unit | Where | What it has | Known settings |
|---|---|---|---|
| Vintage Digital H3000 D/SE | `private/h3000/reference/vintagedigital` (Wayback copy, MP3 128k) | 27 guitar clips (22 of them programs SE 2.16 has), 57 drum clips (11 on SE programs), brass and vocal clips | factory programs by number; some drum clips with predelay and decay changed (114); the input was most likely one mono source |

## Budget

- **CPU:** `h3000bench`'s `diatonic` (100 DIATONIC SHIFT, a note every 0.5 s) under 18 % of an M5
  Max core at 48 kHz, so 0.18 s of work for each second of audio. Last measured: 14.3 %
  (2026-12-15, with other sessions' builds running; 13.5 % on 2026-12-03). The paced deadline test misses no blocks at 128 (worst 20-28 %) or 1024 (worst
  29-35 %); with other sessions' builds running, its averages swing by 5 points from run to run.
- **Check set baseline:** 2026-12-13, golden renders `build/h3000-golden-4`; service checks 9/9
  (`tools/service/check.py`); SPICE suite 6/6 (worst 0.10 dB, 2.1 degrees with ideal op-amps).

## Plan, in order

1. The analog feedback loop's extra 45 µs: a zero-lag D/A path for the feedback, if a program
   with short-delay analog feedback shows it matters (accuracy).
2. What is left of the CPU (cpu, after cpu round 2): the PELs' dispatch about 55 % of the time,
   the scheduler that interleaves the PELs and the brain about 15 %, the brain about 10 %, the
   resamplers and the analog stages the rest. The PELs and the brain go one instruction at a
   time because the global bus is timed to the cycle; running a PEL ahead would need proof that
   no access in between can see the difference.

Waits on data: an SE recording with its dry signal (levels, tilt, 708/578's channels, 652); a
real unit's knob counts per turn and meter release.

## Tried and dropped

- 2026-12-03: repairing the scratched ULTRA-HARMONIZER from the listing photo (a closing, then a
  band filled from Eventide's image): the photo's scale drifts across the word, so the patch didn't
  line up. The private mark comes from Eventide's own image instead.

- 2026-12-03, cpu round 2: the core built as one translation unit, so the PELs' step() inlines
  into the scheduler: 2.5 % slower on diatonic (a bigger loop), dropped.

## Declined

- 2026-12-03: raising the converters' noise toward the manual's ".007 % typical" THD+N: decided
  against (the model is within the spec, and a typical figure isn't a measurement).
- 2026-12-03: a forum post asking owners to dump the PEL boot PROMs: decided against. Our own
  loader stays unless a dump turns up.

## Done

- 2026-12-29, feature (card #269, unreleased): **SYNC, the DAW's tempo as the unit's MIDI clock** (host/TempoClock.h),
  for the programs that keep time by it. On in a new instance; a session from before it had SYNC loads with it off. The
  clock runs as the DAW does or doesn't play, with no START or STOP. Other programs sound as without it: two takes with
  and without the clock differ as two do whose keys were pressed 10 ms apart.
  - **Asleep it missed a new tempo for good:** the brain runs on and moves the delay, but the PELs, which take it, stand
    still. The display said 618 ms and the echo stayed at 495. So it stays awake for 40 s after a change.
- 2026-12-03, accuracy round 1: the drum set as a second reference (`reference/tools/vd_drums.py`,
  A/B scenes vd-drums). The page's dry take is another take there too (an FIR explains 6-8 dB), so
  the effect is the clip less the other programs' mean. (Its "levels agree within 1 dB on four
  reverbs" compared that against our whole output: corrected 2026-12-13.)
  708's and 578's swapped channels traced to the program, not the DAC ports (718 matches). No model
  change. (Corrected 2026-12-16: the recording chain crosses them, see above.)
- 2026-12-03, cpu round 1: `Board::runPeriod` skips the DAC clocks until the next one is due
  (they were looked at before every instruction, 25 % of the time). Bit-exact on all six
  workloads. diatonic 15.9 → 15.2 %, flanger 11.2 → 9.7 %, reverse 9.4 → 8.3 %, angel 13.7 →
  12.6 %. The bring-up bus counters fill only for `h3000boot` (no measurable change).
- 2026-12-03, ux round 1, against CONTRIBUTING.md's list. The LCD's address counter now runs
  27h → 40h in 2-line mode, as the HD44780 does: the OS writes both lines in one run of 80, and
  line 2 had kept the last screen's text (after LEVELS, "(l findB )" beside the new soft keys).
  The controller's data register is modelled too (reads after an address set). A session now saves
  the whole board (174 KB: the brain, the PELs mid-program, the RAMs, the delay memory, the LCD)
  and reopens on it with no boot, on the same screen; a session with only the NVRAM still boots
  from it. NO ROMS names the four files. New checks: the session's screen, the board's round trip
  (2 s on, the same DAC writes and bytes), a MIDI program change. Bit-exact on all six workloads.
  Held as is: the frame, keys and tooltips (host/PanelFrame.h), POWER, the ROM prompt, Space left
  to the host.
- 2026-12-03, cpu round 2: each PEL runs its own copy of the TMS32010's dispatch (stepAt<0-2>).
  The three PELs go one instruction each in turn, so one shared switch saw three programs
  interleaved and its indirect branch mispredicted; one copy each follows one program's loop.
  Bit-exact on all six workloads. Alternated with the previous build three times: diatonic 15.2
  → 13.5 %, flanger 9.6 → 8.6 %, reverse 8.3 → 7.0 %, angel 12.5 → 11.1 %.
- 2026-12-19, ux round 2 (the panel against the photos). The LCD was drawn the wrong way round:
  its dots were darker than the glass, but on the unit (the display close-up, the product image
  and a listing photo of a lit unit) the lit dots are the brightest, and the unlit ones a little
  lighter than the glass between them. The darker colour had been taken from the gaps between the
  dots. The three colours are now the close-up's three levels. The cream keys now sit in their
  black wells (1.15 mm left, 1.24 above, 0.41 right and below). Their figures are in a squared,
  extended face (Michroma, as the Virus C's panel) and every legend is drawn to its measured ink
  box. Before, every legend was Helvetica at one cap height, with a drop shadow under the key. The
  knob has its measured rim, seam, shadow and a glossy cap. Its finger dish is 12.4 mm (it was
  9.0) at 329.7, 32.8, shaded as a listing photo's profile down through it has it, lit from
  above whichever way it turns: a lit lip, its upper edge in shadow, the inside lighter than the
  cap above and darker below, and one glint along the lower edge. A first try with a highlight
  arc at the top and two at the bottom read as a face. The meter's unlit LEDs are the product
  image's cream with no tint of their lit colour. Drawing only: nothing in core/ or the processor
  changed, so the sound is untouched. h3000plugintest (31 checks) and lemustest_fx (idle redraws
  0 a second, 0 stale pixels) pass. Snapshots at 1x and 2.6x.
- 2026-12-16, the LCD on a 1x screen. At 2.6 px/mm a dot is about 1.7 pixels, and putting every
  dot's edges on whole pixels made some dots one pixel and others two and left one pixel row empty
  through the top line (seen as a line through it, and hard to read). Now as common_gotchas.md,
  "Uneven LCD dots": where whole pixels keep a character's width within a pixel (from 2 a dot),
  every dot is the same whole number of pixels and every character the same whole number from the
  next (the RY30's layout), a gap between dots from 4 (the R-100's); otherwise (1x, 1.5x, 2x) each
  dot fills its cell by area from each character's whole-pixel corner (the K5m's). Snapshots at
  100, 125, 150 and 200 % even. View only; plugin test passes.
- 2026-12-16, the A/B listen (guitar 507-528, drums 546-556). With each program's return matched
  to the real clip's level (the scenes' third source), the scenes sound alike; what was heard
  before was mostly the D/SE's programs' own output levels (see "Each program's return level"
  above). A/B approved. No model change.
- 2026-12-16, the recordings' own chain. The double hit heard on the real drum clips (546, 556) is
  the page's recording setup, not the unit: its return reaches the mix 1684 samples (38.2 ms) after
  the kit, and 1354 (28.2 ms) after the guitar, with left and right crossed. Measured on the effect
  alone against our output, every program with a clear effect agrees: 213, 230, 248 at 1684, 563
  and 555 take 2 at 1686-1687, and 578, 581, 717, 719, 246 at 1353-1357, each crossed (correlation
  0.31-0.80 crossed against 0.05-0.21 straight). So the earlier "708 and 578 come out with left
  and right the other way round" was this crossing (its "718 matches channel for channel" was
  measured without the chain's delay). The DAC ports stay: the firmware calls the delay it sends to
  port 5 "left delay" (708). The A/B scenes put our output through the same chain; with it every
  early echo of 213, 230 and 248 lands within 0.1 ms of the real one's. No model change.
- 2026-12-15, accuracy round 3: Reverb Factory. A delay write is a read-modify-write: the read
  after it, of the same address, gets the word it replaced, and two PELs reading in one cycle
  share one word and one count (`docs/firmware.md`). Reverb Factory writes each delay line's head
  over the oldest word of the line before and reads that word as its output; read back as the
  new word, every line was no delay at all. 213 DARK ROOM, 230 LOCKER ROOM and 248 SMALL ROOM
  gave the input and their predelay tap and nothing after (a 5 ms burst: -50 dB at 20-50 ms, -77
  dB from 0.4 s); now a room (213: 60 dB down at about 1.5 s). Heard as the dry loop on the A/B
  (scene 546). Also changed: 578 BOB'S ROOM, 581 CANYON, 717 DELAY TO WASH, 562 DRUM AMBIENCE
  (slightly). The other 16 guitar programs and the bench workloads are bit-exact (golden renders
  `build/h3000-golden-4`, all exact); service checks 9/9; the flanger and chorus grit as before;
  CPU the same within the load's noise (diatonic 14.3 % new against 15.4 % old, run back to back
  with other sessions' builds going). A session saved before this reopens from its battery RAM
  (format 3). The A/B return level is now set by wetness (the level between the notes or hits
  against the level on them, median over the set: guitar +3.2 dB, drums +4.4 dB) instead of by
  loudness, which the dry track dominates.
- 2026-12-15, the A/B scenes are full mixes: the real side is each clip as published (the track
  with the D/SE's return mixed over it, MP3 128k), ours the same track with our output mixed over
  it at one return level for the set (the one that makes our mixes as loud as theirs, median over
  the set: guitar +6.4 dB, drums -3.4 dB) and coded to MP3 128k the same way. Nothing is taken
  out of either side, so neither carries leftovers. The full mixes agree within 1 dB an octave on
  the drums and on most guitar programs (the track dominates both). The effect-alone extraction
  stays for the measurements above only.
- 2026-12-15, the A/B scenes' direct path: taking ours' direct path out (a 60-tap least-squares
  FIR of the input) added a delayed copy of the dry top end instead. The guitar input has almost
  nothing above 12 kHz, so the unweighted fit put huge gains there: on 214 DEATH FLANGE (100 %
  wet, nothing to take out) ours came out 3 dB louder at 8-12 kHz, 13 dB at 12-16 kHz and 29 dB
  at 16-20 kHz than the plugin's own output, heard as the dry picking getting through. The fit
  is now made on both signals whitened by the input's spectrum, with a small ridge: 214's scene
  equals our output in every band, and 717 DELAY TO WASH's dry mix comes out evenly to 16 kHz.
  Lesson: an extraction applied to one side of an A/B is checked band by band against what it
  started from; it must never add. Levels moved by up to 0.4 dB (drums 213/248/563 within
  0.8 dB). The plugin is unchanged.
  The same day, the scenes still sounded very different on every program: the real side carries
  the MP3's coding noise, hidden under the dry track in the clip and uncovered by taking it out
  (on our own clips coded the same way, as loud as the effect from 6 kHz up and 3-11 dB over it
  at 12-16 kHz), and ours carried none. Ours is now built as the real clips are: the track with
  our whole output over it at the set's return level, coded to 128k MP3 (the page's LAME CBR at
  its rate), less the mean of our other programs' clips (guitar: the same 22 programs on both
  sides; drums: less the track, 6 programs being too few to stand for the real one's 50-odd). No
  direct-path fit is needed any more: both sides keep their program's own dry mix alike. The
  guitar set's octaves now agree within about 1 dB on most programs (724's 8 kHz octave +12.8 to
  +3.0 dB), and 230 LOCKER ROOM's 14 dB gap was the old fit taking out its 93 % dry mix on our
  side only: it agrees within 0.1 dB.
- 2026-12-13, accuracy round 2: the delay memory. A delay address now reaches a read a cycle
  after it is written (a write at once), as the firmware's accesses need (`docs/firmware.md`).
  Read at once, every moving tap's pair of words was the second word of one tap and the first
  of the next, so the flangers and choruses jumped from tap to tap as their fractions wrapped:
  single wrong samples about 2000 times a second, heard as distortion. A 6 kHz sine's grit
  from 9 to 16 kHz: 214 DEATH FLANGE -22 to -68 dB, 725 HEXA CHORUS -22 to -60 dB, 709 BIG
  CHORUS ROOM -25 to -46 dB; the fixed delays unchanged (708 -80 dB). 214 now matches the real
  one within 1.6 dB an octave (its 8 kHz octave was 2.2 dB short), and 652's part close to
  the input went with it (it correlated 0.75 with the input 1 ms on, now 0.18 against the
  real one's 0.12). Golden renders bit-exact but flanger (-7.3 dB); service checks 9/9; the
  pitch intervals as before (642 +1195, 724 -885 cents). A session saved before this reopens
  from its battery RAM (the whole board's format is 2). The A/B scenes went in under the
  A/D's clipping too: the guitar track peaks at -3.1 dBFS and the kit at -0.8, and the A/D
  clips from about -9 dBFS peak at the reinitialized levels, so they now go in at -9 and
  -11 dB. CPU: diatonic 14.5 % with other sessions' builds running (13.5 % before); the change
  is a test or two per delay access.
- 2026-12-13, the A/B scenes: the real side was the effect alone (each clip less the other
  programs' mean) but ours was the whole output, its dry mix in it. On the drums ours was 19-93 %
  the dry kit (213 DARK ROOM 20 %, 230 LOCKER ROOM 93 %, 563 EMPTY CLOSET 74 %), on guitar up to
  40 % (581, 652, 708, 712, 716, 717). Ours now goes in less its direct path too (a fitted FIR
  at the converters' latency, 25-85 samples), and what the program adds after that stays, such
  as 213's copy of the input 11 ms on, which the real effect lacks. The levels and the tilt
  above are from the new scenes. No model change.
- 2026-12-09, the panel at rest: it was drawn whole 30 times a second, changed or not (a share
  of a core where drawing isn't done by the GPU, as on Linux). Now only what changed is drawn
  again: the LCD (7 % of the panel), the meter or the LINE lamp, and the whole panel when the
  power, the boot or the ROMs change. At rest nothing is (the shared idle check, and a new
  "Panel redraws" section in `h3000plugintest`).
- 2026-12-12, POWER boots in real time (ux): POWER on reused the load's path, which runs 6 s of
  the OS ahead on a thread, so the unit came back at once. It now only resets the unit and the
  audio thread runs the boot: the banner from 0.16 s, the program at 0.87 s (from the NVRAM), when
  K1 closes. Until then K1 rests and the input goes straight through (level within 0.01 dB), so
  silence in gives exact zeros out. A plugin load and a session reload still boot ahead (a load is
  not a power-on). FUNCTION held through the power-on still brings the reinitialization's
  questions. Bit-exact on all six workloads. `h3000plugintest` checks the times, the silence, the
  input through K1 and FUNCTION's questions. Lesson: the OS's own boot is under a second, well
  inside the sleep's 1.6 s settle, so the PELs are never held while it loads them; a boot longer
  than the settle would need sleep held off until it ends.

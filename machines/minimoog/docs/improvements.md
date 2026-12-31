# Minimoog Model D: what we know is wrong, and the plan

What the model gets wrong or hasn't checked, as the transcription and the comparisons with the real
units found it (`docs/circuit/*.md`, `docs/model.md`, `docs/solver.md`; the measurements in
`private/minimoog/recordings/measurements-2026-10-26.md`), and what is planned. The target is a Model
D of serial 5000-10174: the old oscillator board (Fig. 9-3), the filter board (Fig. 9-11), the
contour and keyboard board (Fig. 9-7). No one unit is the reference: each figure names its unit
(`private/minimoog/recordings/index.md`). The 2026-10-26 round is committed (1cba4e6, Done).

## Known inaccuracies

### Sound

- **Self-oscillation at full EMPHASIS.** The model's tone has h2 -28 and h3 -31 dB re the tone (just
  above the threshold: h2 -36 to -42, h3 -47 to -62). Real: BMF's 1973 unit -37 to -42 / -51 to
  -53, SN 5055 (Doty) -34 to -39 / -49 to -53, Roy's 1974 (synthpro) -41 to -46 / -42 to -47.5,
  Leicht's two at a stated full -34 to -39 / -36 to -43 (upper bounds); eleven more units
  (2026-11-24, EMPHASIS not stated) -29.4 to -51.9 / -34.3 to -45.8: the h2 at the units' edge, the
  h3 3 dB past the most distorted of sixteen. Ruled out: the ladder and
  buffer; at the buffer (`o`) the tone has h2 -30 and h3 -43.5. The h3 comes from the VCA's output
  pair Q12/Q17 (8 mA tail, 8.2 ohm emitter resistors into R29 680): the tone swings that node 2.1 V
  peak about 3 V and h3 rises there from -47 to -31 dB. Either the real stage has more headroom (its
  tail, or Q21's current from the rear's loudness input) or the real ladder's tone reaches it lower.
  Would settle it: a scope trace of pin 21 at full EMPHASIS (`docs/model.md`, "Against real units:
  the filter").
- **The OVERLOAD lamp against the filter's input** (SM 5.26). The lamp lights (3 V, where the panel
  draws it lit) at EXTERNAL INPUT VOLUME 8.73 with the manual's -30 dB sine, the pre-amplifier then
  1.25 V peak and clean (THD 0.14 %); HIGH OUTPUT's THD there is 5.1 %, the filter's input driven
  (2.8 % at 8.0, 7 % at 9.0). The manual: the lamp lights "before any distortion is seen on the
  scope". `check.py` takes the pre-amplifier's distortion, which the lamp's driver watches (the 1973
  field service manual), and passes; read at the scope on HIGH OUTPUT it would turn on where 5 %
  counts as unseen. The operation manual sets the level so the lamp "blinks on and off occasionally
  when loud sounds come through": the lamp marks the normal top level. The check keeps the
  pre-amplifier's reading (decided 2026-11-24). Would settle HIGH OUTPUT's: a real unit's HIGH OUTPUT
  with a sine in EXT at the lamp's threshold (`docs/service.md`, 5.26).
- **The loudness contour into the VCA.** As drawn the VCA's tail Q18 saturates once the loudness
  contour passes about 4.3-4.4 V of its 5.32 V peak, and the level is flat from there: full SUSTAIN
  (85 % of the peak) is as loud as the peak (-0.1 dB; Roy's 1974 -1.3 dB, its SUSTAIN not stated),
  the attack's top flattens, and a decay holds its level for its first 0.45 s. The decay, fitted as
  an exponential aimed below zero the same way on both sides (2026-11-24): the model c 0.175, Roy's
  1974 0.125, SN 4558 0.17-0.25, seven more units 0.06-0.17, and the times' shape the model's 0.49 /
  1 / 1.48 of its -10 dB time against Roy's 0.52 / 1 / 1.49 (October's c 0.07-0.11 came from another
  fit): inside the units (`docs/circuit/contour.md` §13). The attack at the scale's 5 s: model 10-90 % 1.72 s, peak at
  2.82 s, an RC aimed at 1.34 times the peak; Roy's 2.42 s, 3.56 s, 1.21 times. The attack's shape
  ratio (t90-t10)/(t50-t10), the model's 2.5, sits among seven units' 1.98-3.40, and SN 5322's attack
  overshoots its sustain 0.55 dB where Roy's falls 1.3 dB after it: the plateau's place spreads, so
  the circuit stays as drawn (`docs/circuit/contour.md` §13). The h3 above is the VCA running out of
  room as drawn.
- **The contours' peaks and sustain.** The outputs peak at 4.53 V (filter) and 5.32 V (loudness),
  above RA's annotations (4.0 V, 4.5 V), near the manual's "approximately 5 volts"; the trip goes
  through the provisional 2N3392 and 1N34A models. Full SUSTAIN is 85 % of the peak as drawn (the
  spec: 0-100 %). Would settle it: a scope trace of 11B and 7B (`docs/circuit/contour.md` §12-13).
- **The contours' times against the panel's printed scale.** The loudness attack peaks in 17 ms,
  160 ms, 0.46 s, 0.77 s and 3.8 s at the scale's 10 ms, 200 ms, 600 ms, 1 s and 5 s (11 s at full):
  the scale reads about 1.4 times the nominal parts, as a 1.2M pot and C5 22 % high (inside its
  +50/-10 %) would give. The model keeps the nominal 1M and 10 uF (`docs/model.md`, "Pots").
- **The trigger's delay** (PROVISIONAL): 6.2 ms from idle, 1.2-3.7 ms on a re-press 30-100 ms after
  a release, resting on two undrawn junction effects (CR10's leakage, Q20's emitter-base breakdown)
  whose values are guesses. Would settle it: key-down to the VCA opening on a real unit
  (`docs/circuit/contour.md` §13).
- **GLIDE** (its law PROVISIONAL). The shape (towards one of Q24's rails, stopping dead) and rates
  match: D up to B at GLIDE 10, 17.7 slowing to 16.6 semitones/s, 90 % in 0.47 s, against SN 5055's
  constant 17.4 and 0.46 s; B down to G, 3.5 s against 3.1 s (aimed 31 semitones past G against 35);
  the whole keyboard up, 1.88 s, 24.1 slowing to 16.4 semitones/s, against ita-shin's unit's 1.68 s,
  27 to 18 (its GLIDE lower). Neither video gives the knob, so the law (`a0.15`, the 5M "No. 1
  taper") is a guess. The forum's unit at full GLIDE: 2.6 s up, 4.2 s down; the model 2.18 s and
  4.29 s to within a cent, the up glide 16 % short, the down/up ratio 1.97 against 1.6 (Q10's V_GS
  and R54, 1.5k in the manual, 1k on RA's drawing, set it); not fitted (`docs/circuit/keyboard.md`
  §7-8). Four more units at the top setting (2026-11-24): time constants 4.6-6.3 s (the model's 5.0
  inside), the asymmetry from none (SN 6036) through 1.6 (SN 4558, as the forum's) to 2.2 (SN 3856,
  the model's 2.1): Q10's spread. Every unit with an up glide (three) glides up 17-29 % slower than
  the model; the downs fall either side.
- **The wheels.** The MOD wheel turns R1402 through its first 90 degrees: nothing for the first
  32 % of its travel, then straight to 1.41K (the drawing: "1.2K"). PROVISIONAL: where the wheel's
  back stop falls on the pot; to be judged by ear (Plan). The PITCH wheel's electrical rotation is
  assumed (30 % of its track: 4.62 to 7.62 V about the 6.120 V detent); the forum's +8/-7 semitones
  would fix it; the model's bend in semitones not measured (`docs/model.md`, "Pots";
  `docs/circuit/keyboard.md` §7-8).
- **The A-440.** Fig. 9-11 puts R1 (680K or 2.2M, "selected") in Q4's collector: Q4 saturates, loads
  Q9 and the loop clips at 386.7 Hz, +2.5 dB, h2 -9 dB (our solver and ngspice alike; no in-tolerance
  part brings it to 440 Hz). The model takes dwg 1443's (1971) 47 ohm there instead: 437.4 Hz with
  R68 at mid, h2 -42.5 and h3 -33.8 dB, against SN 5055's 437.7 Hz, -44 and -34 (a 1973 unit,
  TONELAB: 440.2-440.3 Hz, -27 and -39). Calibrated as the plugin's default: 440.00 Hz, -41.8 and
  -33.5; seven units just restored and calibrated 439.95-440.31 Hz, -33 to -46 and -27.5 to -34.5. Open: where Fig. 9-11's R1 really goes (`docs/model.md`,
  "The A-440").
- **The triangle's second harmonic.** -38.1 dB at the oscillator's pin; at the output -35.2 at MIXER
  2 and -32 at 5 (-27.8 at the filter's output at 10). Real: SN 5055 -40 to -41, SN 5529 -36.2 to
  -37.3, #37 (a 1971 board) -30. Two causes, both inside the parts' tolerances: the fold 64 mV off
  centre (1 % in R3 or R29 moves it 47 mV), and the filter's buffer 19.5 mV off balance from R20
  100K against R24 220K (Fig. 9-11 and the parts list; 1.5 mV with both 220K). Settled 2026-10-24 as
  the units' spread; not to be fitted (`docs/model.md`, "Oscillators").
- **The other waveforms** (filter open) against ten units (2026-11-24): the sawtooth within 1 dB of
  SN 4558's at F2, C3 and C6; the triangle's h3 -19.7 to -23.5 (MIXER 5 to 10) against -19 to -23.2;
  the shark tooth's h2 -19.3 against -18.9 to -23; the square's even harmonics -23.3 to -24.9 against
  -20 to -36.5; each waveform's level against the sawtooth within the units' ranges. The rectangles'
  widths were narrower than every unit's (Done, 2026-11-24); now the square 0.479 (units
  0.468-0.495), the wide 0.299-0.304 (0.304-0.326, #37 0.35), the narrow 0.185-0.187 (SN 5529's 1/6,
  0.190-0.229, #37 0.24), each one's shift from the square inside the units' (`docs/model.md`,
  "Oscillators"). By ear (2026-11-25) SN 5529's scene sounds different for its narrow pulse alone
  (1/6: h6 and h12 at -46 dB, ours -20 and -22), the unit's own width; left as it is. `abscan.py`
  (2026-12-03) shows the same nulls: its 0.79 and 3.17 kHz bands 12 and 25 dB over the recording.
- **The oscillators' reset.** The dead time (1.38 falling to 1.06 us with Qa's current), C1's trip
  and the reset's impulses come from ngspice with the switching parts' charge storage taken from
  their data sheets (the solver can't take it). Halving the 2N4402's storage time cuts the dead time
  0.28 us: these are upper bounds, mostly absorbed by the calibration. Open: the parts' charge
  storage, the CA3046's ohmic resistances, R20's temperature coefficient (`docs/model.md`,
  "Oscillators"; `docs/circuit/osc-old.md` §9a, §10).
- **Drift and jitter.** The drift: about 0.7 cent rms after 30 s and 1.5 after 4 minutes; SN 5055, warmed
  up, moved 2.4 cents in 4.2 minutes and stayed within 0.5 cent over 40 s (the Norlin manual's
  short-term spec: 0.25 %, 4.3 cents). Not modelled: the warm-up after power-on (the manual's 30
  minutes), a cold room. The hiss's jitter: white frequency noise about 2.5e-6/sqrt(Hz) (0.05 cent a
  cycle at C4); SN 5055 at or under 5e-6 (YouTube's floor), SN 5529's plain one-shots 20 times more,
  its vibrato patches about 2e-6 (`docs/model.md`, "Oscillators' noise and drift").
- **Noise.** Octave bands re 1-2 kHz, 31 Hz to 16 kHz: within 0.6 dB of SN 5055 (white at NOISE 5;
  pink within 0.2 dB) and within 2.1 dB of two Freesound units (white at NOISE 10, settings unknown,
  MP3; the largest at 31-62 Hz and 4-8 kHz) (`docs/circuit/noise.md` §2); seven restored units
  (2026-11-24) spread either side of SN 5055 (white 31-62 Hz -5.1 to -8.9, with the NOISE knob's
  high-pass; pink -2.86 to -3.42 dB/oct). Open: Q15's breakdown,
  dynamic resistance and noise (no data), the NOISE LEVEL trim's position on real units (§9).
- **The hiss.** From ngspice's `.noise` of `filter.cir` with 150 ohm of base resistance in the board's
  transistors, which their data sheets don't constrain: 61 uV with the VCA closed (-99.3 dBFS at
  VOLUME 10 since the level of 2026-12-03; -98.2 measured through the plugin), 163 uV open. The SOS 2012 unit's floor is 86.7 dB under a square-plus-sawtooth note,
  the model's 88-91 dB: that unit and its chain 1.5-4 dB noisier (about what 300 ohm would give). The
  manual's dynamic range "80 dB": the model 81 dB. The recordings' hum (50, 150, 250 Hz) is their
  installations' and isn't modelled (`docs/model.md`, "Noise").
- **Taken, not read.** R35 and R41 under the FREQUENCY pots: 5.1K (Fig. 9-17, the part number)
  against Fig. 9-16's 3.3K; the effect on the FREQUENCY ranges not measured. Oscillator 3's FREQUENCY
  pot's clockwise end at R41 (its lugs weren't read). Which way up the NOISE switch is WHITE (the
  panel legend). Lug 3 clockwise on every panel pot (the LHC's labels). C11 or C12 on board 2
  (`docs/circuit/osc-old.md` §10, `wiring.md` §9, §11, `contour.md` §13, `docs/model.md`).
- **Semiconductor models.** The TIS97's Early voltage rests on an argument, not a figure; no typical
  figures for the 2N4058's V_BE or the 1N34A's and 1N458A's forward curves; the SG3246 and SG3821
  have no sheet; the solver has no RE, RB, RC or IKF (V_BE at tens of mA, h_FE above a few mA and
  V_CE(sat) are junction-only) (`docs/circuit/semiconductors.md` §8).
- **Partitions.** The filter board runs as three partitions exchanging their cut nodes a sample
  apart: within 0.15 dB of envelope against the whole netlist, a held note through the filter and
  contours (`docs/model.md`, "Blocks and rates").

### Behaviour and features

- **CPU** (`minimoogbench time`, 2026-11-28, Apple Silicon, best of 6, 256-sample blocks, one
  thread, load average 6): at 48 kHz a held note on two oscillators 32.0 % of a core, `hard` (a loud
  2' sawtooth, the filter open) 50.3 %, three oscillators at EMPHASIS 10 44.4 %, the noise sweeping
  the filter 51.2 %, a bassline 29.1 %, the PHONES-to-EXT patch screaming (EXTERNAL INPUT VOLUME,
  PHONES and EMPHASIS full) 92.9 %, idle 0 (asleep); at 44.1 kHz `hard` 45.9 %. The worst block:
  73-104 % of its duration, in most workloads the block a key goes down in (the contours switching),
  over 100 % in `hard` (101.8 %) and the noise sweep (103.8 %); the screaming patch 125-131 %. The
  board runs on one thread since 2026-11-28 (`docs/model.md`, "One thread"; on two from 2026-11-24,
  Done). The vcf partition is most of a driven note: full Newton every step
  on the sparse nodal solve, 1.95 us a step at 192 kHz (device currents 24 %, factorisations 37 %,
  chord solves 12 %, the residual's F i 12 %, the rest 15 %; `docs/solver.md`).
- **The rear OSCILLATOR input** (SM 5.38): +2.00 V takes each oscillator from 440 to 1715 Hz, 45
  cents short of two octaves (the specification's 1 V/octave +- 2 %, the manual's 1760 +- 150 Hz).
  The unit as drawn: the keyboard gives 1.0134 V/octave (R1 590 ohm sets 8.47 mA on its string, the
  8.33 mA of a volt an octave plus 1.6 %; R.A. Moog's drawing says "8.48 mA"; `docs/circuit/keyboard.md`
  §7), the oscillators' SCALE is trimmed against the keys, and the rear input enters through the same
  51.1k as the keyboard, so a volt there is 0.98 of an octave. A unit's R1 (1 %) spreads it.
- **Sleep** comes at the measured hiss (-98.2 dBFS with the VCA closed at VOLUME 10), which plays
  on while asleep, as the rule for instruments allows (`CONTRIBUTING.md`, "Sleep"); the oscillators'
  bleed through the closed VCA (-101 to -121 dBFS, `docs/model.md`, "Sleep") goes the same way, under
  it. The hiss is always on (no setting since 2026-11-24), so there is no noiseless sleep to exact
  zeros but with MAIN OUTPUT off.
- **Not emulated:**
  - The rear's other jacks: not wired (Declined), and not drawn since 2026-12-05 (`docs/panel.json`
    "rear" keeps the measurements). The control inputs (oscillators, filter, loudness) and the
    S-trigger are only in `minimoogrender` for the service checks (`--filter-cv`, `--loudness-cv`,
    `--loudness-square`, `--strig`). INPUT EXT. SIGNAL takes the host's audio (the bar's EXT IN:
    DAW SIDECHAIN) or the cable from PHONES (EXT IN: PHONES). The output is HIGH OUTPUT only
    (`core/board.h`).
  - The new oscillator board (serial 10175 on): transcribed (`docs/circuit/osc.md`, `osc1.cir`), not
    wired into the board.
  - Power: the rails' own rise; the contour, keyboard and noise boards start at their operating
    points; thermal warm-up (`docs/model.md`, "Power"). The rails are ideal sources: no
    cross-modulation through shared ground and sense wiring (the 1973 field service note's
    bleed-through), no +9.3 V sag on the contour's attack, no raw-rail ripple (`docs/circuit/power.md`
    §7).
  - The keyboard's board leakage and the held voltage's drift (SM 8.6); the glide that never quite
    switches off on old units (two videos, index.md §6) (`docs/circuit/keyboard.md` §8).
  - The OVERLOAD lamp's filament temperature (a hot 400 ohm).
- Known (card #273): a session saved with a key held lets go of that key after it loads, unless the DAW
  holds it again then. This machine ignores the MIDI channel, so the note-off can stop the same note
  held live on another channel. The bypass release does the same. Nothing done: no DAW or user shows it.

### UX

A UX round ran on 2026-11-24 (Done); every item of `CONTRIBUTING.md`'s list holds. The HISS and
DRIFT switches went the same day, and the feedback cable moved from the bar to the jacks, with a
drawn rear; INPUT EXT. SIGNAL takes the host's audio (Done). Rechecked 2026-11-25 against those:
every item holds but one, fixed (Done). On 2026-12-05 the cable went back to a pill in the bar,
EXT IN, which names what INPUT EXT. SIGNAL takes, and the rear view went (Done). The plugin's own
text doesn't follow `website/COPY.md` yet (plan item 8).

### Reference data

| Unit | Where (`private/minimoog/recordings/`) | What it has | Known settings |
|---|---|---|---|
| SN 5055 (1974), Marc Doty | `youtube/` I7rTWtmenvg, LxlO8PeQgb4, R3ihm7_tgNs, Xxcfyi7aWu4, i667xWH4OiA, d3ZY0Zftyhc, O6euQoH2q7I (Opus) | every waveform, filter and emphasis, self-oscillation, contours, glide, noise, the A-440, EXT input and OVERLOAD | panel in shot, positions not transcribed (about ±1 division); 30-43 c flat in parts 05-06 |
| SN 5529 (about 1974-75), Legowelt | `legowelt-sn5529/wav/` (223 one-shots, 16-bit, 44.1 kHz, mono) | sawtooth, triangle, narrow pulse, resonance; the only lossless vintage notes | unknown, read off the spectrum; may be normalised |
| R.A. Moog #37 (1971, first-generation oscillator board), Alamo | `youtube/ut3x7C8-avQ` | every waveform with the filter open; sweeps at EMPHASIS 0, 50 %, full on a square | spoken: oscillator 1 only, CUTOFF open, EMPHASIS 0, LOUDNESS SUSTAIN full |
| Roy's 1974 (buffer-board upgrade), synthpro | `youtube/ofJ-cVXuv0g` | self-oscillation dry (7:56-8:52, keyboard tracking) and with reverb; filter and loudness contours | spoken: ATTACK "five", DECAY "two" (turned between notes) |
| BMF 1973 unit | `youtube/yPHJA092a9w`, `7s8nSoPaWpc`, `8RVd8FD3pyc` | waveforms, resonance, contour, tracking, self-oscillation, oscillator 3 as LFO | not stated |
| Marius Leicht's units A and B (one probably the 2016 reissue, the other a 1979 with a rev 3 board: unconfirmed) | `youtube/CD89Mt1TRnU` | CUTOFF sweeps on C4 at four EMPHASIS settings; raw waveforms C3-C6 | EMPHASIS stated; patches differ; panels not readable |
| A vintage unit, Sound On Sound 2012 | `sos-ladder-review-2012/` (24-bit) | a bassline, square + sawtooth, open and through the filter | "filter fully open, no resonance"; normalised |
| Freesound 101199, 717301 | `freesound/` (MP3 previews) | white noise | unknown |
| ita-shin's late-model unit | `youtube/QnIigpr7kho`, `u-t-c2AgwlE` | oscillator 1 sawtooth C2-C6, glide, calibration | GLIDE turned during the chapter |
| A 1973 unit, TONELAB | `youtube/_ft6GwpYBug` | the A-440 (probably), oscillators, mixer, noise, contours, glide, filter | not stated, no captions |
| Others | `youtube/`, `reissue/` (index.md) | AudioCentral SN 1845E against reissue SN 007, Whitmore's 1979 (dry; glide unusable), Andy Harper's 1979 (PHONES into EXT IN), Quincas Moreira's 1975, the 2016-17 reissue (not the target) | mostly unstated |
| Nine restored by synthpro (2023-2026): SN 3852, 3856, 4545 (January-April 1974), SN 4558 (1974), SN 5250 (1974, from two units' parts), SN 5322 (August 1974), SN 6036 (October 1974), a December 1974 unit, SN 9211 (August 1977) | `youtube/` lihLDjJEc-A, iqeQXZyl6ko, EJj6CBpcfx8, OeFxzsswMzU, Str_gBzJl6Y, CeV2oRiGWbs, YsA8aAW5B4Q, oXbCNnH4caI, 0E-pacle7lY | freshly calibrated: oscillator 1's waveforms with the filter open, noise, the A-440, self-oscillation and tracking, loudness contours, glide at the top setting | in part, spoken: DECAY "two", "five"; GLIDE "full", "max", "10"; SN 5322's chain coloured |
| SN 8310 (December 1976), synthpro | `youtube/RXZuN99ahlY` | mic'd in the room: pitch only | |
| SN 5055 in 2006, Marc Doty | `youtube/WY2AeD0Tn4Y`, `sJ5593eQL_U` (one take, two uploads) | the same unit 18 years earlier: waveforms, self-oscillation, oscillator 3 as an LFO | not stated |
| A 1978 unit, Whitmore | `youtube/u8RLi-8hiI4` | noise and filter drones | not stated; probably compressed |
| In text | `private/minimoog/docs/papers/DIGEST.md`, `docs/circuit/keyboard.md` | Reid's s/n 11235 (regeneration from EMPHASIS 9, dies at 150 Hz; fast attack about 625 us); a forum unit's full glide (2.6 s up, 4.2 s down) | |

- Not found (2026-11-24): the 2007 Moog forum's matched comparison (its MP3s were never archived);
  any real Minimoog's recordings on Zenodo.
- A/B: `host/sources.json` (`minimoog.lemus`, 3 s pre-roll past the power-on) and twelve scenes in
  `private/minimoog/reference/scenes/`: the SOS bassline and Legowelt's SimpleWave1, SimpleWave2,
  SubLowHigher, SimpleThinSquare (the model tuned and its contour fitted to each; retuned
  2026-11-24, the bassline's oscillator 2 put in unison, the thin square's vibrato added through
  the scene's MOD wheel; SubLowHigher's CUTOFF 0.52 since 2026-12-03: open, its harmonics 3-37
  stood 1.5-20 dB over the recording's, rising with frequency, a low-pass's shape), and seven of
  synthpro's restored units running through oscillator 1's waveforms on one note
  (`make_restored.py`: the switch turned where the recording's spectrum changes, Tune and OSC 1
  VOLUME fitted; pitch within 0.3 cents, the sawtooth within 0.5 dB).
- Oracle: ngspice on our own netlists' decks (`tools/spice/compare_circuit.py`). No measurements of
  a real unit's parts or nodes, no paid sets.

## Budget

- **CPU** (set 2026-11-24): at 48 kHz every `minimoogbench` workload but `feedback-48k` under 56 %
  of a core (`hard-48k` the heaviest, 50.9 % on 2026-11-23, plus about 10 %), `note-48k` under 34 %
  (30.9 %), `feedback-48k` (the PHONES-to-EXT patch screaming) under 100 %: it must play in real
  time (89-91 % on 2026-11-24, 92.9 % on one thread on 2026-11-28: met), and every workload's worst
  256-sample block under 100 % of its duration (47-91 % with the worker; on one thread since
  2026-11-28 73-104 %: `hard` 101.8 % and the noise sweep 103.8 % over, at a key going down; since
  cpu 6, 2026-12-03, 41-87 %: met). The
  screaming patch's 103.5-108.5 % was accepted as it is (decided 2026-11-25, with the worker): it
  plays in real time on average, and with small buffers on a busy machine it can crackle, which the
  README says. On one thread it was 125-131 % (2026-11-28) and 110 % after cpu 5; since cpu 6
  (2026-12-03) 87 %, its average 70.6 %; with cpu 7 (2026-12-04) 75 %, its average about 58 %. The host's deadline (paced, 128
  samples, 2026-11-29, with the cob at 30 pF): average 35-37 %, worst 122-147 % by the machine's
  load, 21-39 of 32,400 blocks over, a key's trigger (Plan, item 8); with the keys' switch of cpu 5
  (2026-11-30) worst 92-107 % and 0-1 over, each a key with AMOUNT OF CONTOUR held at the top
  (not decided); at 1024 worst 63-71 %, none over. Since cpu 6 (2026-12-03): average 33 %, worst
  77-78 %, none over; at 1024 worst 53 %. With cpu 7 (2026-12-04): average 31 %, worst
  72 %, none over; at 1024 worst 48 %. Accepted before the bench: 98 %
  driven hard and 53 % for a held note (the card, 2026-10-24, measured with `minimoogrender` in wall
  time, the machine busier).
- **Check set baseline** (2026-12-04, cpu 7): golden renders
  `build/minimoog-golden-11`; the rest as below, rerun on them (Done, 2026-12-04).
- **Check set baseline** (2026-12-03): golden renders `build/minimoog-golden-10` (`minimoogbench`'s
  14 workloads, at the level standard's 6.2 V full scale); `abscan.py` on the twelve scenes
  (Done, 2026-12-03); service checks 25 of 25; `minimoogcorners` 0 failing of 1,939 renders at each of
  22.05, 24, 32, 44.1, 48, 96 and 192 kHz; `triggers.py` 0 of 11,312 keys; `minimoogplugintest`
  and the host tests pass; auval passes as installed. From 2026-11-30, the circuits unchanged
  since: `triggers.py` at four key times, `minimoogsolvercheck` within 1e-6, every netlist within
  0.2 % of ngspice, one at a time (README).
- **Check set:** `minimoogbench` (`tools/bench`: `time`, `golden`, `check`; 14 workloads through the
  processor, `pulses-48k` the rectangles), `minimoogcorners` (`tools/corners`: the controls' extremes and the trigger sweep, 1,939
  renders a rate, run at 22.05, 24, 32, 44.1, 48, 96 and 192 kHz; fails on any unconverged sample,
  operating point, reset cut or oscillator overflow, on noise where nothing makes it, on a key that
  leaves a contour at rest, or output out of bounds), `tools/corners/triggers.py` (the trigger
  sweep through `minimoogrender`, the board from its warm reset: 11,312 keys at 22.05-96 kHz; the
  one that finds a key left at rest),
  `minimoogplugintest` (power-on, notes and legato, sleep with the hiss on, no HISS or DRIFT setting, state with the
  model version, the editor's controls, the generated sparse code against the loops, a CPU line at
  44.1/48/96 kHz; `--panel` with `--artwork`), `minimoogsparsegen` (`core/sparse_gen.cpp`, again
  after a change to the sparse loops or a netlist that moves a pattern),
  `lemustest_instrument` (`tests/host.cpp`: slots, audio bit-identical, artwork places, state,
  editor), `tools/service/check.py` (25 checks, `docs/service.md`) and `calibrate.py` (filter,
  `--osc`, `--vca`, `--noise`, `--a440`), `minimoogcircuitrun` with
  `tools/spice/compare_circuit.py` (one netlist against ngspice), `minimoogsolvercheck`,
  `MOOG_PROFILE=1 minimoogrender`, the Lemus AB source and the five private scenes, auval. Missing:
  SPICE suite cases (`tools/spice/suite.py` is the 909's with no `cases/`, so it runs nothing);
  `tools/compare/` (the 2026-10-26 comparisons were scratch scripts); a random-settings stress and
  a long-run case in plugintest; public scenes (`host/scenes/` is empty) and a `make_scenes.py` for
  the private ones. The
  5.36 check renders at an 8 kHz host rate; the contour netlist stalls at that rate (a solver
  limit, not a real one).

## Plan, in order

1. **SPICE suite cases** (tooling): `tools/spice/cases/*.py` from the cases the circuit docs ran by
   hand (`contour.md` §12, `keyboard.md` §7, `noise.md` §4, `modmix.md` §4, `filter.md` "Checked",
   `osc-old.md` §9; their `$SCRATCH/ctl/measure_*.py` scripts weren't kept), and `suite.py`'s
   docstring and default `--out` made the Minimoog's.
2. **`tools/compare/`** (tooling): per event against the units, in the repo: the filter sweeps' bumps
   and passband, self-oscillation's harmonics, the contours' envelopes, glide rates, the noise's
   octave bands, the A-440, the waveforms' harmonics (`measurements-2026-10-26.md`'s methods).
3. **plugintest** (tooling): a random-settings stress and a long-run stability case.
4. **A/B scenes** (tooling): public synthetic scenes in `host/scenes/`; a `make_scenes.py` for the
   private five.
5. **The MOD wheel's law** (accuracy, waits on data; no one here has played one, so not by ear): the
    first 32 % of its travel does nothing, then the vibrato comes in steeply, from the contours' pot
    family's fitted law (its printed scales: a near-zero start of the track). K. Lightner
    (synthfool.com, "Minimoog Modwheel bleedthru explained") describes the wheel as an audio pot wired
    as a shunt and mounted upside down, "the modulation ... constantly on fully and the pot instead
    shorts it out", and the "landing zone" of later pots (serial 10175 on) as a silvered stretch for a
    clean short at the back stop: no figures. A plain audio law with no dead band was tried
    (2026-11-24): the shunt against R57 1K makes the depth follow the resistance from the first degree
    (+-117 cents at an eighth of the travel), steeper than the dead band's onset; dropped. Would settle
    it: a recording of a real wheel moved slowly with its position in view, or R1402's resistance
    against the wheel's angle.
6. **The new oscillator board** (feature): serial 10175 on, as a revision switch; transcribed,
    not wired in.
7. **The filter board's own cost** (cpu): all on the audio thread since 2026-11-28 (one thread),
    the filter board and the EXT channel most of it (the block a key goes down in, the worst one, is
    item 8). Sampled in the screaming patch (`sample`, 2026-11-24): the
    dense mat-vecs (`colMatVec2`) 23 %, the sparse factorisations (`sparseFactor`, `factorSparse`)
    29 %, Newton's loop 11 %, the device currents 9 %, the sparse row passes 8 %, `exp` 7 %, the rest
    under 4 % each: spread thin, as `docs/solver.md` found (the trims tried there didn't pay). The
    levers left change the result: a lower internal rate for the VCA (a Decision); the whole board
    at half rate was heard and declined (2026-11-25, Declined). Not paying: the
    EXT channel at half rate (2026-11-24), wider linear windows (2026-11-25; Tried and dropped).
    Newton's starting point chosen among three (cpu 3, 2026-11-25) took 3-7 % driven hard. Not
    needed for the screaming patch (accepted as it is, 2026-11-25).
8. **A key's block: the contour generators switching** (cpu; the worst block since cpu 4, 2026-11-29,
    Done). At a 128-sample buffer the block a key's trigger switches the flip-flops in costs 3.5 times
    a held note's average (instructions; paced, 150-170 % of its time against 42 % on average): the
    switch's one sample 17 million instructions (the sixteenths and quarters failing, then the
    retry's damped 64ths), the quarters after it 6, the peaks 3-7, the VCA off linear mode on the
    attack about 10. What is left is the circuit's own arithmetic (bit-exact trims found nothing
    more: the damped iterations' sparse factorisation is 704 multiply-adds; Tried and dropped).
    - Decision: the flip-flops' collector-base stand-in `cob` (`contour.cir`; not a drawn part, a few
      pF on a real 2N3392, set at 10 pF for the solver) at 100 pF: the switch takes 1 us instead of
      0.1 us and its sample 3.3 million instructions with no retry (16.9 at 10 pF), the worst block
      2.6 times the average (3.5), notes every 0.25 s 12 % fewer instructions on average; at 30 pF
      12.1 million and 3.2 times. The sound moves: the contours peak higher (filter 4.491 to 4.602 V,
      +2.5 %, loudness 5.267 to 5.361 V, +1.8 % at 100 pF; 4.525 and 5.304 V at 30 pF), notes through
      the filter within 0.5-0.9 dB in 20 ms windows at the attacks (default contours; 0.25 dB at 30
      pF), up to 5-7 dB on 3 ms notes with every contour knob at 0 (1.3 dB at 30 pF), within 0.3 dB
      with slower contours; `triggers.py` 0 of 11,312 keys at 100 pF. Patches outside the
      repo, in `../build/minimoog-spike-options/` (`contour-cob-30p.patch`, `contour-cob-100p.patch`).
    - Decided 2026-11-29: 30 pF kept; no difference heard from 10 pF in Lemus AB 387-394.
      The trial: Lemus AB scenes 387-394 (`private/minimoog/reference/cob-30pf-trial/`,
      `make_trial.py`): 389-392 Legowelt's one-shots and 394 the SOS bassline, each the
      recording, the plugin at 10 pF rendered to audio and the installed plugin at 30 pF; 387 the
      bench's bassline, 388 every contour knob at 0, 393 the screaming patch, 10 pF against 30 pF
      only. Check set: `triggers.py` 0 of 11,312 keys; `minimoogcorners` 0 failing of 1,939 at each
      of seven rates; service checks 25 of 25; `minimoogsolvercheck` within 1e-6 (1.7e-7);
      plugintest, `lemustest_minimoog`, `lemustest_instrument` and auval pass. Against
      `build/minimoog-golden-7`, the largest sample difference: `note` -53.5 dB, `pulses` -65.1,
      `hard` -73.7 (44.1 kHz -69.7), `emph10` -62.3, `fcontour` -39.5, `osc3sweep` -58.9,
      `noisesweep` -74.5, `phonesext` -11.7, `feedback` -6.3 (chaotic: each 100 ms within 0.25 dB,
      the centroid within 0.7 %), `bass` -40.9 (-40.2), `auto` -68.7, `idle` -247; every workload's
      level within 0.002 dB, each 100 ms but the feedback patches within 0.035 dB. Per note (16 keys
      over the keyboard, `minimoogrender`, `MOOG_SEED=0`; the first 3 and 20 ms from the key): the
      default contours through the filter +0.00 to +0.06 and -0.005 to +0.001 dB; the bench's
      bassline up to +0.11 and -0.01; a pluck (filter DECAY 1) +-0.01 and +-0.11; every contour knob
      at 0 up to +0.21 and +0.33 dB (CUTOFF -5), +0.10 and +0.21 (CUTOFF -3); ATTACK 3 within
      0.023 dB. Peaks on a fast attack: filter 4.487 to 4.525 V, loudness 5.275 to 5.303 V (ATTACK 3
      unchanged). Through the plugin (fixed seeds), the scenes' level within 0.09 dB; two seeds of
      the 10 pF plugin alone differ by 0.85 dB in 388's blips (the oscillators' phase at each key).
      Cost, `minimoogbench` Mins/s: `note` -4.3 %, `pulses` -2.7 %, `hard` -1.7 % (44.1 kHz -0.3),
      `emph10` -1.8 %, `fcontour` -16.9 %, `osc3sweep` -3.7 %, `noisesweep` -1.7 %, `phonesext`
      -2.3 %, `feedback` 0.0 %, `bass` -17.3 % (-12.0), `auto` -3.1 %; the worst 256-sample block (the
      first key's) `note` 80 to 72 %, `hard` 96 to 82 %, `emph10` 94 to 84 %, `noisesweep` 95 to 87
      %, `bass` 83 to 73 % (84 to 60), `feedback` 121.6 to 121.5 %; by instructions `note` 96 to 85 M
      (2.45 to 2.26 times the mean block), `fcontour` 106 to 80 M, `bass` 101 to 85 M. Deadline,
      paced, three runs each interleaved, at 128: worst 148-159 to 122-124 % (still a key's block),
      over 139-150 to 21-23 of 32,400, p99.9 124-125 to 94-95 %, average 39.6-40.6 to 35.2-35.7 %; at
      1024: worst 68-71 to 64-68 %, average 39-41 to 35-37 %, none over. (Three of the six 1024 runs
      at the default warm-up, either build, spiked to 197-209 % in the timed part's first 0.3 s, the
      thread's own CPU time as high as the clock's: the test's start, after a second of the board
      asleep, not the circuit.)
    - Decided 2026-11-30: kept after the A/B (scenes 406-414); in the code since then (Done,
      2026-11-30; tools: `MOOG_GSPLIT=4` and `MOOG_GLINWAIT=0` turn it off).
    - Decision (cpu 5, 2026-11-29): the switch's failed 64th split on, and no linear mode just after
      it (`../build/minimoog-solver-options/keys-switch-options.patch`). Two changes, to the contour
      generators' circuit alone (the guarded one):
      - A smallest step that fails splits on into 256ths and 1024ths, the retry's levels, before the
        sample counts as failed (`MOOG_GSPLIT=6`). The flip-flops regenerate on a scale of their own
        (cob into 10k, 0.3 us), and a 64th at 48 kHz (0.33 us) is that scale: plain Newton fails on
        that 64th whether the sample reached it in sixteenths or in 64ths, damped Newton fails on it
        after sixteenths, and the retry's damped 64ths got through it in 9 to 345 iterations. In
        256ths it converges in 4-11. With it no sample is retried, so neither the retry (260 damped
        iterations) nor the 32 quarter-step samples a failed sample brings (7.7 M, and a peak inside
        them 7.5 M) happen.
      - No linear mode for 2.7 ms after the circuit switches (`MOOG_GLINWAIT`, 128 samples at 48
        kHz). Linear mode entered during the attack's transient ended within a few samples, each entry
        a linearisation of 1.2 M instructions, four or five a key.
      What it saves (`minimoogbench keys`, 96 s of notes and chords, 36,000 blocks of 128,
      instructions): the worst block 78.8 to 54.5 M (-31 %), p99.9 63.0 to 50.3, the top 1 %'s mean
      52.3 to 45.4, blocks over 2.5 times the mean 58 to 0, the mean -0.5 %. Each alone: the split,
      the worst 58.8 M and p99.9 55.2; the hold-off, 77.7 and 55.1. With AMOUNT OF CONTOUR, EMPHASIS
      or both KEYBOARD CONTROLs at the top (48 s each), the worst 81, 75, 77 M to 61, 61, 63 M.
      `minimoogbench` Mins/s within 1 % (`bass-44k` -2.0 %); the worst 256-sample block 10-16 points
      lower in most workloads (`emph10` 93 to 82 %, `noisesweep` 93 to 80 %, `bass` 80 to 67 %).
      `minimoogcorners`: samples retried at 22.05, 24, 32, 44.1 and 48 kHz 96, 6, 620, 297 and 4 to
      none, samples in shorter steps 39-71 % fewer at 44.1 kHz and below. Deadline, paced, three runs
      each, interleaved, at 128: worst 125.4-128.7 % to 91.8-105.6 %, blocks over 26-29 to 0, 1 and 0 of
      32,400, p99.9 96.5-98.1 to 80.5-81.3 %, the notes' worst 115-118 to 81-84 %, the chords' 110-114
      to 81-83 %, average 34.9-36.4 to 35.3-36.1 %; the one block over is a key with AMOUNT OF CONTOUR
      held at the top, where the vcf leaves linear mode under the full sweep (Newton in 37 % of its
      samples, 18-24 M a key's block against 9 M; item 7). At 1024: worst 63.0-67.1 to 63.3-65.0 %,
      none over, either build (that worst is a dense passage of knobs, not a key). At 44.1 kHz and
      128 (two runs each): worst 103.5-107.5 to 87.6-89.7 %, over 1-2 to 0 of 29,756, p99.9 86.7 to
      72-73 %. Earlier, on a busier machine (the options by environment): at 128 worst 129.5-146.9 to
      102.3-108.4 %, over 31-39 to 1-2.
      What it moves: nothing in `minimoogrender`'s notes (keys half a second apart from a warm reset:
      neither change ever acts there; renders identical, the contours' peaks too). Against
      `build/minimoog-golden-8` -58 to -108 dB (`fcontour` -58.2, `bass` -58.1 and -57.8, `pulses`
      -74.8, `note` -82.2, `hard` -106.2; the feedback patches, chaotic, -10.2 and -6.3 as under any
      change). Per note over the deadline test's 64 keys: at the default knobs the first 3 ms within
      0.03 dB and 20 ms within 0.007 dB; at AMOUNT 10 within 0.03 dB; with every contour knob at 0
      within 0.05 dB; at EMPHASIS 10 up to 0.5 dB in the first 3 ms and 0.24 dB in 20 ms (the
      self-oscillation's phase at each key). Check set as built: `triggers.py` 0 of 11,312 keys,
      `minimoogcorners` 0 failing of 1,939 at each of seven rates, service checks 25 of 25,
      `minimoogsolvercheck` within 1e-6 (1.5e-7), plugintest, `lemustest_minimoog`,
      `lemustest_instrument` and auval pass. The trial: Lemus AB scenes 406-414
      (`private/minimoog/reference/keys-cpu-trial/`, `make_trial.py`), each the plugin as committed
      rendered to audio at 44.1 kHz (the output device's rate) and the test build installed: 410-413
      Legowelt's one-shots and 414 the SOS bassline with their recordings; 408 the deadline test's
      keys at the default knobs, 409 with EMPHASIS and AMOUNT at 10, 406 the bench's bassline, 407
      every contour knob at 0. In 414 the two oscillators' beating drifts apart after a few seconds,
      as it does between any two instances of the plugin.
9. **The plugin's text in the copy guide's voice** (ux): the status line, the tooltips, the jacks'
    tips and the key list (`plugin/HardwareView.cpp`) as `website/COPY.md` asks, without colon splits
    ("POWER OFF: the POWER rocker switches it on"). The lines `host/PanelFrame.h` shares with the
    other machines change there, for all of them at once. The README was rewritten 2026-11-25.
10. **The MS-20's solver speedups** (cpu 6, from 2026-12-03): what its CPU rounds 8, 10 and 11 found
    that hadn't been tried here (its solver is this one's, grown on). The bit-exact ones are done
    (Done, 2026-12-03, cpu 6). The ones that move the sound were tried in cpu 7 (2026-12-04): the step
    accepted from the Jacobian and the looser tolerance on the filter board pay (kept after the A/B,
    Done, 2026-12-04); the period-ago guess, the chord skip and a fresh factorisation kept as the
    chord cost more than they save here (Tried and dropped). Left: the vcf's rate following its
    cutoff (weak: the whole board at half rate was declined).
Waits on data:
- The VCA's headroom (the loudness plateau, full EMPHASIS's h3) and the contours' peaks: a scope
  trace of pin 21 at full EMPHASIS, of 11B and 7B. Everything in the stage is as drawn and five units
  are all cleaner than the model at full EMPHASIS, so the gap is the model's; which part (the output
  pair's tail, Q21's current, the semiconductor models' missing ohmic resistances) only a trace would
  say (looked at 2026-11-24: no mechanism to test without one).
- The contours' shape: notes at known ATTACK and DECAY settings on a vintage unit.
- The trigger's delay: key-down to the VCA opening on a real unit.
- GLIDE's law and up/down ratio: a glide time against a known dial setting.
- The PITCH wheel: its range in semitones.
- The vibrato's centre: with oscillator 3's triangle through the MOD wheel (wheel 41 of 127, C5),
  the model's pitch swings about a centre 4.7 cents above the unmodulated pitch (found 2026-11-25,
  when a scene tuned without it came out 4.5 cents sharp). Whether a real unit's does: a held note
  recorded as the wheel comes up from 0 into the vibrato.
- The PHONES -> EXT IN feedback and the OVERLOAD lamp against a unit: a demo with its knobs stated
  (SN 5055's video, `O6euQoH2q7I` 8:39-11:00, only describes it; Harper's 1979, `Q_lB8gCdt30`
  23:18-25:40, plays it with nothing stated). Nearest so far, 2026-12-07: a 2016 reissue, whose
  overdrive switch hardwires the patch (`d10r3EsHf80` 44:52 and 48:13, one sequenced riff on three
  sawtooths at 16', 8' and 4', the overdrive's volume at 1.5 and then about 5; the A/B's
  `arnold-reissue-overdrive-*`). Fitted in 2 s windows, the 1.5 take wants more PHONES VOLUME as the
  riff goes from fast and bright to held low notes (0-0.1 to 0.5), and the "about 5" take none on
  the fast part and 0.2-0.3 on the held notes: ours or the reissue's path differs by register or
  brightness, or the reissue's circuit isn't the cable patch. Heard the same day: as close as it
  needs to be; a vintage unit's take would still settle it. Oscillator 3 as an LFO: its rates
  with the knob's position (the videos give none; SM 5.36 checks LO's range).
  Reading notes from a 16'/8'/4' stack: a plain pitch tracker puts the riff an octave low and
  merges short notes; score each candidate by its harmonics minus the points halfway between
  them, and split notes on level gaps (make_feedback.py, `riff_notes`).
- Fig. 9-11's R1 and R35/R41: a photo of a filter board and panel of this serial range, or osc 2's
  measured FREQUENCY range.
- The warm-up drift: a recording from cold.
- The hiss's base resistance: the floors of more lossless units.
- The noise source: Q15's data; the NOISE LEVEL trim on real units.
- The parts: a TIS97 curve trace; figures for the 2N4058, 1N34A, 1N458A, SG3246, SG3821; the
  switching parts' charge storage (the reset's dead time).
- Decision: a lossless take from an owner or tech (index.md, "A measurement a human could make"): each
  waveform at C2, C4 and C6 with the filter open and EMPHASIS 0, a noise-through-filter sweep at
  EMPHASIS 0, 5 and 10, the A-440. Asking someone is a message, so it waits on his go.

## Tried and dropped

- 2026-12-04, cpu 7 (the MS-20's speedups that move the sound, Plan item 10; on the filter board's
  vcf, vca and ext, `minimoogbench` cycles and instructions against ea92773): Newton's first guess
  from a period ago (the MS-20's `Periodic`): +3 to +8 % everywhere; its 128-step history holds
  periods above 1.5 kHz only, and where it holds them (`hard`'s 3.5 kHz sawtooth) the straight line
  guesses better. The chord skip (32 solves factored afresh after a failed chord step): +3 to +15 %,
  `feedback` +15 % and its worst block over 100 %; only `emph10` gained (-6 %). A failed chord
  step's fresh factorisation kept as the chord instead of fresh ones to the end: `feedback` +25 %
  (worst block 125 %). The step accept above 3 mV: from 4 mV the self-oscillation at the bottom of
  CUTOFF lasts a dial step longer than the tight solve's (SM 5.13's lowest regeneration 85 Hz at
  4 mV, 81 Hz at 5 mV, 86 Hz at 3 mV and below, and at 0.1 uV); 5 mV saved only a few per cent more.

- 2026-11-29, cpu 5 (a key's block, Plan item 8; worst blocks by `minimoogbench keys`, the 16 s run
  unless said; patches in `../build/minimoog-solver-options/`):
  - The retry undamped (the guard's tenfold rule alone, `MOOG_RETRYDAMP=0`) or on the chord method:
    the retry's own iterations 297 to 279 a retried sample, the worst block unchanged (96 s: 78.8 to
    80.7 M; which keys retry changes with the path, so one 16 s run's worst swings 10 % by itself).
  - The failed 64th taken again at once with damped Newton (`MOOG_INPLACE`, 20 or 40 iterations):
    from the sixteenths' state it fails as plain Newton does; nothing saved.
  - A switch redone in 64ths throughout (`MOOG_FLIPSTEPS=64`): still retried, the worst 67.5 to 81 M.
  - Straight to the retry once the sixteenths fail (`MOOG_GSKIPQ`): 4 of 10 such samples converge in
    the quarters, and a retry costs more; no change.
  - No 32 quarter steps after a failed switch (`MOOG_GFAILQ=0`): the worst 78.8 to 73.1 M (96 s),
    with the linear-mode hold-off 63.7; the retry stays. The split taken makes it moot.
  - C8 (the +9.3 V rail's 100 pF) and C11 (47 pF across R50) by backward Euler: they ring at Nyquist
    by the trapezoidal rule (30 uV on the rail after every switch, under 12 uV a quarter second
    later), but that isn't what costs: the worst 67.5 to 75 M, the mean +0.5 %.
  - A cap on the switch's substeps' iterations (`MOOG_GMAXIT`, 40 now): 20 the same, 16 and 12
    worse (with the split and hold-off, 96 s: 54.5 to 60.3 and 73.3 M).
  - The Newton island, the TR-909's ported (`island-dropped.patch`, `MOOG_ISLAND`). Measured first:
    on average 2-7 of the circuit's 30 devices leave a 10 uV window around each step's start (the
    most favourable slopes). But with slopes kept across substeps the island holds 6-35 of the 50
    ports active, redoes a fifth to a half of its steps with more devices, and every device that goes active or back is a
    rank-k update on 50 x 50 matrices: the worst block 52 to 103-156 M, the mean +4 to +22 %, in
    every form tried (10 and 100 uV, devices kept active longer, latency proper, full steps too).
    Its fixed cost, three dense 50 x 50 products a step, is three of today's sparse iterations; the
    909's circuits that gained have 12-24 ports.
- 2026-11-29, CPU (a key's block, Plan item 8): a guarded circuit's failed smallest step done again at
  once with the retry's damped Newton down to 1024ths, instead of the sample failing on through the
  quarters to the retry: the trigger's switch sample 16.9 to 6.8 million instructions, but the
  contours' peaks, where the quarters had converged cheaply, 3.2 to 17.6 and 5.3 to 11.5: the worst
  block unchanged (3.37 times the average against 3.47), the result not bit-exact. And no quarters
  for 32 samples after a guarded circuit's redo fails: within 0.03 dB on default contours (0.7 dB on
  3 ms notes), the worst block 3.49 times the average: nothing saved. Bit-exact trims looked at and
  left: the damped iterations' time is the sparse factorisation (half; 704 multiply-adds, its
  divisions on the chain), `F i` (a 50 x 50 product, 14 %) and the devices (15 %).
- 2026-11-25, CPU: linear mode's tolerance (`kLinTolerance`, 0.1 mV of linearisation error at a
  port) widened. Linear mode itself is worth a factor of two (off, `MOOG_NOLINEAR`: +34 to +176 %
  instructions). Widened everywhere: 2x -6 to -9 % on held notes and sequences, 4x -11 to -15 %, 10x
  -20 to -30 %, but the keyboard's and the oscillators' circuits run on it too: 10x moves pitch 4.4
  cents, and at 2x the two oscillators' beating shifts (harmonics over two seconds up to 3 dB apart,
  third-octave bands up to 6.8 dB). The filter board's alone (`setLinearTolerance`, pitch within 0.02
  cents): 2x -0 to -3 % (harmonics within 0.3 dB), 4x -3 to -7.5 % (harmonics within 0.9 dB, bands
  within 1.4 dB), 10x -5 to -14 % (bands within 4.3 dB) and EMPHASIS 10 +1.7 % (30x: +19 %, linear
  mode entered and left over and over). What saves costs sound at about the rate it saves: not taken.
- 2026-11-24, accuracy: the oscillators locking near unison (an experiment, `MOOG_LOCK`: a reset tripping
  another oscillator within a few mV of its own trip, as currents through the shared ground could).
  The SOS bassline's notes held one spectrum, as a locked pair would, and locked our pair matched it
  harmonic by harmonic. But owners report original units chorus at unison (locking only on later
  supplies or recapped ones), and in the A/B the recording sounded like ours free-running, "but
  more". The recording's pair is detuned 6.4 cents (its long note's second harmonic 0.53 Hz above
  twice the fundamental) at MIXER 10 and 10: the filter's input, overdriven, flattens the beating
  (harmonics swinging 3.6-4.6 dB in the long note, the recording's 1.8-2.4; 17-23 at MIXER 5 and 2).
  The model's mixer and filter input do that as they are: the scene was wrong, not the model.
- 2026-11-24, CPU: the EXT channel at half the board's rate (an experiment, `MOOG_EXTHALF`), its
  inputs averaged over two samples. The screaming patch is a loop: with the output held, the
  filter's Newton went from 3.63 to 4.52 iterations a step and the patch ran 11 % slower; with it
  interpolated, 3.83, 4 % fewer instructions, the mean unchanged (90-91 %) and the worst block worse
  (128-148 % against 98-105 %). The EXT channel's own saving goes to the filter. Not A/B'd.
- 2026-10-24: EMPHASIS as two straight segments (`c<mid>`): can't reach the 7.5-8 threshold with
  REGEN CAL in range; `r0.1` taken (`docs/model.md`, "Calibration").
- 2026-10-24: the contours' type J law, mirrored, for EMPHASIS: REGEN CAL 0.53 reaches the 7.75
  threshold, but a unit set for Reid's threshold of 9 barely self-oscillates at EMPHASIS 10 (159ea56).
- 2026-10-24: the contours' two-segment `a0.15`: out by a factor of 3.3 against the printed TIME
  scale; replaced by type J (159ea56).
- 2026-10-24, CPU: no faster on the sparse solve: an inline or NEON exp, Accelerate's vvexp, the
  exps batched out of the device equations, F i through a dense Y^-1, the triangular passes
  accumulating in memory, in four-term chunks or in runs of equal rows (`docs/solver.md`).
- 2026-10-26: the A-440's fitted parts (R47 41.8K, C13 = C19 35.9 nF since 4684fd4): 440.06 Hz at
  -6.7 dB, but h2 -6.5 and h3 -15.9 dB; replaced by dwg 1443's follower.
- 2026-10-26, CPU: plain Newton (`MOOG_PLAIN`): the vca 3.05 to 2.44 iterations a step driven hard,
  the board's time within the runs' spread; the chord method stays. `kLinPays` 64, 96, 128: none
  better than 48 (`docs/solver.md`).

## Declined

- The square nudged from 47.8 % to the measured units' middle (48.4 %, SN 5055's): decided against,
  2026-12-05. Its uneven halves make its harmonics fade in and out up the spectrum (in the filter A/B
  against #37, whose 49.3 % spaces the dips three times wider); the model's width is inside seven
  restored units' 46.8-49.5 %.
- S-TRIG and the EXT. CONTROL INPUTS wired in the plugin: decided against, 2026-11-24. MIDI notes
  already play what S-TRIG would, and a DAW has no control voltages to send. (They were drawn on
  a REAR view until 2026-12-05.)
- 2026-11-25, CPU: the board at half its internal rate (88.2/96 kHz at 44.1/48 kHz, an experiment,
  `MOOG_MINRATE`): 21-42 % fewer instructions (a held note 31 to 21 % of a core, driven hard 49 to
  29 %, the screaming patch 89 to 73 %), pitch within 0.4 cents, the service checks 25 of 25 (full
  CUTOFF's regeneration 21.6 kHz against 24.7), but bright notes' energy between the harmonics up
  from -53 to -42 dB (aliasing) and the feedback patches' loop changed. Heard in an A/B and turned
  down: the board stays at 170 kHz or more.
- (Across the machines every trade of fidelity for CPU has been declined: process.md.)

## Done

- 2026-12-31, fix (card #282, unreleased): **a broken MIDI note wrote past the note table.** A raw note from the DAW with
  a note byte over 127 indexed `m_midiHeld` (128 notes) with it, and one cut short let JUCE read bytes that aren't there.
  Only whole channel messages reach `handleMidi` now (`wholeChannelMessage`, as the JP-8's). Known: a note-off whose
  release velocity is over 127 is dropped too, so that note keeps sounding; no recorded DAW sends one. `minimoogplugintest`,
  "Broken MIDI".
- 2026-12-25, fix (found in a review; unreleased): **no key sounded from 12.4 hours in on Windows.** The board
  counted host samples in a `long`, 32 bits there: at 48 kHz it passed 2^31 and every trigger's time was behind it for
  the next 12 hours. The count and the times taken from it are `int64_t`. `minimoogplugintest` starts a board just
  under 2^31 samples (`Board::setSampleCount`) and plays over it.
- 2026-12-07, ux (decided 2026-12-07 from mocks, canvas "Minimoog: the PHONES → EXT IN cable",
  row L): the rear back, a colour per cable. The DAW's cable, drawn over the front's right-hand
  cheek to a jack the front can't show, read as a cable hanging loose. Now REAR follows EXT IN on
  the bar again: the rear as before 2026-12-05 but without its shadows and lighting (the brushed
  aluminium and the walnut's grain kept), with INPUT EXT. SIGNAL showing what's in it, the
  cable from PHONES (orange,
  up over the trim towards the front's right-hand end, on the left from behind) or, while the
  sidechain is routed, the DAW's (blue, out clear of the legend and down past the case); a click
  on it switches, as EXT IN and PHONES do. The front shows only the orange cable. Only the view
  changed (no DSP file): `minimoogplugintest` all pass (REAR round and back, the rear jack
  switching, the other jacks taking nothing), `lemustest_instrument` all pass, auval passes.
  Then EXT IN became the shared side-chain pill (`host/PanelFrame.h`, `drawInputPill`; decided
  2026-12-07 for every machine with a side-chain): dim on DAW SIDECHAIN until sound comes in, lit
  once it has or with the cable from PHONES in. The DAW's cable now goes in once sound comes in
  (held through silence, out when the host turns the bus off), not when the bus is on: Logic and
  GarageBand keep an AU's side-chain bus on with nothing routed. The flag is the view's only; the
  sound is unchanged. `minimoogplugintest` checks the bus on with nothing coming in, sound putting
  the cable in, silence holding it, the bus off taking it out.
  The rear is now the module's back alone, the walnut trim on top: the case under the raised
  module (back board, cheeks' ends, the dark inside) read as pieces floating apart when drawn
  straight on without perspective. Adding the bracket that holds the module up and the cheeks to
  their full height didn't fix that; the case went instead (its measurements stay in panel.json).
  UX recheck after it (forum reports on other machines): a solid white PNG in each artwork place
  draws pure white on the nameplate (255; the HR-16's dark-grey report was the host's
  `drawWithin` opacity, fixed in `host/Artwork.h`); Alt-click to reset a knob is on no machine
  (double-click does it here, as everywhere). The legends' face where Futura isn't installed
  (Windows, Linux) is now Jost (SIL OFL, a Futura revival, `fonts/`), set to the same measured
  boxes; it was Century Gothic or the default sans.
  Lesson: a cable is drawn only where the view shows the jack it plugs into.
- 2026-12-05, ux (decided 2026-12-05 from mocks, canvas "Minimoog: the PHONES → EXT IN cable",
  K1): EXT IN in the bar, no rear view. The cable drawn half in each view (down off the front's
  right end, up off the rear's top) read as two cables going nowhere, and nothing on the panel said
  that a click on PHONES does nothing audible until the MIXER's EXT and EXTERNAL INPUT VOLUME are
  up. Now the bar's first pill names what INPUT EXT. SIGNAL takes: EXT IN: DAW SIDECHAIN (the
  default, unlit) or EXT IN: PHONES (lit); a click on it or on the PHONES jack switches (the same
  `phonesToExt` parameter, so sessions and automation are unchanged). The cable's plug shows end on
  in PHONES with its run (down over the name board, off the right-hand end, as before; drawn as the
  plug alone for an hour, which didn't read as a cable). With the sidechain routed and the cable
  out, the DAW's cable shows coming from outside over the right-hand cheek and in behind the panel. The REAR pill, the rear view and its drawing went (nothing else on
  it works; `docs/panel.json` "rear" stays). Tooltips, the status line and the key list say EXT IN.
  Golden-11: every workload exact. `minimoogplugintest` all pass (it clicks PHONES and EXT IN, with
  and without the sidechain routed; `--panel ... rear` is gone); `lemustest_instrument` all pass.
  Lesson: a connection between two views is clearer named in words than drawn leaving each view.

- 2026-12-04, cpu 7 (decided 2026-12-04: kept, no difference heard in the A/B): two of the MS-20's speedups that move the
  sound (Plan, item 10), on the filter board's vcf, vca and ext. A fresh Newton step under 3 mV at
  every junction, no limiter's input moving a twentieth of its knee, ends the solve with the
  currents from its own Jacobian (`Circuit::setStepAccept`, `MOOG_ACC`), and Newton's tolerance
  there 0.1 mV instead of 10 uV (`MOOG_FTOL`); `MOOG_ACC=0 MOOG_FTOL=1e-5` gives ea92773 to the bit.
  Against ea92773, cycles a second of audio (five rounds alternated): `feedback` -18 % (about 71 %
  to 58 % of a core, its worst 256-sample block 86 % to 75 %), `emph10` -16 %, `noisesweep` -10 %,
  `hard` -8 %, `note` -4 %; instructions within three points of those, the rest -1 to -4 %. Keys
  (128-sample blocks, instructions): mean 20.19 to 18.89 M, p99 35.0 to 33.7, worst 44.2 to 43.2.
  Deadline, paced (the machine at a load of 11-14): at 128 average 31.2 % (33 %), worst 72 % (77-78
  %), none over; at 1024 worst 48 % (53 %). Sound, against a solve to 0.1 uV with no accept: every
  workload but the chaotic two within 0.24 dB in every third-octave band of 50 ms frames (99th
  percentile; ea92773 within 0.07), levels within 0.001 dB; SM 5.13's self-oscillation at 440 Hz
  the same to 0.1 Hz, the top within 0.3 cents, the lowest regeneration 86 Hz as before. The A/B
  scenes (Lemus AB 899-908, `private/minimoog/reference/cpu7-trial/`, `make_trial.py`; each the
  recording where there is one, ea92773 rendered, the test installed): the recorded five within
  0.05 dB in every band of ea92773 (abscan: no band further from the recording by more than 0.5
  dB); the one that moved is EMPHASIS 10 with the contour sweeping the filter at every key
  (`keys-emphasis-amount-10`: the self-oscillation's phase against the note, 5 ms levels within
  0.12 dB 95 % of the time, 1.8 dB at most in a beat's dip; the tight solve and ea92773 agree there
  to -57 dB, so it is the accept's doing: its currents come out a little low, up to 0.7 % at 3 mV,
  as a tangent under an exponential does); the screaming patch is chaotic, any change redraws it.
  Check set (golden-11, these settings): service checks 25 of 25, `triggers.py` 0 of 11,312 keys,
  `minimoogcorners` 0 failing of 1,939 at each of seven rates, `minimoogsolvercheck` within 1e-6,
  plugintest (the generated code against the loops too), `lemustest_minimoog` and
  `lemustest_instrument` pass, auval passes as installed. The A/B's first version played the test
  live against ea92773 rendered: the live plugin draws a new hiss at every load, and in 902 the
  self-oscillation grows out of it, so it sounded completely different. ea92773 against itself on
  another hiss differs there by 1.1-5.8 dB in 5 ms levels (95 % of the time), 10 dB at most, the
  change by 0.12 dB; rendered on the same hiss (and 902 and 907 with ea92773 on another hiss as a
  third source) the two sound the same. Behaviour, not a fault: at EMPHASIS 10 with the contour
  sweeping, each instance sounds a little different, as the unit's own noise starts its oscillation.
- 2026-12-03, cpu 6: two of the MS-20's bit-exact solver speedups (Plan, item 10). The
  linearisation's solves side by side (`luSolveCols`, its round 8: Zf, K and kv in one pass over M's
  factors, each column as `luSolve` gives it), at the end of `core/circuit.cpp`: placed next to
  `luSolve` it moved `hard-48k`'s cycles +3 % with the same instructions (the hot loops' layout).
  Straight-line code per sparse pattern (`tools/sparsegen` writes `core/sparse_gen.cpp`; its rounds
  10-11): the stamp, factorisation, forward and back passes, scatter and gather of the four blocks
  on the sparse Newton (contour 53 unknowns and 704 multiply-adds a factorisation, vcf 25 and 304,
  vca 25 and 184, ext 21 and 88), found by the pattern's hash, the loops otherwise (`MOOG_NOGEN=1`,
  `Circuit::useGenerated`); the generated stamp carries `factorSparse`'s column tests (this solver
  has no chord skip). Bit-exact: golden-10 14 of 14; plugintest renders the screaming patch, the
  filter driven hard and the host's audio in EXT both ways, the same to the bit (a stale
  `sparse_gen.cpp` fails it: run `minimoogsparsegen` after a change to the sparse loops); on x86-64,
  plain and with FMA, the same to the bit both ways too. Against da1fb9b, cycles a second of audio
  (`minimoogbench time`'s new Mcyc/s, steady on a busy machine where the time isn't): `note` -10 %,
  `pulses` -21 %, `hard` -15 %, `emph10` -12 %, `feedback` -20 %, the rest -5 to -9 %; instructions
  -5 to -19 %. `feedback-48k` 88.4 % to 70.6 % of a core, its worst 256-sample block 110 % to 87 %;
  every workload's worst block 41-87 % (was 51-110 %). Keys (128-sample blocks, instructions): mean
  21.88 to 20.19 M, p99 40.6 to 35.0, worst 52.3 to 44.2. Deadline, paced, two runs each against
  da1fb9b built alongside: at 128 average 36.8-36.9 % to 33.1-33.5 %, worst 93-103 % (0-1 over) to
  77-78 % (none); at 1024 worst 64 % to 53 %. Check set: service checks 25 of 25, `triggers.py` 0
  of 11,312 keys, `minimoogcorners` 0 failing of 1,939 at each of seven rates (in half the time),
  `minimoogsolvercheck` within 1e-6, plugintest, `lemustest_minimoog` and `lemustest_instrument`
  pass, auval passes as installed. Left: the MS-20's changes that move the sound (Plan, item 10).
- 2026-12-03, level: the level standard (RULES.md, "Behaviour", 0 VU = -18 dBFS): HIGH OUTPUT's
  full scale 10 V to 6.2 V (`Board::kVoltsFullScale`), so the default sound's C4 is at -18.01 dBFS
  rms over its first second (was -22.17), peak -13.8. Every level moves +4.17 dB together, the
  unit's own levels between patches kept: `build/minimoog-golden-10` is golden-9 times 10/6.2 to
  float rounding (1.4e-7 of each peak); the screaming patch peaks at -7.1 dBFS, the sleep floor at
  -98.2. EXTERNAL INPUT keeps 0 dBFS = 1 V. The sleep floor's constants are in volts now (67 uV at
  VOLUME 10), and the service checks and `triggers.py` read the full scale from `core/board.h`;
  `minimoogbench golden` makes its folder (it wrote nothing into a missing one and said nothing).
  Not released, so no `kModelVersion` bump. Check set: service checks 25 of 25, `triggers.py` 0 of 11,312 keys,
  `minimoogcorners` 0 failing of 1,939 at each of seven rates (none retried or unconverged),
  plugintest, `lemustest_minimoog` and `lemustest_instrument` pass, auval passes as installed.
  The A/B scan (`tools/host/abscan.py`, new in the check set), first run: against the build before
  the cob at 30 pF and the keys' switch (scenes 389-394), no scene 0.5 dB nearer or further from
  its recording and no band 3 dB worse. Against the recordings, what it flags is theirs or known:
  the restored units' 20 kHz band 17-34 dB over (YouTube audio stops near 16 kHz), Legowelt's
  0.2 s fade-ins, a 40 ms dropout in the SOS bassline at 14.95 s, SN 9211's low end falling 9 dB at
  7.2 s for a switch the scene doesn't turn, the blips' 1 ms notes (two renders of one build differ
  by up to 8.5 dB a blip: each instance is its own unit), the thin square's narrow pulse (Known
  inaccuracies, "The other waveforms"), and SubLowHigher (158), whose CUTOFF was open: fitted to 0.52,
  its spectrum 5.0 to 1.9 dB off the recording, frame by frame 5.3 to 3.3, flagged cells 406 to 11.
- 2026-11-30, cpu 5: the keys' switch in the code (Plan, item 8; decided 2026-11-30 after the A/B,
  scenes 406-414). In the contour generators' circuit a failed smallest step splits on into 256ths
  and 1024ths before the sample counts as failed (`kGuardSplit`), and linear mode waits 2.7 ms after
  a switch (`kGuardLinWait`); `MOOG_GSPLIT=4` and `MOOG_GLINWAIT=0` turn them off for tools. Golden
  renders now `build/minimoog-golden-9`, the same to the bit as the trial's test build (14 of 14);
  against `build/minimoog-golden-8` as the Decision says (-58 to -108 dB, the feedback patches -10.2
  and -6.3). Check set: `triggers.py` 0 of 11,312 keys, `minimoogcorners` 0 failing of 1,939 at
  each of seven rates (none retried; 96, 6, 620, 297 and 4 at 22.05-48 kHz before), service checks
  25 of 25, `minimoogsolvercheck` within 1e-6 (1.5e-7), plugintest, `lemustest_minimoog` and
  `lemustest_instrument` pass, auval passes as installed. Deadline, paced, three runs each, as in
  the trial: at 48 kHz and 128 worst 95.0, 106.7 and 102.5 %, over 0, 1 and 1 of 32,400 (each a
  key with AMOUNT OF CONTOUR held at the top, not decided), p99.9 81.9-83.9 %, the notes' worst
  84.8-87.1 % and the chords' 80.4-85.9 %; at 1024 worst 66.6-70.7 %, none over; at 44.1 kHz and
  128 worst 85.7-88.2 %, none over, p99.9 74.1-74.8 % (a fourth run, during other load, read
  137.8 % on knobs that don't touch the contours, its average 46 % against 35 %).

- 2026-11-29, cpu 5, tools: what a key's block holds, by instructions. `minimoogbench keys [BLOCK]
  [K] [S] [ID=VALUE...]` plays the deadline test's notes and chords (a key every 0.25 s over C2-C6,
  the default knobs but those given, S seconds of each) in BLOCK-sample blocks and counts each
  block's instructions on the rendering thread (the kernel's per-thread counts, which the
  processor's other threads don't move); it lists the K worst with each circuit's Newton work in
  them (steps, linear steps, iterations, factorisations, substepped and retried samples, halvings,
  linearisations), the top 1 %'s mean and the blocks over 2-2.75 times the mean. With
  `MOOG_PROFILE=ins` it gives each partition's instructions; `MOOG_KEYSWAV` writes the output.
  `MOOG_STEPLOG=<circuit>` prints each of that circuit's samples that ran Newton: its instructions,
  the solves per step size (converged, iterations, factorisations), a retry's iterations per 64th,
  and at exit the solves by iteration count. `MOOG_STEPTRACE=<step>` prints that sample's Newton
  iterations. Bit-exact against `build/minimoog-golden-8` (14 of 14).
  What 16 s of notes and chords hold (6000 blocks of 128): the mean block 22.4 M instructions (the
  vcf 9.0, the vca 8.8, the oscillators 3.1, the contour generators 1.3). The worst block, 67.5 M,
  is a key's. The contour generators take 43 M of it:
  - the trigger's switch sample, 16.5 M: the trial, the sixteenths and the quarters all fail at the
    same 64th (336 iterations), then the retry's 64 damped 64ths converge (260 iterations, 3-15
    each);
  - the 32 quarter-step samples that follow any failed sample, 7.7 M;
  - one contour's peak switching inside those quarters, 7.5 M, and the other's, 3.2 M;
  - Newton on the other samples, plus four linearisations of 1.2 M each that linear mode left
    within a few samples.
  The VCA leaving linear mode on the attack adds 11.3 M and the vcf 9.5 M. About 1 key in 8 retries
  its switch sample; a key whose switch converges in sixteenths peaks at 57 M. Check set:
  `minimoogsolvercheck` within 1e-6 (1.7e-7), plugintest, `lemustest_minimoog` and
  `lemustest_instrument` pass, service checks 25 of 25, `minimoogcorners` 0 failing of 1,939 at each
  of seven rates, `triggers.py` 0 of 11,312, auval passes as installed.

- 2026-11-29, cpu 4: the worst blocks. Measured by the host's deadline (`tests/deadline.cpp`,
  `lemusdeadline_instrument minimoog --paced`: a real-time thread in an audio work interval, notes
  over C2-C6 every 0.25 s, chords, every knob swept) and by instructions per block, circuit and
  Newton's path (scratch harnesses on the board). Where each spike's time went:
  - **POWER switched on**: `Board::reset`, every circuit's operating point, 146 million instructions
    in that block, 11 of a held note's 128-sample blocks (docs/model.md, "Power"). Deadline: 352-357
    % of the block's time.
  - **A key**: the contour generators' flip-flops switching (Plan, item 8): 33-93 million
    instructions a key (by the contours' settings) in a few samples, 22 million in the trigger's
    switch sample, where the trial, the sixteenths and the quarters fail and the retry's damped 64ths
    converge (700 Newton iterations), each failed smallest step tried three more times softened.
  - **Knobs**: none of their own. Moved every block on a held note, each costs 0.99-1.11 times the
    held note's average block (worst 1.29-1.46 times, the held note's own spread). The deadline's
    "knobs' worst" are the notes played under them, POWER's apart.
  Changed, bit-exact against `build/minimoog-golden-7` (14 of 14):
  - **POWER**: while it is off nothing reaches the board, so the processor works the operating points
    out then, on a thread of its own (the cold-start thread); the power-on is
    `Board::powerOnPrepared`, the random streams from the new seed and the capacitors discharged.
    Switched on again within that thread's time (about 10 ms), the audio thread waits for it, or
    works them out itself if it hasn't started. plugintest checks the power-on is the same to the
    bit either way.
  - **The solver's smallest step** (`Circuit::advanceSplit`): softening widens only a comparator
    model's transitions, and none of the Minimoog's circuits has one, so a failed smallest step is
    tried again only when it began on an earlier step's factorisation, once, on a fresh one (never in
    a retry, whose damped Newton factors afresh every iteration): the trigger's switch sample 22.5 to
    16.9 million instructions, the worst block 3.69 to 3.47 times the average.
  - **No lookups by name on the audio thread**: the board's controls by index (the keyboard
    circuit's two contacts were set by name every host sample), the processor's parameters through
    pointers found once, the contours' outputs through accessors; a power-on's capacitors set in
    place (`Circuit::setCaps`), not by copying each circuit's state.
  Deadline, 48 kHz, before and after, four runs each, interleaved (paced at 128, `cpu` column): worst
  352.6-357.5 % (POWER) to 159-173 % (a key; one run 296 % at 0.26 s, the first keys), keys 161-174 to
  159-167 %, chords 154-176 to 150-154 %, the knobs but POWER 148-171 to 148-173 %, p99.9 134-145 to
  127-150 %, average 41.5-43.2 to 41.5-43.7 %, blocks over 96-116 to 84-91 of 15,900 (207 in that
  run). Paced at 1024: worst 65.6 % to 70.2 % (the runs' spread), none over. Free-running at 128 POWER
  stays 341 % (its off blocks take microseconds, so the power-on comes before the thread is done:
  the audio thread waits). `minimoogbench` Mins/s: -0.2 to -0.8 % (`bass` the most), the screaming
  patch 21,537 to 21,514, its worst 256-sample block 123.5-124.4 % to 122.1-122.8 % (best of 4,
  twice). Check set: plugintest (the new check), `lemustest_minimoog` and `lemustest_instrument`
  pass, `minimoogcorners` 0 failing of 1,939 at each of seven rates, `triggers.py` 0 of 11,312,
  service checks 25 of 25, `minimoogsolvercheck` within 1e-6 (worst 1.5e-7).
  Left: a key's block (Plan, item 8), the circuit's own arithmetic; its lever moves the sound (a
  Decision there).

- 2026-11-29, ux: the knobs read off a printed dial (0-10, -5..+5, -7..+7) show two decimals, so
  the readout can tune finer than 0.1; centre-zero ones keep their sign. The same rule on every
  machine. plugintest checks the text; the host tests pass. Sound unchanged (text only).
- 2026-11-28, CPU: one thread (the rule for every Lemus plugin). The board's worker (`core/ahead.h`, `MOOG_WORKERS`,
  the processor's priority and workgroup hooks) is gone: `Board::render` runs `hostStep` and then
  the filter board for each host sample. Why: a plugin's own helper thread misses deadlines in a host
  that doesn't hand it its audio workgroup, and the host shell doesn't pass one on (the MS-20's
  crackle reports, forum t/81). Golden renders exact against `build/minimoog-golden-7` and a fresh
  set made with the worker, every workload. Cost (`minimoogbench time`, 48 kHz, best of 6, load
  average 6): the averages as before (instructions the same: the held note 32.0 %, `hard` 50.3 %,
  the screaming patch 92.9 %); the worst 256-sample block, with the worker beside one thread (the
  same day, best of 3): the held note 59.5 to 86.2 %, `hard` 72.1 to 101.8 %, the noise sweep 71.7
  to 103.8 %, the screaming patch 104.9 to 130.8 %. Check set: plugintest, `lemustest_minimoog` and
  `lemustest_instrument` pass, corners 0 failing at seven rates, `triggers.py` 0 of 11,312, service
  checks 25 of 25.

- 2026-11-28, fix: a note-off the host sends while it bypasses the plugin left the key held (the
  same stuck note a user reported on another machine). The shell's fix (`host/LemusProcessor`: the
  first block after a bypassed one sends a note-off for every note still held) covers the Minimoog
  as it does every machine. A first fix in `MinimoogProcessor`'s own `processBlockBypassed` never
  ran in a DAW (the shell takes the host's bypass, not the machine) and was removed on 2026-11-29.
  The host test checks it through the shell: the note let go while bypassed peaks at 0.00002 after
  2.5 s against 0.147 held, and a note played in the first block after sounds. Bit-exact against
  `build/minimoog-golden-7`.
- 2026-11-25, cpu 3: Newton's starting point. Each circuit already chose, by its own iteration
  counts (a window of 16384 steps against a trial of 1024), between no prediction and the ports'
  straight-line continuation; now among three, the third a parabola through the last three steps
  (`Circuit::Predictor`), the trials taking the other two in turn. Instructions per second of audio
  against cpu 2's: `emph10-48k` -6.6 %, `hard-48k` -2.9 %, `hard-44k` -2.6 %, `bass-44k` -2.6 %, the
  rest within +-0.6 % but `bass-48k` +2.2 % (the trials' own cost) and `feedback-48k` +0.5 %. On a
  held note the filter board runs in linear mode 99 % of the time, so no prediction helps it; its
  cost is the relinearisation, 1.08 a step (item 7). Not bit-exact: converged within the solver's
  tolerance on another path, the renders -54 to -90 dB from `build/minimoog-golden-6`, each second's
  level within 0.000 dB and spectral centroid within 0.05 % (`note-48k` 0.34 % in its release; the
  two feedback patches, chaotic, 0.017 dB and 0.8-1.3 %). Accepted (decided 2026-11-25); goldens
  now `build/minimoog-golden-7`. Service checks 25 of 25; `minimoogcorners` 0 of 1,939 at each of
  22.05-192 kHz; `triggers.py` 0 of 11,312; `minimoogsolvercheck` within 1e-6; plugintest and the
  host test pass.
- 2026-11-25, decision: the screaming patch (`feedback-48k`, the PHONES-to-EXT cable with EXTERNAL
  INPUT VOLUME, PHONES and EMPHASIS at 10) ships as it is: 89-91 % of a core on average, its
  slowest blocks 103.5-108.5 % of their duration. The fidelity-neutral trims are used up and the
  levers left change the sound (plan item 7); the README says it can crackle with small buffers on
  a busy machine. Plan items 1 and 2 (its worst block, real time with headroom) closed.
- 2026-11-25, listening: the A/B scenes by ear. Scene 1 (SN 5529's narrow pulse) came out 4.5
  cents sharp: tuned before its vibrato was added, which centres 4.7 cents above the unmodulated
  pitch in the model; retuned (Tune 0.5163), the other one-note scenes within 1.3 cents. Its timbre
  is the unit's 1/6 pulse (Known inaccuracies); otherwise the A/B is right.
- 2026-11-25, check: the x86-64 path (Windows' arithmetic: SSE2, no fused multiply-add) built for
  macOS and run under Rosetta, while the Windows runners wait on Actions minutes. `minimoogplugintest`
  and the host test pass; `minimoogcorners` 0 of 1,939 at 44.1 and 48 kHz. Against the arm64 goldens
  (`build/minimoog-golden-6`) the renders differ by -25 to -99 dB, the rounding carried by the
  solvers and the oscillators' phases (the feedback patches, chaotic, -6 and -10 dB), but sound the
  same: each second's level within 0.01 dB and spectral centroid within 0.4 % (the feedback patch
  1.5 %). Not covered: MSVC/clang-cl and Windows itself.
- 2026-11-25, ux: the list again since the panel changed (the rear, the feedback cable on the jacks,
  the host's audio into INPUT EXT. SIGNAL). The REAR pill is `host/PanelFrame.h`'s; the status line
  and the key list say what each jack takes; the computer keys play with the rear shown; the cable is
  a parameter (sessions keep it); the rear is measured. One finding: in a host the GLIDE knob and the
  left-hand controller's GLIDE rocker were both "Glide". The rockers are named as the mixer's ON
  rockers are: "Glide On", "Decay On"; the cable "Phones to Ext. Signal Cable", after the jack's
  legend. Names only (the IDs as they were: sessions and automation unchanged); bit-identical against
  `build/minimoog-golden-6`, plugintest, the host test and auval pass.
- 2026-11-24, accuracy: more units, and the rectangles' widths. Thirteen more recordings of real
  units (Reference data): nine of synthpro's restored and calibrated units (SN 3852-9211), SN 8310
  (pitch only), SN 5055 in 2006, a 1978 unit; the 2007 forum's comparison and Zenodo had none.
  Measured as October's, the model then measured the same way:
  - **Inside the units:** the sawtooth (within 1 dB of SN 4558 at F2, C3, C6), triangle, shark
    tooth, square, the waveforms' levels; the A-440 (440.00 Hz, -41.8 / -33.5 against seven
    calibrated units' 439.95-440.31 Hz, -33 to -46 / -27.5 to -34.5); the self-oscillating tone's
    level (+11.6 dB re the A-440, units +6 to +16.6); noise; the loudness decay's shape, fitted alike
    (c 0.175 against 0.06-0.25; October's 0.07-0.11 was another fit's) and the attack's (2.5 against
    1.98-3.40); GLIDE at the top setting (time constants 4.6-6.3 s against the model's 5.0, the up/down
    asymmetry spreading from none to the model's).
  - **Still outside:** self-oscillation's h3 at full EMPHASIS, 3 dB past the most distorted of
    sixteen units (Known inaccuracies); every unit with an up glide (three) glides up 17-29 % slower.
  - **Fixed: the rectangles' widths.** The block model took the width voltages as ideal -1.5 and
    -2.5 V; on the panel they come from a divider whose own resistance (1.275K, 1.875K) sits in series
    with R1 43K. Wide 0.296 and narrow 0.176 sat below every unit measured; `oscshape.cir` now has the
    divider and WAVEFORM's deck B (as `oscamp.cir` and `oscold.cir`), swept at each width (thresholds
    within 1.3 mV of ngspice): wide 0.299-0.304, narrow 0.185-0.187, each one's shift from the square
    (0.175-0.180, 0.292-0.294; was 0.183, 0.303) inside seven units' (0.154-0.180, 0.251-0.295).
  - **The check set:** against `build/minimoog-golden-5` every workload within -141 dB (the solver's
    rounding on the shaper netlist's new nodes) but `feedback-48k`, the screaming patch, which is
    chaotic: another trajectory at the same level (within 0.02 dB a second) and spectrum (centroid
    within 1 %). A new workload, `pulses-48k` (square, wide and narrow together); goldens now
    `build/minimoog-golden-6` (14). CPU: no change (Mins/s within 0.2 %; `feedback-48k`'s worst block
    103.7-108.5 % from run to run, 103.5 % before). Service checks 25 of 25; `minimoogcorners` 0 of
    1,939 at each of 22.05-192 kHz; `triggers.py` 0 of 11,312; `minimoogsolvercheck` within 1e-6;
    plugintest, the host test and auval pass.
- 2026-11-24, feature: INPUT EXT. SIGNAL takes the host's audio (decided the same day). The plugin
  declares the rear jack as its side-chain (`MachineInfo::sideChain`, as the Pro-One's AUDIO IN and
  the MS-20's SIGNAL IN), off until the host routes something to it. Routed, with the feedback
  cable out, it is a plug in the jack (`Board::setHostIn`): 0 dBFS = 1 V at the tip, through
  EXTERNAL INPUT VOLUME, the pre-amplifier (OVERLOAD) and the MIXER's EXT into the filter. One jack,
  one plug: the cable wins while it is in. Raised to the board's rate by the unused half-band
  Interpolator, now measured: flat to 20 kHz within 0.0001 dB, images 100-114 dB down at 48 kHz.
  Audio coming in keeps the board awake (the lamp, the VCA's leak); routed but silent, it sleeps.
  The rear draws the host's cable hanging down from the jack; the tooltips, the status line, the
  REAR pill and the key list say what routes where. CPU: a held note, two oscillators, 48 kHz:
  32-35 % of a core, 40-42 % with the host's audio in EXT (`minimoogplugintest`, CPU). Bit-identical
  against `build/minimoog-golden-5` (13 of 13); `minimoogplugintest` checks the bus (off, mono,
  stereo), the sine through the filter (220.2 Hz at -24.2 dBFS for -12 dBFS in at EXTERNAL INPUT
  VOLUME 3), EXT off (-98 dBFS), the bus off, the cable winning, sleep and waking, and the click
  with the bus routed; auval passes (the input bus named). The host test's "sounds the same" had
  failed since the per-instance seeds (two instances, two units): it now uses the fixed streams, as
  its audio check does.
- 2026-11-24, ux: the feedback cable on the jacks, and a drawn rear (decided the same day, from
  three mocks: a pill in the bar, the cable in the PHONES jack, the jack plus a REAR view). The
  bar's PHONES -> EXT IN pill is gone; a click on the PHONES jack plugs the cable in or pulls it
  out, drawn as a plug with its cable running off towards the rear; REAR in the bar turns the
  Minimoog round to the rear jack strip, where a click on INPUT EXT. SIGNAL does the same (the
  QuadraVerb GT's pattern). Discovery: the REAR pill's tooltip, the status line on the rear, a ring
  and a tooltip on either jack under the mouse, the key list, and EXT's rocker and EXTERNAL INPUT
  VOLUME saying so in their tooltips while nothing is plugged in. The rear measured off SN 8034's
  straight-on photo at 3.018 px/mm (the lip is the module's back, 681.1 mm; its height then
  reads 37.8 mm against the documented 1 1/2 in), `docs/panel.json` "rear": the power sockets, line
  switch, cord, three fuses, INPUT EXT. SIGNAL, MAIN OUTPUT LOW and HIGH, the patent label, the
  EXT. CONTROL INPUTS, S-TRIG, the strip's legends; the maker's lines and serial aren't drawn (as
  the nameplate, no maker's name). The parameter stays (`phonesToExt`; sessions keep it).
  `minimoogplugintest` clicks both jacks (and a dead one); `--panel ... rear cable` draws them.
  Bit-identical against `build/minimoog-golden-5`.
- 2026-11-24, accuracy: the drift goes on while asleep, and each instance is its own unit. Asleep,
  the board stopped and so did the oscillators' wander: an hour's pause left them where they were.
  Now `Board::idle` runs the drift's walks over the time asleep in closed form. And every instance
  started its hiss, jitter, drift and noise source from the same seeds, so two instances wandered in
  lockstep (no beat between them, their hiss correlated): now each has its own, a new one at each
  power-on (`Board::setSeed`); the tools keep the fixed streams (`MinimoogProcessor::fixedSeeds`,
  `MOOG_SEED=0`), so renders repeat. `minimoogbench` against `build/minimoog-golden-4`: every
  workload but idle differs (-6 to -18 dB re the signal), all from the drift's 0.3 s asleep in the
  bench's 2.5 s warm-up (exact with that switched off): the oscillators' phases walk apart, no change
  of level or tone. New goldens `build/minimoog-golden-5` (repeat exactly). `minimoogplugintest`:
  the drift moves asleep; two instances differ; `fixedSeeds` makes them alike. CPU: none (a few
  exps a block asleep).
- 2026-11-24, ux: no DRIFT setting either (decided the same day: the unit has no such switch; off,
  the oscillators stayed exactly where tuned, which no real unit does). The `drift` parameter and the
  bar's DRIFT pill are gone; the bar is PHONES -> EXT IN and ?. A session saved with DRIFT off loads
  with the drift, the old setting not saved again (`minimoogplugintest`). `Controls::drift` stays for
  the tools (the service checks hold the oscillators where tuned: `minimoogrender drift=0`).
  Bit-identical against `build/minimoog-golden-4` (the drift was on by default). No other analog
  machine models drift (the SH-101, Pro-One, Xpander and TR-808 list it as not modelled).
- 2026-11-24, ux: no HISS setting (decided the same day for every machine: the circuits' own noise
  always on, as on the unit). The `hiss` parameter and the bar's HISS pill are gone; the bar is DRIFT,
  PHONES -> EXT IN and ?. The board sleeps at the measured hiss and plays it on; the HISS-off sleep
  (peak under -100 dBFS, then exact zeros) went with it. A session saved with HISS off loads with the
  hiss, and the old setting isn't saved again (`minimoogplugintest` checks both, and that there is no
  setting). `Controls::hiss` stays for the tools' noiseless runs (`minimoogrender hiss=0`: ngspice
  comparisons, SM 5.26's check). Bit-identical against `build/minimoog-golden-4` (the hiss was on by
  default).
- 2026-11-24, ux: the panel's frame, the warm load, the wheels in a session. CONTRIBUTING's list
  walked against the shipped machines' panels. Found and fixed: the panel had its own copy of the
  frame (bar, latch, key list, tooltips); now `host/PanelFrame.h`'s (`lemus::panel::Bar`, `Keys`,
  `drawHelp`, `drawTooltip`, `commonKey`, `usKey`), as the other machines: the bar's pills from the
  left (DRIFT, HISS, PHONES -> EXT IN, each with its tooltip, which they hadn't), the status line after
  them, ? at the right end; a right-clicked key's status in the shared wording; the key list's lines
  the shared ones (and no more "the OVERLOAD lamp watches the external input (none yet)"); the
  computer keys by place (`usKey`: QWERTZ and AZERTY played the wrong keys), with the line saying so.
  The keys still slide legato (the new key down before the old one up). A plugin load was a
  power-on (the thump, the oscillators stalled 0.217 s, no sleep for 2.1 s); now a new instance or a
  session's is a unit that has been on a while, and only the POWER rocker off and on boots it
  (plugintest checks both). A session reopened the wheels at rest; they stay where they were left
  now (the state saves where they stand). Held: the controls (drag, shift for fine, double-click,
  the mouse wheel, the tooltip's name and value), parameter names and values as the dials print
  them, Space left to the host, the brand marks from the artwork pack only, no reset button. The
  sound: the bench's renders differ from the warm start on (`build/minimoog-golden-4` now): the
  oscillators run from the load instead of 0.217 s later, so their phases and two unison
  oscillators' sum differ by the time a workload starts (the held note's level +2.8 dB over its
  2.5 s, its pitch and every other workload's level and octave bands the same within 0.5 dB, the
  differences under -80 dB elsewhere); a note played is the same. Check set: plugintest and the host
  tests pass, corners 0 failing at seven rates, auval passes as installed.

- 2026-11-24, cpu (no change): the screaming patch's audio-thread time sampled (Plan, item 12): no
  hotspot; what is left changes the result, so the round stops there.

- 2026-11-24, cpu: two threads (removed 2026-11-28, above) and the sparse EXT. The board's upstream
  half (the keyboard circuit, the contour generators, the drift, the noise generator, the
  oscillators, the modulation mix) runs on
  a worker thread ahead of the filter board (`core/ahead.h`, `Board::hostStep`; `docs/model.md`, "Two
  threads"), the same to the bit with it or without (`MOOG_WORKERS=0`; ThreadSanitizer quiet on the
  held note and the bassline); the processor gives it the audio priority and the host's audio
  workgroup. The EXT channel on the sparse solve (`MOOG_EXTSOLVER=dk` the dense one): the screaming
  patch 112 to 90 % of a core (instructions -19 %); the PHONES-to-EXT patch at its usual settings
  -132.7 dB from before (rounding), the screaming one diverged as a chaotic patch does (the same
  level, -17.73 dBFS, octave bands within 0.7 dB). The worst block, at 48 kHz (busy machine, best of
  3): the held note 80 to 58 %, `hard` 101 to 72 %, EMPHASIS 10 101 to 67 %, the filter-contour run
  96 to 74 %, the noise sweep 99 to 69 %, the PHONES-to-EXT patch 91 to 63 %, the bassline 111 to
  91 %, the screaming patch 125 to 98-101 %; core shares and instructions as before (the waiting
  counted). Tried and kept out: only the keyboard and contours on the worker (the bassline 84 %, the
  screaming patch 110 %); the contour's trial at 12-40 iterations, a finer junction watch, quarters
  instead of sixteenths or after a redo (each brought silent keys back or cost more elsewhere). Tools:
  `minimoogbench blocks CASE` (`MOOG_PROFILE=1`: the worst blocks by partition, and by instructions),
  `Board::profileTotals`; the bench, plugintest and render count the process's CPU time. Check set:
  bit-exact against `build/minimoog-golden-2` but the two EXT workloads (`build/minimoog-golden-3`
  now), corners 0 failing at seven rates, `triggers.py` 0 of 11,312, service checks 25 of 25,
  solvercheck within 1e-6, plugintest and the host tests pass, auval passes as installed.

- 2026-11-24, docs: the pots' laws where the circuit notes still had the old placeholders
  (`contour.md` §11 and §13, `wiring.md` §8 and §11, `modmix.md` §3-4, `filter.cir`'s comment on
  EMPHASIS); the VCA's headroom moved to "Waits on data".

- 2026-11-24, accuracy (no change to the sound): the filter's keyboard tracking against Roy's 1974
  (synthpro, `ofJ-cVXuv0g` 7:56-8:52, the filter self-oscillating, the oscillators off). Pitch
  tracked in 50 ms windows: both KEYBOARD CONTROL switches, a scale at 8:38 moves the tone +2.01,
  +2.05, +1.04 and +2.00 semitones for keys 2, 2, 1 and 2 apart; the filter tuned to A (8:49) gives
  219.8, 877.5 and 1775.4 Hz on A3, A5 and A6 (+17 cents over three octaves; the manual's SM 5.14
  allows 20); switch 2 alone about 0.68 of a semitone a semitone, switch 1 alone about 0.33 (the
  steps of his runs). The model, the self-oscillating filter on A1, A2, A3 and A4: switch 1 0.334-
  0.337 of an octave an octave, switch 2 0.667-0.673, both 0.994-1.003. The feedback, the OVERLOAD
  lamp and oscillator 3 as an LFO couldn't be compared (Waits on data).

- 2026-11-24, accuracy (no change to the sound): the op-amps' poles and the rear input. The 741s'
  internal poles (`c<X>_pole`) stay by backward Euler: the filter board has no op-amps, and on
  `oscctl.cir` (the oscillators' summer and references, 192 kHz, against ngspice;
  `MOOG_TRAPPOLES=1` for the trapezoidal rule) the converter's current under a 1 V sine on the MOD
  line is as close either way at 3 kHz (rms 9.6 and 9.5e-10 A of a 3.3e-6 A swing); at 15 kHz the
  trapezoidal rule is 3 times closer in rms (0.07 % against 0.2 % of the swing) and rings at the
  modulation's onset (its largest error 1.35 % against 0.69 %): neither audible, kept. SM 5.38's 45
  cents: the keyboard's drawn 1.0134 V/octave, the unit's own (Behaviour, above).

- 2026-11-24, accuracy: the silent key. A key could leave a contour at rest (the note silent, or its
  filter sweep missing): every solve converged, on a root with the other flip-flop knocked over
  (`docs/solver.md`, "A converged sample on the wrong side"). The render-path sweep
  (`tools/corners/triggers.py`, new) found 127 such keys in 11,312 with the key early, 45 with the
  contours settled; `minimoogcorners` (through the processor) never did. Now 0 in 22,624: the
  contour circuit's Newton guarded (`Circuit::setGuarded`: a diverging chord step undone, a blow-up
  halved), the flip-flops' 10 pF stand-ins by backward Euler (`CQ*_be`), a sample in which a
  junction switches done again in sixteenths, the circuit on the sparse solve, and two steps a sample
  at 22.05 and 24 kHz. The sound: the contours' peaks the same at every rate (filter 4.490-4.494 V,
  loudness 5.275-5.276 V at 32-192 kHz, were 4.460-4.497 and 5.245-5.281); at 48 kHz 0.66 % and
  0.59 % higher, about 0.05 dB at the loudness peak; the golden renders -55 to -78 dB apart on a
  held note and the sweeps, -31 to -43 dB on the filter-contour run and the bassline (the contour's
  peaks), -6 to -11 dB on the feedback patches (chaotic: any change). CPU (`minimoogbench`,
  instructions): +0.7 to +7.4 % (the filter-contour run the most), the bassline at 44.1 kHz -9 %;
  the worst blocks where they were worst came down (the contour's sixteenths on the sparse solve cost
  less than its dense Newton did at a key): `hard` 172 to 101 %, the bassline 170-177 to 89-111 %,
  the filter-contour run 165 to 101 % (the machine busier than for the baseline). Also: the probes
  (`--probe vcf@NODE`, now `contour@`, `kbd@`, `ext@` and `PART@out:NAME` too) read a node wrong
  after a sample done in substeps (the substep's history against the sample's step size); the
  trigger sweep in `minimoogcorners` reads a contour as fired by its peak, its rise at the end, or a
  10 mV rise from a settled rest (it is read once a block); its flatness windows about 46 ms long at
  every rate (2048 samples at 22.05 kHz straddled the keys' changes: 0.22-0.35 at CUTOFF 0, a
  check artefact); corners run at 22.05, 24 and 32 kHz in full. Check set after: corners 0 failing of
  1,939 at each of seven rates, service checks 25 of 25, solvercheck within 1e-6, plugintest and the
  host tests pass, auval passes as installed; golden renders `build/minimoog-golden-2`.

- 2026-11-23, the check set (tooling; the sound bit-identical: every bench workload exact against
  its golden render before and after): `minimoogbench` (`tools/bench`, 13 workloads through the
  processor, `time`/`golden`/`check`; Budget, above). The service manual's other checks in
  `check.py`, 15 to 25, all passing: 5.8 (each triangle -1.7 dB), 5.10 (PHONES -1.8 dB), 5.11 (LOW
  -32.3 dB), 5.19 (441 Hz to 16 kHz), 5.20 and 5.22 (the contours through the printed scale,
  SUSTAIN, the DECAY switch), 5.24 (the noise -72.8 dB; the second VCA's balance is 5.24.1, as the
  manual numbers it), 5.26 (Sound, above), 5.37 (20.8 semitones), 5.38 (1715 Hz); for them the board
  takes the rear's OSCILLATOR input, a sine into EXT SIGNAL INPUT and a plug in PHONES (tools only,
  `Board::setOscillatorIn`, `setExtSignalIn`, `setPhonesPlugged`). The probes: a filter-board
  node's voltage (`--probe vca@NODE`) read stale device currents while the partition stepped in
  linear mode (HIGH OUTPUT's node 1.8 dB low, its h2 -15 dB where the output had -31); now from the
  linearisation, the node and the output identical. The self-oscillation's h3 at the VCA's output
  pair (Sound, above) holds with the fix: that partition is on Newton there. Artwork places: the
  nameplate's three logo boxes as `ArtworkSpec::places` (`maker`, `company`, `name`; 7.2 px/mm),
  the processor an `ArtworkUser`, a place's file drawn as it looks, an older `minimoog.svg` pack
  still filling the places without one; the host test checks the places against `docs/panel.json`.
  `minimoogcorners`' trigger sweep (each contour's ATTACK through its rotation: 0 failing). Found
  and logged, not fixed: the note-on block and the feedback patch over real time, the silent key in
  `minimoogrender`, 5.26's reading.

- 2026-11-17, solver convergence: every iterative solve counts the ones that don't converge
  (`core/solver_stats.h`; `Board::solverStats`, the processor's `solverStats()`), and
  `minimoogcorners` checks the controls' extremes (Check set, above; `docs/solver.md`, "Samples that
  don't converge"). Found and fixed: the rectangle's Schmitt-trigger sweep (`VcoShape::build`) left
  7 steps unconverged at its folds and saw the flips late, its thresholds 1.35 and 0.9 mV off (now
  the operating point past the fold: 0.00175 and 0.4153 V); the contour generator failed at some
  triggers (one sample in 6 cases at 44.1 kHz, 1-67 in 29 at 32 kHz, the contours standing still
  for about a millisecond), now done again from the sample's start with damped Newton in shorter
  steps (`Circuit::retry`, the TR-909 solver's; `MOOG_NORETRY=1` for the old behaviour). Operating
  points and oscillator events counted; the reset's vcf/vca cut checked for agreement (it agrees
  within its four rounds). Full EMPHASIS at the top of CUTOFF stays a tone at every rate (median
  flatness 0.05 at most), no holds needed. 0 of 716 renders failing; without the retry 35 (with the
  old thresholds all 716); a crippled solver (3 iterations, quarters only) all 716. Against golden
  renders made before (15 cases, `minimoogrender`): rounding (-146 to -173 dB) wherever the
  oscillators run, as the rectangle's event moved within each cycle; a square's falling edge by
  1.7e-4 of a period (-46.5 dB difference; the rising threshold isn't used by the oscillators); EMPHASIS 8 driven by two sawtooths -82 dB
  (past regeneration, chaotic); noise and the bare self-oscillation identical. Service checks 15 of
  15 with the same figures, `minimoogsolvercheck` within 1e-6 (worst 2.0e-7), plugintest and the
  host tests pass; instructions -0.005 to -0.03 % a render, CPU lines as before (32/34/35 %).
- 2026-10-26, 1cba4e6 (committed 2026-11-17), accuracy round against the free recordings
  (`measurements-2026-10-26.md`): the noise board's loads follow NOISE VOLUME and MODULATION MIX
  (white's high-pass 41 Hz at NOISE 0, 134 Hz at 10, was 41 Hz throughout; pink 4.5 dB below white at
  full NOISE, was 1.6 above), NOISE LEVEL recalibrated (SM 5.27: white -5.8 to -2.8 dB, pink -4.2 to
  -7.3); the A-440's buffer as dwg 1443, nothing fitted (437.4 Hz, h2 -42.5, h3 -33.8; A-440 ADJ set,
  440.00 Hz at -7.6 dB; `calibrate.py --a440`). CPU: `kLinPays` 16 to 48, three oscillators at
  EMPHASIS 10 127 to 80 %, the held note 53 to 47 %, `hard` 98 to 89 %. Compared, no change: the
  filter sweeps (inside Leicht's two and Alamo's), self-oscillation's level (0.7-1.9 dB below an
  open note; units 1-4), glide. Logged as gaps: full EMPHASIS's h3, the contours. Lemus AB source
  `minimoog.lemus` and five private scenes; the bar names a right-click-held key and how to let it go.
- 2026-10-26, 159ea56 (the 2026-10-24 accuracy pass): the BLEP/BLAMP corner taken off exactly (one
  event in 128 had a one-sample spike); oscillator 2's FREQUENCY into IC4's + input (clockwise up,
  ±8.1 semitones); oscillator 3's reverse sawtooth as the drawn Q37 shunt stage (`revsaw.cir`,
  ±1.7 V loaded), its switch without the shark-tooth network, IC8 and OSC. 3 CONTROL from the
  drawings, SM 5.36 added (15 of 15 pass); type J pot law from the printed scale (0.014 decades rms);
  HISS (five lumped sources, within 0.3 dB of ngspice's `.noise`) and the oscillators' jitter; DRIFT;
  the power-on (thump, oscillators stalled 0.217 s, then the pitch comes in; no sleep for 2.1 s);
  oscillators recalibrated, every A within 0.2 Hz.
- 2026-10-24, 4684fd4: the machine. Every board transcribed and run from its netlist, each within
  0.2 % of ngspice; data-sheet semiconductor models; the oscillators' control path as a netlist and
  their core a band-limited block from it and an ngspice reset; calibrated by the manual (14 checks
  pass) and Table 5-3; waveforms within 1-2 dB of SN 5055 and SN 5529; the vcf and vca on a sparse
  nodal Newton, the same results (`minimoogsolvercheck`, 38 cases within 1e-6), driven hard 271 to
  98 % of a core, a held note about 53 %; measured panel and hardware view, MIDI and wheels, sleep,
  versioned state, the PHONES -> EXT IN cable. Installed 2026-10-23, auval passes.

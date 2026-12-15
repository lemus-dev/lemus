# Alesis 3630: what we know is wrong, and the plan

What the model gets wrong or hasn't checked, as the circuit checks (`docs/circuit.md`,
`tools/spice/suite.py`, `tools/service/check.py`) and the comparisons with real units found it, and
what is planned. "Real" is a recording of a real unit; there is no unit to measure.

## Known inaccuracies

### Sound

- **Kick through channel A, PEAK (AudioPilz, "Bad Gear").** The first hit's gain reduction over
  0-110 ms, real against model: 10.5 / 9.5 / 9.1 / 8.5 / 7.9 / 5.6 / 4.3 / 3.1 / 2.0 / 1.3 / 1.1 /
  0.5 dB against 10.3 / 10.4 / 10.0 / 9.5 / 8.5 / 6.1 / 4.5 / 3.6 / 2.7 / 1.8 / 1.4 / 0.6 dB (every
  10 ms; the knobs as read off the video, the input level the one unknown, set by this hit's
  depth). Later hits: the model holds 1-2 dB more and releases slower (hits at 4.04 and 6.54 s:
  8.3 against 6.3 dB, 6.6 against 3.9 dB). Measured below 200 Hz, where the kick is nearly all
  there is in the mix, so the other tracks' low end is in the "real" numbers. RMS mode doesn't
  fit at all (10 dB still at 110 ms), so the unit was in PEAK, as "brutal short attack" says.
  A/B 481 holds the kick below 200 Hz: the unit's pass and ours on the bypassed pass. What would
  settle the later hits: the kick track on its own, or a pair where the whole signal goes through
  the unit (waits on data).
- **OUTPUT range.** The model gives -24.2 to +24.2 dB, the manual "-20 to +20 dB" (section 1.10,
  nominal). R81 3.3k from R123's wiper into the EC+ node, against R80 620 and R79 33, gives +-24 dB
  at the rails; the printed scale's +-20 marks at the ends of the knob's travel are where the
  manual's figure comes from. Kept to the circuit.
- **Gate threshold range.** The gate opens at -7.8 dBu at the THRESHOLD knob's clockwise end, the
  manual "continuously open to -10 dBu". That is the schematic's value with every part at its
  value: the gate THRESHOLD deck (`suite.py`) matches the model at all 21 settings, the clockwise
  end included. Kept to the circuit; the manual's figure reads as nominal.

### Checked, nothing to change

- **Attack and release against the manual (1.10).** A 1 kHz step from -30 to +10 dBu, THRESHOLD
  at -10, RATIO clockwise, hard knee; the time to 63 and 95 % of the reduction, and back:
  PEAK attack 3 / 43 ms counter-clockwise (two thirds of a step land at once through U8
  (10,11,13); the last third comes through R77/C37), 72 / 170 ms clockwise (the manual: 0.1-200
  ms); PEAK release 38 / 86 ms counter-clockwise, 977 / 2880 ms clockwise (50 ms-3 s). RMS:
  attack 30 / 96 ms, release 109 / 175 ms on this step whatever the knobs, since S4 takes C40 out
  of the path (the manual: "program dependent"; the envelope decks agree).
- **The 2252's high-frequency error at low levels.** The data sheet's 1 dB of added error sits at
  30 kHz for 1 uA of input and 4 kHz for 100 nA. At the lowest threshold (-40 dBu: 0.78 uA through
  R8) it is near 24 kHz, so nothing that compresses changes; not modelled.
- **Noise against gain.** -96.7 dBu with OUTPUT counter-clockwise, -95.2 at its centre, -76.1
  clockwise (+24 dB), the 2150A's noise rising with its gain as its data sheet gives.

### Behaviour and features

- **SIDE CHAIN.** Each rear jack takes a click: a plug in or out. With a plug in, the channel's
  detector and gate hear the plugin's side-chain input (A its left, B its right, a mono one both);
  without, the jack is normalled to the input buffer, as before. The plug is a click and not the
  host's routing because a host may turn the side-chain bus on with nothing in it (lemus-render
  turns every bus on): a normalled jack would then hear silence and never compress. A plug with
  nothing routed hears silence, as on the unit. The return skips the -10dBV setting's 11.6 dB of
  input gain, as on the unit (the jack is after U2). The send (the ring) has no output: the host's
  own send does that.
- **Meters against the service manual (QC 4.20 and 4.30), out of tolerance.** Four readings miss
  with every part at its value; `check.py` prints them as KNOWN. They don't change the sound; kept
  as known, not a release blocker (decided 2026-12-03).
  - **QC 4.30: all GR LEDs.** With THRESHOLD counter-clockwise, RATIO clockwise and 0.3 V in, the
    manual expects all twelve GR LEDs on (-30 lights at about 32.7 dB of reduction); the model
    reaches 30.3 dB (11 LEDs) in PEAK, 28.9 dB in RMS, and the same linked. D8's knee puts the
    limiting plateau about 3.7 dB above the -40 dBu onset. The 2252's Iin0 at the data sheet's
    limit (k = 3.5) gives +1.6 dB, not enough. Topology and values checked against the parts
    list. Settled by a real unit's static curve at THRESHOLD counter-clockwise (waits on data).
  - **QC 4.20: GREEN at 0.3 and 0.1 V.** With OUTPUT turned until all the YELLOW LEDs light, 0.3 V
    should light five GREEN and 0.1 V three; the model needs 1.28 and 0.29 dB more. The I/O
    ladder's 1 % parts allow 0.4 dB; the 0.3 V miss is past it. Depends on the 2150A's gain at
    the OUTPUT setting, which the step leaves to the technician.
- **Power:** the unregulated supply's rise and fall at POWER are estimates (`kUnregOn`,
  `kUnregTau`, `kUnregDropPerS`, `kDropout`) [EST].

### UX

- **Panel tones from one photo.** RULES.md wants each tone from two or more photos; the only
  straight-on photo is Alesis's press shot (the review copy is the same shot). The videos' frames
  are exposed for the lit LEDs (the face reads 13-31 against the press photo's 47-62), so they
  can't serve. Waits on a second straight-on photo.
- **POWER's tooltip** is worded as most machines word it ("POWER: on. Click to switch off"); the
  LA-2A and BBE 362 say "POWER on (click: off)". One wording would be a shared helper in
  `host/PanelFrame.h`, a change for every machine.
- **No LEVEL pill.** The level is the standard's (0 dBFS = +22 dBu, 0 VU = -18 dBFS); THRESHOLD
  reaches -40 dBu (-62 dBFS), so a DAW's level needs no extra gain.

### Reference data

| Unit | Where | What it has | Known settings |
|---|---|---|---|
| AudioPilz, "Bad Gear - Alesis 3630" (YouTube Nsc2wNlvZMw) | `private/a3630/reference/yt-Nsc2wNlvZMw.wav`, video in `reference/video/` | drum loop bypassed (104 s) and through the unit (120 s); only kick (A) and snare (B) through it; acoustic guitar and vocal; French house; side-chained loop | channel A on the kick: THRESHOLD about -13, RATIO about 5:1, ATTACK and RELEASE counter-clockwise, OUTPUT about +11, read off the video; switches unread |
| Zed Marty, "Drums, Guitars, Vocals & Full Mix" (MWBO-C5mfnk) | `reference/yt-MWBO-C5mfnk.wav`, video | the panel close up while the knobs turn | readable frame by frame |
| Marc Renton, "My Two Cents" (10jO6py7pSA) | `reference/yt-10jO6py7pSA.wav` | house track, 808 bass, pad, tweaked | not checked |
| AudioPilz, "Modded Alesis 3630" (LdygQzn2wbA) | `reference/yt-LdygQzn2wbA.wav` | a stock and a modded unit, same settings | not checked |
| CHAY sounds, "Direct Audio" (iFgzNTKmOYA) | `reference/yt-iFgzNTKmOYA.wav` | side-chained loop | not checked |
| ham radio hack, "testing" (jlwT7n0Noso) | `reference/yt-jlwT7n0Noso.wav`, video | a unit on the bench | not checked |

## Budget

- **CPU:** `a3630bench`'s heaviest workload under 2.8 % of a core at 48 kHz on an M5 Max. Last
  measured: 2.5 % (sine-0vu-4to1, bass-gate, threshold-sweep; 2026-12-03); all six workloads
  2.4-2.5 %.
- **Check set baseline:** 2026-12-03, golden renders `build/a3630-golden-1`; service checks all
  pass but 4 KNOWN; SPICE suite: every case matches ngspice; corners 4640 runs, 0 with a problem;
  paced deadline at 128 and 1024 samples: no block over.

## Plan, in order

Planned, not started: INPUT on the bar (decided 2026-12-15), the RAT's: a gain in front of the unit,
-12 to +24 dB, default 0 (bit-exact at 0), the output not made up for it, as te-comp-2a,
ap-exciter-104 and bb-exciter-362 have it. In a studio the send level into the unit is set and is part
of its sound (where it sits against the threshold, the VCA's headroom and the hiss); a DAW track comes
in at whatever level it has. The rear's -10dBV/+4dBu switch stays.

Nothing the data allows. Waits on data:
- A pair where the whole signal goes through the unit with the knobs readable. None in the free
  recordings (2026-12-03): Bad Gear's drums put only the kick and snare through it, its French
  house loop is side-chained or parallel, Zed Marty's and Marc Renton's videos turn the knobs as
  the loop plays (Zed Marty's 8 s passes correlate 0.4-0.8, so no two are the same audio).
- The later kick hits' 1-2 dB more reduction: the kick track on its own.
- QC 4.30's all-GR-LEDs reading: a real unit's static curve at THRESHOLD fully counter-clockwise.
- Hiss: -95.2 dBu unweighted (S/N about 101 dB re +4 dBu, the manual > 100 dB(A)); a recording of
  a unit idling.

## Tried and dropped

## Declined

## Done

- 2026-12-15, ux: **no maker's or model names drawn.** 3630 COMPRESSOR on the front is no longer
  lettered by the panel but left for the user's artwork (`name`), as the logos are. The places'
  boxes are the ink the panel drew.
- 2026-12-13, ship gate: no open bugs. `common_gotchas.md` walked: NaN and infinity from the host
  (input and side-chain) are now taken as silence before the oversamplers, where one would have
  silenced the unit until reset; plugintest feeds NaN, +inf and -inf mid-tone and gets the same
  output and LEDs as with that stretch silent. A fresh instance's first half second of silence is
  the output's settled DC offset and hiss (-89 dBFS peak, the same 3.5 s on), and a burst after a
  load is as loud as a later one. Typed readouts, the wake, the idle panel, `long` and the paced
  deadline (worst block 5.7 % of its deadline at 128 and 1024) hold. Bit-exact against golden-1.

- 2026-12-09, panel repaints (GitHub #9: panels repainted whole on every timer tick cost CPU, most
  on Linux): the view's 30 Hz timer repaints only an LED whose light moved, and the whole panel
  only when a control (the host's automation, POWER) or the side-chain bus changed. Checks in
  plugintest: at rest (powered, silence in) nothing is repainted; a 0 VU tone's first second 0.04
  panels, then none; a knob the host moves repaints the panel once. The panel draws the same
  pixels; the sound bit-exact against golden-1.

- 2026-12-03, side chain (decided 2026-12-03: a side-chain bus): the plugin's side-chain input
  feeds the rear SIDE CHAIN jacks where a click has put a plug in. The shell gives an effect its
  `MachineInfo::sideChain` bus as it did instruments (host/, 92c58e1). Checks in plugintest: no plug
  hears nothing of it; a plug in A ducks A by 19.8 dB under a 0 VU key 26 dB over the threshold and
  B by 0.1 (R205's coupling); a mono key feeds both; linked, A's key ducks both; mono in and out
  with a stereo key; a plug with silence lets 0 VU through uncompressed; a plugged key keeps it
  awake. Bit-exact against golden-1 without a plug; 2.5 % of a core; no block over,
  paced, at 128 or 1024.

- 2026-12-03, ux round 1: the list walked against the shipped effects (LA-2A, RAT, BBE 362).
  Readouts now show two decimals (THRESHOLD, OUTPUT and the gate's THRESHOLD showed one, the times
  0-2) and still type back; the key list in the column form the others use, with POWER; docs/panel.md
  written (how the panel and rear were measured, what works). Bit-exact (no sound change). Holds:
  the bar and key list from PanelFrame.h, drag / Shift / double-click / wheel with the name and
  value tooltip, Space left to the host, warm load, POWER through the supply, the session round
  trip, no reset button, the artwork place, the measured art.

- 2026-12-03, cpu round 1: the diode solves (D8's node A and D5's feed into EC+, a Lambert W by
  Halley steps, a log each) stop once a step returns its own input, and their constant logs are
  worked out when the controls change: bit-exact against golden-1, 378 -> 357 M instructions per
  second of audio on the heaviest workload (2.4 % of an M5 Max core either way).
  The paced deadline test's 1024-sample blocks average 6.8-12 % against 3.1-3.4 % at 128 from run
  to run, but unpaced both cost the same (3.0 and 2.9 %): it is how macOS clocks a real-time thread
  that sleeps 21 ms between blocks, not the machine. No block over, paced, at 128 or 1024. Left,
  not bit-exact: a closed-form Lambert W in place of the Halley steps (the logs are a third of the
  time), worth a few tenths of a percent of a core.

- 2026-12-03, accuracy round 1: the recordings (six videos, audio and the three with the panel
  in view); the Bad Gear kick per hit and A/B 481; attack, release, the gate's range, the 2252's
  high-frequency error and noise against gain checked (above). No model change: what is left
  waits on data.

- 2026-12-03, phases 1-5: the circuit model, the panel and rear from measured photos, every
  control-path stage against ngspice, the service manual's checks (7ce5f28); first comparison
  above.

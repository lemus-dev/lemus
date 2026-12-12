# Rules

What every Lemus plugin does the same, and the traps earlier machines fell into. One line each:
what to do, and the plugin that taught it. The story behind a rule is in that machine's
`docs/improvements.md`. Read this before building or changing a plugin. Rules are added only when
the project decides one; a fix's lesson goes in that machine's `docs/improvements.md`.

## Consistency

### The panel

- The editor is the hardware panel only, with the bar under it: no second view (ro-mono-303,
  pr-dist-r).
- The bar, keys, key list, tooltips and status wording come from `host/PanelFrame.h`, never a
  machine's own copy; the README's "Machine panels" describes them (the 303, 808 and 909 drifted).
- No button for what the unit can't do: no memory clear, factory trim or pattern reload. The way
  back is the State pop-up's Reset (the 303, 808, 909).
- Space is the run key in the standalone app only; in a DAW it is the DAW's transport (ro-mono-303).
- Panel art is sized and placed from measured photos, with the scale written in `panel.json`, never
  by eye (ob-poly-xp's rear labels).
- Colours and legends are measured too: each face's tone from two or more photos and drawn by face
  (a sloped face catches the light whole: a plate coloured alone looks pasted on), legends at their
  measured cap height and printed width (al-drums-16).
- Rear views are straight on: no perspective or shadows; textures are allowed (em-drums-d).
- A REAR or SERVICE view only where something on it works (a jack to plug, a switch, a trimmer to
  turn), never as a picture (pr-dist-r's rear, taken out).
- A character LCD draws from the controller's character ROM, always a required ROM, with no
  stand-in font (al-fx-quadgt, ko-digital-1).
- What the unit prints is drawn as printed or left out: never our own wording in its place (the
  HR-16:B's instruction card under its lid: left closed, al-drums-16).

### Readouts

- Knob readouts show the printed scale to two decimals, centre-zero ones with their sign; units
  (%, Hz, BPM, dB, ms) and named positions keep theirs (a tenth was too coarse to tune ko-mono-20's
  VCO 2 PITCH by).
- Typed text is read on the scale the readout shows: a parameter whose text isn't its raw value
  needs a `withValueFromStringFunction` inverting it, and a test that every readout types back (a
  typed 5 sent knobs to their top on the SP-12, Drumulator, Bass Station Rack, SH-101, 808, 606).

### Behaviour

- Faithful over convenient: model what the unit does and say what it costs (ro-drums-909).
- Hiss and drift are always on, with no switch (al-fx-quadgt, mo-mono-mmd).
- A plugin or session load is a warm unit; only the modelled POWER switch boots, with the keys the
  panel holds down from reset for the unit's power-up combinations (ro-drums-909; al-fx-quad2's
  self-test and reinitialization were unreachable).
- POWER doesn't share the load's warm path: a load that runs the boot ahead makes POWER come back
  at once. Time a power cycle against the unit's own boot (ob-poly-1000, em-digital-p1).
- A session reopens as it was saved, the whole board with the CPU's own RAM (the 303's pattern, the
  808's rhythm, the 101's arpeggio).
- Sleep once settled: exact zeros, instant wake, a measured tail; hiss runs on (ro-mono-303,
  pr-dist-r).
- Default to the measured unit unless it is past the factory's spec; then the printed part, with a
  PARTS row in SERVICE reaching the measured unit, never a bar control (808 BD DECAY, 909 BD PITCH).
  Users read "the measured unit".
- At the default knobs a DAW's level comes out about level: measure in against out on the factory
  programs (al-fx-quad's unity INPUT left them 7-17 dB under, reported as no sound).
- The level standard (from 2026-12-01, for new machines; a released one keeps its level until it
  is changed on purpose with a `kModelVersion` bump): 0 VU = -18 dBFS (EBU R68). An instrument: a
  four-note chord of its default sound (C4 E4 G4 C5, velocity 100) at about -18 dBFS RMS over the
  chord's first second, peaks around -6 dBFS; a drum machine: its default kit's loudest voice by
  peak at its default level, peaks around -6 dBFS (on the SP-12 the loudest by peak and by RMS
  differ). A monophonic instrument: one note of its default sound (C4, velocity 100) at about -18
  dBFS RMS over its first second. The unit's own levels between its patches, voices and controls
  are kept, and its other outputs (channel jacks, a metronome out) keep their level against the
  main output, even where one hit there goes over 0 dBFS (the SP-12's jacks are 13 dB hotter than
  its mix). An effect: unity at the default knobs, a nominal input at -18 dBFS. Denser playing may
  go over 0 dBFS (floating point: nothing clips before the DAW's master).
- Defaults decide what users meet first: sync on by default made the 303 play whenever the host did.
- A firmware sequencer under host sync reports its step lag as latency and holds host MIDI back to
  match (the 303, 808, 909, 101).
- One thread: render on the host's audio thread, no worker of the plugin's own; background threads
  for boot or loading are fine (ko-mono-20 missed deadlines in Logic at a 1024 buffer; the DAW
  already spreads tracks over the cores).

## Traps

### Real time

- The worst block is the budget, measured paced: `tests/deadline.cpp` (`lemusdeadline_instrument`
  or `_fx` ID `--paced`, at 128 and 1024; no block may miss): a note's, a chord's or a knob's
  block, not the average, and each knob held at its ends (ko-mono-20's LPF at full CUTOFF and PEAK
  costs two cores for as long as it stays; a sweep only grazed it). A real-time thread that never
  waits (a free-running loop, an unpaced warm-up) is demoted by the system and measures 2-3x slow
  for a while after (tests/deadline.cpp first blamed Apple Silicon's clocking for it).
- Find a worst block's cause in instructions per block, by part (ro-drums-909's TR909_BLOCKLOG,
  ob-poly-xp's `blocks`): its spikes were trigger edges and dense passages, not the knobs blamed.
- Judge a worst-block change over hundreds of keys: a change of path changes which keys take the
  slow route, and one pass's worst block swings 10 % by itself (mo-mono-mmd).
- Compare CPU rounds in instructions per second of audio (the bench's Mins/s), not wall time, which
  other sessions' load moves by 10 % or more (mo-mono-mmd), and in cycles beside them: work that
  waits on itself shows in cycles only (ko-mono-20's batched solves: -11 % cycles, -4 % Mins/s), and a
  change that trades instructions for a shorter chain moves Mins/s the wrong way: time the two
  builds in turn (te-comp-2a's column solve: +8 % Mins/s, -5 % time).
- A worker of a machine's own sits outside the host's audio workgroup: the shell doesn't pass it
  on, VST3 and CLAP have none, Windows has no equivalent (ko-mono-20, forum t/81).
- No allocation, string work or lookups by name on the audio thread for a control change, a note,
  a MIDI byte or falling asleep (the MS-20 lowered every control's name on each knob move, 34-62 %
  of its cost; te-comp-2a allocated 128 KB going to sleep; ob-poly-xp's MIDI deque every 4 KB). A
  part a control moves is set in the parsed netlist, never parsed again (ro-drums-909's BD PITCH,
  8.9 M instructions a move).
- Caches a control's move throws away (step systems, factorisations) are built again once it stops,
  a few per block, not in the next note's or edge's block (ro-drums-909's trigger edges).
- One-off work goes off the audio thread before it is needed: a POWER switch's operating points
  are solved while the unit is off (mo-mono-mmd's were 146 M instructions, 11 blocks), and a
  recompiler is warmed at the first boot on a board thrown away, its code kept across the reset to
  the exact power-on state (ac-digital-vc compiled 3-9 ms on a knob's first move).
- `LemusProcessor` calls the machine's `processBlock` under its own lock: a machine that rebuilds
  DSP state from the message thread locks or checks suspend in its own `processBlock` (ro-drums-909;
  only a paced threaded test or ASan shows it).
- A host's bypass skips the machine, so a note-off sent meanwhile never arrives: track which notes
  are held, never count note-ons against note-offs (ko-mono-20 kept notes sounding).
- Input from the host can be NaN or infinite: take it as silence before it reaches any state, and
  test it at the converter or meter, where a reverb's tail can't hide a dead input (a NaN in a filter
  state silenced al-fx-quad and al-fx-quad2 until reset).
- Logic and GarageBand send about 420 bytes of tuning SysEx at every Play: drop SysEx not for the
  machine before a UART-fed firmware (the 909's start came 128 ms late).
- A firmware that boots on its own thread is waited for in `processBlock` when `isNonRealtime()`,
  or an offline render starts silent (al-fx-quad2 in lemus-render); it prepares at the newest rate,
  again if `prepareToPlay` changed it meanwhile, and the latency reported meanwhile is that rate's
  (al-fx-quad, al-fx-quadgt, al-fx-quad2).

### The shell

- A machine whose own sequencer or arpeggiator plays with no notes coming in reports an endless
  tail (`getTailLengthSeconds()` infinity, JUCE's kInfiniteTail): Bitwig's default suspend ("Trust
  plugin") and Cubase stop calling a plugin once its tail has passed with no notes in, except on the
  selected track, and the sequencer stops for good (ro-mono-303, a user in Bitwig; ro-drums-606).
- Hosts only ever see `host/LemusProcessor`, the shell wrapping every machine: a change made only in
  a machine's own processor (its own `processBlockBypassed`, say) never reaches a DAW, so test host
  behaviour through the shell (the Linux port; an unnamed program failed the VST3 validator, so the
  shell names it "Default"; mo-mono-mmd's own bypass override never ran).
- Lemus AB and lemus-render ask for stereo on every output bus, and a plugin that accepts gets its
  aux buses switched on: where plugging a jack takes its channel out of the mix, accept only mono or
  disabled there, or the main output goes silent (em-drums-12).
- A processor writes every channel of the buffer each block, zeroing the ones it has nothing for:
  a host can hand over channels of output buses that are off, and left alone they carry whatever
  was in memory (1e35 in lemus-render's aux channels, ro-drums-707).

### Circuits and solvers

- Raising a machine's level can break checks that bound peaks by full scale: they assumed 0 dBFS
  sat at the output's rails. Bound blow-up checks (corners) by the rails in volts instead
  (ob-poly-1000).
- An unconverged solve is silent in every check that compares: count convergence and check the
  corners nobody recorded with `<id>corners` (ro-mono-101's VCF self-oscillation came out as white
  noise, golden renders included).
- Short renders miss slow instabilities: put stability workloads in fits and plugin tests.
- Sleep keeps whatever still moves under the threshold and advances it by the time asleep, and a
  test checks that state itself (se-mono-p1 reset its filter envelope mid-release).
- A reset (power-on, session load, sleep) lands on the DC operating point with the inputs' averages
  in it, or the first note thumps through the coupling capacitors (se-mono-p1's C143, 0.28 of full
  scale); the averages from the controls as they are at the wake, not as they were at the sleep
  (ro-poly-j8's HPF, 5.5 dB loud chord onsets).
- A circuit its own noise starts stays silent forever in a noiseless model at exact zero: give it
  the start the noise would (em-drums-d's jumpered SSM2044).
- Power-on drives parts through voltages playing never reaches: make device models continuous
  there and put power-on in `<id>corners` (te-comp-2a's pentode at 0 V screen).
- A faster rewrite is bit-exact only if it copies clang's arithmetic: arm64 vectorises a dot
  product eight rounded products at a time and fuses `a*b + c*d`, so a split sum or a fixed-size
  loop moves the last bit (ko-mono-20's batched solves, te-comp-2a's LU, ob-poly-xp's `tanh` skip).
  Check against the corners' `--wav` renders too: a self-oscillation on an edge shows it first.
- Before fixing a step-size hold, log its trials as failed or converged-but-disagreeing; before
  keeping a Newton predictor, count factorisations per step as well as iterations: a start that
  lands on a diode's bend costs more (ko-mono-20's LPF top: 97 % of trials converged, 90 % of those
  disagreed, and every predictor cost 6-10 % more).
- A switch that fails at a step near its circuit's fastest time constant can converge at a finer
  one: let the smallest step split on before the sample fails, and hold linear mode off for a few ms
  after it switches (mo-mono-mmd's flip-flops: a 64th is cob's 0.3 µs; 256ths converge in 4-11
  iterations, and the damped retry's 32 quarter steps go).
- Size a Newton island's dense port algebra against the sparse solve it replaces before porting it:
  it paid on ro-drums-909's 12-24-port flips and cost 2-3 times more on mo-mono-mmd's 50-port
  contours.
- Check a self-oscillation against a render at a finer step: at a coarse step its period locks to a
  whole number of steps, and each jump between locks is heard as a glitch (ko-mono-20's LPF at
  CUTOFF 10 locked at 8, 7 and 6 steps a period at 8x from PEAK 9.25, 0.5-5.7 dB under).
- Where the step size sets the error, a Newton tolerance far under it buys nothing: measure the two
  apart and loosen Newton in that region only (ko-mono-20's LPF at 16x near its top: 10 uV to 3 mV
  moved the level under 0.05 dB and took 19 % of the instructions). Check the bands under the note
  too: the error Newton leaves builds up in the capacitors as low-frequency content (ko-mono-20's
  8x zone: 0.3 mV put it 25 dB under the note, 0.1 mV 50 dB).
- While a circuit rings or self-oscillates steadily, start Newton from a period ago (the ports'
  period from their crossings, moved by the last step's change), kept only while it guesses better
  than the straight line; and after a chord step fails, factor afresh for a while (ko-mono-20's
  KORG35s at their tops: 25-31 % fewer instructions with generated straight-line LU code).
- Before simplifying a circuit for speed, freeze its devices group by group at a fine step against
  the full one: what keeps the sound may leave most of the cost (ko-mono-20's KORG35: exact with its
  buffer, CV summer and gain stage's output clipper linear, +4 dB with its cutoff transistors; the
  9 live ports cost as much as the 18).
- A block stepped faster than the rate it hands its outputs on at low-passes them over its steps
  first, never a bare sample of the steps: what it makes above the band folds back (ko-mono-20's HPF
  oscillating at 51 kHz: the fourth harmonic folded to a 12 kHz whistle 25 dB over the note, in the
  64x reference solve too). Render a suspect patch at 4x the output rate to see what is really there.
- Before judging a solver change against a pitch bar in ppm, see what nudging Newton's own tolerance
  does to it: a change of path moves the measure (ro-drums-909's VCOs moved 10.9 ppm for 1 %).
- Cut a circuit into `.part` partitions only at a resistor whose far node something holds (a
  capacitor, an op-amp's output): a node only a divider holds (a gate's output between hits) or one
  inside a feedback loop (a Sallen-Key's) a sample late moved ro-drums-606's voices 0.25-6 dB; a
  filtered supply goes with the transistor that draws on it, and the cuts' DC is solved until they agree.
- A partition whose device a free-running source keeps swinging (a swing VCA's base on the metal
  band) doesn't sleep on its own: woken from its stale state it jolts the next attack (ro-drums-606's
  cymbal, 26 dB off).

### Firmware and sync

- Driving firmware as its MIDI clock master, send what a careful DAW sends: clocks after Stop until
  it has stopped, and Continue only once Song Position has had time to locate (ro-drums-909 missed
  half of all mid-song starts).
- Hand a firmware's serial port its next MIDI byte only once it has read the last: a DAW sends a
  step's notes back to back, and a receive interrupt queued behind others can take longer than a
  byte's 320 us (ro-drums-909 lost about one note in 1,200, forum t/94).
- Check a borrowed CPU core against the datasheet where timing matters (MAME's Z80 CTC latches an
  interrupt Zilog's parts don't; em-drums-d's MIDI needed Zilog's).
- Where a CPU's cycles don't divide evenly into the audio frame, a note lands a frame early or late
  and at another fraction of the host's sample: check sleep and repeats bit for bit at the core's
  own rate, by level envelope at the host's (al-drums-16).
- Prefer MAME's ROM set over other dumps of the same chip (the HR-16's other U16 dump had 13 bad
  bytes at 64 KB bank boundaries).
- An HD44780 in 2-line mode counts its address 27h → 40h and 67h → 00h (and back): an OS that
  writes both lines in one run of 80 leaves line 2 stale otherwise (ko-digital-1, ev-fx-3000).

### Measuring and references

- Averages and the features you chose to measure miss a narrow band in a few notes: scan every A/B
  scene frame by frame and band by band against the recording and the shipped version
  (`tools/host/abscan.py`) before a sound change goes to listening (ro-mono-303's 10-15 kHz
  whistle, heard in A/B before any check showed it).
- Align against captures in a narrow window (±12 samples): a wide cross-correlation locks onto the
  wrong period of a steady wave.
- Transcribed notes split held notes where the level dips and drop notes already sounding: tie a
  pitch's touching pieces and play held notes from their start; a free-running LFO's phase is the
  unit's state (ob-poly-1000, patch 235).
- A time read where a level crosses a threshold between samples snaps to a whole step: interpolate
  the crossing (te-comp-2a's release read 0 ms).
- A recording's floor between hits is usually its recording chain's: before fitting hiss to it, look
  at its quietest stretches' spectrum (flat to 20 kHz is an interface's; em-drums-d's floor sat
  24 dB over the unit's data-sheet hiss, relative to the same snare).
- A mono recording of a stereo unit is one of its outputs: find which (the manual's mono hookup)
  before comparing levels or spectra (al-fx-quad2's reference is its right output).
- Fit a sample player's rate from real hits against the ROM's own samples, not from its clock
  divided by voices and cycles, and check each hit's polarity (the HR-16's frame is 6 MHz / 127, not
  / 128, and its output is inverted on every unit measured).
- A machine with per-instance random seeds (hiss, drift) gives its tools a fixed-seed switch, so
  golden renders stay bit-exact, and lemus-render renders compared against each other set it too
  (mo-mono-mmd's `MOOG_SEED=0`, ko-mono-20's `MS20_SEED=0`).
- Fitting oscillators to a line spectrum, keep a fundamental only if it is there itself with every
  odd harmonic: a third of the true pitch explains the same peaks (ro-drums-606 read three of its
  six metal oscillators 3x low, and two later fits compensated them).
- After a model change that moves pitch or timbre, recheck the A/B scenes tuned before it: an old
  scene's tuning hides the change as a mismatch (mo-mono-mmd).
- Render an A/B's "ours now" clips at the rate Lemus AB plays the live plugin at (the output
  device's): a step-size switch lands at another moment at another rate (ko-mono-20's LPF hold came
  0.2 s earlier at 44.1 kHz than in a 48 kHz clip, and was heard as the change under test).
- Write a guide's behaviour from what the plugin does in a test, not from the manual's wording (the
  909's guide said START ran the pattern under MIDI sync).
- Compare two builds' renders warmed up for the same time: a board warmed until its voices sleep
  meets its free-running oscillators at another phase when they sleep at another time, a difference
  that isn't one (ro-drums-606's partitions looked 33 dB off).
- Measure a printed or painted line on a photo as a line (its pixels' axis), not along rays from a
  fitted centre: a centre a millimetre off catches part of it (pr-dist-r's knob pointers read
  4.1 mm long; they are 6.9).

### Drawing

- Draw dot-matrix LCDs in whole screen pixels: an image at the screen's resolution put down 1:1,
  with a clear margin (the renderer softens an image's outer pixels off the pixel grid), touching
  dots rounded from each character's corner. Look at 100, 125, 150 and 200 % (float rectangles
  blurred in seven machines: both QuadraVerbs, QuadraVerb 2, M1, SP-12, HR-16, Virus).
- JUCE: `setSize` last in the editor's constructor.
- In a view's methods, a panel constant named like one of the view's own (`kWidth`) is the view's:
  name the panel's namespace (pr-dist-r's front shadow ran 630 mm wide, past the cheek).

### Build, platforms and tools

- The development hosts link every machine into one binary: namespace every class and helper, and
  give `juce_add_binary_data` the machine's own `HEADER_NAME` and `NAMESPACE` (pr-dist-r and
  te-comp-2a broke Lemus FX).
- `long` is 32 bits on Windows: sample counters, and anything shifted past bit 31, are `int64_t`
  (both QuadraVerbs and the M1 went silent for good after hours; em-drums-d's `1L << 40` constant
  wouldn't compile there, and its saved resampler phase changed size). Grep a machine for `long`
  before its first Windows build (al-drums-16 had the same resampler and constant).
- `vector_size(16)` members crash on clang-cl when placed 8 mod 16: add `aligned(8)` (pr-dist-r's
  first Windows build).
- Keep `LINKER:--as-needed` in the top CMakeLists.txt: JUCE links `-latomic`, which a bare Debian or
  Fedora lacks (the Linux port).
- Include what you use: Apple's headers pull in `<cstddef>`, `<cstdint>`, `<string>` and
  `<algorithm>` that Linux's don't, so `size_t` and friends break only there (ko-mono-20's vco.h,
  em-drums-d's analog.h, GitHub #9 and #10).
- `linux` is a predefined macro in gnu++ modes: name nothing `linux` (the Plugin Manager).
- JUCE's file copy drops the execute bit: set it again on a copied app and on `.so` files (the
  Linux Plugin Manager).
- A build directory installs every plugin it builds over the user's own (`LEMUS_COPY_PLUGINS` is on
  by default): configure test and option builds with `-DLEMUS_COPY_PLUGINS=OFF` and install on
  purpose (ko-mono-20's 16x test build sat over the installed plugin before "ours now" rendered).
- Never copy over a plugin binary a host has loaded: install the machine's own bundles with
  `ditto`, then `killall -9 AudioComponentRegistrar` and `auval`.
- Swapping source files and building in the same second can leave stale objects: touch them.
- zsh doesn't split an unquoted variable: `env $v` with "A=1 B=2" sets A to "1 B=2"; use `${=v}`
  (mo-mono-mmd's combined options measured as the first alone).
- `lemustest_<id>` tests the plugin's shell; the machine's own `tests/host.cpp` runs only in
  `lemustest_instrument` or `lemustest_fx`, so a round runs both (em-drums-d's hiss broke a
  bit-for-bit check that only the instrument host ran).
- Python from `.venv`; process pools, not thread pools, from a script with a `__main__` guard.
- `git commit -m ... -- <paths>`, never a plain `git commit`: it takes other sessions' staged work
  (te-comp-2a's Lemus AB fix took another machine's deletion).

# Test DAW

An internal test host for Lemus plugins: pick a machine, play it on the computer keyboard (as in
Onyx), use its panel as in any DAW, and a rebuilt plugin reloads by itself. Native macOS (Swift +
AppKit, an Objective-C audio core on AudioToolbox), not JUCE; Tokyo Night. It replaces Simple DAW
(`tools/simpledaw`), whose engine and reload it took over, without the sequencer.

    ./build.sh            # builds build/Test DAW.app
    ./build.sh --open     # builds and (re)starts it

## Using it

- **Machines**: the list down the left holds every Lemus machine installed (maker `Lmus`, not the
  all-machines shells), by machine name from each plugin's description, the most recently built
  first (with the time it was built today, else the day). Click one to load it; with the list clicked, ↑ ↓ step through them; ⌘↑ ⌘↓ do the same
  from anywhere. Each keeps its own state. Plugin → Machine List (⌘L) hides the list.
- **Any AU**: click the plugin's tab (top left, with ▾) for every AU in
  `~/Library/Audio/Plug-Ins/Components` and `/Library/Audio/Plug-Ins/Components`, None, Reload Now
  and Open Plugin File… (a `.component` from anywhere). Plugin → Load has the same list.
- **The computer keyboard** plays the plugin as a tracker does (Onyx's keys), whatever has the
  focus, the plugin's panel too: Z S X D C V G B H N J M , L . ; / from C of the octave shown, Q 2
  W 3 E R 5 T 6 Y 7 U I 9 O 0 P an octave up. The keys go by place, so any layout plays the same
  shape; the keys on screen show the letters your layout prints. Shift plays velocity 127. `[` `]`
  or ⌥↓ ⌥↑ change the octave (or Octave − +, or scroll on it). Other keys (Esc, a panel's own)
  go to the panel as usual; only a text field takes the note keys.
- **The keys on screen**: click or drag along them to play. Held notes light up, from the
  computer keyboard, the mouse and MIDI input. The note under the mouse (or the highest held)
  shows under Velocity, with the drum's name on a drum machine.
- **Velocity**: − + (or scroll, or the menu) for the computer keyboard and the keys on screen. A
  drum machine plays at its own sequencer's normal and accent velocities instead (909: 50 / 80,
  808: 90 / 127; `Sources/DrumMaps.swift`); Shift is the accent.
- **Effects**: "+ FX" in the top bar adds an effect after the plugin (up to 8, in order). Each has
  a tab: click it to show its panel, the dot bypasses it, × removes it. An effect loaded on its
  own (from the list) gets a small built-in saw playing the notes into it.
- **Hot reload**: when the loaded plugin's binary changes (a rebuild dittoed into Components),
  Test DAW loads the new build within about a second and keeps the plugin's state. Effects reload
  the same way. ⌘R reloads by hand.
- **Transport**: ▶ (or Space) starts the host's transport for plugins that follow its tempo and
  position (the drum machines' HOST sync); BPM: type it or scroll on it.
- MIDI from every connected input goes to the plugin. The meter shows the level and the plugin's
  CPU (its render time against real time, average and peak). Keys → All Notes Off (⌘.).

## Files

All in `~/Library/Application Support/Test DAW/`:

- `session.json`: the plugin, the effects and the BPM, reopened on the next start.
- `states.plist`: each plugin's state (and each effect's, as `fx<i>:<name>`), saved every 20
  seconds, on switching and on quitting.
- `status.json`: what is open now (plugin, version, build time, reloads, effects, octave), for
  tools outside (Claude).

Each load copies the bundle to `~/Library/Caches/Test DAW/loads/` (cleared on the next start).

From a shell: `open -a "Test DAW" path/to/x.component` loads a plugin; `--background` doesn't
take focus; `--self-test` types Z into the loaded plugin with the sound muted, writes the peaks
to `self-test.json` and the output (float32, mono, at the device's rate) to `self-test.f32`, and
quits without touching the session or the states. `--mute` silences the output; `--key-log`
writes where each key went to `keys.log` (a key nothing took, macOS's error sound, is logged
there always).

## How the reload works

macOS can't unload a plugin's code, so each load copies the bundle to a new path, `dlopen`s the
copy, and registers its factory with `AudioComponentRegister` in this process only, under the
installed type/subtype/manufacturer (so saved states still match) and a version above the last
copy's. The new instance gets the old one's `ClassInfo` state, the audio thread swaps to it, and
the old one is disposed half a second later. Old copies stay mapped until quit (a few MB each).

One limit: an exported weak symbol (a function-local static in inline code built with default
visibility) is shared between copies by dyld, so such a static keeps the first copy's value.

# Korg M1 (ko-digital-1)

This is the Korg M1 music workstation from 1988, the keyboard with OS Rev 19 and the stock PCM. It
runs the M1's own operating system on an emulated NEC V50 (MAME's core), and we rebuilt the custom
chips around it from what that OS tells them to do - the tone generator (TG I and TG II), the two
VDF filter chips and the MDE effects chip. We're not affiliated with Korg.

## Status

We think it's really close. Single notes sit close to recordings of a real M1. The gaps we know about are under "Known differences" below, and
`docs/improvements.md` has the details.

- **The service manual** has no checks for the M1's digital parts, so there are none to pass. We
  built the DAC board's converter, sample-and-holds and filters from its schematic.
- **Against a real M1** we only have free recordings, since there's no unit here. On single notes
  from seven factory programs the harmonics sit within 0.3-2.6 dB of the real ones on five of them,
  3.7 dB on Nimbus (two voices with their own filters and vibrato) and 5.2 dB on Drop. Three drum
  hits are within 0.3-0.5 dB from 300 Hz to 12 kHz. How hard those keys were played isn't known, so
  each is compared at the velocity that fits best.
  Every one of those recordings has its effects on.
- **CPU.** We measure at 48 kHz on an M-series Mac (`korgm1bench`), on one thread. Sixteen voices
  take about 2.9 % of a core. With nothing playing the OS and the effects still run, at 1.6 %,
  until the plugin goes to sleep. Played block by block the way a DAW does, no block ran late, and
  the worst took 7.5 % of its own time at 128 samples and 12.2 % at 1024.

### Known differences

- **The VDF's filter** is worked out from the tables in the two chips' ROMs: one low-pass stage,
  run twice a sample in each chip. That it runs twice is inferred from the tables, and it fits the
  recordings. How fast the cutoff moves between the OS's updates is still our guess.
- **The output level** comes from Korg's demo songs, which we set to play just under the point
  where the converter clips, because there's no real M1 here to measure. It could be a few dB off.
- **Overdrive and Distortion** run the effects chip's own program, but how hard it drives them
  is one number we haven't traced to the hardware yet.
- **The effects' LFO** runs at the OS's speed and depth, but its exact shape is ours.

### Not emulated

- The card slots, MIDI THRU, PHONES and the pedal jacks. MIDI CC 64 works the damper.
- The keyboard's own scanning, so the 61 keys play into MIDI IN the way your DAW's notes do.
- The chips' word widths and rounding, because the tone generator and the effects chip run in
  floating point.
- The INT and CARD lamps, and without a card those two keys do nothing you'd see.
- Part tolerances, so every M1 here is the same unit.

## ROMs

We can't include the ROMs because Korg and Hitachi still own the copyright, so you'll need your
own dumps. The plugin finds each one by its SHA1 anywhere in the ROM folder, and MAME's korgm1 and
korgm1p1 sets work as they are.

| Name | Size | SHA1 | CRC32 | |
|---|---|---|---|---|
| `rev19-ic32-880319.bin` | 65536 | `2b96e054a08bf1091310d9367e35fbcf52003a80` | `4e33fc09` | OS Rev 19, low bytes (MAME korgm1) |
| `rev19-ic23-880219.bin` | 65536 | `8df016ae172904eb94bc782a054bd783878c6f75` | `397bce2d` | OS Rev 19, high bytes (MAME korgm1) |
| `ic36.bin` | 524288 | `964fd245e46b4adf63b9b03b0490117b6df5e272` | `5a3adc4c` | PCM (MAME korgm1p1) |
| `ic37.bin` | 524288 | `aa339c0972662d38773cdb533ceb0feb30b62eda` | `fe15f7ca` | PCM (MAME korgm1p1) |
| `ic38.bin` | 524288 | `d2ecd6e7a8fdf6b52fc083628b92233a13db8198` | `14554a91` | PCM (MAME korgm1p1) |
| `ic39.bin` | 524288 | `6cbbd8421f777f3d39644474daac2b15f9636810` | `ef8324c4` | PCM (MAME korgm1p1) |
| `ic40.bin` | 524288 | `aa5a99ac697d673cf758eae323cbaeca0bb6f243` | `77ac122b` | PCM (MAME korgm1p1) |
| `ic41.bin` | 524288 | `6952b5b8c2a72c3a515444f1d1841dc27fadd62a` | `e0dce6ad` | PCM (MAME korgm1p1) |
| `ic42.bin` | 524288 | `9bda08cf5bddb733f203ed2f6622f18d9635d575` | `bf404899` | PCM (MAME korgm1p1) |
| `ic43.bin` | 524288 | `bf87f16fa6af1a3076c19c12901b02cbefac3fce` | `77c39278` | PCM (MAME korgm1p1) |
| `ic30.bin` | 65536 | `4759e8918961f080f2607d8213a789c7a81228d0` | `8b23ba0f` | TG II's kernel and the VDF's tables (MAME korgm1p1, IC26 and IC20 hold the same) |
| `hd44780_a00.bin` | 4096 | `65cf075a988cdcbb316b9afdd0529b374a1a65ec` | `e459877c` | the LCD's character ROM (MAME's hd44780 device) |
| `M1preld.syx` | 49791 | `e806bfdd9f4e6e29101414ef74a15172a32fd06c` | `a0d79d18` | the factory programs, combinations, drum kits and songs, Korg's own dump for reloading an M1 (optional) |

With `M1preld.syx` a new unit starts as Korg reloads one, with its programs, combinations, drum kits
and songs. Without it, it starts with the plain programs the OS sets up itself.

## Artwork

The panel draws no brand marks of its own, so their places stay blank until you add your own
files, SVG or PNG, in `artwork/korgm1/` of the ROM folder (or anywhere in it as
`ko-digital-1-<place>`).

| Place | What |
|---|---|
| `maker` | the KORG logo on the front (31.8 x 11.1 mm) |
| `name` | the M1 logo (49.8 x 31.3 mm) |
| `badge` | the MUSIC WORKSTATION badge (79.9 x 12.9 mm) |
| `rear_name` | the M1 logo on the rear (105.3 x 54.8 mm) |
| `rear_maker` | the KORG logo on the rear (189.0 x 54.8 mm) |

## Use

The panel works like the M1's own. The keys, lamps, VALUE slider, joystick and LCD all go through
the OS, and the 61 keys and your DAW's MIDI go into MIDI IN on channel 1 (the OS's default). MIDI
OUT comes out as the plugin's MIDI output, and outputs 3 and 4 are two optional mono outputs.
The panel opens on a close-up of the controls, and WHOLE UNIT shows the whole M1 with the joystick
and all 61 keys. REAR turns it round so you can reach POWER and the LCD's CONTRAST. POWER boots the
M1 in real time, as the unit does, so the KORG boot screen stays up for about 2 s, with no sound,
before the Program screen comes up on program 00. Opening the plugin or a session doesn't boot it,
because the unit is already on.

A saved session keeps the whole unit, so the programs, combinations, songs and global settings
come back along with the page it was on. Only Korg's own SysEx reaches MIDI IN, so Korg's dumps
load (with EXCL set to ENA on GLOBAL's MIDI FILTERING page) and a DAW's tuning messages at Play
don't hold up the first notes.

SYNC, on the bar, is off by default. On HOST the M1 plays its song along with your DAW, from the same place and at the same tempo. It
switches the Clock Source on the GLOBAL page to EXT for you, and adds 55 ms of latency.

On PATTERN, MIDI notes 24 to 33 (C1 to A1) play songs 0 to 9. Each plays from its start for as long as you hold the note, at your DAW's
tempo whether the DAW plays or not (at the song's own tempo in the app). It's a hand on the panel: the M1 goes to the sequencer's first page, and a note picks
the song and starts it. The M1 puts the song's programs and effects in before it can play, so this adds 155 ms of latency, and a song that
follows another right away cuts off the last 150 ms of it. No note plays a sound by itself. Between notes the panel is yours.

On the computer keyboard, A W S E D F T G Y H U J K O L P ; ' play from C4 and Z and X move the
octave. The number keys are the M1's numeric keys, the up and down arrows are UP and DOWN, and
Page Up and Page Down are PAGE + and -. Press ? to see them all.

## Tools

- `korgm1plugintest [--patterns | --snapshot out.png [--rear | --whole] [--song N]]`: the processor headless (`--patterns`: the SYNC: PATTERN checks alone). It boots with
  the factory data, plays from MIDI, keeps a session, sleeps and wakes, and stays bounded under
  random MIDI.
- `korgm1bench ROMDIR time | golden DIR | check DIR`: each workload's cost, and the golden renders
  every CPU and UX change has to match bit for bit.
- `korgm1corners ROMDIR`: every factory program at the extremes (16-voice chords at velocity 127,
  the end keys, pitch bend, the joystick and VALUE at both ends, fast program changes), and every key
  of the drum programs held.
- `korgm1run`: the M1 headless from the command line, for renders and the OS's own state.
- `korgm1mdegain WORDS`: an effects program's gain from each bus to each output.
- `tools/compare/notes.py`: ours against the real recordings, note by note.
- `tools/mde`: the effects chip's instruction set, decoded from the OS's programs (`docs/mde.md`).

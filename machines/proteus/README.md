# E-mu Proteus/1 XR

This is the E-mu Proteus/1 XR, as machine `proteus` in Lemus and as its own plugin,
**em-digital-p1**. We're not affiliated with E-mu Systems.

The Proteus/1 XR (1989) is a 16-bit multi-timbral sound module: 32 voices playing 4 MB of Pop/Rock
wave ROM, 16 MIDI channels, and MAIN, SUB 1 and SUB 2 stereo outputs. Ours runs the XR's own v2.30
firmware on an emulated 68000 (Moira), with the MC68901 MFP, the LCD module and the panel wired as
on the board (`docs/research.md`). The sample player, LSI #1, is MAME's model of the chip, and we
modelled the six DACs and their output filters from the schematic (`docs/circuit.md`).

## ROMs

We can't include ROMs because E-mu still owns the copyright, so you'll need your own copy of
MAME's `proteusxr` set: the two program EPROMs, the eight wave ROMs and the LCD module's character
ROM. All eleven are needed. A MAME zip works as it is.

| File | Size | CRC32 | SHA1 | What |
|---|---|---|---|---|
| ip485_901101.ic37 | 64 KB | 3c1d85c6 | bcd668ac2c5ffbf43dc1c50a3bbd85a87b537845 | program, low bytes (v2.30), MAME's `proteusxr` set |
| ip486_901101.ic38 | 64 KB | 036bf047 | 7e8f6474545bf24e6af318db4cd573ad05c66cbb | program, high bytes |
| ip402_b0msb.bin | 512 KB | ecb30a59 | edb714212bce3a84d5b76abbff1ac4af2961a42a | waves, bank 0 high bytes |
| ip382_b0lsb.bin | 512 KB | f30101b6 | 5eacb2208e254043676de685b545d8f17f284f5c | waves, bank 0 low bytes |
| ip403_b1msb.bin | 512 KB | ab2086ec | 7ff5eb2c83ea45f33b9fc8983f94b8cf7cca4d4c | waves, bank 1 high bytes |
| ip383_b1lsb.bin | 512 KB | 8df7c2d2 | c3abe07987703fe4a19f27de40ca10ae3cf6b706 | waves, bank 1 low bytes |
| ip404_b2msb.bin | 512 KB | fd8fd68a | a1c02c379d97faac2680507244b863fc3730d069 | waves, bank 2 high bytes |
| ip384_b2lsb.bin | 512 KB | b1bea229 | c246851b97e13fdd057fcfe0fbe6af7016a22e07 | waves, bank 2 low bytes |
| ip405_b3msb.bin | 512 KB | 80d1a873 | 66361832d6f9a160f49068e0730a80ae65b85fe3 | waves, bank 3 high bytes |
| ip385_b3lsb.bin | 512 KB | 375ca330 | 4d662ac18bc2bd8f5fdeb45124b48a62e0ac5489 | waves, bank 3 low bytes |
| hd44780_a00.bin | 4 KB | e459877c | 65cf075a988cdcbb316b9afdd0529b374a1a65ec | the LCD module's character ROM (MAME's `hd44780` device, A00) |
| Proteus1XRPresets.syx | 67840 bytes | f5be56e7 | c3143b3ac2fac4d82e2bba332957cba75d22cb10 | E-mu's factory user presets 000-255, as SysEx preset dumps (optional) |
| ip705.bin | 512 KB | 9291ac91 | 35c2ee0fafa9bf99643a34a610a8ab0b32a0f42d | expansion waves, bank 0 high bytes (optional) |
| ip505.bin | 512 KB | 26c3cbc5 | e7c587010713bd911b9805c8616e1e920c4307e1 | expansion waves, bank 0 low bytes (optional) |
| ip706.bin | 512 KB | e23d5890 | f02a46f2bbfa928356a0c4521b021f9fa38049b1 | expansion waves, bank 1 high bytes (optional) |
| ip506.bin | 512 KB | a316d1c7 | 4eb67d722c064d66ab1604ffb9ffe02b039dfcd9 | expansion waves, bank 1 low bytes (optional) |
| ip707.bin | 512 KB | 94b926ed | 1d10905cad823d340cfa5ceec1b3ade323f2bc31 | expansion waves, bank 2 high bytes (optional) |
| ip507.bin | 512 KB | e0fc7a84 | 316df7f76b48f17b49b4397268a9c7021c84ed12 | expansion waves, bank 2 low bytes (optional) |
| ip708.bin | 512 KB | 6235247e | 18fc57153bf69e854efa0c48f4fcec0b62c73654 | expansion waves, bank 3 high bytes (optional) |
| ip508.bin | 512 KB | 5d48b113 | 54571ee9b4c1992172a94557cf8e9c4b74fef0d4 | expansion waves, bank 3 low bytes (optional) |

`Proteus1XRPresets.syx` is optional. It's E-mu's factory user presets as SysEx, and with it a new
instance starts with them, as units left the factory (064 FM Style Piano, 080 Vibrant Piano, 110
Hall 2 Strings and the rest). Without it, presets 064-255 are as the firmware's own Initialize
leaves them. A saved session keeps its own presets either way.

The eight expansion ROMs are optional too, and they only work as a full set. They hold the sounds of
the ProtoLogic expansion, which v2.30 was made for, and most of presets 384 to 511 make no sound
without them. MAME's `proteusxrpl` set has them. DATA is the way to those presets, because the
firmware's own bank select stops at 383.

## Artwork

We can't ship E-mu's logos, so the two marks on the panel stay blank unless you add your own
artwork. Each place takes its own SVG or PNG, named after the plugin and the place and put anywhere
in the ROM folder (`em-digital-p1-name.png`, say). `artwork/proteus/name.png` and
`artwork/proteus.zip` work too, and they win over the plain name.

| Place | What goes there | Box |
|---|---|---|
| `maker` | the E-mu Systems logo | 30.6 x 4.6 mm |
| `name` | the PROTEUS/1 logo | 39.8 x 7.1 mm |

We fit what each file draws into its box, centred and with its proportions kept, and the panel
shows through anything transparent.

## Use

The panel works as on the unit: MASTER, EDIT, ENTER, CURSOR, the DATA knob, VOLUME and POWER. MIDI
goes in as through MIDI IN, so all 16 channels in MULTI mode, SysEx dumps and parameter changes all
work, and MIDI OUT carries what the unit sends. MAIN is the plugin's main output, and a mono bus
gets the MONO/RIGHT jack alone, with left and right summed. SUB 1 and SUB 2 have stereo buses of
their own. Switch one on and it's a plug in that jack, so the firmware sends the channels routed
there to it (MASTER, MIX OUTPUT). Switched off, they play from MAIN, as on the unit.

A new instance is a unit as it left the factory. The firmware's diagnostics initialize its battery
RAM first (MIDI MODE comes up Omni), then it loads the factory user presets if their file is in
the ROM folder. POWER boots it in real time, about 2.25 s to the play screen, and holding MASTER and
EDIT at power-on enters the diagnostics.

## Status

Beta, 0.1.0 (2026-12-12). The firmware runs unchanged, and the output stage is within 0.001 dB of
ngspice. Against free recordings of a real unit the presets we could identify come out within
0.9-2.5 dB across the spectrum. The gaps we know about are under "Known differences" below, and
`docs/improvements.md` has the full list and the plan.

- **The firmware** is E-mu's v2.30, unchanged, on Moira's 68000 at 10 MHz, with the MFP's timers,
  USART and port wired as on the board. MIDI comes in at 31,250 baud, as through the jack.
- **LSI #1** is MAME's model (`proteus_snd`), so its interpolation, envelopes and pan law are
  MAME's reconstruction from the firmware and E-mu's patent. The pan direction holds against the
  recordings: every lone drum hit's balance matches within 0.5 dB.
- **The outputs** are the PCM56P DACs' hold, the 3-pole Chebyshev filters and MAIN's summer, one
  kernel per output at the host's rate, within 0.001 dB of ngspice (`tools/spice/suite.py`).
  Images above 19.5 kHz come out as on the unit, and so does the output stage's hiss.
- **Against real units** we only have free recordings, since there's no unit here. From them we
  built five A/B scenes (Stereo Piano, Hall Strings, El. Piano, Vibe n Me and a pop kit on Rock
  Drums 1), with the notes transcribed from each clip. Across third-octave bands they come out
  1.8, 1.3, 2.0, 2.5 and 0.9 dB from the recordings.
- **The level** follows Lemus's standard: at full VOLUME a four-note chord of 000 Stereo Piano sits
  at -18 dBFS RMS over its first second. The piano's strike peaks around -0.5 dBFS.

### Known differences

- **Stereo Piano, Hall Strings and Vibe n Me** come out mirrored left to right against the
  recordings, with the same width. The kits and single-voice presets agree, so we think the
  recordist's unit (a Proteus/1, firmware unknown) differs from the XR v2.30 here.
- **El. Piano** is 4-7 dB louder than its recording around 1 kHz. It's one recording of one
  preset, so it could be the transcription's velocities.
- **The volume pot's taper** we take as linear, since nothing we have shows it.

## Keys

`?` shows them. M is MASTER, E is EDIT and Return is ENTER (M and E go by place, as on a US
keyboard). Left and Right move the cursor, and Up/Down or Page Up/Down turn DATA a detent. DATA
drags up and down (shift for fine), VOLUME drags too, and both take the mouse wheel.

## Docs

- `docs/research.md`: sources, revisions, chips, the memory map and what the firmware does.
- `docs/sources.md`: every file used, with URL and SHA1 (the files are in the private folder).
- `docs/circuit.md`: the output stage from the schematic.
- `docs/panel.json`: the panel as measured from photos.
- `docs/improvements.md`: what we know is wrong, the plan, and every round's numbers.

## Building and tools

    cmake -S . -B build/proteus -DLEMUS_MACHINES=proteus
    cmake --build build/proteus -j --target plugin_proteus_All proteusplugintest proteusrun proteusbench

- **`proteusplugintest`** runs the processor headless and checks the boot, POWER, presets, MIDI,
  the SUB jacks, sleep, sessions and the factory presets file. `--snapshot out.png` saves the
  panel (`--help` with the key list).
- **`proteusbench`** runs the workloads every round measures. `time` gives the share of a core,
  `golden DIR` writes the renders and `check DIR` gives the largest difference from them.
- **`proteusrun`** runs the board headless from a script of keys, MIDI and settings, and writes
  the LCD and a WAV. `--preset N` picks any of the 512 presets.
- **`tools/compare/`** transcribes a recording's notes, renders them and compares band by band.
  `tools/spice/suite.py` holds the output stage against ngspice.

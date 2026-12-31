# Lemus

Legacy Electronic MUsic Systems: a MAME-style emulator for studio gear, as AU/VST3 plugins.
One shared host runs many machines (drivers). Each machine ships as a plugin of its own, the host
with that machine alone, named maker, kind, model: the TB-303 is **ro-mono-303**, the TR-909
**ro-drums-909**, the TR-808 **ro-drums-808**, the Virus C **ac-digital-vc**, the QuadraVerb GT
**al-fx-quadgt**, the SH-101 **ro-mono-101**, the ProCo RAT **pr-dist-r**, the Xpander
**ob-poly-xp**, the Bass Station Rack **no-mono-bsr**, the MS-20 **ko-mono-20**, the QuadraVerb **al-fx-quad**, the Drumulator **em-drums-d**, the M1 **ko-digital-1**, the HR-16 **al-drums-16**, the HR-16:B **al-drums-16b**, the TR-606 **ro-drums-606**, the Minimoog **mo-mono-mmd**, the Pro-One **se-mono-p1**, the QuadraVerb 2 **al-fx-quad2**, the Proteus/1 XR **em-digital-p1**, the Matrix-1000 **ob-poly-1000**, the Vortex **lx-fx-v**, the SP-12 **em-drums-12**, the BBE 362 **bb-exciter-362**, the 3630 **al-comp-3630**, the LA-2A **te-comp-2a**, the TR-707 **ro-drums-707**, the RY30 **ya-drums-30**, the R-100 **ka-drums-100**, the H3000 **ev-fx-3000**. Downloads, user
guides and measurements against real units are on https://lemusdev.org.

Status: early. The machines released so far are the Roland TB-303 (ro-mono-303), the Roland
TR-909 (ro-drums-909), the Roland TR-808 (ro-drums-808), the Access Virus C (ac-digital-vc), the Alesis QuadraVerb GT (al-fx-quadgt), the Roland SH-101 (ro-mono-101), the ProCo RAT (pr-dist-r), the Oberheim Xpander (ob-poly-xp), the Novation Bass Station Rack (no-mono-bsr), the Korg MS-20 (ko-mono-20), the Alesis QuadraVerb (al-fx-quad), the E-mu Drumulator (em-drums-d), the Korg M1 (ko-digital-1), the Alesis HR-16 (al-drums-16), the Alesis HR-16:B (al-drums-16b), the Roland TR-606 (ro-drums-606), the Moog Minimoog Model D (mo-mono-mmd), the Sequential Circuits Pro-One (se-mono-p1), the Alesis QuadraVerb 2 (al-fx-quad2), the E-mu Proteus/1 XR (em-digital-p1), the Oberheim Matrix-1000 (ob-poly-1000), the Lexicon Vortex (lx-fx-v), the E-mu SP-12 Turbo (em-drums-12), the BBE 362 Sonic Maximizer (bb-exciter-362), the Alesis 3630 (al-comp-3630), the Teletronix LA-2A (te-comp-2a), the Roland TR-707 (ro-drums-707), the Yamaha RY30 (ya-drums-30), the Kawai R-100 (ka-drums-100) and the Eventide H3000 (ev-fx-3000). Others are in development and join this repository when they're released.

## Building

Needs CMake 3.22+ and JUCE, a submodule (`git submodule update --init`).

    cmake -S . -B build/cmake -DCMAKE_BUILD_TYPE=Release
    cmake --build build/cmake -j --target plugin_tb303_All plugin_tr909_All plugin_tr808_All plugin_virusc_All plugin_qvgt_All plugin_sh101_All plugin_rat_All Lemus_All lemustest_instrument lemustest_tb303 lemustest_tr909 lemustest_tr808 lemustest_virusc lemustest_qvgt lemustest_sh101 lemustest_rat lemustest_fx
    build/cmake/lemustest_instrument_artefacts/Release/lemustest_instrument
    build/cmake/lemustest_tb303_artefacts/Release/lemustest_tb303
    build/cmake/lemustest_tr909_artefacts/Release/lemustest_tr909
    build/cmake/lemustest_tr808_artefacts/Release/lemustest_tr808
    build/cmake/lemustest_virusc_artefacts/Release/lemustest_virusc
    build/cmake/lemustest_qvgt_artefacts/Release/lemustest_qvgt
    build/cmake/lemustest_sh101_artefacts/Release/lemustest_sh101
    build/cmake/lemustest_rat_artefacts/Release/lemustest_rat
    build/cmake/lemustest_fx_artefacts/Release/lemustest_fx

`plugin_tb303_All` is ro-mono-303, `plugin_tr909_All` ro-drums-909, `plugin_tr808_All` ro-drums-808, `plugin_virusc_All` ac-digital-vc, `plugin_qvgt_All` al-fx-quadgt, `plugin_sh101_All` ro-mono-101, `plugin_xpander_All` ob-poly-xp, `plugin_bsrack_All` no-mono-bsr, `plugin_ms20_All` ko-mono-20, `plugin_qv_All` al-fx-quad, `plugin_drumulator_All` em-drums-d, `plugin_korgm1_All` ko-digital-1, `plugin_hr16_All` al-drums-16, `plugin_hr16b_All` al-drums-16b, `plugin_tr606_All` ro-drums-606, `plugin_minimoog_All` mo-mono-mmd, `plugin_proone_All` se-mono-p1, `plugin_proteus_All` em-digital-p1, `plugin_matrix1000_All` ob-poly-1000, `plugin_sp12_All` em-drums-12 and `plugin_tr707_All` ro-drums-707, `plugin_ry30_All` ya-drums-30, `plugin_r100_All` ka-drums-100 (each AU, VST3, standalone), `plugin_rat_All` pr-dist-r, `plugin_qv2_All` al-fx-quad2, `plugin_vortex_All` lx-fx-v, `plugin_bbe362_All` bb-exciter-362, `plugin_a3630_All` al-comp-3630, `plugin_la2a_All` te-comp-2a and `plugin_h3000_All` ev-fx-3000 (AU, VST3); `Lemus_All` is the development host,
which starts empty and loads a machine from its picker. The AU and VST3 are copied to
`~/Library/Audio/Plug-Ins/` (`-DLEMUS_COPY_PLUGINS=OFF` while a host has them loaded), and
`-DLEMUS_TOOLS=OFF` leaves out the test host and tests. Releases: `tools/release/README.md`.
`auval -v aumu R303 Lmus` checks ro-mono-303's AU, `auval -v aumu R909 Lmus` ro-drums-909's,
`auval -v aumu R808 Lmus` ro-drums-808's, `auval -v aumu Avrc Lmus` ac-digital-vc's, `auval -v aumf Aqvg Lmus` al-fx-quadgt's, `auval -v aumu R101 Lmus` ro-mono-101's, `auval -v aumf Prdi Lmus` pr-dist-r's, `auval -v aumu Oxpp Lmus` ob-poly-xp's, `auval -v aumu Nbsr Lmus` no-mono-bsr's, `auval -v aumu K20m Lmus` ko-mono-20's, `auval -v aumf Aqua Lmus` al-fx-quad's, `auval -v aumu Eddr Lmus` em-drums-d's, `auval -v aumu K1di Lmus` ko-digital-1's, `auval -v aumu A16d Lmus` al-drums-16's, `auval -v aumu A16b Lmus` al-drums-16b's, `auval -v aumu R606 Lmus` ro-drums-606's, `auval -v aumu Mmmd Lmus` mo-mono-mmd's, `auval -v aumu Sp1m Lmus` se-mono-p1's, `auval -v aumf Aqub Lmus` al-fx-quad2's, `auval -v aumu Ep1d Lmus` em-digital-p1's, `auval -v aumu O100 Lmus` ob-poly-1000's, `auval -v aumf Lvfx Lmus` lx-fx-v's, `auval -v aumu E12d Lmus` em-drums-12's, `auval -v aumf B362 Lmus` bb-exciter-362's, `auval -v aumf A363 Lmus` al-comp-3630's, `auval -v aumf T2ac Lmus` te-comp-2a's, `auval -v aumu R707 Lmus` ro-drums-707's, `auval -v aumu Y30d Lmus` ya-drums-30's, `auval -v aumu K100 Lmus` ka-drums-100's, `auval -v aumf E300 Lmus` ev-fx-3000's.

The machines' Python tools run from a virtual environment with pinned libraries (Python 3.14), set
up once from the repo root: `python3.14 -m venv .venv && .venv/bin/pip install -r tools/requirements.txt`.

## ROMs

Lemus ships no ROM data. Machines that need ROMs list them (name, size, SHA1, CRC); you keep your
own dumps in a ROM folder, set in the machine picker or the bar's Add ROM pop-up, by default
`~/Library/Application Support/Lemus/ROMs` (on Windows `%APPDATA%\Lemus\ROMs`). Files are matched
by their SHA1 whatever they're called, loose or in zips, so MAME sets work as they are. A machine
whose ROMs are missing can't be loaded, and a session that uses one keeps its settings until the
ROMs are there. A ROM can be optional: the TB-303 without its CPU ROM is its voice, played from
MIDI, with no sequencer ("voice mode"). The bar above the machine then says so and offers to add
it: put the ROM in the folder, press Rescan, and the machine reloads with it, keeping the session.

## Artwork

Like MAME, Lemus ships no copyrighted artwork. The panels are drawn from our own measurements, and
the brand marks on them (logos, wordmarks) come from the user's own files in the ROM folder.
Without them the panel has no marks.

As MAME keeps artwork, each machine has a folder of it, `artwork/<machine>/` in the ROM folder (or
a zip, `artwork/<machine>.zip`), with an SVG or PNG for each mark's place on the panel, named
plainly (`maker.png`, `model.svg`...). It's drawn as it looks, scaled to fit the place with its
proportions kept and centred; only what it draws counts, and transparent parts show the panel.
Artwork on the bar lists each place's file name and size, opens the folder and reads it again.
Artwork stays in the ROM folder: sessions and state files don't carry it.

The older kind, an artwork pack, still works: one SVG named after the machine (`tb303.svg`),
anywhere in the ROM folder or in a zip of the same name, where each mark is the element whose id is
the mark's name, in the panel's millimetres, filled in the panel's colours. It fills the places that
have no file of their own. Each machine's README lists its places.

Artwork contains trademarks. It never goes in this repo, the project doesn't distribute it or say
where to get it, and it ships no tools or recipes for recreating it.

## Layout

| Path | What |
|---|---|
| `host/` | The host plugins: `LemusProcessor` runs the machine inside the plugin (audio, MIDI, transport, state and editor pass straight through); `SlotParameter` gives hosts 128 fixed parameters (`p001`-`p128`) that take the machine's names, so automation survives; `Roms` finds ROMs and artwork; `Artwork` reads it; `LemusEditor` is the machine picker and the bar above a machine's editor, in `Style`; `PanelFrame.h` is what every machine's panel shares (below); `Updates` is the update check |
| `machines/<id>/` | One machine each, all of it: `machine.cmake` (registers it), `<id>.cpp` (the driver), `core/` (the emulation, no JUCE), `plugin/` (its processor and editor), `tests/host.cpp` (its checks through the host), `host/` (its test-host sources and scenes), `tools/`, `docs/`, `README.md` |
| `tests/` | Headless checks of the host (`lemustest_instrument`): its own, and each machine's through it from `machines/<id>/tests/host.cpp`, including that audio through the host is bit-identical to the machine on its own |
| `third_party/` | JUCE (submodule), fonts (SIL OFL) |
| `tools/link-private.sh` | Links the private material into each machine folder |
| `tools/release/` | The release builds and installers, and the release checklist |
| `tools/host/` | The test host: `lemus-render` plays scenes through Lemus and other plugins offline (headless, parallel), Lemus AB plays them for A/B listening (`tools/host/README.md`) |
| `website/` | https://lemusdev.org (`website/README.md`) |

## Machine panels

A machine's editor is its hardware panel, nothing else, with a bar under it. Everything around the
hardware works the same on every machine, from `host/PanelFrame.h`:

- **The bar**: what the unit doesn't have, as pills from the left in the order SYNC, the
  machine's own settings, REAR, SERVICE (each where the machine has it), then the status line, and
  `?` at the right end. Every pill shows a tooltip. Where MIDI notes can play the machine's stored
  patterns, SYNC opens a list of its settings (`host/SyncList.h`). Never a button for something the
  unit can't do itself (no memory clear, no factory trim, no factory-pattern reload): the State
  pop-up's Reset makes the machine a new instance.
- **The status line**: the machine's own state, or `VOICE MODE (no <ROM>): MIDI plays the
  voice(s)` without the program ROM, or the keys held by a right-click
  (`SHIFT held: click it or Esc to release`, in orange).
- **Keys**: a click holds a panel key while the button is down; a right-click (ctrl-click) holds
  it until it's clicked again (a key that acts on the press alone, like RUN/STOP, isn't latched).
  A computer key holds its panel key while it's down; a latched key stays down when its computer
  key comes up. Escape lets go of every key and closes the key list.
- **Computer keys**: `?` shows the key list, Escape, Backspace and Delete are the panel's clear
  key, Space is the run key in the standalone app only (in a DAW it's the DAW's transport).
- **The key list** (`?`): "<MODEL> KEYS", the machine's lines, then the shared lines on the mouse,
  latching and Space. Any click, `?` or Escape closes it.

## Private material

Manuals, schematics, papers, photos, vendor renders, recordings of real units, ROMs and artwork
packs are what the machines are built and checked against, but this repo can't contain them.
They live in a private folder next to the repo (`../private`, or `-DLEMUS_PRIVATE_DIR=...`),
which `tools/link-private.sh` links into each machine folder as `private/` (ignored by git).
Builds don't need it; without it the ROM and pack checks are skipped.

## Plugin names

A machine's plugin is named `<maker>-<kind>-<model>`, all lower case, so the original's own name
and model letters never appear in it; they go in the plugin's description, with "Not affiliated
with <maker>."

- **Maker**: two letters, the first two of the maker's name: ro (Roland), mo (Moog), ko (Korg). When
  two makers would share them, the later one takes the two letters people would guess (mr for
  Marshall, lx for Lexicon).
- **Kind**: a synth by how it makes its sound, mono or poly (analog oscillators) or digital
  (digital oscillators, whatever the filters); another instrument by what it is, drums or sampler;
  an effect by what it does, dist, delay, reverb, comp, eq, mixer.
- **Model**: the model's digits without its letter prefix (TB-303: 303, D-50: 50); a model named
  in words gives its initials (Minimoog Model D: mmd).

A name and its plugin code never change once the plugin ships: sessions find the plugin by them.

## Contributing

Contributions are under the AGPL-3.0, with a `Signed-off-by:` line on each commit; there is no
CLA. New machines: `CONTRIBUTING.md`, and https://lemusdev.org/contribute for who does what and
what it costs. Questions, reports and recordings of real units: the forum,
https://lemus.discourse.group. Bugs can also go to GitHub Issues.

## Licence and names

AGPL-3.0 (`LICENSE`). JUCE is used under the AGPLv3. The TB-303's, TR-808's and TR-909's CPU emulations
are ports of MAME's uCOM-4 and uPD7810 cores, BSD 3-Clause (see their files' headers and
`tools/release/NOTICES.txt`). The Virus C's 80C515 and LCD controller are ports of MAME's mcs51
and hd44780, BSD 3-Clause; its DSP56362 is the dsp56300 emulator, GPL-3.0, with asmjit (Zlib),
combined with the AGPL code under section 13 of both licences (`machines/virusc/README.md`). The
QuadraVerb GT's and QuadraVerb's 80C31s are ports of MAME's mcs51 too, and the SH-101's 80C49 of MAME's mcs48, BSD
3-Clause.

Machine names identify the original equipment and are trademarks of their owners. Lemus is not
affiliated with or endorsed by them.

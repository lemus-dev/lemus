# Sources

Everything here is in the private folder (`private/tr707/`, linked as `machines/tr707/private`); the
repo holds only these paths.

## ROMs

Found by SHA1 in the user's ROM folder; MAME's names (set `tr707`). None is in the repo, and nothing
here says where to get one. MAME's names carry the TR-727's part numbers (15179694-697); the
TR-707's sound ROMs are 15179661-664 in the service notes' parts list.

| File | Whose dump | Size | CRC32 | SHA1 |
|---|---|---|---|---|
| `os_rom_firmware.ic13` | MAME set tr707: program EPROM IC13 (27128), Ver.0 or Ver.1 | 16,384 | 3517ea00 | f5d57a79abf49131bd9832ae4e2dbced914ea523 |
| `hn61256p_c71_15179694.ic34` | MAME set tr707: voice mask ROM IC34 | 32,768 | a196489b | fd2bfe67d4d03d2b2134aa7feebe9167c44b1f8d |
| `hn61256p_c72_15179695.ic35` | MAME set tr707: voice mask ROM IC35 | 32,768 | b05302e5 | 5cc866f345906d817147ae2a61bc36d7be926511 |
| `hn61256p_c73_15179696.ic19` | MAME set tr707: crash cymbal mask ROM IC19 | 32,768 | b0bea07f | 965e23ad71e1f95d56307fa67272725dff46ba67 |
| `hn61256p_c74_15179697.ic22` | MAME set tr707: ride cymbal mask ROM IC22 | 32,768 | 9411943a | 6c7c0f002ed66e4ccf182a4538d9bb239623ac43 |

## Manuals

| File | What | SHA1 |
|---|---|---|
| `docs/Roland_TR707.pdf` | TR-707/TR-727 service notes, First Edition (Jul 1985), 17 pages | 8f09931b075767989b40d7307216cabe48062442 |
| `docs/Roland_TR707_jp2.zip` | the same scan's page images (600 dpi); `docs/service/` has them as PNG | f705e78208a39cbc7cc1b9a64b0b5bc9d8e6d1e8 |
| `docs/Roland_TR707_djvu.txt` | its OCR | 77577e78cf3d6d6d3ebee47e6893b2d1b8d6e1a0 |
| `docs/owners-manual/` | TR-707 owner's manual (archive.org scan and OCR; README has URLs and SHA1s) | |
| `docs/tr727-owners-manual/` | TR-727 owner's manual (its MIDI implementation chart) | |
| `docs/m-64c/` | M-16C/M-64C cartridge instruction sheet | |
| `docs/roland-support/` | Roland's spec sheet and note map articles (Wayback copies) | |
| `docs/hyperreal-info/` | 1990s notes on the note maps and sync (Music Machines archive) | |

## Photos

`docs/photos/` and its README (URL, author, licence, size, SHA1 of each): top panel, LCD, faders,
keys, cartridge slot, rear.

## Reference recordings

`reference/` (each folder's README has the URLs, terms, recording chain and the SHA1 of every file):

| Folder | What | Key file SHA1 |
|---|---|---|
| `samplivor/` | 15 one-shots, normal and accented (30), UAD Apollo, 44.1 kHz 24-bit (github.com/samplivor/TR-707, from its history) | a655fcdc734a9efdf10ef5c1e2ba55c9796204ab (zip) |
| `chalksonics-707-free/` | Chalk Sonics' free 707 pack, 15 one-shots, direct, normalised (archive.org tr-707-free-pack) | per file in SHA1SUMS |
| `bolt-707clean/` | BØLT's free 707clean, 15 one-shots (bolttracks.itch.io/707clean); BD and SD clipped | eb13d5ff03a7b8d5e9b708a8cdb2845ad643261b (zip) |
| `hyperreal-tr707zip/` | Music Machines' tr707.zip, 15 one-shots (1999, Wayback copy) | bbf9b8978f032ffcf779f9045857f39c978193e9 (zip) |
| `aminet-tek/` | Aminet mods/smpl/tr-707, 15 one-shots (1996) | 5c40cd1227ed16ecef6168dc43680a74d78122af (lha) |
| `commons-rom-cymbals-vs-output/` | Wikimedia Commons, CC0: the cymbal ROMs raw against a unit's enveloped output | faff0024875f35c4aef643d95fc538dc1cfd2915 |
| `yt-flaviob-all-sounds-outs/` | YouTube CxTuLsRKdt8: every sound, the individual outs, the level sliders | 96936d2669f72e6814c0ff709648516a591e2b91 (m4a) |
| `yt-synthartist69-preset-patterns/` | YouTube 0tWJfklSewU: the 64 factory patterns | 2d54792d0c902f9696428010bc1099833ed2b802 (webm) |
| `yt-synthmania-factory-demos/` | YouTube hOW0TkDsPkc: the factory demo tracks | 6657a51685a4363751ce1b9ef0a97a21be978e69 (webm) |
| `yt-catalogue-rhythms-from-scratch/` | YouTube US6Ku0GLl6g: step-programmed beats, main stereo out | 596d1ed884a6c731badec0fad843c8ef2d9af616 (webm) |
| `yt-davidnoise-707-vs-505-voices/` | YouTube dm1gIB-SVXI: voice by voice, 707 against 505 | eada03518090131b322500dbf2559636c12756ba (webm) |
| `yt-bonedo-sound-demo/` | YouTube xSacm-SdIWI: demo | e570245580860b7c28f3240b176e5049c21f47d3 (webm) |
| `yt-analogaudio1-demo/` | YouTube 0eRhSRHFkMA: demo patterns | f3ba69e4e18f6fa0f6137dd71d3b7315ab45309e (m4a) |
| `yt-technofrontier-707-vs-tr8/` | YouTube iZgcUlEXZ6Q: 707 against TR-8 (which is which not stated) | 9bab117d16874d216569626430dede631755c18d (webm) |
| `archive-demo_tr707/`, `archive-TR707Demo/` | archive.org demos (patterns) | 02e62033751327782086805f1710f64e00ca21fb, 54c526df21956095488cbed81a6aed6e9983cbae (mp3) |

No set states a serial number or ROM version.

## Code consulted

- MAME `src/mame/roland/roland_tr707.cpp`, `mb63h114.cpp`, `src/devices/video/hd61602.cpp`, the
  m6801 core and its disassembler, `flt_biquad.cpp` (BSD-3-Clause; AJR, m1macrophage, Aaron
  Giles), at the commit in `private/tr707/reference/mame/COMMIT`. The CPU core is ported in
  `core/hd6303x.*` (from the DX7 session's HD6303R port), the LCD driver in `core/hd61602.h`, the
  address counter in `core/board.cpp`; the voicing board's first model followed MAME's
  (`core/voices.cpp`, docs/model.md).

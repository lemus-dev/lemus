# Sources

This is everything the H3000-SE emulation is built and checked against, all of it from free
sources. The documents are private (`private/`, linked as `machines/h3000/private`), and paths below
are relative to it. We fetched them on 2026-12-03, and each file has its SHA1 so you can check
you have the same one.

## ROMs

We can't include these because Eventide still owns the copyright. The plugin checks each image
by its SHA1.

| File | Chip | Whose dump | Size | CRC32 | SHA1 |
|---|---|---|---|---|---|
| `h3000se_216_rom1.bin` | SEROM1, the OS 2.16 (U53, a 27C512) | dumper not credited | 65536 | `105aba84` | `dfe9f8f31f1b8292963e61a9769f5c51f64e3594` |
| `h3000se_216_rom2.bin` | SEROM2, algorithms (a 27C010) | dumper not credited | 131072 | `b0ddf0b2` | `bd0eba2985a16c1ca0a06b40605aef13594a1f43` |
| `h3000se_216_rom3.bin` | SEROM3, algorithms and the factory programs (a 27C010) | dumper not credited | 131072 | `f85af95f` | `db6f46e71077e006519b369b5fc0022b67d752a9` |
| `h3000se_216_sv.bin` | the S-V EPROM, the presets from 700 on (optional) | dumper not credited | 65536 | `130239c9` | `860dc49b35640208736e5c23c718e44abad5259e` |
| `hd44780_a00.bin` | the HD44780's A00 character ROM (the LCD's font) | MAME's | 4096 | `e459877c` | `65cf075a988cdcbb316b9afdd0529b374a1a65ec` |

Other H3000-family images are dumped too. The plugin doesn't use them:

| Chip | Size | SHA1 |
|---|---|---|
| BROM2 2.17, an H3000-B applications EPROM | 65536 | `e46773714dc110513bb65688ee4856e5d4ae9ba6` |
| H3000-S 1.53 BIGROM ("COPYRIGHT 1987 EVENTIDE INC") | 65536 | `f4194a759cc21e4ec23ca07a9dba97df3847907c` |
| H3000-S 1.53 SMALLROM | 32768 | `69cfdbb6190d2c93c6ece0621a4071893d304e56` |
| H3500 upgrade ROM1 ("THE H3500 DYNAMIC ULTRA-HARMONIZER") | 65536 | `6c944f7fd6a7824f64c0c5714d7a6ec938cb187b` |
| H3500 upgrade ROM2 | 262144 | `e9e5f05ab8c5d9f360db6bc0569a8ab56ec958ee` |
| H3500 upgrade ROM3 | 262144 | `6c7925a3ecc04e93510d9f41dbe41f5693a13abb` |
| H3500 upgrade ROM4 | 262144 | `05f1ccc00db51398cf74174901375931569932de` |
| H3500 upgrade ROM5 | 262144 | `fa4e5a27bc68e4f807409dc0377daf451a7a7941` |
| H949 PROM IC43 | 32 | `08ea9af1138d8e1941682dff00ff945c2ab2e2c5` |
| H949 PROM IC46 | 32 | `332295305678a61f4ba0d7f5a858fe2b86b68cbd` |
| H949 PROM IC47 | 32 | `571b2b23f4b1696ee39e09d1f3e558452249399d` |
| H949 PROM IC48 | 32 | `b0c2a7adbcc76811bb7a401d0a92255a086271c4` |
| H949 PROM IC49 | 32 | `de173b532d0fe4578f23cc40926a01a60d138dc0` |
| H949 PROM IC50 | 32 | `ce8e0c18b72d9ab7b041c93830dd24fe6517037e` |
| H949 PROM IC51 | 32 | `1acdd01b6ba6bc80de55e42090a07e5b2fa7bbd1` |
| H949 PROM IC52 | 32 | `874554cf7d6c4315a23223f3dc219097725733a8` |
| H949 PROM IC60 | 32 | `7043fedb9cf02a25a67e15ea15da4f7ec99e35ec` |
| H949 PROM IC61 | 32 | `6b2b3cf681813ac8aef224664d78c595be6d7b2d` |

Nobody has published dumps of these, as far as we could find:

- **The PEL boot PROMs** - six 74S288s (32 x 8), two per PEL: U113/U114, U123/U124, U133/U134.
  We wrote our own loader in their place (`firmware.md`, "Our PEL boot loader").
- **The PALs** - U56 (the brain's address decode), U103 (the timing pulses: RAS, CAS, BRAIN
  TIME, the strobes) and the extended-addressing PAL.
- **The SELFTEST EPROM** - the service manual's optional diagnostic EPROM.

## Documents (`h3000/docs/`)

| File | What | From | SHA1 |
|---|---|---|---|
| `tech-ref.pdf` | H3000 technical reference: circuit description and the full schematic set (drawing 132072 rev M, 07/25/89), each sheet on two pages, 78 pp., a scan | https://archive.org/download/eventide-h3000-series-technical-service-reference-manual/Service_Manual_Eventide_H3000.pdf | `149680b1a91461d2ddee9d3e78435c4768bcb4c5` |
| `tech-ref.txt` | archive.org's OCR of it | https://archive.org/download/eventide-h3000-series-technical-service-reference-manual/Service_Manual_Eventide_H3000_djvu.txt | `36fb9bd383d1509593793cc620b4055445b9d060` |
| `service.pdf` | H3000 service manual: tests, field mods, software revisions and the same schematic set with each sheet on one 11 x 17 page, 62 pp., a scan | https://archive.org/download/H3000ServiceManual/H3000ServiceManual.pdf | `83061601cf4ffba2c744c1d669c0bd02ac8a14f8` |
| `service.txt` | archive.org's OCR of it | https://archive.org/download/H3000ServiceManual/H3000ServiceManual_djvu.txt | `7c59a510a80cf7e3b7e9067a3e35a9b23b3b694d` |
| `manuals/h3000-series-1996/H3000_Series_Manual.pdf` | the combined H3000 Ultra-Harmonizer Instruction Manual (all models, January 1996), 182 pp. | archive.org item https://archive.org/details/eventide-h3000-series-user-manual | `bfc54a4ec8b039984f35f688e443c9fb26d0c8fb` |
| `manuals/h3000-series-1996/H3000_Series_Manual_djvu.txt` | archive.org's OCR of it | the same item | `0eef07f2fc29103fedcc838c3e2227afe244c3ce` |
| `manuals/h3000-dse-eventide-2012/H3000D_SE.pdf` | Eventide's own 2012 scan of the same manual (no text layer) | https://web.archive.org/web/20120821000705id_/http://www.eventide.com:80/~/media/Files/Audio%20Support/H3000/Everyone/H3000D_SE.ashx | `f3b1aa7b66e3ae84f9b8aeda6f2bfe3538d10f48` |
| `manuals/h3500/h3500.pdf` | H3500 instruction manual, 185 pp. (the cleanest front-panel drawing, p. 6) | archive.org item https://archive.org/details/h3500 | `4cf9e54267b5d1a86f7614b1a04421b4753d5c47` |
| `manuals/h3500/h3500_djvu.txt` | archive.org's OCR of it | the same item | `670babf6a3cdf2a9db07d6d1b2a9b33b6b7cfeaf` |
| `manuals/h3000-patch-list/Eventide_H3000_patch_list.pdf` | the factory program list, 150 to 999, 35 pp. | archive.org item https://archive.org/details/Eventide_H3000_patch_list | `932a281b280ca391ba183bd3f565d4ffc176e1cc` |
| `manuals/h3000-patch-list/Eventide_H3000_patch_list_djvu.txt` | archive.org's OCR of it | the same item | `8bac1d21f164d7f074ce9b86bc73b4bbba31df5b` |
| `manuals/eventide-web-pages/h3000dse.htm` | Eventide's 1997 H3000 D/SE page | Wayback copy of eventide.com/profaud/, captured 1997-06-25 | `d3f4d3164cfc765c9398b152f5322672b8134ba3` |
| `manuals/eventide-web-pages/h3000dsx.htm` | Eventide's 1997 H3000 D/SX page | the same | `4fe4d00c931fa9d10cf65d81527aea4df3ea6f65` |
| `manuals/eventide-web-pages/h3000sp.htm` | Eventide's 1997 H3000 spec sheet | the same | `ca1f646ac17c8b09947a796ca00396c49ae1f1cd` |
| `manuals/eventide-web-pages/h3500bro.htm` | Eventide's 1997 H3500 brochure page | the same | `2cf74efddb734b764d4c56bace9f6ac9799b8ec7` |
| `manuals/eventide-web-pages/h3000bpl.htm` | Eventide's broadcast H3000 page | Wayback copy of eventide.com/broadcst/ | `1dc9edfbdbc4d309742a3e83ebdfc89f74a42c2a` |
| `manuals/eventide-web-pages/H3000_NR_param_numbers.txt` | Eventide's list of MIDI NRPN parameter numbers per algorithm | Wayback copy of eventide.com/profaud/, captured 2003-04-15 | `567826e06fe916a2418801a34d25060cee24ccdb` |
| `manuals/eventide-web-pages/H3000_NR_param_bugs.txt` | Eventide's list of known NRPN bugs | Wayback copy of eventide.com/profaud/, captured 2003-08-23 | `b4d5b72dc0d6ea6e691bfd08c7e4f3d3e01fb2bc` |

The schematic pages in `docs/schematic/` (`p-47.png` to `p-78.png`, two per sheet, so sheet n is
`p-(45 + 2n)` and the page after it) are renders of `tech-ref.pdf`. Where the tech-ref scan
lost a strip between a sheet's two halves we read the service manual's one-page sheet instead
(`pdfimages` of its pages 45-62). Our transcriptions are `docs/analog-notes.md`,
`docs/digital-notes.md` and `docs/manuals/panel-notes.md`, and `circuit/` here has what we took
from them.

## Data sheets (`h3000/docs/datasheets/`)

bitsavers.org answers scripts with 403, so we used its own mirror, bitsavers.trailing-edge.com.
analog.com didn't answer, so the AD7524 and AD7528 are Wayback copies.

| File | What | From | SHA1 |
|---|---|---|---|
| `tms32010/TMS32010_Users_Guide_1985.pdf` | TMS32010 user's guide, 1985 | http://bitsavers.trailing-edge.com/components/ti/TMS320xx/3201x/TMS32010_Users_Guide_1985.pdf | `3895e4ec43bf2427138fecf5d4df0aaf0e2e814a` |
| `tms32010/TI_First-Generation_TMS320_Users_Guide_1989.pdf` | first-generation TMS320 user's guide, 1989 (the instruction cycles, PDF pp. 94-95) | http://bitsavers.trailing-edge.com/components/ti/TMS320xx/3201x/TI_First-Generation_TMS320_Users_Guide_1989.pdf | `59573b6f8834b7527b0e4c72f5ca5562d5cb6a06` |
| `tms32010/TMS32010_Programmers_Reference_Card.pdf` | TMS32010 reference card | http://bitsavers.trailing-edge.com/components/ti/TMS320xx/3201x/TMS32010_Programmers_Reference_Card.pdf | `fc6846f8aa4794cab33b7ee65979aff4bcd738f3` |
| `mc6809/MC6809_datasheet.pdf` | MC6809 / MC68A09 data sheet | http://bitsavers.trailing-edge.com/components/motorola/_dataSheets/6809.pdf | `52cf7c9406e340631edb8b4d76a3366cd220c661` |
| `mc6809/MC6809_datasheet_djvu.txt` | archive.org's OCR of it | https://archive.org/download/bitsavers_motorolada_3224333/6809_djvu.txt | `295c939e1111d46ab274fb28b033c3196c10d607` |
| `mc6809/M6809PM_programming_manual_rev0_May83.pdf` | MC6809 programming manual (cycle counts) | http://bitsavers.trailing-edge.com/components/motorola/6809/M6809PM.rev0_May83.pdf | `e7254258e34cba20da8083d3c9ee4da11a4c52c9` |
| `mc6809/M6809PM_programming_manual_rev0_May83_djvu.txt` | archive.org's OCR of it | https://archive.org/download/bitsavers_motorola68_13419254/M6809PM.rev0_May83_djvu.txt | `71580a78b6c9ab046103718f1c8688bc61831759` |
| `mc6850/Motorola_MC6850_ACIA_1985.pdf` | MC6850 / MC68A50 ACIA data sheet | https://archive.org/download/Motorola_MC6850_ACIA_1985/Motorola_MC6850_ACIA_1985.pdf | `4fe59bafc53b62e2b57775734c8b3287355a9934` |
| `mc6850/Motorola_MC6850_ACIA_1985_djvu.txt` | archive.org's OCR of it | https://archive.org/download/Motorola_MC6850_ACIA_1985/Motorola_MC6850_ACIA_1985_djvu.txt | `c00f328a2197f2c7150a9585fa8f49033966f8ef` |
| `sony-cx20018/1987_Sony_A-D_D-A_Converters_and_DSP_Data_Book.pdf` | Sony's 1987 converter data book (no stand-alone CX20018 data sheet turned up) | http://bitsavers.trailing-edge.com/components/sony/1987_Sony_A-D_D-A_Converters_and_DSP_Data_Book.pdf | `7fe7dc870417c33ff1cc206bfa70674bc8eac13a` |
| `sony-cx20018/CX20018_extract_1987_databook_pp40-58_314-324.pdf` | the CX20018 pages cut from that book (data sheet pp. 40-58, evaluation board pp. 314-324) | made here from the book above | `65c6ad347b34f8b1ee2462c77f686e89530faf81` |
| `bb-pcm53/PCM53_extract_1986_BurrBrown_IC_Data_Book_pp818-833.pdf` | the PCM53 pages of Burr-Brown's 1986 data book | cut here from http://bitsavers.trailing-edge.com/components/burrBrown/_dataBooks/1986_Burr-Brown_Integrated_Circuits_Data_Book.pdf | `5107c0a5f9513230ab7b059a1ea3f97afcb9d799` |
| `ad7524/AD7524.pdf` | AD7524 data sheet (current revision) | https://web.archive.org/web/20210117070632id_/https://www.analog.com/media/en/technical-documentation/data-sheets/AD7524.pdf | `2ec41d7df3f0bbbc1666f7175066f4095e6fe0d8` |
| `ad7528/AD7528.pdf` | AD7528 data sheet (current revision) | https://web.archive.org/web/20190923183822id_/https://www.analog.com/media/en/technical-documentation/data-sheets/AD7528.pdf | `543f28e0e5e3514f3654210217a131a0db291c1c` |
| `hd44780/HD44780_extract_1983_Hitachi_LCD_Driver_LSI_Data_Book_pp73-122.pdf` | the HD44780 pages of Hitachi's 1983 LCD driver book | cut here from http://bitsavers.trailing-edge.com/components/hitachi/_dataBooks/1983_Hitachi_MOS_LSI_Data_Book_LCD_Driver_LSI.pdf | `8cf56a117bf833bd8f4cbe00b2d4fd9dbad04e7d` |
| `hd44780/LM018L_40x2_module_extract_1987_Hitachi_LCD_Modules_pp142_204-206.pdf` | Hitachi's 40 x 2 module pages (the book pairs the LM018L with the LM035L on the schematic) | cut here from http://bitsavers.trailing-edge.com/components/hitachi/_dataBooks/1987_Hitachi_Liquid_Crystal_Display_Modules.pdf | `7a7b228eb74d8d61b3f4c9b441256658a94fb440` |

We found no data sheet for the Optrex DMC40267 or for either Murata filter module.

## Code from other projects

| File | What | From | SHA1 |
|---|---|---|---|
| `reference/mame/tms320c1x.cpp` | MAME's TMS320C1x core (BSD-3-Clause), ported to `core/tms32010.*` | https://raw.githubusercontent.com/mamedev/mame/master/src/devices/cpu/tms320c1x/tms320c1x.cpp | `a7420132c5029f6215d0b0a9fe24a4a5af8d90f8` |
| `reference/mame/tms320c1x.h` | its header | https://raw.githubusercontent.com/mamedev/mame/master/src/devices/cpu/tms320c1x/tms320c1x.h | `8784c8938780a5c09e9ba53a121bb722315893d4` |
| `reference/mame/tms320c1x_dasm.cpp` | MAME's TMS320C1x disassembler (a reference for `tools/dasm32010.py`) | https://raw.githubusercontent.com/mamedev/mame/master/src/devices/cpu/tms320c1x/tms320c1x_dasm.cpp | `9baa34356ec09a8ee1ab62cbe62b669271029833` |
| `reference/mame/tms320c1x_dasm.h` | its header | https://raw.githubusercontent.com/mamedev/mame/master/src/devices/cpu/tms320c1x/tms320c1x_dasm.h | `2c29045d9897eb9bd9bd1920d2d66661238316a8` |
| `reference/tools/f9dasm/` | f9dasm, a 6809 disassembler, as source (not built) | `git clone https://github.com/Arakula/f9dasm.git`, commit `ba842910cab9b343cb299fe74380950f22f04b70` | |

MAME's m6809 core (`core/m6809/`, BSD-3-Clause) comes from the copy of MAME's
`src/devices/cpu/m6809` that the Oberheim Xpander's build fetched, put through
`tools/port_m6809.py`.

## Photos (`h3000/artwork/photos/`)

Reverb images are the originals (`https://rvb-img.reverb.com/i/<id>`, no size transform), and
Eventide's are the 2560 px files from its H3000 series page,
https://www.eventideaudio.com/products/rackmount/ultra-harmonizer/h3000-series.

| File | What | From | SHA1 |
|---|---|---|---|
| `h3000se-front-eventide.png` | SE front, straight on, cut out (the panel measurement, `panel.md`) | https://cdn.eventideaudio.com/uploads/2021/07/H3000SE-2560.png | `366b579a96e117d1691b9293aa321cea432839ad` |
| `h3000se-front-reverb-1.jpg` | SE front, nearly straight on (a replacement blue LCD) | https://rvb-img.reverb.com/i/29e519f6-0c20-4f14-9e68-278805b6681f.jpeg, a Reverb listing | `fb921703e444b663e645e2e66dff110559f7c567` |
| `h3000se-front-lit-reverb-2.jpg` | SE front, lit | https://rvb-img.reverb.com/i/6abef418-4374-4b18-bebb-5fe92710320a.jpg, a Reverb listing | `38febfb9afe8d0d53a9890da4e162484b4d4e7b5` |
| `h3000se-front-reverb-3.jpg` | SE front, the same unit | https://rvb-img.reverb.com/i/f5864952-8293-4eb7-80a1-405a7e142a4f.jpg, the same listing | `140210c91b68c2ee0ea273201259475e14b41c44` |
| `h3000se-keypad-closeup-reverb.jpg` | SE keypad close-up | https://rvb-img.reverb.com/i/27f73aab-031d-477d-81e4-d5c1dab42fa0.jpg, the same listing | `88ec6167187693dc8d20bfd67e95a6b1a9ba89a8` |
| `h3000se-display-closeup-reverb.jpg` | SE display close-up, the original yellow-green LCD (the LCD's colours) | https://rvb-img.reverb.com/i/ade53931-4884-40ed-bb31-23484a7e7c99.jpg, the same listing | `ee73b3562ea22fa2089587138607fa457eaf0bcf` |
| `h3000se-rear-reverb-1.jpg` | SE rear | https://rvb-img.reverb.com/i/38f511fb-563f-46c1-b190-e8c166e154d3.jpg, a Reverb listing | `dd5c96f87763c36829294a56dfbbef98b2b96ffd` |
| `h3000se-rear-reverb-2.jpg` | SE rear, the later layout with the port cut-outs | https://rvb-img.reverb.com/i/cd5f45c3-4958-47cb-bf31-49fdc1aa3b14.jpg, a Reverb listing | `b47899e5215ca25ea9de9d06a54cb4898f4e0f4a` |
| `h3000s-front-eventide.png` | S front, cut out | https://cdn.eventideaudio.com/uploads/2021/09/H3000S-2560.png | `25a34406994080ed595317c1a65248f43cc655f5` |
| `h3000s-front-reverb-1.jpg` | S front | https://rvb-img.reverb.com/i/445959f0-5929-4246-ba4a-a4db4209aef4.jpeg, a Reverb listing | `7f4b8ae4604370fe980b0ccbe1e67eb6a1335f91` |
| `h3000s-rear-reverb-1.jpg` | S rear | https://rvb-img.reverb.com/i/83545a2e-ee2f-4aff-9d29-f55c60ddaff2.jpeg, the same listing | `90550effc5389e0ffd2334ad20c11d238f164303` |
| `h3000b-front-eventide.png` | B front, cut out | https://cdn.eventideaudio.com/uploads/2021/09/H3000B-2560.png | `861ad3a87855eaaa871c9d7068871d9b0254e668` |
| `h3000b-rear-reverb-1.jpg` | B rear | https://rvb-img.reverb.com/i/shay1sbsul2gd5qds0v0.jpg, a Reverb listing | `9b45d655871648d60a5e405cc4c35ff3347e8edc` |
| `h3000dsx-front-eventide.png` | D/SX front, cut out | https://cdn.eventideaudio.com/uploads/2021/09/H3000DSX-2560.png | `8e5d47bbbd0b0591152cd384676d6a27793a494d` |
| `h3000dse-front-eventide.png` | D/SE front, cut out | https://cdn.eventideaudio.com/uploads/2021/09/H3000SE-2560.png | `c69a4430dd5ac187ce649da8a424ba52a2096013` |
| `h3000-keypad-closeup-commons-metway.jpg` | an original H3000's keypad (the keypad legends) | https://upload.wikimedia.org/wikipedia/commons/f/f0/Eventide_H3000_Ultra-Harmonizer%2C_Lexicon_%28right_half%29%2C_Metway_Studios.jpg | `087093d3ec865d12cbcd4eead4273ed8248c287c` |

## Reference recordings (`h3000/reference/vintagedigital/`)

Vintage Digital's H3000 D/SE sample page, the Wayback copy: 4 dry takes (brass, drums, guitar,
vocals) and the same material through numbered programs of a real D/SE, MP3 at 128 kbit/s. The
live page no longer has the players. `research.md`, "Reference recordings", has what we found in
them.

| File | What | From | SHA1 |
|---|---|---|---|
| `page.html` | the sample page | https://web.archive.org/web/20230319012912/https://www.vintagedigital.com.au/eventide-h3000-dse-ultra-harmonizer/ | `b5074a638df5b6d77f50d3b16d8deceab41513b0` |
| `cdx.txt` | the Wayback Machine's capture list for the clips (the CDX query itself wasn't kept) | web.archive.org's CDX server | `bc32980e5042e150dba7394d294bd566e43e4563` |

The clips, in `mp3/`:

| File | From | SHA1 |
|---|---|---|
| `Brass-Dry-Vintage-Digital.mp3` | https://web.archive.org/web/20230319012912im_/https://www.vintagedigital.com.au/wp-content/uploads/Brass-Dry-Vintage-Digital.mp3 | `9fc549ef4eb764af2110868207436d429a460107` |
| `Brass-Eventide-H3000-Warm-Hall-2.6s-PD30ms-Vintage-Digital.mp3` | https://web.archive.org/web/20200320233223id_/https://www.vintagedigital.com.au/wp-content/uploads/Brass-Eventide-H3000-Warm-Hall-2.6s-PD30ms-Vintage-Digital.mp3?_=276 | `7834903bf064b3311794b35f0779ac0fe3fbf2ae` |
| `Drums-Dry-Vintage-Digital.mp3` | https://web.archive.org/web/20230319012912im_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Dry-Vintage-Digital.mp3 | `452c96901d92250a6ee6d4cc3408fc766dfe6a12` |
| `Drums-Eventide-H3000-P114-Dense-Room-PD12ms-1.8s-Vintage-Digital.mp3` | https://web.archive.org/web/20200320234544id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P114-Dense-Room-PD12ms-1.8s-Vintage-Digital.mp3?_=222 | `e51d52eaee67299c5b8bf8931f58fc2b7cbb8e98` |
| `Drums-Eventide-H3000-P114-Dense-Room-PD24ms-4s-Vintage-Digital.mp3` | https://web.archive.org/web/20200320234600id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P114-Dense-Room-PD24ms-4s-Vintage-Digital.mp3?_=223 | `2f20393ab9c1cecd245a3c6d6e7c990e268f8cd1` |
| `Drums-Eventide-H3000-P114-Dense-Room-PD4ms-0.7s-Vintage-Digital.mp3` | https://web.archive.org/web/20200320234517id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P114-Dense-Room-PD4ms-0.7s-Vintage-Digital.mp3?_=220 | `e72410aa6fc060045af013792ebaf0c44b997649` |
| `Drums-Eventide-H3000-P114-Dense-Room-PD8ms-1.2s-Vintage-Digital.mp3` | https://web.archive.org/web/20200320234532id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P114-Dense-Room-PD8ms-1.2s-Vintage-Digital.mp3?_=221 | `a74d2c57f024d33454f13606306d7f347d9f8fef` |
| `Drums-Eventide-H3000-P193-Room-Of-Doom-Vintage-Digital.mp3` | https://web.archive.org/web/20200320234618id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P193-Room-Of-Doom-Vintage-Digital.mp3?_=224 | `5227a4ea14de2c915fa1d03a127c2e481df17add` |
| `Drums-Eventide-H3000-P213-Dark-Room-1-Vintage-Digital.mp3` | https://web.archive.org/web/20200320234634id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P213-Dark-Room-1-Vintage-Digital.mp3?_=225 | `66139a47f90634c0274a74c7c1d51bd01bb3dc83` |
| `Drums-Eventide-H3000-P213-Dark-Room-2-Vintage-Digital.mp3` | https://web.archive.org/web/20200320234649id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P213-Dark-Room-2-Vintage-Digital.mp3?_=226 | `727e953174fc7a46586c84f94346763696a58359` |
| `Drums-Eventide-H3000-P230-Locker-Room-1-Vintage-Digital.mp3` | https://web.archive.org/web/20200320234702id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P230-Locker-Room-1-Vintage-Digital.mp3?_=227 | `e97d599b7f0afa4f3c4e37da87541549850f1aae` |
| `Drums-Eventide-H3000-P230-Locker-Room-2-Vintage-Digital.mp3` | https://web.archive.org/web/20200320234718id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P230-Locker-Room-2-Vintage-Digital.mp3?_=228 | `dfedefa4cd43f7af1bc8169a453c1fb37cca73ea` |
| `Drums-Eventide-H3000-P248-Small-Room-1-Vintage-Digital.mp3` | https://web.archive.org/web/20200320234739id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P248-Small-Room-1-Vintage-Digital.mp3?_=229 | `915a5d8ba26b2c29f4c0ba6d6cc43d8f45edb789` |
| `Drums-Eventide-H3000-P248-Small-Room-2-Vintage-Digital.mp3` | https://web.archive.org/web/20200320234757id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P248-Small-Room-2-Vintage-Digital.mp3?_=230 | `b3bc2581fd17d7c146aca2a13595bf90fc430bdc` |
| `Drums-Eventide-H3000-P262-Twirling-Room-1-Vintage-Digital.mp3` | https://web.archive.org/web/20200320234820id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P262-Twirling-Room-1-Vintage-Digital.mp3?_=231 | `3debde7c9e4ce3c5022617b49ead1ab93a56cf4c` |
| `Drums-Eventide-H3000-P262-Twirling-Room-2-Vintage-Digital.mp3` | https://web.archive.org/web/20200320234841id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P262-Twirling-Room-2-Vintage-Digital.mp3?_=232 | `6ebc28bbb9b12372656d3ea70445de798cdcccde` |
| `Drums-Eventide-H3000-P278-Flutterous-Room-1-Vintage-Digital.mp3` | https://web.archive.org/web/20200320234858id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P278-Flutterous-Room-1-Vintage-Digital.mp3?_=233 | `fdb33069c5876208927791c880f0d75f5a81bdeb` |
| `Drums-Eventide-H3000-P278-Flutterous-Room-2-Vintage-Digital.mp3` | https://web.archive.org/web/20200320234915id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P278-Flutterous-Room-2-Vintage-Digital.mp3?_=234 | `cd80f258bc4b24f329b672a063daf2468b46c236` |
| `Drums-Eventide-H3000-P282-Marks-Med-Dark-1-Vintage-Digital.mp3` | https://web.archive.org/web/20200320234927id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P282-Marks-Med-Dark-1-Vintage-Digital.mp3?_=235 | `c8673d4b7f7bfb9e238ef1ed70d885cd518b0802` |
| `Drums-Eventide-H3000-P282-Marks-Med-Dark-2-Vintage-Digital.mp3` | https://web.archive.org/web/20200320234942id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P282-Marks-Med-Dark-2-Vintage-Digital.mp3?_=236 | `2c15761b6ca4caf1f6a23442b2c2994b155d60dd` |
| `Drums-Eventide-H3000-P306-Bright-Room-Vintage-Digital.mp3` | https://web.archive.org/web/20200320234958id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P306-Bright-Room-Vintage-Digital.mp3?_=237 | `84d1d0c6589ae0172e91d303131254a5a6934a83` |
| `Drums-Eventide-H3000-P323-Locker-Room-Vintage-Digital.mp3` | https://web.archive.org/web/20200320235041id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P323-Locker-Room-Vintage-Digital.mp3?_=238 | `063ea9cbc1c18590039e1291efe0812ea41d44f3` |
| `Drums-Eventide-H3000-P330-New-House-Vintage-Digital.mp3` | https://web.archive.org/web/20200320235054id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P330-New-House-Vintage-Digital.mp3?_=239 | `8296896aa47ea7519c46708571d243180f7fcbb1` |
| `Drums-Eventide-H3000-P356-Tonal-Room-Vintage-Digital.mp3` | https://web.archive.org/web/20200320235111id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P356-Tonal-Room-Vintage-Digital.mp3?_=240 | `2adf9173b92c3d3a48ced66620af15442b6d7441` |
| `Drums-Eventide-H3000-P368-Accurate-Room-Vintage-Digital.mp3` | https://web.archive.org/web/20200320235125id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P368-Accurate-Room-Vintage-Digital.mp3?_=241 | `c5e4fb742534414ee2a44778dc9be334a373a106` |
| `Drums-Eventide-H3000-P371-Bass-Space-Vintage-Digital.mp3` | https://web.archive.org/web/20200320235139id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P371-Bass-Space-Vintage-Digital.mp3?_=242 | `e9797e6963da53ad966182d45a0bf82078f2903c` |
| `Drums-Eventide-H3000-P381-Double-Space-Vintage-Digital.mp3` | https://web.archive.org/web/20200320235157id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P381-Double-Space-Vintage-Digital.mp3?_=243 | `4fa16cfc6823c9e1e023237e53559dbbc9c7432c` |
| `Drums-Eventide-H3000-P382-Dense-Hall-2-Vintage-Digital.mp3` | https://web.archive.org/web/20200320235212id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P382-Dense-Hall-2-Vintage-Digital.mp3?_=244 | `e6aa4226e24770da7878b8793adb933391006382` |
| `Drums-Eventide-H3000-P387-Drum-Ambience-Vintage-Digital.mp3` | https://web.archive.org/web/20200320235227id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P387-Drum-Ambience-Vintage-Digital.mp3?_=245 | `19f460b7b05cc28e021438f21170d4a58fd455ff` |
| `Drums-Eventide-H3000-P391-Gated-Room-2-Vintage-Digital.mp3` | https://web.archive.org/web/20200320235244id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P391-Gated-Room-2-Vintage-Digital.mp3?_=246 | `2fa8544d503990bedf06b64d8d5925c768d8512c` |
| `Drums-Eventide-H3000-P393-Great-Drumspace-Vintage-Digital.mp3` | https://web.archive.org/web/20200320235300id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P393-Great-Drumspace-Vintage-Digital.mp3?_=247 | `c9847d66d5e96c29eff75eaa0ac0904a15c47bd3` |
| `Drums-Eventide-H3000-P427-Ballad-Snare-PD15ms-Vintage-Digital.mp3` | https://web.archive.org/web/20200320235315id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P427-Ballad-Snare-PD15ms-Vintage-Digital.mp3?_=248 | `3e0fbe69f8ecb70eefabe65f9cce5014d50e893b` |
| `Drums-Eventide-H3000-P432-Dark-Cellar-Vintage-Digital.mp3` | https://web.archive.org/web/20200320235333id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P432-Dark-Cellar-Vintage-Digital.mp3?_=249 | `a8368cafbdca2ae2c97a1b9b67421e9622be1d0e` |
| `Drums-Eventide-H3000-P433-Daves-Place-Vintage-Digital.mp3` | https://web.archive.org/web/20200320235350id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P433-Daves-Place-Vintage-Digital.mp3?_=250 | `8acc62b4fdfe5481eb68e0597920e4819b150cf7` |
| `Drums-Eventide-H3000-P434-Dith-Verb-Vintage-Digital.mp3` | https://web.archive.org/web/20200320235406id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P434-Dith-Verb-Vintage-Digital.mp3?_=251 | `0cf978404f73e20bac8daccf7c80deec132ca750` |
| `Drums-Eventide-H3000-P436-Drunkit-Vintage-Digital.mp3` | https://web.archive.org/web/20200320235422id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P436-Drunkit-Vintage-Digital.mp3?_=252 | `39c21d08c7ff1a902c51a33ec710913690344d4d` |
| `Drums-Eventide-H3000-P439-Duck-Verb-Vintage-Digital.mp3` | https://web.archive.org/web/20200320235437id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P439-Duck-Verb-Vintage-Digital.mp3?_=253 | `36ba735f442d2eca6537e0feec822b82845f225c` |
| `Drums-Eventide-H3000-P442-Fat-Flam-Vintage-Digital.mp3` | https://web.archive.org/web/20200320235451id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P442-Fat-Flam-Vintage-Digital.mp3?_=254 | `8b5fdc7e0c56c920a47a947dc796f0eb4facf446` |
| `Drums-Eventide-H3000-P446-Gated-Kick-Vintage-Digital.mp3` | https://web.archive.org/web/20200320235509id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P446-Gated-Kick-Vintage-Digital.mp3?_=255 | `d8c4720e6c73451298aa8d26619b2dbc2dcd723d` |
| `Drums-Eventide-H3000-P447-Gated-Snare-2-Vintage-Digital.mp3` | https://web.archive.org/web/20200320235531id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P447-Gated-Snare-2-Vintage-Digital.mp3?_=256 | `a1dcf162ca3619d535a2258cdbeca5e1f6d408d8` |
| `Drums-Eventide-H3000-P450-Hat-Room-1-Vintage-Digital.mp3` | https://web.archive.org/web/20200320235550id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P450-Hat-Room-1-Vintage-Digital.mp3?_=257 | `9862bf9baa3faee10f6e5024809a04777db8d590` |
| `Drums-Eventide-H3000-P450-Hat-Room-2-Vintage-Digital.mp3` | https://web.archive.org/web/20200320235608id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P450-Hat-Room-2-Vintage-Digital.mp3?_=258 | `e56116f81c8be1e77e658b6cd56d72e8ae810a1a` |
| `Drums-Eventide-H3000-P457-Kit-Flanger-1-Vintage-Digital.mp3` | https://web.archive.org/web/20200320235624id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P457-Kit-Flanger-1-Vintage-Digital.mp3?_=259 | `123e8745601e6203e9e0f99274aad604fa4d3302` |
| `Drums-Eventide-H3000-P457-Kit-Flanger-2-Vintage-Digital.mp3` | https://web.archive.org/web/20200320235645id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P457-Kit-Flanger-2-Vintage-Digital.mp3?_=260 | `570d69d8fdab4363871cacb988e9ad2209f190c6` |
| `Drums-Eventide-H3000-P458-Lexy-Room-1-Vintage-Digital.mp3` | https://web.archive.org/web/20200320235702id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P458-Lexy-Room-1-Vintage-Digital.mp3?_=261 | `67cec01c25c49228ca263b2e201066c172d449c3` |
| `Drums-Eventide-H3000-P458-Lexy-Room-2-Vintage-Digital.mp3` | https://web.archive.org/web/20200320235718id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P458-Lexy-Room-2-Vintage-Digital.mp3?_=262 | `852712b0ae316356dadc782190ce26df42447748` |
| `Drums-Eventide-H3000-P459-Lite-Room-1-Vintage-Digital.mp3` | https://web.archive.org/web/20200320235733id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P459-Lite-Room-1-Vintage-Digital.mp3?_=263 | `ea476ece418ea973a772d35d4cf06e9adbdfb381` |
| `Drums-Eventide-H3000-P459-Lite-Room-2-Vintage-Digital.mp3` | https://web.archive.org/web/20200320235748id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P459-Lite-Room-2-Vintage-Digital.mp3?_=264 | `9f8494bde1b9688c4f8f67c503f975c98c6cbb11` |
| `Drums-Eventide-H3000-P460-Long-Room-1-Vintage-Digital.mp3` | https://web.archive.org/web/20200320235804id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P460-Long-Room-1-Vintage-Digital.mp3?_=265 | `73a16190cbefedd5211a0780421506bb46936dd0` |
| `Drums-Eventide-H3000-P460-Long-Room-2-Vintage-Digital.mp3` | https://web.archive.org/web/20200320235823id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P460-Long-Room-2-Vintage-Digital.mp3?_=266 | `44572fe5d316ca25afc901c1d1bcb8ab0a25c30f` |
| `Drums-Eventide-H3000-P476-Short-Room-1-Vintage-Digital.mp3` | https://web.archive.org/web/20200320235839id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P476-Short-Room-1-Vintage-Digital.mp3?_=267 | `7afe869ee0870d7006081911f8603ff9182e58fe` |
| `Drums-Eventide-H3000-P476-Short-Room-2-Vintage-Digital.mp3` | https://web.archive.org/web/20200320235855id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P476-Short-Room-2-Vintage-Digital.mp3?_=268 | `4d12a6a029d4a7d879597c45ed38ccc4ca792573` |
| `Drums-Eventide-H3000-P478-Small-Tiled-Room-1-Vintage-Digital.mp3` | https://web.archive.org/web/20200320235911id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P478-Small-Tiled-Room-1-Vintage-Digital.mp3?_=269 | `ed3a1f647dbf098f0ee6f30914f88070b8cba9b6` |
| `Drums-Eventide-H3000-P478-Small-Tiles-Room-2-Vintage-Digital.mp3` | https://web.archive.org/web/20200320235926id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P478-Small-Tiles-Room-2-Vintage-Digital.mp3?_=270 | `f8f38b2babea614d5424ac0c4792fcf40a3082e5` |
| `Drums-Eventide-H3000-P555-Ambience-1-Vintage-Digital.mp3` | https://web.archive.org/web/20200320235941id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P555-Ambience-1-Vintage-Digital.mp3?_=271 | `4b5f5c514ad5012ffd80d71d41b99134978dae12` |
| `Drums-Eventide-H3000-P555-Ambience-2-Vintage-Digital.mp3` | https://web.archive.org/web/20200320235956id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P555-Ambience-2-Vintage-Digital.mp3?_=272 | `ce3641e3f7858b740a0cefdfc20b8dd9ec135e16` |
| `Drums-Eventide-H3000-P562-Drum-Ambience-Vintage-Digital.mp3` | https://web.archive.org/web/20200321000017id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P562-Drum-Ambience-Vintage-Digital.mp3?_=273 | `281d38f306511e2b1781f7ae85aff1da6840c941` |
| `Drums-Eventide-H3000-P563-Empty-Closet-2-Vintage-Digital.mp3` | https://web.archive.org/web/20200320234447id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P563-Empty-Closet-2-Vintage-Digital.mp3?_=218 | `970eb42e7c1e63e05086daa899131ca56abecb35` |
| `Drums-Eventide-H3000-P563-Empty-Closet-Vintage-Digital.mp3` | https://web.archive.org/web/20200321000034id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P563-Empty-Closet-Vintage-Digital.mp3?_=274 | `6038688b6ddb8cbd0ef2618317056732ccfa079a` |
| `Drums-Eventide-H3000-P78-Guitar-Room-Vintage-Digital.mp3` | https://web.archive.org/web/20200320234500id_/https://www.vintagedigital.com.au/wp-content/uploads/Drums-Eventide-H3000-P78-Guitar-Room-Vintage-Digital.mp3?_=219 | `308d5e8cd7c9f9f10c3e6f0347ddde8febcada4b` |
| `Eventide-H3000-Guitars-P15-Hammer-Gud.mp3` | https://web.archive.org/web/20200320233252id_/https://www.vintagedigital.com.au/wp-content/uploads/Eventide-H3000-Guitars-P15-Hammer-Gud.mp3?_=186 | `1e3b9a998e6d5d5bb38a549b5c4c47a0dcc316b9` |
| `Eventide-H3000-Guitars-P152-3-plus-of-me.mp3` | https://web.archive.org/web/20200320233316id_/https://www.vintagedigital.com.au/wp-content/uploads/Eventide-H3000-Guitars-P152-3-plus-of-me.mp3?_=187 | `be01da0382761af74954193becdf3e1fa96337b5` |
| `Eventide-H3000-Guitars-P171-Flesh-4-Fantasy.mp3` | https://web.archive.org/web/20230319013055id_/https://www.vintagedigital.com.au/wp-content/uploads/Eventide-H3000-Guitars-P171-Flesh-4-Fantasy.mp3?_=10 | `db327f8bd89ae54bad6d0f2ccbb8472e46772d8f` |
| `Eventide-H3000-Guitars-P214-Death-Flanger.mp3` | https://web.archive.org/web/20230319013107id_/https://www.vintagedigital.com.au/wp-content/uploads/Eventide-H3000-Guitars-P214-Death-Flanger.mp3?_=11 | `8298321c1e61862479c1953dd5400ab23e83362c` |
| `Eventide-H3000-Guitars-P217-Dual-H910s.mp3` | https://web.archive.org/web/20230319013123id_/https://www.vintagedigital.com.au/wp-content/uploads/Eventide-H3000-Guitars-P217-Dual-H910s.mp3?_=12 | `eb503d71c0a6ac9c82189a33a643633357b4b1ad` |
| `Eventide-H3000-Guitars-P231-Micro-Pitch-Shift.mp3` | https://web.archive.org/web/20230319013134id_/https://www.vintagedigital.com.au/wp-content/uploads/Eventide-H3000-Guitars-P231-Micro-Pitch-Shift.mp3?_=13 | `fe25856266b8d822388ffe4601987a577ac61747` |
| `Eventide-H3000-Guitars-P246-Shimmerish.mp3` | https://web.archive.org/web/20230319013147id_/https://www.vintagedigital.com.au/wp-content/uploads/Eventide-H3000-Guitars-P246-Shimmerish.mp3?_=14 | `a27de4c6b6cd8656080242101a528f6399b89987` |
| `Eventide-H3000-Guitars-P306-Bright-Room.mp3` | https://web.archive.org/web/20230319013156id_/https://www.vintagedigital.com.au/wp-content/uploads/Eventide-H3000-Guitars-P306-Bright-Room.mp3?_=15 | `797509b2332a6152d63789cd9f0180ebb1a702da` |
| `Eventide-H3000-Guitars-P423-Vocal-Doubler.mp3` | https://web.archive.org/web/20200319040332id_/https://www.vintagedigital.com.au/wp-content/uploads/Eventide-H3000-Guitars-P423-Vocal-Doubler.mp3?_=10 | `e1e50aeb80e4f7ed5f62018cd707239870d02773` |
| `Eventide-H3000-Guitars-P515-Magic-Air.mp3` | https://web.archive.org/web/20200319040353id_/https://www.vintagedigital.com.au/wp-content/uploads/Eventide-H3000-Guitars-P515-Magic-Air.mp3?_=11 | `6b297fe778a7a51deec461cdbfa1a4932e603de8` |
| `Eventide-H3000-Guitars-P519-Micro-Pitch-Shift.mp3` | https://web.archive.org/web/20200319040416id_/https://www.vintagedigital.com.au/wp-content/uploads/Eventide-H3000-Guitars-P519-Micro-Pitch-Shift.mp3?_=12 | `4e835b3cfc773d082ffc7286ffc7c298c17f9097` |
| `Eventide-H3000-Guitars-P578-Bobs-Room.mp3` | https://web.archive.org/web/20200319040436id_/https://www.vintagedigital.com.au/wp-content/uploads/Eventide-H3000-Guitars-P578-Bobs-Room.mp3?_=13 | `7ff6efaecda2c3c85471ad9c49403927f9b66ba9` |
| `Eventide-H3000-Guitars-P581-Canyon.mp3` | https://web.archive.org/web/20200319040455id_/https://www.vintagedigital.com.au/wp-content/uploads/Eventide-H3000-Guitars-P581-Canyon.mp3?_=14 | `f7bacf42e7db00a6f3bb31c97eea13ecbbcbf4f9` |
| `Eventide-H3000-Guitars-P642-Crystal-Echoes.mp3` | https://web.archive.org/web/20200319040516id_/https://www.vintagedigital.com.au/wp-content/uploads/Eventide-H3000-Guitars-P642-Crystal-Echoes.mp3?_=15 | `f91d98060af40567b2daa1ad41ecfd8fa9030a70` |
| `Eventide-H3000-Guitars-P652-Pyscho-Panner.mp3` | https://web.archive.org/web/20200319040536id_/https://www.vintagedigital.com.au/wp-content/uploads/Eventide-H3000-Guitars-P652-Pyscho-Panner.mp3?_=16 | `a368faca285a6a71b5d158a10505e961dd382be9` |
| `Eventide-H3000-Guitars-P700-Air.mp3` | https://web.archive.org/web/20200319040600id_/https://www.vintagedigital.com.au/wp-content/uploads/Eventide-H3000-Guitars-P700-Air.mp3?_=17 | `300b3ec1b17a7f89992435ca1809f0208bc727ce` |
| `Eventide-H3000-Guitars-P708-Big-And-Long.mp3` | https://web.archive.org/web/20200319040628id_/https://www.vintagedigital.com.au/wp-content/uploads/Eventide-H3000-Guitars-P708-Big-And-Long.mp3?_=18 | `2789766f67e973156e26b7d8eec892e61db98fbe` |
| `Eventide-H3000-Guitars-P709-Big-Chorus-Room.mp3` | https://web.archive.org/web/20200319040650id_/https://www.vintagedigital.com.au/wp-content/uploads/Eventide-H3000-Guitars-P709-Big-Chorus-Room.mp3?_=19 | `02bf79829ed859791732bdff8195549222a185dc` |
| `Eventide-H3000-Guitars-P712-Boune-Verb.mp3` | https://web.archive.org/web/20200319040713id_/https://www.vintagedigital.com.au/wp-content/uploads/Eventide-H3000-Guitars-P712-Boune-Verb.mp3?_=20 | `fb0a58064eba014e33c630b6eba5e4e4eb6ad555` |
| `Eventide-H3000-Guitars-P716-Deathless-Room.mp3` | https://web.archive.org/web/20200320234057id_/https://www.vintagedigital.com.au/wp-content/uploads/Eventide-H3000-Guitars-P716-Deathless-Room.mp3?_=205 | `fbe1f8ffe9be87251201d015f40dfdb60b2d9580` |
| `Eventide-H3000-Guitars-P717-Delay-to-Wash.mp3` | https://web.archive.org/web/20200320234118id_/https://www.vintagedigital.com.au/wp-content/uploads/Eventide-H3000-Guitars-P717-Delay-to-Wash.mp3?_=206 | `0c856a49cae2f304a2e72f6d096a91ade107835c` |
| `Eventide-H3000-Guitars-P718-Echo-Bound.mp3` | https://web.archive.org/web/20200320234141id_/https://www.vintagedigital.com.au/wp-content/uploads/Eventide-H3000-Guitars-P718-Echo-Bound.mp3?_=207 | `80db5459fe57df8919fa6e04b5db414283418d86` |
| `Eventide-H3000-Guitars-P719-Endless-Cave.mp3` | https://web.archive.org/web/20200320234206id_/https://www.vintagedigital.com.au/wp-content/uploads/Eventide-H3000-Guitars-P719-Endless-Cave.mp3?_=208 | `d6c130784b94b8977996996af86b6d9d294efc89` |
| `Eventide-H3000-Guitars-P720-Ez-Chorus.mp3` | https://web.archive.org/web/20200320234227id_/https://www.vintagedigital.com.au/wp-content/uploads/Eventide-H3000-Guitars-P720-Ez-Chorus.mp3?_=209 | `5545ff64f1b814856b7d1b5aa9559f73167b2e31` |
| `Eventide-H3000-Guitars-P723-Heaven.mp3` | https://web.archive.org/web/20200320234249id_/https://www.vintagedigital.com.au/wp-content/uploads/Eventide-H3000-Guitars-P723-Heaven.mp3?_=210 | `36a0db17e7d600f8424f9f86779da8704c22b2f7` |
| `Eventide-H3000-Guitars-P723-Hell.mp3` | https://web.archive.org/web/20200320234310id_/https://www.vintagedigital.com.au/wp-content/uploads/Eventide-H3000-Guitars-P723-Hell.mp3?_=211 | `4d6694117b4b03984c5913abce1d211529d3c4aa` |
| `Eventide-H3000-Guitars-P725-Hexa-Chorus.mp3` | https://web.archive.org/web/20200320234331id_/https://www.vintagedigital.com.au/wp-content/uploads/Eventide-H3000-Guitars-P725-Hexa-Chorus.mp3?_=212 | `df6e2466cde34797f19e9db89811935716205438` |
| `Guitar-Dry-Vintage-Digital.mp3` | https://web.archive.org/web/20230319012912im_/https://www.vintagedigital.com.au/wp-content/uploads/Guitar-Dry-Vintage-Digital.mp3 | `ae8601b2b9f8fbe4584f27324e462a8f9c98afda` |
| `Vocals-Dry-Vintage-Digital.mp3` | https://web.archive.org/web/20230319012912im_/https://www.vintagedigital.com.au/wp-content/uploads/Vocals-Dry-Vintage-Digital.mp3 | `2dd2d220c422d7926d82e500c25caa38050c86e6` |
| `Vocals-Eventide-H3000-Flesh-4-Fantasy-Vintage-Digital.mp3` | https://web.archive.org/web/20200320234418id_/https://www.vintagedigital.com.au/wp-content/uploads/Vocals-Eventide-H3000-Flesh-4-Fantasy-Vintage-Digital.mp3?_=215 | `654be958f59ab63c159773f6724d643abbbbac95` |
| `Vocals-Eventide-H3000-Warm-Hall-2.6s-PD30ms-Vintage-Digital.mp3` | https://web.archive.org/web/20230319012958id_/https://www.vintagedigital.com.au/wp-content/uploads/Vocals-Eventide-H3000-Warm-Hall-2.6s-PD30ms-Vintage-Digital.mp3?_=2 | `631b7ea5b253dca809f45729c46a5c49d01a839e` |

Other free recordings of real units (YouTube demos with program numbers, none with a dry pass of
the same take except Vintage Digital's own video) are listed in `reference/recordings.md`. We
didn't download them.

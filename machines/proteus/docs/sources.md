# Sources

Every file used, with its SHA1. Copies are kept in the private folder.

## Documents

| File | From | SHA1 |
|---|---|---|
| proteus1_schematics.pdf | Proteus/1 and XR schematics (E-mu doc SK116, rev D, 1989-06-02) | 83ce99278e859c08b31aac2a1fce39010129c2da |
| tech_manual.pdf | Proteus technical manual (E-mu, 1989) | 1fb6ae0bb51931f6e2bed7c9b35012745ef360ef |
| proteus_manual.pdf | Proteus operation manual (E-mu) | 2098bd38854d1a7f63386115398371ff7969e92b |
| lsi_registers.txt | EPREP's notes on the sound chip's registers | 8e23839b8b468e023c1199211fdeba6387f17fcb |
| emu68k.cpp | MAME `src/mame/emusys/emu68k.cpp` (BSD-3, AJR and Grant McNaught), commit 130863dd | c187becf20f8603512fe59873043ab1068899b4d |
| proteus_snd.cpp, proteus_snd.h | MAME `src/mame/emusys/proteus_snd.*` (BSD-3, Grant McNaught), merged 2026-11-26 | b694410750f940f8009ecafb1f7e02be2fe55615, f354c8e82d4d5f9dd38597868adebd3510bc61dd |
| US 5,111,727 | E-mu's patent on the interpolating sample player (Rossum, filed 1990-01-05) | - |

## ROMs

MAME's `proteusxr` set, firmware v2.30 (BIOS `v230`) and the Proteus/1 wave set (EPREP's dump).

| File | Size | SHA1 | What |
|---|---|---|---|
| ip486_901101.ic38 | 64 KB | 7e8f6474545bf24e6af318db4cd573ad05c66cbb | firmware v2.30, high bytes |
| ip485_901101.ic37 | 64 KB | bcd668ac2c5ffbf43dc1c50a3bbd85a87b537845 | firmware v2.30, low bytes |
| ip402_b0msb.bin | 512 KB | edb714212bce3a84d5b76abbff1ac4af2961a42a | waves, bank 0 high bytes |
| ip382_b0lsb.bin | 512 KB | 5eacb2208e254043676de685b545d8f17f284f5c | waves, bank 0 low bytes |
| ip403_b1msb.bin | 512 KB | 7ff5eb2c83ea45f33b9fc8983f94b8cf7cca4d4c | waves, bank 1 high bytes |
| ip383_b1lsb.bin | 512 KB | c3abe07987703fe4a19f27de40ca10ae3cf6b706 | waves, bank 1 low bytes |
| ip404_b2msb.bin | 512 KB | a1c02c379d97faac2680507244b863fc3730d069 | waves, bank 2 high bytes |
| ip384_b2lsb.bin | 512 KB | c246851b97e13fdd057fcfe0fbe6af7016a22e07 | waves, bank 2 low bytes |
| ip405_b3msb.bin | 512 KB | 66361832d6f9a160f49068e0730a80ae65b85fe3 | waves, bank 3 high bytes |
| ip385_b3lsb.bin | 512 KB | 4d662ac18bc2bd8f5fdeb45124b48a62e0ac5489 | waves, bank 3 low bytes |
| hd44780_a00.bin | 4 KB | 65cf075a988cdcbb316b9afdd0529b374a1a65ec | the LCD module's HD44780 character ROM (MAME) |
| ip705.bin | 512 KB | 35c2ee0fafa9bf99643a34a610a8ab0b32a0f42d | expansion waves, bank 0 high bytes (MAME's `proteusxrpl`) |
| ip505.bin | 512 KB | e7c587010713bd911b9805c8616e1e920c4307e1 | expansion waves, bank 0 low bytes (MAME's `proteusxrpl`) |
| ip706.bin | 512 KB | f02a46f2bbfa928356a0c4521b021f9fa38049b1 | expansion waves, bank 1 high bytes (MAME's `proteusxrpl`) |
| ip506.bin | 512 KB | 4eb67d722c064d66ab1604ffb9ffe02b039dfcd9 | expansion waves, bank 1 low bytes (MAME's `proteusxrpl`) |
| ip707.bin | 512 KB | 1d10905cad823d340cfa5ceec1b3ade323f2bc31 | expansion waves, bank 2 high bytes (MAME's `proteusxrpl`) |
| ip507.bin | 512 KB | 316df7f76b48f17b49b4397268a9c7021c84ed12 | expansion waves, bank 2 low bytes (MAME's `proteusxrpl`) |
| ip708.bin | 512 KB | 18fc57153bf69e854efa0c48f4fcec0b62c73654 | expansion waves, bank 3 high bytes (MAME's `proteusxrpl`) |
| ip508.bin | 512 KB | 54571ee9b4c1992172a94557cf8e9c4b74fef0d4 | expansion waves, bank 3 low bytes (MAME's `proteusxrpl`) |

## Code

| What | From | Licence |
|---|---|---|
| 68000 core | Moira (Dirk W. Hoffmann), https://github.com/dirkwhoffmann/Moira | MIT |
| HD44780 | `machines/dx7/core/hd44780.*` | the project's |

## Recordings (free)

The Proteus/1 has no effects, so its recordings are dry unless the recorder added some.

| What | From |
|---|---|
| About 20 single-preset clips and the factory demo (piano, organ, strings, choir, flute, harpsichord, vibraphone, pads, drums, FX) | https://www.polynominal.com/emu-proteus/index.html |
| The factory demo sequence | https://synthmania.com/proteus_1.htm |
| YouTube preset demos of Proteus/1 XR units | searched per accuracy round |

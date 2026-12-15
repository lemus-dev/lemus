# Fonts

The LA-2A's legends (GAIN, PEAK REDUCTION, the meter selector's positions, POWER) are screen-printed
capitals in a geometric sans. The view stands in **URW Gothic** (URW++, the ITC Avant Garde design),
each legend fitted to its measured ink box (`plugin/PanelData.h`, `kLegends`): **Demi** for the
panel's legends, the knobs' numbers and the rear's print, whose strokes are 0.18 of the capitals'
height (0.69 mm in GAIN's 3.9; Book's are about half that, UX round 3), and **Book** for the meter's
face. The bar and the key list use IBM Plex Mono (`third_party/fonts`).

The URW base 35 fonts are AGPL-3.0, Lemus's own licence (with an exception for embedding in
PostScript and PDF documents).

| File | Source | SHA1 |
|---|---|---|
| `URWGothic-Book.ttf` | https://raw.githubusercontent.com/ArtifexSoftware/urw-base35-fonts/20200910/fonts/URWGothic-Book.ttf | 7a2f23ed661fe7dcb8d9d293847195d6555162b6 |
| `URWGothic-Demi.ttf` | https://raw.githubusercontent.com/ArtifexSoftware/urw-base35-fonts/20200910/fonts/URWGothic-Demi.ttf | 91e91eebb48166309971d3a45eee1040c7670b11 |
| `COPYING-urw-base35.txt` | https://raw.githubusercontent.com/ArtifexSoftware/urw-base35-fonts/20200910/COPYING (AGPL-3.0 text) | 78e50e186b04c8fe1defaa098f1c192181b3d837 |
| `LICENSE-urw-base35.txt` | https://raw.githubusercontent.com/ArtifexSoftware/urw-base35-fonts/20200910/LICENSE (the licence and its exception) | bfb6d621b392371ea69ff0ea26ec09e12581555b |

Tag `20200910` of github.com/ArtifexSoftware/urw-base35-fonts, fetched 2026-11-25 (Demi 2026-12-15). Copyright 2014
(URW)++ Design & Development. Unmodified.

#!/usr/bin/env python3
"""Each hit, the plugin against the real unit: the A/B scenes' renders (lemus-render), compared around
every onset in the input (its 5 ms level 12 dB over the 20 ms before, above -30 dBFS, 250 ms apart).
For each scene: ours minus real in windows from 20 ms before the hit to 320 ms after (dB, median over
the scene's hits, after a 100 Hz high-pass), and the gain's swing at the hit, which is what a 10 ms
envelope or a whole-file level hides: how far the gain falls from the 20 ms before the hit to the
5-20 ms after it, the real unit's and ours.

    onsets.py RENDERS [--scenes DIR]

RENDERS holds <scene>-lemus.wav and <scene>-signaltrain.wav for each scene in DIR
(private/reference/scenes/signaltrain by default).
"""
import argparse
import glob
import json
import os

import numpy as np
import soundfile as sf
from scipy.signal import butter, sosfilt

HERE = os.path.dirname(os.path.abspath(__file__))
WINS = [(-20, 0), (0, 5), (5, 10), (10, 20), (20, 40), (40, 80), (80, 160), (160, 320)]


def db(x):
    return 10 * np.log10(np.mean(x ** 2) + 1e-20)


def mono(x):
    return x[:, 0] if x.ndim > 1 else x


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("renders")
    ap.add_argument("--scenes", default=os.path.join(HERE, "../../private/reference/scenes/signaltrain"))
    a = ap.parse_args()
    print("scene                      hits  " + " ".join(f"{x:>4}..{y:<4}" for x, y in WINS) + "  swing: real  ours  (dB)")
    worst = 0.0
    for path in sorted(glob.glob(os.path.join(a.scenes, "*.json"))):
        sc = json.load(open(path))
        name = sc["name"]
        ours, real = (os.path.join(a.renders, f"{name}-{k}.wav") for k in ("lemus", "signaltrain"))
        if not (os.path.exists(ours) and os.path.exists(real)):
            continue
        x, sr = sf.read(os.path.join(a.scenes, sc["input"]))
        u, _ = sf.read(ours)
        r, _ = sf.read(real)
        x, u, r = mono(x), mono(u), mono(r)
        n = min(len(x), len(u), len(r))
        hp = butter(2, 100, "high", fs=sr, output="sos")
        fx, fu, fr = (sosfilt(hp, v[:n]) for v in (x, u, r))
        ms = lambda t: int(t * sr / 1000)
        w, hits, last = ms(5), [], -1e9
        for at in range(sr, n - ms(400), w):
            if at - last < sr // 4:
                continue
            now = db(fx[at:at + w])
            if now > -30 and now - db(fx[at - 4 * w:at]) >= 12:
                hits.append(at)
                last = at
        if not hits:
            print(f"{name:26s}    0")
            continue
        level = db(fu) - db(fr)  # the whole file's difference, taken out of the windows
        rows, sreal, sours = [], [], []
        for at in hits:
            rows.append([db(fu[at + ms(p):at + ms(q)]) - db(fr[at + ms(p):at + ms(q)]) - level for p, q in WINS])
            gain = lambda y, p, q: db(y[at + ms(p):at + ms(q)]) - db(fx[at + ms(p):at + ms(q)])
            sreal.append(gain(fr, -20, 0) - gain(fr, 5, 20))
            sours.append(gain(fu, -20, 0) - gain(fu, 5, 20))
        m = np.median(np.array(rows), 0)
        worst = max(worst, float(np.max(np.abs(m))))
        print(f"{name:26s} {len(hits):4d}  " + " ".join(f"{v:+9.1f}" for v in m) + f"  {np.median(sreal):11.1f} {np.median(sours):5.1f}")
    print(f"largest window difference {worst:.1f} dB")


if __name__ == "__main__":
    main()

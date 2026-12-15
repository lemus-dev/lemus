#!/usr/bin/env python3
"""Cuts the SignalTrain LA-2A pairs (private/reference/signaltrain/extracted, research.md) into short
excerpts for the cell fit (tools/fit/la2afit.cpp): each excerpt is a pre-roll (the cell's memory warms
up on the audio before it, not scored) and a scored part, input and target as float WAVs, listed in
manifest.txt as: mode peak preroll_samples input.wav target.wav.

    extract.py [--modes 0,1] [--peaks 0,25,40,55,70,85,100]

Modes: SignalTrain's Comp/Limit switch, 0 and 1 (1 taken as Limit, R7 in: research.md).
"""
import argparse
import os
import re

import numpy as np
from scipy.io import wavfile

HERE = os.path.dirname(os.path.abspath(__file__))
DATA = os.path.join(HERE, "../../private/reference/signaltrain/extracted/SignalTrain_LA2A_Dataset_1.1")
OUT = os.path.join(HERE, "../../private/reference/signaltrain/fit")
RATE = 44100
# (pre-roll start, scored start, scored end) in seconds of the 3c stimulus (the same 20 minutes in
# every file), from its loudness profile: music; a rise into a loud synthetic passage; a loud passage
# that stops dead (the release after minutes of reduction); quiet into loud (the attack); loud into
# music again.
SEGMENTS = [(34, 40, 58), (254, 260, 278), (319, 325, 343), (544, 550, 568), (1074, 1080, 1098)]


def files():
    found = {}
    for d in ("Train", "Val", "Test"):
        for f in os.listdir(os.path.join(DATA, d)):
            m = re.match(r"target_(\d+)_LA2A_3c__(\d)__(\d+)\.wav", f)
            if m:
                n, mode, peak = int(m.group(1)), int(m.group(2)), int(m.group(3))
                found.setdefault((mode, peak), (n, os.path.join(DATA, d, f)))
    inputs = {}
    for d in ("Train", "Val", "Test"):
        for f in os.listdir(os.path.join(DATA, d)):
            m = re.match(r"input_(\d+)_\.wav", f)
            if m:
                inputs[int(m.group(1))] = os.path.join(DATA, d, f)
    return {k: (inputs[n], t) for k, (n, t) in found.items() if n in inputs}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--modes", default="0,1")
    ap.add_argument("--peaks", default="0,25,40,55,70,85,100")
    a = ap.parse_args()
    os.makedirs(OUT, exist_ok=True)
    pairs = files()
    lines = []
    for mode in [int(m) for m in a.modes.split(",")]:
        for peak in [int(p) for p in a.peaks.split(",")]:
            if (mode, peak) not in pairs:
                print("missing", mode, peak)
                continue
            ip, tp = pairs[(mode, peak)]
            _, x = wavfile.read(ip, mmap=True)
            _, y = wavfile.read(tp, mmap=True)
            for k, (p0, s0, s1) in enumerate(SEGMENTS):
                a0, a1 = p0 * RATE, s1 * RATE
                xi = os.path.join(OUT, f"m{mode}_p{peak:03d}_s{k}_in.wav")
                yi = os.path.join(OUT, f"m{mode}_p{peak:03d}_s{k}_out.wav")
                wavfile.write(xi, RATE, np.asarray(x[a0:a1], np.float32))
                wavfile.write(yi, RATE, np.asarray(y[a0:a1], np.float32))
                lines.append(f"{mode} {peak} {(s0 - p0) * RATE} {os.path.basename(xi)} {os.path.basename(yi)}")
    with open(os.path.join(OUT, "manifest.txt"), "w") as f:
        f.write("\n".join(lines) + "\n")
    print(len(lines), "excerpts in", OUT)


if __name__ == "__main__":
    main()

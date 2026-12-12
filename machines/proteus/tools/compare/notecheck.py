#!/usr/bin/env python3
"""Finds the notes of an A/B scene that the recording doesn't play: each note's first 200 ms at its
own pitch (harmonics 1-3, a semitone wide), ours against the recording's, level-matched over the
whole scene. A note the transcription got wrong stands far over the recording there.

    notecheck.py SCENE.json OURS.wav [--drop DB]

OURS.wav is lemus-render's render of the scene's plugin source. --drop DB rewrites the scene
without the notes more than DB over the recording (and prints them).
"""
import argparse
import json
import os

import numpy as np
import soundfile as sf
from scipy import signal

ap = argparse.ArgumentParser()
ap.add_argument('scene')
ap.add_argument('ours')
ap.add_argument('--drop', type=float)
a = ap.parse_args()

S = json.load(open(a.scene))
here = os.path.dirname(os.path.abspath(a.scene))
rec_path = next(os.path.join(here, s['audio']) for s in S['sources'] if 'audio' in s)
rec, r = sf.read(rec_path)
ours, r2 = sf.read(a.ours)
assert r == r2
n = min(len(rec), len(ours))
rec, ours = rec[:n].mean(1), ours[:n].mean(1)
g = np.sqrt(np.mean(rec ** 2) / max(np.mean(ours ** 2), 1e-20))
ours = ours * g
f, t, R = signal.stft(rec, r, nperseg=4096, noverlap=4096 - 480)
_, _, O = signal.stft(ours, r, nperseg=4096, noverlap=4096 - 480)
R, O = np.abs(R) ** 2, np.abs(O) ** 2
spb = S['bpm'] / 60.0
bad = []
for i, nt in enumerate(S['notes']):
    t0 = nt['at'] / spb
    k0, k1 = np.searchsorted(t, t0 + 0.01), np.searchsorted(t, t0 + 0.21)
    f0 = 440 * 2 ** ((nt['note'] - 69) / 12)
    m = np.zeros(len(f), bool)
    for h in (1, 2, 3):
        m |= (f > f0 * h * 2 ** (-1 / 24)) & (f < f0 * h * 2 ** (1 / 24))
    if not m.any() or k1 <= k0:
        continue
    er = R[m, k0:k1].sum() + 1e-20
    eo = O[m, k0:k1].sum() + 1e-20
    d = 10 * np.log10(eo / er)
    if d > (a.drop if a.drop is not None else 12):
        bad.append((i, d))
        print('  note %3d at %6.3f s, key %3d vel %3d: ours %+5.1f dB over the recording at its pitch' % (i, t0, nt['note'], nt['vel'], d))
print('%s: %d of %d notes over' % (os.path.basename(a.scene), len(bad), len(S['notes'])))
if a.drop is not None and bad:
    drop = {i for i, _ in bad}
    S['notes'] = [nt for i, nt in enumerate(S['notes']) if i not in drop]
    json.dump(S, open(a.scene, 'w'), indent=1)

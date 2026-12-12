#!/usr/bin/env python3
"""Renders one preset's notes for transcribe.py: every note from LO to HI at one velocity, each
alone, through proteusrun.

    templates.py BUILD_DIR ROM_DIR PRESET OUT.npz [--lo 24] [--hi 96] [--vel 100] [--hold 1.2]

OUT.npz holds the render (mono and stereo, 44.1 kHz), each note's onset time in it and the notes.
Run with a venv that has numpy and soundfile.
"""
import argparse
import os
import subprocess
import tempfile

import numpy as np
import soundfile as sf

ap = argparse.ArgumentParser()
ap.add_argument('build')
ap.add_argument('roms')
ap.add_argument('preset', type=int)
ap.add_argument('out')
ap.add_argument('--lo', type=int, default=24)
ap.add_argument('--hi', type=int, default=96)
ap.add_argument('--vel', type=int, default=100)
ap.add_argument('--hold', type=float, default=1.2)
ap.add_argument('--gap', type=float, default=0.6)
a = ap.parse_args()

start = 3.0
notes = list(range(a.lo, a.hi + 1))
step = a.hold + a.gap
# MIDI reaches presets 0-127; past them proteusrun turns the knob (--preset)
lines = ['2.6 midi c0%02x' % a.preset] if a.preset < 128 else []
PICK = [] if a.preset < 128 else ['--preset', str(a.preset)]
for i, n in enumerate(notes):
    t = start + i * step
    lines.append('%.4f midi 90%02x%02x' % (t, n, a.vel))
    lines.append('%.4f midi 80%02x40' % (t + a.hold, n))
seconds = start + len(notes) * step + 0.5
with tempfile.TemporaryDirectory() as tmp:
    ev = os.path.join(tmp, 'ev.txt')
    open(ev, 'w').write('\n'.join(lines) + '\n')
    wav = os.path.join(tmp, 'out.wav')
    subprocess.run([os.path.join(a.build, 'proteusrun'), '--roms', a.roms, '--seconds', str(seconds), '--rate', '44100',
                    '--events', ev, '--wav', wav] + PICK, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    x, r = sf.read(wav)
# the onset each note actually has: the first sample 40 dB under the note's peak after its note-on
onsets = []
for i, n in enumerate(notes):
    t = start + i * step
    s, e = int((t - 0.05) * r), int((t + 0.25) * r)
    seg = np.abs(x[s:e]).max(1)
    pk = seg.max()
    k = np.argmax(seg > pk * 0.01) if pk > 0 else 0
    onsets.append((s + k) / r)
np.savez_compressed(a.out, x=x.astype(np.float32), rate=r, notes=np.array(notes), onsets=np.array(onsets),
                    noteon=np.array([start + i * step for i in range(len(notes))]), hold=a.hold, vel=a.vel, preset=a.preset)
lat = np.median(np.array(onsets) - np.array([start + i * step for i in range(len(notes))]))
print('%s: %d notes, note-on to sound %.1f ms (median)' % (a.out, len(notes), lat * 1000))

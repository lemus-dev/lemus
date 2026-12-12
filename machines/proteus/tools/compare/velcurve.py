#!/usr/bin/env python3
"""A preset's level against velocity, for transcribe.py --vel-curve: notes NOTES at velocities 8
to 127 through proteusrun, each one's attack (150 ms, as transcribe.py fits it) against velocity
100's, in dB.

    velcurve.py BUILD_DIR ROM_DIR PRESET OUT.json [--notes 48,60,72]
"""
import argparse
import json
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
ap.add_argument('--notes', default='48,60,72')
a = ap.parse_args()

vels = [8, 16, 24, 32, 40, 48, 56, 64, 72, 80, 88, 96, 100, 104, 112, 120, 127]
notes = [int(n) for n in a.notes.split(',')]
start, step = 3.0, 0.8
# MIDI reaches presets 0-127; past them proteusrun turns the knob (--preset)
lines = ['2.6 midi c0%02x' % a.preset] if a.preset < 128 else []
PICK = [] if a.preset < 128 else ['--preset', str(a.preset)]
plan = []
for n in notes:
    for v in vels:
        t = start + len(plan) * step
        lines.append('%.4f midi 90%02x%02x' % (t, n, v))
        lines.append('%.4f midi 80%02x40' % (t + 0.4, n))
        plan.append((t, n, v))
with tempfile.TemporaryDirectory() as tmp:
    ev = os.path.join(tmp, 'ev.txt')
    open(ev, 'w').write('\n'.join(lines) + '\n')
    wav = os.path.join(tmp, 'out.wav')
    subprocess.run([os.path.join(a.build, 'proteusrun'), '--roms', a.roms, '--seconds', str(start + len(plan) * step + 0.5),
                    '--rate', '44100', '--events', ev, '--wav', wav] + PICK, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    x, r = sf.read(wav)
x = x.mean(1)
lvl = {}
for t, n, v in plan:
    s = int((t + 0.005) * r)
    seg = x[s:s + int(0.15 * r)]
    lvl[(n, v)] = 20 * np.log10(np.sqrt(np.mean(seg ** 2)) + 1e-12)
db = [float(np.mean([lvl[(n, v)] - lvl[(n, 100)] for n in notes])) for v in vels]
json.dump({'preset': a.preset, 'vel': vels, 'db': [round(d, 2) for d in db]}, open(a.out, 'w'))
print(' '.join('%d:%+.1f' % (v, d) for v, d in zip(vels, db)))

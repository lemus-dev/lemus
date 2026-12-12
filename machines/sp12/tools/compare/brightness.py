#!/usr/bin/env python3
"""A sound's brightness over time, real against model: the energy above 3 kHz relative to the
energy below, in 10 ms windows from the onset, for one event of a recording and the model's
render of the same factory sound (time-scaled to match).

    tools/compare/brightness.py RECORDING.wav AT_SECONDS MODEL.wav [--scale S] [--ms 300]
"""
import sys
import numpy as np
from scipy.signal import butter, sosfilt
sys.path.insert(0, __file__.rsplit('/', 1)[0])
from match import load, onset, stretch

def hilo(x, rate=48000, win=0.010):
    lo = sosfilt(butter(4, 3000, 'low', fs=rate, output='sos'), x)
    hi = sosfilt(butter(4, 3000, 'high', fs=rate, output='sos'), x)
    n = int(win * rate)
    out = []
    for k in range(0, len(x) - n, n):
        el = (lo[k:k + n] ** 2).sum() + 1e-20
        eh = (hi[k:k + n] ** 2).sum() + 1e-20
        out.append(10 * np.log10(eh / el))
    return np.array(out)

rec = load(sys.argv[1])
at = float(sys.argv[2])
model = load(sys.argv[3])
scale = float(sys.argv[sys.argv.index('--scale') + 1]) if '--scale' in sys.argv else 1.0
ms = float(sys.argv[sys.argv.index('--ms') + 1]) if '--ms' in sys.argv else 300
rate = 48000
i = int(at * rate)
seg = rec[max(0, i - 2400):i + int(ms / 1000 * rate)]
seg = seg[onset(seg, 0.1):]
m = model[onset(model, 0.1):]
if scale != 1.0:
    m = stretch(m, scale)
m = m[:len(seg)]
a, b = hilo(seg), hilo(m)
print('ms     real   model  (dB of the energy above 3 kHz over that below)')
for k in range(0, min(len(a), len(b)), 2):
    print(f'{k*10:4d}  {a[k]:6.1f} {b[k]:6.1f}')

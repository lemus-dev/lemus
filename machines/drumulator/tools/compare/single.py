"""Per event against single hits of a real Drumulator (a recording where each sound is tapped alone):
each hit aligned with the model's render of its sound (the template, level 15) on its onset's first
20 ms (its first sample over 5 % of its peak, as the hit tables define the onset; searched 2 ms
either side), one gain fitted over the sound's length, then per sound (median over its isolated
hits): the residual's share of the energy, the octave-band levels against the model's (dB), and the
envelope's difference in 10 ms frames over the sound (dB, where the template is within 40 dB of its
peak).

    python tools/compare/single.py TEMPLATE_DIR RECORDING.wav HITS.json
HITS.json: {"bass": [74.965, ...], ...} (seconds, the hit's onset).
"""
import json
import sys

import numpy as np
import soundfile as sf
from scipy.signal import correlate

NAMES = ['clave', 'cowbell', 'claps', 'openhat', 'closedhat', 'ride', 'bass', 'snare', 'rim', 'hitom', 'midtom', 'lowtom']
LEN_MS = {'clave': 94, 'cowbell': 132, 'claps': 179, 'openhat': 416, 'closedhat': 121, 'ride': 786, 'bass': 74, 'snare': 155,
          'rim': 112, 'hitom': 289, 'midtom': 345, 'lowtom': 439}
BANDS = [(63, 125), (125, 250), (250, 500), (500, 1000), (1000, 2000), (2000, 4000), (4000, 8000), (8000, 16000)]


def bands(x, sr):
    sp = np.abs(np.fft.rfft(x * np.hanning(len(x)), 1 << 15)) ** 2
    f = np.fft.rfftfreq(1 << 15, 1 / sr)
    return np.array([sp[(f >= lo) & (f < hi)].sum() + 1e-30 for lo, hi in BANDS])


def frames(x, n):
    return np.array([np.sqrt(np.mean(x[i:i + n] ** 2)) + 1e-12 for i in range(0, len(x) - n + 1, n)])


def main():
    tdir, rec, hits_path = sys.argv[1:4]
    y, sr = sf.read(rec)
    if y.ndim > 1:
        y = y.mean(1)
    hits = json.load(open(hits_path))
    print('%-9s %3s %7s %6s  %s   %s' % ('sound', 'n', 'gain', 'resid', ' '.join('%6d' % lo for lo, hi in BANDS), 'envelope dB: median / worst frame'))
    for name, times in hits.items():
        k = NAMES.index(name)
        t, tsr = sf.read('%s/s%d.wav' % (tdir, k))
        assert tsr == sr
        a = int(np.argmax(np.abs(t) > 1e-4 * np.abs(t).max()))
        L = int((LEN_MS[name] + 20) * sr / 1000)
        t = t[max(0, a - int(0.002 * sr)):][:L]
        rows = []
        # the template's onset as the hit tables define it: its first sample over 5 % of its peak
        on = int(np.argmax(np.abs(t) > 0.05 * np.abs(t).max()))
        h0 = max(0, on - int(0.001 * sr))
        head = t[h0:on + int(0.02 * sr)]
        for at in times:
            # aligned on the onset's first 20 ms, within +-12 samples of the detected onset (a whole
            # sound's correlation can lock a period off on a tonal body, as the snare's did)
            want = int(at * sr) - (on - h0)
            best, j = -1e9, want
            for d in range(-int(0.002 * sr), int(0.002 * sr) + 1):
                x = y[want + d:want + d + len(head)]
                c = np.dot(x, head) / (np.linalg.norm(x) * np.linalg.norm(head) + 1e-20)
                if c > best:
                    best, j = c, want + d
            j -= h0
            seg = y[j:j + L]
            g = np.dot(seg, t) / np.dot(t, t)
            resid = np.sum((seg - g * t) ** 2) / np.sum(seg ** 2)
            br = 10 * np.log10(bands(seg, sr) / (g * g * bands(t, sr)))
            n10 = int(0.01 * sr)
            fs, ft = frames(seg, n10), frames(g * t, n10)
            live = ft > ft.max() * 0.01
            env = 20 * np.log10(fs[live] / ft[live])
            rows.append((g, resid, br, env))
        g = np.median([r[0] for r in rows])
        res = np.median([r[1] for r in rows])
        br = np.median([r[2] for r in rows], 0)
        env = np.concatenate([r[3] for r in rows])
        print('%-9s %3d %+6.1fdB %5.1f%%  %s   %+5.1f / %+5.1f' % (name, len(rows), 20 * np.log10(g), 100 * res, ' '.join('%+6.1f' % v for v in br),
                                                           np.median(env), env[np.argmax(np.abs(env))]))


if __name__ == '__main__':
    main()

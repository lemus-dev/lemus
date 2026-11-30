"""The tom filters' IF trimmers fitted to a real unit: each tom's isolated hits against the model's
render at a range of trimmer positions (TEMPLATE_ROOT/<trim>/s9..s11.wav, drumulatorseq's `trim`),
aligned on the onset as single.py does; the energy left over at each, the best, and the frequency
the SM's procedure would read on the unit at that trim (the filter jumpered: drumulatorcircuitrun's
law via Analog::oscillationHz, given here from a table run once).

    python tools/compare/trimfit.py TEMPLATE_ROOT RECORDING.wav HITS.json
"""
import json
import os
import sys

import numpy as np
import soundfile as sf

TOMS = {'hitom': 9, 'midtom': 10, 'lowtom': 11}
LEN = {'hitom': 289, 'midtom': 345, 'lowtom': 439}


def resid(y, sr, t, times):
    on = int(np.argmax(np.abs(t) > 0.05 * np.abs(t).max()))
    h0 = max(0, on - int(0.001 * sr))
    head = t[h0:on + int(0.02 * sr)]
    L = len(t)
    out = []
    for at in times:
        want = int(at * sr) - (on - h0)
        best, j = -1e9, want
        for d in range(-int(0.002 * sr), int(0.002 * sr) + 1):
            x = y[want + d:want + d + len(head)]
            c = np.dot(x, head) / (np.linalg.norm(x) * np.linalg.norm(head) + 1e-20)
            if c > best:
                best, j = c, want + d
        seg = y[j - h0:j - h0 + L]
        tt = t[:len(seg)]
        g = np.dot(seg, tt) / np.dot(tt, tt)
        out.append(np.sum((seg - g * tt) ** 2) / np.sum(seg ** 2))
    return float(np.median(out))


def main():
    root, rec, hits = sys.argv[1:4]
    y, sr = sf.read(rec)
    if y.ndim > 1:
        y = y.mean(1)
    h = json.load(open(hits))
    trims = sorted(os.listdir(root), key=float)
    for name, k in TOMS.items():
        if name not in h:
            continue
        row = []
        for tr in trims:
            t, _ = sf.read(os.path.join(root, tr, 's%d.wav' % k))
            a = int(np.argmax(np.abs(t) > 1e-4 * np.abs(t).max()))
            t = t[max(0, a - int(0.002 * sr)):][:int((LEN[name] + 20) * sr / 1000)]
            row.append((float(tr), resid(y, sr, t, h[name])))
        best = min(row, key=lambda r: r[1])
        print('%-7s %s   best %.2f (%.1f %%)' % (name, ' '.join('%.2f:%4.1f%%' % (a, 100 * b) for a, b in row), best[0], 100 * best[1]))


if __name__ == '__main__':
    main()

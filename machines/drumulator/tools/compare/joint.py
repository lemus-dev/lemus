"""Per event against a recording of a real Drumulator, by a joint fit: candidate hits of every sound
(normalised cross-correlation of each template's first 150 ms over 0.8), then one non-negative gain
per candidate so that the sum of the model's templates, shifted and scaled, best fits the recording
(sparse bounded least squares). The hits whose gain survives are the events. For each, the
recording less every other event's fitted contribution is compared with its own template, in octave
bands (dB, after its gain) over its first 150 ms, and the residual's share of the energy says how
much the model leaves unexplained.

    python tools/compare/joint.py TEMPLATE_DIR RECORDING.wav [--thr 0.5]
The templates: each sound alone at level 15 through the model (drumulatorseq at the recording's rate,
s0.wav .. s11.wav, the sound starting where the file first moves).
"""
import sys

import numpy as np
import soundfile as sf
from scipy.optimize import lsq_linear
from scipy.signal import fftconvolve
from scipy.sparse import csc_matrix

NAMES = ['clave', 'cowbell', 'claps', 'openhh', 'closedhh', 'ride', 'bass', 'snare', 'rim', 'hitom', 'midtom', 'lotom']
BANDS = [(63, 125), (125, 250), (250, 500), (500, 1000), (1000, 2000), (2000, 4000), (4000, 8000), (8000, 16000)]


def template(path, sr, length):
    x, r = sf.read(path)
    assert r == sr, (path, r, sr)
    if x.ndim > 1:
        x = x.mean(1)
    a = int(np.argmax(np.abs(x) > 1e-4 * np.abs(x).max()))
    return x[a:a + length]


def ncc(y, t):
    num = fftconvolve(y, t[::-1], mode='valid')
    e = np.sqrt(np.maximum(fftconvolve(y * y, np.ones(len(t)), mode='valid'), 0) * np.sum(t * t)) + 1e-20
    return num / e


def bands(x, sr):
    sp = np.abs(np.fft.rfft(x * np.hanning(len(x)), 1 << 14)) ** 2
    f = np.fft.rfftfreq(1 << 14, 1 / sr)
    return np.array([sp[(f >= lo) & (f < hi)].sum() + 1e-20 for lo, hi in BANDS])


def main():
    tdir, rec = sys.argv[1], sys.argv[2]
    thr = float(sys.argv[sys.argv.index('--thr') + 1]) if '--thr' in sys.argv else 0.8
    y, sr = sf.read(rec)
    if y.ndim > 1:
        y = y.mean(1)
    n = len(y)
    temps = [template('%s/s%d.wav' % (tdir, k), sr, int(0.8 * sr)) for k in range(12)]
    cands = []
    # the noise-like sounds (hats, ride, claps) by a shorter window: overlaps lower a long one
    short = {1: 0.04, 2: 0.04, 3: 0.04, 4: 0.04, 5: 0.04, 0: 0.04}
    for k, t in enumerate(temps):
        c = ncc(y, t[:int(short.get(k, 0.15) * sr)])
        i = 0
        while i < len(c):
            if c[i] > thr:
                j = i + int(np.argmax(c[i:i + int(0.004 * sr)]))
                cands.append((k, j))
                i = j + int(0.03 * sr)
            else:
                i += 1
    if not cands:
        print('no candidates')
        return
    rows, cols, vals = [], [], []
    for ci, (k, at) in enumerate(cands):
        t = temps[k][:max(0, min(len(temps[k]), n - at))]
        rows.append(np.arange(at, at + len(t)))
        cols.append(np.full(len(t), ci))
        vals.append(t)
    A = csc_matrix((np.concatenate(vals), (np.concatenate(rows), np.concatenate(cols))), shape=(n, len(cands)))
    fit = lsq_linear(A, y, bounds=(0, np.inf), method='trf', lsmr_tol='auto', max_iter=200)
    g = fit.x
    model = A @ g
    resid = y - model
    print('%s: %d candidates, residual %.1f dB of the recording\'s energy' % (rec.split('/')[-1], len(cands), 10 * np.log10(np.sum(resid ** 2) / np.sum(y ** 2))))
    keep = [(ci, k, at) for ci, (k, at) in enumerate(cands) if g[ci] > 0.05 * g.max()]
    print('%d events kept (gain over 5 %% of the largest)' % len(keep))
    L = int(0.15 * sr)
    per = {k: [] for k in range(12)}
    starts = sorted(at for _, _, at in keep)
    for ci, k, at in keep:
        # isolated: no other event from 50 ms before to the window's end
        if any(o != at and at - 0.05 * sr < o < at + L for o in starts):
            continue
        own = temps[k][:L] * g[ci]
        seg = (resid[at:at + L] + (A[:, ci].toarray().ravel() * g[ci])[at:at + L])
        if len(seg) < L:
            continue
        r = 10 * np.log10(bands(seg, sr) / bands(own, sr))
        share = np.sum((seg - own) ** 2) / np.sum(own ** 2)
        per[k].append((r, share, g[ci], at / sr))
    print('isolated events only (no other hit from 50 ms before to 150 ms after):')
    print('%-9s %4s %7s %6s  %s' % ('sound', 'n', 'gain dB', 'resid', ' '.join('%6d' % lo for lo, hi in BANDS)))
    for k in range(12):
        if not per[k]:
            continue
        r = np.median([p[0] for p in per[k]], 0)
        print('%-9s %4d %+7.1f %5.0f%%  %s' % (NAMES[k], len(per[k]), 20 * np.log10(np.median([p[2] for p in per[k]])),
                                            100 * np.median([p[1] for p in per[k]]), ' '.join('%+6.1f' % v for v in r)))


if __name__ == '__main__':
    main()

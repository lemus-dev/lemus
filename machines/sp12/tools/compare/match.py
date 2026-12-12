#!/usr/bin/env python3
"""Finds the model's factory sounds in a recording of a real SP-12 and measures each match:
the time scale (playback rate against the model's 26 041.67 Hz), the level and the spectral
balance per band, per event.

    tools/compare/match.py RECORDING.wav MODEL_DIR [--top N]

MODEL_DIR holds noteNN.wav renders (sp12render, one factory sound each, MIDI note NN). Each sound's
first 120 ms is searched for in the recording by normalised cross-correlation; for the best
matches the model is resampled by s = 0.90..1.10 and the s with the highest correlation kept
(s > 1: the real unit plays it faster, i.e. higher). Prints one line per event.
"""
import sys
import numpy as np
from scipy.io import wavfile
from scipy.signal import fftconvolve, resample_poly, butter, sosfiltfilt

def load(path, rate=48000):
    r, x = wavfile.read(path)
    x = x.astype(np.float64)
    if x.ndim > 1:
        x = x.mean(axis=1)
    if x.dtype != np.float64 or np.abs(x).max() > 2:
        x = x / 32768.0
    if r != rate:
        from math import gcd
        g = gcd(int(r), rate)
        x = resample_poly(x, rate // g, int(r) // g)
    return x

def onset(x, frac=0.05):
    p = np.abs(x).max()
    i = np.nonzero(np.abs(x) > frac * p)[0]
    return i[0] if len(i) else 0

def ncc(rec, tpl):
    # normalised cross-correlation of tpl against rec
    tpl = tpl - tpl.mean()
    n = len(tpl)
    num = fftconvolve(rec, tpl[::-1], mode='valid')
    e = np.sqrt(np.maximum(fftconvolve(rec ** 2, np.ones(n), mode='valid'), 1e-20))
    return num / (e * np.sqrt((tpl ** 2).sum()) + 1e-20)

def stretch(t, s):
    # resample by factor s (s > 1 shortens: plays faster)
    n = len(t)
    xs = np.arange(0, n, s)
    return np.interp(xs, np.arange(n), t)

def bands_db(x, rate=48000):
    out = []
    for lo, hi in [(30, 200), (200, 1000), (1000, 4000), (4000, 8000), (8000, 13000)]:
        sos = butter(4, [lo, hi], btype='band', fs=rate, output='sos')
        y = sosfiltfilt(sos, x)
        out.append(10 * np.log10((y ** 2).mean() + 1e-20))
    return np.array(out)

def main():
    rec = load(sys.argv[1])
    model_dir = sys.argv[2]
    top = int(sys.argv[sys.argv.index('--top') + 1]) if '--top' in sys.argv else 3
    rate = 48000
    print(f'recording {sys.argv[1]}: {len(rec)/rate:.1f} s')
    for note in range(36, 60):
        m = load(f'{model_dir}/note{note}.wav')
        a = onset(m)
        tpl = m[a:a + int(0.12 * rate)]
        if np.abs(tpl).max() < 1e-4:
            continue
        c = ncc(rec, tpl)
        # the best `top` peaks at least 0.3 s apart
        order = np.argsort(c)[::-1]
        picks = []
        for i in order:
            if all(abs(i - j) > 0.3 * rate for j in picks):
                picks.append(i)
            if len(picks) >= top:
                break
        for i in picks:
            if c[i] < 0.5:
                continue
            best = (c[i], 1.0)
            seg = rec[max(0, i - 2000):i + len(tpl) + 4000]
            for s in np.arange(0.90, 1.1001, 0.0025):
                t2 = stretch(tpl, s)
                cc = ncc(seg, t2)
                if cc.max() > best[0]:
                    best = (cc.max(), s)
            # level and bands over the sound's model length
            L = len(m) - a
            r_seg = rec[i:i + min(L, int(0.4 * rate))]
            m_seg = m[a:a + len(r_seg)]
            lvl = 20 * np.log10(np.abs(r_seg).max() / (np.abs(m_seg).max() + 1e-20) + 1e-20)
            bd = bands_db(r_seg) - bands_db(m_seg) - lvl
            print(f'note {note} at {i/rate:8.3f} s  ncc {c[i]:.3f}  best scale {best[1]:.4f} (ncc {best[0]:.3f}, '
                  f'{1200*np.log2(best[1]):+.0f} cents)  level {lvl:+.1f} dB  bands rel. ' + ' '.join(f'{b:+.1f}' for b in bd))

if __name__ == '__main__':
    main()

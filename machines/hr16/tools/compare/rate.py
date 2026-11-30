"""The DM3AG's frame rate from real hits: each one-shot of a set (WAVs of a real unit, at TUNE 0 as far
as anyone says) is matched to the ROM sound it is (normalised cross-correlation of the envelopes),
then the ROM sound, decoded one byte a frame, is resampled at candidate frame rates and correlated
with the hit; the best rate per hit, and their spread.

    rate.py U16 U15 WAVDIR [--lo 44000 --hi 50000]
"""
import argparse
import glob
import os
import sys
import wave

import numpy as np
from scipy import signal

sys.path.insert(0, os.path.dirname(__file__))
import romsounds  # noqa: E402


def readwav(path):
    with wave.open(path) as w:
        n, ch, sw, rate = w.getnframes(), w.getnchannels(), w.getsampwidth(), w.getframerate()
        raw = w.readframes(n)
    if sw == 3:
        b = np.frombuffer(raw, np.uint8).reshape(-1, 3)
        x = (b[:, 0].astype(np.int32) | (b[:, 1].astype(np.int32) << 8) | (b[:, 2].astype(np.int32) << 16))
        x = np.where(x >= 1 << 23, x - (1 << 24), x) / float(1 << 23)
    elif sw == 2:
        x = np.frombuffer(raw, np.int16) / 32768.0
    else:
        x = np.frombuffer(raw, np.int32) / 2147483648.0
    x = x.reshape(-1, ch).mean(axis=1)
    return x, rate


def resample(x, src, dst):
    """x at src Hz to dst Hz (band-limited)."""
    n = int(round(len(x) * dst / src))
    return signal.resample(x, n)


def ncc(a, b, maxlag):
    n = min(len(a), len(b))
    a, b = a[:n], b[:n]
    c = signal.correlate(a, b, mode='full', method='fft')
    mid = n - 1
    c = c[mid - maxlag: mid + maxlag + 1]
    norm = np.sqrt(np.dot(a, a) * np.dot(b, b)) + 1e-30
    k = int(np.argmax(np.abs(c)))
    return c[k] / norm, k - maxlag


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('u16')
    ap.add_argument('u15')
    ap.add_argument('wavdir')
    ap.add_argument('--lo', type=float, default=44000)
    ap.add_argument('--hi', type=float, default=50000)
    a = ap.parse_args()
    rom = romsounds.load(a.u16, a.u15)
    sounds = {s: romsounds.decode(rom, s) for s in romsounds.starts(rom)}
    rates = []
    for path in sorted(glob.glob(os.path.join(a.wavdir, '*.wav'))):
        x, fs = readwav(path)
        x = x[:int(fs * 0.4)]
        if len(x) < 2000:
            continue
        # first pass: the sound at the nominal rate, on a short window
        best = None
        for s, y in sounds.items():
            yr = resample(y[:int(46875 * 0.4)], 46875, fs)
            c, lag = ncc(x, yr, int(0.004 * fs))
            if best is None or abs(c) > abs(best[1]):
                best = (s, c, lag)
        s, c0, _ = best
        y = sounds[s]
        # then the rate: coarse to fine
        grid = np.arange(a.lo, a.hi, 50.0)
        def score(r):
            yr = resample(y[:int(r * 0.4)], r, fs)
            return abs(ncc(x, yr, int(0.004 * fs))[0])
        sc = [score(r) for r in grid]
        r0 = grid[int(np.argmax(sc))]
        fine = np.arange(r0 - 60, r0 + 60, 2.0)
        sf = [score(r) for r in fine]
        r1 = fine[int(np.argmax(sf))]
        rates.append((os.path.basename(path), s, max(sf), r1, c0 < 0))
        print('%-28s sound %05X  ncc %.3f  rate %7.0f Hz%s' % (os.path.basename(path)[:28], s, max(sf), r1, '  (inverted)' if c0 < 0 else ''))
    good = [r for r in rates if r[2] > 0.9]
    if good:
        v = np.array([r[3] for r in good])
        print('hits matched with ncc > 0.9: %d of %d; rate median %.0f Hz, mean %.0f, sd %.0f; inverted: %d' %
              (len(good), len(rates), np.median(v), v.mean(), v.std(), sum(r[4] for r in good)))


if __name__ == '__main__':
    main()

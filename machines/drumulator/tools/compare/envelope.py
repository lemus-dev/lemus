"""The noise-like sounds (hats, ride) against a real unit by their band energies over time, which a
lossy codec keeps where it loses the waveform: each isolated hit and the model's render, octave bands
from 1 kHz, 10 ms frames, each band's level against its own first frame (dB), median over hits;
printed as recording - model, frame by frame, where the model is within 50 dB of its start.

    python tools/compare/envelope.py TEMPLATE_DIR RECORDING.wav HITS.json
"""
import json
import sys

import numpy as np
import soundfile as sf
from scipy.signal import butter, sosfiltfilt

NAMES = ['clave', 'cowbell', 'claps', 'openhat', 'closedhat', 'ride', 'bass', 'snare', 'rim', 'hitom', 'midtom', 'lowtom']
LEN = {'openhat': 0.45, 'closedhat': 0.15, 'ride': 0.8}
BANDS = [(1000, 2000), (2000, 4000), (4000, 8000), (8000, 16000)]


def env(x, sr, lo, hi, n):
    sos = butter(4, [lo, hi], btype='band', fs=sr, output='sos')
    b = sosfiltfilt(sos, x)
    return np.array([10 * np.log10(np.mean(b[i:i + n] ** 2) + 1e-20) for i in range(0, len(b) - n + 1, n)])


def main():
    tdir, rec, hits = sys.argv[1:4]
    y, sr = sf.read(rec)
    if y.ndim > 1:
        y = y.mean(1)
    h = json.load(open(hits))
    n = int(0.01 * sr)
    for name in ('closedhat', 'openhat', 'ride'):
        if name not in h:
            continue
        t, _ = sf.read('%s/s%d.wav' % (tdir, NAMES.index(name)))
        on = int(np.argmax(np.abs(t) > 0.05 * np.abs(t).max()))
        L = int(LEN[name] * sr)
        tm = t[on:on + L]
        print(name, '(frames of 10 ms; recording - model, dB, each band against its first frame)')
        for lo, hi in BANDS:
            em = env(tm, sr, lo, hi, n)
            em = em - em[0]
            rows = []
            for at in h[name]:
                # onset by the energy's rise near the table's time
                i0 = int(at * sr) - int(0.003 * sr)
                seg = y[i0:i0 + L + int(0.006 * sr)]
                k = int(np.argmax(np.abs(seg[:int(0.006 * sr)]) > 0.3 * np.abs(seg[:int(0.01 * sr)]).max()))
                seg = seg[k:k + L]
                er = env(seg, sr, lo, hi, n)
                rows.append(er - er[0])
            er = np.median(np.array(rows), 0)
            live = em > -50
            d = (er - em)[live]
            print('  %5d-%5d Hz: %s' % (lo, hi, ' '.join('%+5.1f' % v for v in d[:min(len(d), 40):max(1, len(d) // 20)])))


if __name__ == '__main__':
    main()

"""Per event against the Wikimedia Commons recordings of a real Drumulator
(private/reference/commons/beispiel*.wav): each of the twelve sounds rendered alone by the model
(templates, drumulatorseq at 44.1 kHz) is found in the recording by normalised cross-correlation of
its first 25 ms; each hit found is fitted (one gain) over the template's first 120 ms and compared in
octave bands, recording against model, in dB after the fit.

    python tools/compare/commons.py TEMPLATE_DIR RECORDING.wav [--min 0.85]
"""
import sys
import numpy as np
import soundfile as sf
from scipy.signal import fftconvolve

NAMES = ['clave', 'cowbell', 'claps', 'openhh', 'closedhh', 'ride', 'bass', 'snare', 'rim', 'hitom', 'midtom', 'lotom']
BANDS = [(63, 125), (125, 250), (250, 500), (500, 1000), (1000, 2000), (2000, 4000), (4000, 8000), (8000, 16000)]


def template(path, sr):
    x, r = sf.read(path)
    assert r == sr
    if x.ndim > 1:
        x = x.mean(1)
    a = int(np.argmax(np.abs(x) > 1e-4 * np.abs(x).max()))
    return x[a:]


def ncc(y, t):
    num = fftconvolve(y, t[::-1], mode='valid')
    e = np.sqrt(fftconvolve(y * y, np.ones(len(t)), mode='valid') * np.sum(t * t) + 1e-20)
    return num / e


def bands(x, sr):
    sp = np.abs(np.fft.rfft(x * np.hanning(len(x)), 1 << 14)) ** 2
    f = np.fft.rfftfreq(1 << 14, 1 / sr)
    return np.array([sp[(f >= lo) & (f < hi)].sum() + 1e-20 for lo, hi in BANDS])


def main():
    tdir, rec = sys.argv[1], sys.argv[2]
    thr = float(sys.argv[sys.argv.index('--min') + 1]) if '--min' in sys.argv else 0.85
    y, sr = sf.read(rec)
    if y.ndim > 1:
        y = y.mean(1)
    print('%-9s %5s %7s  %s' % ('sound', 'hits', 'ncc', ' '.join('%6d' % lo for lo, hi in BANDS)))
    for k, name in enumerate(NAMES):
        t = template('%s/s%d.wav' % (tdir, k), sr)
        head = t[:int(0.025 * sr)]
        c = ncc(y, head)
        hits = []
        i = 0
        while i < len(c):
            if c[i] > thr:
                j = i + int(np.argmax(c[i:i + int(0.01 * sr)]))
                hits.append(j)
                i = j + int(0.05 * sr)
            else:
                i += 1
        if not hits:
            print('%-9s %5d' % (name, 0))
            continue
        L = min(len(t), int(0.12 * sr))
        ratios = []
        for h in hits:
            seg = y[h:h + L]
            if len(seg) < L:
                continue
            g = np.dot(seg, t[:L]) / np.dot(t[:L], t[:L])
            ratios.append(10 * np.log10(bands(seg, sr) / (g * g * bands(t[:L], sr))))
        r = np.median(np.array(ratios), 0)
        print('%-9s %5d %7.3f  %s' % (name, len(hits), np.median([c[h] for h in hits]), ' '.join('%+6.1f' % v for v in r)))


if __name__ == '__main__':
    main()

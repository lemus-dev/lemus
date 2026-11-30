"""Per event against unit 1 (the dry one-shots, private/hr16/reference/scenes/ab, built by make_ab.py):
each scene rendered through lemus-render (the installed al-drums-16), then per hit
  - the pitch: the resampling ratio of the plugin's hit that matches the recording best (cents),
  - the polarity and the normalised correlation at that ratio (first 300 ms),
  - the response: the recording's band levels against the plugin's (1-2, 2-4, 4-8, 8-12, 12-16,
    16-19 kHz), relative to 200 Hz-1 kHz (dB),
  - the pan: the far side under the near side, the recording's and the plugin's (dB).

    unit1.py LEMUS_RENDER [SCENES_DIR]
"""
import json
import os
import subprocess
import sys

import numpy as np
import soundfile as sf
from scipy import signal

BANDS = [(1000, 2000), (2000, 4000), (4000, 8000), (8000, 12000), (12000, 16000), (16000, 19000)]


def bandlevels(x, fs):
    f, p = signal.welch(x, fs, nperseg=2048)
    ref = p[(f >= 200) & (f < 1000)].mean()
    return [10 * np.log10(p[(f >= a) & (f < b)].mean() / ref) for a, b in BANDS]


def best_ratio(m, r, fs):
    best = (0, 1.0)
    for cents in np.arange(-40, 40.1, 0.5):
        k = 2 ** (cents / 1200)
        n = int(len(m) / k)
        mm = signal.resample(m, n)[:len(r)]
        rr = r[:len(mm)]
        c = np.dot(mm, rr) / (np.linalg.norm(mm) * np.linalg.norm(rr) + 1e-30)
        if abs(c) > abs(best[0]):
            best = (c, cents)
    return best


def main():
    render = sys.argv[1]
    scenes = sys.argv[2] if len(sys.argv) > 2 else os.path.join(os.path.dirname(__file__), '../../private/reference/scenes/ab')
    out = os.path.join(os.path.dirname(scenes), 'render')
    rows = []
    for f in sorted(os.listdir(scenes)):
        if not f.endswith('.json') or 'all' in f:
            continue
        sc = json.load(open(os.path.join(scenes, f)))
        ours = sc['sources'][0]['label']
        subprocess.run([render, os.path.join(scenes, f), '--out', out, '--only', ours], capture_output=True, check=True)
        m, fs = sf.read(os.path.join(out, sc['name'] + '-' + ours + '.wav'))
        r, _ = sf.read(os.path.join(scenes, sc['sources'][1]['audio']))
        m = m[:, :2]
        n = min(len(m), len(r))
        m, r = m[:n], r[:n]
        ch = int(np.argmax(np.abs(r).max(0)))
        on = int(np.argmax(np.abs(r[:, ch]) > 0.05 * np.abs(r[:, ch]).max()))
        a, b = max(0, on - int(0.003 * fs)), on + int(0.3 * fs)
        # align the plugin's hit to the recording's within 30 ms
        lim = int(0.03 * fs)
        c = np.correlate(np.pad(r[a:b, ch], lim), m[a:b, ch], 'valid')
        lag = lim - int(np.argmax(np.abs(c)))
        mseg = m[a - lag:b - lag, ch] if a - lag >= 0 else m[a:b, ch]
        corr, cents = best_ratio(mseg, r[a:b, ch], fs)
        bl_r, bl_m = bandlevels(r[a:b, ch], fs), bandlevels(mseg, fs)
        far = 1 - ch
        pan_r = 20 * np.log10(np.std(r[a:b, far]) / np.std(r[a:b, ch]) + 1e-12)
        pan_m = 20 * np.log10(np.std(m[a - lag:b - lag, far]) / np.std(m[a - lag:b - lag, ch]) + 1e-12)
        rows.append((sc['name'], corr, cents, [x - y for x, y in zip(bl_r, bl_m)], pan_r, pan_m))
    print('%-26s %6s %7s  %s  %s' % ('hit', 'ncc', 'cents', ' '.join('%6s' % ('%dk' % (a // 1000)) for a, _ in BANDS), 'pan real/ours dB'))
    for name, corr, cents, d, pr, pm in rows:
        print('%-26s %+6.3f %+7.1f  %s  %6.1f %6.1f' % (name, corr, cents, ' '.join('%+6.1f' % x for x in d), pr, pm))
    good = [x for x in rows if abs(x[1]) > 0.8]
    if good:
        print('ncc > 0.8 (%d hits): pitch %+.1f cents median; response real - ours by band: %s' %
              (len(good), np.median([x[2] for x in good]), ' '.join('%+.1f' % np.median([x[3][i] for x in good]) for i in range(len(BANDS)))))


if __name__ == '__main__':
    main()

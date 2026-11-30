"""Per hit against the HR-16:B unit of SampleRadar's free hits (private/hr16/reference/sampleradar):
each hit matched to its ROM sound, the model's same sound (hr16seq: a DM3AG command at TUNE 0 and full
level, centred, at 44.1 kHz) aligned to it, then the normalised correlation and the recording's band
levels against the model's (relative to 200 Hz-1 kHz).

    sampleradar.py BUILD_DIR
"""
import glob
import os
import subprocess
import sys
import tempfile

import numpy as np
import soundfile as sf
from scipy import signal

sys.path.insert(0, os.path.dirname(__file__))
import rate as R  # noqa: E402
import romsounds  # noqa: E402

P = os.path.join(os.path.dirname(__file__), '../../private')
BANDS = [(1000, 2000), (2000, 4000), (4000, 8000), (8000, 12000), (12000, 16000), (16000, 19000)]
HITS = [('Block 01', 0xE7C50), ('Bongo 01', 0xC4550), ('Bongo 02', 0xC7830), ('Conga 02', 0xBD7E0), ('Pop', 0xDF940),
        ('Tom 02', 0x860D0), ('Tom 03', 0x9EF60), ('Kick 03', 0x00000), ('Kick 04', 0x09C60), ('Slap', 0xF0A20)]


def bands(x, fs):
    f, p = signal.welch(x, fs, nperseg=1024)
    ref = p[(f >= 200) & (f < 1000)].mean()
    return np.array([10 * np.log10(p[(f >= a) & (f < b)].mean() / ref) for a, b in BANDS])


def main():
    build = sys.argv[1]
    rows = []
    with tempfile.TemporaryDirectory() as d:
        for name, addr in HITS:
            x, fs = sf.read(os.path.join(P, 'reference/sampleradar/hits/Alesis %s.wav' % name))
            x = x.mean(axis=1) if x.ndim > 1 else x
            on = int(np.argmax(np.abs(x) > 0.05 * np.abs(x).max()))
            x = x[max(0, on - 200):on + int(0.4 * fs)]
            out = os.path.join(d, 'm.wav')
            subprocess.run([os.path.join(build, 'hr16seq'), '--model', 'hr16b', '--rate', str(fs), '/dev/null', out, '-',
                            '3.0 voice %05X 16 0F 3' % addr, '4.0 end'], capture_output=True, check=True)
            m, _ = sf.read(out)
            m = m[int(2.9 * fs):, 0]
            mo = int(np.argmax(np.abs(m) > 0.05 * np.abs(m).max()))
            m = m[max(0, mo - 200):mo - 200 + len(x)]
            n = min(len(m), len(x))
            m, x = m[:n], x[:n]
            lim = 100
            c = np.correlate(np.pad(x, lim), m, 'valid')
            k = int(np.argmax(np.abs(c))) - lim
            m = np.roll(m, k)
            ncc = np.dot(m, x) / (np.linalg.norm(m) * np.linalg.norm(x))
            rows.append((name, ncc, bands(x, fs) - bands(m, fs)))
    print('%-10s %6s  %s' % ('hit', 'ncc', ' '.join('%6s' % ('%dk' % (a // 1000)) for a, _ in BANDS)))
    for name, ncc, d in rows:
        print('%-10s %+6.3f  %s' % (name, ncc, ' '.join('%+6.1f' % v for v in d)))
    good = [r for r in rows if abs(r[1]) > 0.8]
    print('ncc > 0.8 (%d hits), median real - ours by band: %s' % (len(good), ' '.join('%+.1f' % np.median([r[2][i] for r in good]) for i in range(len(BANDS)))))


if __name__ == '__main__':
    main()

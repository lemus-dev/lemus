#!/usr/bin/env python3
"""The service manual's analog checks (H3000 Service Manual: "Analog section" and "H3000 alignment
procedure"), run on the whole unit by h3000render from the factory's reinitialization:

  program 102 DUAL SHIFT, both pitches at 0 cents (1.000:1), both delays at 0 ms, the four levels at
  0 dB (LEVELS, the knob; LEVELS again, the knob), +4 dBm at 1 kHz into both inputs:
  1. "The H3000 should have an output of approximately +20 dBm" (taken as +20 dBu +-1 dB).
  2. "The top and bottom should clip at the same time": the input raised 6 dB past clipping, the
     positive and negative peaks within 0.5 dB.
  3. "Just below clipping ... less than .01 % distortion. Generally the H3000 will deliver .007 %",
     THD+N through 400 Hz high-pass and 30 kHz low-pass filters (the manual's typical analyzer
     filters); just below clipping taken as 1 dB under the input where the output's peak is 1 %
     past its linear growth.

And the specifications (the manual's and the technical reference's), the same set-up:
  4. "Frequency Response: 5 Hz to 20 kHz +/-1 dB, +/-.5 dB typical", sines at -10 dB from +4 dBm.
  5. "Dynamic Range: Greater than 92dB 'A' weighted": the output with no input, A-weighted, against
     the sine where the output clips.

The host's 0 dBFS is +22 dBu at a sine's peak (core/unit.h), so +4 dBu is a -18 dBFS sine.

    check.py [--render PATH] [--roms DIR]      (needs numpy)
"""
import argparse
import os
import subprocess
import sys
import tempfile

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..', '..', '..'))
RATE = 96000
KEYS = ','.join(['LEVELS', 'knob:30', 'LEVELS', 'knob:30',                    # the four levels to 0 dB
                 'PARAMETER', '0', 'ENT', 'S3', '0', 'ENT',                     # l coarse, l delay
                 'PARAMETER', 'S1', '0', 'ENT', 'S3', '0', 'ENT'])              # r coarse, r delay


def wav(path):
    with open(path, 'rb') as f:
        d = f.read()
    # 32-bit float or 16-bit PCM, as h3000render writes
    p, ch, bits, fmt = 12, 2, 16, 1
    while p + 8 <= len(d):
        tag, n = d[p:p + 4], int.from_bytes(d[p + 4:p + 8], 'little')
        if tag == b'fmt ':
            fmt = int.from_bytes(d[p + 8:p + 10], 'little')
            ch = int.from_bytes(d[p + 10:p + 12], 'little')
            bits = int.from_bytes(d[p + 22:p + 24], 'little')
        elif tag == b'data':
            raw = d[p + 8:p + 8 + n]
            x = np.frombuffer(raw, dtype=np.float32 if fmt == 3 else np.int16).astype(np.float64)
            if fmt != 3:
                x /= 32768
            return x.reshape(-1, ch)
        p += 8 + n + (n & 1)
    raise ValueError(path)


def render(a, dbfs, out, log=False, hz=1000, seconds=3):
    r = subprocess.run([a.render, '--program', '102', '--keys', KEYS, a.roms, str(seconds), f'sine:{hz},{dbfs}', out, str(RATE)],
                       capture_output=True, text=True)
    if r.returncode:
        sys.exit(r.stderr)
    if log:
        print('\n'.join('    ' + l for l in r.stdout.splitlines() if '|' in l))
    x = wav(out)
    return x[RATE * (seconds - 1):RATE * seconds]  # the last second: settled


def dbu(x):
    # a channel's RMS in dBu: 0 dBFS peak = +22 dBu
    return 20 * np.log10(np.sqrt(np.mean(x ** 2)) * np.sqrt(2) + 1e-30) + 22


def thdn(x):
    # THD+N through 400 Hz-30 kHz brick-wall filters, the 1 kHz fundamental notched out by a fit
    n = len(x)
    t = np.arange(n) / RATE
    m = np.column_stack([np.sin(2 * np.pi * 1000 * t), np.cos(2 * np.pi * 1000 * t), np.ones(n)])
    res = x - m @ np.linalg.lstsq(m, x, rcond=None)[0]
    f = np.fft.rfftfreq(n, 1 / RATE)
    s = np.fft.rfft(res * np.hanning(n))
    s[(f < 400) | (f > 30000)] = 0
    r = np.fft.irfft(s, n)
    w = np.hanning(n)
    return np.sqrt(np.sum(r ** 2) / np.sum((x * w) ** 2))


def aweight(x):
    # A-weighted RMS (IEC 61672's curve, applied in the frequency domain)
    n = len(x)
    f = np.fft.rfftfreq(n, 1 / RATE)
    f2 = f ** 2
    ra = (12194 ** 2 * f2 ** 2) / ((f2 + 20.6 ** 2) * np.sqrt((f2 + 107.7 ** 2) * (f2 + 737.9 ** 2)) * (f2 + 12194 ** 2))
    ra = ra / ((12194 ** 2 * 1e6 ** 2) / ((1e6 + 20.6 ** 2) * np.sqrt((1e6 + 107.7 ** 2) * (1e6 + 737.9 ** 2)) * (1e6 + 12194 ** 2)))
    s = np.fft.rfft(x - x.mean()) * ra
    s[f > 20000] = 0
    return np.sqrt(np.mean(np.fft.irfft(s, n) ** 2))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--render', default=os.path.join(ROOT, 'build', 'h3000', 'h3000render'))
    ap.add_argument('--roms', default=os.environ.get('H3000_ROMS', os.path.join(ROOT, 'machines', 'h3000', 'private', 'roms')))
    a = ap.parse_args()
    if not os.path.exists(os.path.join(a.roms, 'h3000se_216_rom1.bin')):
        print(f'No ROMs in {a.roms}: skipped.')
        return 0
    failed = 0

    def check(ok, what):
        nonlocal failed
        failed += not ok
        print(f'{"ok  " if ok else "FAIL"}  {what}')

    with tempfile.TemporaryDirectory() as d:
        out = os.path.join(d, 'o.wav')
        print('program 102, set up from the panel:')
        x = render(a, -18, out, log=True)
        l, r = dbu(x[:, 0]), dbu(x[:, 1])
        check(abs(l - 20) <= 1 and abs(r - 20) <= 1, f'+4 dBm in: out L {l:+.1f} R {r:+.1f} dBu (about +20)')

        # the clipping point: the input where the peak falls 1 % under its linear growth
        peaks = {}
        for v in np.arange(-18, -5.9, 0.5):
            y = render(a, v, out)
            peaks[v] = np.max(np.abs(y), axis=0)
        base = peaks[-18.0]
        clip = None
        for v in sorted(peaks):
            lin = base * 10 ** ((v + 18) / 20)
            if np.any(peaks[v] < 0.99 * lin):
                clip = v
                break
        check(clip is not None, f'clips at an input of {clip + 22:+.1f} dBu ({clip:+.1f} dBFS)' if clip is not None
              else 'never clips up to -6 dBFS')
        if clip is None:
            return 1
        y = render(a, clip + 6, out)
        for c, name in ((0, 'L'), (1, 'R')):
            hi, lo = np.max(y[:, c]), -np.min(y[:, c])
            check(abs(20 * np.log10(hi / lo)) < 0.5, f'{name} clips symmetrically: + {hi:.3f} - {lo:.3f} FS '
                  f'({20 * np.log10(hi / lo):+.2f} dB)')
        y = render(a, clip - 1, out)
        for c, name in ((0, 'L'), (1, 'R')):
            t = thdn(y[:, c]) * 100
            check(t < 0.01, f'{name} THD+N 1 dB under clipping: {t:.4f} % (under .01 %; the unit typically .007 %)')

        # 4. frequency response, against 1 kHz
        ref = dbu(render(a, -28, out)[:, 0])
        worst = 0.0
        row = []
        for hz in (5, 10, 20, 50, 100, 1000, 5000, 10000, 15000, 18000, 20000):
            y = render(a, -28, out, hz=hz, seconds=4 if hz < 20 else 3)
            v = [dbu(y[:, c]) - ref for c in (0, 1)]
            worst = max(worst, *(abs(t) for t in v))
            row.append(f'{hz} Hz {v[0]:+.2f}/{v[1]:+.2f}')
        print('    ' + ', '.join(row))
        check(worst <= 1.0, f'frequency response 5 Hz-20 kHz within {worst:.2f} dB (spec +-1, typical +-.5)')

        # 5. dynamic range: the output where it clips, over the idle output's A-weighted noise
        y = render(a, -200, out, seconds=4)
        for c, name in ((0, 'L'), (1, 'R')):
            top = 20 * np.log10(np.sqrt(np.mean(render(a, clip - 1, out)[:, c] ** 2)) * np.sqrt(2) * 10 ** (1 / 20))
            nz = 20 * np.log10(aweight(y[:, c]) * np.sqrt(2) + 1e-30)
            check(top - nz > 92, f'{name} dynamic range {top - nz:.1f} dB A-weighted (over 92): noise {nz + 22:+.1f} dBu(A)')

    print(f'\n{"PASS" if not failed else "FAIL"} ({failed} failed)')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())

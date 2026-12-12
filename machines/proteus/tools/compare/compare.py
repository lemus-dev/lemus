#!/usr/bin/env python3
"""Renders a transcription (transcribe.py --json) through proteusrun and compares it with the
recording it came from: lined up by their attacks, level-matched over the whole clip, then the
long-term spectrum in third-octave bands and each note's attack (level, brightness).

    compare.py BUILD_DIR ROM_DIR NOTES.json [--wav OURS.wav] [--rate 44100]

--wav keeps our render, cut and lined up like the recording's span (for an A/B scene).
"""
import argparse
import json
import os
import subprocess
import tempfile

import numpy as np
import soundfile as sf
from scipy import signal

ap = argparse.ArgumentParser()
ap.add_argument('build')
ap.add_argument('roms')
ap.add_argument('notes')
ap.add_argument('--wav')
ap.add_argument('--rate', type=int, default=44100)
ap.add_argument('--release', type=float, default=1.5, help='seconds rendered past the clip')
ap.add_argument('--preset', type=int, help="another preset than the transcription's (0-511)")
a = ap.parse_args()

J = json.load(open(a.notes))
R = a.rate
START = 3.0


def load(path):
    raw = subprocess.run(['ffmpeg', '-nostdin', '-loglevel', 'error', '-i', path, '-ac', '2', '-ar', str(R), '-f', 'f32le', '-'],
                         capture_output=True, check=True).stdout
    return np.frombuffer(raw, dtype=np.float32).astype(np.float64).reshape(-1, 2)


rec = load(J['source'])
rec = rec[int(J['t0'] * R):int(J['t1'] * R)]
dur = len(rec) / R

PRESET = a.preset if a.preset is not None else J['preset']
# MIDI reaches presets 0-127; past them proteusrun turns the knob (--preset)
lines = ['2.6 midi c0%02x' % PRESET] if PRESET < 128 else []
PICK = [] if PRESET < 128 else ['--preset', str(PRESET)]
for n in J['notes']:
    lines.append('%.4f midi 90%02x%02x' % (START + n['at'], n['note'], n['vel']))
    lines.append('%.4f midi 80%02x40' % (START + n['at'] + n['len'], n['note']))
with tempfile.TemporaryDirectory() as tmp:
    ev = os.path.join(tmp, 'ev.txt')
    open(ev, 'w').write('\n'.join(lines) + '\n')
    wav = os.path.join(tmp, 'out.wav')
    subprocess.run([os.path.join(a.build, 'proteusrun'), '--roms', a.roms, '--seconds', str(START + dur + a.release),
                    '--rate', str(R), '--events', ev, '--wav', wav] + PICK, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    ours, _ = sf.read(wav)
ours = ours[int(START * R):]


def env(x):
    m = np.abs(x).mean(1)
    b, aa = signal.butter(2, 30 / (R / 2))
    e = np.maximum(signal.filtfilt(b, aa, m), 0)
    return np.maximum(0, np.diff(np.log(e + 1e-5), prepend=0))


# line up by the attacks' envelope (within +-50 ms)
er, eo = env(rec), env(ours[:len(rec)])
lags = np.arange(-int(0.15 * R), int(0.15 * R) + 1, 8)
cc = [np.dot(er[max(0, l):len(er) + min(0, l)], eo[max(0, -l):len(eo) - max(0, l)][:len(er[max(0, l):len(er) + min(0, l)])]) for l in lags]
lag = int(lags[int(np.argmax(cc))])
if lag > 0:
    ours = np.concatenate([np.zeros((lag, 2)), ours])
else:
    ours = ours[-lag:]
ours = ours[:len(rec)]
if len(ours) < len(rec):
    ours = np.concatenate([ours, np.zeros((len(rec) - len(ours), 2))])
g = np.sqrt(np.mean(rec ** 2) / max(np.mean(ours ** 2), 1e-20))
print('lined up: ours %+.1f ms; level: recording %.1f dBFS RMS, ours %.1f dBFS (matched)' %
      (lag / R * 1000, 10 * np.log10(np.mean(rec ** 2)), 10 * np.log10(np.mean(ours ** 2))))
if a.wav:
    sf.write(a.wav, ours.astype(np.float32), R, subtype='FLOAT')
oursm = ours * g


def third(x):
    f, p = signal.welch(x.mean(1), R, nperseg=8192)
    out = []
    for fc in 1000 * 2 ** (np.arange(-17, 15) / 3):
        m = (f >= fc * 2 ** (-1 / 6)) & (f < fc * 2 ** (1 / 6))
        out.append((fc, 10 * np.log10(p[m].sum() + 1e-30)))
    return out


tr, to = third(rec), third(oursm)
top = max(d for _, d in tr)
print('third-octave bands, ours - recording (dB), bands within 60 dB of the loudest:')
row = []
diffs = []
for (fc, dr), (_, do) in zip(tr, to):
    if dr > top - 60:
        row.append('%s %+.1f' % (('%.0f' % fc) if fc < 1000 else ('%.1fk' % (fc / 1000)), do - dr))
        diffs.append(do - dr)
for i in range(0, len(row), 8):
    print('  ' + '   '.join(row[i:i + 8]))
print('  rms over bands %.2f dB' % np.sqrt(np.mean(np.array(diffs) ** 2)))

# stereo: L/R balance and correlation
for name, x in (('recording', rec), ('ours', oursm)):
    l, r_ = x[:, 0], x[:, 1]
    bal = 10 * np.log10(np.mean(l ** 2) / max(np.mean(r_ ** 2), 1e-20))
    corr = np.dot(l, r_) / np.sqrt(np.dot(l, l) * np.dot(r_, r_) + 1e-30)
    print('%-9s L/R %+.1f dB, correlation %.2f' % (name, bal, corr))

# pan per note, alone in its first 150 ms (no other attack within 150 ms)
print('pan of lone attacks (L/R dB, first 150 ms): note  recording  ours')
ats_all = sorted(J['notes'], key=lambda n: n['at'])
for i, n in enumerate(ats_all):
    t = n['at'] + 0.0055
    if any(abs(m['at'] - n['at']) < 0.15 for j, m in enumerate(ats_all) if j != i):
        continue
    s0 = int(t * R)
    if s0 + int(0.15 * R) > len(rec):
        continue
    def pan(x):
        seg = x[s0:s0 + int(0.15 * R)] - x[max(0, s0 - int(0.02 * R)):s0].mean(0)
        return 10 * np.log10(np.mean(seg[:, 0] ** 2) / max(np.mean(seg[:, 1] ** 2), 1e-20))
    print('  %3d  %+5.1f  %+5.1f' % (n['note'], pan(rec), pan(oursm)))

# per attack: level and centroid over 100 ms
print('per attack (100 ms): ours - recording, level dB and brightness (spectral centroid, %)')
ats = sorted(set(round(n['at'] + 0.0055, 3) for n in J['notes']))
lv, ct = [], []
for t in ats:
    s = int(t * R)
    if s + int(0.1 * R) > len(rec):
        continue
    sr_, so = rec[s:s + int(0.1 * R)].mean(1), oursm[s:s + int(0.1 * R)].mean(1)
    def cen(x):
        X = np.abs(np.fft.rfft(x * np.hanning(len(x))))
        f = np.fft.rfftfreq(len(x), 1 / R)
        return (X * f).sum() / (X.sum() + 1e-20)
    d = 10 * np.log10(np.mean(so ** 2) / max(np.mean(sr_ ** 2), 1e-20))
    c = 100 * (cen(so) / max(cen(sr_), 1) - 1)
    lv.append(d)
    ct.append(c)
print('  level: median %+.1f dB, spread (rms about it) %.1f dB; centroid: median %+.0f %%' %
      (np.median(lv), np.sqrt(np.mean((np.array(lv) - np.median(lv)) ** 2)), np.median(ct)))

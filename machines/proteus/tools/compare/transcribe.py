#!/usr/bin/env python3
"""Transcribes a recording of a Proteus preset into notes, with that preset's own notes as
templates (templates.py): a sample player's notes are the same every time, so the recording at
each attack is fitted as a sum of templates (non-negative least squares on a log-frequency
spectrum), and each note's end is where the recording stops following its held template.

    transcribe.py RECORDING TEMPLATES.npz [--t0 S] [--t1 S] [--vel-templates LOW.npz HIGH.npz]
                  [--json OUT.json] [--max-poly 6] [--thresh 0.12]

Prints one line a note (time, note, length, level against the template in dB, velocity) and with
--json writes them as scene notes (seconds from --t0, less the unit's note-on to sound time,
5.5 ms, so a scene's notes sound where the recording's do).
Run with a venv that has numpy, scipy and soundfile.
"""
import argparse
import json
import subprocess

import numpy as np
from scipy.optimize import nnls

ap = argparse.ArgumentParser()
ap.add_argument('rec')
ap.add_argument('templates')
ap.add_argument('--t0', type=float, default=0)
ap.add_argument('--t1', type=float, default=None)
ap.add_argument('--json')
ap.add_argument('--max-poly', type=int, default=6)
ap.add_argument('--thresh', type=float, default=0.12)
ap.add_argument('--gain', type=float, default=0.8, help='a further note must leave at most this much of the residual (norm)')
ap.add_argument('--onset-k', type=float, default=1.5)
ap.add_argument('--vel-curve', help='JSON {"vel": [...], "db": [...]}: the preset level against velocity')
ap.add_argument('--latency', type=float, default=0.0055)
ap.add_argument('--drum', type=float, metavar='LEN',
                help='a kit: each hit holds LEN s or until its key strikes again (no end search)')
ap.add_argument('--verbose', action='store_true')
a = ap.parse_args()

R = 44100
HOP = 441          # 10 ms
NFFT = 4096


def load(path):
    raw = subprocess.run(['ffmpeg', '-nostdin', '-loglevel', 'error', '-i', path, '-ac', '1', '-ar', str(R), '-f', 'f32le', '-'],
                         capture_output=True, check=True).stdout
    return np.frombuffer(raw, dtype=np.float32).astype(np.float64)


# log-frequency filterbank: 1/3 semitone from MIDI 20 to 118 (7.5 kHz), or to 135 (19.9 kHz) for a
# kit, whose hats and cymbals sit above
TOP = 135 if a.drum else 118
cents = np.arange(20 * 3, TOP * 3 + 1) / 3.0
fc = 440 * 2 ** ((cents - 69) / 12)
fft_f = np.fft.rfftfreq(NFFT, 1 / R)
FB = np.zeros((len(fc), len(fft_f)))
for i, f in enumerate(fc):
    lo, hi = f * 2 ** (-1 / 36), f * 2 ** (1 / 36)
    w = np.maximum(0, 1 - np.abs(np.log2(np.maximum(fft_f, 1e-9) / f)) * 36)
    if w.sum() == 0:
        w[np.argmin(np.abs(fft_f - f))] = 1
    FB[i] = w / w.sum()
WIN = np.hanning(NFFT)


def spec(x):
    n = max(0, (len(x) - NFFT) // HOP + 1)
    out = np.empty((n, len(fc)))
    for k in range(n):
        out[k] = FB @ np.abs(np.fft.rfft(WIN * x[k * HOP:k * HOP + NFFT]))
    return out


# --- templates
T = np.load(a.templates)
tx = T['x'].mean(1) if T['x'].ndim == 2 else T['x']
tS = spec(tx.astype(np.float64))
notes = list(T['notes'])
ons = T['onsets']
hold = float(T['hold'])
ATT = 15                     # frames of the attack fitted (150 ms)
att, held, lag = [], [], []
for i, n in enumerate(notes):
    f0 = int(round(ons[i] * R / HOP))
    # the attack's mean spectrum over its first 1..ATT frames (an attack the next one follows
    # closely is fitted over fewer)
    att.append(np.cumsum(tS[f0:f0 + ATT], axis=0) / np.arange(1, ATT + 1)[:, None])
    held.append(tS[f0:f0 + int(hold * R / HOP)])
    # release lag: from key-up to the note's level 8 dB under its level at key-up
    e = tS[f0:f0 + int((hold + 1.0) * R / HOP)].sum(1)
    ku = int(hold * R / HOP)
    k = ku
    while k < len(e) - 1 and e[k] > e[ku - 1] * 0.4:
        k += 1
    lag.append((k - ku) * HOP / R)
Aspan = np.array(att).transpose(1, 2, 0)   # frames x bins x notes
A = Aspan[-1]                              # bins x notes: the whole attack

# --- recording
x = load(a.rec)
t1 = a.t1 if a.t1 else len(x) / R
x = x[int(a.t0 * R):int(t1 * R)]
S = spec(x)
# attacks: the flux of a short spectrum (23 ms, 5 ms steps), each then placed on a 1 ms envelope at
# the steepest rise of its level within 15 ms (the long frames above are 93 ms: too coarse to time)
NS, HS = 1024, 220
ws = np.hanning(NS)
ns = max(0, (len(x) - NS) // HS + 1)
SS = np.array([np.abs(np.fft.rfft(ws * x[k * HS:k * HS + NS])) for k in range(ns)])
L = np.log1p(SS * 1000)
flux = np.concatenate([[0], np.maximum(0, np.diff(L, axis=0)).sum(1)])
med = np.array([np.median(flux[max(0, k - 60):k + 60]) for k in range(len(flux))])
thr = med + a.onset_k * np.std(flux)
H1 = 44
e1 = np.array([np.sum(x[i:i + 2 * H1] ** 2) for i in range(0, len(x) - 2 * H1, H1)])
d1 = np.diff(np.log(e1 + 1e-10), prepend=0)
ahead = np.array([e1[i:i + 20].max() for i in range(len(e1))])
d1[ahead < e1.max() * 1e-4] = 0
onset_t = []
for k in range(2, len(flux) - 2):
    if flux[k] > thr[k] and flux[k] == flux[k - 2:k + 3].max():
        # the window that first sees an attack starts up to 23 ms before it
        c = (k * HS + NS / 2) / R
        lo, hi = max(1, int((c - 0.025) * R / H1)), min(len(d1) - 1, int((c + 0.015) * R / H1))
        t = (lo + int(np.argmax(d1[lo:hi]))) * H1 / R if hi > lo else c
        if not onset_t or t - onset_t[-1] >= 0.04:
            onset_t.append(t)
# the level above 5 kHz on 1 ms steps, to time hats and cymbals (drum mode)
from scipy import signal as _sig
_hb, _ha = _sig.butter(4, 5000 / (R / 2), 'high')
_xh = _sig.lfilter(_hb, _ha, x)
eh1 = np.array([np.sum(_xh[i:i + 2 * H1] ** 2) for i in range(0, len(_xh) - 2 * H1, H1)])
dh1 = np.diff(np.log(eh1 + 1e-12), prepend=0)
dh1[np.array([eh1[i:i + 20].max() for i in range(len(eh1))]) < eh1.max() * 1e-4] = 0


def bright_time(t):
    lo, hi = max(1, int((t - 0.005) * R / H1)), min(len(dh1) - 1, int((t + 0.035) * R / H1))
    return (lo + int(np.argmax(dh1[lo:hi]))) * H1 / R if hi > lo else t


# a clip cut on an attack: sound in its first 20 ms within 30 dB of its loudest is an attack at 0
if len(e1) > 20 and e1[:20].max() > e1.max() * 1e-3 and not (onset_t and onset_t[0] < 0.04):
    onset_t.insert(0, 0.0)
# the long frame that starts at each attack
onsets = [int(np.ceil(t * R / HOP)) for t in onset_t]

# a kit's hits overlap in time but not in spectrum: a hat under a kick holds a small share of the
# attack's energy, all of it high. In drum mode a second pass fits further hits to what is left above
# 5 kHz.
HB = fc > 5000
# the notes whose attack holds at least a third of its level (norm) above 5 kHz: hats, cymbals
HBOK = None
events = []
fits = []
active = {}                  # note -> (frame on, weight)
for oi, k in enumerate(onsets):
    nxt = onsets[oi + 1] if oi + 1 < len(onsets) else len(S)
    # only frames that end before the next attack (a frame is 93 ms), at least one
    span = int(np.clip(min(nxt - k - 9, len(S) - k), 1, ATT))
    if k >= len(S):
        continue
    A = Aspan[span - 1]
    An = np.linalg.norm(A, axis=0) + 1e-20
    # frames that end before the attack (a frame is 93 ms)
    before = S[max(0, k - 12):max(0, k - 9)].mean(0) if k >= 10 else np.zeros(S.shape[1])
    D = np.maximum(0, S[k:k + span].mean(0) - before)
    if D.sum() <= 0:
        if a.verbose:
            print('  onset %.3f: nothing new' % (onset_t[oi] + a.t0))
        continue
    # greedy: add the note that most reduces the residual, refit, up to max-poly
    chosen = []
    resid = D.copy()
    for _ in range(a.max_poly):
        score = (A.T @ resid) / An
        for c in chosen:
            score[c] = -1
        j = int(np.argmax(score))
        if score[j] <= 0:
            break
        trial = chosen + [j]
        w, rn = nnls(A[:, trial], D)
        if chosen and rn > np.linalg.norm(resid) * a.gain:
            break
        chosen = trial
        resid = D - A[:, chosen] @ w
    # drum mode: hits in what is left above 5 kHz, each one's gain fitted there alone
    extra = {}
    if a.drum and chosen and HB.any():
        w0, _r = nnls(A[:, chosen], D)
        rh = np.maximum((D - A[:, chosen] @ w0)[HB], 0)
        Ah = A[HB]
        bright = np.linalg.norm(Ah, axis=0) >= 0.33 * (np.linalg.norm(A, axis=0) + 1e-20)
        lo = ~HB
        for _ in range(2):
            if np.linalg.norm(rh) < 0.2 * np.linalg.norm(D[HB]):
                break
            score = (Ah.T @ rh) / (np.linalg.norm(Ah, axis=0) + 1e-20)
            score[~bright] = -1
            for c in chosen + list(extra):
                score[c] = -1
            j = int(np.argmax(score))
            if score[j] <= 0:
                break
            wj = float(Ah[:, j] @ rh / max(Ah[:, j] @ Ah[:, j], 1e-20))
            # no more below 5 kHz than twice what the attack holds there
            m = A[lo, j] > 1e-6 * A[:, j].max()
            if m.any():
                wj = min(wj, float(np.min((2 * D[lo][m] + 1e-3 * D.max()) / A[lo, j][m])))
            nr = np.maximum(rh - wj * Ah[:, j], 0)
            if a.verbose:
                print('    high band: left %.0f %% of the attack\'s, best %d leaves %.0f %% of that' % (100 * np.linalg.norm(rh) / max(np.linalg.norm(D[HB]), 1e-20), notes[j], 100 * np.linalg.norm(rh - wj * Ah[:, j]) / max(np.linalg.norm(rh), 1e-20)))
            # a hit takes 30 % of what is left; 15 % when nothing chosen explains the high band at all
            need = 0.85 if np.linalg.norm(rh) > 0.8 * np.linalg.norm(D[HB]) else 0.7
            if np.linalg.norm(rh - wj * Ah[:, j]) > need * np.linalg.norm(rh):
                break
            extra[j] = wj
            rh = nr
    if not chosen:
        continue
    Dm = D - sum((wj * A[:, j] for j, wj in extra.items()), np.zeros_like(D))
    w, rn = nnls(A[:, chosen], np.maximum(Dm, 0))
    if extra:
        chosen = chosen + list(extra)
        w = np.concatenate([w, list(extra.values())])
        rn = np.linalg.norm(D - A[:, chosen] @ w)
    fits.append(1 - (rn / np.linalg.norm(D)) ** 2)
    big = w.max()
    if a.verbose:
        print('  onset %.3f (%d frames): %s, fit %.0f %%' % (onset_t[oi] + a.t0, span, ' '.join('%d:%+.1f' % (notes[j], 20 * np.log10(max(wj, 1e-9))) for j, wj in zip(chosen, w)), 100 * fits[-1]))
    for j, wj in zip(chosen, w):
        if (wj >= a.thresh * big or j in extra) and wj > 0:
            events.append([k, notes[j], wj, j, bright_time(onset_t[oi]) if j in extra else onset_t[oi]])

# note ends: where the recording falls 8 dB under the held template, scaled, at the note's bins
def band(j):
    n = notes[j]
    idx = []
    for h in range(1, 6):
        m = n + 12 * np.log2(h)
        c = int(round((m - 20) * 3))
        idx += [c - 1, c, c + 1]
    return np.array([c for c in idx if 0 <= c < len(fc)])

out = []
events.sort(key=lambda e: (e[0], e[1]))
for ei, (k, n, w, j, t_attack) in enumerate(events):
    # the next attack of the same note ends it
    nxt = next((e[0] for e in events[ei + 1:] if e[1] == n), len(S))
    b = band(j)
    hl = held[j]
    end = nxt
    below = 0
    if a.drum:
        end = min(nxt, k + int(a.drum * R / HOP))
    for f in (range(k + 3, nxt) if not a.drum else ()):
        tf = min(f - k, len(hl) - 1)
        expect = w * hl[tf, b].sum()
        got = S[f, b].sum()
        if f - k >= len(hl):
            # past the template's hold: follow its last level
            expect = w * hl[-1, b].sum()
        if got < 0.4 * expect:
            below += 1
            if below >= 3:
                end = f - 2
                break
        else:
            below = 0
    t_on = t_attack
    t_off = max(t_on + 0.03, end * HOP / R - (0 if a.drum else lag[j]))
    db = 20 * np.log10(w)
    out.append((t_on, n, t_off - t_on, db))

# the whole clip rebuilt from the notes' held templates (their sustain and decay too): how much of
# the recording's (square-root) spectrogram it explains
P = np.zeros_like(S)
for (t_on, n, ln, db), (k, _, w, j, _t) in zip(out, events):
    hl = held[j]
    end = min(len(S), k + int(ln * R / HOP) + 1)
    m = min(end - k, len(hl))
    P[k:k + m] += w * hl[:m]
rs, ps = np.sqrt(S), np.sqrt(P)
g = (rs * ps).sum() / max((ps * ps).sum(), 1e-20)
whole = 1 - ((rs - g * ps) ** 2).sum() / max((rs * rs).sum(), 1e-20)

vel_of = None
if a.vel_curve:
    # the recording's own gain is unknown: its loudest tenth of notes are taken as velocity 112
    vc = json.load(open(a.vel_curve))
    dbs = np.array([o[3] for o in out])
    top = np.percentile(dbs, 90) if len(dbs) else 0
    ref = float(np.interp(112, vc['vel'], vc['db']))
    shift = ref - top
    curve_db = np.maximum.accumulate(np.array(vc['db']))
    vel_of = lambda db: int(np.clip(round(np.interp(db + shift, curve_db + np.arange(len(curve_db)) * 1e-6, vc['vel'])), 1, 127))

names = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B']
for t_on, n, ln, db in out:
    v = vel_of(db) if vel_of else int(T['vel'])
    print('%8.3f  %-3s%d (%3d)  len %6.3f  %+6.1f dB  vel %3d' % (t_on + a.t0, names[n % 12], n // 12 - 1, n, ln, db, v))
if a.json:
    scene = []
    for t_on, n, ln, db in out:
        v = vel_of(db) if vel_of else int(T['vel'])
        scene.append({'at': round(max(0.0, t_on - a.latency), 4), 'note': int(n), 'len': round(ln, 4), 'vel': v, 'db': round(db, 2)})
    json.dump({'source': a.rec, 't0': a.t0, 't1': t1, 'preset': int(T['preset']), 'notes': scene}, open(a.json, 'w'), indent=1)
print('%d onsets, %d notes; attacks explained: median %.0f %%, worst %.0f %%; whole clip %.0f %%' % (len(onsets), len(out), 100 * np.median(fits), 100 * np.min(fits), 100 * whole))

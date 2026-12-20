"""Fits the tone generator's time constants (core/tg.h, Tg::Fit) to recordings of the demo songs,
which the firmware plays note for note as the real unit did.

Each evaluation renders the songs with ry30seq (the tone generator's DAC output, no analog stage)
and compares log band envelopes (16 bands from 80 Hz to 11 kHz, 10 ms frames) with the recording,
aligned by a time map fitted once (local correlation in 6 s windows around a known start, then a
line: offset and speed). Each band's median difference is removed first (the recording chain's EQ
and level, and the output stage's), so what's left is envelope shape: decays, attacks, filter
sweeps. Frames where the recording is more than 50 dB under its band's loudest are left out (its
noise floor and the codec's).

  python envfit.py SEQ ROMDIR STATE REF.wav OUTDIR [--eval K=V,...] [--fit K,K,...]

Without --fit it prints the cost of the defaults and of --eval; with --fit it runs Nelder-Mead over
those constants (log scale) from the --eval values.
"""
import os
import subprocess
import sys
import numpy as np
import soundfile as sf
from scipy import optimize, signal

HOP = 480
SR = 48000
EDGES = np.geomspace(80, 11000, 17)

# The songs: the keys that select and start each (ry30seq commands), the recording's chapter start
# (s) and how long to compare.
SONGS = {
    'demo1': {'keys': ['key:3:4:80', 'run:400', 'key:5:1:80', 'run:200', 'key:4:1:80', 'run:300', 'key:4:6:80'],
              'ref': 7.6, 'length': 136.0},
    'demo2': {'keys': ['key:3:4:80', 'run:400', 'key:5:1:80', 'run:200', 'key:5:2:80', 'run:300', 'key:4:6:80'],
              'ref': 145.0, 'length': 148.0},
}


def bands(x):
    f, t, Z = signal.stft(x, SR, nperseg=2048, noverlap=2048 - HOP, boundary=None, padded=False)
    p = np.abs(Z) ** 2
    out = np.zeros((len(EDGES) - 1, p.shape[1]))
    for i, (lo, hi) in enumerate(zip(EDGES[:-1], EDGES[1:])):
        m = (f >= lo) & (f < hi)
        out[i] = p[m].sum(0)
    return 10 * np.log10(out + 1e-14)


def render(seq, romdir, state, song, out, fit=''):
    s = SONGS[song]
    cmd = [seq, '--rom', romdir, '--state', state, '--wav', out]
    if fit:
        cmd += ['--fit', fit]
    cmd += s['keys'] + [f'run:{int((s["length"] + 10) * 1000)}']
    subprocess.run(cmd, check=True, stdout=subprocess.DEVNULL)
    x, sr = sf.read(out, always_2d=True, dtype='float32')
    return x.mean(1)


def onset_of(x):
    """The first frame over -60 dBFS: the song's first sound."""
    e = np.convolve(x * x, np.ones(480) / 480, 'same')
    return int(np.argmax(e > 1e-6))


def coarse_start(ref_b, ours_b, guess, span=1500):
    """The recording frame where ours frame 0 falls: the first 20 s matched within +-15 s."""
    W = 2000
    o = ours_b[:, :W] - ours_b[:, :W].mean(1, keepdims=True)
    best = (guess, -1)
    for lag in range(int(guess) - span, int(guess) + span):
        if lag < 0 or lag + W > ref_b.shape[1]:
            continue
        r = ref_b[:, lag:lag + W]
        r = r - r.mean(1, keepdims=True)
        c = (o * r).sum() / (np.linalg.norm(o) * np.linalg.norm(r) + 1e-9)
        if c > best[1]:
            best = (lag, c)
    return best


def time_map(ref_b, ours_b, start_guess):
    """Recording frame = k x ours frame + c, from 6 s windows each matched within +-150 ms."""
    start_guess, score = coarse_start(ref_b, ours_b, start_guess)
    pts = []
    W = 600
    n = ours_b.shape[1]
    for s in range(0, n - W, W // 2):
        o = ours_b[:, s:s + W]
        o = o - o.mean(1, keepdims=True)
        if o.std() < 1:
            continue
        best = None
        for lag in range(-15, 16):
            r0 = int(round(start_guess + s + lag))
            if r0 < 0 or r0 + W > ref_b.shape[1]:
                continue
            r = ref_b[:, r0:r0 + W]
            r = r - r.mean(1, keepdims=True)
            c = (o * r).sum() / (np.linalg.norm(o) * np.linalg.norm(r) + 1e-9)
            if best is None or c > best[1]:
                best = (lag, c)
        if best and best[1] > 0.3:
            pts.append((s, start_guess + s + best[0], best[1]))
            start_guess += best[0] * 0.5  # follow a slow drift
    pts = np.array(pts)
    A = np.vstack([pts[:, 0], np.ones(len(pts))]).T
    k, c = np.linalg.lstsq(A, pts[:, 1], rcond=None)[0]
    res = pts[:, 1] - (k * pts[:, 0] + c)
    return k, c, res, pts


def warp(ours_b, k, c, n_ref):
    """Ours resampled onto the recording's frames."""
    t_ours = (np.arange(n_ref) - c) / k
    ok = (t_ours >= 0) & (t_ours <= ours_b.shape[1] - 1)
    out = np.full((ours_b.shape[0], n_ref), np.nan)
    for i in range(ours_b.shape[0]):
        out[i, ok] = np.interp(t_ours[ok], np.arange(ours_b.shape[1]), ours_b[i])
    return out


def cost(ref_b, ours_w):
    valid = ~np.isnan(ours_w[0])
    r = ref_b[:, valid]
    o = ours_w[:, valid]
    floor = r.max(1, keepdims=True) - 50
    use = r > floor
    o = np.maximum(o, floor)
    d = o - r
    off = np.array([np.median(d[i, use[i]]) for i in range(d.shape[0])])
    d = d - off[:, None]
    d = np.clip(d, -20, 20)
    return float(np.sqrt((d[use] ** 2).mean())), off


class Fitter:
    def __init__(self, seq, romdir, state, ref, outdir):
        self.seq, self.romdir, self.state, self.outdir = seq, romdir, state, outdir
        self.refs = {}
        for name, s in SONGS.items():
            x, sr = sf.read(ref, start=int((s['ref'] - 2) * SR), stop=int((s['ref'] + s['length']) * SR), always_2d=True, dtype='float32')
            self.refs[name] = bands(x.mean(1))
        self.maps = {}

    def songs(self, fit):
        out = {}
        for name in SONGS:
            path = os.path.join(self.outdir, f'{name}.wav')
            out[name] = render(self.seq, self.romdir, self.state, name, path, fit)
        return out

    def setup(self, fit=''):
        for name, x in self.songs(fit).items():
            ob = bands(x)
            # the first sound in each, as the start guess: the recording window starts 2 s before
            guess = 200 - onset_of(x) / HOP
            k, c, res, pts = time_map(self.refs[name], ob, guess)
            self.maps[name] = (k, c)
            print(f'{name}: recording = {k:.6f} x ours + {c:.1f} frames ({(k - 1) * 1e6:+.0f} ppm), {len(pts)} windows, residual rms {np.sqrt((res ** 2).mean()) * 10:.1f} ms, max {np.abs(res).max() * 10:.1f} ms')

    def evaluate(self, fit=''):
        total, offs = [], {}
        for name, x in self.songs(fit).items():
            k, c = self.maps[name]
            w = warp(bands(x), k, c, self.refs[name].shape[1])
            e, off = cost(self.refs[name], w)
            total.append(e)
            offs[name] = off
        return float(np.mean(total)), total, offs


def main():
    seq, romdir, state, ref, outdir = sys.argv[1:6]
    args = sys.argv[6:]
    base = ''
    fitkeys = []
    for i, a in enumerate(args):
        if a == '--eval':
            base = args[i + 1]
        if a == '--fit':
            fitkeys = args[i + 1].split(',')
    os.makedirs(outdir, exist_ok=True)
    F = Fitter(seq, romdir, state, ref, outdir)
    F.setup()
    c0, per, offs = F.evaluate('')
    print(f'defaults: {c0:.3f} dB rms ({", ".join(f"{p:.3f}" for p in per)})')
    for name, off in offs.items():
        print(f'  {name} band offsets (ours - recording, dB):', ' '.join(f'{v:+.1f}' for v in off))
    vals = dict(kv.split('=') for kv in base.split(',') if kv)
    vals = {k: float(v) for k, v in vals.items()}
    if base:
        c1, per, _ = F.evaluate(base)
        print(f'{base}: {c1:.3f} dB rms ({", ".join(f"{p:.3f}" for p in per)})')
    if not fitkeys:
        return
    defaults = {'decay': 10240, 'decaysteps': 4.73, 'attack': 0.2566, 'attacksteps': 8, 'damp': 0.12, 'sweep': 0.937,
                'sweepsteps': 5.39, 'resonance': 5.0, 'lift': 2.65, 'liftframes': 984, 'liftfall': 126,
                'levelstep': 0.0625}
    x0 = np.log([vals.get(k, defaults[k]) for k in fitkeys])

    def f(x):
        s = ','.join(f'{k}={v:.6g}' for k, v in zip(fitkeys, np.exp(x)))
        c, per, _ = F.evaluate(s)
        print(f'  {s}: {c:.4f}', flush=True)
        return c

    r = optimize.minimize(f, x0, method='Nelder-Mead', options={'xatol': 0.02, 'fatol': 0.002, 'maxfev': 120,
                                                                'initial_simplex': [x0] + [x0 + 0.3 * np.eye(len(x0))[i] for i in range(len(x0))]})
    best = ','.join(f'{k}={v:.4g}' for k, v in zip(fitkeys, np.exp(r.x)))
    print(f'best: {best}: {r.fun:.4f} dB rms (defaults {c0:.4f})')


if __name__ == '__main__':
    main()

# Each voice's envelope against the recordings: for every key-on of the A/B scenes, the recording
# projected on our render of that voice alone (ry30seq --solo), in 0.25 ms frames, as dB over the
# level 24-32 ms after the key-on. Prints the median by attack rate and fits the attack-64 lift
# (Tg::Fit liftDb, liftFrames, liftFallFrames) to it.
#   python voiceenv.py SCENE_DIR [--seq ry30seq] [--rom DIR] [--fit K=V,...]
# SCENE_DIR: the A/B set (scene .json files whose first audio source is the recording and whose
# ya-drums-30 source has a state). Rendering ours with the lift off (--fit lift=0) measures it.
import argparse, collections, glob, json, os, re, subprocess, sys, tempfile
from multiprocessing import Pool
import numpy as np, soundfile as sf
from scipy import signal

HERE = os.path.dirname(os.path.abspath(__file__))
p = argparse.ArgumentParser()
p.add_argument('scenes')
p.add_argument('--seq', default=os.path.join(HERE, '../../../../build/ry30/ry30seq'))
p.add_argument('--rom', help='the ROM folder (default: the one ry30seq was built with)')
p.add_argument('--fit', default='')
A = p.parse_args()
FL, NF = 12, 128  # 0.25 ms frames, 32 ms
SOS = signal.butter(2, [150, 9000], 'bandpass', fs=48000, output='sos')
B64 = '.ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+'


def board_of(state_path, out):
    # the plugin state: JUCE's base64 of the machine state, whose board part ends at its tag 'RYM'
    t = re.search(r'base64:unit="([^"]*)"', open(state_path, 'rb').read().decode('latin-1')).group(1)
    n, data = t.split('.', 1)
    v = 0
    for k, ch in enumerate(data):
        v |= B64.index(ch) << (6 * k)
    raw = v.to_bytes((len(data) * 6 + 7) // 8, 'little')[:int(n)]
    open(out, 'wb').write(raw[:raw.rindex(b'RYM\x01')])


def render(board, ms, solo=None, keys=False):
    fd, wav = tempfile.mkstemp(suffix='.wav')
    os.close(fd)
    cmd = [A.seq] + (['--rom', A.rom] if A.rom else []) + ['--state', board, '--wav', wav] + (['--fit', A.fit] if A.fit else [])
    cmd += (['--solo', solo] if solo else []) + (['keys'] if keys else []) + ['run:%d' % ms]
    txt = subprocess.run(cmd, check=True, capture_output=True, text=True).stdout
    x = sf.read(wav, always_2d=True)[0].mean(1)
    os.remove(wav)
    return x, txt


def scene(path):
    d = json.load(open(path))
    real = next(s for s in d['sources'] if 'audio' in s)
    ours = next(s for s in d['sources'] if 'state' in s)
    base = os.path.dirname(path)
    r = sf.read(os.path.join(base, real['audio']), always_2d=True)[0].mean(1)
    fd, board = tempfile.mkstemp(suffix='.board')
    os.close(fd)
    board_of(os.path.join(base, ours['state']), board)
    ms = int(len(r) / 48)
    x, txt = render(board, ms, keys=True)
    m = min(len(r), len(x), 8 * 48000)
    lag = int(np.argmax(signal.correlate(r[:m], x[:m], 'full', method='fft')) - (m - 1))
    hits = []
    for line in txt.splitlines():
        f = line.split()
        if 'start' in f:
            hits.append((float(f[0]), f[f.index('start') + 1], int(f[f.index('eg') + 1], 16)))
    rb = signal.sosfilt(SOS, r)
    out = []
    for w in sorted(set(h[1] for h in hits)):
        yb = signal.sosfilt(SOS, render(board, ms, solo=w)[0])
        for t, ww, att in hits:
            if ww != w:
                continue
            i = int(round(t * 48000))
            j = i + lag
            if j < 96 or j + NF * FL + 96 > len(rb) or i + NF * FL > len(yb):
                continue
            seg = yb[i:i + 960]  # the hit to the sample, on its first 20 ms
            k = int(np.argmax(signal.correlate(rb[j - 48:j + 960 + 48], seg, 'valid'))) - 48
            g, q = [], []
            for n in range(NF):
                a, b = yb[i + n * FL:i + (n + 1) * FL], rb[j + k + n * FL:j + k + (n + 1) * FL]
                aa = np.dot(a, a)
                g.append(np.dot(a, b) / aa if aa > 1e-12 else np.nan)
                q.append(np.dot(a, b) / np.sqrt(aa * np.dot(b, b) + 1e-20) if aa > 1e-12 else 0)
            out.append((att, g, q))
    os.remove(board)
    return out


if __name__ == '__main__':
    files = sorted(glob.glob(os.path.join(A.scenes, '*.json')))
    by = collections.defaultdict(list)
    with Pool(min(8, os.cpu_count() or 1)) as pool:
        for res in pool.map(scene, files):
            for att, g, q in res:
                g, q = np.array(g, float), np.array(q, float)
                if np.nanmedian(q[:120]) < 0.85:  # the voice doesn't dominate its frames
                    continue
                db = 20 * np.log10(np.abs(g) + 1e-9)
                by[att].append(db - np.nanmedian(db[96:128]))
    print('real over ours, dB over the level 24-32 ms after key-on; 1 ms columns from 0 ms')
    for att in sorted(by):
        if len(by[att]) < 5:
            continue
        c = np.nanmedian(by[att], 0)
        print('attack %2d %4d hits |' % (att, len(by[att])), ' '.join('%+4.1f' % np.mean(c[n:n + 4]) for n in range(0, NF, 4)))
    if 64 in by and len(by[64]) >= 20:
        c = np.nanmedian(by[64], 0)
        t = (np.arange(NF) + 0.5) * FL
        best = None
        for lift in np.arange(0.0, 4.01, 0.05):
            for hold in range(800, 1100, 4):
                for fall in range(12, 301, 6):
                    m = np.where(t < hold, lift, np.where(t < hold + fall, lift * (1 - (t - hold) / fall), 0))
                    e = np.sqrt(np.mean((m - c)[4:] ** 2))
                    if best is None or e < best[0]:
                        best = (e, lift, hold, fall)
        print('attack 64: lift %.2f dB, held %d frames, falling over %d (%.2f dB rms)' % (best[1], best[2], best[3], best[0]))

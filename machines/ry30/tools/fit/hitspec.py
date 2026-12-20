# Each hit's spectrum against the recordings: for every key-on of the A/B scenes, the recording over
# our full mix in 1/3-octave bands (250 Hz-16 kHz), in the bands where that voice is at least 80 % of
# our mix (its render alone, ry30seq --solo, against the mix), each hit normalised at 0.5-2 kHz.
# Prints the median by voice group: the filter (low- and high-pass stages, the cutoff, resonance),
# optionally the pitch step or the wave.
#   python hitspec.py SCENE_DIR [--seq ry30seq] [--fit K=V,...] [--from S] [--win S] [--by filter|pitch|wave]
import argparse, collections, glob, json, os, re, subprocess, tempfile
from multiprocessing import Pool
import numpy as np, soundfile as sf
from scipy import signal

HERE = os.path.dirname(os.path.abspath(__file__))
p = argparse.ArgumentParser()
p.add_argument('scenes')
p.add_argument('--seq', default=os.path.join(HERE, '../../../../build/ry30/ry30seq'))
p.add_argument('--fit', default='')
p.add_argument('--from', dest='start', type=float, default=0.0, help='window start after the onset, s')
p.add_argument('--win', type=float, default=0.04, help='window length, s')
p.add_argument('--by', default='filter', choices=['filter', 'pitch', 'wave'])
A = p.parse_args()
B64 = '.ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+'
SOS = signal.butter(2, [150, 9000], 'bandpass', fs=48000, output='sos')
CENT = np.array([250 * 2 ** (k / 3) for k in range(19)])
N = 4096
FR = np.fft.rfftfreq(N, 1 / 48000)
MASKS = [(FR >= c * 2 ** (-1 / 6)) & (FR < c * 2 ** (1 / 6)) for c in CENT]
W, A0 = int(A.win * 48000), int(A.start * 48000)
WIN = np.hanning(W)
REF = (CENT >= 500) & (CENT <= 2000)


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
    cmd = [A.seq, '--state', board, '--wav', wav] + (['--fit', A.fit] if A.fit else [])
    cmd += (['--solo', solo] if solo else []) + (['keys'] if keys else []) + ['run:%d' % ms]
    txt = subprocess.run(cmd, check=True, capture_output=True, text=True).stdout
    x = sf.read(wav, always_2d=True)[0].mean(1)
    os.remove(wav)
    return x, txt


def spec(x, i):
    X = np.abs(np.fft.rfft(x[i + A0:i + A0 + W] * WIN, N)) ** 2
    return np.array([X[m].mean() for m in MASKS]) + 1e-18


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
            g = lambda k: f[f.index(k) + 1]
            hits.append(dict(t=float(f[0]), w=g('start'), pitch=float(g('pitch')), cut=g('cut'), f=g('f'), res=g('res')))
    rb = signal.sosfilt(SOS, r)
    out = []
    for w in sorted(set(h['w'] for h in hits)):
        y = render(board, ms, solo=w)[0]
        yb = signal.sosfilt(SOS, y)
        for h in hits:
            if h['w'] != w:
                continue
            i = int(round(h['t'] * 48000))
            j = i + lag
            if j < 96 or j + A0 + W + 96 > len(r) or i + A0 + W > len(y) or i + 960 > len(y):
                continue
            k = int(np.argmax(signal.correlate(rb[j - 48:j + 960 + 48], yb[i:i + 960], 'valid'))) - 48  # to the sample
            S, F, R = spec(y, i), spec(x, i), spec(r, j + k)
            dom = S / F >= 0.8
            if dom[REF].sum() < 2:
                continue
            db = 10 * np.log10(R / F)
            db -= db[REF & dom].mean()
            db[~dom] = np.nan
            out.append((db, h))
    os.remove(board)
    return out


def group(h):
    lp = sum(h['f'][i:i + 2] == '11' for i in range(0, 8, 2))
    hp = sum(h['f'][i:i + 2] == '13' for i in range(0, 8, 2))
    cut = int(h['cut'], 16)
    g = 'none' if lp + hp == 0 else 'lp%dhp%d %s%s' % (lp, hp, 'open' if cut >= 0x1f9f else '%04x' % (cut & 0x1f00),
                                                       ' res' if h['res'] != '0000' else '')
    if A.by == 'pitch':
        g += ' step %.2f' % 2 ** (h['pitch'] / 12)
    elif A.by == 'wave':
        g += ' %s %+.1f' % (h['w'], h['pitch'])
    return g


if __name__ == '__main__':
    files = sorted(glob.glob(os.path.join(A.scenes, '*.json')))
    by = collections.defaultdict(list)
    with Pool(min(8, os.cpu_count() or 1)) as pool:
        for res in pool.map(scene, files):
            for db, h in res:
                by[group(h)].append(db)
    print('real over ours, dB, each hit normalised at 0.5-2 kHz; %.0f-%.0f ms after the onset' % (A.start * 1000, (A.start + A.win) * 1000))
    print('%-34s %4s ' % ('group', 'n') + ' '.join('%5.0f' % c for c in CENT[4:]))
    for g, v in sorted(by.items()):
        if len(v) < 8:
            continue
        a = np.array(v)
        n = np.sum(~np.isnan(a), 0)
        with np.errstate(all='ignore'):
            med = np.nanmedian(a, 0)
        print('%-34s %4d ' % (g, len(v)) + ' '.join(('%+5.1f' % x) if c >= 4 else '    .' for x, c in zip(med[4:], n[4:])))

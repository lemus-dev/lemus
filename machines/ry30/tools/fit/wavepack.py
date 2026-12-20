# A per-wave sample pack against the wave ROM: each file is matched to the raw wave it plays and the
# pitch it plays it at (its first 40 ms correlated with every drum wave, read from the ROM and
# resampled, in 0.5 then 0.05 semitone steps). For the clear matches (one wave well ahead of the next,
# at a whole number of semitones), it prints:
#   - each file's spectrum over the same wave played as we play it (linear interpolation, the DAC's
#     48 kHz hold, the output stage's 17 kHz two-pole low-pass), 1/3 octaves, normalised at 0.5-2 kHz,
#     and the median by playback step;
#   - the level over the first 60 ms (300 Hz-3 kHz, 2.5 ms frames, normalised at 30-60 ms): the
#     attack-64 lift reads as about +2.65 dB for 20 ms.
# The files' own levels, envelopes and voice settings don't enter: the match holds the wave alone.
#   python wavepack.py PACK_DIR [--rom DIR]
import argparse, glob, os
import numpy as np, soundfile as sf
from scipy import signal

HERE = os.path.dirname(os.path.abspath(__file__))
p = argparse.ArgumentParser()
p.add_argument('pack', help='a folder of WAV files, one wave each')
p.add_argument('--rom', default=os.path.join(HERE, '../../../../../private/roms/ry30'))
A = p.parse_args()

prog = open(os.path.join(A.rom, 'yamaha_ry30_prog.bin'), 'rb').read()
WAVE = np.frombuffer(open(os.path.join(A.rom, 'yamaha_ry30_wave_XJ293A00.bin'), 'rb').read() +
                     open(os.path.join(A.rom, 'yamaha_ry30_wave_XJ294B00.bin'), 'rb').read(), '>i2') / 32768.0
# the wave table: 90 records of 17 bytes at program ROM 2269 (CPU A269, bank 0); +06/+07 the start / 256
START = [((prog[0x2269 + 17 * i + 6] << 8) | prog[0x2269 + 17 * i + 7]) << 8 for i in range(90)]
DRUMS = 84
EDGES = 1000 * 2 ** (np.arange(-17, 15) / 3)
CF = np.sqrt(EDGES[:-1] * EDGES[1:])
NFFT = 1 << 16
FR = np.fft.rfftfreq(NFFT, 1 / 48000)
BANDS = [(FR >= a) & (FR < b) for a, b in zip(EDGES[:-1], EDGES[1:])]
REF = (CF > 500) & (CF < 2000)
SHOW = (CF > 1400) & (CF < 15000)


def chain_db(f):
    # our DAC's 48 kHz hold and the 17 kHz Butterworth (core/analog.h), as power in dB
    x = f / 17000.0
    return 20 * np.log10(np.abs(np.sinc(f / 48000))) - 10 * np.log10((1 - x * x) ** 2 + (x / 0.7071) ** 2)


def raw(i, step, n):
    w = WAVE[START[i]:START[i + 1]]
    pos = np.arange(n) * step
    pos = pos[pos < len(w) - 2]
    i0 = pos.astype(int)
    fr = pos - i0
    return w[i0] * (1 - fr) + w[i0 + 1] * fr


def xc(a, b):
    # the best normalised correlation of a within b, and its lag
    L = 1 << int(np.ceil(np.log2(len(b) + len(a))))
    c = np.fft.irfft(np.fft.rfft(b, L) * np.conj(np.fft.rfft(a, L)), L)[:len(b) - len(a) + 1]
    e = np.sqrt(np.convolve(b ** 2, np.ones(len(a)), 'valid'))
    r = c / (e * np.linalg.norm(a) + 1e-12)
    k = int(np.argmax(r))
    return r[k], k


def bands(x):
    X = np.abs(np.fft.rfft(x * np.hanning(len(x)), NFFT)) ** 2
    return np.array([X[m].sum() for m in BANDS]) + 1e-20


def level(x, ms=2.5, n=24):
    h = int(48 * ms)
    return 10 * np.log10((x[:n * h].reshape(n, h) ** 2).mean(1) + 1e-20)


def load(path):
    x, sr = sf.read(path, always_2d=True)
    x = x.mean(1)
    if sr != 48000:
        g = np.gcd(48000, sr)
        x = signal.resample_poly(x, 48000 // g, sr // g)
    k = int(np.argmax(np.abs(x) > 0.02 * np.abs(x).max()))
    return x[max(0, k - 48):]


def match(x):
    a = x[:1920]
    coarse = []
    for i in range(DRUMS):
        for st in np.arange(-24, 6.01, 0.5):
            y = raw(i, 2 ** (st / 12), 2880)
            if len(y) >= 2400:
                coarse.append((xc(a, y)[0], i, st))
    coarse.sort(reverse=True)
    fine = []
    for _, i, st0 in coarse[:4]:
        for st in np.arange(st0 - 0.5, st0 + 0.501, 0.05):
            y = raw(i, 2 ** (st / 12), 2880)
            if len(y) >= 2400:
                fine.append((xc(a, y)[0], i, round(st, 2)))
    fine.sort(reverse=True)
    nxt = next((r for r, i, _ in fine + coarse if i != fine[0][1]), 0.0)
    return fine[0], nxt


SOS = signal.butter(4, [300, 3000], 'bandpass', fs=48000, output='sos')
rows, lifts, steps = [], [], []
print('file   wave   start   pitch   r    next | pack over ours, dB:', ' '.join('%6.0f' % c for c in CF[SHOW]))
for path in sorted(glob.glob(os.path.join(A.pack, '*.wav'))):
    x = load(path)
    (r, i, st), nxt = match(x)
    clear = nxt < 0.6 * r and abs(st - round(st)) < 0.15
    name = os.path.basename(path)[:-4]
    line = '%-6s %2d  %06x %+6.2f  %.2f  %.2f' % (name, i, START[i], st, r, nxt)
    if not clear:
        print(line, '| not clear')
        continue
    step = 2 ** (st / 12)
    y = raw(i, step, 12000)
    _, lag = xc(x[:2880], y[:3840])
    y = y[lag:]
    n = min(len(x), len(y), 7200)
    d = 10 * np.log10(bands(x[:n]) / bands(y[:n])) - chain_db(CF)
    d -= d[REF].mean()
    rows.append(d)
    steps.append(step)
    m = min(len(x), len(y), 4800)
    lv = level(signal.sosfiltfilt(SOS, x[:m])) - level(signal.sosfiltfilt(SOS, y[:m]))
    lifts.append(lv - np.median(lv[12:24]))
    print(line, '|', ' '.join('%+6.1f' % v for v in d[SHOW]))
rows, steps = np.array(rows), np.array(steps)
for lo, hi in [(0, 0.6), (0.6, 0.9), (0.9, 2)]:
    s = (steps >= lo) & (steps < hi)
    if s.any():
        print('median, step %.1f-%.1f (%2d)%s|' % (lo, hi, s.sum(), ' ' * 20), ' '.join('%+6.1f' % v for v in np.median(rows[s], 0)[SHOW]))
print('median, all (%d)%s|' % (len(rows), ' ' * 28), ' '.join('%+6.1f' % v for v in np.median(rows, 0)[SHOW]))
print('level over the raw wave, 2.5 ms frames from the onset, median:', ' '.join('%+.1f' % v for v in np.median(lifts, 0)))

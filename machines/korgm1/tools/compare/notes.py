"""Per note, a real M1's single notes against ours: pitch (cents), harmonic levels, brightness
(spectral centroid), the envelope (dB re peak, every 0.25 s) and the stereo image.

  python3 notes.py RUN ROMDIR PROGRAMS RECDIR [--vel V ...]

RUN is build/korgm1/korgm1run; ROMDIR the private ROM folder; PROGRAMS the factory programs
(143 bytes each, from the preload dump); RECDIR holds the recordings named as CASES says. Each
recording is peak-normalised and starts at its onset, so levels compare as shapes; the velocity and
how long the key was held are not known (the key time is read off the recording's release).
"""
import os, subprocess, sys, tempfile, wave
import numpy as np

# file, program, MIDI key played, seconds held (from the recording's release step), MIDI note heard.
# The files are named by the pitch heard: on the programs whose oscillators are at 16' (Angels,
# Digital 5, Harpsicord, WindBells) the key was an octave above the name (at the named key the
# OS picks the zone an octave down, e.g. Digital 5's 256-word DWGS cycle, and every harmonic
# profile is off; an octave up they match).
CASES = [
    ('korg-m1-angels-c4.wav', 43, 72, 1.2, 60),
    ('korg-m1-digital-5-c4.wav', 93, 72, 1.2, 60),
    ('korg-m1-harpsicord-c4.wav', 31, 72, 1.15, 60),
    ('korg-m1-nimbus-c4.wav', 13, 60, 1.2, 60),
    ('korg-m1-tubaflugel-c3.wav', 52, 48, 1.1, 48),
    ('korg-m1-windbells.wav', 65, 72, 1.2, 60),
    ('korg-m1-drop.wav', 89, 60, 1.2, 60),
]


def load(path):
    w = wave.open(path)
    fs = w.getframerate()
    x = np.frombuffer(w.readframes(w.getnframes()), np.int16).astype(float).reshape(-1, w.getnchannels()) / 32768
    if x.shape[1] == 1:
        x = np.repeat(x, 2, 1)
    return x, fs


def onset(x):
    m = np.abs(x).max(1)
    return int(np.argmax(m > 0.02 * m.max()))


def render(run, romdir, programs, prog, key, vel, held, out):
    os_lo = os.path.join(romdir, 'rev19-ic32-880319.bin')
    os_hi = os.path.join(romdir, 'rev19-ic23-880219.bin')
    subprocess.run([run, os_lo, os_hi, '8', '--quiet', '--pcm', romdir, '--programs', programs, '--pc', '2.6,%d' % prog,
                    '--wav', out, '--wav-gain', '-12', '--note', '3.0,%d,%d,%d' % (key, vel, int(held * 1000))],
                   check=True, stdout=subprocess.DEVNULL)
    x, fs = load(out)
    return x[int(2.95 * fs):], fs


def f0_of(m, fs, guess):
    seg = m[int(0.3 * fs):int(0.8 * fs)]
    seg = seg * np.hanning(len(seg))
    n = 1 << 18
    sp = np.abs(np.fft.rfft(seg, n))
    f = np.fft.rfftfreq(n, 1 / fs)
    band = (f > guess * 0.85) & (f < guess * 1.15)
    return f[band][np.argmax(sp[band])], sp, f


def harmonics(sp, f, f0, n=8):
    out = []
    for h in range(1, n + 1):
        band = (f > f0 * h - f0 * 0.3) & (f < f0 * h + f0 * 0.3)
        out.append(sp[band].max() if band.any() else 1e-12)
    out = np.array(out)
    return 20 * np.log10(out / out[0] + 1e-12)


def bands(m, fs, f0, n=16, t0=0.3, t1=0.8):
    """Energy around each harmonic (+-f0/2), dB re the first: unlike a peak, vibrato doesn't move it."""
    seg = m[int(t0 * fs):int(t1 * fs)]
    seg = seg * np.hanning(len(seg))
    sp = np.abs(np.fft.rfft(seg, 1 << 17)) ** 2
    f = np.fft.rfftfreq(1 << 17, 1 / fs)
    e = np.array([sp[(f > f0 * (h - 0.5)) & (f < f0 * (h + 0.5))].sum() for h in range(1, n + 1)])
    return 10 * np.log10(e / e[0] + 1e-15)


def centroid(m, fs, t0=0.05, t1=0.6, fmax=14000):
    seg = m[int(t0 * fs):int(t1 * fs)] * np.hanning(int(t1 * fs) - int(t0 * fs))
    sp = np.abs(np.fft.rfft(seg)) ** 2
    f = np.fft.rfftfreq(len(seg), 1 / fs)
    k = f < fmax
    return (sp[k] * f[k]).sum() / sp[k].sum()


def envelope(m, fs, step=0.25, n=12):
    peak = np.abs(m).max() + 1e-12
    out = []
    for i in range(n):
        s = m[int(i * step * fs):int((i + 1) * step * fs)]
        out.append(20 * np.log10(np.sqrt((s ** 2).mean()) / peak + 1e-9) if len(s) else -120)
    return np.array(out)


def main():
    run, romdir, programs, recdir = sys.argv[1:5]
    vels = [int(v) for v in sys.argv[sys.argv.index('--vel') + 1:]] if '--vel' in sys.argv else [64, 100, 127]
    tmp = tempfile.mkdtemp()
    for name, prog, key, held, heard in CASES:
        path = os.path.join(recdir, name)
        if not os.path.exists(path):
            continue
        r, rfs = load(path)
        r = r[onset(r):]
        rm = r.mean(1)
        guess = 440 * 2 ** ((heard - 69) / 12)
        rf0, rsp, rf = f0_of(rm, rfs, guess)
        print('\n%s  (program %02d, key %d, held %.2f s)' % (name, prog, key, held))
        print('  real   f0 %7.2f Hz  centroid %5.0f Hz  L/R corr %.2f' % (rf0, centroid(rm, rfs), np.corrcoef(r[:, 0], r[:, 1])[0, 1]))
        print('         harmonics dB  ' + ' '.join('%5.1f' % h for h in harmonics(rsp, rf, rf0)))
        print('         envelope dB   ' + ' '.join('%5.0f' % e for e in envelope(rm, rfs)))
        rb = bands(rm, rfs, rf0)
        for vel in vels:
            o, ofs = render(run, romdir, programs, prog, key, vel, held, os.path.join(tmp, 'o.wav'))
            o = o[onset(o):]
            om = o.mean(1)
            of0, osp, of = f0_of(om, ofs, guess)
            cents = 1200 * np.log2(of0 / rf0)
            print('  ours v%-3d f0 %7.2f Hz (%+5.1f c) centroid %5.0f Hz  L/R corr %.2f' % (vel, of0, cents, centroid(om, ofs), np.corrcoef(o[:, 0], o[:, 1])[0, 1]))
            print('         harmonics dB  ' + ' '.join('%5.1f' % h for h in harmonics(osp, of, of0)))
            print('         envelope dB   ' + ' '.join('%5.0f' % e for e in envelope(om, ofs)))
            d = bands(om, ofs, of0) - rb
            print('         harmonics 2-16, band energy against the real one: rms %.1f dB' % np.sqrt((d[1:] ** 2).mean()))


if __name__ == '__main__':
    main()

"""Ours against KORG Collection M1 (KORG's software M1, rendered by tools/kchost from one live
instance in Program mode). Two comparisons:

  python3 kc.py vdf KCDIR OURDIR [STEPS ...]
      Dry notes (KORG's IFX switch off; ours `korgm1run --dry`): the energy around harmonics
      2-24 re the first, 0.15-0.7 s after the onset, per note; the rms difference and the mean
      tilt (ours - KORG), and the difference by the harmonic's frequency. KCDIR holds
      v*_pNN_kKK.wav, OURDIR o_xS_pNN_kKK.wav (S: the VDF steps per sample rendered).
  python3 kc.py lfo KCLFO OURLFO PROG ...
      Wet held notes (C4): how far each harmonic is smeared (the energy-weighted deviation from
      the line, Hz, over 4 s), which grows with an effect's modulation depth. KCLFO holds
      *_lfo_pNN.wav (note at 0.5 s), OURLFO oNN_sSCALE.wav (note at 3.0 s).

KORG's M1 is a reference, not the hardware: its VDF uses its own cutoff law, not the chips'
tables (improvements.md, "Reference units").
"""
import glob, re, sys
import numpy as np
import soundfile as sf


def load(path):
    x, fs = sf.read(path)
    m = x[:, :2].mean(1) if x.ndim > 1 else x
    return m[np.argmax(np.abs(m) > 0.02 * np.abs(m).max()):], fs


def profile(m, fs, f0g, nh=24, t0=0.15, t1=0.7):
    seg = m[int(t0 * fs):int(t1 * fs)]
    if len(seg) < int(0.3 * fs):
        return None, None
    sp = np.abs(np.fft.rfft(seg * np.hanning(len(seg)), 1 << 18)) ** 2
    f = np.fft.rfftfreq(1 << 18, 1 / fs)
    band = (f > f0g * 0.8) & (f < f0g * 1.25)
    f0 = f[band][np.argmax(sp[band])]
    e = np.array([sp[(f > f0 * (h - 0.5)) & (f < f0 * (h + 0.5))].sum() for h in range(1, nh + 1)]) + 1e-30
    return f0, 10 * np.log10(e / e[0])


def vdf(kcdir, ourdir, steps):
    kf = {}
    for f in glob.glob(f'{kcdir}/v*_p*_k*.wav'):
        m = re.search(r'_p(\d+)_k(\d+)\.wav', f)
        kf[(int(m[1]), int(m[2]))] = f
    bins = [(100, 400), (400, 800), (800, 1600), (1600, 3200), (3200, 6400), (6400, 9000)]
    for n in steps:
        errs, tilts, byf = [], [], {b: [] for b in bins}
        for (p, k), path in sorted(kf.items()):
            km, kfs = load(path)
            f0g = 440 * 2 ** ((k - 69) / 12)
            kf0, kp = profile(km, kfs, f0g)
            if kp is None:
                continue
            om, ofs = load(f'{ourdir}/o_x{n}_p{p:02d}_k{k}.wav')
            of0, op = profile(om, ofs, f0g)
            if op is None or abs(1200 * np.log2(of0 / kf0)) > 60:
                continue   # another sound (a drum kit, a program KORG orders differently)
            valid = [h for h in range(1, int(min(24, 9000 / kf0))) if kp[h] > -55]
            if len(valid) < 3:
                continue
            d = op[valid] - kp[valid]
            errs.append(np.sqrt((d ** 2).mean()))
            tilts.append(d.mean())
            if kp[1:].min() < -20:
                for h in valid:
                    for b in bins:
                        if b[0] <= (h + 1) * kf0 < b[1]:
                            byf[b].append(op[h] - kp[h])
        print(f'{n} step(s): {len(errs)} notes, rms difference median {np.median(errs):.1f} dB, tilt {np.median(tilts):+.1f} dB; by frequency: ' +
              '  '.join(f'{b[0]}-{b[1]} {np.median(byf[b]):+.1f}' for b in bins if byf[b]))


def spread(path, t0, f0g, dur=4.0):
    x, fs = sf.read(path)
    seg = x[int(t0 * fs):int((t0 + dur) * fs), 0]
    sp = np.abs(np.fft.rfft(seg * np.hanning(len(seg)), 1 << 20)) ** 2
    f = np.fft.rfftfreq(1 << 20, 1 / fs)
    band = (f > f0g * 0.9) & (f < f0g * 1.1)
    f0 = f[band][np.argmax(sp[band])]
    out = []
    for h in (2, 4, 8, 12, 16):
        w = (f > h * f0 - f0 * 0.4) & (f < h * f0 + f0 * 0.4)
        out.append(np.sqrt((sp[w] * (f[w] - h * f0) ** 2).sum() / sp[w].sum()))
    return np.array(out)


def lfo(kclfo, ourlfo, progs):
    for p in progs:
        ko = spread(glob.glob(f'{kclfo}/*_lfo_p{p:02d}.wav')[0], 1.0, 261.6)
        row = f'{p:2d} KORG ' + ' '.join(f'{v:5.1f}' for v in ko)
        for f in sorted(glob.glob(f'{ourlfo}/o{p:02d}_s*.wav')):
            oo = spread(f, 3.5, 261.6)
            row += f' | {f.split("_s")[-1][:-4]}: ' + ' '.join(f'{v:5.1f}' for v in oo)
        print(row)


if __name__ == '__main__':
    if sys.argv[1] == 'vdf':
        vdf(sys.argv[2], sys.argv[3], [int(s) for s in sys.argv[4:]] or [2])
    else:
        lfo(sys.argv[2], sys.argv[3], [int(p) for p in sys.argv[4:]])

#!/usr/bin/env python3
"""Per-hit comparison of TR-707 one-shots: ours (tools/hits) against a real unit's recordings.

For each sound: onset-aligned, each normalised to its own peak (the recordings' gain is unknown),
then the RMS envelope's fall times (to -10, -20, -30 dB), the length above -40 dB, the spectral
centroid of the first 50 ms, and the 1/3-octave band levels of the first 100 ms (relative to the
loudest band), ours minus real.

  hits.py OURS_DIR|ref:SET REF_SET [--bands]
REF_SET: samplivor | samplivor-accent | bolt | chalk | hyperreal | aminet (private/tr707/reference)
"""
import argparse, glob, os, sys
import numpy as np
import soundfile as sf
from scipy.signal import resample_poly

HERE = os.path.dirname(os.path.abspath(__file__))
REF = os.path.join(HERE, '..', '..', 'private', 'reference')
SOUNDS = ['bd1', 'bd2', 'sd1', 'sd2', 'lt', 'mt', 'ht', 'rim', 'cow', 'hcp', 'tamb', 'chh', 'ohh', 'crash', 'ride']

# file name patterns per set, in SOUNDS order
SETS = {
    'samplivor': ('samplivor/Roland TR-707 (Samplivor)', ['01_', '02_', '03_', '04_', '05_', '06_', '07_', '08_', '09_', '10_', '11_', '12_', '13_', '14_', '15_']),
    'samplivor-accent': ('samplivor/Roland TR-707 (Samplivor)', ['16_', '17_', '18_', '19_', '20_', '21_', '22_', '23_', '24_', '25_', '26_', '27_', '28_', '29_', '30_']),
    'chalk': ('chalksonics-707-free/Chalk Sonics 707 free one shots', ['707_kick_1', '707_kick_2', '707_snare_1', '707_snare_2', '707_tom_low', '707_tom_mid', '707_tom_high', '707_rim', '707_cowbell', '707_clap', '707_tamb', '707_hihat_closed', '707_hihat_open', '707_crash', '707_ride']),
    'bolt': ('bolt-707clean/BOLT - TR707 clean samples', ['BOLT - 1 kick 1', 'BOLT - 2 kick 2', 'BOLT - 3 snare 1', 'BOLT - 4 snare 2', 'BOLT - 5 tom 1', 'BOLT - 6 tom 2', 'BOLT - 7 tom 3', 'BOLT - 8 rim', 'BOLT - 9 cowbell', 'BOLT - 10 clap', 'BOLT - 11 tamb', 'BOLT - 12 hat closed', 'BOLT - 13 hat open', 'BOLT - 14 crash', 'BOLT - 15 ride']),
    'hyperreal': ('hyperreal-tr707zip/files', ['BassDrum1', 'BassDrum2', 'Snare1', 'Snare2', 'LowTom', 'MedTom', 'HiTom', 'RimShot', 'CowBell', 'HandClap', 'Tamb', 'HhC', 'HhO', 'Crash', 'Ride']),
    'aminet': ('aminet-tek/files', ['707_bd0', '707_bd1', '707_sd0', '707_sd1', '707_lt', '707_mt', '707_ht', '707_rim', '707_cow', '707_hcp', '707_tam', '707_hhc', '707_hho', '707_crs', '707_rid']),
}

def find_ref(set_name, i):
    if set_name in SETS:
        d, prefixes = SETS[set_name]
        m = sorted(glob.glob(os.path.join(REF, d, glob.escape(prefixes[i]) + '*.wav')), key=len)
        return m[0] if m else None
    return None

def load(path, rate=48000):
    x, sr = sf.read(path, always_2d=True)
    x = x.mean(axis=1)
    if sr != rate:
        from math import gcd
        g = gcd(int(sr), rate)
        x = resample_poly(x, rate // g, int(sr) // g)
    return x, rate

def onset(x):
    a = np.abs(x)
    thr = 0.05 * a.max()
    return int(np.argmax(a > thr))

def envelope(x, sr, win=0.002):
    n = max(1, int(win * sr))
    m = len(x) // n
    e = np.sqrt(np.mean(x[:m * n].reshape(m, n) ** 2, axis=1) + 1e-30)
    return 20 * np.log10(e / e.max()), n / sr

def fall_times(env, dt):
    peak = int(np.argmax(env))
    out = []
    for db in (-10, -20, -30, -40):
        below = np.where(env[peak:] < db)[0]
        out.append((below[0] + peak) * dt * 1000 if len(below) else float('nan'))
    return out

def centroid(x, sr, dur=0.05):
    y = x[:int(dur * sr)] * np.hanning(int(dur * sr))
    s = np.abs(np.fft.rfft(y, 1 << 14))
    f = np.fft.rfftfreq(1 << 14, 1 / sr)
    return float((s * f).sum() / (s.sum() + 1e-30))

def bands(x, sr, dur=0.1):
    y = x[:int(dur * sr)]
    y = np.pad(y, (0, max(0, int(dur * sr) - len(y))))
    s = np.abs(np.fft.rfft(y * np.hanning(len(y)), 1 << 15)) ** 2
    f = np.fft.rfftfreq(1 << 15, 1 / sr)
    centres = 1000 * 2 ** (np.arange(-16, 14) / 3)
    lv = []
    for c in centres:
        sel = (f >= c / 2 ** (1 / 6)) & (f < c * 2 ** (1 / 6))
        lv.append(10 * np.log10(s[sel].sum() + 1e-30))
    lv = np.array(lv)
    return centres, lv - lv.max()

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('ours')
    ap.add_argument('ref', choices=sorted(SETS))
    ap.add_argument('--bands', action='store_true')
    a = ap.parse_args()
    print(f"{'sound':6} {'T-10 ms':>15} {'T-20 ms':>15} {'T-30 ms':>15} {'T-40 ms':>15} {'centroid Hz':>17}")
    for i, name in enumerate(SOUNDS):
        rp = find_ref(a.ref, i)
        op = find_ref(a.ours[4:], i) if a.ours.startswith('ref:') else os.path.join(a.ours, name + '.wav')
        if not rp or not op or not os.path.exists(op):
            continue
        r, sr = load(rp)
        o, _ = load(op)
        r = r[onset(r):]
        o = o[onset(o):]
        er, dt = envelope(r, sr)
        eo, _ = envelope(o, sr)
        fr = fall_times(er, dt)
        fo = fall_times(eo, dt)
        cr, co = centroid(r, sr), centroid(o, sr)
        cells = ' '.join(f"{x:6.0f}/{y:<6.0f}  " for x, y in zip(fo, fr))
        print(f"{name:6} {cells} {co:7.0f}/{cr:<7.0f}")
        if a.bands:
            c, br = bands(r, sr)
            _, bo = bands(o, sr)
            sel = (c >= 40) & (c <= 16000)
            print('       bands ours-real dB: ' + ' '.join(f"{int(cc) if cc < 1000 else str(round(cc/1000,1))+'k'}:{d:+.0f}" for cc, d in zip(c[sel], (bo - br)[sel])))
    print('(ours/real)')

main()

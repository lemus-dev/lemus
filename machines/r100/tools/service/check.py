"""The service manual's checks (sm300: p5 CPU board, its TP1-TP9 / TP100 / TP101-110 timing diagram
and U23's outputs; p7 SY-100, the metronome; p15 troubleshooting: "observe waveform at J10")
where the model has them, run on the firmware (r100seq) and the analog model (r100circuitrun).
Like machines/hr16/tools/service/check.py.

    python tools/service/check.py BUILD_DIR      (BUILD_DIR holds r100seq and r100circuitrun)
"""
import json
import os
import re
import subprocess
import sys
import tempfile

import numpy as np
from scipy.io import wavfile

FULL_SCALE = 4.8  # Machine::kVoltsFullScale: volts per 1.0 in the WAVs
results = []


def check(ok, what):
    results.append(bool(ok))
    print(f"  [{'ok' if ok else 'FAIL'}] {what}")


def seq(build, lines, *opts, ind=False):
    with tempfile.TemporaryDirectory() as d:
        script = os.path.join(d, 's.txt')
        with open(script, 'w') as f:
            f.write('\n'.join(lines) + '\n')
        out, indp = os.path.join(d, 'o.wav'), os.path.join(d, 'i.wav')
        args = [os.path.join(build, 'r100seq'), '--factory', '--native', *opts]
        if ind:
            args += ['--ind', indp]
        r = subprocess.run(args + [script, out], capture_output=True, text=True, check=True)
        audio = wavfile.read(out)
        inds = wavfile.read(indp) if ind else None
        return r.stdout, audio, inds


def latch_log(text):
    ev = [(float(m.group(1)), int(m.group(2), 16)) for m in re.finditer(r'^\s*([\d.]+) latch 4300 = ([0-9A-Fa-f]{2})', text, re.M)]
    return ev


def rises(ev, bit):
    out, prev = [], 0
    for t, v in ev:
        b = (v >> bit) & 1
        if b and not prev:
            out.append(t)
        prev = b
    return np.array(out)


def toggles(ev, bit, t0=0.0, t1=1e9):
    out, prev = [], None
    for t, v in ev:
        b = (v >> bit) & 1
        if prev is not None and b != prev and t0 <= t <= t1:
            out.append(t)
        prev = b
    return np.array(out)


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    build = sys.argv[1]
    p = json.loads(subprocess.run([os.path.join(build, 'r100circuitrun')], capture_output=True, text=True, check=True).stdout)

    print('TP100: the I-V converter U45 (p5; DAC312 U40, R52 3.9K, R46 220; codes as the ROM\'s samples, inverted)')
    tp = dict((c, v) for c, v in p['tp100'])
    check(abs(tp[0] - 7.8) < 1e-9, f"code 0 (silence) sits at mid-scale: {tp[0]:.4f} V")
    check(abs(tp[2047] - 15.6 / 4096) < 1e-6, f"code +2047 at the bottom: {tp[2047] * 1e3:.2f} mV (one LSB, {15.6 / 4096 * 1e3:.3f} mV)")
    check(abs((tp[-1024] - tp[0]) - 3.9) < 1e-9, f"half scale up: {tp[-1024]:.3f} V (I x 3.9K)")
    check(12.2 < tp[-1184] < 12.4 and tp[-2048] < tp[-1184], f"clips at U45's swing: {tp[-1184]:.3f} V at code -1184, {tp[-2048]:.3f} V at -2048 (13 V - I x 220)")

    print('TP5-TP9: the hold capacitors\' order (CH: R, 1-8, L, 3.2 us slots in a 32 us frame)')
    steps = {s['name']: s for s in p['steps']}
    dt = p['rate'] ** -1
    for name, key, slot in (('R', 'R', 0), ('IND1', 'IND1', 1), ('L', 'L', 9)):
        y = np.array(steps[name][key])
        first = int(np.argmax(np.abs(y) > 1e-9))
        want = 4 + int(slot * p['slot'] / dt + 1e-9)  # frame 1's step holding the slot's instant
        check(first == want, f"{name} (slot {slot}, {slot * p['slot'] * 1e6:.1f} us) first moves in frame 1 step {first - 4} (want {want - 4})")

    print('TP101-110 / J10: "in case of BD1 ON" (p5), "observe waveform at J10" (p15)')
    _, (sr, lr), (_, ind) = seq(build, ['1.0 pad BD 1.0', '2.0 end'], ind=True)
    peaks = np.abs(ind).max(axis=0)
    c = int(np.argmax(peaks))
    others = np.delete(peaks, c)
    check(peaks[c] > 0.01 and others.max() < 1e-6, f"BD on INDIVIDUAL {c + 1} only: {peaks[c] * FULL_SCALE:.3f} V peak, others {others.max() * FULL_SCALE:.1e} V")
    s = ind[:, c].astype(float)
    i0 = int(np.argmax(np.abs(s) > 0.05 * peaks[c]))
    body = s[i0 + int(0.01 * sr):i0 + int(0.1 * sr)]
    spec = np.abs(np.fft.rfft(body * np.hanning(len(body)), 1 << 18))
    f0 = np.argmax(spec) * sr / (1 << 18)
    early, late = np.abs(s[i0:i0 + int(0.03 * sr)]).max(), np.abs(s[i0 + int(0.12 * sr):i0 + int(0.2 * sr)]).max()
    check(20 < f0 < 200 and late < 0.5 * early, f"a decaying sine: {f0:.0f} Hz, {early * FULL_SCALE:.3f} V early, {late * FULL_SCALE:.3f} V at 120-200 ms")
    check(np.abs(lr).max() > 0.01, f"and on L/R: {np.abs(lr[:, 0]).max() * FULL_SCALE:.3f} / {np.abs(lr[:, 1]).max() * FULL_SCALE:.3f} V peak")

    print('Levels (PA-100, p9; no level is printed: the circuit\'s own)')
    st = steps['IND1']
    y = np.array(st['IND1'])
    settle = y[int(1e-3 / dt)]
    check(abs(settle / st['volts'] - 1) < 0.01, f"INDIVIDUAL jack = the held voltage in band (1 ms after a step: {settle / st['volts']:.4f})")
    for key in ('mix_v100_m50', 'mix_v50_m0', 'mix_v25_m100_plugged'):
        sec = p['sections'][key]
        A, B, C = (np.array(sec[k]) for k in ('A', 'B', 'C'))
        h = C @ np.linalg.solve(2j * np.pi * 1e3 * np.eye(sec['n']) - A, B)
        jack = abs(h[0, 1]) / 2
        xt = 20 * np.log10(abs(h[1, 1]) / abs(h[0, 1]))
        print(f"  [info] STEREO VOLUME {sec['volume']:.2f}, METRONOME VOLUME {sec['metro']:.2f}{', METRONOME plugged' if sec['plugged'] else ''}: "
              f"L jack / held at 1 kHz {jack:.3f} ({20 * np.log10(jack):+.1f} dB), L into R {xt:.1f} dB")
    ys, ym = np.array(steps['L']['L']), np.array(steps['L mono']['L'])
    yr = np.array(steps['L']['R'])
    check(np.max(np.abs(ym - 0.5 * (ys + yr))) < 1e-6, "no plug in R: L/MONO = (L + R) / 2 (R34 + R39 through R's normally closed contact)")
    print("  [info] PHONES = 2 x the L/R jacks unloaded (R46/R54 220 from the 47K nodes; the jacks are 10K/10K below them)")

    print('U23 (4300h) outputs (p5) against the firmware: REAL TIME REC at 120 BPM, 4/4')
    text, _, _ = seq(build, ['1.0 press 2U', '2.0 press START', '8.2 press STOP', '9.0 end'], '--latch')
    ev = latch_log(text)
    b5, b4, b7 = rises(ev, 5), rises(ev, 4), rises(ev, 7)
    run = (b5 > 2.0) & (b5 < 8.2)
    beat = np.diff(b5[run])
    check(len(beat) > 8 and np.all(np.abs(beat - 0.5) < 0.004), f"bit 5 (MET.2, J7-2: the beat) every beat: {np.median(beat) * 1e3:.1f} ms, {len(b5[run])} beats")
    bar = b4[(b4 > 2.0) & (b4 < 8.2)]
    with5 = all(np.min(np.abs(b5 - t)) < 0.002 for t in bar)
    check(len(bar) >= 2 and with5 and np.all(np.abs(np.diff(bar) - 4 * np.median(beat)) < 0.003),
          f"bit 4 (MET.1, J7-1: the accent) with bit 5 on each bar's first beat: {len(bar)} bars, {np.median(np.diff(bar)) * 1e3:.0f} ms apart")
    led = b7[(b7 > 1.99) & (b7 < 8.2)]
    lead = np.array([np.min(bar[bar >= t] - t) if np.any(bar >= t) else 1.0 for t in led])
    check(len(led) == len(bar) and np.all(lead < 0.005),
          f"bit 7 (U32 to J6-14 TEMPO: the TEMPO LED) at each bar start: {len(led)} pulses, {np.median(lead) * 1e3:.1f} ms before MET.1")
    s3 = [(t, (v >> 3) & 1) for t, v in ev]
    on = [t for t, b in s3 if b]
    check(on and 2.0 <= on[0] < 2.2 and all(b == 1 for t, b in s3 if 2.2 < t < 8.2),
          f"bit 3 (S.OUT, J8-4 to the SY-100's START OUT) high while running, from {on[0] if on else float('nan'):.3f} s")
    tg = [toggles(ev, b, 3.0, 8.0) for b in (0, 1, 2)]
    period = np.median(np.diff(tg[0])) if len(tg[0]) > 2 else float('nan')
    same = len(tg[0]) == len(tg[1]) == len(tg[2]) and np.allclose(tg[0], tg[1]) and np.allclose(tg[0], tg[2])
    check(same and abs(period - 0.5 / 48) < 0.0005,
          f"bits 0-2 (Q1 to TR.OUT/TAPE, D.OUT/DIN clock, C36 to CL.OUT/CLOCK) toggle together at 24 per beat: {period * 1e3:.2f} ms")
    idle = toggles(ev, 1, 0.1, 0.95)
    idle0 = toggles(ev, 0, 0.1, 0.95)
    check(len(idle) > 10 and len(idle0) == 0, f"stopped: bit 1 (DIN clock) alone toggles, {np.median(np.diff(idle)) * 1e3:.1f} ms")

    print('Metronome (SY-100 p7: U5 HC123 one-shots, U6 HC00 oscillators)')
    m = p['metronome']
    check(abs(m['pulse'] - 4.5e-3) < 1e-9, f"one-shot 0.45 x R35 100K x C9 0.1 uF = {m['pulse'] * 1e3:.2f} ms (TI CD74HC123 data sheet)")
    for b in p['bursts']:
        lines = [e for e in b['edges']]
        if not lines:
            continue
        t = np.array([e[0] for e in lines])
        dur = t.max() - t.min()
        check(abs(dur - m['pulse']) < 0.1e-3, f"lines {b['lines']}: the burst lasts {dur * 1e3:.2f} ms")
        met = np.array(b['METRO'])
        print(f"  [info] lines {b['lines']} ({b['mix']}): METRONOME jack {np.abs(met).max():.3f} V peak, L {np.abs(np.array(b['L'])).max():.3f} V peak")
    print(f"  [info] oscillators: MET.1 (accent) {0.5 / m['steady'][0]:.0f} Hz with C10 82 nF, MET.2 (beat) {0.5 / m['steady'][1]:.0f} Hz with C11 0.1 uF "
          f"(R30/R31 560, R29/R32 220; the first half cycle {m['first'][0] * 1e6:.1f} / {m['first'][1] * 1e6:.1f} us through the input clamp)")

    n_ok = sum(results)
    print(f"{n_ok}/{len(results)} checks; {'PASS' if n_ok == len(results) else 'FAIL'}")
    return 0 if n_ok == len(results) else 1


if __name__ == '__main__':
    sys.exit(main())

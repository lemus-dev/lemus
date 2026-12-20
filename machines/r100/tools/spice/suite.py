"""The analog model (core/analog.cpp, core/metronome.cpp) against ngspice, from the netlists the
model itself is built from (r100circuitrun prints them with its state spaces and frame()-driven
responses). Op-amps are ideal (a VCVS of gain 1e8); the model takes them so too.

  1. AC, every section and every input to every output, 10 Hz to 100 kHz: the model's continuous
     state space C (jwI - A)^-1 B + D against SPICE's .ac. Fails over 0.01 dB or 0.1 degree
     (where the response is within 80 dB of its peak).
  2. Code steps through frame() (the IND 1 jack; L and R at the jacks, with C48/C42, 47K and the
     10K/10K divider added to the deck; the METRONOME jack): each 125 kHz sample against SPICE's
     .tran at that instant, the held voltage stepping at its slot's instant in the frame. Fails
     over 0.1 % of the response's peak.
  3. Metronome bursts through frame(): the gate edges the model's logic gives, each gate on its
     own branch (C12 + R40, C13 + R41: the model merges the equal branches) through its own copy of
     the anti-alias low-pass. Fails over 0.2 % of the peak.
  4. The metronome's oscillators: the two-gate RC astables in SPICE (gates as steep behavioural
     sources switching at 2.5 V, gate B taken as switching with gate A, as the model does; the
     input clamp as diodes) against the model's first and steady half periods. Fails over 2 % (the
     model's clamp is a fixed 0.6 V).

    python tools/spice/suite.py BUILD_DIR      (BUILD_DIR holds r100circuitrun)
"""
import json
import os
import subprocess
import sys
import tempfile

import numpy as np

GAIN = 1e8


def run_spice(text, outfile_names):
    with tempfile.TemporaryDirectory() as d:
        cir = os.path.join(d, 'deck.cir')
        paths = {k: os.path.join(d, k + '.txt') for k in outfile_names}
        text = text.format(**paths)
        with open(cir, 'w') as f:
            f.write(text)
        r = subprocess.run(['ngspice', '-b', cir], capture_output=True, text=True)
        if r.returncode != 0:
            raise RuntimeError(r.stdout[-2000:] + r.stderr[-2000:])
        return {k: np.loadtxt(p) for k, p in paths.items()}


def node(sec, i):
    return '0' if i == 0 else 'n_' + sec['nodes'][i]


def parts(sec, sources):
    """The section's parts as SPICE lines; sources maps an input index to its source text."""
    lines = []
    for p in sec['parts']:
        a, b, c = node(sec, p['a']), node(sec, p['b']), node(sec, p['c'])
        if p['kind'] == 'R':
            lines.append(f"R{p['name']} {a} {b} {p['value']!r}")
        elif p['kind'] == 'C':
            lines.append(f"C{p['name']} {a} {b} {p['value']!r} ic=0")
        elif p['kind'] == 'V':
            lines.append(f"V{p['name']} {a} 0 {sources.get(int(p['value']), '0')}")
        else:
            lines.append(f"E{p['name']} {c} 0 {a} {b} {GAIN}")
    return lines


def model_h(sec, f):
    A, B, C, D = (np.array(sec[k], dtype=float).reshape(r, c) for k, r, c in
                  (('A', sec['n'], sec['n']), ('B', sec['n'], sec['m']), ('C', sec['p'], sec['n']), ('D', sec['p'], sec['m'])))
    H = np.empty((len(f), sec['p'], sec['m']), complex)
    I = np.eye(sec['n'])
    for k, fk in enumerate(f):
        H[k] = C @ np.linalg.solve(2j * np.pi * fk * I - A, B) + D
    return H


def ac_check(name, sec):
    ok = True
    inputs = [p for p in sec['parts'] if p['kind'] == 'V']
    f = None
    for j, inp in enumerate(inputs):
        lines = parts(sec, {j: 'AC 1'})
        outs = ' '.join(f"v({node(sec, o['node'])})" for o in sec['outputs'])
        text = '* r100 ' + name + '\n' + '\n'.join(lines) + f"""
.control
ac dec 40 10 100k
wrdata {{out}} {outs}
.endc
.end
"""
        res = run_spice(text, ['out'])['out']
        f = res[:, 0]
        H = model_h(sec, f)
        for o, out in enumerate(sec['outputs']):
            s = res[:, 1 + 3 * o] + 1j * res[:, 2 + 3 * o]
            h = H[:, o, j]
            peak = np.max(np.abs(s))
            if peak < 1e-12:
                continue
            sig = np.abs(s) > peak * 1e-4
            db = np.abs(20 * np.log10(np.abs(h[sig]) / np.abs(s[sig])))
            ph = np.abs(np.angle(h[sig] / s[sig], deg=True))
            bad = db.max() > 0.01 or ph.max() > 0.1
            ok &= not bad
            row = ' '.join(f"{20 * np.log10(abs(h[np.argmin(abs(f - fr))]) + 1e-30):7.2f}" for fr in (100, 1e3, 5e3, 10e3, 15e3, 20e3))
            print(f"  [{'FAIL' if bad else 'ok'}] {name:22s} {inp['name']:8s} -> {out['name']:6s} "
                  f"max err {db.max():.4f} dB {ph.max():.3f} deg; dB at 100/1k/5k/10k/15k/20k: {row}")
    return ok


def output_network(side):
    """C48 (L) / C42 (R) 10 uF, R47/R55 47K, R33/R56 10K, R35/R40 10K: the jack."""
    f = f"n_f{side}"
    return [f"C48{side} {f} o{side} 10u ic=0", f"R47{side} o{side} 0 47k", f"R33{side} o{side} j{side} 10k", f"R35{side} j{side} 0 10k"]


def compare(name, t, model, sim, tol):
    peak = max(np.max(np.abs(sim)), 1e-9)
    err = np.max(np.abs(model - sim))
    bad = err > tol * peak
    print(f"  [{'FAIL' if bad else 'ok'}] {name:34s} peak {peak:8.4f} V, max err {err:.2e} V ({100 * err / peak:.4f} %)")
    return not bad


def step_check(p, st):
    sec = p['sections'][st['mix']] if st['slot'] != 1 else p['sections']['individual']
    t0, v, dt = st['t0'], st['volts'], st['dt']
    n = len(st['L'])
    tmax = n * dt
    pwl = f"PWL(0 0 {t0!r} 0 {t0 + 1e-9!r} {v!r})"
    times = (np.arange(n) + 1) * dt
    if st['slot'] == 1:  # IND 1
        lines = parts(sec, {0: pwl})
        probes = {'IND1': f"v({node(sec, sec['outputs'][0]['node'])})"}
    else:
        idx = 0 if st['slot'] == 0 else 1  # inputs: R, L, gates
        lines = parts(sec, {idx: pwl}) + output_network('l') + output_network('r')
        probes = {'L': 'v(jl)', 'R': 'v(jr)', 'METRO': f"v({node(sec, sec['outputs'][2]['node'])})"}
    text = f"* r100 step {st['name']}\n" + '\n'.join(lines) + f"""
.options reltol=1e-6 abstol=1e-12 vntol=1e-9
.control
tran 10n {tmax!r} 0 20n uic
linearize
wrdata {{out}} {' '.join(probes.values())}
.endc
.end
"""
    res = run_spice(text, ['out'])['out']
    sims = {key: np.interp(times, res[:, 2 * k], res[:, 2 * k + 1]) for k, key in enumerate(probes)}
    if not st.get('right', True):
        # no plug in OUTPUT R: its normally closed contact ties the tips through R34 + R39
        sims['L'] = sims['R'] = 0.5 * (sims['L'] + sims['R'])
    ok = True
    for key, sim in sims.items():
        ok &= compare(f"step {st['name']}: {key}", times, np.array(st[key]), sim, 1e-3)
    return ok


def antialias(name, inp, out, hz):
    """A 4-pole Butterworth as two unity-gain Sallen-Keys (equal R, C2 = 1 nF)."""
    w = 2 * np.pi * hz
    lines = []
    prev = inp
    for k, q in enumerate((1 / (2 * np.cos(np.pi / 8)), 1 / (2 * np.cos(3 * np.pi / 8)))):
        c2 = 1e-9
        c1 = float(4 * q * q * c2)
        r = float(1 / (w * np.sqrt(c1 * c2)))
        o = out if k == 1 else f"{name}_m"
        lines += [f"R{name}{k}a {prev} {name}{k}a {r!r}", f"R{name}{k}b {name}{k}a {name}{k}b {r!r}",
                  f"C{name}{k}a {name}{k}a {o} {c1!r} ic=0", f"C{name}{k}b {name}{k}b 0 {c2!r} ic=0",
                  f"E{name}{k} {o} 0 {name}{k}b {o} {GAIN}"]
        prev = o
    return lines


def burst_check(p, b):
    sec = p['sections'][b['mix']]
    dt = b['dt']
    n = len(b['L'])
    times = (np.arange(n) + 1) * dt
    # the deck without the merged branch: each gate on its own C12/C13 + R40/R41
    keep = [q for q in sec['parts'] if q['name'] not in ('Vgates', 'C12C13', 'R40R41')]
    s2 = dict(sec, parts=keep)
    lines = parts(s2, {})
    for line in (0, 1):
        pts = ['0 0']
        level = 0.0
        for t, ln, lv in b['edges']:
            if ln != line:
                continue
            pts.append(f"{t!r} {level!r}")
            pts.append(f"{t + 1e-9!r} {lv!r}")
            level = lv
        lines.append(f"Vg{line} g{line} 0 PWL({' '.join(pts)})")
        lines += antialias(f"aa{line}", f"g{line}", f"ga{line}", p['antialias'])
        cap, res_ = ('M12', 'M40') if line == 0 else ('M13', 'M41')  # SY-100 C12 + R40, C13 + R41
        lines += [f"C{cap} ga{line} m{line} 3.9n ic=0", f"R{res_} m{line} n_s 10k"]
    lines += output_network('l') + output_network('r')
    probes = {'L': 'v(jl)', 'R': 'v(jr)', 'METRO': f"v({node(sec, sec['outputs'][2]['node'])})"}
    text = f"* r100 burst\n" + '\n'.join(lines) + f"""
.options reltol=1e-6 abstol=1e-12 vntol=1e-9
.control
tran 10n {n * dt!r} 0 20n uic
linearize
wrdata {{out}} {' '.join(probes.values())}
.endc
.end
"""
    res = run_spice(text, ['out'])['out']
    ok = True
    for k, key in enumerate(probes):
        sim = np.interp(times, res[:, 2 * k], res[:, 2 * k + 1])
        ok &= compare(f"burst {b['mix']} lines {b['lines']}: {key}", times, np.array(b[key]), sim, 2e-3)
    return ok


def oscillator_check(p):
    m = p['metronome']
    ok = True
    for line in (0, 1):
        r30, r29, c = m['r30'][line], m['r29'][line], m['c'][line]
        text = f"""* r100 metronome oscillator {line + 1}
Vcc vcc 0 5
Ven en 0 PWL(0 0 10u 0 10.001u 5)
Bp pp 0 V = 5 * (1 - (0.5 + 0.5 * tanh((v(en) - 2.5) * 400)) * (0.5 + 0.5 * tanh((v(t) - 2.5) * 400)))
Rp pp p 0.1
Cp p 0 100p
Bq qq 0 V = 5 * (0.5 + 0.5 * tanh((v(en) - 2.5) * 400)) * (0.5 + 0.5 * tanh((v(t) - 2.5) * 400))
Rq qq q 0.1
Cq q 0 100p
R30 p t {r30!r}
R29 t mm {r29!r}
C10 mm q {c!r} ic=5
Dhi t vcc dclamp
Dlo 0 t dclamp
.model dclamp d(is=5e-13 n=1)
.options reltol=1e-6
.control
tran 5n 600u 0 5n uic
linearize
wrdata {{out}} v(q)
.endc
.end
"""
        res = run_spice(text, ['out'])['out']
        t, v = res[:, 0], res[:, 1]
        hi = v > 2.5
        cross = t[1:][hi[1:] != hi[:-1]]
        cross = cross[cross > 10e-6]
        first = cross[1] - cross[0]
        steady = np.median(np.diff(cross[4:]))
        e1 = abs(first / m['first'][line] - 1)
        e2 = abs(steady / m['steady'][line] - 1)
        bad = e1 > 0.02 or e2 > 0.02
        ok &= not bad
        print(f"  [{'FAIL' if bad else 'ok'}] oscillator {line + 1}: first half {first * 1e6:.2f} us (model {m['first'][line] * 1e6:.2f}), "
              f"steady half {steady * 1e6:.2f} us (model {m['steady'][line] * 1e6:.2f}): {0.5 / steady:.0f} Hz (model {0.5 / m['steady'][line]:.0f})")
    print(f"  [info] one-shots: {m['pulse'] * 1e3:.2f} ms (0.45 Rx Cx, TI CD74HC123 data sheet; not simulated)")
    return ok


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    exe = os.path.join(sys.argv[1], 'r100circuitrun')
    p = json.loads(subprocess.run([exe], capture_output=True, text=True, check=True).stdout)
    ok = True
    print('AC (model state space vs ngspice):')
    for name, sec in p['sections'].items():
        if not sec['ok']:
            print(f"  [FAIL] {name}: the model could not build it")
            ok = False
            continue
        ok &= ac_check(name, sec)
    print('Code steps through frame() (vs ngspice .tran):')
    for st in p['steps']:
        ok &= step_check(p, st)
    print('Metronome bursts through frame() (vs ngspice .tran):')
    for b in p['bursts']:
        ok &= burst_check(p, b)
    print('Metronome oscillators (vs ngspice .tran):')
    ok &= oscillator_check(p)
    print('PASS' if ok else 'FAIL')
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())

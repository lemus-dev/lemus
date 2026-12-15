#!/usr/bin/env python3
"""The manual's checks (LA-2A (3-66), page 2, and the voltages on drawing S-1014-1J), each run on the
model through la2arender / la2acircuitrun. A check passes inside its tolerance; where the manual's
figure and real units disagree (Moore 2025's six units, research.md), the units' spread is the
tolerance and the manual's figure is printed beside it.

    check.py [--build DIR]
"""
import argparse
import math
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
NET = os.path.join(HERE, "../../core/netlists/la2a.cir")


def run(cmd):
    r = subprocess.run(cmd, capture_output=True, text=True)
    return r.stdout + r.stderr


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--build", default=os.path.join(HERE, "../../../../../build/la2a"))
    a = ap.parse_args()
    render = os.path.join(a.build, "la2arender")
    circuitrun = os.path.join(a.build, "la2acircuitrun")
    results = []

    def check(name, value, ok, note=""):
        results.append(ok)
        print(f"{'ok  ' if ok else 'FAIL'}  {name}: {value}{'  (' + note + ')' if note else ''}")

    # 1. The voltages printed on the drawing, at rest (tube tolerance: +-15 %).
    extra = os.path.join(a.build, "la2a-dc-outputs.cir")
    printed = {"bplus": 275, "n205": 205, "v1p1": 115, "v1k3": 1.2, "v1p6": 120, "v1k8": 1.1, "v2p6": 220, "x": 100, "v3k": 0.75}
    with open(extra, "w") as f:
        for n in printed:
            f.write(f".output {n} {n}\n")
    out = run([circuitrun, NET + "," + extra, "--rate", "48000", "--seconds", "0.0001", "--input", "g=0,0.05", "--input", "raw=0,341"])
    rows = [l.split(",") for l in out.splitlines() if "," in l]
    if len(rows) >= 2:
        vals = dict(zip(rows[0], rows[1]))
        for n, v in printed.items():
            m = float(vals.get(n, "nan"))
            check(f"DC {n}", f"{m:.2f} V (drawing {v} V)", abs(m - v) <= 0.15 * v)

    # 2. Gain: "40 DB +-1 DB" (page 2), GAIN full up, no reduction, as the manual's figures are given:
    # in dBm, power into 600 ohms. Out: TB2 into a 600-ohm load. In: the power into the unit's input
    # from a 600-ohm source, the input's impedance found from how much the terminals drop below the
    # source's open-circuit voltage (rsrc1 = T1's primary alone: the terminals' voltage itself).
    def gain_1k(*net):
        o = run([render, "response", "--gain", "1", "--peak", "0", "--dbfs", "-50"] + [x for n in net for x in ("--net", n)])
        m = re.search(r"1000 Hz\s+([-0-9.]+) dB", o)
        return float(m.group(1)) if m else float("nan")
    g_emf = gain_1k("rload2=15k")                    # out (600-ohm load) against the source's EMF
    g_term = gain_1k("rload2=15k", "rsrc1=6470")     # out against the voltage at TB1
    r = 10 ** ((g_emf - g_term) / 20)                # TB1 / EMF = Zin / (Zin + 600)
    zin = 600 * r / (1 - r)
    g = g_term + 10 * math.log10(zin / 600)          # dBm out - dBm in
    check("gain at full GAIN", f"{g:.1f} dB, dBm to dBm (input {zin:.0f} ohm; {g_term:.1f} dB terminal to terminal)",
          abs(g - 40) <= 1, "manual: 40 dB +-1 dB")
    out = run([render, "response", "--gain", "1", "--peak", "0", "--dbfs", "-50"])

    # 3. Response 30 Hz - 15 kHz: the manual says +-0.1 dB; Moore's six units span 0.50-1.34 dB.
    resp = {}
    for line in out.splitlines():
        m = re.match(r"\s+(\d+) Hz\s+[-0-9.]+ dB\s+\(([-+0-9.]+) against", line)
        if m:
            resp[int(m.group(1))] = float(m.group(2))
    band = [v for f, v in resp.items() if 30 <= f <= 15000]
    spread = max(band) - min(band) if band else float("nan")
    check("response 30 Hz-15 kHz", f"{spread:.2f} dB spread", spread <= 1.34, "manual +-0.1 dB; real units 0.50-1.34 dB")

    # 4. Distortion: under 0.35 % at +10 dBm out (no reduction), 1 kHz. +10 dBm is -8 dBFS at the
    # default level; GAIN set so the output is there.
    out = run([render, "sine", "1000", "-7.3", "1", "--gain", "0.2855", "--peak", "0", "--every", "1"])
    m = re.search(r"out\s+([-0-9.]+) dBFS.*THD\s+([0-9.]+) %", out)
    if m:
        lvl, thd = float(m.group(1)), float(m.group(2))
        check("THD at about +10 dBm", f"{thd:.3f} % at {lvl + 18:.1f} dBu out", thd < 0.35, "manual: under 0.35 %")

    # 5. Noise (page 2): 75 dB under +10 dBm out, so -65 dBu at most; full GAIN, no input.
    import numpy as np
    from scipy.io import wavfile
    zin, zout = os.path.join(a.build, "la2a-zeros.wav"), os.path.join(a.build, "la2a-noise.wav")
    wavfile.write(zin, 48000, np.zeros(3 * 48000, np.float32))
    run([render, "wav", zin, zout, "--gain", "1", "--peak", "0"])
    _, yn = wavfile.read(zout)
    vfs = 0.7745966692 * np.sqrt(2) * 10 ** (18 / 20)
    ndbu = 20 * np.log10(np.sqrt(np.mean(yn[48000:].astype(float) ** 2)) * vfs / 0.7745966692)
    check("noise at full GAIN", f"{ndbu:.1f} dBu", ndbu <= -65, "manual: 75 dB under +10 dBm")

    # 6. The release (page 2): "approximately 0.06 seconds for 50% release, 0.5 to 5 seconds for
    # complete release depending upon amount of previous reduction". A 1 kHz tone a second at -15 dBFS,
    # then 30 dB lower; GAIN 0.42 (the burst out at about +10 dBu, where the output stage is linear), PEAK
    # REDUCTION 70; the time the reduction (in dB, 5 ms frames, the crossing interpolated) takes to fall
    # to half, and to a tenth (Moore's six units settled in 0.45-1.67 s). As la2afit measures it.
    import numpy as np
    from scipy.io import wavfile
    rate = 48000
    t = np.arange(int(5 * rate)) / rate
    x = (np.where(t < 1.0, 10 ** (-15 / 20), 10 ** (-45 / 20)) * np.sin(2 * np.pi * 1000 * t)).astype(np.float32)
    tin, tout = os.path.join(a.build, "la2a-release-in.wav"), os.path.join(a.build, "la2a-release-out.wav")
    wavfile.write(tin, rate, x)
    run([render, "wav", tin, tout, "--gain", "0.4158", "--peak", "0.7"])
    _, y = wavfile.read(tout)
    n = 240
    m = len(y) // n
    e = 10 * np.log10(np.mean(y[:m * n].astype(float).reshape(m, n) ** 2, axis=1) + 1e-20) - \
        10 * np.log10(np.mean(x[:m * n].astype(float).reshape(m, n) ** 2, axis=1) + 1e-20)
    gr = e[-40:].mean() - e
    k0 = int(1 / 0.005) + 1
    gr0 = gr[k0 - 4]

    def when(frac):
        # frame k0 is the first after the drop, its centre 2.5 ms in
        line, prev = gr0 * frac, gr0
        for k in range(k0, len(gr)):
            if gr[k] <= line:
                if k == k0:
                    return 0.0025
                return (k - k0 - 1 + (prev - line) / max(prev - gr[k], 1e-9) + 0.5) * 0.005
            prev = gr[k]
        return float("nan")
    half, tenth = when(0.5), when(0.1)
    check("release to half", f"{half * 1000:.0f} ms from {gr0:.1f} dB", 0.03 <= half <= 0.12, "manual: about 60 ms")
    check("release to a tenth", f"{tenth:.2f} s", 0.3 <= tenth <= 5, "manual: 0.5-5 s to complete; Moore's units 0.45-1.67 s")
    bad = results.count(False)
    print(f"{len(results) - bad} of {len(results)} pass")
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()

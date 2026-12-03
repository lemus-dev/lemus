#!/usr/bin/env python3
"""Each voice of the model against the real TR-606 recordings, per hit: the pitch at the start and
after 30 ms, the time to -20 and -40 dB below the hit's peak, and the power-weighted spectral
centroid of the first 20 ms. (Weighted by amplitude, the thousands of high bins at a recording's
noise floor, -60 to -70 dB below the hit, decided it: the toms' 185 Hz against 530 on 2026-11-27
was that, with every band's share of the attack within 1 dB.) The 606's voices have no tone or decay knobs (LEVEL only), so these measures don't depend on
how the recorded units were set; levels between voices and the accent do, and are left out.

    units.py [--model DIR] [--sets alexball_606,ds606_donsolaris,...]

The model's hits are rendered with tools/voicerun (build/tr606/tr606voicerun) into DIR (default
build/tr606/compare), plain and accented at AC LEVEL 0.5. Recordings: private/tr606/reference/real606
(index.json).
"""
import argparse, json, os, subprocess, sys
import numpy as np
import soundfile as sf

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "../../../.."))
REF = os.path.join(REPO, "machines/tr606/private/reference/real606")
VOICES = ["BD", "SD", "LT", "HT", "CY", "OH", "CH"]


def features(x, sr):
    from scipy.signal import butter, sosfilt
    x = np.asarray(x, dtype=float)
    if x.ndim > 1:
        x = x[:, 0]
    x = sosfilt(butter(2, 25, "highpass", fs=sr, output="sos"), x)  # DC and rumble out
    x = x[: max(16, len(x) - int(0.01 * sr))]  # some takes end on the next one's attack
    pk_i = int(np.argmax(np.abs(x)))
    on = int(np.argmax(np.abs(x) > 0.1 * np.abs(x[pk_i])))  # onset: first sample over 10 % of the peak
    seg = x[on:]
    # 10 ms RMS envelope, against its own peak; the floor is the last 30 ms's
    w = max(1, int(0.010 * sr))
    env = np.sqrt(np.convolve(seg * seg, np.ones(w) / w, mode="same"))
    pk = np.max(env)
    floor = np.median(env[-int(0.03 * sr):]) if len(env) > int(0.05 * sr) else 0.0
    def t_below(db):
        level = pk * 10 ** (db / 20)
        if level < floor * 2:
            return float("nan")  # under the recording's floor
        idx = np.where(env > level)[0]
        return idx[-1] / sr if len(idx) else 0.0
    def f0(a, b):
        s = seg[int(a * sr) : int(b * sr)]
        if len(s) < 16:
            return float("nan")
        n = 16 * len(s)
        sp = np.abs(np.fft.rfft(s * np.hanning(len(s)), n))
        f = np.fft.rfftfreq(n, 1 / sr)
        m = (f > 40) & (f < 2000)
        return float(f[m][np.argmax(sp[m])])
    s20 = seg[: int(0.02 * sr)]
    sp = np.abs(np.fft.rfft(s20 * np.hanning(len(s20))))
    f = np.fft.rfftfreq(len(s20), 1 / sr)
    p = sp * sp
    cen = float(np.sum(f * p) / max(np.sum(p), 1e-30))
    return dict(f_start=f0(0.0, 0.015), f_30=f0(0.03, 0.06), t20=t_below(-20), t40=t_below(-40), centroid=cen)


def render(out_dir, voicerun):
    os.makedirs(out_dir, exist_ok=True)
    files = {}
    for v in VOICES:
        for acc in (False, True):
            name = f"{v}{'_ac' if acc else ''}.wav"
            path = os.path.join(out_dir, name)
            spec = v.lower() + ("+ac" if acc else "")
            subprocess.run([voicerun, path, "--hit", f"0.05:{spec}", "--seconds", "2.5"], check=True, capture_output=True)
            files[(v, acc)] = path
    return files


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--model", default=os.path.join(REPO, "../build/tr606/compare"))
    ap.add_argument("--voicerun", default=os.path.join(REPO, "../build/tr606/tr606voicerun"))
    ap.add_argument("--sets", default="alexball_606,ds606_donsolaris,hyperreal_tr606kit,reverb_audiocom,vstplanet_1998")
    a = ap.parse_args()
    files = render(a.model, a.voicerun)
    index = json.load(open(os.path.join(REF, "index.json")))
    recs = [f for st in index["sets"] for f in st["files"]]
    sets = a.sets.split(",")
    keys = ["f_start", "f_30", "t20", "t40", "centroid"]
    print(f"{'voice':6s} {'source':28s} " + " ".join(f"{k:>9s}" for k in keys))
    for v in VOICES:
        for acc in (False, True):
            x, sr = sf.read(files[(v, acc)])
            ft = features(x[int(0.04 * sr) :], sr)
            print(f"{v:6s} {'model' + (' accented' if acc else ''):28s} " + " ".join(f"{ft[k]:9.3f}" if k[0] == 't' else f"{ft[k]:9.0f}" for k in keys))
        for s in sets:
            rows = []
            for r in recs:
                if r.get("voice") != v or not r.get("path", "").startswith(s + "/"):
                    continue
                if "Saturated" in r["path"] or "accent" in str(r.get("accent", "")) and str(r.get("accent")).startswith("accented"):
                    continue  # plain hits at a medium VOLUME only
                x, sr = sf.read(os.path.join(REF, r["path"]))
                rows.append(features(x, sr))
            if not rows:
                continue
            med = {k: float(np.nanmedian([r[k] for r in rows])) for k in keys}
            print(f"{v:6s} {s + f' (n={len(rows)})':28s} " + " ".join(f"{med[k]:9.3f}" if k[0] == 't' else f"{med[k]:9.0f}" for k in keys))
        print()


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""Scan Lemus AB scenes for what a listener would catch, for any machine: each scene's recording
against the version under test ("new", a plugin source, rendered by lemus-render) and, when the
scene has one, the version as it ships ("old", a rendered audio source), frame by frame and band
by band, level-matched as Lemus AB matches them. Scenes laid out as the A/B tests are (the
recording, the shipped version as audio, the version under test) need no options.

  abscan.py SCENE_DIR [SCENE_DIR ...] [--render PATH] [--ref LABEL] [--old LABEL] [--new LABEL] [--new-audio DIR] [--top N]
            [--json FILE]   (every scene's results, per band too, for a report)

--ref, --old and --new pick sources by a part of their label; by default the recording is the first
audio source, old the next audio source, new the first plugin source. LEMUS_RENDER or --render is
a lemus-render build (tools/host/README.md); the plugin under test is the installed one.
--new-audio DIR takes the version under test from DIR/<scene name>.wav instead (scenes whose "ours" is
a lined-up clip, rendered by the machine's own tool): old is then the scene's own clip, the audio
source after the recording, and the scene needs no plugin source.

Per scene it reports:
- the distance from the recording: the long-term spectrum's (RMS over third-octave bands, dB) and frame by
  frame (RMS over the spectrogram's audible cells), old and new, and the bands where new is furthest off;
- regressions: third-octave bands where new is further from the recording than old by > 3 dB,
  averaged over the scene;
- anomalies: time-band cells where new stands > 10 dB over both the recording and old (whistles,
  clicks, noise the others don't have), with when and where.
Bands more than 70 dB under the scene's loudest cell are left out (hiss, the recording's floor).
Run with the lemus venv (numpy, scipy, soundfile)."""
import glob, json, os, subprocess, sys, tempfile
import numpy as np
import soundfile as sf
from scipy import signal

SR = 48000
BANDS = 1000 * 2 ** (np.arange(-15, 14) / 3)  # third-octave centres, 31 Hz .. 20 kHz
N, HOP = 2048, 1024


def load(path, seconds):
    x, sr = sf.read(path, always_2d=True)
    x = x.mean(axis=1)
    if sr != SR:
        x = signal.resample_poly(x, SR, sr)
    n = int(seconds * SR)
    return np.pad(x, (0, max(0, n - len(x))))[:n]


def bands_tf(x):
    """Third-octave band energies per frame, dB (frames x bands)."""
    w = np.hanning(N)
    frames = [x[i:i + N] * w for i in range(0, len(x) - N, HOP)]
    S = np.abs(np.fft.rfft(frames, axis=1)) ** 2
    f = np.fft.rfftfreq(N, 1 / SR)
    out = np.empty((len(frames), len(BANDS)))
    for j, c in enumerate(BANDS):
        m = (f >= c / 2 ** (1 / 6)) & (f < c * 2 ** (1 / 6))
        out[:, j] = S[:, m].sum(axis=1) if m.any() else 1e-20
    return 10 * np.log10(out + 1e-20)


ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))


def label_of(x):
    """A source's label: its own, or its template's (machines/<id>/host/sources.json or
    machines/<id>/private/host/sources.json), as lemus-render names it."""
    if x.get("label"):
        return x["label"]
    use = x.get("use", "")
    if "." in use:
        for sub in (("host",), ("private", "host")):
            f = os.path.join(ROOT, "machines", use.split(".")[0], *sub, "sources.json")
            if os.path.exists(f):
                t = json.load(open(f)).get(use, {})
                if t.get("label"):
                    return t["label"]
    return use


def pick(sources, label, kind, skip=()):
    for x in sources:
        if x in skip:
            continue
        if label is not None:
            if label in label_of(x):
                return x
        elif (kind == "audio") == ("audio" in x):
            return x
    return None


def scan(scene_path, render, ref_label, old_label, new_label, top, new_audio=None):
    s = json.load(open(scene_path))
    here = os.path.dirname(scene_path)
    ref = pick(s["sources"], ref_label, "audio")
    if new_audio:
        new_file = os.path.join(new_audio, s["name"] + ".wav")
        if ref is None or not os.path.exists(new_file):
            return None
        new = {"audio": new_file}
        old = pick(s["sources"], old_label, "audio", (ref,))
    else:
        new = pick(s["sources"], new_label, "plugin", (ref,))
        old = pick(s["sources"], old_label, "audio", (ref, new))
        if ref is None or new is None or "audio" in new:
            return None
    # as lemus-render reads a scene (tools/host/Scene.cpp): "bars" of 4/4, or else "beats"
    seconds = (s["bars"] * 4 if "bars" in s else s.get("beats", 16)) * 60 / s.get("bpm", 120)
    with tempfile.TemporaryDirectory() as tmp:
        if new_audio:
            newwav = new["audio"]
        else:
            subprocess.run([render, scene_path, "--out", tmp, "--only", label_of(new)], check=True, stdout=subprocess.DEVNULL,
                           stderr=subprocess.DEVNULL)
            newwav = glob.glob(os.path.join(tmp, "*.wav"))[0]
        sig = {"ref": load(os.path.join(here, ref["audio"]), seconds), "new": load(newwav, seconds)}
        # No shipped version in the scene (a machine not released yet): "old" is the recording, and the
        # old columns, regressions and "over old" read as nothing; the report says so.
        sig["old"] = load(os.path.join(here, old["audio"]), seconds) if old is not None else sig["ref"]
    sig = {k: v / (np.sqrt(np.mean(v ** 2)) + 1e-12) for k, v in sig.items()}  # Lemus AB's level match
    tf = {k: bands_tf(v) for k, v in sig.items()}
    loud = max(t.max() for t in tf.values())
    floor = loud - 70
    tf = {k: np.maximum(t, floor) for k, t in tf.items()}  # nothing counts below the floor (silence, hiss)
    audible = np.maximum.reduce([tf["ref"], tf["old"], tf["new"]]) > floor
    # The long-term spectrum (per band, over the scene; immune to small timing differences).
    lt = {k: 10 * np.log10(np.mean(10 ** (t / 10), axis=0)) for k, t in tf.items()}
    ltkeep = np.maximum.reduce([lt["ref"], lt["old"], lt["new"]]) > floor + 10
    ltd = {k: float(np.sqrt(np.mean((lt[k][ltkeep] - lt["ref"][ltkeep]) ** 2))) for k in ("old", "new")}
    far = sorted(((abs(lt["new"][j] - lt["ref"][j]), BANDS[j], lt["new"][j] - lt["ref"][j], lt["old"][j] - lt["ref"][j])
                  for j in range(len(BANDS)) if ltkeep[j]), reverse=True)[:3]
    dist = {k: float(np.sqrt(np.mean((tf[k][audible] - tf["ref"][audible]) ** 2))) for k in ("old", "new")}
    # Regressions: per band, mean |deviation| over audible frames.
    regress = []
    for j, c in enumerate(BANDS):
        m = audible[:, j]
        if m.sum() < 5:
            continue
        do = np.mean(np.abs(tf["old"][m, j] - tf["ref"][m, j]))
        dn = np.mean(np.abs(tf["new"][m, j] - tf["ref"][m, j]))
        if dn - do > 3:
            regress.append((c, do, dn))
    # Anomalies: new over both the recording and old.
    over = (tf["new"] - np.maximum(tf["ref"], tf["old"])) * audible
    cells = np.argwhere(over > 10)
    worst = sorted(((over[i, j], i * HOP / SR, BANDS[j]) for i, j in cells), reverse=True)[:top]
    if old is None:
        regress = []
    # Per band, for --json: the long-term deviation from the recording (dB, new and old) and the mean
    # frame-by-frame |deviation| over the band's audible frames, where the band counts.
    per_band = []
    for j, c in enumerate(BANDS):
        m = audible[:, j]
        per_band.append(dict(hz=float(c), keep=bool(ltkeep[j]), lt_new=float(lt["new"][j] - lt["ref"][j]), lt_old=float(lt["old"][j] - lt["ref"][j]),
                             fr_new=float(np.mean(np.abs(tf["new"][m, j] - tf["ref"][m, j]))) if m.sum() >= 5 else None,
                             fr_old=float(np.mean(np.abs(tf["old"][m, j] - tf["ref"][m, j]))) if m.sum() >= 5 else None))
    return dict(name=s["name"], title=s.get("title", ""), params=s.get("params", {}), dist=dist, ltd=ltd, far=far, regress=regress,
                anomalies=int(len(cells)), cells=int(audible.sum()), worst=[(float(v), float(t), float(b)) for v, t, b in worst],
                has_old=old is not None, bands=per_band)


def main():
    args = sys.argv[1:]
    opt = lambda k, d: args[args.index(k) + 1] if k in args else d
    render = opt("--render", os.environ.get("LEMUS_RENDER", ""))
    ref_label, old_label, new_label, top = opt("--ref", None), opt("--old", None), opt("--new", None), int(opt("--top", "3"))
    new_audio = opt("--new-audio", None)
    json_out = opt("--json", None)
    dirs = [a for i, a in enumerate(args) if not a.startswith("--") and (i == 0 or not args[i - 1].startswith("--"))]
    rows = []
    for d in dirs:
        for p in sorted(glob.glob(os.path.join(d, "*.json"))):
            if os.path.basename(p).startswith("_"):
                continue
            r = scan(p, render, ref_label, old_label, new_label, top, new_audio)
            if r is None:
                continue
            rows.append(r)
            if r["has_old"]:
                flag = "  <-- worse" if r["ltd"]["new"] > r["ltd"]["old"] + 0.5 else ""
                print(f"{r['name']:44s} spectrum off the recording: old {r['ltd']['old']:4.1f}  new {r['ltd']['new']:4.1f} dB   "
                      f"frame by frame: old {r['dist']['old']:4.1f}  new {r['dist']['new']:4.1f} dB{flag}", flush=True)
            else:
                print(f"{r['name']:44s} spectrum off the recording: {r['ltd']['new']:4.1f} dB   frame by frame: {r['dist']['new']:4.1f} dB"
                      "   (no shipped version in the scene)", flush=True)
            print("    furthest from the recording (new; old): " + ", ".join(f"{b / 1000:.2f} kHz {dn:+.1f} ({do:+.1f})" for _, b, dn, do in r["far"]))
            for c, do, dn in r["regress"]:
                print(f"    band {c / 1000:6.2f} kHz: new {dn:4.1f} dB off the recording, old {do:4.1f}")
            if r["anomalies"]:
                print(f"    {r['anomalies']} of {r['cells']} cells: new > 10 dB over {'both' if r['has_old'] else 'the recording'}; worst: " +
                      ", ".join(f"+{v:.0f} dB at {t:.2f} s, {b / 1000:.2f} kHz" for v, t, b in r["worst"]))
    both = [r for r in rows if r["has_old"]]
    better = sum(r["ltd"]["new"] < r["ltd"]["old"] - 0.5 for r in both)
    worse = sum(r["ltd"]["new"] > r["ltd"]["old"] + 0.5 for r in both)
    if json_out:
        json.dump(rows, open(json_out, "w"), indent=1, default=float)
    if len(both) < len(rows):
        print(f"\n{len(rows) - len(both)} scenes have no shipped version: only the recording against new")
    print(f"\n{len(both)} scenes with a shipped version: new closer to the recording in {better}, further in {worse}, the rest within 0.5 dB; "
          f"{sum(1 for r in rows if r['regress'])} with a band worse by > 3 dB, {sum(1 for r in rows if r['anomalies'])} with anomalies")


if __name__ == "__main__":
    main()

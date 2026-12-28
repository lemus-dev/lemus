#!/usr/bin/env python3
"""Measures the panel's letters on the photo again and writes their boxes and cap heights in
docs/panel.json.

Usage: letters.py PHOTO docs/panel.json     (then gen_panel.py)
  PHOTO: private/docs/photos/commons_sh101_wikipedia_909bd.jpg

An edge is where the photo is halfway between the paint and the print. The first measurement took the
whole of the photo's blur as print, 0.18 mm on every side: each legend came out 0.4 mm too tall, and
labels that stand apart on the unit touched (KEY and TRANSPOSE, AUTO and OFF, LFO/CLK and RATE).
A word's cap height leaves out what stands past its capitals (the slash of LFO/CLK)."""
import json
import re
import sys

import cv2
import numpy as np

S = 24        # px/mm of the rectified crops
MARGIN = 0.55  # mm round the old box
CUT_OFF = {"t_sub_osc": 3.7, "t_phones": 3.0}  # mm: the first boxes stopped before these words' last letter
NUMERAL_CAP = {"num": 2.0, "bnum": 2.1}  # the scales' numerals: the median "10" (16 and 2 of them)


def main():
    photo, path = sys.argv[1:3]
    img = cv2.imread(photo)
    doc = json.load(open(path))
    m, d = doc["source_map"], doc["source_map"]["dy"]
    c = d["c"]

    def crop(plane, x0, y0, x1, y1):
        w, h = int((x1 - x0) * S), int((y1 - y0) * S)
        x, y = np.meshgrid(x0 + (np.arange(w) + 0.5) / S, y0 + (np.arange(h) + 0.5) / S)
        a, yp = m[plane + "_affine"], y.copy()
        if plane == "panel":  # source_map's note, the other way round
            for _ in range(20):
                xn, yn = (x - d["xc"]) / d["xs"], (yp - d["yc"]) / d["ys"]
                yp = y - (c[0] + c[1] * yn + c[2] * xn + c[3] * xn * yn + c[4] * xn**2 + c[5] * xn**2 * yn)
        det = a[0] * a[4] - a[1] * a[3]
        dx, dy = x - a[2], yp - a[5]
        u, v = (a[4] * dx - a[1] * dy) / det, (a[0] * dy - a[3] * dx) / det
        return cv2.remap(img, u.astype(np.float32), v.astype(np.float32), cv2.INTER_CUBIC)

    def measure(e):
        x0, y0, x1, y1 = e["bbox"]
        x1 += CUT_OFF.get(e["id"], 0)
        ox, oy = x0 - MARGIN, y0 - MARGIN
        g = cv2.cvtColor(crop("left" if y0 > 164 else "panel", ox, oy, x1 + MARGIN, y1 + MARGIN), cv2.COLOR_BGR2GRAY)
        g = cv2.GaussianBlur(g.astype(np.float32), (0, 0), 2)
        paint, ink = np.median(np.r_[g[:6].ravel(), g[-6:].ravel()]), np.percentile(g, 97)
        n, lab, st, ce = cv2.connectedComponentsWithStats((g > (paint + ink) / 2).astype(np.uint8))
        keep = [i for i in range(1, n) if st[i, 4] > 0.12 * S * S and x0 <= ce[i][0] / S + ox <= x1 and y0 <= ce[i][1] / S + oy <= y1]
        word = np.isin(lab, keep)
        cols, rows = np.where(word.any(0))[0], word.sum(1)
        tall = np.where(rows > (0.2 * np.median(rows[rows > 0]) if re.search("[A-Z0-9]", e["label"]) else 0))[0]
        return [ox + cols[0] / S, oy + tall[0] / S, ox + (cols[-1] + 1) / S, oy + (tall[-1] + 1) / S]

    by_id = {}
    for e in doc["elements"]:
        if e["type"] != "text" or e["label"] == "+":
            continue
        kind = e["id"].split("_")[0]
        if kind in NUMERAL_CAP:  # too small to trust one by one: they keep their places
            y, cap = (e["bbox"][1] + e["bbox"][3]) / 2, NUMERAL_CAP[kind]
            box = [e["bbox"][0], y - cap / 2, e["bbox"][2], y + cap / 2]
        else:
            box = measure(e)
        e["bbox"] = [round(float(v), 2) for v in box]
        e["cap_h"] = round(float(box[3] - box[1]), 2)
        by_id.setdefault(e["id"], e)
    # VOLUME's 5 is partly in the knob's shadow: PORTAMENTO's, centred over its own knob
    five, w = by_id["t_por_5"], by_id["t_por_5"]["bbox"][2] - by_id["t_por_5"]["bbox"][0]
    by_id["t_vol_5"].update(cap_h=five["cap_h"], bbox=[round(21.75 - w / 2, 2), five["bbox"][1], round(21.75 + w / 2, 2), five["bbox"][3]])
    for e in doc["elements"]:
        if e["type"] == "text":
            e["nx"] = round((e["bbox"][0] + e["bbox"][2]) / 2 / doc["panel"]["w"], 4)
            e["ny"] = round((e["bbox"][1] + e["bbox"][3]) / 2 / doc["panel"]["h"], 4)
    with open(path, "w") as f:
        json.dump(doc, f, indent=1)


if __name__ == "__main__":
    main()

"""Measures the RY30's panel print from a photo of a real unit, rectified onto the panel.

The photo (private/ry30/docs/photos/polynominal_ry30-repair-1076x808.jpg: a black unit, nearly
straight on, about 2.5 px/mm at the pads) is mapped onto the panel's millimetres by a homography
fitted to the controls' places in docs/panel.json (measure.py, from the owner's manual's drawing):
the pads' corners and the keys' centres, found in the photo as closed outlines.

    .venv/bin/python -I machines/ry30/tools/panel/photo.py PHOTO machines/ry30/docs/panel.json [OUT.png]

It prints the fit's residual and the brand marks' boxes (the drawing only dithers them), moved into
the drawing's frame by the tagline between them, which the drawing does show.
"""
import json
import sys

import cv2
import numpy as np

S = 8.0  # px/mm of the rectified image


def outlines(gray, wmin, wmax, hmin, hmax, ymin, ymax, xmin=0, xmax=10 ** 6):
    edges = cv2.Canny(gray, 40, 120)
    cnts, _ = cv2.findContours(edges, cv2.RETR_LIST, cv2.CHAIN_APPROX_SIMPLE)
    out = []
    for c in cnts:
        x, y, w, h = cv2.boundingRect(c)
        if wmin < w < wmax and hmin < h < hmax and ymin < y < ymax and xmin < x < xmax:
            out.append((x, y, w, h))
    keep = []
    for r in sorted(out, key=lambda r: -r[2] * r[3]):
        if all(abs(r[0] - o[0]) > 8 or abs(r[1] - o[1]) > 8 for o in keep):
            keep.append(r)
    return keep


def pads_in(gray):
    m = ((gray >= 70) & (gray <= 140)).astype(np.uint8)
    m = cv2.morphologyEx(m, cv2.MORPH_OPEN, np.ones((5, 5), np.uint8))
    n, _, st, _ = cv2.connectedComponentsWithStats(m)
    return [tuple(st[i][:4]) for i in range(1, n) if 2500 < st[i][4] < 9000 and 0.9 < st[i][2] / st[i][3] < 2.2]


def fit(img, panel):
    gray = cv2.cvtColor(img, cv2.COLOR_BGR2GRAY)
    geo = panel['geometry']
    pads = [d['box'] for d in geo['pads']]
    found = pads_in(gray)
    src, dst = [], []

    def nearest(c, boxes):
        return min(boxes, key=lambda b: (b[0] + b[2] / 2 - c[0]) ** 2 + (b[1] + b[3] / 2 - c[1]) ** 2)

    # the found pads onto the drawing's grid (A-F over G-L): columns by the photo's pad pitch
    xs = sorted(b[0] for b in found)
    pitch = np.median([d for d in np.diff(xs) if d > 40])
    x0, ymid = min(xs), np.mean([b[1] for b in found])
    for b in found:
        col, row = int(round((b[0] - x0) / pitch)), int(b[1] > ymid)
        d = pads[row * 6 + col]
        for a, e in [(0, 0), (1, 0), (0, 1), (1, 1)]:
            src.append((b[0] + a * b[2], b[1] + e * b[3]))
            dst.append((d[0] + a * d[2], d[1] + e * d[3]))
    H, _ = cv2.findHomography(np.float32(src), np.float32(dst))
    # then the keys' centres
    keys = [k['box'] for k in geo['keys']]
    for r in outlines(gray, 38, 75, 14, 40, 0, gray.shape[0]):
        c = cv2.perspectiveTransform(np.float32([[(r[0] + r[2] / 2, r[1] + r[3] / 2)]]), H)[0][0]
        d = nearest(c, keys)
        if abs(d[0] + d[2] / 2 - c[0]) < 4 and abs(d[1] + d[3] / 2 - c[1]) < 4:
            src.append((r[0] + r[2] / 2, r[1] + r[3] / 2))
            dst.append((d[0] + d[2] / 2, d[1] + d[3] / 2))
    H, _ = cv2.findHomography(np.float32(src), np.float32(dst))
    res = cv2.perspectiveTransform(np.float32(src)[None], H)[0] - np.float32(dst)
    return H, len(src), float(np.sqrt((res ** 2).sum(1).mean()))


def main():
    img = cv2.imread(sys.argv[1])
    panel = json.load(open(sys.argv[2]))
    H, n, rms = fit(img, panel)
    print(f'fit: {n} points, residual {rms:.2f} mm rms')
    T = np.array([[S, 0, 0], [0, S, 0], [0, 0, 1]]) @ H
    w, h = panel['geometry']['size'] if 'size' in panel['geometry'] else (370, 254)
    rect = cv2.warpPerspective(img, T, (int(w * S), int(h * S)), flags=cv2.INTER_CUBIC)
    if len(sys.argv) > 3:
        cv2.imwrite(sys.argv[3], rect)
    pr = panel['print']
    # the marks over the LCD's left: YAMAHA, the tagline, RY30, as bright strokes (white top-hat)
    x0, y0 = 42, 52
    roi = cv2.cvtColor(rect[int(y0 * S):int(84 * S), int(x0 * S):int(118 * S)], cv2.COLOR_BGR2GRAY).astype(np.float32)
    th = cv2.morphologyEx(roi, cv2.MORPH_TOPHAT, np.ones((int(4 * S), int(4 * S)), np.uint8))
    n, _, st, _ = cv2.connectedComponentsWithStats((th > 0.45 * th.max()).astype(np.uint8))
    comps = [(x0 + st[i][0] / S, y0 + st[i][1] / S, st[i][2] / S, st[i][3] / S) for i in range(1, n) if st[i][4] > 40]

    def union(cs):
        l, t = min(c[0] for c in cs), min(c[1] for c in cs)
        return l, t, max(c[0] + c[2] for c in cs) - l, max(c[1] + c[3] for c in cs) - t

    rows = {'YAMAHA': [c for c in comps if c[1] < 63 and c[3] > 5], 'tagline': [c for c in comps if 66 < c[1] < 70 and c[3] < 4],
            'RY30': [c for c in comps if c[1] > 70 and c[3] > 5]}
    boxes = {k: union(v) for k, v in rows.items() if v}
    t = pr['tagline']['box']
    dx, dy = t[0] - boxes['tagline'][0], t[1] - boxes['tagline'][1]
    print(f"the tagline: photo {boxes['tagline'][2]:.2f} mm wide, the drawing {t[2]:.2f}; the photo's frame here is off by "
          f"{-dx:+.2f}, {-dy:+.2f} mm against the drawing")
    for k in ('YAMAHA', 'RY30'):
        b = boxes[k]
        print(f'{k:7s} [{b[0] + dx:.1f}, {b[1] + dy:.2f}, {b[2]:.1f}, {b[3]:.1f}] (in the drawing\'s frame)')
    print('panel.json logos: ' + '; '.join(f"{l['place']} {l['box']}" for l in panel['logos']))

main()

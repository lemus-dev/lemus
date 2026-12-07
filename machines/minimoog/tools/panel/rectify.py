#!/usr/bin/env python3
"""Rectify the straight-on master photo of the Minimoog front panel into the panel frame (mm).

Usage: rectify.py OUT_PNG OUT_JSON [--ppm 8]

The master (Commons "Minimoog panel.jpg", 3108 x 795, CC BY 2.0) is itself a perspective-corrected
derivative of an oblique photo, cropped just under the wood trim strip; its section dividers still
lean by -0.20 ... +0.25 deg (keystone and a little rotation).  This finds the panel's own straight
lines and fits one homography that makes them straight and axis-parallel:
  * vertical: the five section dividers (thin white lines, peak per row, sub-pixel) and the two
    side edges of the black faceplate against the aluminium end plates (gradient per row);
  * horizontal: the faceplate's bottom edge (gradient per column) and the LOUDNESS CONTOUR line
    in MODIFIERS (peak per column, away from its legend).
The gauge (offsets and scales) is fixed by the frame (mm_common.py): the faceplate's side edges at
FP_X0 and FP_X0 + FP_W, its bottom edge at FP_Y1, and the y scale equal to the x scale times
MASTER_ASPECT (measure_panel.py measures the aspect from the printed tick rings, which are circles).
The result is resampled at 8 px/mm over the whole frame (PANEL_W x PANEL_H); what the photo does
not show (the trim strip, the hinge) stays black."""
import json, os, sys
import numpy as np
import cv2
from PIL import Image
from scipy.optimize import least_squares

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mm_common as C


def find_lines(g):
    H, W = g.shape
    lines = {}
    # dividers: bright 1-2 px lines
    for name, x0 in (('div_ctrl_osc', 445), ('div_osc_mix', 1122), ('div_mix_mod', 1909),
                     ('div_mod_out', 2580), ('div_out_pow', 2957)):
        pts = []
        for y in range(4, H - 6):
            row = g[y, x0 - 8:x0 + 9]
            i = int(np.argmax(row))
            if row[i] - np.median(g[y, x0 - 25:x0 + 26]) < 40 or i in (0, 16):
                continue
            pts.append((x0 - 8 + C.subpix(row, i) + 0.5, y + 0.5))
        lines[name] = ('v', np.array(pts))
    # faceplate side edges (end plate bright, faceplate dark)
    for name, (lo, hi, sgn) in (('fp_left', (5, 40, -1)), ('fp_right', (3060, 3100, +1))):
        pts = []
        for y in range(20, 770):
            row = g[y, lo:hi]
            d = np.diff(row) * sgn
            i = int(np.argmax(d))
            if d[i] < 15:
                continue
            pts.append((lo + C.subpix(d, i) + 0.5, y + 0.5))
        lines[name] = ('v', np.array(pts))
    # bottom edge of the faceplate (dark -> bright going down)
    pts = []
    for x in range(40, 3060, 2):
        col = g[770:795, x]
        d = np.diff(col)
        i = int(np.argmax(d))
        if d[i] < 15:
            continue
        pts.append((x + 0.5, 770 + C.subpix(d, i) + 0.5))
    lines['fp_bottom'] = ('h', np.array(pts))
    # LOUDNESS CONTOUR line, clear of its legend
    pts = []
    for x in list(range(1915, 2120)) + list(range(2440, 2575)):
        col = g[438:460, x]
        i = int(np.argmax(col))
        if col[i] - np.median(col) < 40 or i in (0, len(col) - 1):
            continue
        pts.append((x + 0.5, 438 + C.subpix(col, i) + 0.5))
    lines['loudness_line'] = ('h', np.array(pts))
    # robust: drop outliers from a straight fit
    out = {}
    for k, (o, p) in lines.items():
        t, s = (p[:, 1], p[:, 0]) if o == 'v' else (p[:, 0], p[:, 1])
        keep = np.ones(len(t), bool)
        for _ in range(3):
            a, b = np.polyfit(t[keep], s[keep], 1)
            r = s - (a * t + b)
            keep = np.abs(r) < max(0.8, 2.5 * r[keep].std())
        out[k] = (o, p[keep])
    return out


def apply_h(h, u, v):
    d = h[6] * u + h[7] * v + 1.0
    return (h[0] * u + h[1] * v + h[2]) / d, (h[3] * u + h[4] * v + h[5]) / d


def solve(lines, aspect):
    names = list(lines)
    nv = [k for k in names if lines[k][0] == 'v']
    nh = [k for k in names if lines[k][0] == 'h']
    s0 = C.FP_W / 3058.6
    h0 = np.array([s0, 0, C.FP_X0 - 21.3 * s0, 0, s0, C.FP_Y1 - 789 * s0, 0, 0])
    c0 = [np.median(lines[k][1][:, 0]) for k in nv] + [np.median(lines[k][1][:, 1]) for k in nh]
    c0 = [apply_h(h0, c, 400)[0] for c in c0[:len(nv)]] + [apply_h(h0, 1500, c)[1] for c in c0[len(nv):]]
    uc, vc = 1554.0, 400.0

    def res(p):
        h, cs = p[:8], p[8:]
        r = []
        for i, k in enumerate(nv):
            u, v = lines[k][1].T
            x, _ = apply_h(h, u, v)
            r.append(x - cs[i])
        for j, k in enumerate(nh):
            u, v = lines[k][1].T
            _, y = apply_h(h, u, v)
            r.append(y - cs[len(nv) + j])
        r = np.concatenate(r)
        # gauge
        g = [cs[nv.index('fp_left')] - C.FP_X0, cs[nv.index('fp_right')] - (C.FP_X0 + C.FP_W),
             cs[len(nv) + nh.index('fp_bottom')] - C.FP_Y1]
        e = 0.5
        x1, y1 = apply_h(h, uc + e, vc); x0, y0 = apply_h(h, uc - e, vc)
        x3, y3 = apply_h(h, uc, vc + e); x2, y2 = apply_h(h, uc, vc - e)
        sx, sy = np.hypot(x1 - x0, y1 - y0), np.hypot(x3 - x2, y3 - y2)
        g.append((sy - aspect * sx) / sx * 50)
        return np.concatenate([r, np.array(g) * 100])

    sol = least_squares(res, np.concatenate([h0, c0]), x_scale='jac')
    h, cs = sol.x[:8], sol.x[8:]
    report = {}
    for i, k in enumerate(nv + nh):
        u, v = lines[k][1].T
        x, y = apply_h(h, u, v)
        s = x if k in nv else y
        t = y if k in nv else x
        q = np.polyfit(t, s, 2)
        mid = 0.5 * (t.min() + t.max()); half = 0.5 * (t.max() - t.min())
        report[k] = dict(orient='v' if k in nv else 'h', at=round(float(cs[i]), 3), n=int(len(u)),
                         rms_mm=round(float(np.sqrt(np.mean((s - cs[i]) ** 2))), 3),
                         sagitta_mm=round(float(q[0] * half ** 2), 3),
                         span_mm=[round(float(t.min()), 1), round(float(t.max()), 1)])
    return h, report


def main():
    out_png, out_json = sys.argv[1:3]
    ppm = float(sys.argv[sys.argv.index('--ppm') + 1]) if '--ppm' in sys.argv else C.P
    rgb = np.asarray(Image.open(C.MASTER).convert('RGB'))
    g = cv2.GaussianBlur(rgb.astype(np.float32).mean(axis=2), (0, 0), 0.8)
    lines = find_lines(g)
    for k, (o, p) in lines.items():
        print(f'{k:14s} {o} n={len(p)}')
    h, rep = solve(lines, C.MASTER_ASPECT)
    for k, r in rep.items():
        print(f"{k:14s} at {r['at']:8.2f} mm  rms {r['rms_mm']:.3f}  sagitta {r['sagitta_mm']:+.3f}  span {r['span_mm']}")
    Hm = np.array([[h[0], h[1], h[2]], [h[3], h[4], h[5]], [h[6], h[7], 1.0]])
    S = np.diag([ppm, ppm, 1.0])
    M = S @ Hm
    W, Hh = int(round(C.PANEL_W * ppm)), int(round(C.PANEL_H * ppm))
    out = cv2.warpPerspective(rgb, M, (W, Hh), flags=cv2.INTER_CUBIC, borderMode=cv2.BORDER_CONSTANT, borderValue=0)
    Image.fromarray(out).save(out_png)
    # scale of the photo
    e = 1.0
    x0, y0 = apply_h(h, 1554 - e, 400); x1, y1 = apply_h(h, 1554 + e, 400)
    ppm_photo = 2 * e / np.hypot(x1 - x0, y1 - y0)
    tilt = {k: round(float(np.degrees(np.arctan(np.polyfit(p[:, 1], p[:, 0], 1)[0]))), 3)
            for k, (o, p) in lines.items() if o == 'v'}
    json.dump(dict(photo=os.path.relpath(C.MASTER, C.MACHINE), ppm=ppm, px_per_mm_photo=round(float(ppm_photo), 4),
                   frame=dict(w=C.PANEL_W, h=C.PANEL_H, fp_x0=C.FP_X0, fp_w=C.FP_W, fp_y1=C.FP_Y1,
                              aspect=C.MASTER_ASPECT),
                   homography_photo_px_to_mm=Hm.tolist(), divider_tilt_deg_in_photo=tilt, lines=rep),
              open(out_json, 'w'), indent=1)
    print('photo scale %.4f px/mm' % ppm_photo, '->', out_png, out.shape)


if __name__ == '__main__':
    main()

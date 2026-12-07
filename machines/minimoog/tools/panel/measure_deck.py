#!/usr/bin/env python3
"""Measure the Minimoog's lower deck seen from above (docs/panel.md, "The deck").

Usage: measure_deck.py OUT_DIR

Source: the Soundgas top view of SN 1453E (sn1453e_...-7.jpg, 2400 x 1491, about 3 px/mm), the only
whole-instrument photo taken from straight above.

Frame (the key plane): the 27 white-key boundaries (the dark gaps between the 26 white keys,
sub-pixel minima along the rows over the white keys' fronts) are lines x = X_K0 + k PITCH, the white
keys' front edges a line y = const, and the mapping is conformal at the keyboard's centre (square
pixels); one homography from the photo to the deck fits all of it.  PITCH is the 6.5 in octave,
165.1 / 7 = 23.586 mm.  At that scale the case measures 30.4 key widths, 717.7 mm, the 28 1/4 in
of the original specification.  Origin: x = 0 at the outer face of the left cheek (front corner),
y = 0 on the hinge line (the rear edge of the wood name board, where the front panel's bottom edge
sits), at the keyboard's centre.  The cheeks' tops, the name board and the wheel box stand above the
key plane; their edges carry some parallax (docs/panel.md, "Accuracy").

Then everything on the deck is measured on the photo resampled into the frame (OUT_DIR/deck_rect.png,
8 px/mm: it shows the photo, so it stays in build/): the keys (white fronts and gaps, black keys'
edges and fronts), the name board, the nameplate (a slot), the cheeks and the front rail, and the
left-hand controller (its plate, jacks, rockers, wheel slots, screws and legends).
Writes OUT_DIR/deck_measured.json and prints what it found."""
import json, math, os, sys
import numpy as np
import cv2
from PIL import Image
from scipy.optimize import least_squares

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mm_common as C
import measure_lib as L
from measure_lib import P

SRC = os.path.join(C.PHOTOS, 'soundgas', 'sn1453e_Moog-MiniMoog-Model-D-Synthesizer-SN1453E-7.jpg')
PITCH = 165.1 / 7.0           # mm, white keys
X_MAX, Y_MAX = 722.0, 250.0   # extent of the rectified deck image (mm)


# ------------------------------------------------------------------------------------- frame
def gap_points(g):
    """Points on the 27 white-key boundaries (image px), from rows over the white keys' fronts."""
    pts = {k: [] for k in range(27)}
    rows = list(range(1220, 1336, 4))
    # rough boundary x along a reference row
    row = cv2.GaussianBlur(g[1287:1294, :].mean(axis=0).reshape(1, -1), (0, 0), 1.0).ravel()
    xs = [x for x in range(390, 2260) if row[x] < row[x - 1] and row[x] <= row[x + 1] and row[x] < np.median(row[x - 15:x + 16]) - 25]
    assert len(xs) == 27, len(xs)
    for k, x0 in enumerate(xs):
        for y in rows:
            r = g[y - 1:y + 2, x0 - 9:x0 + 10].mean(axis=0)
            i = int(np.argmin(r))
            if 0 < i < len(r) - 1 and r[i] < np.median(r) - 20:
                pts[k].append((x0 - 9 + L.subpix(r, i), y))
            # follow the lean
        if len(pts[k]) > 3:
            a = np.array(pts[k])
            f = np.polyfit(a[:, 1], a[:, 0], 1)
            keep = np.abs(a[:, 0] - np.polyval(f, a[:, 1])) < 1.0
            pts[k] = a[keep]
    return pts


def front_points(g, pts):
    """The white keys' front edges (bright key -> dark rail going down), at each key's centre."""
    out = []
    for k in range(26):
        for t in (0.3, 0.5, 0.7):
            x = int((1 - t) * np.median(pts[k][:, 0]) + t * np.median(pts[k + 1][:, 0]))
            col = g[1300:1380, x - 2:x + 3].mean(axis=1)
            d = np.diff(col)
            i = int(np.argmin(d))
            if d[i] < -20:
                out.append((x, 1300 + L.subpix(-d, i) + 1.0))
    return np.array(out)


def apply_h(h, u, v):
    w = h[6] * u + h[7] * v + 1.0
    return (h[0] * u + h[1] * v + h[2]) / w, (h[3] * u + h[4] * v + h[5]) / w


def fit_frame(pts, fr, uc, vc):
    """Homography image -> deck (x in key pitches, y unscaled), then scaled to mm."""
    s0 = PITCH / 71.0
    h0 = np.array([s0, 0, -396 * s0, 0, s0, -1344 * s0, 0, 0])

    def res(p):
        h = p[:8]
        x0 = p[8]
        r = []
        for k, a in pts.items():
            x, _ = apply_h(h, a[:, 0], a[:, 1])
            r.append(x - (x0 + k * PITCH))
        _, y = apply_h(h, fr[:, 0], fr[:, 1])
        r.append(y - 0.0)
        e = 2.0
        x1, y1 = apply_h(h, uc + e, vc); x0_, y0_ = apply_h(h, uc - e, vc)
        x3, y3 = apply_h(h, uc, vc + e); x2, y2 = apply_h(h, uc, vc - e)
        du = np.array([x1 - x0_, y1 - y0_]); dv = np.array([x3 - x2, y3 - y2])
        r.append(np.array([(np.linalg.norm(dv) - np.linalg.norm(du)) * 20, (du @ dv) / np.linalg.norm(du) * 20]))
        return np.concatenate(r)
    sol = least_squares(res, np.concatenate([h0, [0.0]]), x_scale='jac')
    h = sol.x[:8]
    rr = res(sol.x)
    ngap = sum(len(a) for a in pts.values())
    return h, sol.x[8], float(np.sqrt(np.mean(rr[:ngap] ** 2))), float(np.sqrt(np.mean(rr[ngap:ngap + len(fr)] ** 2)))


# ------------------------------------------------------------------------------------- measuring
def step(prof, sign, lo, hi):
    lo, hi = max(1, int(lo)), min(len(prof) - 2, int(hi))
    d = np.diff(prof[lo:hi + 1]) * sign
    i = int(np.argmax(d))
    return (lo + L.subpix(d, i) + 1.0), float(d[i])


def col_edge(img, x, y0, y1, sign, ch='g', hw=2.0):
    a = img.gray if ch == 'g' else img.warm
    col = a[int(y0 * P):int(y1 * P), int((x - hw) * P):int((x + hw) * P)].mean(axis=1)
    col = cv2.GaussianBlur(col.reshape(-1, 1).astype(np.float32), (1, 0), 0.8).ravel() if False else col
    p, s = step(col, sign, 0, len(col) - 1)
    return y0 + p / P, s


def row_edge(img, y, x0, x1, sign, ch='g', hh=2.0):
    a = img.gray if ch == 'g' else img.warm
    row = a[int((y - hh) * P):int((y + hh) * P), int(x0 * P):int(x1 * P)].mean(axis=0)
    p, s = step(row, sign, 0, len(row) - 1)
    return x0 + p / P, s


def median_edge(fn, ts, *a, **kw):
    v = [fn(t, *a, **kw) for t in ts]
    v = [p for p, s in v if abs(s) > 6]
    return (float(np.median(v)), float(np.std(v)), len(v)) if v else (None, None, 0)


def keys(img, X_K0):
    out = dict(white=[], black=[])
    # white fronts and the gaps' widths
    for k in range(26):
        c = X_K0 + PITCH * (k + 0.5)
        yf, sd, n = median_edge(lambda x: col_edge(img, x, 200, 240, -1), np.linspace(c - 6, c + 6, 7))
        out['white'].append(dict(index=k, x0=X_K0 + PITCH * k, x1=X_K0 + PITCH * (k + 1), front=yf, front_sd=sd))
    widths = []
    for k in range(1, 26):
        xb = X_K0 + PITCH * k
        for y in np.arange(175, 212, 3.0):
            row = img.gray[int((y - 0.5) * P):int((y + 0.5) * P), int((xb - 2) * P):int((xb + 2) * P)].mean(axis=0)
            base = np.percentile(row, 80); lo = row.min()
            widths.append(np.sum(row < 0.5 * (base + lo)) / P)
    out['gap_w'] = float(np.median(widths))
    # black keys
    wi = 0
    for n in range(44):
        pc = (5 + n) % 12
        if pc not in (1, 3, 6, 8, 10):
            wi += 1
            continue
        bound = X_K0 + PITCH * wi
        Ls, Rs = [], []
        for y in np.arange(86.0, 112.0, 1.0):
            row = cv2.GaussianBlur(img.gray, (0, 0), 0.8)[int(y * P) - 2:int(y * P) + 3, :].mean(axis=0) if False else \
                img.gray_s[int(y * P) - 2:int(y * P) + 3, :].mean(axis=0)
            d = np.diff(row)
            a0, a1 = int((bound - 12) * P), int(bound * P)
            l = a0 + int(np.argmin(d[a0:a1]))
            b0, b1 = int(bound * P), int((bound + 12) * P)
            r = b0 + int(np.argmax(d[b0:b1]))
            if d[l] < -15 and d[r] > 15:
                Ls.append((L.subpix(-d, l) + 1) / P)
                Rs.append((L.subpix(d, r) + 1) / P)
        l, r = float(np.median(Ls)), float(np.median(Rs))
        c = 0.5 * (l + r)
        yf, s = col_edge(img, c, 150, 185, +1)
        yr, s2 = col_edge(img, c, 70, 95, -1, ch='w')
        out['black'].append(dict(midi_index=n, pc=pc, left=l, right=r, front=yf, rear=yr, boundary=bound,
                                 offset=(c - bound) / PITCH, sd=float(np.std(Ls))))
    return out


def wood_and_case(img, X_K0):
    out = {}
    xs = np.linspace(X_K0 + 5, X_K0 + 26 * PITCH - 5, 40)
    # name board: rear edge (y ~ 0) and front edge (wood -> keys)
    out['nameboard_front'] = median_edge(lambda x: col_edge(img, x, 70, 92, -1, ch='w'), xs)
    # front rail: its front edge (wood -> background), behind the white keys' fronts
    out['rail_front'] = median_edge(lambda x: col_edge(img, x, 220, 245, +1, ch='g'), xs)
    # cheeks: outer and inner edges along rows over the keys and the name board
    ys_keys = np.linspace(100, 210, 12)
    ys_board = np.linspace(10, 70, 7)
    out['cheek_left_inner_keys'] = median_edge(lambda y: row_edge(img, y, 6, 14, +1, ch='g'), ys_keys)
    out['cheek_right_outer'] = median_edge(lambda y: row_edge(img, y, 712, 722, +1, ch='g'), np.linspace(176, 212, 10))
    out['cheek_right_inner_keys'] = median_edge(lambda y: row_edge(img, y, 707, 714, +1, ch='w'), ys_keys)
    out['key_end_right'] = median_edge(lambda y: row_edge(img, y, 702, 711, -1, ch='g'), ys_keys)
    out['board_right_end'] = median_edge(lambda y: row_edge(img, y, 706, 716, -1, ch='w'), ys_board)
    # nameplate (black on the wood)
    sub = img.gray[int(5 * P):int(75 * P), int(560 * P):int(700 * P)]
    m = (sub < 60).astype(np.uint8)
    m = cv2.morphologyEx(m, cv2.MORPH_CLOSE, np.ones((15, 15), np.uint8))
    n, lab, st, cen = cv2.connectedComponentsWithStats(m, 8)
    i = 1 + int(np.argmax(st[1:, 4]))
    ys, xs_ = np.nonzero(lab == i)
    pts = np.c_[xs_ / P + 560, ys / P + 5].astype(np.float32)
    rect = cv2.minAreaRect(pts)
    out['nameplate'] = dict(rect=[list(map(float, rect[0])), list(map(float, rect[1])), float(rect[2])],
                            bbox=[float(pts[:, 0].min()), float(pts[:, 1].min()), float(pts[:, 0].max()), float(pts[:, 1].max())])
    # the lettering on the plate (white): three groups
    sub = img.gray[int(5 * P):int(75 * P), int(560 * P):int(700 * P)]
    w = ((sub > 150) & (lab == i)).astype(np.uint8) if False else (sub > 140).astype(np.uint8)
    inside = cv2.erode((lab == i).astype(np.uint8), np.ones((9, 9), np.uint8))
    w = w & inside
    n2, lab2, st2, cen2 = cv2.connectedComponentsWithStats(w, 8)
    comps = [(st2[j, 0] / P + 560, st2[j, 1] / P + 5, (st2[j, 0] + st2[j, 2]) / P + 560, (st2[j, 1] + st2[j, 3]) / P + 5, st2[j, 4])
             for j in range(1, n2) if st2[j, 4] > 6]
    out['nameplate_ink'] = comps
    return out


def left_panel(img):
    """The left-hand controller: plate, its aluminium edges, jacks, rockers, wheels, screws, legends."""
    out = {}
    # plate: dark grey between the aluminium strips, from the name board's front edge to the rail
    ys = np.linspace(95, 205, 12)
    out['alu_left_outer'] = median_edge(lambda y: row_edge(img, y, 6, 12, +1), ys)
    out['alu_left_inner'] = median_edge(lambda y: row_edge(img, y, 10, 15, -1), ys)
    out['alu_right_inner'] = median_edge(lambda y: row_edge(img, y, 82, 88, +1), ys)
    out['alu_right_outer'] = median_edge(lambda y: row_edge(img, y, 85, 92, -1), ys)
    xs = np.linspace(16, 80, 9)
    out['plate_top'] = median_edge(lambda x: col_edge(img, x, 76, 90, -1, ch='w'), xs)
    out['plate_bottom'] = median_edge(lambda x: col_edge(img, x, 208, 222, +1, ch='w'), xs)
    # rockers (cream/yellow)
    r, g, b = img.rgb[..., 0], img.rgb[..., 1], img.rgb[..., 2]
    cream = ((r > 150) & (g > 110) & (r - b > 60)).astype(np.uint8)
    sub = cream[int(80 * P):int(130 * P), int(40 * P):int(85 * P)]
    n, lab, st, cen = cv2.connectedComponentsWithStats(sub, 8)
    rk = []
    for j in range(1, n):
        if st[j, 4] > 200:
            rk.append(dict(bbox=[st[j, 0] / P + 40, st[j, 1] / P + 80, (st[j, 0] + st[j, 2]) / P + 40, (st[j, 1] + st[j, 3]) / P + 80],
                           rgb=np.median(img.rgb[int(80 * P):int(130 * P), int(40 * P):int(85 * P)][lab == j], axis=0).tolist()))
    out['rockers'] = sorted(rk, key=lambda d: d['bbox'][1])
    # jacks: bright nut rings, circle fit
    jk = []
    for c0 in ((23.0, 95.5), (23.0, 117.5)):
        rr = 7.0
        sub = img.crop(c0[0] - rr, c0[1] - rr, c0[0] + rr, c0[1] + rr)
        thr = np.percentile(sub, 75)
        ys_, xs_ = np.nonzero(sub > thr)
        X = (xs_ + 0.5) / P + c0[0] - rr
        Y = (ys_ + 0.5) / P + c0[1] - rr
        A = np.c_[2 * X, 2 * Y, np.ones_like(X)]
        sol, *_ = np.linalg.lstsq(A, X ** 2 + Y ** 2, rcond=None)
        cx, cy = sol[0], sol[1]
        d = np.hypot(X - cx, Y - cy)
        jk.append(dict(c=[float(cx), float(cy)], r_out=float(np.percentile(d, 97)), r_in=float(np.percentile(d, 3))))
    out['jacks'] = jk
    # wheel slots: the dark slot and the wheel in it (grey), per wheel column
    wh = []
    for xc in (36.0, 70.5):
        sub = img.gray[int(130 * P):int(200 * P), int((xc - 10) * P):int((xc + 10) * P)]
        prof_x = sub[int(20 * P):int(45 * P)].mean(axis=0)
        wh.append(dict(x_profile=[round(float(v), 1) for v in prof_x[::2]], x0=xc - 10, step=2 / P))
    out['wheel_profiles'] = wh
    return out


def main():
    out_dir = sys.argv[1]
    os.makedirs(out_dir, exist_ok=True)
    rgb = np.asarray(Image.open(SRC).convert('RGB'))
    g = cv2.GaussianBlur(rgb.astype(np.float32).mean(axis=2), (0, 0), 1.0)
    pts = gap_points(g)
    fr = front_points(g, pts)
    uc, vc = 1320.0, 1000.0
    h, x0, rms_gap, rms_front = fit_frame(pts, fr, uc, vc)
    Hm = np.array([[h[0], h[1], h[2]], [h[3], h[4], h[5]], [h[6], h[7], 1.0]])
    # origin: the left cheek's outer face (front corner, rows over the keys) and the hinge line
    Hi = np.linalg.inv(Hm)

    def to_img(X, Y):
        w = Hi[2, 0] * X + Hi[2, 1] * Y + Hi[2, 2]
        return (Hi[0, 0] * X + Hi[0, 1] * Y + Hi[0, 2]) / w, (Hi[1, 0] * X + Hi[1, 1] * Y + Hi[1, 2]) / w
    # coarse resample to find the origin
    def resample(dx, dy):
        W, Hh = int(X_MAX * P), int(Y_MAX * P)
        XX, YY = np.meshgrid((np.arange(W) + 0.5) / P - dx, (np.arange(Hh) + 0.5) / P - dy)
        mx, my = to_img(XX, YY)
        return cv2.remap(rgb, mx.astype(np.float32), my.astype(np.float32), cv2.INTER_CUBIC,
                         borderMode=cv2.BORDER_CONSTANT, borderValue=(255, 255, 255))

    def mkimg(a):
        im = L.Img(a)
        im.warm = cv2.GaussianBlur(im.rgb[..., 0] - im.rgb[..., 2], (0, 0), 1.0)
        im.gray_s = cv2.GaussianBlur(im.gray, (0, 0), 0.8)
        return im
    # first pass: frame x0 = -x0_keys + 100, y front = 0 -> place it roughly, then find cheek and hinge
    dx, dy = 100.0 - x0, 220.0
    im0 = mkimg(resample(dx, dy))
    lo, sd, n = median_edge(lambda y: row_edge(im0, y, 2, 30, -1, ch='g'), np.linspace(176, 212, 10))
    X_K0_tmp = x0 + dx
    xs = np.linspace(X_K0_tmp + 5, X_K0_tmp + 26 * PITCH - 5, 40)
    hy, hsd, hn = median_edge(lambda x: col_edge(im0, x, 0.2, 14, +1, ch='w'), xs)
    dx2, dy2 = dx - lo, dy - hy
    img = mkimg(resample(dx2, dy2))
    Image.fromarray(img.rgb.astype(np.uint8)).save(os.path.join(out_dir, 'deck_rect.png'))
    X_K0 = x0 + dx2
    res = dict(source=os.path.relpath(SRC, C.MACHINE), pitch_mm=PITCH, first_key_x=X_K0,
               fit=dict(rms_gap_mm=rms_gap, rms_front_mm=rms_front, n_gap_points=int(sum(len(a) for a in pts.values())),
                        n_front_points=int(len(fr))),
               homography_photo_to_deck=dict(H=Hm.tolist(), shift_mm=[dx2, dy2]))
    res['origin'] = dict(cheek_left_outer_sd=sd, cheek_left_outer_n=n, hinge_sd=hsd, hinge_n=hn,
                         note='x = 0 and y = 0 by definition: the left cheek outer face over the keys, the name board rear edge (median over the keyboard width)')
    res['keys'] = keys(img, X_K0)
    res['wood'] = wood_and_case(img, X_K0)
    res['left_panel'] = left_panel(img)
    # colours
    def med(box):
        return np.median(img.rgb[int(box[1] * P):int(box[3] * P), int(box[0] * P):int(box[2] * P)].reshape(-1, 3), axis=0).tolist()
    res['colours'] = dict(walnut=med((120, 20, 560, 70)), key_white=med((100, 180, 110, 205)),
                          key_black=med((104, 100, 114, 140)), lh_plate=med((20, 165, 30, 185)))
    json.dump(res, open(os.path.join(out_dir, 'deck_measured.json'), 'w'), indent=1, default=float)
    k = res['keys']
    print('fit: gap rms %.3f mm (%d pts), front rms %.3f mm' % (rms_gap, res['fit']['n_gap_points'], rms_front))
    print('first white key x %.2f, last key right edge %.2f' % (X_K0, X_K0 + 26 * PITCH))
    print('white fronts', np.round([w['front'] for w in k['white']], 2).tolist(), 'gap w %.2f' % k['gap_w'])
    for bk in k['black']:
        print('black n%2d pc%2d L %.2f R %.2f w %.2f off %+.3f front %.2f rear %.2f' % (
            bk['midi_index'], bk['pc'], bk['left'], bk['right'], bk['right'] - bk['left'], bk['offset'], bk['front'], bk['rear']))
    for kk, v in res['wood'].items():
        if kk != 'nameplate_ink':
            print(kk, v)
    for kk, v in res['left_panel'].items():
        if kk != 'wheel_profiles':
            print(kk, v)
    print('colours', {a: C.hexc(b) for a, b in res['colours'].items()})


if __name__ == '__main__':
    main()

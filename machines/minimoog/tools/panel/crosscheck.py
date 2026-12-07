#!/usr/bin/env python3
"""Cross-check the Minimoog master and its measurements on other photos (docs/panel.md, "Cross-check").

Usage: crosscheck.py MASTER_RECT_PNG MEASURED_JSON OUT_DIR [NAME ...]

NAME is a key of mm_common.CROSS (default: all).  Each photo is mapped onto the rectified master
(registration as for the TR-909, tools/panel in machines/tr909):
  1. SIFT key points on the photo and on the master (grey, the master at 0.6 x), Lowe's ratio test
     (0.75), a RANSAC homography (0.6 mm);
  2. dense refinement, three times: the photo resampled into the master frame; on a 3 mm grid of
     8 x 8 mm patches over the print, the shift between master and photo by phase correlation.
     Patches near a knob, rocker, lamp or the jack are left out (raised parts lean with each
     camera), and so are patches without detail in both directions.  The mapping is refitted to
     the shifted points: a homography (RANSAC 0.4, then 0.2 mm), and in the last round a two-term
     radial lens distortion about the photo's centre with it.
The mapping holds for the panel plane; the wood trim strip's front face is within a few mm of it.

Then, on each photo resampled into the frame (OUT_DIR/reg_NAME.png, 8 px/mm):
  * every element measured.json has is measured the same way (tick-ring centres, legend ink boxes,
    divider x, the LOUDNESS line, rocker colour blobs, lamps, jack) and compared with the master;
  * what the master does not show: the trim strip (its ends, top and bottom edges, the screws in
    it), the end plates' outer edges and the hinge under the faceplate, measured where the photo
    shows them.  The ratio faceplate / trim strip fixes the scale (mm_common.FP_RATIO), the trim's
    bottom edge the faceplate's visible top (FP_VIS_H).
OUT_DIR/crosscheck.json holds the mappings, residuals, element differences and the extras."""
import json, math, os, sys
import numpy as np
import cv2
from PIL import Image
from scipy.optimize import least_squares

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mm_common as C
import measure_lib as L
from measure_lib import P

PATCH = 64      # px (8 mm)
STEP = 24       # px (3 mm)
WIN = cv2.createHanningWindow((PATCH, PATCH), cv2.CV_32F)


def gray(rgb):
    return cv2.cvtColor(rgb, cv2.COLOR_RGB2GRAY).astype(np.float32)


def sift_h(photo_g, master_g, scale=0.6, roi=None):
    sift = cv2.SIFT_create(nfeatures=40000)
    small = cv2.resize(master_g, None, fx=scale, fy=scale, interpolation=cv2.INTER_AREA)
    pg = photo_g
    mask = None
    if roi is not None:
        mask = np.zeros(pg.shape, np.uint8)
        x0, y0, x1, y1 = roi
        mask[y0:y1, x0:x1] = 255
    kq, dq = sift.detectAndCompute(pg.astype(np.uint8), mask)
    # the master's own key points only inside the photo (its black margins would match anything)
    mvalid = cv2.erode((small > 3).astype(np.uint8) * 255, np.ones((25, 25), np.uint8))
    km, dm = sift.detectAndCompute(small.astype(np.uint8), mvalid)
    flann = cv2.FlannBasedMatcher(dict(algorithm=1, trees=5), dict(checks=128))
    pairs = flann.knnMatch(dq, dm, k=2)
    good = [a for a, b in pairs if a.distance < 0.75 * b.distance]
    # one match per master key point (a blob that matches many photo points spoils RANSAC)
    best = {}
    for gm in good:
        if gm.trainIdx not in best or gm.distance < best[gm.trainIdx].distance:
            best[gm.trainIdx] = gm
    good = list(best.values())
    pq = np.float64([kq[g.queryIdx].pt for g in good])
    pm = np.float64([km[g.trainIdx].pt for g in good]) / scale
    H, inl = cv2.findHomography(pq, pm, cv2.RANSAC, 0.6 * P, maxIters=20000, confidence=0.9999)
    return H, len(good), int(inl.sum())


def raised_mask(meas, shape):
    m = np.zeros(shape, np.uint8)
    for k, r in meas['knobs'].items():
        rad = {'small': 17.0, 'large': 21.0, 'pointer': 17.0}[r['style']]
        cv2.circle(m, (int(r['c'][0] * P), int(r['c'][1] * P)), int(rad * P), 1, -1)
        if r.get('cap_seen'):
            c = r['cap_seen']['c']
            cv2.circle(m, (int(c[0] * P), int(c[1] * P)), int(rad * P), 1, -1)
    for k, r in meas['rockers'].items():
        b = (r or {}).get('seen_bbox') or (r or {}).get('search')
        if b:
            cv2.rectangle(m, (int((b[0] - 3) * P), int((b[1] - 3) * P)), (int((b[2] + 3) * P), int((b[3] + 3) * P)), 1, -1)
    for k, r in meas['round_parts'].items():
        cv2.circle(m, (int(r['c'][0] * P), int(r['c'][1] * P)), int(11 * P), 1, -1)
    return m


def patch_grid(master_g, mask):
    H, W = master_g.shape
    gx = cv2.Sobel(master_g, cv2.CV_32F, 1, 0, ksize=3)
    gy = cv2.Sobel(master_g, cv2.CV_32F, 0, 1, ksize=3)
    pts = []
    for y in range(PATCH // 2 + 8, H - PATCH // 2 - 8, STEP):
        for x in range(PATCH // 2 + 8, W - PATCH // 2 - 8, STEP):
            sl = np.s_[y - PATCH // 2:y + PATCH // 2, x - PATCH // 2:x + PATCH // 2]
            if mask[sl].any() or master_g[sl].min() < 1:
                continue
            a, b, c = (gx[sl] ** 2).mean(), (gy[sl] ** 2).mean(), (gx[sl] * gy[sl]).mean()
            lmin = 0.5 * ((a + b) - np.sqrt((a - b) ** 2 + 4 * c * c))
            if lmin < 60.0:
                continue
            pts.append((x, y))
    return np.array(pts, np.float64)


def shifts(ref_g, img_g, pts):
    out = []
    for x, y in pts:
        x, y = int(x), int(y)
        a = ref_g[y - PATCH // 2:y + PATCH // 2, x - PATCH // 2:x + PATCH // 2]
        b = img_g[y - PATCH // 2:y + PATCH // 2, x - PATCH // 2:x + PATCH // 2]
        if b.std() < 4:
            out.append((np.nan, np.nan, 0.0))
            continue
        (dx, dy), resp = cv2.phaseCorrelate(a - a.mean(), b - b.mean(), WIN)
        out.append((dx, dy, resp))
    return np.array(out)


class Mapping:
    """Photo px -> frame px (8 px/mm): an optional radial lens term about the photo's centre, then a
    homography."""

    def __init__(self, H, size, k=(0.0, 0.0)):
        self.H = np.asarray(H, np.float64)
        self.c = np.array([size[0] / 2, size[1] / 2])
        self.R = float(np.hypot(*size) / 2)
        self.k = np.asarray(k, np.float64)

    def undistort(self, q):
        v = (q - self.c) / self.R
        r2 = np.sum(v * v, axis=1, keepdims=True)
        return self.c + (q - self.c) * (1 + self.k[0] * r2 + self.k[1] * r2 * r2)

    def distort(self, u):
        q = u.copy()
        for _ in range(6):
            v = (q - self.c) / self.R
            r2 = np.sum(v * v, axis=1, keepdims=True)
            q = self.c + (u - self.c) / (1 + self.k[0] * r2 + self.k[1] * r2 * r2)
        return q

    def forward(self, q):
        return cv2.perspectiveTransform(self.undistort(q).reshape(-1, 1, 2), self.H).reshape(-1, 2)

    def inverse(self, m):
        u = cv2.perspectiveTransform(m.reshape(-1, 1, 2), np.linalg.inv(self.H)).reshape(-1, 2)
        return self.distort(u)

    def warp(self, img, shape):
        Hh, Ww = shape
        X, Y = np.meshgrid(np.arange(Ww, dtype=np.float64), np.arange(Hh, dtype=np.float64))
        src = self.inverse(np.stack([X.ravel(), Y.ravel()], axis=1)).astype(np.float32)
        mx, my = src[:, 0].reshape(Hh, Ww), src[:, 1].reshape(Hh, Ww)
        return cv2.remap(img, mx, my, cv2.INTER_CUBIC, borderMode=cv2.BORDER_CONSTANT, borderValue=0)

    def to_json(self):
        return dict(H=self.H.tolist(), k=self.k.tolist(), centre=self.c.tolist(), R=self.R)


def fit_mapping(q, m, size, lens, thr_px):
    H, inl = cv2.findHomography(q, m, cv2.RANSAC, thr_px, maxIters=20000, confidence=0.9999)
    inl = inl.ravel().astype(bool)
    H, _ = cv2.findHomography(q[inl], m[inl], 0)
    M = Mapping(H, size)
    if lens:
        near = np.hypot(*(cv2.perspectiveTransform(q.reshape(-1, 1, 2), H).reshape(-1, 2) - m).T) < 1.0 * P

        def f(k):
            M.k = k
            u = M.undistort(q[near])
            Hk, _ = cv2.findHomography(u, m[near], 0)
            M.H = Hk
            return (cv2.perspectiveTransform(u.reshape(-1, 1, 2), Hk).reshape(-1, 2) - m[near]).ravel()
        sol = least_squares(f, [0.0, 0.0], loss='soft_l1', f_scale=0.2 * P)
        f(sol.x)
    res = M.forward(q) - m
    return M, inl, res


def register(rgb, ref_g, pts, lens=True):
    pg = gray(rgb)
    size = rgb.shape[1::-1]
    H, nm, ni = sift_h(pg, ref_g)
    M = Mapping(H, size)
    for it in range(3):
        warped = M.warp(pg, ref_g.shape)
        s = shifts(ref_g, warped, pts)
        inside = np.array([warped[int(y), int(x)] > 0 for x, y in pts])
        ok = (s[:, 2] > 0.25) & np.isfinite(s[:, 0]) & (np.hypot(s[:, 0], s[:, 1]) < 2.5 * P) & inside
        q = M.inverse(pts[ok] + s[ok, :2])
        M, inl, res = fit_mapping(q, pts[ok], size, lens and it == 2, 0.2 * P if it else 0.4 * P)
    good = np.hypot(res[:, 0], res[:, 1]) < 1.0 * P
    e = np.hypot(res[good, 0], res[good, 1]) / P
    st = dict(sift_matches=nm, sift_inliers=ni, patches=int(ok.sum()), lens_k=M.k.tolist(),
              residual_mm=dict(rms=round(float(np.sqrt(np.mean(e ** 2))), 3), median=round(float(np.median(e)), 3),
                               p90=round(float(np.percentile(e, 90)), 3)))
    return M, st


# ------------------------------------------------------------------------------ element checks
def compare_elements(img, meas):
    """Measure the master's elements on a registered photo the same way; return differences."""
    out = dict(knobs={}, texts={}, lines={}, rockers={}, labels={}, raw={})
    R0 = {'n10': 15.0, 'tune': 15.0, 'cutoff': 15.0, 'time': 14.9, 'large': 18.0, 'range': 16.8, 'wave': 16.6}
    adopted = meas['scales']['adopted']
    rot = meas['scales']['rotation_deg']
    img.white()
    for k, r in meas['knobs'].items():
        angs = [a + rot for a in adopted[r['scale']]]
        f = L.fit_knob(img, r['c'], angs, r['R'], short=r['scale'] in ('range', 'wave'))
        if f['n'] >= 4 and f['rms'] < 0.5:
            out['knobs'][k] = dict(c=f['c'], d=[f['c'][0] - r['c'][0], f['c'][1] - r['c'][1]], n=f['n'], R=f['R'],
                                   ticks=f['ticks'])
        for lab in r['labels'] + r.get('glyphs', []):
            # every label and glyph measured on its own as well (search box as on the master), so
            # that one the master shows only in part (glare, a knob in front) can be taken from
            # the others
            key = k + ':' + lab.get('text', lab.get('glyph', '')) + '@%g' % lab['angle']
            sb = lab['search']
            if 'glyph' in lab:
                keep = lambda xs, ys: len(xs) < 900 and np.ptp(ys) < 4.5 and np.ptp(xs) < 5.0
            else:
                keep = L.label_keep(r['c'], r['scale'], lab['text'])
            raw = img.ink_bbox(sb, margin=0.2, keep=keep)
            out['raw'][key] = raw
            if lab['bbox'] is None or 'glyph' in lab:
                continue
            bb = lab['bbox']
            nb = img.ink_bbox(bb, margin=0.5, keep=lambda xs, ys: len(xs) < 900)
            if nb and abs((nb[2] - nb[0]) - (bb[2] - bb[0])) < 0.6 and abs((nb[3] - nb[1]) - (bb[3] - bb[1])) < 0.6:
                out['labels'][k + ':' + lab['text'] + '@%g' % lab['angle']] = dict(
                    d=[(nb[0] + nb[2] - bb[0] - bb[2]) / 2, (nb[1] + nb[3] - bb[1] - bb[3]) / 2])
    for t, v in meas['texts'].items():
        bb = v['bbox']
        if bb is None:
            continue
        nb = img.ink_bbox(bb, margin=0.5, keep=lambda xs, ys: len(xs) < 8000)
        if nb and abs((nb[2] - nb[0]) - (bb[2] - bb[0])) < 0.6 and abs((nb[3] - nb[1]) - (bb[3] - bb[1])) < 0.6:
            out['texts'][t] = dict(bbox=nb, d=[(nb[0] + nb[2] - bb[0] - bb[2]) / 2, (nb[1] + nb[3] - bb[1] - bb[3]) / 2],
                                   size=[(nb[2] - nb[0]) - (bb[2] - bb[0]), (nb[3] - nb[1]) - (bb[3] - bb[1])])
    for lid, v in meas['lines'].items():
        if lid.startswith('div_'):
            xs = [L.vline_x(img, v['x'], y, half=1.0, hh=0.1) for y in np.arange(140, 190, 1.0)]
            xs = [x for x in xs if x is not None]
            if len(xs) > 10:
                out['lines'][lid] = dict(x=float(np.median(xs)), d=float(np.median(xs) - v['x']))
        elif lid == 'line_loudness':
            ys = [L.hline_y(img, x, v['y'], half=1.0, hw=0.1) for x in np.arange(432, 472, 1.0)]
            ys = [y for y in ys if y is not None]
            if len(ys) > 10:
                out['lines'][lid] = dict(y=float(np.median(ys)), d=float(np.median(ys) - v['y']))
    for rid, v in meas['rockers'].items():
        if not v or not v.get('seen_bbox'):
            continue
        b = v['search']
        m = colour_mask(img, v['cls'])
        X0, Y0, X1, Y1 = int(b[0] * P), int(b[1] * P), int(b[2] * P), int(b[3] * P)
        sub = m[Y0:Y1, X0:X1]
        n, lab, st, cen = cv2.connectedComponentsWithStats(sub, 8)
        if n < 2:
            continue
        i = 1 + int(np.argmax(st[1:, 4]))
        mm = cv2.morphologyEx((lab == i).astype(np.uint8), cv2.MORPH_CLOSE, np.ones((5, 5), np.uint8))
        colsum, rowsum = mm.sum(axis=0), mm.sum(axis=1)
        cx = np.nonzero(colsum > 0.4 * colsum.max())[0]
        cy = np.nonzero(rowsum > 0.4 * rowsum.max())[0]
        core = [b[0] + cx.min() / P, b[1] + cy.min() / P, b[0] + (cx.max() + 1) / P, b[1] + (cy.max() + 1) / P]
        out['rockers'][rid] = dict(core_bbox=core)
    return out


def colour_mask(img, cls):
    r, g, b = img.rgb[..., 0], img.rgb[..., 1], img.rgb[..., 2]
    if cls == 'orange':
        return ((r > 110) & (r - b > 50) & (r - g > 30)).astype(np.uint8)
    if cls == 'blue':
        # light sky blue on some units, grey-green (teal) on others
        return (((b > 70) & (b - r > 30) & (b >= g - 5)) | ((g > 70) & (g - r > 20) & (b - r > 10))).astype(np.uint8)
    raise ValueError(cls)


# ------------------------------------------------------------------------------ the trim and edges
MX, MY = 25.0, 20.0      # margins of the wide registered image (mm): frame x = image x - MX


def step_pos(prof, sign, lo, hi):
    """Sub-sample position of the strongest step of the given sign in prof[lo:hi] (index units)."""
    lo, hi = max(1, int(lo)), min(len(prof) - 2, int(hi))
    d = np.diff(prof[lo:hi + 1]) * sign
    if len(d) < 3:
        return None, 0.0
    i = int(np.argmax(d))
    return lo + L.subpix(d, i) + 1.0, float(d[i])


def trim_and_edges(wide, meas):
    """The wood trim strip, the screws in it, the end plates and the hinge, on the wide registered
    image (frame mm = image mm - (MX, MY))."""
    rgb = wide.rgb
    warm = cv2.GaussianBlur(rgb[..., 0] - rgb[..., 2], (0, 0), 1.0)
    g = cv2.GaussianBlur(wide.gray, (0, 0), 1.0)
    valid = wide.gray > 2
    out = {}
    # trim bottom edge: warm wood above, the faceplate below; per column every 2 mm
    pts = []
    for x in np.arange(20.0, 670.0, 2.0):
        X = int((x + MX) * P)
        if not valid[int((MY + 50) * P), X]:
            continue
        prof = warm[:, X - 3:X + 4].mean(axis=1)
        y, s = step_pos(prof, -1, (MY + 15) * P, (MY + 45) * P)
        if y is None or s < 6:
            continue
        pts.append((x, y / P - MY))
    if len(pts) > 15:
        a = np.array(pts)
        keep = np.ones(len(a), bool)
        for _ in range(3):
            fit = np.polyfit(a[keep, 0], a[keep, 1], 1)
            r = a[:, 1] - np.polyval(fit, a[:, 0])
            keep = np.abs(r) < max(0.5, 2.5 * r[keep].std())
        out['trim_bottom'] = dict(y_at_340=float(np.polyval(fit, 340.0)), slope=float(fit[0]), n=int(keep.sum()),
                                  sd=float(r[keep].std()), x_range=[float(a[keep, 0].min()), float(a[keep, 0].max())])
        yb = out['trim_bottom']['y_at_340']
        # trim top edge: the step into the wood going down, 15-45 mm above the bottom edge
        tops = []
        for x in np.arange(20.0, 670.0, 2.0):
            X = int((x + MX) * P)
            if not valid[int((MY + yb - 20) * P), X]:
                continue
            prof = warm[:, X - 3:X + 4].mean(axis=1)
            yb_x = np.polyval(fit, x)
            y, s = step_pos(prof, +1, (MY + yb_x - 45) * P, (MY + yb_x - 15) * P)
            if y is None or s < 6:
                continue
            tops.append((x, y / P - MY))
        if tops:
            t = np.array(tops)
            h = np.array([np.polyval(fit, x) - y for x, y in tops])
            out['trim_top'] = dict(height_median=float(np.median(h)), height_sd=float(np.std(h)), n=len(h),
                                   y_at_340=float(yb - np.median(h)))
        H = out.get('trim_top', {}).get('height_median', 30.0)
        # trim ends: along rows at 25-75 % of the strip's height, the strongest step of gray or
        # warmth (either sign: the background beside the strip differs from photo to photo) within
        # 4 mm of where the frame puts the ends (0 and TRIM_W); the median over the rows
        ends = {}
        for side, xe in (('left', 0.0), ('right', C.TRIM_W)):
            vals = []
            for frac in np.linspace(0.25, 0.75, 11):
                Y = int((MY + yb - frac * H) * P)
                a0, a1 = int((MX + xe - 4.0) * P), int((MX + xe + 4.0) * P)
                if a0 < 1 or a1 >= g.shape[1] - 1 or not valid[Y, a0:a1].all():
                    continue
                sig = g[Y - 3:Y + 4, a0:a1].mean(axis=0) + 2.0 * warm[Y - 3:Y + 4, a0:a1].mean(axis=0)
                d = np.abs(np.diff(sig))
                i = int(np.argmax(d))
                vals.append((a0 + L.subpix(d, i) + 1.0) / P - MX)
            if vals:
                ends[side] = dict(x=float(np.median(vals)), sd=float(np.std(vals)), n=len(vals))
        out['trim_ends'] = ends
        # screws: small dark round blobs in the strip
        y0, y1 = yb - H + 2.0, yb - 0.8
        Y0, Y1 = int((MY + y0) * P), int((MY + y1) * P)
        sub = wide.gray[Y0:Y1, :]
        local = cv2.GaussianBlur(sub, (0, 0), 8)
        dark = ((local - sub) > 0.45 * np.median(sub)).astype(np.uint8)
        dark = cv2.morphologyEx(dark, cv2.MORPH_OPEN, np.ones((3, 3), np.uint8))
        n, lab, st, cen = cv2.connectedComponentsWithStats(dark, 8)
        screws = []
        for i in range(1, n):
            w_, h_ = st[i, 2], st[i, 3]
            d_ = 2 * math.sqrt(st[i, 4] / math.pi) / P
            if 1.0 <= d_ <= 4.0 and 0.6 < w_ / max(1, h_) < 1.7 and st[i, 4] > 0.6 * w_ * h_:
                cx, cy = cen[i]
                x_mm = cx / P - MX
                if 5 < x_mm < 685:
                    screws.append(dict(c=[float(x_mm), float(y0 + cy / P)], d=float(2 * math.sqrt(st[i, 4] / math.pi) / P),
                                       wh=[float(w_ / P), float(h_ / P)]))
        out['screw_candidates'] = screws
        # the trim's colour (median over the strip's middle band, clear of the screws)
        band = rgb[int((MY + yb - 0.7 * H) * P):int((MY + yb - 0.3 * H) * P), int((MX + 60) * P):int((MX + 630) * P)].reshape(-1, 3)
        band = band[band.mean(axis=1) > 3]
        if len(band):
            out['trim_rgb'] = np.median(band, axis=0).tolist()
    # screws in the trim: the strongest dark blob near each of the four places they sit (x about 40,
    # 244, 447, 649), at the screw head's scale
    sc = []
    for xe in (40.6, 242.0, 443.6, 645.0):
        X0, Y0 = int((xe - 10 + MX) * P), int((5 + MY) * P)
        sub = wide.gray[Y0:Y0 + int(26 * P), X0:X0 + int(20 * P)]
        if sub.size == 0 or (sub < 3).mean() > 0.2:
            sc.append(None)
            continue
        bg = cv2.GaussianBlur(sub, (0, 0), 10)
        dd = cv2.GaussianBlur(bg - sub, (0, 0), 4)
        i = np.unravel_index(np.argmax(dd), dd.shape)
        sc.append([float(xe - 10 + i[1] / P), float(5 + i[0] / P), float(dd[i])])
    out['screws'] = sc
    # end plates and side edges: gray profiles across each side at a few heights (frame x)
    for side, xa, xb in (('left', -12.0, 22.0), ('right', 667.0, 701.0)):
        rows = {}
        for y in (50.0, 90.0, 130.0, 170.0):
            Y = int((MY + y) * P)
            if not valid[Y, int((MX + (xa + xb) / 2) * P)]:
                continue
            pr = g[Y - 8:Y + 9, int((MX + xa) * P):int((MX + xb) * P)].mean(axis=0)
            rows[str(y)] = [round(float(v), 1) for v in pr[::2]]
        out['side_profile_' + side] = dict(x0=xa, step_mm=2 / P, rows=rows)
    # under the faceplate's bottom edge: the hinge
    yb = meas['faceplate']['bottom_y']
    cols = {}
    for x in (150.0, 300.0, 450.0, 600.0):
        X = int((MX + x) * P)
        if not valid[int((MY + yb) * P), X]:
            continue
        pr = g[int((MY + yb - 4) * P):int((MY + yb + 16) * P), X - 40:X + 41].mean(axis=1)
        cols[str(x)] = [round(float(v), 1) for v in pr[::2]]
    out['below_bottom_profile'] = dict(y0=yb - 4, step_mm=2 / P, cols=cols)
    # end plates' colour (frame x 5-9.5 and 680-684), faceplate ground
    for side, (xa, xb) in (('left', (5.5, 9.3)), ('right', (680.3, 683.3))):
        band = rgb[int((MY + 60) * P):int((MY + 180) * P), int((MX + xa) * P):int((MX + xb) * P)].reshape(-1, 3)
        band = band[band.mean(axis=1) > 3]
        if len(band):
            out['endplate_rgb_' + side] = np.median(band, axis=0).tolist()
    band = rgb[int((MY + 160) * P):int((MY + 172) * P), int((MX + 140) * P):int((MX + 400) * P)].reshape(-1, 3)
    band = band[band.mean(axis=1) > 3]
    if len(band):
        out['faceplate_rgb'] = np.percentile(band, 40, axis=0).tolist()
    return out


def main():
    master_png, meas_json, out_dir = sys.argv[1:4]
    names = sys.argv[4:] or list(C.CROSS)
    os.makedirs(out_dir, exist_ok=True)
    meas = json.load(open(meas_json))
    master = np.asarray(Image.open(master_png).convert('RGB'))
    ref_g = gray(master)
    mask = raised_mask(meas, ref_g.shape)
    pts = patch_grid(ref_g, mask)
    print('patches', len(pts))
    report = {}
    old = {}
    pj = os.path.join(out_dir, 'crosscheck.json')
    if os.path.exists(pj):
        old = json.load(open(pj))
    for name in names:
        path = C.CROSS[name]
        rgb = np.asarray(Image.open(path).convert('RGB'))
        M, st = register(rgb, ref_g, pts, lens=True)
        print(name, st)
        W, H = int(round(C.PANEL_W * P)), int(round(C.PANEL_H * P))
        reg = np.dstack([M.warp(np.ascontiguousarray(rgb[..., i]).astype(np.float32), (H, W)) for i in range(3)])
        reg = np.clip(reg, 0, 255).astype(np.uint8)
        Image.fromarray(reg).save(os.path.join(out_dir, 'reg_%s.png' % name))
        img = L.Img(reg)
        cmp = compare_elements(img, meas)
        T = np.array([[1, 0, MX * P], [0, 1, MY * P], [0, 0, 1.0]])
        Mw = Mapping(T @ M.H, rgb.shape[1::-1], M.k)
        Ww, Hw = int(round((C.PANEL_W + 2 * MX) * P)), int(round((C.PANEL_H + MY + 15) * P))
        wide = np.dstack([Mw.warp(np.ascontiguousarray(rgb[..., i]).astype(np.float32), (Hw, Ww)) for i in range(3)])
        wide = np.clip(wide, 0, 255).astype(np.uint8)
        Image.fromarray(wide).save(os.path.join(out_dir, 'wide_%s.png' % name))
        extra = trim_and_edges(L.Img(wide), meas)
        # the photo's own scale: px per mm of the master frame at the panel's centre
        e = 5.0
        q = M.inverse(np.array([[344 * P - e * P, 110 * P], [344 * P + e * P, 110 * P]]))
        ppm = float(np.hypot(*(q[1] - q[0])) / (2 * e))
        report[name] = dict(photo=os.path.relpath(path, C.MACHINE), size=list(rgb.shape[1::-1]), mapping=M.to_json(),
                            registration=st, px_per_mm=round(ppm, 3), elements=cmp, extras=extra)
        for grp in ('knobs', 'texts', 'labels'):
            d = np.array([v['d'] for v in cmp[grp].values()]) if cmp[grp] else np.zeros((0, 2))
            if len(d):
                print('   %-7s n=%3d  rms x %.3f y %.3f  mean (%.3f, %.3f)' % (grp, len(d), *np.sqrt((d ** 2).mean(0)), *d.mean(0)))
        for k in ('trim_bottom', 'trim_top'):
            print('   ', k, extra.get(k))
        print('    trim ends', {k: (round(v['x'], 2), round(v['sd'], 2)) for k, v in extra.get('trim_ends', {}).items()})
        print('    screws', extra.get('screws'), ' trim', extra.get('trim_rgb') and C.hexc(extra['trim_rgb']),
              ' plates', [C.hexc(extra[k]) for k in ('endplate_rgb_left', 'endplate_rgb_right') if k in extra],
              ' faceplate', extra.get('faceplate_rgb') and C.hexc(extra['faceplate_rgb']))
    old.update(report)
    json.dump(old, open(pj, 'w'), indent=1, default=float)


if __name__ == '__main__':
    main()

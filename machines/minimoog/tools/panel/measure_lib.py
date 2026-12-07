"""Measurement helpers on an image resampled into the panel frame (8 px/mm, mm coordinates).

The Minimoog's print is white (cream on old units) on black, so "ink" here is bright, unsaturated
pixels; the threshold is the 50 % level between the local ground and the ink.  Every function takes
and returns millimetres in the panel frame."""
import math
import numpy as np
import cv2
from PIL import Image
from scipy.optimize import least_squares

P = 8.0

# Printed scales (angles in degrees from 12 o'clock, clockwise positive).  The tick angles of the
# regular scales and of the pointer-knob detents are design values the master confirms
# (measure_panel.py prints the residuals); the time scale's are irregular and come from the reissue
# drawing (Moog's vector line art), checked on the master.
SCALES = {
    'n10': dict(ticks=[-150 + 30 * k for k in range(11)],
                labels=[('0', -150), ('2', -90), ('4', -30), ('6', 30), ('8', 90), ('10', 150)]),
    'tune': dict(ticks=[-150 + 30 * k for k in range(11)],
                 labels=[('-2', -120), ('-1', -60), ('0', 0), ('1', 60), ('2', 120)]),
    'cutoff': dict(ticks=[-150 + 30 * k for k in range(11)],
                   labels=[('-4', -120), ('-2', -60), ('0', 0), ('2', 60), ('4', 120)]),
    'time': dict(ticks=[-145, -115, -102.75, -90, -60, -30, 0, 30, 48, 65, 85, 105, 145],
                 labels=[('10', -115), ('200', -90), ('600', -30), ('1', 30), ('5', 65), ('10', 105)]),
    'large': dict(ticks=[-160 + 20 * k for k in range(17)],
                  labels=[('-7', -140), ('-5', -100), ('-3', -60), ('-1', -20), ('1', 20), ('3', 60), ('5', 100),
                          ('7', 140)], long=[0]),
    'range': dict(ticks=[-75, -45, -15, 15, 45, 75],
                  labels=[('LO', -75), ("32'", -45), ("16'", -15), ("8'", 15), ("4'", 45), ("2'", 75)]),
    'wave': dict(ticks=[-75, -45, -15, 15, 45, 75], labels=[]),
}


LABEL_R = {'n10': 18.9, 'tune': 18.9, 'cutoff': 18.9, 'time': 18.6, 'large': 22.2, 'range': 20.3}


def label_keep(c, scale, text):
    """Component filter for a scale numeral round the knob centre c: outside the ticks, not a long
    stroke; for the time scale's 200, outside the dash its tick runs into."""
    rl = LABEL_R.get(scale, 19.0)
    rmin = 17.9 if (scale == 'time' and text == '200') else rl - 3.3

    def keep(xs, ys):
        rr = np.hypot(xs.mean() - c[0], ys.mean() - c[1])
        return rr > rmin and len(xs) < 900 and np.ptp(ys) < 3.6 and np.ptp(xs) < 4.0
    return keep


def unit(deg):
    a = math.radians(deg)
    return np.array([math.sin(a), -math.cos(a)])


def angle_of(dx, dy):
    return math.degrees(math.atan2(dx, -dy))


class Img:
    def __init__(self, path_or_array):
        a = np.asarray(Image.open(path_or_array).convert('RGB')) if isinstance(path_or_array, str) else path_or_array
        self.rgb = a.astype(np.float32)
        self.gray = self.rgb.mean(axis=2)
        self.sat = self.rgb.max(axis=2) - self.rgb.min(axis=2)
        self.H, self.W = self.gray.shape
        self._white = None

    def white(self, lo=None):
        """Print mask: bright and unsaturated, above the 50 % level between the local ground (a 6 mm
        median, so a textured or unevenly lit overlay is followed) and the print (the 99.3rd
        percentile over the faceplate)."""
        if self._white is None or lo is not None:
            fp = self.gray[int(35 * P):int(189 * P), int(15 * P):int(670 * P)]
            fp = fp[fp > 2]
            g8 = np.clip(self.gray, 0, 255).astype(np.uint8)
            ground = cv2.medianBlur(g8, 49).astype(np.float32)
            ink = float(np.percentile(fp, 99.3))
            self.ground, self.ink = float(np.percentile(fp, 30)), ink
            self.white_lo = 0.5 * (self.ground + ink) if lo is None else lo
            level = ground + 0.5 * (ink - ground) if lo is None else np.full_like(ground, lo)
            m = (self.gray > level) & (self.sat < 0.45 * self.gray + 10) & (self.gray > 2)
            self._white = m.astype(np.uint8)
        return self._white

    def crop(self, x0, y0, x1, y1, a=None):
        a = self.gray if a is None else a
        return a[max(0, int(round(y0 * P))):int(round(y1 * P)), max(0, int(round(x0 * P))):int(round(x1 * P))]

    def components(self, box, mask=None, min_px=4, max_px=60000):
        """Connected components of the mask in box (mm): list of (xs, ys) in mm."""
        x0, y0, x1, y1 = box
        X0, Y0 = max(0, int(round(x0 * P))), max(0, int(round(y0 * P)))
        X1, Y1 = min(self.W, int(round(x1 * P))), min(self.H, int(round(y1 * P)))
        m = (self.white() if mask is None else mask)[Y0:Y1, X0:X1]
        n, lab, st, cen = cv2.connectedComponentsWithStats(m, 8)
        out = []
        for i in range(1, n):
            if st[i, 4] < min_px or st[i, 4] > max_px:
                continue
            ys, xs = np.nonzero(lab == i)
            out.append(((xs + X0 + 0.5) / P, (ys + Y0 + 0.5) / P))
        return out

    def ink_bbox(self, box, margin=0.6, mask=None, keep=None, min_px=4):
        """Union bbox of the ink components whose centroid lies in box (mm), searching box + margin.
        keep(xs, ys) may veto a component."""
        x0, y0, x1, y1 = box
        cs = self.components((x0 - margin - 3, y0 - margin - 3, x1 + margin + 3, y1 + margin + 3), mask, min_px)
        sel = []
        for xs, ys in cs:
            cx, cy = xs.mean(), ys.mean()
            if not (x0 - margin <= cx <= x1 + margin and y0 - margin <= cy <= y1 + margin):
                continue
            if keep is not None and not keep(xs, ys):
                continue
            sel.append((xs.min() - 0.5 / P, ys.min() - 0.5 / P, xs.max() + 0.5 / P, ys.max() + 0.5 / P))
        if not sel:
            return None
        a = np.array(sel)
        return [float(a[:, 0].min()), float(a[:, 1].min()), float(a[:, 2].max()), float(a[:, 3].max())]


# ------------------------------------------------------------------------------------- knobs
def tick_candidates(img, c, rmin=9.0, rmax=24.0, mask=None):
    """Radial, elongated print strokes around c: the scale ticks."""
    cx, cy = c
    out = []
    for xs, ys in img.components((cx - rmax, cy - rmax, cx + rmax, cy + rmax), mask, 5, 900):
        mx, my = xs.mean(), ys.mean()
        rr = math.hypot(mx - cx, my - cy)
        if rr < rmin or rr > rmax or len(xs) < 5:
            continue
        cov = np.cov(np.vstack([xs, ys]))
        w, v = np.linalg.eigh(cov)
        L = math.sqrt(max(w[1], 1e-9) * 12)
        Wd = math.sqrt(max(w[0], 1e-9) * 12)
        ax = v[:, 1]
        rad = np.array([mx - cx, my - cy]) / rr
        rp = np.hypot(xs - cx, ys - cy)
        out.append(dict(m=np.array([mx, my]), ax=ax, L=L, W=Wd, radial=abs(float(ax @ rad)), xs=xs, ys=ys,
                        r_in=float(np.percentile(rp, 3)), r_out=float(np.percentile(rp, 97)),
                        ang=angle_of(mx - cx, my - cy), n=len(xs)))
    return out


def is_tick(t, R, short=False):
    """A printed tick whose outer end lies near radius R.  short: the pointer knobs' detent marks,
    of which the leaning knob often leaves only the outer end (a dot) visible."""
    if not (R - 1.6 < t['r_out'] < R + 1.4) or t['W'] > 1.6:
        return False
    if short:
        return t['L'] < 4.5 and t['r_in'] > R - 4.5
    return t['L'] / max(t['W'], 1e-6) > 2.0 and t['radial'] > 0.93 and t['L'] > 1.2


def outer_end(t, c):
    rp = np.hypot(t['xs'] - c[0], t['ys'] - c[1])
    sel = rp >= np.percentile(rp, 85)
    return np.array([t['xs'][sel].mean(), t['ys'][sel].mean()])


def fit_knob(img, c0, angs, R0, short=False, iters=6, angle_tol=7.0):
    """Centre of a printed tick ring.  Each visible tick is matched to the nearest of the scale's
    angles (angs); the fit puts every tick's outer end on c + R u(angle) (radially and tangentially)
    and, for the long ticks, its axis through c.  Returns dict(c, R, ticks=[nominal, measured angle,
    r_in, r_out, width], n, rms)."""
    c = np.array(c0, float)
    R = R0
    used = []

    def res(p):
        cx, cy, RR = p
        r = []
        for nom, t in used:
            q = outer_end(t, (cx, cy))
            u = unit(nom)
            d = q - (np.array([cx, cy]) + RR * u)
            r += [float(d @ u), float(d @ np.array([-u[1], u[0]]))]
            if not short:
                nrm = np.array([-t['ax'][1], t['ax'][0]])
                r.append(0.5 * float(nrm @ (t['m'] - [cx, cy])))
        return np.array(r)

    for it in range(iters):
        used = []
        for t in tick_candidates(img, c):
            if not is_tick(t, R, short):
                continue
            nom = min(angs, key=lambda a: abs((t['ang'] - a + 180) % 360 - 180))
            if abs((t['ang'] - nom + 180) % 360 - 180) > (angle_tol if it else 12.0):
                continue
            used.append((nom, t))
        if len(used) < 3:
            break
        sol = least_squares(res, [c[0], c[1], R], loss='soft_l1', f_scale=0.25)
        c, R = sol.x[:2], float(sol.x[2])
    rr = res([c[0], c[1], R]) if len(used) >= 3 else np.array([np.nan])
    ticks = []
    for nom, t in used:
        q = outer_end(t, c)
        ticks.append(dict(nominal=nom, angle=round(angle_of(q[0] - c[0], q[1] - c[1]), 2),
                          r_in=round(float(np.percentile(np.hypot(t['xs'] - c[0], t['ys'] - c[1]), 3)), 2),
                          r_out=round(float(np.percentile(np.hypot(t['xs'] - c[0], t['ys'] - c[1]), 97)), 2),
                          w=round(t['W'], 2)))
    return dict(c=[float(c[0]), float(c[1])], R=R, ticks=sorted(ticks, key=lambda t: t['nominal']),
                n=len(used), rms=float(np.sqrt(np.mean(rr ** 2))))


def bright_blob(img, box, thr=None, sat_max=None):
    """Centroid and equivalent diameter of the brightest large blob in box (an aluminium knob cap)."""
    sub = img.crop(*box)
    if thr is None:
        thr = max(140.0, np.percentile(sub, 97) * 0.75)
    m = (sub > thr).astype(np.uint8)
    n, lab, st, cen = cv2.connectedComponentsWithStats(m, 8)
    if n < 2:
        return None
    i = 1 + int(np.argmax(st[1:, 4]))
    ys, xs = np.nonzero(lab == i)
    x0, y0 = box[0], box[1]
    return dict(c=[float(x0 + (xs.mean() + 0.5) / P), float(y0 + (ys.mean() + 0.5) / P)],
                d=float(2 * math.sqrt(len(xs) / math.pi) / P),
                bbox=[float(x0 + xs.min() / P), float(y0 + ys.min() / P), float(x0 + (xs.max() + 1) / P),
                      float(y0 + (ys.max() + 1) / P)])


def subpix(v, i):
    if 0 < i < len(v) - 1:
        a, b, c = v[i - 1], v[i], v[i + 1]
        d = a - 2 * b + c
        if d:
            return i + 0.5 * (a - c) / d
    return float(i)


def vline_x(img, x_est, y, half=1.2, hh=0.4):
    """Sub-pixel x of a thin bright vertical line near x_est at height y."""
    a, b = int((x_est - half) * P), int((x_est + half) * P)
    row = img.gray[int((y - hh) * P):int((y + hh) * P) + 1, a:b].mean(axis=0)
    i = int(np.argmax(row))
    if i <= 1 or i >= len(row) - 2 or row[i] - np.median(row) < 35:
        return None
    return float((a + subpix(row, i) + 0.5) / P)


def hline_y(img, x, y_est, half=1.2, hw=0.4, contrast=35):
    a, b = int((y_est - half) * P), int((y_est + half) * P)
    col = img.gray[a:b, int((x - hw) * P):int((x + hw) * P) + 1].mean(axis=1)
    i = int(np.argmax(col))
    if i <= 1 or i >= len(col) - 2 or col[i] - np.median(col) < contrast:
        return None
    return float((a + subpix(col, i) + 0.5) / P)


def line_width(img, x, y, vertical=True, half=1.2):
    """FWHM of a bright line (mm)."""
    if vertical:
        prof = img.gray[int((y - 0.4) * P):int((y + 0.4) * P) + 1, int((x - half) * P):int((x + half) * P)].mean(axis=0)
    else:
        prof = img.gray[int((y - half) * P):int((y + half) * P), int((x - 0.4) * P):int((x + 0.4) * P) + 1].mean(axis=1)
    base = np.median(prof)
    pk = prof.max()
    above = np.nonzero(prof > base + 0.5 * (pk - base))[0]
    return float((above.max() - above.min() + 1) / P) if len(above) else None


def edge(img, along, at, est, sign, half=1.5, hw=0.5, vertical=True, thr=10):
    """Sub-pixel position of the strongest step near est.  vertical=True: a vertical edge (x) at
    height `at`; sign +1 = dark -> bright going right (or down)."""
    if vertical:
        a, b = int((est - half) * P), int((est + half) * P)
        prof = img.gray[int((at - hw) * P):int((at + hw) * P) + 1, a:b].mean(axis=0)
    else:
        a, b = int((est - half) * P), int((est + half) * P)
        prof = img.gray[a:b, int((at - hw) * P):int((at + hw) * P) + 1].mean(axis=1)
    d = np.diff(cv2.GaussianBlur(prof.reshape(1, -1), (0, 0), 0.8).ravel()) * sign
    i = int(np.argmax(d))
    if d[i] < thr or i in (0, len(d) - 1):
        return None
    return float((a + subpix(d, i) + 1.0) / P)

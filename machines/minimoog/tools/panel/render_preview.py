#!/usr/bin/env python3
"""Draw docs/panel.json with Pillow, alone and over the rectified photos, for checking by eye.

Usage: render_preview.py PANEL_JSON OUT_DIR [--ppmm 4] [--master MASTER_RECT_PNG] [--deck DECK_RECT_PNG]

Writes OUT_DIR/preview.png: the panel frame drawn above the deck frame as the editor will
(frames.placement), from the JSON alone (flat colours, simple shading; brand-mark slots as boxes).
With --master / --deck it also writes overlay_panel.jpg and overlay_deck.jpg: the photo resampled
into the frame with every element's outline over it (texts cyan, knobs and their ticks green,
rockers and regions yellow, lines and keys magenta), at 8 px/mm.  The overlays show the photos:
keep them out of the repo."""
import collections, json, math, os, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont

FUTURA = '/System/Library/Fonts/Supplemental/Futura.ttc'
HELV = '/System/Library/Fonts/Helvetica.ttc'
SS = 3


def hexrgb(h):
    h = h.lstrip('#')
    return tuple(int(h[i:i + 2], 16) for i in (0, 2, 4))


def font_for(name, px):
    n = (name or '').lower()
    try:
        if 'futura' in n or True:
            return ImageFont.truetype(FUTURA, px, index=2 if 'bold' in n else 0)
    except OSError:
        return ImageFont.truetype(HELV, px, index=1 if 'bold' in n else 0)


class Canvas:
    def __init__(self, d, ppmm, W, H):
        self.d = d
        self.s = ppmm * SS
        self.im = Image.new('RGB', (int(round(W * self.s)), int(round(H * self.s))), (236, 236, 236))
        self.dr = ImageDraw.Draw(self.im)
        self.col = collections.defaultdict(lambda: (255, 0, 255), {k: hexrgb(v['hex']) for k, v in d['colours'].items()})
        self.ox, self.oy = 0.0, 0.0

    def p(self, x, y):
        return ((x + self.ox) * self.s, (y + self.oy) * self.s)

    def box(self, b):
        return [(b[0] + self.ox) * self.s, (b[1] + self.oy) * self.s, (b[2] + self.ox) * self.s, (b[3] + self.oy) * self.s]

    def rrect(self, b, colour, r=0.0, outline=None, width=0, corners=None):
        self.dr.rounded_rectangle(self.box(b), radius=r * self.s, fill=colour, outline=outline, width=int(width), corners=corners)

    def circle(self, c, d, fill=None, outline=None, width=0):
        r = d / 2
        self.dr.ellipse(self.box([c[0] - r, c[1] - r, c[0] + r, c[1] + r]), fill=fill, outline=outline, width=int(width))

    def line(self, pts, colour, w):
        self.dr.line([self.p(x, y) for x, y in pts], fill=colour, width=max(1, int(round(w * self.s))), joint='curve')

    def text(self, e):
        b = e['bbox']
        label = e['label']
        f = font_for(e.get('font'), 200)
        ref = 'x' if label.islower() else 'H'
        cb = f.getbbox(ref)
        size = max(4, int(round(200 * (b[3] - b[1]) * self.s / (cb[3] - cb[1]))))
        f = font_for(e.get('font'), size)
        tb = f.getbbox(label)
        tw, th = tb[2] - tb[0], tb[3] - tb[1]
        if tw <= 0 or th <= 0:
            return
        tmp = Image.new('L', (tw + 4, th + 4), 0)
        ImageDraw.Draw(tmp).text((2 - tb[0], 2 - tb[1]), label, font=f, fill=255)
        bw, bh = (b[2] - b[0]) * self.s, (b[3] - b[1]) * self.s
        tmp = tmp.resize((max(1, int(round(bw))), max(1, int(round(bh)))), Image.LANCZOS)
        X, Y = self.p(b[0], b[1])
        self.im.paste(Image.new('RGB', tmp.size, self.col[e['colour']]), (int(round(X)), int(round(Y))), tmp)

    # ------------------------------------------------------------------------- element types
    def knob(self, e):
        c = self.col
        x, y = e['x'], e['y']
        sc = e['scale']
        long_at = sc.get('long_at_deg', [])
        for a in sc['angles_deg']:
            ro = sc.get('r_outer_long', sc['r_outer']) if any(abs(a - l) < 0.05 for l in long_at) else sc['r_outer']
            u = (math.sin(math.radians(a)), -math.cos(math.radians(a)))
            self.line([(x + u[0] * sc['r_inner'], y + u[1] * sc['r_inner']), (x + u[0] * ro, y + u[1] * ro)], c['print_white'], sc['tick_w'])
        # skirt with flutes, then the cap
        self.circle((x, y), e['base_d'], fill=c['knob'])
        nfl = 12
        for i in range(nfl):
            a = 2 * math.pi * i / nfl
            r = e['base_d'] / 2 - 0.6
            self.circle((x + r * math.cos(a), y + r * math.sin(a)), 1.4, fill=c['knob_shade'])
        if e['knob_style'] == 'pointer':
            pt = e['pointer']
            a0 = math.radians(e['rotation']['detents_deg'][0])
            u = (math.sin(a0), -math.cos(a0))
            n = (-u[1], u[0])
            tip = (x + u[0] * pt['length'], y + u[1] * pt['length'])
            pts = [(x + n[0] * pt['root_w'] / 2, y + n[1] * pt['root_w'] / 2), (tip[0] + n[0] * pt['tip_w'] / 2, tip[1] + n[1] * pt['tip_w'] / 2),
                   (tip[0] - n[0] * pt['tip_w'] / 2, tip[1] - n[1] * pt['tip_w'] / 2), (x - n[0] * pt['root_w'] / 2, y - n[1] * pt['root_w'] / 2)]
            self.dr.polygon([self.p(*q) for q in pts], fill=c['knob'])
            ix = e['index']
            self.line([(x + u[0] * ix['r0'], y + u[1] * ix['r0']), (x + u[0] * ix['r1'], y + u[1] * ix['r1'])], c['knob_index'], ix['w'])
        self.circle((x, y), e['knob_d'], fill=c['knob_cap'])
        self.circle((x, y), e['knob_d'] * 0.55, fill=tuple(int(v * 0.93) for v in c['knob_cap']))
        if e['knob_style'] != 'pointer':
            ix = e['index']
            a = math.radians(e['rotation']['min_deg'])
            self.circle((x + ix['r'] * math.sin(a), y - ix['r'] * math.cos(a)), ix['d'], fill=c['knob_index'])

    def rocker(self, e):
        c = self.col
        b = e['bbox']
        base = c[e['colour']]
        fc = c[e['frame_colour']] if 'frame_colour' in e else (12, 12, 12)
        self.rrect([b[0] - 0.8, b[1] - 0.8, b[2] + 0.8, b[3] + 0.8], fc, 0.8)
        self.rrect(b, base, 0.6)
        sp = e.get('split', 0.5)
        dark = tuple(int(v * 0.78) for v in base)
        if e['orientation'] == 'h':
            xs = b[0] + sp * (b[2] - b[0])
            # off: the ON end stands up (lighter), the other end pressed (darker)
            self.rrect([b[0], b[1], xs, b[3]] if e['on_side'] == 'right' else [xs, b[1], b[2], b[3]], dark, 0.6)
        else:
            ys = b[1] + sp * (b[3] - b[1])
            self.rrect([b[0], ys, b[2], b[3]] if e['on_side'] == 'top' else [b[0], b[1], b[2], ys], dark, 0.6)

    def draw(self, els, frame):
        c = self.col
        order = ['case', 'region', 'line', 'symbol', 'text', 'logo', 'key', 'wheel', 'jack', 'led', 'rocker', 'knob']
        for t in order:
            for e in els:
                if e['type'] != t or e['frame'] != frame:
                    continue
                if t in ('case', 'region'):
                    r = e.get('corner_r', 0)
                    corners = None
                    if 'corner_r_bottom' in e:
                        r, corners = e['corner_r_bottom'], (False, False, True, True)
                    if 'corner_r_front' in e:
                        r, corners = e['corner_r_front'], (False, False, True, True)
                    if e['id'] == 'trim_strip':
                        corners = (True, True, False, False)
                    self.rrect(e['bbox'], c[e['colour']], r, corners=corners)
                elif t == 'line':
                    self.line(e['points'], c[e['colour']], e['stroke'])
                elif t == 'symbol':
                    if e['label'] == 'screw':
                        self.circle((e['x'], e['y']), e['d'], fill=c['screw'])
                        r = e['d'] * 0.32
                        self.line([(e['x'] - r, e['y']), (e['x'] + r, e['y'])], (90, 88, 85), 0.35)
                        self.line([(e['x'], e['y'] - r), (e['x'], e['y'] + r)], (90, 88, 85), 0.35)
                    else:
                        for pl in e['paths']:
                            self.line(pl, c[e['colour']], e['stroke'])
                elif t == 'text':
                    self.text(e)
                elif t == 'logo':
                    self.dr.rectangle(self.box(e['bbox']), outline=c[e['colour']], width=max(1, int(0.25 * self.s)))
                elif t == 'key':
                    pts = [self.p(x, y) for x, y in e['points']]
                    self.dr.polygon(pts, fill=c[e['colour']], outline=c['key_gap'])
                    if not e['white']:
                        b = e['bbox']
                        ti = e.get('top_inset', 2.0)
                        self.rrect([b[0] + ti, b[1], b[2] - ti, b[3] - e.get('front_bevel', 3.0)], c['key_black_top'], 0.4)
                elif t == 'wheel':
                    self.rrect(e['opening']['bbox'], c['slot'], 0.8)
                    fb = e['face']['bbox']
                    self.rrect(fb, c['wheel'], 2.5)
                    for yy in np.arange(fb[1] + 1.5, fb[3] - 1.0, 1.6):
                        self.line([(fb[0] + 0.4, yy), (fb[2] - 0.4, yy)], tuple(int(v * 0.75) for v in c['wheel']), 0.4)
                    if e['travel'].get('rest_y'):
                        ry = e['travel']['rest_y']
                        self.line([(fb[0], ry), (fb[2], ry)], (200, 200, 200), 0.5)
                elif t == 'jack':
                    self.circle((e['x'], e['y']), e['nut_d'], fill=c[e['colour']])
                    self.circle((e['x'], e['y']), e['sleeve_d'], fill=tuple(int(v * 0.8) for v in c[e['colour']]))
                    self.circle((e['x'], e['y']), e['hole_d'], fill=c[e['hole_colour']])
                elif t == 'led':
                    self.circle((e['x'], e['y']), e['bezel_d'], fill=c[e['bezel_colour']])
                    self.circle((e['x'], e['y']), e['d'], fill=c[e['colour']])
                elif t == 'rocker':
                    self.rocker(e)
                elif t == 'knob':
                    self.knob(e)

    def result(self):
        return self.im.resize((self.im.size[0] // SS, self.im.size[1] // SS), Image.LANCZOS)


def overlay(d, frame, photo_png, out):
    im = Image.open(photo_png).convert('RGB')
    dr = ImageDraw.Draw(im, 'RGBA')
    s = 8.0
    for e in d['elements']:
        if e['frame'] != frame or e['type'] in ('case',):
            continue
        t = e['type']
        if t == 'knob':
            x, y = e['x'] * s, e['y'] * s
            r = 1.0 * s
            dr.ellipse([x - r, y - r, x + r, y + r], outline=(0, 255, 0, 255), width=2)
            sc = e['scale']
            for a in sc['angles_deg']:
                u = (math.sin(math.radians(a)), -math.cos(math.radians(a)))
                dr.line([x + u[0] * sc['r_inner'] * s, y + u[1] * sc['r_inner'] * s, x + u[0] * sc['r_outer'] * s, y + u[1] * sc['r_outer'] * s],
                        fill=(0, 255, 0, 220), width=2)
            continue
        if t == 'line':
            dr.line([(x * s, y * s) for x, y in e['points']], fill=(255, 40, 200, 255), width=2)
            continue
        if t == 'key':
            pts = [(x * s, y * s) for x, y in e['points']]
            dr.line(pts + [pts[0]], fill=(255, 40, 200, 255), width=2)
            continue
        if t == 'symbol' and 'paths' in e:
            for pl in e['paths']:
                dr.line([(x * s, y * s) for x, y in pl], fill=(0, 230, 255, 255), width=2)
            continue
        if t in ('led', 'jack') or (t == 'symbol' and e['label'] == 'screw'):
            dd = e.get('bezel_d') or e.get('nut_d') or e.get('d')
            r = dd / 2 * s
            dr.ellipse([e['x'] * s - r, e['y'] * s - r, e['x'] * s + r, e['y'] * s + r], outline=(255, 220, 0, 255), width=2)
            continue
        b = [v * s for v in e['bbox']]
        col = (0, 230, 255, 255) if t == 'text' else (255, 120, 0, 255) if t == 'logo' else (255, 220, 0, 255)
        dr.rectangle(b, outline=col, width=1 if t == 'text' else 2)
        if t == 'wheel':
            dr.rectangle([v * s for v in e['face']['bbox']], outline=(255, 120, 0, 255), width=2)
    im.save(out, quality=88)
    print('overlay ->', out)


def main():
    a = sys.argv[1:]
    opt = {}
    for k in ('--ppmm', '--master', '--deck'):
        if k in a:
            i = a.index(k)
            opt[k] = a[i + 1]
            del a[i:i + 2]
    pj, out_dir = a[:2]
    ppmm = float(opt.get('--ppmm', 4))
    d = json.load(open(pj))
    fr = d['frames']
    pw, ph = fr['panel']['w'], fr['panel']['h']
    dw, dh = fr['deck']['w'], fr['deck']['h']
    x0 = fr['placement']['panel_x0_in_deck']
    margin = 6.0
    W = max(dw, pw + x0) + 2 * margin
    H = ph + dh + 2 * margin
    cv = Canvas(d, ppmm, W, H)
    cv.ox, cv.oy = margin + x0, margin
    cv.draw(d['elements'], 'panel')
    cv.ox, cv.oy = margin, margin + ph
    cv.draw(d['elements'], 'deck')
    im = cv.result()
    os.makedirs(out_dir, exist_ok=True)
    im.save(os.path.join(out_dir, 'preview.png'), optimize=True)
    print('preview ->', os.path.join(out_dir, 'preview.png'), im.size)
    if '--master' in opt:
        overlay(d, 'panel', opt['--master'], os.path.join(out_dir, 'overlay_panel.jpg'))
    if '--deck' in opt:
        overlay(d, 'deck', opt['--deck'], os.path.join(out_dir, 'overlay_deck.jpg'))


if __name__ == '__main__':
    main()

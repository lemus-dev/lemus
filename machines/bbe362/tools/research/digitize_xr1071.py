#!/usr/bin/env python3
"""Digitise the XR-1071 data sheet's Figure 2 (phase) and Figure 3 (gain) curves.

Reads the page-8 scan (pdfimages of the Exar XR-1071 data sheet, Sept 1996 Rev 1.00, page 8:
private/docs/renders/xr1071hi/p-000.png) and writes, per plot, the curves' values at a set of
frequencies to private/docs/digitized/xr1071_fig2_phase.csv and xr1071_fig3_gain.csv.

Axes come from the grid: the plot frame's left and right edges are 10 Hz and 100 kHz, the decade
lines are found by their log spacing, and the horizontal lines by their labelled values. Curves are
the thick dark runs left once every grid row and column is masked out.

    .venv/bin/python -I machines/bbe362/tools/research/digitize_xr1071.py
"""
import csv
import os
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
PRIV = os.path.join(HERE, '..', '..', 'private', 'docs')
SRC = os.path.join(PRIV, 'renders', 'xr1071hi', 'p-000.png')
OUT = os.path.join(PRIV, 'digitized')


def grid_lines(mask, axis, frac):
    """Indices along the other axis where the mask is dark for more than frac of its length,
    grouped into lines (centre, first, last)."""
    s = mask.mean(axis=axis)
    idx = np.where(s > frac)[0]
    lines = []
    for i in idx:
        if lines and i - lines[-1][-1] <= 2:
            lines[-1].append(i)
        else:
            lines.append([i])
    return [(0.5 * (l[0] + l[-1]), l[0], l[-1]) for l in lines]


def plot(im, box, ylabels, name):
    x0, y0, x1, y1 = box
    sub = im[y0:y1, x0:x1] < 110
    # The frame and the grid: columns dark over most of the height, rows over most of the width.
    vcols = grid_lines(sub, 0, 0.55)
    hrows = grid_lines(sub, 1, 0.55)
    xs = [c for c, _, _ in vcols]
    left, right = xs[0], xs[-1]
    # Decades: on a log axis from 10 Hz (left) to 100 kHz (right), 4 decades.
    def f_of_x(x):
        return 10.0 ** (1.0 + 4.0 * (x - left) / (right - left))
    # Check: the found vertical lines should sit at 1..9 x 10^k.
    resid = []
    for c in xs:
        f = f_of_x(c)
        k = np.floor(np.log10(f) + 1e-9)
        m = f / 10 ** k
        resid.append(abs(m - round(m)) / max(1, round(m)))
    rows = [c for c, _, _ in hrows]
    # The labelled horizontal lines, top to bottom.
    # The labelled lines found, from the top one (the box's top edge holds the first label).
    n = min(len(rows), len(ylabels))
    assert n >= 3, (name, rows)
    # Fit value = a + b*row through the labelled lines (top to bottom order).
    r = np.array(rows[:n])
    v = np.array(ylabels[:n], dtype=float)
    b, a = np.polyfit(r, v, 1)
    # Mask the grid (with a margin) and keep the curves' dark pixels.
    cur = sub.copy()
    for _, lo, hi in vcols:
        cur[:, max(0, lo - 2):hi + 3] = False
    for _, lo, hi in hrows:
        cur[max(0, lo - 2):hi + 3, :] = False
    curves = {}
    for x in range(int(left) + 4, int(right) - 4):
        col = cur[:, x]
        ys = np.where(col)[0]
        if len(ys) == 0:
            continue
        runs = []
        for y in ys:
            if runs and y - runs[-1][-1] <= 1:
                runs[-1].append(y)
            else:
                runs.append([y])
        runs = [(0.5 * (q[0] + q[-1]), len(q)) for q in runs if len(q) >= 3]
        curves[x] = runs
    return f_of_x, (a, b), curves, max(resid), (left, right)


def main():
    im = np.array(Image.open(SRC).convert('L'))
    os.makedirs(OUT, exist_ok=True)
    # Figure 3, gain: plot box found by eye on the page, generous; the grid inside sets the axes.
    for name, box, ylab, ncurves in (
            ('fig3_gain', (800, 1760, 1900, 2500), [15, 10, 5, 0, -5], 5),
            ('fig2_phase', (800, 520, 1940, 1240), [50, 0, -50, -100, -150, -200, -250, -300, -350, -400], 5)):
        f_of_x, (a, b), curves, resid, (L, R) = plot(im, box, ylab, name)
        print(f'{name}: frame x {L:.1f}..{R:.1f}, grid fit residual {resid:.3f}, y = {a:.3f} + {b:.5f} row',
              file=sys.stderr)
        # Every column, dense: its frequency and each dark run's value, top to bottom. A run
        # wider than a single curve is curves on top of each other: its edges are kept too.
        path = os.path.join(OUT, f'xr1071_{name}.csv')
        with open(path, 'w', newline='') as fh:
            w = csv.writer(fh)
            w.writerow(['freq_hz', 'n_runs', 'top_edge', 'bottom_edge', 'run_centres_top_to_bottom...'])
            for x in sorted(curves):
                runs = curves[x]
                if not runs:
                    continue
                f = f_of_x(x)
                cen = [a + b * y for y, _ in runs]
                top = a + b * (runs[0][0] - runs[0][1] / 2)
                bot = a + b * (runs[-1][0] + runs[-1][1] / 2)
                w.writerow([round(f, 2), len(runs), round(top, 3), round(bot, 3)] + [round(c, 3) for c in cen])
        print(path, file=sys.stderr)


if __name__ == '__main__':
    main()

"""Shared constants and helpers for the Minimoog Model D panel tools (docs/panel.md, "Method").

Two frames, each in mm with its own origin:
  * "panel": the front panel (synth module) face seen straight-on, perpendicular to the faceplate.
    Origin = the top-left corner of the wood top trim strip's front face; x to the right, y down
    the face towards the hinge (towards the player when the panel is raised).
  * "deck": the lower deck of the instrument seen from directly above.  Origin = the rear-left
    corner of the deck: x = 0 at the outer face of the left cheek, y = 0 on the hinge line (the
    rear edge of the wood name board, where the front panel's bottom edge sits); y towards the
    player.

The constants below are the frame decisions; crosscheck.py and measure_deck.py print the
measurements they come from (docs/panel.md, "Frame and scale")."""
import os
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
MACHINE = os.path.abspath(os.path.join(HERE, '..', '..'))             # machines/minimoog
ROOT = os.path.abspath(os.path.join(MACHINE, '..', '..'))             # the repo
PHOTOS = os.path.join(MACHINE, 'private', 'docs', 'photos')
BUILD = os.path.join(ROOT, 'build', 'minimoog-panel')

MASTER = os.path.join(PHOTOS, 'commons', 'commons_minimoog_panel_straight.jpg')
CROSS = {
    'ville': os.path.join(PHOTOS, 'commons', 'commons_minimoog_villehyvonen_2017.jpg'),
    'smem': os.path.join(PHOTOS, 'commons', 'commons_minimoog_smem_playroom.jpg'),
    'sn1453e': os.path.join(PHOTOS, 'soundgas', 'sn1453e_Moog-MiniMoog-Model-D-Synthesizer-SN1453E-7.jpg'),
    'd060224_5': os.path.join(PHOTOS, 'soundgas', 'd060224_Moog-MiniMoog-Model-D-060224-5.jpg'),
    'd060224_6': os.path.join(PHOTOS, 'soundgas', 'd060224_Moog-MiniMoog-Model-D-060224-6.jpg'),
}
REISSUE_PNG = os.path.join(PHOTOS, 'manuals', 'reissue_manual_p08-09_topview_drawing_600dpi.png')

INCH = 25.4
P = 8.0                       # px/mm of the rectified images

# ---- panel frame -------------------------------------------------------------------------
TRIM_W = 27.125 * INCH        # 688.98: top trim strip length (Riesenman drawings p. 10; forum measurement)
TRIM_H = 1.25 * INCH          # 31.75: its front face, as the part's 1 1/4" face
# The faceplate (black, between the aluminium end plates) as a share of the trim strip's length,
# measured in-plane on the photos that show both (crosscheck.py "trim"): faceplate / trim.
FP_RATIO = 0.9723
FP_W = round(TRIM_W * FP_RATIO, 2)
# Where the faceplate sits under the trim (crosscheck.py "trim"): its left edge in the frame, and
# its visible height from the trim's bottom edge to its own bottom edge.
FP_X0 = 9.86
FP_VIS_H = 165.05
FP_Y0 = TRIM_H                 # the faceplate shows from the trim's bottom edge down
FP_Y1 = round(FP_Y0 + FP_VIS_H, 2)
HINGE_H = 1.5                  # aluminium piano hinge under the faceplate's bottom edge (crosscheck)
PANEL_W = round(TRIM_W, 2)
PANEL_H = round(FP_Y1 + HINGE_H, 2)
# y/x scale of the master after the line homography: the printed tick rings are circles
# (measure_panel.py "aspect").  1.0 = no correction.
MASTER_ASPECT = 0.9648

# ---- deck frame ----------------------------------------------------------------------------
CASE_W = 28.5 * INCH           # 723.9: cabinet over the cheeks (Riesenman: 27 1/4" + 2 x 5/8")
CHEEK_T = 0.625 * INCH         # 15.875


def subpix(v, i):
    """Parabolic sub-sample peak of v at i."""
    if 0 < i < len(v) - 1:
        a, b, c = v[i - 1], v[i], v[i + 1]
        d = a - 2 * b + c
        if d:
            return i + 0.5 * (a - c) / d
    return float(i)


def r2(v):
    if isinstance(v, (list, tuple, np.ndarray)):
        return [r2(t) for t in v]
    return round(float(v), 2)


def hexc(rgb):
    return '#%02X%02X%02X' % tuple(int(round(max(0, min(255, c)))) for c in rgb)

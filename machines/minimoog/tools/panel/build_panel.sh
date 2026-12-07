#!/bin/sh
# Rebuild the Minimoog Model D panel description from the photos (docs/panel.md, "Method"):
#   docs/panel.json, and in build/minimoog-panel/ the rectified master (master_rect.png), what
#   measure_panel.py measured (measured.json), the cross-check (crosscheck/: crosscheck.json and the
#   other photos resampled into the panel frame), the rectified deck (deck/), the preview of
#   panel.json alone (preview.png) and the overlays on the photos.
# The pictures it writes show the photos (most are copyrighted): they stay in the build folder.
# Needs the repo's .venv (numpy, scipy, opencv-python-headless, pillow) and the private folder
# (machines/minimoog/private: docs/photos).
set -e
export PYTHONDONTWRITEBYTECODE=1
M=$(cd "$(dirname "$0")/../.." && pwd)        # machines/minimoog
ROOT=$(cd "$M/../.." && pwd)                  # the repo
PY="$ROOT/.venv/bin/python -I"
T="$M/tools/panel"
B="$ROOT/build/minimoog-panel"
mkdir -p "$B"

$PY "$T/rectify.py" "$B/master_rect.png" "$B/master_rect.json"
$PY "$T/measure_panel.py" "$B/master_rect.png" "$B/measured.json"
$PY "$T/crosscheck.py" "$B/master_rect.png" "$B/measured.json" "$B/crosscheck"
$PY "$T/measure_deck.py" "$B/deck"
$PY "$T/lemus_panel.py" "$B" "$M/docs/panel.json"
$PY "$T/render_preview.py" "$M/docs/panel.json" "$B" --ppmm 4 --master "$B/master_rect.png" --deck "$B/deck/deck_rect.png"
echo done

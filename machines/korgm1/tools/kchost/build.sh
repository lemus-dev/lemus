#!/bin/sh
# Builds kchost (macOS): KORG's M1 Audio Unit as a reference, see kchost.mm.
set -e
here="$(cd "$(dirname "$0")" && pwd)"
out="${1:-$here/../../../../../build/korgm1/kchost}"
clang++ -std=c++17 -fobjc-arc -O2 -o "$out" "$here/kchost.mm" \
	-framework AppKit -framework AudioToolbox -framework AudioUnit -framework CoreAudioKit -framework CoreFoundation
echo "$out"

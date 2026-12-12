#!/usr/bin/env python3
"""The service manual's checks: its diagnostics and the owner's manual's operation (vortexfirmware,
docs/firmware.md), then its audio performance tests, 3-14 to 3-15 (vortexservice: gain, signal to
noise, THD+N at 1 and 10 kHz, frequency response, both sides, in the audio test with INPUT fully
clockwise). The Vortex has no adjustments to make.

    check.py [--build DIR] [--rom PATH]
"""
import argparse
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "../../../.."))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--build", default=os.path.join(REPO, "build/vortex"))
    ap.add_argument("--rom", default=os.path.join(REPO, "../private/roms/vortex/vortex_u5_v1.1.bin"))
    args = ap.parse_args()
    failed = 0
    for tool in ("vortexfirmware", "vortexservice"):
        print(f"== {tool}")
        r = subprocess.run([os.path.join(args.build, tool), args.rom])
        failed += r.returncode != 0
    print("\nall passed" if not failed else f"\n{failed} FAILED")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())

"""The sounds in an HR-16 sound ROM pair, decoded as the DM3AG plays them at its own pitch (one
byte a frame): a single 80h halves the scale, three or more end the sound (core/dm3ag.h).

    romsounds.py U16 U15            lists the sounds (address, frames)
Imported by the compare tools.
"""
import sys

import numpy as np


def load(u16, u15):
    return open(u16, 'rb').read() + open(u15, 'rb').read()


def decode(rom, start):
    out = []
    pos, shift = start, 8
    b = rom[pos]
    if b == 0x80:
        pos -= 1
    else:
        out.append((b - 256 if b > 127 else b) << shift)
    while True:
        pos += 1
        if pos >= len(rom):
            break
        b = rom[pos]
        if b == 0x80:
            run = 1
            while run < 3 and pos + run < len(rom) and rom[pos + run] == 0x80:
                run += 1
            if run >= 3:
                break
            shift = max(0, shift - 1)
            pos += run
            b = rom[pos]
        out.append((b - 256 if b > 127 else b) * (1 << shift))
    return np.array(out, dtype=np.float64)


def starts(rom):
    """Sound starts: 16-byte boundaries after an end marker (three or more 80h), not 80h themselves."""
    found = []
    i = 0
    n = len(rom)
    while i < n:
        if rom[i] != 0x80:
            a = i & ~15
            if a == i or not found:
                found.append(i if i % 16 == 0 else ((i + 15) & ~15))
            # skip to this sound's end
            j = i
            while j < n - 2 and not (rom[j] == 0x80 and rom[j + 1] == 0x80 and rom[j + 2] == 0x80):
                j += 1
            while j < n and rom[j] == 0x80:
                j += 1
            i = (j + 15) & ~15 if j % 16 else j
            # the next sound begins at the next 16-byte boundary holding data
            while i < n and rom[i] == 0x80:
                i += 16
        else:
            i += 1
    return sorted(set(a for a in found if a < n and rom[a] != 0x80))


if __name__ == '__main__':
    rom = load(sys.argv[1], sys.argv[2])
    for a in starts(rom):
        print('%05X %d' % (a, len(decode(rom, a))))

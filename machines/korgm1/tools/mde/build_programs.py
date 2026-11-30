"""Build MDE programs with the OS's own effect compiler (E000:A36D in Rev 19).

usage: build_programs.py OS_IMAGE t1 t2 [p0 .. p24]   (bytes of the effect block, after the types)
Prints the 128 uploaded words, address 0..127, as 6 bytes in port order 0x500, 0x502 .. 0x50A.
"""
import sys
from osrun import OsRunner

BLOCK = 0xA000  # a free spot in RAM (DS-relative) for the program's effect block


def build(os_image, block_bytes):
    r = OsRunner(os_image)
    r.wr(BLOCK, bytes(block_bytes) + bytes(32 - len(block_bytes)))
    r.wr(0xC97D, BLOCK.to_bytes(2, 'little'))
    r.call_near(0xE000, 0xA36D)
    # decode the upload from the port log: 6 data bytes then an address at 0x50C
    words = {}
    cur = {}
    for port, v in r.outs:
        if 0x500 <= port <= 0x50A and port % 2 == 0:
            cur[port] = v
        elif port == 0x50C:
            words[v] = bytes(cur[0x500 + 2 * i] for i in range(6))
    return words, r


if __name__ == '__main__':
    os_image = open(sys.argv[1], 'rb').read()
    blk = [int(x, 0) for x in sys.argv[2:]]
    words, r = build(os_image, blk)
    other = sorted(set(p for p, _ in r.outs if not (0x500 <= p <= 0x50E)))
    print('words', len(words), 'other ports', [hex(p) for p in other])
    for a in range(128):
        w = words.get(a)
        print(f"{a:3d} {w.hex(' ') if w else '--'}")

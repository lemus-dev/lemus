#!/usr/bin/env python3
"""HD6303Y disassembler for the RY30 program ROM (128 KB).

The opcode table is read from MAME's 6800dasm.cpp (BSD-3-Clause, Aaron Giles) in the private
reference folder. The CPU address -> ROM offset map is given with --map CPU:ROM:LEN (hex), as many
as needed; addresses outside every window read as None.
Usage: dasm.py [--rom FILE] [--map 8000:18000:8000 ...] START [END]   (hex addresses)
"""
import argparse, os, re, sys

HERE = os.path.dirname(os.path.abspath(__file__))
PRIV = os.path.join(HERE, '..', '..', 'private')

def load_table(path):
    src = open(path).read()
    names = re.search(r'op_name_str\[\]\s*=\s*\{(.*?)\};', src, re.S).group(1)
    names = re.findall(r'"([^"]+)"', names)
    body = re.search(r'table\[0x104\]\[3\]\s*=\s*\{(.*?)\n\};', src, re.S).group(1)
    rows = re.findall(r'\{\s*(\w+)\s*,\s*(\w+)\s*,\s*(\d+)\s*\}', body)
    return names, rows

class Rom:
    def __init__(self, path, maps):
        self.data = open(path, 'rb').read()
        self.maps = maps
    def rd(self, a):
        for c, r, n in self.maps:
            if c <= a < c + n:
                return self.data[r + a - c]
        return None

def disasm(rom, rows, tok, pc, end, out=sys.stdout):
    while pc < end:
        op = rom.rd(pc)
        if op is None:
            print(f'{pc:04x}  ??', file=out); pc += 1; continue
        name, mode, _ = rows[op]
        name = tok.get(name, name)
        b1 = rom.rd(pc + 1) or 0; b2 = rom.rd(pc + 2) or 0; b3 = rom.rd(pc + 3) or 0
        n = 1; arg = ''
        if mode == 'inh': pass
        elif mode == 'rel': n = 2; arg = f'${(pc + 2 + (b1 - 256 if b1 > 127 else b1)) & 0xffff:04x}'
        elif mode == 'imb': n = 2; arg = f'#${b1:02x}'
        elif mode == 'imw': n = 3; arg = f'#${b1:02x}{b2:02x}'
        elif mode == 'idx': n = 2; arg = f'${b1:02x},x'
        elif mode == 'imx': n = 3; arg = f'#${b1:02x},${b2:02x},x'
        elif mode == 'dir': n = 2; arg = f'${b1:02x}'
        elif mode == 'imd': n = 3; arg = f'#${b1:02x},${b2:02x}'
        elif mode == 'ext': n = 3; arg = f'${b1:02x}{b2:02x}'
        elif mode == 'sx1': n = 2; arg = f'${b1:02x}'
        else: arg = '?' + mode
        raw = ' '.join(f'{(rom.rd(pc + i) or 0):02x}' for i in range(n))
        print(f'{pc:04x}  {raw:<9} {name} {arg}', file=out)
        pc += n

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--rom', default=os.path.join(PRIV, '..', 'roms', 'ry30', 'yamaha_ry30_prog.bin'))
    ap.add_argument('--dasm', default=os.path.join(PRIV, 'reference', 'mame', '6800dasm.cpp'))
    ap.add_argument('--map', action='append', default=[])
    ap.add_argument('start')
    ap.add_argument('end', nargs='?')
    a = ap.parse_args()
    maps = [tuple(int(x, 16) for x in m.split(':')) for m in (a.map or ['8000:18000:8000'])]
    rom = Rom(a.rom, maps)
    names, rows = load_table(a.dasm)
    tok = {n.replace('illegal', 'ill'): n for n in names}
    pc = int(a.start, 16)
    end = int(a.end, 16) if a.end else pc + 0x40
    disasm(rom, rows, tok, pc, end)

if __name__ == '__main__':
    main()

# Bank map found from the far-call helper at EA3D/EA63: port 2 bits P22, P25, P27 drive ROM A14,
# A15, A16 for the window 8000-BFFF; C000-FFFF is ROM 1C000-1FFFF.
def bank_maps(bankval):
    k = ((bankval >> 2) & 1) | (((bankval >> 5) & 1) << 1) | (((bankval >> 7) & 1) << 2)
    return [(0x8000, k * 0x4000, 0x4000), (0xc000, 0x1c000, 0x4000)]

L = {'inh': 1, 'rel': 2, 'imb': 2, 'imw': 3, 'idx': 2, 'imx': 3, 'dir': 2, 'imd': 3, 'ext': 3, 'sx1': 2}

def sweep(rom_bytes, rows):
    """Linear sweep of every chunk: yields (chunk, cpu_pc, op, name, mode, operand)."""
    for k in range(8):
        base = k * 0x4000
        cpu0 = 0xc000 if k == 7 else 0x8000
        pc = 0
        while pc < 0x4000 - 3:
            op = rom_bytes[base + pc]; name, mode, _ = rows[op]; n = L.get(mode, 1)
            arg = None
            if mode in ('ext', 'imw'): arg = int.from_bytes(rom_bytes[base + pc + 1:base + pc + 3], 'big')
            elif mode in ('dir', 'imb', 'idx'): arg = rom_bytes[base + pc + 1]
            yield k, cpu0 + pc, op, name, mode, arg
            pc += n

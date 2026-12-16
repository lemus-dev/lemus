#!/usr/bin/env python3
"""HD6303X disassembler for the TR-707 program ROM (mapped at 8000-BFFF, mirrored at C000-FFFF).

The opcode table is read from MAME's 6800dasm.cpp (BSD-3-Clause, Aaron Giles) in the private
reference folder. Usage: dasm.py [--rom FILE] [--dasm 6800dasm.cpp] START [END]   (hex addresses)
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

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--rom', default=os.path.join(PRIV, '..', 'roms', 'tr707', 'os_rom_firmware.ic13'))
    ap.add_argument('--dasm', default=os.path.join(PRIV, 'reference', 'mame', '6800dasm.cpp'))
    ap.add_argument('start')
    ap.add_argument('end', nargs='?')
    a = ap.parse_args()
    rom = open(a.rom, 'rb').read()
    names, rows = load_table(a.dasm)
    tok = {n.replace('illegal', 'ill'): n for n in names}
    def rd(addr):
        return rom[addr & 0x3fff] if addr >= 0x8000 else None
    pc = int(a.start, 16)
    end = int(a.end, 16) if a.end else pc + 0x40
    while pc < end:
        op = rd(pc)
        name, mode, _ = rows[op]
        name = tok.get(name, name)
        n = 1; arg = ''
        b1 = rd(pc + 1); b2 = rd(pc + 2)
        if mode == 'inh': pass
        elif mode == 'rel':
            off = b1 - 256 if b1 >= 128 else b1; n = 2; arg = f'${(pc + 2 + off) & 0xffff:04x}'
        elif mode in ('imb',): n = 2; arg = f'#${b1:02x}'
        elif mode in ('imw',): n = 3; arg = f'#${b1:02x}{b2:02x}'
        elif mode == 'dir': n = 2; arg = f'${b1:02x}'
        elif mode == 'ext': n = 3; arg = f'${b1:02x}{b2:02x}'
        elif mode == 'idx': n = 2; arg = f'${b1:02x},x'
        elif mode == 'imx': n = 3; arg = f'#${b1:02x},${b2:02x},x'
        elif mode == 'imd': n = 3; arg = f'#${b1:02x},${b2:02x}'
        elif mode == 'sx1': n = 2; arg = f'${b1:02x}'
        else: arg = '?' + mode
        raw = ' '.join(f'{rd(pc + i):02x}' for i in range(n))
        print(f'{pc:04x}  {raw:<9} {name} {arg}')
        pc += n

main()

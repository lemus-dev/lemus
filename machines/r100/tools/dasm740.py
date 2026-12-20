#!/usr/bin/env python3
"""Disassembler for the R-100's Mitsubishi M50734 (740 family) firmware.

The opcode table is read from MAME's dm740.lst (BSD-3-Clause, Olivier Galibert), kept in the
private folder (private/r100/reference/mame), and the operand formats follow MAME's m6502d.cpp.

    dasm740.py [--rev c|b] [--out FILE] [--entry ADDR ...]

Follows code from the reset and interrupt vectors (and any --entry), and writes a listing with
labels, plus a summary of every access to the I/O window (4000-43FF) and the special function
registers (00D0-00FF).
"""
import argparse
import collections
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PRIV = os.path.join(HERE, '..', 'private')
ROMS = os.path.join(HERE, '..', '..', '..', '..', 'private', 'roms', 'r100')

SIZES = {'non': 1, 'imp': 1, 'acc': 1, 'bac': 1,
         'imm': 2, 'zpg': 2, 'zpx': 2, 'zpy': 2, 'zpi': 2, 'idx': 2, 'idy': 2, 'rel': 2,
         'spg': 2, 'biz': 2, 'bar': 2,
         'aba': 3, 'abx': 3, 'aby': 3, 'adr': 3, 'ind': 3, 'imz': 3, 'bzr': 3}

SFR = {
    0xda: 'TXL', 0xdb: 'TXH', 0xdc: 'PRE1', 0xdd: 'T1', 0xde: 'PRE2', 0xdf: 'T2', 0xe0: 'PRE3',
    0xe1: 'T3', 0xe2: 'HCNT', 0xe3: 'VCNT', 0xe4: 'UTXD', 0xe5: 'URXD', 0xe6: 'UCON',
    0xe7: 'USTS', 0xe8: 'SIO', 0xe9: 'ADCON', 0xea: 'AD', 0xeb: 'P4', 0xec: 'PHASE',
    0xed: 'P23FN', 0xee: 'P3', 0xef: 'P3D', 0xf0: 'P2', 0xf1: 'P2D', 0xf2: 'P1L', 0xf3: 'P1',
    0xf4: 'P1D', 0xf5: 'P0FN', 0xf6: 'P0', 0xf7: 'P0D', 0xf8: 'SMCON0', 0xf9: 'SMCON1',
    0xfa: 'TS', 0xfc: 'TW', 0xfd: 'ICR1', 0xfe: 'ICR2', 0xff: 'ICR3',
}

VECTORS = {0xfffe: 'RESET', 0xfffc: 'VEC_FFFC', 0xfffa: 'VEC_FFFA', 0xfff8: 'VEC_FFF8',
           0xfff6: 'VEC_FFF6', 0xfff4: 'VEC_FFF4', 0xfff2: 'VEC_FFF2', 0xfff0: 'VEC_FFF0'}


def load_table():
    path = os.path.join(PRIV, 'reference', 'mame', 'dm740.lst')
    rows = [l.split() for l in open(path) if l.strip() and not l.startswith('#')]
    ops = [tok for row in rows[:16] for tok in row]
    assert len(ops) == 256, len(ops)
    table = []
    for tok in ops:
        parts = tok.split('_')
        mode = parts[-1]
        name = parts[0]
        table.append((name, mode))
    return table


def load_image(rev):
    img = bytearray(0x10000)
    lo = open(os.path.join(ROMS, f'kawai_6p13{rev}.u18'), 'rb').read()
    hi = open(os.path.join(ROMS, f'kawai_6p14{rev}.u16'), 'rb').read()
    img[0x0000:0x8000] = lo
    img[0x8000:0x10000] = hi
    return img


def w16(img, a):
    return img[a] | (img[(a + 1) & 0xffff] << 8)


def name_addr(a, labels):
    if a in labels:
        return labels[a]
    if a < 0x100 and a in SFR:
        return SFR[a]
    return f'${a:04x}' if a > 0xff else f'${a:02x}'


def decode(img, pc, table):
    op = img[pc]
    name, mode = table[op]
    size = SIZES[mode]
    b1 = img[(pc + 1) & 0xffff]
    b2 = img[(pc + 2) & 0xffff]
    info = {'op': op, 'name': name, 'mode': mode, 'size': size, 'target': None, 'mem': None}
    bit = (op >> 5) & 7
    if mode in ('aba', 'abx', 'aby', 'adr', 'ind'):
        info['mem'] = b1 | (b2 << 8)
    elif mode in ('zpg', 'zpx', 'zpy', 'zpi', 'idx', 'idy', 'biz', 'bzr'):
        info['mem'] = b1
    elif mode == 'imz':
        info['mem'] = b2
    if mode == 'rel':
        info['target'] = (pc + 2 + ((b1 ^ 0x80) - 0x80)) & 0xffff
    elif mode == 'bzr':
        info['target'] = (pc + 3 + ((b2 ^ 0x80) - 0x80)) & 0xffff
    elif mode == 'bar':
        info['target'] = (pc + 2 + ((b1 ^ 0x80) - 0x80)) & 0xffff
    elif mode == 'adr' and name in ('jsr', 'jmp'):
        info['target'] = b1 | (b2 << 8)
    elif mode == 'spg':
        info['target'] = 0xff00 | b1
    info['bit'] = bit
    info['b1'] = b1
    info['b2'] = b2
    return info


def fmt(info, labels):
    n, m, b1, b2 = info['name'], info['mode'], info['b1'], info['b2']
    t = info['target']
    if m in ('non', 'imp'):
        return n
    if m == 'acc':
        return f'{n} a'
    if m == 'imm':
        return f'{n} #${b1:02x}'
    if m in ('aba', 'adr'):
        return f'{n} {name_addr(b1 | b2 << 8, labels) if t is None else name_addr(t, labels)}'
    if m == 'abx':
        return f'{n} {name_addr(b1 | b2 << 8, labels)},x'
    if m == 'aby':
        return f'{n} {name_addr(b1 | b2 << 8, labels)},y'
    if m == 'ind':
        return f'{n} ({name_addr(b1 | b2 << 8, labels)})'
    if m == 'zpg':
        return f'{n} {name_addr(b1, labels)}'
    if m == 'zpx':
        return f'{n} {name_addr(b1, labels)},x'
    if m == 'zpy':
        return f'{n} {name_addr(b1, labels)},y'
    if m == 'zpi':
        return f'{n} ({name_addr(b1, labels)})'
    if m == 'idx':
        return f'{n} ({name_addr(b1, labels)},x)'
    if m == 'idy':
        return f'{n} ({name_addr(b1, labels)}),y'
    if m == 'rel':
        return f'{n} {name_addr(t, labels)}'
    if m == 'imz':
        return f'{n} #${b1:02x},{name_addr(b2, labels)}'
    if m == 'spg':
        return f'{n} \\{name_addr(t, labels)}'
    if m == 'biz':
        return f'{n} {info["bit"]},{name_addr(b1, labels)}'
    if m == 'bzr':
        return f'{n} {info["bit"]},{name_addr(b1, labels)},{name_addr(t, labels)}'
    if m == 'bar':
        return f'{n} {info["bit"]},a,{name_addr(t, labels)}'
    if m == 'bac':
        return f'{n} {info["bit"]},a'
    return f'{n} ?{m}'


def trace(img, table, entries):
    code = {}
    todo = list(entries)
    while todo:
        pc = todo.pop()
        while pc not in code and 0x4400 <= pc <= 0xffff:
            info = decode(img, pc, table)
            code[pc] = info
            n, m, t = info['name'], info['mode'], info['target']
            if t is not None:
                todo.append(t)
            if n in ('jmp', 'rts', 'rti', 'brk', 'kil', 'stp', 'bra'):
                break
            pc = (pc + info['size']) & 0xffff
    return code


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--rev', default='c')
    ap.add_argument('--out')
    ap.add_argument('--entry', action='append', default=[])
    args = ap.parse_args()
    table = load_table()
    img = load_image(args.rev)
    labels = {}
    entries = []
    for v, nm in VECTORS.items():
        a = w16(img, v)
        labels[a] = labels.get(a, nm)
        entries.append(a)
    for e in args.entry:
        entries.append(int(e, 16))
    code = trace(img, table, entries)
    for pc, info in code.items():
        t = info['target']
        if t is not None and t not in labels:
            labels[t] = ('sub_' if info['name'] == 'jsr' else 'L') + f'{t:04x}'
    io = collections.defaultdict(lambda: collections.Counter())
    for pc, info in code.items():
        a = info['mem']
        if a is None or info['name'] in ('jsr', 'jmp'):
            continue
        if 0x4000 <= a < 0x4400 or (info['mode'] not in ('aba', 'abx', 'aby') and a >= 0xd0) \
                or 0xd0 <= a < 0x100:
            io[a][(info['name'], info['mode'])] += 1
    out = open(args.out, 'w') if args.out else sys.stdout
    print(f'; R-100 firmware rev {args.rev.upper()}, {len(code)} instructions traced', file=out)
    print('; vectors: ' + ', '.join(f'{nm}={w16(img, v):04x}' for v, nm in sorted(VECTORS.items())), file=out)
    print('; I/O and SFR accesses:', file=out)
    for a in sorted(io):
        print(f';   {name_addr(a, {}):>6}  ' + ', '.join(f'{n}.{m}x{c}' for (n, m), c in io[a].most_common()), file=out)
    prev_end = None
    for pc in sorted(code):
        info = code[pc]
        if prev_end is not None and pc != prev_end:
            print('', file=out)
        if pc in labels:
            print(f'{labels[pc]}:', file=out)
        raw = ' '.join(f'{img[pc + i]:02x}' for i in range(info['size']))
        print(f'  {pc:04x}  {raw:<9}  {fmt(info, labels)}', file=out)
        prev_end = pc + info['size']


if __name__ == '__main__':
    main()

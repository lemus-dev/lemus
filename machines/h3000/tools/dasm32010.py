#!/usr/bin/env python3
"""TMS32010 disassembler for the H3000's PEL programs.

    dasm32010.py WORDS.bin [--start 800] [--end 1000]

WORDS.bin: the program space as little-endian 16-bit words from address 0 (h3000boot's
H3000_PELDUMP writes one per PEL). Addresses and operands in hex.
"""
import argparse
import struct


def mem(op):
    if op & 0x80:
        s = '*'
        if op & 0x20:
            s += '+'
        elif op & 0x10:
            s += '-'
        if not op & 0x08:
            s += ',AR%d' % (op & 1)
        return s
    return '%02X' % (op & 0x7f)


ALU = {0x60: 'ADDH', 0x61: 'ADDS', 0x62: 'SUBH', 0x63: 'SUBS', 0x64: 'SUBC', 0x65: 'ZALH', 0x66: 'ZALS',
       0x67: 'TBLR', 0x69: 'DMOV', 0x6a: 'LT', 0x6b: 'LTD', 0x6c: 'LTA', 0x6d: 'MPY', 0x6f: 'LDP',
       0x78: 'XOR', 0x79: 'AND', 0x7a: 'OR', 0x7b: 'LST', 0x7c: 'SST', 0x7d: 'TBLW'}
X7F = {0x80: 'NOP', 0x81: 'DINT', 0x82: 'EINT', 0x88: 'ABS', 0x89: 'ZAC', 0x8a: 'ROVM', 0x8b: 'SOVM',
       0x8c: 'CALA', 0x8d: 'RET', 0x8e: 'PAC', 0x8f: 'APAC', 0x90: 'SPAC', 0x9c: 'PUSH', 0x9d: 'POP'}
BR = {0xf4: 'BANZ', 0xf5: 'BV', 0xf6: 'BIOZ', 0xf8: 'CALL', 0xf9: 'B', 0xfa: 'BLZ', 0xfb: 'BLEZ',
      0xfc: 'BGZ', 0xfd: 'BGEZ', 0xfe: 'BNZ', 0xff: 'BZ'}
IN_PORTS = ['STATUS', 'MAIL1', 'MAIL2', 'MAIL3', 'RDDELAY', 'BRADDR', 'BRDATA', 'ADC']
OUT_PORTS = ['EXT', 'MAIL1', 'MAIL2', 'MAIL3', 'WRDELAY', 'LDAC', 'RDAC', 'DLYADDR']


def dis(w, nxt):
    """Returns (text, words)."""
    hi = w >> 8
    if hi < 0x30:
        name = ('ADD', 'SUB', 'LAC')[hi >> 4]
        sh = hi & 0xf
        return '%-5s %s%s' % (name, mem(w), (',%d' % sh) if sh else ''), 1
    if hi in (0x30, 0x31):
        return 'SAR   AR%d,%s' % (hi & 1, mem(w)), 1
    if hi in (0x38, 0x39):
        return 'LAR   AR%d,%s' % (hi & 1, mem(w)), 1
    if 0x40 <= hi <= 0x47:
        return 'IN    %s,PA%d       ; %s' % (mem(w), hi & 7, IN_PORTS[hi & 7]), 1
    if 0x48 <= hi <= 0x4f:
        return 'OUT   %s,PA%d       ; %s' % (mem(w), hi & 7, OUT_PORTS[hi & 7]), 1
    if hi == 0x50:
        return 'SACL  %s' % mem(w), 1
    if 0x58 <= hi <= 0x5f:
        sh = (0, 1, 4, 4, 4, 4, 4, 4)[hi & 7]
        return 'SACH  %s%s' % (mem(w), (',%d' % sh) if sh else ''), 1
    if hi == 0x68:
        return ('LARP  %d' % (w & 1)) if (w & 0xff) in (0x80, 0x81) else 'MAR   %s' % mem(w), 1
    if hi == 0x6e:
        return 'LDPK  %d' % (w & 1), 1
    if hi in ALU:
        return '%-5s %s' % (ALU[hi], mem(w)), 1
    if hi in (0x70, 0x71):
        return 'LARK  AR%d,%02X' % (hi & 1, w & 0xff), 1
    if hi == 0x7e:
        return 'LACK  %02X' % (w & 0xff), 1
    if hi == 0x7f:
        return X7F.get(w & 0xff, '???   %04X' % w), 1
    if 0x80 <= hi <= 0x9f:
        k = w & 0x1fff
        if k & 0x1000:
            k -= 0x2000
        return 'MPYK  %d' % k, 1
    if hi in BR:
        return '%-5s %03X' % (BR[hi], nxt & 0xfff), 2
    return '???   %04X' % w, 1


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('words')
    ap.add_argument('--start', default='800')
    ap.add_argument('--end', default='1000')
    a = ap.parse_args()
    data = open(a.words, 'rb').read()
    words = struct.unpack('<%dH' % (len(data) // 2), data)
    pc, end = int(a.start, 16), int(a.end, 16)
    while pc < end and pc < len(words):
        w = words[pc]
        nxt = words[pc + 1] if pc + 1 < len(words) else 0
        text, n = dis(w, nxt)
        raw = ' '.join('%04X' % words[pc + k] for k in range(n))
        print('%03X  %-10s %s' % (pc, raw, text))
        pc += n


if __name__ == '__main__':
    main()

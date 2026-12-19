#!/usr/bin/env python3
"""A plain MC6809 disassembler for reading the H3000's brain firmware (docs/firmware.md).

usage: dasm6809.py ROM --base ADDR --start ADDR [--end ADDR | --count N] [--offset FILEOFS]

The ROM image is read from FILEOFS (default 0) and placed at BASE in the CPU's address space.
"""
import argparse
import sys

REGS_TFR = {0: "D", 1: "X", 2: "Y", 3: "U", 4: "S", 5: "PC", 8: "A", 9: "B", 10: "CC", 11: "DP"}
IDX_REG = ["X", "Y", "U", "S"]

# mode: inh, imm8, imm16, dir, idx, ext, rel8, rel16, tfr, psh_s, psh_u
P0 = {}


def op(table, code, name, mode):
    table[code] = (name, mode)


# 0x00-0x0F direct, 0x60 indexed, 0x70 extended read-modify-write group
RMW = {0x0: "NEG", 0x3: "COM", 0x4: "LSR", 0x6: "ROR", 0x7: "ASR", 0x8: "ASL", 0x9: "ROL", 0xA: "DEC",
       0xC: "INC", 0xD: "TST", 0xE: "JMP", 0xF: "CLR"}
for lo, n in RMW.items():
    op(P0, 0x00 | lo, n, "dir")
    op(P0, 0x60 | lo, n, "idx")
    op(P0, 0x70 | lo, n, "ext")
    if lo != 0xE:
        op(P0, 0x40 | lo, n + "A", "inh")
        op(P0, 0x50 | lo, n + "B", "inh")

op(P0, 0x12, "NOP", "inh")
op(P0, 0x13, "SYNC", "inh")
op(P0, 0x16, "LBRA", "rel16")
op(P0, 0x17, "LBSR", "rel16")
op(P0, 0x19, "DAA", "inh")
op(P0, 0x1A, "ORCC", "imm8")
op(P0, 0x1C, "ANDCC", "imm8")
op(P0, 0x1D, "SEX", "inh")
op(P0, 0x1E, "EXG", "tfr")
op(P0, 0x1F, "TFR", "tfr")
BR = ["BRA", "BRN", "BHI", "BLS", "BCC", "BCS", "BNE", "BEQ", "BVC", "BVS", "BPL", "BMI", "BGE", "BLT", "BGT", "BLE"]
for i, n in enumerate(BR):
    op(P0, 0x20 + i, n, "rel8")
op(P0, 0x30, "LEAX", "idx")
op(P0, 0x31, "LEAY", "idx")
op(P0, 0x32, "LEAS", "idx")
op(P0, 0x33, "LEAU", "idx")
op(P0, 0x34, "PSHS", "psh_s")
op(P0, 0x35, "PULS", "psh_s")
op(P0, 0x36, "PSHU", "psh_u")
op(P0, 0x37, "PULU", "psh_u")
op(P0, 0x39, "RTS", "inh")
op(P0, 0x3A, "ABX", "inh")
op(P0, 0x3B, "RTI", "inh")
op(P0, 0x3C, "CWAI", "imm8")
op(P0, 0x3D, "MUL", "inh")
op(P0, 0x3F, "SWI", "inh")

ACC_A = ["SUBA", "CMPA", "SBCA", "SUBD", "ANDA", "BITA", "LDA", "STA", "EORA", "ADCA", "ORA", "ADDA", "CMPX", "JSR", "LDX", "STX"]
ACC_B = ["SUBB", "CMPB", "SBCB", "ADDD", "ANDB", "BITB", "LDB", "STB", "EORB", "ADCB", "ORB", "ADDB", "LDD", "STD", "LDU", "STU"]
WIDE_A = {0x3, 0xC, 0xE}
WIDE_B = {0x3, 0xC, 0xE}
for i, n in enumerate(ACC_A):
    if i == 0x7 or i == 0xF:
        pass
    else:
        if i == 0xD:
            op(P0, 0x8D, "BSR", "rel8")
        else:
            op(P0, 0x80 | i, n, "imm16" if i in WIDE_A else "imm8")
    op(P0, 0x90 | i, n, "dir")
    op(P0, 0xA0 | i, n, "idx")
    op(P0, 0xB0 | i, n, "ext")
for i, n in enumerate(ACC_B):
    if i not in (0x7, 0xD, 0xF):
        op(P0, 0xC0 | i, n, "imm16" if i in WIDE_B else "imm8")
    op(P0, 0xD0 | i, n, "dir")
    op(P0, 0xE0 | i, n, "idx")
    op(P0, 0xF0 | i, n, "ext")

P2 = {}
for i, n in enumerate(BR):
    if i:
        op(P2, 0x20 + i, "L" + n, "rel16")
op(P2, 0x3F, "SWI2", "inh")
for base, mode in ((0x80, "imm16"), (0x90, "dir"), (0xA0, "idx"), (0xB0, "ext")):
    op(P2, base | 0x3, "CMPD", mode)
    op(P2, base | 0xC, "CMPY", mode)
    op(P2, base | 0xE, "LDY", mode)
    if mode != "imm16":
        op(P2, base | 0xF, "STY", mode)
for base, mode in ((0xC0, "imm16"), (0xD0, "dir"), (0xE0, "idx"), (0xF0, "ext")):
    op(P2, base | 0xE, "LDS", mode)
    if mode != "imm16":
        op(P2, base | 0xF, "STS", mode)

P3 = {}
op(P3, 0x3F, "SWI3", "inh")
for base, mode in ((0x80, "imm16"), (0x90, "dir"), (0xA0, "idx"), (0xB0, "ext")):
    op(P3, base | 0x3, "CMPU", mode)
    op(P3, base | 0xC, "CMPS", mode)


def s5(v):
    return v - 32 if v & 0x10 else v


def s8(v):
    return v - 256 if v & 0x80 else v


def s16(v):
    return v - 65536 if v & 0x8000 else v


class Image:
    def __init__(self, data, base):
        self.data, self.base = data, base

    def byte(self, a):
        i = a - self.base
        if 0 <= i < len(self.data):
            return self.data[i]
        return None

    def word(self, a):
        h, l = self.byte(a), self.byte(a + 1)
        if h is None or l is None:
            return None
        return (h << 8) | l


def indexed(img, pc):
    pb = img.byte(pc)
    pc += 1
    reg = IDX_REG[(pb >> 5) & 3]
    if not pb & 0x80:
        return f"{s5(pb & 0x1f)},{reg}", pc, None
    ind = pb & 0x10
    m = pb & 0x0F
    target = None
    if m == 0x0:
        t = f",{reg}+"
    elif m == 0x1:
        t = f",{reg}++"
    elif m == 0x2:
        t = f",-{reg}"
    elif m == 0x3:
        t = f",--{reg}"
    elif m == 0x4:
        t = f",{reg}"
    elif m == 0x5:
        t = f"B,{reg}"
    elif m == 0x6:
        t = f"A,{reg}"
    elif m == 0x8:
        t = f"{s8(img.byte(pc))},{reg}"
        pc += 1
    elif m == 0x9:
        t = f"${img.word(pc):04X},{reg}"
        pc += 2
    elif m == 0xB:
        t = f"D,{reg}"
    elif m == 0xC:
        off = s8(img.byte(pc))
        pc += 1
        target = (pc + off) & 0xFFFF
        t = f"${target:04X},PCR"
    elif m == 0xD:
        off = s16(img.word(pc))
        pc += 2
        target = (pc + off) & 0xFFFF
        t = f"${target:04X},PCR"
    elif m == 0xF:
        target = img.word(pc)
        pc += 2
        return f"[${target:04X}]", pc, target
    else:
        t = f"?idx{pb:02X}"
    return (f"[{t}]" if ind else t), pc, target


def disasm_one(img, pc):
    start = pc
    b = img.byte(pc)
    if b is None:
        return None
    pc += 1
    table = P0
    if b == 0x10:
        table = P2
        b = img.byte(pc)
        pc += 1
    elif b == 0x11:
        table = P3
        b = img.byte(pc)
        pc += 1
    if b not in table:
        return pc, f"FCB ${img.byte(start):02X}", None
    name, mode = table[b]
    target = None
    if mode == "inh":
        arg = ""
    elif mode == "imm8":
        arg = f"#${img.byte(pc):02X}"
        pc += 1
    elif mode == "imm16":
        arg = f"#${img.word(pc):04X}"
        pc += 2
    elif mode == "dir":
        arg = f"<${img.byte(pc):02X}"
        target = img.byte(pc)
        pc += 1
    elif mode == "ext":
        target = img.word(pc)
        arg = f"${target:04X}"
        pc += 2
    elif mode == "idx":
        arg, pc, target = indexed(img, pc)
    elif mode == "rel8":
        off = s8(img.byte(pc))
        pc += 1
        target = (pc + off) & 0xFFFF
        arg = f"${target:04X}"
    elif mode == "rel16":
        off = s16(img.word(pc))
        pc += 2
        target = (pc + off) & 0xFFFF
        arg = f"${target:04X}"
    elif mode == "tfr":
        pb = img.byte(pc)
        pc += 1
        arg = f"{REGS_TFR.get(pb >> 4, '?')},{REGS_TFR.get(pb & 15, '?')}"
    elif mode in ("psh_s", "psh_u"):
        pb = img.byte(pc)
        pc += 1
        names = ["CC", "A", "B", "DP", "X", "Y", "S" if mode == "psh_u" else "U", "PC"]
        arg = ",".join(names[i] for i in range(8) if pb & (1 << i))
    return pc, f"{name:<6} {arg}".rstrip(), target


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("rom")
    ap.add_argument("--base", type=lambda s: int(s, 16), required=True)
    ap.add_argument("--offset", type=lambda s: int(s, 16), default=0)
    ap.add_argument("--size", type=lambda s: int(s, 16), default=None)
    ap.add_argument("--start", type=lambda s: int(s, 16), required=True)
    ap.add_argument("--end", type=lambda s: int(s, 16), default=None)
    ap.add_argument("--count", type=int, default=64)
    a = ap.parse_args()
    data = open(a.rom, "rb").read()[a.offset:]
    if a.size:
        data = data[:a.size]
    img = Image(data, a.base)
    pc, n = a.start, 0
    while True:
        if a.end is not None and pc >= a.end:
            break
        if a.end is None and n >= a.count:
            break
        r = disasm_one(img, pc)
        if r is None:
            break
        npc, text, _ = r
        raw = " ".join(f"{img.byte(x):02X}" for x in range(pc, npc))
        print(f"{pc:04X}  {raw:<15} {text}")
        pc, n = npc, n + 1


if __name__ == "__main__":
    sys.exit(main())

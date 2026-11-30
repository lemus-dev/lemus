"""Run the Korg 03R/W OS's effect compiler under unicorn, as a second source of MB87405 programs.

The 01/W and 03R/W carry the M1's effect templates in the same word format (their tables are
identical between the two). The 03R/W OS (0.13, 256 KB, x86: reset at CA43:0000) maps the MDE at
2200:0000 (bytes 0-5 a word, 6 its address, 7 control) and builds a 128-word program image at
DS:B6BF (DS = F66F, which wraps to RAM at 0). Entry points (segment D667):
  0666  compile + upload, from the effect block at [B6BD]: [0] type 1, [1] type 2, ..., [9..18]
        effect 1's ten parameters (slot words 59-117), [19..28] effect 2's (words 0-58)
  0833 / 0847  a parameter changed (effect 1 / 2): DX = its byte in the block, SI -> the byte
Types: 1 Hall .. 23 Harmonic Chorus, 25-27 Flangers, 28 Exciter, 29 Enhancer, 30 Distortion,
31 Over Drive, 32-33 Phasers, ... 44 Delay/Dist, 45 DelayOverDrv, 46 Delay/Phaser (47 in all).
NEC V-series bit ops (0F 10-1F) are emulated. Usage: RwRunner(image).program(block).
"""
import ctypes
import unicorn as U
import unicorn.x86_const as X

DS = 0xF66F


def lin(seg, off):
    return (seg << 4) + off


class RwRunner:
    def __init__(self, image: bytes):
        assert len(image) == 0x40000
        self.uc = uc = U.Uc(U.UC_ARCH_X86, U.UC_MODE_16)
        self.ram = (ctypes.c_ubyte * 0x10000)()
        uc.mem_map_ptr(0x00000, 0x10000, U.UC_PROT_ALL, ctypes.addressof(self.ram))
        uc.mem_map_ptr(0x100000, 0x10000, U.UC_PROT_ALL, ctypes.addressof(self.ram))  # DS wraps
        uc.mem_map(0x10000, 0xB0000)
        uc.mem_map(0xC0000, 0x40000, U.UC_PROT_ALL)  # the OS writes a few bytes up here (I/O)
        uc.mem_write(0xC0000, image)
        self.timer = 0
        self.mde = []
        t = lin(DS, 0xB003)  # tick counter: advances on every read, so busy-waits end
        uc.hook_add(U.UC_HOOK_MEM_READ, self._tick, None, t, t + 1)
        uc.hook_add(U.UC_HOOK_MEM_WRITE, self._mdew, None, 0x22000, 0x22007)
        uc.hook_add(U.UC_HOOK_CODE, self._nec, None, 0xC0000, 0xFFFFF)

    def _tick(self, uc, access, addr, size, value, _):
        self.timer = (self.timer + 1) & 0xFFFF
        a = lin(DS, 0xB003) & 0xFFFF
        self.ram[a], self.ram[a + 1] = self.timer & 0xFF, self.timer >> 8

    def _mdew(self, uc, access, addr, size, value, _):
        self.mde.append((addr - 0x22000, value & 0xFF))

    def _nec(self, uc, addr, size, _):
        b = bytes(uc.mem_read(addr, 8))
        i, seg_over = 0, None
        while b[i] in (0x26, 0x2E, 0x36, 0x3E):
            seg_over = {0x26: 'ES', 0x2E: 'CS', 0x36: 'SS', 0x3E: 'DS'}[b[i]]
            i += 1
        if b[i] != 0x0F or not 0x10 <= b[i + 1] <= 0x1F:
            return
        op = b[i + 1]
        i += 2
        w = op & 1
        r = lambda n: uc.reg_read(getattr(X, 'UC_X86_REG_' + n))
        modrm = b[i]
        mod, rm = modrm >> 6, modrm & 7
        i += 1
        if mod == 3:
            loc = None
        else:
            ea = {0: r('BX') + r('SI'), 1: r('BX') + r('DI'), 2: r('BP') + r('SI'), 3: r('BP') + r('DI'),
                  4: r('SI'), 5: r('DI'), 6: r('BP'), 7: r('BX')}[rm]
            seg = 'SS' if rm in (2, 3, 6) else 'DS'
            if mod == 0 and rm == 6:
                ea, seg = b[i] | b[i + 1] << 8, 'DS'
                i += 2
            elif mod == 1:
                ea += b[i] - 256 if b[i] > 127 else b[i]
                i += 1
            elif mod == 2:
                ea += b[i] | b[i + 1] << 8
                i += 2
            loc = lin(r(seg_over or seg), ea & 0xFFFF)
        bit = b[i] if op >= 0x18 else r('CL')
        if op >= 0x18:
            i += 1
        bit &= 15 if w else 7
        regs = ([X.UC_X86_REG_AX, X.UC_X86_REG_CX, X.UC_X86_REG_DX, X.UC_X86_REG_BX, X.UC_X86_REG_SP,
                 X.UC_X86_REG_BP, X.UC_X86_REG_SI, X.UC_X86_REG_DI] if w else
                [X.UC_X86_REG_AL, X.UC_X86_REG_CL, X.UC_X86_REG_DL, X.UC_X86_REG_BL, X.UC_X86_REG_AH,
                 X.UC_X86_REG_CH, X.UC_X86_REG_DH, X.UC_X86_REG_BH])
        v = uc.reg_read(regs[rm]) if loc is None else int.from_bytes(uc.mem_read(loc, 2 if w else 1), 'little')
        kind, m = (op >> 1) & 3, 1 << bit   # TEST1, CLR1, SET1, NOT1
        fl = uc.reg_read(X.UC_X86_REG_EFLAGS)
        if kind == 0:
            fl = (fl & ~0x841) | (0x40 if not v & m else 0)
        else:
            v = v & ~m if kind == 1 else v | m if kind == 2 else v ^ m
            if loc is None:
                uc.reg_write(regs[rm], v)
            else:
                uc.mem_write(loc, v.to_bytes(2 if w else 1, 'little'))
        uc.reg_write(X.UC_X86_REG_EFLAGS, fl)
        uc.reg_write(X.UC_X86_REG_IP, uc.reg_read(X.UC_X86_REG_IP) + i)

    def rd(self, off, n):
        return bytes(self.uc.mem_read(lin(DS, off), n))

    def wr(self, off, data):
        self.uc.mem_write(lin(DS, off), bytes(data))

    def _call(self, ip, near, limit=20_000_000, **regs):
        uc = self.uc
        for s in (X.UC_X86_REG_DS, X.UC_X86_REG_ES, X.UC_X86_REG_SS):
            uc.reg_write(s, DS)
        sp = 0x9C80
        ret = (0xFFF0).to_bytes(2, 'little') + (b'' if near else (0xD667).to_bytes(2, 'little'))
        uc.mem_write(lin(DS, sp), ret)
        uc.reg_write(X.UC_X86_REG_SP, sp)
        for k, v in regs.items():
            uc.reg_write(getattr(X, 'UC_X86_REG_' + k.upper()), v)
        uc.reg_write(X.UC_X86_REG_CS, 0xD667)
        uc.emu_start(lin(0xD667, ip), lin(0xD667, 0xFFF0), count=limit)

    def program(self, block, params=range(9, 19)):
        """block: the effect block (29 bytes). Compiles, then passes each of effect 1's parameters
        through the parameter-change path (which sets what the compile leaves at defaults).
        Returns the 128 words the OS leaves in the MDE (last write per address)."""
        self.wr(0xA000, bytes(block) + bytes(40 - len(block)))
        self.wr(0xB6BD, (0xA000).to_bytes(2, 'little'))
        self._call(0x0666, near=False)
        for b in params:
            self._call(0x0833, near=True, di=0xA000, dx=b, si=0xA000 + b)
        words, cur = {}, [0] * 6
        for a, v in self.mde:
            if a < 6:
                cur[a] = v
            elif a == 6:
                words[v & 0x7F] = bytes(cur)
        return [words.get(k, self.rd(0xB6BF + 6 * k, 6)) for k in range(128)]

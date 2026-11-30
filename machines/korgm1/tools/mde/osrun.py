"""Run pieces of the Korg M1 OS (Rev 19) on a 16-bit x86 emulator, for the MDE decode.

The V50 is 8086/80186-compatible for what the OS's effect code uses. Memory: 64 KB RAM at 0x00000
(mirrored at 0x100000 so the OS's segment wrap, DS = 0xF75C, works), the 128 KB OS at 0xE0000.
Port writes are logged. Usage is from other scripts: OsRunner(os_image).
"""
import ctypes
import unicorn as U
import unicorn.x86_const as X

DS = 0xF75C


def lin(seg, off):
    return ((seg << 4) + off) & 0xFFFFF


class OsRunner:
    def __init__(self, os_image: bytes):
        assert len(os_image) == 0x20000
        self.uc = uc = U.Uc(U.UC_ARCH_X86, U.UC_MODE_16)
        self.ram = (ctypes.c_ubyte * 0x10000)()
        uc.mem_map_ptr(0x00000, 0x10000, U.UC_PROT_ALL, ctypes.addressof(self.ram))
        uc.mem_map_ptr(0x100000, 0x10000, U.UC_PROT_ALL, ctypes.addressof(self.ram))
        uc.mem_map(0x10000, 0xD0000)  # unused space, reads as zero
        uc.mem_map(0xE0000, 0x20000, U.UC_PROT_READ | U.UC_PROT_EXEC)
        uc.mem_write(0xE0000, os_image)
        self.os = os_image
        self.outs = []
        self.timer = 0
        uc.hook_add(U.UC_HOOK_INSN, self._out, None, 1, 0, X.UC_X86_INS_OUT)
        uc.hook_add(U.UC_HOOK_INSN, self._in, None, 1, 0, X.UC_X86_INS_IN)
        # the OS's tick counter (DS:0xC476) advances on every read, so busy-waits end
        t = (DS << 4) + 0xC476  # the CPU sees it above 1 MB, in the mirror
        uc.hook_add(U.UC_HOOK_MEM_READ, self._tick, None, t, t + 1)

    def _out(self, uc, port, size, value, _):
        self.outs.append((port, value & 0xFF))

    def _in(self, uc, port, size, _):
        return 0

    def _tick(self, uc, access, addr, size, value, _):
        self.timer = (self.timer + 1) & 0xFFFF
        a = lin(DS, 0xC476) & 0xFFFF
        self.ram[a] = self.timer & 0xFF
        self.ram[a + 1] = self.timer >> 8

    def rd(self, off, n):  # DS-relative
        return bytes(self.uc.mem_read(lin(DS, off), n))

    def wr(self, off, data):
        self.uc.mem_write(lin(DS, off), bytes(data))

    def call_near(self, cs, ip, limit=5_000_000, **regs):
        uc = self.uc
        for r, s in (('ds', X.UC_X86_REG_DS), ('es', X.UC_X86_REG_ES), ('ss', X.UC_X86_REG_SS)):
            uc.reg_write(s, DS)
        uc.reg_write(X.UC_X86_REG_SP, 0x9400)
        uc.reg_write(X.UC_X86_REG_BP, 0x9400)
        for k, v in regs.items():
            uc.reg_write(getattr(X, 'UC_X86_REG_' + k.upper()), v)
        sp = 0x9400 - 2
        uc.mem_write(lin(DS, sp), (0xFFF0).to_bytes(2, 'little'))  # return to cs:FFF0
        uc.reg_write(X.UC_X86_REG_SP, sp)
        uc.reg_write(X.UC_X86_REG_CS, cs)
        uc.emu_start(lin(cs, ip), lin(cs, 0xFFF0), count=limit)
        return uc.reg_read(X.UC_X86_REG_IP)

"""Boot the Rev 19 OS on a 16-bit x86 emulator and log its I/O, to scope the V50 port."""
import sys, collections
import unicorn as U
import unicorn.x86_const as X
os_image = open(sys.argv[1], 'rb').read()
N = int(sys.argv[2]) if len(sys.argv) > 2 else 2_000_000
uc = U.Uc(U.UC_ARCH_X86, U.UC_MODE_16)
uc.mem_map(0, 0x100000)
uc.mem_map(0x100000, 0x10000)
uc.mem_write(0xE0000, os_image)
ports = collections.Counter(); first = {}
log = []
def out(uc, port, size, value, _):
    ports[('out', port)] += 1
    if len(log) < 4000: log.append(('out', port, value, uc.reg_read(X.UC_X86_REG_CS), uc.reg_read(X.UC_X86_REG_IP)))
def inp(uc, port, size, _):
    ports[('in', port)] += 1
    if len(log) < 4000: log.append(('in', port, 0, uc.reg_read(X.UC_X86_REG_CS), uc.reg_read(X.UC_X86_REG_IP)))
    return 0
uc.hook_add(U.UC_HOOK_INSN, out, None, 1, 0, X.UC_X86_INS_OUT)
uc.hook_add(U.UC_HOOK_INSN, inp, None, 1, 0, X.UC_X86_INS_IN)
# mirror: keep 0x100000.. in sync isn't automatic; map alias by copying RAM page writes is complex - use mem hook
uc.reg_write(X.UC_X86_REG_CS, 0xF000)
pcs = collections.Counter()
def code(uc, addr, size, _):
    pcs[addr] += 1
uc.hook_add(U.UC_HOOK_CODE, code)
try:
    uc.emu_start(0xFFFF0, 0xFFFFF, count=N)
except U.UcError as e:
    print('stop', e, hex(uc.reg_read(X.UC_X86_REG_CS)), hex(uc.reg_read(X.UC_X86_REG_IP)))
print('cs:ip', hex(uc.reg_read(X.UC_X86_REG_CS)), hex(uc.reg_read(X.UC_X86_REG_IP)))
for k, v in sorted(ports.items(), key=lambda kv: kv[0][1]): print(k[0], hex(k[1]), v)
print('hot pcs', [(hex(a), c) for a, c in pcs.most_common(12)])
for l in log[:60]: print(l[0], hex(l[1]), hex(l[2]), '%04x:%04x' % (l[3], l[4]))

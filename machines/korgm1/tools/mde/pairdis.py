"""Print a program as instructions I_k = address/R-W/operand from word k, op/coefficient/flags from word k+1."""
from fields import fields


def coef(f):
    v = f['C'] / 512
    return -v if f['S'] else v


def pairdis(prog, rng):
    lines = []
    for k in rng:
        a = fields(prog[k]); b = fields(prog[(k + 1) % 128])
        rw = 'W' if b['P'] else 'R'
        src = {0: 'm0', 1: 's1', 2: 'm2', 3: 's3', 4: 'A', 5: 'B', 6: 'C', 7: 'D'}[a['src']]
        fl = ' '.join(f"{n}={b[n]:x}" for n in ('F8', 'b10', 'G', 'H') if b[n])
        fl_a = ' '.join(f"{n}={a[n]:x}" for n in ('F8', 'b10', 'G', 'H') if a[n])
        lines.append(f"I{k:3d} {rw} {a['A']:04x}  X={src:2s}  op{b['op']} c={coef(b):+.3f}  {fl:22s} | own: {fl_a}")
    return '\n'.join(lines)

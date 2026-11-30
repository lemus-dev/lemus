"""Disassemble an MDE program with the decoded pairing: instruction k = address, operand and coefficient
from word k; op, write flag and F8 from word k+1."""
from fields import fields

SRC = {0: 'MR', 1: 'ACC', 2: 'S2', 3: 'S3', 4: 'busA', 5: 'busB', 6: 'busC', 7: 'busD'}


def coef(f):
    v = f['C'] / 512
    return -v if f['S'] else v


def ins(prog, k):
    a = fields(prog[k]); b = fields(prog[(k + 1) % 128])
    X = SRC[a['src']]
    c = coef(a)
    op = b['op']
    if op == 1:
        alu = f"ACC = ACC*{c:+.4f} + {X}"
    elif op == 2:
        alu = f"ACC += {X}*{c:+.4f}"
    elif op == 3:
        alu = f"ACC = T + {X}*{c:+.4f}"
    else:
        alu = f"ACC = {X}*{c:+.4f}"
    mem = f"{'WR' if b['P'] else 'rd'} [{a['A']:04x}]"
    t = '  T=ACC' if b['F8'] else ''
    extra = ' '.join(f"{n}={a[n]:x}" for n in ('b10', 'G', 'H') if a[n]) + ('  b4_7' if a['b4_7'] else '') + ('  b5_5' if a['b5_5'] else '')
    return f"{k:3d}  {mem}  {alu:34s}{t:7s} {extra}"


def dis(prog, rng):
    return '\n'.join(ins(prog, k) for k in rng)

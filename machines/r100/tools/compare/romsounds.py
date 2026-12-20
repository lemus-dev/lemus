"""The R-100's sound ROM: the 24 sounds' page ranges (firmware tables at E4E1/E4F9, both
revisions) and the 12-bit sample word decoded.

Word layout (docs/pcm.md, "Samples"): bit 11 the sign, bits 10-0 the magnitude's log2 in 1/128
octave steps: 2^((w & 0x7ff) / 128). The older readings ('hid': bits 10-8 an exponent, 7-0 a
mantissa with a hidden bit; 'nohid'; 'lin') are kept for comparisons.
"""
import os
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROMS = os.path.join(HERE, '..', '..', '..', '..', '..', 'private', 'roms', 'r100')
KITS = {'KAA': 'kawai_mn234001kaa.u20', 'KAB': 'other-kits/r50e-kab.bin', 'KAC': 'other-kits/r50-kac.bin'}
START = [0x01, 0x17, 0x40, 0x46, 0x4d, 0xfc, 0xc0, 0x80, 0x05, 0x20, 0xed, 0x6d,
         0x3a, 0x57, 0xb1, 0xa3, 0x13, 0x30, 0xf2, 0xf5, 0xe8, 0x73, 0x36, 0xd8]
END = [0x05, 0x20, 0x46, 0x4d, 0x57, 0x100, 0xd8, 0xa3, 0x13, 0x30, 0xf2, 0x73,
       0x40, 0x6d, 0xc0, 0xb1, 0x17, 0x36, 0xf5, 0xfc, 0xed, 0x80, 0x3a, 0xe8]
NAMES_KAA = ['BD1', 'SD1', 'TOM HI', 'TOM MID', 'TOM LO', 'HH CLOSE', 'RIDE 1', 'CRASH 1',
             'BD2', 'SD2', 'COWBELL', 'CLAPS', 'SHAKER', 'HH OPEN', 'RIDE 2', 'CRASH 2',
             'BD3', 'SD3', 'AGOGO', 'CONGA', 'TAMBOURINE', 'TIMBALE', 'CLAVES', 'CHINA']


def words(kit='KAA'):
    return np.frombuffer(open(os.path.join(ROMS, KITS[kit]), 'rb').read(), dtype='<u2').astype(np.int64)


def decode(w, law='log'):
    s = (w >> 11) & 1
    if law == 'log':
        return np.where(s == 1, -1.0, 1.0) * np.round(2.0 ** ((w & 0x7ff) / 128.0))
    e = (w >> 8) & 7
    m = w & 0xff
    if law == 'hid':
        mag = np.where(e == 0, m, (m + 256) << np.maximum(e - 1, 0))
    elif law == 'nohid':
        mag = m << e
    elif law == 'lin':
        mag = w & 0x7ff
    else:
        raise ValueError(law)
    return np.where(s == 1, -mag, mag).astype(np.float64)


def sound(i, kit='KAA', law='log', trim=True):
    w = words(kit)[START[i] * 1024:END[i] * 1024]
    if trim:
        nz = np.nonzero(w)[0]
        w = w[:nz[-1] + 1] if len(nz) else w[:0]
    return decode(w, law)

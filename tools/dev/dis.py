"""Disassemble a range of a DOL: python -I tools/dev/dis.py <main.dol> <addr> [count]"""
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'recomp'))
from dol import Dol  # noqa: E402
from ppc import decode  # noqa: E402

d = Dol(sys.argv[1])
a = int(sys.argv[2], 16)
n = int(sys.argv[3]) if len(sys.argv) > 3 else 40
for i in range(n):
    w = d.read32(a + 4 * i)
    if w is None:
        break
    ins = decode(w, a + 4 * i)
    print(f'{a + 4 * i:08X}  {w:08X}  {ins}')

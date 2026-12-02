"""Which unresolved branch targets of overlay modules come from reachable code (real problems) rather
than from data words decoded as instructions.  python -I tools/dev/unresolved_reach.py [TAG ...]"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'recomp'))
import analyze  # noqa: E402
import recomp  # noqa: E402

ROOT = os.path.join(HERE, '..', '..')
images = recomp.load_overlays(os.path.join(ROOT, 'config', 'overlays.txt'), os.path.join(ROOT, 'orig', 'files'))
want = set(sys.argv[1:])
import json  # noqa: E402
dol_funcs = json.load(open(os.path.join(ROOT, 'build', 'analysis', 'functions.json')))['functions']
externals = {f['addr']: 'f_' for f in dol_funcs}
for img in sorted(images, key=lambda m: not m.fixed):
    if want and img.tag not in want:
        continue
    an = analyze.ModuleAnalysis(img)
    funcs = an.run()
    reach = set()
    for f in funcs:
        reach |= an._reachable(f['addr'], f['addr'] + f['size'])
    g = recomp.Gen(img, {'functions': funcs, 'jump_tables': {str(k): v for k, v in an.tables.items()}}, {}, [],
                   prefix='x_', externals=dict(externals))
    if img.tag == 'CLV':
        externals.update({a: 'clv' for a in g.starts})
    real = []
    for f in funcs:
        for a in range(f['addr'], f['addr'] + f['size'], 4):
            i = g.insns[a]
            if a in reach and i.op in ('b', 'bc'):
                t = i.target
                if t in g.unresolved or (i.lk and t not in g.starts and t not in g.entry_set and not g._external(t)):
                    real.append((a, t, i.op, i.lk))
    print(f'{img.tag}: {len(g.unresolved)} unresolved, {len(real)} from reachable code', end='')
    print(''.join(f'\n   {a:08X} {op}{"l" if lk else ""} -> {t:08X}' for a, t, op, lk in real[:10]))

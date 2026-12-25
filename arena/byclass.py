#!/usr/bin/env python3
"""Results by the class of the two start heroes (Barbarian A4 D0, Battle Mage A2 D1 on day 1).
usage: byclass.py GLOB...   - games against another AI ('mine' set) or mirror games"""
import json, glob, sys, collections
def cls(p):
    a, d = p[13], p[14]
    return 'Barb' if a >= 4 and d == 0 else 'Mage' if a == 2 and d == 1 else f'A{a}D{d}'
tab = collections.defaultdict(lambda: [0, 0, 0])
for pat in sys.argv[1:]:
    for folder in sorted(glob.glob(pat)):
        try: lines = open(folder + '/results.jsonl').read().splitlines()
        except OSError: continue
        for l in lines:
            d = json.loads(l); r = d['result']; tl = r.get('timeline') or []
            if not tl: continue
            p = tl[0]['players']
            mine = d.get('mine') or []
            mine = mine[0] if isinstance(mine, list) and mine else mine
            if not mine: continue
            other = 'blue' if mine == 'red' else 'red'
            key = (cls(p[mine]), cls(p[other]))
            w = r.get('winner') or ''
            tab[key][0 if w == mine else 1 if w == other else 2] += 1
print('ours  theirs   won lost open   score')
tot = [0, 0, 0]
for k in sorted(tab):
    w, l, o = tab[k]; n = w + l + o
    print(f'{k[0]:5} {k[1]:6} {w:5} {l:4} {o:4}   {(w + 0.5 * o) / n:.3f}  (n={n})')

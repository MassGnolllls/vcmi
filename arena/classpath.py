#!/usr/bin/env python3
"""Average course of the games by the class of our start hero and theirs. usage: classpath.py GLOB... [--days 14,28,42,56,84]"""
import json, glob, sys, collections, statistics as st
days = [14, 28, 42, 56, 84]
args = []
for i, a in enumerate(sys.argv[1:], 1):
    if a == '--days': days = [int(x) for x in sys.argv[i + 1].split(',')]
    elif not sys.argv[i - 1] == '--days': args.append(a)
def cls(p):
    a, d = p[13], p[14]
    return 'Barb' if a >= 4 and d == 0 else 'Mage' if a <= 3 else 'A4+'
groups = collections.defaultdict(list)
for pat in args:
    for folder in sorted(glob.glob(pat)):
        try: lines = open(folder + '/results.jsonl').read().splitlines()
        except OSError: continue
        for l in lines:
            d = json.loads(l); r = d['result']; tl = r.get('timeline') or []
            mine = d.get('mine') or []
            mine = mine[0] if isinstance(mine, list) and mine else mine
            if not tl or not mine: continue
            other = 'blue' if mine == 'red' else 'red'
            p = tl[0]['players']
            groups[(cls(p[mine]), cls(p[other]))].append((tl, mine, other, r))
def at(tl, day, col, idx):
    row = next((x for x in tl if x['day'] == day), None)
    return row['players'][col][idx] if row and col in row['players'] else None
def mean(xs):
    xs = [x for x in xs if x is not None]
    return st.mean(xs) if xs else float('nan')
names = [('army', 0), ('main', 11), ('towns', 1), ('level', 6), ('A', 13), ('D', 14), ('fight%', 18), ('income', 3)]
for key in sorted(groups):
    g = groups[key]
    print(f'--- ours {key[0]} / theirs {key[1]}: {len(g)} games')
    for day in days:
        alive = [x for x in g if at(x[0], day, x[1], 0) is not None]
        if not alive: continue
        line = f'  day {day:3} (n={len(alive):2}): '
        for nm, idx in names:
            a = mean([at(x[0], day, x[1], idx) for x in alive]); b = mean([at(x[0], day, x[2], idx) for x in alive])
            if nm in ('army', 'main', 'income'): line += f'{nm} {a/1000:.0f}k:{b/1000:.0f}k  '
            else: line += f'{nm} {a:.1f}:{b:.1f}  '
        print(line)

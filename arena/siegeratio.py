#!/usr/bin/env python3
"""Battles at towns (defender >= MIN): outcome by the ratio of the armies, for our attacks and for attacks on us.
usage: siegeratio.py GLOB... [--min 20000]"""
import json, glob, sys, collections
MIN = 20000
args = []
i = 1
while i < len(sys.argv):
    if sys.argv[i] == '--min': MIN = int(sys.argv[i + 1]); i += 2
    else: args.append(sys.argv[i]); i += 1
bins = [0, 0.8, 1.0, 1.2, 1.4, 1.6, 1.8, 2.0, 2.5, 3.0, 99]
tab = {k: collections.defaultdict(lambda: [0, 0, 0.0, 0.0]) for k in ('we attack town+hero', 'we attack town, no hero', 'they attack town+hero', 'they attack town, no hero', 'we attack in the field', 'they attack in the field')}
for pat in args:
    for folder in sorted(glob.glob(pat)):
        try: lines = open(folder + '/results.jsonl').read().splitlines()
        except OSError: continue
        for l in lines:
            d = json.loads(l); r = d['result']
            mine = d.get('mine') or []
            mine = mine[0] if isinstance(mine, list) and mine else mine
            if not mine: continue
            me = 0 if mine == 'red' else 1
            for b in r.get('playerBattles') or []:
                day, att, dfn, aa, da, al, dl, win, at_town, led = b[:10]
                if da < MIN or aa <= 0: continue
                ratio = aa / da
                k = next(j for j in range(len(bins) - 1) if bins[j] <= ratio < bins[j + 1])
                who = 'we' if att == me else 'they'
                kind = f'{who} attack ' + (('town+hero' if led else 'town, no hero') if at_town else 'in the field')
                t = tab[kind][k]
                t[0] += 1; t[1] += 1 if win == 0 else 0; t[2] += al / aa; t[3] += dl / da
for kind, t in tab.items():
    print(kind)
    for k in sorted(t):
        n, w, al, dl = t[k]
        print(f'   ratio {bins[k]:.1f}-{bins[k+1]:.1f}: {n:4} battles, attacker wins {w:4} ({w/n:.0%}), attacker loses {al/n:.0%} of its army, defender {dl/n:.0%}')

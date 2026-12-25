#!/usr/bin/env python3
"""Games in which a player lost its last town and came back (took a town within the seven days).
usage: revive.py GLOB...   (run folders with results.jsonl)"""
import json, glob, sys, collections
tot = collections.Counter()
rows = []
for pat in sys.argv[1:]:
    for folder in sorted(glob.glob(pat)):
        try:
            lines = open(folder + '/results.jsonl').read().splitlines()
        except OSError:
            continue
        for l in lines:
            d = json.loads(l); r = d['result']
            mine = d.get('mine') or []
            mine = mine[0] if isinstance(mine, list) and mine else mine
            tl = r.get('timeline') or []
            for colour in ('red', 'blue'):
                zero = None; revived = []; first_zero = None
                for row in tl:
                    p = row['players'].get(colour)
                    if not p: continue
                    if p[1] == 0 and zero is None:
                        zero = row['day']; first_zero = first_zero or row['day']
                    elif p[1] > 0 and zero is not None:
                        revived.append((zero, row['day'])); zero = None
                tot['sides'] += 1
                if first_zero is None: continue
                tot['lost last town'] += 1
                who = 'opp' if (mine and colour != mine) else ('mine' if mine else 'mirror')
                if revived:
                    tot['came back'] += 1
                    tot['came back ' + who] += 1
                    out = r['outcome']; win = r.get('winner') or '-'
                    tot['came back, then ' + ('lost' if win and win != colour and win != '-' else 'open' if win in ('', '-', None) else 'won')] += 1
                    rows.append((folder.split('/')[-1], d['match'], colour, who, revived, out, r['day'], win))
                else:
                    tot['no come back ' + who] += 1
for k in sorted(tot): print(f'{k}: {tot[k]}')
for row in rows[:60]: print(*row)

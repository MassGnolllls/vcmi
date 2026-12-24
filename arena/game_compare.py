#!/usr/bin/env python3
"""games.py VARIANT CONTROL: whole games, the same maps, seeds and seats - what did the variant change?
Both folders hold run_tournament results of ClaudeAI against the same opponent. Compared per game:
result, share of all army value, towns, the day the game ended."""
import os
def _folder(d):
    """a results folder: a path, or a name below $ARENA_RUNS"""
    return d if os.path.isdir(d) else os.path.join(os.environ.get('ARENA_RUNS', '.'), d)

import json, math, sys
def load(names):
    out = {}
    for d in names.split(","):
      if True:
        for line in open(os.path.join(_folder(d), 'results.jsonl')):
            r = json.loads(line); res = r.get('result') or {}
            ps = res.get('players') or {}
            mine = [c for c in ps if ps[c].get('ai') == 'ClaudeAI']
            if len(mine) != 1 or len(ps) != 2: continue
            me = mine[0]; other = [c for c in ps if c != me][0]
            a, b = ps[me], ps[other]
            tot = a.get('armyStrength', 0) + b.get('armyStrength', 0)
            won = 1.0 if res.get('winner') == me else (0.0 if res.get('winner') == other else 0.5)
            out[(res.get('map') or r.get('map'), r.get('seed'), me)] = dict(won=won, share=a.get('armyStrength', 0) / tot if tot else 0.5, towns=a.get('towns', 0) - b.get('towns', 0),
                                        day=res.get('day'), level=a.get('maxHeroLevel', 0) - b.get('maxHeroLevel', 0), army=a.get('armyStrength', 0), sec=res.get('wallTimeSec', 0))
    return out
v, c = load(sys.argv[1]), load(sys.argv[2])
keys = sorted(set(v) & set(c))
def stat(x):
    m = sum(x) / len(x)
    sd = math.sqrt(sum((i - m) ** 2 for i in x) / (len(x) - 1)) if len(x) > 1 else 0
    return m, 1.96 * sd / math.sqrt(len(x))
print(f'{sys.argv[1]} against {sys.argv[2]}: {len(keys)} games on the same map, seed and seat')
for name in ('won', 'share', 'towns', 'level'):
    mv, _ = stat([v[k][name] for k in keys]); mc, _ = stat([c[k][name] for k in keys]); d, ci = stat([v[k][name] - c[k][name] for k in keys])
    print(f'  {name:6s} variant {mv:+.3f}  control {mc:+.3f}  difference {d:+.3f} ± {ci:.3f}')
dec = lambda x: sum(1 for k in keys if x[k]['won'] != 0.5)
print(f'  decided games: variant {dec(v)}, control {dec(c)}; wins {sum(1 for k in keys if v[k]["won"]==1)} vs {sum(1 for k in keys if c[k]["won"]==1)}; '
      f'losses {sum(1 for k in keys if v[k]["won"]==0)} vs {sum(1 for k in keys if c[k]["won"]==0)}; cpu {sum(v[k]["sec"] for k in keys):.0f}s vs {sum(c[k]["sec"] for k in keys):.0f}s')
if '-v' in sys.argv:
    for k in keys:
        print('   ', k[0].split('/')[-1], k[1], k[2], f"won {v[k]['won']}/{c[k]['won']} share {v[k]['share']:.2f}/{c[k]['share']:.2f} towns {v[k]['towns']:+d}/{c[k]['towns']:+d} day {v[k]['day']}/{c[k]['day']}")

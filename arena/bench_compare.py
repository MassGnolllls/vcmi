#!/usr/bin/env python3
"""cmp.py VARIANT BASE: paired comparison of two guard_bench result folders, battle by battle."""
import os
def _folder(d):
    """a results folder: a path, or a name below $ARENA_RUNS"""
    return d if os.path.isdir(d) else os.path.join(os.environ.get('ARENA_RUNS', '.'), d)

import json, math, sys
def load(d):
    out = {}
    for line in open(os.path.join(_folder(d), 'results.jsonl')):
        r = json.loads(line)
        out[r.get('map') or r.get('name')] = r
    return out
def won(r):
    b = (r.get('result') or {}).get('battle') or {}
    return b.get('winnerSide') == 'attacker'
def loss(r):
    b = (r.get('result') or {}).get('battle') or {}
    if not b.get('sides'):
        return None
    hero = b['sides'][0]
    return min(1.0, hero['lostStrength'] / hero['initialStrength']) if won(r) else 1.0
a, b = load(sys.argv[1]), load(sys.argv[2])
keys = sorted(k for k in set(a) & set(b) if loss(a[k]) is not None and loss(b[k]) is not None)
d = [loss(a[k]) - loss(b[k]) for k in keys]
n = len(d); m = sum(d) / n; sd = math.sqrt(sum((x - m) ** 2 for x in d) / (n - 1))
better = sum(1 for x in d if x < -1e-9); worse = sum(1 for x in d if x > 1e-9)
wa = sum(1 for k in keys if won(a[k])); wb = sum(1 for k in keys if won(b[k]))
sec = lambda x: sum(r.get('wallSec', 0) for r in x.values())
print(f'{sys.argv[1]} vs {sys.argv[2]}: n={n} loss {sum(loss(a[k]) for k in keys)/n:.4f} vs {sum(loss(b[k]) for k in keys)/n:.4f} '
      f'diff {m:+.4f} ± {1.96*sd/math.sqrt(n):.4f} | better {better} worse {worse} same {n-better-worse} | won {wa} vs {wb} | cpu {sec(a):.0f}s vs {sec(b):.0f}s')

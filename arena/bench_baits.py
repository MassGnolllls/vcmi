#!/usr/bin/env python3
"""baits.py [PREFIX]: what do single creatures in front save, and can the forecast choose their number?
Reads the three runs PREFIX0, PREFIX1, PREFIX2 (default sb): the same battles with 0, 1 and 2 single
creatures split off the cheapest stack. Policies are judged on the real results."""
import os
def _folder(d):
    """a results folder: a path, or a name below $ARENA_RUNS"""
    return d if os.path.isdir(d) else os.path.join(os.environ.get('ARENA_RUNS', '.'), d)

import json, math, re, sys
prefix = sys.argv[1] if len(sys.argv) > 1 else 'sb'
def floss(own, enemy, before):
    if own <= 0 or before <= 0: return 1.0
    if enemy <= 0: return max(0.0, 1.0 - own / before)
    return 1.0 - (own - enemy) / before if own > enemy else 1.0
runs = []
for n in (0, 1, 2):
    d = {}
    for line in open(os.path.join(_folder(f'{prefix}{n}'), 'results.jsonl')):
        r = json.loads(line); b = (r.get('result') or {}).get('battle') or {}
        if not b.get('sides'): continue
        h = b['sides'][0]; won = b.get('winnerSide') == 'attacker'
        key = re.sub(r'(__\d+)[A-Z]+\d$', r'\1', r['map'].rsplit('/', 1)[-1].upper())  # the set's tag (SHB0, GAB1 ...) off
        p = r.get('planforecast')
        d[key] = (min(1.0, h['lostStrength'] / h['initialStrength']) if won else 1.0,
                  floss(p[2], p[3], p[0]) if p and len(p) >= 4 else None, won, h['initialStrength'])
    runs.append(d)
keys = sorted(k for k in runs[0] if k in runs[1] and k in runs[2] and all(runs[i][k][1] is not None for i in range(3)))
N = len(keys)
def stat(vals):
    m = sum(vals) / len(vals); sd = math.sqrt(sum((v - m) ** 2 for v in vals) / (len(vals) - 1))
    return m, 1.96 * sd / math.sqrt(len(vals))
def show(label, pick, sub=None):
    ks = sub or keys
    base = [runs[0][k][0] for k in ks]
    got = [runs[pick(k)][k][0] for k in ks]
    m, _ = stat(got); d, ci = stat([g - b for g, b in zip(got, base)])
    used = [pick(k) for k in ks]
    print(f'  {label:44s} loss {m:.4f}  vs none {d:+.4f} ± {ci:.4f}  uses 0/1/2: {used.count(0)}/{used.count(1)}/{used.count(2)}  won {sum(runs[pick(k)][k][2] for k in ks)}')
def argmin_forecast(margin):
    def pick(k):
        f = [runs[i][k][1] for i in range(3)]
        best = 0
        for i in (1, 2):
            if f[i] < f[best] - margin: best = i
        return best
    return pick
def report(title, sub=None):
    ks = sub or keys
    print(f'{title}: {len(ks)} battles')
    show('never', lambda k: 0, sub); show('always one', lambda k: 1, sub); show('always two', lambda k: 2, sub)
    show('by forecast (any gain)', argmin_forecast(0.0), sub)
    show('by forecast (gain > 0.01)', argmin_forecast(0.01), sub)
    show('by forecast (gain > 0.03)', argmin_forecast(0.03), sub)
    show('oracle (best real result; includes luck)', lambda k: min(range(3), key=lambda i: runs[i][k][0]), sub)
report('all')
for tag in ('R030', 'R050', 'R080'):
    report(f'guards {tag}', [k for k in keys if tag in k])
# how well does the forecast rank the formations?
agree = sum(1 for k in keys if min(range(3), key=lambda i: runs[i][k][1]) == min(range(3), key=lambda i: runs[i][k][0]))
print(f'forecast picks the formation that was really best in {agree} of {N} battles')
err = [abs(runs[i][k][1] - runs[i][k][0]) for k in keys for i in range(3)]
print(f'forecast error (mean absolute): {sum(err)/len(err):.3f}')

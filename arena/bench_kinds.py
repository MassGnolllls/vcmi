#!/usr/bin/env python3
"""bykind.py RUN [BASE]: losses by kind of guard (shooter, flyer, other) and by ratio; with BASE the paired difference."""
import os
def _folder(d):
    """a results folder: a path, or a name below $ARENA_RUNS"""
    return d if os.path.isdir(d) else os.path.join(os.environ.get('ARENA_RUNS', '.'), d)

import json, glob, re, sys, math, os
def clean(t): return re.sub(r'(?m)//.*$', '', t)
kinds = {}
files = glob.glob(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'config', 'creatures', '*.json')) + glob.glob(os.path.expanduser('~/.local/share/vcmi/Mods/hota/**/creatures/*.json'), recursive=True)
for f in files:
    try: d = json.loads(clean(open(f, encoding='utf-8-sig').read()))
    except Exception: continue
    for name, c in d.items():
        if not isinstance(c, dict): continue
        ab = json.dumps(c.get('abilities', {})).upper()
        kinds[name.lower()] = 'shooter' if '"SHOOTER"' in ab else ('flyer' if '"FLYING"' in ab else 'walker')
def load(d):
    out = {}
    for line in open(os.path.join(_folder(d), 'results.jsonl')):
        r = json.loads(line); b = (r.get('result') or {}).get('battle') or {}
        if not b.get('sides'): continue
        h = b['sides'][0]; won = b.get('winnerSide') == 'attacker'
        out[r['map']] = min(1.0, h['lostStrength'] / h['initialStrength']) if won else 1.0
    return out
a = load(sys.argv[1]); b = load(sys.argv[2]) if len(sys.argv) > 2 else None
def kind(m):
    n = m.rsplit('/', 1)[-1].lower().split('__')[0]
    return kinds.get(n.split('-')[-1], '?')
rows = {}
for m, l in a.items():
    if b is not None and m not in b: continue
    ratio = re.search(r'__R(\d+)__', m.upper()).group(1)
    for key in (kind(m), 'ratio ' + ratio, kind(m) + ' ' + ratio, 'all'):
        rows.setdefault(key, []).append((l, b[m] if b else None))
for key in sorted(rows):
    v = rows[key]; n = len(v); m = sum(x[0] for x in v) / n
    line = f'{key:14s} n={n:4d} loss {m:.3f}'
    if b:
        d = [x[0] - x[1] for x in v]; md = sum(d) / n
        sd = math.sqrt(sum((x - md) ** 2 for x in d) / max(1, n - 1))
        line += f'  base {sum(x[1] for x in v)/n:.3f}  diff {md:+.4f} ± {1.96*sd/math.sqrt(n):.4f}'
    print(line)

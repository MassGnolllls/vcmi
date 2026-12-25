#!/usr/bin/env python3
"""Per run folder: the matches in which our start hero is (or may be) a Battle Mage - attack below 4 on day 1,
or attack 4 with defence (a Barbarian starts A4 D0, a Battle Mage A2 D1; artifacts picked up on day 1 can blur it).
usage: mage_games.py FOLDER   -> comma-separated match numbers (empty if none)"""
import json, sys
out = []
try:
    for l in open(sys.argv[1] + '/results.jsonl'):
        d = json.loads(l); tl = d['result'].get('timeline') or []
        mine = d.get('mine') or []
        mine = mine[0] if isinstance(mine, list) and mine else mine
        if not tl or not mine: continue
        p = tl[0]['players'][mine]
        if p[13] < 4 or (p[13] == 4 and p[14] >= 1): out.append(d['match'])
except OSError:
    pass
print(','.join(str(m) for m in sorted(out)))

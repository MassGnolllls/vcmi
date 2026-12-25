#!/usr/bin/env python3
"""Share of all troops the main hero leads, by day, ours and theirs. usage: shares.py NAME=GLOB..."""
import json, glob, sys, os, statistics as st
def share(p):
    tot = p[0] + p[12]
    return p[11] / tot if tot > 0 else None
for arg in sys.argv[1:]:
    name, pat = arg.split('=', 1)
    rows = {}
    for folder in sorted(glob.glob(pat)):
        if not os.path.isdir(folder): continue
        for l in open(folder + '/results.jsonl'):
            d = json.loads(l); r = d['result']; mine = d['mine'][0]; other = 'blue' if mine == 'red' else 'red'
            for row in r['timeline']:
                day = row['day']
                if day in (14, 28, 42, 56, 70, 84, 98):
                    a = share(row['players'][mine]); b = share(row['players'][other])
                    pm = row['players'][mine]; po = row['players'][other]
                    rows.setdefault(day, []).append((a, b, pm[11], po[11], pm[0] + pm[12], po[0] + po[12]))
    print(name)
    for day in sorted(rows):
        x = [r for r in rows[day] if r[0] is not None and r[1] is not None]
        print(f'  day {day:3} n={len(x):2}: share of the main hero  ours {st.mean(r[0] for r in x):.2f}  theirs {st.mean(r[1] for r in x):.2f} | main army ours {st.mean(r[2] for r in x)/1000:.0f}k theirs {st.mean(r[3] for r in x)/1000:.0f}k | all troops ours {st.mean(r[4] for r in x)/1000:.0f}k theirs {st.mean(r[5] for r in x)/1000:.0f}k')

#!/usr/bin/env python3
"""From logged games: hero battles by the model ratio (attacker strength / defender strength, hero factors in,
walls not), in the field and at the walls, by who attacks. usage: modelratio.py FOLDER_GLOB... [--min 20000]"""
import json, glob, sys, re, collections
MIN = 20000
args = []
i = 1
while i < len(sys.argv):
    if sys.argv[i] == '--min': MIN = int(sys.argv[i + 1]); i += 2
    else: args.append(sys.argv[i]); i += 1
rx = re.compile(r'FairAI (red|blue) day \d+: hero battle on day (\d+) \(we attack(, at the walls)?\) against (\S+): our (\d+) x ([\d.]+), their (\d+) x ([\d.]+) - model ratio ([\d.]+) - (won|lost), we lost (\d+) %, they (\d+) %')
bins = [0, 0.8, 1.0, 1.15, 1.3, 1.5, 1.75, 2.0, 2.5, 3.0, 999]
tab = collections.defaultdict(lambda: collections.defaultdict(lambda: [0, 0, 0.0, 0.0]))
seen = set()
for pat in args:
    for folder in sorted(glob.glob(pat)):
        try:
            d = json.loads(open(folder + '/results.jsonl').readline())
        except (OSError, ValueError):
            continue
        mine = d.get('mine') or []
        mine = mine[0] if isinstance(mine, list) and mine else mine
        opp = 'mirror' if not mine else None
        for log in glob.glob(folder + '/logs_*/VCMI_Client_log.txt'):
            for line in open(log, errors='replace'):
                if 'hero battle on day' not in line: continue
                m = rx.search(line)
                if not m: continue
                col, day, walls, enemy, oa, of, ta, tf, ratio, res, wl, tl = m.groups()
                oa, ta = int(oa), int(ta)
                if min(oa, ta) < MIN: continue
                key = (folder, col, day, enemy, oa, ta)
                if key in seen: continue
                seen.add(key)
                who = 'mirror' if not mine else ('Claude AI' if col == mine else 'opponent')
                kind = who + ' attacks ' + ('at the walls' if walls else 'in the field')
                r = float(ratio)
                k = next(j for j in range(len(bins) - 1) if bins[j] <= r < bins[j + 1])
                t = tab[kind][k]
                t[0] += 1; t[1] += res == 'won'; t[2] += int(wl); t[3] += int(tl)
for kind in sorted(tab):
    print(kind)
    for k in sorted(tab[kind]):
        n, w, al, dl = tab[kind][k]
        print(f'   model ratio {bins[k]:.2f}-{bins[k+1]:.2f}: {n:3} battles, attacker wins {w:3} ({w/n:.0%}), attacker loses {al/n:.0f} %, defender {dl/n:.0f} %')

#!/usr/bin/env python3
"""Where our troops die against the other player, per game (thousand army value): as attacker / as defender in the
field / in a town with a hero / in a town without a hero - and the same for the opponent. usage: lossmap.py NAME=GLOB..."""
import json, glob, sys, os, collections
for arg in sys.argv[1:]:
    name, pat = arg.split('=', 1)
    tot = collections.Counter(); games = 0
    for folder in sorted(glob.glob(pat)):
        if not os.path.isdir(folder): continue
        for l in open(folder + '/results.jsonl'):
            d = json.loads(l); r = d['result']; mine = d.get('mine') or []
            mine = mine[0] if isinstance(mine, list) and mine else mine
            if not mine: continue
            me = 0 if mine == 'red' else 1
            games += 1
            for b in r.get('playerBattles') or []:
                day, att, dfn, aa, da, al, dl, win, at_town, led = b[:10]
                who = 'we' if att == me else 'they'
                tot[(who, 'attacker')] += al
                other = 'they' if who == 'we' else 'we'
                place = ('town with hero' if led else 'town without hero') if at_town else 'field'
                tot[(other, place)] += dl
                tot[(other, place, 'n')] += 1 if da >= 30000 else 0
    print(f'{name}: {games} games; per game in thousand army value (battles with the defender at 30,000 or more in brackets)')
    for who in ('we', 'they'):
        print(f"   {who:4} lose: attacking {tot[(who,'attacker')]/games/1000:5.0f} | defending in the field {tot[(who,'field')]/games/1000:5.0f} ({tot[(who,'field','n')]/games:.2f}) | "
              f"in a town with a hero {tot[(who,'town with hero')]/games/1000:5.0f} ({tot[(who,'town with hero','n')]/games:.2f}) | in a town without a hero {tot[(who,'town without hero')]/games/1000:5.0f} ({tot[(who,'town without hero','n')]/games:.2f})")

#!/usr/bin/env python3
"""Monte Carlo of a main hero's level-ups by the engine's rules (lib/callback/GameRandomizer.cpp) under the two skill
lists: which skills a Barbarian or a Battle Mage holds at levels 6, 9 and 12, and what they are worth in battle by the
values of the skill bench. usage: levelsim.py LIBRARY_JSON [N]"""
import json, random, sys, statistics as st
lib = json.load(open(sys.argv[1]))
N = int(sys.argv[2]) if len(sys.argv) > 2 else 20000
classes = {c['id']: c for c in lib['classes']}
heroes = [h for h in lib['heroes'] if h['class'] in ('core:barbarian', 'core:battlemage') and h.get('secondary') and not h['special']]
allskills = sorted({s for c in lib['classes'] for s in c['secondary']})
SCHOOLS = {'core:airMagic', 'core:earthMagic', 'core:fireMagic', 'core:waterMagic'}
def short(s): return s.split(':')[-1]

def old_place(skill, magic):
    s = short(skill)
    if magic:
        places = [{'wisdom', 'earthMagic'}, {'airMagic', 'waterMagic'}, {'fireMagic', 'armorer', 'sorcery', 'tactics', 'mysticism'},
                  {'resistance', 'archery', 'offence', 'firstAid', 'pathfinding', 'logistics'}]
    else:
        places = [{'wisdom', 'earthMagic'}, {'airMagic'}, {'offence', 'armorer', 'tactics', 'archery'}, {'logistics', 'pathfinding', 'firstAid'},
                  {'resistance', 'leadership', 'luck'}]
    for i, p in enumerate(places):
        if s in p: return i, len(places) + 1
    return len(places) + 1, len(places) + 1

def new_place(skill, caster, water, earth):
    s = short(skill)
    places = [{'armorer'}, {'logistics', 'archery', 'leadership', 'offence'}, {'luck', 'pathfinding'}, {'wisdom', 'tactics', 'resistance', 'intelligence', 'airMagic'}]
    places[(0 if water else 2) if caster else 3].add('waterMagic')
    places[(0 if earth else 2) if caster else 3].add('earthMagic')
    places[3].add('fireMagic')
    for i, p in enumerate(places):
        if s in p: return i, len(places) + 1
    return len(places) + 1, len(places) + 1

def choose(offers, skills, place_of, keep_from):
    """offers: [upgrade?, new?]; the higher place wins; on the same place the new skill (from keep_from down the learned one)"""
    best = offers[0]
    for a in offers[1:]:
        pa, last = place_of(a); pb, _ = place_of(best)
        if pa != pb: better = pa < pb
        elif (a in skills) != (best in skills):
            better = (a in skills) if pa >= keep_from(last) else (a not in skills)
        else: better = False
        if better: best = a
    return best

def simulate(hero, policy, rng, levels=12, water=True, earth=True):
    cls = classes[hero['class']]; magic = cls['magicClass']; w = cls['secondary']
    skills = dict(hero['secondary'])
    prim = list(cls['primaryInitial'])
    wis = sch = 0
    out = {}
    def roll(options):
        nonlocal wis, sch
        want_w = wis >= (3 if magic else 6); want_s = sch >= (3 if magic else 4)
        cand = options
        if want_w and 'core:wisdom' in options: cand = ['core:wisdom']
        elif want_s and any(o in SCHOOLS for o in options): cand = [o for o in options if o in SCHOOLS]
        pick = rng.choices(cand, weights=[max(1, w.get(o, 0)) for o in cand])[0]
        if pick == 'core:wisdom': wis = 0
        if pick in SCHOOLS: sch = 0
        return pick
    for level in range(2, levels + 1):
        table = cls['primaryLow'] if level < 10 else cls['primaryHigh']
        prim[rng.choices(range(4), weights=table)[0]] += 1
        wis += 1; sch += 1
        upg = [s for s, l in skills.items() if l < 3]
        new = [s for s in allskills if s not in skills and w.get(s, 0) > 0] if len(skills) < 8 else []
        offers = []
        if upg: offers.append(roll(upg))
        if new: offers.append(roll(new))
        elif len(upg) > 1:
            offers.append(roll([s for s in upg if s not in offers]))
        if offers:
            if policy == 'old':
                pick = choose(offers, skills, lambda s: old_place(s, magic), lambda last: last)
            else:
                # the class comes to power and knowledge of two by level ten (as they stand + what the class adds)
                exp = lambda i: prim[i] + max(0, 10 - level) * cls['primaryLow'][i] / 100.0
                caster = exp(2) >= 2.0 and exp(3) >= 2.0
                pick = choose(offers, skills, lambda s: new_place(s, caster, water, earth), lambda last: 2)
            skills[pick] = skills.get(pick, 0) + 1
        if level in (6, 9, 12): out[level] = (dict(skills), list(prim))
    return out

def worth(skills, prim, magic):
    """battle worth by the bench (expert values, lower levels in proportion; a school at expert only); +- 0.03 each"""
    lv = lambda s: skills.get('core:' + s, 0)
    caster = prim[2] >= 2 and prim[3] >= 2
    x = 1.0
    x *= 1 + 0.04 * lv('armorer')
    x *= 1 + 0.07 / 3 * lv('archery')
    x *= 1 + 0.02 * lv('leadership')
    x *= 1 + 0.05 / 3 * lv('offence')
    x *= 1 + 0.01 * lv('luck')
    if caster:
        if lv('waterMagic') == 3: x *= 1.15
        if lv('earthMagic') == 3: x *= 1.10
        elif lv('earthMagic') == 2: x *= 1.04
    if lv('airMagic') == 3: x *= 0.98
    return x

rng = random.Random(1)
for cname in ('core:barbarian', 'core:battlemage'):
    hs = [h for h in heroes if h['class'] == cname]
    magic = classes[cname]['magicClass']
    print(f'== {short(cname)} ({len(hs)} heroes, {N} runs per list)')
    for policy in ('old', 'new'):
        res = {6: [], 9: [], 12: []}
        counts = {6: {}, 9: {}, 12: {}}
        for i in range(N):
            h = hs[i % len(hs)]
            for level, (skills, prim) in simulate(h, policy, rng).items():
                res[level].append(worth(skills, prim, magic))
                for s, l in skills.items():
                    c = counts[level].setdefault(short(s), [0, 0]); c[0] += 1; c[1] += l == 3
        for level in (6, 9, 12):
            top = sorted(counts[level].items(), key=lambda kv: -kv[1][0])[:11]
            print(f"  {policy} list, level {level:2}: battle worth x{st.mean(res[level]):.3f}; holds: " + ', '.join(f"{k} {v[0]/N:.0%} (expert {v[1]/N:.0%})" for k, v in top))

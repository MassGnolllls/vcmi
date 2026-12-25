#!/usr/bin/env python3
"""pair_games.py BASE_GLOB NEW_GLOB [AI]: the same games (run folder suffix + match number) played twice - how the results of AI (default ClaudeAI) moved.
Example: pair_games.py 'RUNS/w4_sprt_s9*' 'RUNS/w6_pair_s9*'"""
import json, sys, glob, os, re, collections, math
base_glob, new_glob = sys.argv[1], sys.argv[2]
ai = sys.argv[3] if len(sys.argv) > 3 else "ClaudeAI"
def load(pattern):
    out = {}
    for d in sorted(glob.glob(pattern)):
        if not os.path.isdir(d):
            continue
        key = re.search(r"s(\d+)$", d).group(1)
        for f in sorted(glob.glob(d + "/match_*.json")):
            try:
                r = json.load(open(f))
            except Exception:
                continue
            m = re.search(r"match_(\d+)", f).group(1)
            mine = [c for c, p in r["players"].items() if p["ai"] == ai]
            if len(mine) != 1:
                continue  # (a mirror game: use the run's results.jsonl instead)
            res = "open"
            if r.get("outcome") == "victory":
                res = "won" if r.get("winner") == mine[0] else "lost"
            elif r.get("outcome") != "timeout":
                res = "failed"
            same = None
            out[(key, m)] = (res, r.get("day"), r)
    return out
A, B = load(base_glob), load(new_glob)
keys = sorted(set(A) & set(B))
moves = collections.Counter((A[k][0], B[k][0]) for k in keys)
print(f"{len(keys)} games played twice (base {len(A)}, new {len(B)})")
order = ["won", "open", "lost", "failed"]
print("base \\ new   " + "".join(f"{o:>8}" for o in order))
for a in order:
    print(f"{a:>10}   " + "".join(f"{moves[(a, b)]:>8}" for b in order))
for name, S in (("base", A), ("new", B)):
    c = collections.Counter(S[k][0] for k in keys)
    dec = c["won"] + c["lost"]
    days = [S[k][1] for k in keys if S[k][0] == "won"]
    print(f"{name}: won {c['won']}, lost {c['lost']}, open {c['open']}, failed {c['failed']}" + (f"; {100 * c['won'] / dec:.0f} % of the decided games" if dec else "")
          + (f"; won games end on day {sum(days) / len(days):.0f} on average" if days else ""))
# paired score: won 1, open 0.5, lost 0
val = {"won": 1.0, "open": 0.5, "lost": 0.0, "failed": 0.5}
d = [val[B[k][0]] - val[A[k][0]] for k in keys]
if d:
    mean = sum(d) / len(d)
    sd = math.sqrt(sum((x - mean) ** 2 for x in d) / max(1, len(d) - 1))
    print(f"paired difference (won 1, open 0.5, lost 0): {mean:+.3f} +- {1.96 * sd / math.sqrt(len(d)):.3f}")
# first day on which the two games differ
first = []
for k in keys:
    ta, tb = A[k][2].get("timeline", []), B[k][2].get("timeline", [])
    n = 0
    for x, y in zip(ta, tb):
        # (the first 19 figures of a player: games played from 25.12.2026 16:45 on carry four more)
        if x.get("day") != y.get("day") or any(x["players"][c][:19] != y["players"].get(c, [])[:19] for c in x.get("players", {})):
            break
        n += 1
    first.append(n + 1 if n < min(len(ta), len(tb)) else None)
same = sum(1 for x in first if x is None)
diff = sorted(x for x in first if x is not None)
print(f"identical to the end: {same}; the others differ first on day: median {diff[len(diff) // 2] if diff else '-'}, quartiles {diff[len(diff) // 4] if diff else '-'}..{diff[3 * len(diff) // 4] if diff else '-'}")
# how the armies stand: the main hero's share of (main hero + garrisons without a hero), averaged over the days from
# 29 on that both games have; and its army and all troops on fixed days (pairs in which both games reached the day)
def side(rec):
    mine = [c for c, p in rec["players"].items() if p["ai"] == ai][0]
    return {t["day"]: t["players"][mine] for t in rec.get("timeline", []) if mine in t["players"]}
def paired(values):
    n = len(values)
    if n < 2:
        return None
    mean = sum(values) / n
    sd = math.sqrt(sum((x - mean) ** 2 for x in values) / (n - 1))
    return mean, 1.96 * sd / math.sqrt(n), n
shares, base_level = [], []
for k in keys:
    a, b = side(A[k][2]), side(B[k][2])
    days = [d for d in a if d in b and d >= 29]
    if len(days) < 7:
        continue
    sa = sum(a[d][11] / max(1, a[d][11] + a[d][12]) for d in days) / len(days)
    sb = sum(b[d][11] / max(1, b[d][11] + b[d][12]) for d in days) / len(days)
    shares.append(sb - sa)
    base_level.append(sa)
if (p := paired(shares)):
    print(f"main hero's share of main hero + garrisons, days 29 on: base {sum(base_level) / len(base_level):.3f}, new minus base {p[0]:+.3f} +- {p[1]:.3f} ({p[2]} pairs)")
for day in (56, 84, 112):
    main, total = [], []
    for k in keys:
        a, b = side(A[k][2]), side(B[k][2])
        if day in a and day in b:
            main.append((b[day][11] - a[day][11]) / 1000.0)
            total.append((b[day][0] + b[day][12] - a[day][0] - a[day][12]) / 1000.0)
    pm, pt = paired(main), paired(total)
    if pm and pt:
        print(f"day {day}: main hero's army new minus base {pm[0]:+.0f} +- {pm[1]:.0f} thousand; all troops {pt[0]:+.0f} +- {pt[1]:.0f} thousand ({pm[2]} pairs)")
# battles between the players: how often our army was caught in the field (attacked and beaten, led by a hero, both
# armies 30,000 or more) and what we lost as defender and as attacker - per game, new minus base
def battle_tally(rec):
    mine = [c for c, p in rec["players"].items() if p["ai"] == ai][0]
    colour = {0: "red", 1: "blue"}
    t = {"caught": 0.0, "lostField": 0.0, "lostTown": 0.0, "lostAttack": 0.0, "killed": 0.0, "surrendered": 0.0}
    for b in rec.get("playerBattles") or []:
        if len(b) < 13 or b[1] not in colour or b[2] not in colour:
            continue
        if colour[b[1]] == mine:
            t["lostAttack"] += b[5] / 1000.0
            t["killed"] += b[6] / 1000.0
        elif colour[b[2]] == mine:
            t["killed"] += b[5] / 1000.0
            t["lostTown" if b[8] else "lostField"] += b[6] / 1000.0
            if not b[8] and b[9] and b[7] == 0 and min(b[3], b[4]) >= 30000:
                t["caught"] += 1
                if b[12] == 2:
                    t["surrendered"] += 1
    return t
try:
    ta = [battle_tally(A[k][2]) for k in keys]
    tb = [battle_tally(B[k][2]) for k in keys]
    if keys:
        parts = []
        for key, label in (("caught", "caught in the field"), ("lostField", "lost in the field as defender (thousand)"), ("lostTown", "lost in towns as defender (thousand)"),
                           ("lostAttack", "lost as attacker (thousand)"), ("killed", "enemy troops destroyed (thousand)")):
            p = paired([y[key] - x[key] for x, y in zip(ta, tb)])
            base_mean = sum(x[key] for x in ta) / len(ta)
            if p:
                print(f"{label}: base {base_mean:.2f} per game, new minus base {p[0]:+.2f} +- {p[1]:.2f}")
        print(f"surrenders (armies of 30,000 or more): base {sum(x['surrendered'] for x in ta):.0f}, new {sum(y['surrendered'] for y in tb):.0f}")
except BrokenPipeError:
    pass
# what the open games look like when the day limit comes: ahead = two towns or more ahead and 1.3 times the troops
# (heroes and garrisons), behind = the reverse, else even
def standing(rec):
    mine = [c for c, p in rec["players"].items() if p["ai"] == ai][0]
    last = (rec.get("timeline") or [{}])[-1].get("players") or {}
    me = last.get(mine)
    them = [v for c, v in last.items() if c != mine]
    if not me:
        return "behind"
    if not them:
        return "ahead"
    them = them[0]
    mt, tt = me[0] + me[12], them[0] + them[12]
    if me[1] >= them[1] + 2 and mt >= 1.3 * tt:
        return "ahead"
    if them[1] >= me[1] + 2 and tt >= 1.3 * mt:
        return "behind"
    return "even"
try:
    for name, S in (("base", A), ("new", B)):
        c = collections.Counter(standing(S[k][2]) for k in keys if S[k][0] == "open")
        w = sum(1 for k in keys if S[k][0] == "won")
        l = sum(1 for k in keys if S[k][0] == "lost")
        print(f"{name}: open games ahead {c['ahead']}, even {c['even']}, behind {c['behind']} -> won or ahead {w + c['ahead']}, lost or behind {l + c['behind']}")
    val2 = {"won": 1.0, "lost": 0.0, "failed": 0.5}
    pos = {"ahead": 0.75, "even": 0.5, "behind": 0.25}
    def score(S, k):
        return val2[S[k][0]] if S[k][0] in val2 else pos[standing(S[k][2])]
    p = paired([score(B, k) - score(A, k) for k in keys])
    if p:
        print(f"paired difference with open games by standing (ahead 0.75, even 0.5, behind 0.25): {p[0]:+.3f} +- {p[1]:.3f}")
except BrokenPipeError:
    pass

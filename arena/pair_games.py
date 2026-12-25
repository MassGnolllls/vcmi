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
        if x != y:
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

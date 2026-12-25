#!/usr/bin/env python3
"""pair_mirror.py GLOB: mirror runs (the AI under test against the same AI without the change). Matches 2k and 2k+1 of a run
are one map and seed with the seats swapped: on these maps the same COLOUR wins both as a rule, so single games say little.
The pair counts: the mean of the two results of the side under test (won 1, undecided 0.5, lost 0) - 0.5 when the seats
decide, above it when the change does. Mean over the pairs with its 95 % interval."""
import json, sys, glob, os, math, collections
pairs = []
kinds = collections.Counter()
for d in sorted(glob.glob(sys.argv[1])):
    if not os.path.isdir(d) or not os.path.exists(d + "/results.jsonl"):
        continue
    recs = {}
    for l in open(d + "/results.jsonl"):
        r = json.loads(l)
        res = r.get("result", {})
        mine = (r.get("mine") or [None])[0]
        if res.get("outcome") == "victory":
            s = 1.0 if res.get("winner") == mine else 0.0
        elif res.get("outcome") == "timeout":
            s = 0.5
        else:
            s = None
        recs[r["match"]] = s
    for k in sorted(m for m in recs if m % 2 == 0):
        a, b = recs.get(k), recs.get(k + 1)
        if a is None or b is None:
            continue
        pairs.append((a + b) / 2)
        kinds[tuple(sorted((a, b), reverse=True))] += 1
n = len(pairs)
if not n:
    sys.exit("no pairs")
mean = sum(pairs) / n
sd = math.sqrt(sum((x - mean) ** 2 for x in pairs) / max(1, n - 1))
name = {1.0: "won", 0.5: "undecided", 0.0: "lost"}
print(f"{n} pairs ({2 * n} games): pair score {mean:.3f} +- {1.96 * sd / math.sqrt(n):.3f} (0.5 = no difference)")
for (a, b), c in sorted(kinds.items(), reverse=True):
    print(f"  {name[a]} + {name[b]}: {c}")

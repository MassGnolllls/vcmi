#!/usr/bin/env python3
"""Weekly report of FairAI's adventure play (owner's question of 2.12.2026), from FairAI logs.

FairAI writes at the start of every week a line "FairAI <colour> week N report: taken (main/others): ...;
lessons visited by the main hero A, by others B, known not visited by the main hero C; known still
lying: ...; unseen P%". This script collects them into one table per colour (or per group of colours).

usage: week_report.py LOG [LOG ...] [--colours red,tan] [--label NAME]
"""
import argparse, re, sys
from collections import defaultdict

LINE = re.compile(r"FairAI (\w+) week (\d+) report: taken \(main/others\):(.*?); lessons visited by the main hero (\d+), by others (\d+), "
                  r"known not visited by the main hero (\d+); known still lying:(.*?); unseen (\d+)%")

def parse(paths, colours):
    rows = defaultdict(dict)  # (colour, week) -> data
    for path in paths:
        with open(path, errors="replace") as f:
            for line in f:
                m = LINE.search(line)
                if not m or (colours and m.group(1) not in colours):
                    continue
                taken = {k: tuple(int(x) for x in v.split("/")) for k, v in re.findall(r"(\w+) (\d+/\d+)", m.group(3))}
                lying = {k: int(v) for k, v in re.findall(r"(\w+) (\d+)", m.group(7))}
                rows[m.group(1)][int(m.group(2))] = dict(taken=taken, main=int(m.group(4)), others=int(m.group(5)),
                                                         open=int(m.group(6)), lying=lying, unseen=int(m.group(8)))
    return rows

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("logs", nargs="+")
    ap.add_argument("--colours", default="")
    ap.add_argument("--label", default="")
    a = ap.parse_args()
    colours = set(c for c in a.colours.split(",") if c)
    rows = parse(a.logs, colours)
    weeks = sorted({w for c in rows.values() for w in c})
    kinds = ["resources", "chests", "artifacts", "boxes"]
    print(f"# {a.label or 'FairAI'} - colours: {', '.join(sorted(rows))}")
    print("week | taken by main hero (res/chest/art) | by others (res/chest/art) | lessons main (open) | still lying (res/chest/art) | unseen")
    for w in weeks:
        s = defaultdict(int)
        for c in rows.values():
            d = c.get(w)
            if not d:
                continue
            for k in kinds:
                t = d["taken"].get(k, (0, 0))
                s["m" + k] += t[0]; s["o" + k] += t[1]; s["l" + k] += d["lying"].get(k, 0)
            s["main"] += d["main"]; s["open"] += d["open"]; s["unseen"] += d["unseen"]; s["n"] += 1
        print(f"{w:4d} | {s['mresources']:3d} / {s['mchests']:3d} / {s['martifacts']:3d} | {s['oresources']:3d} / {s['ochests']:3d} / {s['oartifacts']:3d} | "
              f"{s['main']:3d} ({s['open']:3d}) | {s['lresources']:3d} / {s['lchests']:3d} / {s['lartifacts']:3d} | {s['unseen'] / max(1, s['n']):3.0f}%")

if __name__ == "__main__":
    main()

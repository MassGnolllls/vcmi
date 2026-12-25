#!/usr/bin/env python3
"""What a theme of a duel plan does to the way a side plays - not whether it wins.

A screening with a duel plan (run_tournament.py --duel-plan) finds only large effects on the result. The
day-by-day figures of each game are far more sensitive: in every game each theme is on for exactly one side,
so the difference "side with the theme minus side without" can be averaged over all games, theme by theme.

Figures (per side, from the timeline of the match): the main hero's army, all troops (heroes and garrisons),
the share of the troops that stands in garrisons, the gold in hand, the daily income, the towns - on the days
given with --days (default 56,84,112).

    python3 arena/duel_process.py 'runs/scr7_s23*' [--days 56,84,112]
"""
import argparse
import glob
import json
import math
import os
from collections import defaultdict

FIGURES = [
    ("main", "Hauptheld (Tsd.)", lambda r: r[11] / 1000.0),
    ("all", "alle Truppen (Tsd.)", lambda r: (r[0] + r[12]) / 1000.0),
    ("garrison", "Anteil in Garnisonen", lambda r: r[12] / max(1.0, r[0] + r[12])),
    ("gold", "Gold (Tsd.)", lambda r: r[7] / 1000.0),
    ("income", "Einkommen/Tag", lambda r: float(r[3])),
    ("towns", "Städte", lambda r: float(r[1])),
    # the main hero itself (timeline columns 13 to 22; the last four only in games played from 25.12.2026 16:45 on)
    ("level", "Stufe des besten Helden", lambda r: float(r[6])),
    ("attack", "Angriff + Verteidigung des Haupthelden", lambda r: float(r[13] + r[14])),
    ("power", "Zauberkraft + Wissen des Haupthelden", lambda r: float(r[15] + r[16])),
    ("melee", "Nahkampf-Bonus des Haupthelden (%)", lambda r: float(r[19]) if len(r) > 22 else float("nan")),
    ("armour", "Schadensminderung des Haupthelden (%)", lambda r: float(r[20]) if len(r) > 22 else float("nan")),
    ("spells", "Zauber im Buch des Haupthelden", lambda r: float(r[21]) if len(r) > 22 else float("nan")),
    ("mana", "Zauberpunkte des Haupthelden (Grenze)", lambda r: float(r[22]) if len(r) > 22 else float("nan")),
]


def mean_ci(values):
    n = len(values)
    if n == 0:
        return float("nan"), float("nan"), 0
    mean = sum(values) / n
    if n < 2:
        return mean, float("nan"), n
    var = sum((v - mean) ** 2 for v in values) / (n - 1)
    return mean, 1.96 * math.sqrt(var / n), n


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("folders", nargs="+", help="result folders of a duel-plan run (globs allowed)")
    ap.add_argument("--days", default="56,84,112")
    ap.add_argument("--figures", default="main,all,garrison,gold", help="comma-separated: " + ",".join(f[0] for f in FIGURES))
    args = ap.parse_args()
    days = [int(d) for d in args.days.split(",") if d.strip()]
    wanted = [f for f in FIGURES if f[0] in args.figures.split(",")]

    folders = sorted({f for pattern in args.folders for f in glob.glob(pattern) if os.path.isdir(f)})
    # diffs[theme][(figure, day)] = list of (with - without); levels[(figure, day)] = all sides
    diffs = defaultdict(lambda: defaultdict(list))
    levels = defaultdict(list)
    battle_diffs = defaultdict(lambda: defaultdict(list))
    battle_levels = defaultdict(list)
    games = 0
    themes = []
    for folder in folders:
        path = os.path.join(folder, "results.jsonl")
        if not os.path.exists(path):
            continue
        for line in open(path, encoding="utf-8"):
            try:
                rec = json.loads(line)
            except ValueError:
                continue
            plan = rec.get("plan") or {}
            result = rec.get("result") or {}
            timeline = result.get("timeline") or []
            mine = rec.get("mine")
            if isinstance(mine, list):
                mine = mine[0] if len(mine) == 1 else None
            if not plan or not timeline or not mine:
                continue
            other = "blue" if mine == "red" else "red"
            on_mine = set(plan.get("mineOn") or [])
            on_other = set(plan.get("otherOn") or [])
            for name in list(plan.get("mineOn") or []) + list(plan.get("otherOn") or []):
                if name not in themes:
                    themes.append(name)
            by_day = {t["day"]: t["players"] for t in timeline}
            games += 1
            # battles between the players: what each side lost and how often its army was caught in the field
            tally = {c: {"caught": 0.0, "lostField": 0.0, "lostTown": 0.0, "lostAttack": 0.0, "killed": 0.0} for c in ("red", "blue")}
            colour = {0: "red", 1: "blue"}
            for b in result.get("playerBattles") or []:
                if len(b) < 10 or b[1] not in colour or b[2] not in colour:
                    continue
                attacker, defender = colour[b[1]], colour[b[2]]
                tally[attacker]["lostAttack"] += b[5] / 1000.0
                tally[attacker]["killed"] += b[6] / 1000.0
                tally[defender]["killed"] += b[5] / 1000.0
                tally[defender]["lostTown" if b[8] else "lostField"] += b[6] / 1000.0
                if not b[8] and b[9] and b[7] == 0 and min(b[3], b[4]) >= 30000:
                    tally[defender]["caught"] += 1
            for key in tally[mine]:
                a, b = tally[mine][key], tally[other][key]
                battle_levels[key] += [a, b]
                for theme in on_mine:
                    battle_diffs[theme][key].append(a - b)
                for theme in on_other:
                    battle_diffs[theme][key].append(b - a)
            for day in days:
                rows = by_day.get(day)
                if not rows or mine not in rows or other not in rows:
                    continue
                for key, _, fn in wanted:
                    a, b = fn(rows[mine]), fn(rows[other])
                    levels[(key, day)] += [a, b]
                    for theme in on_mine:
                        diffs[theme][(key, day)].append(a - b)
                    for theme in on_other:
                        diffs[theme][(key, day)].append(b - a)
    print(f"{games} Partien aus {len(folders)} Ordner(n)\n")
    if battle_levels:
        print("### Kämpfe zwischen den Spielern, je Partie: Seite mit dem Thema minus Seite ohne (± = 95 %)\n")
        print("Gestellt = im Feld angegriffen und geschlagen (Held, beide Armeen ab 30.000); Verluste in Tausend Armeewert.\n")
        names = [("caught", "gestellt (Anzahl)"), ("lostField", "im Feld als Verteidiger verloren"), ("lostTown", "in Städten als Verteidiger verloren"), ("lostAttack", "als Angreifer verloren"), ("killed", "beim Gegner vernichtet")]
        print("| Thema | " + " | ".join(n for _, n in names) + " |")
        print("|---|" + "---|" * len(names))
        base = []
        for key, _ in names:
            m, _, n = mean_ci(battle_levels[key])
            base.append(f"{m:.2f}" if key == "caught" else f"{m:.0f}")
        print("| *Mittel aller Seiten* | " + " | ".join(base) + " |")
        order = sorted(themes, key=lambda t: (mean_ci(battle_diffs[t]["lostField"])[0] if battle_diffs[t]["lostField"] else 0))
        for theme in order:
            cells = []
            for key, _ in names:
                m, ci, n = mean_ci(battle_diffs[theme][key])
                if n == 0:
                    cells.append("-")
                    continue
                mark = "**" if n > 1 and abs(m) > ci else ""
                cells.append(f"{mark}{m:+.2f} ± {ci:.2f}{mark}" if key == "caught" else f"{mark}{m:+.0f} ± {ci:.0f}{mark}")
            print(f"| {theme} | " + " | ".join(cells) + " |")
        print()
    for key, label, _ in wanted:
        print(f"### {label}: Seite mit dem Thema minus Seite ohne (± = 95 %)\n")
        head = "| Thema | " + " | ".join(f"Tag {d}" for d in days) + " |"
        print(head)
        print("|---|" + "---|" * len(days))
        base = []
        for d in days:
            m, _, n = mean_ci(levels[(key, d)])
            base.append(f"{m:.3f} (n={n // 2})" if key == "garrison" else f"{m:.0f} (n={n // 2})")
        print("| *Mittel aller Seiten* | " + " | ".join(base) + " |")
        order = sorted(themes, key=lambda t: -(mean_ci(diffs[t][(key, days[-1])])[0] if diffs[t][(key, days[-1])] else 0))
        for theme in order:
            cells = []
            for d in days:
                m, ci, n = mean_ci(diffs[theme][(key, d)])
                if n == 0:
                    cells.append("-")
                    continue
                mark = "**" if n > 1 and abs(m) > ci else ""
                cells.append(f"{mark}{m:+.3f} ± {ci:.3f}{mark}" if key == "garrison" else f"{mark}{m:+.0f} ± {ci:.0f}{mark}")
            print(f"| {theme} | " + " | ".join(cells) + " |")
        print()


if __name__ == "__main__":
    main()

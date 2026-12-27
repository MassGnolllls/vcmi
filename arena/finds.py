#!/usr/bin/env python3
"""What the map really gives a side a day - gold, wood, ore, rare resources - in weeks 1 and 2.

    python3 arena/finds.py RUN_DIR...        (a run with kept logs: RUN_DIR/logs_*/VCMI_Client_log.txt)

Worked back from the build planner's own line ("the map gives wood .. a day"), which counts its first guess like
seven days: planFindGold 1800, planFindWood 2.5, planFindRare 0.4. For logs of sides that play without planFindWeeks
(with it the line shows another average). Checked against the ledger of a game: right to 2 gold.
"""
import glob
import re
import statistics as st
import sys

GUESS = {"gold": 1800, "wood": 2.5, "ore": 2.5, "rare": 0.4}


def main() -> int:
    weeks = {}
    seats = 0
    for run in sys.argv[1:]:
        for folder in sorted(glob.glob(f"{run}/logs_*")):
            for colour in ("red", "blue"):
                found = {}
                for line in open(folder + "/VCMI_Client_log.txt", errors="replace"):
                    if f"AI {colour} day" not in line or "the map gives" not in line:
                        continue
                    x = re.search(rf"{colour} day (\d+): build plan: .*the map gives wood ([0-9.]+) ore ([0-9.]+) rare ([0-9.]+) gold ([0-9.]+) a day", line)
                    if x:
                        day = int(x[1])
                        days = min(day - 1, 14)
                        found[day] = {r: float(v) * (7 + days) - 7 * GUESS[r] for r, v in zip(("wood", "ore", "rare", "gold"), x.groups()[1:])}
                seats += 1
                for week, first, last in ((1, 1, 8), (2, 8, 15)):
                    if last in found and (first == 1 or first in found):
                        for r in GUESS:
                            before = found[first][r] if first > 1 else 0
                            weeks.setdefault((week, r), []).append((found[last][r] - before) / 7)
    print(seats, "seats")
    for week in (1, 2):
        if len(weeks.get((week, "gold"), [])) < 2:
            continue
        print("week", week, "; ".join(f"{r} {st.mean(weeks[week, r]):.2f} (quartiles {st.quantiles(weeks[week, r], n=4)[0]:.2f}..{st.quantiles(weeks[week, r], n=4)[2]:.2f})"
                                       for r in GUESS), "n", len(weeks[week, "gold"]))
    return 0


if __name__ == "__main__":
    sys.exit(main())

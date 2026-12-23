#!/usr/bin/env python3
"""Sequential test for series of whole games: stop as soon as the question is answered.

Small fixed series cannot show a difference (evaluation of 23.12.2026: 788 map series, none with
more than four games). A sequential probability ratio test (Wald) fixes the question and the error
rates BEFORE the games and then looks after every game whether a bound is reached - on average it
needs about two thirds of the games of a fixed sample, and it never stops on a lucky streak.

Two questions:

  sprt.py single RESULTS.jsonl [...]            does the AI under test win more than p0 of the decided games?
          [--p0 0.5 --p1 0.6]                   H0: win rate p0, H1: win rate p1
  sprt.py pair BASE.jsonl VARIANT.jsonl         is the variant better than the base on the SAME games?
          [--p1 0.65]                           (same map, seat and seed; only the pairs that end
                                                differently count: H0 half of them go to the variant, H1 p1)

Common: --alpha 0.05 --beta 0.05 (error rates), --adjudicate TOWNS,ARMY (count a game that is still
open at the day limit as won by a side that holds TOWNS times the towns - and at least two more - and
ARMY times the army, heroes and garrisons; e.g. 3,2. Without it open games are left out),
--json (machine-readable line).

The files are the results.jsonl that run_tournament.py and ab_test.py write (one game per line).
Exit code: 0 = H1 accepted, 1 = H0 accepted, 2 = go on playing.
"""
import argparse
import json
import math
import sys
from pathlib import Path


def records(paths):
    out = []
    for p in paths:
        for line in Path(p).read_text().splitlines():
            line = line.strip()
            if line:
                out.append(json.loads(line))
    return out


def army(record, colour):
    result = record.get("result") or {}
    players = result.get("players") or {}
    last = ((result.get("timeline") or [{}])[-1].get("players")) or {}
    row = last.get(colour) or []
    return players.get(colour, {}).get("armyStrength", 0) + (row[12] if len(row) > 12 else 0)


def outcome(record, adjudicate=None):
    """'win', 'loss', 'open' or None (failed game) for the AI under test."""
    result = record.get("result") or {}
    players = result.get("players") or {}
    if "error" in record or not players or result.get("outcome") == "stalled":
        return None
    mine = record.get("mine") or (["blue"] if record.get("match", 0) % 2 else ["red"])
    others = [c for c in players if c not in mine]
    winner = result.get("winner") or ""
    if result.get("outcome") == "victory" and winner:
        return "win" if winner in mine else "loss"
    if adjudicate:
        towns_factor, army_factor = adjudicate
        my_towns = sum(players[c].get("towns", 0) for c in mine if c in players)
        their_towns = sum(players[c].get("towns", 0) for c in others)
        my_army = sum(army(record, c) for c in mine if c in players)
        their_army = sum(army(record, c) for c in others)
        if my_towns >= towns_factor * their_towns and my_towns >= their_towns + 2 and my_army >= army_factor * their_army:
            return "win"
        if their_towns >= towns_factor * my_towns and their_towns >= my_towns + 2 and their_army >= army_factor * my_army:
            return "loss"
    return "open"


def wilson(wins, n, z=1.96):
    if n == 0:
        return 0.0, 1.0
    p = wins / n
    denom = 1 + z * z / n
    centre = p + z * z / (2 * n)
    margin = z * math.sqrt(p * (1 - p) / n + z * z / (4 * n * n))
    return (centre - margin) / denom, (centre + margin) / denom


def sprt(wins, losses, p0, p1, alpha, beta):
    """Wald's test on wins and losses. Returns (llr, lower, upper, verdict, games still expected)."""
    llr = wins * math.log(p1 / p0) + losses * math.log((1 - p1) / (1 - p0))
    lower = math.log(beta / (1 - alpha))
    upper = math.log((1 - beta) / alpha)
    verdict = "H1" if llr >= upper else "H0" if llr <= lower else "open"
    n = wins + losses
    rate = wins / n if n else 0.5
    drift = rate * math.log(p1 / p0) + (1 - rate) * math.log((1 - p1) / (1 - p0))
    if verdict != "open":
        more = 0
    elif abs(drift) < 1e-9:
        more = float("inf")
    else:
        more = max(0.0, ((upper if drift > 0 else lower) - llr) / drift)
    return llr, lower, upper, verdict, more


def elo(rate):
    rate = min(max(rate, 1e-6), 1 - 1e-6)
    return -400 * math.log10(1 / rate - 1)


def report(title, wins, losses, opens, failed, p0, p1, alpha, beta, as_json):
    n = wins + losses
    llr, lower, upper, verdict, more = sprt(wins, losses, p0, p1, alpha, beta)
    lo, hi = wilson(wins, n)
    data = {"wins": wins, "losses": losses, "open": opens, "failed": failed, "rate": wins / n if n else None,
            "wilson95": [lo, hi], "llr": llr, "bounds": [lower, upper], "verdict": verdict,
            "p0": p0, "p1": p1, "expectedMore": None if more == float("inf") else round(more)}
    if as_json:
        print(json.dumps(data))
    else:
        print(title)
        print(f"  decided {n}: {wins} : {losses}   open {opens}   failed {failed}")
        if n:
            print(f"  rate {wins / n:.3f}  (95 % {lo:.3f} - {hi:.3f}, Elo {elo(wins / n):+.0f})")
        print(f"  SPRT H0 p={p0} against H1 p={p1} (alpha {alpha}, beta {beta}): LLR {llr:+.2f} in [{lower:.2f}, {upper:.2f}]")
        if verdict == "H1":
            print("  -> H1 accepted: the difference is shown. Stop.")
        elif verdict == "H0":
            print("  -> H0 accepted: no difference of the size asked for. Stop.")
        else:
            print("  -> not decided yet" + ("" if more == float("inf") else f": about {more:.0f} more decided games at this rate"))
    return {"H1": 0, "H0": 1}.get(verdict, 2)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest="cmd", required=True)
    for name in ("single", "pair"):
        s = sub.add_parser(name)
        s.add_argument("files", nargs="+")
        s.add_argument("--p0", type=float, default=0.5)
        s.add_argument("--p1", type=float, default=0.6 if name == "single" else 0.65)
        s.add_argument("--alpha", type=float, default=0.05)
        s.add_argument("--beta", type=float, default=0.05)
        s.add_argument("--adjudicate", default="")
        s.add_argument("--json", action="store_true")
    args = p.parse_args()
    adjudicate = tuple(float(x) for x in args.adjudicate.split(",")) if args.adjudicate else None
    if args.cmd == "single":
        wins = losses = opens = failed = 0
        for r in records(args.files):
            o = outcome(r, adjudicate)
            wins += o == "win"
            losses += o == "loss"
            opens += o == "open"
            failed += o is None
        return report("AI under test against its opponent", wins, losses, opens, failed, args.p0, args.p1, args.alpha, args.beta, args.json)

    if len(args.files) != 2:
        p.error("pair needs BASE.jsonl and VARIANT.jsonl")

    def keyed(path):
        return {(r.get("map"), r.get("match"), r.get("seed")): outcome(r, adjudicate) for r in records([path])}

    base, variant = keyed(args.files[0]), keyed(args.files[1])
    rank = {"loss": 0, "open": 1, "win": 2}
    better = worse = same = failed = 0
    for key, b in base.items():
        v = variant.get(key)
        if b is None or v is None:
            failed += 1
        elif rank[v] > rank[b]:
            better += 1
        elif rank[v] < rank[b]:
            worse += 1
        else:
            same += 1
    return report(f"variant against base on the same {len(base)} games (pairs that end differently)", better, worse, same, failed,
                  args.p0, args.p1, args.alpha, args.beta, args.json)


if __name__ == "__main__":
    sys.exit(main())

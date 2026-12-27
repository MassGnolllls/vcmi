#!/usr/bin/env python3
"""Siege benchmark: what does taking a town cost a combat AI?

A game is won by taking the last town, and these are the battles a combat AI plays worst: walls, a
moat, towers that shoot every round. This benchmark lets a hero with a plausible army attack towns of
every faction - Fort, Citadel or Castle, with a garrison alone or with a hero in it - in real battles:
the game's own siege rules, the defender played by a combat AI of choice (default: VCMI's BattleAI).

  siege_bench.py gen    --client CLIENT [--mods hota] [--work DIR] [--faction core:stronghold] [--armies 2]
  siege_bench.py play   --client CLIENT --ai ClaudeAI [--defender BattleAI] [--mods hota] --out DIR [--ai-params JSON]
  siege_bench.py report --out DIR [--against OTHER_DIR]

Numbers: loss = share of the attacker's army value that died (1.0 when the siege was lost).
The maps are made by --arena-genbattle with a "town" on the second side (client/ArenaHarness.cpp).
"""
import argparse
import collections
import json
import math
import random
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor, as_completed
from pathlib import Path
from types import SimpleNamespace

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import battle_scenarios  # noqa: E402
import run_tournament as rt  # noqa: E402

SUBDIR = "siegebench"
# what stands in the town by the stage of the game: fort levels to try, number of other buildings
TOWN_BY_STAGE = {"early": {"forts": (2, 3), "buildings": 9}, "mid": {"forts": (1, 2), "buildings": 12}, "late": {"forts": (2, 3), "buildings": "all"}}


def safe(name: str) -> str:
    return "".join(ch if ch.isalnum() else "-" for ch in name)


def cmd_gen(args) -> int:
    work = Path(args.work).resolve()
    work.mkdir(parents=True, exist_ok=True)
    library = work / "library.json"
    config_home = rt.make_config_home(args.mods)
    env = rt.client_env(config_home, args.client)
    try:
        if not library.exists() or args.force:
            subprocess.run([args.client, "--headless", "--arena-dump-library", str(library)], capture_output=True, timeout=600, env=env)
        lib = json.loads(library.read_text())
        creatures, heroes, _ = battle_scenarios.load_library(str(library))
        value_of = {c["id"]: c["aiValue"] for c in lib["creatures"]}
        factions = sorted({c["faction"] for c in creatures})
        might = [h for h in heroes if not h["magicClass"]]
        maps_dir = rt.vcmi_data_dir() / "Maps" / SUBDIR
        maps_dir.mkdir(parents=True, exist_ok=True)
        rng = random.Random(args.seed)
        ratios = [float(r) for r in args.ratios.split(",")]
        index, made, failed = [], 0, 0
        for copy in range(args.armies):
            for stage in args.stages.split(","):
                army = battle_scenarios.faction_army(rng, creatures, args.faction, stage)
                # --with CREATURE:N[,CREATURE:M...]: the army also holds these stacks (the wall shots of cyclops kings;
                # the same creature several times: single ones split off). --keep: how many of its own stacks stay.
                if args.with_creature:
                    extra = []
                    for part in args.with_creature.split(","):
                        kind, _, number = part.rpartition(":")
                        extra.append([kind, int(number)])
                    kinds = {e[0] for e in extra}
                    army = [e for e in army if e[0] not in kinds][: min(args.keep, 7 - len(extra))] + extra
                attack_value = battle_scenarios.army_value(army, value_of)
                hero = battle_scenarios.pick_hero(rng, might, args.faction)
                primary = battle_scenarios.STAGES[stage]["primary"]
                towns = rng.sample(factions, min(args.towns, len(factions)))
                for town in towns:
                    for fort in ([int(f) for f in args.forts.split(",")] if args.forts else TOWN_BY_STAGE[stage]["forts"]):
                        for ratio in ratios:
                            base = battle_scenarios.faction_army(rng, creatures, town, stage)
                            garrison = battle_scenarios.scale_army(base, ratio * attack_value / max(1, battle_scenarios.army_value(base, value_of)))
                            for defended in (False, True):
                                name = f"{safe(town)}__f{fort}__r{int(ratio * 100):03d}__{'h' if defended else 'g'}__{stage}{copy}{args.tag}"
                                side = {"town": {"faction": town, "fort": fort, "buildings": TOWN_BY_STAGE[stage]["buildings"]}, "army": garrison}
                                if defended:
                                    side.update({"hero": battle_scenarios.pick_hero(random.Random(name), heroes, town), "primary": primary,
                                                 "spellBook": False, "spells": []})
                                scenario = {"name": name, "terrain": rng.choice(battle_scenarios.TERRAINS), "kind": "siege", "stage": stage,
                                            "sides": [{"hero": hero, "primary": primary, "army": army, "spellBook": False, "spells": []}, side]}
                                scen_file = work / "siege-scenarios" / f"{name}.json"
                                scen_file.parent.mkdir(parents=True, exist_ok=True)
                                scen_file.write_text(json.dumps(scenario, indent=1))
                                out = maps_dir / f"{name}.vmap"
                                res = subprocess.run([args.client, "--headless", "--arena-genbattle", str(scen_file), "--arena-out", str(out)],
                                                     capture_output=True, text=True, timeout=300, env=env)
                                if res.returncode == 0 and out.exists():
                                    made += 1
                                    index.append({"name": name, "town": town, "fort": fort, "ratio": ratio, "hero": defended, "stage": stage,
                                                  "armyValue": attack_value, "army": army})
                                else:
                                    failed += 1
                                    print(f"FAILED {name}: {res.stderr.strip()[-300:]}")
        index_file = maps_dir / "index.json"
        if index_file.exists():
            fresh = {e["name"] for e in index}
            index = [e for e in json.loads(index_file.read_text()) if e["name"] not in fresh] + index
        index_file.write_text(json.dumps(index, indent=1))
        print(f"{made} sieges ready in {maps_dir} ({failed} failed)")
        return 0 if made else 1
    finally:
        shutil.rmtree(config_home, ignore_errors=True)


def cmd_play(args) -> int:
    maps_dir = rt.vcmi_data_dir() / "Maps" / SUBDIR
    maps = sorted(p for p in maps_dir.glob("*.vmap") if args.filter in p.name)
    if args.max_maps:
        maps = maps[:: max(1, len(maps) // args.max_maps)][: args.max_maps]
    out = Path(args.out).resolve()
    out.mkdir(parents=True, exist_ok=True)
    play_args = SimpleNamespace(client=args.client, base_port=args.base_port, timeout=600, stall_seconds=120, keep_logs=True,
                                mods=args.mods, max_days=3, difficulty=args.difficulty, ai_params=args.ai_params, battle_params=args.ai_params,
                                opponent_params=args.defender_params)

    def one(index, path):
        if args.defend:
            # the AI under test holds the town; the attacker is led by --defender's counterpart: --attacker
            rec = rt.play_match(play_args, index, f"MAPS/{SUBDIR.upper()}/{path.stem.upper()}", {"red": args.attacker, "blue": args.ai}, ["blue"],
                                args.seed + index, out, True)
        else:
            rec = rt.play_match(play_args, index, f"MAPS/{SUBDIR.upper()}/{path.stem.upper()}", args.ai, args.defender, args.seed + index, out, True)
        # CAI_SIEGE_FORECAST=1: the attacker logs what its forecasts say of the siege (FairBattleAI::logForecast)
        log = out / f"logs_{index:04d}" / "VCMI_Client_log.txt"
        if log.exists():
            for line in log.read_text(errors="replace").splitlines():
                at = line.find("FairAI forecast|")
                if at >= 0:
                    try:
                        rec["forecast"] = [float(x) for x in line[at:].strip().split("|")[1:]]
                    except ValueError:
                        pass
                    break
        if not args.keep_logs and not rec.get("error"):
            shutil.rmtree(out / f"logs_{index:04d}", ignore_errors=True)
        return rec

    records = []
    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        futures = [pool.submit(one, i, p) for i, p in enumerate(maps)]
        for done, future in enumerate(as_completed(futures), start=1):
            records.append(future.result())
            if done % 20 == 0 or done == len(maps):
                print(f"{done}/{len(maps)} sieges", flush=True)
    records.sort(key=lambda r: r["match"])
    (out / "results.jsonl").write_text("".join(json.dumps(r) + "\n" for r in records))
    return cmd_report(args)


def outcome(rec):
    """(won, loss share, rounds) of the attacker, or None where the battle did not take place"""
    battle = (rec.get("result") or {}).get("battle") or {}
    if not battle.get("sides"):
        return None
    hero = battle["sides"][0]
    won = battle.get("winnerSide") == "attacker"
    return won, (min(1.0, hero["lostStrength"] / max(1, hero["initialStrength"])) if won else 1.0), battle.get("rounds", 0)


def load(folder):
    out = {}
    for line in (Path(folder) / "results.jsonl").read_text().splitlines():
        rec = json.loads(line)
        result = outcome(rec)
        if result:
            out[rec["map"].rsplit("/", 1)[-1].lower()] = result
    return out


def forecast_loss(values, first):
    """the loss a forecast promises: the better of its two plans (own value left, enemy value left), 1.0 where neither wins"""
    before = values[first - 2] if first >= 10 else values[0]
    best = 1.0
    step = 2 if first >= 10 else 3
    for plan in range(2):
        own, enemy = values[first + step * plan], values[first + step * plan + 1]
        if enemy <= 0 and before > 0:
            best = min(best, 1.0 - own / before)
    return best


def cmd_forecast(args) -> int:
    """How do the forecasts - which know nothing of walls, moat and towers - compare with the sieges as played?"""
    index = {e["name"].lower(): e for e in json.loads((rt.vcmi_data_dir() / "Maps" / SUBDIR / "index.json").read_text())}
    rows = []
    for line in (Path(args.out) / "results.jsonl").read_text().splitlines():
        rec = json.loads(line)
        result = outcome(rec)
        values = rec.get("forecast")
        name = rec["map"].rsplit("/", 1)[-1].lower()
        if not result or not values or len(values) < 14 or name not in index:
            continue
        rows.append((index[name], result, forecast_loss(values, 2), forecast_loss(values, 10)))
    print(f"{len(rows)} sieges with a forecast")
    print("| sieges | n | won | real loss | simulator on the field: wins | loss | adventure forecast: wins | loss | real minus adventure forecast |")
    print("|---|---|---|---|---|---|---|---|---|")
    groups = {"all": rows}
    for row in rows:
        e = row[0]
        for label in (f"fort level {e['fort']}", f"garrison at {int(e['ratio'] * 100)} %", "with a hero" if e["hero"] else "garrison alone", f"stage {e['stage']}"):
            groups.setdefault(label, []).append(row)
    for label in sorted(groups):
        g = groups[label]
        n = len(g)
        real = sum(r[1][1] for r in g) / n
        sim = sum(r[2] for r in g) / n
        adv = sum(r[3] for r in g) / n
        print(f"| {label} | {n} | {sum(r[1][0] for r in g) / n:.0%} | {real:.3f} | {sum(r[2] < 1 for r in g) / n:.0%} | {sim:.3f} | {sum(r[3] < 1 for r in g) / n:.0%} | {adv:.3f} | {real - adv:+.3f} |")
    return 0


def cmd_report(args) -> int:
    index = {e["name"].lower(): e for e in json.loads((rt.vcmi_data_dir() / "Maps" / SUBDIR / "index.json").read_text())}
    mine = load(args.out)
    base = load(args.against) if getattr(args, "against", "") else None
    keys = [k for k in sorted(mine) if k in index and (base is None or k in base)]
    if not keys:
        print("no sieges played")
        return 1

    def line(label, part):
        n = len(part)
        won = sum(mine[k][0] for k in part)
        loss = sum(mine[k][1] for k in part) / n
        rounds = sum(mine[k][2] for k in part) / n
        text = f"| {label} | {n} | {100 * won / n:.0f} % | {loss:.3f} | {rounds:.1f} |"
        if base is not None:
            diffs = [mine[k][1] - base[k][1] for k in part]
            mean = sum(diffs) / n
            sd = math.sqrt(sum((d - mean) ** 2 for d in diffs) / (n - 1)) if n > 1 else 0.0
            text += f" {100 * sum(base[k][0] for k in part) / n:.0f} % | {sum(base[k][1] for k in part) / n:.3f} | {mean:+.3f} ± {1.96 * sd / math.sqrt(n):.3f} |"
        return text

    head = "| sieges | n | won | loss | rounds |" + (" base won | base loss | difference |" if base is not None else "")
    print(head)
    print("|---|---|---|---|---|" + ("---|---|---|" if base is not None else ""))
    print(line("all", keys))
    groups = collections.OrderedDict()
    for k in keys:
        e = index[k]
        for label in (f"fort level {e['fort']}", f"garrison at {int(e['ratio'] * 100)} %", "with a hero" if e["hero"] else "garrison alone", f"stage {e['stage']}"):
            groups.setdefault(label, []).append(k)
    for label in sorted(groups):
        print(line(label, groups[label]))
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = parser.add_subparsers(dest="cmd", required=True)
    g = sub.add_parser("gen")
    g.add_argument("--client", required=True)
    g.add_argument("--mods", default="")
    g.add_argument("--work", default="siegebench-work")
    g.add_argument("--faction", default="core:stronghold", help="the attacker's town")
    g.add_argument("--armies", type=int, default=2, help="attacking armies per stage")
    g.add_argument("--stages", default="mid,late")
    g.add_argument("--towns", type=int, default=6, help="towns (of different factions) every army attacks")
    g.add_argument("--ratios", default="0.3,0.6", help="value of the garrison relative to the attacker's army")
    g.add_argument("--with", dest="with_creature", default="", help="CREATURE:N[,CREATURE:M...] - the army also holds these stacks, e.g. core:cyclopKing:8 or core:cyclopKing:12,core:cyclopKing:1,core:cyclopKing:1")
    g.add_argument("--forts", default="", help="fort levels instead of the stage's own, e.g. 0 for towns without walls (0 none, 1 fort, 2 citadel, 3 castle)")
    g.add_argument("--keep", type=int, default=6, help="with --with: how many of the army's own stacks stay (default 6)")
    g.add_argument("--seed", type=int, default=21)
    g.add_argument("--tag", default="")
    g.add_argument("--force", action="store_true")
    g.set_defaults(func=cmd_gen)
    p = sub.add_parser("play")
    p.add_argument("--client", required=True)
    p.add_argument("--ai", required=True, help="combat AI of the attacker")
    p.add_argument("--defender", default="BattleAI", help="combat AI of the town's side")
    p.add_argument("--mods", default="")
    p.add_argument("--out", required=True)
    p.add_argument("--against", default="")
    p.add_argument("--jobs", type=int, default=2)
    p.add_argument("--seed", type=int, default=9000)
    p.add_argument("--base-port", type=int, default=7000)
    p.add_argument("--difficulty", type=int, default=4)
    p.add_argument("--filter", default="")
    p.add_argument("--max-maps", type=int, default=0)
    p.add_argument("--ai-params", default="")
    p.add_argument("--defender-params", default="", help="parameters of the other side's combat AI")
    p.add_argument("--keep-logs", action="store_true")
    p.add_argument("--defend", action="store_true", help="the AI under test (--ai, --ai-params) holds the town against --attacker")
    p.add_argument("--attacker", default="BattleAI", help="with --defend: combat AI of the attacking hero")
    p.set_defaults(func=cmd_play)
    r = sub.add_parser("report")
    r.add_argument("--out", required=True)
    r.add_argument("--against", default="")
    r.set_defaults(func=cmd_report)
    f = sub.add_parser("forecast", help="forecasts against the sieges as played (play with CAI_SIEGE_FORECAST=1)")
    f.add_argument("--out", required=True)
    f.set_defaults(func=cmd_forecast)
    args = parser.parse_args()
    return args.func(args)


if __name__ == "__main__":
    sys.exit(main())

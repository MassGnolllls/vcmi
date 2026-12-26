#!/usr/bin/env python3
"""Skill bench: what is a secondary skill worth in a battle, as the combat AI plays it?

Two equal Stronghold armies under the same hero (same primary skills, same spell book) fight in the game's
own battles, the combat AI under test on both sides. One side has one secondary skill at expert, the other
has none. Every pairing is played with the skilled hero attacking and defending. A scale of battles without
skills, with one army bigger by 10, 20, 30 and 50 %, turns the result into "worth an army this much bigger".

  skill_bench.py gen    --client CLIENT [--mods hota] [--work DIR] [--set A|B|E|M --library JSON]
  skill_bench.py play   --client CLIENT --out DIR [--mods hota] [--jobs 1] [--filter text] [--seeds 2]
  skill_bench.py report --out DIR
  skill_bench.py duel   --client CLIENT --out DIR --variant JSON [--base JSON] [--seeds 12]   two settings of the combat AI on equal armies

Score of a battle: the skilled (or bigger) side's surviving share of its army value minus the other side's.
The maps are made by --arena-genbattle (client/ArenaHarness.cpp); a hero has exactly the skills named.
"""
import argparse
import collections
import json
import shutil
import statistics
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor, as_completed
from pathlib import Path
from types import SimpleNamespace

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import run_tournament as rt  # noqa: E402

SUBDIR = "skillbench"
# The same hero on both sides, with a specialty that does nothing in a battle (Dessa: Logistics).
HERO = "core:dessa"
# Primary skills of a main hero around level 12, as the games of 25.12.2026 show them on day 56
# (attack, defence, spell power, knowledge): a Barbarian and a Battle Mage.
TYPES = {"warrior": [10, 6, 2, 3], "mage": [6, 5, 6, 6]}
LEVEL = 12
# Armies of a Stronghold main hero: the composition of a logged main army of day 82 (486,000), scaled.
LATE = [["core:hobgoblin", 529], ["core:hobgoblinWolfRider", 33], ["core:orcChieftain", 252], ["core:ogreMage", 124],
        ["core:thunderbird", 12], ["core:cyclopKing", 58], ["core:ancientBehemoth", 31]]
# ... and a main army of week five, before the upgrades of the top dwellings
MID = [["core:hobgoblin", 150], ["core:hobgoblinWolfRider", 70], ["core:orcChieftain", 60], ["core:ogreMage", 30],
       ["core:roc", 20], ["core:cyclop", 10], ["core:behemoth", 5]]
ARMIES = {"late": LATE, "mid": MID}
# What a Stronghold hero finds in its guilds without Wisdom (levels 1 and 2)
BOOK = ["core:slow", "core:haste", "core:bless", "core:stoneSkin", "core:bloodlust", "core:shield", "core:cure",
        "core:magicArrow", "core:lightningBolt", "core:weakness"]
SKILLS = ["core:offence", "core:armorer", "core:tactics", "core:leadership", "core:luck", "core:archery", "core:resistance",
          "core:earthMagic", "core:airMagic", "core:waterMagic", "core:fireMagic", "core:sorcery", "core:artillery",
          "core:firstAid", "core:wisdom", "core:mysticism", "core:intelligence"]
MACHINES = {"core:artillery": ["ballista"], "core:firstAid": ["firstAidTent"]}
SCALE = [1.1, 1.2, 1.3, 1.5]


def scaled(army, factor):
    return [[c, max(1, round(n * factor))] for c, n in army]


def side(kind, army, skills=(), book=True, machines=(), level="expert", spells=None, plus=None):
    primary = list(TYPES[kind])
    if plus:
        primary[plus[0]] += plus[1]
    return {"hero": HERO, "primary": primary, "level": LEVEL, "army": army, "spellBook": book,
            "spells": (BOOK if spells is None else list(spells)) if book else [],
            "secondary": [[s, level] for s in skills], "machines": list(machines)}


def pair(out, name, test, kind, stage, with_it, without):
    for seat in (0, 1):
        out.append({"name": f"{name}_{kind}_{stage}_s{seat}", "terrain": "grass", "test": test, "kind": kind, "stage": stage,
                    "seat": seat, "sides": [with_it, without] if seat == 0 else [without, with_it]})


def scenarios_b():
    """Second set: what a point of a primary skill is worth, the lower levels of the skills that count, and what
    a school of magic is worth with one spell of its own in the book (a guild holds five of fifteen)."""
    out = []
    primary_names = ["attack", "defence", "power", "knowledge"]
    for kind in TYPES:
        for stage, army in ARMIES.items():
            plain = side(kind, army)
            for i, label in enumerate(primary_names):
                pair(out, f"sb_{label}2", f"{label} +2", kind, stage, side(kind, army, plus=(i, 2)), plain)
            for skill in ("core:offence", "core:armorer", "core:waterMagic", "core:earthMagic"):
                for level in ("basic", "advanced"):
                    short = skill.split(":")[-1]
                    pair(out, f"sb_{short}{level}", f"{short} {level}", kind, stage, side(kind, army, [skill], level=level), plain)
            for school, spell in (("core:waterMagic", "core:bless"), ("core:waterMagic", "core:cure"), ("core:waterMagic", "core:weakness"),
                                  ("core:earthMagic", "core:slow"), ("core:earthMagic", "core:stoneSkin"), ("core:earthMagic", "core:shield"),
                                  ("core:airMagic", "core:haste"), ("core:fireMagic", "core:bloodlust")):
                short = school.split(":")[-1]
                one = spell.split(":")[-1]
                pair(out, f"sb_{short}{one}", f"{short} with {one} alone", kind, stage, side(kind, army, [school], spells=[spell]),
                     side(kind, army, spells=[spell]))
            # the spell alone against an empty book: what knowing it is worth without the school
            for spell in ("core:bless", "core:slow", "core:haste", "core:stoneSkin", "core:bloodlust", "core:cure", "core:weakness"):
                one = spell.split(":")[-1]
                pair(out, f"sb_only{one}", f"{one} alone, no school", kind, stage, side(kind, army, spells=[spell]), side(kind, army, book=False))
    return out


def scenarios():
    out = []
    for kind in TYPES:
        for stage, army in ARMIES.items():
            for skill in SKILLS:
                machines = MACHINES.get(skill, [])
                short = skill.split(":")[-1]
                for seat in (0, 1):
                    with_skill = side(kind, army, [skill], machines=machines)
                    without = side(kind, army, machines=machines)  # the machine on both sides: the skill is what differs
                    sides = [with_skill, without] if seat == 0 else [without, with_skill]
                    out.append({"name": f"sk_{short}_{kind}_{stage}_s{seat}", "terrain": "grass", "test": short, "kind": kind,
                                "stage": stage, "seat": seat, "sides": sides})
            for ratio in SCALE:
                for seat in (0, 1):
                    big = side(kind, scaled(army, ratio))
                    small = side(kind, army)
                    sides = [big, small] if seat == 0 else [small, big]
                    out.append({"name": f"sk_army{int(round(ratio * 100))}_{kind}_{stage}_s{seat}", "terrain": "grass",
                                "test": f"army x{ratio:.1f}", "kind": kind, "stage": stage, "seat": seat, "sides": sides})
            # a spell book against none (what the guilds are worth to this combat AI), and no difference at all
            for seat in (0, 1):
                sides = [side(kind, army), side(kind, army, book=False)]
                out.append({"name": f"sk_book_{kind}_{stage}_s{seat}", "terrain": "grass", "test": "spell book", "kind": kind,
                            "stage": stage, "seat": seat, "sides": sides if seat == 0 else sides[::-1]})
            out.append({"name": f"sk_equal_{kind}_{stage}_s0", "terrain": "grass", "test": "equal", "kind": kind, "stage": stage,
                        "seat": 0, "sides": [side(kind, army), side(kind, army)]})
    return out


def scenarios_e(library):
    """Third set, for duels of two settings of the combat AI: a Stronghold army against an army of every other town and
    an early Stronghold army against itself. Each army is what its town breeds - three weeks of plain creatures (mid),
    or eight weeks of the small and four to six of the great ones, upgraded (late) - scaled to the AI value of the
    Stronghold army of that stage. What a setting is worth is the mean over both seats, so the pairs need not be even."""
    creatures = json.loads(Path(library).read_text())["creatures"]
    value = {c["id"]: c["aiValue"] for c in creatures}
    towns = {}
    for c in creatures:
        if 1 <= c.get("level", 0) <= 7 and c.get("growth") and not c.get("special") and c["faction"] != "core:neutral":
            towns.setdefault(c["faction"], {}).setdefault(c["level"], []).append(c)
    weeks = {"mid": {1: 3, 2: 3, 3: 3, 4: 3, 5: 2, 6: 2, 7: 1}, "late": {1: 8, 2: 8, 3: 8, 4: 8, 5: 8, 6: 6, 7: 4}}

    def bred(faction, stage):
        army = []
        for level in range(1, 8):
            pair_ = sorted(towns[faction][level], key=lambda c: c["aiValue"])
            c = pair_[0] if stage == "mid" else pair_[1]
            army.append([c["id"], c["growth"] * weeks[stage][level]])
        return army

    worth = lambda army: sum(value[c] * n for c, n in army)
    out = []
    for stage, army in ARMIES.items():
        for faction in sorted(towns):
            foe = bred(faction, stage)
            foe = scaled(foe, worth(army) / worth(foe))
            kind = "warrior" if (len(out) // 2) % 2 == 0 else "mage"
            out.append({"name": f"du_{faction.split(':')[-1]}_{kind}_{stage}_s0", "terrain": "grass", "test": "towns", "kind": kind, "stage": stage,
                        "seat": 0, "sides": [side(kind, army), side(kind, foe)]})
    return out


def scenarios_m():
    """Fourth set, for duels of two settings of the combat AI: the same army and the same hero on both sides, both with one
    school of magic at expert (its spells then work on every stack) or with none - how well a setting uses its spells."""
    out = []
    for school in ("earth", "air", "water", "fire", "no"):
        for kind in TYPES:
            for stage, army in ARMIES.items():
                both = side(kind, army, skills=() if school == "no" else (f"core:{school}Magic",))
                out.append({"name": f"mg_{school}_{kind}_{stage}_s0", "terrain": "grass", "test": f"{school} magic on both sides", "kind": kind,
                            "stage": stage, "seat": 0, "sides": [both, both]})
    return out


def cmd_gen(args) -> int:
    work = Path(args.work).resolve()
    (work / "skill-scenarios").mkdir(parents=True, exist_ok=True)
    config_home = rt.make_config_home(args.mods)
    env = rt.client_env(config_home, args.client)
    maps_dir = rt.vcmi_data_dir() / "Maps" / SUBDIR
    maps_dir.mkdir(parents=True, exist_ok=True)
    made = failed = 0
    index = []
    try:
        for sc in (scenarios_e(args.library) if args.set == "E" else scenarios_b() if args.set == "B" else scenarios_m() if args.set == "M" else scenarios()):
            scen_file = work / "skill-scenarios" / f"{sc['name']}.json"
            scen_file.write_text(json.dumps(sc, indent=1))
            out = maps_dir / f"{sc['name']}.vmap"
            res = subprocess.run([args.client, "--headless", "--arena-genbattle", str(scen_file), "--arena-out", str(out)],
                                 capture_output=True, text=True, timeout=300, env=env)
            if res.returncode == 0 and out.exists():
                made += 1
                index.append({k: sc[k] for k in ("name", "test", "kind", "stage", "seat")})
            else:
                failed += 1
                print(f"FAILED {sc['name']}: {res.stderr.strip()[-300:]}")
        index_file = maps_dir / "index.json"
        if index_file.exists():
            fresh = {e["name"] for e in index}
            index = [e for e in json.loads(index_file.read_text()) if e["name"] not in fresh] + index
        index_file.write_text(json.dumps(index, indent=1))
        print(f"{made} battles ready in {maps_dir} ({failed} failed)")
        return 0 if made else 1
    finally:
        shutil.rmtree(config_home, ignore_errors=True)


def cmd_play(args) -> int:
    maps_dir = rt.vcmi_data_dir() / "Maps" / SUBDIR
    index = {e["name"]: e for e in json.loads((maps_dir / "index.json").read_text())}
    maps = sorted(p for p in maps_dir.glob("*.vmap") if args.filter in p.name and p.stem in index)
    out = Path(args.out).resolve()
    out.mkdir(parents=True, exist_ok=True)
    play_args = SimpleNamespace(client=args.client, base_port=args.base_port, timeout=600, stall_seconds=120, keep_logs=False,
                                mods=args.mods, max_days=3, difficulty=4, ai_params=args.ai_params, battle_params=args.ai_params)
    done_file = out / "results.jsonl"
    have = set()
    if done_file.exists():
        for line in done_file.read_text().splitlines():
            rec = json.loads(line)
            have.add((rec["name"], rec["seedNo"]))
    jobs = [(i * args.seeds + s, p, s) for i, p in enumerate(maps) for s in range(args.seeds) if (p.stem, s) not in have]

    def one(match, path, seed_no):
        rec = rt.play_match(play_args, match, f"MAPS/{SUBDIR.upper()}/{path.stem.upper()}", args.ai, args.ai, args.seed + 7919 * seed_no + match, out, True)
        rec["name"] = path.stem
        rec["seedNo"] = seed_no
        shutil.rmtree(out / f"logs_{match:04d}", ignore_errors=True)
        return rec

    print(f"{len(jobs)} battles to play ({len(have)} done)", flush=True)
    with ThreadPoolExecutor(max_workers=args.jobs) as pool, open(done_file, "a") as sink:
        futures = [pool.submit(one, *job) for job in jobs]
        for n, future in enumerate(as_completed(futures), start=1):
            sink.write(json.dumps(future.result()) + "\n")
            sink.flush()
            if n % 20 == 0 or n == len(jobs):
                print(f"{n}/{len(jobs)} battles", flush=True)
    return cmd_report(args)


def cmd_duel(args) -> int:
    """The same battles between two parameter sets of the combat AI: on the maps of equal armies (sk_equal_*) one side
    plays with --variant, the other with --base; every map with the variant attacking and defending."""
    maps_dir = rt.vcmi_data_dir() / "Maps" / SUBDIR
    maps = sorted(p for p in maps_dir.glob("*.vmap") if args.filter in p.name)
    out = Path(args.out).resolve()
    out.mkdir(parents=True, exist_ok=True)
    play_args = SimpleNamespace(client=args.client, base_port=args.base_port, timeout=600, stall_seconds=120, keep_logs=args.keep_logs,
                                mods=args.mods, max_days=3, difficulty=4, ai_params=args.variant, opponent_params=args.base,
                                battle_params=args.variant, ai_log="debug" if args.keep_logs else "")
    done_file = out / "results.jsonl"
    have = set()
    if done_file.exists():
        for line in done_file.read_text().splitlines():
            rec = json.loads(line)
            have.add((rec["name"], rec["seedNo"], rec["variantSide"]))
    jobs = []
    for i, path in enumerate(maps):
        for seed_no in range(args.seeds):
            for k, colour in enumerate(("red", "blue")):
                if (path.stem, seed_no, colour) not in have:
                    jobs.append(((i * args.seeds + seed_no) * 2 + k, path, seed_no, colour))

    def one(match, path, seed_no, colour):
        other = getattr(args, "opponent_ai", "") or args.ai   # (another plugin's combat AI on the other side: --opponent-ai FairAI)
        rec = rt.play_match(play_args, match, f"MAPS/{SUBDIR.upper()}/{path.stem.upper()}",
                            {"red": args.ai if colour == "red" else other, "blue": args.ai if colour == "blue" else other}, [colour],
                            args.seed + 7919 * seed_no + match // 2, out, True)
        rec["name"] = path.stem
        rec["seedNo"] = seed_no
        rec["variantSide"] = colour
        if not args.keep_logs:
            shutil.rmtree(out / f"logs_{match:04d}", ignore_errors=True)
        return rec

    with ThreadPoolExecutor(max_workers=args.jobs) as pool, open(done_file, "a") as sink:
        futures = [pool.submit(one, *job) for job in jobs]
        for future in as_completed(futures):
            sink.write(json.dumps(future.result()) + "\n")
            sink.flush()
    scores, wins, by_seat = [], 0, {"red": [], "blue": []}
    for line in done_file.read_text().splitlines():
        rec = json.loads(line)
        battle = rec.get("result", {}).get("battle")
        if not battle:
            continue
        by = {s["player"]: s for s in battle["sides"]}
        mine = rec["variantSide"]
        other = "blue" if mine == "red" else "red"
        score = by[mine]["remainingFraction"] - by[other]["remainingFraction"]
        scores.append(score)
        by_seat[mine].append(score)
        wins += rec["result"].get("winner") == mine
    if not scores:
        print("no battles")
        return 1
    mean = statistics.mean(scores)
    half = 1.96 * statistics.pstdev(scores) / len(scores) ** 0.5
    seat = lambda c: f"{statistics.mean(by_seat[c]):+.3f}" if by_seat[c] else "-"
    print(f"variant {args.variant} against {args.base or '{}'}: {len(scores)} battles, won {wins}, score {mean:+.3f} +- {half:.3f} "
          f"(attacking {seat('red')}, defending {seat('blue')})")
    return 0


def cmd_report(args) -> int:
    maps_dir = rt.vcmi_data_dir() / "Maps" / SUBDIR
    index = {e["name"]: e for e in json.loads((maps_dir / "index.json").read_text())}
    out = Path(args.out).resolve()
    rows = collections.defaultdict(list)   # (test, kind, stage) -> [(score, won)]
    errors = 0
    for line in (out / "results.jsonl").read_text().splitlines():
        rec = json.loads(line)
        e = index.get(rec["name"])
        battle = rec.get("result", {}).get("battle")
        if not e or not battle or rec.get("result", {}).get("outcome") != "battle":
            errors += 1
            continue
        by = {s["player"]: s for s in battle["sides"]}
        first, second = ("red", "blue") if e["seat"] == 0 else ("blue", "red")   # first: the side with the skill
        score = by[first]["remainingFraction"] - by[second]["remainingFraction"]
        won = rec["result"].get("winner") == first
        for key in ((e["test"], e["kind"], e["stage"]), (e["test"], e["kind"], "all"), (e["test"], "all", "all"),
                    (e["test"], "seat", "attacks" if e["seat"] == 0 else "defends")):
            rows[key].append((score, won))

    def mean(key):
        x = [s for s, _ in rows.get(key, [])]
        return statistics.mean(x) if x else None

    def worth(score, kind, stage):
        """the army ratio at which a side without skills scores the same (linear between the points of the scale)"""
        pts = [(1.0, 0.0)] + [(r, mean((f"army x{r:.1f}", kind, stage))) for r in SCALE]
        pts = [(r, s) for r, s in pts if s is not None]
        if score is None or len(pts) < 2:
            return None
        if score <= 0:
            return 1.0 + score * (pts[1][0] - 1.0) / max(1e-9, pts[1][1])   # below the scale: mirrored first step
        for (r0, s0), (r1, s1) in zip(pts, pts[1:]):
            if score <= s1:
                return r0 + (r1 - r0) * (score - s0) / max(1e-9, s1 - s0)
        return pts[-1][0]

    tests = sorted({k[0] for k in rows}, key=lambda t: -(mean((t, "all", "all")) or 0))
    print(f"# Skill bench ({sum(len(v) for k, v in rows.items() if k[1] == 'all' and k[2] == 'all')} battles, {errors} without a result)")
    print()
    print("Score = surviving share of the side with the skill minus the other side's; worth = as good as an army this many times as big.")
    print()
    print("| test | battles | won | score | worth | " + " | ".join(f"{kind} {stage}" for kind in TYPES for stage in ARMIES) + " | it attacks | it defends |")
    print("|---|---|---|---|---|---|---|---|---|---|---|")
    for t in tests:
        x = rows[(t, "all", "all")]
        cells = []
        for kind in TYPES:
            for stage in ARMIES:
                s = mean((t, kind, stage))
                w = worth(s, kind, stage)
                cells.append("-" if s is None else f"{s:+.2f}" + ("" if w is None or t.startswith("army") else f" (x{w:.2f})"))
        w_all = [worth(mean((t, kind, stage)), kind, stage) for kind in TYPES for stage in ARMIES]
        w_all = [w for w in w_all if w is not None]
        print(f"| {t} | {len(x)} | {sum(1 for _, won in x if won)} | {statistics.mean(s for s, _ in x):+.3f} | "
              f"{'x%.2f' % statistics.mean(w_all) if w_all and not t.startswith('army') else '-'} | " + " | ".join(cells)
              + " | " + " | ".join("-" if mean((t, "seat", seat)) is None else f"{mean((t, 'seat', seat)):+.2f}" for seat in ("attacks", "defends")) + " |")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = parser.add_subparsers(dest="cmd", required=True)
    g = sub.add_parser("gen")
    g.add_argument("--client", required=True)
    g.add_argument("--mods", default="hota")
    g.add_argument("--work", default="skill-bench-work")
    g.add_argument("--set", default="A", choices=["A", "B", "E", "M"], help="A: every skill at expert and the scale of armies; B: primary skills, lower levels, schools by spell; M: both heroes with the same school of magic; E: Stronghold against the armies of all towns, for duels (--filter du_)")
    g.add_argument("--library", default="", help="set E: the library dump (--arena-dump-library) with the creatures' values and growth")
    p = sub.add_parser("play")
    p.add_argument("--client", required=True)
    p.add_argument("--ai", default="ClaudeAI")
    p.add_argument("--mods", default="hota")
    p.add_argument("--out", required=True)
    p.add_argument("--jobs", type=int, default=1)
    p.add_argument("--filter", default="")
    p.add_argument("--seeds", type=int, default=2)
    p.add_argument("--seed", type=int, default=9000)
    p.add_argument("--base-port", type=int, default=9600)
    p.add_argument("--ai-params", default="")
    r = sub.add_parser("report")
    r.add_argument("--out", required=True)
    d = sub.add_parser("duel")
    d.add_argument("--client", required=True)
    d.add_argument("--ai", default="ClaudeAI")
    d.add_argument("--mods", default="hota")
    d.add_argument("--out", required=True)
    d.add_argument("--variant", required=True, help="JSON: parameters of the side under test")
    d.add_argument("--base", default="", help="JSON: parameters of the other side (default: the profile)")
    d.add_argument("--keep-logs", action="store_true", help="keep the client logs of every battle (debug)")
    d.add_argument("--opponent-ai", default="", help="the plugin whose combat AI plays the other side (default: the same as --ai)")
    d.add_argument("--jobs", type=int, default=1)
    d.add_argument("--filter", default="sk_equal")
    d.add_argument("--seeds", type=int, default=12)
    d.add_argument("--seed", type=int, default=9000)
    d.add_argument("--base-port", type=int, default=9700)
    args = parser.parse_args()
    return {"gen": cmd_gen, "play": cmd_play, "report": cmd_report, "duel": cmd_duel}[args.cmd](args)


if __name__ == "__main__":
    sys.exit(main())

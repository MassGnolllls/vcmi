#!/usr/bin/env python3
"""Mirror maps for any matchup (owner's order of 7.12.2026 22:07).

Made like mirror_maps.py (the underground is a copy of the surface, one player in each world), and on top:

- Every town on a level is of the faction of the player who starts there: the start town is a random town (the
  player picks its faction and hero in the lobby), the two other towns of the level are random towns aligned to that
  player; every faction's creature dwelling becomes a random dwelling of the same level linked to the start town.
- Three towns per level, the start town included.
- A sawmill and an ore pit within two days' travel of the start town, reached without passing a guard.
- One gem pond, one sulfur dune, one crystal cavern and one alchemist's lab, each guarded, all four the same
  travel from the start town and at least three days away. No other mines of those resources.
- Land only (no water), monsters as "strong" in VCMI's random maps.

A day's travel is 1500 movement points (a hero whose slowest troops have speed 3 or less); costs as the game counts
them (terrain of the tile left, roads when both tiles have one, diagonal steps times the square root of two).

  matchup_maps.py make --client build/bin/vcmiclient --out DIR [--plan s:2SM4d,m:Skirmish M,...] [--seed 61000]
  matchup_maps.py check MAP.vmap
"""
import argparse
import copy
import heapq
import json
import math
import random
import re
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import mirror_maps as mm  # noqa: E402
import run_tournament as rt  # noqa: E402

DAY = 1500
TERRAIN_COST = {"dt": 100, "sa": 150, "gr": 100, "sn": 150, "sw": 175, "rg": 125, "sb": 100, "lv": 100, "hl": 100, "ws": 125}
ROAD_COST = {"d": 75, "g": 65, "c": 50}
RARE = ["gemPond", "sulfurDune", "crystalCavern", "alchemistLab"]
NEAR = ["sawmill", "orePit"]
GUARD_VALUE = 4500    # the generator's guard of a mine worth 3500 with monsters "strong" (ObjectManager::chooseGuard)
TOLERANCE = 100       # the four rare mines: equal travel within this many movement points (a step on even land)
PICKUP = {"resource", "randomResource", "treasureChest", "spellScroll", "campfire", "scholar", "pandoraBox", "artifact",
          "randomArtifact", "randomArtifactTreasure", "randomArtifactMinor", "randomArtifactMajor", "randomArtifactRelic"}
SIZES = {"s": 36, "m": 72, "l": 108, "xl": 144}
DEFAULT_PLAN = ["s:7SB0b", "s:2SM2i|7SB0b", "s:5SB0a|4SM0g|7SB0b",
                "m:Speed 1|2SM4d", "m:2SM4d(2)|2SM4d", "m:8MM0e|2SM0k|4SM0d",
                "l:Monk's Retreat|2SM4d", "l:Extreme L|Blockbuster L|7SB0b",
                "xl:6LM10|Vortex", "xl:Vortex|Frozen Dragons|6LM10"]


# ----------------------------------------------------------------------------------- data

def library(client):
    path = HERE / "guardbench-work" / "library.json"
    if not path.exists():
        path.parent.mkdir(parents=True, exist_ok=True)
        subprocess.run([client, "--headless", "--arena-dump-library", str(path)], capture_output=True, timeout=600)
    lib = json.loads(path.read_text())
    return {c["id"].split(":")[-1]: c for c in lib["creatures"]}


def dwelling_creatures():
    """creatureGeneratorCommon subtype -> creature names, from the game's and HotA's object configs"""
    found = {}
    roots = [HERE.parent / "config" / "objects", rt.vcmi_data_dir() / "Mods" / "hota"]
    for root in roots:
        for f in root.rglob("*.json"):
            try:
                data = mm.loads(f.read_text(encoding="utf-8", errors="replace"))
            except Exception:
                continue
            if not isinstance(data, dict):
                continue
            for key in ("creatureGeneratorCommon", "core:creatureGeneratorCommon"):
                types = (data.get(key) or {}).get("types") if isinstance(data.get(key), dict) else None
                for name, t in (types or {}).items():
                    if isinstance(t, dict) and t.get("creatures"):
                        found[name] = t["creatures"]
    return found


# ------------------------------------------------------------------------------- geometry

class Level:
    """one level for travel costs: mm.World plus terrain kinds, roads and the sides objects are entered from"""

    def __init__(self, terrain, objects):
        self.terrain = terrain
        self.objects = objects
        self.world = mm.World(terrain, objects)
        self.kinds = [[cell[:2] for cell in row] for row in terrain]
        self.roads = [[(m.group(1) if (m := re.search(r"p([dgc])\d", cell[2:])) else None) for cell in row] for row in terrain]
        # tiles a hero goes on over: monsters (a fight) and what he picks up
        self.through = set(self.world.monster_tiles) | {t for t, o in self.world.visit.items() if o["type"] in PICKUP}

    def step(self, a, b):
        if self.roads[a[1]][a[0]] and self.roads[b[1]][b[0]]:
            cost = ROAD_COST[self.roads[a[1]][a[0]]]
        else:
            cost = TERRAIN_COST.get(self.kinds[a[1]][a[0]], 100)
        if a[0] != b[0] and a[1] != b[1]:
            cost = int(cost * math.sqrt(2))
        return cost

    def enters(self, cur, t):
        """may a hero on tile cur step onto tile t (an object's visitable tile: from the sides its template allows)"""
        w = self.world
        if t in w.visit:
            vf = (w.visit[t].get("template") or {}).get("visitableFrom") or ["---", "+-+", "+++"]
            return vf[cur[1] - t[1] + 1][cur[0] - t[0] + 1] == "+"
        return w.free(t)

    def costs(self, start, avoid_guards=False, goal=None):
        """travel cost from a start tile (a town's gate). Monsters are passed by fighting them (avoid_guards: the
        tiles they guard are never entered), what lies on the way is picked up, any other visitable tile is reached
        but not passed, monoliths lead on. With a goal the search ends there (the other costs are then partial)."""
        w = self.world
        dist = {start: 0}
        heap = [(0, start)]
        while heap:
            d, cur = heapq.heappop(heap)
            if d > dist.get(cur, 1 << 60):
                continue
            if cur == goal:
                break
            if cur != start and cur in w.visit and cur not in self.through and cur not in w.teleport:
                continue
            for dx in (-1, 0, 1):
                for dy in (-1, 0, 1):
                    if not (dx or dy):
                        continue
                    t = (cur[0] + dx, cur[1] + dy)
                    if not w.inside(t) or (avoid_guards and t in w.guarded) or not self.enters(cur, t):
                        continue
                    nd = d + self.step(cur, t)
                    if nd < dist.get(t, 1 << 60):
                        dist[t] = nd
                        heapq.heappush(heap, (nd, t))
            if cur in w.teleport and cur != start:
                for t in w.teleport[cur]:
                    if d < dist.get(t, 1 << 60):
                        dist[t] = d
                        heapq.heappush(heap, (d, t))
        return dist


def gate_of(town):
    _, vis = mm.footprint(town)
    return sorted(vis)[0]


def visitable_of(obj):
    _, vis = mm.footprint(obj)
    return sorted(vis)[0] if vis else (obj["x"], obj["y"])


def reachable_objects(level, start, avoid_guards=False):
    dist = level.costs(start, avoid_guards=avoid_guards)
    return {o["instanceName"] for o in level.objects if any(t in dist for t in mm.footprint(o)[1])}


def next_index(objects):
    top = 0
    for o in objects:
        _, _, index = o["instanceName"].rpartition("_")
        if index.isdigit() and int(index) < mm.COPY - 1:
            top = max(top, int(index))
    return top + 1


# ---------------------------------------------------------------------------------- shaping

class Shaper:
    def __init__(self, files, rng, creatures, dwellings, templates):
        self.files = files
        self.rng = rng
        self.creatures = creatures
        self.dwellings = dwellings
        self.templates = templates  # mine subtype -> template (from all maps made so far)
        self.objects = files["objects.json"]
        self.terrain = files["surface_terrain.json"]
        self.notes = {}
        self.rejected = set()
        self.hidden = []  # gone from the level in the end (the blue town, what the mirror drops)
        self.extra = []   # put on the level in the end (the gate)
        towns = {o.get("options", {}).get("owner"): o for o in self.objects if o["type"] == "town" and o.get("options", {}).get("owner")}
        if set(towns) != {"red", "blue"}:
            raise ValueError(f"needs a red and a blue town, has {sorted(towns)}")
        self.red, self.blue = towns["red"], towns["blue"]
        self.index = next_index(self.objects)

    def view(self, objects=None):
        """the objects of the level as it will be in the end: without the blue town and what the mirror drops, with
        the gate"""
        objects = self.objects if objects is None else objects
        return [o for o in objects if not any(o is h for h in self.hidden)] + self.extra

    def level(self, extra=()):
        return Level(self.terrain, self.view() + list(extra))

    def new_name(self, kind):
        name = f"{kind}_{self.index}"
        self.index += 1
        return name

    # -- towns: the start town and the two nearest other towns (the blue town goes in mm.mirror)
    def towns(self):
        lvl = self.level()
        dist = lvl.costs(gate_of(self.red))
        others = [o for o in self.objects if o["type"] == "town" and o is not self.red and o is not self.blue]
        reach = sorted((dist[gate_of(o)], o["instanceName"]) for o in others if gate_of(o) in dist)
        if len(reach) < 2:
            raise ValueError(f"only {len(reach)} other towns in reach")
        keep = {name for _, name in reach[:2]}
        self.objects[:] = [o for o in self.objects if not (o["type"] == "town" and o in others and o["instanceName"] not in keep)]
        self.notes["towns"] = [round(c / DAY, 1) for c, _ in reach[:2]]

    # -- the gate between the two worlds
    def place_gate(self, midpoint):
        """the subterranean gate into the other player's world: in a mirror every spot is as far from the one town as
        from the other, so it goes where the base map's two ways met (midpoint), but at least three days out - the
        way from town to town is then at least six days. Nothing may be cut off."""
        start = gate_of(self.red)
        lvl = self.level()
        w = lvl.world
        dist = lvl.costs(start)
        before = reachable_objects(lvl, start)
        gb, gv = mm.footprint({"x": 0, "y": 0, "template": mm.GATE_TEMPLATE})
        (mvx, mvy), = [(midpoint[0] + x, midpoint[1] + y) for (x, y) in gv]
        mid = min((dist[e] for e in ((mvx - 1, mvy + 1), (mvx, mvy + 1), (mvx + 1, mvy + 1)) if e in dist), default=0)
        target = max(mid, 3 * DAY + TOLERANCE)
        cands = []
        for ay in range(len(self.terrain)):
            for ax in range(len(self.terrain[0])):
                cells = {(ax + x, ay + y) for (x, y) in gb | gv}
                if not all(w.free(c) and c not in w.visit and c not in w.guarded for c in cells):
                    continue
                (vx, vy), = [(ax + x, ay + y) for (x, y) in gv]
                costs = [dist[e] + lvl.step(e, (vx, vy)) for e in ((vx - 1, vy + 1), (vx, vy + 1), (vx + 1, vy + 1)) if e in dist and w.free(e)]
                if costs and min(costs) >= target - 2 * TOLERANCE:
                    cands.append((abs(min(costs) - target), ax, ay))
        cands.sort()
        for _, ax, ay in cands[:80]:
            gate = mm.gate_object(ax, ay)
            test = Level(self.terrain, self.view() + [gate])
            if not before <= reachable_objects(test, start):
                continue
            got = test.costs(start).get(visitable_of(gate))
            if got is None or got < 3 * DAY:
                continue
            self.extra = [gate]
            self.notes["gate_days"] = round(got / DAY, 2)
            return ax, ay
        raise ValueError("no place for the gate")

    # -- dwellings of a faction's creatures: random dwellings of their level linked to the start town
    def dwellings_random(self):
        """a dwelling becomes the player's dwelling of its level when the largest dwelling of any faction - the
        entrance tile with one tile left and right of it and the row above - fits there: no other entrance under it,
        everything still reached, the dwelling itself from below. Others are taken away."""
        converted = removed = 0
        start = gate_of(self.red)
        before = reachable_objects(self.level(), start)
        width, height = len(self.terrain[0]), len(self.terrain)
        rooms = {}  # instance name -> the room of a converted dwelling (for the tests of the next ones)
        for o in list(self.objects):
            if o["type"] != "creatureGeneratorCommon":
                continue
            names = self.dwellings.get(o["subtype"])
            creature = self.creatures.get(names[0][0].split(":")[-1]) if names and names[0] else None
            faction = (creature or {}).get("faction", "")
            if not creature or faction in ("", "core:neutral", "neutral") or not 1 <= creature.get("level", 0) <= 7:
                continue
            vx, vy = visitable_of(o)
            room = {"instanceName": o["instanceName"], "type": "creatureGeneratorCommon", "x": vx + 1, "y": vy,
                    "template": {"mask": ["BBB", "BAB"], "visitableFrom": ["---", "---", "+++"]}}
            own = set().union(*mm.footprint(o))
            w = self.level().world
            ok = vx + 1 < width and vy + 1 < height
            in_the_way = []  # things to pick up lying where the dwelling may stand: moved aside
            for t in set().union(*mm.footprint(room)):
                if not ok or not w.inside(t) or t in own:
                    continue
                if not w.land[t[1]][t[0]]:
                    ok = False
                elif t in w.visit:
                    other = w.visit[t]
                    if other["type"] in PICKUP and not any(other is x for x in in_the_way):
                        in_the_way.append(other)
                    elif other["type"] not in PICKUP:
                        ok = False
            moves = []
            others = [rooms.get(x["instanceName"], x) for x in self.objects if x is not o]
            if ok:
                for thing in in_the_way:
                    move = self.move_aside(thing, room, others + [room], start, before)
                    if move is None:
                        ok = False
                        break
                    moves.append(move)
            if ok:
                test = Level(self.terrain, self.view(others + [room]))
                ok = before <= reachable_objects(test, start)
            if ok:
                o["type"] = "randomDwellingLvl"
                o["subtype"] = f"objectLvl{creature['level']}"
                o["options"] = {"sameAsTown": self.red["instanceName"]}
                rooms[o["instanceName"]] = room
                converted += 1
                self.notes["moved_aside"] = self.notes.get("moved_aside", 0) + len(moves)
            else:
                for thing, x, y in moves:
                    thing["x"], thing["y"] = x, y
                self.objects.remove(o)
                before.discard(o["instanceName"])
                removed += 1
        self.notes["dwellings"] = {"random": converted, "removed": removed}

    def move_aside(self, thing, room, objects, start, before):
        """put a thing to pick up on a free tile near where it lay, nothing cut off: (thing, old x, old y) or None"""
        room_tiles = set().union(*mm.footprint(room))
        w = Level(self.terrain, self.view(objects)).world
        ox, oy = thing["x"], thing["y"]
        tx, ty = visitable_of(thing)
        for r in range(1, 5):
            ring = [(tx + dx, ty + dy) for dx in range(-r, r + 1) for dy in range(-r, r + 1) if max(abs(dx), abs(dy)) == r]
            for t in ring:
                moved = {**thing, "x": ox + t[0] - tx, "y": oy + t[1] - ty}
                tiles = set().union(*mm.footprint(moved))
                if any(not w.free(u) or u in w.visit or u in room_tiles for u in tiles):
                    continue
                test = Level(self.terrain, self.view([x for x in objects if x is not thing] + [moved]))
                if before <= reachable_objects(test, start):
                    thing["x"], thing["y"] = moved["x"], moved["y"]
                    return thing, ox, oy
        return None

    # -- mines
    def template_for(self, subtype):
        for o in self.objects:
            if o["type"] == "mine" and o.get("subtype") == subtype:
                return copy.deepcopy(o["template"])
        if subtype in self.templates:
            return copy.deepcopy(self.templates[subtype])
        raise ValueError(f"no template for {subtype}")

    def remove_with_guards(self, gone):
        """take objects away, and the monsters that stood at their entrances guarding nothing else"""
        gone_vis = set()
        for o in gone:
            gone_vis |= mm.footprint(o)[1]
        self.objects[:] = [o for o in self.objects if not any(o is g for g in gone)]
        others = {t for o in self.objects if o["type"] != "monster" for t in mm.footprint(o)[1]}
        guards = []
        for o in self.objects:
            if o["type"] != "monster":
                continue
            (mx_, my_) = visitable_of(o)
            area = {(mx_ + dx, my_ + dy) for dx in (-1, 0, 1) for dy in (-1, 0, 1)}
            if area & gone_vis and not area & others:
                guards.append(o)
        self.objects[:] = [o for o in self.objects if not any(o is g for g in guards)]
        return len(guards)

    def fits(self, lvl, obj, guard_tile=None, safe=None):
        """an object (and its guard) on free land, its entrance below its visitable tile"""
        blocked, vis = mm.footprint(obj)
        w = lvl.world
        for t in blocked | vis:
            if not w.free(t) or t in w.visit or t in w.guarded:
                return False
        (vx, vy) = sorted(vis)[0]
        entry = (vx, vy + 1)
        if not w.free(entry) or entry in w.visit or entry in w.guarded:
            return False
        if guard_tile:
            # the guard watches the entrance and nothing else
            for dx in (-1, 0, 1):
                for dy in (-1, 0, 1):
                    t = (guard_tile[0] + dx, guard_tile[1] + dy)
                    if t in w.visit and t not in vis:
                        return False
        if safe is not None and entry not in safe:
            return False
        return True

    def guards_of(self, obj):
        """the monsters standing at an object's entrance"""
        vx, vy = visitable_of(obj)
        approach = {(vx + dx, vy + dy) for dx in (-1, 0, 1) for dy in (0, 1) if dx or dy}
        out = []
        for m in self.objects:
            if m["type"] == "monster":
                gx, gy = visitable_of(m)
                if any(max(abs(t[0] - gx), abs(t[1] - gy)) <= 1 for t in approach):
                    out.append(m)
        return out

    def near_mines(self):
        """one sawmill and one ore pit, within two days and reached without passing a guard: the nearest of the map's
        own (its guard sent away if it guards nothing else), else a new one; the others go"""
        start = gate_of(self.red)
        notes = {}
        for subtype in NEAR:
            template = self.template_for(subtype)
            lvl = self.level()
            dist = lvl.costs(start)
            safe_before = reachable_objects(lvl, start, avoid_guards=True)
            mines = [o for o in self.objects if o["type"] == "mine" and o.get("subtype") == subtype]
            keep = None
            for c, i in sorted((dist[visitable_of(o)], i) for i, o in enumerate(mines) if dist.get(visitable_of(o), 1 << 60) <= 2 * DAY):
                mine = mines[i]
                guards = self.guards_of(mine)
                test = Level(self.terrain, self.view([o for o in self.objects if not any(o is g for g in guards)]))
                safe = test.costs(start, avoid_guards=True)
                if safe.get(visitable_of(mine), 1 << 60) > 2 * DAY:
                    continue
                gained = reachable_objects(test, start, avoid_guards=True) - safe_before - {mine["instanceName"]}
                if gained:
                    continue  # the guard kept more than the mine
                self.objects[:] = [o for o in self.objects if not any(o is g for g in guards)]
                keep = mine
                notes[subtype] = round(safe[visitable_of(mine)] / DAY, 2)
                if guards:
                    notes[subtype + "_unguarded"] = len(guards)
                break
            self.remove_with_guards([o for o in mines if o is not keep])
            if keep is not None:
                continue
            lvl = self.level()
            safe = lvl.costs(start, avoid_guards=True)
            before = reachable_objects(lvl, start)
            safe_before = reachable_objects(lvl, start, avoid_guards=True)
            spots = []
            for y in range(len(self.terrain)):
                for x in range(len(self.terrain[0])):
                    obj = {"x": x, "y": y, "template": template}
                    if not self.fits(lvl, obj, safe=safe):
                        continue
                    (vx, vy) = sorted(mm.footprint(obj)[1])[0]
                    c = safe.get((vx, vy + 1))
                    if c is not None and 600 <= c <= 2 * DAY - 200:
                        spots.append((c, x, y))
            self.rng.shuffle(spots)
            spots.sort(key=lambda sp: sp[0])
            placed = False
            for c, x, y in spots[:150]:
                obj = {"instanceName": self.new_name("mine"), "l": 0, "subtype": subtype, "template": template, "type": "mine", "x": x, "y": y}
                test = Level(self.terrain, self.view(self.objects + [obj]))
                if not before <= reachable_objects(test, start) or not safe_before <= reachable_objects(test, start, avoid_guards=True) | {obj["instanceName"]}:
                    continue
                c2 = test.costs(start, avoid_guards=True).get(visitable_of(obj))
                if c2 is None or c2 > 2 * DAY:
                    continue
                self.objects.append(obj)
                notes[subtype] = round(c2 / DAY, 2)
                notes[subtype + "_new"] = True
                placed = True
                break
            if not placed:
                raise ValueError(f"no room for a {subtype} near the start")
        self.notes["near"] = notes

    def guard_kinds(self, value):
        """monster kinds of this map whose stack of about `value` AI value has 4 to 60 creatures: (name, amount, sample)"""
        kinds = {}
        for o in self.objects:
            if o["type"] == "monster" and o.get("subtype") in self.creatures:
                kinds.setdefault(o["subtype"], o)
        good = []
        for name, sample in sorted(kinds.items()):
            c = self.creatures[name]
            if c.get("special") or not c.get("aiValue") or not 1 <= c.get("level", 0) <= 6:
                continue
            amount = round(value / c["aiValue"])
            if 4 <= amount <= 60:
                good.append((name, amount, sample))
        if not good:
            raise ValueError("no monster kind for the guards")
        return good

    def guard_at(self, sample, amount, tile):
        guard = copy.deepcopy(sample)
        guard["instanceName"] = self.new_name("monster")
        guard["x"], guard["y"] = tile
        # (the monster's mask: put its visitable tile on the tile)
        bx, by = sorted(mm.footprint(guard)[1])[0]
        guard["x"] += tile[0] - bx
        guard["y"] += tile[1] - by
        guard.setdefault("options", {})["amount"] = amount
        return guard

    def rare_mines(self):
        """the four rare mines, each with a guard at its entrance, all four the same travel from the start town (within
        TOLERANCE), at least three days away, far from each other; the map's own rare and abandoned mines go"""
        start = gate_of(self.red)
        self.remove_with_guards([o for o in self.objects if (o["type"] == "mine" and o.get("subtype") in RARE) or o["type"] == "abandonedMine"])
        lvl = self.level()
        before = reachable_objects(lvl, start)
        safe_before = reachable_objects(lvl, start, avoid_guards=True)
        dist = lvl.costs(start)
        masks = {s: self.template_for(s) for s in RARE}
        union = union_template(list(masks.values()))
        kinds = self.guard_kinds(GUARD_VALUE)
        probe_guard = kinds[0][2]
        width, height = len(self.terrain[0]), len(self.terrain)
        cands = []
        for y in range(height):
            for x in range(width):
                obj = {"x": x, "y": y, "template": union}
                vis = sorted(mm.footprint(obj)[1])[0]
                if not all(sorted(mm.footprint({"x": x, "y": y, "template": m})[1])[0] == vis for m in masks.values()):
                    continue
                if vis[1] + 2 >= height or not self.fits(lvl, obj, guard_tile=(vis[0], vis[1] + 1)):
                    continue
                approach = [(vis[0] + dx, vis[1] + dy) for dx in (-1, 0, 1) for dy in (0, 1) if dx or dy]
                costs = [dist[e] + lvl.step(e, vis) for e in approach if e in dist and lvl.world.free(e)]
                if costs:
                    cands.append((min(costs), x, y, vis))
        cands.sort()
        # exact travel, with the mine and its guard in place, for the spots from three days on (nearest first)
        exact = []
        tried = 0
        for c, x, y, vis in cands:
            if c < 3 * DAY - 300:
                continue
            probe = [{"instanceName": "probe_mine_0", "type": "mine", "x": x, "y": y, "template": union},
                     {**self.guard_at(probe_guard, 10, (vis[0], vis[1] + 1)), "instanceName": "probe_monster_0"}]
            got = Level(self.terrain, self.view(self.objects + probe)).costs(start, goal=vis).get(vis)
            tried += 1
            if got is not None and got >= 3 * DAY:
                exact.append((got, x, y, vis))
                if self.place_rare(exact, before, safe_before, start, kinds, masks):
                    self.notes["rare_tried"] = tried
                    return
            if tried >= 600:
                break
        raise ValueError(f"no four places for the rare mines at an equal distance (spots {len(cands)}, tried {tried}, at 3+ days {len(exact)})")

    def place_rare(self, exact, before, safe_before, start, kinds, masks):
        """four spots of the same travel (within TOLERANCE), far from each other, the newest spot among them; then all
        four mines and guards checked together"""
        newest = exact[-1]
        for sep in (8, 6, 4):
            for lo in sorted({e[0] for e in exact if newest[0] - TOLERANCE <= e[0] <= newest[0]}):
                window = [e for e in exact if lo <= e[0] <= lo + TOLERANCE and e is not newest]
                for attempt in range(4):
                    self.rng.shuffle(window)
                    picks = [newest]
                    for e in window:
                        if all(max(abs(e[3][0] - p[3][0]), abs(e[3][1] - p[3][1])) >= sep for p in picks):
                            picks.append(e)
                        if len(picks) == 4:
                            break
                    if len(picks) < 4:
                        break
                    key = tuple(sorted((p[1], p[2]) for p in picks))
                    if key in self.rejected:
                        continue
                    if self.try_rare(picks, before, safe_before, start, kinds, masks):
                        return True
                    self.rejected.add(key)
        return False

    def try_rare(self, picks, before, safe_before, start, kinds, masks):
        order = RARE[:]
        self.rng.shuffle(order)
        added = []
        index = self.index
        for (c, x, y, vis), subtype in zip(picks, order):
            mine = {"instanceName": self.new_name("mine"), "l": 0, "subtype": subtype, "template": copy.deepcopy(masks[subtype]),
                    "type": "mine", "x": x, "y": y}
            name, amount, sample = self.rng.choice(kinds)
            added += [mine, self.guard_at(sample, amount, (vis[0], vis[1] + 1))]
        test = Level(self.terrain, self.view(self.objects + added))
        names = {o["instanceName"] for o in added}
        ok = before <= reachable_objects(test, start) and safe_before <= reachable_objects(test, start, avoid_guards=True) | names
        if ok:
            dist = test.costs(start)
            safe = test.costs(start, avoid_guards=True)
            got = [dist.get(visitable_of(o)) for o in added if o["type"] == "mine"]
            ok = None not in got and max(got) - min(got) <= TOLERANCE and min(got) >= 3 * DAY
            ok = ok and not any(visitable_of(o) in safe for o in added if o["type"] == "mine")
        if not ok:
            self.index = index
            return False
        self.objects.extend(added)
        self.notes["rare"] = {o["subtype"]: round(dist[visitable_of(o)] / DAY, 3) for o in added if o["type"] == "mine"}
        self.notes["rare_mp"] = sorted(got)
        self.notes["guards"] = [f"{o['options']['amount']} {o['subtype']}" for o in added if o["type"] == "monster"]
        return True


def union_template(templates):
    """one mask covering all of them (all anchored at the bottom right), with the first one's sides of entry"""
    masks = [t["mask"] for t in templates]
    h = max(len(m) for m in masks)
    w = max(len(r) for m in masks for r in m)
    rows = []
    for r in range(h):
        row = ""
        for c in range(w):
            chars = set()
            for m in masks:
                rr = r - (h - len(m))
                if rr < 0:
                    continue
                line = m[rr]
                cc = c - (w - len(line))
                if cc >= 0:
                    chars.add(line[cc])
            row += "A" if "A" in chars else ("B" if "B" in chars else "V")
        rows.append(row)
    return {"mask": rows, "visitableFrom": templates[0].get("visitableFrom") or ["---", "+-+", "+++"]}


def finish(files, label, size):
    """after the mirror: random towns of the players' factions, header for any matchup"""
    objs = files["objects.json"]
    start = {}
    for o in objs:
        if o["type"] == "town" and o.get("options", {}).get("owner") in ("red", "blue"):
            start[o["l"]] = o
    for o in objs:
        if o["type"] != "town":
            continue
        owner = o.get("options", {}).get("owner")
        o["type"] = "randomTown"
        o["subtype"] = "object"
        if not owner:
            o.setdefault("options", {})["alignmentToPlayer"] = "red" if o["l"] == 0 else "blue"
    header = files["header.json"]
    for colour, info in header["players"].items():
        info.pop("allowedFactions", None)
        info["randomFaction"] = True
        info["canPlay"] = "PlayerOrAI"
    title = f"Matchup {size.upper()} {label}"
    text = (f"Mirror map for any matchup ({size.upper()}): every player has a world of his own - the underground is a copy of "
            f"the surface; a subterranean gate at least three days from the start town leads into the other world. All towns "
            f"and dwellings of a world are of its player's faction. Three towns each; one sawmill and one ore pit within two "
            f"days, unguarded; one gem pond, sulfur dune, crystal cavern and alchemist's lab, guarded, all four equally far "
            f"and at least three days away. Land only, on which every faction moves alike; strong monsters. ({mm.MARKER})")
    header["name"] = {"exactStrings": [title], "localStrings": None, "message": [0], "numbers": None, "stringsTextID": None}
    header["description"] = {"exactStrings": [text], "localStrings": None, "message": [0], "numbers": None, "stringsTextID": None}


def faction_dwellings(creatures, dwellings):
    """the dwelling kinds of a faction's creatures (those of neutral creatures may stay as they are)"""
    out = set()
    for subtype, names in dwellings.items():
        creature = creatures.get(names[0][0].split(":")[-1]) if names and names[0] else None
        if creature and creature.get("faction", "") not in ("", "core:neutral", "neutral") and 1 <= creature.get("level", 0) <= 7:
            out.add(subtype)
    return out


def verify(files, faction_dw):
    """the owner's rules on both levels"""
    problems = []
    objs = files["objects.json"]
    for l, terrain_name in ((0, "surface_terrain.json"), (1, "underground_terrain.json")):
        terrain = files[terrain_name]
        level_objs = [o for o in objs if o["l"] == l]
        towns = [o for o in level_objs if o["type"] == "randomTown"]
        own = [o for o in towns if o.get("options", {}).get("owner")]
        if len(towns) != 3 or len(own) != 1:
            problems.append(f"level {l}: {len(towns)} towns, {len(own)} owned")
            continue
        colour = own[0]["options"]["owner"]
        for t in towns:
            if t is not own[0] and t["options"].get("alignmentToPlayer") != colour:
                problems.append(f"level {l}: town {t['instanceName']} not aligned to {colour}")
        lvl = Level(terrain, level_objs)
        start = gate_of(own[0])
        safe = lvl.costs(start, avoid_guards=True)
        dist = lvl.costs(start)
        for subtype in NEAR:
            near = [safe.get(visitable_of(o)) for o in level_objs if o["type"] == "mine" and o.get("subtype") == subtype]
            if len(near) != 1 or near[0] is None or near[0] > 2 * DAY:
                problems.append(f"level {l}: {subtype}s at {near} (wanted one, unguarded, within two days)")
        rare = {}
        for o in level_objs:
            if o["type"] == "mine" and o.get("subtype") in RARE:
                rare.setdefault(o["subtype"], []).append(dist.get(visitable_of(o)))
        if sorted(rare) != sorted(RARE) or any(len(v) != 1 for v in rare.values()):
            problems.append(f"level {l}: rare mines {rare}")
        else:
            got = [v[0] for v in rare.values()]
            if None in got or max(got) - min(got) > TOLERANCE or min(got) < 3 * DAY:
                problems.append(f"level {l}: rare mines at {got}")
            for o in level_objs:
                if o["type"] == "mine" and o.get("subtype") in RARE and visitable_of(o) in safe:
                    problems.append(f"level {l}: {o['subtype']} reached without a fight")
        for g in (o for o in level_objs if o["type"] == "subterraneanGate"):
            if dist.get(visitable_of(g), 0) < 3 * DAY:
                problems.append(f"level {l}: the gate at {dist.get(visitable_of(g))}")
        if any(o["type"] in ("abandonedMine",) for o in level_objs):
            problems.append(f"level {l}: abandoned mine")
        for o in level_objs:
            if o["type"] == "creatureGeneratorCommon" and o.get("subtype") in faction_dw:
                problems.append(f"level {l}: dwelling {o['subtype']} is not random")
                break
            if o["type"] == "randomDwellingLvl" and o["options"].get("sameAsTown") != own[0]["instanceName"]:
                problems.append(f"level {l}: dwelling {o['instanceName']} linked to {o['options'].get('sameAsTown')}")
                break
        kinds = {cell[:2] for row in terrain for cell in row}
        if kinds - EVEN_LAND:
            problems.append(f"level {l}: land of uneven cost {sorted(kinds - EVEN_LAND)}")
    return problems


# --------------------------------------------------------------------------------- templates

TEMPLATE_MOD = "matchupgen"
# Land every faction crosses at the same cost: the terrains of movement cost 100 (no penalty to lose on native
# land) and sand (native to no faction, 150 for everyone). The four rare mines are then equally far in any matchup.
EVEN_LAND = {"dt", "gr", "lv", "sb", "hl", "sa"}  # (terrain codes in the map files)
TERRAINS = {"flat": ["dirt", "grass", "lava", "sand"], "sand": ["sand"]}


def template_mod(wanted):
    """this machine's mod (only for making the base maps) with copies of VCMI's templates whose zones all draw
    their land from one of TERRAINS: wanted = [(template, terrains key)] -> {(template, key): new name}"""
    src = HERE.parent / "Mods" / "vcmi" / "Content" / "config" / "rmg"
    found = {}
    for f in sorted(src.rglob("*")):
        if f.suffix.lower() != ".json" or "Unused" in str(f):
            continue
        try:
            data = mm.loads(f.read_text(encoding="utf-8", errors="replace"))
        except Exception:
            continue
        for name, t in data.items():
            if isinstance(t, dict) and "zones" in t:
                found.setdefault(name, t)
    out, names = {}, {}
    for template, key in wanted:
        if template not in found:
            raise ValueError(f"no template {template}")
        t = copy.deepcopy(found[template])
        for z in t["zones"].values():
            z.pop("terrainTypeLikeZone", None)
            z.pop("bannedTerrains", None)
            z["terrainTypes"] = TERRAINS[key]
            z["matchTerrainToTown"] = False
        name = f"Matchup {key} {template}"
        out[name] = t
        names[(template, key)] = name
    root = rt.vcmi_data_dir() / "Mods" / TEMPLATE_MOD
    (root / "content" / "config" / "rmg").mkdir(parents=True, exist_ok=True)
    (root / "mod.json").write_text(json.dumps({
        "name": "Matchup map templates", "description": "VCMI's templates with even land, for arena/matchup_maps.py",
        "author": "FairAI arena", "version": "1.0", "modType": "Templates", "compatibility": {"min": "1.7.0"},
        "templates": ["config/rmg/matchup.json"]}, indent=1))
    (root / "content" / "config" / "rmg" / "matchup.json").write_text(json.dumps(out, indent=1))
    return names


# ---------------------------------------------------------------------------------- commands

def make_one(args, size, choices, seed0, label, creatures, dwellings, templates, names):
    """the best of several base maps for one entry of the plan: (files, entry) or None. Good enough: the rare mines
    at most four days away and the towns at most four and a half."""
    pool = "matchup-base"
    base_dir = rt.vcmi_data_dir() / "Maps" / pool
    key = "sand" if size == "s" else "flat"
    best = None
    for attempt in range(args.attempts):
        template = choices[attempt % len(choices)]
        seed = seed0 + attempt
        name = names[(template, key)]
        cmd = [sys.executable, str(HERE / "run_tournament.py"), "genmaps", "--client", args.client, "--count", "1",
               "--template", name, "--size", size, "--players", "2", "--towns", "castle,castle", "--pool", pool,
               "--mods", args.mods + "," + TEMPLATE_MOD, "--levels", "1", "--water", "none", "--monsters", "strong",
               "--seed", str(seed), "--force"]
        res = subprocess.run(cmd, capture_output=True, text=True)
        stem = "".join(ch for ch in name if ch.isalnum() or ch in "_.-")
        found = [p for p in base_dir.glob(f"*_{seed}.vmap") if p.name.startswith(stem + "_")]
        if res.returncode != 0 or not found:
            print(f"{size} {template} seed {seed}: generation failed", file=sys.stderr)
            continue
        files = mm.read_map(found[0])
        found[0].unlink()
        for o in files["objects.json"]:
            if o["type"] == "mine" and o.get("subtype") and o["subtype"] not in templates:
                templates[o["subtype"]] = copy.deepcopy(o["template"])
        try:
            shaper = Shaper(files, random.Random(seed), creatures, dwellings, templates)
            # the shaping sees the level as it will be after the mirror: no blue town, no dropped objects, the gate
            midpoint = mm.find_gate(files["surface_terrain.json"], files["objects.json"], shaper.red, shaper.blue)
            shaper.hidden = [o for o in files["objects.json"] if o is shaper.blue or o["type"] in mm.DROP]
            shaper.towns()
            gx, gy = shaper.place_gate(midpoint)
            shaper.dwellings_random()
            shaper.near_mines()
            shaper.rare_mines()
            mirrored, info = mm.mirror(files, label=label, gate_at=(gx, gy))
            finish(mirrored, label, size)
        except ValueError as e:
            print(f"{size} {template} seed {seed}: {e}", file=sys.stderr)
            continue
        problems = mm.check(mirrored) + verify(mirrored, faction_dwellings(creatures, dwellings))
        if problems:
            print(f"{size} {template} seed {seed}: {problems[:4]}", file=sys.stderr)
            continue
        rare_days = min(shaper.notes["rare_mp"]) / DAY
        town_days = max(shaper.notes["towns"])
        score = rare_days + 0.5 * town_days
        entry = {"size": size, "template": template, "terrain": TERRAINS[key], "seed": seed, **shaper.notes,
                 "gate": info["gate"]}
        print(f"{size} {template} seed {seed}: rare {rare_days:.2f} days, towns {shaper.notes['towns']}", file=sys.stderr)
        if best is None or score < best[0]:
            best = (score, mirrored, entry)
        if rare_days <= 4.0 and town_days <= 4.5:
            break
    return best and best[1:]


def cmd_make(args):
    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    creatures = library(args.client)
    dwellings = dwelling_creatures()
    plan = [p.split(":", 1) for p in (args.plan.split(",") if args.plan else DEFAULT_PLAN)]
    plan = [(size, choices.split("|")) for size, choices in plan]
    names = template_mod(sorted({(t, "sand" if size == "s" else "flat") for size, choices in plan for t in choices}))
    templates = {}
    report = []
    counters = {}
    for i, (size, choices) in enumerate(plan):
        counters[size] = counters.get(size, 0) + 1
        label = str(counters[size])
        made = make_one(args, size, choices, args.seed + 100 * i, label, creatures, dwellings, templates, names)
        if not made:
            print(f"{size} {choices}: no map after {args.attempts} attempts", file=sys.stderr)
            continue
        mirrored, entry = made
        name = f"Matchup_{size.upper()}_{label}.vmap"
        mm.write_map(mirrored, out / name)
        entry = {"map": name, **entry}
        report.append(entry)
        print(json.dumps(entry), flush=True)
    (out / "matchup_maps.json").write_text(json.dumps(report, indent=1))
    return 0 if len(report) == len(plan) else 1


def cmd_check(args):
    files = mm.read_map(args.map)
    problems = mm.check(files) + verify(files, faction_dwellings(library(args.client), dwelling_creatures()))
    print(problems or "ok")
    return 0 if not problems else 1


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest="cmd", required=True)
    m = sub.add_parser("make")
    m.add_argument("--client", required=True)
    m.add_argument("--out", required=True)
    m.add_argument("--plan", default="", help="size:template|fallback|...,... (default: 3 S, 3 M, 2 L, 2 XL)")
    m.add_argument("--mods", default="hota")
    m.add_argument("--seed", type=int, default=61000)
    m.add_argument("--attempts", type=int, default=8)
    c = sub.add_parser("check")
    c.add_argument("--client", required=True)
    c.add_argument("map")
    args = p.parse_args()
    return {"make": cmd_make, "check": cmd_check}[args.cmd](args)


if __name__ == "__main__":
    sys.exit(main())

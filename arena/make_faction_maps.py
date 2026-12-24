#!/usr/bin/env python3
"""Copies of the mirrored matchup maps on which both players start with one given faction.
usage: make_faction_maps.py SRC_DIR DST_DIR FACTION PREFIX   (e.g. core:stronghold SH)
The start hero stays the game's random hero of that town (other than the lab of 21.-23.12., which
always gave the candidate Tyraxor and the opponent Krellion)."""
import json, re, sys, zipfile
from pathlib import Path

def read(z, member):
    return json.loads(re.sub(r'(?m)^\s*//.*$', '', z.read(member).decode('utf-8-sig')))

src, dst, faction, prefix = Path(sys.argv[1]), Path(sys.argv[2]), sys.argv[3], sys.argv[4]
dst.mkdir(parents=True, exist_ok=True)
for path in sorted(src.glob('Matchup_*.vmap')):
    with zipfile.ZipFile(path) as z:
        head = read(z, 'header.json')
        for side in ('red', 'blue'):
            player = head['players'][side]
            player.pop('randomFaction', None)
            player['allowedFactions'] = {'anyOf': [faction]}
        out = dst / path.name.replace('Matchup', prefix)
        with zipfile.ZipFile(out, 'w', compression=zipfile.ZIP_DEFLATED) as o:
            for name in z.namelist():
                payload = json.dumps(head).encode() if name == 'header.json' else z.read(name)
                o.writestr(zipfile.ZipInfo(name, (2026, 1, 1, 0, 0, 0)), payload, compress_type=zipfile.ZIP_DEFLATED)
    print(out.name, {k: head['players'][k].get('allowedFactions') for k in ('red', 'blue')}, head['players']['red'].get('mainTown'))

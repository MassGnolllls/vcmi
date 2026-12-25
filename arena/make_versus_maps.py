#!/usr/bin/env python3
"""Copies of the mirrored matchup maps for one faction against another: for every source map two copies,
<PREFIX>_<name of B>_<size>_<n>_r (red starts with A, blue with B) and ..._b (red with B, blue with A).
usage: make_versus_maps.py SRC_DIR DST_DIR FACTION_A FACTION_B PREFIX [SIZE]   (e.g. core:stronghold core:castle SX S)
With run_tournament.py play --only-matches the AI under test can be given faction A in every game: on the
_b copies the odd match numbers (it plays blue), on the _r copies the even ones (it plays red)."""
import json, re, sys, zipfile
from pathlib import Path

def read(z, member):
    return json.loads(re.sub(r'(?m)^\s*//.*$', '', z.read(member).decode('utf-8-sig')))

src, dst, a, b, prefix = Path(sys.argv[1]), Path(sys.argv[2]), sys.argv[3], sys.argv[4], sys.argv[5]
size = sys.argv[6] if len(sys.argv) > 6 else ''
dst.mkdir(parents=True, exist_ok=True)
name_b = b.split(':')[-1]
for path in sorted(src.glob(f'Matchup_{size}*.vmap')):
    for tag, red, blue in (('r', a, b), ('b', b, a)):
        with zipfile.ZipFile(path) as z:
            head = read(z, 'header.json')
            for side, faction in (('red', red), ('blue', blue)):
                player = head['players'][side]
                player.pop('randomFaction', None)
                player['allowedFactions'] = {'anyOf': [faction]}
            out = dst / (path.stem.replace('Matchup', f'{prefix}_{name_b}') + f'_{tag}.vmap')
            with zipfile.ZipFile(out, 'w', compression=zipfile.ZIP_DEFLATED) as o:
                for name in z.namelist():
                    payload = json.dumps(head).encode() if name == 'header.json' else z.read(name)
                    o.writestr(zipfile.ZipInfo(name, (2026, 1, 1, 0, 0, 0)), payload, compress_type=zipfile.ZIP_DEFLATED)
        print(out.name, {k: head['players'][k].get('allowedFactions') for k in ('red', 'blue')})

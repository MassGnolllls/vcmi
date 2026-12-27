#!/usr/bin/env python3
"""Gives the towns of generated arena maps back the buildings a random map starts with.

The generator gives every start town a fort and the "default" set: a tavern, the first dwelling, the second by chance (rolled
when the game starts). When such a map is written to a file, the engine's map writer (CGTownInstance::serializeJsonOptions)
sees the fort, calls the town customised and writes `"buildings": {"allOf": ["core:fort"]}` - and a town read back that way is
taken at its word: a fort, no tavern, no dwelling. Every pool made with `run_tournament.py genmaps` until 27.12.2026 started
from such bare towns, a random map played from the menu never does. `"hasFort": true` is what the writer should have said.

usage: town_defaults.py MAP.vmap... [--into DIRECTORY]   (without --into the files are changed in place)
"""
import argparse
import pathlib
import re
import shutil
import sys
import tempfile
import zipfile

BARE = re.compile(r'"buildings"\s*:\s*\{(?:\s*//[^\n]*\n)*\s*"allOf"\s*:\s*\[(?:\s*//[^\n]*\n)*\s*"core:fort"\s*\](?:\s*//[^\n]*\n)*\s*\}')


def repair(source: pathlib.Path, target: pathlib.Path) -> int:
    """copies the map with its towns repaired, returns how many there were"""
    changed = 0
    with zipfile.ZipFile(source) as old, tempfile.NamedTemporaryFile(delete=False, suffix=".vmap") as handle:
        with zipfile.ZipFile(handle, "w", zipfile.ZIP_DEFLATED) as new:
            for entry in old.infolist():
                data = old.read(entry.filename)
                if entry.filename == "objects.json":
                    text, changed = BARE.subn('"hasFort" : true', data.decode())
                    data = text.encode()
                new.writestr(entry.filename, data)
    shutil.move(handle.name, target)
    target.chmod(0o644)
    return changed


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("maps", nargs="+", type=pathlib.Path)
    parser.add_argument("--into", type=pathlib.Path)
    args = parser.parse_args()
    if args.into:
        args.into.mkdir(parents=True, exist_ok=True)
    for path in args.maps:
        count = repair(path, args.into / path.name if args.into else path)
        print(f"{path.name}: {count} town(s) with a fort start with the default buildings again")
    return 0


if __name__ == "__main__":
    sys.exit(main())

#!/usr/bin/env python3
"""
Static fairness check for FairAI.

FairAI may only use information a human player in the same seat could see. This script
scans the FairAI sources for API uses that would bypass that rule. It complements the
runtime checks of the arena (cheat codes forbidden, 'cheated' flag reported per player).

Rules
  1. Never, anywhere: cheat codes / chat commands, direct access to the full game state
     or the raw map, unchecked object/tile access, raw creature slot containers.
  2. Only inside Perception/: the info callbacks that describe foreign armies
     (getHeroInfo, getTownInfo, ArmyDescriptor), what a right click on a building shows, and
     the reading of the public tables of buildings. Everything else must use Perception.
  3. Never: what a particular building on the map holds (its rolled rewards and guards).
     FairAI knows the table of its kind - what such a building can hold and how often -
     and the guards only once the game lists them.
  4. A hero's window may be built from the hero itself only as the battle window builds it
     (initFromHero with EInfoLevel::INBATTLE: primary skills, morale, luck, spell points of
     both heroes of a battle, as the game's interface shows them) - no other level, anywhere.

Exit code 0 = clean, 1 = violations found.
"""
import re
import sys
from pathlib import Path

AI_DIR = Path(__file__).resolve().parent.parent / "AI"
ROOT = AI_DIR / "FairAI"
# Every AI of the FairAI family is checked, and so are the files of VCMI's BattleAI that are compiled
# into them (the fork changes a few of them): a forbidden call there would be one of ours as well.
ROOTS = [d for d in (AI_DIR / "FairAI", AI_DIR / "ClaudeAI", AI_DIR / "BattleAI") if d.exists()]

FORBIDDEN_EVERYWHERE = {
    r"\bsendMessage\s*\(": "chat/cheat commands are not allowed",
    r"vcmieagles|vcmiwhoami|nwcrevelation|nwcwhatisthematrix|vcmiolorin|vcmisilmaril": "cheat code literal",
    r"\bgameState\s*\(\s*\)": "direct access to the full game state",
    r"\bgetMap\s*\(\s*\)": "direct access to the raw map",
    r"\bgetObjInstance\s*\(": "unchecked object access (bypasses visibility)",
    r"\bgetTileUnchecked\s*\(": "unchecked tile access (bypasses visibility)",
    r"\bisVisibleFor\s*\(": "visibility queries for other players",
    r"\bgetObj\s*\([^;]*,\s*false\s*\)": "object access with visibility errors silenced",
    r"\.stacks\b|->stacks\b": "raw creature slot container",
    r"\bfogOfWarMap\b": "raw fog-of-war data (use Perception)",
    r"(\.|->)\s*configuration\b": "what a particular building holds (only the public table of its kind may be used)",
    r"\bgetAvailableRewards\s*\(": "the rewards a particular building holds",
    r"\binitFromHero\s*\((?![^;]*EInfoLevel::INBATTLE)": "a hero's window built from the hero itself: only as the battle window shows it (INBATTLE)",
    r"\bInfoAboutHero\s*\(\s*\w+\s*,": "a hero's window built from the hero itself (use initFromHero with INBATTLE in a battle)",
}

ONLY_IN_PERCEPTION = {
    r"\bgetHeroInfo\s*\(": "foreign hero info must go through Perception",
    r"\bgetTownInfo\s*\(": "foreign town info must go through Perception",
    r"\bArmyDescriptor\s*\(": "army descriptors must go through Perception",
    r"\bgetPopupComponents\s*\(": "what a right click shows must go through Perception",
    r"\bwasScouted\s*\(": "what a right click shows must go through Perception",
    r"\bgenerateConfiguration\s*\(": "tables are read in Perception, by the kind of building alone",
    r"\bgetGrailPos\s*\(": "the puzzle map must go through Perception: the place itself only once every obelisk has been visited",
}


def strip_comments(text: str) -> str:
    text = re.sub(r"/\*.*?\*/", lambda m: "\n" * m.group(0).count("\n"), text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def main() -> int:
    if not ROOT.exists():
        print(f"FairAI sources not found at {ROOT}")
        return 1

    violations = []
    files = sorted(p for root in ROOTS for p in root.rglob("*") if p.suffix in (".cpp", ".h"))
    for path in files:
        rel = path.relative_to(AI_DIR)
        in_perception = len(rel.parts) > 1 and rel.parts[1] == "Perception"
        code = strip_comments(path.read_text(encoding="utf-8", errors="replace"))
        for lineno, line in enumerate(code.splitlines(), 1):
            for pattern, why in FORBIDDEN_EVERYWHERE.items():
                if re.search(pattern, line):
                    violations.append(f"{rel}:{lineno}: {why}: {line.strip()}")
            if not in_perception:
                for pattern, why in ONLY_IN_PERCEPTION.items():
                    if re.search(pattern, line):
                        violations.append(f"{rel}:{lineno}: {why}: {line.strip()}")

    print(f"checked {len(files)} source files in {', '.join(r.name for r in ROOTS)}")
    if violations:
        print(f"{len(violations)} fairness violation(s):")
        for v in violations:
            print("  " + v)
        return 1
    print("no fairness violations found")
    return 0


if __name__ == "__main__":
    sys.exit(main())

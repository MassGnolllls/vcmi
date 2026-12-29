# ClaudeAI

An independent, non-cheating AI for VCMI (adventure map and combat), branched on 24 December 2026
from FairAI's lab state V170. It lives next to FairAI: its own library (`ClaudeAI`), its own
namespace (`CAI`), its own play profile. FairAI stays untouched and is the reference every change
is measured against - both can play in one game.

Why a branch and not more switches: see the evaluation of 23 December 2026 (project document
`evaluierung-fairai-stronghold-2026-12-23`). In short: 360 parameters, decisions overridden after
the search, series of one to four games. ClaudeAI keeps what was measured, fixes what was found
and replaces special cases by general components that are tested before they become default.

## What differs from FairAI

`git diff --no-index AI/FairAI AI/ClaudeAI` shows every difference - the file names are the same on
purpose. The log lines keep the prefixes `FairAI ...` and `FairBattleAI: ...` so that all tools in
`arena/` read both AIs (the colour tells them apart).

- **Play profile as a readable file:** `config/ai/claudeai/profile.json` (a copy is built into the
  library). Layers: profile -> `CAI_PARAMS` (environment) -> the arena's per-player parameters.
  `"useProfile": 0` leaves the profile out. Unknown parameter names are errors in the log.
  The profile's section `"sizes"` holds what counts on larger maps only (`"72"`: from 72 tiles width on),
  its section `"factions"` what a town plays differently, as data.
- **Fixes (on):** a battle in a town without a fort is played by our own search (`fieldTowns`);
  Bloodlust goes to units that fight hand to hand, Precision to shooters (`casterTargets`); the
  draw for random blessings is repeatable; what the simulator knows beyond plain damage belongs to
  the player (`SimSwitches`), not to the process.
- **Single creatures in front for any army** (`screens`): before a guard fight the main hero puts
  one or two single creatures of its cheapest stack in front where the forecast of that fight says
  so. In the profile since 24.12.2026; the offline test on the guard benchmark carried it
  (`arena/bench_baits.py`).
- **Sieges** (in the profile since 24.12.2026; each carried by fresh sieges of `arena/siege_bench.py`): cyclops shoot at the
  gate until it is down (`siegeShots`); single cyclops are set apart before the step into a walled
  town (`siegeSingles`); our own search plays our shooters and flyers instead of VCMI's BattleAI
  (`siegeSearch 3`, the simulator counts the wall penalty). Measured without gain and left off:
  our own search behind our own walls (`siegeDefence`), a wall factor by fort level (`wallsByFort`).
- **The build rule for maps of the size S is out of the profile** (`smallMap 0`), and a foreign town
  counts what it yields to every hero (`townWorth`): with these and the siege switches ClaudeAI won
  40 : 20 against FairAI V170 on 24.12.2026 (sequential test 4, `STATUS.md`).
- **Search over our next decisions** against map guards (`deepSearch`, `Combat/DeepSearch.h`) with
  rolled damage (`rollDamage`): off - the guard benchmark has not carried it so far.
- **Town buildings that raise hero stats** (Hall of Valhalla and the like) valued by what they give
  (`heroBuildings`), **hero specialties** in the choice of heroes (`heroSpecialty`): off until whole
  games carried them.

The state of every proposal of the evaluation: `STATUS.md` (German, for the owner).

## Rules (unchanged from FairAI)

- No cheating: everything the AI knows about others comes through `Perception/`.
  `python3 arena/check_fairness.py` must stay clean.
- A new parameter is off until a test of sufficient size carried it; fixes of plain errors are on.
  Every parameter has a comment in `Adventure/Params.h`: what, why, what was measured.
- Tests: `arena/guard_bench.py` (battles against guards; `gen --faction`, `--baits`, `--split`),
  `arena/bench_compare.py` (two runs battle by battle), `arena/bench_kinds.py`, `arena/bench_baits.py`,
  `arena/unit_lab.py --ai ClaudeAI` (simulator against the game), `arena/sprt.py` (sequential test for
  whole games), `arena/game_compare.py`, `arena/make_faction_maps.py`, `arena/ab_test.py`.
- Windows: `windows/` holds the installer for the package the workflow `fairai-windows.yml` publishes
  as release `claudeai-latest` (input `package: ClaudeAI`). It never touches `fairai-latest`.

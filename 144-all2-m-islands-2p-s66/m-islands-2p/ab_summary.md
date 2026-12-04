# A/B test (2 configs, seeds 66)

Paired against `spsupply`: mean difference over the games both played (95% CI). score = army share at the day limit, towns = share of the towns held; both 1 for a win and 0 for a loss.

| config | params | games | won | lost | score | diff vs base | towns | diff vs base | pairs |
|---|---|---|---|---|---|---|---|---|---|
| spsupply | `{"statPlaces": 1, "collectorRing": 2, "dwellingRounds": 1, "supplyRuns": 2, "supplyShare": 0.1, "supplyWeek": 1, "scouts": -2}` | 12 | 11 | 1 | 0.917 ± 0.163 | - | 0.917 ± 0.163 | - | 12 |
| spall2 | `{"statPlaces": 1, "collectorRing": 2, "dwellingRounds": 1, "supplyRuns": 2, "supplyShare": 0.1, "supplyWeek": 1, "scouts": -2, "payEval": 2, "expPlaces": 1, "artCarry": 2, "pathPickup": 1, "homeFirst": 1, "fightForecast": 2, "spellForecast": 1, "castForecast": 1, "sites": 1, "garrisonBehind": 1, "approachGuards": 1}` | 12 | 9 | 3 | 0.750 ± 0.256 | -0.167 ± 0.220 | 0.750 ± 0.256 | -0.167 ± 0.220 | 12 |

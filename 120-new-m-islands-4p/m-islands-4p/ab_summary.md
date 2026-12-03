# A/B test (2 configs, seeds 64)

Paired against `spsupply`: mean difference over the games both played (95% CI). score = army share at the day limit, towns = share of the towns held; both 1 for a win and 0 for a loss.

| config | params | games | won | lost | score | diff vs base | towns | diff vs base | pairs |
|---|---|---|---|---|---|---|---|---|---|
| spsupply | `{"statPlaces": 1, "collectorRing": 2, "dwellingRounds": 1, "supplyRuns": 2, "supplyShare": 0.1, "supplyWeek": 1, "scouts": -2}` | 12 | 3 | 1 | 0.681 ± 0.186 | - | 0.639 ± 0.200 | - | 12 |
| spnew | `{"statPlaces": 1, "collectorRing": 2, "dwellingRounds": 1, "supplyRuns": 2, "supplyShare": 0.1, "supplyWeek": 1, "scouts": -2, "payEval": 1, "expPlaces": 1, "heroesByWork": 1, "artCarry": 1, "pathPickup": 1, "slowForecast": 1}` | 12 | 4 | 1 | 0.703 ± 0.186 | +0.022 ± 0.195 | 0.639 ± 0.220 | -0.000 ± 0.234 | 12 |

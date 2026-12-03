# A/B test (2 configs, seeds 64)

Paired against `spsupply`: mean difference over the games both played (95% CI). score = army share at the day limit, towns = share of the towns held; both 1 for a win and 0 for a loss.

| config | params | games | won | lost | score | diff vs base | towns | diff vs base | pairs |
|---|---|---|---|---|---|---|---|---|---|
| spsupply | `{"statPlaces": 1, "collectorRing": 2, "dwellingRounds": 1, "supplyRuns": 2, "supplyShare": 0.1, "supplyWeek": 1, "scouts": -2}` | 12 | 7 | 3 | 0.676 ± 0.251 | - | 0.639 ± 0.260 | - | 12 |
| spnew | `{"statPlaces": 1, "collectorRing": 2, "dwellingRounds": 1, "supplyRuns": 2, "supplyShare": 0.1, "supplyWeek": 1, "scouts": -2, "payEval": 1, "expPlaces": 1, "heroesByWork": 1, "artCarry": 1, "pathPickup": 1, "slowForecast": 1}` | 12 | 3 | 6 | 0.396 ± 0.258 | -0.280 ± 0.349 | 0.361 ± 0.257 | -0.278 ± 0.360 | 12 |

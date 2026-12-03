# A/B test (3 configs, seeds 62, 63)

Paired against `spsupply`: mean difference over the games both played (95% CI). score = army share at the day limit, towns = share of the towns held; both 1 for a win and 0 for a loss.

| config | params | games | won | lost | score | diff vs base | towns | diff vs base | pairs |
|---|---|---|---|---|---|---|---|---|---|
| spsupply | `{"statPlaces": 1, "collectorRing": 2, "dwellingRounds": 1, "supplyRuns": 2, "supplyShare": 0.1, "supplyWeek": 1, "scouts": -2}` | 24 | 19 | 5 | 0.792 ± 0.166 | - | 0.792 ± 0.166 | - | 24 |
| spsea | `{"statPlaces": 1, "collectorRing": 2, "dwellingRounds": 1, "supplyRuns": 2, "supplyShare": 0.1, "supplyWeek": 1, "scouts": -2, "seaScouts": 1}` | 24 | 18 | 5 | 0.785 ± 0.165 | -0.007 ± 0.167 | 0.778 ± 0.165 | -0.014 ± 0.169 | 24 |
| spsea2 | `{"statPlaces": 1, "collectorRing": 2, "dwellingRounds": 1, "supplyRuns": 2, "supplyShare": 0.1, "supplyWeek": 1, "scouts": -2, "seaScouts": 2}` | 24 | 18 | 6 | 0.750 ± 0.177 | -0.042 ± 0.276 | 0.750 ± 0.177 | -0.042 ± 0.276 | 24 |

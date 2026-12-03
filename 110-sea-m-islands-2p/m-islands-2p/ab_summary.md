# A/B test (3 configs, seeds 62, 63)

Paired against `spsupply`: mean difference over the games both played (95% CI). score = army share at the day limit, towns = share of the towns held; both 1 for a win and 0 for a loss.

| config | params | games | won | lost | score | diff vs base | towns | diff vs base | pairs |
|---|---|---|---|---|---|---|---|---|---|
| spsupply | `{"statPlaces": 1, "collectorRing": 2, "dwellingRounds": 1, "supplyRuns": 2, "supplyShare": 0.1, "supplyWeek": 1, "scouts": -2}` | 12 | 11 | 1 | 0.917 ± 0.163 | - | 0.917 ± 0.163 | - | 12 |
| spsea | `{"statPlaces": 1, "collectorRing": 2, "dwellingRounds": 1, "supplyRuns": 2, "supplyShare": 0.1, "supplyWeek": 1, "scouts": -2, "seaScouts": 1}` | 12 | 11 | 1 | 0.917 ± 0.163 | +0.000 ± 0.000 | 0.917 ± 0.163 | +0.000 ± 0.000 | 12 |
| spsea2 | `{"statPlaces": 1, "collectorRing": 2, "dwellingRounds": 1, "supplyRuns": 2, "supplyShare": 0.1, "supplyWeek": 1, "scouts": -2, "seaScouts": 2}` | 12 | 8 | 4 | 0.667 ± 0.279 | -0.250 ± 0.352 | 0.667 ± 0.279 | -0.250 ± 0.352 | 12 |

# A/B test (3 configs, seeds 62, 63)

Paired against `spsupply`: mean difference over the games both played (95% CI). score = army share at the day limit, towns = share of the towns held; both 1 for a win and 0 for a loss.

| config | params | games | won | lost | score | diff vs base | towns | diff vs base | pairs |
|---|---|---|---|---|---|---|---|---|---|
| spsupply | `{"statPlaces": 1, "collectorRing": 2, "dwellingRounds": 1, "supplyRuns": 2, "supplyShare": 0.1, "supplyWeek": 1, "scouts": -2}` | 24 | 1 | 0 | 0.751 ± 0.046 | - | 0.660 ± 0.067 | - | 24 |
| spsea | `{"statPlaces": 1, "collectorRing": 2, "dwellingRounds": 1, "supplyRuns": 2, "supplyShare": 0.1, "supplyWeek": 1, "scouts": -2, "seaScouts": 1}` | 24 | 2 | 0 | 0.789 ± 0.048 | +0.038 ± 0.057 | 0.667 ± 0.076 | +0.007 ± 0.080 | 24 |
| spsea2 | `{"statPlaces": 1, "collectorRing": 2, "dwellingRounds": 1, "supplyRuns": 2, "supplyShare": 0.1, "supplyWeek": 1, "scouts": -2, "seaScouts": 2}` | 24 | 2 | 0 | 0.774 ± 0.073 | +0.022 ± 0.087 | 0.688 ± 0.084 | +0.028 ± 0.114 | 24 |

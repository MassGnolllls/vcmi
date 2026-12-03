# A/B test (2 configs, seeds 62, 63)

Paired against `spsupply`: mean difference over the games both played (95% CI). score = army share at the day limit, towns = share of the towns held; both 1 for a win and 0 for a loss.

| config | params | games | won | lost | score | diff vs base | towns | diff vs base | pairs |
|---|---|---|---|---|---|---|---|---|---|
| spsupply | `{"statPlaces": 1, "collectorRing": 2, "dwellingRounds": 1, "supplyRuns": 2, "supplyShare": 0.1, "supplyWeek": 1, "scouts": -2}` | 12 | 1 | 0 | 0.768 ± 0.099 | - | 0.708 ± 0.118 | - | 12 |
| spsea2 | `{"statPlaces": 1, "collectorRing": 2, "dwellingRounds": 1, "supplyRuns": 2, "supplyShare": 0.1, "supplyWeek": 1, "scouts": -2, "seaScouts": 2}` | 12 | 0 | 0 | 0.796 ± 0.068 | +0.028 ± 0.123 | 0.677 ± 0.102 | -0.031 ± 0.166 | 12 |

# A/B test (3 configs, seeds 62, 63)

Paired against `spsupply`: mean difference over the games both played (95% CI). score = army share at the day limit, towns = share of the towns held; both 1 for a win and 0 for a loss.

| config | params | games | won | lost | score | diff vs base | towns | diff vs base | pairs |
|---|---|---|---|---|---|---|---|---|---|
| spsupply | `{"statPlaces": 1, "collectorRing": 2, "dwellingRounds": 1, "supplyRuns": 2, "supplyShare": 0.1, "supplyWeek": 1, "scouts": -2}` | 12 | 5 | 0 | 0.750 ± 0.182 | - | 0.694 ± 0.200 | - | 12 |
| spsea | `{"statPlaces": 1, "collectorRing": 2, "dwellingRounds": 1, "supplyRuns": 2, "supplyShare": 0.1, "supplyWeek": 1, "scouts": -2, "seaScouts": 1}` | 12 | 4 | 0 | 0.786 ± 0.133 | +0.036 ± 0.174 | 0.792 ± 0.146 | +0.097 ± 0.203 | 12 |
| spsea2 | `{"statPlaces": 1, "collectorRing": 2, "dwellingRounds": 1, "supplyRuns": 2, "supplyShare": 0.1, "supplyWeek": 1, "scouts": -2, "seaScouts": 2}` | 12 | 2 | 1 | 0.615 ± 0.175 | -0.135 ± 0.251 | 0.583 ± 0.199 | -0.111 ± 0.294 | 12 |

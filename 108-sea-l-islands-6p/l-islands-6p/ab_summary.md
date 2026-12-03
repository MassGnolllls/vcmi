# A/B test (3 configs, seeds 62, 63)

Paired against `spsupply`: mean difference over the games both played (95% CI). score = army share at the day limit, towns = share of the towns held; both 1 for a win and 0 for a loss.

| config | params | games | won | lost | score | diff vs base | towns | diff vs base | pairs |
|---|---|---|---|---|---|---|---|---|---|
| spsupply | `{"statPlaces": 1, "collectorRing": 2, "dwellingRounds": 1, "supplyRuns": 2, "supplyShare": 0.1, "supplyWeek": 1, "scouts": -2}` | 12 | 0 | 0 | 0.782 ± 0.059 | - | 0.653 ± 0.085 | - | 12 |
| spsea | `{"statPlaces": 1, "collectorRing": 2, "dwellingRounds": 1, "supplyRuns": 2, "supplyShare": 0.1, "supplyWeek": 1, "scouts": -2, "seaScouts": 1}` | 12 | 2 | 0 | 0.789 ± 0.066 | +0.006 ± 0.099 | 0.667 ± 0.121 | +0.014 ± 0.124 | 12 |
| spsea2 | `{"statPlaces": 1, "collectorRing": 2, "dwellingRounds": 1, "supplyRuns": 2, "supplyShare": 0.1, "supplyWeek": 1, "scouts": -2, "seaScouts": 2}` | 12 | 1 | 0 | 0.769 ± 0.116 | -0.013 ± 0.134 | 0.694 ± 0.097 | +0.042 ± 0.107 | 12 |

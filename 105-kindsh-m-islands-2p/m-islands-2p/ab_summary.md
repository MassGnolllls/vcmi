# A/B test (5 configs, seeds 61)

Paired against `sp`: mean difference over the games both played (95% CI). score = army share at the day limit, towns = share of the towns held; both 1 for a win and 0 for a loss.

| config | params | games | won | lost | score | diff vs base | towns | diff vs base | pairs |
|---|---|---|---|---|---|---|---|---|---|
| sp | `{"statPlaces": 1}` | 12 | 9 | 2 | 0.765 ± 0.242 | - | 0.764 ± 0.243 | - | 12 |
| spfix | `{"statPlaces": 1, "areaAim": 1, "heroMerge": 1, "armyFit": 1, "collectorRing": 2, "dwellingRounds": 1, "supplyRuns": 1, "sites": 1, "buyWarMachines": 1, "seaAccess": 1, "scouts": -2}` | 11 | 7 | 4 | 0.636 ± 0.298 | -0.108 ± 0.478 | 0.636 ± 0.298 | -0.106 ± 0.479 | 11 |
| spsupply | `{"statPlaces": 1, "collectorRing": 2, "dwellingRounds": 1, "supplyRuns": 2, "supplyShare": 0.1, "supplyWeek": 1, "scouts": -2}` | 12 | 12 | 0 | 1.000 ± 0.000 | +0.235 ± 0.242 | 1.000 ± 0.000 | +0.236 ± 0.243 | 12 |
| spboth | `{"statPlaces": 1, "areaAim": 1, "heroMerge": 1, "armyFit": 1, "collectorRing": 2, "dwellingRounds": 1, "supplyRuns": 2, "sites": 1, "buyWarMachines": 1, "seaAccess": 1, "scouts": -2, "supplyShare": 0.1, "supplyWeek": 1}` | 11 | 9 | 1 | 0.885 ± 0.180 | +0.141 ± 0.350 | 0.886 ± 0.179 | +0.144 ± 0.351 | 11 |
| spshare | `{"statPlaces": 1, "heroShare": 1}` | 12 | 6 | 4 | 0.551 ± 0.272 | -0.214 ± 0.300 | 0.514 ± 0.288 | -0.250 ± 0.325 | 12 |

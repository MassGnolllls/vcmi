# A/B test (5 configs, seeds 61)

Paired against `sp`: mean difference over the games both played (95% CI). score = army share at the day limit, towns = share of the towns held; both 1 for a win and 0 for a loss.

| config | params | games | won | lost | score | diff vs base | towns | diff vs base | pairs |
|---|---|---|---|---|---|---|---|---|---|
| sp | `{"statPlaces": 1}` | 12 | 7 | 0 | 0.846 ± 0.171 | - | 0.819 ± 0.177 | - | 12 |
| spfix | `{"statPlaces": 1, "areaAim": 1, "heroMerge": 1, "armyFit": 1, "collectorRing": 2, "dwellingRounds": 1, "supplyRuns": 1, "sites": 1, "buyWarMachines": 1, "seaAccess": 1, "scouts": -2}` | 12 | 6 | 0 | 0.790 ± 0.140 | -0.056 ± 0.234 | 0.722 ± 0.181 | -0.097 ± 0.243 | 12 |
| spsupply | `{"statPlaces": 1, "collectorRing": 2, "dwellingRounds": 1, "supplyRuns": 2, "supplyShare": 0.1, "supplyWeek": 1, "scouts": -2}` | 12 | 7 | 1 | 0.848 ± 0.187 | +0.002 ± 0.216 | 0.833 ± 0.184 | +0.014 ± 0.211 | 12 |
| spboth | `{"statPlaces": 1, "areaAim": 1, "heroMerge": 1, "armyFit": 1, "collectorRing": 2, "dwellingRounds": 1, "supplyRuns": 2, "sites": 1, "buyWarMachines": 1, "seaAccess": 1, "scouts": -2, "supplyShare": 0.1, "supplyWeek": 1}` | 12 | 9 | 0 | 0.897 ± 0.122 | +0.051 ± 0.149 | 0.875 ± 0.146 | +0.056 ± 0.167 | 12 |
| spshare | `{"statPlaces": 1, "heroShare": 1}` | 12 | 4 | 1 | 0.708 ± 0.186 | -0.138 ± 0.210 | 0.639 ± 0.204 | -0.181 ± 0.191 | 12 |

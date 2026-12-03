# A/B test (5 configs, seeds 61)

Paired against `sp`: mean difference over the games both played (95% CI). score = army share at the day limit, towns = share of the towns held; both 1 for a win and 0 for a loss.

| config | params | games | won | lost | score | diff vs base | towns | diff vs base | pairs |
|---|---|---|---|---|---|---|---|---|---|
| sp | `{"statPlaces": 1}` | 12 | 2 | 0 | 0.805 ± 0.075 | - | 0.764 ± 0.094 | - | 12 |
| spfix | `{"statPlaces": 1, "areaAim": 1, "heroMerge": 1, "armyFit": 1, "collectorRing": 2, "dwellingRounds": 1, "supplyRuns": 1, "sites": 1, "buyWarMachines": 1, "seaAccess": 1, "scouts": -2}` | 12 | 0 | 0 | 0.739 ± 0.119 | -0.066 ± 0.113 | 0.667 ± 0.127 | -0.097 ± 0.117 | 12 |
| spsupply | `{"statPlaces": 1, "collectorRing": 2, "dwellingRounds": 1, "supplyRuns": 2, "supplyShare": 0.1, "supplyWeek": 1, "scouts": -2}` | 12 | 3 | 0 | 0.819 ± 0.081 | +0.014 ± 0.080 | 0.708 ± 0.115 | -0.056 ± 0.109 | 12 |
| spboth | `{"statPlaces": 1, "areaAim": 1, "heroMerge": 1, "armyFit": 1, "collectorRing": 2, "dwellingRounds": 1, "supplyRuns": 2, "sites": 1, "buyWarMachines": 1, "seaAccess": 1, "scouts": -2, "supplyShare": 0.1, "supplyWeek": 1}` | 11 | 1 | 0 | 0.764 ± 0.073 | -0.049 ± 0.129 | 0.652 ± 0.135 | -0.121 ± 0.171 | 11 |
| spshare | `{"statPlaces": 1, "heroShare": 1}` | 12 | 1 | 0 | 0.752 ± 0.076 | -0.052 ± 0.074 | 0.611 ± 0.093 | -0.153 ± 0.136 | 12 |

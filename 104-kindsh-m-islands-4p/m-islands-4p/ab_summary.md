# A/B test (5 configs, seeds 61)

Paired against `sp`: mean difference over the games both played (95% CI). score = army share at the day limit, towns = share of the towns held; both 1 for a win and 0 for a loss.

| config | params | games | won | lost | score | diff vs base | towns | diff vs base | pairs |
|---|---|---|---|---|---|---|---|---|---|
| sp | `{"statPlaces": 1}` | 12 | 2 | 0 | 0.748 ± 0.120 | - | 0.653 ± 0.158 | - | 12 |
| spfix | `{"statPlaces": 1, "areaAim": 1, "heroMerge": 1, "armyFit": 1, "collectorRing": 2, "dwellingRounds": 1, "supplyRuns": 1, "sites": 1, "buyWarMachines": 1, "seaAccess": 1, "scouts": -2}` | 11 | 4 | 0 | 0.738 ± 0.161 | +0.008 ± 0.220 | 0.697 ± 0.181 | +0.061 ± 0.254 | 11 |
| spsupply | `{"statPlaces": 1, "collectorRing": 2, "dwellingRounds": 1, "supplyRuns": 2, "supplyShare": 0.1, "supplyWeek": 1, "scouts": -2}` | 12 | 2 | 0 | 0.775 ± 0.158 | +0.027 ± 0.129 | 0.747 ± 0.168 | +0.094 ± 0.165 | 12 |
| spboth | `{"statPlaces": 1, "areaAim": 1, "heroMerge": 1, "armyFit": 1, "collectorRing": 2, "dwellingRounds": 1, "supplyRuns": 2, "sites": 1, "buyWarMachines": 1, "seaAccess": 1, "scouts": -2, "supplyShare": 0.1, "supplyWeek": 1}` | 11 | 4 | 0 | 0.848 ± 0.111 | +0.118 ± 0.175 | 0.818 ± 0.135 | +0.182 ± 0.227 | 11 |
| spshare | `{"statPlaces": 1, "heroShare": 1}` | 12 | 1 | 2 | 0.583 ± 0.187 | -0.166 ± 0.206 | 0.514 ± 0.186 | -0.139 ± 0.251 | 12 |

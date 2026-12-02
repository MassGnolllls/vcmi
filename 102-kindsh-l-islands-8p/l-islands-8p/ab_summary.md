# A/B test (5 configs, seeds 61)

Paired against `sp`: mean difference over the games both played (95% CI). score = army share at the day limit, towns = share of the towns held; both 1 for a win and 0 for a loss.

| config | params | games | won | lost | score | diff vs base | towns | diff vs base | pairs |
|---|---|---|---|---|---|---|---|---|---|
| sp | `{"statPlaces": 1}` | 12 | 1 | 0 | 0.764 ± 0.085 | - | 0.656 ± 0.109 | - | 12 |
| spfix | `{"statPlaces": 1, "areaAim": 1, "heroMerge": 1, "armyFit": 1, "collectorRing": 2, "dwellingRounds": 1, "supplyRuns": 1, "sites": 1, "buyWarMachines": 1, "seaAccess": 1, "scouts": -2}` | 12 | 0 | 0 | 0.755 ± 0.066 | -0.009 ± 0.087 | 0.677 ± 0.098 | +0.021 ± 0.108 | 12 |
| spsupply | `{"statPlaces": 1, "collectorRing": 2, "dwellingRounds": 1, "supplyRuns": 2, "supplyShare": 0.1, "supplyWeek": 1, "scouts": -2}` | 12 | 1 | 0 | 0.809 ± 0.088 | +0.045 ± 0.063 | 0.719 ± 0.125 | +0.062 ± 0.083 | 12 |
| spboth | `{"statPlaces": 1, "areaAim": 1, "heroMerge": 1, "armyFit": 1, "collectorRing": 2, "dwellingRounds": 1, "supplyRuns": 2, "sites": 1, "buyWarMachines": 1, "seaAccess": 1, "scouts": -2, "supplyShare": 0.1, "supplyWeek": 1}` | 12 | 0 | 0 | 0.734 ± 0.086 | -0.030 ± 0.098 | 0.604 ± 0.090 | -0.052 ± 0.149 | 12 |
| spshare | `{"statPlaces": 1, "heroShare": 1}` | 12 | 0 | 0 | 0.732 ± 0.088 | -0.033 ± 0.100 | 0.635 ± 0.088 | -0.021 ± 0.104 | 12 |

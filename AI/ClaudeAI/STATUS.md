# Claude AI – Stand je Vorschlag

Stand: 24.12.2026. Grundlage ist die Evaluierung vom 23.12.2026 (Projekt-Unterlage
`claude/evaluierung-fairai-stronghold-2026-12-23.md`). Die Kürzel (K1, A4, T3 …) stammen von dort.

**Regel:** Neues ist schaltbar und steht im Spielprofil (`config/ai/claudeai/profile.json`) erst, wenn ein
Test es trägt und der Nutzer zustimmt. Ausnahmen wie in der Übergabe vom 21.12.: behobene Fehler.

Legende: **fertig** = eingebaut und geprüft · **gebaut** = eingebaut, Schalter aus, Messung fehlt oder trägt
noch nicht · **teilweise** · **offen**.

## Messungen (24.12.2026, Cloud-Umgebung)

Kämpfe gegen Wachen mit HotA, Schwierigkeit 4, Startwert 9000; gepaart, Kampf für Kampf
(`arena/bench_compare.py`). Verlust = Anteil des Armeewerts, der stirbt; verlorener Kampf = 1,0; ± = 95 %.

| Was | Kämpfe | Ergebnis | Folge |
|---|---|---|---|
| Claude AI ohne die zwei Korrekturen gegen FairAI V170 | 558 | 558 identisch | Basis stimmt |
| Claude AI im Standard gegen FairAI V170 | 558 | −0,0006 ± 0,0010 (9 anders) | Korrekturen bleiben an |
| Umbau `SimSwitches` gegen davor | 558 | 558 identisch | – |
| `screens` nach Prognose, Stronghold-Armeen | 557 | −0,0090 ± 0,0049 (0,1626 → 0,1537) | **trägt**; ins Profil nur mit dem Wort des Nutzers |
| `screens` nach Prognose, Armeen aller Städte | 558 | −0,0064 ± 0,0057 (0,1647 → 0,1583) | wie oben |
| immer 1 / 2 / 3 Einzelkreaturen, Stronghold | 558 | −0,0049 / −0,0087 / −0,0095 | zwei genügen |
| `screens` nach der einfachen Prognose (zwei Pläne) | 557 / 558 | −0,0073 ± 0,0056 / −0,0039 ± 0,0052 | `screens` vergleicht deshalb mit der genauen Prognose (vier Pläne, Wache nach Modell) |
| ein einzelner Ogre Mage als Zauberer | 231 | +0,0019 ± 0,0117 | keine Regel gebaut |
| `deepSearch 1`, `deepMargin` 0 / 10 / 30 / 60 / 100 | je 558 | −0,0033 / −0,0030 / −0,0052 / −0,0046 / −0,0010 | – |
| `deepSearch 1`, `deepMargin 30`, frische Kämpfe | 558 | −0,0005 ± 0,0043; beide Sätze −0,0029 ± 0,0032 | **trägt nicht**, bleibt aus |
| `simAfterHit` + `simMultiHex`, allgemein | 558 | −0,0011 ± 0,0060 | bleibt aus |
| `simAfterHit` + `simMultiHex`, Stronghold-Armeen | 1.116 | +0,0006 ± 0,0022 | bleibt aus |
| Unit-Lab, 14 Stronghold-Kreaturen | 84 Duelle | alle innerhalb 15 %; Thunderbird real/vorhergesagt 1,02 ohne, 0,92 mit `simAfterHit` | – |

Befunde am Rand:
- Stronghold-Armeen (1.116 Kämpfe, Verlust 0,153): gegen Schützen 0,259, Läufer 0,135, Flieger 0,124. Vom verlorenen
  Wert entfallen 29 % auf Wolf Riders/Raiders, 19 % auf Rocs/Thunderbirds, 17 % auf Goblins/Hobgoblins.
- Prognose vor dem Kampf (vier Pläne, Wache nach Modell): 0,197 gegen 0,153 wirklich, mittlerer Betrag des Fehlers 0,068.
  Aus drei Aufstellungen wählt sie in 255 von 557 Kämpfen die wirklich beste.
- Ganze Partie zweimal mit gleichem Startwert bis Tag 42: identisch.
- Profil aus der Datei und aus der eingebauten Kopie: identisches Spiel.

Ganze Partien (Stronghold gegen Stronghold, Karten `SH_S_1..3`, beide Sitze, 112 Tage, zufälliger Stronghold-Starthelden
je Sitz; Gegner FairAI V170 mit dem GPT-Profil):

| Was | Partien | Ergebnis | Folge |
|---|---|---|---|
| Claude AI im Standard, Sichtung (Startwerte 201–206) | 36 | 5 Siege, 7 Niederlagen, 24 offen | weder bestätigt noch widerlegt |
| mit `screens` + `heroBuildings` + `heroSpecialty`, Sichtung | 36 | 10 Siege, 4 Niederlagen, 22 offen; gepaart +0,11 ± 0,14 | Kandidat |
| dieselben drei Schalter, sequenzieller Test (50 % gegen 65 %, Startwerte ab 207) | 120 | 27 Siege, 21 Niederlagen, 72 offen (56 %, 95 %: 42–69 %); Kennzahl −0,41 bei ±2,94 | **nicht entschieden**; nach 20 Startwerten angehalten, fortsetzbar ab Startwert 227 |

Die ganzen Partien liefen mit dem Stand davor: `screens` verglich dort noch nach der einfachen Prognose.

Kein Absturz und kein Stillstand in allen 192 ganzen Partien.



## Stufe 0 – Sichern und aufräumen

| Punkt | Stand | Was getan wurde |
|---|---|---|
| V170 in einen Branch committen | fertig (lokal) | Branch `claudeai`: Fork-Stand `0923c21`, darauf V170 als ein Commit, darauf Claude AI. Nicht gepusht. |
| Eigenes Plugin statt Textersetzung beim Bauen | fertig | `AI/ClaudeAI`, eigener Namensraum `CAI`, eigener Name in Einstellungen und Launcher. FairAI bleibt unverändert daneben. |
| Unbekannte Parameternamen melden (5.1 Nr. 7) | fertig | Fehlerzeile im Log je unbekanntem Namen und je Wert, der keine Zahl ist. |
| Spielprofil als lesbare Datei | fertig | `config/ai/claudeai/profile.json` in vier Gruppen mit Herkunft; `CAI_PARAMS` und die Arena überschreiben es; `"useProfile": 0` schaltet es ab. Eine Kopie ist in die Bibliothek eingebaut. |
| `Params.h` berichtigen (5.1 Nr. 8) | teilweise | Bitwerte 4–2048 von `counterOrder` zu `shotCare` verschoben, Packung von `itinerary` erklärt, undokumentierte Stufen von `counterOrder`, `breathCare`, `gateSearch` als solche markiert. Die 48 Labor-Parameter sind nicht einzeln nachdokumentiert. |
| Stadtkämpfe ohne Mauern (5.1 Nr. 5) | fertig | `fieldTowns` (an): Belagerung nur, wo Mauern stehen. |
| Bloodlust auf Schützen (5.1 Nr. 3) | fertig | `casterTargets` (an): Bloodlust nur auf Nahkämpfer, Precision nur auf Schützen. Die Wirkung im Simulator fehlt weiter. |
| Simulator-Schalter je Prozess (5.1 Nr. 4) | fertig | `SimSwitches` gehört jetzt zum Spieler und reist mit Schadenstabelle und Zustand; die drei Prozess-Schalter sind entfernt. |
| Wiederholbarkeit (5.1 Nr. 12) | teilweise | Zufallssegen (Master Genies) mit eigenem, wiederholbarem Generator. `battleSettle` (Wartezeit nach Uhr) unverändert. Probe: siehe Messungen. |
| Aufstellungsmodell 30/18 Merkmale (5.1 Nr. 6) | offen | Nicht angefasst. `screens` wählt stattdessen nach Simulation, für jede Armee. |
| `wolfTactics` voll (5.1 Nr. 9) | offen | Unverändert übernommen; soll mit K4/K5 entfallen. |
| `artifactMeet` ohne Wirkung (5.1 Nr. 14) | fertig | Aus dem Profil genommen. Kopfkommentar von `FairBattleAI.h` berichtigt. |

## Kampf-KI

| Vorschlag | Stand | Was getan wurde |
|---|---|---|
| K1 Simulator-Treue | teilweise | Unit-Lab läuft für Claude AI (`unit_lab.py --ai ClaudeAI`); Kennzahlen für die 14 Stronghold-Kreaturen gemessen. `simAfterHit`/`simMultiHex` gemessen, kein Gewinn → bleiben aus. Bloodlust im Simulator fehlt. Keine Prüfung bei jedem Build. |
| K2 Würfeln statt Mittelwert | gebaut | `rollDamage` (aus): gewürfelter Schaden im Simulator, gleiche Würfel für alle verglichenen Züge. Bisher nur innerhalb von `deepSearch` genutzt; nicht einzeln gemessen. Moral, Glück, Blitz werden nicht gewürfelt. |
| K3 Rundenplan je Stack | offen | |
| K4 Wachen-Löser | gebaut | `deepSearch` (aus), `DeepSearch.h`: Suche über die nächsten eigenen Entscheidungen, die Wache nach `GuardModel`, Pläne nur als Abschluss. `deepBeam`, `deepTop`, `deepBudget`, `deepMargin`. Die Messung trägt nicht (siehe oben). Der Plan wird nicht über Züge behalten, Übersteuerungen sind nicht entfernt. |
| K5 Aufstellungs-Optimierer | teilweise | `screens` (aus): 1er-Stacks aus der billigsten Truppe für jede Armee, Anzahl nach der genauen Prognose dieses Kampfes (vier Pläne, Wache nach Modell). Welcher Stack geteilt wird, die Reihenfolge der Plätze und die Tactics-Phase werden nicht gewählt. |
| K6 Zauber in der Suche | offen | |
| K7 Belagerungsmodul, Cyclops auf Mauern | offen | Die Engine erlaubt den Wandschuss für jede Einheit mit `CATAPULT`. Es fehlt ein Prüfstand: `--arena-genbattle` kennt keine Städte. Ohne Prüfstand keine Regel. |
| K8 Gelernte Stellungsbewertung | offen | |
| K9 Rechenzeit nach Bedeutung | offen | `deepBudget` ist eine feste Zahl von Durchläufen. |
| K10 Regeln als Vorschläge | offen | |
| K11 Kleine Kämpfe exakt | offen | |
| K12 Rückzug als Zug | offen | |
| K13 Mehrere Gegnermodelle | offen | |
| U1–U6 Umbau | offen | Wie empfohlen zurückgestellt. |

## Stronghold (Abschnitt 6.3)

| Punkt | Stand | Was getan wurde |
|---|---|---|
| 1 Simulator für Stronghold | teilweise | Siehe K1. |
| 2 Ogre Magi | teilweise | Ziel berichtigt (`casterTargets`). Einzelne Ogre Magi als Zauberer: offen (gehört zu K5). |
| 3 Belagerungen selbst spielen | offen | Siehe K7. |
| 4 Hall of Valhalla | gebaut | `heroBuildings` (aus): Stadtgebäude, die einem besuchenden Helden etwas geben, zählen nach dem, was sie geben, statt pauschal 100. |
| 5 Spezialitäten bei der Heldenwahl | gebaut | `heroSpecialty` (aus), `specialtyCombat`, `specialtyCreature`: Wert aus den Boni der Spezialität (Kreatur, Schaden, Bewegung) in Tavern und Führungswahl. |
| 6 Bauplaner | offen | Siehe A4. |
| 7 Mage Guild 3 | offen | |
| 8 Freelancer's Guild | offen | |
| 9 Fraktionswissen als Daten | teilweise | Abschnitt `"factions"` im Profil: Werte, die nur für die eigene Stadt gelten. Noch leer; die Abfragen auf `core:stronghold` im Code bestehen weiter. |

## Abenteuer-KI

| Vorschlag | Stand |
|---|---|
| A1 Drei Schichten | offen |
| A2 Aufträge gemeinsam verteilen | offen |
| A3 Mehrtagesrouten | offen |
| A4 Bauplaner | offen |
| A5 Makro-Simulation | offen |
| A6 Truppen-Logistik | offen |
| A7 Bedrohungsmodell | offen |
| A8 Gegner finden | offen |
| A9 Partien beenden | offen |
| A10 Aufräumen und automatisch einstellen | offen |
| A11 Regeln als lesbarer Plan | offen |
| A12 Siegprognose, Schattenmodus | offen |
| A13 Fraktionsprofile | teilweise (siehe oben) |
| A14 Wegsuche mit Übergaben | offen |
| A15 Kalkuliertes Risiko | offen |

## Testverfahren

| Vorschlag | Stand | Was getan wurde |
|---|---|---|
| T1 Reproduzierbarkeit | teilweise | Probe bestanden (siehe Messungen). Kein eigener Arena-Modus, `battleSettle` unverändert. |
| T2 Testpyramide | teilweise | Wachen-Prüfstand wieder in Betrieb: 1.116 allgemeine Kämpfe, 1.116 mit Stronghold-Armeen (`guard_bench.py gen --faction`), 3 × 558 mit 0/1/2 Einzelkreaturen, 300 echte Kämpfe. Unit-Lab für Stronghold. Keine Mini-Szenarien für die Karte, keine Belagerungen. |
| T3 Sequenzieller Test | fertig | `arena/sprt.py` (einzeln und gepaart, Abbruchregel nach Wald). Erster Test gelaufen (120 Partien), noch nicht entschieden. |
| T4 Liga mit Wertungszahl | offen | |
| T5 Offene Partien entscheiden | teilweise | `sprt.py --adjudicate STÄDTE,ARMEE` als feste Regel. Kein Prognosemodell. |
| T6 Aus Spielständen starten | offen | |
| T7 Breite | teilweise | Stronghold-Spiegelkarten `SH_*` mit zufälligem Starthelden je Sitz (`tools/make_faction_maps.py`); andere Fraktionen als Gegner fehlen. |
| T8 Ersatzmessgrößen prüfen | offen | |
| T9 Wächter für Umbauten | fertig (für Kämpfe) | Claude AI mit abgeschalteten Korrekturen spielt 558 von 558 Kämpfen wie FairAI V170. |
| T10 Der Nutzer als Maßstab | offen | Braucht Par-Werte des Nutzers. |
| T11 Rechenort | – | Alles in der Cloud-Umgebung; Zweitrechner bleibt pausiert. |
| T12 Fairness-Prüfung | fertig | `check_fairness.py` prüft `AI/FairAI`, `AI/ClaudeAI`, `AI/BattleAI`. Die Liste der Zeigerzugriffe fehlt. |
| T13 Sichten mit Versuchsplan | offen | Werkzeug vorhanden (`--duel-plan`), nicht gelaufen. |
| T14 Vermeidbarer Verlust | teilweise | `tools/cmp.py`, `tools/baits.py`: gleiche Kämpfe, mehrere Spielweisen, Kampf für Kampf. |
| T15 Ablation des Profils | offen | |

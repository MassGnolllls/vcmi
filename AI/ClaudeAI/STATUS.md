# Claude AI – Stand je Vorschlag

Stand: 30.12.2026. Grundlage ist die Evaluierung vom 23.12.2026 (Projekt-Unterlage
`claude/evaluierung-fairai-stronghold-2026-12-23.md`). Die Kürzel (K1, A4, T3 …) stammen von dort.

**Regel:** Neues ist schaltbar und steht im Spielprofil (`config/ai/claudeai/profile.json`) erst, wenn ein
Test es trägt. Seit dem Wort des Nutzers vom 25.12.2026 10:47 („komplette freiheit") entscheiden die Zahlen auch über
seine eigenen Regeln; geändert wird nach vorab festgelegten Tests, berichtet wird jede Änderung.

**Im Profil seit 24.12.2026** (Wort des Nutzers von 19:36: `smallMap` heraus, sonst „was bessere Ergebnisse erzielt"):
`smallMap 0`, `siegeShots 1`, `siegeSingles 2`, `siegeSearch 3`, `screens 1`, `townWorth 1` – die Einstellungen von Test 4
(40 : 20 gegen FairAI V170). Geprüft: Das Profil spielt 49 Tage auf beiden Sitzen genau wie diese Einstellungen als
Parameter. `siegeSingles` steht bewusst gegen die Regel „1er-Stacks nur bei unvermeidbaren Verlusten".

**Für Stronghold seit 24.12.2026 22:40** (Abschnitt `factions` → `core:stronghold` des Profils): `firstShooter 0`,
`riskCheck 0`, `courierCare 0` – das Ergebnis von Test 5 (25 : 9 für die Seite ohne die drei Regeln, siehe unten). Alle
drei sind Regeln des Nutzers (3.12., 4.12., 5.12.2026); für die anderen Städte gelten sie unverändert, gemessen ist nur
Stronghold. Geprüft: Das Profil spielt wie diese drei Einstellungen als Parameter (die Partie mit Claude AI auf Blau nimmt
bei gleichem Startwert zwei Verläufe – beide Stände nehmen dieselben zwei; Ursache siehe „Wiederholbarkeit").

**Seit 25.12.2026 01:28** (Gruppe 4 des Profils): `garrisonOnce 1`, `finish 1`, `rally 1` – nach Test 8 (66 : 19 bei 59
offenen statt 40 : 20 bei 84 offenen, gepaart +0,094 ± 0,036; siehe „Warum Partien offen bleiben") – und `moveWait 1` mit
`battleSettle 0` (behobener Fehler T1; 102 ganze und 18 kürzere Partien ohne Stillstand). Geprüft: Das Profil spielt 84 Tage
auf beiden Sitzen genau wie diese Einstellungen als Parameter.

**Seit 26.12.2026 18:45** (Gruppe 5 des Profils): das Paket „K10" – 66 Einträge aus der Nacht und dem Tag, zusammen
geprüft in Test 24 (vor der ersten Partie festgelegt, gegen FairAI V170): S 34 gewonnen, 0 verloren, 2 offen (0,972),
gepaart gegen das Profil davor +0,153 ± 0,109; M 24 : 6 : 6 (0,750) gegen 0,583 für das beste Paket bis dahin, +0,167 ± 0,126.
Geändert sind dabei auch vier ältere Einträge: `skillOrder 2`, `tradeRule 3`, `siegeSearch 7`, `leadClass 3`. Geprüft: Das
eingebaute Profil spielt zwei Partien des Tests Zug für Zug genauso wie das Paket als Parameter. Nicht gespielt ist der
angekündigte Vergleich mit dem Paket vom Mittag (H10) auf denselben M-Startwerten: Beim Durchsehen der Testpartien fanden
sich Fehler, deren Behebung Vorrang hatte (Abschnitt „Nach Test 24").

**Seit 26.12.2026 23:17** (Gruppe 6 des Profils): das Paket „K26" – 16 Einträge vom Abend (Abschnitt „Abend des 26.12."). Es
steht im Profil, **bevor** sein Test auf neuen Partien fertig ist, weil der Nutzer die neueste Fassung für sein VCMI haben
wollte (22:40). Dafür spricht: gegen Nullkiller2 + BattleAI auf S 47 gewonnen, 0 verloren, 1 offen (vorher 34 : 4 : 10), auf zwei
M-Startwerten, an denen entwickelt wurde, 11 : 1 : 0 gegen FairAI V170. Test 25 (vor der ersten Partie festgelegt) entscheidet;
fällt er durch, kommt Gruppe 6 wieder heraus.

**Seit 27.12.2026 09:45** (Gruppe 7 des Profils): das Paket „K40" – die Lehren aus der Partie des Nutzers vom 27.12.
(Sieg an Tag 18 auf einer S-Zufallskarte gegen K26). Gegen genau diese Fassung gewann sein Vorgänger K33 31 von 46 Partien auf
Zufallskarten, wie der Nutzer sie spielt; siehe Abschnitt „27.12.2026 – Lehren aus der Partie des Nutzers".

**Seit 27.12.2026 12:45** (ebenfalls Gruppe 7): das Paket „K42" – Bauplan mit den wahren Funden, Truppen zuerst auf kleinen Karten,
Verkauf brachliegender Rohstoffe, Belagerungen ab 1,15. Bestätigt gegen K40 auf unberührten Karten mit 31 : 17 (48 Partien); siehe Abschnitt
„27.12.2026 mittags – Wirtschaft und Tempo auf kleinen Karten".

**Seit 29.12.2026 00:45** (ebenfalls Gruppe 7): das Paket „K50" – Mut statt Vorsicht: Angriff ab Gleichstand, fremde Heere niedriger eingeschätzt,
früher zur Heimat des Gegners, seltener an eine Stadt gebunden, und der Fehler „aus dem Tor und gleich zurück" behoben. Gegen K42 auf unberührten
Karten 26 : 20 (46 Partien, Kriterium knapp erfüllt); siehe Abschnitt „28.12.2026 – Den Haupthelden schützen".

**Seit 29.12.2026 06:50** (Gruppen 8 und 9 des Profils): das Paket „K51" – Vorsprung nutzen und M absichern. Burgen mit schwacher Besatzung werden
gestürmt statt belagert, knappe Angriffe auf eine Castle unterlassen, der Weg zur Startstadt des Gegners führt durch Wachen, Gates und Monolithen, die Wegfehler von
Kurieren und Spähern sind behoben, und der Hauptheld flieht nicht mehr aus Belagerungen, die er gewinnen kann; auf M (Abschnitt `sizes`) greift der Hauptheld bis zu sieben Tage entfernte Städte an und übernachtet unterwegs nicht in
Reichweite eines stärkeren Gegners. Auf S gegen Nullkiller2 + BattleAI 44 : 4 und auf frischen Karten 47 : 1, gegen Nullkiller2 + MMAI 47 : 1, gegen
FairAI V170 22 : 1 : 1; auf M gegen FairAI V170 21 : 1 : 2, gegen Nullkiller2 + BattleAI 23 : 1 und + MMAI 24 : 0. Alle vorab festgelegten Ziele sind erreicht. Siehe Abschnitt „29.12.2026 – Vorsprung nutzen und M absichern".

**Seit 29.12.2026 22:36 UTC** (Gruppe 9 des Profils, dazu Einträge in den Abschnitten für M und L): das Paket „K52" – L angehen, und was dabei an S und M auffiel. Alle Testkarten davor
hatten keine Straßen; die Lobby legt welche an, und an ihnen stehen die Wachen vor den Städten. Der Hauptheld sucht die Startstadt des Gegners dort, wo Lobby-Karten sie hinlegen, geht
in eroberte Städte hinein und lässt jemanden da, zieht auf S an Tag 1 mit allen Truppen los, kennt den wahren Preis von Wachen, Drachen und Belagerungen und lässt sich vor der eigenen Stadt nicht mehr
von Spähern weglocken; der Bauplan kennt die 500 Gold jeder Village Hall. Auf L decken Späher das Land auf, und bei Türen zählen beide Wachen. Drei neue Regeln, die das Abholen der Truppen aufschieben (`uniteBudget`, `readyCalled`, `awaitWorth`), schaden auf M und gelten nur auf L. Auf 27 frischen S-Karten gewann sie 51 : 1 gegen Nullkiller2 + BattleAI, 50 : 2 gegen Nullkiller2 + MMAI, 24 : 2 gegen FairAI V170, 28 : 24 gegen K51 und 44 : 8 gegen Nullkiller2 mit 50 % mehr Einkommen und Wachstum, alle Ziele erreicht. Auf 43 frischen M-Karten 39 : 0 gegen Nullkiller2 + BattleAI (vier Partien nach 140 Tagen offen), 16 : 1 (fünf offen) gegen Nullkiller2 + MMAI, 14 : 6 (eine offen) gegen FairAI V170 und 10 : 8 (vier offen) gegen K51: Nur das Ziel gegen K51 ist erreicht, gegen BattleAI fehlt ein Sieg, gegen MMAI fehlen vier, gegen FairAI steht die Quote bei 0,69 statt 0,85. Ursachen: Abschnitt „M und L: woran verlorene und zähe Partien hängen". Auf L sind 28 der 47 geplanten Partien gespielt (die Rechenzeit ging ab dem 30.12. an S): 15 : 0 (vier nach 140 Tagen offen) gegen Nullkiller2 + BattleAI, 7 : 0 gegen Nullkiller2 + MMAI, 2 : 0 gegen FairAI V170, Sieg im Median um Tag 78. Siehe Abschnitt „29.12.2026 vormittags – Straßen und späte Ausbreitung" und die folgenden.

**Seit 30.12.2026 12:08 UTC** (Gruppe 9b des Profils, gilt auf S; M und L behalten die Kartenwerte von K52): das Paket „K53" – was die verlorene Partie vom 30.12.2026 gegen einen Menschen zeigte. Im Kampf erkennt die KI einen Gegner, der stehen
bleibt und schießt, und geht auf seine Schützen los (`fieldSearch 12`); hinter Fort und Citadel verteidigt die eigene Suche (`siegeDefence 2`). Auf der Karte kehrt der Hauptheld auf einem Tagesausflug nicht mehr nach einem Feld um (`dayTrip 2`),
gegen einen Menschen rechnet die KI dem Gegner vor dem ersten Tag einer Woche dessen neuen Wuchs zu, auch wenn er außer Sicht ist (`vanished 2`, `foeWeek 0.8`, `foeJoin 2`, `foeWeekBlind 1`; mit `foeHumans 1` nicht gegen Computergegner),
was der Gegner in einer Schlacht verlor, wird von seinem angenommenen Heer abgezogen (`foeBeaten 2`), und der Hauptheld lässt sich kurz vor einem Ziel im Wert einer Stadt nicht mehr nach Hause rufen (`uniteStay 1`). Dazu zwei Fehlerbehebungen
(`artOnly 1`, `rallyFree 2`). Kampf und Stadtverteidigung gelten auf allen Größen. Ganze Partien auf S: gegen Nullkiller2 + BattleAI 26 : 1, + MMAI 27 : 0, FairAI 25 : 2; gegen K51 und gegen einen Rampart-Gegner mit 30 % mehr Einkommen so stark wie K52 (+0,009 ± 0,014 und +0,028 ± 0,043 Siegquote). Siehe Abschnitt „Partie gegen einen Menschen, 30.12.2026" und die folgenden.

**Seit 30.12.2026 20:59 UTC** (Abschnitte `-71` und `72` des Profils): das Paket „K54" – weniger Truppen an Wachen, mehr Truppen am ersten Tag. Auf S nimmt der Hauptheld keine Wache mehr an, mit der seine Verluste an Wachen in dieser Woche über 20 % des Heeres
stiegen (`guardWeek 0.2`), kauft an Tag 1 mehr Truppen (`planLeave 40`) und wählt sie nach ihrem Kampfwert statt nach der Wertetabelle (`worthPlan 1`); der Bauplan schaut ab Tag 6 28 Tage voraus (`smallLong`), nach Tag 21 im Krieg weiter als zehn (`warFade 14`). Dazu elf
kleinere Regeln aus der großen Abstimmung (2.048 Partien Variante gegen Variante). Auf M sammelt das Heer schneller beim Haupthelden, und das Gold geht zuerst in das Capitol (zwölf Werte im Abschnitt `72`); L bleibt wie in K52. Die Kampfsuche findet dieselben Züge mit 40 % weniger Rechenzeit je
Partie. Direkt gegen K53 auf 106 frischen S-Karten 0,628 ± 0,024 der Punkte, gegen einen Gegner, der steht und schießt, 0,64 statt 0,58. Ganze Partien auf S: Nullkiller2 + BattleAI 51 : 1 (zwei offen), + MMAI 25 : 1 (eine offen), FairAI 26 : 0 (eine offen), K51 und K52 zusammen 60 : 44
(vier offen); auf M gegen FairAI 35 : 3 (fünf offen; K52 auf denselben Karten 33 : 5), BattleAI 39 : 2, MMAI 19 : 2, in der Probe des fertigen Pakets FairAI 17 : 4 (1 offen), BattleAI 21 : 1, MMAI 10 : 0 (1 offen). Siehe Abschnitt „Nach K53: Kampfwert, Wachen, Belagerungen, M" und „Schlussprüfung K54".

**Seit 31.12.2026 01:15 UTC** (Gruppe Kampf und Abschnitt `-71` des Profils): das Paket „K55" – besserer Kampf, noch weniger Truppen an Wachen. Die Kampfsuche rechnet gegen einen Gegner, der in jedem zweiten Durchlauf einfach angreift, und gegen seine gemischten Regeln
(`duelMix 30`, `duelThinkPct 70`, `duelPlain 1`), wertet Übermacht im Quadrat (`duelPower 2`), schaut in der einfachen Suche weiter voraus (`battleNextPct 35`) und bewertet, was übrig ist, mit gelernten Gewichten (`evalSlope` bis `evalLate`): direkt gegen K54 in frischen Heldenschlachten so gut wie mit 4 % mehr Truppen,
auf S wie auf M, gegen BattleAI und MMAI rund 3 % besser als K54. Auf S dazu höchstens 10 % statt 20 % des Heeres je Woche an Wachen (`guardWeek 0.1`), 28 Tage Vorausschau schon ab Tag 3 (`smallLongFrom 3`), und vor einem Angriff wird auch gegen einen Gegner gerechnet, der stehen bleibt und schießt (`duelStand 1`).
Direkt gegen K54 auf 107 frischen S-Karten 0,541 ± 0,023 der Punkte. Schlussprüfung auf frischen Karten in ganzen Partien, S: Nullkiller2 mit BattleAI 54 von 54, mit MMAI 27 von 27, FairAI 25 von 27, K54 27:23, K52 32:18 (Siege zu Niederlagen); M: FairAI 10 von 11, BattleAI 11 von 11, MMAI 4 von 6. M und L bekommen nur die Kampfwerte. Siehe Abschnitt „Die Kampfsuche abgestimmt", „K55 auf S" und „Schlussprüfung K55".

**Seit 31.12.2026 04:18 UTC** (Abschnitt `-71` des Profils, also nur S; M und L spielen wie K55): das Paket „K56" – mehr Truppen in der zweiten Woche. Der Bauplan schaut schon ab Tag 1 weit voraus, jetzt 21 statt 28 Tage und ohne Endgewicht (`smallLong 21`, `smallLongFrom 1`, `smallLongEnd 0`), und zählt für die Cyclops Cave
anderthalb Wochen ihres Wuchses mehr (`planHigh 1.5`). Die Wochengrenze für Wachen gilt nicht auf dem Weg zu einer Stadt, die fällt (`guardWeekFree 1`), und hat der Hauptheld sonst nichts zu tun, darf die Woche 10 % mehr kosten (`guardWeekIdle 0.1`). Billige Wachen in der Nähe kommen vor jedem weiten Marsch (`nearFights 0.5`),
und leere Plätze füllen einzelne Kreaturen (`fillSlots 1`, Regel des Nutzers vom 27.11.2026). Direkt gegen K55 auf 81 frischen S-Karten 0,560 ± 0,030 der Punkte. Schlussprüfung in ganzen Partien auf frischen Karten (Siege zu Niederlagen): Nullkiller2 mit BattleAI 53:1, mit MMAI 27:0, FairAI 27:0, K55 26:28, K54 31:23, gegen einen Gegner,
der steht und schießt und 30 % mehr bekommt, 46:8 (K55 auf denselben Starts 43:11). Siehe Abschnitt „K56 auf S" und „Schlussprüfung K56".

**Seit 31.12.2026 13:46 UTC**: das Paket „K57" – der Gral, wahre Werte, weniger Ballast. Neu sucht die KI auf S und M den Gral: Obelisken, das Bild der Puzzle-Karte neben dem Land, das sie selbst erkundet hat, Graben und Bau (`grailWorth`, `grailSense`). Auf S stehen
Kuriere vor dem Wochenwechsel in der Stadt (`courierAhead 3`), Wachen auf der Straße zählen nur, was sie wirklich versperren (`trueBar`), und ein Späher sieht nach, wo der Weg zum Gral im Nebel verschwindet (`grailLook`). Auf M bleibt der Hauptheld in der letzten Stadt (`holdGate`), sammelt mehr Erfahrung (`expValueMain 5`) und nimmt nahe Kämpfe zuerst (`nearFights 1`, `regionValue 0`, `fillSlots 1`). L spielt wie K56.
176 Einstellungen und rund 7.700 Zeilen, die nichts brachten, sind entfernt. Direkt gegen K56 auf frischen Karten: S 0,551 ± 0,021 der Punkte, M 0,553 ± 0,031. Schlussprüfung auf S in ganzen Partien (Siege zu Niederlagen): Nullkiller2 mit BattleAI 51:1, mit MMAI 25:1, FairAI 25:1, K56 34:20, K55 31:23, gegen einen Gegner, der steht und schießt und 30 % mehr bekommt, 39:14 (1 offen) (K56 auf denselben Starts 41:12 (1 offen));
auf M FairAI 9:1 (1 offen), BattleAI 10:0, MMAI 5:0. Siehe Abschnitt „K57" und „Schlussprüfung K57".

**Seit 01.01.2027 01:06 UTC**: das Paket „K58" – Fehler statt Zahlen. Anlass ist die Partie des Nutzers vom 31.12. abends (K57 verliert an Tag 45). Die Kampf-KI rechnet jetzt mit Atem, weiteren Köpfen und Flächenschüssen und mit dem Feld, von dem der Gegner die meisten Einheiten trifft (`simMultiHex 1`); sie bewertet in Belagerungen das Turmfeuer und den Weg durch die Bresche (`siegeEval 0.5`, `siegeSearch 15`) und muss ohne eigene Schützen nicht mehr sofort vorlaufen. Auf der Karte geht der Hauptheld vor einem zu starken Heer dem eigenen Helden entgegen, der ihn stark genug macht (`joinForces 0.15`). Nach dem Verlust des Haupthelden übernimmt ein klar besserer eigener Held das Heer (`ownHeir 1.08`).
Der Bauplaner sucht ruhiger und kann einzelne Tage ohne Bau planen, um Gold für die Truppen am Montag zu sparen (`planCool`, auf S 2 und 24.000 Versuche; im Labor 2,5 % mehr Truppen an Tag 7 und 4,7 % an Tag 28). Auf S nehmen Haupthelden aus Truhen Gold (`chestGold 1`), und ab Tag 9 sind 137 Zahlen gemeinsam ein kleines Stück in ihre bessere Richtung gerückt. Alles zusammen gewinnt auf 160 frischen Karten 54,7 ± 2,1 % gegen K57 (`js59`). Auf M gelten für die ersten elf Tage 110 eigene Zahlen, die in einer großen Reihe (1.024 Partien) gemeinsam gefunden wurden: 55,7 ± 1,0 % Siegaussicht an Tag 12 gegen K57 (`ems1`, 320 Partien) und 59,0 ± 2,4 % nach vier Wochen auf 43 frischen Karten (`cm58b`). Dazu lässt die Vorsicht in der letzten Stadt mit der Zeit nach (`raceTire 3`). L spielt mit den neuen Regeln der Kampf-KI und nachlassender Vorsicht in der letzten Stadt (`raceTire 3`).
Rund 4.000 Zeilen, die nichts brachten, sind entfernt. Schlussprüfung auf S in ganzen Partien (Siege zu Niederlagen): Nullkiller2 mit BattleAI 54:0, mit MMAI 27:0, FairAI 27:0, K57 28:26, K56 33:21, gegen einen Gegner, der steht und schießt und 30 % mehr bekommt, 41:12 (K57 auf denselben Starts 36:17);
auf M FairAI 9:2, BattleAI 10:0, MMAI 5:0, auf L FairAI 4:0, BattleAI 3:0 (1 offen), MMAI 1:0 (1 offen). Siehe Abschnitt „K58" und „Schlussprüfung K58".
Seit der Auslieferung ruht die Entwicklung auf Wunsch des Nutzers. Was als Nächstes ansteht, steht unter „Offen bei der Pause vom 01.01.2027".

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
| `simAfterHit` + `simMultiHex`, allgemein | 558 | −0,0011 ± 0,0060 | bleibt aus (Sätze fast ohne solche Kreaturen; `simMultiHex` seit K58 an) |
| `simAfterHit` + `simMultiHex`, Stronghold-Armeen | 1.116 | +0,0006 ± 0,0022 | bleibt aus (Sätze fast ohne solche Kreaturen; `simMultiHex` seit K58 an) |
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

Die ganzen Partien dieser Tabelle liefen mit dem Stand davor: `screens` verglich dort noch nach der einfachen Prognose.

Sequenzieller Test 3 (24.12.2026 nachmittags, vor der ersten Partie festgelegt): Claude AI mit `siegeShots 1`,
`siegeSingles 2`, `siegeSearch 3`, `screens 1`, `townWorth 1` gegen FairAI V170 mit dem GPT-Profil; `SH_S_1..3`, beide
Sitze, 112 Tage, Startwerte 400–435; 50 % gegen 65 % der entschiedenen Partien, α = β = 0,05.

| Was | Partien | Ergebnis | Folge |
|---|---|---|---|
| entschiedene Partien | 216 (133 offen) | 43 Siege, 40 Niederlagen: 51,8 % (95 %: 41–62 %); Kennzahl −2,99 bei ±2,94 | **entschieden: kein Unterschied von 65 %** – das Bündel ist in ganzen Partien kein großer Schritt |
| mit der festen Regel für offene Partien (`--adjudicate 3,2`, Nebenauswertung) | 216 | 80 : 63: 55,9 % (95 %: 48–64 %) | nicht entschieden |
| Angriffe auf Städte mit 5.000+ Verteidigerwert, Armee 1,5- bis 2,5-fach | 84 (Claude AI) / 67 (FairAI) | gewonnen 96 % / 91 %; Verlust (verlorener Angriff = 1,0) 0,293 / 0,385 | das Belagerungsmodul wirkt auch in den Partien (nicht gepaart, kleine Zahl) |
| … Armee 2,5- bis 5-fach | 230 / 186 | gewonnen 100 % / 98 %; Verlust 0,122 / 0,138 | – |

(Test 2 mit einem anderen Bündel habe ich nach zwei Startwerten ungesehen abgebrochen, um erst Sichtung 3 zu fahren.)

Sequenzieller Test 4 (24.12.2026 abends, vor der ersten Partie festgelegt): wie Test 3 und zusätzlich `smallMap 0` – die
Regel des Profils für S-Karten (alle Behausungen zuerst, der Weg zum Capitol danach) herausgenommen, nach Sichtung 4. Gegner
FairAI V170 mit dem GPT-Profil (dort `smallMap 1`). Startwerte 900–923, sonst wie Test 3.

| Was | Partien | Ergebnis | Folge |
|---|---|---|---|
| entschiedene Partien | 144 (84 offen) | **40 Siege, 20 Niederlagen: 66,7 %** (95 %: 54–77 %); Kennzahl +3,36 bei ±2,94 | **entschieden: der Unterschied ist gezeigt** – erster entschiedener Gewinn gegen FairAI V170 |
| mit der festen Regel für offene Partien (`--adjudicate 3,2`, Nebenauswertung) | 144 | 76 : 32: 70,4 % (95 %: 61–78 %) | – |
| Angriffe auf Städte mit 5.000+ Verteidigerwert, Armee 1,5- bis 2,5-fach | 70 (Claude AI) / 44 (FairAI) | gewonnen 100 % / 98 %; Verlust 0,281 / 0,361 | wie in Test 3 |

Test 3 und Test 4 unterscheiden sich nur in `smallMap`: 43 : 40 mit der Regel, 40 : 20 ohne. `smallMap` ist eine Regel des
Nutzers (8.12.2026); er hat sie am 24.12.2026 19:36 aus dem Profil von Claude AI genommen.

Kein Absturz und kein Stillstand in allen 192 ganzen Partien.



Sequenzieller Test 5 (24.12.2026 21:31–22:35, vor der ersten Partie festgelegt): Claude AI gegen Claude AI, beide mit dem
Profil vom Abend (`p2`), eine Seite zusätzlich mit `firstShooter 0`, `riskCheck 0`, `courierCare 0` – die drei Einträge,
deren Herausnahme in Sichtung 5 am besten abschnitt. Karten `SH_S_1..3`, beide Sitze, 112 Tage, Startwerte 1300–1313.
H0 50 %, H1 65 % der entschiedenen Partien, α = β = 0,05.

| | Wert |
|---|---|
| Partien | 84 |
| Siege : Niederlagen der Seite ohne die drei Regeln | **25 : 9**, 50 offen |
| Anteil an den entschiedenen Partien | 73,5 % (95 %: 57–85 %) |
| Kennzahl des Tests | +3,35 (Grenzen ±2,94) → **H1 angenommen** |

Was der Test nicht sagt: welche der drei Regeln wie viel kostet (sie wurden gemeinsam herausgenommen); ob es gegen andere
Gegner, auf größeren Karten oder mit anderen Städten ebenso ist.

**Wiederholbarkeit.** Dieselbe Partie mit demselben Startwert nimmt gelegentlich zwei Verläufe (fünf Läufe: drei und zwei).
Ursache gefunden (Logs zweier Läufe verglichen, erste Abweichung an Tag 24): Der Flächenschuss eines Magog trifft drei
Stacks, und das Spiel selbst arbeitet sie von Lauf zu Lauf in anderer Reihenfolge ab – der gewürfelte Schaden fällt dann
anders. Das liegt im Spiel (Server), nicht in der KI; es bringt Rauschen in die Tests, aber keine Schieflage. Die
Vermutung „feste Wartezeit nach Kämpfen" (`battleSettle`) hat sich nicht bestätigt: mit `moveWait 1` und `battleSettle 0`
bleiben beide Verläufe.

## Breite (25.12.2026 nachts, Stand `p15` = Profil vom 25.12.)

Claude AI spielt immer Stronghold; 112 Tage (M-Karten 140), beide Sitze. Kein Stillstand, kein Fehler, keine Schummel-Marke
in allen 330 Partien.

| Gegner | Karten | Partien | Siege : Niederlagen | offen | Anteil an den entschiedenen |
|---|---|---|---|---|---|
| Nullkiller2 mit BattleAI, Stronghold | `SH_S_1..3` | 48 | **34 : 4** | 10 | 89 % (95 %: 76–96 %) |
| FairAI V170 (GPT-Profil), Stronghold, frische Startwerte | `SH_S_1..3` | 48 | **33 : 6** | 9 | 85 % (95 %: 70–93 %) |
| FairAI V170, Stronghold | `SH_M_1..3`, 140 Tage | 36 | 14 : 8 | 14 | 64 % (95 %: 43–80 %) – für sich nicht gesichert |
| Nullkiller2 mit einer der elf anderen Städte (zwei Startwerte) | `SX_<Stadt>_S_1..3` | 132 | **92 : 11** | 29 | 89 % |
| FairAI V170 mit einer der elf anderen Städte | `SX_<Stadt>_S_1..3` | 66 | **42 : 3** | 21 | 93 % |

Stronghold gegen die einzelnen Städte (Siege / Niederlagen / offen): gegen Nullkiller2 je zwölf Partien, gegen FairAI V170 je
sechs – je Stadt nur ein Hinweis:

| Stadt des Gegners | Nullkiller2 | FairAI V170 |
|---|---|---|
| Castle | 11 / 0 / 1 | 4 / 0 / 2 |
| Rampart | 8 / 0 / 4 | 4 / 0 / 2 |
| Tower | 10 / 0 / 2 | 6 / 0 / 0 |
| Inferno | 10 / 1 / 1 | 4 / 0 / 2 |
| Necropolis | 5 / 0 / 7 | 4 / 1 / 1 |
| Dungeon | 8 / 2 / 2 | 2 / 0 / 4 |
| Fortress | 11 / 0 / 1 | 5 / 1 / 0 |
| Conflux | 9 / 2 / 1 | 4 / 0 / 2 |
| Cove | 6 / 2 / 4 | 2 / 0 / 4 |
| Bulwark | 5 / 3 / 4 | 3 / 1 / 2 |
| Factory | 9 / 1 / 2 | 4 / 0 / 2 |

Auf M-Karten gepaart (25.12.2026 06:45–08:45): die 36 M-Partien noch einmal ohne `garrisonOnce`, `finish`, `rally`.
Ohne die drei 12 : 9 bei 15 offenen, mit ihnen 14 : 8 bei 14 offenen; eine offene Partie und eine Niederlage wurden Siege,
keine Partie wurde schlechter, 21 blieben identisch. Gepaart **+0,042 ± 0,060** – die Richtung stimmt, gesichert ist es auf M
nicht: Dort ist der eingeschlossene Gegner meist zu stark für eine Belagerung, auch wenn alle Truppen beisammen sind.

Was das nicht sagt: Die übrigen Änderungen des Profils (ohne `smallMap`, Stronghold ohne `firstShooter`, `riskCheck`,
`courierCare`) sind nur auf S-Karten gemessen; auf M ist sonst nur das ganze Profil gegen FairAI V170 gelaufen (14 : 8). Partien gegen Nullkiller2 lassen sich nicht mit ihrem Startwert nachspielen (zwei Wiederholungen nahmen
andere Verläufe). Karten für eine Stadt gegen eine andere: `arena/make_versus_maps.py`.

## Tag 25.12.2026 – woran Partien verloren gehen, Held, Fertigkeiten

Stand der Programme: `p15` (Profil vom 25.12. 01:28) bis `p21`; alle neuen Schalter stehen auf aus, das Profil ist
unverändert. Jede Zahl gegen FairAI V170 stammt aus den Basis-Sätzen `n2_fair` (48 S-Partien, Startwerte 1800–1807) und
`n2_m` (36 M-Partien, Startwerte 1200–1205).

### Gestellte Armeen

Kämpfe zwischen den Spielern, beide Armeen ab 50.000:

| | Claude AI greift an | Claude AI wird im Feld angegriffen |
|---|---|---|
| S gegen FairAI V170 | 53 von 53 gewonnen | 0 von 16 |
| S gegen Nullkiller2 | 89 von 89 | 1 von 19 |
| M gegen FairAI V170 | 56 von 57 | 1 von 23 |

Partien mit gestellter Armee: S 1 Sieg / 6 Niederlagen / 3 offen, M (gestellt oder in einer Stadt geschlagen) 0 / 8 / 7;
ohne: S 32 / 0 / 6, M 14 / 0 / 7. Wo die Truppen gegen FairAI sterben, je Partie in Tausend Armeewert
(`arena/lossmap.py`):

| | beim Angreifen | Verteidiger im Feld | in einer Stadt mit Held | in einer Stadt ohne Held |
|---|---|---|---|---|
| S, wir | 104 | 52 | 31 | 34 |
| S, FairAI | 48 | 54 | 125 | 44 |
| M, wir | 102 | **194** | 22 | 52 |
| M, FairAI | 136 | 121 | 80 | 38 |

### Klasse des Starthelden

Klasse nach Angriff und Verteidigung an Tag 1 (Barbarian 4 + 0, Battle Mage 2 + 1); acht Partien mit anderen Werten
(Artefakt an Tag 1) fehlen.

| Claude AI | FairAI V170 | S: Siege : Niederlagen : offen | M |
|---|---|---|---|
| Barbarian | egal | 16 : 2 : 3 | 12 : 1 : 3 |
| Battle Mage | Barbarian | 2 : 3 : 4 | 2 : 5 : 5 |
| Battle Mage | Battle Mage | 11 : 0 : 1 | 0 : 1 : 3 |

Spiegelpartien Barbarian gegen Battle Mage (160 aus den Sichtungen 6, 8, 11): 75 : 48 bei 37 offenen für die Seite mit dem
Barbarian; Kampffaktor aus Angriff und Verteidigung an Tag 42 123 % gegen 115 %, Armeen gleich groß. Zusammenhang des
Ergebnisses gegen FairAI mit dem Verhältnis an Tag 28 und 42 (S und M getrennt): alle Truppen 0,12 bis 0,43, Kampffaktor
des Helden 0,21 bis 0,31, Hauptarmeen −0,09 bis 0,12.

`leadClass 1` (aus): In der ersten Woche übernimmt ein Held aus der Taverne die Führung, dessen Klasse bis Stufe 10 um
`leadClassMargin` (2,5) mehr Angriff + Verteidigung erwarten lässt. **Test 16, S-Teil** (gepaart, die 27 S-Partien mit
möglichem Battle-Mage-Start): 17 : 4 : 6 → 19 : 3 : 5, **+0,056 ± 0,096**. Nachträglich aufgeteilt: Wechsel zu einem
Barbarian (8 Partien) 5 : 1 : 2 → 8 : 0 : 0; Wechsel zu einer anderen Klasse (9; Angriff 0–3, Verteidigung 1–4)
7 : 0 : 2 → 6 : 0 : 3; kein Wechsel in der ersten Woche (10) unverändert 5 : 3 : 2. Im Spiegel (Sichtung 11) 0,479 ± 0,069.

### Sichtung 11 (144 Spiegelpartien auf S, `p19`, 56 offen)

| Thema | Wertung der Seite mit dem Thema | Siege : Niederlagen |
|---|---|---|
| `rally 3`, `rallyMeet 2`, `rallyEnd 0.15`, `shutIn 1` | **0,669 ± 0,056** | 67 : 21 |
| `heroTolerance 0.85` / `nightStops 2` / `nightReach 2` / `surrender 2` | 0,522 / 0,512 / 0,511 / 0,511 (je ± 0,069) | – |
| `fleeAll 1` / `battleMemory 2` / `townAmbush 1` / `heroDuel 3` | 0,492 / 0,486 / 0,485 / 0,480 | – |
| `leadClass 1` / `fortress 1` / `homeSafety 2` mit `shelterRisk 100` | 0,479 / 0,476 / 0,473 | – |
| `threatRadius 20` / `threatReach 1` | 0,442 / 0,441 (je ± 0,068) | 38 : 50 / 36 : 52 |
| `safeParts 1` | **0,423 ± 0,066** | 33 : 55 |

Sammelzug: Hauptheld Tag 56 +24.000 ± 11.000 (Mittel 163.000), Tag 84 +94.000 ± 37.000 (377.000); als Verteidiger in
Städten verloren −150.000 ± 50.000 je Partie (Mittel aller Seiten 165.000, im Feld 28.000). `townAmbush`: 0,17 ± 0,12
gestellte Armeen weniger je Partie, kein Unterschied im Ergebnis. `fortress`: im Feld −12.000, in Städten +64.000.

Gegen FairAI V170 gepaart (dieselben 48 S-Partien): `rally 3` + `rallyMeet 1` (Test 11) 33 : 6 : 9 → 28 : 2 : 18,
−0,010 ± 0,099; dazu `rallyEnd 0.15` (Diagnose) 31 : 2 : 15, +0,021 ± 0,101; `surrender 2` (Test 13, S-Teil)
32 : 1 : 15, +0,042 ± 0,049.

**Tests 12 und 14 – der Sammelzug in der Fassung der Sichtung, gepaart gegen FairAI V170** (Stand `p19`; Kriterium vor
dem ersten Ergebnis festgelegt):

| | Paare | Siege : Niederlagen : offen | gepaart | Anteil des Haupthelden ab Tag 29 |
|---|---|---|---|---|
| Test 14, frische S-Startwerte 1808–1815 | 48 | 28 : 5 : 15 → 31 : 3 : 14 | +0,052 ± 0,073 | +0,102 ± 0,040 |
| Test 12, M-Startwerte 1200–1205 | 36 | 14 : 8 : 14 → 15 : 7 : 14 | +0,028 ± 0,123 | +0,061 ± 0,035 |
| zusammen | 84 | 42 : 13 : 29 → 46 : 10 : 28 | **+0,042 ± 0,067** | +0,085 ± 0,028 |

M ohne die Partie 1205/2, an der die Regeln entworfen wurden (35 Paare): +0,014 ± 0,124. Kriterium: (a) Intervall über 0
– nicht erfüllt; (b) auf S und auf M einzeln nicht negativ und der Hauptheld führt gesichert mindestens 0,05 mehr –
erfüllt. **Seit 25.12. 19:13 im Profil (`rally 3`, `rallyMeet 2`, `rallyEnd 0.15`, `shutIn 1`) als
Entwurfsentscheidung, nicht als gesicherter Stärkegewinn.** Das Profil spielt wie die getesteten Einstellungen (drei
Partien identisch, 58, 100 und 58 Tage; Stand `p24`). Nach Klasse der Starthelden auf M: mit Barbarian
12 : 1 : 3 → 13 : 1 : 2, Battle Mage gegen Barbarian 2 : 5 : 5 → 2 : 5 : 5 – an den Partien mit Battle Mage ändert der
Sammelzug nichts. Frische S-Basis nach Klasse: Barbarian 22 : 2 : 7, Battle Mage gegen Barbarian 1 : 2 : 5.

### Was eine Fertigkeit im Kampf wert ist (`arena/skill_bench.py`)

Zwei gleiche Stronghold-Armeen (Hauptarmee von Tag 82 mit 486.000; Armee der fünften Woche), derselbe Held auf beiden
Seiten (Dessa, Stufe 12; als Krieger Angriff 10, Verteidigung 6, Zauberkraft 2, Wissen 3; als Magier 6 / 5 / 6 / 6),
dasselbe Zauberbuch (Slow, Haste, Bless, Stone Skin, Bloodlust, Shield, Cure, Magic Arrow, Lightning Bolt, Weakness),
die Kampf-KI von Claude AI auf beiden Seiten. Eine Seite hat eine Fertigkeit auf Experte. Jede Paarung mit der Fertigkeit
beim Angreifer und beim Verteidiger, zwölf Durchgänge: 96 Kämpfe je Fertigkeit, 2.160 insgesamt. Wertung = Rest-Anteil
der Seite mit der Fertigkeit minus der der anderen; „Wert“ über die Skala der Kämpfe ohne Fertigkeit mit größerer Armee.

| | gewonnen von 96 | Wertung | Wert |
|---|---|---|---|
| Armee × 1,1 / 1,2 / 1,3 / 1,5 (Skala) | 81 / 94 / 95 / 96 | +0,24 / +0,41 / +0,49 / +0,62 | – |
| Water Magic | 85 | +0,33 | × 1,15 |
| Zauberbuch gegen keines | 86 | +0,29 | × 1,14 |
| Armorer | 81 | +0,27 | × 1,12 |
| Earth Magic | 75 | +0,20 | × 1,09 |
| First Aid (Zelt auf beiden Seiten) | 72 | +0,19 | × 1,09 |
| Archery | 77 | +0,18 | × 1,08 |
| Leadership | 67 | +0,15 | × 1,07 |
| Intelligence | 61 | +0,10 | × 1,05 |
| Artillery (Ballista auf beiden Seiten) / Offence / Luck | 66 / 60 / 60 | +0,09 / +0,07 / +0,07 | × 1,04 |
| Mysticism / Tactics / Wisdom / Sorcery / Resistance | 53 / 51 / 49 / 52 / 49 | +0,03 bis +0,01 | × 1,00 bis 1,02 |
| Air Magic / Fire Magic | 47 / 43 | −0,03 / −0,04 | × 0,98 / 0,99 |

Kein Sitzvorteil (gleiche Armeen: Angreifer +0,07 bei 48 Kämpfen). Air Magic: Armee der fünften Woche +0,25 und +0,17,
späte Armee −0,23 und −0,29. Mit Earth Magic wirkt die Kampf-KI fast kein Slow mehr (0,1 je Kampf statt 1,8), sondern Shield
und Stone Skin auf alle.

Zweiter Satz (1.296 Kämpfe, 48 je Zeile, ± 0,08): zwei Punkte Verteidigung +0,12, zwei Punkte Angriff +0,10, zwei Punkte
Zauberkraft +0,10 (Krieger +0,19, Magier +0,02), zwei Punkte Wissen +0,02. Stufen Basis / Fortgeschritten / Experte:
Offence +0,10 / +0,19 / +0,07, Armorer +0,05 / +0,09 / +0,27, Earth Magic +0,04 / +0,10 / +0,20, Water Magic
0,00 / −0,01 / +0,33. Schule mit einem einzigen Zauber im Buch: Earth Magic mit Shield +0,26, mit Slow +0,21, mit Stone
Skin +0,11; Water Magic mit Weakness +0,22, mit Bless +0,20, mit Cure +0,04; Fire Magic mit Bloodlust +0,11; Air Magic mit
Haste +0,03. Ein Zauber allein ohne Schule gegen ein leeres Buch: Bless +0,17, Haste +0,12, Slow +0,07, Weakness,
Bloodlust, Stone Skin, Cure 0.

**`skillOrder 2`** (aus) setzt das um: eigene Plätze für den Haupthelden – 1 Armorer, dazu für eine Zauberklasse
(Zauberkraft und Wissen bis Stufe 10 erwartbar je mindestens 2) Water Magic mit Bless oder Weakness und Earth Magic mit
Shield, Slow oder Stone Skin im Buch oder in einer eigenen Gilde; 2 Logistics, Archery, Leadership, Offence, First Aid
mit Zelt; 3 Luck, Pathfinding, Artillery mit Ballista, Fire Magic mit Bloodlust, die beiden Schulen ohne ihren Zauber;
4 Wisdom, Tactics, Resistance, Intelligence, Air Magic; der Rest zuletzt.

Was die Liste erreichen kann (`arena/levelsim.py`: 20.000 Aufstiege je Liste nach den Regeln des Spiels – eine
Aufwertung und eine neue Fertigkeit zur Wahl, Wisdom und eine Schule in festen Abständen erzwungen; Kampfwert nach den
Werten des Prüfstands): Barbarian Stufe 6 × 1,071 → × 1,084, Stufe 9 × 1,084 → × 1,112, Stufe 12 × 1,116 → × 1,148;
Battle Mage × 1,021 → × 1,039, × 1,059 → × 1,091, × 1,101 → × 1,160. Logistics lernt der Battle Mage in 59 % statt
37 %, der Barbarian in 46 % statt 18 %. Die Angebote sind Zufall; die Liste holt 2 bis 5 %.

**Test 17 (leadClass 2, vorab festgelegt)** – gepaart gegen FairAI V170 auf den Partien mit Battle-Mage-Start,
die die Regel nicht geformt haben: 20 M-Partien 2:7:11 → 7:4:9 (+0,200 ± 0,165), 17 frische S-Partien 6:3:8 → 8:4:5
(+0,029 ± 0,102); zusammen 8:10:19 → 15:8:14, **+0,122 ± 0,103**. Kriterium (a) erfüllt, knapp: eine der neun
besseren Partien änderte sich ohne Führungswechsel (Zufall, siehe unten); als unverändert gezählt +0,108 ± 0,101.
Die Führung wechselte in 19 der 37 Partien: +0,211 ± 0,188. **Im Profil seit 25.12. 20:52** (`leadClass 2`).
Gespielt auf dem Profil ohne Sammelzug; beides zusammen prüft Test 19.

**Warum die Klasse so viel ausmacht** – Mit Sammelzug steht es auf M: unser Barbarian gegen ihren Battle Mage
10:1:1, unser Battle Mage gegen ihren Barbarian 2:5:5 (S frisch: 7:0:1 und 3:1:4). Die Truppen sind dabei gleich
(Tag 56: Haupthelden 166.000 : 167.000), der Kampffaktor nicht (129 % : 145 %). Haupthelden beider Klassen haben an
Tag 42 gleich viel Zauberkraft, Wissen und Zauber; der Barbarian hat ein Zehntel mehr Kampffaktor und 20 Punkte
mehr Nahkampfschaden (Offence). Gestellt, mit gleichem Helden und gleicher Armee, sind die Kampf-KIs von Claude AI
und FairAI V170 gleich stark (96 Kämpfe: +0,033 ± 0,056) – der Unterschied in den Partien ist der Held.

**leadClass 3 (gebaut, aus)** – Die Taverne bietet den Barbarian an Tag 1 nur in der Hälfte der Battle-Mage-Starts
(eigener Platz 50 %, jede Woche neu; Ersatz nach einem Kauf kommt aus allen Klassen), und Stufe 2 verpasst ihn,
wenn der Hauptheld die Stadt schon verlassen hat. Stufe 3 wirbt ihn auch dann an (bis Tag 28; der Hauptheld zählt
mit seinen eigenen Werten plus 0,4 Punkte je Stufe, der Neue muss 1,0 Punkte darüber liegen): er läuft zum
Haupthelden und übernimmt beim Treffen Armee, Artefakte und Führung. Proben: Übernahme an Tag 2, 9 und 16.
Test 18 (vorab festgelegt) läuft in der Nacht.

**Nicht-Determinismus im Spielkern** – Eine Partie wich an Tag 26 von ihrer Basis ab, ohne dass der Schalter etwas
tat: bei einem Cerberus-Angriff auf zwei Stacks war die Reihenfolge der beiden Treffer vertauscht (andere
Schadenswürfe). Dieselbe Parameterzeile spielt immer gleich, eine andere Parameterzeile kann solche Stellen
umwerfen. Für gepaarte Tests ist das Rauschen ohne Richtung.

**Duelle zweier Einstellungen der Kampf-KI** (`skill_bench.py duel`, gleiche Armeen, 96 Kämpfe, ± 0,05): Gegen eine
Heldenarmee rechnet die Kampf-KI nur die laufende Runde voraus. `latePlan 1/2`, `guardModel 2`, `tacticalTempo 0`
ändern dort keinen Zug (exakt 0). Der Mehr-Runden-Plan ist schlechter: `planVsPlayers 1` −0,069 ± 0,056, mit
`guardModel 2` −0,233 ± 0,053, mit `latePlan 2` −0,096; `tacticalTempo 2` −0,015. Das Gewicht der nächsten Runde
(`battleNextPct`, Profil 15): 0 → −0,136 ± 0,054; 8, 25, 40, 70, 100 → +0,011 / −0,001 / −0,029 / −0,065 / −0,048.
`formation 0`, `useTactics 0`, `blowFirst 0`, `screenPolicy 0`, `spellCharge 0` ändern in gestellten Kämpfen keinen
Zug; `shooterStay 0` −0,030, `spellLead 2 / 3` +0,010 / −0,029, `wholeCreatures 0` −0,009, `manaShare 0.4` +0,003.

### Weitere Befunde und Bauten des Tages

- **Städte wechseln oft, fast immer an die Hauptarmee:** Claude AI verliert je Partie 2,29 Städte (S gegen FairAI),
  2,28 (M), 3,12 (S gegen Nullkiller2); der Gegner 3,40 / 2,61 / 4,79. Davon an die Hauptarmee des Gegners 2,04 /
  1,89 / 2,75, an kleinere Armeen 0,17 / 0,17 / 0,08.
- **Rückkehr:** Ein Gegner ohne Stadt nimmt in 8 von 28 Fällen (S) und 7 von 15 (M) binnen sieben Tagen wieder eine
  (`arena/revive.py`); danach verliert er meist doch (20 von 23), 4 bis 66 Tage später. Noch keine Regel.
- `finish 2` (aus): die letzte Stadt eines Gegners ist die Partie, auch wenn sein stärkster Held nicht darin steht, sofern
  unser Hauptheld ihn im Feld schlägt (`heroEdge`).
- `rallyMeet`, `rallyEnd`, `shutIn`, `leadClass` (alle aus): siehe `Params.h`. `leadClass 2`: nur ein Held der eigenen
  Fraktion übernimmt (Test 17 läuft).
- Sichtung 8 (144 Spiegelpartien, 23 nie einzeln gemessene Profil-Einträge in 15 Gruppen auf Standard): alle zwischen
  0,456 und 0,531 (± 0,069).

## Nacht zum 26.12.2026 – Paket C, Bauplaner, Kuriere, Erkundung auf M

Alle neuen Schalter stehen auf aus; das Profil ist noch das vom 25.12. („B").

### Test 21 (vorab festgelegt): Paket C gegen das Profil B, gegen FairAI V170

C = B + `duelSearch 29, duelPasses 0, duelThink 2, duelThinkRounds 2, duelSamples 4, siegeSearch 7, heroEdge 1.15,
skillOrder 2, leadClass 3`. S-Teil (48 Paare, Startwerte 1808–1815): 33 : 3 : 12 (Siege : Niederlagen : offen) →
**42 : 2 : 4**, gepaart **+0,104 ± 0,092**; Siege an Tag 64 statt 70; je Partie 0,29 ± 0,25 Mal seltener im Feld gestellt.
Der M-Teil steht aus.

### Bauplaner (`buildPlanner`, `Adventure/BuildPlan.h`, `TownPlan.cpp`) – A4

**Anlass:** Ab Tag 36 liegen auf S 47.000, auf M 51.000 Gold herum. Zweite und dritte Städte bauten nach `capitalRule`
erst den Weg zum Rathaus: zwei Wochen ohne Behausung. **Was er tut:** Er spielt die nächsten 35 Tage für tausende
Bauordnungen aller Städte zusammen durch (Preise, Voraussetzungen, Wachstum aus den Spieldaten, ein Bau je Tag und Stadt,
gemessene Funde auf der Karte, Markt als Teil des Plans) und sagt, was heute gebaut und was zurückgelegt wird.

Allein auf der Karte, gepaart gegen die bisherige Bauordnung, alle Truppen (Helden und Garnisonen):

| | Tag 15 | Tag 22 | Tag 29 | Tag 36 | Tag 43 |
|---|---|---|---|---|---|
| S (18 Paare) | +4,4 ± 6,6 % | **+12,0 ± 5,7 %** | **+19,7 ± 5,2 %** | **+19,2 ± 9,4 %** | – |
| M (18 Paare) | +9,9 ± 10,6 % | **+13,0 ± 5,7 %** | **+13,4 ± 4,6 %** | **+15,3 ± 9,6 %** | **+13,7 ± 7,6 %** |

(Stand `p67`.) **Eigener Fehler bis `p66`:** Der Planer kannte nur die unmittelbaren Voraussetzungen. Neutrale Städte haben oft
schon Behausungen, aber kein Fort; das Spiel verlangt es trotzdem vor jeder weiteren. Eine solche Stadt sollte 38 Tage lang
„heute“ dieselbe Behausung bauen und baute nichts; auf M war der Vorsprung dadurch an Tag 36 und 43 weg (+1 und −5 %).

In ganzen Partien noch nicht bestätigt (Test 22 läuft). Grenzwerte aus dem Planer: eine Goldmine ist im Mittel über 35 Tage 8.000 bis
11.500 Truppen wert, 2.000 Gold 1.200 bis 1.900, Holz und Erz fast nichts.

### Kämpfe gegen Wachen (558 gleiche Kämpfe, Verlustanteil der Basis 0,164)

`planSamples 4` (der Schlachtplan wird mit vier gewürfelten Durchläufen gewählt) **−0,0136 ± 0,0057**; `guardSearch 5` (jede
Einheit bekommt eine eigene Regel) −0,0104 ± 0,0051; beide zusammen nicht besser als `planSamples 4` allein.

### Warum M schwächer ist

- **Wir haben mehr, führen es aber nicht zusammen.** Gegen FairAI V170 haben wir an Tag 36 bis 85 auf S 27 bis 34 %, auf M 7
  bis 25 % mehr Truppen; unser Hauptheld führt davon 53 bis 68 %, der des Gegners 60 bis 86 %. Am zweiten Tag der Woche steht
  ein Drittel in den Garnisonen, rund 20 % sind an jedem Tag bei anderen Helden (`tools/conc.py`, `conc2.py`).
- Truppen von 25.000 bis 117.000 warteten in einer Partie bis zu neun Tage („we have as many heroes as we may") bei 84.000 bis
  105.000 Gold: alle acht Heldenplätze waren besetzt, die leichten Helden sammelten Haufen zu 1.000 Gold.
- Der Gegner wird spät gefunden (erster Kontakt auf SH_M_2 an Tag 74 bis 90), die zweite Stadt an Tag 11 oder 25, je nach
  Zufall: die billige Wache vor dem Monolithen zählte vor `searchDay` fast nichts.
- **Fehler (auch in FairAI):** Der Hauptheld sprang durch ein Tor zwischen einem Ziel und einem Haufen hin und her (kostet
  keine Zugpunkte), bis zu 150 Mal am Tag, zwei bis fünf Tage hintereinander. → `noPingPong`.

### Gebaut (aus)

| Schalter | Was |
|---|---|
| `supplyMax`, `supplyOthers` | mehrere Kuriere zugleich, einer je Stadt; bisher sperrte einer alle anderen |
| `courierHolds` | ein Kurier wartet bei versperrtem Weg bis zu drei Tage, statt heimzugehen |
| `courierReach`, `courierSwap`, `courierSwapGold` | Held aus mehreren Tagen Entfernung holen; bei vollen Plätzen den nutzlosesten Helden entlassen und dort, wo die Truppen warten, einen Kurier anwerben |
| `noPingPong` | siehe oben: der Umweg fällt bei der zweiten, das eigene Ziel bei der vierten Wiederholung |
| `breakoutPause`, `searchFactor`, `searchEarly`, `searchEarlyWorth`, `breakoutWeek` | nach einem Durchbruch gleich weiter; Wert der Suche; billige Durchgänge ab Tag 3; Verluste an Wachen je Woche begrenzt |
| `bookValue` | das Zauberbuch (500 Gold) ist dem Haupthelden den Heimweg wert: an Tag 22–36 hat er in 40–47 % der S-Partien keines |
| `foeSigns` | unbekanntes Land bei Spuren des Gegners zählt mehr |
| `supplyUpgrade`, `supplyUpgradeDays` | ein Kurier mit einfachen Wesen, deren aufgerüstete Art der Hauptheld führt, geht über eine Stadt, die sie aufrüstet (in einer Partie konnte der Hauptheld von 20.000 gebrachten nur 2.532 brauchen) |
| `rallyMid 0` | Sammelzug nur noch vor der letzten Stadt des Gegners; bis dahin schickt jede Stadt ihren eigenen Kurier. Auf M ging ein Sammelzug acht Tage lang mit der Hälfte aller Truppen drei Städte ab, und der Hauptheld wartete |
| `awaitTroops` | eine teure Wache (über 4 % des Heeres) wartet, wenn binnen drei Tagen ein Viertel mehr Truppen kommt |
| `breakoutTowns`, `breakoutLossLate` | mit drei Städten kostet ein Durchgang höchstens 8 % (in drei Partien kosteten 20–49 Erzteufel 42.000 bis 44.000 für einen von mehreren Wegen) |
| `tavernArmies 2`, `tavernArmyMin` | der Tavernenheld mit den brauchbarsten Truppen statt des ersten im Angebot (oft ein Nachrücker mit einem einzigen Wesen) |
| `unite`, `uniteShare` | was in unseren Städten und bei wartenden Kurieren so viel wert ist wie das Heer des Haupthelden, holt er selbst ab; ist der Weg versperrt, bleibt er drei Tage in der Nähe |
| `uniteNear`, `uniteBase`, `uniteWeek` | er holt auch weniger, wenn er nahe ist (0,15 seines Heeres und 0,15 je Tag Weg), und bricht so auf, dass er am ersten Tag der Woche bei den neuen Wesen ist |
| `reunite` | ein Heer ohne Führung geht als „Sammelzug“ geradewegs zum Haupthelden, der ihm entgegenkommt; die Städte schicken weiter Kuriere |
| `leadSwitch`, `leadSwitchEdge` | wartet das gesammelte Heer drei Tage auf einen sicheren Weg und ist im Feld 1,5-mal so stark wie der Hauptheld, führt ab jetzt sein Träger; der bisherige Hauptheld kommt nach und übernimmt am Treffpunkt |
| `foeLevel`, `foeTowns` | auf zwei Ebenen zählt die Suche auf der Ebene ohne Spuren des Gegners weniger – mit `foeTowns 3` erst, wenn wir drei Städte halten |
| `bookMana` | das Zauberbuch zählt umso mehr, je mehr der Hauptheld damit wirken könnte |

**Fehler behoben (`surrender 2`):** Kaufte sich der Hauptheld frei, wurde in der einen Runde bis zu seiner Rückkehr ein anderer
Hauptheld – in einer Partie eine Sammlerin der Stufe 5 –, und das freigekaufte Heer von 303.000 ging an sie.

`breakoutPause 0`, allein auf M: erkundet an Tag 43 +11,9 ± 3,6 Punkte (31 → 43 %), Städte +0,38 ± 0,35.

### Große Schlachten zwischen den Spielern (378 in 162 Partien, `tools/caught.py`)

| Wer greift an | S: wir gewinnen | M: wir gewinnen | dort unser Heer / ihres (bei Niederlagen) | alle Truppen / alle |
|---|---|---|---|---|
| wir | 205 von 207 | 79 von 89 | – | – |
| FairAI | 1 von 33 | 16 von 49 | 0,55 bis 0,62 | 0,7 bis 1,8 |

Wer angreift, gewinnt, weil er es sich aussucht. Verloren geht, wer mit einem Teil seiner Truppen gestellt wird.

### Tests 22 und 23 (abgebrochen, kein Testergebnis)

Paket F auf S 11 : 0 : 1, auf M 6 : 0 : 0; Paket G (F + `unite`, `foeLevel 0.15`) auf S 11 : 0 : 1, auf M 8 : 2 : 2 (M_1 1 : 2 : 1, M_2 3 : 0 : 1,
M_3 4 : 0 : 0; das Profil B auf M_2 0 : 2 : 10, auf M_3 4 : 5 : 3). Abgebrochen, weil die verlorenen Partien Fehler zeigten:

- 1207/1 (M_1, blau): Hauptheld mit 49.000 geschlagen, sieben Tage von 172.000 entfernt; danach freigekauft und wieder Anführer, während die
  172.000 bei einem anderen Helden 38 Tage lang Haufen sammelten, bis der Gegner sie stellte. → `reunite`, `leadSwitch`.
- 1208/1 (M_1, blau): in den Wochen 2 und 3 mit 9.000 bis 14.000 im Land des Gegners, der Rest zu Hause; später fiel die Hauptstadt, der
  Hauptheld fünf Tage entfernt. → `uniteNear`, `uniteWeek`, `foeTowns`.
- 1207/0 (M_1, rot, offen): `campaignEdge 3` verlangt die dreifache Stärke für den Feldzug; wir gewinnen aber schon bei gleicher Stärke, wenn
  wir angreifen. → `campaignEdge 1.3` mit `campaignPrior 1` im Test.

### Näher holen (`uniteNear 0.15`, `uniteWeek 1`), allein auf der Karte, 12 Paare

| | Tag 15 | Tag 18 | Tag 22 | Tag 29 | Tag 36 | Tag 43 |
|---|---|---|---|---|---|---|
| M: Heer des Haupthelden | +17,6 ± 24,1 % | **+14,9 ± 14,9 %** | **+26,3 ± 18,6 %** | **+18,1 ± 17,3 %** | **+22,0 ± 14,6 %** | +16,3 ± 25,3 % |
| M: alle Truppen | +0,3 ± 4,2 % | +3,7 ± 2,7 % | +5,9 ± 7,0 % | +3,3 ± 11,2 % | −0,2 ± 10,8 % | −2,7 ± 11,2 % |
| S: Heer des Haupthelden | **+11,0 ± 10,5 %** | +12,4 ± 12,8 % | **+45,5 ± 26,7 %** | – | – | – |
| S: alle Truppen | +2,2 ± 2,6 % | +3,4 ± 4,9 % | +8,8 ± 9,2 % | – | – | – |

Der Preis: an Tag 36 bis 43 auf M 5 bis 7 Punkte weniger erkundet.

Kleinere Schwellen (`uniteNear 0.08`, `uniteBase 0.12`) bringen noch etwas mehr: Tag 29 +11,1 ± 10,3 %, Tag 43 +8,8 ± 8,5 % gegen die
Werte oben, alle Truppen gleich. Mit `supplyPack`, `artRun` und `bookMana` dazu führt der Hauptheld auf M an Tag 43 137.000 von 194.000
Truppen (71 %; Ausgangsstand rund 55 %).

### Weitere Alleinmessungen (12 Paare auf M, 43 Tage)

| Schalter | Ergebnis |
|---|---|
| `maxHeroes 5` statt 8 | kein Unterschied bei Truppen, Städten und Erkundung (im Krieg nicht geprüft) |
| `searchEarly 0.10`; `searchDay 8` mit `breakoutLoss 0.15`; `searchEarly 0.10` mit `searchEarlyWorth 1` | keine frühere zweite Stadt; Heer des Haupthelden in Woche 3 und 4 10 bis 30 % kleiner → bleibt, wie es ist |
| `neutralTownValue 45000` statt 12.000 | Städte an Tag 43 +0,08 ± 0,18, alle Truppen +3,5 ± 5,2 %. Anlass: Eine bekannte freie Stadt zählte 28.000 bis 42.000, der Weg ins Unbekannte durch `searchFactor 2.5` 100.000 bis 150.000 |

Neue Schalter dazu: `supplyPack` (ein Kurier nimmt nur mit, was der Hauptheld brauchen kann; bis zu einem Drittel aller Truppen lief wochenlang
als unbrauchbare Fracht herum, und in Partie 1208/1 fiel deshalb die fast leere Hauptstadt), `artRun` (gute Artefakte gehen wie Nachschub zum
Haupthelden; Schriftrollen zählen nach ihrem Zauber), `townFirst` (eine freie Stadt in der Nähe kommt vor den Truppen zu Hause).

### Warum unsere Hauptstadt fällt (acht Nachspiele, 26.12. nachmittags)

Jede Niederlage auf M hing am Fall unserer Hauptstadt. In allen acht nachgespielten Fällen stand der gegnerische Hauptheld in der
Woche davor jeden Tag in Sicht, ein bis zwei Tage vor der Stadt (Protokollzeile `watch over …`):

| Partie | was geschah | neue Schalter (aus) |
|---|---|---|
| 1208/0, 1208/1, 1208/4 | ein Kurier nahm 22.000 von 30.000, 155.000 von 167.000 und 30.000 von 47.000 Truppen aus der Stadt; mit ihnen hätte sie in zwei der drei Fälle gehalten | `keepHome` |
| 1208/1 | eine neue Wache sperrte den einzigen Weg; zu Hause wuchsen 28.000 auf 146.000, der Hauptheld lief mit 44.000 draußen herum | `openRoad`, `massLead` |
| vier von sechs | der Hauptheld war 1,2- bis 1,6-mal so stark wie der gegnerische, ein bis fünf Tage entfernt, und erkundete | `meetFoe`, `meetHome`, `meetReach`, `meetEnough` |

`meetFoe` ohne Grenze lief dem gegnerischen Haupthelden auf SH_M_3 an 17 von 60 Tagen ohne Kampf nach (ein schwächerer Held hält sich außer
Reichweite); deshalb `meetReach 1.5` und höchstens drei Tage am Stück.

### Die Heimat des Gegners erraten (`baseHunt`, `guessBase()`)

Partien, in denen wir eine Stadt des Gegners bis Tag 36 sehen, waren um Tag 60 gewonnen, die übrigen um Tag 105 oder gar nicht
(`tools/firstseen.py`). Gerechnet wird mit dem, was ein Spieler sieht: wo gegnerische Helden aus ungesehenem Land treten oder darin
verschwinden, und Minen mit ihrer Flagge. Jedes Zeichen verteilt sein Gewicht nach der Länge des Wegs über das ungesehene Land; die
dichteste Stelle ist die Vermutung. An Nachspielen geprüft (`tools/bgeval.py`): auf SH_M_1 vier Felder neben der Hauptstadt des Gegners ab
Tag 14 (rot) und Tag 35 (blau), auf SH_M_3 zehn bis dreizehn Felder ab Tag 24 bis 28; auf SH_M_2 bis Tag 60 kein Kontakt, also keine Zeichen.
Ist der Hauptheld 1,2-mal so stark wie der stärkste gesehene Held, geht er geradewegs dorthin; mit `baseHuntTowns` ebenso zu einer
bekannten Stadt, zu der noch kein Weg offen ist. In Partie 1208/0 nahm er so an Tag 30 die Hauptstadt des Gegners (vorher: Stadt verloren an Tag 33).

### Endphase

Nach der entscheidenden Schlacht dauerte es bis zu 30 Tage bis zum Sieg: einzelne Helden mit 2.000 bis 9.000 Truppen nahmen leere Städte
zurück, und der Hauptheld lief jedem Späher nach. → `lateGuard` (doppelt so stark: 3 % des Heeres bleiben in jeder Stadt), `duelMin` (ein Held
mit weniger als 5 % unseres Heeres unterbricht keinen Feldzug), `uniteEnough` (doppelt so stark: nicht mehr für Truppen heimgehen).

### Allein auf M, ohne Gewinn (je 12 Paare, 36 bzw. 57 Tage)

| Schalter | Ergebnis |
|---|---|
| `regionValue 20000` statt 8000 | zweite Stadt nicht früher, Heer des Haupthelden −7 bis −39 % |
| `lookBehind` (Land hinter einem geöffneten Durchgang zuerst ansehen) | Städte +0,1, Heer des Haupthelden −8 bis −28 % |
| `earlyLeash` (die ersten drei Wochen nahe der Hauptstadt, 6 Paare) | keine frühere zweite Stadt |
| `relayChain 1` (Heldenkette aus FairAI) | Heer des Haupthelden −4 bis −17 %, erkundet −10 Punkte |

Die zweite Stadt kommt auf SH_M_1 an Tag 25 bis 66 und auf SH_M_3 an Tag 19 bis 50, auf SH_M_2, wo eine offen liegt, an Tag 6 bis 9. Gold
liegt ab Tag 29 brach (20.000 bis 45.000 bei beiden Seiten): Das Wachstum ist die Grenze, also die Zahl der Städte.

### Bei welcher Stärke wir Schlachten gewinnen (`tools/ratio.py`, beide Heere ab 15.000, beide mit Held)

| Unser Heer / ihres | wir greifen im Feld an | sie greifen im Feld an |
|---|---|---|
| 0,5 bis 0,8 | – | 1 von 27 gewonnen |
| 0,8 bis 1,0 | 5 von 6 | 1 von 10 |
| 1,0 bis 1,25 | 18 von 19 | 1 von 3 |
| ab 1,25 | 233 von 233 | – |

Bei gleichen Heeren gewinnt fast immer, wer angreift. `heroEdge 1.15` lässt etwa eine solche Schlacht je Partie aus.

### Test 24 (vorab festgelegt 26.12. 16:20) und was danach in den Protokollen stand

Paket K10 gegen FairAI V170, S-Startwerte 1810–1815 und M-Startwerte 1209–1214, je 36 Partien, Protokolle aufgehoben.
Zwei Partien brachen mit einem Absturz ab (endlose Schleife: ein Kurier wurde für dieselbe Aufrüstung immer wieder in die
Stadt geschickt, in der er stand; behoben) und wurden mit demselben Paket nachgespielt.

| | gewonnen | verloren | offen | Punktzahl | Bedingung |
|---|---|---|---|---|---|
| S | 34 | 0 | 2 | 0,972 | gepaart gegen Profil +0,153 ± 0,109 – erfüllt |
| M | 24 | 6 | 6 | 0,750 | gegen 0,583: +0,167 ± 0,126 – erfüllt |
| davon SH_M_1 / 2 / 3 | 10 / 8 / 6 | 2 / 1 / 3 | 0 / 3 / 3 | | |

Gefunden beim Durchsehen der nicht gewonnenen Partien (alles aus, bis ein neuer Test es trägt):

- **`gateMark`** – Fehler, auch in FairAI V170 (dort unangetastet): Sprang ein Held auf dem Weg zu einem Tor durch irgendeinen
  Monolithen, galt das Tor als erkundet. In 2 von 146 Partien mit Protokoll war damit die andere Ebene für immer
  abgehakt: Der Hauptheld lief achtzig Tage mit dem Siebenfachen der gegnerischen Truppen auf der eigenen Ebene umher.
- **`baseHuntPull`** – Fehler in unserer Jagd auf die Heimat des Gegners: An 79 von 375 Jagdtagen trat der Hauptheld auf der
  Stelle, ein Schritt vor, einer zurück. Auf langsamem Boden schien jeder Schritt vom Ziel wegzuführen.
- **`foeShare`** – Wir überschätzen gegnerische Heere: Das Spiel zeigt nur Spannen („50 bis 99"), wir nahmen 0,575 der
  Spanne an, die Zahlen liegen nach Wert bei 0,33 bis 0,52 (1.900 Heere). Das Heer des Gegners war um 11 bis 19 % zu hoch geschätzt,
  seine Kampfkraft um 9 bis 13 %; ein Angriff „ab 1,15" hieß in Wahrheit ab 1,28.

### Abend des 26.12.: die Jagd auf die Heimat des Gegners, nach wahrscheinlichen statt schlimmsten Zahlen (Paket K26)

Anlass sind die offenen und verlorenen Partien von Test 24; jede Zeile ist aus einem Protokoll abgeleitet und einzeln schaltbar.

| Schalter | Befund | Was er tut | Gemessen |
|---|---|---|---|
| `gateMark 1` | Ein Tor galt als erkundet, sobald ein Held irgendwo auf dem Weg dorthin sprang (3 von rund 150 Partien) | Nur das wirklich benutzte Tor zählt | 1212/3 offen → gewonnen (Tag 88), 1814/2 offen → Tag 42 |
| `baseHuntPull 0.5`, `baseHuntBar 1`, `guessFits 1`, `huntFirst 2` | An 79 von 375 Jagdtagen stand der Hauptheld still, oft vor einer Wache; gesucht wurde auch, wo keine Stadt stehen kann | Bekannte Wege ziehen stärker, eine bezahlbare Wache auf dem Weg wird Ziel, ab zwei eigenen Städten geht die Jagd vor die Suche nach weiteren | 1213/0 verloren → Tag 74, 1209/1 Tag 99 → 44, 1211/0 Tag 97 → 39 |
| `foeShare 0.43` | Schätzungen gegnerischer Heere lagen 11 bis 19 % zu hoch | Lage in der gezeigten Spanne, die im Mittel stimmt | Spiegel auf S 11 : 6 : 1 |
| `duelUpper 0.6`, `defenceWallsCitadel 1.25` | Der „schlimmste Fall" nahm die oberen Enden aller Spannen: Angriff erst ab 1,4- bis 1,5-facher Stärke, sonst Rückzug | 60 % des Wegs zum oberen Ende | Spiegel auf S 11 : 5 : 2 |
| `uniteFar 1.3`, `uniteWar 0.35`, `uniteCourier 1.5`, `uniteCourierHunt 1`, `restSupply 3.0` | Truppen zu Hause, während ein feindlicher Held in der Nähe ist | Früher holen, Kuriere auch während der Jagd, keine Kuriere mehr bei dreifacher Übermacht | im Paket |
| `townGrab 1`, `raiderGuard 1`, `townless 1` | Verlassene Städte fielen an Späher | Städte am Weg mitnehmen, nicht offen lassen, ohne Stadt zur nächsten | im Paket |

Große Schlachten in 17 Partiesätzen (beide Heere ab 15.000): Im Feld gewinnen wir mit 1,10- bis 1,25-facher Stärke 25 von 25 (41 % Verlust), mit
1,25 bis 1,5 44 von 44 (30 %); an Städten mit 1,25 bis 1,5 13 von 13. Werden wir mit halber bis gleicher Stärke angegriffen, gewinnen wir 2 von 61.

**Ohne Gewinn oder verworfen:** `campaignEdge 1.6` (weniger eigene Truppen an Tag 46 bis 60), `wallsFactor 1.25` + `huntPrior 0.6` (K27: Spiegel auf S 6 : 6,
auf 1212 4 : 2 statt 5 : 1), `uniteCourier` allein (kostet den Haupthelden 4 bis 12 %).

**Nullkiller2 auf S mit K26** (Seeds 1100 bis 1107, dieselben Paarungen): mit BattleAI 47 : 0 : 1, mit MMAI bisher 18 : 0 : 0. MMAI läuft jetzt auch in
der Cloud-Umgebung (onnxruntime aus dem npm-Paket, Modelle aus dem gepinnten Archiv).

### L-Karten: was sie bremst (Alleinpartien, 26./27.12.)

- Neutrale Städte werden spät **gesehen** – die erste an Tag 18 bis 26, die zweite an Tag 29 bis 66 – und dann sofort genommen. Drei bis vier Späher
  liefen dabei an 11 der ersten 26 Tage zusammen zum selben Fleck.
- `scoutSpread 0.35` (Ziele, zu denen schon ein anderer Held unterwegs ist, zählen nur 0,35): auf L an Tag 50 alle Truppen +10 % ± 9,
  Hauptheld +42 %, Städte +0,67 (6 Paare); auf M an Tag 43 +2 % ± 7, auf S +4,6 % ± 6,5 (24 Paare). Im Kandidaten K28.
- `dwellingWorth 12` (Kreaturen-Behausungen zählen zwölf Wochen Zuwachs): Karte L_1 an Tag 91 +18, +53 und +23 %, Karte L_2 −15, −8, +5 und −8 %
  (starke Wachen davor). Bleibt aus.
- Frühes Heer statt früher Rathäuser (`planRipe 14/21`, `planReach` = Funde hängen am Heer): Tag 22 +17 %, Tag 50 −11 bis −13 %. Bleibt aus. Der Planer
  erwartet weiter 1.800 Gold am Tag aus Funden; gemessen sind 230 bis 280 auf S, 350 bis 800 auf M, 440 bis 1.000 auf L.

### Massenzauber: feste Gewohnheit gegen eigene Wahl (Duelle, beide Helden gleich, je 48 Kämpfe)

| Immer zuerst … | mit Expertenschule | ohne Schule |
|---|---|---|
| Slow | +0,006 ± 0,087 | **−0,141 ± 0,075** |
| Haste | −0,003 ± 0,084 | **−0,126 ± 0,074** |
| Bless | +0,029 ± 0,079 | −0,053 ± 0,090 |
| Shield | **−0,123 ± 0,076** | – |
| Bloodlust | +0,045 ± 0,072 | – |

Die eigene Wahl (Vorausberechnung und Suche) ist so gut wie jede feste Gewohnheit oder besser. Schwach ist die Magie vor der Schlacht: Buch,
Punkte, Schulen.

### Messverfahren

- Zehn Programme auf zwei Kernen ließen die Zeitgrenze je Zug (30 s Wanduhr) greifen: Partien liefen anders. Seither zählt die
  Rechenzeit, und es laufen höchstens zwei Partien zugleich.
- Jeder Programmstand wird mit leeren Einstellungen gegen feste Partien geprüft (sechs Alleinpartien über 44 Tage, eine Partie
  gegen FairAI). Das fand einen eigenen Fehler: zwei neue Felder mitten in `SupplyRun` verschoben die Anfangswerte.
- Zwei neue Spalten der Zeitleiste: entdeckte Städte des Gegners und neutrale.

## 27.12.2026 – Lehren aus der Partie des Nutzers

**Die Partie:** S 36×36, zwei Ebenen, Vorlage 2SM4d, starke Monster, 15.000 Gold; der Nutzer mit Necropolis, Claude AI (Paket K26)
mit Stronghold. Bis Tag 5 lag die KI vorn (3 : 2 Städte), an Tag 7 verlor der Hauptheld mit 6.232 Punkten vor einem Castle (Nagash
mit 4.108, drei Türme, Wassergraben) seine ganze Armee, an Tag 11 die zweite in einer Stadt ohne Fort, an Tag 18 die Stadt.

**Zwei Berichtigungen zu den Testkarten:**
1. Die S-Zahlen von 97 bis 99 % galten nur für die gespiegelten Karten `SH_S_1..3`; dort liegen die Startstädte 62 bis 91 Felder
   auseinander, auf Zufallskarten 26 bis 57. Die ersten Kämpfe zwischen Helden fallen dort in Woche 1 und 2.
2. Alle mit `genmaps` erzeugten Zufallskarten hatten **kahle Startstädte**: ein Fort, aber weder Tavern noch Behausung. Der
   Kartenschreiber der Engine nennt eine Stadt mit Fort „customised", und beim Laden fehlt dann die Grundausstattung. Karten aus
   dem Menü haben sie. Behoben mit `arena/town_defaults.py` (`genmaps` ruft es jetzt selbst auf). Dazu kommt das Startgold: Der
   Nutzer spielt mit 15.000, die Tests liefen mit 10.000. Die Kartensätze `rt1` (81000–81007), `rt2` (82000–82023), `rt3`
   (83000–83023) und `rtn` (84000–84011: Rot Necropolis, Blau Stronghold) stimmen in beidem mit seinen Partien überein.

| Was | Partien | Ergebnis |
|---|---|---|
| **K33 gegen K26 (die Fassung, die der Nutzer hatte), direkt, rt3** | 46 | **31 : 15 (0,674 ± 0,117 über die Kartenpaare)** |
| **K40 (K33 ohne den Zwei-Wochen-Bauplan) gegen K33, direkt, rt3** | 46 | **25 : 17 : 4 (0,587 ± 0,133)** |
| K33 gegen FairAI V170 auf SH_S (Startwert 1816) / SH_M (1215) | 6 / 6 | 5 : 0 : 1 / 6 : 0 : 0 |
| kahle Startstädte, 10.000 Gold: K28 gegen FairAI V170, rs3 / rs2 | 46 / 48 | 38 : 7 : 1 / 43 : 4 : 1 |
| ebenso: K30 gegen FairAI V170, rs2 (Test 26) | 48 | 44 : 3 : 1 (gepaart +0,021 ± 0,105) |
| ebenso: K30 gegen K28 direkt, rs2 (Test 27) | 48 | 28 : 16 : 4 (0,625 ± 0,129) |
| ebenso: K31 (`siegeModel 2`) gegen K30, rs3 | 46 | 24 : 21 : 1 (0,533 ± 0,047) |
| ebenso: K33 (`raceFree 1,5`, `strikeAway 0,5`) gegen K30, rs3 | 46 | 26 : 19 : 1 (0,576 ± 0,072) |

FairAI V170 trennt die Pakete kaum noch (alle gewinnen 9 von 10). Das neue Maß ist der direkte Vergleich, ausgewertet über
Kartenpaare: Auf vielen Karten gewinnt derselbe Platz beide Partien, nur die übrigen unterscheiden die Fassungen.

**Was neu ist** (jeder Schalter mit Anlass und Messung in `Params.h`): `siegeModel 2` und `siegeEdge` (was eine Stadt verlangt:
Verteidiger hinter Mauern und ein Preis für Türme und Graben, der mit den Verteidigern wächst), `siegeFire`, `siegePath`,
`siegeFlee` (Kampf-KI in Belagerungen), `foePrior`, `warPlan`, `race`/`raceTrack`/`trade`/`raceUntil`/`raceFree`, `strike`/`strikeAway`,
`baseHuntDay 2`, `shelterWalls`, `scoutSpread`. `smallDays`/`smallRipe` (Bauplan für zwei Wochen auf kleinen Karten) half nur auf
kahlen Startstädten und ist wieder heraus.

**Behobene Fehler:**
- Im Belagerungs-Simulator und unter den Zugkandidaten liefen Fußtruppen per Luftlinie auf den Fuß der Mauer zu statt durch die
  Bresche; Hineingehen sah dadurch nie besser aus als Warten (`siegePath 1`).
- Stand ein fremder Held im Tor einer Stadt und wurde ohne Verlust geschlagen, galt der Schritt als vergeblich, und der Hauptheld
  ging vom offenen Tor weg (`fightCounts 1`).

**Befunde, an denen weitergearbeitet wird:**
- Der Hauptheld verliert in 40 % der Partien je Seite sein ganzes Heer in einer Stadt, die nicht hält, 34 von 55 Mal, ohne sich an
  dem Tag bewegt zu haben (`leaveTown`, im Test).
- In Belagerungen fast leerer Burgen steht das Heer im Turmfeuer, weil die Suche nur zwei Runden weit sieht: 9.832 Punkte mit sechs
  Rocs verloren gegen 694 (`siegeFinish`, im Test).
- Ab Woche 3 entscheiden in bedrohten Städten die alten Bauregeln statt des Plans (`planDanger`, im Test).
- 199 Duelle mit fremden Helden: Verlust = 0,46 × Vorhersage + 0,62 × Quadratgesetz; bei 0,8- bis 1,0-facher Stärke 7 von 16
  gewonnen, ab 1,0 dann 27 von 30 (`duelLaw`, `duelCap`, im Test).
- Ohne Gewinn, aus: `siegeStorm` 1 und 2, `siegeCommit`, `strikeUnknown`/`strikeMeet`, `raceBind`, `siegeDefence` mit `siegeFire`.

## 27.12.2026 mittags – Wirtschaft und Tempo auf kleinen Karten (Paket K42)

**Der Hauptfehler der Wirtschaft:** Der Bauplaner rechnete mit 1.800 Gold am Tag, die die Helden von der Karte mitbringen – eine Zahl
aus Partien ohne Gegner. Auf Zufallskarten 36×36, wie der Nutzer sie spielt, sind es 390 am Tag in Woche 1 und 140 in Woche 2
(184 Plätze, `arena/finds.py`; am Kassenbuch einer Partie auf 2 Gold genau geprüft). Der Plan gab deshalb bis Tag 4 3.500 Gold für die
Voraussetzungen des City Hall aus und konnte es selbst oft erst an Tag 14 bezahlen. Dazu kam: Wer das stärkere Heer hatte, fiel vom
Kriegsplan (zehn Tage voraus) in den Friedensplan (fünf Wochen voraus) zurück und baute, während der Gegner Truppen kaufte.

| Was | Partien | Ergebnis |
|---|---|---|
| **K42 gegen K40 (die Fassung von 09:39), direkt, frischer Satz rt4 (85000–85023), Kriterium vorab: über 0,55** | 48 | **31 : 17 (0,646 ± 0,125; besser auf 9 Karten, schlechter auf 2; gewonnene Partien im Mittel 9 Tage früher)** |
| K42 gegen FairAI V170 auf SH_S (Startwert 1816) / SH_M (1215), Kriterium: höchstens je eine Niederlage | 6 / 6 | 6 : 0 : 0 / 6 : 0 : 0 |
| Vorstufe B1 (Kriegsplan ohne Ende, ohne die Marschregeln) gegen K40, unberührter Satz rt2 | 48 | 30 : 14 : 4 (0,667 ± 0,105; besser auf 10 Karten, schlechter auf 2) |
| B1 gegen FairAI V170 auf SH_S: **durchgefallen**, deshalb endet der Kriegsplan nach drei Wochen (`smallWarUntil 21`) | 6 | 3 : 2 : 1 |
| B1 gegen K41 (K40 + `leaveTown 1,25` + `siegeFire 2`), rt3 | 46 | 29 : 17 (0,630 ± 0,154) |
| davon Wahrheit über die Funde + Kriegsplan ab Tag 1 (`planFindWeeks`, `smallWar`), rt3 | 46 | 26 : 20 (0,565) |
| `leaveTown 1,25` gegen K40, rt3 | 46 | 26 : 19 : 1 (0,576 ± 0,072) |
| Ende des Kriegsplans und Friedensplan über vier Wochen (B7) gegen B1, rt3 | 46 | 22 : 24 (0,478) |
| Marschregeln (`planForeign`, `handOver`, `uniteDetour`, `warFocus`) gegen B7, rt3 | 46 | 23 : 22 : 1 (0,511 ± 0,125) |
| ohne Gewinn, aus: `homeSafety 4`; `foePriorTable 1` mit `darkGate 8`; `duelLaw`/`duelCap` | 46 / 32 / 36 | 23 : 23 / 16 : 16 / 16 : 20 |

**Was neu im Profil ist** (Anlass und Messung jeweils in `Params.h`):
- `planFindWeeks 1` – der Bauplan rechnet mit dem, was die Karte wirklich hergibt (S und größere Karten getrennt).
- `smallWar 1`, `smallWarUntil 21` – auf kleinen Karten gilt drei Wochen lang der Kriegsplan: Truppen zuerst, 14 Tage voraus,
  Bautage dürfen ausfallen. Danach plant er 28 Tage voraus (`smallDays`, `smallRipe`, `planWait`), außer ein starker Gegner ist nah.
- `planSell 1` – der Plan verkauft Rohstoffe, die kein Gebäude braucht. Von Tag 4 bis 22 lagen im Mittel 3.400 Gold an Holz, Erz und
  seltenen Rohstoffen herum, während Truppen ungekauft blieben.
- `hirePlan 1` – neue Helden nur mit Gold, das der nächste Wachstumstag nicht braucht.
- `siegeEdge 1,15` statt 1,5 – Städte, die bei 1,15 bis 1,5 stehen gelassen wurden, waren wenige Tage später stärker, nicht schwächer.
- `siegeFire 2` – im Belagerungs-Simulator schossen die Türme aufs Katapult statt auf wartende Truppen; Warten schien nichts zu kosten.
- `leaveTown 1,25` – abends verlässt der Hauptheld eine Stadt, die nicht halten wird.
- `planForeign 0,35`, `handOver 0,05`, `uniteDetour 0,15`, `warFocus 0,25` – das Heer bleibt beisammen: Gold in die Truppen, die der
  Hauptheld führen kann; Nebenhelden bringen ihm ihre Truppen; ruft ihn eine Stadt, geht er geradewegs hin. Kein gesicherter Gewinn
  in Partien (0,511), aber sie beheben klare Fehler (siehe unten) und senken die Verluste gegen Wachen bis Tag 14 von 3.140 auf 2.480.

**Befunde:**
- Truppen im Ganzen an Tag 9 / 12 / 16 mit B1: 23.600 / 25.600 / 35.000 gegen 15.500 / 18.600 / 27.400 bei K41 (der Nutzer hatte in
  seiner Partie an Tag 16 36.700). Beim Haupthelden standen davon nur 62 bis 66 %.
- Der Hauptheld war an Tag 8 in 25 % der Partien zu Hause, in 49 % bis Tag 10 gar nicht. In allen 21 Fällen hatten ihn die Truppen dort
  gerufen; erlaubt blieb alles bis zu einem halben Tag daneben, und eine Kette kleiner Schritte führte tagelang weg (`uniteDetour`).
- Nebenhelden trugen an Tag 11 bis 22 1.900 bis 3.100 brauchbare Truppen spazieren (`handOver`).
- Wer die Startstadt des Gegners zuerst nimmt, gewinnt 77 % der Partien, im Mittel 8 bis 16 Tage später (112 von 138 Partien).
- Verweigerte Belagerungen: 270 Plätze; bei 1,15- bis 1,5-facher Stärke gewann die Seite am Ende 71 bis 78 %, das Verhältnis fiel in zwei
  bis fünf Tagen auf 1,05 bis 1,11. Gestellte und protokollierte Belagerungen an dieser Schwelle wurden zu 73 bis 94 % gewonnen.

### K42 gegen alle drei Gegner (27.12. nachmittags, S-Zufallskarten, je 48 Partien)

| Gegner | gewonnen : verloren : offen |
|---|---|
| FairAI V170 | 47 : 1 : 0 |
| Nullkiller2 + BattleAI | 46 : 2 : 0 |
| Nullkiller2 + MMAI | 44 : 2 : 2 |
| zusammen | 137 von 144 |

## 28.12.2026 – Den Haupthelden schützen (Wort des Nutzers, 22:20: erst Stronghold meistern, die Abenteuer-KI gehört dazu)

**Auftrag, Punkt 1:** „Hauptheld schützen: Die Späher ziehen zuerst, und er meidet fast gleich starke Heere." Beides ist gebaut und
gemessen. Bei der zweiten Hälfte ist das Gegenteil richtig: **Wer fast gleich starken Heeren ausweicht, verliert sein Hauptheer häufiger,
nicht seltener.** Er läuft davon, statt zu wachsen, und wird später vom inzwischen klar stärkeren Gegner gestellt.

**Worum es geht:** Zufallskarten 36×36 mit zwei Ebenen, wie der Nutzer sie spielt; Claude AI gegen sich selbst (`rt3`, `rt4`). Jede Seite
verliert bis Tag 28 im Mittel zwei Drittel eines Hauptheeres, neun von zehn davon, wenn sie angegriffen wird; wer sein Hauptheer verliert,
gewinnt 12 % der Partien.

### Mehr Vorsicht: verworfen (gegen K42, dieselben Karten mit beiden Sitzen)

| Was | Partien | Sieganteil |
|---|---|---|
| Gefahr bis 20 statt 13 Felder um einen Helden (`threatRadius 20`) | 32 | 0,375 ± 0,110 |
| ein Held gilt schon ab 0,85-facher Stärke als überlegen (`heroTolerance 0.85`) | 32 | 0,438 ± 0,084 |
| Reichweite des Gegners über den echten Weg (`threatReach 1`) | 32 | 0,578 ± 0,153 (am 25.11. in 144 Partien 0,45) |
| Späher zuerst (`scoutsFirst 1`) | 32 | 0,531 ± 0,189 |
| Nachtlager außer Reichweite aller stärkeren Helden | 22 | 0,545 ± 0,089 |
| das ungesehene Hauptheer des Gegners zählt ab Tag 2 | 21 | 0,400 ± 0,131 |
| alle zusammen | 20 | 0,400 ± 0,196 |

Nachtlager, zweiter Zug des Haupthelden am Tagesende, das Ausfechten jeder Zugfolge im Kampf und das ungesehene Heer sind wieder
ausgebaut; `scoutsFirst` bleibt als Schalter.

### Sichtung S1 (15 Änderungen, jede in jeder Partie auf genau einer Seite; 188 Partien, 94 Paare)

b = Sieganteil 0,5 ± b; Truppen = Zweierlogarithmus des Verhältnisses an Tag 21 (0,49 = das 1,4-Fache der Seite ohne);
verlorene Hauptheere bis Tag 28 auf der Seite mit : ohne; ± = ein Standardfehler.

| Änderung | b | Truppen Tag 21 | Städte Tag 21 | verlorene Hauptheere |
|---|---|---|---|---|
| **`foeShare 0.33`** – fremde Heere im unteren Drittel des gezeigten Bereichs (Tagesschätzung 5 % unter statt 4 % über der Wahrheit) | +0,068 ± 0,027 | +0,35 ± 0,16 | +0,42 ± 0,17 | **87 : 148** |
| **`raceFree 1.15`** – nur ein ebenbürtiges Heer bindet ihn an eine Stadt | +0,065 | +0,49 | +0,53 | 101 : 134 |
| **`dayTrip`** – Behobener Fehler: aus dem Tor und gleich zurück | +0,055 | +0,27 | +0,31 | 104 : 131 |
| **`heroEdge 1.0`** – Angriff ab Gleichstand | +0,055 | +0,22 | +0,20 | 112 : 123 |
| **`strike 1.15`** – ab 1,15-facher Stärke zur Heimat des Gegners | +0,053 | +0,01 | +0,04 | 127 : 108 |
| `scoutsFirst` | +0,030 | +0,06 | +0,18 | 103 : 132 |
| zweiter Zug am Tagesende | +0,022 | −0,02 | +0,04 | 104 : 131 |
| `duelUpper 0.45` | +0,021 | +0,18 | +0,09 | 111 : 124 |
| `leaveTown 1.05` | +0,020 | +0,03 | +0,10 | 124 : 111 |
| `lastStand 0` | +0,005 | +0,08 | +0,13 | 106 : 129 |
| Nachtlager außer Reichweite, ab 0,85-facher Stärke | −0,006 | +0,14 | +0,03 | 113 : 122 |
| Nachtlager, mit durchgespieltem Angriff | −0,010 | −0,06 | 0,00 | 134 : 101 |
| `warFocus 0.6` | −0,025 | −0,08 | −0,04 | 113 : 122 |
| `maxLossShare 0.5` | −0,047 | −0,25 | −0,22 | 126 : 109 |
| ohne Wettlauf um die Stadt (`race 0`) | −0,059 | −0,21 | −0,04 | 133 : 102 |

### Bestätigung P1 (vorab festgelegt 29.12., 00:19: über 0,55 auf einem unberührten Kartensatz)

| Was | Partien | Ergebnis |
|---|---|---|
| **K50 = K42 + die fünf fett gedruckten Änderungen, gegen K42, `rt5`, Startwert 9800** | 46 | **26 : 20 (0,565 ± 0,094; besser auf 4 Karten, schlechter auf 1, auf 18 entschied der Sitz)** |
| K50 gegen FairAI V170 auf S (`rt5`, sechs Karten, Startwert 9810; Kriterium: höchstens eine Niederlage) | 12 | 12 : 0 : 0 |

Das Kriterium ist knapp erfüllt. Der Vorsprung ist deutlich kleiner als die Summe der Einzelwirkungen (+0,29): Alle fünf ziehen in dieselbe
Richtung, und wer schon mutig ist, gewinnt durch noch mehr Mut weniger dazu.

### Der behobene Fehler (`dayTrip`)

Musste der Hauptheld rechtzeitig in einer Stadt zurück sein (Wettlauf, `lastStand`, `fortress`), wuchs der Zug des Tores, je näher er ihm
war: Nach dem ersten Schritt jedes Ausflugs rief es ihn zurück, am Tor begann der nächste. An 99 von 199 solchen Tagen lief er hinaus und
wieder zurück, bis zu sechsmal am Tag. Dazu blieb er, sobald ein stärkerer Held in Sicht war, den ganzen Tag untätig in der Stadt. Jetzt
macht er zuerst alles, wovon er heute zurück ist; der Rückweg wird mit den Kosten des Hinwegs je Feld geschätzt (`wayBack`).

### Punkt 2 (Besatzung in eroberten Städten, Turmfeuer): kleiner Hebel

- Eroberte Städte nimmt fast immer der gegnerische Hauptheld zurück (auf M 44 von 49). Eine Besatzung, die ihn aufhält, wäre das halbe Heer.
- Untätig im Turmfeuer: Vor Citadels und in Partien gegen sich selbst sind 812 von 813 Belagerungen seit K42 in Ordnung (`siegeFire 2`). Vor einer Castle stimmt
  das nicht, siehe den nächsten Abschnitt.

### M, K42 gegen FairAI V170 (Zufallskarten 72×72, `rm1`, Startwert 9500; nach 17 von 48 Partien angehalten)

15 gewonnen, 1 verloren, 1 offen. Truppen an Tag 14 / 28 / 42: 17.000 / 69.000 / 114.000 gegen 13.800 / 51.600 / 84.700; Städte an Tag 42 2,9
gegen 1,0; Heldenstufe 10,4 gegen 9,4. Im Feld gewann unser Hauptheld 20 von 21 Angriffen (verloren einer bei 0,95-facher Stärke), vor den Mauern
13 von 15 (verloren bei 0,96 und 1,33); unter 1,5-facher Stärke kostete eine Burg 52 bis 88 % des Heeres. Der Hauptheld verbringt 47 % der
Tage 1 bis 42 ohne Kampf und ohne Fund, 11 von 41 Tagesmärschen gehen heim, um Truppen zu holen. Die erste neutrale Stadt sieht er an Tag 7
bis 33.

## 29.12.2026 – Vorsprung nutzen und M absichern (Paket K51)

**Auftrag:** Punkt 2 (Vorsprung nutzen: Besatzungen, „nicht untätig im Turmfeuer") und Punkt 3 (M absichern). Dazu das Wort des Nutzers von
01:22: Jede neue Fassung wird nicht nur gegen FairAI geprüft, sondern auch gegen Nullkiller2 + MMAI und Nullkiller2 + BattleAI.

**Vorweg ein Messfehler, behoben 01:25:** Hieß der Gegner „Nullkiller2+…", gab `run_tournament.py` auch unserer Seite die BattleAI statt der
eigenen Kampf-KI. Betroffen waren nur Läufe dieser Nacht; sie sind verworfen. Die Zahlen von K42 (137 von 144) sind richtig gemessen.

### Burgen: unsere Suche wartete im Turmfeuer (`siegeOverrun 0.2`)

Punkt 2 des Auftrags war zu schnell abgehakt. Gegen sich selbst belagert die KI fast nie eine ausgebaute Burg, gegen Nullkiller2 ständig:
K50 verlor dort 7 von 31 Angriffen auf eine Castle, bei 3- bis 10-facher Übermacht. Die eigene Suche rechnet zwei Runden voraus und wartet vor
der Mauer auf einen besseren Augenblick, während die Türme schießen. VCMIs BattleAI schickt alles auf einmal hinein und verliert die Hälfte.
Seitdem spielt sie unsere Truppen, solange die Verteidiger höchstens ein Fünftel unseres Heeres wert sind; darüber bleibt die Suche besser.

| S gegen Nullkiller2 + BattleAI, dieselben 48 Partien (`rt8`, Startwert 9600) | gewonnen : verloren | Angriffe auf eine Castle ab 5-facher Stärke |
|---|---|---|
| K50 | 43 : 5 | 18, davon 3 verloren, Verlust im Mittel 35 % |
| K50 mit Sturmregel (Test B1, vorab festgelegt) | **48 : 0** | 27, keiner verloren, Verlust im Mittel 13 % |

### Fehler, die beim Durchsehen verlorener Partien auffielen

| Schalter | Fehler |
|---|---|
| `homeSteady` | Der bedrohte Hauptheld lief einen Schritt heim und denselben Schritt zurück, tagelang |
| `clearDoors` | Eigene Helden, die abends auf einem Monolith oder Gate stehen, sperren den Weg für alle. Auf M fand der Hauptheld deshalb an 42 Morgen in 28 Partien keinen Weg nach Hause |
| `courierDone` | Kuriere liefen nach der Übergabe tagelang neben dem Haupthelden her |
| `wayChain` | Zwei Späher hintereinander im Pass: keiner konnte ausweichen, der Hauptheld stand |
| `siegeAfter` | Angriff auf eine Burg, obwohl ein Heer, das den Rest schlägt, einen Tag daneben steht |
| `huntDoors` | „Kein Weg zur Stadt des Gegners": Der Weg durch ein unbekanntes Gate oder einen Monolith zählte nicht als Weg |
| `uniteWeek 2` | Vor Wochenbeginn ging der Hauptheld heim, um das neue Wachstum zu holen, obwohl der Bauplan das Gold für das Capitol zurücklegte: 26 von 29 solchen Wegen in Woche 1 brachten weniger als ein Drittel der erwarteten Truppen |

### M gegen FairAI: warum Partien verloren gehen

(Auf den Karten `rm2` 19 gewonnen, 10 verloren, 10 offen nach 39 Partien; auf `rm1` 12 : 3.)

1. **Knappe Angriffe auf eine Castle.** 1.042 protokollierte Belagerungen mit Heeren ab 5.000: Bei 1,15- bis 1,5-facher Stärke fielen
   41 von 42 Citadels (Verlust 46 %), aber nur 8 von 20 Castles (Verlust 83 %); ab 1,5-facher Stärke 45 von 51. In sieben der zehn nicht
   gewonnenen Partien steckt ein solcher Angriff. → `siegeEdgeCastle 1.5`
2. **`strikeDays 3.5`** hält den Hauptheld davon ab, die bekannte Startstadt anzugreifen: Auf M liegt sie im Mittel 4,2 Tage entfernt
   (62 Morgen in 17 von 28 Partien, bei der 1,95-fachen der verlangten Stärke). → `strikeDays 7` auf M
3. **Gestellt vom bekannten stärkeren Gegner.** 35 Hauptheere gingen in 66 M-Partien an einen Angreifer verloren. In 20 Fällen stand er abends
   höchstens 12 Felder entfernt, und wir kannten seine Stärke (Schätzung im Mittel 3 % unter der Wahrheit). Meist lief der Hauptheld
   seit Tagen „nach Hause", quer durch die Reichweite des Gegners. → `safeNights`
4. **Wege.** An den Tagen 15 bis 28 gehen 35 % der Bewegung des Haupthelden nach Hause, um Truppen zu holen (FairAI: 26 %), und noch
   einmal so viel zurück. Ein Drittel dieser Wege wird unterwegs abgebrochen.

### Der Weg zur Startstadt des Gegners (`huntTolls 2`, `uniteHunt`, `homePrior`)

**Ein Fehler, der auch K50 auf S betraf:** Auf dem Weg zur vermuteten Startstadt verglich die KI zwei Wege, einen um alle Wachen herum und einen
durch alle hindurch. War die erste Wache des zweiten Weges zu teuer, hieß es „kein Weg weiter" und drei Tage Pause, auch wenn ein dritter Weg
nur an Wachen vorbeiführte, die nichts kosten (vorhergesagter Verlust 0 bis 16). In 48 von 87 Partien auf S gegen Nullkiller2 kam das
mindestens einmal vor. Mit `huntTolls` wird der Weg geplant wie ein Angriff auf eine bekannte Stadt: Jede Wache hat den Preis ihres Kampfes,
unbekannte Gates und Monolithen zählen als Türen, und die erste Wache, Tür oder unbekannte Stelle auf diesem Weg ist das nächste Ziel.
Stufe 2 nimmt von allen wahrscheinlichen Orten den mit der höchsten Aussicht je Tag Weg; neues Land zählt als Fortschritt.

**`uniteHunt`:** Einen Tag vor der Stadt des Gegners wurde der Hauptheld vier Tage nach Hause gerufen, um Truppen zu holen. Solange er nicht
schwächer ist als der Gegner und die Stadt näher liegt als das eigene Zuhause, bleibt er dabei.

**`homePrior`:** Wo auf einer Zufallskarte für zwei die andere Startstadt liegt, weiß ein erfahrener Spieler ungefähr: 0,3 bis 0,6 Kartenbreiten von
der eigenen, rund ein Sechstel der Breite vom Rand, auf der Ebene und auf dem Boden, die zu ihrer Stadt gehören (gemessen an 162 Karten). Der so
geratene Ort liegt ab Tag 8 auf drei von vier geprüften Karten im Mittel 4 bis 9 Felder neben der wahren Stadt, auf der vierten 14 bis 21.

**Solo-Läufe** (gegen die untätige EmptyAI, M, 43 Tage, rund 170 Partien) taugen nur, um Fehler zu finden: Einzelne Karten streuen um 20 Tage. Und was
dort hilft, kann im Ernstfall schaden: `homePrior` fand die Stadt dort früher, in echten Partien stand der Hauptheld dann mit zu schwachem Heer davor.

### Kuriere ruhten, während der Gegner neu rüstete (`restTowns`)

`restSupply 3` lässt ab Tag 28 keinen Kurier mehr gehen, solange der Hauptheld dreimal so stark ist wie jeder gesehene Held des Gegners. Gezählt
werden aber nur Helden, die wir gesehen und nicht geschlagen haben. Nach einem Sieg wächst das nächste Heer in einer Stadt, die wir nicht sehen.
In 65 Partien auf M galt die Regel an 23 % der Abende ab Tag 28. An vier Fünfteln davon hatte der Gegner noch eine Stadt, sein stärkster Held führte
dann im Mittel 54.500 gegen unsere 88.200, dreifach überlegen waren wir wirklich nur in 22 % der Fälle, und 36.600 Truppen warteten in unseren Städten.
Ab jetzt ruhen Kuriere erst, wenn kein Gegner mehr eine Stadt hat.

### Frühe Kämpfe um einen Black Tower (`bankEarly`)

Auf der M-Karte 91002 griff der Hauptheld in 11 von 11 Partien an Tag 3 oder 4 den roten Drachen eines Black Tower an, für 2.250 Gold und ein kleines
Artefakt: vorhergesagt 26 % des Heeres, verloren 40 bis 50 %. In 17 solchen Kämpfen bis Tag 14 lag der Verlust bei 22 % statt vorhergesagter 13 %. Ursache
und Behebung: „Drachen in der ersten Woche“ weiter unten.

### Hauptheld gegen Hauptheld auf M

189 Schlachten mit mindestens 8.000 auf beiden Seiten (71 Partien gegen FairAI), nach dem wahren Verhältnis der Stärke:

| Wir greifen an bei | Schlachten | gewonnen | eigener Verlust |
|---|---|---|---|
| unter 1,0 | 12 | 17 % | 80 % |
| 1,0 bis 1,2 | 16 | 75 % | 62 % |
| 1,2 bis 1,6 | 23 | 96 % | 39 % |
| ab 1,6 | 82 | 99 % | 9 % |

Mittelgroße Heere (15.000 bis 80.000), die wir angreifen, sind im Mittel 10 bis 15 % stärker als geschätzt (`foeShare 0.33`); deshalb geschehen die zwölf
Angriffe unter 1,0 überhaupt.

### Vergleich f4 auf M gegen FairAI (`rm2`, Startwert 9700, 47 Partien, alle mit den Änderungen oben)

32 gewonnen, 2 verloren, 13 offen: Sieganteil 0,82. Auf denselben Startplätzen (0, 3, 4, 7, je 32 Partien) 0,750 statt 0,594 im Vergleich davor.
Verlorene Hauptheere: 5 in 43 Partien (0,12 je Partie), vorher 35 in 66 (0,53); FairAI verlor 1,23 je Partie. Das ist vor allem das Nachtlager
(`safeNights`). Acht Fassungen spielten dieselben Karten, sieben weitere Änderungen waren darin je zur Hälfte an und aus (± = ein Standardfehler):

| Änderung | Sieganteil | eigene Truppen an Tag 28 | Folge |
|---|---|---|---|
| Wachen vor unbekanntem Land als Auswege (`exits`) | −0,13 ± 0,13 | −12 % ± 5 % | entfernt |
| Nächstes Heer des Gegners nach einem Sieg kleiner geschätzt, Ziele nach Nähe zur Hauptstadt (`foe`) | +0,03 | −10 % ± 5 % | entfernt |
| Lohnende Umwege auf dem Weg zu den Truppen (`uniteBudget`) | −0,13 ± 0,13 | −5 % ± 5 % | offen, Schalter aus |
| Startstadt des Gegners aus der Lage der eigenen geraten (`homePrior`, `uniteHunt`) | +0,03 | −6 % ± 5 % | offen, Schalter aus |
| Truppen erst holen, wenn es sich lohnt (`uniteCalm`) | +0,03 | +1 % (Tag 42: +13 % ± 9 %) | offen, Schalter aus |
| Reichweite der gegnerischen Helden aus beobachteten Wegen (`nightReach 4`) | +0,03 | −9 % ± 5 % | Schalter bleibt aus |
| Helden auch dann anheuern, wenn das Gold für Truppen gebraucht wird (`hirePlan 0`) | +0,03 | −7 % ± 5 % | es bleibt bei 1 |

Ins Profil kommen für M und größer (Abschnitt `sizes`): `strikeDays 7`, `safeNights 1.1`.

### Aus den Prüfungen: was noch behoben wurde und was nicht

* **Ohne eigene Stadt sammelt der Hauptheld nicht mehr ein** (`townless`, k51_nk2b_s/30): Nach dem Verlust der einzigen Stadt hat er sieben Tage. An Tag 5
  stand er mit 17.222 zwei Felder vor der Stadt des Gegners (11.642), aber die Regel „was unbewacht in der Nähe liegt, wird zuerst genommen" leerte seine
  Zielliste. Übrig blieb die Suche nach der Stadt über unbekanntes Land, und die führte ihn drei Tage lang zwischen zwei Feldern vor dem Tor hin und her.
* **Kleine Heere vor einer Castle: keine Änderung.** In k51_nk2b_s/37 stand an Tag 12 ein Heer von 26.227 mit nur 1.691 Lebenspunkten (Moral −2) elf Runden
  vor einer Castle mit 7.591 Verteidigern und wurde von den Türmen erschossen. Die Vermutung, kleine Heere sollten auch bei mehr als einem Fünftel
  Verteidigern stürmen, hielt nicht: 36 echte Belagerungen, auf 1.000 bis 2.000 Lebenspunkte verkleinert und mit gleichen Würfeln nachgespielt, kosteten
  im Sturm 60 % des Heeres (72 % gewonnen), mit der eigenen Suche 48 % (92 % gewonnen). Dieselbe Belagerung noch einmal gespielt wurde gewonnen.
* **Der Hauptheld floh aus Schlachten, die nicht verloren waren** (`siegeFlee 0.6`, seit K40; behoben in der letzten Fassung n37). Die Regel „eine verlorene
  Belagerung verlassen, um den Helden zu retten" rechnete zweimal falsch: Jeder Stack, von dem noch eine einzige Kreatur lebte, zählte in seiner
  Anfangsstärke, und Angriff und Verteidigung der beiden Helden zählten gar nicht. In 95 geprüften Partien gegen FairAI (24 S, 71 M) verließ er zwölf Belagerungen, und
  gerade die großen zu Unrecht: k51_fair_m/8 an Tag 49, 95 und 119 (119.000, 215.000 und 206.000 Truppen gegen 155.000, 265.000 und 329.000, nach Heldenwerten
  1,2 bis 1,4 zu 1 für uns), k51_fair_s/10 an Tag 66 (85.000 im ersten Zug), f4 an Tag 73 (76.000 übrig gegen 55.000). Jedes Mal war das Hauptheer weg und
  der Gegner fast unversehrt. Gegen Nullkiller2 auf S kam es in 144 Partien einmal vor, und dort zu Recht. Nachgestellt (56 echte Belagerungen mit ähnlich starken
  Heeren, ohne Flucht gespielt): Wo die berichtigte Rechnung am Anfang mindestens Gleichstand sieht, wurden 49 von 50 gewonnen; von denen, die unter 0,6 fielen,
  keine von dreien. Die Schwelle bleibt. Auf M (k51_fair_m, 20 Partien) waren alle vier verlorenen eigenen Angriffe
  mit mindestens 15.000 auf beiden Seiten solche Fluchten; die übrigen 38 hat er gewonnen. **Folge für später:** `siegeEdgeCastle 1.5` stammt aus Belagerungen,
  in denen diese Fluchten mitzählten. Nachgestellt fielen 13 von 14 Castles schon bei 0,8- bis 1,4-facher Stärke (nach dieser Rechnung, die Mauern mitgezählt); die Schwelle gehört neu gemessen.

### Prüfung der fertigen Fassung (Ziele vorab festgelegt 05:29, 06:17 und 06:33, Karten unberührt, beide Sitze, höchstens 140 Tage)

| Gegner | Karten | Partien | gewonnen : verloren : offen | Ziel |
|---|---|---|---|---|
| Nullkiller2 + BattleAI | S, `rt7`, Startwert 9607 | 48 | 44 : 4 : 0 | mindestens 44 |
| Nullkiller2 + MMAI | S, `rt7`, Startwert 9607 | 48 | 47 : 1 : 0 | mindestens 42 |
| Nullkiller2 + BattleAI | S, `rt9`, Startwert 9609 | 48 | 47 : 1 : 0 | mindestens 44 |
| FairAI V170 | S, `rt9`, Startwert 9609 | 24 | 22 : 1 : 1 | höchstens 2 verloren |
| FairAI V170 | M, `rm3`, Startwert 9703 | 24 | 21 : 1 : 2 | Sieganteil mindestens 0,70 |
| Nullkiller2 + BattleAI | M, `rm3`, Startwert 9703 | 24 | 23 : 1 : 0 | mindestens 21 gewonnen |
| Nullkiller2 + MMAI | M, `rm3`, Startwert 9703 | 24 | 24 : 0 : 0 | mindestens 20 gewonnen |
| Nullkiller2 + BattleAI | S mit Straßen, `rs1`, Startwert 9900 | 46 | 44 : 2 : 0 | (Vergleichswert) |
| FairAI V170 | S mit Straßen, `rs1`, Startwert 9900 | 24 | 24 : 0 : 0 | (Vergleichswert) |

Welche Fassung was spielte: Die ersten beiden Läufe hatten den Abschnitt für M und die Korrektur „ohne eigene Stadt" noch nicht; auf sechs S-Partien spielt die
fertige Fassung Zug für Zug wie sie, und mit ausgeschalteten Neuerungen wie K50. Die Berichtigung der Flucht (06:35) kam nach den S-Läufen und nach M gegen
FairAI. Sie wirkt nur in Partien, in denen unser Held eine Belagerung verlässt; deshalb wurden genau diese mit der fertigen Fassung noch einmal gespielt. Auf S wurde aus einer
der beiden Niederlagen gegen FairAI eine offene Partie, auf M ging eine der drei offenen Partien verloren (Partie 8, Tag 114), sonst blieb jedes Ergebnis gleich. Die Tabelle
zeigt den Stand der fertigen Fassung. FairAI spielt als Gegner mit den Grundwerten ihres Codes (V170). Alle Ziele sind erreicht, der Abschnitt `sizes` bleibt.
Auf M fällt der Sieg im Median an Tag 55 (FairAI), 61 (MMAI) und 68 (BattleAI), auf S an Tag 12 bis 14.

## 29.12.2026 vormittags – Straßen und späte Ausbreitung (Vorarbeit für K52)

### Alle bisherigen Zufallskarten der Arena hatten keine Straßen

`genmaps` schaltete keine Straßenart ein; die Lobby von VCMI tut das von sich aus (dirt, gravel, cobblestone), und so spielt der Nutzer. Alle Karten bis einschließlich
`rt9` und `rm3` haben deshalb kein einziges Straßenfeld. Neue Karten entstehen mit `genmaps --roads` (Grundwert aus, damit alte Karten wiederholbar bleiben): `rs1`, `rs3` (S),
`rs2`, `rs4` (M), `rs5` (L). K51 spielt auf Karten mit Straßen so gut wie ohne (`rs1`: 44 : 2 gegen Nullkiller2 + BattleAI, 24 : 0 gegen FairAI).

**Was Straßen verraten** (Kartengenerator nachgelesen, auf 47 Karten nachgemessen): Von der Stadt jeder Region führt eine Straße zu jedem bewachten Übergang, Gate und Monolith,
hinter dem eine weitere Region mit Stadt liegt; Wachen vor Schätzen stehen nie an einer Straße. Wer eine Wache, ein Gate oder einen Monolith an einer Straße sieht, sieht also den Weg zur nächsten
Stadt. Von jeder Startstadt erreichen die Straßen alle neutralen Städte und den Gegner:

| Vorlage 2SM4d | S | M |
|---|---|---|
| nächste Stadt | 20 Felder, 2,4 Wachen, zusammen 8.050 wert | 40 Felder, 2,8 Wachen, 11.000 |
| zweite Stadt | 34 Felder, 24.000 | 46 Felder, 19.000 |
| Startstadt des Gegners | 24 Felder, 71.000 | 50 Felder, 74.500 |

### Warum Partien auf M sechzig Tage dauern

Beide Seiten breiten sich spät aus: An Tag 14 haben wir 1,7 Städte, an Tag 28 2,5, die dritte erst an Tag 29 (Median), obwohl drei neutrale Städte nur 36 bis 43 Felder entfernt hinter zwei bis drei
schwachen Wachen liegen. In Woche 1 verbringt der Hauptheld die Hälfte seiner Bewegung mit dem Einsammeln unbewachter Dinge. Und nach der ersten Stadt des Gegners sucht er im Mittel noch
20 Tage lang nach den übrigen.

### Die Vorlagen der Lobby (`mkpool.py`)

Ohne feste Vorlage zieht die Lobby für zwei Spieler und zwei Ebenen auf S aus 27, auf M aus 43 und auf L aus 31 Vorlagen. Die früheren Kartensätze (`rt*`, `rm*`, `rs1` bis `rs5`) stammen alle aus
einer einzigen, 2SM4d. Je eine Karte aus jeder Vorlage: `rsx` (S, 99001 bis 99027), `rmx` (M, 92000 bis 92042), `rlx` (L, 93000 bis 93030).

Wo Städte liegen (gleiche Karten, W = Kartenbreite): die nächste Stadt auf derselben Ebene nie näher als 0,20 W, im Median 0,40 bis 0,50 W; 60 bis 68 % der neutralen Städte unter der Erde;
Startstädte von Oberflächen-Fraktionen immer an der Oberfläche, 0,33 bis 0,62 W auseinander. Vereinzelt mauert der Generator eine Startstadt ein (rt3 83007, rt5 86011, rsx 99020 in einer ersten Fassung).

### Was Suche und Wege des Haupthelden bremste (Partien auf M und L, Tag für Tag durchgesehen)

| Befund | Schalter |
|---|---|
| Wachen, Gates und Monolithen an einer Straße führen zur nächsten Stadt | `roadSigns 0.5`, `roadLoss 0.2`, `roadDay 1`, `roadWeek 0.5` |
| Eine Wache zählte als Ausweg nach dem Nebel hinter ihr. Auf L schlug der Hauptheld mit 70.000 in zehn Tagen elf Wachen, jede öffnete 6 bis 11 Felder. Jetzt nach der Chance, dass sie weiterführt: Straße, offenes Land dahinter, nichts zum Aufheben, ringsum Nebel | `wayChance 1` |
| Was hinter mehreren Wachen liegt, bekam die falsche gutgeschrieben (Umwege nicht geprüft) | `trueBar 1` |
| Ein schon benutztes Subterranean Gate galt weiter als unerforscht, weil beide Enden an derselben Stelle liegen (8 von 100 Tagen auf M und L) | `gateMark 2` |
| 66 von 158 Wachen auf L wurden nur geschlagen, weil sie im Ring um eine eigene Stadt standen, die meisten vor einer Nische | `ringChance 0.2` |
| Kurz vor dem Ziel nach Hause gerufen, um neue Truppen zu holen | `uniteStay 4`, `uniteStayNear 1`, `uniteFront 1.5` |
| Truppen in der Stadt schalteten die Suche ab (jeder vierte Tag auf M und L) | `readyCalled 1`, seit 29.12. abends nur auf L |
| Fünf Tage auf Kuriere gewartet, um 3 % weniger zu verlieren | `awaitWorth 1`, seit 29.12. abends nur auf L |
| Ein Artefakt im Wert von 15.000 abgegeben und ihm dann sechs von zwölf Tagen hinterhergelaufen | `artKeep 1` |
| Aussichtstürme zählten höchstens 6.000, zeigen auf M aber ein Zehntel der Karte | `towerView 1` |
| Umwege zu Lernorten wurden in Luftlinie gemessen | `realDetour 1`, `meetDetour 0.3` |
| Die Vermutung, wo der Gegner wohnt, lag an jedem dritten Tag unter der Erde | `guessPrior 0.5` |
| Bauplan auf M mit dem Horizont der kleinen Karten, Verkauf brachliegender Rohstoffe auch dort: Truppen an Tag 10 +66 %, an Tag 14 +16 %, danach gleich; Städte an Tag 28 4,0 statt 3,0 | `planSell 2`, `planDays 28`, `planRipe 21` (seit dem Mittag 42 und 42, siehe unten) |

Ohne Gewinn geprüft und wieder ausgebaut: Späher auf der Fährte des Gegners, zusätzliche Späher, Kuriere als Zugpferd, Suche nach dem wahrscheinlichsten Ort (`homePrior`, auf L schädlich mit der damals falschen Annahme, siehe unten), Vorschau
auf Land hinter mehreren Wachen, früheres oder teureres Suchen (`searchEarly 0.10`, `searchDay 8`), Vorrang der Stadtwerte, längerer Atem des Bauplans.

### Karten der Größe L (16 Lobby-Vorlagen allein auf der Karte, erste echte Partien)

- Türen: Auf 101 Zufallskarten, eine je Lobby-Vorlage, sind 93 bis 98 % der 932 Paare aus Monolithen oder Gates an beiden Enden bewacht, keines nur an einem. Die stärkere Wache ist im Median 1,17-mal so stark
  wie die schwächere (90 % unter 1,44). Bisher zählte nur die Wache vor der Tür: Karte 93001, Tag 3, erst 13 % des Heeres, hinter dem Monolithen noch einmal 39 %. `farGuard 1` rechnet beide (`arena`-Karten, `doorguards.py`).
- Auskundschaften: In Woche 1 bis 3 gingen 87, 55 und 91 % der Schritte des Haupthelden ins Aufdecken von Land, das Späher erreichen. `mainExplore 0.3` zählt solches Land für ihn nur zu einem Teil, solange Späher da sind.
- Mehr Späher (`scouts 4`, `heroesByWork 0`, `hirePlan 0`, `heroGoldReserve 0`): an Tag 14 15 statt 11 % der Karte gesehen, gleich viele Truppen an Tag 14 bis 35. Gold liegt ab Woche 4 brach (Einnahmen 52.000 bis 56.000 je Woche,
  Zuwachs 24.000 bis 28.000).
- Truppen unterwegs: an Tag 22 bis 28 trugen Kuriere im Mittel 53 % dessen, was der Hauptheld führt; 37 von 72 Lieferungen dauerten 5 bis 12 Tage (`chase.py`).
- Zweites Heer: `handOver` galt auch für den zweiten Anführer, er lief zum Haupthelden, statt zu kämpfen (behoben). Ohne Grenze schadet es: Karte 93001 gegen Nullkiller2, beide Fassungen mit 136.000 bis 140.000 Truppen an Tag 35,
  der Hauptheld führt mit drei Nebenheeren 59.000, ohne 116.000; das Hauptheer des Gegners zählt an Tag 39 106.000. Auch auf eines begrenzt (`secondMost`, `secondLoad`, `uniteReach`, `secondAhead`) halfen sie nicht; ausgebaut.

### Zahl hinter „20 bis 49" (`guardNumbers`)

Die Lobby-Karten setzen starke Kreaturen in kleinen, schwache in großen Zahlen: „20 bis 49" sind bei starken meist 20 bis 25, bei schwachen eher 40. Die Mitte der Spanne überschätzt starke Wachen um 30 % und mehr.
Aus der Verteilung der Wachenwerte und den in früheren Wochen gezeigten Spannen schätzt `ObservedArmy::narrow` die Zahl; die wahre Zahl liest niemand.

### Belagerungen (`siegeModel 3`, `siegeMost 0.5`)

Neu angepasst an 174 Belagerungen einer Castle und 48 einer Citadel aus Partien und nachgestellten Kämpfen. Entscheidend ist die Stärke von Fliegern und Mauerschützen geteilt durch die der Verteidiger: ab 1,5 kostet eine Castle 18 bis 31 %,
unter 0,5 über 60 % und oft das Heer. Eine Stadt mit Mauern, die mehr als die Hälfte des Heeres kosten würde, ist kein Ziel mehr. Sturm statt eigener Suche: bei 30 echten Belagerungen mit kleinen Heeren eigene Suche 30 von 30 gewonnen
(Verlust 0,256), Sturm immer 28 von 30 (0,287); `siegeOverrun 0.2` bleibt.

Berichtigt (Stand n91): Bei fast leeren Städten rechnete die Formel mit mindestens zweieinhalb Runden Turmfeuer. 49 echte Belagerungen einer Castle mit höchstens 2 % Verteidigern und einem kleinen Heer: vorhergesagt 58 % Verlust,
tatsächlich 7 %, und `siegeMost` strich die Stadt. In zwei Partien stand die Startstadt des Gegners so mehrere Tage offen (283 gegen 23.322). Die Dauer zählt jetzt mal (Verteidiger / 10 % unserer Stärke) hoch 0,75;
über 1.179 Belagerungen fällt der mittlere Fehler von 0,17 auf 0,11, zu Unrecht gestrichen würde noch eine statt 28.

**Die Grenze `siegeMost 0.5` hält den Haupthelden auch von der letzten Stadt fern (geprüft und verworfen: `siegeLast 0.7`, `homePinned`).** In 30 von 80 S-Partien der Stände n91 und n92 (Gegner meist mit 50 % mehr Einkommen und Wachstum) gab es Tage, an denen nur diese Grenze eine Belagerung verhinderte (`refused.py`), in der Hälfte davon war es die einzige bekannte Stadt des Gegners.
Beispiel rsx-Partie 4 (`tb`): Tag 11, die Hauptschlacht vor der Startstadt des Gegners ist gewonnen (18.299 vernichtet), in der Stadt stehen 3.809; unser Hauptheld (12.167) irrt sechs Tage umher und geht heim, an Tag 24 hat der Gegner 53.000, die Partie geht verloren.
Was die Vorhersage über 0,5 wert ist (`siegerisk.py`, 841 belagerte Castles, 338 Citadels): bei einer Castle 17 von 22 gewonnen (0,5 bis 0,6 zehn von zwölf), bei einer Citadel 7 von 11, alle vier darunter mit weniger als 1.000 Gesundheit.
Mit der einzigen Stadt verliert der Gegner, wovon sein nächstes Heer kommt; `siegeLast 0.7` erlaubte dort mehr. Für den Marsch zur Stadt verlangt `siegeEdgeCastle 1.5` ohnehin, dass die Vorhersage bei einem Drittel Verteidigern unter etwa 0,6 bleibt.

`homePinned`: Steht ein gegnerischer Held in seiner Stadt und unser stärkerer Hauptheld höchstens 12 Felder davor, hielt er zu Hause keine Truppen mehr zurück (`keepHome`). Dieselbe Partie: 5.500, später 12.300 warteten zu Hause wegen eines Helden mit 4.500, den der Hauptheld eingeschlossen hatte. Selten (4 von 133 Partien).
Beides zusammen brachte in 208 Partien nichts (0,000 ± 0,059, siehe „Drei Regeln für S“) und ist wieder ausgebaut.

### Behobene Fehler, die auch in K51 stecken

- Tritt im Zug der KI ein interner Fehler auf, blieb die Partie stehen. Jetzt endet der Zug (ohne Schalter). In 36 durchgesehenen Partien mit K51 kam es nicht vor.
- Ohne eigene Stadt ging der Hauptheld zwischen zwei Zielen hin und her, bis die sieben Tage um waren (4 von 260 Partien auf S verloren): `townless 3`, `desperateDay 4`.
- Er trat für einen Späher mit 130 zur Seite und blieb zwei Felder vor der einzigen, offenen Stadt des Gegners stehen: `duelTown 1`.
- Er marschierte in Woche 1 mit halbem Heer auf die Heimat des Gegners: `huntEarly 0.75`.
- Gesehene Gegner waren vergessen, sobald sie aus dem Blick gingen: `vanished 2`.
- `swapLast 1`: Ein Held muss eine Truppe behalten. War das Heer des Haupthelden mit sieben Truppen voll und hatte der andere Held nur eine, wurde sie deshalb nie übergeben, auch wenn sie stärker war als die schwächste des Haupthelden; ein Tausch lässt beiden eine. Beispiel rsx-Partie 0, Tag 11: 10 Ogres (4.352) neben einem Haupthelden mit 6 Dwarves (830) unter seinen sieben Truppen, 16 % seines Heeres; an Tag 14 verlor er die Schlacht um diese Größenordnung.
  In 19 von 1.186 Truppenberichten (122 S-Partien) stand so ein Held mit mindestens 15 % des Hauptheeres daneben; wie oft der Bewertung wegen gar kein Kurier losging, ist nicht gezählt.

### Belagerungen nach Heeresgröße, Sturm gegen eigene Suche

436 Belagerungen einer Citadel oder Castle mit mindestens doppelter Übermacht aus 520 S-Partien: 24 kosteten mehr als das halbe Heer, 5 gingen verloren. Der Verlust hängt weniger an der Übermacht als an der Gesamtgesundheit
unseres Heeres (viele kleine Heere stehen zu lange unter den Türmen):

| Gesundheit unseres Heeres | Citadel | Castle |
|---|---|---|
| 600 bis 1.000 | 0,23 | – |
| 1.000 bis 1.500 | 0,25 | 0,24 (3 von 31 verloren) |
| 1.500 bis 2.500 | 0,17 | 0,22 |
| 2.500 bis 5.000 | 0,09 | 0,13 |
| darüber | 0,03 | 0,09 |

Die 34 teuersten (mindestens 40 % Verlust) noch einmal nachgestellt (`k6`, Startwert 7001, Mittel der Verluste): eigene Suche 0,507 (91 % gewonnen), `siegeApproach 1` 0,482 (±0,033, kein gesicherter Gewinn), `siegeFinish 8` 0,550,
`siegeStorm 2` 0,556, `siegeStall 1` 0,608, `siegeCommit 3` 0,612, `siegeStorm 1` 0,656, Sturm immer 0,640. Auch auf 28 gewöhnlichen Castle-Belagerungen (`k5`) verliert die eigene Suche weniger: 0,223 gegen 0,270. Es bleibt bei der eigenen Suche.

`useTactics 2` (Aufstellung mit Tactics auch gegen Fernkämpfer): 32 von 63 nachgestellten Kämpfen gewonnen gegen 35 von 64 mit `useTactics 1`, kein Gewinn.

### Nach einer gewonnenen Hauptschlacht (`foeBeaten 1`)

Von Tag 5 bis 35 zählt das Hauptheer des Gegners mindestens so viel, wie es an diesem Tag üblich ist, solange es niemand gesehen hat. Das galt auch, wenn wir es gerade geschlagen hatten (nur zwei Wochen Pause nach einem Entscheidungssieg).
`foeBeaten` zieht die geschlagenen Heere vom üblichen Wert ab. An den fünf Tagen nach 15 solchen Siegen gegen den stärkeren Gegner war das stärkste Heer in Wahrheit 18.100, 21.000, 31.400, 44.900 und 55.700; angenommen wurden 14.500 bis 44.300.
Gegen den gewöhnlichen Gegner ist die Annahme vorsichtig: 13.200 bis 16.400, in Wahrheit 2.100 bis 11.000.

### S: Hauptheld jagt einen Späher, während ein Heer vor der Stadt steht (`raceDuel 1`)

Die Regel `race` bindet den Haupthelden an eine bedrohte Stadt; jedes Ziel, von dem er nicht rechtzeitig zurück ist, fällt weg. Nur ein Angriff auf einen gegnerischen Helden (`duel`) war davon ausgenommen, denn er wird erst nach der
Zielsuche bestimmt. Beispiel rsx-Partie 33 (Karte 99019, blau), Tag 5: Gretchin mit 14.079 steht 0,4 Tage vor unserer einzigen Stadt, der Hauptheld (15.537) läuft 0,8 Tage weit zu einem Späher mit 130. Die Stadt fällt; drei von sechs Partien auf
dieser Karte gingen so verloren. In 375 S-Partien kam das an 95 Tagen vor, in jedem fünften Fall fehlte am Tag danach eine Stadt. `raceDuel` lässt den Angriff nur zu, wenn der Hauptheld danach noch rechtzeitig in der Stadt ist (oder der
Angegriffene selbst das Heer ist, das kommt).

### L: Suche nach der letzten Stadt (`signTowns 1`)

Wo der Gegner wohnt, schließt die KI aus den Stellen, an denen seine Helden aus dem Nebel kommen, und aus seinen Minen. Ist die Startstadt gefallen, zeigen diese Spuren weiter dorthin: Karte 93003, Startstadt (46 88 0) an Tag 57 genommen, die letzte
Stadt lag bei (87 79 0); von Tag 58 bis 73 lief der Hauptheld zwischen x 7 und 35 hin und her. `signTowns` rechnet für jede Spur, wie gut eine Stadt, die wir kennen oder kannten, sie erklärt, verglichen mit einer weiteren Stadt irgendwo
im Nebel, und zählt sie nur zu dem Teil, der übrig bleibt. Auch die Wahl der Ebene und der Anreiz beim Erkunden gehen dann nicht mehr nach der alten Heimat.

Güte der Vermutung auf L (22 Partien, 739 Tage, Heimat noch unbekannt): Gewicht der Spuren 2 bis 3: richtige Ebene und höchstens 20 Felder daneben 74 %, 4 bis 6: 67 %, über 10: 36 % (dann meist, weil weitere Städte des Gegners Spuren liefern).

### Verluste gegen Wachen, neu geeicht (`lossFit 0.5`)

8.481 Kämpfe des Haupthelden gegen Wachen: Wachen unter der Hälfte unserer Stärke kosteten 0,6-mal so viel wie vorhergesagt, gleich starke 1,75-mal. Der Held sucht sich eben die Wachen aus, die in der Vorhersage zu gut aussehen.
`lossFit` rechnet den Anteil als 0,5 × Stärkeverhältnis × Wurzel(Vorhersage + 0,006): mittlerer Fehler 0,061 statt 0,070 (5.932 Kämpfe mit der Spanne, die auf der Karte steht), in jeder Heeresgröße und Woche besser.

### Hauptheld und Besatzung halten die Stadt zusammen (`raceJoint 0.8`)

249 S-Partien: Die einzige Stadt wurde an 36 Tagen in 21 Partien aufgegeben („cannot be held"), obwohl der Hauptheld hinter den Mauern und die Besatzung zusammen stärker waren als der Angreifer; 8 dieser 21 Partien wurden gewonnen.
`raceJoint` zählt beide zusammen; bei der einzigen Stadt genügen 80 % der Stärke des Angreifers, sonst gleiche Stärke.

### Was eine Stadt wert ist

648 S-Partien, logistische Rechnung des Ausgangs aus dem Stand an Tag 7 bis 28 (`worth.py`): Heer (Logarithmus des Verhältnisses) 2 bis 4,4, Einkommen 1,2 bis 2,4, Zahl der Städte 0 (± 0,25). Eine neutrale Stadt wiegt über ihr Einkommen rund 18 %
des Heeres auf, eine des Gegners rund 38 %. Anlass: rsx-Partie 15, Tag 12: 17.400 gegen 5.151 in einer neutralen Castle, 67 % verloren, danach nahm das unversehrte Heer des Gegners alles zurück. Eine eigene Grenze für den Preis neutraler Städte (`siegeFree`) wurde gebaut, aber nicht gebraucht: `siegeMost` gilt für alle.

### Lange S-Partien gehen an der Wirtschaft verloren (`planHall 1`)

473 S-Partien gegen den gewöhnlichen Nullkiller2, Mittelwerte unser Wert : seiner:

| | Tag 14 Truppen | Einkommen | Tag 21 Truppen | Einkommen | Tag 24 Truppen |
|---|---|---|---|---|---|
| gewonnen bis Tag 21 (241) | 26,6k : 7,1k | 2,7k : 1,7k | | | |
| gewonnen Tag 22 bis 35 (116) | 27,2k : 10,2k | 2,5k : 2,7k | 42,6k : 15,5k | 4,3k : 3,1k | 61,7k : 20,8k |
| verloren nach Tag 35 (26) | 23,2k : 15,0k | 2,1k : 4,1k | 33,5k : 32,1k | 2,4k : 6,0k | 45,5k : 57,9k |

Der Kriegsplan (`smallWar 1`, 14 Tage voraus) setzt bis Tag 21 fast alles auf Truppen; Nullkiller2 kauft erst ab Tag 16 und hat dann das Capitol. Wer bis Tag 17 nicht gewonnen hat, wird überholt.

Dazu kam ein Rechenfehler, seit es den Bauplan gibt (26.12.2026): Die Village Hall steht von Anfang an, kommt in der Liste der baubaren Gebäude nicht vor, und ihre 500 Gold am Tag fehlten im Plan, bei drei Städten 1.500 am Tag. `planHall 1` zählt sie.
Labor (`lab/planbase3.cpp`, Stände aus S-Partien, jeden Tag neu geplant, 6.000 Versuche je Tag), Truppen in Tausend:

| ab Tag 1 | Tag 7 | 10 | 14 | 17 | 21 | 24 | 28 | 35 |
|---|---|---|---|---|---|---|---|---|
| wie bisher | 11,1 | 20,1 | 21,7 | 32,7 | 33,0 | 44,3 | 44,4 | 55,9 |
| richtig gerechnet | 12,4 | 21,7 | 24,8 | 34,9 | 36,8 | 47,4 | 49,0 | 60,1 |
| 28 Tage voraus, reif ab 14 | 11,1 | 20,8 | 23,1 | 34,7 | 37,2 | 48,9 | 51,5 | 66,8 |
| 28 Tage voraus, reif ab 21 | 8,9 | 15,3 | 18,2 | 24,8 | 34,8 | 52,4 | 65,0 | 95,2 |
| 35 Tage voraus, reif ab 28 | 6,1 | 6,7 | 15,4 | 30,9 | 37,2 | 58,9 | 71,2 | 104,6 |

Die letzte Zeile ist ungefähr das, was Nullkiller2 tut (Tag 16 15k, Tag 24 46k, Tag 28 66k).
Partien ohne Weg zum Gegner an Tag 10 endeten im Median an Tag 24 (89 Partien, 36 % nach Tag 28), mit Weg an Tag 17 (14 %).

### Wo der Gegner wohnt: die Annahme stimmte nur für eine Vorlage (`guessPrior`, `guessGate 12`, `homePrior`)

Ist die Startstadt des Gegners unbekannt, schätzt die KI ihre Lage aus Spuren (wo seine Helden aus dem Nebel kommen, seine Minen) und daraus, wo Startstädte auf Zufallskarten liegen. Zwei Fehler steckten darin:

1. **Abstand der Startstädte.** Die Annahme (0,33 bis 0,57 Kartenbreiten, darüber fast nie) stammte von 162 Karten der einen Vorlage 2SM4d. Auf den 97 Karten der Lobby-Vorlagen liegt der Median bei 0,57 bis 0,61, ein Viertel
   über 0,67 (S) bis 0,83 (L), das Äußerste bei 1,17. Gemessen in Nats je Karte gegenüber „überall gleich wahrscheinlich": die alte Annahme +0,33 auf S, −0,33 auf M, −0,50 auf L, also auf M und L schlechter als gar keine.
   Neu angepasst (`homefit.py`, über Karten kreuzgeprüft): +1,00, +1,18 und +0,64. Beispiel: rlx-Partie 11 (Karte 93005, Startstädte 0,97 Breiten auseinander), die Heimat an Tag 107 noch nicht gefunden, die Vermutung stets 60 bis 90 Felder daneben.
2. **Ebene.** Eine Stronghold startet nie unter der Erde (194 von 194 Startstädten oben). Nullkiller2s Helden sind auf S aber ab Tag 8 zu 46 % der Tage unter der Erde (`foeroam.py`), und eine Spur dort verteilte ihr Gewicht nur dort. Ohne `guessPrior`
   lag die Vermutung auf S an 41 bis 66 % der Tage auf der falschen Ebene, mit ihm noch an 22 bis 36 %. Beispiel: rsx-Partie 13, Vermutung (26 20 1), Heimat (26 19 0), genau darüber; gefunden erst an Tag 17.
   `guessGate` rechnet eine Spur auf der anderen Ebene durch ein noch unbekanntes Gate: Luftlinie plus 12 Felder.

Dichte der Helden von Nullkiller2 nach Abstand von ihrer Heimat: auf S fällt sie auf 9 bis 12 Feldern um den Faktor e, auf L bis Tag 42 auf rund 15, danach auf rund 40. Der Kern exp(−Felder/14) bleibt, auf M und L zählt ein Zehntel mit exp(−Felder/(0,42 Breiten)).

### Vom Fund der Heimat bis zu ihr (`strikeFresh 1`; Marschregeln verworfen)

101 S-Partien (rsx, neuere Fassungen): Die Heimat des Gegners war in 89 bekannt und wurde in 82 erreicht, im Median 6, im Mittel 8,1 Tage später (bis 2 Tage 22-mal, 3 bis 5 19-mal, 6 bis 10 18-mal, über 10 23-mal, nie 7-mal). Das Fenster dafür sind die Tage 8 bis 16: Nullkiller2 kauft seine Truppen erst ab Tag 16.
An Tagen, an denen der Hauptheld 1,3-mal so stark war wie der stärkste bekannte Held des Gegners, ging er nur in 29 bis 35 % der Zeit zur Heimat, sonst 16 % in eigene und freie Städte (Truppen holen), 13,5 % in andere Städte des Gegners, 11 % in Wachen.

**Fehler (auch in K51): der veraltete Marsch.** `strikeHome` merkt sich die Stadt und die kürzeste Entfernung bisher; kommt der Hauptheld drei Tage lang nicht näher, wird der Angriff bis Tag +3 verschoben. Der Eintrag wurde nie erneuert: Hatte der Held die Stadt inzwischen genommen oder war er seit Tagen anderswo unterwegs,
galt der alte kürzeste Abstand weiter, und der neue Marsch fiel sofort unter „kommt der Stadt nicht näher". 26-mal in 21 von 95 Partien, an 15 dieser Tage war er gar nicht auf dem Weg gewesen. `strikeFresh 1`: Eine Stadt, die er seither nahm oder am Vortag nicht ansteuerte, ist ein neuer Marsch.
Die Zeile „strike - not yet: <Grund>" nennt einmal am Tag, was einen Angriff aufhält (Auswertung `whynot.py`).

### Drei Regeln für S gegen einen stärkeren Gegner (Reihe t95: 52 Partien je Fassung, alle Lobby-Vorlagen, Nullkiller2 + BattleAI mit 50 % mehr Einkommen und Wachstum)

Halber Versuchsplan, jede Regel in der Hälfte der vier Fassungen; Wirkung auf den Sieganteil, ± ein Standardfehler:

| Regel | Wirkung | Entscheidung |
|---|---|---|
| Marsch ohne Umkehr (`strikeHeart 1`, `strikeHold 1`, `strikeFetch 1.3`, `strikeDuel 0.25`, `foeBeaten 1`) | 0,000 ± 0,052 | die vier Schalter (seit K40 aus) ausgebaut |
| Letzte Stadt des Gegners darf mehr kosten, eingeschlossener Held hält nichts zurück (`siegeLast 0.7`, `homePinned`) | 0,000 ± 0,059 | ausgebaut |
| Wirtschaft zuerst, bis jemand den Gegner sieht (`warMeet 1`, 35 Tage voraus) | −0,020 ± 0,059, Siege 3 bis 4 Tage später | nur auf geschlossenen Karten sinnvoll, siehe unten |

Die vier Fassungen gewannen 39 : 13 (keine der drei Regeln), 38 : 13, 39 : 12 und 38 : 14. K51 stand gegen denselben Gegner bei 21 : 19.

### Nach einer gewonnenen Belagerung ging niemand in die Stadt (`enterTown 1`)

Wer in VCMI eine verteidigte Stadt nimmt, steht nach der Schlacht noch vor dem Tor. Unser Hauptheld rechnete damit nicht und zog weiter: Er kaufte in
der eroberten Stadt nichts und ließ niemanden zurück. In S-Partien (Reihen s92, s94, s95, s97, Gegner mit 50 % mehr Einkommen und Wachstum) standen 179 von
198 eroberten Städten in der folgenden Nacht leer, 69 davon gehörten binnen drei Tagen wieder dem Gegner. In 20 von 55 geprüften Fällen genügte ihm dafür
ein Späher mit weniger als 1.000 Truppenwert; danach kostete dieselbe Burg erneut mehrere Tausend. Die Regel vom 28.12. (`raiderGuard`, `towerGuard`:
im Durchgang die billigsten Truppen dalassen) kam gar nicht erst an die Reihe. Seit K52 geht der Sieger sofort hinein, kauft ein und lässt nach einer
Eroberung vom Gegner mindestens 1.500 oder ein Zwölftel seines Heeres da. Der Fehler steckt auch in K51.

Nachgetragen am 29.12. um 15:50 UTC: Das Mindestmaß galt zuerst nur für erstürmte Städte. Läuft der Held ohne Kampf in eine leere Stadt des Gegners, steht er
schon darin, und die Regel merkte sich den Tag nicht. In den Reihen t95, t96 und t99 waren das 61 Städte. Blieb jemand da, holte der Gegner 11 von 49 binnen
drei Tagen zurück, sonst 9 von 12. Seither zählt jede Stadt, die eben noch dem Gegner gehörte.

### Drachen in der ersten Woche (`forecastReach 1`, `bankEarly 0.2`)

Verschiedene Kämpfe um bewachte Gebäude auf S (467 Partien, Vorhersage und wirklicher Verlust als Anteil am Heer):

| Wachen | Tage | Kämpfe | vorhergesagt | wirklich |
|---|---|---|---|---|
| Drachen (Black Tower) | 1–7 | 19 | 0,20 | 0,41 |
| Drachen (Black Tower) | 8–14 | 5 | 0,09 | 0,17 |
| Drachen (Black Tower) | ab 15 | 7 | 0,10 | 0,10 |
| alle anderen | 1–14 | 110 | 0,10 | 0,07 |
| alle anderen | ab 15 | 150 | 0,05 | 0,03 |

Die Vorhersage kannte den Feueratem nicht, der auch die Einheit hinter dem Ziel trifft; `forecastReach` lehrt sie ihn (Beispiel Tag 3, goldener Drache:
0,27 wird 0,35, verloren gingen 0,53). Weil auch das kleine Heere noch zu gut wegkommen lässt, darf ein Drache den Haupthelden in den ersten zwei Wochen
höchstens ein Fünftel des Heeres kosten. Der Turm läuft nicht weg. Vier Karten bis Tag 8 mit beiden Regeln gespielt: Wer an Tag 3 oder 4 umkehrte, führte bis
zum Wochenwechsel 14.000 bis 16.000 statt 8.000 bis 9.000 und an Tag 9 ebenso viel wie nach dem Kampf, trotz 2.250 bis 3.500 Gold weniger.

Beide Korrekturen (`enterTown`, `forecastReach` mit `bankEarly`) zusammen in ganzen Partien (Reihe t96, 52 Partien, Nullkiller2 + BattleAI mit 50 % mehr Einkommen und
Wachstum): 40 : 12, ohne sie 39 : 13 (t95); auf 8 Karten besser, auf 6 schlechter. Kein messbarer Gewinn an Siegen, aber auch kein Schaden; sie bleiben, weil sie Fehler beheben.

### Der Hauptheld nimmt den dritten Helden mit, bevor er die Stadt verlässt (`hireFirst 2`)

Nullkiller2 führt an Tag 2 alle Truppen in einer Hand (Median 12.700), unser Hauptheld 6.000 bis 10.000: Die Truppen des Helden, den die Taverne an Tag 1
und 2 hergibt, standen in der Stadt, wenn er schon unterwegs war. In 22 von 558 S-Partien wurde er bis Tag 5 geschlagen, die Hälfte davon ging verloren,
darunter alle vier Niederlagen auf offenen Karten gegen den gewöhnlichen Nullkiller2. Mit `hireFirst 2` geht an Tag 1 und 2 zuerst der Held aus der Besatzung
hinaus, der nächste wird sofort angeworben, übergibt im Tor seine Truppen, und erst dann bricht der Hauptheld auf.

Reihe h98: 52 Kartenpaare auf rsx, Nullkiller2 + BattleAI mit 50 % mehr Einkommen und Wachstum, neun Tage, sonst gleiche Werte:

| | ohne | mit | Unterschied |
|---|---|---|---|
| Heer des Haupthelden Tag 2 | 10.000 | 12.300 | +2.200 ± 300 |
| Heer des Haupthelden Tag 3 | 9.600 | 11.900 | +2.300 ± 400 |
| Heer des Haupthelden Tag 5 | 10.200 | 11.100 | +900 ± 400 |
| Truppen aller Helden Tag 7 | 11.600 | 12.100 | +500 ± 400 |
| Minen Tag 7 | 3,0 | 3,5 | +0,5 ± 0,2 |
| gewonnen bis Tag 9 | 7 | 12 | |
| verloren bis Tag 9 | 2 | 0 | |
| Hauptheer bis Tag 9 mehr als halbiert | 6 | 3 | |

Gegen den gewöhnlichen Nullkiller2 auf den sechs Kartenplätzen mit frühem Überfall (rsx 26, 27, 40, 41, 44, 45; Startwerte 9905 bis 9907): mit und ohne die
Regel 17 : 1, aber das Hauptheer wurde bis Tag 5 in 0 statt 4 von 18 Partien geschlagen.

Auf M bleibt es aus: Dort kostete es allein auf der Karte bis Tag 7 rund 1.000 Truppen, und ein Gegner steht so früh nicht vor der Tür.

### Geschlossene Karten: Wirtschaft zuerst, bis jemand den Gegner sieht (`warMeet`, verworfen)

Alle Partien der Fassungen n83 bis n92 auf rsx nach Karten getrennt: Auf zwei der 27 S-Vorlagen (99004 = 2SM2a, 99006 = 2SM2b) steht auf dem billigsten Weg zwischen den Startstädten eine Wache von 27.180 bzw. 25.536 (`homeway.py`), auf allen anderen höchstens 13.832.
Gegen den gewöhnlichen Nullkiller2: offene Karten 100 : 4, geschlossene 38 : 8. Die vier Niederlagen auf offenen Karten fielen auf zwei Karten (99023 und 99025), alle vor Tag 9: Dort überrannte der vereinte Gegner den Haupthelden an Tag 2 bis 4.

Auf den geschlossenen liegt der erste Kontakt (Stadt des Gegners bekannt oder Held gesehen, `contact.py`) im Median an Tag 24, auf offenen Karten an Tag 10 (ein Viertel bis Tag 4, alle bis Tag 14).
Der Kriegsplan (`smallWar`, 14 Tage voraus) bleibt bis Tag 21 bei 2.000 Gold am Tag, während Nullkiller2 an Tag 5 bis 6 die City Hall und an Tag 12 bis 13 das Capitol hat. Idee: bis zum ersten Kontakt 35 Tage vorausplanen.

Geprüft auf den vier Partien dieser Karten mit drei Startwerten (kd1 bis kd3, Nullkiller2 + BattleAI mit 50 % mehr Einkommen und Wachstum):

| Fassung | gewonnen : verloren |
|---|---|
| Truppen zuerst wie bisher | 7 : 5 |
| Wirtschaft zuerst von Tag 1 bis zum Kontakt | 6 : 6 |
| Truppen in der ersten Woche, dann Wirtschaft bis zum Kontakt | 4 : 8 |

Auf allen Karten (t95) kostete die Regel nichts an Siegen, aber drei bis vier Tage. Verlangt war ein klarer Gewinn auf den geschlossenen Karten; den gibt es nicht, der Schalter ist ausgebaut.
In Woche 2 führen wir dort doppelt so viele Truppen wie der Gegner (Tag 10: 27.000 bis 33.000 gegen 13.000 bis 16.000), kommen aber an der Wache nicht vorbei: Gegen 25 War Mammoths verliert ein Heer von 26.700 im Simulator.
Ab Tag 16 kauft der Gegner alles auf einmal und steht an Tag 24 bei 60.000 bis 100.000.

### Vorprüfung des Kandidaten (Stände `k52`, `k52b`, `k52c`)

Das fertige Profil ohne Werte von außen, rsx/rmx/rlx mit Straßen, Startwert 9900. Diese Karten dienten auch der Entwicklung; sie prüfen auf Fehler, nicht auf Spielstärke.

| Größe | Gegner | Partien | gewonnen : verloren (offen) | Sieg im Median |
|---|---|---|---|---|
| S | Nullkiller2 + BattleAI, 50 % mehr Einkommen und Wachstum | 52 | 42 : 10 (K51 21 : 19 auf 40) | Tag 16 |
| S, nur geschlossene Karten (Startwerte 9901 bis 9903) | Nullkiller2 + BattleAI | 12 | 11 : 0 (1) | Tag 27 |
| S | FairAI | 26 | 25 : 1 | Tag 17 |
| S | Nullkiller2 + MMAI | 26 | 26 : 0 | Tag 16 |
| S | Claude AI mit dem Profil von K51 | 52 | 30 : 22 | Tag 18 |
| L | Nullkiller2 + BattleAI | 5 | 4 : 0 (1 nach einer Stunde Rechenzeit) | Tag 59 |

Drei Funde daraus:

- **Leer übernommene Städte** (`k52b`): siehe oben bei `enterTown`.
- **Alles auf eine Karte bei Gleichstand** (`k52c`, `siegeFort 1.2`): Gegen FairAI auf 99016 griff der Hauptheld an Tag 3 die einzige Stadt des Gegners an, 15.394 gegen 15.049
  mit Mauern, und verlor das ganze Heer. Die einzige Stadt eines Gegners zählt seit `finish` so viel wie die Partie, die Hürde war aber nur Gleichstand. 161 solche Belagerungen in 405
  Partien (`lastworth.py`): Vorsprung unter 10 % eine von vier gewonnen, darüber 156 von 157. Städte mit Fort ohne Türme und einem Helden darin (`fortedge.py`): bei 1,0- bis 1,2-facher
  Feldstärke sechs von neun gewonnen, Verlust 63 %, ab 1,2 alle 23. Ein Fort zählt darum jetzt ein Fünftel statt ein Zehntel.
- **Die unentschiedene Partie** (kq3, geschlossene Karte 99004, Rot): Der Hauptheld brach an Tag 22 bis 36 drei Türen auf und fand den Gegner erst, als der doppelt so stark war. Danach stand der
  Gegner 90 Tage vor unserer letzten Stadt, ohne sie anzugreifen.

### Was Mauern und der erste Schlag wert sind (`wallsWorth`, `wallsNow`)

Anlass: 52 Partien der neuen Werte gegen K51 selbst (d99, rsx, Startwert 9900) gingen nur 30 : 22 aus. K51 greift den Haupthelden an, was Nullkiller2 kaum tut (40 Angriffe auf ein Heer von
6.000 und mehr in 52 Partien, gegen Nullkiller2 14 in 78). Vierzehnmal stand der Hauptheld dabei in einer Stadt von uns, die er für haltbar hielt, und verlor alle vierzehn. Tests nur gegen
Nullkiller2 verdecken das; darum spielt jede neue Fassung jetzt auch gegen die vorige.

**Was entscheidet** (`firstclash.py`): Wer das erste Treffen zweier Heere ab 5.000 gewinnt, gewinnt 93 % der Partien, wer es verliert, 6 %. Der Angreifer gewinnt es (wir griffen 28-mal an, 25 Siege;
wurden 23-mal angegriffen, 3 Siege). Gab ein Hauptheld die Stadt auf, um das Heer zu retten, ging die Partie in 95 von 95 Fällen verloren.

**Mauern** (`wallset.py`, `wallfit.py`): 68 Heldenkämpfe dieser Partien (beide Heere ab 5.000, Verhältnis 0,6 bis 1,7) nachgestellt, einmal im Feld und einmal vor einer Stadt des Verteidigers mit
Fort, Citadel und Castle, je zwei Würfelreihen, beide Seiten mit unserer Kampf-KI. Zusammen 654 Kämpfe.

| Verteidiger steht | Angreifer gewinnt die Hälfte bei | bisher gerechnet |
|---|---|---|
| im Feld | 0,84-facher Stärke | 1,0 |
| hinter einem Fort | 0,83 | 1,3 |
| hinter einer Citadel | 1,42 | 1,25 |
| hinter einem Castle | 2,03 | 1,25 |

Gegen kleine Heere sind die Türme mehr wert als gegen große, weil sie jede Runde gleich viel schießen: Citadel 1,5 bis 1,6 bis 13.000, 1,15 ab 45.000; Castle 2 und mehr, 1,7 ab 45.000. Echte
Belagerungen großer Heere (50.000 bis 230.000) vor einem Castle mit Held: ab 1,1-facher Stärke gewonnen. `wallsWorth` rechnet so. `wallsNow` baut Citadel oder Castle am selben Tag, wenn das Heer des
Gegners morgen vor dem Tor stehen kann und der Hauptheld die Stadt nur damit hält. (Die erste Fassung baute schon bei 1,9 Tagen Abstand; das Gold fehlte dann im Heer.)

**Der erste Schlag** (`duelOdds`, `duelLast`, verworfen und ausgebaut): Die 0,84 im Feld verführen dazu, bei fast gleicher Stärke immer zuerst anzugreifen. Sie gilt aber nur für Kämpfe, zu denen es
wirklich kam, also für die, vor denen die durchgespielte Schlacht einen Sieg sah. Dieselben 68 Paare auf feste Verhältnisse gebracht (`wallscale.py`, 425 Kämpfe): Der Angreifer gewinnt bei 0,70
4 %, bei 0,85 12 %, bei 1,0 41 %, bei 1,15 76 %, bei 1,35 alle. Was die Schlachtvorhersage dazu sagt (`fcinfo.py`):

| Stärke des Angreifers | Vorhersage: gewinnt | Vorhersage: verliert |
|---|---|---|
| 0,80 bis 0,95 | 55 % von 11 | 9 % von 65 |
| 0,95 bis 1,08 | 62 % von 63 | 20 % von 54 |
| 1,08 bis 1,25 | 91 % von 47 | 27 % von 15 |

Die Vorhersage trennt also besser als das Verhältnis allein, und am besten sind beide zusammen: Chance = 1/(1 + e^(0,41 − 5,82·ln(Verhältnis) − 3,98·Vorsprung)), Vorsprung = was die Vorhersage uns lässt,
weniger was sie dem Gegner lässt, geteilt durch das größere Heer. Danach richtet sich der Hauptheld beim Angriff seit `heroDuel 2`. Offen für K53: dieselbe Rechnung für die Nacht, also ob der Gegner
uns schlagen würde, wenn er angreift; heute zählt dort nur das Verhältnis.

**Ergebnis** (`e06`, dieselben 52 Partien gegen K51): 34 : 18 statt 30 : 22. Vier Partien werden gewonnen statt verloren (rsx 4, 8, 11, 45), keine geht dafür verloren. Ein Heer von uns ab 5.000 wurde
15-mal statt 26-mal in einer eigenen Stadt angegriffen; gehalten hat es weiterhin keine. Beide Regeln stehen im Profil.

### Was der Hauptheld für einen Abstecher aufschob, blieb den ganzen Tag gesperrt (`detourBack`)

Ein Fehler, der auch in K51 steckt. `antiOscillation` verbietet dem Hauptheld für den Rest des Tages jedes Ziel, das er für ein anderes aufgegeben hat, damit er nicht zwischen zwei gleich guten Zielen
hin- und herläuft. Das Verbot blieb aber auch stehen, wenn er das andere Ziel erreicht hatte. In 16 S-Partien (`banback.py`) nahm er 23-mal unterwegs eine Mine, eine Bank oder einen Haufen mit, lief danach
in eine andere Richtung und kehrte am nächsten Morgen zum gesperrten Ziel um.

Beispiel (rsx 6, Tag 10, gegen K51): Die Wache vor dem Ausweg, bis zu 73.000 wert, wurde für eine Drachenbank in 0,3 Tagen Entfernung aufgeschoben. Danach lief der Hauptheld nach Hause und kam zwei
Tage später wieder; die Partie ging verloren. Mit `detourBack 1` fällt das Verbot, sobald er hat, wofür er abbog (das Ziel ist genommen, er steht darauf, oder das unbekannte Land ist aufgedeckt).

**Ergebnis** (`e07`, dieselben 52 Partien gegen K51): 33 : 19, ohne die Änderung 34 : 18 (zwei gewonnen statt verloren, drei umgekehrt). An den Siegen ist nichts zu messen; als behobener Fehler steht die
Änderung trotzdem im Profil.

### Was heute an Truppen da ist, zählt mehr (`planFront`, verworfen)

Der Bauplan zählt die Truppen aller Städte je Tag, 14 Tage voraus, und wird jeden Tag neu gesucht. Dabei schob er auf: In 17 von 92 S-Partien gegen K51 lagen an Tag 8 mindestens 40 Holz und Erz herum,
während Truppen für 1.000 Gold und mehr ungekauft blieben (`idle2.py`). Am deutlichsten war es in einer verlorenen Partie (rsx 42, drei Städte gegen eine): Rohstoffe für 10.400 Gold lagen an Tag 15 im
Lager, Truppen für 7.245 Gold blieben stehen. Der Plan wollte in einer Woche verkaufen, dann mit drei Marketplaces und besserem Kurs, und wollte das am nächsten Tag wieder erst in einer Woche.
Mehr Versuche je Suche helfen nicht (24.000 und 96.000 statt 6.000: der einzelne Plan wird 4 bis 6 % besser, Tag für Tag weitergespielt bleiben 1 bis 2 %).

Dazu kennt er den Aufbruch des Haupthelden nicht: Was an Tag 2 gekauft wird, sieht der erst Tage später. In 60 % der Partien stellte er an Tag 1 die Town Hall und an Tag 2 das Cliff Nest (`dayone.py`, 52
Partien gegen K51):

| Heer des Haupthelden | Tag 2 | Tag 3 | Tag 4 | Tag 5 | Tag 6 | Partien gewonnen |
|---|---|---|---|---|---|---|
| Cliff Nest zuerst | 14.139 | 13.645 | 12.238 | 11.547 | 10.573 | 65 % von 20 |
| Town Hall zuerst | 10.913 | 10.815 | 10.196 | 9.892 | 9.088 | 52 % von 31 |

Mit `planFront` zählt das Heer des heutigen Tages so viele Tage mehr, wenn der Hauptheld heute Truppen holt: an Tagen, die er in einer Stadt von uns beginnt, und an den ersten beiden Tagen jeder Woche (nur im
Kriegsplan auf S). Außerdem probiert die Suche einen Marketplace in jeder Stadt sofort. Nachgerechnet im Labor (`planrolltries2.cpp`, 75 gespeicherte Spielstände der Tage 1 bis 8, jeden Tag neu
geplant bis Tag 23, Truppen gegenüber dem alten Plan in Prozent, mit Standardfehler):

| Gewicht | Tag 4 | Tag 8 | Tag 9 | Tag 12 | Tag 15 | Tag 19 | Tag 22 |
|---|---|---|---|---|---|---|---|
| 3, jeden Tag | +7,2 ± 2,8 | +3,4 ± 1,2 | +2,2 ± 1,0 | +1,7 ± 0,9 | +1,4 ± 1,1 | +0,3 ± 0,7 | +1,5 ± 0,9 |
| 20, jeden Tag | +7,6 ± 2,8 | +6,0 ± 1,3 | +4,0 ± 1,1 | +3,0 ± 0,9 | +2,3 ± 1,1 | +2,2 ± 0,8 | +2,2 ± 1,0 |
| 40, jeden Tag | +10,3 ± 3,0 | +5,7 ± 1,4 | +3,9 ± 1,2 | +3,6 ± 1,0 | +0,8 ± 1,3 | +1,3 ± 1,2 | −0,9 ± 1,4 |
| 160, jeden Tag | +9,7 ± 3,0 | +4,0 ± 1,4 | +1,8 ± 1,1 | +1,7 ± 1,0 | −3,2 ± 1,1 | −0,8 ± 1,1 | −4,6 ± 1,2 |
| 20, nur Wochenanfang | +4,6 ± 2,9 | +5,5 ± 1,3 | +3,1 ± 1,0 | +0,6 ± 0,8 | +2,8 ± 0,9 | +0,3 ± 0,7 | +2,2 ± 1,0 |
| **40, nur Wochenanfang** | +3,4 ± 2,9 | +6,3 ± 1,3 | +3,9 ± 1,0 | +1,3 ± 0,8 | +3,2 ± 1,0 | +0,8 ± 0,8 | +2,8 ± 1,1 |
| 160, nur Wochenanfang | +2,9 ± 2,5 | +6,8 ± 1,3 | +4,4 ± 1,0 | +1,3 ± 0,8 | +3,4 ± 1,0 | +0,7 ± 0,8 | +2,2 ± 1,0 |

Das Gewicht an jedem Tag bringt mehr Truppen in der Mitte der Woche, aber die liegen dann in der Stadt: In den ersten Partien damit (`c20`) standen an Tag 4 3.000 statt 1.300 in der Garnison, der Hauptheld
führte nicht mehr, und die Town Hall kam drei Tage später. Der Marketplace in jeder Stadt als Ausgangspunkt bringt allein nichts bis Tag 16 und 2,6 ± 0,8 % an Tag 22. Auf M, mit dem Plan über 42 Tage,
kostet schon ein Gewicht von 3 ab Tag 22 8 % der Truppen; dort blieb es von Anfang an aus.

**In echten Partien kein Gewinn** (e13, `c40` gegen `d6`, dieselben 52 S-Partien gegen K51, rsx, Startwert 9900): 29 : 23 statt 33 : 19 (sechs gewonnen statt verloren, zehn umgekehrt).

| Tag | 2 | 3 | 4 | 5 | 7 | 8 | 10 | 14 |
|---|---|---|---|---|---|---|---|---|
| Hauptheld mit `planFront 40` | 13.854 | 12.838 | 11.706 | 10.209 | 8.991 | 9.775 | 17.624 | 17.518 |
| ohne | 12.188 | 11.963 | 11.166 | 10.630 | 10.157 | 11.145 | 18.742 | 16.683 |
| Einkommen mit / ohne | 632 / 930 | 1.185 / 1.262 | 1.320 / 1.387 | 1.492 / 1.482 | 1.452 / 1.552 | 1.470 / 1.545 | 1.539 / 1.663 | 2.127 / 1.879 |

Der Vorsprung vom zweiten Tag ist am fünften weg: Der Hauptheld verliert ihn an Wachen und im ersten Treffen, und die Town Hall fehlt. Der Schalter bleibt aus.

### Am ersten Tag der Woche zu Hause (zwei Fassungen geprüft, beide verworfen)

An Tag 8 wächst in den Städten so viel nach, dass sich das Heer des Haupthelden fast verdoppelt. 193 verschiedene S-Partien gegen K51 (`fetchday.py`), in denen beide Haupthelden an Tag 7 noch 5.000 und mehr führten,
nach dem Tag, an dem unserer diese Truppen abholte:

| Tag | 7 | 8 | 9 | 10 | 11 und später |
|---|---|---|---|---|---|
| Partien | 6 | 121 | 36 | 17 | 13 |
| gewonnen | 5 | 88 (73 %) | 19 (53 %) | 10 (59 %) | 9 |

Wer vor dem Gegner da ist, gewinnt 37 von 48, am selben Tag 59 von 87, nach ihm 27 von 49. Zwei Dinge halten den Haupthelden auf, beide auch in K51:

1. **Der Ruf nach Hause geht am selben Tag wieder verloren** (`uniteWeek 3`, ausgebaut). Was an Tag 8 zu kaufen sein wird, rechnet die Regel aus dem Gold von heute. e07 d6/20: An Tag 7 wird er für 6.076 gerufen, die Stadt
   baut eine Citadel, das Gold ist weg, und er geht einem Monolithen nach, weg von zu Hause. An Tag 8 verkauft die Stadt herumliegende Rohstoffe für 6.095 Gold und kauft Truppen für 9.460; er holt sie an Tag 9.
   `uniteWeek 3` nahm stattdessen, was der Bauplan für diesen Tag vorsieht, der die Verkäufe mitrechnet. Er kam damit früher nach Hause, gewann aber nicht öfter: 29 : 23 statt 33 : 19 auf denselben 52 Partien.
2. **Zu spät gerufen** (`uniteFrom 5`, ausgebaut). Die Regel beginnt an Tag 7; in den Partien, in denen er zu spät kam, stand er da meist noch 1,9 bis 2,9 Tage entfernt (`latefetch.py`). Mit `uniteFrom 5` brach er von Tag 5 an
   auf, sobald der Weg so lang ist wie die Zeit bis zum Wochenwechsel: 27 : 19 nach 46 Partien, die Fassung ohne sie lag auf denselben bei 30 : 16.

Die Zahlen der Tabelle zeigen also einen Zusammenhang, keine Ursache: Wer an Tag 8 zu Hause ist, dem ging es meist schon vorher gut.

### Woche 1 gegen einen Gegner, der selbst angreift (29.12. abends)

Das erste Treffen zweier Heere über 5.000 entscheidet 93 % der Partien. Gegen K51 fällt es in 15 von 52 S-Partien schon bis Tag 9 (`earlyloss.py`, `clashplace.py`, Fassung `d6`, rsx, Startwert 9900):

| | Partien |
|---|---|
| unser Hauptheer an Tag 3 bis 6 geschlagen | 8 (5, 9, 23, 26, 27, 28, 29, 53), davon 7 verloren |
| K51s Hauptheer an Tag 3 bis 6 geschlagen | 3 (22, 44, 47) |

Näher an der Startstadt des Gegners als an unserer gewinnen wir 2 von 8 ersten Treffen, näher an unserer 7 von 10, dazwischen 2 von 3: Wer zu Hause steht, hat die Truppen aus den neuen Dwellings schon bei sich, wer
marschiert ist, hat sie in der Garnison liegen. Vier Ursachen stehen in den Logs, alle auch in K51:

1. **Auf S vergisst die KI einen Gegner, sobald er außer Sicht ist** (`vanished -1`; auf M und L 2). Partie 26: An Tag 3 flieht der Hauptheld vor 13.894, an Tag 4 geht er bis auf fünf Felder vor die Stadt desselben Gegners
   zurück („known threat 434") und wird geschlagen.
2. **Ein Heer, das niemand gesehen hat, zählt bis Tag 4 als null**, und die Suche nach der Heimat des Gegners beginnt an Tag 2 (`baseHuntDay`). Partien 5, 28 und 29; in 27 steht der Hauptheld an Tag 2 mit 15.394 vor der Stadt
   des Gegners, der 15.982 hat.
3. **Viele kleine Wachen**: Vier bis sechs Wachen, die „einen Weg öffnen" (Wert 40.000 bis 88.000 Gold), kosten bis Tag 4 7 bis 22 % des Heeres (5: aus 15.247 werden 11.937).
4. **Truppen, die zurückbleiben**: Partie 9: K51 kommt an Tag 3 zu unserer Stadt, während 4.145 in Garnisonen liegen. Partie 29: beide Seiten haben 12.300, bei K51 stehen alle im Heer, bei uns 3.081 in der Stadt.

**Versuch dazu** (Reihe e20, `fe.py`): sieben Änderungen auf einmal in einem Plan aus acht, später zwölf Fassungen, rsx mit neuem Startwert, abgebrochen an Tag 17; der Rest der Partie ist nach dem Verhältnis aller Truppen
geschätzt (Steigung und Lage aus 274 ganzen Partien). Wirkung auf die Siegchance nach 178 Partien, in Punkten:

| Änderung | alle | Startstädte bis 45 Felder | weiter |
|---|---|---|---|
| ohne die Straßenregel (`roadSigns 0`, wie K51) | −27 ± 6 | −26 ± 7 | −25 ± 11 |
| Straßen noch stärker (`roadSigns 1`, `roadLoss 0.3`, `roadScout 0.5`) | −5 ± 5 | 0 ± 7 | −10 ± 7 |
| `vanished 2` (Gegner außer Sicht bleibt eine Gefahr) | +2 ± 4 | +1 ± 6 | +2 ± 6 |
| `foeWeek 0.8`, `foeJoin 1` (Wochenwuchs des Gegners) | +1 ± 4 | 0 ± 6 | +1 ± 6 |
| höchstens 10 und 15 % des Heeres je Woche für Wege und Straßen | +1 ± 4 | −4 ± 6 | +7 ± 6 |
| Suche nach der Heimat des Gegners erst ab Tag 5 | −1 ± 4 | −3 ± 6 | 0 ± 6 |
| `townAmbush 1` (vor Städten des Gegners mit seinem Hauptheer rechnen) | +4 ± 4 | +2 ± 6 | +6 ± 6 |
| Verluste 2,5-mal so teuer | +2 ± 4 | +2 ± 6 | +3 ± 6 |

Die Straßenregel ist also das Beste an K52, auch bei nahen Städten; gegen die frühen Niederlagen hilft keine der Vorsichtsregeln messbar. In den verlorenen frühen Treffen hatte unser Held bis dahin im Mittel 2.300 Truppen an Wachen
verloren, der von K51 500; dieser Rückstand ist fast genau der Unterschied der beiden Heere beim Treffen, aber was er dafür bekommt (an Tag 5 1,7 Städte gegen 1,1 und 1.490 Gold am Tag gegen 1.070), wiegt mehr.

Zuletzt spielten zwei Fassungen auf neuen Zufallswerten (Startwert 9902) je 52 ganze Partien gegen K51: die bisherige Fassung `d6` 30 : 22, dieselbe mit `vanished 2`, `foeWeek 0.8`, `foeJoin 1` und `fitLimit 0.35` (`s2`) 28 : 24. Die
Regel stand vorher fest: nur bei mindestens so vielen Siegen. S spielt deshalb ohne die drei ersten Ergänzungen; `fitLimit` bleibt, es stellt nur eine alte Grenze wieder her. Mit Startwert 9900 (33 : 19) steht `d6` gegen K51 bei 63 : 41.

### Nahe Startstädte sind der offene Punkt auf S (29.12. abends)

Alle Fassungen von K52 gegen K51 auf rsx (`nearstart.py`, 716 Partien der Reihen e01 bis e19; viele davon sind Wiederholungen derselben 52 Lagen, die Zahl der unabhängigen Fälle ist also viel kleiner), nach der Weglänge zwischen
den beiden Startstädten:

| Weg zwischen den Startstädten | Partien | gewonnen |
|---|---|---|
| bis 30 Felder | 85 | 49 % |
| 31 bis 45 | 322 | 57 % |
| 46 bis 80 | 265 | 73 % |
| über 80 | 44 | 73 % |

Bei nahen Städten treffen sich die Haupthelden in den ersten sechs Tagen, bevor Straßen, zweite Stadt und Bauplan wirken; dann ist K52 nicht besser als K51. Sechs der 52 Lagen hat keine Fassung je gewonnen (9, 27, 28, 29, 36, 50).
In vier davon gewinnt K52 dafür den anderen Sitz, die Karte bevorzugt also eine Seite; nur 99017 (28 und 29, Städte 21 Felder auseinander) geht von beiden Sitzen verloren. Dort steht unser Hauptheld am Abend von Tag 2 oder 3 mit
9.800 bis 10.800 in der Kartenmitte, sieben Felder vor einem Hauptheer von 12.000 bis 13.900, das er nicht gesehen hat, und wird angegriffen: Zwei Wachen haben 1.200 bis 1.450 Truppen gekostet, weitere 1.344 liegen neu gekauft
in der Stadt.

Hinweis für K53, noch kein Beweis: Cliff Nest als erstes Gebäude brachte bei höchstens 30 Feldern 29 ± 15 Punkte mehr Siege (27 Partien in sieben Lagen), bei 31 bis 45 Feldern 3 ± 10, darüber −2 ± 10. An Tag 1 weiß die KI nur
nicht, wie nah der Gegner wohnt.

### Sehr starke Wachen: die alte Obergrenze galt nicht mehr (`fitLimit 0.35`)

`lossFit` halbiert den Verlust, den die durchgespielte Schlacht für eine Wache vorhersagt (im Mittel richtig, siehe oben). Die Grenze `maxLossShare 0.35`, ab der der Hauptheld eine Wache stehen lässt, war aber für den
ungekürzten Wert gemacht. Seit `lossFit` nahm er also Kämpfe an, die K51 abgelehnt hätte. Alle 2.273 verschiedenen Wachenkämpfe unseres Hauptheeres aus 750 S-Partien (`dearfights.py`, `dearfit.py`):

- Der gekürzte Wert stimmt überall, außer wo die Schlacht 60 % Verlust und mehr vorhersagt: 14 Kämpfe, für 0,23 gehalten, wirklich 0,33 ± 0,055.
- Partien mit einem solchen Kampf wurden zu 32 % gewonnen, dieselben Lagen ohne ihn zu 76 % (`dearwin.py`, 19 Partien).

`fitLimit` legt die Grenze wieder an den ungekürzten Wert an. Geprüft in den elf Lagen, in denen `d6` einen Kampf über 0,25 angenommen hatte (Reihe e23, gegen K51): `d6` 5 von 11 gewonnen, `fitLimit 0.35` 5, `fitLimit 0.25` 5. Die
schlechten Kämpfe waren also Folge einer schlechten Lage, nicht ihre Ursache. Übernommen ist 0,35, weil es nur die alte Grenze wiederherstellt.

### Der Gegner am ersten Tag der Woche (`foeWeek 0.8`, `foeJoin 1`)

Alle Regeln für die Nacht und für den Wettlauf zu unseren Städten rechneten mit den Truppen, die ein Held des Gegners gestern führte. Am ersten Tag einer Woche kauft er aber alles, was in seinen Städten nachgewachsen ist, und
kann noch am selben Tag angreifen. So wachsen die Truppen einer Seite an diesem Tag (`weekjump.py`, alle Heere und Garnisonen):

| Tag | 8 | 15 | 22 | 29 | 36 |
|---|---|---|---|---|---|
| S, K51 | 13.870 + 5.989 | 20.169 + 8.404 | 24.905 + 5.388 | 23.215 + 5.067 | |
| S, unsere | 13.216 + 8.056 | 22.191 + 10.483 | 28.891 + 10.257 | 39.522 + 5.178 | |
| M, Nullkiller2 (6 Partien) | 7.319 + 7.279 | 9.042 + 8.088 | 27.934 + 24.772 | 44.590 + 25.032 | 63.271 + 26.914 |
| M, unsere | 11.406 + 7.601 | 26.939 + 8.245 | 49.112 + 21.246 | 76.945 + 12.390 | 106.157 + 25.150 |

Drei der 19 Niederlagen der Fassung `d6` gegen K51 begannen so (`nightweek.py`), ebenso die beiden nicht gewonnenen Partien am Anfang der Schlussprüfung M:

| Partie | Tag | unser Hauptheer | stärkster Held des Gegners am Morgen | beim Angriff |
|---|---|---|---|---|
| rsx 17 | 8 | 11.281 | 8.270 | 13.634, vorher eine von uns eroberte Stadt zurückgeholt |
| rsx 38 | 8 | 15.256 | 9.502 | 14.692 |
| rsx 45 | 29 | 9.243 | 5.518 | 17.929 |
| rmy 3 | 36 | 49.635 | 46.316 | 74.974, dazu das Heer eines zweiten Helden |
| rmy 4 | 29 | 47.952 | 45.367 | 79.461 |

Häufig ist das auf S nicht: In 190 S-Partien gegen K51 (`threatjoin.py`) wurde unser Hauptheer 183-mal angegriffen, in 165 Fällen von genau dem Heer, das am Morgen zu sehen war. In 11 war es um mehr als ein Viertel gewachsen, 10
davon am ersten Tag einer Woche; in 7 davon war unser Hauptheer am Morgen noch mindestens gleich stark. Auf M (Anfang der Schlussprüfung) waren es 2 von 4 Angriffen.

`foeWeek`: Steht der erste Zug des Gegners in einer neuen Woche bevor, zählt ein Held, der auf seinem Weg durch eine seiner Städte kommt (oder eine von uns nimmt, die er schlägt), von dort an mit vier Fünfteln dessen
zusätzlich, was unser eigener Bauplan an diesem Tag kauft. Unser Zuwachs ist ein brauchbares Maß für seinen, siehe Tabelle. Für wen der erste Zug schon morgen kommt, hängt an der Reihenfolge der Farben. Die Zahl gilt
für die Nacht, für den Rückzug, für den Wettlauf und für die Mauern (`wallsNow`). `foeJoin`: Helden desselben Gegners, die einander binnen eines Tages erreichen, zählen zusammen; nur der, den wir gerade angreifen, nicht.

Auf S brachte das nichts: gegen K51 12 : 4 und 8 : 8 auf zweimal 16 ausgewählten Partien (e18, e19), in 178 kurzen Partien +1 ± 4 Punkte (e20), und auf allen 52 Starts 28 : 24, während dieselbe Fassung ohne die Regel 30 : 22 kam
(Reihe e22 gegen e21). Dort bleibt sie aus. Auf M ist sie an: Der Zuwachs an diesem Tag ist dort größer, die beiden Partien oben gingen so verloren oder blieben offen, und auf den nachgespielten Karten gewann die Fassung mit der Regel
die fünf Partien, die entschieden wurden (m17a 3 : 0, m17b 2 : 0).

### M gegen K51: mehr Truppen, aber nicht beim Haupthelden (Reihe f1m)

Die Werte für M waren bis dahin nur gegen Nullkiller2 geprüft. Der greift den Haupthelden selten an und bestraft es kaum, wenn ein Teil der Truppen in den Städten wartet. Gegen K51 sieht man es (`sharecmp.py`, angefangene
und fertige Partien der Reihen k1m und k2m, 72×72, Straßen):

| Tage | 8–14 | 15–21 | 22–28 | 29–35 | 36–42 |
|---|---|---|---|---|---|
| Anteil des Haupthelden an allen Truppen, unserer | 0,56 | 0,76 | 0,73 | 0,67 | 0,58 |
| der von K51 | 0,84 | 0,82 | 0,81 | 0,79 | 0,72 |

In der zweiten Woche haben wir 54 % mehr Truppen als K51 (24.481 gegen 15.879), aber das Hauptheer ist gleich groß (13.762 gegen 13.351). Unser Hauptheld verwendet in dieser Woche 40 % seiner Bewegung aufs Erkunden (K51 10 %)
und 15 % auf Wege in unsere Städte (K51 29 %); wird er gerufen, ist er im Mittel 3,0 Tage entfernt (K51 0,9). Auf S gibt es den Unterschied nicht (0,86 gegen 0,86).

Verdächtig waren die Regeln, die ihn seit K52 im Feld halten, und alles andere, worin sich M von K51 unterscheidet. Acht Änderungen in einem Plan aus 16 Fassungen, je Karte vier davon, alle 43 Vorlagen, gegen K51, bis Tag 35.
Gewertet: Sieg 1, Niederlage 0, sonst nach dem Verhältnis aller Truppen und der stärksten Heere am letzten Tag. Die Regel stand vorher fest: eine Änderung kommt ab +0,05 ins Profil. Geplant waren 160 Partien; um 22:16 UTC auf 88
gekürzt, dafür mit einer strengeren Regel (+0,05 und mindestens anderthalb Standardfehler).

| Änderung | Wirkung auf das Maß | alle Truppen | Einkommen |
|---|---|---|---|
| `uniteBudget`, `readyCalled`, `awaitWorth` aus | +0,16 ± 0,06 | +63 % | +90 % |
| Truppen früher holen (`uniteBase` 0,08, `uniteNear` 0,05) | +0,06 ± 0,06 | +30 % | +40 % |
| `uniteStay`, `uniteStayNear`, `uniteFront` aus | +0,01 ± 0,06 | −11 % | +27 % |
| Erfahrung zählt viermal so viel | −0,00 ± 0,06 | −1 % | +26 % |
| Jagd auf die Heimat des Gegners erst mit drei Vierteln der Truppen | −0,00 ± 0,06 | +21 % | −9 % |
| `raceLast` aus | −0,01 ± 0,06 | +5 % | +2 % |
| Straßenregeln aus | −0,04 ± 0,06 | −23 % | −14 % |
| Bauplan 35 statt 42 Tage voraus | −0,07 ± 0,06 | −23 % | −29 % |

Nur die erste Zeile erfüllt die Regel. `uniteBudget` (auf dem Weg zu seinen Truppen darf er lohnende Umwege bis zu einem Tag machen), `readyCalled` (Truppen in der Stadt beenden die Suche nach der
nächsten Stadt erst, wenn er gerufen ist) und `awaitWorth` (vor einer Wache wartet er nur auf Kuriere, die mehr sparen, als der Aufschub kostet) gelten seitdem nur noch auf L. Ohne sie steht es an Tag 35 88.400 : 81.700 Truppen und 2,45 : 1,97 Städte gegen K51, mit ihnen 88.100 : 102.400 und 2,33 : 2,35 (`f1mday.py noReady`). Der Anteil des Haupthelden an allen Truppen ändert sich
dadurch kaum (0,75 an Tag 10); der Unterschied entsteht ab der dritten Woche. Bis Tag 14 haben wir 15 bis 20 % mehr Truppen als K51, danach holt es auf: K51 kämpft öfter gegen Wachen (Tag 14 9,2 gegen 7,5 Kämpfe, Tag 35 22,9 gegen 19,4) bei
gleichen Verlusten, sein Hauptheld liegt eine Stufe höher, und es besitzt mehr äußere Behausungen. Das ist die nächste Aufgabe auf M.

### Ein Held wählte dasselbe unerreichbare Ziel bis zu 290-mal hintereinander

Kommt ein Held zu einem Ziel nicht durch, legt die Regel gegen das Hin und Her (`noPingPong`) es für den Rest des Tages beiseite. Vier Arten von Zielen fragen diese Liste nicht: „meet" (der Weg in die Stadt, wenn der Gegner
kommt), „supply home", „retreat" und „towards". Sie wurden beiseitegelegt und im nächsten Schritt wieder gewählt, bis die 300 Schritte je Held verbraucht waren. Im Spiel ändert das nichts, der Held steht nur an derselben
Stelle, aber der Zug dauert: 2 bis 8 Sekunden auf S, bis über eine Minute auf M (vier Kerne, voll ausgelastet). `pendcount.py`: in 25 von 52 S-Partien der Reihe e21 und in 13 von 41 auf M und L, meist an den Tagen 7, 14, 21
und 28 („supply home"). Steckt auch in K51. Vier Partien der Reihe m17 brach die Arena deshalb als „stalled" ab (60 Sekunden ohne Fortschritt).

Behoben: Wird ein Ziel unmittelbar nach dem Beiseitelegen noch einmal gewählt und wieder beiseitegelegt, ist der Zug des Helden zu Ende. Sieben S-Partien, vier M-Partien bis Tag 35 und zwei L-Partien über 40 Tage verlaufen damit Zug für Zug wie vorher.

Dahinter steckt ein zweiter Fehler: Steht der Hauptheld schon in der Stadt, in der er den Gegner erwarten soll, gilt die Grenze für Abstecher (`meetDetour`) nicht, weil die Stadt dann kein Ziel mehr ist. Er geht
zu einer Wache hinaus, wird draußen zurückgerufen und bleibt dazwischen stehen. In m17 (Partie 4) stand so ein Heer von 371.000 tagelang still. Auf S endeten 26 Tage in 104 Partien so (`pendnight.py`), 22 davon außerhalb
der Stadt; zweimal wurde das Heer bis zum nächsten Abend angegriffen, einmal ging es verloren. Behoben mit dem nächsten Abschnitt: Er gibt die Wache auf und geht hinein.

### Dem Haupthelden war das eigene Stadttor verschlossen

Gefunden in zwei der ersten sechs Niederlagen der Schlussprüfung S gegen K51 (rsy, Partien 4 und 18). Der Hauptheld steht in seiner Stadt, ein Gegner wurde in der Nähe gesehen. Er geht für ein kleines Ziel hinaus; vom nächsten
Feld aus ist die Stadt 2.500 wert („der Hauptheld soll Wache stehen"), aber nur, solange er draußen steht. Er kehrt um, geht wieder hinaus und so fort. Nach dem vierten Mal legt `noPingPong` das Ziel für den Rest des Tages beiseite, und
das Ziel war das eigene Tor: Auch „retreat", „home" und der Wettlauf fragen diese Liste. In Partie 4 stand das Heer nachts ein Feld vor seiner Stadt, in Partie 18 lief es zwei Tage weit zur anderen Stadt, obwohl in der eroberten gerade die
Citadel gebaut worden war, die es dort halten sollte. Beide Male kam das Hauptheer des Gegners. `pendtown.py`: 26 solche Tage in 163 S-Partien, fünfmal wurde das Heer bis zum nächsten Abend geschlagen. Steckt auch in K51.

Behoben mit `noPingPong 2` (nur Hauptheld): Kehrt er von einem Feld um, von dem er an diesem Tag schon einmal umgekehrt ist, und war er dazwischen in der Stadt, zählt an diesem Tag nicht mehr, was in der Stadt wartet. Kehrt er
trotzdem weiter um, wird das Ziel vor der Stadt aufgegeben, nie das Tor. Die erste Fassung (Snapshot n118) sah nur auf „zweites Mal dasselbe Feld, dasselbe Ziel" und schlug in 22 von 35 Fällen falsch zu: Steht ein eigener Held im Weg und
weicht aus, wird derselbe Schritt noch einmal gewählt, und der Hauptheld ließ bis zu 28.000 wartende Truppen einen Tag liegen. Auf 15 gleichen Partien stand es 5 : 7 gegen die Fassung ohne Behebung, als die Durchsicht der Logs das zeigte.

Mit der richtigen Fassung war das eigene Tor in 67 Partien kein einziges Mal mehr zu. Gegen K51 (rsx, Startwert 9902, 52 Partien) stand es 29 : 23, dieselben Partien ohne die Behebung 30 : 22; in 31 der 52 Partien schlug die Regel
mindestens einmal zu, bei drei Partien änderte sich das Ergebnis. Mehr Siege bringt sie also nicht, sie schadet aber auch nicht, und das Heer steht nicht mehr vor verschlossenem Tor. Die Regel stand vorher fest: mindestens 28 von 52.

### Gegen K51 geprüft und nicht übernommen (29.12. abends, rsx, Startwert 9900)

Partien von Claude AI gegen Claude AI sind aus dem Startwert wiederholbar; jede kleine Änderung dreht trotzdem fünf von fünfzig Partien in jede Richtung. Vier Fassungen mit denselben 52 Partien kamen auf
30 : 22 (`k52b`), 34 : 18 (dazu Mauer-Regeln), 33 : 19 (dazu `detourBack`) und 33 : 19 (`planFront` nur an Tagen, die der Hauptheld zu Hause beginnt), zusammen 130 : 78.
Die spätere Fassung von `planFront` (auch an Tag 1 und 2 jeder Woche) kam auf 29 : 23, siehe oben.

| Idee | Werte | gewonnen : verloren | auf denselben Karten ohne sie |
|---|---|---|---|
| Späher ziehen vor dem Haupthelden, damit er nicht ins Dunkle läuft | `scoutsFirst 1` | 9 : 11 | 12 : 8 |
| Dazu ein Späher als Wachposten im Umkreis des Haupthelden, einmal mit drei Spähern | `watchRing 150`, `scouts 3` | 4 : 3 und 4 : 3 | 4 : 3 und 3 : 4 |
| Erfahrung aus Wachkämpfen achtmal so viel wert | `expValueMain 5` | 13 : 8 | 12 : 9 |
| Verlorene Truppen gut fünfmal so teuer, alle Schwellen mitgezogen | `lossAversion 5`, `lossInTroops 1` | 13 : 8 | 12 : 9 |
| Beides zusammen | | 13 : 7 | 12 : 8 |
| Nachtlager außer Reichweite eines stärkeren Gegners statt des Wegs nach Hause, wie auf M (15 Starts mit solchen Nächten) | `safeNights 1.1` | 5 : 10 | 5 : 10 |
| ... nur, wenn der andere Platz mindestens ein Drittel Tagesmarsch weiter weg liegt (16 Starts) | `nightGain 0.3` | 6 : 10 | 6 : 10 |
| Truppen früher vereinen | `uniteBase 0.08`, `uniteNear 0.05`, `uniteCalm 1.55` | 3 : 4 | 3 : 4 |
| `planFront` an jedem Tag statt nur an Tagen, an denen der Hauptheld Truppen holt | | 4 : 4 | 4 : 4 |
| Tiefere Suche der Kampf-KI in gleich starken Heldenkämpfen (`evenduel`, 23 Paare): acht statt vier Würfe je Aktion | `duelSamples 8` | 0,48 ± 0,04 | 0,50 |
| ... drei statt zwei Runden mitdenken | `duelThinkRounds 3` | 0,50, jeder Kampf gleich | 0,50 |
| ... beides, dazu acht statt fünf Aktionen | `duelThinkTop 8` | 0,52 ± 0,10 | 0,50 |

Der Wachposten brauchte ein eigenes Stück Code (`watchRing`, `planWatch()`); es liegt ausgeschaltet im Quelltext, weil sieben Partien nichts darüber sagen, ob er gegen Überfälle hilft.

**Was den Sieg vorhersagt** (`firstdays.py`, 196 Partien, logistische Rechnung mit Unterschied beider Seiten): an Tag 4 Städte (+0,70 ± 0,20 je Stadt) und Stufe des Haupthelden (+0,42 ± 0,15), an Tag 6
aufgedecktes Land, die Heeresgröße erst ab Tag 9 (+1,74 ± 0,49 für den natürlichen Logarithmus). Dieselbe Rechnung innerhalb einer Karte und eines Sitzes (`within2.py`, 163 Partien, je eine Standardabweichung mehr):
Stufe an Tag 4 +0,10 Siege, Einkommen an Tag 5 +0,13, Städte, Einkommen und Heer an Tag 6 je +0,10, Hauptheer an Tag 8 und 10 +0,14; Truppen, die bis Tag 7 an Wachen fielen, −0,11 (t = −2,9), bis Tag 10 −0,10
(t = −3,0). Wir geben in Woche 1 23 % unserer Truppen an Wachen, K51 16 %. `lossAversion 5` änderte daran fast nichts (0,221 statt 0,232 des Heeres), der Test oben sagt darüber also wenig.

**Wann Hauptheere fallen** (`early.py`): bis Tag 7 verlieren beide Seiten gleich viele (8 : 8), danach K51 deutlich mehr (bis Tag 21 17 : 29). Greift unser Hauptheld einen Helden mit 5.000 und mehr an, gewinnt
er 58 von 60 Kämpfen. Wird er angegriffen, verliert er fast immer; in 20 von 43 Fällen war der Angreifer vorher nicht bekannt.

**Karten**: Auf 9 von 26 Karten gewinnt immer derselbe Sitz, gleich welche Fassung dort spielt. Auf 99017 (Startstädte nur 21 Felder auseinander) verliert die neue Fassung von beiden Sitzen: Der Hauptheld steht
an Tag 2 vor der Stadt des Gegners, ohne sie gesehen zu haben, K51 kauft zu Hause 3.000 Truppen dazu und schlägt an Tag 3 mit 13.900 gegen 10.800 zu. Offen für K53.

### Prüfung der fertigen Fassung K52 (Ziele vorab festgelegt 16:12, 18:39, 20:14 und 22:32 UTC, Karten unberührt, mit Straßen, höchstens 140 Tage)

Karten: je eine aus jeder Vorlage, die die Lobby für zwei Spieler und zwei Ebenen ziehen kann (27 auf S, 43 auf M, 31 auf L), starke Monster, ohne Wasser. Beide Seiten Stronghold. Eine Partie, die nach 140 Tagen oder einer Stunde
Rechenzeit offen ist, zählt halb.

| Größe | Gegner | Partien | gewonnen : verloren (offen) | Sieg im Median | Ziel | |
|---|---|---|---|---|---|---|
| S | Nullkiller2 + BattleAI | 54 | 51 : 1 (2) | Tag 15 | mindestens 50 gewonnen | erreicht |
| S | Nullkiller2 + MMAI | 54 | 50 : 2 (2) | Tag 12,5 | mindestens 50 gewonnen | erreicht |
| S | FairAI V170 | 27 | 24 : 2 (1) | Tag 17 | Sieganteil 0,90 | erreicht |
| S | K51 | 54 | 28 : 24 (2) | Tag 22 | mehr gewonnen als verloren | erreicht |
| S | Nullkiller2 + BattleAI, 50 % mehr Einkommen und Wachstum | 54 | 44 : 8 (2) | Tag 13 | mindestens 38 gewonnen | erreicht |
| M | Nullkiller2 + BattleAI | 43 | 39 : 0 (4) | Tag 44 | mindestens 40 gewonnen, Median bis Tag 45 | verfehlt |
| M | Nullkiller2 + MMAI | 22 | 16 : 1 (5) | Tag 53 | mindestens 20 gewonnen | verfehlt |
| M | FairAI V170 | 21 | 14 : 6 (1) | Tag 63 | Sieganteil 0,85 | verfehlt |
| M | K51 | 22 | 10 : 8 (4) | Tag 66 | mehr gewonnen als verloren | erreicht |
| L | Nullkiller2 + BattleAI | 31 | 15 : 0 (4) | Tag 77 | mindestens 26 gewonnen | beendet, 12 nicht gespielt |
| L | Nullkiller2 + MMAI | 8 | 7 : 0 | Tag 80 | ohne Ziel | |
| L | FairAI V170 | 8 | 2 : 0 | Tag 78,5 | ohne Ziel | |

Auf M sind drei der vier Ziele verfehlt: gegen Nullkiller2 + BattleAI fehlt ein Sieg (keine Niederlage, vier Partien offen), gegen + MMAI fehlen vier (eine Niederlage, fünf offen), gegen FairAI steht die Quote bei 0,69. Die Vorgabe vom
29.12., 16:12 UTC, lässt auf M nur Werte im Paket, die ihren Teil bestanden haben. Zurück auf die Werte von K51 geht es trotzdem nicht, weil K52 im direkten Vergleich vorn liegt (10 : 8, vier offen). Die Ursachen stehen im Abschnitt
„M und L: woran verlorene und zähe Partien hängen", die Behebungen sind für K53 gebaut. BattleAI 35 lief zweimal, weil der erste Versuch an der Stunde Rechenzeit endete.

Die Prüfung auf M hatte um 18:39 UTC auf einem ersten Satz von 43 Karten (rmy) begonnen und wurde nach acht Partien angehalten: 5 : 1 (2) gegen Nullkiller2 + BattleAI. Eine Niederlage (4, an Tag 118) und zwei Partien ohne
Entscheidung (3 und 11), das Ziel war damit nicht mehr sicher zu erreichen. Zwei der drei begannen am ersten Tag einer Woche. Nach den Änderungen der folgenden Abschnitte lief die Prüfung auf einem zweiten, unberührten Satz (rmz) von vorn;
die acht Partien stehen hier, weil sie zum Bild gehören.

Auch die Prüfung auf S lief zweimal. Die erste (rsy, ab 21:03 UTC) wurde um 22:00 UTC angehalten, weil zwei Niederlagen gegen K51 einen Fehler zeigten (Abschnitt „Dem Haupthelden war das eigene Stadttor verschlossen"). Bis dahin:
Nullkiller2 + BattleAI 32 : 0 (1), + MMAI 7 : 0 (1), FairAI V170 4 : 0, Nullkiller2 mit 50 % mehr Einkommen 7 : 2, K51 23 : 9. Zwei Partien (gegen Nullkiller2 + BattleAI an Tag 70, + MMAI an Tag 41) brach die
Testumgebung ab, weil auf dem ausgelasteten Rechner 60 Sekunden lang kein Zug fertig wurde; sie zählen als offen. In der zweiten Prüfung wartet sie fünf Minuten. Die Tabelle zeigt die zweite Prüfung auf 27 neuen Karten (rsz).

Eine der 27 S-Karten (105013, Vorlage 3SB0c) ist unspielbar: Der blaue Startplatz hat 12 freie Felder, und der einzige Weg hinaus führt über den Eingang einer Mine, den man nach oben nicht verlassen kann. Dort endet jede Partie an Tag 140
ohne Entscheidung und zählt halb. `lockedmaps.py` meldete bis dahin nur Startplätze hinter zu starken Wachen, jetzt auch solche ohne jeden Ausgang; die übrigen fünf Kartensätze sind frei davon.

### M und L: woran verlorene und zähe Partien hängen (30.12. nachts, Schlussprüfung M und f1m)

Anlass: Auf M steht K52 gegen K51 nur gleichauf, gegen FairAI gehen lange Partien verloren, und auf L dauert der Sieg gegen Nullkiller2 im Median 79 Tage, obwohl wir ab Tag 22 anderthalbmal so viele Truppen haben.

**Truppen, aber nicht beim Haupthelden** (`conc.py`, `econ.py`, `where.py`, `clashconc2.py`): Gegen K51 haben wir an Tag 10 bis 14 20 bis 37 % mehr Truppen, ab Tag 17 gleich viele, und ab Tag 18 das kleinere Hauptheer (f1m, 88 Partien,
Tag 25 41.100 gegen 44.000, Tag 32 56.200 gegen 63.900). In der Schlussprüfung entscheidet das: Ist unser Hauptheer an Tag 24 das größere, holen wir 79 % der Punkte, sonst 48 % (43 Partien gegen K51 und FairAI); gegen K51 war es nur in 6 von 22 Partien das größere. In 21 der 26 verlorenen ersten Treffen
von f1m wäre unser Hauptheld mit allen Truppen mindestens gleich stark gewesen (Verhältnis im Median 0,78, mit allen 1,34). An Tag 14 bis 35 stehen rund 60 % beim Haupthelden, 11 % sind mit Kurieren unterwegs (Ladung im Median 10.200),
16 % liegen abholbereit in Städten, 5 % halten sie, 8 % führen andere Helden. Gegen Nullkiller2 sind es auf L 66 % an Tag 14, 42 % an Tag 35, 18 % an Tag 84.

**Ein wartender Sammler hielt alle anderen Kuriere auf** (Fehler, auch in K52): Wartet der sammelnde Held (`rally`) auf einen Weg, schickt keine andere Stadt mehr jemanden los, und der Hauptheld wird in die Stadt des Wartenden gerufen, auch wenn er
sie nicht erreicht; das sperrt zugleich `unite` für alle anderen Städte. 15 von 63 M-Partien, in 10 davon lagen an 62 Tagen mindestens 15 % des Hauptheeres still, einmal 130.000, während er 26.000 führte. Auf S nie (243 Partien, 1 Tag).
Schalter `rallyFree 2` (Zweig für K53). Im Nachspiel vier
von vier gewonnen (FairAI 7 und 11, K51 8 und 20); mit K52 waren FairAI 11 und K51 20 verloren.

**Der Kriegsplan hörte nie auf** (Fehler, auch in K52): Solange ein Held mit 0,8-facher Stärke unseres Haupthelden in der Nähe einer Stadt gesehen wurde, plant der Bauplan zehn Tage voraus, jeden Tag von neuem. In zehn Tagen lohnen sich City Hall
und Capitol nie. In den 11 verlorenen Partien von `t52_z` galt das an 28 von 53 Tagen nach Tag 14, in 60 gewonnenen an 6 von 35. BattleAI 47: Krieg von Tag 2 an, an 116 von 130 Tagen kein Rathaus im Plan, Einkommen 1.000 bis Tag 63, beim Gegner
6.000. MMAI 48: 112 Kriegstage nach Tag 14, mit einer Stadt 84 Tage lang 1.000 Gold. Im Labor (`lab/warfade3.cpp`, eine Stadt, Krieg ab Tag 3, Truppen in Tausend an Tag 7, 10, 13, 17, 21, 25, 28, 31): zehn Tage voraus 12 23 23 35 37 53 53 70; Tage
nach Entfernung gewichtet (1/e nach 14 Tagen) und nach einer Woche Krieg vier Wochen voraus 12 24 25 35 38 47 58 84, Einkommen an Tag 28 4.000 statt 1.200. Schalter `warFade 14`, `warLong 7`. Im Nachspiel stieg das Einkommen bis auf
das Vierfache, und die Partien dauerten länger, gedreht hat es allein keine (K51 32, 40, 44 und FairAI 15 verloren, BattleAI 47 offen): Mit einer einzigen Stadt reicht es nicht mehr.

**Die einzige Tür war zu teuer** (auch in K52): Ein Ausweg darf ab drei Städten höchstens 8 % des Hauptheeres kosten (`breakoutLossLate`), sonst 20 %, gerechnet in Gold, das bei vollem Beutel bis doppelt zählt. Eine Wache wächst um 10 % in der Woche, so
schnell wie das Heer, das auf sie wartet. BattleAI 68: Der einzige Weg zum Gegner führte an 114 bis 223 Enchanters vorbei; er hätte ab Tag 60 15 bis 20 % des Hauptheeres gekostet, damals 203.000 gegen 119.000 beim Gegner. Die Partie endete nach 140 Tagen
offen, mit 721.000 gegen 582.000. An 75 Tagen hieß es „kein bezahlbarer Ausweg". MMAI 76: 62 bis 214 Behemoths vor dem einzigen Ausgang, unser Hauptheer ab Tag 62 mindestens doppelt so stark wie sie und am Ende sechsmal so stark wie das des Gegners
(1.900.000 gegen 1.000.000 Truppen insgesamt), aufgedeckt blieben 16 % der Karte. Schalter `breakoutPress 5`, `breakoutPressLoss 0.3`: Waren alle wahrscheinlichen Auswege fünf Suchtage lang zu teuer, darf einer 30 % der Truppen kosten.

**Kleinere Funde**: Ein Kurier mit Artefakten nahm die Truppen der Hauptstadt mit, die sie halten sollten (`artOnly`, Fehler, auch in K52). Auf M erkundet unser Hauptheld an Tag 2 bis 10 mit 43 % seiner Bewegung, der Gegner mit 11 bis 13 %
(Schalter `mainExplore`, `homePriorLead`). Rufe nach Hause kosten 37 % der Tage 8 bis 35 (5 bis 6 je Partie, je 2,3 Tage). Die Heimat von Nullkiller2 ist auf M im Median an Tag 23 bekannt, anderthalbmal so stark sind wir ab Tag 12. Vor einem Castle
mit drei Wyverns stand ein Heer zwölf Runden im Turmfeuer und verlor 19.400 von 21.100; `siegeStall 1000` dagegen brachte an 45 nachgestellten teuren Belagerungen nichts (Verlust 0,598 ohne, 0,618 mit, ± 0,023).

**Truppen warten am Anfang der Woche** (`waitdow.py`, `loaddow.py`): Anteil des Hauptheeres, der an Tag 1 bis 7 der Woche in den Städten liegt: Schlussprüfung M 0,35 0,34 0,26 0,24 0,18 0,16 0,12, f1m 0,26 0,24 0,20 0,16 0,12 0,09
0,10, S gegen K51 0,18 0,14 0,14 0,11 0,05 0,02 0,01. Der Kurier wird erst gerufen, wenn die Truppen da sind, bricht auf M im Mittel an Tag 3 auf und ist zwei bis drei Tage unterwegs. Schalter `courierAhead 3`: Er steht zum
Wochenwechsel in der Stadt.

**Der stärkere Held trägt nur** (`rallylead.py`): In 17 von 176 M-Partien war der sammelnde Held weiter als 15 Felder vom Haupthelden entfernt und im Feld mindestens ein Zehntel stärker, bis zu 14 Abende lang; er weicht dabei Gegnern aus, die er
schlagen könnte (BattleAI 28, Tag 100 bis 106: 350.000 gegen 36.000 bis 88.000). Schalter `rallyLead 1.2`: Er führt sofort. Nachspiel K51 40 (mit K52 an Tag 105 verloren): `warFade` allein verloren an Tag 47, mit `warFade`, früherem
Führungswechsel und `courierAhead` gewonnen an Tag 32.

**Der Hauptheld sucht weit weg weiter, und die Lieferung steht neben ihm** (`maindays.py`, `nearwait.py`): Zwei der sechs Niederlagen gegen FairAI beginnen so (63 und 67; 11 hing am wartenden Sammler, 15 und 35 am Kriegsplan, in 75 fehlt ab Tag 12 der Ausweg, und der Gegner wächst schneller). Partie 67: Ab Tag 21 sucht er fünf bis sechs Tage von zu Hause entfernt, an Tag 30
führt er 30.164 von 110.301 Truppen. Ein Kurier mit 26.538 steht an den Tagen 29 bis 33 in Machina, drei bis sieben Felder neben ihm, und wartet, weil „die Straße nicht sicher" ist; der Hauptheld flieht um die Stadt herum, statt sie zu holen, und
wird an Tag 34 mit 30.164 gegen 59.898 geschlagen. Zusammen wären sie 1,5-mal so stark gewesen wie der Gegner. Vier Fehler, alle auch in K52: Der Kurier misst die Gefahr am Platz des Haupthelden nur an seinem eigenen Heer; die Sicherheit einer Stadt
für den Haupthelden zählt nicht, was dort auf ihn wartet, sodass auch der Plan „erst in die Stadt, dann gegen den Feind" (`meetFoe`) still ausfällt; ein wartender Sammler ruft ihn 5,6 Tage weit, obwohl fast so viel 0,3 Tage entfernt liegt; und auf der
anderen Ebene gilt kein Schritt als Umweg vom Heimweg (Partie 63: drei Tage lang kleine Erkundungsschritte unter der Erde, während 20.000 Truppen zu Hause riefen). Wartende Kuriere und Sammler gibt es an 8 Abenden je Partie gegen FairAI, an 3 bis 4
gegen die anderen Gegner, meist zwei und mehr Tage vom Haupthelden entfernt.

**Das erste große Treffen entscheidet** (`afterwin.py`, `firstloss.py`): Verliert der Gegner in einer Schlacht mindestens die Hälfte aller seiner Truppen, gewinnen wir gegen FairAI und K51 24 von 25 Partien, ohne eine solche Schlacht
keine von 18 (13 verloren, 5 offen); auf S gegen K51 27 : 3 mit, 1 : 21 ohne. In 26 der 108 Partien traf es uns zuerst: Heere im Median 0,68 : 1, alle Truppen 1,08 : 1 zu unseren Gunsten, und fast immer griff der Gegner an. Er hatte 86 %
seiner Truppen in der Schlacht, wir 68 %. An Tag 8 bis 14 stehen bei uns vier Tage Wachstum nicht beim Haupthelden, beim Gegner 2,2; an Tag 22 bis 28 sieben gegen fünf (`lag.py`).

**Nächte neben einem stärkeren Haupthelden** (`nightdist.py`, `walkin.py`, 43 Partien gegen FairAI und K51): War der gegnerische Hauptheld mindestens 1,3-mal so stark wie unsere Verteidigung, wurde unserer an 41 von 793 Abenden im Feld geschlagen:
bis 14 Felder Abstand an 32 % der Abende, 14 bis 27 Felder an 10 %, weiter oder auf der anderen Ebene an 2 %. In 18 der 41 Fälle sah unser Modell keine Gefahr (`threatRadius` 16 Felder, mit Straßen kommt er 17 bis 24 weit). Meist ist es eine Jagd: In 17
von 24 nahen Fällen stand der Gegner schon morgens höchstens 14 Felder entfernt. Größere Reichweiten hatten in früheren Reihen nichts gebracht (`threatRadius 20`, `threatReach 1`, `nightReach 4`).

**Weiter weg von zu Hause als der Gegner** (`homedist.py`, `roam.py`, 21 Partien gegen FairAI): An Tag 11 bis 35 steht unser Hauptheld abends im Median 24 bis 39 Felder von der Startstadt entfernt und an 38 bis 49 % der Abende auf der anderen Ebene,
der von FairAI 14 bis 18 Felder und 20 bis 23 %. Schlechter sind die Partien, in denen er am weitesten umherzieht, aber nicht: 0,83 Punkte gegen 0,54 in dem Drittel, in dem er am nächsten bleibt (43 Partien gegen FairAI und K51).

**Gold in fremden Städten** (`foreignspend.py`, `lab/planforeign.cpp`): `planForeign 0.35` lässt Truppen einer anderen Fraktion im Bauplan weniger zählen, weil sie beim Haupthelden keinen Platz finden, gilt aber nur bis 36 x 36. Auf M gibt K52 bis Tag 16 im
Mittel 6.800 Gold für Gebäude anderer Städte aus, K51 1.600, und hat dann in 43 % der Partien ein Capitol, K51 in 83 %. Im Labor (35 Zustände mit zwei Städten verschiedener Fraktion) bringt die Regel ab Tag 28 14 bis 16 % mehr Stronghold-Truppen bei 6 %
weniger Truppen insgesamt. Schalter `foreignAll 1` (Zweig für K53).

**Der Weg zum Gegner** (`waybound.py`, 43 Karten): im Median 87 Schritte und fünf Wachen mit zusammen 32.000 (Tag 1). Die stärkste ist erst an Tag 21 in der Hälfte der Partien schwächer als unser halbes Hauptheer. Die erste Belagerung beginnt im Median an
Tag 29, bei Wachen unter 15.000 an Tag 7, über 40.000 an Tag 54. Die offenen Partien liegen auf den Karten mit den stärksten Sperren (120.000 bis 650.000).

**Eingesperrte Haupthelden: Ausmaß, Kosten, Grund** (`ramcalc.py`, `exitcast.py`, `exitbench.py`): In 65 M- und 17 L-Partien gegen Nullkiller2 saß der Hauptheld in elf zehn bis 101 Tage fest, weil jeder wahrscheinliche Ausweg zu teuer war, darunter
sieben der offenen. MMAI 76: 100 Tage vor 195 Behemoths; MMAI 68 und BattleAI 68: 56 und 71 Tage vor bis zu 605 Enchanters; L BattleAI 27: ab Tag 40 bis Tag 140 vor Juggernauts, Arch Devils und Ghost Dragons, mit 185.000 Gold im Beutel. `breakoutPress`
half dort nicht, weil `judgeMonster` den Kampf schon vorher ablehnte (nachgestellter Verlust über `fitLimit` 0,35, oder „vielleicht so stark wie wir"). Nachgestellt (Hauptheer von 300.000 und Held der Stufe 17 gegen zehn starke Wachen, 160 Kämpfe) kostet eine
Wache mit 0,6-, 0,8-, 1,0- und 1,25-fachem Wert im Mittel 10, 15, 23 und 38 % der Truppen; die Vorhersage der KI liegt rund 20 % darüber, bei Fairie Dragons, die zaubern, um das Zweieinhalbfache darunter. Jetzt gelten für einen
solchen Ausweg nach `breakoutPress` Suchtagen weder `maxLossShare` noch `fitLimit` noch `worstCaseRatio`: Er darf `breakoutPressLoss` 0,30 kosten, je weiterem Tag 0,01 mehr, höchstens `breakoutPressMost` 0,45, und die nachgestellten Kämpfe müssen gewonnen sein.

**Lehnt die KI starke Wachen zu oft ab?** (`refbench.py`, `realbench.py`, `simbins.py`): Nein. 146 abgelehnte Kämpfe aus M-Partien, nachgestellt mit Heer, Held und Wache von damals, kosteten im Mittel: Ablehnung „kostet zu viel" 36 % der Truppen
(52 Kämpfe, zwei verloren), „vielleicht so stark wie wir" 55 % (48, acht verloren), „Vorhersage verloren" 68 % (46, 17 verloren). Nachgestellte Kämpfe sind etwas teurer als wirkliche, weil Zauber und Maschinen fehlen: 40 wirkliche Kämpfe des Haupthelden
kosteten 9,4 % der Truppen, dieselben nachgestellt 13,5 %. Auch so gerechnet (rund 25, 39 und 48 %) sind die Ablehnungen richtig. Bei angenommenen Kämpfen stimmt die angepasste Vorhersage bis zu einem nachgestellten Verlust von 0,4 (4.101 Kämpfe auf M).
Eine Ausnahme bekommt deshalb nur der Durchbruch.

**Ein volles Prison und ein unterschätzter Weg** (M-Karte 104032, BattleAI und MMAI 64, beide offen; `exitdays.py`, `fullprison.py`): Ab Tag 59 pendelte der Hauptheld mit 400.000 bis 517.000 Truppen vor einem Prison, das er nicht öffnen konnte, weil schon acht
Helden unterwegs waren (Wert trotzdem 5.000). Der einzige Weg zum Gegner lag hinter 113 bis 219 Hobgoblins, war seit Tag 36 bekannt und kostete nichts, hatte aber nur die Aussicht 0,03 und verlor gegen jeden Botengang. Tage vor einem vollen Prison: MMAI 76 22,
L 27 24, BattleAI 64 6, MMAI 72 4, S 0 in 81 Partien. Für K53 behoben: Ein Prison zählt nichts, solange `heroesPerPlayerOnMapCap` erreicht ist (ohne Schalter). `wayOne 1` teilt die Aussicht jedes Weges durch die Aussicht, dass überhaupt einer der bekannten
Wege weiterführt; auf der Labor-Kartensuche (43 M-Karten, 86 Startplätze, 56 Tage) weder besser noch schlechter (Gegner gesehen an Tag 35,9 statt 36,2).

**Die Suche nach der Heimat des Gegners auf M** (`findhome.py`, `searchuse.py`, 65 Partien gegen Nullkiller2): Unser Hauptheer ist im Median ab Tag 12,5 anderthalbmal so stark wie alle Truppen des Gegners, seine Stadt ist an Tag 26,5 bekannt, die erste
Belagerung beginnt an Tag 33, die Partie endet an Tag 54. In den Tagen dazwischen (57 Partien, 1.452 Tage) gibt es an 46 % einen Ausweg, den der Hauptheld bezahlen kann, an 25 % keinen, an 30 % sucht er nicht. Von seinen Schritten gehen 27 % ins Erkunden,
24 % in die eigene Stadt (Truppen holen), 22 % in kleine Wachen, 19 % in die Suche nach der Heimat, 17 % in Wachen auf Auswegen. Labor (rmx, 56 Tage, Grenze `breakoutLoss` 0,20 | 0,35 | 0,50): Gegner gesehen an Tag 35,9 | 33,4 | 31,3, zweite Stadt an
Tag 17,5 | 14,2 | 12,9. Mit 80 statt 55 % der Schritte für die Suche und Grenze 0,35 an Tag 29,8. In echten Partien noch zu prüfen.

**Schadet eine Regel von K52 auf M?** (Reihe `w51`, 84 Partien gegen FairAI über 28 Tage, sieben Gruppen zugleich, gemessen an der Siegwahrscheinlichkeit von Tag 28): Keine nachweisbar. Zurückgenommen brächten die Rückfragen nach dem Gegner +0,07, der Bauplan
+0,04, Rasten +0,03, Heimwege 0,00, Wachen −0,04, Straßen −0,05, `uniteStay` −0,07, jeweils ± 0,05. Die neuen Regeln für K53 zusammen: +0,09 ± 0,05.

**Nachspiele der offenen Partien** (Reihe `brk`, alle neuen Regeln für K53): Von neun offenen oder verlorenen M-Partien gegen Nullkiller2 fünf gewonnen: MMAI 48 (Tag 16), 76 (Tag 76, K52 saß dort 100 Tage fest), 68 (Tag 114), BattleAI 35 (Tag 49) und 68
(Tag 139); dazu L BattleAI 20 (Tag 119). Verloren BattleAI 47 (Tag 3: Die Startstädte liegen keine zwei Tage auseinander, die Hauptheere schlugen sich in der ersten Nacht 7.080 gegen 13.243). Offen BattleAI 64, MMAI 64 und 72 (volles Prison, unterschätzte
Wege; `wayOne` und die Behebung am Prison kamen erst danach). Über 112 Tage findet das Kartenmodell den Gegner an Tag 41,9, mit `wayOne` an Tag 41,0, mit 80 statt 55 % der Schritte für die Suche an Tag 36,8, dazu mit der Verlustgrenze 0,35 an Tag 32,8.

### S gegen K51: sechzehn Regeln zugleich geprüft (Reihe `g20`, 30.12.2026)

94 Partiestarte (rsx, rsy), je vier von 32 Fassungen, 376 Partien von 21 Tagen (`mkg20.py`, `fegen.py`, `fegenv.py`). Punkte: Sieg 1, offen 0,5. Siegwahrscheinlichkeit: offene Partien zählen mit ihrer Aussicht an Tag 21, gelernt an 168 ganzen
S-Partien (`valuefn.py S 21`; mittlerer quadratischer Fehler 0,160, trennt 6 % von 94 %). Standardfehler je ± 0,04.

| Faktor | Punkte | Siegwahrscheinlichkeit | Hauptheer an Tag 21 gegen das des Gegners | Entscheidung |
|---|---|---|---|---|
| `supply`: Kuriere ab 1.000 Truppen und 7 % des Hauptheers (`supplyLeast 1000`, `supplyShare 0.07`), zum Wochenwechsel vorausbestellt (`courierAhead 3`) | +0,05 | +0,049 | +26 % | ins Bündel |
| `noSiege`: Belagerungen wie in K51 (`siegeModel 2`, `townless 1`, ohne `siegeMost`, `siegeFort`, `desperateDay`) | +0,05 | +0,045 | +23 % | ins Bündel |
| `ballista`: Ballista kaufen, wenn der Held sie nutzt (`machines 1`, `machineWorth 230`, `leadMachine 1`) | +0,05 | +0,037 | +15 % | ins Bündel |
| `leave`: Das Heer von Tag 1 zählt im Bauplan 40 Tage mehr (`planLeave 40`), also Truppen vor der Town Hall | +0,04 | +0,042 | +35 % | ins Bündel |
| `noBank`: ohne `bankEarly` | +0,03 | +0,029 | +2 % | knapp unter der Grenze, bleibt |
| `noGuess`: ohne `guessPrior`, `guessGate` | +0,02 | +0,027 | −1 % | bleibt |
| `kinds` (`guardKinds 2`), `foreign` (`leadForeign 2`), `gather` (`reunite`, `leadSwitch`, `massLead`, `rallyLead`) | 0,00 / −0,01 / −0,02 | −0,006 / −0,003 / −0,016 | | auf S ohne Wirkung |
| `noHire`, `noFit`, `noPick`, `noTown` | −0,01 bis −0,02 | −0,001 bis −0,025 | | K52s Regeln bleiben |
| `noWalls`, `noRace`, `noHall` | −0,03 bis −0,04 | −0,030 bis −0,044 | | K52s Regeln helfen, bleiben |

Zwischenstände täuschen: Nach 52 Partiestarten stand `noGuess` bei +0,12 (± 0,05), am Ende bei +0,02. Deshalb wird nichts aus einer Faktorreihe übernommen, bevor es frische Karten bestätigt haben.

### S: das Bündel der vier besten Regeln bringt nichts (Reihe `s53`, 30.12.2026)

107 frische Karten (rsd), 214 Partiestarte gegen K51, 21 Tage, `supply`, `noSiege`, `ballista` und `leave` zusammen gegen K52 auf denselben Partien: Punkte −0,016 ± 0,024, Siegwahrscheinlichkeit +0,014 ± 0,028, 62 : 46 bei 106 offenen
gegen 65 : 42 bei 107. Verlangt waren +0,04. Die vier Wirkungen aus `g20` (zusammen erwartet +0,19) waren Zufall der Auswahl. Einzelne Regeln sind auf S rund 0,01 wert; eine Reihe mit ± 0,04 taugt nicht zur Auswahl.
K53 behält auf S die Werte von K52, dazu zwei Fehlerbehebungen (`artOnly 1`, `rallyFree 2`).

### S: was die ersten drei Tage wert sind (K52 und K51 aus denselben 212 Starts, `week1pair.py`)

| Verlust an Wachen bis Tag 4, Anteil der Truppen | K52 vor K51 (Punkte) |
|---|---|
| unter 12 % | +0,21 |
| 12 bis 20 % | +0,12 |
| 20 bis 30 % | +0,03 |
| über 30 % | −0,08 bis −0,28 |

K52 hat an Tag 4 im Mittel 0,63 Städte und 388 Gold Einkommen mehr als K51, an Tag 8 dafür 14 % weniger Truppen (an Wachen verloren 3.860 gegen 1.770). Eine zweite Stadt bis Tag 4 gelingt in der Hälfte der Starts und bringt rund 14 Punkte.
Die Summe vieler mittlerer Kämpfe (je 6 bis 15 %) macht den Verlust, die Vorhersagen stimmen. Daraus der Schalter `guardWeek` (Wochenlimit für Verluste des Haupthelden an Wachen, aus), der in der Reihe `t53` mitläuft.

### S: was der Stand an Tag 7 wert ist (782 Partien aus 273 Starts, `within.py`)

Verglichen werden Fassungen auf demselben Start, also ohne den Einfluss der Karte. Änderung der Siegwahrscheinlichkeit gegen K51 und K52:

| Mehr an Tag 7 | Siegwahrscheinlichkeit |
|---|---|
| 1.000 Truppen | +0,036 ± 0,005 |
| 500 Gold Einkommen am Tag | +0,136 ± 0,019 (bei gleichen Truppen +0,124) |
| eine Stadt | +0,188 ± 0,034 |
| 10 % der Karte erkundet | +0,061 ± 0,025 |
| 1.000 Truppen an Wachen verloren | −0,007 ± 0,009, im Mittel zahlen sich die Verluste also aus |

### S: vergebene Gelegenheiten (536 Partien, `missedall.py`, `whynot.py`)

An den Tagen 3 bis 6 schlägt unser stärkstes Heer in einem Drittel der Partien alles, was der Gegner zusammen hat. In 77 % dieser Partien folgt binnen drei Tagen keine große Schlacht (Sieganteil 0,61, mit einem gewonnenen Angriff fast 1,0); an den
Tagen 7 bis 10 sind es 131 von 170 (0,71 gegen 0,89). In 42 von 55 geprüften Fällen (Tage 3 bis 6) und 35 von 59 (Tage 7 bis 10) ist die Stadt des Gegners unbekannt; ist sie bekannt, fehlt meist ein sichtbarer Weg oder eine starke Wache steht davor.
Laborversuch dazu (nur zum Messen, 107 Starts, `serielab.py`): Kennt die KI die ganze Karte ab Tag 1, steigt ihre Siegaussicht um 0,061 ± 0,045 (Punkte +0,103 ± 0,036); an Tag 7 hat sie 135 Gold Einkommen und 0,14 Städte mehr. Besseres Erkunden
kann davon nur einen Bruchteil bringen und ist deshalb nicht der nächste Schwerpunkt.

Die Grenze für Belagerungen (`siegeMost 0.5`: kein Sturm, der über die Hälfte des Heeres kostet) ist nicht der Grund: In 42 von 365 Partien verhinderte nur sie an einzelnen Tagen einen Sturm, zwei davon wurden nicht gewonnen (`stalled.py`).

### S: wer zuerst angreift (581 Partien, `firststrike.py`)

Siegquote in großen Schlachten im Freien nach dem Verhältnis unseres Heeres zu dem des Gegners:

| Verhältnis | wir greifen an | wir werden angegriffen |
|---|---|---|
| 0,60 bis 0,80 | 0,40 | 0,09 |
| 0,80 bis 0,95 | 0,43 | 0,18 |
| 0,95 bis 1,10 | 0,67 | 0,37 |
| 1,10 bis 1,30 | 0,89 | 0,62 |
| ab 1,30 | 1,00 | 0,75 |

Ein Teil davon ist Auswahl, denn es greift an, wer den Sieg vorhersieht. Wir griffen 276-mal an (0,84 gewonnen) und wurden 251-mal angegriffen (0,20 gewonnen, bei 0,87-facher Stärke im Mittel).

Nächte im Freien (657 Partien, 10.750 Abende, `camp.py`): 253-mal wurde das Hauptheer am folgenden Tag geschlagen, davon 91-mal, ohne dass die KI eine Bedrohung kannte. In 43 von 94 untersuchten Fällen hatte sie den Angreifer am selben oder am
vorigen Tag gesehen und für zu weit weg gehalten: Sie rechnet mit 16 Feldern (`threatRadius`), er kam aus 17,5 bis 20,5 Feldern oder durch ein Tor aus der anderen Ebene (`missreach.py`). Ein größerer Kreis allein brachte in früheren Reihen
nichts, weil die KI dann auch vor Harmlosem ausweicht; er ist Teil der großen Abstimmung `t53`.

### Partie gegen einen Menschen, 30.12.2026 (Paket K52, S, Rampart gegen Stronghold, verloren an Tag 10)

- **Verlauf.** Die KI hatte bis Tag 7 mehr Truppen gekauft als der Gegner an Tag 8 führte (rund 26.900 gegen 17.200), verlor davon 6.077 an Wachen, ließ 8.400 in der Stadt und stand am Abend von Tag 7 mit 12.452 im Freien. Am ersten Zug der neuen Woche kaufte der Gegner den Wochenwuchs und schlug den Haupthelden, zwei Tage später fiel die Stadt.
- **Kampf.** 30 Grand Elves in der Ecke, davor drei Stacks aus je einem Centaur, alle übrigen Truppen verteidigen auf der Stelle. Die Suche von K52 nimmt jeden Gegner für einen, der angreift, und schaut zwei Runden weit. In diesem Fenster ist "defend" immer etwas besser als der Weg nach vorn, also standen Rocs und Ogres zehn Runden still und wurden nacheinander erschossen. Der Gegner verlor 4 %.
- **Karte, Tag 5 und 6.** Der Hauptheld verließ die Stadt für eine Wache, von der er abends zurück gewesen wäre. Nach einem Feld rief ihn der Wert der eigenen Stadt ("stand guard", +2.500) zurück, danach reichte der Tag nicht mehr. Behoben mit `dayTrip 2`.
- **Karte, Tag 7.** Der gegnerische Hauptheld war außer Sicht und zählte mit seiner Stärke vom Vortag, ohne den Wuchs der neuen Woche. Damit galt die KI als stark genug für eine Nacht im Freien. Behoben mit `vanished 2`, `foeWeek 0.8`, `foeJoin 2` und dem neuen `foeWeekBlind 1`: Auch ein Gegner außer Sicht oder mit unbekannter Heimat zählt vor seinem ersten Zug der Woche mit einem Wochenwuchs. Das gilt nur gegen Menschen (`foeHumans 1`), Begründung unter „Ganze Partien“.

#### Feldschlacht gegen einen Gegner, der stehen bleibt (`fieldSearch 12`)

- **Was die KI jetzt tut.** Sie beobachtet die Nahkämpfer des Gegners: Verteidigen oder kaum vorrücken zählt als „steht", Warten und eigene Schläge zählen nicht (`fieldDoubt 60`, `fieldLeast 15`). Sie geht los, wenn mindestens 45 % seines Heeres
  Schützen sind (`fieldShooters`) und eine Runde Stehenbleiben uns mehr kostet als ihn. Dann spielt sie die Schlacht zwölf Runden durch, der Gegner steht um seinen Schützen, und unsere Truppen suchen den Weg um den Schild herum oder durch seine
  schwächste Stelle (`Stance::HUNT`).
- **Prüfgegner.** `playRule` (nur für Tests) lässt eine Seite nach einer festen Regel spielen: 5 steht um den Schützen und wartet erst, 8 verteidigt sofort wie der Nutzer. Der Prüfstand `turtlebench.py` stellt damit nach, was in der Partie geschah.
- **Bestätigung** (vorab festgelegt, 159 frische Kämpfe je Gegner; eigener Rest minus fremder Rest, neu minus K52): gegen die beiden steifen Gegner +0,196 ± 0,034 (272 statt 229 von 318 gewonnen), gegen K52 −0,041 ± 0,037, BattleAI −0,004 ± 0,005,
  MMAI +0,002 ± 0,028. Auf 376 echten Duellen aus Testpartien −0,004 ± 0,005 (187 : 188 gewonnen).
- **Verworfen.** Regelvergleich aus sechs Regeln (hält das Abwarten eines klugen Gegners für Stehenbleiben; verlor ganze Partien und 4 % der Truppen in echten Duellen), losgehen ohne Blick auf den Anteil der Schützen (−10 % in 77 echten Duellen),
  losgehen erst ab Runde 3, Modell mit Gegenschlag, Mindestkosten, feste Regeln ohne Suche. Auch auf Heere mit weniger als 45 % Schützen loszugehen (`fieldAnyway`, 67 Kämpfe gegen
  Rampart-Heere, 101 echte Duelle): gegen steife Gegner +0,07 bis +0,14, gegen K52 −0,05 ± 0,03 bis −0,10 ± 0,04.

#### Verteidigung einer Stadt (`siegeDefence 2`)

- **Anlass.** Beim Sturm auf Rockwarren (10.451 Truppen ohne Held hinter einem Fort gegen 16.525) verlor der Angreifer 1.078. Bis K52 spielte VCMIs BattleAI jede Verteidigung einer eigenen Stadt und schickte die Truppen einzeln aus dem Tor.
- **Jetzt** spielt hinter Fort und Citadel die eigene Suche. Der Simulator kennt das Tor (für den Verteidiger offen, für den Angreifer zu), und gegen Schützen, die draußen stehen bleiben, geht sie los wie im Feld. Hinter einer Castle bleibt BattleAI: Dort
  gewinnen die Türme für den, der drin bleibt (−0,098 ± 0,067 mit der eigenen Suche).
- **Bestätigung** (vorab festgelegt; 60 frische Belagerungen, dazu 80 echte aus Testpartien): gegen einen Angreifer, der schießt und steht, +0,175 ± 0,089 (33 statt 22 von 60 Städten gehalten); gegen K52 +0,077 ± 0,047, BattleAI +0,107 ± 0,056, MMAI
  +0,095 ± 0,047 (zusammen 140 statt 112 von 420 gehalten).
- **Verworfen.** Vom ersten Zug an hinausgehen (gegen BattleAI und MMAI 0,09 schlechter), eigene Suche ohne das Losgehen auf Schützen (nur halber Gewinn).
- **Grenze.** Bei 0,55-facher Stärke wie in der Partie fällt die Stadt auch mit der neuen Verteidigung.

#### Nachsetzen nach einer gewonnenen Schlacht (`foeBeaten 2`, `uniteStay 1`)

- **Befund.** In 320 großen Schlachten auf S war der stärkste Held des Gegners am Tag nach unserem Sieg im Median 1.181 wert (nach 2, 3 und 4 Tagen 3.720, 4.222 und 6.940), nach einem Sieg über Nullkiller2 oder FairAI 189. K52 rechnete weiter mit
  14.700 bis 17.800, der Zug auf die nächste Stadt (`strike`) begann deshalb nicht. Von 93 Partien mit einem ersten großen Sieg wurden 78 gewonnen, im Median nach 8 Tagen, ein Viertel erst nach zwei Wochen und mehr.
- **Behebung 1.** Was der Gegner in einer Schlacht verlor, wird von seinem angenommenen Heer abgezogen, auch wenn er sie gewann (`foeBeaten 2`).
- **Befund 2.** `unite` rief den Haupthelden 107-mal in 41 von 91 Partien für 3.000 bis 10.000 Truppen nach Hause, obwohl er weniger als 1,2 Tage vor etwas stand, das eine Stadt wert ist. Eine Partie, in der er mit 18.745 gegen 4.200 einen halben Tag
  vor der letzten Stadt des Gegners umkehrte, ging an Tag 88 verloren.
- **Behebung 2.** Die Regel, die auf M schon galt, gilt auf S für Wege unter einem Tag (`uniteStay 1`, `uniteStayNear 1`).

#### Ganze Partien

- **Rampart als Gegner** (Reihe `rg4`, 54 Starts, 100 Tage; er spielt seine Kämpfe wie der Nutzer, `playRule 5`, und bekommt 30 % mehr Einkommen und Wuchs): K52 29,5, mit der Vorsicht (f1) 29, ohne sie (f2) 31, mit der engeren
  Vorsicht (f3) 26 Siege.
- **Gegen K51** (Reihe `lx5`, 214 Starts, 21 Tage, Mittel aus Punkten und Siegaussicht gegen K52 auf denselben Starts): f1 −0,004 ± 0,019 (57 : 39, sonst offen), f2 +0,009 ± 0,014 (72 : 44), f3 −0,004 ± 0,018 (64 : 45).
- **Wo sich f1 und f2 trennen** (`divday.py`): meist an gewöhnlichen Tagen, weil `foeJoin 1` jeden Späher des Gegners mit dessen ganzem Hauptheer zählt, sobald beide einen Tag auseinander sind (20.263 statt 321). `foeJoin 2` zählt nur beim
  stärksten Helden des Gegners die anderen dazu; das ist f3.
- **Entscheidung** nach der vorher festgelegten Regel (`tests-vorab.md`): Beide Fassungen mit der Vorsicht am Wochenwechsel liegen auf beiden Reihen unter f2, über beide Reihen auch unter K52 (f1 −0,006, f3 −0,034), und dürfen danach nicht ausgeliefert werden. f2 erfüllt die Bedingung
  (+0,009 und +0,028). Computergegner holen ihren Wochenwuchs erst Tage später ab (die an Montagen angenommene Stärke liegt beim 1,33- bis 1,53-fachen der wahren), gegen den Menschen stimmte die Annahme. Darum gilt die Vorsicht seit
  `foeHumans 1` nur gegen Spieler, die ein Mensch steuert: gegen Computergegner spielt K53 Zug für Zug wie f2, gegen einen Menschen wie f3. Diese Wahl fiel erst nach den Ergebnissen; die Wirkung gegen einen Menschen in ganzen Partien ist
  nicht gemessen.
- **Nullkiller2 und FairAI, der Gegner spielt reihum alle neun Städte** (Reihe `p53b`, 54 Karten, 140 Tage): K53 (gegen Computergegner = f2) gewinnt 26 : 1 gegen Nullkiller2 + BattleAI (Ziel 25 von 27), 27 : 0 gegen Nullkiller2 + MMAI (Ziel 25) und 25 : 2 gegen
  FairAI (Ziel 90 % der entschiedenen); K52 auf denselben 27 Starts gegen FairAI 27 : 0. Die Fassung mit der Vorsicht (f3, in Kraft gegen einen Menschen) spielte 52 dieser 54 Starts gegen Nullkiller2: 27 : 0 und 23 : 2.
  Zug-für-Zug-Prüfung: n167 mit seinem eigenen Profil gleicht n166 mit den geprüften Werten auf S (drei Partien bis zum Ende, eine bis Tag 30), M (bis Tag 24) und L (bis Tag 12). In einer weiteren S-Partie liefen beide an Tag 5
  auseinander, weil VCMI die Ziele eines dreiköpfigen Angriffs (Cerberus) nach Speicheradressen ordnet; das hat mit der Fassung nichts zu tun.

### Nach K53: Kampfwert, Wachen, Belagerungen, M (30.12.2026, nachmittags)

#### Was Truppen in der Schlacht wert sind

- **7.871 große Feldschlachten** zwischen Helden aus 8.738 eigenen Testpartien (`bigfights.py`; Verhältnis 0,4 bis 2,5, das kleinere Heer ab 3.000), ein logistisches Modell des Siegers aus Verhältnis, Attributen, Stufe, Moral, Glück und
  Fertigkeiten (`typeworth2.py` je Kreatur, `statworth3.py` nach Eigenschaften). Der Tabellenwert (AI Value) sagt den Kampfwert schief voraus. Faktor auf die Tabelle, ± 0,04 bis 0,08: Cyclops 1,39, Orc Chieftain 1,19, Cyclops King 1,15,
  Ogre und Orc 1,14, Ancient Behemoth, Behemoth und Ogre Mage 0,92, Roc und Thunderbird 0,89, Goblin 0,88, Wolf Rider 0,84, Raider 0,80, Hobgoblin 0,79.
- **Formel**: Kampfwert = AI Value · e^(0,33 (Schütze − 0,25) + 0,06 (Stufe − 3,8) + 0,35 (ln(10 · Lebenspunkte / AI Value) + 0,3)), Fehler ± 0,03 | 0,01 | 0,04. Fliegen, Tempo, Schaden und „aufgewertet" bringen darüber hinaus nichts; der
  kreuzvalidierte Verlust sinkt von 0,1942 auf 0,1730. Es ist ein Zusammenhang aus Partien, kein nachgestellter Beweis.
- **Bauplan danach** (Schalter `worthPlan`, Labor `lab/planworthk3.cpp`, 52 Startlagen von S): an Tag 7, 10, 14 und 21 7, 4, 5 und 5 % mehr Kampfwert. Ob das Partien gewinnt, misst die große Abstimmung `t53`.
- **In der Kampfsuche** (`fightWorth`, übrige Truppen nach Kampfwert gewogen): 107 nachgestellte Heldenduelle 48 : 47, Bilanz −0,034 ± 0,019. Verworfen und entfernt.

#### Was Wachen kosten

- 4.790 Kämpfe des Haupthelden (`guardexp.py`, `guardfit2.py`): Im Ganzen stimmt die Vorhersage (5,1 % des Heeres je Kampf), aber schwache Wachen kosten nur das 0,5- bis 0,7-Fache davon, starke das 1,3- bis 1,5-Fache. Die Skala, die im
  Lauf einer Partie gelernt wird (`forecastCalib`), sagt über den nächsten Kampf fast nichts: Bei Skala 0,41 | 0,59 | 0,79 | 1,21 gingen 0,51 | 0,44 | 0,47 | 0,50 des simulierten Verlusts wirklich verloren.
- Neue Formel (Schalter `lossModel`): Anteil = 0,36 · Verhältnis^1,25 · (simuliert + 0,006)^0,4, ohne Skala. Sie rückt die Höhe gerade; die Rangfolge der Kämpfe bleibt fast gleich (Korrelation 0,684 statt 0,677). Eine Bilanz des Helden obendrauf
  senkt die Abweichung nur um 2 % und ist nicht gebaut.

#### Niederlagen gegen einen Gegner nach Art des Nutzers

- `rg4`, 6 der 23 verlorenen Partien Tag für Tag: ein Tag zu spät vor der Stadt des Gegners; der stärkere Gegner einen Tag außer Sicht und danach nicht mehr mitgerechnet; einzelne Wachkämpfe zum Vierfachen der Vorhersage (`disaster.py`: 52
  Fälle in 47 von 214 Partien, meist schnelle Wachen; diese Partien bringen 0,52 statt 0,58 Punkte, zu holen ist also nur rund 0,01).
- Dieser Gegner (30 % mehr Einkommen und Wuchs) hat an Tag 3 bis 7 10.400 bis 11.700 Truppen gegen 13.200 bis 14.500 bei uns und führt an Tag 9 19.000 bis 21.000 gegen 14.000 bis 14.700. Mit offener
  Karte (Laborversuch `labt`, unsere Seite sieht ab Tag 1 alles) gewinnen wir auf denselben 54 Starts 30 statt 31 Partien: Den Gegner früher zu finden bringt mit den jetzigen Regeln nichts.

- Wer gewinnt, hat an Tag 14 im Schnitt 2,8 Städte, der Verlierer 1,2 (`townsby.py`, 54 Partien; gegen K51 2,9 und 1,0). In den späten Niederlagen nimmt der Gegner an Tag 8 bis 13 die schwach besetzte zweite Stadt und hält danach 3 bis 5
  Städte gegen eine.

#### Der Bauplan nach Tag 21 auf S

- **Fehler**: In `rg4_rrb` 48 stand von Tag 11 bis 33 jeden Tag „+6 Mess Hall" im Plan der einzigen Stadt, gebaut wurde nichts, Holz und Erz wurden jede Woche verkauft: 1.000 Gold am Tag bis zur Niederlage an Tag 34. Ab Tag 22 plant die KI
  auf S neben einem starken Gegner täglich neu nur zehn Tage voraus (`warAhead`); City Hall und Capitol zahlen sich darin nie aus.
- **Labor** (`lab/stall.cpp`: aufgezeichnete Zustände des Planers, Tag für Tag neu geplant und ausgeführt): 27 Zustände der Tage 11 bis 22, Änderung der Siegaussicht gegen den heutigen Plan: zehn Tage voraus −0,035 ± 0,005, 18 Tage
  −0,010, 24 Tage +0,012 ± 0,004, 28 Tage +0,011. Fünf Zustände von Tag 22 im Krieg mit `warFade 14`: nach vier Wochen 4.300 statt 2.200 Gold am Tag und 7 % mehr Truppen, dazwischen bis zu 11 % weniger; +0,036 ± 0,012 bei 5 % Schlachten
  am Tag, 0 bei 10 %.
- **`warFade 14` gilt jetzt auch auf S** (auf M seit der Schlussprüfung unten, nicht auf L).

#### Belagerungen, die wir führen

- **Anlass** (`c53_bat` 38, M, Tag 7): 9.085 gegen 2.044 hinter einer Citadel, zwölf Runden Hin und Her im Turmfeuer, alles verloren. In 9.806 Testpartien (`blundercount.py`) stehen 10.940 Belagerungen mit mindestens doppelter Übermacht; 163
  kosteten das halbe Heer oder mehr, 40 davon gingen verloren. Unser Verlust je Verhältnis auf M (128 Partien): 1,0 bis 1,3 0,41, 2 bis 3 0,23, 3 bis 5 0,19, 5 bis 10 0,08, darüber 0,04, zusammen rund 27.000 Truppen je Partie.
- **Nachgestellt** (`blunderset.py`: `bl` = die 159 teuren, `bo` = 86 gewöhnliche; Verdächtige also, die Wiederholung kostet nur noch rund die Hälfte):

| Fassung | Belagerungen | Verlust, alt → neu | Unterschied |
|---|---|---|---|
| zwölf statt zwei Runden vorausschauen (`siegeAhead 12`) | 132 | 0,508 → 0,545 | +0,036 ± 0,017 |
| dazu gemeinsam zuschlagen (alle erst an den Rand der Reichweite) | 100 | 0,465 → 0,473 | +0,008 ± 0,017 |
| MMAI führt den Angriff | 84 | 0,443 → 0,442 | −0,001 ± 0,023 |

  Nichts davon trägt; Schalter entfernt. Was nach „hilft in langen Belagerungen" aussah, war Rückkehr zum Mittel: Bei denen, die mit der alten Fassung neun Runden und länger dauerten, −0,03 ± 0,03, bei denen, die mit der neuen so lange
  dauerten, +0,10 ± 0,02.

#### M: Schlussprüfung (`c53`, 43 frische Karten `rmc`, 140 Tage)

| Fassung | Gegner | gewonnen | verloren | offen |
|---|---|---|---|---|
| K52 | FairAI | 33 | 5 | 5 |
| neu | FairAI, dieselben Starts | 35 | 3 | 5 |
| neu | Nullkiller2 + BattleAI | 39 | 2 | 2 |
| neu | Nullkiller2 + MMAI | 19 | 2 | 1 |

- **Neu** heißt: die vierzehn Werte `artOnly`, `rallyFree`, `courierAhead`, `reunite`, `reuniteLeast`, `rallyLead`, `massLead`, `leadSwitch`, `leadSwitchEdge`, `together` (Truppen, die fern vom Haupthelden stehen), `warFade`, `foreignAll` (Gold)
  und `breakoutPress`, `wayOne` (eingesperrter Hauptheld). Vorher festgelegte Bedingung: gegen FairAI mindestens so viele Punkte wie K52 auf denselben Starts, 39 von 43 und 16 von 22 gegen Nullkiller2, keine Fehler in den Protokollen. Erfüllt.
  Ziele: FairAI 85 % der entschiedenen Partien (erreicht), BattleAI 40 Siege (39), MMAI 20 (19).
- **Niederlagen**: 38 BattleAI: Der Hauptheld war unterwegs, als an Tag 4 die einzige Stadt fiel, dann die Belagerung oben. 27 FairAI: Hauptheld an Tag 2 mit 6.958 gegen 7.902 angegriffen. 4 FairAI: an Tag 33 bis 36 30.856 Truppen an Wachen
  verloren. 40 MMAI: Heimatstadt an Tag 12 verloren und 45 Tage mit 1.000 Einkommen gespielt, weil der Hauptheld die letzte, fast leere Stadt bewachte, statt die Heimat zurückzuholen, als er doppelt so stark war. 76 MMAI: Hauptheld von Tag
  10 bis 43 hinter Dread Knights (195.000) eingesperrt. 39 FairAI und 66 BattleAI: ohne neuen Befund.
- **Was als Nächstes zählt**: Der Hauptheld führt an Tag 28 | 42 | 70 nur 63 | 58 | 46 % aller Truppen, der des Gegners 76 | 70 | 65 % (109 Partien, Median). Und an 5,8 Tagen je gewonnener Partie ist er mindestens 1,3-mal so stark wie der
  stärkste Held des Gegners und kennt eine Stadt, findet aber keinen Weg (`noway.py`; in 12 von 45 Partien acht Tage und mehr): meist würde ein Castle mit dem Haupthelden des Gegners darin mehr als das halbe Heer kosten (`siegeMost`),
  sonst verschließt eine einzige sehr starke Wache alles (`nowaywhy.py`).

#### Geprüft und nicht übernommen

- **Truppen erst zum Montag kaufen** (`lab/planvisit.cpp`, 13 Startlagen): an Tag 8 gleich viele, an Tag 15 24.700 | 23.300 | 22.600 je nach Anteil 0 | 0,5 | 1. Ob der Hauptheld an Tag 9 den neuen Wuchs hat, ist kein klarer Hebel
  (`mondayworth.py`, 858 Partien: +0,06 ± 0,04 ohne Starteffekt, −0,09 ± 0,04 innerhalb desselben Starts).

#### Rechenzeit der Kampfsuche

- **Profil einer S-Partie** (`lab/prof.c`, Stichproben der Rechenzeit): 42 % steckten im Modell der Wachen (`guardAction`, dem Nachbau der Regeln von VCMIs BattleAI), 12 % in der übrigen Suche, 28 % im Zug auf der Abenteuerkarte.
- **Umbau ohne geänderte Entscheidungen**: Felder als Bits (`HexTables.h`), die Reichweite einer Einheit nach einem, zwei, drei … Zügen als Feldmengen statt als Entfernungen, bereits gespielte Schlagabtausche und Schadensrechnungen werden
  gemerkt, die Plätze, von denen aus eine Einheit eine andere schlagen kann, stehen in einer Tabelle.
- **Geprüft**: altes und neues Modell nebeneinander in acht Partien, in 500.000 Aufrufen immer derselbe Zug (jeder 50. samt allen Zwischenwerten); danach zwanzig ganze Partien Zeile für Zeile gleich, darunter elf zufällig gezogene der laufenden Abstimmung. Eine S-Partie braucht damit 40 % weniger Rechenzeit (3.730 → 2.254 Stichproben).

#### Was früh über S-Partien entscheidet

- **Siegaussicht aus dem Stand eines Tages** (`vday.py`, 6.767 S-Partien, 16 Größen beider Seiten): erklärter Anteil des Ausgangs an Tag 8 30 %, Tag 10 42 %, Tag 14 56 %, Tag 17 65 %, Tag 20 79 %. Am stärksten zählen alle Truppen zusammen
  und das Einkommen, dann Angriff und Verteidigung des Haupthelden; ihr Anteil beim Haupthelden zählt wenig, jeder weitere Held eher negativ.
- **Tag für Tag gegen K51** (`lx5`, 642 Partien, wir | K51): Hauptheer Tag 4 11.098 | 12.315, Tag 7 9.904 | 11.724, Tag 9 15.496 | 17.221, Tag 14 16.794 | 16.969. An Wachen verloren bis Tag 7 3.753 | 1.800. Einkommen Tag 5 1.460 | 1.116,
  Tag 14 1.999 | 1.836. Zwei Städte schon an Tag 4 in 49 | 4,5 % der Partien. Die schwache Phase sind also die Tage 5 bis 10: 13 bis 18 % weniger Heer, bezahlt mit frühem Einkommen.
- **Frühe Niederlagen**: An Tag 2 bis 4 wird unser Hauptheld 65-mal im Freien angegriffen und gewinnt nur 23 % (0,80-fache Stärke). In den vier Tagen davor hatte er 2.203 Truppen an Wachen verloren, K51 323; mit ihnen stünde es 0,96. In 45 von
  1.267 Nächten nach einem Kampf gegen eine Wegwache griff ein großes Heer an, alle 45 Kämpfe gingen verloren (`doors.py`). Die Tageszeit des Wachkampfs ändert daran nichts.
- **Was ein Wachkampf wert ist** (`guardpay.py`, 2.447 Partien, Fassungen auf demselben Start verglichen): an Tag 1 bis 3 +0,023 ± 0,013 Siegaussicht je Kampf und −0,039 ± 0,011 je 1.000 verlorene Truppen; früh lohnt ein Kampf also bis rund 600
  Truppen Verlust. In Partien ohne frühes Treffen kosten 1.000 Truppen nur halb so viel (−0,021).
- **Neue Schalter dagegen**: `lossDays` (der Verlust an einer Wache zählt für den Haupthelden als verlorene Tage), `clashLoss` (ist ein ebenbürtiger Gegner nah, keine Wachen über diesem Anteil des Heeres), `foeBeaten 3` (ein geschlagener Gegner
  wächst in unserer Annahme erst mit dem nächsten Montag wieder), `lossWeek1` (Preis der Verluste in Woche 1). Ihr Wert steht in der Abstimmung unten.
- **Untätige Tage** (`glitch.py`, `hiding.py`): Der Hauptheld wartet an 4,4 % der Abende vor einem stärkeren Gegner in der Stadt, an 1,6 % zu Unrecht. Kein großer Hebel.

#### Werte nur für kleine Karten

- Ein Profilabschnitt mit negativer Zahl gilt bis zu dieser Kartenbreite: `"-71"` also nur für S. So bleiben M und L von den S-Werten unberührt.

#### Der Bauplan auf M: nahe am Besten

- **Labor** (`lab/stall.cpp`, 56 aufgezeichnete Zustände der Tage 1, 8 und 15 aus zwölf M-Partien, 2 % Schlachten am Tag): Bisher zählt das Heer an Tag d mit d/42 (`planRipe 42`). Mit `planRipe 21` stehen von Tag 1 aus an Tag 8 49 %, an Tag 11 26 %
  mehr Truppen, danach gleich viele (−3 % nach vier Wochen): +0,006 bis +0,014 Siegaussicht. `planRipe 60`, 49 Tage und Endgewicht 21 sind gleich gut oder schlechter. Kein eigener Test, `planRipe` läuft in der Abstimmung für M mit.

#### Der Bauplan auf S: ab Tag 6 weiter voraus (`smallLong`)

- **Befund**: Auf S plant die KI bis Tag 21 vierzehn Tage voraus (`smallAhead`). Weiter reicht der Blick nicht, also lohnt sich City Hall kaum; im Labor bleibt das Einkommen vier Wochen lang bei 600 bis 1.000 Gold am Tag.
- **Wie oft entschieden wird** (`hazard.py`, 2.504 S-Partien): An jedem der Tage 3 bis 21 haben 5 bis 10 % der noch offenen Partien ihre erste große Schlacht, im Mittel 7 %; auf M (151 Partien) in den ersten drei Wochen 1 bis 2 %.
- **Labor** (`lab/stall.cpp`, je 13 bis 16 aufgezeichnete Zustände der Tage 4 | 6 | 8 | 11, 7 % Schlachten am Tag): 28 Tage voraus ab Tag 6 mit Endgewicht 0 ist +0,028 | +0,048 | +0,029 | −0,006 Siegaussicht wert (je ± 0,01 bis 0,02). An Tag 8 bis 11
  fehlen 0 bis 5 % der Truppen, nach vier Wochen sind es 9 bis 16 % mehr bei anderthalbfachem Einkommen. Schon ab Tag 5 und mit Endgewicht 7 ist im Mittel gleich viel wert, kostet aber an Tag 9 bis 12 10 bis 14 % der Truppen, also gerade dann, wenn ein Mensch angreift.
- **Schalter** `smallLong`, `smallLongFrom`, `smallLongEnd`: so viele Tage voraus, ab welchem Tag, Gewicht des letzten Tages.
- **In Partien** (`lp2`, 214 Partien direkt gegen die alte Fassung, bis Tag 42): 0,508 ± 0,021. Vorher festgelegt war: ab 0,50 angenommen. Ein messbarer Gewinn ist das nicht, nur kein Schaden.

#### Große Abstimmung auf S (`t53`, `t53s`)

- **Aufbau**: 321 bis 399 Zahlen und Regeln zugleich zufällig verstellt, 413 Zeilen gegen feste Gegner (K51, K52, der Rampart-Gegner), danach 1.024 Zeilen Variante gegen ihr Spiegelbild, beide Plätze, 21 Tage. Eine Partie der zweiten Art sagt viermal so viel aus wie
  eine der ersten (Rauschen je Zeile 0,29 statt 0,54). Auswertung `ebtune.py` (gemeinsame Ausgleichsrechnung, jede Gruppe für sich geschrumpft), dazu ein ruhigeres Maß aus dem Stand der Tage 8, 12 und 16 (`stateidx.py`).
- **Zahlen**: nicht von Zufall zu unterscheiden (z-Werte 0,89 und 0,96 breit). Keine wurde verstellt.
- **Regeln**: etwas breiter als Zufall (1,15 in beiden Maßen). Geschätzte Wirkung auf die Siegaussicht (± 0,009): `worthPlan` +0,033, `planLeave 40` +0,030, `together 15` +0,019, `guardWeek 0.2` und `foreignAll` +0,018, `battleMemory 2` +0,017, `artKeep` und
  `guardKinds 1` +0,016, `townLearning` +0,015, `dwellingTownGrowth` mit `dwellingEarly` +0,013; dazu mit kleinerem Beleg `simAfterHit`, `seekTowns`, `fetchByShare`, `towerView`. `planLeave 40` (das Heer von Tag 1 zählt im Bauplan so, als käme es 40 Tage lang
  zum Einsatz, denn der Hauptheld geht an diesem Tag mit allem, was da ist) bringt 8 % mehr Truppen an Tag 5 und 8, 13 % an Tag 12 und 6 bis 9 % mehr Einkommen.
- **Regeln der alten Fassung**: 70 wurden in einem Viertel der Zeilen zurückgenommen, keine erreichte die Schwelle zum Streichen.

#### Höchstens 20 % des Heeres je Woche an Wachen (`guardWeek 0.2`)

- **Anlass** (Frage des Nutzers): Die KI verliert einen großen Teil des Heeres an Wachen und wird dann geschlagen. Nachgezählt auf S gegen K51 (`creeps.py`): bis Tag 8 K52 3.928 Truppen, K53 4.030, je gut ein Viertel des Heeres.
- **Regel**: Der Hauptheld nimmt keine Wache an, mit der seine Verluste an Wachen in dieser Woche über 20 % des Heeres stiegen. Sie spart bis Tag 8 570 ± 54 Truppen, Partien mit über 30 % Verlust werden um 9 Punkte seltener. In der nachgespielten Partie unten sind es bis
  Tag 8 2.827 statt 5.087.
- **Vier weitere Vorsichtsregeln** (`lossDays 10`, `clashLoss 0.05`, `lossAversion 1.35`, `lossFit 0.64`) sparen je 270 bis 500, kosten aber gegen den Rampart-Gegner 0,086 ± 0,044 und bleiben aus.

#### K54 auf S gegen K53 (`v54`, `v54_r*`)

| Reihe | K53 | K54 | mit den vier Vorsichtsregeln |
|---|---|---|---|
| direkt gegen K53, 106 frische Karten, beide Plätze | 0,500 | 0,628 ± 0,024 | 0,618 ± 0,025 |
| gegen den Rampart-Gegner, 107 Starts | 0,579 ± 0,044 | 0,635 ± 0,043 | 0,549 ± 0,045 |

  Gezählt sind Siege 1, Niederlagen 0, offene Partien an Tag 21 mit der Siegaussicht aus `vday.json`. Entschieden waren bis dahin nur 13 : 7 und 11 : 0.

#### Testpartien enden, wenn sie entschieden sind (`--arena-stop`)

- Der Testclient liest Gewichte je Tag (dieselben wie `vday.json`) und beendet eine Partie, sobald die Siegaussicht einer Seite 95 % übersteigt. Eine Partie, die sonst bis Tag 21 läuft, endet so im Mittel an Tag 12 bis 13 statt an Tag 18. Der Läufer schreibt die Gewichte je Partie (`run_tournament.py --stop-model`).

#### Die Partie vom 30.12. nachgespielt: ab wann verloren, was hätte gewonnen

- **Aufbau**: rund 600 Partien ab vier Zeitpunkten (Tag 1 auf der aus der Startzahl wieder erzeugten Karte, dazu die Abende der Tage 6, 7 und 8). Das Heer des Menschen führt K53 mit fester Kampfregel (`playRule 8`: steht um die Schützen, verteidigt sofort), geht an
  Tag 7 heim und sammelt am Montag den Wochenwuchs ein. Laborschalter für unsere Seite (nicht im Code): bis Tag N zu Hause bleiben (nur Wege, von denen der Hauptheld abends zurück ist, und Angriffe auf Helden in Reichweite), Mauern zuerst, sofort angreifen.

| Ausgangspunkt | Vorgehen | gewonnen | verloren | offen | Siegaussicht |
|---|---|---|---|---|---|
| Tag 1 | K52 | 20 | 28 | 2 | 0,44 ± 0,07 |
| Tag 1 | K53 | 9 | 20 | 1 | 0,32 ± 0,08 |
| Tag 1 | K54 | 24 | 23 | 3 | 0,51 ± 0,07 |
| Tag 1 | K54, bis Tag 21 nahe der Stadt | 31 | 17 | 2 | 0,64 ± 0,07 |
| Abend von Tag 6 | K52 | 0 | 15 | 1 | 0,04 ± 0,04 |
| Abend von Tag 6 | K52, zu Hause oder sofortiger Angriff | 0 | 36 | 0 | 0,00 |
| Abend von Tag 6 | K53, bis Tag 21 zu Hause | 5 | 25 | 0 | 0,17 ± 0,07 |
| Abend von Tag 6 | K54 | 7 | 16 | 1 | 0,32 ± 0,09 |
| Abend von Tag 6 | K54, bis Tag 21 zu Hause | 14 | 1 | 9 | 0,79 ± 0,06 |
| Abend von Tag 7 | neun Vorgehensweisen | 8 | 103 | 9 | 0,10 |
| Tag 8, nach der Schlacht | drei Vorgehensweisen | 0 | 30 | 0 | 0,00 |

- **Was K54 zu Hause besser macht**: 594 statt 2.238 Truppen an Wachen verloren (Tag 6 bis 8), an Tag 14 28.900 Truppen gegen 23.000 (K52 20.200 gegen 23.300). Dann greift sie selbst an, im Mittel an Tag 20 mit 1,3-facher Stärke.
- **Große Schlachten gegen dieses Heer** (30 bis 44 Grand Elves unter Ivor mit Expert Archery): Als Angreifer gewinnen wir bei 0,8- bis 1,0-facher Stärke 12 % (48 Schlachten), bis 1,2-facher 30 % (69), bis 1,4-facher 68 % (50), darüber 61 von 62. Angegriffen gewinnen
  wir bei 0,8- bis 1,2-facher Stärke 9 % (164).
- **Die Vorhersage ist gegen Schützen zu rosig** (`duelforecast2.py`, 510 Angriffe unseres Haupthelden aus den `v54`-Partien): Anteil des Heeres, der verloren geht, vorhergesagt | wirklich: unter 25 % Schützen beim Gegner 0,38 | 0,38 gegen den
  Rampart-Gegner und 0,39 | 0,52 gegen K53, 25 bis 45 % 0,34 | 0,49 und 0,40 | 0,46, ab 45 % 0,37 | 0,66 und 0,37 | 0,53. Sie lässt den Gegner immer auf uns zukommen und kennt seine Sekundärfertigkeiten nicht. Schalter `duelStand` (in Arbeit): die Schlacht auch
  gegen einen Gegner durchspielen, der stehen bleibt und schießt, das schlechtere Ergebnis zählt.

#### Schlussprüfung K54 (`r54_*`, frische Karten, ganze Partien)

Schwellen vorher festgelegt (`tests-vorab.md`): 50 von 54 gegen BattleAI, 25 von 27 gegen MMAI, 23 von 27 gegen FairAI, die Hälfte der 108 Partien gegen K51 und K52, gegen R höchstens fünf Siege weniger als K53 auf denselben Starts, keine neuen Fehler.

| Größe | Gegner | Partien | gewonnen | verloren | offen (Tag 141) |
|---|---|---|---|---|---|
| S | Nullkiller2 + BattleAI | 54 | 51 | 1 | 2 |
| S | Nullkiller2 + MMAI | 27 | 25 | 1 | 1 |
| S | FairAI | 27 | 26 | 0 | 1 |
| S | K51 | 54 | 31 | 21 | 2 |
| S | K52 | 54 | 29 | 23 | 2 |
| S | R (steht und schießt, 30 % Aufschlag), K54 | 53 | 38 | 15 | 0 |
| S | dieselben Starts, K53 | 53 | 29 | 24 | 0 |
| M | FairAI | 22 | 17 | 4 | 1 |
| M | Nullkiller2 + BattleAI | 22 | 21 | 1 | 0 |
| M | Nullkiller2 + MMAI | 11 | 10 | 0 | 1 |

- **Die eine Niederlage gegen BattleAI** (Partie 20, Tag 26): 26 Tage lang nur 1.000 Einkommen, der Hauptheld kam aus der Startzone kaum hinaus. An Tag 8 kosteten ihn 50 Lizard Warriors 53 % des Heeres (vorhergesagt 0,55, mit dem gelernten Maßstab 0,40 zu 0,19 verkleinert).
- **Der gelernte Maßstab stimmt im Mittel** (`guardcal.py`, 7.123 Kämpfe gegen Wachen aus `r54` und `v54`): wirklicher Verlust durch geschätzten Verlust 0,90 bis 1,17 in jeder Größenklasse von 1 bis 20 %. Sagt die Rechnung mit der wahren Zahl 30 % und mehr voraus (312 Kämpfe), kostet der
  Kampf im Mittel 0,20 statt der geschätzten 0,12.
- **Vorhersage gegen Helden** (`duelforecast2.py`, 491 Angriffe): Die Vorhersage auf der Karte erklärt 16 % der Streuung der wirklichen Verluste, dieselbe Rechnung mit den wahren Zahlen 30 %, mit wahren Zahlen, Fertigkeiten und Aufstellung 47 %. Die Karte zeigt nur Mengenbereiche;
  eine Annahme über den Wochenwuchs der Kreaturen macht den Fehler nicht kleiner (0,118 statt 0,119 im Logarithmus).
- **Was ein Angriff wert ist** (`attackvalue.py`, 486 Angriffe des Haupthelden im Feld): Die Siegaussicht steigt im Mittel um 0,215 ± 0,014, bei jeder Vorhersage bis 0,80. Einzige Ausnahme sind Heere, die zu mindestens 45 % aus Schützen bestehen, bei vorhergesagtem Verlust über 0,3 (35 Angriffe, −0,05 ± 0,06).

#### Die Kampfsuche abgestimmt (`b55b`, `b55c`, `b55d`, K55)

- **Werkzeug**: 511 Heldenschlachten aus Testpartien nachgestellt, zwei Varianten der Kampf-KI gegeneinander, beide Seiten. Maß ist, was beide Seiten übrig haben (eigener Anteil minus Anteil des Gegners). 0,01 davon entsprechen
  rund 0,5 % Kampfkraft (10 % mehr Truppen: 0,17). Die Streuung je Zeile beträgt 0,13 bis 0,16, 600 Zeilen geben ± 0,006 bis 0,009. Eine Schlacht sagt damit über den Kampf rund zehnmal so viel wie eine ganze Partie.

| Runde 1 (600 Zeilen, K54 = 0) | Wirkung |
|---|---|
| `duelMix 30` und `duelThinkPct 70` zusammen (Gegner denkt nicht in jedem Durchlauf, seine Regeln gemischt) | +0,048 ± 0,008 |
| `duelPower 2` (was übrig ist, zählt im Quadrat) | +0,027 ± 0,008 |
| `battleNextPct 35` (was die einfache Suche von der nächsten Runde hält) | +0,016 ± 0,008 |
| mehr Runden (`duelRounds` 2, 3), schwerere nächste Runde (`duelNextPct` 100, 200) | −0,023, −0,025, −0,067 |
| zweiter Durchgang über alle Einheiten (`duelPasses 1`), kein Nachdenken (`duelThink 0`), weniger Würfe (`duelSamples 2`) | −0,031, −0,020, −0,02 |
| mehr Rechenzeit in jeder Form (mehr Züge, mehr Würfe, tiefer) und vier weitere Zugregeln | nichts |

- **Gelernte Bewertung** (`outcome` in `DuelSearch.h`, Werte `evalX`): Aus 9.893 Zuständen zu Rundenbeginn in 1.076 Schlachten ist gelernt, was beide Seiten am Ende übrig haben. Eine Einheit zählt mit ihrem Listenwert, verändert nach Schaden mal
  Lebenspunkten in genau dieser Schlacht, ob sie schießt, nach der Größe des Stacks, für die Ballista und nach den Runden, die sie bis zum nächsten Gegner noch läuft. Sie erklärt 0,83 statt 0,67 der Streuung des Ausgangs (zu Beginn der ersten
  Runde 0,56 statt 0,04).
- **Runde 2** (400 Zeilen): In der Suche sind die vollen Gewichte schlechter als die einfache Bewertung im Quadrat (−0,023 ± 0,013), mit 0,6 multipliziert sind sie etwas besser (+0,014). Gut vorhersagen, wie eine Schlacht ausgeht, ist nicht dasselbe
  wie gut zwischen zwei Zügen wählen. Greift der Gegner in jedem zweiten Durchlauf einfach an, statt nachzudenken (`duelPlain 1`), bringt das +0,025 ± 0,011.
- **Runde 3** (473 Zeilen, jedes Gewicht einzeln auf 0 und auf das Doppelte): Nötig sind die Runden bis zum nächsten Gegner (ohne −0,029 ± 0,009), der freie Schütze (ohne −0,018, doppelt −0,016) und die Ballista (−0,010, −0,009). Keine Änderung
  ist besser als die Ausgangswerte. Vier Gewichte ohne Wirkung sind gestrichen (Flieger, eingekreister und bedrohter Schütze, wenige Schüsse).
- **Bestätigung der Kampfwerte** (Schlachten, die bei der Abstimmung nicht dabei waren): direkt gegen K54 auf 323 Heldenschlachten von S +0,068 ± 0,010, auf 200 mit den Heeren von M +0,074 ± 0,012 (beides rund 4 % Kampfkraft); gegen BattleAI +0,051 ± 0,014 und gegen MMAI +0,056 ± 0,016
  mehr übrig als K54 (je 120); gegen einen Gegner, der um seine Schützen hinter Einzelstacks steht, 956 Schlachten: gewonnen 0,87 statt 0,86, übrig +0,03 bis +0,08 (je ± 0,05). Belagerungen (560) unverändert (+0,009 ± 0,008).

#### K55 auf S: Regeln aus der Partie des Nutzers (`k55a`, `k55r`, `k55c`, `k56a`, `k55h`)

| Regel (`k55a`, 314 Zeilen, Variante gegen Variante, Grundfassung K54) | Wirkung |
|---|---|
| `guardWeek 0.1` (höchstens 10 % statt 20 % des Heeres je Woche an Wachen) | +0,021 ± 0,014 |
| `smallLongFrom 3` (28 Tage Vorausschau des Bauplans schon ab Tag 3) | +0,029 ± 0,014 |
| `duelStand 1` (vor einem Angriff wird auch gegen einen Gegner gerechnet, der steht und schießt; das teurere Ergebnis zählt) | +0,017 ± 0,020 |
| der Hauptheld bleibt bis Tag 21 zu Hause, ab Tag 1 oder ab Tag 5 (Schalter entfernt) | −0,092, +0,004 (± 0,03) |
| alles Gold an Tag 1 in Truppen (`planLeave 100`), Heer nach dem Heer des Gegners wählen (`foeFace`, entfernt) | +0,003, +0,004 |

- **Gegen R** (steht und schießt, 30 % Aufschlag, 160 Starts, `k55r`): Siegaussicht 0,661 statt 0,647 (+0,013 ± 0,038), Truppen im Verhältnis zum Gegner an Tag 7 10 % und an Tag 14 13 % mehr, Verluste an Wachen bis Tag 7 1.662 statt 2.684. Eigene Angriffe im Feld gewinnt sie zu
  98 statt 89 % mit 22 statt 38 % Verlust. Mit „zu Hause ab Tag 5" dazu verliert dieselbe Fassung 0,148 ± 0,051.
- **Direkt gegen K54** (`k55c`, 107 frische Karten, beide Plätze, 214 Partien): 0,541 ± 0,023.
- **Warum nicht mehr**: Mit `guardWeek 0.1` kommt die zweite Stadt später (Tag 10: 1,70 statt 1,88 Städte, 11 % weniger Einkommen). Ist das Wochenmaß voll, ist auch die Wache verboten, die den Ausgang versperrt. Als Preis statt als Verbot (`guardWeekPrice`, ein Kampf über dem Maß zählt
  je nach Überschreitung das Mehrfache) kommen Stadt und Einkommen zurück, aber auch 700 Truppen Verlust: −0,044 ± 0,028 und −0,004 ± 0,028 (`k56a`, 192 Zeilen). Schalter entfernt.
- **Geprüft und nicht übernommen** (`k56a`): `guardWeek 0.2` −0,004 ± 0,020, `foeHumans 0` (Vorsicht vor dem Wochenwechsel gegen alle) +0,017 ± 0,020, `safeNights 1.1` 0,000 ± 0,020, `ownerPlan` bis Tag 21 (Regel des Nutzers vom 27.11.2026: nur Kämpfe bis 2 % Verlust, das Nächste zuerst)
  −0,167 ± 0,020: Sie lässt 0,5 bis 0,7 Städte liegen, weil deren Wachen mehr kosten.
- **Woran K55 gegen R verliert** (`attacked.py`, 160 Partien): 18-mal wird das Hauptheer im Freien geschlagen, im Median vom 1,4-Fachen, davon 7-mal ohne dass die Gefahr bekannt war, oft am ersten oder zweiten Tag einer Woche. Zwei Gegenmittel geprüft (k55h, dieselben 160 Starts): die Vorsicht vor dem Wochenwechsel und vor einem Gegner außer Sicht gegen jeden Gegner statt nur gegen Menschen (`foeHumans 0`) +0,026 ± 0,024, nachts außer Reichweite des Stärkeren lagern (`safeNights 1.1`) +0,003 ± 0,011 (143 der 160 Partien bleiben gleich). Beide bleiben, wie sie waren: Die Vorsicht gilt nur gegen Menschen, das Nachtlager erst ab M.

#### Schlussprüfung K55 (`r55_*`, frische Karten, ganze Partien)

Schwellen vorher festgelegt (`tests-vorab.md`): 50 von 54 gegen BattleAI, 25 von 27 gegen MMAI, 23 von 27 gegen FairAI, mindestens die Hälfte gegen K54 und K52 zusammen, gegen R höchstens drei Siege weniger als K54 auf denselben Starts, keine neuen Fehler;
auf M, wo nur der Kampf neu ist, eine kleine Probe: FairAI 7 von 11, BattleAI 9 von 11, MMAI 4 von 6.

| Größe | Gegner | Partien | gewonnen | verloren | offen |
|---|---|---|---|---|---|
| S | Nullkiller2 + BattleAI | 54 | 54 | 0 | 0 |
| S | Nullkiller2 + MMAI | 27 | 27 | 0 | 0 |
| S | FairAI | 27 | 25 | 2 | 0 |
| S | K54 | 50 | 27 | 23 | 0 |
| S | K52 | 50 | 32 | 18 | 0 |
| S | R (steht und schießt, 30 % Aufschlag), K55 | 54 | 38 | 15 | 1 |
| S | dieselben Starts, K54 | 54 | 39 | 14 | 1 |
| M | FairAI | 11 | 10 | 0 | 1 |
| M | Nullkiller2 + BattleAI | 11 | 11 | 0 | 0 |
| M | Nullkiller2 + MMAI | 6 | 4 | 1 | 1 |

- **Die beiden Niederlagen gegen FairAI auf S** haben eine gemeinsame Ursache, die Wochengrenze `guardWeek 0.1`. Einmal war der Hauptheld an Tag 10 bis 14 doppelt so stark wie der Gegner (27.424 im Feld gegen 13.555), der Weg zu dessen Stadt aber nur wegen der Woche gesperrt; an Tag 19 hatte der Gegner 38.677 Truppen.
  Einmal blieb er 21 Tage hinter Wachen eingesperrt, die ihn 6 bis 13 % gekostet hätten. Ab Tag 14 sucht der Hauptheld gegen FairAI an 49 von 249 Tagen eine Stadt und findet jeden Weg hinaus zu teuer (`weekexits.py`), bei K54 waren es 10 von 344. Zwei Ausnahmen (`guardWeekFree`) werden für K56 geprüft.
- **Bekannt und nicht behoben**: Trifft sie um den Beginn der Woche 2 oder 3 im Freien auf ein Heer mit frischem Wochenwuchs, das sie nicht gesehen hat, verliert sie weiter das Hauptheer.

#### K56 auf S: Bauplan, Wochengrenze und 50 weitere Größen (`s56a`, `s56b`)

- **Anlass** waren die beiden Niederlagen von K55 gegen FairAI (Abschnitt „Schlussprüfung K55"): Die Wochengrenze für Wachen (`guardWeek 0.1`) sperrte einmal den Weg zu einer Stadt, die sicher gefallen wäre, und hielt den Haupthelden einmal 21 Tage in seiner Zone fest.
- **Verfahren**: Variante gegen Variante auf den gesehenen S-Karten, jede Zeile von beiden Plätzen, 28 Tage. Zwei Maße: die Siegaussicht am Ende und der Stand an Tag 8, 12 und 16. Übernommen wird, was nach beiden zusammen mindestens einen Fehler über null liegt; darüber entscheidet die Bestätigung auf frischen Karten.

| Regel (`s56a`, 320 Zeilen, Grundfassung K55) | Wirkung |
|---|---|
| `smallLongFrom 1` (28 Tage Vorausschau des Bauplans schon ab Tag 1) | +0,047 ± 0,017 |
| `guardWeekIdle 0.1` (hat der Hauptheld sonst nichts zu tun, darf die Woche 10 % mehr kosten) | +0,025 ± 0,024 |
| `guardWeekFree 1` (Wachen auf dem Weg zu einer Stadt, die fällt, zählen nicht zur Woche) | +0,007 ± 0,025 |
| `nearFights 0.5` (billige Wachen in der Nähe vor weiten Märschen) | +0,023 ± 0,024 |
| `smallLongEnd 7` (der letzte Tag des Plans und sein Einkommen zählen mehr) | −0,043 ± 0,017 |
| `heroShare 1` (jeder Held nimmt zuerst, was am nächsten liegt; Regel des Nutzers vom 02.12.2026) | −0,042 ± 0,017 |
| `foeHumans 0`, `guardWeek 0.15`, `guardWeek 0.07`, `breakoutPress 5` | −0,018, −0,014, −0,001, +0,011 |

- **Was die weite Vorausschau am Bau ändert** (`planarms.py`, bis Tag 7): Ogre Fort in 82 statt 69 % der Partien, Cyclops Cave 64 statt 54 %, Citadel 43 statt 36 %, dafür City Hall 7 statt 16 % und Mage Guild 18 statt 30 %. An Tag 5 sind es 2 % weniger Truppen, an Tag 11 7 % mehr. Das Endgewicht 7 geht den umgekehrten Weg
  (City Hall 22 %, Ogre Fort 60 %, 17 % mehr Einkommen, an Tag 11 12 % weniger Truppen) und verliert: Auf S entscheiden die Truppen der zweiten Woche.
- **`s56b`** (640 Zeilen, 1.280 Partien, 50 Größen auf einmal, Grundfassung K55 plus die drei übernommenen Regeln): acht Fragen an den Bauplan, `nearFights 0.5` und `guardWeekFree 3` ein zweites Mal und 41 Regeln, die nach früheren kleinen Tests ausgeschaltet geblieben und auf S nie gemessen waren.

| Stufe | Wirkung |
|---|---|
| `smallLong 21` statt 28 (35) | +0,026 (−0,026) ± 0,017 |
| `planHigh 1.5` (die Cyclops Cave zählt im Bauplan anderthalb Wochen ihres Wuchses mehr; 0,5: +0,015) | +0,029 ± 0,017 |
| `nearFights 0.5` (beide Reihen zusammen) | +0,017 ± 0,011 |
| `fillSlots 1` (Regel des Nutzers vom 27.11.2026: einzelne Kreaturen auf leere Plätze) | +0,008 ± 0,017 |
| `courierAhead 3` | +0,021 ± 0,012 |
| `shelterAccess 2` | −0,027 ± 0,012 |
| `courierCare 1` (Regel 3 des Nutzers vom 05.12.2026) | −0,010 ± 0,012 |
| `smallLongFade` 14 und 30, `planLeast` 7.500 und 30.000, `planWalls 1000`, `planExtra 600`, `planForeign` 0,1 und 1, `planFindWeeks 2` | zwischen −0,031 und +0,014 |

  Die z-Werte aller 57 Stufen streuen mit 1,03, also wie bei reinem Zufall: Die alten, ausgeschalteten Regeln bringen auf S zusammen nichts. Vor dem Blick auf das Ergebnis war festgelegt, dass sie dann z ≥ 2 brauchen (keine erreicht das), die Fragen an den Bauplan und `nearFights` z ≥ 1 und Regeln des Nutzers z ≥ 0.
- **21 statt 28 Tage** (`armtrack.py`): an Tag 5 bis 9 2 bis 6 % mehr Truppen bei 2 bis 6 % weniger Einkommen; in Partien, die nach Tag 18 noch offen sind, fehlt das Einkommen (−0,2 ± 0,07 je Logarithmus an Tag 22). `nearFights 0.5`: an Tag 8 0,27 Stufen und 3,6 ± 1,5 % Truppen mehr.
- **Was die Regeln unterwegs ändern** (`mechscan.py`: 14 Größen an Tag 3 bis 14, alle Faktoren gemeinsam; nur Wirkungen ab drei Fehlern): `nearFights 0.5` gibt 0,5 bis 0,8 Wachkämpfe und an Tag 9 0,22 Stufen mehr, kostet aber an Tag 3 0,07 bis 0,13 Städte und 1,5 % erkundete Karte: Die billigen Kämpfe halten den Weg zur neutralen Stadt auf. `guardWeekIdle 0.1` bringt
  an Tag 7 0,14 Städte und 0,31 Minen, `smallLongFrom 1` an Tag 3 7 % Einkommen und an Tag 5 0,08 Städte, `smallLongEnd 7` 21 % Einkommen und kostet 10 % der Truppen (Tag 9), `courierAhead 3` 3 % Truppen an Tag 7. In `k56c` hatte K56 an Tag 3 in 26 % der Partien eine zweite Stadt, K55 in 35 %, an Tag 9 60 und 61 %. Eine Ausnahme für
  Märsche zu einer Stadt (`nearFightMost`) ist gebaut und wird mit der nächsten Reihe geprüft.
- **Nachgesehen, kein Hebel**: Creature Banks (270 Kämpfe, alle gewonnen, wirklicher Verlust 5 statt 8 % vorhergesagt; je Partie bleiben rund 1.400 Gold liegen), Dwellings auf der Karte (1,1 je S-Karte), neutrale Städte (95 % der bekannten genommen, im Median nach einem Tag), das Town Hall der zweiten Stadt (im Median drei Tage nach der
  Eroberung), Gold im Vorrat (geht jeden Montag in den Wuchs), Städte, die trotz klarer Übermacht nicht fielen (12 von 480, das Katapult traf lange nicht), die Reihenfolge der Truppen (60 Schlachten in je sechs Reihenfolgen).
- **Verworfen** (`hold3`, 138 Partien, in denen eine Seite ohne Stadt war, von dort an mit der Regel neu gespielt): nach der Eroberung der letzten bekannten Stadt zwei Nächte dort bleiben, −0,075 ± 0,027. Weiterziehen wie bisher ist richtig.
- **Der Abend des Hauptheeres** (23.768 Abende, `eveningrisk.py`): Bis zu einer bekannten Bedrohung von 85 % der eigenen Stärke lohnt es sich, draußen zu stehen, darüber kostet es. 43 % der Angriffe auf das Hauptheer kommen von Gegnern, die am Abend nicht bekannt waren.
- **Bestätigung (`k56c`)** auf 81 frischen Karten (`rsi`, beide Plätze, 28 Tage) direkt gegen K55: alle sieben Werte zusammen 0,560 ± 0,030 der Punkte (87 Partien gewonnen, 66 verloren, 9 offen); nur die drei aus `s56a` (`guardWeekFree`, `guardWeekIdle`, `smallLongFrom` mit weiter 28 Tagen) 0,485 ± 0,030.
- **Die Karte vom 30.12. ab Tag 1** gegen denselben Gegner, je 50 Durchgänge mit verschiedenen Würfeln (gewonnen : verloren : offen): K56 34 : 15 : 1, K55 31 : 19 : 0, K54 24 : 23 : 3, K52 20 : 28 : 2.
- **M und L bleiben wie in K55**: Alle neuen Werte stehen im Abschnitt `-71`. Zwei M-Partien über 28 Tage und eine L-Partie über 14 Tage gegen FairAI laufen mit beiden Fassungen Zeile für Zeile gleich (`idpartial.py`, 15.001 Zeilen).

#### Schlussprüfung K56 (`r56_*`, frische Karten, ganze Partien)

Schwellen vorher festgelegt (`tests-vorab.md`): 50 von 54 gegen BattleAI, 25 von 27 gegen MMAI, 23 von 27 gegen FairAI, mindestens die Hälfte gegen K55 und K54 zusammen, gegen R höchstens drei Siege weniger als K55 auf denselben Starts, keine neuen Fehler. M und L spielen wie K55 und wurden nicht noch einmal geprüft.

| Größe | Gegner | Partien | gewonnen | verloren | offen |
|---|---|---|---|---|---|
| S | Nullkiller2 + BattleAI | 54 | 53 | 1 | 0 |
| S | Nullkiller2 + MMAI | 27 | 27 | 0 | 0 |
| S | FairAI | 27 | 27 | 0 | 0 |
| S | K55 | 54 | 26 | 28 | 0 |
| S | K54 | 54 | 31 | 23 | 0 |
| S | R (steht und schießt, 30 % Aufschlag), K56 | 54 | 46 | 8 | 0 |
| S | dieselben Starts, K55 | 54 | 43 | 11 | 0 |

- **Die eine Niederlage gegen BattleAI** (rsj 25, Blau, Tag 64): Der Hauptheld saß von Tag 9 bis 29 hinter Wachen fest (15 % erkundet). Das Land hinter der Straße war im Wert einer Minotaurengruppe gutgeschrieben, um die man herumgehen kann, der bezahlbaren Wache auf der Straße (vorhergesagt 10 % des Heeres) deshalb nichts; später sperrte die Wochengrenze
  dieselbe Wache, auch weil ein wenig nützlicher Kampf die Woche schon verbraucht hatte. Gegen beides gibt es Schalter (`trueBar 1`, auf M und L schon an, und `guardWeekFree 3`); sie laufen auf S in der nächsten Reihe (`s57a`).
- **Startstadt verloren, Hauptheer am Leben** (`hometaken.py`, 215 Partien aus `k56c` und `r56_k55`): In 41 Partien verlor genau eine Seite in den ersten zwei Wochen ihre Startstadt, während ihr Hauptheer so stark war wie das des Gegners; die Aussicht am Ende lag dann bei 0,16. In 13 der 41 Fälle war der Hauptheld an eine andere, meist frisch
  genommene Stadt gebunden, weil der Gegner dort zuerst sein konnte (`race` wählte nur nach der Zeit, nicht nach dem Wert der Stadt). Dafür gebaut und in der nächsten Reihe geprüft: `raceWorth`.

#### K57: der Gral, wahre Werte und eine Prüfung jeder alten Regel (`s57b`, `o57`, `m56`, `b57`)

- **Anlass**: Die Reihen `s56b` (S) und `m56` (M) zeigen beide dasselbe Bild: Die z-Werte der Stufen streuen wie bei reinem Zufall (1,03 und 1,00). Weiteres Drehen an Zahlen bringt nichts mehr. K57 besteht deshalb aus neuen Fähigkeiten, aus der Behebung von Fehlern in der Bewertung und aus einer Prüfung der Regeln, die nie einzeln gemessen waren.
  Seit dem 31.12.2026 dürfen auch die Spielregeln des Nutzers nach Messung geändert oder entfernt werden (Entscheidung des Nutzers). Unverändert gilt: kein Mogeln, `arena/check_fairness.py` muss sauber sein.

##### Der Gral

- **Regeln der Engine**: Jede Zufallskarte hat einen Gral. Obelisken je Karte: S im Mittel 2,6 (4 % der Karten keinen), M 6,5, L 10. Graben braucht volle Bewegungspunkte auf dem Feld und kostet den Tag; das Gebäude braucht den Helden mit dem Gral im Tor und die Bauaktion des Tages. Es bringt 5.000 Gold am Tag, die Hälfte mehr Wuchs und im Ort +20 Angriff.
- **Was die KI sieht**: nur, was ein Spieler auf der Puzzle-Karte sieht. `Perception::layPuzzle` legt die aufgedeckten Teile auf Land, das wir selbst erkundet haben, und auf den Kartenrand; Boden im Nebel wird nie gelesen (`check_fairness.py` verbietet `getGrailPos` außerhalb der Wahrnehmung). Der Ort selbst gilt erst, wenn alle Obelisken besucht sind.
- **Wahrscheinlichkeit je Feld** (`grailChances`): Am Tag des ersten Obelisken bleiben auf S im Median 32 von 2.592 Feldern, die Ebene stimmt fast immer, das wahrscheinlichste Feld liegt zwei Felder daneben. Mit mindestens 50 verglichenen Bodenfeldern war die Stelle in 86 von 86 Fällen richtig.
- **Suche** (`grailWorth 30000`): Obelisken zählen den Wert geteilt durch die noch fehlenden; Späher, Tore und Teleporter zählen, was sie von den möglichen Feldern aufdecken; ab 40 % für ein Feld gräbt ein Nebenheld und trägt den Gral in die nächste eigene Stadt; die Wachen auf dem billigsten Weg dorthin zählen den Anteil des Grals. Ab Tag 8 geht ein Obelisk oder die Wache davor im Umkreis von 0,6 Tagen dem Erkunden vor.
- **Wirkung auf S** (`s57b`, 633 Zeilen): +0,041 ± 0,017 Siegaussicht am Ende. Steht der Gral in einer Stadt, liegt sie bei 0,87 bis 0,91; das Heer ist gegen das des Gegners am Tag des Baus 1,03-mal so groß, nach sieben Tagen 1,27-mal, nach zehn 1,5-mal. In 12 von 121 Partien fiel die Stadt wieder.
- **In ganzen Partien** zählt er mehr als in 28 Tagen: In 45 Partien der Schlussprüfung gegen K56 stand er zehnmal bei uns, neun davon sind gewonnen (ohne ihn 23:12). An Tag 22 hatten diese Seiten im Mittel 4.482 gegen 1.195 Gold am Tag und 46.700 gegen 21.100 Truppen.
- **Verworfen**: Der Hauptheld bleibt nach dem Bau in der Nähe der Stadt (`grailHold`, −0,067 ± 0,043 nach 32 Paaren, vorzeitig beendet); der Hauptheld gräbt selbst und setzt bis zur Hälfte des Heeres für die Wache davor ein (`grailSense 2`: 12 Grale mehr in 370 Partiepaaren, Siegaussicht −0,008).

##### Regeln für S (`s57b`, 22 Faktoren, 1.280 Partien)

| Regel | Wirkung |
|---|---|
| `grailWorth 30000` (100.000: +0,029) | +0,041 ± 0,017 |
| `trueBar 1` (die Wache auf der Straße zählt, was sie wirklich versperrt; auf M und L schon an) | +0,021 ± 0,011 |
| `nearFightMost 15000` (nahe Kämpfe gehen einem Marsch zu einer neutralen Stadt nicht vor) | +0,020 ± 0,016 |
| `courierAhead 3` (Kuriere stehen vor dem Wochenwechsel in der Stadt; mit `s56b` zusammen) | +0,016 ± 0,008 |
| `raceWorth 1.5` (bindet eine Stadt den Haupthelden, zählt auch ihr Wert, nicht nur die Zeit) | +0,010 |
| `gateMark 2`, `pocketWorth 1` (der Wert von Dingen hinter Dingen zählt für das Ding davor) | +0,007, +0,007 ± 0,011 |

  Ohne Wirkung oder schädlich und samt Code entfernt: `weeklyRetry`, `buyWarMachines` auf S, `tour`, `lastTowns`, `concentrate`, `guardFogFactor 0.3`, `smallLongFade` und andere.
- **Bestätigung verfehlt**: Alle sieben zusammen direkt gegen K56 auf 79 frischen Karten (`k57s`) 0,482 ± 0,032, verlangt war 0,50. Die Einzelwirkungen aus `s57b` hatten +0,10 ergeben; das war vor allem Auswahl unter 27 Stufen. Übernommen sind deshalb nur die drei mit z ≥ 2 (`grailWorth 30000`, `courierAhead 3`, `trueBar 1`) und `grailLook 1` (ein Späher sieht nach, wo der kürzeste denkbare Weg zum Gral im Nebel verschwindet; 139 Partiepaare, Grale +0,029 ± 0,014, Siegaussicht +0,017).
- **Zweite Bestätigung** (`j57`, diese vier gegen K56 auf 160 weiteren frischen Karten, 28 Tage): 0,551 ± 0,021 der Punkte.

##### M (`m56`, 90 Faktoren, 768 Partien; `c57m`)

- Klar besser als K56 waren nur zwei bisher ausgeschaltete Regeln: `holdGate 1` (+0,029 ± 0,012; in der letzten Stadt bleibt der Hauptheld nach der Rückkehr dort) und `regionValue 0` (+0,028 ± 0,013; unerkundetes Land hinter Wachen zählt nicht zusätzlich). Dazu kommen `expValueMain 5` (+0,019), `nearFights 1` (+0,014), `fillSlots 1` und `pocketWorth 1`.
- Klar schädlich: `ownerPlan 28` (−0,243), `magicFocus` (−0,037), `resourcePlan 2` (−0,031), `gateSupply` (−0,027).
- Bestätigung auf 43 frischen Karten (`rme`, 28 Tage): direkt gegen K56 0,553 ± 0,031, gegen FairAI 0,784 statt 0,730 mit K56 auf denselben Starts.

##### Jede alte Regel einmal aus (`o57`)

- 121 Regeln, die auf S eingeschaltet, aber nie einzeln gemessen waren, dazu vier bisher ausgeschaltete: 1.280 Partien Variante gegen Variante (640 Zeilen, 28 Tage), jede Regel in jeder Zeile auf genau einer Seite aus.
- **Klar nötig** sind elf davon (Siegaussicht am Ende ohne die Regel, je ± 0,015): `planSell` −0,099, `heroesByWork` −0,053, `handOver` −0,034, `hireFirst` −0,033, `wallsNow` −0,033, `leadClass` −0,031, `surrender` −0,031, `towerView` −0,029, `planWait` −0,025, `bankEarly` −0,024, `uniteDetour` −0,020. Das meiste davon ist Wirtschaft: Rohstoffe verkaufen, die nichts im Bauplan braucht, und die ersten Helden früh anwerben.
- Alle anderen sind einzeln nicht von Zufall zu unterscheiden (Streuung ihrer z-Werte 1,01). Klar schädlich ist keine. In K57 bleiben sie deshalb unverändert. Die 20 mit dem besten Wert ohne Regel (z ≥ 1, vorneweg `leaveTown`, `statPlaces`, `fleeAll`) werden für K58 zusammen gegen K57 geprüft und entfallen auf S, wenn die KI ohne sie nicht schlechter spielt.
- Von den vier ausgeschalteten hilft keine (`fastKeeper`, `scoutsFirst`, `skillChoice`, `nightWatch`).

##### Schlachten (`b57`, `c57`)

- 20 Regeln der Schlachtensuche in 1.200 nachgestellten Schlachten zweier Helden, jede auf einer Seite aus oder anders eingestellt. Keine ist überflüssig. Klar nötig sind der Vorrang des ersten Schlags (`blowFirst`, ohne −0,015 ± 0,005 des Heeres) und die vier Regeln gegen Schützen (`duelRules`, ohne eine −0,012 bis −0,022).
- Ein höherer Wert für Mana (`manaShare 0.3` statt 0,15) sah unter 30 Stufen am besten aus (+0,015 ± 0,007), hielt aber auf 450 frischen Schlachten nicht (−0,003 ± 0,002). An der Schlachtensuche ändert K57 nichts.
- **Wachkämpfe**: Dieselben Wachen und dasselbe Heer aus Woche 1, drei Kampf-KIs. Im Mittel verliert unsere 42 % des Heeres, BattleAI 61 % (89 Kämpfe), MMAI 54 % (52 Kämpfe).

##### Nachgespielte Partie

- Die Partie eines Menschen vom 30.12.2026 ab dem ersten Tag, 50 Durchgänge gegen eine KI, die seine Spielweise nachbildet: K57 33:16 bei einer offenen, K56 34:15 bei einer offenen; gepaart −0,018 ± 0,042, also gleich.

##### Aufgeräumt

- 176 Einstellungen und rund 7.700 Zeilen, die nach den Reihen der letzten Wochen nichts bringen und überall aus waren oder nur an solchen Regeln hingen, sind entfernt (`AdventureAI.cpp` 32.600 auf 24.900 Zeilen, 741 auf 571 Einstellungen). Die Partien laufen danach Tag für Tag gleich (sechs auf S, vier auf M, zwei auf L).
- Woche 1 auf S: Am Anfang von Tag 8 kennt eine Seite 14 Rohstoffhaufen, 4 Truhen und 2 Artefakte; frei zu holen sind nur zwei bis drei Haufen, alles andere liegt hinter Wachen. Mehr Sammler bringen nichts.

#### Schlussprüfung K57 (`r57_*`, frische Karten, ganze Partien)

Schwellen vorher festgelegt (`tests-vorab.md`): 48 von 52 gegen BattleAI, 24 von 26 gegen MMAI, 22 von 26 gegen FairAI, mindestens die Hälfte gegen K56 und K55 zusammen, gegen R höchstens drei Siege weniger als K56 auf denselben Starts (beide mit der Vorsicht, die sie gegen Menschen zeigen), keine neuen Fehler.

| Größe | Gegner | Partien | gewonnen | verloren | offen |
|---|---|---|---|---|---|
| S | Nullkiller2 + BattleAI | 52 | 51 | 1 | 0 |
| S | Nullkiller2 + MMAI | 26 | 25 | 1 | 0 |
| S | FairAI | 26 | 25 | 1 | 0 |
| S | K56 | 54 | 34 | 20 | 0 |
| S | K55 | 54 | 31 | 23 | 0 |
| S | R (steht und schießt, 30 % Aufschlag), K57 | 54 | 39 | 14 | 1 |
| S | dieselben Starts, K56 | 54 | 41 | 12 | 1 |
| M | FairAI | 11 | 9 | 1 | 1 |
| M | Nullkiller2 + BattleAI | 10 | 10 | 0 | 0 |
| M | Nullkiller2 + MMAI | 5 | 5 | 0 | 0 |

#### K58: alle Zahlen auf einmal, Belagerungen, Fehler im Bauplaner und in der Schlacht (`e58`, `f58`, `em58`, `b59` bis `b63`, `dr1`)

- **Anlass**: Nach K57 streuen die z-Werte einzelner Stufen auf S wie auf M wie bei reinem Zufall. Einzelne Zahlen zu prüfen kostet je Zahl hunderte Partien und bringt nichts mehr. K58 misst deshalb alle Zahlen zugleich, sucht Fehler im Ablauf statt in den Werten und räumt weiter auf.
- **Verfahren**: Jede Partie spielen zwei Fassungen gegeneinander. Die eine setzt jede Zahl zufällig auf ihren oberen oder unteren Wert, die andere jede genau umgekehrt (Hadamard-Spalten, eine Zeile = zwei Partien mit getauschten Seiten). So misst jede Zeile alle Spalten zugleich, der Fehler einer Zahl ist die Streuung einer Zeile durch die Wurzel aus der Zahl der Zeilen. Danach bewegen sich alle Zahlen gemeinsam ein Stück in ihre bessere Richtung, und nur dieser gemeinsame Schritt wird auf frischen Karten gegen K57 geprüft.
- Gelesen wird die Siegaussicht aus dem Stand eines Tages (Gewichte je Tag, aus früheren Partien gelernt); sie sagt an Tag 9 mit r = 0,68, an Tag 15 mit 0,86 den Ausgang voraus.

##### Partie des Nutzers vom 31.12. abends (K57 verliert an Tag 45)

- **Zwei Einheiten auf einmal**: In den beiden großen Schlachten trafen vier von acht Angriffen der Green Dragons zwei Einheiten. Die Vorausberechnung kannte Atem, weitere Köpfe und Flächenschüsse nur in den Vorhersagen für die Karte (`forecastReach`), nicht in der Schlacht selbst (`simMultiHex 0`). Der Schalter war im November auf Sätzen gemessen worden, in denen solche Kreaturen fast nicht vorkommen (5 von rund 2.000 Seiten). Jetzt ist er an, und die gerechnete Einheit wählt das Feld, von dem sie am meisten trifft (`furtherValue`). `dr1` (720 nachgestellte Schlachten, 120 Felder und 60 Belagerungen gegen Drachen, Firebirds, Phoenixe, Cerberi, Hydras, Liches, Magogs): +0,019 ± 0,012 vom übrigen Heer, ab einem Viertel solcher Kreaturen +0,040 ± 0,017. `dg1` (Wachkämpfe gegen Magogs und Cerberi, 120 Paare): +0,165 ± 0,029. Rechenzeit je Schlacht 7,8 statt 5,8 Sekunden.
- **Wenige Truppen trotz Gral**: An Tag 23 besaß die KI 101.930 an Truppen gegen 61.700, beim Haupthelden standen aber nur 47.876 (47 %, in Testpartien 74 bis 82 %). Ein Kurier mit 33.543 war 0,8 Tage entfernt. Der Hauptheld wich dem stärkeren Heer in die nächste schwache Stadt aus und wurde dort geschlagen. Neu ist `joinForces 0.15`: Wer einem zu starken Heer ausweicht, geht dem eigenen Helden entgegen, der sein Heer um mindestens 15 % vergrößert, wenn beide sich vor dem nächsten Zug des Gegners treffen.
- **Wer das Heer führt**: Nach dem Verlust des Haupthelden an Tag 24 führte 17 Tage lang ein Heretic der Stufe 3 (Eagle Eye, Fire Magic) das Hauptheer, weil er als Kurier gerade die Truppen trug. Ein Barbarian mit Attack 7 und Advanced Offense sammelte währenddessen Rohstoffe; unter ihm wäre dasselbe Heer 16 % stärker gewesen. In 108 Partien von K57 führt an 20 bis 25 % aller Tage ein Magie-Held. Neu ist `ownHeir 1.08`: Ein eigener Held ohne Aufgabe, der aus jedem Heer mindestens 8 % mehr macht als der Hauptheld (ohne Artefakte gerechnet) und nach der Skill-Liste des Nutzers der bessere Führer ist, geht zum Haupthelden und übernimmt Heer, Artefakte und Führung. Eine erste Fassung war falsch: Sie maß die Magie eines Helden an seinem eigenen kleinen Heer, ein Held der Stufe 1 mit einem Schadenszauber galt so als besserer Anführer und nahm einem stärkeren das Heer ab. Aufgefallen ist das beim Lesen der Protokolle, nicht an der Siegquote. Jetzt zählt die Magie am Heer des Haupthelden, und die Klasse des Neuen darf nicht schlechter sein. `oh3` (S, 152 Partien über 28 Tage, K57 mit gegen K57 ohne die Regel): sechs Helden wurden berufen, alle sechs trafen den Haupthelden binnen zwei Tagen und behielten die Führung. Die Regel greift also selten (eine von 25 Partien) und verändert die Siegaussicht über alle Partien nicht messbar (0,500 ± 0,002 an jedem Tag). Ab Tag 35 der Partie des Nutzers nachgespielt: Das Hauptheer hat an Tag 37 101.600 statt 85.000 an Truppen, nach der Schlacht 84.900 statt 61.700 und an Tag 45 80.200 statt 60.600.
- **Ein Plan mit Ruhetagen**: Die Citadel stand für Tag 13 im Bauplan, war bezahlbar und blieb liegen; an Tag 14 belegte der Gral den Bauplatz. Ursache war die Darstellung des Plans: Er konnte nur „ab heute k Tage nichts bauen" ausdrücken, nicht „heute bauen und danach für die Truppen am Montag sparen". In 80 Partien von K57 blieben so 5,4 % der Bautage leer, obwohl das nächste Gebäude bezahlbar war. Die Ruhetage sind jetzt ein Muster (Bit je Tag, `wait`), die Suche probiert Blöcke innerhalb der nächsten elf Tage. Im Labor (S, 72 Läufe über 28 Tage, Bauplan jeden Tag neu) bringt das an Tag 14 +4,1 ± 0,8 %, an Tag 28 +4,7 ± 0,7 % Truppen und lässt weniger Gold liegen (1.805 statt 3.127), in der ersten Woche (156 Läufe) ist kein Tag schwächer (Tag 7 +2,5 ± 0,6 %). In 24 Partien mit Protokoll blieb ein bezahlbares Gebäude an 8,8 statt 14,6 % der Tage liegen, das Castle stand in 8 statt 5 Partien, Mess Hall in 17 statt 12. Muster über den ganzen Horizont und eine Regel „bei Gleichstand heute bauen" brachten nichts. Auf M bringt es nichts (Tag 28 −1,8 ± 1,5 %) und bleibt dort aus.

- **Die drei großen Schlachten nachgestellt** (`lx31b`, `lx31r`, `lx31p`, 204 Schlachten, das gegnerische Heer in drei Größen): Gegen einen Gegner, der steht und schießt, gewinnt die KI ab dem 1,1-Fachen (Tag 24 und 37), an Tag 41 schon ab dem 0,75-Fachen ihrer eigenen Rechnung. Ihre Einschätzung auf der Karte stimmt also. Führt unsere eigene Kampf-KI das Heer mit 50 bis 58 Grand Elves aus der Ecke heraus, verliert die Stronghold-Seite noch mit 1,7-facher Stärke, auch unter BattleAI und MMAI. Wie man eine solche Ecke aufbricht, ist offen.

##### S (`e58`, `f58`, `sf`)

- `e58` (Tag 1 bis 8, 248 Spalten, 640 Zeilen): Streuung der z-Werte 0,99, keine Zahl hebt sich ab. K57 ist in Woche 1 gut abgestimmt.
- `f58` (Tag 9 bis 28, 303 Spalten, 1.024 Zeilen, 2.048 Partien): Streuung 1,02 ± 0,04. Am stärksten `duelRounds 3` (−0,021), `townSpellValue 600` (+0,020), `planCitadel 1500` (+0,017), höhere Angriffsschwellen `strike` und `duelUpper` (−0,017, −0,016).
- **Gemeinsamer Schritt** (`sf`, `sg`): Alle Zahlen von `f58` ein kleines Stück in ihre bessere Richtung (`w1`, ab Tag 9): 0,548 ± 0,023 auf 79 gesehenen und 0,508 ± 0,017 auf 160 frischen Karten, zusammen +0,021 ± 0,014. Doppelte Weite verliert (0,486 ± 0,020). **Alles zusammen** (`js59`, 160 frische Karten, beide Seiten, 28 Tage, 640 Partien): Kampfregeln, Ruhetage im Bauplan, `chestGold 1` und `joinForces` gewinnen 0,534 ± 0,019 gegen K57, mit dem gemeinsamen Schritt `w1` dazu 0,547 ± 0,021. Der Schritt allein bringt auf denselben Karten +0,012 ± 0,019, mit den beiden früheren Reihen zusammen +0,018 ± 0,011 (z 1,6; festgelegt waren vorher 1,5). Er ist übernommen: 137 Zahlen mit |z| ab 0,7, gültig ab Tag 9.
- **Einzelne Ideen** (`s58a`, 960 Partien; `w58a`, `w58b`, 626 Partien): Den ersten Tag im Bauplan nicht bevorzugen (`planLeave 0`) −0,037 ± 0,018, obwohl das Labor 3 % mehr Truppen in Woche 2 versprach. Früher Angriff 0,489, drei früh gekaufte Helden 0,395, Städte und Minen nach gemessenem Wert 0,524 und auf mehr Karten 0,480: alle verworfen. `chestGold 1` (Haupthelden nehmen aus Truhen Gold) +0,017 ± 0,008 über zwei Reihen.
- **Was Gebäude wert sind** (2.700 Partien auf gleichen Starts): Cyclops Cave bis Tag 7 +0,17, Citadel bis Tag 7 +0,09, Town Hall +0,04, Marketplace und Mess Hall nichts.
- **Wann sich ein Angriff lohnt** (2.629 Schlachten): im offenen Feld ab 0,9-facher Stärke, auf eine Stadt ab 1,1-facher, mit mehr eigenen Städten ab 1,3-facher. Hat der Gegner mehr Städte, gewinnt, wer bei etwa gleicher Stärke angreift, 61 bis 70 %, wer wartet, 31 bis 40 %.
- **Wie der Hauptheld geschlagen wird** (1.120 Partien, 748 Angriffe): Mehr als die Hälfte trifft ihn an Abenden, an denen er sich für sicher hielt; bei gleich starken Heeren gewinnt der Angreifer rund 80 %.

##### Der Bauplaner

- **Befund**: Sein Plan lag im Mittel 5,8 % (M) und 4,6 % (S) unter dem besten bekannten. Eine kühlere Suche (`planCool`: Anfangshitze 0,5 statt 3,0, ein langer Durchlauf statt mehrerer kurzer) halbiert den Abstand bei gleicher Rechenzeit; vier Wochen Tag für Tag geplant bringt das im Labor 2,5 bis 3,7 % mehr Truppen. Auf S dazu `planTries 24000` (+1,4 ± 0,6 %, 0,2 Sekunden je Zug).
- Er rechnet 1,3- bis 1,4-mal so schnell (Liste der fehlenden Gebäude, frühes Überspringen unbezahlbarer Tage), Plan für Plan gleich.
- Neu kennt er den Tausch Rohstoff gegen Rohstoff (`planBarter`). Auf M +0,009 (z 1,3, `em58`), dort eingeschaltet (`planBarter 1`). Auf S ohne Wirkung (−0,005 ± 0,011, `f58`), dort aus.

##### Belagerungen und Schlachten (`b58` bis `b62`)

- **Bewertung einer Belagerung** (`siegeEval 0.5`): Turmfeuer der nächsten Runden, Läufer weit weg vom Weg durch die Bresche und zugesperrte Läufer zählen in der Stellung mit (`evalSiege`, `evalFire`, `evalWay`, `evalShut`; Gewichte aus 1.200 nachgestellten Schlachten). Gegenprobe auf 189 frischen Belagerungen, beide Seiten gespielt: +0,050 ± 0,010 vom übrigen Heer bei 6,3 statt 7,4 Sekunden Rechenzeit.
- **Alle Zahlen der Kampf-KI auf einmal** (`b62`, 37 Spalten, 512 Zeilen, 1.024 nachgestellte Schlachten): Hier streuen die z-Werte mit 1,56 ± 0,12, es gibt also echte Wirkungen: `duelPlain 1` ist nötig (z 4,3), `duelPasses 1` schadet (z −2,3), `siegeSearch 15` bringt in Belagerungen +0,026 (z 2,9). Der gemeinsame Schritt in Richtung der übrigen Befunde (`duelPower 1.5`, `duelSpells 11`, `duelSamples 6`, `battleNextPct 20`) verlor auf 240 frischen Schlachten (`b63`: −0,024 ± 0,011, doppelte Weite −0,003 ± 0,011). Die Werte bleiben, nur `siegeSearch 15` kommt dazu.
- **Schwächen suchen statt Zahlen drehen** (`pil1` bis `pil3`): Dieselbe Seite derselben Schlacht führen nacheinander unsere Kampf-KI, MMAI und BattleAI, der Gegner bleibt gleich. Unsere behält im Mittel 0,26 mehr vom Heer als BattleAI und 0,19 mehr als MMAI (260 Heere, Feld und Belagerung). Wo eine andere klar besser ist, steckt ein Fehler; am Ende war das nur noch in zwei Schlachten so:
- **Abwarten verboten ohne eigene Schützen** (`outranged()`, eine alte Regel): Hatte unser Heer weder Schützen noch Zauber, musste jede Einheit sofort vorlaufen, auch wenn der Gegner ohnehin kommt. Ohne die Regel bleiben auf frischen Sätzen im Feld +0,149 ± 0,039 vom Heer mehr übrig gegen BattleAI und +0,031 ± 0,022 gegen die eigene KI, bei 105 Belagerungen +0,131 ± 0,029 und +0,043 ± 0,022. Abwarten kostet nirgends etwas (`wo3`, 680 Schlachten). Regel entfernt.
- **Zaubern statt vorzulaufen**: Ogre Magi blieben vor schießenden Wachen stehen und zauberten Bloodlust, jede Runde für eine Salve. Gegen neutrale Schützen gibt es keinen Kreaturenzauber mehr anstelle eines Schritts nach vorn: +0,048 ± 0,017 (219 Wachkämpfe). Gegen Helden schadet dieselbe Regel (−0,025 ± 0,013), dort gilt sie nicht.
- **Atem und Flächenangriffe**: siehe oben, Partie des Nutzers.

##### M (`em58`, `ems1`, `cm58b`)

- `em58` (Tag 1 bis 11, 277 Spalten, 512 Zeilen, 1.024 Partien): Streuung der z-Werte 1,10 ± 0,04. Anders als auf S gibt es hier echte Wirkungen. Am stärksten ist, welcher Held das Heer führt (`leadClass 3` gegen 0: +0,036, z 5,6). Dann folgen `chestGold 1` (−0,024, z −3,8: Gold statt Erfahrung aus Truhen nimmt der Hauptheld nur auf S), `guardWeekFree 5` und `planHall 1` (je −0,018, z −2,9), `warFocus 0.4` und `planSell 2` (je +0,014). Die ruhigere Suche im Bauplan (`planCool`) bringt auf M in Partien nichts (−0,008, z −1,2) und bleibt dort aus.
- **Gemeinsamer Schritt** (`ems1`, 160 Karten, beide Seiten, 320 Partien): 110 Zahlen mit |z| ab 0,7 ein Stück in ihre bessere Richtung, gültig bis Tag 11 (Abschnitt `"72-107"` im Profil): Siegaussicht an Tag 12 0,557 ± 0,010 gegen K57 (z 5,7), der größte Gewinn auf M bisher. Gegenprobe über vier Wochen auf 43 frischen Karten (`cm58b`, 86 Partien, ganzes M-Profil von K58 gegen K57): 57,6 ± 1,6 % an Tag 12, 58,5 ± 2,1 % an Tag 22 und 59,0 ± 2,4 % am Ende.
- **Befunde** (gleiche Starts, 640 bis 850 Partien): Sägewerk oder Erzmine in Woche 1 +0,05 bis 0,07, eine Stufe mehr beim Haupthelden +0,04, Capitol bis Tag 17 +0,08, Castle bis Tag 14 +0,06; Truppen, die in Woche 2 in Städten warten, −0,009 je 1.000, beim Haupthelden +0,005. Jeder Tag, den der Hauptheld sein Gebiet früher verlässt, +0,016.
- Die KI verkaufte Holz, Erz und Kristall, die ihr binnen einer Woche für das nächste Gebäude fehlten (`planKeepNeed`, `tradeForeign`). In Partien brachten beide Schalter nichts: `planKeepNeed` −0,007 auf M und −0,016 auf S (z −2,0), `tradeForeign` −0,001. Beide bleiben aus.
- Ein vierter bis sechster Held in Woche 1 bringt bis Tag 15 nichts (90 Partien, 0,50 ± 0,02). Vorsicht: Die Tabelle der Siegaussicht belohnt die Zahl der Helden, solche Reihen nur mit der Tabelle ohne Heldenzahl lesen.

##### L (`l58`, Kontrolle)

- Gewonnen gegen Nullkiller2+BattleAI (Tag 80) und FairAI (Tag 84); eine Partie gegen FairAI blieb nach 200 Tagen offen. Der einzige gangbare Weg zum Gegner führte an Red Dragons vorbei (28 am Anfang, 250 am Ende). An 44 Tagen hätten sie nach der Rechnung der KI 5 bis 16 % ihres Heeres gekostet. Ein Ziel waren sie einmal (Tag 162) und wurden wieder aufgegeben, weil kleine Ziele in der Nähe je Tag mehr einbringen; so pendelte der Hauptheld 100 Tage zwischen denselben Gegenden. Dazu verbot `strikeDays 7` Märsche von sieben bis zehn Tagen mit zwei- bis sechsfacher Übermacht, und 2,3 Millionen an Truppen lagen in den Städten, weil alle acht Helden mehr als drei Tage weg waren. Das ist die nächste Aufgabe.
- In der letzten Stadt lässt die Vorsicht jetzt mit der Zeit nach (`raceTire 3`, M und L): Vorher blieb der Hauptheld dort wochenlang, solange er nicht dreimal so stark war wie das nächste Heer (`rt58` auf M: +0,012 ± 0,040).

##### Gegen Menschen

- **Zwei Vorsichtsregeln verworfen** (`r58`, 49 gleiche Starts gegen R, das wie ein Mensch früh angreift): Wer die Reichweite eines gesehenen Heeres samt Straßen und Stiefeln rechnet (`foeReach`) oder ein starkes Heer meidet, solange es nah ist (`foeCare`), wird auf offenem Feld ein Fünftel seltener überfallen (0,76 auf 0,61 und 0,59 je Partie), gewinnt aber weniger: −0,060 ± 0,034 und −0,041 ± 0,028. Die Vorsicht kostet mehr Zeit, als sie an Heeren rettet.

##### Aufgeräumt und beschleunigt

- Sechs verworfene Regeln der Abenteuer-KI, 29 Schalter der Kampf-KI und alle nicht mehr benutzten Funktionen sind entfernt (`DeepSearch.h`, `Puppet.*`, zusammen rund 4.200 Zeilen); die Vergleichspartien auf S und M (16 und 11) verlaufen Zug für Zug gleich.
- Eine Zahl im Profil darf als `"name@N"` stehen und gilt dann nur bis Tag N; der allgemeine Wert gilt danach.

##### Offen bei der Pause vom 01.01.2027 (Wort des Nutzers)

- **Ein stärkerer Gegner nach Menschenart**: Der Prüfgegner R ist schwächer als der Nutzer (Heldfaktor 1,19 gegen 1,37 an Tag 23). Vorbereitet ist einer mit den Werten von K58, der steht und schießt, 30 % mehr Einkommen und doppelte Erfahrung bekommt. Zuerst verlorene Partien lesen, dann Zahlen gegen ihn messen.
- **M ab Tag 12**: Die große Reihe für Tag 12 bis 28 (`fm59`, 326 Zahlen) ist vorbereitet, danach eine zweite Runde für Tag 1 bis 11 von den neuen Werten aus.
- **L**: Drei Partien blieben nach 200 Tagen offen (`l58` Partie 18, `z58l` Partien 26 und 28). Der Hauptheld saß in seinem Gebiet fest, die Stadt des Gegners lag hinter Wachen, die 10 % je Woche wachsen. Die Partien 26 und 28 liefen auf den Vorlagen ExtremeIIXL und ExtremeXL: Auf allen sechs Karten dieser beiden Vorlagen steht auf dem schwächsten Weg zum Gegner eine Wache mit 282.000 bis 457.000 Stärke an Tag 1, und keine der fünf Partien darauf (seit K52) wurde je entschieden. In Partie 26 hätte ein Ausgang aus dem eigenen Gebiet von Tag 74 bis 112 nach der Rechnung der KI 15 bis 21 % des Hauptheeres gekostet. Nur an einem Tag (103) war er ein Ziel, an allen anderen galt er als „nicht lohnend": Eine Wache zählt nur an Tagen als Ausweg, an denen die Regel sie für bezahlbar hält. Danach wuchs sie schneller als das Heer. Nächste Schritte: den billigsten Ausweg früh nehmen und dabei bleiben, Helden auch von weiter weg zu wartenden Truppen rufen, alle Werte von M auf L probieren (`l59a`).
- **Ohne Sägewerk und Erzmine** rechnet der Bauplan bis Tag 21 an jedem Tag mit beiden „in drei Tagen". In einer Partie der Schlussprüfung baute die KI deshalb von Tag 6 bis 18 nichts. Betroffen sind 1 bis 3 % der Seiten auf S und rund ein Zehntel auf M; im Labor brachte eine kürzere Frist an Tag 14 rund 6 % mehr Truppen, an Tag 21 und 28 nichts Sicheres.
- **Wenige Helden in langen M-Partien**: Nach jedem verlorenen Helden stellt die KI sieben Tage lang höchstens den zweiten ein. In einer verlorenen Partie hielt sie so 50 Tage lang null bis zwei Minen gegen fünf bis sieben.

#### Schlussprüfung K58 (`z58_*`, frische Karten, ganze Partien)

Schwellen vorher festgelegt (`tests-vorab.md`): 50 von 54 gegen BattleAI, 25 von 27 gegen MMAI, 23 von 27 gegen FairAI, mindestens die Hälfte gegen K57 und K56 zusammen, gegen R höchstens drei Siege weniger als K57 auf denselben Starts (auf beiden Seiten des Vergleichs `foeHumans 0`: Die Vorsichtsregeln, die sonst nur gegen Menschen gelten, wirken dann auch gegen R).

| Größe | Gegner | Partien | gewonnen | verloren | offen |
|---|---|---|---|---|---|
| S | Nullkiller2 + BattleAI | 54 | 54 | 0 | 0 |
| S | Nullkiller2 + MMAI | 27 | 27 | 0 | 0 |
| S | FairAI | 27 | 27 | 0 | 0 |
| S | K57 | 54 | 28 | 26 | 0 |
| S | K56 | 54 | 33 | 21 | 0 |
| S | R (steht und schießt, 30 % Aufschlag), K58 | 53 | 41 | 12 | 0 |
| S | dieselben Starts, K57 | 53 | 36 | 17 | 0 |
| M | FairAI | 11 | 9 | 2 | 0 |
| M | Nullkiller2 + BattleAI | 10 | 10 | 0 | 0 |
| M | Nullkiller2 + MMAI | 5 | 5 | 0 | 0 |
| L | FairAI | 4 | 4 | 0 | 0 |
| L | Nullkiller2 + BattleAI | 4 | 3 | 0 | 1 |
| L | Nullkiller2 + MMAI | 2 | 1 | 0 | 1 |

### Offen nach K52

- **Hauptheld ohne Aufgabe** (`idlemain.py`, `idlekind.py`, 156 S-Partien gegen K51, Tag 3 bis 21): Hatte er mit 10.000 und mehr Truppen acht Tage und länger kein Ziel, gewann er 1 von 10 Partien, sonst 65 %. Drei Sitze von
  52: Zweimal versperren Wachen jeden Weg, einmal liegen die Startstädte einen Tag auseinander und beide Haupthelden stehen wochenlang in ihrer Stadt. Zu prüfen: Wirtschaft statt Truppen, solange er nicht hinauskann;
  Holz und Erz rechtzeitig kaufen (auf 50 rot lagen 10.310 Gold mit 0 Holz und 0 Erz neben einem Marketplace).
- **Angriff bei über 85 % vorhergesagtem Verlust**, obwohl der Hauptheld hinter Mauern sicher steht (36 rot, Tag 21: 94 %, Partie verloren). Die Grenze von 95 % ist Regel 1 des Nutzers, also erst fragen.
- **Truppen beim Haupthelden** (`clashconc.py`, `clashconc2.py`, 309 erste Treffen zweier Heere über 5.000 im Feld, S gegen K51): Der Hauptheld führt dabei im Mittel 82 % aller Truppen seiner Seite, bei K51 ist es genauso.
  In 75 der 142 verlorenen Treffen wäre unser Heer mit allen Truppen mindestens so stark gewesen wie das des Gegners (Verhältnis im Median 0,83, mit allen Truppen 1,04). An Tag 4 bis 11 liegen 10 bis 12 % aller Truppen in
  unseren Städten, die er sofort gebrauchen könnte, an Tag 22 bis 25 dort und bei anderen Helden 20 bis 29 %. An jedem vierten Tag warten in mehreren Städten zusammen im Median 16 % seines Heeres, in keiner genug für einen
  Kurier (`supplyShare 0.1`, mindestens 1.500, ohne Helden am Ort 3.000). Vorschlag: kleinere Ladungen, ein Kurier sammelt in mehreren Städten, und ein Helfer nimmt mit, was in der Stadt liegt, bevor er zum Haupthelden läuft.
  Auf M gegen Nullkiller2 führt der Hauptheld nur 48 bis 66 % unserer Truppen, der von Nullkiller2 83 % (Tag 28); 27 % der Ladungen, die warten, sind zu klein für einen Kurier.
- **Wachen nach ihrer Art** (`fitspeed.py`, `fitkindrule.py`, 8.288 Kämpfe des Haupthelden auf S und M): Die durchgespielte Schlacht sagt gegen langsame Wachen (Speed bis 5, ohne Schuss) das 2,8-Fache des wirklichen Verlusts
  voraus, gegen Schützen das 2,4-Fache, gegen schnelle (ab 8) nur 0,75 davon. `lossFit` gleicht nur den Durchschnitt aus: Langsame kosten 0,55-mal so viel wie danach erwartet, mittlere (6 und 7) 0,85-mal, schnelle 1,6-mal,
  Schützen so viel wie erwartet. S und M ergeben dieselben Werte. Mit einem Faktor je Art sinkt der Fehler in Truppen auf der nicht angepassten Hälfte um 8 bis 10 %. Schalter `guardKinds` (Zweig für K53). Offen ist, wie viele Kämpfe
  gegen langsame Wachen wir zu Unrecht ablehnen: Bei gleicher Stärke sagt die Vorhersage in 7 bis 36 % eine Niederlage voraus, verloren ging von 7.700 geführten keiner (`kindbench.py` stellt sie nach).
- **Wer das Heer führt** (`herotier.py`, `herotier2.py`, 859 S-Partien mit Claude AI auf beiden Seiten, 272 verschiedene Seitenstarts, Anführer an Tag 3): Mit einem Barbarian gewinnt die Seite 58 % (± 3), mit einem Battle Mage
  29 % (± 4), gegeneinander 72 : 28. Führt nach einem Start mit Battle Mage ein angeworbener Barbarian, sind es 54 %. Die Heere sind bis Tag 7 gleich groß. In 14 von 129 Starts lief ein Knight, Ranger, Beastmaster oder Chieftain
  mit, durfte aber nicht führen, weil `leadClass 3` nur die eigene Fraktion zulässt. Schalter `leadForeign` ist gebaut (Zweig für K53).
- **Ballista**: Die Vorhersage eines Heldenkampfs kennt nur die Truppen, keine Kriegsmaschinen. Von den 16 Helden von Stronghold gewinnt genau einer öfter, als sein Heer es erwarten lässt (`duelhero3.py`, 423 Kämpfe mit
  2.000 und mehr Truppen auf beiden Seiten): Gurnisson, der mit Ballista und Artillery beginnt, als hätte er 23 % mehr Truppen, in den ersten zwei Wochen 38 % (± 12). Nachgestellt (`balbench.py`, 192 Kämpfe gleicher Heere):
  In Woche 1 ist die Ballista so viel wert wie 15 % mehr Truppen, mit Artillery 23, 34 und 41 % (Basic, Advanced, Expert); in Woche 3 2, 10, 17 und 20 %. Wer ihn bei 1,0- bis 1,2-facher Stärke angriff, gewann 3 von 8 Kämpfen, gegen
  die anderen Helden 35 von 40. Der Schalter `machines` (Zweig für K53) nimmt die eigene Ballista und die eines Helden, der mit einer beginnt, in Vorhersage und Kampf-KI auf.
- **Woche 1 gegen K51** (`weekone.py`, 156 S-Partien): An Tag 4 bis 7 ist unser Hauptheer 12 % schwächer. Wir haben 5 % mehr Truppen, aber der Hauptheld führt 76 statt 82 % davon, und wir verlieren bis Tag 8 3.700 statt 2.300 an
  Wachen. Dafür halten wir mehr Städte (1,75 gegen 1,12 an Tag 5) und haben mehr Einkommen. Was an Wachen verloren geht, hängt nicht mit dem Ergebnis zusammen (`guardcost.py`, 173 Partien).
- **M: Suche nach der Heimat des Gegners**: In 2 von 9 Siegen gegen Nullkiller2 war sie erst an Tag 39 bis 41 bekannt, obwohl wir seit Tag 9 bis 17 anderthalbmal so stark waren.
- **Marsch durch ein Tor nicht abbrechen**, wenn der Ruf nach Hause kommt und die Stadt des Gegners schon näher ist als die eigene (rsx 11).
- **Woche 1 gegen einen Gegner, der selbst angreift**: bis Tag 7 fallen auf beiden Seiten gleich viele Hauptheere. Auf 99017 (Startstädte 21 Felder auseinander) geht unser Hauptheld an Tag 1 bis vor die Stadt des Gegners,
  ohne sie zu kennen. Ein fremder Späher in den ersten drei Tagen heißt, dass das Heer nahe ist: In 14 Partien, in denen nur ein leichter Held zu sehen war, wurde das Hauptheer in 43 % bis Tag 7 geschlagen, sonst in 12
  bis 22 %. `foePrior` rechnet erst ab Tag 5 mit einem unsichtbaren Heer; ab Tag 2 damit zu rechnen brachte gegen K42 nichts (0,400 ± 0,131 aus 21 Partien, Abschnitt „Mehr Vorsicht").
- **Zahl hinter „few" und „lots"**: Das Spiel zeigt Heere anderer Spieler nur in Spannen, wir nehmen überall 0,33 der Spanne (`foeShare`). 1.154 Heere von Haupthelden (`handcount.py`): Hinter „1 bis 4" stehen im Mittel 3,0
  statt 2,0, hinter „20 bis 49" 28 statt 30. Je Spanne ein eigener Anteil senkt den Fehler von 0,13 bis 0,14 auf 0,105 (im Logarithmus) und nimmt die Schieflage von 5 %. Anlass: rsx-Partie 12, ein Heer mit je vier Cyclopes und
  Rocs auf 15.746 geschätzt, wirklich 23.336.
- **Nacht nach Vorhersage**: Beim Angriff entscheidet die durchgespielte Schlacht mit, für die Nacht nur das Verhältnis der Stärken.
- **Lange Partien gegen einen Gegner, der sich hält**: Der Kriegsplan hält das Einkommen wochenlang bei 2.000. Nach Tag 21 bindet die Wettlaufregel den Haupthelden nicht mehr an seine einzige Stadt.
- **Erfahrung**: Wachen zählen 0,6 Gold je Punkt, Truhen und Learning Stones rund 9.000 Gold je Stufe (`statHorizonArmy` 500.000 ist für S viel zu groß). Achtmal so viel für Wachen brachte keine Siege mehr.
- **Nacht ohne sicheren Platz** (`nightrisk.py`, `fleedist.py`, 132 S-Partien gegen K51): Steht unser Hauptheld abends draußen und reicht ein Gegner bis zu ihm, der mehr als 1,1-mal so stark ist, ist sein Heer am nächsten Abend in
  27 von 54 Fällen geschlagen, sonst in 2 %. Auf M gibt es dagegen das Nachtlager (`safeNights`). Auf S ändert es nichts (Tabelle „Gegen K51 geprüft und nicht übernommen"): Dort liegt selten ein besserer Platz in Reichweite. Dort bringt es viel, wenn ein Platz außer Reichweite liegt (2 von 59 geschlagen), und wenig, wenn keiner da ist (18 von 40). Zu
  prüfen: einen Tag früher umkehren; in die nächste Stadt mit Citadel; Truppen einem Helfer mitgeben; selbst angreifen, solange es knapp ist.
- **Warten in der falschen Stadt** (rsx 12, Startwert 9902): An Tag 5 bis 7 stand der Hauptheld mit 12.500 in einer Stadt ohne Mauern, einen halben Tag neben K51s 16.300, während in der Hauptstadt 1,5 Tage weiter 4.100 Truppen lagen
  und 10.600 am nächsten Tag kamen. An Tag 7 wurde er dort geschlagen.
- **Ein Ziel wird für den Tag aufgegeben, obwohl nur ein eigener Held im Weg stand** (4 Fälle in 23 S-Partien, Beute bis 4.950): `noPingPong` zählt auf einem Weg mit Zwischenzielen schon die zweite Wahl desselben Schritts, auch wenn
  der Held dazwischen nur gewartet hat, bis der andere auswich.
- **L**: Weg zu einer richtig geratenen Heimat; das unsichtbare Hauptheer des Gegners.
- Aufräumen: verworfene Belagerungsschalter `siegeStall`, `siegeCommit`, `siegeApproach`, `siegeStorm`, `siegeFinish`, `siegeFinishPct`.

## Warum Partien offen bleiben (24.12.2026 abends)

Von 306 Partien, die an Tag 112 offen waren (Tests 3 und 4, Sichtung 5), standen **196 bei vier oder mehr Städten gegen
eine**. Die stärkere Seite hatte im Mittel 741.000 bei ihren Helden (Hauptheld 610.000) und 381.000 in Garnisonen, die
schwächere 429.000 – fast alles beim Haupthelden in der letzten Stadt. In Test 4 waren das 38 der 84 offenen Partien, mit
Claude AI als stärkerer Seite.

Drei Ursachen, jede an wiederholten Partien mit Log gelesen (`arena/run_tournament.py --only-matches` spielt einzelne
Partien eines Laufs mit ihren Startwerten nach; ohne die Schalter ist die Wiederholung über 113 Tage identisch):

| Ursache | Beleg | Schalter (alle aus) |
|---|---|---|
| **Fehler:** Ein Held in der Garnison wird doppelt gezählt – als Held am Tor und noch einmal als Armee im Stadtfenster. Die Hürde für die Belagerung liegt gegen einen Helden mit Faktor 1,7 beim 3,1-Fachen seiner Stärke statt beim 1,95-Fachen. | Lauf 923, Partie 2, Tag 87–112: „defenders 476.678, danger 715.017 (walls counted), ours 714.565 – too strong"; gezählt: Stadt 176.586 + Held 176.586 × 1,70 | `garrisonOnce 1` |
| Die letzte Stadt eines Gegners zählt wie jede andere: ~280.000 Gold an Tag 100. Die Belagerung „kostet" in Truppen ebenso viel, weil Truppen bei vollem Goldspeicher teuer gerechnet werden – kein Ziel. Dazu hält die Regel „Stadt nicht allein lassen" (`townGuard`) den Haupthelden in der eroberten Stadt. | Lauf 903, Partie 2 mit `rally`: 1.300.000 gegen 484.000 hinter Mauern, 1,4 Tage entfernt, „has no target" | `finish 1` (`finishWorth` 2 Mio.) |
| Die Truppen kommen nicht an. Der Hauptheld steht Tage entfernt in einer eroberten Stadt; für einen Nachschub ist er zu weit (`supplyDays 4`), heim kann er nicht, weil der gegnerische Hauptheld knapp stärker ist. | Lauf 903, Partie 2: Hauptheld Tag 62–112 mit 86.000–340.000, zu Hause 210.000–1.190.000; `muster 1` ruft, aber der Held bleibt stehen | `rally 1` |

Gepaarte Wiederholung von Test 4 mit den drei Schaltern (erste Fassung des Sammelns, Stand `p8`; dieselben Partien, dieselben
Startwerte 900–909; von mir nach 60 Partien angehalten, weil das Sammeln inzwischen überarbeitet war):

| | Siege | Niederlagen | offen |
|---|---|---|---|
| Test 4 (dieselben 60 Partien) | 19 | 7 | 34 |
| mit `garrisonOnce 1`, `finish 1`, `rally 1` | 32 | 7 | 21 |

13 offene Partien wurden Siege, eine eine Niederlage, eine Niederlage ein Sieg, ein Sieg blieb offen. Gepaart (Sieg 1,
offen 0,5, Niederlage 0): **+0,108 ± 0,066**. 17 Partien blieben bis zum Ende identisch.

Aus Wiederholungen einzelner Partien wurden danach zwei Regeln enger gefasst: `finish` gilt nur, wenn der stärkste bekannte
Held des Gegners in dieser letzten Stadt steht (sonst endet mit der Stadt nichts – die Armee kommt für unsere Städte);
`rally 1` sammelt nur, solange jeder bekannte Gegner nur noch eine Stadt hat (bei drei Städten je Seite nahm das Sammeln die
stärkste Armee zwei Wochen vom Brett). Das Sammeln selbst: jede Stadt einmal je Runde, der Held im Tor einer Stadt lädt
und übergibt, zugestellt wird, sobald der Weg frei ist; ein Gegner, vor dessen Stadt unser Hauptheld steht, zählt für den
Weg nur im Umkreis eines halben Tagesmarsches; muss der Sammler warten, kommt der Hauptheld, wenn sein eigener Weg sicher ist.

Messungen dazu, in der Reihenfolge, in der sie liefen:

| Lauf | Stand | Ergebnis |
|---|---|---|
| Test 6, sequenziell im Spiegel (Claude AI mit den drei Schaltern gegen Claude AI ohne), erste Fassungen | `p12` | 21 : 11, 22 offen (54 Partien), nicht entschieden – von mir angehalten, weil eine wiederholte Partie den Mangel an `finish` zeigte |
| Test 7, ebenso, Endfassung | `p14` | 14 : 9, 13 offen (36 Partien), nicht entschieden – von mir angehalten: Die Messgröße taugt hier nicht. Bei getauschten Sitzen gewinnt im Spiegel meist dieselbe Farbe; jedes solche Paar zählt als ein Sieg und eine Niederlage, die Schalter wirken nur in den Patt-Partien (drei Umwandlungen, kein Gegenfall). |
| **Test 8**, gepaarte Wiederholung aller 144 Partien von Test 4 gegen FairAI V170, Endfassung; vor der ersten Partie festgelegt: es zählt die gepaarte Differenz mit ihrem 95-%-Intervall | `p14` | siehe unten |

| Test 8 | Siege | Niederlagen | offen |
|---|---|---|---|
| Test 4 | 40 | 20 | 84 |
| dieselben Partien mit `garrisonOnce 1`, `finish 1`, `rally 1` | **66** | 19 | 59 |

| aus (Test 4) → wird | Sieg | offen | Niederlage |
|---|---|---|---|
| Sieg (40) | 39 | 1 | 0 |
| offen (84) | **26** | 57 | 1 |
| Niederlage (20) | 1 | 1 | 18 |

Gepaart (Sieg 1, offen 0,5, Niederlage 0): **+0,094 ± 0,036**. 63 Partien blieben bis zum Ende identisch. Anteil an den
entschiedenen Partien: 78 % statt 67 %.

Nachträglich für die Spiegeltests ausgewertet (`arena/pair_mirror.py`; die Messgröße habe ich nach den Läufen gewählt, nicht
davor): Die beiden Partien eines Startwerts mit getauschten Sitzen bilden ein Paar, gezählt wird das Mittel der beiden
Ergebnisse der Seite mit der Änderung (0,5 = kein Unterschied).

| Lauf | Paare | Paarwertung | Paare „Sieg + offen" / „offen + Niederlage" |
|---|---|---|---|
| Test 5 (Stronghold ohne `firstShooter`, `riskCheck`, `courierCare`) | 42 | 0,595 ± 0,060 | 12 / 4 (dazu 4 × Sieg + Sieg) |
| Test 6 (drei Schalter, erste Fassungen) | 27 | 0,593 ± 0,075 | 11 / 1 |
| Test 7 (drei Schalter, Endfassung) | 18 | 0,569 ± 0,053 | 5 / 0 |

Für künftige Spiegeltests ist das die Messgröße: feste Zahl von Startwerten, Paarwertung mit 95-%-Intervall.

Tests 9 und 10 (25.12.2026 05:20–06:44, vor der ersten Partie festgelegt: Spiegel auf `p15`, `SH_S_1..3`, 112 Tage, je 20
Startwerte = 60 Paare; übernommen wird, was mit seinem Intervall über 0,5 liegt):

| Test | Änderung | Paare | Paarwertung | Folge |
|---|---|---|---|---|
| 9 | `maxTravelTurns 6` und `cityHallFirst 1` (Sichtung 6: 0,547 und 0,541) | 60 | 0,492 ± 0,060 | kein Unterschied – bleibt, wie es ist |
| 10 | ohne `skillOrder` und `skillArtifacts` (Sichtung 5 und 6: 0,542 und 0,555) | 60 | 0,525 ± 0,066 | kein gesicherter Unterschied – die Regeln des Nutzers bleiben |

Test 10 stand nach 12 Paaren bei 0,688 ± 0,137 und nach 27 bei 0,620 ± 0,099: Die feste Zahl von Paaren abzuwarten war nötig. Was die Messung nicht sagt: Sie gilt gegen FairAI V170, Stronghold gegen Stronghold,
auf `SH_S`. Gegen einen Menschen ist eine Folge des Sammelns nicht gemessen: Die Städte im Hinterland behalten nur ihren
schwächsten Stack, bis der Sammler zurück ist.

## Belagerungen (24.12.2026, Prüfstand `arena/siege_bench.py`)

Echte Belagerungen in der Arena: `--arena-genbattle` baut jetzt auch eine Stadt (Fort, Citadel oder Castle; Garnison
allein oder mit Held). Ein Stronghold-Held greift Städte von je sechs anderen Fraktionen an; Garnison 30 % oder 60 % des
Armeewerts; Stufe „mid" gegen Fort und Citadel, „late" gegen Citadel und Castle. Verteidiger: VCMIs BattleAI (er führt in
jeder Belagerung auch die Truppen von FairAI und Nullkiller2). Gepaart, Belagerung für Belagerung; Verlust = Anteil des
Armeewerts, verlorene Belagerung = 1,0; ± = 95 %. Sätze: `a` (192, Armeen wie sie kommen), `ck` (192, mit 6 bzw. 14 Cyclops
Kings), frisch zur Bestätigung `b` (384) und `cx` (384), `cu`/`cs` (384 Paare: Kings in einem Stack / zwei einzelne
abgeteilt), `nw` (192, Städte ohne Mauern, Garnison 40 / 80 %).

| Was | Belagerungen | Ergebnis | Folge |
|---|---|---|---|
| Stand bisher (BattleAI führt unsere Truppen): Satz `a` / `ck` / `b` / `cx` | 192 / 192 / 384 / 384 | gewonnen 96 / 93 / 94 / 95 %, Verlust 0,315 / 0,390 / 0,341 / 0,347 | Belagerungen kosten das Doppelte eines Kampfs gegen Wachen (0,153) |
| … nach Mauern (Satz `ck`): Fort / Citadel / Castle | 48 / 96 / 48 | 0,189 / 0,390 / 0,591; gewonnen 100 / 94 / 85 % | – |
| … wer stirbt (Satz `a`) | 192 | Läufer 25 %, Flieger 58 %, Schützen 15 % ihres eigenen Werts | Flieger gehen allein hinein |
| Cyclops schießen auf eine Mauer, bis ein Weg frei ist | 192 (`ck`) | −0,007 ± 0,015 | nein |
| … danach weiter auf Türme und Keep | 192 | −0,034 ± 0,018 | – |
| Cyclops schießen aufs Tor, bis irgendein Weg frei ist | 192 | −0,058 ± 0,020 | – |
| … danach auf Türme und Keep | 192 | −0,066 ± 0,022 | – |
| **Cyclops schießen aufs Tor, bis es fällt, dann wieder auf Truppen** (`siegeShots 1`) | 192 | −0,075 ± 0,022 (0,390 → 0,315; gewonnen 93 → 97 %) | Kandidat |
| dieselbe Regel, frische Belagerungen (`cx`) | 384 | **−0,036 ± 0,013** (0,347 → 0,311) | **trägt** |
| dieselbe Regel, Armeen wie sie kommen (`b`) | 384 | −0,009 ± 0,011 | wirkt nur, wo Cyclops da sind |
| Flieger warten, bis die Läufer hineinkönnen | 192 (`ck`) / 192 (`a`) | +0,005 ± 0,009 / +0,012 ± 0,014 | nein, wieder ausgebaut |
| **zwei einzelne Cyclops Kings abgeteilt** (`siegeSingles 2`), beide Seiten mit der Tor-Regel | 384 Paare | **−0,029 ± 0,014** (0,357 → 0,327); Castle −0,070 ± 0,030 (gewonnen 82 → 91 %) | **trägt** |
| dieselben zwei einzelnen Kings, beide Seiten mit Tor-Regel und eigener Suche (`siegeShots 1` + `siegeSearch 3`) | 384 Paare | **−0,061 ± 0,012** (0,332 → 0,271; gewonnen 95 → 98 %); Castle −0,098 ± 0,032 (gewonnen 84 → 95 %) | die Schalter verstärken einander |
| eigene Suche führt unsere Schützen (`siegeSearch 1`) | 192 (`a`) | −0,025 ± 0,011 | – |
| eigene Suche führt unsere Flieger (`siegeSearch 2`) | 192 | −0,014 ± 0,015 | – |
| eigene Suche führt unsere Läufer, sobald ein Weg frei ist (`siegeSearch 4`) | 192 | +0,023 ± 0,012 | nein |
| **eigene Suche führt Schützen und Flieger** (`siegeSearch 3`) | 192 | −0,041 ± 0,013 (0,315 → 0,274) | Kandidat |
| dasselbe, frische Belagerungen (`b`) | 384 | **−0,037 ± 0,012** (0,341 → 0,305) | **trägt** |
| Tor-Regel und eigene Suche zusammen (`siegeShots 1` + `siegeSearch 3`), gegen die Tor-Regel allein | 384 (`cx`) | −0,034 ± 0,009 (0,311 → 0,277; gewonnen 96 → 98 %) | zusammen 0,347 → 0,277: ein Fünftel weniger Verlust |
| Türme im Simulator (jede Runde Schaden auf die Einheit, die der Turm wählen würde), mit `siegeSearch 3` | 192 (`a`) / 384 (`b`) | −0,003 ± 0,008 / +0,005 ± 0,005 | kein Gewinn, wieder ausgebaut |
| eigene Suche verteidigt hinter unseren Mauern (`siegeDefence 1`), Angreifer FairAI V170 | 192 | Verlust des Angreifers +0,005 ± 0,019 | kein Unterschied, bleibt aus |
| Korrektur `fieldTowns` in Städten ohne Mauern, wir greifen an | 192 (`nw`) | an 0,218 (98 %), aus 0,330 (93 %): −0,112 ± 0,021 | Korrektur bleibt an |
| … wir verteidigen (Angreifer FairAI V170) | 192 | Verlust des Angreifers an 0,410 (gewonnen 89 %), aus 0,330 (93 %): +0,080 ± 0,022 | Korrektur bleibt an |

Warum das Tor: Hinter dem zerstörten Tor liegt kein Graben (die Brücke deckt ihn), hinter einer Bresche schon. Das Katapult
zielt ohne Ballistics von selbst und trifft das Tor nie, solange eine Mauer steht (`Catapult::getPotentialTargets`). Ein
Wandschuss ist gleich stark, ob ein Cyclops schießt oder zwanzig – deshalb lohnen einzelne.

Prognosen: Die Feldprognose (ohne Mauern) verspricht für Satz `a` 0,062 Verlust, wirklich sind es 0,315. Die Abenteuer-KI
schätzt Belagerungen aber nicht damit, sondern mit dem Quadratgesetz und einem Mauerfaktor 1,5 – der passt im Mittel
(0,340 gegen 0,353 wirklich). Nach Mauern getrennt passen 1,24 (Fort), 1,57 (Citadel), 2,11 (Castle); als Schalter
`wallsByFort` gebaut, in ganzen Partien aber eher schlechter (siehe Sichtung 2) → bleibt aus.

Castle bei kleinem Vorsprung (25.12.2026, Satz `fz`: 288 Belagerungen, späte Armeen mit abgeteilten Cyclops Kings, nur Castle,
Profil `p15`; je Zeile 24 Belagerungen) – die Frage dahinter: Darf die Hürde für die letzte Stadt sinken?

| Angreifer hat an Armeewert | Garnison allein: gewonnen / Verlust | Held in der Garnison: gewonnen / Verlust |
|---|---|---|
| 2,00-fach | 100 % / 0,325 | 88 % / 0,523 |
| 1,67-fach | 88 % / 0,421 | 54 % / 0,650 |
| 1,43-fach | 83 % / 0,540 | 54 % / 0,768 |
| 1,25-fach | 79 % / 0,600 | 50 % / 0,801 |
| 1,11-fach | 71 % / 0,670 | 33 % / 0,876 |
| 1,00-fach | 67 % / 0,692 | 25 % / 0,946 |

Nein: Gegen einen Helden im Castle ist unter dem Zweifachen jede Belagerung ein Münzwurf, und auch beim Zweifachen kostet sie
die halbe Armee. Die Hürde der Abenteuer-KI (Mauern 1,5 × Vorsprung 1,3) bleibt. Für die Patt-Partien auf M-Karten – fünf
Städte gegen eine, aber vereint nur das 1,3- bis 1,5-Fache – heißt das: Der Hebel ist das Belagerungsspiel selbst (K7), nicht
die Entscheidung, wann angegriffen wird.

## Sichtungen in ganzen Partien (24.12.2026)

Claude AI gegen Claude AI, Karten `SH_S_1..3`, 112 Tage, Versuchsplan mit 15 Themen (`--duel-plan`): in jeder Partie ist
jedes Thema bei genau einer Seite an. Wertung der Seite mit dem Thema: Sieg 1, Niederlage 0, offene Partie nach Material;
± = 95 %. Eine Sichtung findet nur große Wirkungen.

Sichtung 1 (54 Partien, 30 offen; von mir nach 9 Startwerten beendet, um Platz für Sichtung 2 zu machen):

| Thema | Wertung | Siege : Niederlagen |
|---|---|---|
| Heldenwahl (`heroChoice 1`, `heroSpecialty 1`) | 0,601 ± 0,087 | 16 : 8 |
| ohne `fieldTowns` | 0,567 ± 0,092 | 15 : 9 |
| ohne `tacticalTempo` / ohne `casterTargets` / `screens 1` / ohne `itinerary` / `heroBuildings 1` | 0,519 / 0,513 / 0,512 / 0,504 / 0,502 (je ± 0,096) | – |
| `campaignEdge 1.5` / `forecastPlans 1` / ohne `routePickup` / ohne `heroDuel` | 0,484 / 0,479 / 0,477 / 0,466 | – |
| ohne `campRecruit`+`battleNextPct` / ohne `screenPolicy` / `primaryByArmy`+`artifactCare` / Nebenstädte-Paket | 0,461 / 0,458 / 0,449 / 0,443 | – |

Sichtung 2 (144 Partien, 111 offen; Themen zum Beenden von Partien und Wiederholung der zwei auffälligen):

| Thema | Wertung | Siege : Niederlagen | Folge |
|---|---|---|---|
| `townWorth 1` | 0,548 ± 0,046 | 18 : 15 | Kandidat, nicht gesichert |
| `campaignEdge 2.0` | 0,529 ± 0,046 | 20 : 13 | Kandidat, nicht gesichert |
| ohne `fieldTowns` | 0,518 ± 0,047 | 19 : 14 | Verdacht aus Sichtung 1 nicht bestätigt; im Kampf ist die Korrektur klar besser (oben) |
| `surrender 2` / `secondArmy 1` / `siegeShots` (Tor, danach Türme) | 0,517 / 0,513 / 0,509 (je ± 0,047) | 18 : 15 / 20 : 13 / 20 : 13 | nichts Sicheres |
| `refillShare 0.4` / `townKeep 1` / `muster 1` / `siegePrize 3` / `threatSpend 1` | 0,499 / 0,493 / 0,486 / 0,486 / 0,486 | – | nichts zu sehen |
| Heldenwahl | 0,478 ± 0,047 | 15 : 18 | Sichtung 1 nicht bestätigt; beide zusammen 0,51 |
| `gather 2` | 0,476 ± 0,047 | 13 : 20 | eher schlechter |
| `wallsByFort 1` | 0,464 ± 0,046 | 9 : 24 | schlechter, bleibt aus |
| `race 1` | 0,386 ± 0,038 | 7 : 26 | **schadet** |

Sichtung 3 (156 Partien, 83 offen; beide Seiten mit `siegeShots 1`, `siegeSingles 2`, `siegeSearch 3`, `screens 1` im Profil
des Test-Stands; Themen: Nachschub, Kanten für den Angriff, Städte):

| Thema | Wertung (je ± 0,052) | Siege : Niederlagen |
|---|---|---|
| `townWorth 1` | 0,526 | 35 : 38 |
| `latePlan 1` | 0,526 | 40 : 33 |
| `townLearning 1` / `wallsFactor 1.3` / `townHop 1` / `gather 1` / `kitePlan 1` | 0,513 / 0,513 / 0,511 / 0,509 / 0,509 | – |
| `campaignEdge 2.0` / `heroEdge 1.15` / `courierFund 1` / `boldBehind 1` / `dwellingEarly`+`dwellingTownGrowth` | 0,500 / 0,497 / 0,494 / 0,493 / 0,491 | – |
| `secondArmy 1` / `maxLossShare 0.5` | 0,477 / 0,477 | – |
| `siegeCost 1` | 0,450 ± 0,051 | 33 : 40 |

Keine große Wirkung, in keiner Richtung. `townWorth` liegt in Sichtung 2 und 3 vorn: zusammen 0,538 ± 0,034 – der einzige
Schalter der Abenteuer-KI mit einem Hinweis auf Gewinn. `campaignEdge 2.0` zusammen 0,516.

Sichtung 4 – Ablation des Spielprofils (T15; 102 Partien, 70 offen; Stand wie Sichtung 3). Jedes Thema nimmt bei genau
einer Seite eine Regel des Profils heraus; über 0,5 heißt: ohne die Regel besser.

| Thema | Wertung | Siege : Niederlagen | Folge |
|---|---|---|---|
| ohne `smallMap` (S-Karten: alle Behausungen zuerst, Capitol danach; Truhen immer Gold) | **0,641 ± 0,061** | **28 : 4** | die Regel kostet in der Arena Stärke – größte Wirkung aller vier Sichtungen; Test 4 |
| ohne `capitalRule` | 0,562 ± 0,071 | 21 : 11 | Hinweis, nicht gesichert |
| ohne `firstShooter` / `courierCare` / `guildRule` | 0,541 / 0,538 / 0,528 (je ± 0,072) | 17 : 15 / 20 : 12 / 20 : 12 | nichts Sicheres |
| ohne `breakout` / `supplyRuns`+`supplyWeek` / `mustPick` / `tradeRule` / `islandRule`+`islandTowns` | 0,513 / 0,507 / 0,504 / 0,501 / 0,492 | – | kein Unterschied |
| ohne `heroesByWork` / `sideHeroes` | 0,471 / 0,470 | 15 : 17 / 14 : 18 | – |
| ohne `homeFirst` | 0,460 ± 0,072 | 11 : 21 | die Regel trägt eher |
| ohne `scouts` | 0,454 ± 0,072 | 13 : 19 | die Regel trägt eher |
| ohne `mineWeek` | 0,431 ± 0,070 | 11 : 21 | die Regel trägt |

Warum `smallMap` kostet, an einer Partie gezeigt (gleiche Karte, gleicher Startwert): ohne die Regel steht das Capitol an
Tag 18 statt 27 und das Behemoth Lair an Tag 21 statt 31; an Tag 21 ist das Einkommen 6.000 statt 2.500 am Tag.

Sichtung 5 – weitere Einträge des Profils auf dem neuen Profil (144 Partien, 89 offen; Stand `p1`: ohne `smallMap`, mit
den fünf Schaltern). Über 0,5 heißt wieder: ohne die Regel besser.

| Thema | Wertung | Siege : Niederlagen | Folge |
|---|---|---|---|
| ohne `firstShooter` | **0,598 ± 0,064** | 37 : 18 | Kandidat, Test 5 |
| ohne `riskCheck` | 0,577 ± 0,065 | 35 : 20 | Kandidat, Test 5 |
| ohne `courierCare` | 0,556 ± 0,067 (Sichtung 4: 0,538) | 35 : 20 | Kandidat, Test 5 |
| ohne `expPlaces`+`statPlaces` | 0,550 ± 0,067 | 35 : 20 | noch einmal sichten |
| ohne `skillOrder`+`skillArtifacts` / `dwellingRounds` / `leaderChoice`+`rehireLeader` / `capitalRule` | 0,542 / 0,527 / 0,516 / 0,513 | – | nichts Sicheres; `capitalRule` aus Sichtung 4 nicht bestätigt |
| ohne `shooterStay` / `formation`+`useTactics` / `guildRule` / `heroMerge` | 0,482 / 0,481 / 0,472 / 0,471 | – | – |
| `incomeHorizonDays 45` | 0,459 ± 0,067 | 25 : 30 | nein |
| ohne `safeExits`+`nightStops` | 0,456 ± 0,067 | 23 : 32 | die Regeln tragen eher |
| ohne `collectorRing` | **0,393 ± 0,063** | 15 : 40 | die Regel trägt klar |

Sichtung 6 – Bauordnung, Markt, Heldenwerte, Reichweiten auf dem Profil vom 25.12. (144 Partien, nur noch 31 offen; Stand
`p15`). Über 0,5 heißt hier: mit der Änderung besser.

| Thema | Wertung | Siege : Niederlagen | Folge |
|---|---|---|---|
| ohne `skillOrder`+`skillArtifacts` | 0,555 ± 0,075 (Sichtung 5: 0,542) | 64 : 49 | Kandidat; Regeln des Nutzers |
| `maxTravelTurns 6` | 0,547 ± 0,075 | 64 : 49 | Kandidat |
| `cityHallFirst 1` | 0,541 ± 0,075 | 64 : 49 | Kandidat |
| `hallFirst 1` / `heroSpecialty 1` | 0,524 / 0,524 | 59 : 54 | nichts zu sehen |
| `supplyDays 6` / ohne `expPlaces`+`statPlaces` / `rally 2` | 0,513 / 0,511 / 0,509 | – | nichts zu sehen (`expPlaces`+`statPlaces` aus Sichtung 5 nicht bestätigt) |
| `outpostHall 2` / `resourcePlan 1` / `lastTowns 2` / `tradeGoldWeeks 1` / `heroBuildings 1` | 0,489 / 0,475 / 0,472 / 0,464 / 0,461 | – | nein |
| `saveFor 2` | **0,399 ± 0,072** | 43 : 70 | schadet |
| `tradeWoodOre 10` | **0,387 ± 0,071** | 41 : 72 | schadet – die Rücklage von 25 Holz und Erz je Stadt trägt |

Sichtung 8 – Einträge der Startdatei, die noch nie einzeln gemessen wurden (25.12.2026; 144 Partien, 51 offen; Stand
`p15`). Jedes Thema setzt bei genau einer Seite die genannten Einträge auf den Standard; über 0,5 heißt: ohne die Regel
besser. Anlass: das Wort des Nutzers vom 25.12. 10:47 – keine seiner Regeln ist fest.

| Thema | Wertung (je ± 0,069) | Siege : Niederlagen |
|---|---|---|
| ohne `pathPickup` / ohne `payEval` / ohne `spellForecast`+`castForecast`+`slowForecast`+`casterForecast` | 0,531 / 0,528 / 0,525 | 51 : 42 / 49 : 44 / 48 : 45 |
| ohne `garrisonBehind` / `obeliskValue` und `seerAsk` wie Standard / ohne `manaCare`+`spellCharge` | 0,522 / 0,518 / 0,511 | 50 : 43 / 50 : 43 / 49 : 44 |
| ohne `artCarry`+`artSwap`+`scrollValue` / `fightForecast 0` / ohne `sites` | 0,505 / 0,501 / 0,493 | 46 : 47 / 46 : 47 / 46 : 47 |
| ohne `teleportCare`+`portalRule` / ohne `enemyMobility` / ohne `townReach` | 0,490 / 0,485 / 0,481 | 45 : 48 / 42 : 51 / 44 : 49 |
| ohne `approachGuards` / ohne `calibLeaders` / ohne `upgradeRun` | 0,468 / 0,460 / 0,456 | 43 : 50 / 43 : 50 / 43 : 50 |

Nichts sticht heraus, in keiner Richtung: Keiner dieser Einträge kostet oder trägt auf den S-Karten so viel, dass 144
Partien es zeigen. Nach 108 Partien standen `garrisonBehind` bei 0,571 und `upgradeRun` bei 0,408 – beides fiel zurück.
Alle bleiben im Profil.

Kämpfe gegen Wachen, vorhandene Plan-Schalter (Stronghold-Satz, 1.116 Kämpfe, gepaart gegen den Standard 0,1526):

| Was | Ergebnis | Folge |
|---|---|---|
| `latePlan 1` (warten, dann vorrücken – gegen Schützen) | +0,0016 ± 0,0024 | kein Gewinn |
| `latePlan 2` (immer) | +0,0021 ± 0,0029 | kein Gewinn |
| `kitePlan 1` (schießen und außer Reichweite bleiben) | −0,0016 ± 0,0012; 1.109 statt 1.106 Siege | klein |
| `kitePlan 1`, Armeen aller Städte (558 Kämpfe) | +0,0006 ± 0,0012 (9 Kämpfe anders) | nicht bestätigt, bleibt aus |

Wann sich Partien entscheiden (131 entschiedene Partien): Wer an Tag 28 die größere Armee hat, gewinnt in 54 % – das
sagt nichts. Wer an Tag 42 zwei oder mehr Städte mehr hat, gewinnt in 93 % (28 Partien); an Tag 84 gewinnt der mit der
1,5-fachen Armee in 96 % (24 Partien). Städte entscheiden, nicht die frühe Armee.

Aus den Partiedaten (217 Partien bis dahin): 135 liefen ins Tageslimit. In ihnen ist die Gesamtarmee der stärkeren Seite
im Median 1,46-mal so groß, ihr Hauptheld aber nur 1,10-mal so stark wie Hauptheld plus Garnisonen der schwächeren –
die Truppen stehen verteilt. Von 851 Angriffen auf Städte mit 20.000 oder mehr Verteidigerwert liefen 759 mit mehr als
2,5-facher Überlegenheit.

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
| K1 Simulator-Treue | teilweise | Unit-Lab läuft für Claude AI (`unit_lab.py --ai ClaudeAI`); Kennzahlen für die 14 Stronghold-Kreaturen gemessen. `simAfterHit` ist seit K54 auf S an, `simMultiHex` (Atem, weitere Köpfe, Flächenschüsse) seit K58 überall. Bloodlust im Simulator fehlt. Keine Prüfung bei jedem Build. |
| K2 Würfeln statt Mittelwert | gebaut | `rollDamage`: gewürfelter Schaden im Simulator, gleiche Würfel für alle verglichenen Züge. Genutzt von `planSamples` (Wachen) und `duelSamples` (Heldenarmeen), die jeden Zug über mehrere gewürfelte Verläufe beurteilen. Moral, Glück, Blitz werden nicht gewürfelt. |
| K3 Rundenplan je Stack | gebaut, gemessen | `duelSearch`: gegen eine Heldenarmee bekommt jede Einheit ihre eigene Regel, die besten Züge werden mit selbst suchenden Einheiten nachgespielt. Duelle bei gleicher Armee +0,300 ± 0,032 (T4), die volle Fassung (T4S) dazu +0,122 ± 0,056. In Paket C. |
| K4 Wachen-Löser | verworfen | `deepSearch` (`DeepSearch.h`): Suche über die nächsten eigenen Entscheidungen, die Wache nach `GuardModel`, Pläne nur als Abschluss. Die Messung trug nicht (siehe oben), mit K58 aus dem Code entfernt. Seit 26.12. trägt ein anderer Weg: `planSamples 4` (−0,0136 ± 0,0057 Verlust), `guardSearch 5` (−0,0104 ± 0,0051). |
| K5 Aufstellungs-Optimierer | teilweise | `screens` (im Profil seit 24.12.2026): 1er-Stacks aus der billigsten Truppe für jede Armee, Anzahl nach der genauen Prognose dieses Kampfes (vier Pläne, Wache nach Modell). Welcher Stack geteilt wird, die Reihenfolge der Plätze und die Tactics-Phase werden nicht gewählt. |
| K6 Zauber in der Suche | gebaut | In `duelSearch` werden Zauber wie Züge durchgespielt. Massenzauber und Magieschulen: Prüfstand steht aus. |
| K7 Belagerungsmodul, Cyclops auf Mauern | gebaut, gemessen | Prüfstand `arena/siege_bench.py` (Städte in `--arena-genbattle`). `siegeShots` (Cyclops aufs Tor), `siegeSingles` (einzelne Cyclops vor der Belagerung abteilen, Abenteuer-KI), `siegeSearch 3` (eigene Suche führt Schützen und Flieger; der Simulator kennt den Mauer-Malus): alle drei tragen auf frischen Belagerungen und stehen seit 24.12.2026 im Profil. `siegeDefence` ohne Wirkung. Offen: Läufer und der Weg durch die Bresche, Türme, Verteidigung, Helden mit Ballistics. |
| K8 Gelernte Stellungsbewertung | offen | |
| K9 Rechenzeit nach Bedeutung | offen | |
| K10 Regeln als Vorschläge | offen | |
| K11 Kleine Kämpfe exakt | offen | |
| K12 Rückzug als Zug | offen | |
| K13 Mehrere Gegnermodelle | teilweise | `duelThink`: der Gegner antwortet in der Suche mit selbst suchenden Einheiten statt nach fester Regel. |
| U1–U6 Umbau | offen | Wie empfohlen zurückgestellt. |

## Stronghold (Abschnitt 6.3)

| Punkt | Stand | Was getan wurde |
|---|---|---|
| 1 Simulator für Stronghold | teilweise | Siehe K1. |
| 2 Ogre Magi | teilweise | Ziel berichtigt (`casterTargets`). Einzelne Ogre Magi als Zauberer: offen (gehört zu K5). |
| 3 Belagerungen selbst spielen | teilweise | Siehe K7 und den Abschnitt Belagerungen. |
| 4 Hall of Valhalla | gebaut | `heroBuildings` (aus): Stadtgebäude, die einem besuchenden Helden etwas geben, zählen nach dem, was sie geben, statt pauschal 100. |
| 5 Spezialitäten bei der Heldenwahl | gebaut | `heroSpecialty` (aus), `specialtyCombat`, `specialtyCreature`: Wert aus den Boni der Spezialität (Kreatur, Schaden, Bewegung) in Tavern und Führungswahl. |
| 6 Bauplaner | gebaut, gemessen | Siehe A4. |
| 7 Mage Guild 3 | offen | |
| 8 Freelancer's Guild | offen | |
| 9 Fraktionswissen als Daten | teilweise | Abschnitt `"factions"` im Profil: Werte, die nur für die eigene Stadt gelten – seit 24.12. `firstShooter 0`, `riskCheck 0`, `courierCare 0` für Stronghold. Die Abfragen auf `core:stronghold` im Code bestehen weiter. |

## Abenteuer-KI

| Vorschlag | Stand |
|---|---|
| A1 Drei Schichten | offen |
| A2 Aufträge gemeinsam verteilen | offen |
| A3 Mehrtagesrouten | offen |
| A4 Bauplaner | gebaut, gemessen – `buildPlanner`: +18 bis +22 % Truppen in Woche 4 und 5 (allein auf der Karte, S); in ganzen Partien offen. |
| A5 Makro-Simulation | offen |
| A6 Truppen-Logistik | teilweise – `rally` (im Profil seit 25.12.): Sammelzug gegen einen Gegner mit nur noch einer Stadt. Nachschub in der Mitte der Partie: `supplyMax`, `courierHolds`, `courierReach`, `courierSwap` gebaut (aus), Wirkung in ganzen Partien nicht gemessen. |
| A7 Bedrohungsmodell | offen |
| A8 Gegner finden | gebaut – `breakoutPause 0`, `searchFactor`, `searchEarly`, `foeSigns`; Versuchsplan läuft. |
| A9 Partien beenden | teilweise – `garrisonOnce` (Fehler behoben), `finish`, `rally` im Profil seit 25.12. (Test 8: 26 von 84 offenen Partien werden Siege). Davor ohne gesicherten Gewinn geprüft: (`gather`, `muster`, `secondArmy`, `refillShare`, `townKeep`, `race`, `siegePrize`, `threatSpend`, `surrender`, `courierFund`, `boldBehind`, `heroEdge 1.15`, `wallsFactor 1.3`, `campaignEdge 1.5 / 2.0`) zeigen in den Sichtungen keinen gesicherten Gewinn, `race` schadet, `wallsByFort` und `siegeCost` sind eher schlechter; einziger Kandidat ist `townWorth` (0,538 ± 0,034) |
| A10 Aufräumen und automatisch einstellen | offen |
| A11 Regeln als lesbarer Plan | offen |
| A12 Siegprognose, Schattenmodus | offen |
| A13 Fraktionsprofile | teilweise (siehe oben) |
| A14 Wegsuche mit Übergaben | offen |
| A15 Kalkuliertes Risiko | offen |

## Testverfahren

| Vorschlag | Stand | Was getan wurde |
|---|---|---|
| T1 Reproduzierbarkeit | teilweise | `moveWait 1` ersetzt die feste Pause nach Kämpfen (`battleSettle 0`): Der Zug wartet auf die Meldung des Servers, dass die Bewegung fertig ist. Die verbleibende Ursache für zwei Verläufe bei gleichem Startwert liegt im Spiel selbst (Reihenfolge der Ziele eines Flächenschusses) – nicht behoben, weil es Code des Spiels ist. |
| T2 Testpyramide | teilweise | Wachen-Prüfstand wieder in Betrieb: 1.116 allgemeine Kämpfe, 1.116 mit Stronghold-Armeen (`guard_bench.py gen --faction`), 3 × 558 mit 0/1/2 Einzelkreaturen, 300 echte Kämpfe. Unit-Lab für Stronghold. Keine Mini-Szenarien für die Karte, keine Belagerungen. |
| T3 Sequenzieller Test | fertig | `arena/sprt.py` (einzeln und gepaart, Abbruchregel nach Wald). Erster Test gelaufen (120 Partien), noch nicht entschieden. |
| T4 Liga mit Wertungszahl | offen | |
| T5 Offene Partien entscheiden | teilweise | `sprt.py --adjudicate STÄDTE,ARMEE` als feste Regel. Kein Prognosemodell. |
| T6 Aus Spielständen starten | offen | |
| T7 Breite | teilweise | Stronghold-Spiegelkarten `SH_*` mit zufälligem Starthelden je Sitz (`tools/make_faction_maps.py`); elf andere Städte als Gegner (`arena/make_versus_maps.py`): 92 : 11 gegen Nullkiller2, 42 : 3 gegen FairAI V170. |
| T8 Ersatzmessgrößen prüfen | offen | |
| T9 Wächter für Umbauten | fertig (für Kämpfe) | Claude AI mit abgeschalteten Korrekturen spielt 558 von 558 Kämpfen wie FairAI V170. |
| T10 Der Nutzer als Maßstab | offen | Braucht Par-Werte des Nutzers. |
| T11 Rechenort | – | Alles in der Cloud-Umgebung; Zweitrechner bleibt pausiert. |
| T12 Fairness-Prüfung | fertig | `check_fairness.py` prüft `AI/FairAI`, `AI/ClaudeAI`, `AI/BattleAI`. Die Liste der Zeigerzugriffe fehlt. |
| T13 Sichten mit Versuchsplan | gelaufen | Sieben Sichtungen auf S-Karten mit je 15 Themen (54, 144, 156, 102, 144, 144 und 144 Partien), siehe oben; dazu die Sichtungen 8, 11, 12 und 13 und drei Versuchspläne allein auf der Karte (`tools/eplan.py`). `arena/duel_process.py` zeigt je Thema, was es an Hauptarmee, Garnisonsanteil und Gold ändert. |
| T14 Vermeidbarer Verlust | teilweise | `tools/cmp.py`, `tools/baits.py`: gleiche Kämpfe, mehrere Spielweisen, Kampf für Kampf. |
| T15 Ablation des Profils | teilweise | Sichtung 1, 4 und 5 nahmen zusammen 41 der 72 Einträge des alten Profils einzeln oder paarweise heraus. `smallMap` kostet (heraus seit 24.12.), `firstShooter`, `riskCheck`, `courierCare` kosten eher (Test 5); `collectorRing`, `mineWeek`, `homeFirst`, `scouts` tragen. Sichtung 8 nahm 23 weitere in 15 Gruppen heraus: kein Unterschied. Die letzten laufen in Sichtung 9. |

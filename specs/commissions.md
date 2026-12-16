# Konfigurierbare Trading-Provisionen in Positionsgröße und G/V

## Status

Umgesetzt für **v1.0.0**. Die Beschreibung dokumentiert die fachlichen Regeln
und die technische Umsetzung der Provisionseingaben in der Study.

## Ziel und Erfolgskriterien

Die Study `RewardRiskBracketOrders.cpp` soll Trading-Provisionen nicht mehr nur
aus Sierra Chart übernehmen, sondern auch study-eigene Werte verwenden können:

- Provisionen können als **Round-Turn-Betrag je Kontrakt** in der Study
  hinterlegt werden.
- Die Provision fließt in die **Positionsgröße** ein, sodass der eingegebene
  Maximum Loss auch die Kosten für Eröffnung und Schluss der Position abdeckt.
- Die Provision fließt in die **G/V-Anzeige** ein; das Netto-G/V ist
  `Brutto-G/V − Provision`.
- Die Quelle ist wählbar: Sierra Chart oder Study-Eingaben. Die Werte werden
  nicht vermischt.
- Bestehende Chartbooks behalten ihre Input-Positionen und Werte.

## Ausgangslage

- Die bisherige G/V-Berechnung bezog die Provision bereits aus der
  Trades-Liste oder ersatzweise aus `sc.RoundTurnCommission`.
- Es gab keine Study-Eingabe für Provisionen.
- Die Positionsgröße berücksichtigte nur das Kursrisiko
  `|Entry − Stop|`, nicht die Provision.
- Die vorhandene G/V-Anzeige ist nur bei Ausstiegen (`EXIT`, `PARTIAL EXIT`
  und dem schließenden Teil eines `REVERSE`) aktiv.

## Modell

- Ein **all-in Round-Turn-Satz je Kontrakt** in Kontowährung. Der Satz enthält
  die Provision für Eröffnung **und** Schluss.
- Es gilt ein Satz je Study-Instanz; er wird für alle über diese Study
  gehandelten Symbole verwendet.
- Die Study-Provision ersetzt die Sierra-Chart-Werte vollständig oder gar
  nicht. Es werden keine Beträge addiert.
- Die manuelle Provision betrifft ausschließlich die Study: Positionsgröße,
  eigene G/V-Meldungen und Logausgaben. Sie wird nicht an den Broker
  übertragen und ändert weder die Trades-Liste noch die Trade-Statistik von
  Sierra Chart.

## Eingaben

Die beiden neuen Eingaben werden **am Ende** der bestehenden Input-Liste
angehängt. Die bisherigen Inputs 0–19 behalten Position und Wert.

| Index | Name | Typ | Default | Bedeutung |
|---|---|---|---|---|
| 20 | `Commission Source` | Liste | `Sierra Chart` | Quelle: `Sierra Chart` oder `Study Inputs` |
| 21 | `Commission per Contract (Round Turn)` | Zahl | `0.00` | All-in-Betrag je Kontrakt in Kontowährung; nur bei `Study Inputs` verwendet |

- Der Wertebereich des Betrags beginnt bei `0`; negative Werte sind nicht
  vorgesehen.
- Bei `Study Inputs` bedeutet ein ausdrückliches `0`, dass provisionsfrei
  gerechnet wird. Das ist kein Rückfall auf Sierra Chart.
- Die Eingaben werden nicht separat persistent gespeichert; Sierra Chart
  verwaltet sie als Study-Einstellungen.

## Provisionsquelle

`s_CommissionSettings` bündelt die gewählte Quelle und den konfigurierten
Round-Turn-Betrag. Die Studie legt diese Einstellungen nach dem
`SetDefaults`-Block aus den Inputs an.

Die Hilfsfunktion `GetRoundTurnCommissionPerContract()` löst den Satz auf:

| Quelle | Für die Positionsgröße | Für die G/V |
|---|---|---|
| `Study Inputs` | konfigurierter Round-Turn-Betrag | derselbe Betrag × geschlossene Kontrakte |
| `Sierra Chart` | `sc.RoundTurnCommission` als Vorab-Schätzung | tatsächliche Provision aus der Trades-Liste, sonst `sc.RoundTurnCommission` als Schätzung |

Die vor der Order verfügbare Sierra-Chart-Provision kann von der späteren
tatsächlichen Provision in der Trades-Liste abweichen. Für eine Planung mit
genau bekanntem, kontospezifischem Satz ist deshalb `Study Inputs` vorgesehen.

Negative oder nicht verfügbare Werte werden in der Berechnung als `0`
behandelt.

## Positionsgröße

### Berechnung

```
Preisrisiko je Kontrakt   = |Entry − Stop| / TickSize × CurrencyValuePerTick
Round Turn je Kontrakt    = wirksamer Round-Turn-Satz
Gesamtrisiko je Kontrakt  = Preisrisiko je Kontrakt + Round Turn je Kontrakt
Rohmenge                  = Maximum Loss / Gesamtrisiko je Kontrakt
```

Das Kursrisiko wird weiterhin mit Tick-Größe und Tick-Wert des **gehandelten**
Symbols berechnet, damit Cross-Trading (z. B. Chart ES, Trade MES) korrekt
bleibt. Der konfigurierte Round-Turn-Betrag wird in Kontowährung hinzuaddiert.

Die volle Round-Turn-Provision wird angesetzt, weil im Verlustfall sowohl die
Eröffnung als auch der Schluss Kosten verursachen. Die Gewinnziele und die
Zielpreise werden durch die Provision nicht verändert.

### Beispiel

Maximum Loss `500`, Preisrisiko `100` je Kontrakt, Round Turn `4` je Kontrakt:

```
500 / (100 + 4) = 4,807
Round Quantity Down = Yes → 4 Kontrakte
Geplantes Risiko bei Stop = 4 × 104 = 416
```

Ohne Provision wären es 5 Kontrakte gewesen. Die Provision wird vor der
Mengenrundung berücksichtigt.

### Rundung und Obergrenzen

- `Round Quantity Down = Yes` (Default): Abrundung; das geplante Risiko bei Stop
  bleibt innerhalb des Maximum Loss.
- `Round Quantity Down = No`: kaufmännische Rundung. Wie bisher kann die Menge
  dadurch über den Maximum Loss hinausgehen. Für eine harte Obergrenze ist
  `Yes` zu verwenden.
- `Maximum Position Size` begrenzt die Menge weiterhin nach der Berechnung.
- Die Zielverteilung (gleichmäßig mit Rest an die nächsten Ziele) bleibt
  unverändert.

### Meldungen

- Die Erfolgsmeldung nach dem Senden enthält:
  `Price Risk/Contract`, `Round Turn/Contract`, `Risk/Contract` und
  `Max. Loss`.
- Bei einer Menge kleiner als 1 nennt die Meldung zusätzlich die Bestandteile
  des Risikos je Kontrakt und den Hinweis, dass Maximum Loss, Stop-Abstand oder
  Provision angepasst werden können.

## G/V-Berechnung

### Grundlage

- Ausgewertet werden nur Events, die eine Position schließen oder verkleinern:
  `EXIT`, `PARTIAL EXIT` und der schließende Teil eines `REVERSE`.
- `ClosedQuantity` ist die von diesem Event geschlossene Menge. Bei einem
  Teilausstieg wird nur diese Teilmenge mit Provision belastet.
- Das Brutto-G/V wird wie bisher aus der Trades-Liste beziehungsweise über
  einen Fallback ermittelt.

### Provisionsermittlung

- **Study Inputs:** `Provision = Round-Turn-Satz × ClosedQuantity`. Die
  Sierra-Chart-Werte werden ignoriert; die Anzeige erhält die Kennzeichnung
  `(configured)`.
- **Sierra Chart:** Zuerst wird `Trade.Commission` aus der Trades-Liste
  verwendet. Ist keine tatsächliche Provision verfügbar, wird
  `sc.RoundTurnCommission × ClosedQuantity` als Schätzung verwendet und mit
  `(est.)` gekennzeichnet.
- **Netto:** `Net = GrossProfitLoss − Provision`. Es wird nur ausgewiesen, wenn
  das Brutto-G/V nachweislich provisionsfrei ist.

### Schutz vor doppelter Belastung

`s_ExitPnL` führt mit `GrossCommissionFree` fest, ob das Brutto-G/V
provisionsfrei ist:

- Aus Ein-/Ausstiegspreisen der Trades-Liste berechnet: provisionsfrei.
- Aus `TradeProfitLoss` zuzüglich der dort enthaltenen Provision: provisionsfrei.
- Aus `s_SCPositionData::LastTradeProfitLoss`: **nicht** garantiert
  provisionsfrei. Dieser Wert kann eine Sierra-Chart-Provision bereits
  enthalten. Die Provision wird dann zwar angezeigt, aber kein `Net`
  berechnet.

Damit wird eine Provision nicht versehentlich zweimal abgezogen.

## Codeintegration

| Bereich | Umsetzung |
|---|---|
| Einstellungen | `ECommissionSource`, `s_CommissionSettings`, `Input[20]`, `Input[21]` |
| Auflösung | `GetRoundTurnCommissionPerContract()` |
| Positionsgröße | `SubmitBracketOrder()`, Parameter `CommissionSettings` |
| G/V | `GetExitPnL()`, Parameter `CommissionSettings`; Felder in `s_ExitPnL` |
| Aufrufkette | `ProcessOrderFills()` und `SubmitBracketOrder()` erhalten die Einstellungen aus `scsf_RewardRiskBracketOrders()` |
| Ausgabe | Erweiterung von `BuildExitPnLText()` |

Es werden keine neuen persistenten Schlüssel benötigt. Die Inputs werden von
Sierra Chart verwaltet; die berechnete Provision wird nicht gespeichert.

## Dokumentation

- Dateikopf und `sc.StudyDescription` beschreiben die neue Provisionsquelle,
  die Positionsgrößenformel und die G/V.
- `README.md`: Inputs-Tabelle, Abschnitt **Commissions** mit Quellen,
  Positionsgrößenformel, Beispiel, Rundung, G/V und Grenzen des Modells.
- `RELEASE_NOTES.md`: v1.0.0 mit Änderungen und Upgrade-Hinweisen.
- Die G/V-Beispiele verwenden `(configured)` für Study-Werte und `(est.)` für
  Sierra-Chart-Schätzungen.

## Edge Cases und Fehlerfälle

- Provisionssatz `0` bei `Study Inputs`: explizit provisionsfrei; die
  Sierra-Chart-Provision wird weder in der Positionsgröße noch in der G/V
  verwendet.
- `Round Quantity Down = No`: kann den Maximum Loss überschreiten; das
  Verhalten ist dokumentiert.
- Gesamtrisiko größer als Maximum Loss: Menge kleiner als 1, keine Order; die
  Meldung zeigt Preisrisiko und Provision.
- Teilausstiege: Provision nur für die geschlossene Teilmenge; die Summe der
  G/V-Blöcke entspricht nach dem vollständigen Schließen der Gesamtmenge.
- Reverse: nur der schließende Teil wird belastet; die Eröffnungsprovision der
  neuen Position erscheint erst bei deren Schluss.
- Einstiege und Adds: keine G/V-Zeile und damit keine Provisionsanzeige.
- Kein Brutto-G/V verfügbar: `P/L: n/a`, Provision ggf. mit Kennzeichnung, aber
  kein `Net`.
- Fehlende Trades-Liste: Fallback über `LastTradeProfitLoss`; wegen möglicher
  enthaltener Provision kein `Net`.
- Änderungen der Eingaben wirken nur auf künftige Berechnungen und Meldungen;
  bereits gemeldete Trades werden nicht rückwirkend neu berechnet.

## Grenzen des Modells

- Ein all-in Round-Turn-Satz je Study-Instanz; keine unterschiedlichen Sätze je
  Symbol, keine getrennten Entry-/Exit-Sätze, keine Order-Fixkosten und keine
  prozentualen Gebühren.
- Slippage und nicht im Round-Turn-Satz enthaltene Gebühren sind nicht Teil der
  Maximum-Loss-Berechnung.
- Die Study führt kein kumuliertes G/V über mehrere Trades; ausgewiesen wird
  das G/V pro Ausstiegsereignis.
- Die Provision wird nicht in die Ziele oder das Reward/Risk-Verhältnis
  eingerechnet.
- Die Provision ist keine Währungsumrechnung; Betrag und G/V werden in der
  Kontowährung geführt.

## Tests und Verifikation

- Lokaler Objektbau unter macOS mit MinGW gegen den installierten
  Sierra-Chart-Header: erfolgreich.
- `git diff --check` und manueller Diff-Review: erfolgreich.
- Die DLL wurde vom Nutzer in Sierra Chart gebaut und getestet.
- Prüfszenarien für die Funktion:
  - Standardquelle `Sierra Chart` vs. `Study Inputs`.
  - Provisionssatz `0` und positiver Satz.
  - Positionsgröße mit und ohne Provision; Rundung auf/ab.
  - Menge kleiner als 1 durch die Provision.
  - Long/Short, Teilausstiege, Reverse und Cross-Trading.
  - G/V-Anzeige `(configured)` und `(est.)`.
  - Kein `Net` beim `LastTradeProfitLoss`-Fallback.
  - Unveränderte Input-Positionen und -Werte bestehender Chartbooks.

## Deliverables

- `specs/commissions.md` (dieses Dokument).
- `RewardRiskBracketOrders.cpp` (Inputs, Provisionsauflösung, Positionsgröße,
  G/V, Logging).
- `README.md`, `RELEASE_NOTES.md` und Studienbeschreibung.

## Nicht im Scope

- Automatische Übernahme tatsächlicher Broker-Provisionen oder
  Kontoauszüge.
- Provisionen je Order, je Seite getrennt oder als Prozentsatz des
  Handelswerts.
- Änderungen an Sierra Charts Trades-Liste oder Trade-Statistik.
- Rückwirkende Neuberechnung vergangener Meldungen.
- Kumuliertes G/V oder eine eigene Statistik über mehrere Trades.

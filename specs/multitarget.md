# Bis zu 4 Targets aus Prozentwerten des RR-Tools

## Arbeitsablauf

1. Branch `multitarget` vom aktuellen `main` (`9f89410`) anlegen und wechseln.
2. Verzeichnis `specs/` anlegen und diesen Plan als `specs/multitarget.md` ablegen.
3. Implementierung in `RewardRiskBracketOrders.cpp` und `README.md`.
4. Lokale Logiktests, Diff-Review; Remote Build und Simulation durch den Nutzer.

## Ziel und Erfolgskriterien

Die Study `RewardRiskBracketOrders.cpp` wird so erweitert, dass ein Bracket bis zu **4 Targets** erhält:

- Das Reward/Risk-Tool (RR-Tool) liefert weiterhin **Entry**, **Stop** und **ein Target** (= 100 %).
- Ein neues Text-Input definiert **bis zu 3 zusätzliche Targets** als Prozent des RR-Target-Abstands, durch Komma getrennt:
  - `50,75` → zusätzliche Targets bei 50 % und 75 %, zusammen mit dem RR-Target (100 %) also **3 Targets**.
  - `80,120,150` → 80 %, 120 %, 150 % plus RR-Target = **4 Targets**; ein Target liegt unter, zwei über dem RR-Target.
- Die Gesamtmenge wird möglichst gleichmäßig verteilt; der Rest geht an die **nächsten** Targets:
  - 8 bei 3 Targets → **3-3-2**
  - 5 bei 2 Targets → **3-2** (bestätigt; die 3+1-Angabe aus der ersten Anfrage wird verworfen, weil die Summe sonst nicht der Positionsgröße entspricht)
  - 10 bei 4 Targets → **3-3-2-2**
- Ein gemeinsamer Stop für die Gesamtposition; die OCO-Gruppenmengen summieren sich exakt zur Gesamtmenge.
- Leeres Input → Verhalten wie bisher (nur RR-Target); bestehende Inputs 0–18 behalten Position und Wert.
- Zwischen-Targets bleiben `PARTIAL EXIT`; die bestehende P/L- und Benachrichtigungslogik wird nur dokumentiert, nicht umgebaut.

## Geprüfte technische Grundlage

- `s_UseTool` liefert nur `ThirdValue` (RR-Target). Weitere Targets müssen aus den Prozentwerten berechnet werden; die Study liest keine zusätzlichen Zeichnungswerte.
- `s_SCNewOrder` der lokalen Installation (`scstructures.h`) unterstützt `Target1Price`…`Target4Price`, `OCOGroup1Quantity`…`OCOGroup4Quantity`, `StopAllPrice`, `AttachedOrderTarget1Type`…`AttachedOrderTarget4Type` und `AttachedOrderStopAllType`.
- **ACSIL unterstützt keine echten Untermenüs im Chart-Kontextmenü.** `sc.AddACSChartShortcutMenuItem()` legt ausschließlich flache Einträge an; die Sierra-Chart-Dokumentation und der Support bestätigen keine Verschachtelung. Die gewünschte Untermenü-Struktur wird deshalb als **gruppierte flache Einträge** umgesetzt (Details unten). Das ist die einzige mit ACSIL realisierbare Variante.
- Der aktuelle Code setzt nur `Target1Price`/`Stop1Price` und keine OCO-Gruppenmengen.

## Definition und Berechnung

### 1. Neues Study-Input (Index 19, am Ende angehängt)

| Eigenschaft | Wert |
|---|---|
| Name | `Additional Targets (% of RR Target, comma sep., max 3)` |
| Typ | Text (`SetString`) |
| Default | leer |
| Beispiel | `50,75` oder `80,120,150` |

- Anhängen ist zwingend, damit bestehende Chartbooks die Werte der Inputs 0–18 behalten.
- `s_BracketOrderSettings` erhält ein Feld `const char* AdditionalTargetsText` (Default `NULL`), das im Menühandler aus dem Input befüllt wird.
- `sc.StudyDescription` und der Dateikopf werden entsprechend erweitert.

### 2. Parser für die Prozentliste

- Neuer ASCII-Parser (testbar, ohne ACSIL-Abhängigkeit), bewusst **lokale-unabhängig**: kein `strtod`, weil dieser auf einem deutschen Windows-System das Komma als Dezimaltrenner interpretiert und mit dem Komma als Target-Trenner kollidiert. Der Parser akzeptiert nur den Dezimalpunkt.
- Regeln:
  - Leer/Whitespace → 0 Werte (nur RR-Target).
  - Komma als Trenner, Leerzeichen um Werte erlaubt.
  - Dezimalpunkt für Nachkommastellen (z. B. `62.5,125`); das Komma ist ausschließlich Trenner.
  - Werte müssen endlich und `> 0` sein.
  - **`100` wird abgelehnt**, weil das exakt das RR-Target ist; dafür gibt es den bestehenden 1-Target-Eintrag. Werte, die nach Rundung auf das RR-Target fallen, werden bei der Preisvalidierung abgelehnt.
  - Maximal 3 Werte; mehr → Fehler.
  - Doppelte oder nach Rundung identische Preise → Fehler bei der Preisvalidierung.
- Der Parser liefert Anzahl (`0..3`) oder `-1` plus ASCII-Fehlermeldung. Die Study schreibt die Meldung ins Message Log.

### 3. Target-Preise

- `RRDistance = |RR-Target − Entry|`.
- Für einen Prozentwert `P`: `Preis = Entry ± RRDistance × (P / 100)`, Vorzeichen je nach Buy/Sell.
- Zusätzliche Preise werden mit `sc.RoundToTickSize(Price, TickSizeForTrade)` auf die Tick-Größe des **gehandelten** Symbols gerundet; das RR-Target selbst bleibt wie bisher ungerundet.
- Alle ausgewählten Targets werden nach Abstand zum Entry **aufsteigend sortiert** (nächstes zuerst). Das RR-Target (100 %) ist immer enthalten, kann aber je nach Prozentwerten an zweiter oder dritter Stelle liegen.
- Validierung:
  - Jedes Target muss auf der richtigen Seite des Entry liegen und mindestens einen Tick davon entfernt sein.
  - Jedes weitere Target muss mindestens einen Tick jenseits des vorherigen liegen.
  - Bei Tick-Größe 0 gelten strikte `>`/`<`-Vergleiche.
  - Bei Verstoß: klare Fehlermeldung mit Target-Nummer und Prozentwert, **keine Order**.

### 4. Auswahl „2 / 3 / 4 Targets“

- Die Prozentwerte werden aufsteigend sortiert (gleiche Reihenfolge wie der Preisabstand).
- Bei `N` Targets werden das RR-Target und die **`N−1` nächsten** zusätzlichen Targets verwendet:
  - `N=2`: RR-Target + nächstes zusätzliches Target.
  - `N=3`: RR-Target + die zwei nächsten zusätzlichen Targets.
  - `N=4`: RR-Target + alle drei zusätzlichen Targets.
- Die Reihenfolge im Input ist damit unkritisch; `80,120,150` und `120,80,150` ergeben dieselben Level.
- Der bestehende Menüeintrag ohne Zielanzahl bleibt **1 Target** (nur RR-Target).

### 5. Mengenaufteilung

- `N` = Anzahl der für die Order verwendeten Targets (1–4).
- `N_eff = min(N, Quantity)`. Ist die Positionsgröße kleiner als die Target-Anzahl, werden nur die **nächsten** `N_eff` Targets verwendet; dazu ein Hinweis im Message Log.
- `Base = Quantity / N_eff`, `Rest = Quantity % N_eff`.
- Target `i` (0-basiert, nächstes zuerst) erhält `Base + (i < Rest ? 1 : 0)`.
- Die Summe ist per Konstruktion exakt `Quantity`.

### 6. Order-Aufbau

- `NewOrder.OrderQuantity = Quantity`.
- **1 Target:** unverändertes Verhalten (`Stop1Price`, `Target1Price`, keine OCO-Gruppenmenge).
- **2–4 Targets:**
  - `TargetNPrice = Levels[i].Price`
  - `OCOGroupNQuantity = TargetQuantities[i]`
  - `AttachedOrderTargetNType = SCT_ORDERTYPE_LIMIT`
  - `StopAllPrice = StopPrice`
  - `AttachedOrderStopAllType = SCT_ORDERTYPE_STOP`
  - Die Summe der `OCOGroupNQuantity` entspricht `OrderQuantity`; Sierra Chart teilt den gemeinsamen Stop auf die OCO-Gruppen auf.
- Entry-Order-Typen, Time-in-Force, Stop-Limit-Offset, `Maximum Position Size`, Cross-Trading und `MaximumPositionAllowed` bleiben unverändert.

## Kontextmenü und ACSIL-Beschränkung

**Wichtig:** Ein echtes Untermenü ist mit `sc.AddACSChartShortcutMenuItem()` nicht möglich. Die Umsetzung erfolgt als flache, gruppierte Einträge direkt unter dem jeweiligen Basis-Eintrag:

```
RR Auto Size: Buy Limit Bracket                  (1 Target, bestehend)
RR Auto Size: Buy Limit Bracket - 2 Targets
RR Auto Size: Buy Limit Bracket - 3 Targets
RR Auto Size: Buy Limit Bracket - 4 Targets
RR Auto Size: Buy Stop Limit Bracket             (1 Target, bestehend)
RR Auto Size: Buy Stop Limit Bracket - 2 Targets
...
```

- Pro Order-Typ (Buy Limit, Buy Stop Limit, Sell Limit, Sell Stop Limit) gibt es 1 Basis-Eintrag und bis zu 3 Varianten.
- Die Varianten werden nur angezeigt, wenn das Input die jeweilige Anzahl unterstützt:
  - 0 Werte → nur Basis-Einträge.
  - 1 Wert → zusätzlich „2 Targets“.
  - 2 Werte → zusätzlich „2 Targets“ und „3 Targets“.
  - 3 Werte → zusätzlich „2 Targets“, „3 Targets“ und „4 Targets“.
  - Ungültiges Input → nur Basis-Einträge; einmalige Warnung im Message Log.
- Sichtbarkeit wird dynamisch über `sc.SetACSChartShortcutMenuItemDisplayed()` gesteuert, wenn sich RR-Tool-Präsenz oder die Anzahl gültiger Prozentwerte ändert. Die Menü-IDs werden wie bisher persistent gespeichert.
- Persistente Schlüssel:
  - Basis-Einträge: bestehende Keys 1–4.
  - Varianten: Keys 20–31 (`20 + ActionIndex*3 + (TargetCount-2)`).
  - Zustand: Key 32 (letzte gültige Anzahl), Key 33 (letzter Parse-Fehler),
    Key 34 (Menü-Anlage fehlgeschlagen).
  - Bestehende Keys 5–9 bleiben unverändert.
- Beim Entfernen der Study werden alle 16 Einträge entfernt.
- Ein kleiner Nebeneffekt wird mitbehoben: Die Sichtbarkeit wird beim ersten Update auch dann gesetzt, wenn noch kein RR-Tool vorhanden ist, damit die neuen Einträge nicht kurzzeitig sichtbar sind.

## Logging

- **Basis-Eintrag (1 Target):** bestehende Zeile mit `Target=...` bleibt unverändert.
- **2–4 Targets (auch wenn wegen kleiner Menge auf 1 Target reduziert):** Target-Liste, z. B.:
  `Targets=1:50.00% @ 105.00000/3, 2:75.00% @ 107.50000/3, 3:100.00% @ 110.00000/2`
- Bei reduzierter Target-Anzahl: Hinweis, wie viele Targets wegen der Positionsgröße verwendet werden.
- Bei ungültigem Input oder ungültiger Target-Geometrie: klare ASCII-Fehlermeldung, keine Order.
- Alle Texte bleiben ASCII.

## Benachrichtigungen und P/L

- Keine Änderung an der Fill-Erkennung.
- Zwischen-Targets sind `PARTIAL EXIT`; damit Alarm/Telegram/E-Mail ausgelöst werden, muss **Notify on Partial Fill** aktiviert sein. Das letzte Target ist ein `EXIT`.
- Die vorhandene P/L-Logik für Partial Exits deckt die Target-Fills ab; in der Simulation verifizieren.
- README-Hinweis ergänzen.

## Dokumentation

- Dateikopf: Zweck, neue Target-Definition, Menüstruktur, flache Menü-Beschränkung, Mengenaufteilung, partielle Exits.
- `sc.StudyDescription`: bis zu 4 Targets, Prozent-Input, 2/3/4-Menüeinträge.
- `README.md`:
  - Top-Beschreibung „Entry + Stop Loss + up to four Targets“.
  - „What the study does“: Menüeinträge und Target-Definition.
  - Inputs-Tabelle: neue Zeile für `Additional Targets`.
  - Neuer Abschnitt **Multiple targets (up to 4)** mit Formel, Beispielen `50,75` und `80,120,150`, Verteilungstabelle (5/2, 8/3, 10/4), gemeinsamer Stop/OCO, Reduktionsregel und flacher Menü-Beschränkung.
  - Usage: Auswahl der Target-Anzahl.
  - Benachrichtigungen: `PARTIAL EXIT` und `Notify on Partial Fill`.
  - Upgrade: neues Input am Ende, leer = bisheriges Verhalten.
  - Kompatibilität: `Target1..4Price`, `OCOGroup1..4Quantity`, `StopAllPrice` benötigen eine aktuelle Sierra-Chart-Version.

## Edge Cases und Fehlerfälle

- Positionsgröße < Target-Anzahl: nur die nächsten Targets, je 1 Kontrakt; Warnung. Bei sehr kleiner Menge kann dadurch ein Target unter 100 % vor dem RR-Target liegen; das RR-Target wird dann ggf. nicht bedient.
- Positionsgröße 1: nur das nächste Target.
- `Maximum Position Size` begrenzt die Menge vor der Aufteilung; Summe = gecappte Menge.
- Prozentwerte erzeugen nach Rundung gleiche/zu nahe Preise: Fehler, keine Order.
- Prozentwert `100` oder `≤ 0`: Fehler, keine Order.
- Mehr als 3 Werte oder ungültige Zeichen: Fehler; Varianten werden ausgeblendet.
- Das RR-Target auf der falschen Seite des Entry: bestehender Geometrie-Fehler.
- `Quantity < 1`: bestehender Fehler.
- OCO-Summe ≠ `OrderQuantity`: durch Konstruktion ausgeschlossen; ein Sierra-Chart-Reject wird mit Fehlercode und Text geloggt.
- Bestehende Chartbooks: neues Input am Ende, Default leer, keine Verhaltensänderung.

## Tests und Verifikation

- Temporäres lokales C++-Harness (nicht committet) für Parser, Target-Builder und Mengenaufteilung:
  - Parser: `""` → 0; `"50,75"` → 2; `"80,120,150"` → 3; `" 50 , 75 "` → 2; `"50.5,75.25"` → 2; `"50,,75"`, `"abc"`, `"-10"`, `"100"`, `"50,75,80,90"` → Fehler.
  - Preise: Entry 100, RR-Target 110, Tick 0.25; `50,75` → 105/107.5/110; `80,120,150` → 108/110/112/115; Sell analog 95/92.5/90 bzw. 92/90/88/85; Rundung und Ein-Tick-Abstand prüfen.
  - Aufteilung: 5/2 → 3,2; 8/3 → 3,3,2; 10/4 → 3,3,2,2; 6/4 → 2,2,1,1; 2/4 → 1,1; 1/4 → 1.
- `git diff --check` und manueller Diff-Review (Input-Indizes, Menü-Keys, Feldnamen, keine unbeabsichtigten Änderungen).
- Sierra Chart **Remote Build** durch den Nutzer und Test in der Simulation:
  - Leeres Input: Basis-Einträge, 1-Target-Regression.
  - `50,75`: Menü zeigt 2/3 Targets; Preise 50/75/100 %, Mengen prüfen.
  - `80,120,150`: Menü zeigt 2/3/4 Targets; ein Target unter 100 %.
  - Buy/Sell, Limit/Stop-Limit, Cross-Trading, `Maximum Position Size`.
  - 8 bei 3 Targets → 3-3-2; 5 bei 2 Targets → 3-2.
  - Gemeinsamer Stop, OCO-Gruppenmengen, Reststop nach Target 1.
  - `PARTIAL EXIT`-Benachrichtigungen mit `Notify on Partial Fill` an/aus.
  - Input ändern → Menü-Sichtbarkeit aktualisiert sich; ungültiges Input → nur Basis-Einträge plus Warnung.

## Annahmen

- Die Prozentwerte beziehen sich auf den **Abstand des RR-Targets vom Entry**, nicht auf den absoluten Preis; 100 % = RR-Target.
- Das RR-Target ist immer Teil der Order; die Prozentwerte sind ausschließlich zusätzliche Targets.
- Die Prozentliste wird als Menge verstanden und nach Abstand sortiert; die Eingabereihenfolge ist unkritisch.
- Maximal 3 zusätzliche Targets (4 insgesamt).
- Der Rest der Positionsgröße geht an die nächsten Targets.
- Bei kleiner Positionsgröße werden die nächsten Targets verwendet; das kann dazu führen, dass ein Target unter 100 % vor dem RR-Target liegt.
- Die Freigabe des Plans bestätigt die flachen Menüeinträge als ACSIL-taugliche Ersatzlösung für das nicht mögliche Untermenü.

## Deliverables

- `specs/multitarget.md` (dieser Plan).
- `RewardRiskBracketOrders.cpp` (Input, Parser, Target-/Mengenlogik, Menümatrix, Order-Aufbau, Logging).
- `README.md` (Inputs, Multi-Target-Abschnitt, Menü-Beschränkung, Upgrade/Kompatibilität, Benachrichtigungen).
- Optional: Kopie der aktualisierten Datei in den `ACS_Source`-Ordner der Sierra-Chart-Installation für den Remote Build; Build und Simulation durch den Nutzer.

## Nicht im Scope

- Echte Untermenüs im Chart-Kontextmenü (von ACSIL nicht unterstützt).
- Zusätzliche Chart-Zeichnungen für die Prozent-Targets (die Preise stehen im Message Log).
- Mehrere RR-Tools oder das Auslesen von Zeichnungs-Target-2/3/4-Werten.
- Änderung der Fill-Erkennung, Order-ID-Logik oder Benachrichtigungskanäle.
- Neue Ordertypen außer den bestehenden Limit-/Stop-Limit-Entries.

## Nachtrag (nach der ersten Simulation)

Die erste SC-Replay-Simulation mit zwei Targets zeigte zwei Auffälligkeiten:

- **Stop-Menge:** Sierra Chart teilt den gemeinsamen Stop (`StopAllPrice`,
  OCO-Gruppe „All Groups“) in **einen Stop je Target-OCO-Gruppe** auf (im
  Beispiel 2 + 1 Kontrakte). Auf dem Chart werden Orders gleichen Preises auf
  einer Linie zusammengefasst; `TQ:<n>` ist die Summe aller Orders an dieser
  Linie, dahinter steht die Menge der sichtbaren Einzelorder. Die Position ist
  damit vollständig abgesichert; die Einzelorders stehen im Fenster
  **Trade → Trade Orders**. Beim Fill des ersten Targets wird dessen Stop
  storniert, der verbleibende Stop sichert den Rest.
- **Preisverschiebung:** Sierra Chart wandelt die absoluten Target-/Stop-Preise
  in Offsets zum Parent-Preis um und wendet sie beim Fill auf den
  **tatsächlichen Fill-Preis** an (globale Einstellung
  `Adjust Attached Orders to Maintain Same Offset on Parent Fill`, Default
  Yes). Ein besserer Limit-Fill verschiebt damit alle Targets und den Stop.
  Die Einstiegslinie im Chart zeigt den tatsächlichen Fill, nicht den
  Limit-Preis.

Die Study selbst greift **nicht** in die Attached Orders ein. Eine zunächst
angedachte automatische Preiskorrektur (inkl. Input) wurde auf Wunsch des
Nutzers wieder entfernt, weil das Verhalten über die globale SC-Einstellung
`Adjust Attached Orders to Maintain Same Offset on Parent Fill` gesteuert
wird: **No** = die absoluten RR-Preise bleiben erhalten, **Yes** = die Offsets
werden auf den Fill-Preis angewendet. Die Fill-Erkennung und die Order-ID-Logik
bleiben unverändert.

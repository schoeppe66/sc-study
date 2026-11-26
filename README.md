# Reward/Risk Bracket Orders – Sierra Chart Study (ACSIL)

Eine eigene Sierra-Chart-Study, die aus dem **Reward/Risk-Tool** (Chart Drawing) die
Handelsparameter liest und per Kontextmenü eine risiko-gewichtete **Bracket-Order**
(Entry + Stop Loss + Target) auslöst.

## Was die Study macht

1. **Auslesen des Reward/Risk-Tools**
   Die Study liest die drei Anker des Reward/Risk-Tools:
   | Anker        | Bedeutung   | s_UseTool-Feld |
   |--------------|-------------|----------------|
   | Begin Anchor | Stop Loss   | `BeginValue`   |
   | End Anchor   | Entry       | `EndValue`     |
   | Third Anchor | Target      | `ThirdValue`   |

2. **Kontextmenü-Einträge**
   Solange auf dem Chart ein (aktiviertes) Reward/Risk-Tool vorhanden ist, erscheinen
   beim Rechtsklick im Chart-Kontextmenü vier neue Einträge:
   - **RR Auto Size: Buy Limit Bracket**
   - **RR Auto Size: Buy Stop Limit Bracket**
   - **RR Auto Size: Sell Limit Bracket**
   - **RR Auto Size: Sell Stop Limit Bracket**

3. **Positionsgröße & Order**
   Beim Anklicken eines Eintrags wird die Positionsgröße berechnet:

   ```
   Positionsgröße = Maximaler Verlust / |Entry − Stop Loss|
   ```

   Der Währungsabstand wird dabei über die **Tick Size** und den
   **Currency Value per Tick des tatsächlich gehandelten Symbols** berücksichtigt
   (funktioniert also auch bei Futures und bei Cross-Trading, siehe unten).

   Ist ein **Maximum Position Size** gesetzt, wird die berechnete Menge
   darauf begrenzt.

   Anschließend wird die Entry-Order als **Bracket-Order** (mit angehängtem
   Stop Loss und Target) abgesendet.

4. **Cross-Trading (Chart-Symbol ≠ Handelssymbol)**
   Ist in **Chart → Chart Settings → Trade and Current Quote Symbol** ein
   anderes Symbol hinterlegt (z. B. Chart = ES, Handel = MES), wird die
   Positionsgröße mit Tick Size und Currency Value per Tick **dieses
   Handelssymbols** berechnet. Die Order selbst wird automatisch für das
   Handelssymbol abgesendet (Sierra Chart nutzt dieses Symbol für alle
   Trading-Funktionen).

## Eingabefelder (Study Settings)

| Eingabe | Typ | Standard | Bedeutung |
|---|---|---|---|
| Maximum Loss (Currency) | Zahl | 500 | **Maximaler Verlust** je Trade (das geforderte Eingabefeld) |
| Trade Account | Text | leer | Handelskonto; leer = Konto des Charts |
| Time In Force | Liste | Good Till Canceled | `Day` oder `Good Till Canceled` |
| Send Orders To Trade Service | Ja/Nein | Nein | Ja = Live-Order an den Service, Nein = Simulation |
| Round Quantity Down | Ja/Nein | Ja | Ja = abrunden, Nein = kaufmännisch runden |
| Stop Limit Offset (Ticks) | Ganzzahl | 0 | Abstand der Limit- von der Trigger-Preis für Stop-Limit-Einträge |
| Maximum Position Size (0 = unlimited) | Ganzzahl | 0 | **Maximalwert der Positionsgröße**; 0 = keine Begrenzung |

## Voraussetzungen für echte Orders

- **Trade → Auto Trading Enabled – Global** und
  **Trade → Auto Trading Enabled – Chart** müssen aktiviert sein.
- Ohne **Send Orders To Trade Service = Ja** laufen die Orders nur in der
  Sierra-Chart-Simulation.
- Das Chart muss einen ausgewählten **Trade Account** haben (Trade Window).

## Build & Installation

1. Die Datei `RewardRiskBracketOrders.cpp` in den Ordner **`ACS_Source`** der
   Sierra-Chart-Installation kopieren.
2. In Sierra Chart: **Analysis → Build Custom Studies DLL**.
3. Im Fenster: **File → Select Files** → `RewardRiskBracketOrders.cpp` auswählen.
4. **Build → Remote Build** (oder lokal mit Visual C++, falls installiert).
5. Study hinzufügen: **Analysis → Studies → Add Custom Study →**
   *Reward/Risk Bracket Orders* → **Add**.

## Bedienung

1. Study auf den Chart legen.
2. **Tools → Reward Risk** wählen und das Reward/Risk-Tool auf dem Chart zeichnen:
   - **Begin** = Stop Loss
   - **End** = Entry
   - **Third** = Target
   - Für einen **Kauf**: Stop unter Entry, Target über Entry.
   - Für einen **Verkauf**: Stop über Entry, Target unter Entry.
3. Rechtsklick auf den Chart → gewünschten Eintrag wählen
   (z. B. **RR Auto Size: Buy Limit Bracket**).
4. Die Study meldet im **Message Log** die berechnete Menge und Preise.

## Hinweise

- **Warum waren mehr als 1 Kontrakt nicht möglich?** Sierra Chart begrenzt beim
  Auto Trading die maximale Positionsgröße standardmäßig auf **1** Kontrakt
  (`sc.MaximumPositionAllowed = 1`). Die Study setzt diesen Wert jetzt auf die
  Eingabe **Maximum Position Size** bzw. auf einen großen Wert, wenn `0`
  (unbegrenzt) eingestellt ist – dadurch sind auch größere Mengen möglich.
- Die Study verwendet bevorzugt das **aktuell ausgewählte** Reward/Risk-Tool;
  ist keines ausgewählt, wird das zuletzt gezeichnete/geänderte verwendet.
- Wird die Mengenberechnung < 1, erscheint eine Meldung im Log und es wird
  keine Order gesendet (z. B. wenn der maximale Verlust zu klein oder der
  Stop-Abstand zu groß ist).
- Für die Richtung wird geprüft, ob die Zeichnung konsistent ist
  (Kauf: Stop < Entry < Target, Verkauf: Target < Entry < Stop). Bei
  Inkonsistenz wird keine Order gesendet.

## Kompatibilität

Die Study nutzt die ACSIL-Funktion `sc.GetSelectedUserDrawnDrawingFromChart()`
(eine neuere Funktion) für das aktuell ausgewählte Drawing. Sollte der Build in
einer älteren Sierra-Chart-Version daran scheitern, einfach den entsprechenden
Block in `GetRewardRiskTool()` auskommentieren – der Fallback über
`sc.GetUserDrawnChartDrawing()` genügt.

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

5. **Telegram-Benachrichtigung**
   Beim Füllen (Fill) des angehängten Stop-Loss bzw. Target (optional auch des
   Entry) wird automatisch eine Nachricht per Telegram-Bot-API versendet –
   siehe Abschnitt „Telegram-Benachrichtigung“.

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
| Send Telegram Notifications | Ja/Nein | Nein | **Master-Schalter** für die Telegram-Benachrichtigung |
| Telegram Bot Token | Text | leer | Bot-Token von @BotFather |
| Telegram Chat ID | Text | leer | Ziel-Chat (persönliche ID, Gruppen-ID oder @channelname) |
| Notify on Entry Fill | Ja/Nein | Nein | Zusätzlich beim Entry-Fill benachrichtigen |
| Notify on Stop Fill | Ja/Nein | Ja | Beim Stop-Loss-Fill benachrichtigen |
| Notify on Target Fill | Ja/Nein | Ja | Beim Target-Fill benachrichtigen |

## Voraussetzungen für echte Orders

- **Trade → Auto Trading Enabled – Global** und
  **Trade → Auto Trading Enabled – Chart** müssen aktiviert sein.
- **Trade → Trade Simulation Mode On** muss **ausgeschaltet** sein (Live-Modus).
- Das Study-Eingabefeld **Send Orders To Trade Service** muss **Ja** sein.
- Das Chart muss einen ausgewählten **Trade Account** haben (Trade Window).

> **Wichtig – Konsistenz:** Das Eingabefeld **Send Orders To Trade Service**
> muss zum globalen **Trade → Trade Simulation Mode On** passen, sonst wird die
> Order ignoriert und der **Trade Service Log** meldet:
>
> `SendOrdersToTradeService is not consistent with 'Trade >> Trade Simulation Mode On' setting. Order action ignored`
>
> | Trade Simulation Mode On | Send Orders To Trade Service | Ergebnis |
> |---|---|---|
> | **EIN** (Simulation) | **Nein** | Order läuft in der Simulation |
> | **AUS** (Live) | **Ja** | Order geht an den Handels-Service |
>
> Beispiel: Du schaltest **Trade Simulation Mode On** aus (Live) → stelle das
> Eingabefeld **Send Orders To Trade Service** auf **Ja**, sonst wird die Order
> mit obiger Meldung ignoriert.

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

## Telegram-Benachrichtigung (Stop-Loss / Target)

Beim **Füllen (Fill)** des angehängten Stop-Loss bzw. Target (optional auch des
Entry) sendet die Study automatisch eine Telegram-Nachricht – z. B.:

```
[RR Bracket] STOP-LOSS ausgeloest
Symbol: MESZ5
Seite: Short
Menge: 2
Fill: 6012.25
```

### Einrichtung

1. **Bot erstellen:** In Telegram mit **@BotFather** einen neuen Bot anlegen.
   Der BotFather liefert einen **Token** (z. B. `123456789:AAE...`). Diesen in
   das Eingabefeld **Telegram Bot Token** eintragen.
2. **Chat-ID ermitteln:** Dem Bot einmal eine Nachricht schicken (Start-Button
   drücken), dann im Browser aufrufen:

   ```
   https://api.telegram.org/bot<TOKEN>/getUpdates
   ```

   Im Ergebnis unter `message.chat.id` steht die Chat-ID. Alternativ liefert
   **@userinfobot** die eigene Chat-ID. Für Gruppen/Kanäle den Bot zur Gruppe
   bzw. als Kanal-Administrator hinzufügen und die Gruppen-/Kanal-ID verwenden
   (oft negativ, z. B. `-1001234567890`), oder den öffentlichen
   `@channelname`.
3. In den Study-Einstellungen **Send Telegram Notifications = Ja** setzen und
   die gewünschten Einzelmeldungen (Entry/Stop/Target) aktivieren.
4. Ob der Versand klappt, zeigt der **Message Log**
   (`Telegram sendMessage Result=…`).

### Besonderheiten

- Der Bot-Token ist ein **Geheimnis**: nie in den Quelltext committen, nur in
  die Study-Einstellungen (Chartbook) eintragen.
- Überwacht wird jeweils die **zuletzt platzierte** Bracket-Order (Entry + Stop
  + Target). Wird eine neue Bracket abgeschickt, werden die alten IDs ersetzt.
- Der Versand erfolgt über die native ACSIL-Funktion
  `sc.MakeHTTPPOSTRequest()` direkt an die Telegram-Bot-API; ein separater
  Dienst ist nicht nötig.
- Funktioniert in **Simulation und Live** (sofern Auto Trading aktiv ist).
- Die Nachrichten-Texte sind bewusst ohne Umlaute gehalten (ASCII), damit die
  Quelltext-Kodierung beim Remote-Build unkritisch bleibt.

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

# Reward/Risk Bracket Orders – Sierra Chart Study (ACSIL)

A custom Sierra Chart study that reads the trading parameters from the
**Reward/Risk tool** (chart drawing) and, via the context menu, places a
risk-weighted **bracket order** (Entry + Stop Loss + Target).

## What the study does

1. **Reading the Reward/Risk tool**
   The study reads the three anchors of the Reward/Risk tool:
   | Anchor        | Meaning   | s_UseTool field |
   |---------------|-----------|-----------------|
   | Begin Anchor  | Stop Loss | `BeginValue`    |
   | End Anchor    | Entry     | `EndValue`      |
   | Third Anchor  | Target    | `ThirdValue`    |

2. **Context menu entries**
   As long as an (enabled) Reward/Risk tool is present on the chart, four new
   entries appear in the chart context menu on right-click:
   - **RR Auto Size: Buy Limit Bracket**
   - **RR Auto Size: Buy Stop Limit Bracket**
   - **RR Auto Size: Sell Limit Bracket**
   - **RR Auto Size: Sell Stop Limit Bracket**

3. **Position size & order**
   Clicking an entry calculates the position size:

   ```
   Position size = Maximum loss / |Entry - Stop Loss|
   ```

   The currency distance is accounted for via the **tick size** and the
   **currency value per tick of the actually traded symbol** (so it also works
   for futures and for cross-trading, see below).

   If a **Maximum Position Size** is set, the calculated quantity is capped
   at it.

   The entry order is then sent as a **bracket order** (with an attached
   stop loss and target).

4. **Cross-trading (chart symbol ≠ trade symbol)**
   If a different symbol is configured under **Chart → Chart Settings → Trade
   and Current Quote Symbol** (e.g. Chart = ES, Trade = MES), the position size
   is calculated using the tick size and currency value per tick of **that
   trade symbol**. The order itself is automatically sent for the trade symbol
   (Sierra Chart uses that symbol for all trading functions).

5. **Order fill notifications**
   Executed fills are detected through the Sierra Chart order fill list and
   reported in the **Message Log**. All executions of one order are summarized
   into a **single message per trade event** (total quantity, average fill price
   – e.g. `BUY 10 M2K-202612-CME-USD @ 2771.02000 (avg. of 3 fills)`). Optionally
   an **alert sound** (Alerts Manager), a **Telegram** message and an **e-mail**
   can be triggered – see the "Order fill notifications" section. For exits the
   **profit/loss**, the **commissions** and the **net result** are part of the
   message, and a **chart image** can be saved on every exit.

## Inputs (Study Settings)

| Input | Type | Default | Meaning |
|---|---|---|---|
| Maximum Loss (Currency) | Number | 500 | **Maximum loss** per trade (the required input) |
| Trade Account | Text | empty | Trading account; empty = account of the chart |
| Time In Force | List | Good Till Canceled | `Day` or `Good Till Canceled` |
| Send Orders To Trade Service | Yes/No | No | Yes = live order to the service, No = simulation |
| Round Quantity Down | Yes/No | Yes | Yes = round down, No = round half-up |
| Stop Limit Offset (Ticks) | Integer | 0 | Distance of the limit from the trigger price for stop-limit entries |
| Maximum Position Size (0 = unlimited) | Integer | 0 | **Maximum position size**; 0 = no limit |
| Send Telegram Notifications | Yes/No | No | **Master switch** for the Telegram notification |
| Telegram Bot Token | Text | empty | Bot token from @BotFather |
| Telegram Chat ID | Text | empty | Target chat (personal ID, group ID or @channelname) |
| Notify on Entry Fill | Yes/No | Yes | Notify when a fill opens or increases the position |
| Notify on Exit Fill | Yes/No | Yes | Notify when a fill closes the position (stop or target) |
| Notify on Partial Fill | Yes/No | No | Notify on partial executions and partial exits |
| Alert Sound Number (0 = no alert) | Integer | 1 | Alert sound 1–150 for `sc.SetAlert()`; 0 = Alert Manager entry only |
| Send E-mail Notifications | Yes/No | No | **Master switch** for the e-mail notification |
| E-mail Address | Text | empty | Recipient of the e-mail notifications |
| Save Chart Image on Exit | Yes/No | No | Saves a PNG of the chart window to the **Chart Image Folder** on every exit fill |
| Chart Image Include Overlays | Yes/No | No | Yes = the image also contains the windows placed above the chart |
| Chart Image Folder (blank = automatic) | Text | empty | Folder in which the PNG files are searched; empty = `…\Images\` next to the Sierra Chart `Data` folder |

## Requirements for real orders

- **Trade → Auto Trading Enabled – Global** and
  **Trade → Auto Trading Enabled – Chart** must be enabled.
- **Trade → Trade Simulation Mode On** must be **disabled** (live mode).
- The study input **Send Orders To Trade Service** must be **Yes**.
- The chart must have a selected **Trade Account** (Trade Window).

> **Important – consistency:** The input **Send Orders To Trade Service** must
> match the global **Trade → Trade Simulation Mode On** setting, otherwise the
> order is ignored and the **Trade Service Log** reports:
>
> `SendOrdersToTradeService is not consistent with 'Trade >> Trade Simulation Mode On' setting. Order action ignored`
>
> | Trade Simulation Mode On | Send Orders To Trade Service | Result |
> |---|---|---|
> | **ON** (simulation) | **No** | Order runs in simulation |
> | **OFF** (live) | **Yes** | Order goes to the trade service |
>
> Example: You disable **Trade Simulation Mode On** (live) → set the input
> **Send Orders To Trade Service** to **Yes**, otherwise the order is ignored
> with the message above.

## Build & installation

1. Copy the file `RewardRiskBracketOrders.cpp` into the **`ACS_Source`** folder
   of the Sierra Chart installation.
2. In Sierra Chart: **Analysis → Build Custom Studies DLL**.
3. In the window: **File → Select Files** → select `RewardRiskBracketOrders.cpp`.
4. **Build → Remote Build** (or locally with Visual C++, if installed).
5. Add the study: **Analysis → Studies → Add Custom Study →**
   *Reward/Risk Bracket Orders* → **Add**.

## Usage

1. Add the study to the chart.
2. Select **Tools → Reward Risk** and draw the Reward/Risk tool on the chart:
   - **Begin** = Stop Loss
   - **End** = Entry
   - **Third** = Target
   - For a **buy**: stop below entry, target above entry.
   - For a **sell**: stop above entry, target below entry.
3. Right-click the chart → select the desired entry
   (e.g. **RR Auto Size: Buy Limit Bracket**).
4. The study reports the calculated quantity and prices in the **Message Log**.

## Order fill notifications

Sierra Chart does not provide an event callback for executed trades in ACSIL.
The study therefore polls the order fill list on every chart update:

1. `sc.GetOrderFillArraySize()` returns the number of fills of the chart's
   trade account.
2. The study remembers how many fills it has already processed in a persistent
   variable (`sc.GetPersistentInt`).
3. As soon as the size has increased, every new entry is read with
   `sc.GetOrderFillEntry()` into an `s_SCOrderFillData` structure.
4. That structure provides symbol, side, quantity, fill price and the internal
   order ID, so **no order IDs have to be stored** by the study.
5. All executions of one order that arrive in the same chart update are
   combined into **one trade event**: total quantity, volume weighted average
   price and the position before the first and after the last execution. A
   bracket whose entry or exit is filled in several parts therefore produces
   **one notification per order** – not one per partial execution.
6. The position before/after an event is **not** taken from
   `sc.GetTradePosition()`. That position is maintained by the trade service
   asynchronously and can still be stale or even wrong when the fill is
   reported: with a stale position, the exit of a long bracket was reported as
   a new short entry (`ENTRY | SELL 6 ... | Position 0 -> -1`). The study
   therefore keeps its **own position ledger** (`sc.GetPersistentDouble()`): it
   starts with the position the trade service reports when the monitor is
   initialized and is advanced by the signed quantity of every new fill.
7. As a safety net the **Trades list** is checked as well: when the order is the
   exit order of a closed trade, the event is reported as an **exit** even if the
   position ledger comes to a different result.

`sc.MaintainTradeStatisticsAndTradesData = true` is set in the study defaults,
which is required so that Sierra Chart maintains the fill list **and the Trades
list** (used for the profit/loss of an exit) for the study.

### Message Log

Every new **trade event** (all executions of one order) is written to the Message
Log (`sc.AddMessageToLog`), e.g. an entry that was filled in three parts and an
exit that was filled in six parts:

```
Reward/Risk Bracket Orders: ENTRY | BUY 10 M2K-202612-CME-USD @ 2771.02000 (avg. of 3 fills) | Position 0 -> 10 | Order #2765 | 2026-12-03 10:50:19
Reward/Risk Bracket Orders: EXIT | SELL 10 M2K-202612-CME-USD @ 2780.70000 (avg. of 6 fills) | Position 10 -> 0 | P/L: +484.00 | Commission: 12.40 (est.) | Net: +471.60 | Order #2766 | 2026-12-03 11:06:04
```

Instead of one message per partial execution there is one message per order, with
the total quantity and the volume weighted average price. A single execution is
shown without the fill count and with its exact fill price.

The event type is derived from the position before and after the event:

| Event | Meaning |
|---|---|
| `ENTRY` | position was flat and is opened |
| `ADD` | position is increased |
| `PARTIAL EXIT` | position is reduced but not closed |
| `EXIT` | position is closed (stop or target) |
| `REVERSE` | position is closed and a new one in the opposite direction is opened |
| `FILL` | the fill is not part of the tracked symbol, `Position n/a` |

> **Limitation:** the executions are aggregated per order and chart update. If
> Sierra Chart delivers the executions of one order in several chart updates
> (for example a limit order that fills in pieces minutes apart), one message per
> update is sent.

### Profit/loss and commissions on exits

Every event that closes or reduces a position (`EXIT`, `PARTIAL EXIT` and the
closing part of a `REVERSE`) gets a profit/loss block in the message:

```
EXIT | SELL 10 M2K-202612-CME-USD @ 2780.70000 (avg. of 6 fills) | Position 10 -> 0 | P/L: +484.00 | Commission: 12.40 (est.) | Net: +471.60 | Order #2766 | ...
```

- **P/L** is the realized gross profit/loss of the closed quantity. The study
  searches the trade that the event closed in the chart's **Trades list**
  (`sc.GetTradeListSize()` / `sc.GetTradeListEntry()`) – first by the exit
  order ID, then by the close date-time. The gross value is calculated from the
  entry and exit price of that trade with the **tick size** and the **currency
  value per tick** of the traded symbol, so it also works with cross-trading.
- **Commission** is taken from the Trades list when Sierra Chart provides it.
  Otherwise the **Round Turn Commission** of the symbol
  (`sc.RoundTurnCommission`, configured under **Global Settings → Symbol
  Settings**) is used and marked with `(est.)`:
  `Commission: 7.62 (est.)`.
- **Net** = P/L − commission.

Notes:

- For the Trades list to know the commission, the chart setting
  **Chart → Chart Settings → Trading → Use Symbol Commission Setting in Trade
  List and Statistics Calculations** must be set to **Yes**. Without it the
  study falls back to the estimate described above.
- If the trade cannot be found in the Trades list (for example during a
  **Bar Replay**, or when the fill belongs to a trade account that the chart's
  Trades list does not contain), the profit/loss of the last completed trade
  from `sc.GetTradePosition()` is used. If that value is not available either,
  the message shows `P/L: n/a` instead of a wrong number.
- The block is also written to the Message Log and is part of the e-mail and
  alert text, not only of the Telegram message.
- The currency is not formatted with a symbol, because Sierra Chart does not
  provide the currency of the trade account in ACSIL.

### Chart image (screenshot) on exit

Set **Save Chart Image on Exit = Yes** to save a PNG of the chart window on
every exit fill. The study uses `sc.SaveChartImageToFileExtended()`; the file
is written into the **Chart Image Folder** configured under
**Global Settings → Paths → Chart Image Folder**, and the full path is
written to the Message Log:

```
Reward/Risk Bracket Orders: Chart image saved: Y:\SierraChart\Images\MNQ-202612-CME-USD 2026-12-02 13_42_44.png (18421 bytes)
```

- The capture is **delayed by about 2 seconds** after the exit fill, so the
  chart has been repainted and the exit is visible on the image.
- The study builds the **full path and file name** itself
  (`<Chart Image Folder>\<Symbol> <date> <time>.png`) and passes it to
  `sc.SaveChartImageToFileExtended()`. That is how the function is meant to be
  used (same as in the working reference studies); with an empty string Sierra
  Chart generates the name itself and writes the image delayed, which produced
  black images. If Sierra Chart nevertheless writes to another file name, the
  newest `.png` of the image folder is used instead (see the **Chart Image
  Folder** input; empty = `…\Images\` next to the Sierra Chart `Data` folder).
- **Sierra Chart copies the image from the desktop.** If the chart window is
  minimized, hidden or covered by another window, the file is a black image of
  only about 1–2 KB. The study detects this and writes a warning with the file
  path to the Message Log:

  ```
  Reward/Risk Bracket Orders: Chart image is only 1598 bytes and is probably black (Y:\SierraChart\Images\NQ-202612-CME 2026-12-02 14_01_41.png). At the capture time the chart window was active: no, the window existed: yes. Sierra Chart copies the image from the desktop: the chart window must be visible (not a hidden chartbook tab, not minimized and not covered by another window). Disable Global Settings >> General Settings >> Destroy Chart Windows When Hidden so hidden charts keep their window, and make sure the chart window is really on screen.
  ```

  The warning contains the window state at the capture time
  (`window active: yes/no`, `window existed: yes/no`), which shows whether the
  chart was reachable for the capture. If **Chart Image Include Overlays** is
  **Yes**, the warning asks to set it to **No** as well. Keep the chart window visible and in
  front when an exit can happen (and disable
  **Global Settings → General Settings → Destroy Chart Windows When Hidden** so
  charts in other chartbook tabs are not destroyed). If the image is still black
  although the chart is visible, disable
  **Global Settings → Graphics Settings → Other → Use OpenGL for Chart
  Graphics** and restart Sierra Chart – OpenGL chart rendering is a known
  source of black image captures (especially under Wine/CrossOver).
- **Chart Image Include Overlays = Yes** also captures the windows placed above
  the chart (i.e. the chart window including overlays). This mode copies the
  desktop together with the overlaying windows and produced **black images** in
  a Wine/CrossOver setup – keep it at **No** unless the overlays are really
  needed. With **No** (default) the chart itself is drawn into the image.
- The image is taken once per update that contains an exit fill, independent of
  the notification inputs.

> **Sending the image to Telegram is not part of this version yet.** ACSIL can
> only send text with `sc.MakeHTTPPOSTRequest()` (`SCString` is null
> terminated), so the binary `multipart/form-data` upload that the Telegram
> `sendPhoto` method requires cannot be done from the study itself. The saved
> file is the hook for the next step: either a small local bridge (for example
> an n8n webhook that receives the image and sends it with a Telegram node) or
> an external `curl` call. The Telegram text message is sent directly and
> unchanged.

### Alert sound and Alerts Manager

If **Alert Sound Number** is greater than 0, `sc.SetAlert()` is called for every
update that contains new fills. The message is written to
**Window → Alert Manager → Log** and the configured sound is played.

> **Important:** assign a sound file to the chosen alert number under
> **Global Settings → General Settings → Alerts** and make sure it is not muted,
> otherwise the alert is logged without a sound.

### Telegram

Set **Send Telegram Notifications = Yes**, enter the bot token and the chat ID.
One message per trade event is sent, e.g.:

```
[RR Bracket] EXIT | SELL 10 M2K-202612-CME-USD @ 2780.70000 (avg. of 6 fills) | Position 10 -> 0 | P/L: +484.00 | Commission: 12.40 (est.) | Net: +471.60 | Order #2766 | 2026-12-03 11:06:04
```

If one chart update contains several events (for example an exit and a new
entry), they are sent as one message with one line per event.

1. **Create a bot:** In Telegram, create a new bot with **@BotFather**.
   BotFather returns a **token** (e.g. `123456789:AAE...`). Enter it in the
   **Telegram Bot Token** input.
2. **Determine the chat ID:** Send the bot a message once (press the Start
   button), then open this URL in a browser:

   ```
   https://api.telegram.org/bot<TOKEN>/getUpdates
   ```

   The chat ID is in the result under `message.chat.id`. Alternatively,
   **@userinfobot** returns your own chat ID. For groups/channels, add the bot
   to the group or as a channel administrator and use the group/channel ID
   (often negative, e.g. `-1001234567890`), or the public `@channelname`.
3. Whether sending works is shown in the **Message Log**
   (`Telegram sendMessage Result=…`).

The bot token is a **secret**: never commit it to source control, only enter it
in the study settings (chartbook). Sending uses the native ACSIL function
`sc.MakeHTTPPOSTRequest()` directly to the Telegram Bot API; no separate service
is needed.

### E-mail

Set **Send E-mail Notifications = Yes** and enter the recipient in
**E-mail Address**. Sending uses `sc.SendEmailMessage()` and therefore requires
the e-mail settings in Sierra Chart
(**Global Settings → General Settings → E-mail**).

### Notes on fill detection

- **Historical fills are not replayed.** The fill list is adopted silently when
  the study is started and during a full recalculation
  (`sc.IsFullRecalculation`), so opening the chart or changing study settings
  does not trigger alarms for fills that have already happened.
- **Asynchronously loaded fills are ignored.** Sierra Chart loads the fill list
  after a chart reload with a delay. Only fills that are newer than the last
  processed fill are reported, so a reload does not produce duplicate messages.
- **Partial fills** change `sc.GetOrderFillArraySize()` on every partial
  execution. Partial executions that arrive in the same chart update are
  aggregated, so they do not produce extra messages. **Notify on Partial Fill**
  is only relevant for a position that is reduced but not closed
  (`PARTIAL EXIT`) and for executions of one order that arrive in different
  chart updates.
- **Position ledger instead of position data:** the entry/exit classification
  uses the study's own position ledger, which is advanced by the fills
  themselves (see above). This is deliberate: `sc.GetTradePosition()` is updated
  asynchronously by the trade service and was observed to be wrong at the moment
  the exit fills were reported, which turned an exit into a new short entry.
  The ledger is initialized from `sc.GetTradePosition()` when the study starts
  and is corrected by the Trades list safety net described above.
- **Fills of another symbol** of the same trade account (for example a manual
  trade in a second market) are still reported, but as plain `FILL` with
  `Position n/a`, because the ledger only covers the traded symbol.
- **Replay:** during a Bar Replay the replay clock is used as the time base, so
  simulated replay fills are reported as well.
- **All fills of the chart's trade account are reported**, including manual
  trades made in the Trade Window, because the study no longer filters by order
  ID. The fill's own symbol is included in the message.
- Fills are shown in the Message Log even when alert, Telegram and e-mail are
  disabled or filtered out by the "Notify on …" inputs. The Message Log always
  receives one line per trade event, independent of the notification settings.
- Works in **simulation and live** (as long as auto trading is enabled).
- The message texts are deliberately kept ASCII so that the source encoding
  stays safe during remote builds.
- **Profit/loss, commission and net** are only appended for events that close or
  reduce a position, never for entries and adds.
- The **chart image** is saved with the chart as it is currently displayed
  (time range, studies, drawings), not with a historical state at the time of
  the exit.

## Notes

- **No order IDs are stored.** Fill detection is based entirely on the order
  fill list, so a notification also works after the order has left the Orders
  list (e.g. after a reconnect) and no persistent state has to be kept in sync.
- **Why was more than 1 contract not possible?** For auto trading, Sierra Chart
  limits the maximum position size to **1** contract by default
  (`sc.MaximumPositionAllowed = 1`). The study now sets this value to the
  **Maximum Position Size** input, or to a large value when `0` (unlimited) is
  set – this makes larger quantities possible.
- The study prefers the **currently selected** Reward/Risk tool; if none is
  selected, the most recently drawn/modified one is used.
- If the calculated quantity is < 1, a message appears in the log and no order
  is sent (e.g. if the maximum loss is too small or the stop distance is too
  large).
- For the direction, it is checked whether the drawing is consistent
  (buy: Stop < Entry < Target, sell: Target < Entry < Stop). On inconsistency,
  no order is sent.

## Behaviour changes in this version

- **One message per order instead of one per partial execution.** All executions
  of an order that arrive in the same chart update are summarized (total
  quantity, average price). The message text therefore differs from the earlier
  version: `BUY 10 ... @ 2771.02000 (avg. of 3 fills)` instead of three lines
  with `BUY 2`, `BUY 4` and `BUY 4`.
- **The exit is recognized reliably.** The entry/exit classification no longer
  depends on `sc.GetTradePosition()`, which could still be stale or wrong when
  the exit fills were reported (an exit was then labelled `ENTRY` with a
  position like `0 -> -1`). The study now keeps its own position ledger and
  additionally checks the Trades list.
- **Two persistent values were added** (the tracked position and the symbol it
  belongs to). They are created automatically; after replacing the DLL the
  ledger starts at the position that the trade service reports, so an open
  position is adopted correctly.

## Compatibility

The study uses the ACSIL function `sc.GetSelectedUserDrawnDrawingFromChart()`
(a newer function) for the currently selected drawing. If the build fails in an
older Sierra Chart version because of it, simply comment out the corresponding
block in `GetRewardRiskTool()` – the fallback via `sc.GetUserDrawnChartDrawing()`
is sufficient.

The profit/loss block uses `sc.GetTradeListSize()` / `sc.GetTradeListEntry()` and
the chart image uses `sc.SaveChartImageToFileExtended()` and the persistent
string functions (`sc.GetPersistentSCString()` / `sc.SetPersistentSCString()`).
If the build fails on an older Sierra Chart version because of these functions,
comment out the call to `ProcessPendingChartImage()` (image) respectively the
trade-list lookup in `GetExitPnL()` – the P/L then falls back to
`s_SCPositionData::LastTradeProfitLoss` and the commission to
`sc.RoundTurnCommission`.

### Upgrading from the previous version

The order fill handling was reworked: the study no longer stores internal order
IDs (and therefore no longer needs the "most recently placed bracket" state).
The inputs 11 and 12 were renamed – formerly **Notify on Stop Fill** and
**Notify on Target Fill**, now **Notify on Exit Fill** and **Notify on Partial
Fill**. Sierra Chart keeps the old Yes/No values for these input positions, so
check the notification inputs once after replacing the DLL.

The profit/loss block and the chart image are new. Two inputs were **appended**
at the end of the input list (**Save Chart Image on Exit**, **Chart Image
Include Overlays**), so all existing inputs keep their position and value. After
replacing the DLL, set **Save Chart Image on Exit** if the image should be
written; the profit/loss block is always active for exits and needs no input.

For correct commissions make sure that
**Chart → Chart Settings → Trading → Use Symbol Commission Setting in Trade
List and Statistics Calculations** is set to **Yes** and that the **Round Turn
Commission** is configured in the symbol settings.

## Lizenz

Dieses Projekt steht unter der **MIT-Lizenz**. Weitere Informationen findest du
in der Datei [LICENSE](LICENSE).

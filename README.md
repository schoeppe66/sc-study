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

5. **Telegram notification**
   When the attached stop loss or target (optionally also the entry) is filled,
   a message is automatically sent via the Telegram Bot API – see the
   "Telegram notification" section.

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
| Notify on Entry Fill | Yes/No | No | Additionally notify on entry fill |
| Notify on Stop Fill | Yes/No | Yes | Notify on stop-loss fill |
| Notify on Target Fill | Yes/No | Yes | Notify on target fill |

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

## Telegram notification (stop loss / target)

When the attached stop loss or target (optionally also the entry) is
**filled**, the study automatically sends a Telegram message – for example:

```
[RR Bracket] STOP-LOSS triggered
Symbol: MESZ5
Side: Short
Quantity: 2
Fill: 6012.25
```

### Setup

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
3. In the study settings, set **Send Telegram Notifications = Yes** and enable
   the individual notifications you want (Entry/Stop/Target).
4. Whether sending works is shown in the **Message Log**
   (`Telegram sendMessage Result=…`).

### Notes

- The bot token is a **secret**: never commit it to source control, only enter
  it in the study settings (chartbook).
- The **most recently placed** bracket order (Entry + Stop + Target) is
  monitored. When a new bracket is submitted, the old IDs are replaced.
- Sending uses the native ACSIL function `sc.MakeHTTPPOSTRequest()` directly to
  the Telegram Bot API; no separate service is needed.
- Works in **simulation and live** (as long as auto trading is enabled).
- The message texts are deliberately kept ASCII so that the source encoding
  stays safe during remote builds.

## Notes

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

## Compatibility

The study uses the ACSIL function `sc.GetSelectedUserDrawnDrawingFromChart()`
(a newer function) for the currently selected drawing. If the build fails in an
older Sierra Chart version because of it, simply comment out the corresponding
block in `GetRewardRiskTool()` – the fallback via `sc.GetUserDrawnChartDrawing()`
is sufficient.

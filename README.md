# Reward/Risk Bracket Orders – Sierra Chart Study (ACSIL)

A custom Sierra Chart study that reads the trading parameters from the
**Reward/Risk tool** (chart drawing) and, via the context menu, places a
risk-weighted **bracket order** (Entry + Stop Loss + up to four Targets).

## What the study does

1. **Reading the Reward/Risk tool**
   The study reads the three anchors of the Reward/Risk tool:
   | Anchor        | Meaning   | s_UseTool field |
   |---------------|-----------|-----------------|
   | Begin Anchor  | Stop Loss | `BeginValue`    |
   | End Anchor    | Entry     | `EndValue`      |
   | Third Anchor  | Target    | `ThirdValue`    |

2. **Context menu entries**
   As long as an (enabled) Reward/Risk tool is present on the chart, the chart
   context menu on right-click contains one entry per order type:
   - **RR Auto Size: Buy Limit Bracket**
   - **RR Auto Size: Buy Stop Limit Bracket**
   - **RR Auto Size: Sell Limit Bracket**
   - **RR Auto Size: Sell Stop Limit Bracket**

   These entries place a bracket with **one target** (the Reward/Risk target).

   If the **Additional Targets** input contains values, further entries are
   shown for the supported target counts, for example:
   - **RR Auto Size: Buy Limit Bracket - 2 Targets**
   - **RR Auto Size: Buy Limit Bracket - 3 Targets**
   - **RR Auto Size: Buy Limit Bracket - 4 Targets**

   Sierra Chart's chart shortcut menu API does not support real submenus, so
   these are separate entries grouped by their names; the 2/3/4-target entries
   only appear when the input provides enough percentages.

3. **Position size & order**
   Clicking an entry calculates the position size:

   ```
   Price risk per contract = |Entry - Stop Loss| / Tick size × Currency value per tick
   Risk per contract       = Price risk per contract + Round turn commission per contract
   Position size           = Maximum loss / Risk per contract
   ```

   The currency distance is accounted for via the **tick size** and the
   **currency value per tick of the actually traded symbol** (so it also works
   for futures and for cross-trading, see below).

   The **round turn commission per contract** is added to the price risk, so
   the **Maximum Loss** covers both the loss at the stop and the commission for
   opening and closing the position. The commission source and the exact rules
   are described under [Commissions](#commissions).

   If a **Maximum Position Size** is set, the calculated quantity is capped
   at it.

   The target prices are taken from the Reward/Risk tool and from the
   **Additional Targets** input:
   - The Reward/Risk tool's target is **100 %**.
   - Each value in the input is a percentage of the Reward/Risk target's
     distance from the entry. `50,75` adds targets at 50 % and 75 %;
     `80,120,150` adds 80 %, 120 % and 150 %.
   - The position size is distributed as evenly as possible across the
     selected targets. A remainder goes to the nearest targets; for example
     8 contracts on 3 targets are split **3-3-2** and 5 contracts on 2 targets
     are split **3-2**.

   The entry order is then sent as a **bracket order** with one common stop
   and the selected targets.

   After the entry fill, Sierra Chart's global setting **Adjust Attached
   Orders to Maintain Same Offset on Parent Fill** decides whether the attached
   orders keep their absolute prices or their offsets relative to the fill;
   see [Attached order prices after the fill](#attached-order-prices-after-the-fill).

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
| Maximum Loss (Currency) | Number | 500 | **Maximum loss** per trade, including the selected round turn commission for the calculated quantity (the required input) |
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
| Additional Targets (% of RR Target, comma sep., max 3) | Text | empty | Additional targets as percentages of the Reward/Risk target distance, e.g. `50,75` or `80,120,150`; empty = only the Reward/Risk target |
| Commission Source | List | Sierra Chart | `Sierra Chart` or `Study Inputs`; selects the source for position sizing and net profit/loss |
| Commission per Contract (Round Turn) | Number | 0.00 | All-in commission for opening and closing one contract in account currency; used when **Commission Source = Study Inputs**; `0` = commission-free |

## Multiple targets (up to 4)

The Reward/Risk tool always supplies a target at **100 %**. The
**Additional Targets** input defines up to three more targets as comma
separated percentages of the Reward/Risk target's distance from the entry:

| Input | Targets (sorted by distance from entry) | Total |
|---|---|---|
| `50,75` | 50 %, 75 %, 100 % | 3 |
| `80,120,150` | 80 %, 100 %, 120 %, 150 % | 4 |
| `120` | 100 %, 120 % | 2 |

The price of an additional target is calculated as:

```
target price = entry ± |RR target − entry| × (percentage / 100)
```

- Values **below 100 %** are between the entry and the Reward/Risk target;
  values **above 100 %** are beyond it.
- The percentages are sorted by distance from the entry. The order in the
  input therefore does not matter; `80,120,150` and `120,80,150` produce the
  same levels.
- `100` is the Reward/Risk target itself and is rejected in the input; the
  Reward/Risk target is always included automatically.
- Use a **dot** for decimal values (for example `62.5,125`); the comma is the
  separator between targets.
- Additional prices are rounded to the **tick size of the traded symbol**.
- If two targets would be at the same price, or closer than one tick, the
  order is **not** sent and the Message Log explains which targets conflict.

### Choosing the number of targets

The existing menu entries place **one** target (the Reward/Risk target). The
`- 2 Targets`, `- 3 Targets` and `- 4 Targets` entries use the Reward/Risk
target plus the nearest one, two or three additional percentages:

| Entry | Targets used (example input `80,120,150`) |
|---|---|
| `RR Auto Size: Buy Limit Bracket` | 100 % |
| `RR Auto Size: Buy Limit Bracket - 2 Targets` | 80 %, 100 % |
| `RR Auto Size: Buy Limit Bracket - 3 Targets` | 80 %, 100 %, 120 % |
| `RR Auto Size: Buy Limit Bracket - 4 Targets` | 80 %, 100 %, 120 %, 150 % |

The 2/3/4-target entries are only shown when the input provides enough
values. An input with one value shows the 2-target entry, an input with two
values shows the 2-target and 3-target entries, and an input with three values
shows all three variants.

> **Menu limitation:** ACSIL's chart shortcut menu supports only flat entries,
> not real submenus. The target-count variants are therefore separate entries
> named `... - 2 Targets`, `... - 3 Targets` and `... - 4 Targets`.

### Position size distribution

The position size is distributed as evenly as possible across the selected
targets. The remainder goes to the nearest targets:

| Position size | Targets | Distribution |
|---|---|---|
| 5 | 2 | **3-2** |
| 8 | 3 | **3-3-2** |
| 10 | 4 | **3-3-2-2** |
| 6 | 4 | **2-2-1-1** |
| 2 | 4 | **1-1** (only the two nearest targets) |

If the position size is smaller than the number of selected targets, only the
nearest targets are used and a warning is written to the Message Log. With a
position size of 1, only the nearest target is used. Because an additional
target may be below 100 %, that nearest target can be in front of the
Reward/Risk target; the target prices in the Message Log show exactly which
levels were used. For example:

```
Reward/Risk Bracket Orders: Buy Limit | Symbol=... | Quantity=8 | Entry=100.00000 | Stop=98.00000 | Targets=1:80.00% @ 108.00000/3, 2:100.00% @ 110.00000/3, 3:120.00% @ 112.00000/2 | ...
```

All targets share **one common stop**. Sierra Chart splits the stop into OCO
groups whose quantities match the target quantities. Every target except the
last one closes only part of the position and is reported as a
**`PARTIAL EXIT`**. Enable **Notify on Partial Fill** if you want alerts,
Telegram messages and e-mails for those intermediate targets.

## Commissions

Commissions are used in two places: the **position size** (maximum loss) and
the **net profit/loss** reported on exits. The **Commission Source** input
selects the source for both. With **Study Inputs**, both calculations use the
same configured rate; with **Sierra Chart**, the position size uses the
pre-trade estimate and the exit P/L may use the actual Trades list commission.

| Commission Source | Position size (before the order) | Net P/L on exits |
|---|---|---|
| `Sierra Chart` | `sc.RoundTurnCommission` of the symbol, if configured | Commission from the Trades list when available; otherwise `sc.RoundTurnCommission × closed quantity`, marked `(est.)` |
| `Study Inputs` | **Commission per Contract (Round Turn)** | The same configured value `× closed quantity`, marked `(configured)` |

**Commission per Contract (Round Turn)** is the all-in amount in the account
currency for opening **and** closing one contract. When **Commission Source**
is `Study Inputs`, this value replaces both Sierra Chart commission sources.
It is never added on top of them, and an explicit `0` means commission-free.

The commission model uses **one all-in round-turn amount per study instance**.
That rate applies to every symbol traded through the study. Separate rates per
symbol, separate entry/exit rates, per-order fees and percentage-based fees are
not modelled.

### Position sizing

The maximum loss is the total planned loss at the stop, including commissions:

```
Risk per contract = price risk per contract + round turn commission per contract
Position size     = Maximum loss / Risk per contract
```

Example: Maximum Loss `500`, price risk `100` per contract, round turn `4`
per contract:

```
500 / (100 + 4) = 4.807
Round Quantity Down = Yes  →  4 contracts
Planned loss at the stop    =  4 × 104 = 416
```

Without the commission the same inputs would have produced 5 contracts. The
commission is included **before** the quantity is rounded.

The existing **Round Quantity Down** input keeps its meaning:

- `Yes` (default): quantity is rounded down, so the planned loss at the stop
  stays within the maximum loss.
- `No`: quantity is rounded half-up. As before, this can exceed the maximum
  loss (in the example, 5 contracts × 104 = 520). Use `Yes` if the maximum
  loss is a hard limit.

Notes:

- With **Commission Source = Sierra Chart**, the pre-trade value
  `sc.RoundTurnCommission` is only an estimate. The Trades list may contain a
  different actual commission. Use **Study Inputs** when the maximum loss must
  include a known, account-specific commission.
- If the Sierra Chart round turn commission is not configured, no commission
  is included in the position size. The Trades list may still report a
  commission later.
- Slippage, exchange fees not included in the round turn value and other
  costs are not part of the position size calculation. The commission is
  included for the intended quantity; it does not change the target prices.
- The study does not send the configured commission to the broker and does not
  change Sierra Chart's own Trade List or trade statistics.

### Net profit/loss

For exits, `Net = P/L − commission`. A partial exit is charged only for the
closed quantity, so the commission of the full position is distributed across
the exits. Entry and add fills do not show a P/L block and therefore no
commission.

The manual value affects only the study's own calculations and messages.
Changing the inputs affects future position sizes and messages; already
reported trades are not recalculated.

## Attached order prices after the fill

Sierra Chart does not keep the absolute target and stop prices of an attached
order as they were submitted. It converts them into offsets relative to the
parent order price and, with the default setting

**Global Settings → General Trade Settings → General → Adjust Attached Orders
to Maintain Same Offset on Parent Fill = Yes**

re-applies those offsets to the **actual fill price**. If a limit order fills
at a better price than its limit, all targets and the stop move by the same
difference.

Example: the drawing defines Entry 26915.25, Stop 26893.50 and Target
27078.25. The limit order fills at 26912.50 (2.75 better). Sierra Chart then
places the targets at 26994.00 / 27075.50 — the offsets of 81.50 and 163.00
are unchanged, but they now start at the fill price — and moves the stop in
the same way (26891.25 in the screenshot).

**Set `Adjust Attached Orders to Maintain Same Offset on Parent Fill` to No**
if the attached orders should stay at the exact Reward/Risk prices. The study
does not modify the attached orders; this behaviour is controlled only by the
Sierra Chart setting.

Notes:

- The entry line on the chart and the `+3@...` position line show the
  **actual fill price**, not the limit price of the entry order. The prices in
  the Message Log are the prices of the Reward/Risk drawing.
- With a common stop, Sierra Chart splits the stop into one order per target
  OCO group (for example 2 + 1 contracts). On the chart all orders at the same
  price are drawn on one line; the label shows `TQ:<total quantity>` and the
  quantity of that individual order. The **Trade → Trade Orders** window lists
  each order separately. The sum always equals the position, so the position
  is fully covered. When the first target fills, its stop is canceled and the
  remaining stop keeps protecting the rest.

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

> After a DLL rebuild, Sierra Chart may not restore the custom chart shortcut
> menu entries. If they are missing, remove and re-add the study (or reload
> the chartbook). This is a Sierra Chart behavior, not a study error.

## Usage

1. Add the study to the chart.
2. Select **Tools → Reward Risk** and draw the Reward/Risk tool on the chart:
   - **Begin** = Stop Loss
   - **End** = Entry
   - **Third** = Target
   - For a **buy**: stop below entry, target above entry.
   - For a **sell**: stop above entry, target below entry.
3. Right-click the chart → select the desired entry and target count
   (e.g. **RR Auto Size: Buy Limit Bracket - 3 Targets**). The plain entry
   without a target count places the Reward/Risk target only.
4. The study reports the calculated quantity, the target prices and the
   quantities per target in the **Message Log**.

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
   initialized and is advanced by the signed quantity of every new fill. The
   ledger follows the chart's traded symbol: when the symbol changes while the
   study is running (contract rollover or a changed **Trade and Current Quote
   Symbol**), it is reset for the new symbol and starts again from the position
   the trade service reports.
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

With `Commission Source = Study Inputs`, the block uses the configured value
and marks it as `(configured)`:

```
EXIT | ... | P/L: +484.00 | Commission: 40.00 (configured) | Net: +444.00 | ...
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
  `Commission: 7.62 (est.)`. With **Commission Source = Study Inputs**, the
  configured **Commission per Contract (Round Turn)** is used instead and
  marked with `(configured)`; see [Commissions](#commissions).
- **Net** = P/L − commission. It is shown only when the P/L is known to be
  commission-free.

Notes:

- For the Trades list to know the commission, the chart setting
  **Chart → Chart Settings → Trading → Use Symbol Commission Setting in Trade
  List and Statistics Calculations** must be set to **Yes**. Without it the
  study falls back to the estimate described above. This setting is not needed
  when **Commission Source = Study Inputs**.
- If the trade cannot be found in the Trades list (for example during a
  **Bar Replay**, or when the fill belongs to a trade account that the chart's
  Trades list does not contain), the profit/loss of the last completed trade
  from `sc.GetTradePosition()` is used. If that value is not available either,
  the message shows `P/L: n/a` instead of a wrong number. The value from
  `sc.GetTradePosition()` may already include a Sierra Chart commission; in
  that case the commission is still shown, but no `Net` is added.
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
- **Multiple targets:** every target except the last one closes only part of
  the position and is therefore reported as a `PARTIAL EXIT`. Enable
  **Notify on Partial Fill** to receive alerts, Telegram messages and e-mails
  for these intermediate targets. The last target closes the remaining
  position and is reported as an `EXIT`.
- **Position ledger instead of position data:** the entry/exit classification
  uses the study's own position ledger, which is advanced by the fills
  themselves (see above). This is deliberate: `sc.GetTradePosition()` is updated
  asynchronously by the trade service and was observed to be wrong at the moment
  the exit fills were reported, which turned an exit into a new short entry.
  The ledger is initialized from `sc.GetTradePosition()` when the study starts,
  follows the traded symbol if it changes while the study is running, and is
  corrected by the Trades list safety net described above. A contract rollover
  or a changed **Trade and Current Quote Symbol** therefore does not leave the
  ledger on the old symbol.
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
  is sent (e.g. if the maximum loss is too small, the stop distance is too large
  or the round turn commission per contract uses up the risk budget).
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
- **Up to four targets (new in this version).** One input was appended at the
  end of the input list (**Additional Targets**). It is empty by default, so a
  chartbook that is opened with the new DLL keeps the previous single-target
  behaviour until the input is filled. The existing inputs keep their position
  and value.
- **New context menu entries.** For each order type the study now adds the
  `- 2 Targets`, `- 3 Targets` and `- 4 Targets` variants. Because ACSIL does
  not support submenus, they are flat entries. The variants are shown only
  when the **Additional Targets** input provides enough percentages.
- **Multiple targets use `StopAllPrice` and OCO group quantities.** The study
  now uses `OCOGroup1Quantity` … `OCOGroup4Quantity` and `StopAllPrice`, which
  requires a current Sierra Chart version (the installed version already
  provides these fields).
- **Commissions are part of the position size.** The **Maximum Loss** now
  covers the price risk plus the selected round turn commission per contract.
  With **Commission Source = Sierra Chart**, the symbol's **Round Turn
  Commission** is used for sizing. A configured commission therefore reduces
  the calculated quantity compared with earlier versions.
- **Two commission inputs were appended** after **Additional Targets**:
  **Commission Source** and **Commission per Contract (Round Turn)**.
  Existing inputs keep their position and value. The default source is
  **Sierra Chart**.
- **No Net when the gross P/L cannot be separated from commissions.** If the
  study has to use `sc.GetTradePosition().LastTradeProfitLoss`, that value may
  already include a Sierra Chart commission. The message then shows the
  commission but omits `Net` instead of deducting it twice.

## Compatibility

The multi-target order uses `Target1Price` … `Target4Price`,
`OCOGroup1Quantity` … `OCOGroup4Quantity`, `StopAllPrice` and
`AttachedOrderStopAllType`. These fields require a current Sierra Chart version;
the installed header already provides them. On an older version the build fails
in the multi-target part of `SubmitBracketOrder()`; either update Sierra Chart
or keep the previous single-target version of the study.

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
`s_SCPositionData::LastTradeProfitLoss`; the commission still follows the
selected **Commission Source** (for Sierra Chart, `sc.RoundTurnCommission`).

### Upgrading from the previous version

The order fill handling was reworked: the study no longer stores internal order
IDs (and therefore no longer needs the "most recently placed bracket" state).
The inputs 11 and 12 were renamed – formerly **Notify on
Stop Fill** and **Notify on Target Fill**, now **Notify on Exit Fill** and
**Notify on Partial Fill**. Sierra Chart keeps the old Yes/No values for these
input positions, so check the notification inputs once after replacing the
DLL.

The profit/loss block and the chart image are new. Two inputs were
**appended** at the end of the input list (**Save Chart Image on Exit**,
**Chart Image Include Overlays**), so all existing inputs keep their position
and value. After replacing the DLL, set **Save Chart Image on Exit** if the
image should be written. The profit/loss block is always active for exits and
needs no input.

The multi-target feature appends one more input at the end of the list
(**Additional Targets**). It is empty by default, so the previous single-target
behaviour is unchanged until it is filled.

The commission feature appends two inputs at the end of the list
(**Commission Source** and **Commission per Contract (Round Turn)**). The source
defaults to **Sierra Chart**, so the previous commission source is kept. After
replacing the DLL, check the **Commission Source** and the **Commission per
Contract (Round Turn)** inputs if a study-specific commission is wanted. Note
that the position size now includes the commission: with the Sierra Chart
source, make sure the symbol's **Round Turn Commission** is correct, otherwise
the calculated quantity may not match the intended risk budget.

For correct Sierra Chart commissions make sure that
**Chart → Chart Settings → Trading → Use Symbol Commission Setting in Trade
List and Statistics Calculations** is set to **Yes** and that the **Round Turn
Commission** is configured in the symbol settings. Alternatively, set
**Commission Source = Study Inputs** and enter the all-in round turn amount in
**Commission per Contract (Round Turn)**.

## Lizenz

Dieses Projekt steht unter der **MIT-Lizenz**. Weitere Informationen findest du
in der Datei [LICENSE](LICENSE).

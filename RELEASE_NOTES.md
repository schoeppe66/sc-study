# v0.8.0 — Reward/Risk Bracket Orders

A Sierra Chart study that turns the **Reward/Risk** drawing into a risk-weighted
**bracket order** (entry + stop loss + target) in one click, and reports every
execution to the Message Log, an alert, Telegram and e-mail — including the
realized profit/loss, the commissions and the net result on exits.

## What the study does

* **One-click bracket from the Reward/Risk tool.** Stop loss, entry and target
  are read from the drawing. As long as such a drawing is on the chart, four
  entries are added to the chart context menu: *Buy Limit*, *Buy Stop Limit*,
  *Sell Limit* and *Sell Stop Limit*.
* **Risk-based position size.** `Maximum loss / |Entry − Stop|`, calculated with
  the tick size and the currency value per tick of the symbol that is actually
  traded — so it also sizes correctly with cross-trading (e.g. chart ES, trade
  MES) — and capped by *Maximum Position Size*.
* **Bracket order.** The entry is sent with an attached stop loss and target,
  Day or GTC, live or in simulation.
* **Fill notifications.** One message per trade event: partial executions of one
  order are summarized (total quantity, average price, position before and
  after). Exits carry `P/L`, `Commission` and `Net`. Delivered to the Message
  Log, optionally as an alert sound, a Telegram message and an e-mail.
* **Chart image on exit** (optional): a PNG of the chart window is saved on
  every exit.
* **Everything else is reported too** — including manual trades and fills of
  other symbols in the same trade account.

## What's new in this version

* **Partial executions are summarized.** An entry filled in three parts now
  produces one message instead of three:

  ```
  ENTRY | BUY 10 M2K-202612-CME-USD @ 2771.02000 (avg. of 3 fills) | Position 0 -> 10 | Order #2765
  EXIT  | SELL 10 M2K-202612-CME-USD @ 2780.70000 (avg. of 6 fills) | Position 10 -> 0 | P/L: +484.00 | Commission: 12.40 (est.) | Net: +471.60 | Order #2766
  ```

* **Exit detection fixed.** The entry/exit classification no longer depends on
  `sc.GetTradePosition()`. That position is maintained by the trade service
  asynchronously and could still be stale when the exit fills were reported,
  which turned the exit of a long bracket into a reported *new short entry*
  (`ENTRY | SELL 10 ... | Position 0 -> -10`). The study now keeps its own
  position ledger, advanced by the fills themselves, and additionally verifies
  the exit order against the Trades list.
* **Fills of another symbol** in the same trade account are reported as
  `FILL | Position n/a` instead of being classified against the position of the
  traded symbol.
* **MIT license.**

## Requirements

* **Sierra Chart 64-bit, version 2658 or newer.** The study uses
  `sc.GetSelectedUserDrawnDrawingFromChart()`, which Sierra Chart introduced in
  v2658. A 32-bit Sierra Chart installation cannot load the DLL.
* Developed and tested with the current Sierra Chart 64-bit release (macOS via
  CrossOver/Wine, DLL produced by Sierra Chart's *Remote Build*).
* For live trading: *Trade → Auto Trading Enabled – Global* and
  *Auto Trading Enabled – Chart* must be enabled,
  *Trade → Trade Simulation Mode On* must be consistent with the study input
  *Send Orders To Trade Service*, and a trade account must be selected on the
  chart.
* For correct commissions: *Chart → Chart Settings → Trading → Use Symbol
  Commission Setting in Trade List and Statistics Calculations* = *Yes*, and a
  *Round Turn Commission* configured in the symbol settings.

## Installation

1. Download **`RewardRiskBracketOrders_64.dll`** from the assets of this release.
2. Copy the DLL into the **Data folder** of your Sierra Chart installation, next
   to the other `*_64.dll` custom studies — normally `C:\SierraChart\Data\`.
   That folder is the one configured under
   *Global Settings → Paths → Data Files Folder*. **Do not** put it into
   `ACS_Source`; that folder is only used for the source code when you build the
   study yourself.
3. Restart Sierra Chart.
4. Open the chart → *Analysis → Studies → Add Custom Study →* select the DLL
   `RewardRiskBracketOrders_64` → study *Reward/Risk Bracket Orders* → *Add*.
5. Draw the Reward/Risk tool (*Begin* = stop loss, *End* = entry, *Third* =
   target), right-click the chart and choose one of the four bracket entries.

## Notes

* The asset is built for **64-bit x86** Sierra Chart. If you build the study
  from source on macOS/Apple Silicon and Sierra Chart produces an
  `_arm64.dll`, use that file instead.
* **Building from source:** copy `RewardRiskBracketOrders.cpp` into the
  `ACS_Source` folder, then *Analysis → Build Custom Studies DLL → File →
  Select Files → Build → Remote Build*. Sierra Chart writes the DLL into the
  Data folder automatically.
* Simulation, live trading and Bar Replay are supported. All existing inputs
  keep their position, so an update does not require re-entering settings.

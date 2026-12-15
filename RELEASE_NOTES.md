# v0.9.0 — Reward/Risk Bracket Orders

A Sierra Chart study that turns the **Reward/Risk** drawing into a risk-weighted
**bracket order** (entry + stop loss + up to four targets) in one click, and
reports every execution to the Message Log, an alert, Telegram and e-mail —
including the realized profit/loss, the commissions and the net result on exits.

## What the study does

* **One-click bracket from the Reward/Risk tool.** Stop loss, entry and target
  are read from the drawing. As long as such a drawing is on the chart, the
  chart context menu contains the bracket entries *Buy Limit*, *Buy Stop Limit*,
  *Sell Limit* and *Sell Stop Limit*. If **Additional Targets** is configured,
  the variants for the supported target counts are shown as well.
* **Up to four targets.** The Reward/Risk target is always included as 100 %.
  Up to three additional targets are defined as comma-separated percentages of
  the Reward/Risk target distance (for example `50,75` or `80,120,150`).
* **Risk-based position size.** `Maximum loss / |Entry − Stop|`, calculated with
  the tick size and the currency value per tick of the symbol that is actually
  traded — so it also sizes correctly with cross-trading (e.g. chart ES, trade
  MES) — and capped by *Maximum Position Size*.
* **Bracket order.** The entry is sent with a common stop loss and one to four
  targets, Day or GTC, live or in simulation.
* **Fill notifications.** One message per trade event: partial executions of one
  order are summarized (total quantity, average price, position before and
  after). Exits carry `P/L`, `Commission` and `Net`. Delivered to the Message
  Log, optionally as an alert sound, a Telegram message and an e-mail.
* **Chart image on exit** (optional): a PNG of the chart window is saved on
  every exit.
* **Everything else is reported too** — including manual trades and fills of
  other symbols in the same trade account.

## What's new in v0.9.0

* **Multiple targets (up to 4).**
  * The Reward/Risk tool always supplies the **100 % target**. The new input
    **Additional Targets (% of RR Target, comma sep., max 3)** defines up to
    three further targets as percentages of the Reward/Risk target distance.
    A value below 100 % places the target between entry and the Reward/Risk
    target; a value above 100 % places it beyond it. Use a dot for decimal
    values (for example `62.5,125`); the comma separates the values. `100` is
    rejected because the Reward/Risk target is already included.
  * The percentages are sorted by distance from the entry. Additional prices are
    rounded to the tick size of the traded symbol. Levels that are not at least
    one tick apart, or that end up on the wrong side of the entry, are rejected
    with an explanation in the Message Log and no order is sent. An invalid
    **Additional Targets** input hides the target-count variants and logs the
    reason.
  * New context-menu variants **`... - 2 Targets`**, **`... - 3 Targets`** and
    **`... - 4 Targets`** are added for each order type and shown only when the
    input provides enough values. As ACSIL does not support submenus, these are
    flat entries. A variant uses the nearest required percentages; with
    `80,120,150` the 2-target variant uses 80 % and 100 %, the 3-target variant
    additionally 120 %, and the 4-target variant all four levels.
  * The position size is distributed **as evenly as possible** across the
    selected targets, with the remainder going to the nearest targets. Examples:
    5 contracts on 2 targets produce **3-2**, 8 contracts on 3 targets produce
    **3-3-2**. If fewer contracts than targets are available, only the nearest
    targets are used and a warning is written to the Message Log; with one
    contract only the nearest target is used.
  * All targets share **one common stop** (`StopAllPrice`), and Sierra Chart
    splits it into one stop order per target OCO group. Every target except the
    last one closes only part of the position and is reported as a
    **`PARTIAL EXIT`**. Enable **Notify on Partial Fill** to receive alerts,
    Telegram messages and e-mails for those intermediate targets.
* **Position ledger follows the traded symbol.** If the chart's traded symbol
  changes while the study is running — for example on a contract rollover from
  `M2K-202612-CME-USD` to `M2K-202703-CME-USD`, or after changing **Trade and
  Current Quote Symbol** — the internal position ledger is reset for the new
  symbol and seeded from the trade service. Fills of the new contract are then
  reported as `ENTRY`, `EXIT` or `PARTIAL EXIT` instead of `FILL | Position n/a`.
  Symbol matching is case-insensitive.

## Upgrading from v0.8.0

* The new **Additional Targets** input is appended at the end of the input list.
  All existing inputs keep their position and value. The new input is empty by
  default, so the previous single-target behavior is unchanged until it is
  filled.
* After replacing the DLL, Sierra Chart may not restore the custom chart
  shortcut menu entries. If the entries are missing, remove and re-add the
  study or reload the chartbook.

## Requirements

* **Sierra Chart 64-bit, version 2658 or newer.** The study uses
  `sc.GetSelectedUserDrawnDrawingFromChart()`, which Sierra Chart introduced in
  v2658. A 32-bit Sierra Chart installation cannot load the DLL.
* The multi-target order uses `StopAllPrice`, `Target1Price` … `Target4Price`,
  `OCOGroup1Quantity` … `OCOGroup4Quantity` and `AttachedOrderStopAllType`.
  These fields require a current Sierra Chart version. On an older version the
  multi-target part of the study does not build; update Sierra Chart or keep the
  previous single-target release.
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
5. Optional: set **Additional Targets** to percentages such as `50,75` or
   `80,120,150` to enable the 2-, 3- and 4-target entries.
6. Draw the Reward/Risk tool (*Begin* = stop loss, *End* = entry, *Third* =
   target), right-click the chart and choose the bracket entry and target count.

## Notes

* The asset is built for **64-bit x86** Sierra Chart. If you build the study
  from source on macOS/Apple Silicon and Sierra Chart produces an
  `_arm64.dll`, use that file instead.
* **Building from source:** copy `RewardRiskBracketOrders.cpp` into the
  `ACS_Source` folder, then *Analysis → Build Custom Studies DLL → File →
  Select Files → Build → Remote Build*. Sierra Chart writes the DLL into the
  Data folder automatically.
* **Attached order prices after the fill:** the study itself does not move the
  attached orders. Sierra Chart's global setting
  **Adjust Attached Orders to Maintain Same Offset on Parent Fill** decides
  whether the stop and targets keep their absolute Reward/Risk prices or follow
  the actual entry fill. Set it to **No** if the attached orders should stay at
  the exact Reward/Risk prices. See the README for an example.
* With a common stop, Sierra Chart splits the stop into one order per target OCO
  group. On the chart the combined quantity appears as `TQ:<total quantity>`; the
  **Trade → Trade Orders** window lists the individual orders. The position is
  fully covered.
* Simulation, live trading and Bar Replay are supported. All existing inputs
  keep their position, so an update does not require re-entering settings.
* MIT license.

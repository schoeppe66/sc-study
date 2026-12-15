// ============================================================================
// Reward/Risk Bracket Orders
// 
// RewardRiskBracketOrders.cpp
// Copyright (c) 2026 Ralf Schoeppe
// Licensed under the MIT License (see LICENSE file for details)
// ============================================================================
//
// Sierra Chart ACSIL study.
//
// Purpose:
//   Reads the Reward/Risk tool (chart drawing) from Sierra Chart and
//   derives from it:
//     - Stop Loss  = s_UseTool::BeginValue (Begin Anchor)
//     - Entry      = s_UseTool::EndValue   (End Anchor)
//     - Target     = s_UseTool::ThirdValue (Third Anchor)
//
//   As soon as an enabled Reward/Risk tool is present on the chart,
//   the chart context menu (right-click) contains:
//     - RR Auto Size: Buy Limit Bracket
//     - RR Auto Size: Buy Stop Limit Bracket
//     - RR Auto Size: Sell Limit Bracket
//     - RR Auto Size: Sell Stop Limit Bracket
//   plus, depending on the "Additional Targets" input, variants for
//   2, 3 and 4 targets (e.g. "RR Auto Size: Buy Limit Bracket - 3 Targets").
//
//   When an entry is clicked, the position size is calculated from the
//   maximum loss and the total risk per contract:
//        Risk per contract = |Entry - Stop Loss| converted to account currency
//                            + round turn commission per contract
//        Position size     = Maximum loss / Risk per contract
//   and the trade is sent as a bracket order. Up to four targets are
//   supported. The Reward/Risk tool itself provides the 100 % target;
//   additional targets are entered as comma separated percentages of the
//   Reward/Risk target distance (e.g. "50,75" or "80,120,150").
//   The position size is distributed as evenly as possible across the
//   selected targets; a remainder goes to the nearest targets.
//
//   Additionally:
//     - The "Maximum Position Size" input caps the position size.
//     - Commissions can be taken from Sierra Chart or configured directly
//       in the study as a round turn amount per contract. The configured
//       commission is included in the position size (maximum loss) and in
//       the net profit/loss reported for exits.
//     - Order fills are reported (Message Log, alert sound/Alerts Manager,
//       Telegram, e-mail). For exits the realized profit/loss, the
//       commissions and the net result are part of the message.
//     - On an exit fill the chart image can be saved to a file
//       (sc.SaveChartImageToFileExtended()). The capture is deferred by a few
//       seconds so the exit is already drawn. The full path and file name of
//       the image is passed to the function (an empty string makes Sierra
//       Chart generate the name and write the image delayed, which produced
//       black images). A black image is retried once and reported in the
//       Message Log.
//     - Cross-trading is supported: if a "Trade and Current Quote Symbol"
//       is set under Chart >> Chart Settings (e.g. Chart = ES, Trade = MES),
//       the tick size and currency value per tick of the traded symbol are
//       used and the order automatically goes to that symbol.
//     - Sierra Chart's chart shortcut menu API only supports flat entries;
//       there is no submenu API. The target-count variants are therefore
//       separate entries named "... - 2 Targets", "... - 3 Targets" and
//       "... - 4 Targets". The variants are shown only when the
//       "Additional Targets" input provides enough values.
//     - With multiple targets, every target except the last one is a
//       PARTIAL EXIT. Enable "Notify on Partial Fill" to receive the
//       notifications for those intermediate targets.
//     - Sierra Chart's global setting "Adjust Attached Orders to Maintain
//       Same Offset on Parent Fill" decides whether attached orders keep
//       their absolute prices or keep their offsets relative to the actual
//       fill price. The study itself does not modify the attached orders.
//     - With a common stop, Sierra Chart splits the stop into one order per
//       OCO group (e.g. 2 + 1 contracts). The chart shows the total quantity
//       of all orders at that price as "TQ"; the position is fully covered.
//
// Order fill handling:
//   ACSIL does not provide an event callback for executed trades. The study
//   therefore polls sc.GetOrderFillArraySize() on every update and compares
//   the result with the number of fills it has already processed (persistent
//   int). Every new entry is read with sc.GetOrderFillEntry() into an
//   s_SCOrderFillData structure, which already provides symbol, side,
//   quantity, fill price and the internal order ID. That is why the study does
//   not need to remember any order IDs.
//
//   All executions of the same order are combined into ONE trade event (total
//   quantity, average fill price, position before the first and after the last
//   execution), so a bracket that is filled in several parts produces one
//   notification instead of one per partial execution.
//
//   The position before/after a fill is NOT taken from sc.GetTradePosition():
//   that position is maintained by the trade service asynchronously and can
//   still be stale when the fill is reported. A stale position turned the exit
//   of a long bracket into a new short entry (reported as "ENTRY" with
//   "Position 0 -> -1"). The study therefore keeps its own position ledger: it
//   starts with the position that the trade service reports when the monitor is
//   initialized and is advanced by the signed quantity of every new fill (see
//   ResetPositionLedger()). If the traded symbol changes while the study is
//   running (contract rollover, changed "Trade and Current Quote Symbol"), the
//   ledger follows the new symbol and starts again from the position that the
//   trade service reports (see UpdateLedgerSymbol()).
//
//   As a safety net the Trades list is consulted as well: when an order is the
//   exit order of a closed trade, the fill is reported as an exit even if the
//   reconstructed position says otherwise.
//
//   sc.MaintainTradeStatisticsAndTradesData = 1 (see sc.SetDefaults) is
//   required so that Sierra Chart maintains the order fill list and the
//   Trades list (used for the profit/loss of an exit) for the study.
//
//   Profit/loss and commissions on exits:
//     The closed trade is searched in the chart's Trades list
//     (sc.GetTradeListSize() / sc.GetTradeListEntry()) by exit order ID and,
//     as a fallback, by close date-time. The gross profit/loss is calculated
//     from the entry/exit prices of that trade with the tick size and the
//     currency value per tick of the filled symbol. The commission is taken
//     from the Trades list when Sierra Chart provides it, otherwise the round
//     turn commission of the symbol (sc.RoundTurnCommission) is used as an
//     estimate and marked "(est.)" in the message.
//
//     With "Commission Source" = "Study Inputs", the configured "Commission
//     per Contract (Round Turn)" replaces both Sierra Chart sources. It is
//     also included in the position size calculation and is marked
//     "(configured)" in the message.
//
//     Note: The chart setting "Use Symbol Commission Setting in Trade List
//     and Statistics Calculations" (Chart >> Chart Settings >> Trading)
//     controls whether the Trades list knows the commission at all. Without
//     it, only the estimate from sc.RoundTurnCommission is available.
//
//   Notes:
//     - sc.IsFullRecalculation prevents alarms for the historical fills of
//       the session when the chart is opened or study settings are changed.
//     - Partial fills are reported as well. The "Notify on ..." inputs select
//       which fills trigger a notification.
//     - Alert 1 (or the alert number configured in the inputs) must be
//       assigned to an audio file under Global Settings >> General Settings
//       >> Alerts, otherwise no sound is audible.
//
// Important:
//   - For order execution, the following must be enabled:
//        Trade >> Auto Trading Enabled - Global
//        Trade >> Auto Trading Enabled - Chart
//   - Without "Send Orders To Trade Service", orders run in the
//     Sierra Chart simulation.
//
// Build:  Copy the file into the "ACS_Source" folder of the Sierra Chart
//         installation, then in Sierra Chart: Analysis >> Build Custom Studies
//         DLL >> File >> Select Files >> Build >> Remote Build.
// ============================================================================

// fopen() is used to verify the size of the saved chart image. The MSVC
// deprecation warning for the C runtime function is not relevant here.
#define _CRT_SECURE_NO_WARNINGS

#include "sierrachart.h"
#include <io.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <vector>

SCDLLName("RewardRisk Bracket Orders")

// ----------------------------------------------------------------------------
// Persistent storage keys (per chart and per study instance).
//
// Ints:
//   1..4   = 1-target context menu item IDs (Buy Limit, Buy Stop Limit,
//            Sell Limit, Sell Stop Limit)
//   5      = Reward/Risk tool was present on the chart (menu visibility state)
//   6      = fill monitor initialized
//   7      = number of order fills already processed
//   9      = state of the chart window at the capture time (1 = active,
//            2 = window exists)
//   20..31 = 2/3/4-target menu item IDs
//   32     = last parsed additional-target count (-1 = invalid input)
//   33     = parse error already written to the log
//   34     = adding the menu items failed
//
// Doubles:
//   1 = date-time of the newest processed order fill
//   2 = date-time of the pending chart image capture (0 = none)
//   3 = date-time of the pending chart image verification (0 = none)
//   4 = system time (Unix seconds) of the chart image request
//   5 = position tracked by the study's own position ledger
//
// SCStrings:
//   1 = path of the chart image that is waiting for the verification
//   2 = symbol the position ledger tracks
// ----------------------------------------------------------------------------
enum PersistentIntKey
{
    PERSISTENT_MENU_BUY_LIMIT       = 1,
    PERSISTENT_MENU_BUY_STOP_LIMIT  = 2,
    PERSISTENT_MENU_SELL_LIMIT      = 3,
    PERSISTENT_MENU_SELL_STOP_LIMIT = 4,
    PERSISTENT_REWARD_RISK_PRESENT  = 5,
    PERSISTENT_FILL_MONITOR_READY   = 6,
    PERSISTENT_LAST_FILL_COUNT      = 7,
    PERSISTENT_IMAGE_WINDOW_STATE   = 9,
    PERSISTENT_MENU_VARIANT_BASE    = 20,   // keys 20..31: 4 actions x 3 target counts
    PERSISTENT_MENU_TARGET_STATE    = 32,   // last parsed target count (-1 = invalid)
    PERSISTENT_MENU_TARGET_ERROR    = 33,   // 1 = parse error already logged
    PERSISTENT_MENU_ADD_FAILED      = 34    // 1 = adding menu items failed
};

const int MAX_ADDITIONAL_TARGETS = 3;
const int MAX_TARGETS            = 1 + MAX_ADDITIONAL_TARGETS;   // 4

const int PERSISTENT_LAST_FILL_DATETIME       = 1;   // sc.GetPersistentDouble()
const int PERSISTENT_IMAGE_CAPTURE_DATETIME   = 2;   // sc.GetPersistentDouble()
const int PERSISTENT_IMAGE_VERIFY_DATETIME    = 3;   // sc.GetPersistentDouble()
const int PERSISTENT_IMAGE_REQUEST_EPOCH      = 4;   // sc.GetPersistentDouble()
const int PERSISTENT_TRACKED_POSITION         = 5;   // sc.GetPersistentDouble()
const int PERSISTENT_IMAGE_PATH               = 1;   // sc.GetPersistentSCString()
const int PERSISTENT_LEDGER_SYMBOL            = 2;   // sc.GetPersistentSCString()


// Action of a context menu entry.
enum BracketAction
{
    BRACKET_ACTION_NONE            = 0,
    BRACKET_ACTION_BUY_LIMIT       = 1,
    BRACKET_ACTION_BUY_STOP_LIMIT  = 2,
    BRACKET_ACTION_SELL_LIMIT      = 3,
    BRACKET_ACTION_SELL_STOP_LIMIT = 4
};

// Source of the commission used for position sizing and profit/loss.
enum ECommissionSource
{
    COMMISSION_SOURCE_SIERRA_CHART = 0,
    COMMISSION_SOURCE_STUDY_INPUTS = 1
};

// ----------------------------------------------------------------------------
// Study inputs that control commissions.
// ----------------------------------------------------------------------------
struct s_CommissionSettings
{
    int    Source;
    double RoundTurnPerContract;

    s_CommissionSettings()
        : Source(COMMISSION_SOURCE_SIERRA_CHART)
        , RoundTurnPerContract(0.0)
    {
    }
};

// ----------------------------------------------------------------------------
// Study inputs that control the bracket order itself.
// ----------------------------------------------------------------------------
struct s_BracketOrderSettings
{
    float       MaxLoss;
    const char* TradeAccount;
    int         TimeInForceIndex;
    int         RoundDown;
    int         StopLimitOffsetTicks;
    int         MaxQuantity;
    const char* AdditionalTargetsText;   // comma separated percentages, empty = none

    s_BracketOrderSettings()
        : MaxLoss(0.0f)
        , TradeAccount(NULL)
        , TimeInForceIndex(0)
        , RoundDown(1)
        , StopLimitOffsetTicks(0)
        , MaxQuantity(0)
        , AdditionalTargetsText(NULL)
    {
    }
};

// ----------------------------------------------------------------------------
// Study inputs that control the order fill notifications.
// ----------------------------------------------------------------------------
struct s_FillNotificationSettings
{
    int         NotifyEntry;
    int         NotifyExit;
    int         NotifyPartial;
    int         AlertNumber;        // 0 = no alert sound
    int         SendTelegram;
    int         SendEmail;
    int         SaveChartImage;     // 1 = save a chart image on exit fills
    int         IncludeOverlays;    // 1 = include windows above the chart
    const char* ChartImageFolder;   // empty = derive from the data folder
    const char* TelegramBotToken;
    const char* TelegramChatID;
    const char* EmailAddress;

    s_FillNotificationSettings()
        : NotifyEntry(1)
        , NotifyExit(1)
        , NotifyPartial(0)
        , AlertNumber(1)
        , SendTelegram(0)
        , SendEmail(0)
        , SaveChartImage(0)
        , IncludeOverlays(0)
        , ChartImageFolder(NULL)
        , TelegramBotToken(NULL)
        , TelegramChatID(NULL)
        , EmailAddress(NULL)
    {
    }
};

// ----------------------------------------------------------------------------
// Adds a message to the Sierra Chart Message Log.
// ShowLog = 1 opens the Message Log window, 0 only writes the entry.
// AddMessageToLog() expects a non-const SCString reference, therefore the
// message is copied into a local instance.
// ----------------------------------------------------------------------------
static void AddLogMessage(SCStudyInterfaceRef sc, const SCString& Message, int ShowLog)
{
    SCString Text;
    Text = Message;
    sc.AddMessageToLog(Text, ShowLog);
}

// ----------------------------------------------------------------------------
// Escapes text for embedding in a JSON string
// (backslash, double quote, newline, carriage return, tab).
// ----------------------------------------------------------------------------
static SCString JsonEscape(const SCString& Text)
{
    SCString Out;
    const char* P = Text.GetChars();

    if (P != NULL)
    {
        while (*P != '\0')
        {
            switch (*P)
            {
                case '\\': Out += "\\\\"; break;
                case '"':  Out += "\\\""; break;
                case '\n': Out += "\\n";  break;
                case '\r': Out += "\\r";  break;
                case '\t': Out += "\\t";  break;
                default:
                {
                    char Character[2];
                    Character[0] = *P;
                    Character[1] = '\0';
                    Out += Character;
                    break;
                }
            }

            ++P;
        }
    }

    return Out;
}

// ----------------------------------------------------------------------------
// Returns the side of a fill as text.
// ----------------------------------------------------------------------------
static const char* BuySellText(BuySellEnum BuySell)
{
    switch (BuySell)
    {
        case BSE_BUY:  return "BUY";
        case BSE_SELL: return "SELL";
        default:       return "N/A";
    }
}

// ----------------------------------------------------------------------------
// Formats a quantity without trailing zeros. The ACSIL quantity types are
// "int" on 32-bit builds and "double" on 64-bit builds (see
// t_OrderQuantity32_64), so the value is always handled as a double.
// ----------------------------------------------------------------------------
static SCString QuantityToText(double Quantity)
{
    SCString Text;

    if (Quantity == floor(Quantity))
        Text.Format("%d", (int)Quantity);
    else
        Text.Format("%.4f", Quantity);

    return Text;
}

// ----------------------------------------------------------------------------
// Sends a message via the Telegram Bot API (sendMessage).
//   BotToken: token from @BotFather (e.g. "123456:ABC...")
//   ChatID:   target chat (numeric ID or @channelname)
// ----------------------------------------------------------------------------
static void SendTelegramMessage(SCStudyInterfaceRef sc,
                                const char* BotToken,
                                const char* ChatID,
                                const SCString& Text)
{
    // The Telegram API rejects messages longer than 4096 characters.
    SCString MessageText;
    MessageText = Text;
    if (MessageText.GetLength() > 3500)
        MessageText = MessageText.Left(3500) + "\n...";

    SCString URL;
    URL.Format("https://api.telegram.org/bot%s/sendMessage", BotToken);

    SCString Body;
    Body.Format("{\"chat_id\":\"%s\",\"text\":\"%s\"}",
                ChatID, JsonEscape(MessageText).GetChars());

    n_ACSIL::s_HTTPHeader Header;
    Header.Name  = "Content-Type";
    Header.Value = "application/json";

    int Result = sc.MakeHTTPPOSTRequest(URL, Body, &Header, 1);

    SCString LogText;
    LogText.Format("Reward/Risk Bracket Orders: Telegram sendMessage Result=%d", Result);
    AddLogMessage(sc, LogText, 0);
}

// ----------------------------------------------------------------------------
// Sends an e-mail with sc.SendEmailMessage(). Requires the e-mail settings in
// Sierra Chart (Global Settings >> General Settings >> E-mail).
// ----------------------------------------------------------------------------
static void SendEmailNotification(SCStudyInterfaceRef sc,
                                  const char* EmailAddress,
                                  const SCString& Text)
{
    SCString Recipient;
    Recipient = EmailAddress;

    SCString Subject;
    Subject = "[RR Bracket] Order fill";

    SCString Body;
    Body = Text;

    sc.SendEmailMessage(Recipient, Subject, Body);
}

// ----------------------------------------------------------------------------
// Returns the Reward/Risk tool of the chart.
// Prefers the currently selected drawing; if none is selected, the most
// recently drawn/modified Reward/Risk tool is used.
// Returns: true if a Reward/Risk tool was found.
//
// Note: sc.GetSelectedUserDrawnDrawingFromChart() is a newer ACSIL function.
// If your Sierra Chart version is older and the build fails here, the first
// block (selected drawing) can simply be commented out; the fallback below is
// sufficient.
// ----------------------------------------------------------------------------
static bool GetRewardRiskTool(SCStudyInterfaceRef sc, s_UseTool& Tool)
{
    // 1) The currently selected drawing, if it is a Reward/Risk tool.
    s_UseTool Selected;
    Selected.DrawingType = DRAWING_UNKNOWN;

    if (sc.GetSelectedUserDrawnDrawingFromChart(sc.ChartNumber, Selected) != 0
        && Selected.DrawingType == DRAWING_REWARD_RISK)
    {
        Tool = Selected;
        return true;
    }

    // 2) Fallback: the most recently added/modified Reward/Risk tool.
    //    DrawingIndex -1 = most recently added/modified.
    return (sc.GetUserDrawnChartDrawing(sc.ChartNumber, DRAWING_REWARD_RISK, Tool, -1) != 0);
}

// ----------------------------------------------------------------------------
// Determines the actually traded symbol (cross-trading) as well as its
// tick size and currency value per tick.
//
// Cross-trading: Under Chart >> Chart Settings, a symbol other than the chart
// symbol can be set in "Trade and Current Quote Symbol" (e.g. Chart = ES,
// Trade = MES). Sierra Chart automatically uses this symbol for all trading
// functions. For the position size calculation, the tick size and currency
// value per tick of the TRADED symbol must therefore be used (MES instead of
// ES).
// ----------------------------------------------------------------------------
static void GetTradeSymbolSettings(SCStudyInterfaceRef sc, SCString& TradeSymbol,
                                   double& TickSizeOut, double& CurrencyValuePerTickOut)
{
    // The actually traded symbol: the "Trade and Current Quote Symbol"
    // (cross-trading), if set, otherwise the chart symbol.
    TradeSymbol = sc.GetRealTimeSymbol();

    TickSizeOut = sc.GetSymbolDataValue(SYMBOL_DATA_TICK_SIZE, TradeSymbol);
    CurrencyValuePerTickOut = sc.GetSymbolDataValue(SYMBOL_DATA_CURRENCY_VALUE_PER_TICK, TradeSymbol);

    // Fall back to the chart symbol values if no values could be determined
    // for the trade symbol.
    if (TickSizeOut <= 0.0)
        TickSizeOut = sc.TickSize;
    if (CurrencyValuePerTickOut <= 0.0)
        CurrencyValuePerTickOut = sc.CurrencyValuePerTick;
}

// ----------------------------------------------------------------------------
// Returns the round turn commission per contract from the selected source.
//
//   Sierra Chart: the symbol's round turn commission (sc.RoundTurnCommission).
//                 This is the value available BEFORE a trade is executed. The
//                 actual commission from the Trades list is used later for the
//                 reported profit/loss when Sierra Chart provides it.
//   Study Inputs: the configured "Commission per Contract (Round Turn)" value.
//
// The same helper is used for position sizing and for the profit/loss
// fallback, so both use the same source. A negative value is treated as 0.
// ----------------------------------------------------------------------------
static double GetRoundTurnCommissionPerContract(SCStudyInterfaceRef sc,
                                                const s_CommissionSettings& Settings)
{
    double RoundTurn = 0.0;

    if (Settings.Source == COMMISSION_SOURCE_STUDY_INPUTS)
        RoundTurn = Settings.RoundTurnPerContract;
    else
        RoundTurn = (double)sc.RoundTurnCommission;

    return (RoundTurn > 0.0) ? RoundTurn : 0.0;
}

// ----------------------------------------------------------------------------
// Classification of a trade event.
//
// The position before and after the event comes from the study's position
// ledger (see ResetPositionLedger()), which is advanced by the signed fill
// quantities:
//
//   PositionBefore(event) = tracked position before the first execution
//   PositionAfter(event)  = tracked position after the last execution
//
// This is enough to tell an entry (position opened or increased) from an exit
// (position reduced or closed) without storing any order IDs.
//
// Note: s_SCOrderFillData::TradePositionQuantity is NOT used for this. It holds
// the position change of the fill (its signed quantity) and not the account
// position: a BUY of 3 closing a short position reports +3, a SELL of 3
// opening the same short position reports -3, so a reconstruction from that
// field would always report a flat position before the fill.
// ----------------------------------------------------------------------------
struct s_FillDescription
{
    double      PositionBefore;
    double      PositionAfter;
    bool        PositionKnown;
    bool        IsEntry;
    bool        IsExit;
    bool        IsPartial;
    const char* Kind;

    s_FillDescription()
        : PositionBefore(0.0)
        , PositionAfter(0.0)
        , PositionKnown(false)
        , IsEntry(false)
        , IsExit(false)
        , IsPartial(false)
        , Kind("FILL")
    {
    }
};

static s_FillDescription DescribeFill(double PositionBefore, double PositionAfter)
{
    s_FillDescription Description;

    Description.PositionBefore = PositionBefore;
    Description.PositionAfter  = PositionAfter;
    Description.PositionKnown  = true;

    if (PositionBefore == 0.0)
    {
        Description.Kind    = "ENTRY";
        Description.IsEntry = true;
    }
    else if (PositionAfter == 0.0)
    {
        Description.Kind   = "EXIT";
        Description.IsExit = true;
    }
    else if ((PositionBefore > 0.0) != (PositionAfter > 0.0))
    {
        Description.Kind    = "REVERSE";
        Description.IsEntry = true;
        Description.IsExit  = true;
    }
    else if (fabs(PositionAfter) < fabs(PositionBefore))
    {
        Description.Kind      = "PARTIAL EXIT";
        Description.IsPartial = true;
    }
    else
    {
        Description.Kind    = "ADD";
        Description.IsEntry = true;
    }

    return Description;
}

// ----------------------------------------------------------------------------
// Signed fill quantity (+ for a buy, - for a sell).
// Returns false if the side of the fill is unknown.
// ----------------------------------------------------------------------------
static bool GetSignedFillQuantity(const s_SCOrderFillData& Fill, double& SignedQuantityOut)
{
    if (Fill.BuySell == BSE_BUY)
    {
        SignedQuantityOut = (double)Fill.Quantity;
        return true;
    }

    if (Fill.BuySell == BSE_SELL)
    {
        SignedQuantityOut = -(double)Fill.Quantity;
        return true;
    }

    SignedQuantityOut = 0.0;
    return false;
}

// ----------------------------------------------------------------------------
// Decides whether a fill should trigger a notification (alert, Telegram,
// e-mail). Fills that cannot be classified are always reported so that no
// execution is silently lost.
// ----------------------------------------------------------------------------
static bool ShouldNotify(const s_FillDescription& Description,
                         const s_FillNotificationSettings& Settings)
{
    if (!Description.PositionKnown)
        return true;

    if (Description.IsEntry && Settings.NotifyEntry)
        return true;
    if (Description.IsExit && Settings.NotifyExit)
        return true;
    if (Description.IsPartial && Settings.NotifyPartial)
        return true;

    return false;
}

// ----------------------------------------------------------------------------
// Realized profit/loss and commissions of an exit fill.
//
// Sources, in this order:
//   1. The chart's Trades list (sc.GetTradeListSize() /
//      sc.GetTradeListEntry()). The closed trade is searched by the exit
//      order ID and, as a fallback, by the close date-time. The gross
//      profit/loss is calculated from the entry/exit prices of that trade
//      with the tick size and the currency value per tick of the filled
//      symbol, so it does not depend on the chart setting "Use Symbol
//      Commission Setting in Trade List and Statistics Calculations".
//   2. s_SCPositionData::LastTradeProfitLoss when the trade could not be
//      found in the Trades list (for example during a replay or when the
//      Trades list of the chart does not contain the trade account).
//
// The commission is taken from the Trades list when Sierra Chart provides it.
// Otherwise the round turn commission of the symbol (sc.RoundTurnCommission,
// configured under Global Settings >> Symbol Settings) is used as an estimate
// and marked "(est.)" in the message.
//
// With "Commission Source" set to "Study Inputs", the "Commission per
// Contract (Round Turn)" input replaces both Sierra Chart sources. The
// configured value is also used when the position size is calculated before
// an order is submitted. It is marked "(configured)" in the message.
//
// Only exits are evaluated: EXIT, the closing part of a REVERSE and
// PARTIAL EXIT.
// ----------------------------------------------------------------------------
struct s_ExitPnL
{
    bool    Available;             // gross profit/loss is known
    bool    GrossCommissionFree;   // gross value is known to exclude commissions
    bool    CommissionAvailable;   // a commission value is known
    bool    CommissionIsEstimate;  // commission derived from sc.RoundTurnCommission
    bool    CommissionIsConfigured; // commission from the study input
    double  ClosedQuantity;
    double  GrossProfitLoss;
    double  Commission;

    s_ExitPnL()
        : Available(false)
        , GrossCommissionFree(false)
        , CommissionAvailable(false)
        , CommissionIsEstimate(false)
        , CommissionIsConfigured(false)
        , ClosedQuantity(0.0)
        , GrossProfitLoss(0.0)
        , Commission(0.0)
    {
    }
};

// ----------------------------------------------------------------------------
// One trade event: all executions of the same order, combined.
//
// A bracket order that is filled in several parts (partial fills) produces one
// event, with the total quantity, the average fill price and the position
// before the first and after the last execution. That event - not the single
// execution - is what is reported in the Message Log, the alert, the Telegram
// message and the e-mail.
// ----------------------------------------------------------------------------
struct s_FillEvent
{
    uint64_t          OrderID;
    SCString          Symbol;
    BuySellEnum       BuySell;
    double            Quantity;         // total executed quantity
    double            QuantityPrice;    // sum(quantity * price), for the average price
    double            LastFillDateTime;  // date-time of the newest execution
    int               FillCount;        // number of executions of this order

    double            PositionBefore;   // tracked position before the first execution
    double            PositionAfter;    // tracked position after the last execution
    bool              PositionKnown;    // false = the ledger does not cover the fill

    s_FillDescription Description;

    s_ExitPnL         PnL;
    bool              PnLValid;

    s_FillEvent()
        : OrderID(0)
        , BuySell(BSE_UNDEFINED)
        , Quantity(0.0)
        , QuantityPrice(0.0)
        , LastFillDateTime(0.0)
        , FillCount(0)
        , PositionBefore(0.0)
        , PositionAfter(0.0)
        , PositionKnown(true)
        , PnLValid(false)
    {
    }

    // Volume weighted average price of all executions of the event.
    double AveragePrice() const
    {
        return (Quantity > 0.0) ? (QuantityPrice / Quantity) : 0.0;
    }
};

// ----------------------------------------------------------------------------
// Position ledger.
//
// The entry/exit classification must not depend on sc.GetTradePosition(): the
// trade position is maintained by the trade service asynchronously, so at the
// moment a fill is reported it can still be the old position or even a wrong
// one. With three entry fills and six exit fills of one bracket, a position
// that was not updated (or was wrong) turned the exit into a new short entry -
// the fills were reported as "ENTRY" with "Position 0 -> -1".
//
// The study therefore keeps its own position:
//   - it starts with the position the trade service reports when the monitor is
//     initialized (PERSISTENT_LEDGER_SYMBOL = the traded symbol), and
//   - it is advanced by the signed quantity of every new fill.
// Entry, add, partial exit, exit and reverse are then derived from the fills
// themselves and are always consistent with the reported quantities.
//
// The traded symbol of a chart can change while the study is running: a
// contract rollover (e.g. M2K-202612 -> M2K-202703) or a changed "Trade and
// Current Quote Symbol" under Chart >> Chart Settings. UpdateLedgerSymbol()
// therefore checks the current traded symbol on every update and starts a new
// ledger for it. Without this check the fills of the new symbol would no longer
// match the stored symbol and would be reported as "FILL" with "Position n/a".
//
// Only fills of the traded symbol are applied to the ledger. Fills of another
// symbol of the same trade account are still reported, but without a position
// ("Position n/a"), because the ledger does not cover them.
// ----------------------------------------------------------------------------
static void ResetPositionLedger(SCStudyInterfaceRef sc)
{
    double&   TrackedPosition = sc.GetPersistentDouble(PERSISTENT_TRACKED_POSITION);
    SCString& LedgerSymbol    = sc.GetPersistentSCString(PERSISTENT_LEDGER_SYMBOL);

    s_SCPositionData PositionData;
    if (sc.GetTradePosition(PositionData) > 0)
        TrackedPosition = (double)PositionData.PositionQuantity;
    else
        TrackedPosition = 0.0;

    LedgerSymbol = sc.GetRealTimeSymbol();
}

// ----------------------------------------------------------------------------
// Keeps the position ledger on the symbol the chart currently trades.
//
// Called on every update of the fill monitor. When the traded symbol differs
// from the symbol stored in the ledger (contract rollover, changed "Trade and
// Current Quote Symbol"), the ledger is reset for the new symbol. The starting
// position is taken from the trade service, exactly as at monitor startup
// (see ResetPositionLedger()).
//
// The fill monitor itself is not reset: LastFillCount and LastFillDateTime stay
// valid, so historical fills are still skipped and the first fill of the new
// symbol is processed normally.
// ----------------------------------------------------------------------------
static void UpdateLedgerSymbol(SCStudyInterfaceRef sc)
{
    const SCString CurrentSymbol = sc.GetRealTimeSymbol();
    if (CurrentSymbol.GetLength() == 0)
        return;   // no symbol available -> keep the existing ledger

    const SCString& LedgerSymbol = sc.GetPersistentSCString(PERSISTENT_LEDGER_SYMBOL);
    if (LedgerSymbol.GetLength() > 0
        && LedgerSymbol.CompareNoCase(CurrentSymbol) == 0)
        return;

    ResetPositionLedger(sc);
}

// ----------------------------------------------------------------------------
// True when the fill belongs to the symbol the position ledger tracks.
// Symbol names are compared case-insensitively, matching UpdateLedgerSymbol().
// ----------------------------------------------------------------------------
static bool IsLedgerSymbol(const s_SCOrderFillData& Fill, const SCString& LedgerSymbol)
{
    if (LedgerSymbol.GetLength() == 0 || Fill.Symbol.GetLength() == 0)
        return true;   // nothing to compare with -> assume the traded symbol

    return (Fill.Symbol.CompareNoCase(LedgerSymbol) == 0);
}

// ----------------------------------------------------------------------------
// Converts a price move into the currency value for the given quantity.
// ----------------------------------------------------------------------------
static double CurrencyValueForPriceMove(double PriceMove, double TickSize,
                                        double CurrencyValuePerTick)
{
    if (TickSize > 0.0)
        return (PriceMove / TickSize) * CurrencyValuePerTick;

    return PriceMove;   // Fallback: 1 currency unit per price unit
}

// ----------------------------------------------------------------------------
// Returns the trade from the chart's Trades list which was closed by the given
// order. The exit order ID is the most reliable link; if it does not match and
// MatchByDateTime is set, the trade with the same close date-time is used.
// ----------------------------------------------------------------------------
static bool GetClosedTradeForOrder(SCStudyInterfaceRef sc, uint64_t ExitOrderID,
                                   double CloseDateTimeHint, bool MatchByDateTime,
                                   s_ACSTrade& TradeOut)
{
    const int TradeCount = sc.GetTradeListSize();
    if (TradeCount <= 0)
        return false;

    // Only the newest entries have to be searched: the trade of the exit fill
    // is always among them.
    const int SearchLimit = 200;
    const int FirstIndex = (TradeCount > SearchLimit) ? (TradeCount - SearchLimit) : 0;

    // 1) Same exit order -> unambiguous.
    if (ExitOrderID != 0)
    {
        for (int TradeIndex = TradeCount - 1; TradeIndex >= FirstIndex; --TradeIndex)
        {
            s_ACSTrade Trade;
            if (sc.GetTradeListEntry((unsigned int)TradeIndex, Trade) == 0)
                continue;

            if (Trade.ExitInternalOrderID == ExitOrderID)
            {
                TradeOut = Trade;
                return true;
            }
        }
    }

    if (!MatchByDateTime || CloseDateTimeHint <= 0.0)
        return false;

    // 2) Same close date-time (with a few seconds of tolerance).
    const double Tolerance = 5.0 / 86400.0;   // SCDateTime is in days

    for (int TradeIndex = TradeCount - 1; TradeIndex >= FirstIndex; --TradeIndex)
    {
        s_ACSTrade Trade;
        if (sc.GetTradeListEntry((unsigned int)TradeIndex, Trade) == 0)
            continue;

        const double CloseDateTime = Trade.CloseDateTime.GetAsDouble();
        if (CloseDateTime > 0.0 && fabs(CloseDateTime - CloseDateTimeHint) <= Tolerance)
        {
            TradeOut = Trade;
            return true;
        }
    }

    return false;
}

// ----------------------------------------------------------------------------
// True when the given order is the exit order of a trade in the Trades list,
// i.e. the order definitely closed (part of) a position.
//
// This is the safety net for the classification: it does not depend on the
// trade position or on the position ledger.
// ----------------------------------------------------------------------------
static bool IsExitOrderOfClosedTrade(SCStudyInterfaceRef sc, uint64_t OrderID)
{
    s_ACSTrade Trade;
    return GetClosedTradeForOrder(sc, OrderID, 0.0, false, Trade);
}

// ----------------------------------------------------------------------------
// Determines profit/loss and commissions for an exit event.
// PositionData may be NULL when the position could not be determined.
//
// The gross profit/loss and the commission are resolved separately:
//   - gross: Trades list, then LastTradeProfitLoss as a fallback
//   - commission: selected source (Sierra Chart or Study Inputs)
//
// Net is only reported when the gross value is known to be commission-free.
// LastTradeProfitLoss may already include a Sierra Chart commission, so it
// must not be combined with another commission deduction.
// ----------------------------------------------------------------------------
static s_ExitPnL GetExitPnL(SCStudyInterfaceRef sc,
                            const s_FillEvent& Event,
                            const s_SCPositionData* PositionData,
                            const s_CommissionSettings& CommissionSettings)
{
    s_ExitPnL PnL;

    const s_FillDescription& Description = Event.Description;

    if (!(Description.IsExit || Description.IsPartial))
        return PnL;

    // Closed quantity of this event.
    if (Description.PositionKnown)
    {
        if (Description.IsPartial)
        {
            // PARTIAL EXIT: only the difference was closed.
            PnL.ClosedQuantity = fabs(Description.PositionBefore) - fabs(Description.PositionAfter);
        }
        else
        {
            // EXIT or REVERSE: the whole position before the event is closed.
            PnL.ClosedQuantity = fabs(Description.PositionBefore);
        }
    }

    if (PnL.ClosedQuantity <= 0.0)
        PnL.ClosedQuantity = Event.Quantity;

    // Tick size and currency value per tick of the filled symbol
    // (cross-trading: the fill carries the actually traded symbol).
    double TickSize = sc.GetSymbolDataValue(SYMBOL_DATA_TICK_SIZE, Event.Symbol);
    double CurrencyValuePerTick = sc.GetSymbolDataValue(SYMBOL_DATA_CURRENCY_VALUE_PER_TICK, Event.Symbol);

    if (TickSize <= 0.0)
        TickSize = sc.TickSize;
    if (CurrencyValuePerTick <= 0.0)
        CurrencyValuePerTick = sc.CurrencyValuePerTick;

    // 1) The trade from the Trades list.
    s_ACSTrade Trade;
    const bool TradeFound = GetClosedTradeForOrder(sc, Event.OrderID, Event.LastFillDateTime, true, Trade);
    if (TradeFound)
    {
        // The entry/exit prices of the trade row are combined with the quantity
        // that this event actually closed, so a partial exit reports only the
        // profit/loss of the closed part.
        if (Trade.EntryPrice > 0.0 && Trade.ExitPrice > 0.0 && PnL.ClosedQuantity > 0.0)
        {
            double PriceMove = Trade.ExitPrice - Trade.EntryPrice;
            if (Trade.TradeType < 0)
                PriceMove = -PriceMove;   // Short trade

            PnL.GrossProfitLoss = CurrencyValueForPriceMove(PriceMove, TickSize, CurrencyValuePerTick) * PnL.ClosedQuantity;
            PnL.Available = true;
            PnL.GrossCommissionFree = true;
        }
        else if (Trade.TradeProfitLoss != 0.0)
        {
            // Sierra Chart deducts the commission from TradeProfitLoss when
            // the chart setting "Use Symbol Commission Setting in Trade List
            // and Statistics Calculations" is enabled. Add it back to get the
            // gross value.
            PnL.GrossProfitLoss = Trade.TradeProfitLoss
                                + ((Trade.Commission > 0.0) ? Trade.Commission : 0.0);
            PnL.Available = true;
            PnL.GrossCommissionFree = true;
        }
    }

    // 2) Fallback: profit/loss of the last completed trade from the position
    //    data. This is only valid when the event closed the whole position.
    if (!PnL.Available && PositionData != NULL
        && Description.IsExit && !Description.IsPartial
        && PositionData->LastTradeProfitLoss != 0.0)
    {
        PnL.GrossProfitLoss = PositionData->LastTradeProfitLoss;
        PnL.Available = true;
    }

    // 3) Commission from the selected source.
    //
    //    Study Inputs: the configured round turn value always wins, including
    //                  an explicit 0 (commission-free).
    //    Sierra Chart: the actual Trades list commission first, then the
    //                  round turn commission of the symbol as an estimate.
    if (CommissionSettings.Source == COMMISSION_SOURCE_STUDY_INPUTS)
    {
        if (PnL.ClosedQuantity > 0.0)
        {
            PnL.Commission = GetRoundTurnCommissionPerContract(sc, CommissionSettings)
                           * PnL.ClosedQuantity;
            PnL.CommissionAvailable = true;
            PnL.CommissionIsConfigured = true;
        }
    }
    else
    {
        if (TradeFound && Trade.Commission > 0.0)
        {
            PnL.Commission = Trade.Commission;
            PnL.CommissionAvailable = true;
        }

        if (!PnL.CommissionAvailable)
        {
            const double RoundTurnCommission = GetRoundTurnCommissionPerContract(sc, CommissionSettings);
            if (RoundTurnCommission > 0.0 && PnL.ClosedQuantity > 0.0)
            {
                PnL.Commission = RoundTurnCommission * PnL.ClosedQuantity;
                PnL.CommissionAvailable = true;
                PnL.CommissionIsEstimate = true;
            }
        }
    }

    return PnL;
}

// ----------------------------------------------------------------------------
// Formats the profit/loss block of an exit fill, e.g.:
//
//   P/L: +212.50 | Commission: 7.62 | Net: +204.88
// ----------------------------------------------------------------------------
static SCString BuildExitPnLText(const s_ExitPnL& PnL)
{
    if (!PnL.Available && !PnL.CommissionAvailable)
        return SCString();

    SCString Text;

    if (PnL.Available)
        Text.Format("P/L: %+.2f", PnL.GrossProfitLoss);
    else
        Text = "P/L: n/a";

    if (PnL.CommissionAvailable)
    {
        SCString Part;
        const char* SourceText = "";

        if (PnL.CommissionIsEstimate)
            SourceText = " (est.)";
        else if (PnL.CommissionIsConfigured)
            SourceText = " (configured)";

        Part.Format(" | Commission: %.2f%s",
                    PnL.Commission,
                    SourceText);
        Text += Part;

        // A net value is only meaningful when the gross value is known to
        // exclude commissions. LastTradeProfitLoss may already include them.
        if (PnL.Available && PnL.GrossCommissionFree)
        {
            Part.Format(" | Net: %+.2f", PnL.GrossProfitLoss - PnL.Commission);
            Text += Part;
        }
    }

    return Text;
}

// ----------------------------------------------------------------------------
// Builds the text for one trade event (all executions of one order), e.g.:
//
//   EXIT | SELL 10 M2K-202612-CME-USD @ 2780.70000 (avg. of 6 fills) |
//   Position 10 -> 0 | P/L: +484.00 | Commission: 12.40 (est.) | Net: +471.60 |
//   Order #2766 | 2026-12-03 11:06:04
//
// A single execution is shown with its exact price and without the fill count.
// ----------------------------------------------------------------------------
static SCString BuildEventText(SCStudyInterfaceRef sc, const s_FillEvent& Event)
{
    SCString Position;
    if (Event.Description.PositionKnown)
        Position.Format("%d -> %d",
                        (int)Event.Description.PositionBefore,
                        (int)Event.Description.PositionAfter);
    else
        Position = "n/a";

    SCString Price;
    if (Event.FillCount > 1)
        Price.Format("@ %.5f (avg. of %d fills)", Event.AveragePrice(), Event.FillCount);
    else
        Price.Format("@ %.5f", Event.AveragePrice());

    SCString FillDateTime;
    FillDateTime = sc.DateTimeToString(Event.LastFillDateTime,
                                       FLAG_DT_COMPLETE_DATETIME);

    SCString Text;
    Text.Format("%s | %s %s %s %s | Position %s",
                Event.Description.Kind,
                BuySellText(Event.BuySell),
                QuantityToText(Event.Quantity).GetChars(),
                Event.Symbol.GetChars(),
                Price.GetChars(),
                Position.GetChars());

    if (Event.PnLValid)
    {
        SCString ExitPnLText = BuildExitPnLText(Event.PnL);
        if (ExitPnLText.GetLength() > 0)
        {
            Text += " | ";
            Text += ExitPnLText;
        }
    }

    SCString OrderText;
    OrderText.Format(" | Order #%u | %s",
                     (unsigned int)Event.OrderID,
                     FillDateTime.GetChars());
    Text += OrderText;

    return Text;
}

// ----------------------------------------------------------------------------
// Returns the current time in the time base of the chart.
//
// During a replay the replay clock is used, because the fills of a replay carry
// replay date-times. Using the wall clock there would suppress all replay
// fills.
// ----------------------------------------------------------------------------
static SCDateTime GetReferenceDateTime(SCStudyInterfaceRef sc)
{
    if (sc.CurrentDateTimeForReplay.GetAsDouble() > 0.0)
        return sc.CurrentDateTimeForReplay;

    return sc.CurrentSystemDateTime;
}

// ----------------------------------------------------------------------------
// Chart image on exit fills.
//
// sc.SaveChartImageToFileExtended() writes the image to the path and file name
// that is passed in the SCString reference, e.g.
// Y:\SierraChart\Images\MNQ-202612-CME-USD 2026-12-02 13_42_44.png. The file
// has to be inside the folder that is configured under Global Settings >>
// Paths >> Chart Image Folder.
//
// Important: pass the full path. If an empty string is passed, Sierra Chart
// creates the file name itself and writes the image delayed; in this setup that
// produced black images, while the call with an explicit path works.
//
// Two things are important for the image to be usable:
//
//   1. Sierra Chart copies the image from the desktop. If the chart window is
//      minimized, hidden or covered by another window, the result is a black
//      image of 1 - 2 KB instead of a real chart image.
//   2. The capture is therefore delayed by a few seconds, so that the chart has
//      been repainted with the exit fill before the image is taken. Afterwards
//      the file is verified: a black image is reported in the Message Log with
//      a hint, instead of silently storing an empty picture.
//
// The saved file is also the hook for a later Telegram photo upload: ACSIL can
// only POST text (SCString is null terminated), so the binary multipart upload
// of the image has to be done by an external service.
// ----------------------------------------------------------------------------
const double CHART_IMAGE_CAPTURE_DELAY_SECONDS  = 2.0;   // wait for the repaint
const double CHART_IMAGE_VERIFY_DELAY_SECONDS   = 3.0;   // wait for the file
const double CHART_IMAGE_TIME_TOLERANCE_SECONDS = 15.0;  // search window for the file
const long   CHART_IMAGE_MIN_BYTES              = 4000;  // smaller = black image

// ----------------------------------------------------------------------------
// Returns the size of a file in bytes, or -1 if the file cannot be read.
// ----------------------------------------------------------------------------
static long GetFileSizeBytes(const SCString& PathAndFileName)
{
    if (PathAndFileName.GetLength() == 0)
        return -1;

    FILE* File = fopen(PathAndFileName.GetChars(), "rb");
    if (File == NULL)
        return -1;

    long Size = -1;
    if (fseek(File, 0, SEEK_END) == 0)
        Size = ftell(File);

    fclose(File);

    return Size;
}

// ----------------------------------------------------------------------------
// Appends a backslash to a folder path, if it does not end with a separator.
// ----------------------------------------------------------------------------
static SCString EnsureTrailingBackslash(SCString Path)
{
    const int Length = Path.GetLength();

    if (Length > 0)
    {
        const char LastCharacter = Path.GetChars()[Length - 1];
        if (LastCharacter != '\\' && LastCharacter != '/')
            Path += "\\";
    }

    return Path;
}

// ----------------------------------------------------------------------------
// Returns the folder into which Sierra Chart writes the chart images.
//
// The input "Chart Image Folder" wins when it is set. Otherwise the folder is
// derived from the data files folder: Sierra Chart keeps the images in the
// "Images" folder next to the "Data" folder, e.g. C:\SierraChart\Data\ ->
// C:\SierraChart\Images\.
// ----------------------------------------------------------------------------
static SCString GetChartImageFolder(SCStudyInterfaceRef sc, const char* ConfiguredFolder)
{
    if (ConfiguredFolder != NULL && ConfiguredFolder[0] != '\0')
        return EnsureTrailingBackslash(SCString(ConfiguredFolder));

    SCString Folder = sc.DataFilesFolder();

    int Index = Folder.GetLength() - 1;

    // Skip the trailing separators of the data folder path.
    while (Index >= 0)
    {
        const char Character = Folder.GetChars()[Index];
        if (Character != '\\' && Character != '/')
            break;
        --Index;
    }

    // Skip the "Data" folder name.
    while (Index >= 0)
    {
        const char Character = Folder.GetChars()[Index];
        if (Character == '\\' || Character == '/')
            break;
        --Index;
    }

    if (Index < 1)
        return SCString();

    SCString ImageFolder = Folder.Left(Index + 1);
    ImageFolder += "Images\\";

    return ImageFolder;
}

// ----------------------------------------------------------------------------
// Returns the newest ".png" file of the folder that was written at or after
// NotBeforeEpochSeconds (Unix time). Sierra Chart writes the chart image
// asynchronously and does not return its file name, so the file is searched in
// the image folder instead.
// ----------------------------------------------------------------------------
static bool FindNewestChartImageFile(const SCString& Folder, double NotBeforeEpochSeconds,
                                     SCString& PathOut, long& SizeOut)
{
    if (Folder.GetLength() == 0)
        return false;

    SCString Pattern = Folder;
    Pattern += "*.png";

    struct _finddata_t FileData;
    const intptr_t FindHandle = _findfirst(Pattern.GetChars(), &FileData);

    if (FindHandle == -1)
        return false;

    bool   Found = false;
    double NewestWriteTime = 0.0;

    do
    {
        if ((FileData.attrib & _A_SUBDIR) != 0)
            continue;

        const double WriteTime = (double)FileData.time_write;
        if (WriteTime < NotBeforeEpochSeconds)
            continue;

        if (!Found || WriteTime >= NewestWriteTime)
        {
            Found = true;
            NewestWriteTime = WriteTime;

            PathOut = Folder;
            PathOut += FileData.name;
            SizeOut = (long)FileData.size;
        }
    }
    while (_findnext(FindHandle, &FileData) == 0);

    _findclose(FindHandle);

    return Found;
}

// ----------------------------------------------------------------------------
// Replaces the characters that are not allowed in a Windows file name.
// ----------------------------------------------------------------------------
static SCString SanitizeFileNamePart(const SCString& Text)
{
    SCString Result;
    const char* P = Text.GetChars();

    if (P == NULL)
        return Result;

    while (*P != '\0')
    {
        char Character = *P;

        switch (Character)
        {
            case '\\':
            case '/':
            case ':':
            case '*':
            case '?':
            case '"':
            case '<':
            case '>':
            case '|':
                Character = '_';
                break;

            default:
                break;
        }

        char Buffer[2];
        Buffer[0] = Character;
        Buffer[1] = '\0';
        Result += Buffer;

        ++P;
    }

    return Result;
}

// ----------------------------------------------------------------------------
// Builds the full path and file name of the chart image, e.g.:
//
//   Y:\SierraChart\Images\MNQ-202612-CME-USD 2026-12-02 13_42_44.png
//
// The path is passed to sc.SaveChartImageToFileExtended(): Sierra Chart uses it
// as the target file. (With an empty string Sierra Chart generates the name
// itself and writes the image delayed, which produced black images here.)
// ----------------------------------------------------------------------------
static SCString BuildChartImagePath(SCStudyInterfaceRef sc, const SCString& Folder)
{
    SCString BaseName = sc.Symbol;
    if (BaseName.GetLength() == 0)
        BaseName = sc.GetChartSymbol(sc.ChartNumber);

    BaseName = SanitizeFileNamePart(BaseName);
    if (BaseName.GetLength() == 0)
        BaseName = "Chart";

    const SCDateTime Now = GetReferenceDateTime(sc);

    int Year = 0;
    int Month = 0;
    int Day = 0;
    int Hour = 0;
    int Minute = 0;
    int Second = 0;
    Now.GetDateTimeYMDHMS(Year, Month, Day, Hour, Minute, Second);

    SCString FileName;
    FileName.Format("%s %04d-%02d-%02d %02d_%02d_%02d",
                    BaseName.GetChars(), Year, Month, Day, Hour, Minute, Second);

    FileName += ".png";

    SCString Path = Folder;
    Path += FileName;

    return Path;
}

// ----------------------------------------------------------------------------
// Schedules the chart image for the current chart. The capture itself is done
// by ProcessPendingChartImage() on a later update.
// ----------------------------------------------------------------------------
static void ScheduleExitChartImage(SCStudyInterfaceRef sc)
{
    double& CaptureDateTime = sc.GetPersistentDouble(PERSISTENT_IMAGE_CAPTURE_DATETIME);

    if (CaptureDateTime > 0.0)
        return;   // a capture is already pending

    CaptureDateTime = GetReferenceDateTime(sc).GetAsDouble()
                    + (CHART_IMAGE_CAPTURE_DELAY_SECONDS / 86400.0);
}

// ----------------------------------------------------------------------------
// Cancels a pending chart image (for example when the study input is switched
// off again).
// ----------------------------------------------------------------------------
static void CancelPendingChartImage(SCStudyInterfaceRef sc)
{
    sc.GetPersistentDouble(PERSISTENT_IMAGE_CAPTURE_DATETIME) = 0.0;
    sc.GetPersistentDouble(PERSISTENT_IMAGE_VERIFY_DATETIME)  = 0.0;
}

// ----------------------------------------------------------------------------
// Takes the pending chart image and verifies the written file.
//
// 1. The image is taken once the capture delay has passed, so the exit fill is
//    already drawn on the chart.
// 2. Sierra Chart writes the file asynchronously and does not return its name,
//    therefore the newest file of the image folder is used a few seconds later.
// 3. A black image (Sierra Chart could not copy the window from the desktop) is
//    only about 1 - 2 KB large. Such an image is retried once and reported in
//    the Message Log with a hint.
// ----------------------------------------------------------------------------
static void ProcessPendingChartImage(SCStudyInterfaceRef sc,
                                     const s_FillNotificationSettings& Settings)
{
    double& CaptureDateTime = sc.GetPersistentDouble(PERSISTENT_IMAGE_CAPTURE_DATETIME);
    double& VerifyDateTime  = sc.GetPersistentDouble(PERSISTENT_IMAGE_VERIFY_DATETIME);

    if (CaptureDateTime <= 0.0 && VerifyDateTime <= 0.0)
        return;

    const double Now = GetReferenceDateTime(sc).GetAsDouble();

    // 1) Take the image once the delay has passed.
    if (CaptureDateTime > 0.0)
    {
        if (Now < CaptureDateTime)
            return;

        const SCString Folder = GetChartImageFolder(sc, Settings.ChartImageFolder);

        if (Folder.GetLength() == 0)
        {
            AddLogMessage(sc, "Reward/Risk Bracket Orders: Chart image folder is unknown. "
                              "Set the study input Chart Image Folder.", 0);

            CaptureDateTime = 0.0;
            return;
        }

        // Remember the window state: Sierra Chart captures the chart window,
        // therefore a hidden, minimized or covered window produces a black
        // image. The state is part of the warning below.
        int WindowState = 0;
        if (sc.ChartWindowIsActive != 0)
            WindowState |= 1;
        if (sc.GetChartWindowHandle(sc.ChartNumber) != NULL)
            WindowState |= 2;
        sc.GetPersistentInt(PERSISTENT_IMAGE_WINDOW_STATE) = WindowState;

        // The full path and file name of the image is provided, so Sierra Chart
        // writes the image directly to this file.
        SCString PathAndFileName = BuildChartImagePath(sc, Folder);

        sc.SaveChartImageToFileExtended(sc.ChartNumber, PathAndFileName, 0, 0, Settings.IncludeOverlays);

        sc.SetPersistentSCString(PERSISTENT_IMAGE_PATH, PathAndFileName);
        sc.GetPersistentDouble(PERSISTENT_IMAGE_REQUEST_EPOCH) = (double)time(NULL);

        CaptureDateTime = 0.0;
        VerifyDateTime  = Now + (CHART_IMAGE_VERIFY_DELAY_SECONDS / 86400.0);

        return;
    }

    // 2) Verify the written file.
    if (Now < VerifyDateTime)
        return;

    VerifyDateTime = 0.0;

    const SCString Folder       = GetChartImageFolder(sc, Settings.ChartImageFolder);
    const double   RequestEpoch = sc.GetPersistentDouble(PERSISTENT_IMAGE_REQUEST_EPOCH);

    SCString PathAndFileName = sc.GetPersistentSCString(PERSISTENT_IMAGE_PATH);
    long     Size            = (PathAndFileName.GetLength() > 0) ? GetFileSizeBytes(PathAndFileName) : -1;

    if (Size < 0)
    {
        SCString FoundPath;
        long     FoundSize = -1;

        if (FindNewestChartImageFile(Folder, RequestEpoch - CHART_IMAGE_TIME_TOLERANCE_SECONDS,
                                     FoundPath, FoundSize))
        {
            PathAndFileName = FoundPath;
            Size            = FoundSize;
        }
    }

    SCString LogText;

    if (Size < 0)
    {
        LogText.Format("Reward/Risk Bracket Orders: Chart image was requested but no new PNG was found in %s. "
                       "Check Global Settings >> Paths >> Chart Image Folder and the study input "
                       "Chart Image Folder.",
                       (Folder.GetLength() > 0) ? Folder.GetChars() : "(unknown folder)");
    }
    else if (Size < CHART_IMAGE_MIN_BYTES)
    {
        const int WindowState = sc.GetPersistentInt(PERSISTENT_IMAGE_WINDOW_STATE);

        LogText.Format("Reward/Risk Bracket Orders: Chart image is only %ld bytes and is probably black (%s). "
                       "At the capture time the chart window was active: %s, the window existed: %s. "
                       "Sierra Chart copies the image from the desktop: the chart window must be visible "
                       "(not a hidden chartbook tab, not minimized and not covered by another window). "
                       "Disable Global Settings >> General Settings >> Destroy Chart Windows When Hidden "
                       "so hidden charts keep their window, and make sure the chart window is really on screen.",
                       Size, PathAndFileName.GetChars(),
                       ((WindowState & 1) != 0) ? "yes" : "no",
                       ((WindowState & 2) != 0) ? "yes" : "no");

        if (Settings.IncludeOverlays)
            LogText += " Set 'Chart Image Include Overlays' to No: capturing the overlays copies the desktop "
                       "with the windows above the chart and produced black images here.";
    }
    else
    {
        LogText.Format("Reward/Risk Bracket Orders: Chart image saved: %s (%ld bytes)",
                       PathAndFileName.GetChars(), Size);
    }

    AddLogMessage(sc, LogText, 0);
}

// ----------------------------------------------------------------------------
// Adopts the current fill list without generating notifications.
//
// Used when the study is started and during a full recalculation, so that the
// historical fills of the session are not reported again.
// ----------------------------------------------------------------------------
static void SyncFillMonitor(SCStudyInterfaceRef sc, int FillCount, bool UseSystemTimeFallback)
{
    int&    LastFillCount    = sc.GetPersistentInt(PERSISTENT_LAST_FILL_COUNT);
    double& LastFillDateTime = sc.GetPersistentDouble(PERSISTENT_LAST_FILL_DATETIME);

    LastFillCount = FillCount;

    s_SCOrderFillData NewestFill;
    if (FillCount > 0
        && sc.GetOrderFillEntry((unsigned int)(FillCount - 1), NewestFill) != 0)
    {
        const double NewestFillDateTime = NewestFill.FillDateTime.GetAsDouble();
        if (NewestFillDateTime > LastFillDateTime)
            LastFillDateTime = NewestFillDateTime;

        return;
    }

    // The fill list is still empty (Sierra Chart loads it asynchronously).
    // Remember the current time, so that fills which are loaded later are not
    // mistaken for new executions.
    if (UseSystemTimeFallback && LastFillDateTime == 0.0)
        LastFillDateTime = GetReferenceDateTime(sc).GetAsDouble();
}

// ----------------------------------------------------------------------------
// Detects new order fills and triggers the configured notifications.
//
// Called once per update (on the last bar):
//   1. Compare sc.GetOrderFillArraySize() with the last processed count.
//   2. Read every new entry with sc.GetOrderFillEntry().
//   3. Combine the executions of one order into a trade event and advance the
//      position ledger. If the traded symbol changed, the ledger is moved to
//      the new symbol first (see UpdateLedgerSymbol()).
//   4. Classify every event and report it via Message Log, alert, Telegram
//      and/or e-mail.
//
// Persistent variables:
//   PERSISTENT_LAST_FILL_COUNT    - number of fills already processed
//   PERSISTENT_LAST_FILL_DATETIME - date-time of the newest processed fill
//   PERSISTENT_TRACKED_POSITION   - position tracked by the ledger
//   PERSISTENT_LEDGER_SYMBOL      - symbol the ledger refers to
// ----------------------------------------------------------------------------
static void ProcessOrderFills(SCStudyInterfaceRef sc,
                              const s_FillNotificationSettings& Settings,
                              const s_CommissionSettings& CommissionSettings)
{
    int&    MonitorReady     = sc.GetPersistentInt(PERSISTENT_FILL_MONITOR_READY);
    int&    LastFillCount    = sc.GetPersistentInt(PERSISTENT_LAST_FILL_COUNT);
    double& LastFillDateTime = sc.GetPersistentDouble(PERSISTENT_LAST_FILL_DATETIME);

    const int FillCount = sc.GetOrderFillArraySize();

    // First call for this study instance: adopt the existing fills silently and
    // start the position ledger at the position of the trade service.
    if (!MonitorReady)
    {
        MonitorReady = 1;
        ResetPositionLedger(sc);
        SyncFillMonitor(sc, FillCount, true);
        return;
    }

    // The traded symbol can change while the study is running (contract
    // rollover, changed "Trade and Current Quote Symbol"). Keep the ledger on
    // the current symbol, even during a full recalculation.
    UpdateLedgerSymbol(sc);

    // Full recalculation (chart opened, study settings changed, ...): adopt
    // the fills silently instead of alarming for historical executions. Apart
    // from a traded-symbol change, the ledger is not reset here; it is advanced
    // by new fills only.
    if (sc.IsFullRecalculation)
    {
        SyncFillMonitor(sc, FillCount, false);
        return;
    }

    // The fill list was reset (trade account changed, data reset, ...).
    if (LastFillCount > FillCount)
    {
        LastFillCount = FillCount;
        ResetPositionLedger(sc);
        return;
    }

    if (FillCount == LastFillCount)
        return;

    // 1) Read all new fills. Usually there is only one, but partial fills can
    //    produce several entries between two chart updates.
    std::vector<s_SCOrderFillData> NewFills;
    for (int FillIndex = LastFillCount; FillIndex < FillCount; ++FillIndex)
    {
        s_SCOrderFillData Fill;
        if (sc.GetOrderFillEntry((unsigned int)FillIndex, Fill) == 0)
            break;                    // retry with the next update

        NewFills.push_back(Fill);
        LastFillCount = FillIndex + 1; // advance only after a successful read
    }

    if (NewFills.empty())
        return;

    const int NewFillCount = (int)NewFills.size();

    // 2) Combine the new fills into trade events (one per order) and advance
    //    the position ledger. Every event collects the total quantity, the
    //    average price and the position before its first and after its last
    //    execution, so several partial executions of one order produce ONE
    //    message.
    double&        TrackedPosition = sc.GetPersistentDouble(PERSISTENT_TRACKED_POSITION);
    const SCString LedgerSymbol    = sc.GetPersistentSCString(PERSISTENT_LEDGER_SYMBOL);

    std::vector<s_FillEvent> Events;

    for (int FillIndex = 0; FillIndex < NewFillCount; ++FillIndex)
    {
        const s_SCOrderFillData& Fill = NewFills[FillIndex];

        const double FillDateTime = Fill.FillDateTime.GetAsDouble();

        // Fills that are not newer than the last processed fill are history
        // that Sierra Chart has loaded asynchronously (e.g. after a chart
        // reload). They must not be reported a second time and must not be
        // applied to the ledger, which already contains them.
        if (FillDateTime <= LastFillDateTime)
            continue;

        LastFillDateTime = FillDateTime;

        // The event of this order, if it already executed in this update.
        int EventIndex = -1;
        for (size_t KnownIndex = 0; KnownIndex < Events.size(); ++KnownIndex)
        {
            if (Events[KnownIndex].OrderID == (uint64_t)Fill.InternalOrderID)
            {
                EventIndex = (int)KnownIndex;
                break;
            }
        }

        if (EventIndex < 0)
        {
            Events.push_back(s_FillEvent());
            EventIndex = (int)Events.size() - 1;

            s_FillEvent& NewEvent = Events[EventIndex];
            NewEvent.OrderID        = (uint64_t)Fill.InternalOrderID;
            NewEvent.Symbol         = Fill.Symbol;
            NewEvent.BuySell        = Fill.BuySell;
            NewEvent.PositionBefore = TrackedPosition;
        }

        s_FillEvent& Event = Events[EventIndex];

        double SignedQuantity = 0.0;
        const bool SignedKnown = GetSignedFillQuantity(Fill, SignedQuantity);

        // Only fills of the tracked symbol advance the ledger. Fills of another
        // symbol of the same trade account are reported without a position.
        if (SignedKnown && IsLedgerSymbol(Fill, LedgerSymbol))
            TrackedPosition += SignedQuantity;
        else
            Event.PositionKnown = false;

        Event.Quantity        += (double)Fill.Quantity;
        Event.QuantityPrice   += (double)Fill.Quantity * Fill.FillPrice;
        Event.LastFillDateTime = FillDateTime;
        Event.Symbol           = Fill.Symbol;
        Event.FillCount       += 1;
        Event.PositionAfter    = TrackedPosition;
    }

    if (Events.empty())
        return;

    const int EventCount = (int)Events.size();

    // 3) Classify the events and report them (chronological order).
    //
    //    The trade position is only used for the profit/loss fallback
    //    (LastTradeProfitLoss) and only when this update contains a single
    //    event, otherwise the value would be reported for several events.
    s_SCPositionData PositionData;
    const bool PositionDataValid = (sc.GetTradePosition(PositionData) > 0);

    SCString NotifyText;      // text for Telegram / e-mail
    SCString FirstEventText;
    int  NotifyCount = 0;
    bool ExitFillDetected = false;

    for (int EventIndex = 0; EventIndex < EventCount; ++EventIndex)
    {
        s_FillEvent& Event = Events[EventIndex];

        Event.Description = Event.PositionKnown
            ? DescribeFill(Event.PositionBefore, Event.PositionAfter)
            : s_FillDescription();

        // Safety net: when the Trades list knows the order as the exit order of
        // a closed trade, the event closed a position - even if the position
        // ledger comes to a different result. No position is shown in that
        // case, because the tracked position does not match the trade.
        if (Event.Description.IsEntry && !Event.Description.IsExit
            && IsExitOrderOfClosedTrade(sc, Event.OrderID))
        {
            Event.Description.Kind          = "EXIT";
            Event.Description.IsEntry       = false;
            Event.Description.IsExit        = true;
            Event.Description.IsPartial     = false;
            Event.Description.PositionKnown = false;
        }


        // Profit/loss and commissions for an exit event. The Message Log
        // entry for the exit contains them as well.
        if (Event.Description.IsExit || Event.Description.IsPartial)
        {
            ExitFillDetected = true;

            Event.PnL = GetExitPnL(sc, Event,
                                   (PositionDataValid && EventCount == 1) ? &PositionData : NULL,
                                   CommissionSettings);
            Event.PnLValid = true;
        }

        const SCString EventText = BuildEventText(sc, Event);

        // The Message Log always receives every new trade event.
        SCString LogText;
        LogText.Format("Reward/Risk Bracket Orders: %s", EventText.GetChars());
        AddLogMessage(sc, LogText, 0);

        if (!ShouldNotify(Event.Description, Settings))
            continue;

        if (NotifyCount == 0)
            FirstEventText = EventText;
        else
            NotifyText += "\n";

        NotifyText += EventText;
        ++NotifyCount;
    }

    // Schedule the chart image once per update that contains an exit fill. The
    // capture itself is done by ProcessPendingChartImage() after a short delay,
    // so the exit fill is already drawn on the chart.
    if (ExitFillDetected && Settings.SaveChartImage)
        ScheduleExitChartImage(sc);

    if (NotifyCount == 0)
        return;

    // sc.SetAlert() generates at most one alert per study call, therefore all
    // events of this update are combined into a single alert text.
    if (Settings.AlertNumber > 0)
    {
        SCString AlertText;
        if (NotifyCount > 1)
            AlertText.Format("[RR Bracket] %s (+ %d more)",
                             FirstEventText.GetChars(), NotifyCount - 1);
        else
            AlertText.Format("[RR Bracket] %s", FirstEventText.GetChars());

        sc.SetAlert(Settings.AlertNumber, sc.Index, AlertText);
    }

    if (Settings.SendTelegram
        && Settings.TelegramBotToken != NULL && Settings.TelegramBotToken[0] != '\0'
        && Settings.TelegramChatID != NULL && Settings.TelegramChatID[0] != '\0')
    {
        SCString TelegramText;
        TelegramText.Format("[RR Bracket] %s", NotifyText.GetChars());

        SendTelegramMessage(sc, Settings.TelegramBotToken,
                            Settings.TelegramChatID, TelegramText);
    }

    if (Settings.SendEmail
        && Settings.EmailAddress != NULL && Settings.EmailAddress[0] != '\0')
    {
        SCString EmailText;
        EmailText.Format("[RR Bracket] Order fill\n%s", NotifyText.GetChars());
        SendEmailNotification(sc, Settings.EmailAddress, EmailText);
    }
}

// ----------------------------------------------------------------------------
// Context menu helpers: action names and target-count variants.
// ----------------------------------------------------------------------------
static int BracketActionFromIndex(int ActionIndex)
{
    switch (ActionIndex)
    {
        case 0: return BRACKET_ACTION_BUY_LIMIT;
        case 1: return BRACKET_ACTION_BUY_STOP_LIMIT;
        case 2: return BRACKET_ACTION_SELL_LIMIT;
        case 3: return BRACKET_ACTION_SELL_STOP_LIMIT;
        default: return BRACKET_ACTION_NONE;
    }
}

static const char* BracketActionBaseMenuText(int Action)
{
    switch (Action)
    {
        case BRACKET_ACTION_BUY_LIMIT:       return "RR Auto Size: Buy Limit Bracket";
        case BRACKET_ACTION_BUY_STOP_LIMIT:  return "RR Auto Size: Buy Stop Limit Bracket";
        case BRACKET_ACTION_SELL_LIMIT:      return "RR Auto Size: Sell Limit Bracket";
        case BRACKET_ACTION_SELL_STOP_LIMIT: return "RR Auto Size: Sell Stop Limit Bracket";
        default:                             return "";
    }
}

static const char* BracketActionName(int Action)
{
    switch (Action)
    {
        case BRACKET_ACTION_BUY_LIMIT:       return "Buy Limit";
        case BRACKET_ACTION_BUY_STOP_LIMIT:  return "Buy Stop Limit";
        case BRACKET_ACTION_SELL_LIMIT:      return "Sell Limit";
        case BRACKET_ACTION_SELL_STOP_LIMIT: return "Sell Stop Limit";
        default:                             return "Unknown";
    }
}

static SCString BracketActionMenuText(int Action, int TargetCount)
{
    SCString Text;

    if (TargetCount <= 1)
        Text = BracketActionBaseMenuText(Action);
    else
        Text.Format("%s - %d Targets", BracketActionBaseMenuText(Action), TargetCount);

    return Text;
}

// Persistent menu ID for one action/target-count combination.
// Keys 1..4 are the existing 1-target entries; keys 20..31 are the variants.
static int& GetBracketMenuID(SCStudyInterfaceRef sc, int ActionIndex, int TargetCount)
{
    if (TargetCount <= 1)
        return sc.GetPersistentInt(PERSISTENT_MENU_BUY_LIMIT + ActionIndex);

    return sc.GetPersistentInt(PERSISTENT_MENU_VARIANT_BASE
                               + ActionIndex * MAX_ADDITIONAL_TARGETS
                               + (TargetCount - 2));
}

// ----------------------------------------------------------------------------
// Parses one decimal number with a '.' decimal separator. This is deliberately
// locale independent: strtod() would treat a comma as the decimal separator on
// a German Windows installation, which conflicts with the comma that separates
// the target percentages.
// ----------------------------------------------------------------------------
static bool ParsePercentageNumber(const char*& Cursor, double& Value)
{
    const char* P = Cursor;

    while (*P == ' ' || *P == '\t' || *P == '\r' || *P == '\n')
        ++P;

    bool Negative = false;
    if (*P == '+')
    {
        ++P;
    }
    else if (*P == '-')
    {
        Negative = true;
        ++P;
    }

    bool HasDigits = false;
    double IntegerPart = 0.0;

    while (*P >= '0' && *P <= '9')
    {
        IntegerPart = IntegerPart * 10.0 + (*P - '0');
        HasDigits = true;
        ++P;

        if (IntegerPart > 1.0e12)
            return false;
    }

    double FractionPart = 0.0;
    double FractionScale = 1.0;

    if (*P == '.')
    {
        ++P;

        if (*P < '0' || *P > '9')
            return false;

        while (*P >= '0' && *P <= '9')
        {
            FractionPart = FractionPart * 10.0 + (*P - '0');
            FractionScale *= 10.0;
            HasDigits = true;
            ++P;
        }
    }

    if (!HasDigits)
        return false;

    Value = IntegerPart + FractionPart / FractionScale;
    if (Negative)
        Value = -Value;

    Cursor = P;
    return true;
}

// ----------------------------------------------------------------------------
// Parses the additional-target percentages ("50,75" or "80,120,150").
// Returns 0..MAX_ADDITIONAL_TARGETS or -1 on error.
// ----------------------------------------------------------------------------
static int ParseAdditionalTargets(const char* Text, double* Percentages,
                                  int MaxCount, char* ErrorText, int ErrorTextSize)
{
    if (ErrorText != NULL && ErrorTextSize > 0)
        ErrorText[0] = '\0';

    if (Text == NULL)
        return 0;

    const char* Cursor = Text;
    int Count = 0;

    while (*Cursor != '\0')
    {
        while (*Cursor == ' ' || *Cursor == '\t' || *Cursor == '\r' || *Cursor == '\n')
            ++Cursor;

        if (*Cursor == '\0')
            break;

        double Value = 0.0;
        if (!ParsePercentageNumber(Cursor, Value))
        {
            if (ErrorText != NULL && ErrorTextSize > 0)
                snprintf(ErrorText, ErrorTextSize, "invalid number near '%s'.", Cursor);
            return -1;
        }

        if (!(Value > 0.0) || Value > 1000000000.0)
        {
            if (ErrorText != NULL && ErrorTextSize > 0)
                snprintf(ErrorText, ErrorTextSize, "value %.4f must be greater than 0.", Value);
            return -1;
        }

        if (fabs(Value - 100.0) < 1.0e-9)
        {
            if (ErrorText != NULL && ErrorTextSize > 0)
                snprintf(ErrorText, ErrorTextSize, "100 is the RR target itself; use a value below or above 100.");
            return -1;
        }

        if (Count >= MaxCount)
        {
            if (ErrorText != NULL && ErrorTextSize > 0)
                snprintf(ErrorText, ErrorTextSize, "too many values (maximum %d).", MaxCount);
            return -1;
        }

        Percentages[Count++] = Value;

        while (*Cursor == ' ' || *Cursor == '\t' || *Cursor == '\r' || *Cursor == '\n')
            ++Cursor;

        if (*Cursor == ',')
        {
            ++Cursor;
            continue;
        }

        if (*Cursor == '\0')
            break;

        if (ErrorText != NULL && ErrorTextSize > 0)
            snprintf(ErrorText, ErrorTextSize, "use a comma between values.");
        return -1;
    }

    return Count;
}

// Sorts the percentages ascending (nearest additional target first).
static void SortPercentages(double* Values, int Count)
{
    for (int i = 1; i < Count; ++i)
    {
        const double Key = Values[i];
        int j = i - 1;

        while (j >= 0 && Values[j] > Key)
        {
            Values[j + 1] = Values[j];
            --j;
        }

        Values[j + 1] = Key;
    }
}

// ----------------------------------------------------------------------------
// One target of the bracket order.
// ----------------------------------------------------------------------------
struct s_TargetLevel
{
    double Price;
    double Percentage;   // 100 = the Reward/Risk tool's own target
};

// ----------------------------------------------------------------------------
// Builds and validates the target prices:
//   - the Reward/Risk target (100 %)
//   - the first (RequestedTargetCount - 1) additional percentages
// The result is sorted by distance from the entry (nearest target first).
// Returns the number of levels or 0 on error.
// ----------------------------------------------------------------------------
static int BuildTargetLevels(SCStudyInterfaceRef sc,
                             double EntryPrice, double RRTargetPrice,
                             bool IsBuy, double TickSizeForTrade,
                             int RequestedTargetCount,
                             const double* AdditionalPercentages,
                             int AdditionalPercentageCount,
                             s_TargetLevel* Levels, int MaxLevels,
                             char* ErrorText, int ErrorTextSize)
{
    if (ErrorText != NULL && ErrorTextSize > 0)
        ErrorText[0] = '\0';

    if (RequestedTargetCount < 1 || RequestedTargetCount > MaxLevels)
    {
        if (ErrorText != NULL && ErrorTextSize > 0)
            snprintf(ErrorText, ErrorTextSize, "invalid target count %d.", RequestedTargetCount);
        return 0;
    }

    const int ExtraCount = RequestedTargetCount - 1;
    if (ExtraCount > AdditionalPercentageCount)
    {
        if (ErrorText != NULL && ErrorTextSize > 0)
            snprintf(ErrorText, ErrorTextSize,
                     "%d targets need %d additional percentages, but only %d are defined.",
                     RequestedTargetCount, ExtraCount, AdditionalPercentageCount);
        return 0;
    }

    const double RRDistance = fabs(RRTargetPrice - EntryPrice);
    int Count = 0;

    Levels[Count].Price      = RRTargetPrice;
    Levels[Count].Percentage = 100.0;
    ++Count;

    for (int i = 0; i < ExtraCount; ++i)
    {
        const double Percentage = AdditionalPercentages[i];
        double Price = EntryPrice + (IsBuy ? 1.0 : -1.0) * RRDistance * (Percentage / 100.0);

        if (TickSizeForTrade > 0.0)
            Price = sc.RoundToTickSize(Price, TickSizeForTrade);

        Levels[Count].Price      = Price;
        Levels[Count].Percentage = Percentage;
        ++Count;
    }

    // Sort by distance from the entry (nearest target first).
    for (int i = 1; i < Count; ++i)
    {
        const s_TargetLevel Key = Levels[i];
        int j = i - 1;

        while (j >= 0
               && fabs(Levels[j].Price - EntryPrice) > fabs(Key.Price - EntryPrice))
        {
            Levels[j + 1] = Levels[j];
            --j;
        }

        Levels[j + 1] = Key;
    }

    const double Epsilon = (TickSizeForTrade > 0.0) ? TickSizeForTrade * 1.0e-9 : 0.0;

    for (int i = 0; i < Count; ++i)
    {
        const double Distance = fabs(Levels[i].Price - EntryPrice);

        if (IsBuy && Levels[i].Price <= EntryPrice)
        {
            if (ErrorText != NULL && ErrorTextSize > 0)
                snprintf(ErrorText, ErrorTextSize,
                         "target %d (%.2f%%): price %.5f is not above the entry.",
                         i + 1, Levels[i].Percentage, Levels[i].Price);
            return 0;
        }

        if (!IsBuy && Levels[i].Price >= EntryPrice)
        {
            if (ErrorText != NULL && ErrorTextSize > 0)
                snprintf(ErrorText, ErrorTextSize,
                         "target %d (%.2f%%): price %.5f is not below the entry.",
                         i + 1, Levels[i].Percentage, Levels[i].Price);
            return 0;
        }

        if (TickSizeForTrade > 0.0 && Distance < TickSizeForTrade - Epsilon)
        {
            if (ErrorText != NULL && ErrorTextSize > 0)
                snprintf(ErrorText, ErrorTextSize,
                         "target %d (%.2f%%): price %.5f is less than one tick from the entry.",
                         i + 1, Levels[i].Percentage, Levels[i].Price);
            return 0;
        }

        if (TickSizeForTrade <= 0.0 && Distance <= 0.0)
        {
            if (ErrorText != NULL && ErrorTextSize > 0)
                snprintf(ErrorText, ErrorTextSize,
                         "target %d (%.2f%%): price %.5f equals the entry.",
                         i + 1, Levels[i].Percentage, Levels[i].Price);
            return 0;
        }
    }

    for (int i = 1; i < Count; ++i)
    {
        bool TooClose = false;

        if (TickSizeForTrade > 0.0)
        {
            if (IsBuy)
                TooClose = (Levels[i].Price < Levels[i - 1].Price + TickSizeForTrade - Epsilon);
            else
                TooClose = (Levels[i].Price > Levels[i - 1].Price - TickSizeForTrade + Epsilon);
        }
        else
        {
            if (IsBuy)
                TooClose = (Levels[i].Price <= Levels[i - 1].Price);
            else
                TooClose = (Levels[i].Price >= Levels[i - 1].Price);
        }

        if (TooClose)
        {
            if (ErrorText != NULL && ErrorTextSize > 0)
                snprintf(ErrorText, ErrorTextSize,
                         "target %d (%.2f%%) at %.5f is not at least one tick beyond target %d (%.2f%%) at %.5f.",
                         i + 1, Levels[i].Percentage, Levels[i].Price,
                         i, Levels[i - 1].Percentage, Levels[i - 1].Price);
            return 0;
        }
    }

    return Count;
}

// ----------------------------------------------------------------------------
// Splits the position size as evenly as possible across the targets.
// The remainder goes to the nearest targets (index 0 first).
// ----------------------------------------------------------------------------
static void SplitQuantityAcrossTargets(int Quantity, int TargetCount, int* Quantities)
{
    if (TargetCount <= 0)
        return;

    const int Base = Quantity / TargetCount;
    const int Remainder = Quantity % TargetCount;

    for (int i = 0; i < TargetCount; ++i)
        Quantities[i] = Base + (i < Remainder ? 1 : 0);
}

// ----------------------------------------------------------------------------
// Builds the bracket order and sends it.
//   Action: see BracketAction
//   RequestedTargetCount: 1 (RR target only) .. 4
// ----------------------------------------------------------------------------
static void SubmitBracketOrder(SCStudyInterfaceRef sc, int Action,
                               const s_BracketOrderSettings& Settings,
                               const s_CommissionSettings& CommissionSettings,
                               int RequestedTargetCount)
{
    // 1) Read Entry / Stop / Target from the Reward/Risk tool.
    s_UseTool Tool;
    if (!GetRewardRiskTool(sc, Tool))
    {
        AddLogMessage(sc, "Reward/Risk Bracket Orders: No Reward/Risk tool found on the chart.", 1);
        return;
    }

    float EntryPrice  = Tool.EndValue;    // Entry
    float StopPrice   = Tool.BeginValue;  // Stop Loss
    float TargetPrice = Tool.ThirdValue;  // Target

    bool IsBuy = (Action == BRACKET_ACTION_BUY_LIMIT
                  || Action == BRACKET_ACTION_BUY_STOP_LIMIT);

    // 2) Check direction/geometry.
    if (IsBuy)
    {
        if (!(StopPrice < EntryPrice && TargetPrice > EntryPrice))
        {
            AddLogMessage(sc, "Reward/Risk Bracket Orders: For a BUY, Stop < Entry < Target must hold. Check the drawing.", 1);
            return;
        }
    }
    else
    {
        if (!(StopPrice > EntryPrice && TargetPrice < EntryPrice))
        {
            AddLogMessage(sc, "Reward/Risk Bracket Orders: For a SELL, Target < Entry < Stop must hold. Check the drawing.", 1);
            return;
        }
    }

    // 3) Calculate the position size from the maximum loss. The maximum loss
    //    covers the price risk and the round turn commission per contract
    //    (the commission of both the entry and the exit).
    //    Important: use the tick size and currency value per tick of the
    //    TRADED symbol (cross-trading, e.g. Chart ES / Trade MES).
    SCString TradeSymbol;
    double TickSizeForTrade = 0.0;
    double CurrencyValuePerTickForTrade = 0.0;
    GetTradeSymbolSettings(sc, TradeSymbol, TickSizeForTrade, CurrencyValuePerTickForTrade);

    const double RiskPerUnitInPrice = fabs((double)EntryPrice - (double)StopPrice);

    double PriceRiskPerUnitInCurrency = 0.0;
    if (TickSizeForTrade > 0.0)
        PriceRiskPerUnitInCurrency = (RiskPerUnitInPrice / TickSizeForTrade) * CurrencyValuePerTickForTrade;
    else
        PriceRiskPerUnitInCurrency = RiskPerUnitInPrice; // Fallback: 1 currency unit per price unit

    if (PriceRiskPerUnitInCurrency <= 0.0)
    {
        AddLogMessage(sc, "Reward/Risk Bracket Orders: Price risk per unit is 0. Check stop loss and entry.", 1);
        return;
    }

    const double RoundTurnCommissionPerContract =
        GetRoundTurnCommissionPerContract(sc, CommissionSettings);
    const double TotalRiskPerUnitInCurrency =
        PriceRiskPerUnitInCurrency + RoundTurnCommissionPerContract;

    const double RawQuantity = (double)Settings.MaxLoss / TotalRiskPerUnitInCurrency;
    int Quantity = 0;
    if (Settings.RoundDown)
        Quantity = (int)floor(RawQuantity);
    else
        Quantity = (int)floor(RawQuantity + 0.5);

    if (Quantity < 1)
    {
        SCString Message;
        Message.Format("Reward/Risk Bracket Orders: Calculated quantity is less than 1 (%.3f). Risk per contract is %.2f (price risk %.2f + round turn commission %.2f). Increase the maximum loss or reduce the stop/entry risk or commission.",
                       RawQuantity, TotalRiskPerUnitInCurrency,
                       PriceRiskPerUnitInCurrency, RoundTurnCommissionPerContract);
        AddLogMessage(sc, Message, 1);
        return;
    }

    // Maximum value for the position size (0 = no limit).
    bool QuantityCapped = false;
    if (Settings.MaxQuantity > 0 && Quantity > Settings.MaxQuantity)
    {
        Quantity = Settings.MaxQuantity;
        QuantityCapped = true;
    }

    // 4) Build the targets. The Reward/Risk target is always target 100 %.
    //    Additional targets are percentages of the RR target distance.
    double AdditionalPercentages[MAX_ADDITIONAL_TARGETS];
    int AdditionalCount = 0;
    char ErrorText[256];

    if (RequestedTargetCount > 1)
    {
        const int ParsedCount = ParseAdditionalTargets(Settings.AdditionalTargetsText,
                                                       AdditionalPercentages,
                                                       MAX_ADDITIONAL_TARGETS,
                                                       ErrorText, sizeof(ErrorText));
        if (ParsedCount < 0)
        {
            SCString Message;
            Message.Format("Reward/Risk Bracket Orders: Additional targets: %s", ErrorText);
            AddLogMessage(sc, Message, 1);
            return;
        }

        AdditionalCount = ParsedCount;
        SortPercentages(AdditionalPercentages, AdditionalCount);

        if (AdditionalCount < RequestedTargetCount - 1)
        {
            SCString Message;
            Message.Format("Reward/Risk Bracket Orders: %d targets requested, but only %d additional target percentage(s) are defined.",
                           RequestedTargetCount, AdditionalCount);
            AddLogMessage(sc, Message, 1);
            return;
        }
    }

    s_TargetLevel Levels[MAX_TARGETS];
    const int LevelCount = BuildTargetLevels(sc,
                                             (double)EntryPrice, (double)TargetPrice,
                                             IsBuy, TickSizeForTrade,
                                             RequestedTargetCount,
                                             AdditionalPercentages, AdditionalCount,
                                             Levels, MAX_TARGETS,
                                             ErrorText, sizeof(ErrorText));
    if (LevelCount <= 0)
    {
        SCString Message;
        Message.Format("Reward/Risk Bracket Orders: %s", ErrorText);
        AddLogMessage(sc, Message, 1);
        return;
    }

    // If there are fewer contracts than targets, use the nearest targets only.
    int TargetCount = LevelCount;
    if (TargetCount > Quantity)
    {
        SCString Message;
        Message.Format("Reward/Risk Bracket Orders: %d targets requested, but only %d contract(s) are available; using the %d nearest target(s).",
                       LevelCount, Quantity, Quantity);
        AddLogMessage(sc, Message, 0);
        TargetCount = Quantity;
    }

    int TargetQuantities[MAX_TARGETS];
    SplitQuantityAcrossTargets(Quantity, TargetCount, TargetQuantities);

    // 5) Assemble the order.
    s_SCNewOrder NewOrder;
    NewOrder.OrderQuantity = Quantity;   // s_SCNewOrder::OrderQuantity is a double
    NewOrder.TimeInForce   = (Settings.TimeInForceIndex == 0) ? SCT_TIF_DAY : SCT_TIF_GOOD_TILL_CANCELED;

    if (Settings.TradeAccount != NULL && Settings.TradeAccount[0] != '\0')
        NewOrder.TradeAccount = Settings.TradeAccount;

    // Entry order type.
    switch (Action)
    {
        case BRACKET_ACTION_BUY_LIMIT:
            NewOrder.OrderType = SCT_ORDERTYPE_LIMIT;
            NewOrder.Price1 = EntryPrice;
            break;

        case BRACKET_ACTION_BUY_STOP_LIMIT:
            NewOrder.OrderType = SCT_ORDERTYPE_STOP_LIMIT;
            NewOrder.Price1 = EntryPrice;                                          // Stop (trigger)
            NewOrder.Price2 = EntryPrice + Settings.StopLimitOffsetTicks * TickSizeForTrade; // Limit
            break;

        case BRACKET_ACTION_SELL_LIMIT:
            NewOrder.OrderType = SCT_ORDERTYPE_LIMIT;
            NewOrder.Price1 = EntryPrice;
            break;

        case BRACKET_ACTION_SELL_STOP_LIMIT:
            NewOrder.OrderType = SCT_ORDERTYPE_STOP_LIMIT;
            NewOrder.Price1 = EntryPrice;                                          // Stop (trigger)
            NewOrder.Price2 = EntryPrice - Settings.StopLimitOffsetTicks * TickSizeForTrade; // Limit
            break;

        default:
            return;
    }

    // Bracket: one common stop and up to four targets.
    if (TargetCount == 1)
    {
        NewOrder.Stop1Price               = StopPrice;
        NewOrder.Target1Price             = Levels[0].Price;
        NewOrder.AttachedOrderStop1Type   = SCT_ORDERTYPE_STOP;   // Standard, set for clarity
        NewOrder.AttachedOrderTarget1Type = SCT_ORDERTYPE_LIMIT;  // Standard, set for clarity
    }
    else
    {
        NewOrder.StopAllPrice             = StopPrice;
        NewOrder.AttachedOrderStopAllType = SCT_ORDERTYPE_STOP;

        for (int i = 0; i < TargetCount; ++i)
        {
            switch (i)
            {
                case 0:
                    NewOrder.Target1Price             = Levels[i].Price;
                    NewOrder.OCOGroup1Quantity        = TargetQuantities[i];
                    NewOrder.AttachedOrderTarget1Type = SCT_ORDERTYPE_LIMIT;
                    break;

                case 1:
                    NewOrder.Target2Price             = Levels[i].Price;
                    NewOrder.OCOGroup2Quantity        = TargetQuantities[i];
                    NewOrder.AttachedOrderTarget2Type = SCT_ORDERTYPE_LIMIT;
                    break;

                case 2:
                    NewOrder.Target3Price             = Levels[i].Price;
                    NewOrder.OCOGroup3Quantity        = TargetQuantities[i];
                    NewOrder.AttachedOrderTarget3Type = SCT_ORDERTYPE_LIMIT;
                    break;

                case 3:
                    NewOrder.Target4Price             = Levels[i].Price;
                    NewOrder.OCOGroup4Quantity        = TargetQuantities[i];
                    NewOrder.AttachedOrderTarget4Type = SCT_ORDERTYPE_LIMIT;
                    break;

                default:
                    break;
            }
        }
    }

    // 6) Submit. The executed fills are detected later through the order fill
    //    list (see ProcessOrderFills()); no order ID has to be remembered.
    int Result = 0;
    if (IsBuy)
        Result = sc.BuyEntry(NewOrder);
    else
        Result = sc.SellEntry(NewOrder);

    if (Result > 0)
    {
        const char* ActionName = BracketActionName(Action);

        SCString Message;

        if (RequestedTargetCount <= 1)
        {
            Message.Format("Reward/Risk Bracket Orders: %s | Symbol=%s | Quantity=%d%s | Entry=%.5f | Stop=%.5f | Target=%.5f | Price Risk/Contract=%.2f | Round Turn/Contract=%.2f | Risk/Contract=%.2f | Max. Loss=%.2f",
                           ActionName, TradeSymbol.GetChars(), Quantity,
                           QuantityCapped ? " (capped)" : "",
                           EntryPrice, StopPrice, TargetPrice,
                           PriceRiskPerUnitInCurrency, RoundTurnCommissionPerContract,
                           TotalRiskPerUnitInCurrency, Settings.MaxLoss);
        }
        else
        {
            SCString TargetList;

            for (int i = 0; i < TargetCount; ++i)
            {
                SCString Part;
                Part.Format("%s%d:%.2f%% @ %.5f/%d",
                            (i == 0) ? "" : ", ",
                            i + 1, Levels[i].Percentage, Levels[i].Price,
                            TargetQuantities[i]);
                TargetList += Part;
            }

            Message.Format("Reward/Risk Bracket Orders: %s | Symbol=%s | Quantity=%d%s | Entry=%.5f | Stop=%.5f | Targets=%s | Price Risk/Contract=%.2f | Round Turn/Contract=%.2f | Risk/Contract=%.2f | Max. Loss=%.2f",
                           ActionName, TradeSymbol.GetChars(), Quantity,
                           QuantityCapped ? " (capped)" : "",
                           EntryPrice, StopPrice, TargetList.GetChars(),
                           PriceRiskPerUnitInCurrency, RoundTurnCommissionPerContract,
                           TotalRiskPerUnitInCurrency, Settings.MaxLoss);
        }

        AddLogMessage(sc, Message, 1);
    }
    else
    {
        const char* ErrorText = sc.GetTradingErrorTextMessage(Result);

        SCString Message;
        Message.Format("Reward/Risk Bracket Orders: Order ignored (Code %d): %s",
                       Result, (ErrorText != NULL) ? ErrorText : "Unknown error");
        AddLogMessage(sc, Message, 1);
    }
}

// ----------------------------------------------------------------------------
// Study function
// ----------------------------------------------------------------------------
SCSFExport scsf_RewardRiskBracketOrders(SCStudyInterfaceRef sc)
{
    SCInputRef Input_MaxLoss              = sc.Input[0];
    SCInputRef Input_TradeAccount         = sc.Input[1];
    SCInputRef Input_TimeInForce          = sc.Input[2];
    SCInputRef Input_SendToTradeService   = sc.Input[3];
    SCInputRef Input_RoundDown            = sc.Input[4];
    SCInputRef Input_StopLimitOffsetTicks = sc.Input[5];
    SCInputRef Input_MaxQuantity          = sc.Input[6];
    SCInputRef Input_SendTelegram         = sc.Input[7];
    SCInputRef Input_TelegramBotToken     = sc.Input[8];
    SCInputRef Input_TelegramChatID       = sc.Input[9];
    SCInputRef Input_NotifyEntryFill      = sc.Input[10];
    SCInputRef Input_NotifyExitFill       = sc.Input[11];
    SCInputRef Input_NotifyPartialFill    = sc.Input[12];
    SCInputRef Input_AlertNumber          = sc.Input[13];
    SCInputRef Input_SendEmail            = sc.Input[14];
    SCInputRef Input_EmailAddress         = sc.Input[15];
    SCInputRef Input_SaveChartImage       = sc.Input[16];
    SCInputRef Input_ImageIncludeOverlays = sc.Input[17];
    SCInputRef Input_ChartImageFolder     = sc.Input[18];
    SCInputRef Input_AdditionalTargets    = sc.Input[19];
    SCInputRef Input_CommissionSource     = sc.Input[20];
    SCInputRef Input_CommissionRoundTurn  = sc.Input[21];

    if (sc.SetDefaults)
    {
        sc.GraphName = "Reward/Risk Bracket Orders";

        sc.StudyDescription =
            "Reads the Reward/Risk tool from Sierra Chart and derives the stop loss, "
            "entry and target from it. Additional targets can be defined as comma "
            "separated percentages of the Reward/Risk target distance (e.g. 50,75). "
            "As long as a Reward/Risk tool is active on the chart, the entries Buy Limit, "
            "Buy Stop Limit, Sell Limit and Sell Stop Limit appear in the context menu, "
            "with additional entries for 2, 3 and 4 targets when the percentage input "
            "supports them. On click, the position size is calculated from the "
            "Maximum Loss and the total risk per contract (price risk plus round "
            "turn commission), distributed across the targets and the trade is sent "
            "as a bracket order. The commission can be configured in the study or "
            "taken from Sierra Chart. Executed fills are reported in the Message "
            "Log and can additionally trigger an alert, a Telegram message and an "
            "e-mail. For exits the realized profit/loss, the commissions and the net "
            "result are included and a chart image can be saved to a file.";

        sc.AutoLoop    = 1;
        sc.GraphRegion = 0;

        // Important: Sierra Chart limits the maximum position size for auto
        // trading to 1 contract by default (sc.MaximumPositionAllowed = 1).
        // A large default value prevents larger orders from being rejected.
        sc.MaximumPositionAllowed = 1000000;

        // Required so that Sierra Chart maintains the trade statistics and
        // the order fill list (sc.GetOrderFillArraySize() /
        // sc.GetOrderFillEntry()) for this study.
        sc.MaintainTradeStatisticsAndTradesData = 1;

        Input_MaxLoss.Name = "Maximum Loss (Currency)";
        Input_MaxLoss.SetFloat(500.0f);
        Input_MaxLoss.SetFloatLimits(0.01f, 1000000000.0f);

        Input_TradeAccount.Name = "Trade Account (blank = chart account)";
        Input_TradeAccount.SetString("");

        Input_TimeInForce.Name = "Time In Force";
        Input_TimeInForce.SetCustomInputStrings("Day;Good Till Canceled");
        Input_TimeInForce.SetCustomInputIndex(1);

        Input_SendToTradeService.Name = "Send Orders To Trade Service";
        Input_SendToTradeService.SetYesNo(0);

        Input_RoundDown.Name = "Round Quantity Down";
        Input_RoundDown.SetYesNo(1);

        Input_StopLimitOffsetTicks.Name = "Stop Limit Offset (Ticks)";
        Input_StopLimitOffsetTicks.SetInt(0);
        Input_StopLimitOffsetTicks.SetIntLimits(0, 100000);

        Input_MaxQuantity.Name = "Maximum Position Size (0 = unlimited)";
        Input_MaxQuantity.SetInt(0);
        Input_MaxQuantity.SetIntLimits(0, 1000000);

        Input_SendTelegram.Name = "Send Telegram Notifications";
        Input_SendTelegram.SetYesNo(0);

        Input_TelegramBotToken.Name = "Telegram Bot Token";
        Input_TelegramBotToken.SetString("");

        Input_TelegramChatID.Name = "Telegram Chat ID";
        Input_TelegramChatID.SetString("");

        Input_NotifyEntryFill.Name = "Notify on Entry Fill";
        Input_NotifyEntryFill.SetYesNo(1);

        Input_NotifyExitFill.Name = "Notify on Exit Fill";
        Input_NotifyExitFill.SetYesNo(1);

        Input_NotifyPartialFill.Name = "Notify on Partial Fill";
        Input_NotifyPartialFill.SetYesNo(0);

        Input_AlertNumber.Name = "Alert Sound Number (0 = no alert)";
        Input_AlertNumber.SetInt(1);
        Input_AlertNumber.SetIntLimits(0, 150);

        Input_SendEmail.Name = "Send E-mail Notifications";
        Input_SendEmail.SetYesNo(0);

        Input_EmailAddress.Name = "E-mail Address";
        Input_EmailAddress.SetString("");

        Input_SaveChartImage.Name = "Save Chart Image on Exit";
        Input_SaveChartImage.SetYesNo(0);

        Input_ImageIncludeOverlays.Name = "Chart Image Include Overlays";
        Input_ImageIncludeOverlays.SetYesNo(0);

        Input_ChartImageFolder.Name = "Chart Image Folder (blank = automatic)";
        Input_ChartImageFolder.SetString("");

        Input_AdditionalTargets.Name = "Additional Targets (% of RR Target, comma sep., max 3)";
        Input_AdditionalTargets.SetString("");

        Input_CommissionSource.Name = "Commission Source";
        Input_CommissionSource.SetCustomInputStrings("Sierra Chart;Study Inputs");
        Input_CommissionSource.SetCustomInputIndex(0);

        Input_CommissionRoundTurn.Name = "Commission per Contract (Round Turn)";
        Input_CommissionRoundTurn.SetFloat(0.0f);
        Input_CommissionRoundTurn.SetFloatLimits(0.0f, 1000000000.0f);

        return;
    }

    // Commission source and round turn value used for position sizing and for
    // the profit/loss reported on exits.
    s_CommissionSettings CommissionSettings;
    CommissionSettings.Source = Input_CommissionSource.GetIndex();
    CommissionSettings.RoundTurnPerContract = (double)Input_CommissionRoundTurn.GetFloat();

    // Trading behavior.
    sc.AllowOnlyOneTradePerBar = 0;
    sc.SendOrdersToTradeService = Input_SendToTradeService.GetYesNo();

    // Maximum allowed position size. The default is 1 contract. We tie it to
    // the "Maximum Position Size" input (0 = unlimited -> large value) so that
    // larger position sizes can also be traded.
    int MaxQuantitySetting = Input_MaxQuantity.GetInt();
    sc.MaximumPositionAllowed = (MaxQuantitySetting > 0) ? MaxQuantitySetting : 1000000;

    // Persistent menu IDs (per chart/study instance).
    int& WasRewardRiskPresent  = sc.GetPersistentInt(PERSISTENT_REWARD_RISK_PRESENT);
    int& LastTargetMenuState   = sc.GetPersistentInt(PERSISTENT_MENU_TARGET_STATE);
    int& TargetMenuErrorLogged = sc.GetPersistentInt(PERSISTENT_MENU_TARGET_ERROR);
    int& MenuAddFailed         = sc.GetPersistentInt(PERSISTENT_MENU_ADD_FAILED);

    // Add all context menu entries once: 4 actions x 4 target counts.
    // The 1-target entries use the existing keys 1..4; the variants use 20..31.
    bool AddedAnyMenu = false;
    for (int ActionIndex = 0; ActionIndex < 4; ++ActionIndex)
    {
        const int Action = BracketActionFromIndex(ActionIndex);

        for (int TargetCount = 1; TargetCount <= MAX_TARGETS; ++TargetCount)
        {
            int& MenuID = GetBracketMenuID(sc, ActionIndex, TargetCount);

            if (MenuID <= 0)
            {
                SCString Text = BracketActionMenuText(Action, TargetCount);
                MenuID = sc.AddACSChartShortcutMenuItem(sc.ChartNumber, Text.GetChars());

                if (MenuID < 0)
                {
                    if (MenuAddFailed == 0)
                    {
                        AddLogMessage(sc, "Reward/Risk Bracket Orders: Could not add all context menu entries. The maximum number of menu items may have been reached.", 1);
                        MenuAddFailed = 1;
                    }
                }
                else
                {
                    AddedAnyMenu = true;

                    // Variants start hidden; the visibility is set below.
                    if (TargetCount > 1)
                        sc.SetACSChartShortcutMenuItemDisplayed(sc.ChartNumber, MenuID, 0);
                }
            }
        }
    }

    // Force the first visibility update after adding new items.
    if (AddedAnyMenu)
    {
        WasRewardRiskPresent = -1;
        LastTargetMenuState = -99;
    }

    // Remove the menu entries again when the study is removed.
    if (sc.LastCallToFunction)
    {
        for (int ActionIndex = 0; ActionIndex < 4; ++ActionIndex)
        {
            for (int TargetCount = 1; TargetCount <= MAX_TARGETS; ++TargetCount)
            {
                int& MenuID = GetBracketMenuID(sc, ActionIndex, TargetCount);
                if (MenuID > 0)
                    sc.RemoveACSChartShortcutMenuItem(sc.ChartNumber, MenuID);
            }
        }

        return;
    }

    // Show/hide the menu entries only on the last bar (once per chart update)
    // and only when the state has changed.
    if (sc.Index == sc.ArraySize - 1)
    {
        s_UseTool ProbeTool;
        bool HasRewardRiskTool =
            (sc.GetUserDrawnChartDrawing(sc.ChartNumber, DRAWING_REWARD_RISK, ProbeTool, 0) != 0);

        double AdditionalPercentages[MAX_ADDITIONAL_TARGETS];
        char ParseError[256];
        const int ParsedCount = ParseAdditionalTargets(Input_AdditionalTargets.GetString(),
                                                       AdditionalPercentages,
                                                       MAX_ADDITIONAL_TARGETS,
                                                       ParseError, sizeof(ParseError));
        const bool ParsedValid = (ParsedCount >= 0);
        const int ValidAdditionalCount = ParsedValid ? ParsedCount : 0;
        const int MenuState = ParsedValid ? ValidAdditionalCount : -1;

        if (!ParsedValid && TargetMenuErrorLogged == 0)
        {
            SCString Message;
            Message.Format("Reward/Risk Bracket Orders: Additional targets: %s", ParseError);
            AddLogMessage(sc, Message, 0);
            TargetMenuErrorLogged = 1;
        }
        else if (ParsedValid)
        {
            TargetMenuErrorLogged = 0;
        }

        int PresentNow = HasRewardRiskTool ? 1 : 0;
        if (PresentNow != WasRewardRiskPresent || MenuState != LastTargetMenuState)
        {
            for (int ActionIndex = 0; ActionIndex < 4; ++ActionIndex)
            {
                for (int TargetCount = 1; TargetCount <= MAX_TARGETS; ++TargetCount)
                {
                    const bool Show = HasRewardRiskTool
                        && (TargetCount == 1
                            || (ParsedValid && ValidAdditionalCount >= TargetCount - 1));

                    int& MenuID = GetBracketMenuID(sc, ActionIndex, TargetCount);
                    if (MenuID > 0)
                        sc.SetACSChartShortcutMenuItemDisplayed(sc.ChartNumber, MenuID, Show ? 1 : 0);
                }
            }

            WasRewardRiskPresent = PresentNow;
            LastTargetMenuState = MenuState;
        }

        // Report newly executed order fills.
        s_FillNotificationSettings FillSettings;
        FillSettings.NotifyEntry      = Input_NotifyEntryFill.GetYesNo();
        FillSettings.NotifyExit       = Input_NotifyExitFill.GetYesNo();
        FillSettings.NotifyPartial    = Input_NotifyPartialFill.GetYesNo();
        FillSettings.AlertNumber      = Input_AlertNumber.GetInt();
        FillSettings.SendTelegram     = Input_SendTelegram.GetYesNo();
        FillSettings.TelegramBotToken = Input_TelegramBotToken.GetString();
        FillSettings.TelegramChatID   = Input_TelegramChatID.GetString();
        FillSettings.SendEmail        = Input_SendEmail.GetYesNo();
        FillSettings.EmailAddress     = Input_EmailAddress.GetString();
        FillSettings.SaveChartImage   = Input_SaveChartImage.GetYesNo();
        FillSettings.IncludeOverlays  = Input_ImageIncludeOverlays.GetYesNo();
        FillSettings.ChartImageFolder = Input_ChartImageFolder.GetString();

        ProcessOrderFills(sc, FillSettings, CommissionSettings);

        // The chart image of an exit fill is taken on a later update, so the
        // exit is already visible on the chart. This also runs when no fills
        // are reported (the pending capture simply continues).
        if (FillSettings.SaveChartImage)
            ProcessPendingChartImage(sc, FillSettings);
        else
            CancelPendingChartImage(sc);
    }

    // Handle a click on a context menu entry.
    if (sc.MenuEventID != 0)
    {
        int Action = BRACKET_ACTION_NONE;
        int RequestedTargetCount = 0;

        for (int ActionIndex = 0;
             ActionIndex < 4 && Action == BRACKET_ACTION_NONE;
             ++ActionIndex)
        {
            for (int TargetCount = 1; TargetCount <= MAX_TARGETS; ++TargetCount)
            {
                int& MenuID = GetBracketMenuID(sc, ActionIndex, TargetCount);

                if (MenuID > 0 && sc.MenuEventID == MenuID)
                {
                    Action = BracketActionFromIndex(ActionIndex);
                    RequestedTargetCount = TargetCount;
                    break;
                }
            }
        }

        if (Action != BRACKET_ACTION_NONE)
        {
            s_BracketOrderSettings OrderSettings;
            OrderSettings.MaxLoss               = Input_MaxLoss.GetFloat();
            OrderSettings.TradeAccount          = Input_TradeAccount.GetString();
            OrderSettings.TimeInForceIndex      = Input_TimeInForce.GetIndex();
            OrderSettings.RoundDown             = Input_RoundDown.GetYesNo();
            OrderSettings.StopLimitOffsetTicks  = Input_StopLimitOffsetTicks.GetInt();
            OrderSettings.MaxQuantity           = Input_MaxQuantity.GetInt();
            OrderSettings.AdditionalTargetsText = Input_AdditionalTargets.GetString();

            SubmitBracketOrder(sc, Action, OrderSettings, CommissionSettings, RequestedTargetCount);
        }
    }
}

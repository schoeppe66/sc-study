// ============================================================================
// Reward/Risk Bracket Orders
// ============================================================================
//
// Sierra Chart ACSIL Study.
//
// Purpose:
//   Reads the Reward/Risk tool (chart drawing) from Sierra Chart and
//   derives from it:
//     - Stop Loss  = s_UseTool::BeginValue (Begin Anchor)
//     - Entry      = s_UseTool::EndValue   (End Anchor)
//     - Target     = s_UseTool::ThirdValue (Third Anchor)
//
//   As soon as an enabled Reward/Risk tool is present on the chart,
//   four new entries appear in the chart context menu (right-click):
//     - RR Auto Size: Buy Limit Bracket
//     - RR Auto Size: Buy Stop Limit Bracket
//     - RR Auto Size: Sell Limit Bracket
//     - RR Auto Size: Sell Stop Limit Bracket
//
//   When an entry is clicked, the position size is calculated:
//        Position size = Maximum loss / |Entry - Stop Loss|
//   and the trade is sent as a bracket order (Entry + Stop + Target).
//
//   Additionally:
//     - The "Maximum Position Size" input caps the position size.
//     - Telegram notification on fill of Entry/Stop/Target.
//     - Cross-trading is supported: if a "Trade and Current Quote Symbol"
//       is set under Chart >> Chart Settings (e.g. Chart = ES, Trade = MES),
//       the tick size and currency value per tick of the traded symbol are
//       used and the order automatically goes to that symbol.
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

#include "sierrachart.h"
#include <math.h>

SCDLLName("RewardRisk Bracket Orders")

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
            char Tmp[2];
            Tmp[0] = *P;
            Tmp[1] = '\0';

            switch (*P)
            {
                case '\\': Out += "\\\\"; break;
                case '"':  Out += "\\\""; break;
                case '\n': Out += "\\n";  break;
                case '\r': Out += "\\r";  break;
                case '\t': Out += "\\t";  break;
                default:   Out += Tmp;    break;
            }

            ++P;
        }
    }

    return Out;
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
    SCString URL;
    URL.Format("https://api.telegram.org/bot%s/sendMessage", BotToken);

    SCString Body;
    Body.Format("{\"chat_id\":\"%s\",\"text\":\"%s\"}",
                ChatID, JsonEscape(Text).GetChars());

    n_ACSIL::s_HTTPHeader Header;
    Header.Name  = "Content-Type";
    Header.Value = "application/json";

    int Result = sc.MakeHTTPPOSTRequest(URL, Body, &Header, 1);

    SCString Msg;
    Msg.Format("Reward/Risk Bracket Orders: Telegram sendMessage Result=%d", Result);
    sc.AddMessageToLog(Msg, 1);
}

// ----------------------------------------------------------------------------
// Checks whether the remembered Entry/Stop/Target orders have been filled and,
// if so, sends a Telegram message. Called only on the last bar so that it is
// not checked multiple times during a full recalculation.
//
// Persistent ints:
//   10 = EntryInternalOrderID     13 = already reported Entry ID
//   11 = StopInternalOrderID      14 = already reported Stop ID
//   12 = TargetInternalOrderID    15 = already reported Target ID
//   16 = Side (1 = Long, 0 = Short)
//
// Note: s_SCTradeOrder::FilledQuantity is a double (see scstructures.h).
// It is cast to int below when passed to the "%d" format specifier.
// ----------------------------------------------------------------------------
static SCString GetOrderSymbolForMessage(SCStudyInterfaceRef sc, const s_SCTradeOrder& Order)
{
    SCString Sym = Order.Symbol;
    if (Sym.GetLength() == 0)
        Sym = sc.GetRealTimeSymbol();
    return Sym;
}

static void CheckForOrderFills(SCStudyInterfaceRef sc,
                               const char* BotToken,
                               const char* ChatID,
                               int NotifyEntry, int NotifyStop, int NotifyTarget)
{
    int& EntryOrderID   = sc.GetPersistentInt(10);
    int& StopOrderID    = sc.GetPersistentInt(11);
    int& TargetOrderID  = sc.GetPersistentInt(12);
    int& NotifiedEntry  = sc.GetPersistentInt(13);
    int& NotifiedStop   = sc.GetPersistentInt(14);
    int& NotifiedTarget = sc.GetPersistentInt(15);
    int& SideIsLong     = sc.GetPersistentInt(16);

    const char* Side = SideIsLong ? "Long" : "Short";

    s_SCTradeOrder Order;

    if (NotifyEntry && EntryOrderID > 0
        && sc.GetOrderByOrderID(EntryOrderID, Order) != SCTRADING_ORDER_ERROR
        && Order.OrderStatusCode == SCT_OSC_FILLED
        && NotifiedEntry != EntryOrderID)
    {
        NotifiedEntry = EntryOrderID;

        SCString Text;
        Text.Format("[RR Bracket] ENTRY filled\nSymbol: %s\nSide: %s\nQuantity: %d\nFill: %.5f",
                    GetOrderSymbolForMessage(sc, Order).GetChars(), Side,
                    (int)Order.FilledQuantity, Order.AvgFillPrice);
        SendTelegramMessage(sc, BotToken, ChatID, Text);
    }

    if (NotifyStop && StopOrderID > 0
        && sc.GetOrderByOrderID(StopOrderID, Order) != SCTRADING_ORDER_ERROR
        && Order.OrderStatusCode == SCT_OSC_FILLED
        && NotifiedStop != StopOrderID)
    {
        NotifiedStop = StopOrderID;

        SCString Text;
        Text.Format("[RR Bracket] STOP-LOSS triggered\nSymbol: %s\nSide: %s\nQuantity: %d\nFill: %.5f",
                    GetOrderSymbolForMessage(sc, Order).GetChars(), Side,
                    (int)Order.FilledQuantity, Order.AvgFillPrice);
        SendTelegramMessage(sc, BotToken, ChatID, Text);
    }

    if (NotifyTarget && TargetOrderID > 0
        && sc.GetOrderByOrderID(TargetOrderID, Order) != SCTRADING_ORDER_ERROR
        && Order.OrderStatusCode == SCT_OSC_FILLED
        && NotifiedTarget != TargetOrderID)
    {
        NotifiedTarget = TargetOrderID;

        SCString Text;
        Text.Format("[RR Bracket] TARGET reached\nSymbol: %s\nSide: %s\nQuantity: %d\nFill: %.5f",
                    GetOrderSymbolForMessage(sc, Order).GetChars(), Side,
                    (int)Order.FilledQuantity, Order.AvgFillPrice);
        SendTelegramMessage(sc, BotToken, ChatID, Text);
    }
}

// ----------------------------------------------------------------------------
// Builds the bracket order and sends it.
//   Action: 1 = Buy Limit, 2 = Buy Stop Limit, 3 = Sell Limit, 4 = Sell Stop Limit
// ----------------------------------------------------------------------------
static void SubmitBracketOrder(SCStudyInterfaceRef sc, int Action,
                               float MaxLoss, const char* TradeAccount,
                               int TimeInForceIndex, int RoundDown,
                               int StopLimitOffsetTicks, int MaxQuantity)
{
    // 1) Read Entry / Stop / Target from the Reward/Risk tool.
    s_UseTool Tool;
    if (!GetRewardRiskTool(sc, Tool))
    {
        SCString msg;
        msg.Format("Reward/Risk Bracket Orders: No Reward/Risk tool found on the chart.");
        sc.AddMessageToLog(msg, 1);
        return;
    }

    float EntryPrice  = Tool.EndValue;    // Entry
    float StopPrice   = Tool.BeginValue;  // Stop Loss
    float TargetPrice = Tool.ThirdValue;  // Target

    bool IsBuy = (Action == 1 || Action == 2);

    // 2) Check direction/geometry.
    if (IsBuy)
    {
        if (!(StopPrice < EntryPrice && TargetPrice > EntryPrice))
        {
            SCString msg;
            msg.Format("Reward/Risk Bracket Orders: For a BUY, Stop < Entry < Target must hold. Check the drawing.");
            sc.AddMessageToLog(msg, 1);
            return;
        }
    }
    else
    {
        if (!(StopPrice > EntryPrice && TargetPrice < EntryPrice))
        {
            SCString msg;
            msg.Format("Reward/Risk Bracket Orders: For a SELL, Target < Entry < Stop must hold. Check the drawing.");
            sc.AddMessageToLog(msg, 1);
            return;
        }
    }

    // 3) Calculate the position size from the maximum loss.
    //    Important: use the tick size and currency value per tick of the
    //    TRADED symbol (cross-trading, e.g. Chart ES / Trade MES).
    SCString TradeSymbol;
    double TickSizeForTrade = 0.0;
    double CurrencyValuePerTickForTrade = 0.0;
    GetTradeSymbolSettings(sc, TradeSymbol, TickSizeForTrade, CurrencyValuePerTickForTrade);

    float RiskPerUnitInPrice = fabsf(EntryPrice - StopPrice);

    double RiskPerUnitInCurrency = 0.0;
    if (TickSizeForTrade > 0.0)
        RiskPerUnitInCurrency = (RiskPerUnitInPrice / TickSizeForTrade) * CurrencyValuePerTickForTrade;
    else
        RiskPerUnitInCurrency = RiskPerUnitInPrice; // Fallback: 1 currency unit per price unit

    if (RiskPerUnitInCurrency <= 0.0)
    {
        SCString msg;
        msg.Format("Reward/Risk Bracket Orders: Risk per unit is 0. Check stop loss and entry.");
        sc.AddMessageToLog(msg, 1);
        return;
    }

    float RawQuantity = MaxLoss / RiskPerUnitInCurrency;
    int Quantity = 0;
    if (RoundDown)
        Quantity = (int)floorf(RawQuantity);
    else
        Quantity = (int)floorf(RawQuantity + 0.5f);

    if (Quantity < 1)
    {
        SCString msg;
        msg.Format("Reward/Risk Bracket Orders: Calculated quantity is less than 1 (%.3f). Increase the maximum loss or reduce the stop/entry risk.", RawQuantity);
        sc.AddMessageToLog(msg, 1);
        return;
    }

    // Maximum value for the position size (0 = no limit).
    bool QuantityCapped = false;
    if (MaxQuantity > 0 && Quantity > MaxQuantity)
    {
        Quantity = MaxQuantity;
        QuantityCapped = true;
    }

    // 4) Assemble the order.
    s_SCNewOrder NewOrder;
    NewOrder.OrderQuantity = Quantity;   // s_SCNewOrder::OrderQuantity is a double
    NewOrder.TimeInForce   = (TimeInForceIndex == 0) ? SCT_TIF_DAY : SCT_TIF_GOOD_TILL_CANCELED;

    if (TradeAccount != NULL && TradeAccount[0] != '\0')
        NewOrder.TradeAccount = TradeAccount;

    // Entry order type.
    switch (Action)
    {
        case 1: // Buy Limit
            NewOrder.OrderType = SCT_ORDERTYPE_LIMIT;
            NewOrder.Price1 = EntryPrice;
            break;

        case 2: // Buy Stop Limit
            NewOrder.OrderType = SCT_ORDERTYPE_STOP_LIMIT;
            NewOrder.Price1 = EntryPrice;                                         // Stop (trigger)
            NewOrder.Price2 = EntryPrice + StopLimitOffsetTicks * TickSizeForTrade; // Limit
            break;

        case 3: // Sell Limit
            NewOrder.OrderType = SCT_ORDERTYPE_LIMIT;
            NewOrder.Price1 = EntryPrice;
            break;

        case 4: // Sell Stop Limit
            NewOrder.OrderType = SCT_ORDERTYPE_STOP_LIMIT;
            NewOrder.Price1 = EntryPrice;                                         // Stop (trigger)
            NewOrder.Price2 = EntryPrice - StopLimitOffsetTicks * TickSizeForTrade; // Limit
            break;

        default:
            return;
    }

    // Bracket: attached stop loss and target (as actual prices).
    NewOrder.Stop1Price               = StopPrice;
    NewOrder.Target1Price             = TargetPrice;
    NewOrder.AttachedOrderStop1Type   = SCT_ORDERTYPE_STOP;   // Standard, set for clarity
    NewOrder.AttachedOrderTarget1Type = SCT_ORDERTYPE_LIMIT;  // Standard, set for clarity

    // 5) Submit.
    int Result = 0;
    if (IsBuy)
        Result = sc.BuyEntry(NewOrder);
    else
        Result = sc.SellEntry(NewOrder);

    if (Result > 0)
    {
        // Remember the order IDs (for the Telegram fill notification).
        // When a new bracket is submitted, the reported IDs are reset so that
        // the new bracket is notified freshly again.
        sc.GetPersistentInt(10) = NewOrder.InternalOrderID;
        sc.GetPersistentInt(11) = NewOrder.Stop1InternalOrderID;
        sc.GetPersistentInt(12) = NewOrder.Target1InternalOrderID;
        sc.GetPersistentInt(13) = 0;              // Reset NotifiedEntry
        sc.GetPersistentInt(14) = 0;              // Reset NotifiedStop
        sc.GetPersistentInt(15) = 0;              // Reset NotifiedTarget
        sc.GetPersistentInt(16) = IsBuy ? 1 : 0;  // Remember side (Long/Short)

        const char* ActionName =
            (Action == 1) ? "Buy Limit" :
            (Action == 2) ? "Buy Stop Limit" :
            (Action == 3) ? "Sell Limit" : "Sell Stop Limit";

        SCString msg;
        msg.Format("Reward/Risk Bracket Orders: %s | Symbol=%s | Quantity=%d%s | Entry=%.5f | Stop=%.5f | Target=%.5f | Risk/Unit=%.2f | Max. Loss=%.2f",
                   ActionName, TradeSymbol.GetChars(), Quantity,
                   QuantityCapped ? " (capped)" : "",
                   EntryPrice, StopPrice, TargetPrice,
                   RiskPerUnitInCurrency, MaxLoss);
        sc.AddMessageToLog(msg, 1);
    }
    else
    {
        const char* ErrorText = sc.GetTradingErrorTextMessage(Result);

        SCString msg;
        msg.Format("Reward/Risk Bracket Orders: Order ignored (Code %d): %s",
                   Result, (ErrorText != NULL) ? ErrorText : "Unknown error");
        sc.AddMessageToLog(msg, 1);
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
    SCInputRef Input_NotifyStopFill       = sc.Input[11];
    SCInputRef Input_NotifyTargetFill     = sc.Input[12];

    if (sc.SetDefaults)
    {
        sc.GraphName = "Reward/Risk Bracket Orders";

        sc.StudyDescription =
            "Reads the Reward/Risk tool from Sierra Chart and derives the stop loss, "
            "entry and target from it. As long as a Reward/Risk tool is active on the "
            "chart, the entries Buy Limit, Buy Stop Limit, Sell Limit and Sell Stop Limit "
            "appear in the context menu. On click, the position size "
            "(Maximum Loss / |Entry - Stop|) is calculated and the trade is sent as a "
            "bracket order.";

        sc.AutoLoop    = 1;
        sc.GraphRegion = 0;

        // Important: Sierra Chart limits the maximum position size for auto
        // trading to 1 contract by default (sc.MaximumPositionAllowed = 1).
        // A large default value prevents larger orders from being rejected.
        sc.MaximumPositionAllowed = 1000000;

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
        Input_NotifyEntryFill.SetYesNo(0);

        Input_NotifyStopFill.Name = "Notify on Stop Fill";
        Input_NotifyStopFill.SetYesNo(1);

        Input_NotifyTargetFill.Name = "Notify on Target Fill";
        Input_NotifyTargetFill.SetYesNo(1);

        return;
    }

    // Trading behavior.
    sc.AllowOnlyOneTradePerBar = 0;
    sc.SendOrdersToTradeService = Input_SendToTradeService.GetYesNo();

    // Maximum allowed position size. The default is 1 contract. We tie it to
    // the "Maximum Position Size" input (0 = unlimited -> large value) so that
    // larger position sizes can also be traded.
    int MaxQuantitySetting = Input_MaxQuantity.GetInt();
    sc.MaximumPositionAllowed = (MaxQuantitySetting > 0) ? MaxQuantitySetting : 1000000;

    // Persistent menu IDs (per chart/study instance).
    int& MenuID_BuyLimit      = sc.GetPersistentInt(1);
    int& MenuID_BuyStopLimit  = sc.GetPersistentInt(2);
    int& MenuID_SellLimit     = sc.GetPersistentInt(3);
    int& MenuID_SellStopLimit = sc.GetPersistentInt(4);
    int& WasRewardRiskPresent = sc.GetPersistentInt(5);

    // Add the context menu entries once (idempotent: same text -> same ID).
    if (MenuID_BuyLimit <= 0)
        MenuID_BuyLimit = sc.AddACSChartShortcutMenuItem(sc.ChartNumber, "RR Auto Size: Buy Limit Bracket");
    if (MenuID_BuyStopLimit <= 0)
        MenuID_BuyStopLimit = sc.AddACSChartShortcutMenuItem(sc.ChartNumber, "RR Auto Size: Buy Stop Limit Bracket");
    if (MenuID_SellLimit <= 0)
        MenuID_SellLimit = sc.AddACSChartShortcutMenuItem(sc.ChartNumber, "RR Auto Size: Sell Limit Bracket");
    if (MenuID_SellStopLimit <= 0)
        MenuID_SellStopLimit = sc.AddACSChartShortcutMenuItem(sc.ChartNumber, "RR Auto Size: Sell Stop Limit Bracket");

    // Remove the menu entries again when the study is removed.
    if (sc.LastCallToFunction)
    {
        sc.RemoveACSChartShortcutMenuItem(sc.ChartNumber, MenuID_BuyLimit);
        sc.RemoveACSChartShortcutMenuItem(sc.ChartNumber, MenuID_BuyStopLimit);
        sc.RemoveACSChartShortcutMenuItem(sc.ChartNumber, MenuID_SellLimit);
        sc.RemoveACSChartShortcutMenuItem(sc.ChartNumber, MenuID_SellStopLimit);
        return;
    }

    // Show/hide only on the last bar (once per chart update) and only when the
    // state has changed.
    if (sc.Index == sc.ArraySize - 1)
    {
        s_UseTool ProbeTool;
        bool HasRewardRiskTool =
            (sc.GetUserDrawnChartDrawing(sc.ChartNumber, DRAWING_REWARD_RISK, ProbeTool, 0) != 0);

        int PresentNow = HasRewardRiskTool ? 1 : 0;
        if (PresentNow != WasRewardRiskPresent)
        {
            sc.SetACSChartShortcutMenuItemDisplayed(sc.ChartNumber, MenuID_BuyLimit, HasRewardRiskTool);
            sc.SetACSChartShortcutMenuItemDisplayed(sc.ChartNumber, MenuID_BuyStopLimit, HasRewardRiskTool);
            sc.SetACSChartShortcutMenuItemDisplayed(sc.ChartNumber, MenuID_SellLimit, HasRewardRiskTool);
            sc.SetACSChartShortcutMenuItemDisplayed(sc.ChartNumber, MenuID_SellStopLimit, HasRewardRiskTool);

            WasRewardRiskPresent = PresentNow;
        }

        // Telegram notification on Entry/Stop/Target fill.
        const char* TelegramBotToken = Input_TelegramBotToken.GetString();
        const char* TelegramChatID   = Input_TelegramChatID.GetString();
        if (Input_SendTelegram.GetYesNo()
            && TelegramBotToken != NULL && TelegramBotToken[0] != '\0'
            && TelegramChatID != NULL && TelegramChatID[0] != '\0')
        {
            CheckForOrderFills(sc, TelegramBotToken, TelegramChatID,
                               Input_NotifyEntryFill.GetYesNo(),
                               Input_NotifyStopFill.GetYesNo(),
                               Input_NotifyTargetFill.GetYesNo());
        }
    }

    // Handle a click on a context menu entry.
    if (sc.MenuEventID != 0)
    {
        int Action = 0;
        if (sc.MenuEventID == MenuID_BuyLimit) Action = 1;
        else if (sc.MenuEventID == MenuID_BuyStopLimit) Action = 2;
        else if (sc.MenuEventID == MenuID_SellLimit) Action = 3;
        else if (sc.MenuEventID == MenuID_SellStopLimit) Action = 4;

        if (Action != 0)
        {
            SubmitBracketOrder(sc, Action,
                               Input_MaxLoss.GetFloat(),
                               Input_TradeAccount.GetString(),
                               Input_TimeInForce.GetIndex(),
                               Input_RoundDown.GetYesNo(),
                               Input_StopLimitOffsetTicks.GetInt(),
                               Input_MaxQuantity.GetInt());
        }
    }
}

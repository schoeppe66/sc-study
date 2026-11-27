// ============================================================================
// Reward/Risk Bracket Orders
// ============================================================================
//
// Sierra Chart ACSIL Study.
//
// Zweck:
//   Liest das Reward/Risk-Tool (Chart Drawing) von Sierra Chart aus und
//   bestimmt daraus:
//     - Stop Loss  = s_UseTool::BeginValue (Begin Anchor)
//     - Entry      = s_UseTool::EndValue   (End Anchor)
//     - Target     = s_UseTool::ThirdValue (Third Anchor)
//
//   Sobald auf dem Chart ein aktiviertes Reward/Risk-Tool vorhanden ist,
//   erscheinen im Kontextmenu (Rechtsklick) des Charts vier neue Eintraege:
//     - RR Auto Size: Buy Limit Bracket
//     - RR Auto Size: Buy Stop Limit Bracket
//     - RR Auto Size: Sell Limit Bracket
//     - RR Auto Size: Sell Stop Limit Bracket
//
//   Beim Anklicken eines Eintrags wird die Positionsgroesse berechnet:
//        Positionsgroesse = Maximaler Verlust / |Entry - Stop Loss|
//   und der Trade als Bracket-Order (Entry + Stop + Target) ausgeloest.
//
//   Zusaetzlich:
//     - Eingabefeld "Maximum Position Size" begrenzt die Positionsgroesse.
//     - Telegram-Benachrichtigung beim Ausloesen (Fill) von Entry/Stop/Target.
//     - Cross-Trading wird unterstuetzt: Ist unter Chart >> Chart Settings
//       ein "Trade and Current Quote Symbol" gesetzt (z.B. Chart = ES,
//       Handel = MES), werden Tick Size und Currency Value per Tick des
//       gehandelten Symbols verwendet und die Order geht automatisch an
//       dieses Symbol.
//
// Wichtig:
//   - Fuer die Orderausfuehrung muessen aktiviert sein:
//        Trade >> Auto Trading Enabled - Global
//        Trade >> Auto Trading Enabled - Chart
//   - Ohne "Send Orders To Trade Service" laufen die Orders in der
//     Sierra Chart Simulation.
//
// Build:  Datei in den Ordner "ACS_Source" der Sierra-Chart-Installation
//         kopieren, dann in Sierra Chart: Analysis >> Build Custom Studies
//         DLL >> File >> Select Files >> Build >> Remote Build.
// ============================================================================

#include "sierrachart.h"
#include <math.h>

SCDLLName("RewardRisk Bracket Orders")

// ----------------------------------------------------------------------------
// Liefert das Reward/Risk-Tool des Charts.
// Bevorzugt das aktuell ausgewaehlte Drawing; falls keines ausgewaehlt ist,
// wird das zuletzt gezeichnete/geaenderte Reward/Risk-Tool verwendet.
// Rueckgabe: true wenn ein Reward/Risk-Tool gefunden wurde.
//
// Hinweis: sc.GetSelectedUserDrawnDrawingFromChart() ist eine neuere
// ACSIL-Funktion. Falls die eigene Sierra-Chart-Version aelter ist und der
// Build hier fehlschlaegt, kann der erste Block (ausgewaehltes Drawing)
// einfach auskommentiert werden; der Fallback unten reicht aus.
// ----------------------------------------------------------------------------
static bool GetRewardRiskTool(SCStudyInterfaceRef sc, s_UseTool& Tool)
{
    // 1) Aktuell ausgewaehltes Drawing, falls es ein Reward/Risk-Tool ist.
    s_UseTool Selected;
    Selected.DrawingType = DRAWING_UNKNOWN;

    if (sc.GetSelectedUserDrawnDrawingFromChart(sc.ChartNumber, Selected) != 0
        && Selected.DrawingType == DRAWING_REWARD_RISK)
    {
        Tool = Selected;
        return true;
    }

    // 2) Fallback: das zuletzt hinzugefuegte/geaenderte Reward/Risk-Tool.
    //    DrawingIndex -1 = zuletzt hinzugefuegt/geaendert.
    return (sc.GetUserDrawnChartDrawing(sc.ChartNumber, DRAWING_REWARD_RISK, Tool, -1) != 0);
}

// ----------------------------------------------------------------------------
// Ermittelt das tatsaechlich gehandelte Symbol (Cross-Trading) sowie dessen
// Tick Size und Currency Value per Tick.
//
// Cross-Trading: In Chart >> Chart Settings kann unter "Trade and Current
// Quote Symbol" ein anderes Symbol als das Chart-Symbol hinterlegt werden
// (z.B. Chart = ES, Handel = MES). Dieses Symbol verwendet Sierra Chart fuer
// alle Trading-Funktionen automatisch. Fuer die Positionsgroessen-Berechnung
// muessen daher Tick Size und Currency Value per Tick des GEHANDELTEN Symbols
// verwendet werden (MES statt ES).
// ----------------------------------------------------------------------------
static void GetTradeSymbolSettings(SCStudyInterfaceRef sc, SCString& TradeSymbol,
                                   double& TickSizeOut, double& CurrencyValuePerTickOut)
{
    // Das tatsaechlich gehandelte Symbol: das "Trade and Current Quote
    // Symbol" (Cross-Trading), falls gesetzt, sonst das Chart-Symbol.
    TradeSymbol = sc.GetRealTimeSymbol();

    TickSizeOut = sc.GetSymbolDataValue(SYMBOL_DATA_TICK_SIZE, TradeSymbol);
    CurrencyValuePerTickOut = sc.GetSymbolDataValue(SYMBOL_DATA_CURRENCY_VALUE_PER_TICK, TradeSymbol);

    // Fallback auf die Chart-Symbol-Werte, falls fuer das Handelssymbol
    // keine Werte ermittelt werden konnten.
    if (TickSizeOut <= 0.0)
        TickSizeOut = sc.TickSize;
    if (CurrencyValuePerTickOut <= 0.0)
        CurrencyValuePerTickOut = sc.CurrencyValuePerTick;
}

// ----------------------------------------------------------------------------
// Escaped einen Text fuer die Einbettung in einen JSON-String
// (Backslash, Anfuehrungszeichen, Zeilenumbruch, Carriage Return, Tabulator).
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
// Sendet eine Nachricht ueber die Telegram-Bot-API (sendMessage).
//   BotToken: Token von @BotFather (z.B. "123456:ABC...")
//   ChatID:   Ziel-Chat (numerische ID oder @channelname)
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
// Prueft, ob die gemerkten Entry-/Stop-/Target-Orders gefuellt wurden und
// sendet in diesem Fall eine Telegram-Nachricht. Wird nur auf dem letzten
// Balken aufgerufen, damit bei Voll-Recalc nicht mehrfach geprueft wird.
//
// Persistente Ints:
//   10 = EntryInternalOrderID     13 = bereits gemeldete Entry-ID
//   11 = StopInternalOrderID      14 = bereits gemeldete Stop-ID
//   12 = TargetInternalOrderID    15 = bereits gemeldete Target-ID
//   16 = Seite (1 = Long, 0 = Short)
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
        Text.Format("[RR Bracket] ENTRY gefuellt\nSymbol: %s\nSeite: %s\nMenge: %d\nFill: %.5f",
                    GetOrderSymbolForMessage(sc, Order).GetChars(), Side,
                    Order.FilledQuantity, Order.AvgFillPrice);
        SendTelegramMessage(sc, BotToken, ChatID, Text);
    }

    if (NotifyStop && StopOrderID > 0
        && sc.GetOrderByOrderID(StopOrderID, Order) != SCTRADING_ORDER_ERROR
        && Order.OrderStatusCode == SCT_OSC_FILLED
        && NotifiedStop != StopOrderID)
    {
        NotifiedStop = StopOrderID;

        SCString Text;
        Text.Format("[RR Bracket] STOP-LOSS ausgeloest\nSymbol: %s\nSeite: %s\nMenge: %d\nFill: %.5f",
                    GetOrderSymbolForMessage(sc, Order).GetChars(), Side,
                    Order.FilledQuantity, Order.AvgFillPrice);
        SendTelegramMessage(sc, BotToken, ChatID, Text);
    }

    if (NotifyTarget && TargetOrderID > 0
        && sc.GetOrderByOrderID(TargetOrderID, Order) != SCTRADING_ORDER_ERROR
        && Order.OrderStatusCode == SCT_OSC_FILLED
        && NotifiedTarget != TargetOrderID)
    {
        NotifiedTarget = TargetOrderID;

        SCString Text;
        Text.Format("[RR Bracket] TARGET erreicht\nSymbol: %s\nSeite: %s\nMenge: %d\nFill: %.5f",
                    GetOrderSymbolForMessage(sc, Order).GetChars(), Side,
                    Order.FilledQuantity, Order.AvgFillPrice);
        SendTelegramMessage(sc, BotToken, ChatID, Text);
    }
}

// ----------------------------------------------------------------------------
// Baut die Bracket-Order und sendet sie ab.
//   Action: 1 = Buy Limit, 2 = Buy Stop Limit, 3 = Sell Limit, 4 = Sell Stop Limit
// ----------------------------------------------------------------------------
static void SubmitBracketOrder(SCStudyInterfaceRef sc, int Action,
                               float MaxLoss, const char* TradeAccount,
                               int TimeInForceIndex, int RoundDown,
                               int StopLimitOffsetTicks, int MaxQuantity)
{
    // 1) Entry / Stop / Target aus dem Reward/Risk-Tool lesen.
    s_UseTool Tool;
    if (!GetRewardRiskTool(sc, Tool))
    {
        SCString msg;
        msg.Format("Reward/Risk Bracket Orders: Kein Reward/Risk-Tool auf dem Chart gefunden.");
        sc.AddMessageToLog(msg, 1);
        return;
    }

    float EntryPrice  = Tool.EndValue;    // Entry
    float StopPrice   = Tool.BeginValue;  // Stop Loss
    float TargetPrice = Tool.ThirdValue;  // Target

    bool IsBuy = (Action == 1 || Action == 2);

    // 2) Richtung/Geometrie pruefen.
    if (IsBuy)
    {
        if (!(StopPrice < EntryPrice && TargetPrice > EntryPrice))
        {
            SCString msg;
            msg.Format("Reward/Risk Bracket Orders: Fuer einen KAUF muss gelten Stop < Entry < Target. Zeichnung pruefen.");
            sc.AddMessageToLog(msg, 1);
            return;
        }
    }
    else
    {
        if (!(StopPrice > EntryPrice && TargetPrice < EntryPrice))
        {
            SCString msg;
            msg.Format("Reward/Risk Bracket Orders: Fuer einen VERKAUF muss gelten Target < Entry < Stop. Zeichnung pruefen.");
            sc.AddMessageToLog(msg, 1);
            return;
        }
    }

    // 3) Positionsgroesse aus maximalem Verlust berechnen.
    //    Wichtig: Tick Size und Currency Value per Tick des GEHANDELTEN
    //    Symbols verwenden (Cross-Trading, z.B. Chart ES / Handel MES).
    SCString TradeSymbol;
    double TickSizeForTrade = 0.0;
    double CurrencyValuePerTickForTrade = 0.0;
    GetTradeSymbolSettings(sc, TradeSymbol, TickSizeForTrade, CurrencyValuePerTickForTrade);

    float RiskPerUnitInPrice = fabsf(EntryPrice - StopPrice);

    double RiskPerUnitInCurrency = 0.0;
    if (TickSizeForTrade > 0.0)
        RiskPerUnitInCurrency = (RiskPerUnitInPrice / TickSizeForTrade) * CurrencyValuePerTickForTrade;
    else
        RiskPerUnitInCurrency = RiskPerUnitInPrice; // Fallback: 1 Waehrungseinheit je Preiseinheit

    if (RiskPerUnitInCurrency <= 0.0)
    {
        SCString msg;
        msg.Format("Reward/Risk Bracket Orders: Risiko je Einheit ist 0. Stop Loss und Entry pruefen.");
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
        msg.Format("Reward/Risk Bracket Orders: Berechnete Menge ist kleiner als 1 (%.3f). Maximalen Verlust erhoehen oder Stop/Entry-Risiko verringern.", RawQuantity);
        sc.AddMessageToLog(msg, 1);
        return;
    }

    // Maximalwert fuer die Positionsgroesse (0 = keine Begrenzung).
    bool QuantityCapped = false;
    if (MaxQuantity > 0 && Quantity > MaxQuantity)
    {
        Quantity = MaxQuantity;
        QuantityCapped = true;
    }

    // 4) Order zusammenbauen.
    s_SCNewOrder NewOrder;
    NewOrder.OrderQuantity = (unsigned int)Quantity;
    NewOrder.TimeInForce   = (TimeInForceIndex == 0) ? SCT_TIF_DAY : SCT_TIF_GOOD_TILL_CANCELED;

    if (TradeAccount != NULL && TradeAccount[0] != '\0')
        NewOrder.TradeAccount = TradeAccount;

    // Entry-Order-Typ.
    switch (Action)
    {
        case 1: // Buy Limit
            NewOrder.OrderType = SCT_ORDERTYPE_LIMIT;
            NewOrder.Price1 = EntryPrice;
            break;

        case 2: // Buy Stop Limit
            NewOrder.OrderType = SCT_ORDERTYPE_STOP_LIMIT;
            NewOrder.Price1 = EntryPrice;                                         // Stop (Trigger)
            NewOrder.Price2 = EntryPrice + StopLimitOffsetTicks * TickSizeForTrade; // Limit
            break;

        case 3: // Sell Limit
            NewOrder.OrderType = SCT_ORDERTYPE_LIMIT;
            NewOrder.Price1 = EntryPrice;
            break;

        case 4: // Sell Stop Limit
            NewOrder.OrderType = SCT_ORDERTYPE_STOP_LIMIT;
            NewOrder.Price1 = EntryPrice;                                         // Stop (Trigger)
            NewOrder.Price2 = EntryPrice - StopLimitOffsetTicks * TickSizeForTrade; // Limit
            break;

        default:
            return;
    }

    // Bracket: angehaengter Stop Loss und Target (als echte Preise).
    NewOrder.Stop1Price               = StopPrice;
    NewOrder.Target1Price             = TargetPrice;
    NewOrder.AttachedOrderStop1Type   = SCT_ORDERTYPE_STOP;   // Standard, zur Klarheit gesetzt
    NewOrder.AttachedOrderTarget1Type = SCT_ORDERTYPE_LIMIT;  // Standard, zur Klarheit gesetzt

    // 5) Absenden.
    int Result = 0;
    if (IsBuy)
        Result = sc.BuyEntry(NewOrder);
    else
        Result = sc.SellEntry(NewOrder);

    if (Result > 0)
    {
        // Order-IDs merken (fuer die Telegram-Fill-Benachrichtigung).
        // Beim Absenden einer neuen Bracket werden die gemeldeten IDs
        // zurueckgesetzt, damit die neue Bracket wieder frisch benachrichtigt.
        sc.GetPersistentInt(10) = NewOrder.InternalOrderID;
        sc.GetPersistentInt(11) = NewOrder.Stop1InternalOrderID;
        sc.GetPersistentInt(12) = NewOrder.Target1InternalOrderID;
        sc.GetPersistentInt(13) = 0;              // NotifiedEntry zuruecksetzen
        sc.GetPersistentInt(14) = 0;              // NotifiedStop zuruecksetzen
        sc.GetPersistentInt(15) = 0;              // NotifiedTarget zuruecksetzen
        sc.GetPersistentInt(16) = IsBuy ? 1 : 0;  // Seite merken (Long/Short)

        const char* ActionName =
            (Action == 1) ? "Buy Limit" :
            (Action == 2) ? "Buy Stop Limit" :
            (Action == 3) ? "Sell Limit" : "Sell Stop Limit";

        SCString msg;
        msg.Format("Reward/Risk Bracket Orders: %s | Symbol=%s | Menge=%d%s | Entry=%.5f | Stop=%.5f | Target=%.5f | Risiko/Einheit=%.2f | Max. Verlust=%.2f",
                   ActionName, TradeSymbol.GetChars(), Quantity,
                   QuantityCapped ? " (begrenzt)" : "",
                   EntryPrice, StopPrice, TargetPrice,
                   RiskPerUnitInCurrency, MaxLoss);
        sc.AddMessageToLog(msg, 1);
    }
    else
    {
        const char* ErrorText = sc.GetTradingErrorTextMessage(Result);

        SCString msg;
        msg.Format("Reward/Risk Bracket Orders: Order ignoriert (Code %d): %s",
                   Result, (ErrorText != NULL) ? ErrorText : "Unbekannter Fehler");
        sc.AddMessageToLog(msg, 1);
    }
}

// ----------------------------------------------------------------------------
// Study-Funktion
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
            "Liest das Reward/Risk-Tool von Sierra Chart aus und bestimmt daraus Stop Loss, "
            "Entry und Target. Solange ein Reward/Risk-Tool auf dem Chart aktiv ist, erscheinen "
            "im Kontextmenu die Eintraege Buy Limit, Buy Stop Limit, Sell Limit und Sell Stop Limit. "
            "Beim Anklicken wird die Positionsgroesse (Maximaler Verlust / |Entry - Stop|) berechnet "
            "und der Trade als Bracket-Order ausgeloest.";

        sc.AutoLoop    = 1;
        sc.GraphRegion = 0;

        // Wichtig: Sierra Chart begrenzt die maximale Positionsgroesse beim
        // Auto Trading standardmaessig auf 1 Kontrakt (sc.MaximumPositionAllowed = 1).
        // Ein grosser Standardwert verhindert, dass groessere Orders abgelehnt werden.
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

    // Trading-Verhalten.
    sc.AllowOnlyOneTradePerBar = 0;
    sc.SendOrdersToTradeService = Input_SendToTradeService.GetYesNo();

    // Maximal zulaessige Positionsgroesse. Standard ist 1 Kontrakt. Wir koppeln
    // sie an die Eingabe "Maximum Position Size" (0 = unbegrenzt -> grosser Wert),
    // damit auch groessere Positionsgroessen gehandelt werden koennen.
    int MaxQuantitySetting = Input_MaxQuantity.GetInt();
    sc.MaximumPositionAllowed = (MaxQuantitySetting > 0) ? MaxQuantitySetting : 1000000;

    // Persistente Menu-IDs (je Chart/Study-Instanz).
    int& MenuID_BuyLimit      = sc.GetPersistentInt(1);
    int& MenuID_BuyStopLimit  = sc.GetPersistentInt(2);
    int& MenuID_SellLimit     = sc.GetPersistentInt(3);
    int& MenuID_SellStopLimit = sc.GetPersistentInt(4);
    int& WasRewardRiskPresent = sc.GetPersistentInt(5);

    // Kontextmenu-Eintraege einmalig hinzufuegen (idempotent: gleicher Text -> gleiche ID).
    if (MenuID_BuyLimit <= 0)
        MenuID_BuyLimit = sc.AddACSChartShortcutMenuItem(sc.ChartNumber, "RR Auto Size: Buy Limit Bracket");
    if (MenuID_BuyStopLimit <= 0)
        MenuID_BuyStopLimit = sc.AddACSChartShortcutMenuItem(sc.ChartNumber, "RR Auto Size: Buy Stop Limit Bracket");
    if (MenuID_SellLimit <= 0)
        MenuID_SellLimit = sc.AddACSChartShortcutMenuItem(sc.ChartNumber, "RR Auto Size: Sell Limit Bracket");
    if (MenuID_SellStopLimit <= 0)
        MenuID_SellStopLimit = sc.AddACSChartShortcutMenuItem(sc.ChartNumber, "RR Auto Size: Sell Stop Limit Bracket");

    // Beim Entfernen der Study die Menu-Eintraege wieder entfernen.
    if (sc.LastCallToFunction)
    {
        sc.RemoveACSChartShortcutMenuItem(sc.ChartNumber, MenuID_BuyLimit);
        sc.RemoveACSChartShortcutMenuItem(sc.ChartNumber, MenuID_BuyStopLimit);
        sc.RemoveACSChartShortcutMenuItem(sc.ChartNumber, MenuID_SellLimit);
        sc.RemoveACSChartShortcutMenuItem(sc.ChartNumber, MenuID_SellStopLimit);
        return;
    }

    // Ein-/Ausblenden nur auf dem letzten Balken (einmal je Chart-Update) und
    // nur wenn sich der Zustand geaendert hat.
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

        // Telegram-Benachrichtigung bei Fill von Entry/Stop/Target.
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

    // Klick auf einen Kontextmenu-Eintrag verarbeiten.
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

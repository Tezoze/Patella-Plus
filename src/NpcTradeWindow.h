// NpcTradeWindow.h (Patella-Plus, not in the original 7.72): 8.60's NPC trade window, "NPC Trade" (Tibia.exe 8.60
// FUN_00442fe0, ContentWindows.cpp there), a window of the dialog column with the identifier NPC_TRADE_WINDOW.
//
// Its body (TNpcTradeWindowBody, FUN_004403e0) holds three parts, top to bottom: the tabs "Buy" and "Sell"
// (TNpcTradeTabs, FUN_0043cdc0), the list of the wares the NPC buys or sells (TNpcTradeWares, FUN_0043d830) and the
// summary (TNpcTradeSummary, FUN_0043ea50): the amount's scroll bar, "Amount:", "Price:", "Money:", the selected
// ware's picture (a click looks at it) and "Ok". The server's packets 0x7a (the wares), 0x7b (the money and the owned
// goods) and 0x7c (the end) open, fill and close it (Control.cpp, by the functions below); the player's close sends
// 0x7c (SendCloseNpcTrade). The context menu of the list (ContextMenus.h's TNpcTradeContextMenu) sets the options
// SortOrderBuy, SortOrderSell, BuyWithBackpacks, IgnoreCapacity and SellEquipped (Preferences.h).

#pragma once

#include "common.h" // IWYU pragma: keep (first: it configures the CRT for the headers after it)
#include "DialogWindow.h"
#include "GUI.h"
#include "types/FixedString.h"
#include <cstdint>
#include <string>
#include <vector>

class TFontListBox;         // DialogElements.h
class THorizontalScrollBar; // DialogElements.h
class TLabel;               // DialogElements.h
class TTextButton;          // DialogElements.h
class TTextToggleButton;    // DialogElements.h
class TMainWindow;          // MainWindow.h

// The dialog column's identifier of the NPC trade window (Tibia.exe 8.60's window 10). An enumerator for the reason in
// GUI.h.
enum : int { NPC_TRADE_WINDOW = 10 }; // NOLINT(cppcoreguidelines-use-enum-class): an int constant

// One ware of the window, 8.60's 0x40-byte record: the server's offer (Communication.h's TNpcTradeOffer), how many of
// it the player owns (the goods of 0x7b) and its line in the list (-1 while it is not shown).
struct TNpcTradeWare {
	int Type;
	int Data;
	std::string Name;
	std::int64_t Weight; // 1/100 oz
	std::int64_t BuyPrice;
	std::int64_t SellPrice;
	int Owned;
	int Line;
};

// The tabs "Buy" and "Sell": Buy is the shown mode; a change sends Callback (the body's EVENT_NPC_TRADE_MODE).
class TNpcTradeTabs final : public TWindow {
public:
	TNpcTradeTabs(TCallback _Callback);
	void Draw(int Surface, int x, int y) override;
	void SetSize(int _Width, int _Height) override;
	void HandleEvent(int Event) override;

	TTextToggleButton *BuyButton;  // event EVENT_NPC_TRADE_BUY
	TTextToggleButton *SellButton; // event EVENT_NPC_TRADE_SELL
	bool Buy;
	TCallback Callback;
};

// The list of the wares of the shown mode, sorted by the mode's sort order, a ware the player cannot afford, carry or
// does not own grey. Callback (the body's EVENT_NPC_TRADE_SELECTED) goes out on a click and after every refill.
class TNpcTradeWares final : public TWindow {
public:
	TNpcTradeWares(TCallback _Callback);
	void SetSize(int _Width, int _Height) override;
	int GetMinimumHeight() override;
	bool RightButtonUp(int x, int y, int Flags) override;
	int GetContentHeight();
	void SetWares(bool _Buy);
	void SetGoods(std::int64_t _Money);
	void SetMode(bool _Buy);
	void Refill();
	void GetSelectedWare(TFixedString<35> *Name, int *Type, int *Data, std::int64_t *Weight, std::int64_t *Price,
		int *Maximum) const;

	TFontListBox *List;
	std::vector<TNpcTradeWare> Wares;
	std::int64_t Money; // the last 0x7b's
	bool Buy;
	TCallback Callback;
};

// The selected ware: its amount (scroll bar), the total price, the player's money, its picture and "Ok", whose tooltip
// is the summary of the purchase or sale.
class TNpcTradeSummary final : public TWindow {
public:
	TNpcTradeSummary();
	void Draw(int Surface, int x, int y) override;
	void SetSize(int _Width, int _Height) override;
	bool LeftButtonDown(int x, int y, int Flags) override;
	bool LeftButtonUp(int x, int y, int Flags) override;
	bool RightButtonUp(int x, int y, int Flags) override;
	void HandleEvent(int Event) override;
	void SetWare(bool _Buy, const char *_Name, int _Type, int _Data, std::int64_t Weight, std::int64_t _Price,
		int Maximum);
	void Update();
	void Look(int x, int y) const;
	void Confirm() const;

	THorizontalScrollBar *AmountBar; // event EVENT_NPC_TRADE_AMOUNT
	TLabel *AmountCaption;
	TLabel *AmountValue;
	TLabel *PriceCaption;
	TLabel *PriceValue;
	TLabel *MoneyCaption;
	TLabel *MoneyValue;
	TTextButton *OkButton;  // event 1
	TFixedString<200> Text; // OkButton's tooltip
	std::int64_t Money;     // the last 0x7b's
	bool Buy;
	TFixedString<35> Name;
	int Type; // 0: none selected
	int Data;
	std::int64_t Price; // of one
};

// The window's body. Event EVENT_NPC_TRADE_MODE: a tab was chosen; EVENT_NPC_TRADE_SELECTED: the selection changed.
class TNpcTradeWindowBody final : public TSubWindowBody {
public:
	TNpcTradeWindowBody();
	// Its SendCloseNpcTrade is the close's (OnClose).
	~TNpcTradeWindowBody() override { CheckClosed("TNpcTradeWindowBody"); }
	void Draw(int Surface, int x, int y) override
	{
		TWindow::Draw(Surface, x, y);
	}
	void SetSize(int _Width, int _Height) override;
	int GetMinimumHeight() override;
	int GetInitialHeight() override;
	int GetMaximumHeight() override;
	int GetContentHeight() override;
	bool HelpMouseMove(int x, int y) override;
	void HandleEvent(int Event) override;

	TNpcTradeTabs *Tabs;
	TNpcTradeWares *Wares;
	TNpcTradeSummary *Summary;

protected:
	void OnClose() override; // SendCloseNpcTrade (always, as 8.60) and MESSAGE_NPC_TRADE_CLOSED
};

TSubWindow *CreateNpcTradeWindow();

// So many wares go into one backpack.
[[nodiscard]] int WaresPerBackpackOf(int Type);
// How many of a ware the player can buy (with that Money, the capacity and the options) or sell (with the options);
// *Amount comes in as the most there is and leaves within 0 and that, and 100.
void LimitAmount(std::int64_t Money, bool Buy, int Type, std::int64_t Weight, std::int64_t Price, int *Amount);
// The number of the wares that the module may show, another one for each 0x7a; 0 until there is room for them.
[[nodiscard]] int ShownNpcTradeWares();

// Control.cpp's: the wares came (0x7a: the window opens, or shows them), the money and goods (0x7b), the end (0x7c:
// the window closes without a packet), the window closed (MESSAGE_NPC_TRADE_CLOSED: the inventory the opening minimised
// is restored), the game left.
void OpenNpcTradeWindow(TMainWindow &MainWindow);
void UpdateNpcTradeGoods();
void CloseNpcTradeWindow(TMainWindow &MainWindow);
void RestoreNpcTradeInventory(TMainWindow &MainWindow);
void ResetNpcTradeWindow();
// ContextMenus.cpp's: an option changed, the list is filled again.
void RefreshNpcTradeWindow();

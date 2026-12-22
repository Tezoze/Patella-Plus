// NpcTradeWindow.cpp (Patella-Plus, not in the original 7.72): 8.60's NPC trade window; see NpcTradeWindow.h. The
// addresses are Tibia.exe 8.60's, the sizes its skin properties' (FUN_004b9ef0, DAT_0064b290-DAT_0064b2ec).

#include "NpcTradeWindow.h"
#include "BuildConfig.h"
#include "ClientVersion.h"
#include "Communication.h"
#include "Creatures.h"
#include "DialogElements.h"
#include "Events.h"
#include "Help.h"
#include "Inventory.h"
#include "MainWindow.h"
#include "Objects.h"
#include "Preferences.h"
#include "Skins.h"
#include "Status.h"
#include "Utils.h"
#include "graphics.h"
#include <algorithm>
#include <cstdint>

namespace {

// The texts, 8.60's.
const char *TextCloseWindow = "Close this window";
const char *TextMaximiseOrMinimise = "Maximise or minimise window";
const char *TextBuyItems = "Buy items from the NPC";
const char *TextBuyingItems = "You are currently buying items from the NPC";
const char *TextSellItems = "Sell items to the NPC";
const char *TextSellingItems = "You are currently selling items to the NPC";

// The sizes (DAT_0064b290-DAT_0064b2ec).
constexpr int ListBorder = 1;                       // DAT_0064b290
constexpr int Margin = 4;                           // DAT_0064b294
constexpr int LineSpacing = 2;                      // DAT_0064b298
constexpr int LineHeight = 12;                      // DAT_0064b29c
constexpr int PictureSize = 34;                     // DAT_0064b2a0: the slot of the ware's picture
constexpr int ButtonColumn = 43;                    // DAT_0064b2a4: the picture's and Ok's column
constexpr int TabsHeight = 28;                      // DAT_0064b2a8
constexpr int SummaryHeight = 66;                   // DAT_0064b2ac
constexpr int BuyButtonX = 74;                      // DAT_0064b2d8
constexpr int SellButtonX = 121;                    // DAT_0064b2e0
constexpr int OkButtonX = 121;                      // DAT_0064b2e8
constexpr int OkButtonY = PictureSize + 2 * Margin; // DAT_0064b2ec
constexpr int MaximumAmount = 100;
constexpr int AmountVisible = 11; // the scroll bar's slider
// A purchase in backpacks: so many of a ware go into one (2000 of a cumulative one), each costs 20 gold and weighs
// 18 oz.
constexpr int WaresPerBackpack = 20;
constexpr int CumulativePerBackpack = 2000;
constexpr int BackpackPrice = 20;
constexpr int BackpackWeight = 1800;

// The labels' fonts and the list's (DAT_0064b2b0, DAT_0064b2c4, DAT_0064b42c, DAT_0064b468).
TFont MakeFont(int Grey, int Alignment)
{
	TFont Font;
	Font.FontNumber = FONT_SMOOTH;
	Font.Color = TRGBColor(Grey, Grey, Grey);
	Font.Alignment = Alignment;
	return Font;
}
TFont CaptionFont() { return MakeFont(176, LEFT_ALIGN); }
TFont ValueFont() { return MakeFont(176, RIGHT_ALIGN); }
TFont WareFont() { return MakeFont(176, LEFT_ALIGN); }
TFont UnavailableWareFont() { return MakeFont(128, LEFT_ALIGN); }

// The original's FUN_0042bbb0 for the wide values: Value between Min and Max, in either order.
void LimitWide(std::int64_t *Value, std::int64_t Min, std::int64_t Max)
{
	if (Min > Max)
		std::swap(Min, Max);
	*Value = std::clamp(*Value, Min, Max);
}

bool IsCumulative(int Type)
{
	return Type > 0 && ObjectTypes().GetObjectFlag(Type, CUMULATIVE);
}

// FUN_0043fba0: how many of a ware the player can buy (Money, the capacity in 1/100 oz, the options IgnoreCapacity and
// BuyWithBackpacks) or sell (without SellEquipped, the equipped ones of the type are not counted); *Amount comes in
// as the most there is (100 to buy, the owned ones to sell) and leaves within 0 and that.
void LimitAmount(std::int64_t Money, bool Buy, int Type, std::int64_t Weight, std::int64_t Price, int *Amount)
{
	Limit(Amount, 0, MaximumAmount);
	if (!Buy) {
		if (!Preferences().GetSellEquipped()) {
			for (int Position = 1; Position <= 10; Position++) {
				const TObject *Obj = Inventory().GetBodyObject(Position);
				if (Obj->Type != 0 && Obj->Type == Type)
					*Amount -= ObjectTypes().GetObjectFlag(Obj->Type, CUMULATIVE) ? Obj->Data : 1;
			}
			if (*Amount < 0)
				*Amount = 0;
		}
		return;
	}
	const std::int64_t Capacity = PlayerState().GetCapacityHundredths();
	Weight = (std::max)(Weight, std::int64_t{1});
	Price = (std::max)(Price, std::int64_t{1});
	std::int64_t Count = Money / Price;
	if (!Preferences().GetIgnoreCapacity())
		LimitWide(&Count, 0, Capacity / Weight);
	// Patella-Plus: limited before the backpack loops, not after as 8.60 does, so they count down from at most 100; the
	// limits only get stricter as Count grows, so the result is the same.
	LimitWide(&Count, 0, MaximumAmount);
	if (Preferences().GetBuyWithBackpacks() && Count > 0) {
		const std::int64_t PerBackpack = IsCumulative(Type) ? CumulativePerBackpack : WaresPerBackpack;
		const auto Backpacks = [PerBackpack](std::int64_t Wares) { return (PerBackpack - 1 + Wares) / PerBackpack; };
		if (!Preferences().GetIgnoreCapacity()) {
			while (Capacity < Count * Weight + Backpacks(Count) * BackpackWeight
				|| Money < Count * Price + Backpacks(Count) * BackpackPrice)
				Count--;
		} else {
			while (Money < Count * Price + Backpacks(Count) * BackpackPrice)
				Count--;
		}
	}
	LimitWide(&Count, 0, MaximumAmount);
	Limit(Amount, 0, static_cast<int>(Count));
}

// FUN_004739a0, the range of the amount's scroll bar: without a callback.
void SetAmountRange(THorizontalScrollBarRange *Range, int Min, int Max, int Value, int Visible)
{
	PATELLA_ASSERT_VALUES(Min<=Max, Min, Max);
	Range->Min = Min;
	Range->Max = Max;
	Range->Enabled = Min != Max;
	if (!Range->Dragging)
		Range->Value = Value;
	Limit(&Range->Value, Min, Max);
	Range->Visible = Visible;
	Range->Arrange();
}

TSubWindow *GetNpcTradeWindow(const TMainWindow &MainWindow)
{
	if (MainWindow.DialogWindow == nullptr)
		return nullptr;
	return static_cast<TSubWindow *>(MainWindow.DialogWindow->GetContentWindow(NPC_TRADE_WINDOW));
}

TNpcTradeWindowBody *GetBody(const TSubWindow *Window)
{
	PATELLA_ASSERT(Window->GetBody()!=nullptr);
	return static_cast<TNpcTradeWindowBody *>(Window->GetBody());
}

// The opening minimised the inventory (FUN_004d2e90(1)); its close restores it (FUN_004d31b0(1)).
bool InventoryMinimised = false;

} // namespace

// --- The window ---------------------------------------------------------------------

// FUN_00442fe0: close (event 10) and minimise (9), the title and the trade icon (8.60's skin 0x99).
TSubWindow *CreateNpcTradeWindow()
{
	TNpcTradeWindowBody *Body = new TNpcTradeWindowBody;
	TSubWindow *Window = new TSubWindow(NPC_TRADE_WINDOW, Body, true, false);
	TSkinButton *CloseButton = new TSkinButton(0, 0, SKIN_CLOSE_BUTTON_UP, SKIN_CLOSE_BUTTON_DOWN, TCallback(Window, EVENT_WINDOW_CLOSE), TextCloseWindow, false);
	TSkinButton *MinimizeButton = new TSkinButton(0, 0, SKIN_MINIMISE_BUTTON_UP, SKIN_MINIMISE_BUTTON_DOWN, TCallback(Window, EVENT_WINDOW_MINIMISE), TextMaximiseOrMinimise, false);
	TLabel *Title = new TLabel(SkinProperties().SubWindow.TitleFont, "NPC Trade");
	TSkinIcon *Icon = new TSkinIcon(SKIN_TRADE_ICON);
	Window->SetSize(SkinProperties().SideBarWidth, Body->GetInitialHeight() + TSubWindow::GetFrameHeight());
	Window->SetCloseButton(CloseButton);
	Window->SetMinimizeButton(MinimizeButton);
	Window->SetIcon(Icon);
	Window->SetTitle(Title);
	Window->Arrange();
	return Window;
}

// FUN_004d6790 (message 0x3a): the window is made if it is not open, takes the wares in the shown mode, minimises the
// inventory when the column had no room for its least height, and gets the height of all wares.
void OpenNpcTradeWindow(TMainWindow &MainWindow)
{
	PATELLA_ASSERT(MainWindow.DialogWindow!=nullptr);
	const int FreeHeight = MainWindow.DialogWindow->GetFreeHeight();
	TSubWindow *Window = GetNpcTradeWindow(MainWindow);
	if (Window == nullptr) {
		Window = CreateNpcTradeWindow();
		MainWindow.DialogWindow->Rearrange(16, Window);
	}
	TNpcTradeWindowBody *Body = GetBody(Window);
	Body->Wares->SetWares(Body->Tabs->Buy);
	if (FreeHeight - Body->GetMinimumHeight() < 0 && MainWindow.SidePanel != nullptr
		&& MainWindow.SidePanel->HasContentWindow(INVENTORY_WINDOW)) {
		MainWindow.HandleEvent(EVENT_MINIMISE_INVENTORY);
		InventoryMinimised = true;
	}
	Window->SetSize(SkinProperties().SideBarWidth, Body->GetInitialHeight() + TSubWindow::GetFrameHeight());
}

// FUN_004d1f20 (message 0x3b): only into an open window.
void UpdateNpcTradeGoods(TMainWindow &MainWindow)
{
	const TSubWindow *Window = GetNpcTradeWindow(MainWindow);
	if (Window != nullptr) {
		TNpcTradeWindowBody *Body = GetBody(Window);
		Body->Summary->Money = Communication().NpcTradeMoney;
		Body->Wares->SetGoods(Communication().NpcTradeMoney);
	}
}

// FUN_004d7040 (message 0x3d).
void CloseNpcTradeWindow(TMainWindow &MainWindow)
{
	PATELLA_ASSERT(MainWindow.DialogWindow!=nullptr);
	TSubWindow *Window = GetNpcTradeWindow(MainWindow);
	if (Window != nullptr)
		MainWindow.DialogWindow->DeleteChild(Window);
	RestoreNpcTradeInventory(MainWindow);
}

// FUN_004d6c90 (messages 0x3d and 0x3e). Unlike 8.60, which forgets the minimising when the player restores the
// inventory himself, a small inventory the player minimised again himself is restored too.
void RestoreNpcTradeInventory(TMainWindow &MainWindow)
{
	if (!InventoryMinimised || MainWindow.SidePanel == nullptr)
		return;
	InventoryMinimised = false;
	if (MainWindow.SidePanel->HasContentWindow(SMALL_INVENTORY_WINDOW))
		MainWindow.HandleEvent(EVENT_MAXIMISE_INVENTORY);
}

// The game was left: the windows are gone, nothing is to be restored.
void ResetNpcTradeWindow()
{
	InventoryMinimised = false;
}

// Message 0x3c (FUN_004d2290): after a change of an option of the context menu.
void RefreshNpcTradeWindow()
{
	if (GUI().MainWindow == nullptr)
		return;
	const TSubWindow *Window = GetNpcTradeWindow(*GUI().MainWindow);
	if (Window != nullptr)
		GetBody(Window)->Wares->Refill();
}

// --- TNpcTradeTabs ------------------------------------------------------------------

// Buying is shown first.
TNpcTradeTabs::TNpcTradeTabs(TCallback _Callback)
{
	Callback = _Callback;
	Buy = true;
	BuyButton = new TTextToggleButton(0, 0, "Buy", SKIN_BUTTON_UP, SKIN_BUTTON_DOWN, TCallback(this, EVENT_NPC_TRADE_BUY),
		TextBuyItems, TextBuyingItems, Buy);
	InsertChild(BuyButton);
	SellButton = new TTextToggleButton(0, 0, "Sell", SKIN_BUTTON_UP, SKIN_BUTTON_DOWN, TCallback(this, EVENT_NPC_TRADE_SELL),
		TextSellItems, TextSellingItems, !Buy);
	InsertChild(SellButton);
}

// FUN_0043d070.
void TNpcTradeTabs::Draw(int Surface, int x, int y)
{
	PATELLA_ASSERT_VALUES(x>=0, x);
	PATELLA_ASSERT_VALUES(y>=0, y);
	DrawSkin(Surface, x, y, Width, Height, SKIN_BACKGROUND, 0, 0);
	TWindow::Draw(Surface, x, y);
}

// FUN_0043d460.
void TNpcTradeTabs::SetSize(int _Width, int _Height)
{
	TComponent::SetSize(_Width, _Height);
	SetChildPosition(BuyButton, BuyButtonX, Margin);
	SetChildPosition(SellButton, SellButtonX, Margin);
}

// FUN_0043d640: a click on either tab shows its mode, also a click on the shown one.
void TNpcTradeTabs::HandleEvent(int Event)
{
	if (Event == EVENT_NPC_TRADE_BUY)
		Buy = true;
	else if (Event == EVENT_NPC_TRADE_SELL)
		Buy = false;
	else
		return;
	BuyButton->State = Buy;
	SellButton->State = !Buy;
	Callback.Send();
}

// --- TNpcTradeWares -----------------------------------------------------------------

// FUN_0043d830: the list (FUN_004810a0) sends its selection to the same receiver.
TNpcTradeWares::TNpcTradeWares(TCallback _Callback)
{
	Callback = _Callback;
	Money = 0;
	Buy = true;
	List = new TFontListBox(Callback, TCallback(nullptr, 0));
	InsertChild(List);
}

// FUN_0043dfb0.
void TNpcTradeWares::SetSize(int _Width, int _Height)
{
	TComponent::SetSize(_Width, _Height);
	SetChildArea(List, TRect(0, 0, 0, 0));
}

// FUN_0043e190: three lines.
int TNpcTradeWares::GetMinimumHeight()
{
	return LineHeight * 3 + LineSpacing * 5 + ListBorder * 2;
}

// FUN_0043e340: every line.
int TNpcTradeWares::GetContentHeight()
{
	const int Content = List->GetNumberOfLines() * (LineHeight + LineSpacing) + (LineSpacing + ListBorder) * 2;
	return (std::max)(Content, GetMinimumHeight());
}

// FUN_0043e510: the menu of the shown mode, anywhere on the list (without the entries a developer fixed, BuildConfig.h).
bool TNpcTradeWares::RightButtonUp([[maybe_unused]] int x, [[maybe_unused]] int y, [[maybe_unused]] int Flags)
{
	using namespace patella::buildconfig;
	if (Buy) {
		if constexpr (!IsForced(OptionSortOrderBuy) || !IsForced(OptionBuyWithBackpacks) || !IsForced(OptionIgnoreCapacity))
			Interaction().AddMessage(MESSAGE_NPC_TRADE_MENU, 1, 0);
	} else {
		if constexpr (!IsForced(OptionSortOrderSell) || !IsForced(OptionSellEquipped))
			Interaction().AddMessage(MESSAGE_NPC_TRADE_MENU, 0, 0);
	}
	return true;
}

// FUN_0044b980: the wares of 0x7a, none owned yet.
void TNpcTradeWares::SetWares(bool _Buy)
{
	Wares.clear();
	for (const TNpcTradeOffer &Offer : Communication().NpcTradeOffers)
		Wares.push_back({Offer.Type, Offer.Data, Offer.Name, Offer.Weight, Offer.BuyPrice, Offer.SellPrice, 0, -1});
	Buy = _Buy;
	Refill();
}

// FUN_0044bc30: the money and the owned goods of 0x7b, the first good of a ware's type its amount.
void TNpcTradeWares::SetGoods(std::int64_t _Money)
{
	Money = _Money;
	for (TNpcTradeWare &Ware : Wares) {
		Ware.Owned = 0;
		for (const TNpcTradeGood &Good : Communication().NpcTradeGoods) {
			if (Good.Type != 0 && Good.Type == Ware.Type) {
				Ware.Owned = Good.Amount;
				break;
			}
		}
	}
	Refill();
}

// FUN_0044bf40.
void TNpcTradeWares::SetMode(bool _Buy)
{
	Buy = _Buy;
	Refill();
}

// FUN_00448fc0: the list again, the selected ware kept selected. Sorted (FUN_0042bc30) by the price, by the weight to
// buy or the owned amount to sell (the most first), else by the name, which also orders equal ones. A ware the NPC
// does not trade in this mode is left out.
void TNpcTradeWares::Refill()
{
	int SelectedType = 0;
	int SelectedData = 0;
	const int Selected = List->GetSelection();
	if (In(Selected, 0, static_cast<int>(Wares.size()) - 1)) {
		for (const TNpcTradeWare &Ware : Wares) {
			if (Ware.Line == Selected) {
				SelectedType = Ware.Type;
				SelectedData = Ware.Data;
				break;
			}
		}
	}
	int NewSelection = -1;
	List->Clear();
	const int Order = Buy ? Preferences().GetSortOrderBuy() : Preferences().GetSortOrderSell();
	std::sort(Wares.begin(), Wares.end(), [Order, this](const TNpcTradeWare &a, const TNpcTradeWare &b) {
		if (Order == 1) {
			const std::int64_t PriceA = Buy ? a.BuyPrice : a.SellPrice;
			const std::int64_t PriceB = Buy ? b.BuyPrice : b.SellPrice;
			if (PriceA != PriceB)
				return PriceA < PriceB;
		} else if (Order == 2) {
			if (Buy && a.Weight != b.Weight)
				return a.Weight < b.Weight;
			if (!Buy && a.Owned != b.Owned)
				return a.Owned > b.Owned;
		}
		return CompareStrings(a.Name.c_str(), b.Name.c_str(), -1) < 0;
	});
	int Line = 0;
	for (TNpcTradeWare &Ware : Wares) {
		const std::int64_t Price = Buy ? Ware.BuyPrice : Ware.SellPrice;
		if (Price < 1) {
			Ware.Line = -1;
			continue;
		}
		TFixedString<55> Text;
		Text.Format("{}: {} gold, {}.{:02} oz", Ware.Name, Price, Ware.Weight / 100, Ware.Weight % 100);
		int Maximum = Buy ? MaximumAmount : Ware.Owned;
		if (Maximum >= 1)
			LimitAmount(Money, Buy, Ware.Type, Ware.Weight, Ware.BuyPrice, &Maximum);
		List->AddLine(Text, Maximum < 1 ? UnavailableWareFont() : WareFont());
		if (SelectedType != 0 && SelectedType == Ware.Type && SelectedData == Ware.Data)
			NewSelection = Line;
		Ware.Line = Line;
		Line++;
	}
	List->SetSelection(NewSelection);
	Callback.Send();
}

// FUN_0043e6c0: the selected ware, its weight only to buy; the most there is: 100 to buy, the owned ones to sell.
// Nothing selected: an empty name and zeros.
void TNpcTradeWares::GetSelectedWare(TFixedString<35> *Name, int *Type, int *Data, std::int64_t *Weight,
	std::int64_t *Price, int *Maximum) const
{
	PATELLA_ASSERT(Name!=nullptr);
	Name->Assign("");
	*Type = 0;
	*Data = 0;
	*Weight = 0;
	*Price = 0;
	*Maximum = 0;
	const int Selected = List->GetSelection();
	if (Wares.empty() || !In(Selected, 0, static_cast<int>(Wares.size()) - 1))
		return;
	for (const TNpcTradeWare &Ware : Wares) {
		if (Ware.Line == Selected) {
			Name->Assign(Ware.Name.c_str());
			*Type = Ware.Type;
			*Data = Ware.Data;
			if (!Buy) {
				*Price = Ware.SellPrice;
				*Maximum = Ware.Owned;
				return;
			}
			*Weight = Ware.Weight;
			*Price = Ware.BuyPrice;
			*Maximum = MaximumAmount;
			return;
		}
	}
}

// --- TNpcTradeSummary ---------------------------------------------------------------

// FUN_0043ea50: the captions and their values, the amount 0 to 100.
TNpcTradeSummary::TNpcTradeSummary()
{
	AmountBar = new THorizontalScrollBar(0, MaximumAmount, 0, AmountVisible, 1, TCallback(this, EVENT_NPC_TRADE_AMOUNT));
	InsertChild(AmountBar);
	AmountCaption = new TLabel(CaptionFont(), "Amount:");
	InsertChild(AmountCaption);
	AmountValue = new TLabel(ValueFont(), "1");
	InsertChild(AmountValue);
	PriceCaption = new TLabel(CaptionFont(), "Price:");
	InsertChild(PriceCaption);
	PriceValue = new TLabel(ValueFont(), "0");
	InsertChild(PriceValue);
	MoneyCaption = new TLabel(CaptionFont(), "Money:");
	InsertChild(MoneyCaption);
	MoneyValue = new TLabel(ValueFont(), "0");
	InsertChild(MoneyValue);
	Text.Assign("");
	OkButton = new TTextButton(0, 0, "Ok", TCallback(this, 1), Text);
	InsertChild(OkButton);
	Money = 0;
	Buy = true;
	Name.Assign("");
	Type = 0;
	Data = 0;
	Price = 0;
}

// FUN_0043ef80: the background, the slot of the picture right of the captions and the selected ware in it.
void TNpcTradeSummary::Draw(int Surface, int x, int y)
{
	PATELLA_ASSERT_VALUES(x>=0, x);
	PATELLA_ASSERT_VALUES(y>=0, y);
	DrawSkin(Surface, x, y, Width, Height, SKIN_BACKGROUND, 0, 0);
	const int SlotX = Width - Margin - PictureSize + x;
	const int SlotY = Margin + y;
	DrawSkin(Surface, SlotX, SlotY, PictureSize, PictureSize, SKIN_CONTAINER_SLOT, 0, 0);
	if (Type > 0) {
		const TRect Picture(SlotX + 1, SlotY + 1, PictureSize - 2, PictureSize - 2);
		Graphics().DrawObject(Surface, Picture.x, Picture.y, Picture.width, TObject{Type, Data, 0}, TRGBColor(0, 0, 0),
			Picture, SkinProperties().ObjectCountFont, false);
	}
	TWindow::Draw(Surface, x, y);
}

// FUN_0043f4c0: the scroll bar, then a line each for the amount, the price and the money left of the picture, Ok
// below the picture.
void TNpcTradeSummary::SetSize(int _Width, int _Height)
{
	TComponent::SetSize(_Width, _Height);
	const int TextWidth = _Width - 3 * Margin - ButtonColumn;
	const int Step = Margin + LineHeight;
	SetChildArea(AmountBar, TRect(Margin, Margin, TextWidth, LineHeight));
	int y = Margin + Step;
	SetChildArea(AmountCaption, TRect(Margin, y, TextWidth, LineHeight));
	SetChildArea(AmountValue, TRect(Margin, y, TextWidth, LineHeight));
	y += Step;
	SetChildArea(PriceCaption, TRect(Margin, y, TextWidth, LineHeight));
	SetChildArea(PriceValue, TRect(Margin, y, TextWidth, LineHeight));
	SetChildArea(MoneyCaption, TRect(Margin, y + Step, TextWidth, LineHeight));
	SetChildArea(MoneyValue, TRect(Margin, y + Step, TextWidth, LineHeight));
	SetChildPosition(OkButton, OkButtonX, OkButtonY);
}

// FUN_0043f7d0.
bool TNpcTradeSummary::LeftButtonDown(int x, int y, int Flags)
{
	TWindow::LeftButtonDown(x, y, Flags);
	return true;
}

// FUN_00449380 and FUN_00449540: either button looks at the picture.
bool TNpcTradeSummary::LeftButtonUp(int x, int y, int Flags)
{
	Look(x, y);
	TWindow::LeftButtonUp(x, y, Flags);
	return true;
}

bool TNpcTradeSummary::RightButtonUp(int x, int y, int Flags)
{
	Look(x, y);
	TWindow::RightButtonUp(x, y, Flags);
	return true;
}

// FUN_00449700.
void TNpcTradeSummary::HandleEvent(int Event)
{
	if (Event == EVENT_NPC_TRADE_AMOUNT)
		Update();
	else if (Event == 1)
		Confirm();
}

// FUN_004498b0: a newly selected ware starts at 1 to buy, at all of them to sell; the same type keeps the amount.
// Maximum is limited by LimitAmount; without any, the scroll bar is off at 0.
void TNpcTradeSummary::SetWare(bool _Buy, const char *_Name, int _Type, int _Data, std::int64_t Weight,
	std::int64_t _Price, int Maximum)
{
	PATELLA_ASSERT(_Name!=nullptr);
	int Amount = _Buy ? 0 : MaximumAmount;
	if (_Type == Type)
		Amount = AmountBar->Range->Value;
	Buy = _Buy;
	Name.Assign(_Name);
	Type = _Type;
	Data = _Data;
	Price = _Price;
	LimitAmount(Money, _Buy, _Type, Weight, _Price, &Maximum);
	if (Maximum == 0)
		Amount = 0;
	else
		Limit(&Amount, 1, Maximum);
	SetAmountRange(AmountBar->Range, Maximum != 0 ? 1 : 0, Maximum, Amount, AmountVisible);
	Update();
}

// FUN_0043fed0: a purchase in backpacks costs 20 gold for each backpack started.
void TNpcTradeSummary::Update()
{
	int Amount = AmountBar->Range->Value;
	Limit(&Amount, 0, MaximumAmount);
	TFixedString<16> Value;
	Value.Format("{}", Amount);
	AmountValue->SetText(Value, false);
	const int PerBackpack = IsCumulative(Type) ? CumulativePerBackpack : WaresPerBackpack;
	std::int64_t Backpacks = 0;
	if (Buy && Preferences().GetBuyWithBackpacks())
		Backpacks = static_cast<std::int64_t>((PerBackpack - 1 + Amount) / PerBackpack) * BackpackPrice;
	const std::int64_t Total = Price * Amount + Backpacks;
	Value.Format("{}", Total);
	PriceValue->SetText(Value, false);
	Value.Format("{}", Money);
	MoneyValue->SetText(Value, false);
	if (Type < 1 || Amount < 1)
		Text.Format("Please select an item you want to {}", Buy ? "buy" : "sell");
	else
		Text.Format("{} {}x {} for {} gold", Buy ? "Buy" : "Sell", Amount, Name, Total);
}

// FUN_0043f980: a click on the picture (its slot and one pixel beyond) looks at the ware (SendLookInShop).
void TNpcTradeSummary::Look(int x, int y) const
{
	const int SlotX = Width - Margin - PictureSize;
	if (Type != 0 && In(x, SlotX, SlotX + 1 + PictureSize) && In(y, Margin, PictureSize + 1 + Margin))
		Communication().SendLookInShop(Type, Data);
}

// FUN_004401d0: Ok buys or sells the amount, 1 to 100, with the options.
void TNpcTradeSummary::Confirm() const
{
	if (Type == 0)
		return;
	int Amount = AmountBar->Range->Value;
	if (Amount <= 0)
		return;
	Limit(&Amount, 1, MaximumAmount);
	if (!Buy)
		Communication().SendSell(Type, Data, Amount, Preferences().GetSellEquipped());
	else
		Communication().SendPurchase(Type, Data, Amount, Preferences().GetIgnoreCapacity(), Preferences().GetBuyWithBackpacks());
}

// --- TNpcTradeWindowBody ------------------------------------------------------------

// FUN_004403e0.
TNpcTradeWindowBody::TNpcTradeWindowBody()
{
	Tabs = new TNpcTradeTabs(TCallback(this, EVENT_NPC_TRADE_MODE));
	InsertChild(Tabs);
	Wares = new TNpcTradeWares(TCallback(this, EVENT_NPC_TRADE_SELECTED));
	InsertChild(Wares);
	Summary = new TNpcTradeSummary;
	InsertChild(Summary);
}

// FUN_00440820: the tabs on top, the summary at the bottom, the list between them. The height is limited as
// TTradeWindowBody::SetSize does it.
void TNpcTradeWindowBody::SetSize(int _Width, int _Height)
{
	int Maximum = GetMaximumHeight();
	int Minimum = GetMinimumHeight();
	const int Lower = (std::min)(Maximum, Minimum);
	Maximum = GetMaximumHeight();
	Minimum = GetMinimumHeight();
	Limit(&_Height, Lower, (std::max)(Maximum, Minimum));
	TWindow::SetSize(_Width, _Height);
	SetChildArea(Tabs, TRect(0, 0, 0, TabsHeight));
	SetChildArea(Wares, TRect(0, TabsHeight, 0, _Height - SummaryHeight - TabsHeight));
	SetChildArea(Summary, TRect(0, -SummaryHeight, 0, SummaryHeight));
	Arrange();
}

// FUN_00440d80.
int TNpcTradeWindowBody::GetMinimumHeight()
{
	return Wares->GetMinimumHeight() + SummaryHeight + TabsHeight;
}

// FUN_004410d0.
int TNpcTradeWindowBody::GetInitialHeight()
{
	return GetMaximumHeight();
}

// FUN_00440f20: every ware.
int TNpcTradeWindowBody::GetMaximumHeight()
{
	return Wares->GetContentHeight() + SummaryHeight + TabsHeight;
}

int TNpcTradeWindowBody::GetContentHeight()
{
	return GetMinimumHeight();
}

// FUN_00440af0.
bool TNpcTradeWindowBody::HelpMouseMove([[maybe_unused]] int x, [[maybe_unused]] int y)
{
	Help().SetHandle(HELP_NPC_TRADE);
	const TComponent *Frame = GetParent();
	PATELLA_ASSERT(Frame!=nullptr);
	Help().SetSize(Frame->Width, Frame->Height);
	Help().MovePosition(-OffsetX, -OffsetY);
	return true;
}

// FUN_0044c0e0.
void TNpcTradeWindowBody::HandleEvent(int Event)
{
	if (Event == EVENT_NPC_TRADE_MODE) {
		Wares->SetMode(Tabs->Buy);
	} else if (Event == EVENT_NPC_TRADE_SELECTED) {
		TFixedString<35> Name;
		int Type, Data, Maximum;
		std::int64_t Weight, Price;
		Wares->GetSelectedWare(&Name, &Type, &Data, &Weight, &Price, &Maximum);
		Summary->SetWare(Tabs->Buy, Name, Type, Data, Weight, Price, Maximum);
	}
}

// FUN_00440660, the destructor: 0x7c at every close, as 8.60, also after the server's 0x7c. The inventory is restored
// after the message.
void TNpcTradeWindowBody::OnClose()
{
	try {
		Communication().SendCloseNpcTrade();
		Interaction().AddMessage(MESSAGE_NPC_TRADE_CLOSED, 0, 0);
	} catch (...) {
		CloseWhileUnwinding([this] { TSubWindowBody::OnClose(); });
		throw;
	}
	TSubWindowBody::OnClose();
}

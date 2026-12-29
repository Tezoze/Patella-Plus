// NpcTradeWindow.cpp (Patella-Plus, not in the original 7.72): the client's side of 8.60's NPC trade window; see
// NpcTradeWindow.h. The addresses are Tibia.exe 8.60's.

#include "NpcTradeWindow.h"
#include "Creatures.h"
#include "DialogWindow.h"
#include "Events.h"
#include "Inventory.h"
#include "MainWindow.h"
#include "Objects.h"
#include "Preferences.h"
#include "Status.h"
#include "Utils.h"
#include "mods/ClientScreen.h"
#include "mods/Mods.h"
#include <algorithm>
#include <cstdint>

namespace {

constexpr int MaximumAmount = 100;
// A purchase in backpacks: so many of a ware go into one (2000 of a cumulative one), each costs 20 gold and weighs
// 18 oz.
constexpr int WaresPerBackpack = 20;
constexpr int CumulativePerBackpack = 2000;
constexpr int BackpackPrice = 20;
constexpr int BackpackWeight = 1800;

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

} // namespace

int WaresPerBackpackOf(int Type)
{
	return IsCumulative(Type) ? CumulativePerBackpack : WaresPerBackpack;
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
		const std::int64_t PerBackpack = WaresPerBackpackOf(Type);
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

namespace {

// The opening minimised the inventory (FUN_004d2e90(1)); its close restores it (FUN_004d31b0(1)).
bool InventoryMinimised = false;

// The window at its least: the tabs, three lines and the summary (DAT_0064b290-DAT_0064b2ac). It is LEAST in
// game_npctrade's main.luau.
constexpr int LeastWindowHeight = 28 + 12 * 3 + 2 * 5 + 1 * 2 + 66;
int LastWares = 0;
int ShownWares = 0; // 0: there is no room for them yet

} // namespace

// --- The window ---------------------------------------------------------------------

int ShownNpcTradeWares()
{
	return ShownWares;
}

// FUN_004d6790 (message 0x3a): the window is made if it is not open, minimises the inventory when there was no room for its
// least height, takes the wares in the shown mode, and wants the height of all wares. Patella-Plus: a module makes the
// window. It is called twice: first without wares, for the least height, then with them. The modules make the room,
// each step's before the next one, so that the windows end as high as they did when the column did it; for that
// Control.cpp calls this between two packets.
void OpenNpcTradeWindow(TMainWindow &MainWindow)
{
	if (!patella::IsPartClaimed(NPC_TRADE_WINDOW)) {
		patella::RefuseTrade(NPC_TRADE_WINDOW);
		return;
	}
	const int FreeHeight = patella::FreePartRoom();
	if (!patella::IsPartOpen(NPC_TRADE_WINDOW)) {
		ShownWares = 0;
		patella::OpenPart(NPC_TRADE_WINDOW, nullptr);
		Mods().Settle();
	}
	if (!patella::IsPartOpen(NPC_TRADE_WINDOW)) // the modules had no room at all
		return;
	if (FreeHeight < LeastWindowHeight && patella::IsPartOpen(INVENTORY_WINDOW)) {
		MainWindow.HandleEvent(EVENT_MINIMISE_INVENTORY);
		InventoryMinimised = true;
		Mods().Settle(); // before the window has other heights: until now it may be higher than the whole column
		if (!patella::IsPartOpen(NPC_TRADE_WINDOW))
			return;
	}
	ShownWares = ++LastWares;
	patella::OpenPart(NPC_TRADE_WINDOW, nullptr);
}

// FUN_004d7040 (message 0x3d).
void CloseNpcTradeWindow(TMainWindow &MainWindow)
{
	if (patella::IsPartOpen(NPC_TRADE_WINDOW)) // 0x7c goes back, as 8.60 does
		patella::EndTrade(NPC_TRADE_WINDOW);
	RestoreNpcTradeInventory(MainWindow);
}

// FUN_004d6c90 (messages 0x3d and 0x3e). Unlike 8.60, which forgets the minimising when the player restores the
// inventory himself, a small inventory the player minimised again himself is restored too.
void RestoreNpcTradeInventory(TMainWindow &MainWindow)
{
	if (!InventoryMinimised)
		return;
	InventoryMinimised = false;
	if (patella::IsPartOpen(SMALL_INVENTORY_WINDOW))
		MainWindow.HandleEvent(EVENT_MAXIMISE_INVENTORY);
}

// The game was left: the windows are gone, nothing is to be restored.
void ResetNpcTradeWindow()
{
	InventoryMinimised = false;
}

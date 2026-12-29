// NpcTradeWindow.h (Patella-Plus, not in the original 7.72): the client's side of 8.60's NPC trade window (Tibia.exe 8.60
// FUN_00442fe0), which the module game_npctrade makes: a window with the identifier NPC_TRADE_WINDOW.
//
// The server's packets 0x7a (the wares), 0x7b (the money and the owned goods) and 0x7c (the end) open, fill and close
// it (Control.cpp); the player's close sends 0x7c (SendCloseNpcTrade). Here is how it opens in a full column, and how
// many of a ware the player can buy or sell. The context menu of its list (ContextMenus.h's TNpcTradeContextMenu) sets
// the options SortOrderBuy, SortOrderSell, BuyWithBackpacks, IgnoreCapacity and SellEquipped (Preferences.h).

#pragma once

#include "common.h" // IWYU pragma: keep (first: it configures the CRT for the headers after it)
#include <cstdint>

class TMainWindow; // MainWindow.h

// The dialog column's identifier of the NPC trade window (Tibia.exe 8.60's window 10). An enumerator for the reason in
// GUI.h.
enum : int { NPC_TRADE_WINDOW = 10 }; // NOLINT(cppcoreguidelines-use-enum-class): an int constant

// So many wares go into one backpack.
[[nodiscard]] int WaresPerBackpackOf(int Type);
// How many of a ware the player can buy (with that Money, the capacity and the options) or sell (with the options);
// *Amount comes in as the most there is and leaves within 0 and that, and 100.
void LimitAmount(std::int64_t Money, bool Buy, int Type, std::int64_t Weight, std::int64_t Price, int *Amount);
// The number of the wares that the module may show, another one for each 0x7a; 0 until there is room for them.
[[nodiscard]] int ShownNpcTradeWares();

// Control.cpp's: the wares came (0x7a: the window opens, or shows them), the end (0x7c), the window closed
// (MESSAGE_NPC_TRADE_CLOSED: the inventory the opening minimised is restored), the game left.
void OpenNpcTradeWindow(TMainWindow &MainWindow);
void CloseNpcTradeWindow(TMainWindow &MainWindow);
void RestoreNpcTradeInventory(TMainWindow &MainWindow);
void ResetNpcTradeWindow();

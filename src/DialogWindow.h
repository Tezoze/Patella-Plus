// DialogWindow.h: the numbers of the side bar's windows, and the holder of a mod's window.
//
// The windows, their columns and the frames around them are the modules' (mods/ClientScreen.h, Patella-Plus).

#pragma once

#include "GUI.h"
#include "graphics.h"
#include <climits>

// The trade with another player.
inline constexpr int TRADE_WINDOW = 8;
// A container's window: this plus the container number. An enumerator for the reason in GUI.h.
enum : int { CONTAINER_WINDOW = 0x40 }; // NOLINT(cppcoreguidelines-use-enum-class): an int constant
// The other identifiers. The first five are the side panel's fixed windows, the others those that the buttons open and
// close.
// They are also the numbers of Patella.ini's OpenDialogs and, for the three with a stored height, ContentWindow.
// Enumerators for the reason in GUI.h.
enum : int { // NOLINT(cppcoreguidelines-use-enum-class): int constants
	INVENTORY_WINDOW = 1,
	SMALL_INVENTORY_WINDOW = 2, // the minimised inventory, in the place of INVENTORY_WINDOW
	AUTOMAP_WINDOW = 3,
	STATUS_WINDOW = 4, // the hit point and mana bars
	BUTTONS_WINDOW = 5,
	SKILLS_WINDOW = 6,
	BATTLE_WINDOW = 7,
	BUDDYLIST_WINDOW = 9, // the VIP list
	MOD_WINDOW = 11,      // Patella-Plus: every window of a mod (ModFrames.h; 10 is NpcTradeWindow.h's)
};

// The content of a TSubWindow.
class TSubWindowBody : public TWindow {
public:
	// A double click on the body is taken (it does not minimize the window).
	bool LeftButtonDoubleClick([[maybe_unused]] int x, [[maybe_unused]] int y, [[maybe_unused]] int Flags) override { return true; }
	virtual int GetInitialHeight() = 0; // the window's, without its frame
	virtual int GetMaximumHeight() { return INT_MAX; }
};

// Holds a body for the modules' screen (mods/ClientScreen.h), which draws the frame around it: the mods' windows.
class TSubWindow final : public TWindow {
public:
	TSubWindow(const TSubWindow &) = delete;
	TSubWindow &operator=(const TSubWindow &) = delete;
	explicit TSubWindow(TSubWindowBody *_Body);
	~TSubWindow() override { CheckClosed("TSubWindow"); }
	void SetSize(int Width, int Height) override;
	int GetMinimumHeight() override { return Body->GetMinimumHeight(); }
	void HandleEvent(int Event) override;
	static int GetFrameHeight(); // the title bar and the bottom edge

	TSubWindowBody *Body; // the only child
};

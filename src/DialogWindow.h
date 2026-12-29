// DialogWindow.h: the windows of the side bar.
//
// TContentWindow is the base of them all: an identifier and an optional tiled
// background (skin 7). ContentWindows.cpp's side-bar windows derive from it
// directly. TSubWindow holds a body (the content, made by ContentWindows.cpp).
// The columns and the frames around the windows are the modules'
// (mods/ClientScreen.h, Patella-Plus).

#pragma once

#include "GUI.h"
#include "graphics.h"
#include <climits>
#include <string>

// The dialog window's identifier of the trade window ("HasContentWindow(TRADE_WINDOW)", MainWindow.cpp). The skill,
// battle and VIP windows are 6, 7 and 9, a container's window is 0x40 plus the container number. Here, where both of
// its users (MainWindow.cpp and ContentWindows.cpp's CreateTradeWindow) find it without ContentWindows.cpp including
// MainWindow.h.
inline constexpr int TRADE_WINDOW = 8;
// A container's window: this plus the container number. An enumerator for the reason in GUI.h.
enum : int { CONTAINER_WINDOW = 0x40 }; // NOLINT(cppcoreguidelines-use-enum-class): an int constant
// The other identifiers, named as TRADE_WINDOW is, after the windows' classes and creators (ContentWindows.h). The
// first five are the side panel's fixed windows, the others the dialog window's, which the buttons open and close.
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

// A window of the side bar. Identifier: 1 and 2 the two inventory
// windows, 3 the automap, 4 the status bars, 5 the buttons, 6 skills, 7 battle, TRADE_WINDOW
// (8, above), 9 VIP, 0x40 plus the number of a container.
class TContentWindow : public TWindow {
public:
	TContentWindow(int _Identifier, bool _Background);
	void Draw(int Surface, int x, int y) override;

	int Identifier;
	bool Background; // draw the tiled skin 7 behind the children
};

// The content of a TSubWindow (ContentWindows.h's bodies derive from it; here, so that DialogWindow.cpp, which calls
// its virtual functions, does not include ContentWindows.h).
class TSubWindowBody : public TWindow {
public:
	// A double click on the body is taken (it does not minimize the window);
	// the VIP body overrides it.
	bool LeftButtonDoubleClick([[maybe_unused]] int x, [[maybe_unused]] int y, [[maybe_unused]] int Flags) override { return true; }
	virtual int GetInitialHeight() = 0; // the creators size the window with it
	virtual int GetMaximumHeight() { return INT_MAX; }
	virtual int GetContentHeight() = 0;
};

// TSubWindow::Arrange's call of a container body's UpdateUpButton (TContainerWindowBody, ContentWindows.h), defined in
// ContentWindows.cpp where that class is complete.
void UpdateContainerUpButton(TSubWindowBody *Body);

// Holds a body for the modules' screen (mods/ClientScreen.h), which draws the frame around it: the containers and the
// battle, VIP, trade and mods' windows. The body fills it.
class TSubWindow final : public TContentWindow {
public:
	TSubWindow(const TSubWindow &) = delete;
	TSubWindow &operator=(const TSubWindow &) = delete;
	TSubWindow(int _Identifier, TSubWindowBody *_Body, const char *_Title = "");
	~TSubWindow() override { CheckClosed("TSubWindow"); }
	void SetSize(int Width, int Height) override;
	int GetMinimumHeight() override { return Body->GetMinimumHeight(); }
	void Arrange() override;
	void HandleEvent(int Event) override;
	static int GetFrameHeight(); // the title bar and the bottom edge
	[[nodiscard]] TSubWindowBody *GetBody() const { return Body; }

	TSubWindowBody *Body; // the only child
	std::string Title;    // for the modules
	int IconType = 0;     // a container's object, for the modules

protected:
	void OnClose() override; // the preferences
};

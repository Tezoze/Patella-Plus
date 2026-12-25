// ContentWindows.h: the windows of the side bar and of the dialog column.
//
// MainWindow.cpp makes them, and the modules' screen (ScreenWindow.h,
// Patella-Plus) says where they are. The side panel holds the side-bar windows, TContentWindows with
// fixed contents: the inventory (identifier 1, a plain TContentWindow with a
// TInventoryView and a TCombatControls, made by CreateInventoryWindow), the
// small inventory (2, TSmallInventoryWindow), the automap (3,
// TAutomapWindow: a TAutomapView, a TCompassRose and buttons), the status
// bars (4, TStatusWindow) and the buttons that open the skill, battle and
// VIP windows (5, TButtonsWindow). The dialog column holds TSubWindows with a
// body (TSubWindowBody): the containers (0x40 plus the container number), the
// skills (6), the battle list (7), the trade (8, TRADE_WINDOW) and the VIP
// list (9). The Create* functions build those windows with their buttons,
// icon and title and size them before MainWindow.cpp opens them as parts of
// the modules' screen, which keep of the frame only the icon and the title
// (mods/ClientScreen.h).

#pragma once

#include "common.h" // IWYU pragma: keep (first: it configures the CRT for the headers after it)
#include "GUI.h"
#include "DialogWindow.h"
#include "Map.h" // TMark
#include "DialogElements.h"
#include "types/FixedString.h"
#include <memory>

class TSkillContextMenu; // ContextMenus.h

// --- The side-bar windows -------------------------------------------------------

// Identifier 5: the buttons that open and close the skill, battle and VIP
// windows (pressed while the window is open) and "Logout". Their events go to the main window (14 skills, 15
// battle, 22 VIP, 507 logout).
class TButtonsWindow : public TContentWindow {
public:
	TButtonsWindow(TWindow *Receiver);
	void Draw(int Surface, int x, int y) override;
	bool HelpMouseMove(int x, int y) override;

	TTextToggleButton *SkillsButton;
	TTextToggleButton *BattleButton;
	TTextToggleButton *BuddyButton;
	TTextButton *LogoutButton;
};

// The map of the automap window: 106x106 pixels around ViewX/ViewY/ViewZ of
// its parent, one automap point per Zoom/2 pixels.
class TAutomapView final : public TElement {
public:
	void Draw(int Surface, int x, int y) override;
	bool LeftButtonUp(int x, int y, int Flags) override;
	bool RightButtonUp(int x, int y, int Flags) override;
	virtual TMark GetMark(int x, int y);

private:
	bool MarksHighlighted{}; // Patella-Plus: 8.60's mark highlight, as last drawn (Help.h)
};

// The compass rose of the automap window: a click on one of its five areas
// (the middle and the four directions) centres or scrolls the map.
class TCompassRose final : public TElement {
public:
	TCompassRose(int _RoseSkin);
	void Draw(int Surface, int x, int y) override;
	bool LeftButtonUp(int x, int y, int Flags) override;
	void MouseHover(int x, int y) override;

	int RoseSkin;
};

// Identifier 3: the automap with its view, the compass rose and the buttons
// for the floor and the zoom. The shown area follows the player (Centred)
// until it is scrolled; Changed asks the view to redraw.
class TAutomapWindow : public TContentWindow {
public:
	TAutomapWindow();
	~TAutomapWindow() override;
	bool HelpMouseMove(int x, int y) override;
	void MouseHover(int x, int y) override;
	void Arrange() override;
	void HandleEvent(int Event) override;
	void Scroll(int Direction);

	TAutomapView *View;
	TTextButton *CentreButton;    // event 106
	TSkinButton *FloorUpButton;   // event 3
	TSkinButton *FloorDownButton; // event 4
	TSkinButton *ZoomInButton;    // event 107
	TSkinButton *ZoomOutButton;   // event 108
	TCompassRose *CompassRose;
	bool Changed; // the view must be redrawn
	bool Centred; // the view follows the player
	int ViewX;    // the centre of the view
	int ViewY;
	int ViewZ;
	int PlayerX; // the player's position when the view was scrolled
	int PlayerY;
	int PlayerZ;
	int Zoom; // 1, 2, 4 or 8 (Preferences.cpp's AutomapZoom)

protected:
	void OnClose() override; // the zoom and the hotkeys
};

// The capacity and the soul points of the inventory (CapacityLabel, SoulLabel).
class TCapacityLabel final : public TElement {
public:
	// The constructor and the destructor are the implicit ones.
	void Draw(int Surface, int x, int y) override;
};
class TSoulLabel final : public TElement {
public:
	// The constructor and the destructor are the implicit ones.
	void Draw(int Surface, int x, int y) override;
};

// The icons of the player's states (poisoned, burning, ...) in a row: in the
// inventory (IsLarge, ten icons) or in the small inventory (nine).
// Patella-Plus: in 7.40 centred in a box, in both six icons.
class TPlayerStates final : public TElement {
public:
	TPlayerStates(bool islarge);
	void Draw(int Surface, int x, int y) override;
	void MouseHover(int x, int y) override;
	[[nodiscard]] int GetNumberOfIcons() const;
	[[nodiscard]] int GetIconAt(int x, int y) const;
	int GetIcon(int Position);
	[[nodiscard]] TGUIPoint GetIconPosition(int Position) const; // Patella-Plus

	bool IsLarge;
	bool IsBox;   // Patella-Plus: 7.40's
	int MaxIcons; // 10 or 9, 6 in 7.40
};

// Identifier 2: the small inventory, a drop area for the body slots (skin
// 99) with the combat controls, the "maximise" button, capacity, soul and
// the states.
class TSmallInventoryWindow final : public TContentWindow {
public:
	TSmallInventoryWindow();
	void Draw(int Surface, int x, int y) override;
	bool LeftButtonUp(int x, int y, int Flags) override;
	bool HelpMouseMove(int x, int y) override;
};

// The inventory's ten body slots with the "minimise" button, capacity, soul
// and the states.
class TInventoryView final : public TWindow {
public:
	TInventoryView(TWindow *Receiver);
	void Draw(int Surface, int x, int y) override;
	bool LeftButtonDown(int x, int y, int Flags) override;
	bool LeftButtonUp(int x, int y, int Flags) override;
	bool RightButtonUp(int x, int y, int Flags) override;
	bool HelpMouseMove(int x, int y) override;
	int GetSlotAt(int x, int y); // 1-10 or 0
};

// The fight modes (radio buttons), the secure mode, "Stop" and the options
// and help buttons; skin buttons in the small inventory, text buttons in the
// large one (IsLarge).
class TCombatControls final : public TWindow {
public:
	TCombatControls(const TCombatControls &) = delete;
	TCombatControls &operator=(const TCombatControls &) = delete;
	TCombatControls(TWindow *Receiver, bool Large);
	~TCombatControls() override
	{
		AttackModes.reset();
		ChaseModes.reset();
	}
	void Draw(int Surface, int x, int y) override;
	bool HelpMouseMove(int x, int y) override;
	void HandleEvent(int Event) override;

	bool IsLarge;
	std::unique_ptr<TRadioButtonGroup> AttackModes; // offensive, balanced, defensive
	std::unique_ptr<TRadioButtonGroup> ChaseModes;  // stand, chase
	TSkinButton *OffensiveButton;                   // Patella-Plus: members, for Draw's selection of a fixed attack mode (BuildConfig.h)
	TSkinButton *BalancedButton;
	TSkinButton *DefensiveButton;
	TSkinButton *StandButton;
	TSkinButton *ChaseButton;
	TToggleButton *SecureButton; // State: attacks on unmarked players allowed
	TTextButton *QuestsButton{}; // Patella-Plus: 8.00's, null without it; 8.60's tutorial blinks it
};

// Identifier 4: the hit point and mana bars with their values.
class TStatusWindow : public TContentWindow {
public:
	TStatusWindow();
	void Draw(int Surface, int x, int y) override;
	bool HelpMouseMove(int x, int y) override;
	void Arrange() override;
};

// --- The bodies of the sub-windows ------------------------------------------------

// TSubWindowBody, the content of a TSubWindow, is DialogWindow.h's.

// The objects of a container in rows of SkinProperties.ContainerSlotsPerRow slots, with
// a scroll bar.
class TContainerWindowBody : public TSubWindowBody {
public:
	TContainerWindowBody(int _Container);
	~TContainerWindowBody() override;
	void Draw(int Surface, int x, int y) override;
	void SetSize(int Width, int Height) override;
	int GetMinimumHeight() override;
	int GetMaximumHeight() override;
	void Arrange() override;
	bool LeftButtonDown(int x, int y, int Flags) override;
	bool LeftButtonUp(int x, int y, int Flags) override;
	bool RightButtonUp(int x, int y, int Flags) override;
	bool MouseWheel(int x, int y, int Code) override;
	bool HelpMouseMove(int x, int y) override;
	void HandleEvent(int Event) override;
	virtual void Update();
	[[nodiscard]] int GetSlotAt(int x, int y, bool Occupied) const;
	void UpdateUpButton();
	// Odd, kept: the rows start at ContainerFirstSlot.x (the left edge of the
	// first slot, the same as ContainerFirstSlot.y in the game's skin).
	int GetInitialHeight() override
	{
		return (ObjectCount / SkinProperties().ContainerSlotsPerRow + (ObjectCount % SkinProperties().ContainerSlotsPerRow > 0))
			* SkinProperties().ContainerRowHeight
			+ SkinProperties().ContainerFirstSlot.x;
	}
	int GetContentHeight() override
	{
		return (Capacity / SkinProperties().ContainerSlotsPerRow + (Capacity % SkinProperties().ContainerSlotsPerRow > 0))
			* SkinProperties().ContainerRowHeight
			+ SkinProperties().ContainerFirstSlot.x;
	}

	TScrollBar *ScrollBar;
	int Container;
	int ObjectCount; // at the last Arrange
	int Capacity;
	bool HasParent; // the "up" button is shown

protected:
	void OnClose() override; // SendCloseContainer
};

// The player's skills, one per line (Lines, 15), with a progress bar for
// those whose bar is switched on.
class TSkillsWindowBody : public TSubWindowBody {
public:
	TSkillsWindowBody();
	~TSkillsWindowBody() override;
	void Draw(int Surface, int x, int y) override;
	bool MouseWheel(int x, int y, int Code) override;
	bool HelpMouseMove(int x, int y) override;
	void MouseHover(int x, int y) override;
	bool RightButtonUp(int x, int y, int Flags) override;
	void SetSize(int Width, int Height) override;
	void Arrange() override;
	int GetMinimumHeight() override;
	int GetInitialHeight() override;
	int GetMaximumHeight() override;
	int GetContentHeight() override;
	bool GetLine(int NumberOfLine, char *Text, int &Value, int &Progress) const;
	static int NumberOfLines();            // Patella-Plus: 16 with 8.00's stamina, 14 in 7.40
	static constexpr int STAMINA_LINE = 7; // Patella-Plus: 8.00's
	static constexpr int SOUL_LINE = 5;    // Patella-Plus: 7.40 has none
	static bool IsStaminaLine(int NumberOfLine);
	static TRGBColor BarColor(int NumberOfLine, int Progress);

	TSkillContextMenu *ContextMenu; // while the skill menu (ContextMenus.cpp) is open
	TScrollBar *ScrollBar;
	int Lines; // 15, 16 with 8.00's stamina, 14 in 7.40 (NumberOfLines)
};

// The battle list: the opponents (Creatures.cpp) with outfit, name, health
// bar and marks.
class TBattleWindowBody final : public TSubWindowBody {
public:
	TBattleWindowBody();
	// Its SetHighlightID(0) is the close's (OnClose).
	~TBattleWindowBody() override { CheckClosed("TBattleWindowBody"); }
	void Draw(int Surface, int x, int y) override;
	void SetSize(int Width, int Height) override;
	void Arrange() override;
	bool LeftButtonDown(int x, int y, int Flags) override;
	bool LeftButtonUp(int x, int y, int Flags) override;
	bool RightButtonUp(int x, int y, int Flags) override;
	void MouseHover(int x, int y) override;
	bool MouseWheel(int x, int y, int Code) override;
	bool HelpMouseMove(int x, int y) override;
	int GetMinimumHeight() override;
	int GetInitialHeight() override;
	int GetContentHeight() override;
	int GetOpponentAt(int x, int y);

	TScrollBar *ScrollBar;
	int NumberOfOpponents;          // at the last Draw; -1 at first
	TFixedString<32> MouseOverText; // a shortened name in full

protected:
	void OnClose() override; // SetHighlightID(0)
};
// The parts of the trade body: the two offers (TTradeOffers), the names
// above them (TTradeNames) and the buttons below (TTradeButtons).
class TTradeOffers final : public TWindow {
public:
	TTradeOffers();
	void Draw(int Surface, int x, int y) override;
	void SetSize(int Width, int Height) override;
	int GetMinimumHeight() override;
	int GetContentHeight();
	void Arrange() override;
	bool LeftButtonUp(int x, int y, int Flags) override;
	bool LeftButtonDown(int x, int y, int Flags) override;
	bool RightButtonUp(int x, int y, int Flags) override;
	bool MouseWheel(int x, int y, int Code) override;
	void GetOfferAt(int x, int y, int *Side, int *Position) const;

	TScrollBar *ScrollBar;
	TSeparator *Separator;
};

class TTradeNames final : public TWindow {
public:
	TTradeNames();
	void Draw(int Surface, int x, int y) override;
	void SetSize(int Width, int Height) override;
	void Arrange() override;

	TLabel *OwnName;
	TLabel *CounterName;
	TSeparator *Separator;
};

class TTradeButtons final : public TWindow {
public:
	TTradeButtons();
	void Draw(int Surface, int x, int y) override;
	void SetSize(int Width, int Height) override;
	void SetCancelButton(bool Cancel);
	void ShowAcceptButton(TComponent *EventComponent);
	void Wait();

	TTextButton *CancelButton; // "Cancel" or "Reject" (Callback)
	TTextButton *AcceptButton; // "Accept" (event 1 of the body)
	TLabel *WaitLabel;
	TSeparator *Separator;
	TCallback Callback; // closes the window (CreateTradeWindow)
};

// The trade: both offers, the names and the buttons. Event 21 (MainWindow.cpp's
// UpdateTrade: the counter offer came) shows "Accept", event 1 accepts.
class TTradeWindowBody final : public TSubWindowBody {
public:
	TTradeWindowBody();
	~TTradeWindowBody() override;
	void Draw(int Surface, int x, int y) override
	{
		if (!Minimized)
			TWindow::Draw(Surface, x, y);
	}
	int GetContentHeight() override;
	void SetSize(int Width, int Height) override;
	bool HelpMouseMove(int x, int y) override;
	int GetMinimumHeight() override;
	int GetInitialHeight() override;
	int GetMaximumHeight() override;
	void HandleEvent(int Event) override;

	TTradeButtons *Buttons;
	TTradeOffers *Offers;
	TTradeNames *Names;

protected:
	void OnClose() override; // SendRejectTrade and ClearOffers
};

// The VIP list (Creatures.cpp's buddies) with icon, name and online state.
class TBuddylistWindowBody final : public TSubWindowBody {
public:
	TBuddylistWindowBody(const TBuddylistWindowBody &) = delete;
	TBuddylistWindowBody &operator=(const TBuddylistWindowBody &) = delete;
	TBuddylistWindowBody();
	~TBuddylistWindowBody() override
	{
		if (MouseOverText != nullptr)
			MouseOverText.reset();
		MouseOverText = nullptr;
	}
	void Draw(int Surface, int x, int y) override;
	void SetSize(int Width, int Height) override;
	bool RightButtonUp(int x, int y, int Flags) override;
	bool LeftButtonDoubleClick(int x, int y, int Flags) override;
	bool MouseWheel(int x, int y, int Code) override;
	void MouseHover(int x, int y) override;
	bool HelpMouseMove(int x, int y) override;
	void Arrange() override;
	int GetMinimumHeight() override;
	int GetInitialHeight() override;
	int GetContentHeight() override;
	int GetBuddyAt(int x, int y);

	TScrollBar *ScrollBar;
	int NumberOfBuddies;                   // at the last Draw; -1 at first
	std::unique_ptr<char[]> MouseOverText; // a shortened name in full (new char[36])
};

// --- The creators ------------------------------------------------------------------

// The inventory windows' Receiver (and TButtonsWindow's, TInventoryView's, TCombatControls'), the main window
// (MainWindow.cpp passes this): only their buttons' TCallback receiver, so a TWindow (ContentWindows.cpp then does not
// include MainWindow.h, which would make ContentWindows and MainWindow a cycle).

TContentWindow *CreateInventoryWindow(TWindow *Receiver);
TContentWindow *CreateSmallInventoryWindow(TWindow *Receiver);
TSubWindow *CreateContainerWindow(int Container);
TSubWindow *CreateSkillsWindow();
TSubWindow *CreateBattleWindow();
TSubWindow *CreateTradeWindow();
TSubWindow *CreateBuddylistWindow();

// MainWindow.h: the main game window, the window that fills the client
// area and holds every other window except the modal one.
//
// TMainWindow has two modes. Out of the game it holds the start window
// (TStartWindow): the background picture and a frame with the buttons "Enter
// Game", "Access Account", "Options", "Info" and "Exit Game". In the game its
// child is the modules' screen (ScreenWindow.h, Patella-Plus) with the map
// frame (MapWindow.h), the console, the side-bar windows, the containers and
// the skill, battle, VIP and trade windows. The keys and hotkeys of the game window are
// handled here (walking, turning and the Ctrl shortcuts).

#pragma once

#include "GUI.h"

#include <vector>

class TMapFrame;      // MapWindow.h
class TBorder;        // DialogElements.h
class TConsoleWindow; // ConsoleWindow.h
class TStartWindow;
namespace patella {
class TScreenWindow; // ScreenWindow.h
}

// TRADE_WINDOW is DialogWindow.h's (ContentWindows.cpp does not include this header).

class TMainWindow : public TWindow {
public:
	TMainWindow(int Width, int Height);
	~TMainWindow() override;
	void Draw(int Surface, int x, int y) override;
	void SetSize(int Width, int Height) override;
	void KeyPress(int Key) override;
	void HandleEvent(int Event) override;
	void ChangeMode(bool InGame);
	void ResizeConsole(int ConsoleHeight) const;
	[[nodiscard]] int GetConsoleWindowHeight() const;
	void Walk(int dx, int dy, bool Diagonal);
	[[nodiscard]] int WasdKey(int Key) const;
	void KeyRelease(int Key);                 // Patella-Plus: the held walking keys (below)
	[[nodiscard]] bool IsHeld(int Key) const; // with or without flags
	void ReleaseKeys();
	void WalkHeldKey(int Flags);
	void OpenContainer(int Container) const;
	void CloseContainer(int Container) const;
	void OpenTrade() const;
	void UpdateTrade() const;
	void CloseTrade() const;
	void OpenContentWindow(int Identifier) const;
	void CloseContentWindow(int Identifier) const;
	void SetConsoleActive(bool Active) const;

	// The children; all NULL in the mode that does not use them.
	TMapFrame *MapFrame;
	TConsoleWindow *Console;
	TStartWindow *StartWindow;
	patella::TScreenWindow *Screen; // Patella-Plus: the only child in the game, with all its windows
	bool InGame;

protected:
	void OnClose() override; // the preferences

private:
	// Patella-Plus, not in the original: the walking keys held, as KeyPress got them without the flags and with a
	// letter in lower case, the newest last, each once (KeyPress adds a key that walks, KeyRelease takes it out).
	std::vector<int> HeldKeys;
	int LastHeldWalk{}; // when WalkHeldKey last walked (GetMilliseconds)
};

// The window behind the start dialogs.
class TStartWindow final : public TWindow {
public:
	TStartWindow();
	void Draw(int Surface, int x, int y) override;
	void SetSize(int Width, int Height) override;
	void HandleEvent(int Event) override;

	TBorder *Frame; // around the buttons
};

// The bar between the map and the console: dragging it changes the
// console's height. Patella-Plus: not used any more, the modules have their own.
class TSplitter final : public TElement {
public:
	TSplitter();
	void Arrange() override;
	bool MouseMove(int x, int y) override;
	bool LeftButtonDown(int x, int y, int Flags) override;
	bool LeftButtonUp(int x, int y, int Flags) override;
	void ReleaseCapture(TComponent *Component) override
	{
		Dragging = false;
		TElement::ReleaseCapture(Component);
	}

	bool Dragging;
	int DragX; // where the button was pressed
	int DragY;
};

// ModalWindow and MainWindow are TGUI's members (GUI.h):
// GUI().ModalWindow and .MainWindow.

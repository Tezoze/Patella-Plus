// ClientScreen.h: the parts of the modules' screen, for the game's code: what the client opens and closes itself, by the numbers of
// DialogWindow.h. What the modules' host gets of it is IClientParts (ClientParts.h). In the game a part's component is a child of
// the main window's TScreenWindow; which places there are, and what closes for want of room, is up to the modules.

#pragma once

#include "mods/ClientParts.h"

#include <string>

class TComponent;
class TSubWindow;

namespace patella {

class TScreenWindow;

// More numbers, for this file and MainWindow.cpp. Patella.ini has none of them.
inline constexpr int MAP_PART = -1;
inline constexpr int CONSOLE_PART = -2;

// ---- The game's screen ----

[[nodiscard]] TScreenWindow *MakeScreenWindow(); // for the main window, which makes it its child at once, and then opens the parts
void ShowScreen();                               // after a turn of the modules: from now on it is drawn, where it is there
void StoreOpenParts();                           // in Patella.ini, for the next game
void EndParts();                                 // before the screen's window goes; the modules hear that all are closed
void NoteMainSize(int Width, int Height);

// Out of the game the same page has another window: only the start screen, the dialogs and the menus are seen of it.
[[nodiscard]] TScreenWindow *MakeOutsideWindow(); // the main window's child at once
void EndOutside();                                // before it goes
[[nodiscard]] TScreenWindow *DialogPage();        // that of now, or nullptr

// ---- The parts ----

void OpenPart(int Identifier);                                   // a module makes it, now or once it claims it; again: it has other contents
void OpenFixedPart(int Identifier, TComponent *Its, int Height); // the map and the console, open for the whole game; Height: that it wants
void ClosePart(int Identifier);                                  // where it is open
[[nodiscard]] bool IsPartOpen(int Identifier);                   // also of a claimed one
[[nodiscard]] bool IsPartClaimed(int Identifier);                // a module makes it
void ExchangePart(int Old, int New);                             // of a module's; both have the same name
// For one more window, its frame included. After the modules have heard what is new, unless they can't now.
[[nodiscard]] int FreePartRoom();

// ---- The trades ----
//
// TRADE_WINDOW and NPC_TRADE_WINDOW, whose windows only a module makes.

void EndTrade(int Identifier);    // as the window's close button: the server hears it
void RefuseTrade(int Identifier); // no module makes its window: the server hears it, and the player why

// ---- The mods' windows ----

class IModPartOwner {
public:
	IModPartOwner() = default;
	IModPartOwner(const IModPartOwner &) = delete;
	IModPartOwner &operator=(const IModPartOwner &) = delete;
	virtual mods::TPartPlace RememberPart(int Window, const mods::TPartPlace &Place) = 0; // gives what is kept now

protected:
	~IModPartOwner() = default;
};
struct TModPart {
	int Window; // the owner's number, of the name: mod-1
	IModPartOwner *Owner;
	std::string Key;            // the same at each start: the window's number isn't
	std::string Title, Tooltip; // UTF-8
	bool IsForced;
	mods::TPartPlace Place;
};
void OpenModPart(TModPart Part, TSubWindow *Holder);

// ---- For TScreenWindow and the main loop ----

void PartGone(const TComponent *Its); // it is no child any more
[[nodiscard]] ui::IParts &NoParts();  // for a screen without a game: lives longer than all screens
// What is thrown inside the page's functions ends there; so it is kept until the next picture, or the end of the game's window, and
// ends the client as always.
void KeepException() noexcept;
void ThrowKept();

// While one lives, a picture is drawn or a packet is read: the modules hear nothing.
class TPartsWait {
public:
	TPartsWait() { ++Count; }
	~TPartsWait() { --Count; }
	TPartsWait(const TPartsWait &) = delete;
	TPartsWait &operator=(const TPartsWait &) = delete;
	[[nodiscard]] static bool IsOn() { return Count > 0; }

private:
	static inline int Count = 0;
};

namespace mods {
[[nodiscard]] IClientParts &ClientParts(); // for the host. Lives longer than whoever asked for it
}

} // namespace patella

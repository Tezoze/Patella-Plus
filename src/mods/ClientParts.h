// ClientParts.h: what the client still draws itself inside the modules' screen, the parts, and what the host needs of the client
// for them: what it opens, changes and closes, and what the modules want of it. The client's is to be in ClientScreen.cpp, the
// tests have their own. Portable: the standard library only. All text here is UTF-8.
//
// The names: map console minimap status inventory buttons, which are open as long as the client has its game's window, then battle
// vip skills trade npc-trade, bag-0 and so on, and mod-1 and so on. That window is there before the map, and after an error of the
// server until the player leaves it.

#pragma once

#include "ui/Screen.h"

#include <climits>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace patella::mods {

// Where the player left a window. What isn't there isn't known, or stays as it was.
struct TPartPlace {
	std::optional<int> Height, Width, x, y;
	std::optional<bool> IsMinimized, IsFloating;
	std::optional<int> Index; // in its column, 1 is the top. The client only wants it for the order in which it opens its windows the next time
	bool operator==(const TPartPlace &) const = default;
};

struct TPartView {
	std::string Name, Key, Title, TitleTooltip; // Key: the same at each start of the client, for a mod's window, too
	std::variant<std::string, int> Icon;        // a skin's name, or an item's number
	int Height = 0, MinHeight = 0, MaxHeight = INT_MAX;
	bool HasUp = false;    // a bag in another one
	bool CanFloat = false; // out of the columns
	// Others make room for it. Of a mod's window: the player asked for it, by a press or with "show windows"; it is opened with
	// Force. The client's own all are, whatever stands here.
	bool IsForced = false;
	std::optional<TPartPlace> Place; // of Changed: may be missing where it is the same
	bool operator==(const TPartView &) const = default;
};

struct TPartEvent {
	enum class TKind { Opened,
		Changed, // may be told where nothing is another
		Closed,  // whoever wanted it, the modules too; when the game's window goes all that are open, also claimed ones
		Resized  // the main window
	} Kind = TKind::Opened;
	// Of this opening: above 0, and never used again. 0: the window is claimed, and the client would open or close it here.
	// Again for one that is open: it has other contents, or the inventory another size (Remember's IsMinimized).
	int Number = 0;
	TPartView View;            // of Closed the name alone
	int Width = 0, Height = 0; // of Resized
};

// No exception leaves any of these functions, and none of them calls the host but for Settle, which does nothing then.
class IClientParts {
public:
	IClientParts() = default;
	virtual ~IClientParts() = default;
	IClientParts(const IClientParts &) = delete;
	IClientParts &operator=(const IClientParts &) = delete;

	// What the client has written down since the last question, in order. Never in the middle of a drawing.
	virtual std::vector<TPartEvent> TakeEvents() = 0;
	// False while a picture is drawn or a packet is read.
	virtual bool MaySettle() = 0;

	// The screen that runs, until the next call; nullptr: none. It takes no parts before the client gives it them (SetParts).
	virtual void SetScreen(ui::IScreen *Screen) = 0;
	// All that the modules make themselves, "bags" for every bag; again after each start of modules. One that wasn't among them goes from the client
	// without an event; one that isn't any more is the client's again: where it is open, it makes it and writes that down. But a
	// trade that no module makes it ends at once; and what the client can't make waits until it is claimed again.
	virtual void SetClaims(const std::vector<std::string> &Names) = 0;

	// Close, CloseClaimed, Press, Toggle and Remember are done, and all that they changed is written down, before they return: the modules make these
	// news themselves. A number that is closed already does nothing. After Close comes Closed.
	virtual void Close(int Number, bool ByPlayer) = 0;                      // not ByPlayer: there was no room, and the next time it may open again
	virtual void CloseClaimed(std::string_view Name) = 0;                   // a claimed trade or bag that is open: the server hears that the player ends it
	virtual void RefuseClaimed(std::string_view Name) = 0;                  // the same, because its module failed to open it: the player reads that
	virtual void Press(std::string_view Name, std::string_view Button) = 0; // of an open one, claimed or not: up, small or large
	virtual void Toggle(std::string_view Name) = 0;                         // of ToggleWords: opens or closes it; of a claimed one its module hears
	virtual void SetOpen(std::string_view Name, bool IsOpen) = 0;           // a claimed one is, or isn't: for its button and the next login
	virtual void SetRoom(int Pixels) = 0;                                   // for the height of one more window, its frame included
	// Gives what the client keeps of the window with that name now. An empty Place only asks, whatever Number is, also for one
	// that is closed. Else Number 0: a claimed one.
	virtual std::optional<TPartPlace> Remember(std::string_view Name, int Number, const TPartPlace &Place) = 0;
};

} // namespace patella::mods

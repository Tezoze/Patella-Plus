// ModWindows.h: what the host needs of the client to show the mods' windows. The client's is in ClientWindows.cpp, the tests
// have their own. Portable: the standard library only. All text here is UTF-8.

#pragma once

#include "ui/Page.h"

#include <expected>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace patella::mods {

struct TWindowRequest {
	enum class TKind { Window,
		Overlay,
		Dialog } Kind = TKind::Window;
	std::string ModId, ModName;
	std::string Name;          // unique in the mod: 1 to 40 of a-z, 0-9 and -
	int Width = 0, Height = 0; // 0: the content's
	bool Floats = false;       // the first time; later the player has chosen
	ui::TPageSource Source;
};

struct TWindowEvent {
	int Window = 0;
	enum class TKind { Action,
		Closed, // by the player
		Failed,
		Menu } Kind = TKind::Action; // a menu is over; there is one for each, unless Close came first
	ui::TPageAction Action;
	std::string Problem; // of Failed: "tracker.rml takes too long"
	int Choice = -1;     // of Menu: the entry's place, from 0; -1: closed without one
};

// No exception leaves any of these functions. A window's number is above 0 and never used again.
class IModWindows {
public:
	IModWindows() = default;
	virtual ~IModWindows() = default;
	IModWindows(const IModWindows &) = delete;
	IModWindows &operator=(const IModWindows &) = delete;

	// Force: also where another window must shrink, and one that the player had closed. No window and no problem: the player
	// keeps it closed, there is no room, or of a dialog: another menu or dialog is open. A problem may have several lines, one for
	// each mistake.
	virtual std::expected<std::optional<int>, std::string> Open(TWindowRequest Request, bool Force) = 0;
	// A menu at the mouse, of texts of one line; an empty one is a line between the others. Its number is one more of the windows'.
	// None: another menu or dialog is open.
	virtual std::optional<int> OpenMenu(std::vector<std::string> Entries) = 0;
	virtual void Close(int Window) = 0;                         // by the mod, or a menu whose module ended; gives no event
	virtual void CloseAll(std::string_view ModId) noexcept = 0; // the mod ended; also without memory
	// The files of its styles or pictures have changed. What is wrong with them: such a window stays as it was.
	virtual std::vector<std::string> Restyle(std::string_view ModId) = 0;
	virtual std::vector<TWindowEvent> TakeEvents() = 0;      // in order
	virtual std::map<std::string, double> TakeSpentMs() = 0; // by the mods' ids: layout, drawing and input since the last question
};

} // namespace patella::mods

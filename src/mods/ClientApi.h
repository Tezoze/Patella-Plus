// ClientApi.h: client.* of the modules: which of the client's windows are open, what a set of modules has heard of them, and what
// it wants of the client. Api.cpp has the places of the functions in the table, Host.cpp calls the handlers. Portable: the
// standard library and Luau.

#pragma once

#include "mods/ClientParts.h"

#include <algorithm>
#include <cstddef>
#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

struct lua_State;

namespace patella::mods {

class TModContext;

inline constexpr int MaxPartSide = 100000; // pixels, of what modules say

// Of the argument at Index of client.remember.
[[nodiscard]] std::string PlaceProblem(lua_State *L, int Index, std::string_view Name);
[[nodiscard]] TPartPlace PlaceAt(lua_State *L, int Index);

// Whom something of the parts is for: a claim's handler, or those of the event with this name; or nobody.
struct THearing {
	TModContext *Owner = nullptr;
	int Handler = 0; // a reference
	const char *Event = nullptr;
};

// What is open in the client, as far as it has told, and what of that the running set hasn't heard yet.
class TPartsBook {
public:
	using TView = std::shared_ptr<const TPartView>;
	struct TOpen {
		std::string Name;
		int Number = 0; // 0: a claimed one
		TView View;     // null for a claimed one
	};
	struct TNews {
		TPartEvent::TKind Kind;
		TOpen Part;
		std::optional<THearing> Hearing = {}; // once it is on its way,
		std::size_t Queued = 0;               // to so many modules
		bool NeedsRoom = false;               // a window may have to go for it
	};
	struct TSize {
		int Width, Height;
	};

	// Reads what the client has written down. IsHeard: a set runs, and gets the news. IsOwn: the modules caused it themselves, and
	// no window has to go for what grew by that.
	void Take(IClientParts &Client, bool IsHeard, bool IsOwn = false);
	void TellAll();                            // the news are all that is open: for a set that hasn't heard of any
	[[nodiscard]] int WindowNumber() const;    // of the client's window of the game: another one for each; 0: there is none
	[[nodiscard]] bool HasNewsOfEnded() const; // of such a window that is gone
	void EndNews();
	void EndClaims(const std::vector<std::string> &But); // the client has these windows again
	[[nodiscard]] TOpen *Find(std::string_view Name);

	std::vector<TOpen> Open; // in the order in which they were opened
	std::deque<TNews> News;
	std::optional<TSize> Size;
	bool IsResized = false; // and the screen doesn't know it yet
	bool NeedsRoom = false; // among the news is something that may leave no room for a window, or they are just told

private:
	void ReadAll(bool IsHeard);
	void Read(TPartEvent &Event, bool IsHeard);
	void Change(TOpen &Its, TPartView &View, bool IsHeard);
	void Tell(TOpen Its, bool IsForRoom); // that it has changed
	void Close(std::vector<TOpen>::iterator Its, bool IsHeard);

	std::vector<TPartEvent> Unread;
	std::size_t NextUnread = 0;
	bool IsUnreadOwn = false;
};

// What one set of modules knows of the parts, and what it wants of them. Until it takes over, that is only written down.
class TSetParts {
public:
	// The modules' functions, whose arguments were checked. Each answers with what is wrong, or nothing. Caller: whose handler
	// runs, and whose press counts.
	[[nodiscard]] std::string Claim(TModContext &Caller, std::string_view Name, int Handler); // with a problem Handler is the caller's
	[[nodiscard]] std::string ClaimedBy(std::string_view Name) const;                         // the module's id, or nothing
	[[nodiscard]] std::string Close(TModContext &Caller, std::string_view Name);
	[[nodiscard]] std::string Press(TModContext &Caller, std::string_view Name, std::string_view Button);
	[[nodiscard]] std::string Remember(std::string_view Name, const TPartPlace &Place);
	[[nodiscard]] std::string SetOpen(std::string_view Name, bool Opens);
	[[nodiscard]] std::string Toggle(std::string_view Name); // of ToggleWords
	[[nodiscard]] bool IsOpen(std::string_view Name) const;  // as its button shows it
	void SetRoom(int Pixels);
	// A mod makes this window now, or no longer: the module isn't told of it, and what it says of it isn't heard. False: it is so already.
	bool SetReplaced(std::string_view Name, bool Is);
	[[nodiscard]] bool IsReplaced(std::string_view Name) const { return std::ranges::contains(Replaced, Name); }
	void CloseReplaced(std::string_view Name);
	void OpeningFailed(std::string_view Name); // of a claimed one: a trade without a window would never end

	[[nodiscard]] THearing Hear(const TPartsBook::TNews &News);
	[[nodiscard]] THearing HearOpen(const TPartsBook::TOpen &Part); // while it starts: this one is open already
	void StartWith(TPartsBook &InBook) { Book = &InBook; }          // what is open until it takes over
	void TakeOver(IClientParts &InClient, TPartsBook &InBook);      // both outlive it; the book has read all
	// What the client keeps of the window, with what this set has remembered while it started; or nothing.
	[[nodiscard]] std::optional<TPartPlace> PlaceOf(IClientParts &InClient, std::string_view Name) const;
	bool MayMakeRoom = false;    // it hears of parts or sizes now: a window may have to go
	bool IsNpcTradeOver = false; // it hears that now: the inventory may become large again without a press

private:
	struct TClaim {
		std::string Name; // of ClaimName
		TModContext *Owner;
		int Handler;                        // a reference
		std::vector<std::string> Told = {}; // while it starts: of these windows, that they are open
		std::optional<bool> IsOpen = {};    // what it said while it started
	};
	struct THeard {
		TPartsBook::TOpen Part;
		bool IsClosing = false; // it asked for that
	};
	[[nodiscard]] std::string CloseOwn(TModContext &Caller, std::string_view Name);
	[[nodiscard]] std::string ProblemOfPress(TModContext &Caller) const;
	[[nodiscard]] THeard *Find(std::string_view Name);
	[[nodiscard]] TClaim *FindClaim(std::string_view Name); // of a window
	[[nodiscard]] const TClaim *FindClaim(std::string_view Name) const;
	[[nodiscard]] std::vector<std::string> ClaimNames() const; // and what mods have replaced: that opens without a module, too
	void TellClaims(const std::vector<std::string> &Names);
	[[nodiscard]] std::deque<TPartsBook::TNews> NewsWith(const TClaim &Its);
	void Take(TClaim &Its, std::deque<TPartsBook::TNews> &News) noexcept; // these news, which it takes
	void Tell(std::string_view Name, bool Opens);
	void Keep(std::string_view Name, const TPartPlace &Place);

	std::vector<THeard> Heard; // and not heard that they are closed
	std::vector<TClaim> Claims;
	std::vector<std::string> Replaced;
	std::map<std::string, TPartPlace, std::less<>> Places; // while it starts
	std::optional<int> Room;
	IClientParts *Client = nullptr; // from the take-over on, where there is one
	TPartsBook *Book = nullptr;
};

} // namespace patella::mods

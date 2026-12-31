#include "mods/ClientApi.h"

#include "mods/Api.h"
#include "mods/UiApi.h"

#include "lua.h"

#include <algorithm>
#include <format>
#include <utility>

namespace patella::mods {

using namespace script;

namespace {

using TDoing = TPartEvent::TKind;

constexpr std::size_t MaxQuoted = 40;
constexpr std::string_view WindowPart = "map"; // there as long as the game's window

// Without a member: corelib says it of its windows, and the client doesn't keep it.
struct TPlaceField {
	std::string_view Name;
	std::optional<int> TPartPlace::*Side;
	std::optional<bool> TPartPlace::*Is;
};
constexpr std::string_view ColumnField = "column"; // the one that is a text
constexpr TPlaceField PlaceFields[] = {
	{"height", &TPartPlace::Height, nullptr},
	{"width", &TPartPlace::Width, nullptr},
	{"x", &TPartPlace::x, nullptr},
	{"y", &TPartPlace::y, nullptr},
	{"isMinimized", nullptr, &TPartPlace::IsMinimized},
	{"isFloating", nullptr, &TPartPlace::IsFloating},
	{ColumnField, nullptr, nullptr},
	{"index", &TPartPlace::Index, nullptr},
};

// Those of Now that are there replace those of Its.
void Merge(TPartPlace &Its, const TPartPlace &Now)
{
	for (const TPlaceField &Field : PlaceFields) {
		if (Field.Side != nullptr && Now.*Field.Side) Its.*Field.Side = Now.*Field.Side;
		if (Field.Is != nullptr && Now.*Field.Is) Its.*Field.Is = Now.*Field.Is;
	}
}

// bag-0, mod-12
bool IsNumbered(std::string_view Name, std::string_view Kind)
{
	if (!Name.starts_with(Kind)) return false;
	const std::string_view Number = Name.substr(Kind.size());
	return !Number.empty() && Number.size() <= 9 && std::ranges::all_of(Number, [](char Letter) { return Letter >= '0' && Letter <= '9'; });
}
bool IsBag(std::string_view Name) { return IsNumbered(Name, "bag-"); }
bool IsOfMod(std::string_view Name) { return IsNumbered(Name, "mod-"); }

bool IsAlwaysOpen(std::string_view Name)
{
	constexpr std::string_view Names[] = {"map", "console", "minimap", "status", "inventory", "buttons"};
	return std::ranges::contains(Names, Name);
}
constexpr std::string_view Bags = "bags";
// One claim is for all bags.
std::string_view ClaimName(std::string_view Name) { return IsBag(Name) ? Bags : Name; }
bool IsTrade(std::string_view Name) { return Name == "trade" || Name == "npc-trade"; }
// The server hears of its closing.
bool IsServers(std::string_view Name) { return IsTrade(Name) || IsBag(Name); }
bool IsPart(std::string_view Name) { return IsAlwaysOpen(Name) || Name == "battle" || Name == "vip" || Name == "skills" || IsServers(Name) || IsOfMod(Name); }

std::string NoPart(std::string_view Name) { return std::format("there is no \"{}\"", Name.substr(0, MaxQuoted)); }
std::string CantBeClosed(std::string_view Name) { return std::format("\"{}\" can't be closed", Name); }
std::string NotOpen(std::string_view Name) { return IsPart(Name) ? std::format("\"{}\" is not open", Name) : NoPart(Name); }

TPartsBook::TView WithPlace(const TPartView &View, const TPartPlace &Place)
{
	TPartView Its = View;
	Its.Place = Place;
	return std::make_shared<const TPartView>(std::move(Its));
}

} // namespace

std::string PlaceProblem(lua_State *L, int Index, std::string_view Name)
{
	if (lua_isnone(L, Index)) return std::format("{} is missing", Name);
	if (!lua_istable(L, Index)) return std::format("{} must be a table, not {}", Name, TypeAt(L, Index));
	const auto OneProblem = [&]() -> std::string {
		if (lua_type(L, -2) != LUA_TSTRING) return std::format("{} must have names, not {}s", Name, lua_typename(L, lua_type(L, -2)));
		const std::string_view Its = TextAt(L, -2);
		const auto *const Field = std::ranges::find(PlaceFields, Its, &TPlaceField::Name);
		if (Field == std::end(PlaceFields)) {
			std::string All;
			for (const TPlaceField &Other : PlaceFields) All += std::format("{}{}", All.empty() ? "" : ", ", Other.Name);
			return std::format("{} has no \"{}\"; it has: {}", Name, Its.substr(0, MaxQuoted), All);
		}
		if (Field->Is != nullptr) return lua_isboolean(L, -1) ? std::string() : std::format("{}.{} must be true or false, not {}", Name, Its, TypeAt(L, -1));
		if (Its == ColumnField) return lua_type(L, -1) == LUA_TSTRING ? std::string() : std::format("{}.{} must be a string, not {}", Name, Its, TypeAt(L, -1));
		if (lua_type(L, -1) != LUA_TNUMBER) return std::format("{}.{} must be a number, not {}", Name, Its, TypeAt(L, -1));
		const double Side = lua_tonumber(L, -1);
		const bool IsGood = Side >= 0 && Side <= MaxPartSide && Side == static_cast<int>(Side); // NaN isn't
		return IsGood ? std::string() : std::format("{}.{} must be a whole number from 0 to {}", Name, Its, MaxPartSide);
	};
	std::string Problem;
	for (int Place = 0; Problem.empty() && (Place = lua_rawiter(L, Index, Place)) >= 0;) {
		CheckTime(L);
		Problem = OneProblem();
		lua_pop(L, 2);
	}
	return Problem;
}

TPartPlace PlaceAt(lua_State *L, int Index)
{
	TPartPlace Result;
	for (const TPlaceField &Field : PlaceFields) {
		lua_pushlstring(L, Field.Name.data(), Field.Name.size());
		lua_rawget(L, Index);
		if (!lua_isnil(L, -1)) {
			if (Field.Side != nullptr) Result.*Field.Side = static_cast<int>(lua_tonumber(L, -1));
			if (Field.Is != nullptr) Result.*Field.Is = lua_toboolean(L, -1) != 0;
		}
		lua_pop(L, 1);
	}
	return Result;
}

// ---- What is open ----

// Where memory ends in the middle, the next call goes on with the same event.
void TPartsBook::Take(IClientParts &Client, bool IsHeard, bool IsOwn)
{
	ReadAll(IsHeard); // left from the last time
	Unread = Client.TakeEvents();
	NextUnread = 0;
	IsUnreadOwn = IsOwn;
	ReadAll(IsHeard);
}

void TPartsBook::ReadAll(bool IsHeard)
{
	for (; NextUnread < Unread.size(); ++NextUnread) Read(Unread[NextUnread], IsHeard);
}

void TPartsBook::Read(TPartEvent &Event, bool IsHeard)
{
	if (Event.Kind == TDoing::Resized) {
		if (Size && Size->Width == Event.Width && Size->Height == Event.Height) {
			// 52da49e worked out the heights of the map and the console again even then, and they may come out different.
			if (const auto Map = std::ranges::find(Open, std::string_view("map"), &TOpen::Name); IsHeard && Map != Open.end() && Map->Number != 0) Tell(*Map, false);
			return;
		}
		if (IsHeard && Size && (Event.Width < Size->Width || Event.Height < Size->Height)) NeedsRoom = true; // narrower: maybe a column less
		Size = {Event.Width, Event.Height};
		IsResized = true;
		return;
	}
	if (!IsOfMod(Event.View.Name)) Event.View.IsForced = true;
	const auto Its = Event.Number == 0 ? std::ranges::find(Open, Event.View.Name, &TOpen::Name) : std::ranges::find(Open, Event.Number, &TOpen::Number);
	if (Event.Kind == TDoing::Changed || (Event.Kind == TDoing::Opened && Event.Number != 0 && Its != Open.end())) {
		if (Its != Open.end() && Its->Number != 0) Change(*Its, Event.View, IsHeard);
		return;
	}
	if (Event.Kind == TDoing::Closed) {
		if (Its != Open.end())
			Close(Its, IsHeard);
		else if (Event.Number == 0 && IsHeard)
			News.push_back({TDoing::Closed, {Event.View.Name, 0, nullptr}}); // it said that it is closed already
		return;
	}
	// The client forgot to say that the last one with this name was closed.
	if (const auto Last = std::ranges::find(Open, Event.View.Name, &TOpen::Name); Last != Open.end() && Event.Number != 0) Close(Last, IsHeard);
	// First what can fail.
	const bool IsNew = Event.Number != 0 || Its == Open.end();
	TOpen Part{Event.View.Name, Event.Number, Event.Number == 0 ? nullptr : std::make_shared<const TPartView>(Event.View)};
	Open.reserve(Open.size() + 1);
	if (IsHeard) {
		const bool IsForRoom = Event.View.IsForced && (IsNew || !IsUnreadOwn); // else the modules made it larger themselves
		News.push_back({TDoing::Opened, Part, {}, 0, IsForRoom});
		if (IsForRoom) NeedsRoom = true;
	}
	if (IsNew) Open.push_back(std::move(Part));
}

void TPartsBook::Change(TOpen &Its, TPartView &View, bool IsHeard)
{
	if (!View.Place) View.Place = Its.View->Place;
	if (View == *Its.View) return;
	const bool IsLarger = View.Height > Its.View->Height || View.MinHeight > Its.View->MinHeight;
	const bool IsForRoom = IsLarger && View.IsForced && !IsUnreadOwn;
	const TView Now = std::make_shared<const TPartView>(View);
	if (IsHeard) Tell({Its.Name, Its.Number, Now}, IsForRoom);
	Its.View = Now;
}

// What waits already gets the newer view. An event whose telling has begun is another matter.
void TPartsBook::Tell(TOpen Its, bool IsForRoom)
{
	const auto Waits = std::ranges::find_if(News, [&Its](const TNews &Other) { return Other.Part.Number == Its.Number && Other.Kind != TDoing::Closed && !Other.Hearing; });
	if (Waits != News.end()) {
		Waits->Part.View = Its.View;
		if (IsForRoom) Waits->NeedsRoom = true;
	} else {
		News.push_back({TDoing::Changed, std::move(Its), {}, 0, IsForRoom});
	}
	if (IsForRoom) NeedsRoom = true;
}

void TPartsBook::Close(std::vector<TOpen>::iterator Its, bool IsHeard)
{
	if (IsHeard) News.push_back({TDoing::Closed, {Its->Name, Its->Number, nullptr}});
	Open.erase(Its);
}

void TPartsBook::TellAll()
{
	std::deque<TNews> All;
	for (const TOpen &Its : Open) All.push_back({TDoing::Opened, Its, {}, 0, Its.View == nullptr || Its.View->IsForced});
	News.swap(All);
	NeedsRoom = std::ranges::any_of(News, &TNews::NeedsRoom);
}

int TPartsBook::WindowNumber() const
{
	const auto Its = std::ranges::find(Open, WindowPart, &TOpen::Name);
	return Its == Open.end() ? 0 : Its->Number;
}

// All before a new one opens.
bool TPartsBook::HasNewsOfEnded() const
{
	if (News.empty()) return false;
	if (WindowNumber() == 0) return true;
	return std::any_of(News.begin() + 1, News.end(), [](const TNews &Its) { return Its.Kind == TDoing::Opened && Its.Part.Name == WindowPart; });
}

void TPartsBook::EndNews()
{
	News.clear();
	NeedsRoom = false;
}

void TPartsBook::EndClaims(const std::vector<std::string> &But)
{
	std::erase_if(Open, [&But](const TOpen &Its) { return Its.Number == 0 && !std::ranges::contains(But, ClaimName(Its.Name)); });
}

TPartsBook::TOpen *TPartsBook::Find(std::string_view Name)
{
	const auto Its = std::ranges::find(Open, Name, &TOpen::Name);
	return Its == Open.end() ? nullptr : &*Its;
}

// ---- One set ----

TSetParts::THeard *TSetParts::Find(std::string_view Name)
{
	const auto Its = std::ranges::find(Heard, Name, [](const THeard &Other) -> const std::string & { return Other.Part.Name; });
	return Its == Heard.end() ? nullptr : &*Its;
}

const TSetParts::TClaim *TSetParts::FindClaim(std::string_view Name) const { return const_cast<TSetParts *>(this)->FindClaim(Name); }

TSetParts::TClaim *TSetParts::FindClaim(std::string_view Name)
{
	const auto Its = std::ranges::find(Claims, ClaimName(Name), &TClaim::Name);
	return Its == Claims.end() ? nullptr : &*Its;
}

std::string TSetParts::Claim(TModContext &Caller, std::string_view Name, int Handler)
{
	if (IsBag(Name)) return std::format("claim \"{}\", for all of them", Bags);
	if (const TClaim *First = FindClaim(Name); First != nullptr) return std::format("\"{}\" has claimed \"{}\" already", First->Owner->ModName, Name);
	if (Name == "map" || IsOfMod(Name)) return std::format("\"{}\" is still the client's", Name);
	if (Name != Bags && !IsPart(Name)) return NoPart(Name);
	TClaim Its{std::string(Name), &Caller, Handler};
	Claims.reserve(Claims.size() + 1);
	if (Client == nullptr) {
		Claims.push_back(std::move(Its));
		return {};
	}
	// First what can fail: with half a claim the module would have neither the window nor another try.
	Book->Take(*Client, true); // what the client has done with it until now
	std::vector<std::string> Names = ClaimNames();
	if (!IsReplaced(Its.Name)) Names.push_back(Its.Name);
	std::deque<TPartsBook::TNews> News = NewsWith(Its);
	Claims.push_back(std::move(Its));
	TellClaims(Names);
	Take(Claims.back(), News);
	return {};
}

std::string TSetParts::ClaimedBy(std::string_view Name) const
{
	const TClaim *const Its = FindClaim(Name);
	return Its == nullptr ? std::string() : Its->Owner->PlainId();
}

std::string TSetParts::Close(TModContext &Caller, std::string_view Name)
{
	if (Name == Bags) return NoPart(Name); // a claim, no window
	if (IsAlwaysOpen(Name)) return CantBeClosed(Name);
	if (const TClaim *Its = FindClaim(Name); Its != nullptr) {
		if (!IsServers(Name) || Its->Owner != &Caller) return std::format("\"{}\" is made by \"{}\"", Name, Its->Owner->ModName);
		return CloseOwn(Caller, Name);
	}
	THeard *Its = Find(Name);
	if (Its == nullptr) return NotOpen(Name);
	if (Its->IsClosing) return {};
	if (Client != nullptr) {
		if (IsServers(Name))
			if (std::string Problem = ProblemOfPress(Caller); !Problem.empty()) return Problem;
		Book->Take(*Client, true);
		Its->IsClosing = true;
		Client->Close(Its->Part.Number, Caller.HasPress());
		Book->Take(*Client, true, true); // others may have grown
	}
	Its->IsClosing = true;
	return {};
}

// A trade or bag by the module that makes its window. Its handler hears that it is closed.
std::string TSetParts::CloseOwn(TModContext &Caller, std::string_view Name)
{
	if (Client == nullptr) return std::format("\"{}\" can't be closed while the modules start", Name);
	Book->Take(*Client, true);
	if (Book->Find(Name) == nullptr) return NotOpen(Name);
	if (std::string Problem = ProblemOfPress(Caller); !Problem.empty()) return Problem;
	Client->CloseClaimed(Name);
	Book->Take(*Client, true, true);
	return {};
}

void TSetParts::OpeningFailed(std::string_view Name)
{
	if (Client == nullptr || !IsTrade(Name) || FindClaim(Name) == nullptr) return;
	Book->Take(*Client, true);
	if (Book->Find(Name) == nullptr) return; // it is over already
	Client->RefuseClaimed(Name);
	Book->Take(*Client, true, true);
}

// What the server hears of takes the player's press, or a want of room: the client's own columns, too, close a bag for that
// without a click.
std::string TSetParts::ProblemOfPress(TModContext &Caller) const
{
	return MayMakeRoom && Book->NeedsRoom ? std::string() : Caller.TakePressToClose();
}

std::string TSetParts::Press(TModContext &Caller, std::string_view Name, std::string_view Button)
{
	const THeard *const Its = Find(Name);
	const TClaim *const Claimed = FindClaim(Name);
	if (Its == nullptr && Claimed == nullptr) return NotOpen(Name);
	if (Claimed != nullptr && Claimed->Owner != &Caller) return std::format("\"{}\" is made by \"{}\"", Name, Claimed->Owner->ModName);
	const bool IsOfBag = Button == "up" || Button == "previous" || Button == "next";
	if (IsOfBag ? !IsBag(Name) || (Button == "up" && Its != nullptr && !Its->Part.View->HasUp) : Name != "inventory") return std::format("\"{}\" has no button \"{}\"", Name, Button);
	if (Client != nullptr && Claimed != nullptr) {
		Book->Take(*Client, true);
		if (Book->Find(Name) == nullptr) return NotOpen(Name);
	}
	if (IsOfBag)
		if (std::string Problem = Caller.TakePress(); !Problem.empty()) return Problem;
	if (Client == nullptr) return {};
	// A larger inventory may push out bags for a player who asked for it, or whose trade is over: not for a module's own wish. What
	// the press does then is closing; one that did something else already closes nothing.
	const bool MayPushOut = Button == "large" && (IsNpcTradeOver || Caller.TakePressToClose().empty());
	Book->Take(*Client, true);
	Client->Press(Name, Button);
	Book->Take(*Client, true, !MayPushOut);
	return {};
}

std::string TSetParts::Remember(std::string_view Name, const TPartPlace &Place)
{
	if (Name == Bags || (Find(Name) == nullptr && FindClaim(Name) == nullptr)) return NotOpen(Name);
	if (Client == nullptr) {
		Merge(Places[std::string(Name)], Place);
		return {};
	}
	Book->Take(*Client, true);
	Keep(Name, Place);
	Book->Take(*Client, true, true);
	return {};
}

std::string TSetParts::SetOpen(std::string_view Name, bool Opens)
{
	TClaim *Its = Name == Bags ? nullptr : FindClaim(Name);
	if (Its == nullptr) return IsPart(Name) ? std::format("\"{}\" is not claimed", Name) : NoPart(Name);
	if (IsAlwaysOpen(Name)) return Opens ? std::string() : CantBeClosed(Name);
	if (IsServers(Name)) return std::format("only the server opens \"{}\", and client.close ends it", Name);
	if (IsReplaced(Name)) return Opens ? std::format("a mod makes \"{}\"", Name) : std::string(); // the module's own is closed for that
	if (Client == nullptr) {
		Its->IsOpen = Opens;
		return {};
	}
	if (Opens && Book->WindowNumber() == 0) return "the client has no window of the game";
	Tell(Name, Opens);
	return {};
}

bool TSetParts::SetReplaced(std::string_view Name, bool Is)
{
	if (IsReplaced(Name) == Is) return false;
	if (Is)
		Replaced.emplace_back(Name);
	else
		std::erase(Replaced, Name);
	if (Client != nullptr && FindClaim(Name) == nullptr) TellClaims(ClaimNames());
	return true;
}

void TSetParts::CloseReplaced(std::string_view Name)
{
	if (Client == nullptr) return;
	Book->Take(*Client, true);
	if (Book->Find(Name) != nullptr) Tell(Name, false);
}

std::string TSetParts::Toggle(std::string_view Name)
{
	if (Client == nullptr) return {};
	if (Book->WindowNumber() == 0) return "the client has no window of the game";
	Book->Take(*Client, true);
	Client->Toggle(Name);
	Book->Take(*Client, true);
	return {};
}

bool TSetParts::IsOpen(std::string_view Name) const
{
	const TClaim *const Its = FindClaim(Name);
	if (Client == nullptr && Its != nullptr && Its->IsOpen) return *Its->IsOpen;
	return Book != nullptr && Book->Find(Name) != nullptr;
}

void TSetParts::SetRoom(int Pixels)
{
	if (Room == Pixels) return;
	Room = Pixels;
	if (Client != nullptr) Client->SetRoom(Pixels);
}

THearing TSetParts::Hear(const TPartsBook::TNews &News)
{
	const TPartsBook::TOpen &Part = News.Part;
	if (Part.Number == 0) {
		const TClaim *Its = FindClaim(Part.Name);
		return Its == nullptr ? THearing() : THearing{Its->Owner, Its->Handler};
	}
	const auto Its = std::ranges::find(Heard, Part.Number, [](const THeard &Other) { return Other.Part.Number; });
	switch (News.Kind) {
	case TDoing::Opened:
		if (Its == Heard.end()) Heard.push_back({Part});
		return {.Event = "onOpen"};
	case TDoing::Changed:
		if (Its == Heard.end()) return {};
		Its->Part.View = Part.View;
		return {.Event = "onChange"};
	case TDoing::Closed:
		if (Its == Heard.end()) return {};
		Heard.erase(Its);
		return {.Event = "onClose"};
	case TDoing::Resized: break;
	}
	return {};
}

THearing TSetParts::HearOpen(const TPartsBook::TOpen &Part)
{
	if (TClaim *Its = FindClaim(Part.Name); Its != nullptr) {
		Its->Told.push_back(Part.Name);
		return {Its->Owner, Its->Handler};
	}
	return Part.Number == 0 ? THearing() : Hear({TDoing::Opened, Part}); // the old set's claim: the client is going to have it again
}

void TSetParts::TakeOver(IClientParts &InClient, TPartsBook &InBook)
{
	Client = &InClient;
	Book = &InBook;
	TellClaims(ClaimNames());
	for (TClaim &Its : Claims) {
		std::deque<TPartsBook::TNews> News = NewsWith(Its);
		Take(Its, News);
	}
	for (const TClaim &Its : Claims)
		if (Its.IsOpen && (!*Its.IsOpen || Book->WindowNumber() != 0)) Tell(Its.Name, *Its.IsOpen);
	for (const auto &[Name, Place] : Places) Keep(Name, Place);
	Places.clear();
	Client->SetRoom(Room.value_or(0));
	// What it closed was closed for nobody. It hears that it is still there, and may do it again.
	for (THeard &Its : Heard) {
		if (!std::exchange(Its.IsClosing, false)) continue;
		const TPartsBook::TOpen *Open = Book->Find(Its.Part.Name);
		if (Open == nullptr || Open->Number != Its.Part.Number) continue;
		Book->News.push_back({TDoing::Closed, {Open->Name, Open->Number, nullptr}});
		Book->News.push_back({TDoing::Opened, *Open, {}, 0, true});
		Book->NeedsRoom = true;
	}
}

std::optional<TPartPlace> TSetParts::PlaceOf(IClientParts &InClient, std::string_view Name) const
{
	std::optional<TPartPlace> Its = InClient.Remember(Name, 0, {});
	if (const auto Newer = Places.find(Name); Newer != Places.end()) {
		if (!Its) Its.emplace();
		Merge(*Its, Newer->second);
	}
	return Its == TPartPlace() ? std::nullopt : Its;
}

std::vector<std::string> TSetParts::ClaimNames() const
{
	std::vector<std::string> Names = Replaced;
	for (const TClaim &Its : Claims)
		if (!IsReplaced(Its.Name)) Names.push_back(Its.Name);
	return Names;
}

void TSetParts::TellClaims(const std::vector<std::string> &Names)
{
	Client->SetClaims(Names);
	Book->EndClaims(Names);
}

// The news once the window is claimed: its owner hears whether it is open, and the others that the client's is gone.
std::deque<TPartsBook::TNews> TSetParts::NewsWith(const TClaim &Its)
{
	std::deque<TPartsBook::TNews> All;
	const auto IsIts = [&Its](const std::string &Name) { return ClaimName(Name) == Its.Name; };
	for (const TPartsBook::TNews &News : Book->News)
		if (!IsIts(News.Part.Name)) All.push_back(News);
	for (const THeard &Old : Heard)
		if (IsIts(Old.Part.Name)) All.push_back({TDoing::Closed, {Old.Part.Name, Old.Part.Number, nullptr}});
	for (const std::string &Name : Its.Told)
		if (Book->Find(Name) == nullptr) All.push_back({TDoing::Closed, {Name, 0, nullptr}});
	for (const TPartsBook::TOpen &Open : Book->Open)
		if (IsIts(Open.Name) && !std::ranges::contains(Its.Told, Open.Name)) All.push_back({TDoing::Opened, {Open.Name, 0, nullptr}});
	return All;
}

// The client's window is gone, and the module makes its own where that was open.
void TSetParts::Take(TClaim &Its, std::deque<TPartsBook::TNews> &News) noexcept
{
	Book->News.swap(News);
	Its.Told.clear();
	for (TPartsBook::TOpen &Open : Book->Open) {
		if (ClaimName(Open.Name) != Its.Name) continue;
		Open.Number = 0;
		Open.View = nullptr;
	}
}

void TSetParts::Tell(std::string_view Name, bool Opens)
{
	// The answer to an older closing, when the next game has opened it again already: its owner hears of that next.
	if (!Opens && std::ranges::any_of(Book->News, [&](const TPartsBook::TNews &News) { return News.Kind == TDoing::Opened && News.Part.Number == 0 && News.Part.Name == Name; })) return;
	const TPartsBook::TOpen *Its = Book->Find(Name);
	if (Opens && Its == nullptr) Book->Open.push_back({std::string(Name), 0, nullptr});
	if (!Opens && Its != nullptr) Book->Open.erase(Book->Open.begin() + (Its - Book->Open.data()));
	Client->SetOpen(Name, Opens);
}

void TSetParts::Keep(std::string_view Name, const TPartPlace &Place)
{
	THeard *Its = Find(Name);
	const int Number = Its == nullptr ? 0 : Its->Part.Number;
	if (Number == 0 && FindClaim(Name) == nullptr) return;
	const std::optional<TPartPlace> Now = Client->Remember(Name, Number, Place);
	if (Its == nullptr || !Now) return;
	Its->Part.View = WithPlace(*Its->Part.View, *Now);
	for (TPartsBook::TNews &News : Book->News)
		if (News.Part.Number == Number && News.Part.View != nullptr) News.Part.View = WithPlace(*News.Part.View, *Now);
	if (TPartsBook::TOpen *Open = Book->Find(Name); Open != nullptr && Open->Number == Number) Open->View = WithPlace(*Open->View, *Now);
}

} // namespace patella::mods

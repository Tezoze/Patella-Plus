#include "mods/Host.h"

#include "mods/Api.h"
#include "mods/KeyName.h"
#include "mods/Storage.h"
#include "mods/UiApi.h"
#include "types/Cp1252.h"

#include <lua.h>
#include <lualib.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <climits>
#include <cmath>
#include <cstdint>
#include <exception>
#include <expected>
#include <format>
#include <fstream>
#include <optional>
#include <ranges>
#include <set>
#include <stdexcept>
#include <system_error>
#include <thread>
#include <utility>

namespace patella::mods {

namespace {

namespace fs = std::filesystem;

constexpr std::size_t MaxHandlers = 200; // of one mod, keys included
constexpr std::size_t MaxTimers = 100;
constexpr double ShortestTimerMs = 50;
// Handlers that a mod ended and that wait for the end of the call. Their number is no limit for a sensible mod.
constexpr std::size_t MaxUnused = 10000;
constexpr double PassMs = 100;    // for all calls of one mod in one Update; the last one may go over it
constexpr double WindowMs = 1250; // in five seconds
// For all mods together, where there are several.
constexpr double AllPassMs = 25;  // the rest waits for the next pass; presses and onLeave never wait
constexpr double LeastPassMs = 1; // also when the pages took all of it
constexpr double AllWindowMs = 2500;
constexpr int MaxErrorsInARow = 10;
constexpr std::size_t MaxLines = 500; // of talk and server text that wait, for all mods and for each
constexpr std::size_t MaxPresses = 20;
constexpr std::size_t MaxActions = 100; // of the windows, for all mods
constexpr std::size_t MaxWindows = 16;  // of one mod, dialogs included
constexpr std::size_t MaxOverlays = 4;
constexpr std::size_t MaxPictures = 16; // of one mod
constexpr std::uintmax_t MaxSourceMB = 1;
constexpr std::uintmax_t MaxPictureMB = 4; // more than the largest that a page may show takes
constexpr double SaveMs = 5000;            // between two saves of one file
// The last save may have no later one: the client may be about to end. Another program that has the file open, a virus scanner
// or a second client, is soon done with it.
constexpr int LastTries = 5;
constexpr std::chrono::milliseconds BetweenTries{15};
constexpr double LookMs = 1000;  // between two looks at the files, in developer mode
constexpr double LookShare = 20; // and so many times as long as the look took
constexpr std::size_t MaxWatchedEntries = 10000;
constexpr const char *MainFile = "main.luau";

// Whether an open page can have it anew.
bool IsStyleFile(const fs::path &File) { return File.extension() == ".rcss" || File.extension() == ".png"; }

// ---- The player's choice: "id permission permission" ----

std::vector<std::string_view> Split(std::string_view Entry)
{
	std::vector<std::string_view> Parts;
	while (!Entry.empty()) {
		const std::size_t Space = (std::min)(Entry.find(' '), Entry.size());
		if (Space > 0) Parts.push_back(Entry.substr(0, Space));
		Entry.remove_prefix((std::min)(Space + 1, Entry.size()));
	}
	return Parts;
}

std::string_view IdOf(std::string_view Entry)
{
	const std::vector<std::string_view> Parts = Split(Entry);
	return Parts.empty() ? std::string_view() : Parts.front();
}

const std::string *FindEntry(const std::vector<std::string> &Entries, std::string_view Id)
{
	const auto Found = std::ranges::find(Entries, Id, [](const std::string &Entry) { return IdOf(Entry); });
	return Found == Entries.end() ? nullptr : &*Found;
}

// What the mod asks for and the player hasn't agreed to; Entry is nullptr when the mod isn't on.
std::vector<std::string> NewPermissions(const TPackage &Package, const std::string *Entry)
{
	std::vector<std::string_view> Agreed;
	if (Entry != nullptr) Agreed = Split(*Entry);
	std::vector<std::string> Result;
	for (const std::string &Permission : Package.Permissions)
		if (std::ranges::find(Agreed.begin() + (Agreed.empty() ? 0 : 1), Agreed.end(), Permission) == Agreed.end()) Result.push_back(Permission);
	return Result;
}

// The id that a package in this folder must have; empty where the name has other characters than ASCII. Known also when
// mod.json can't be read.
std::string FolderId(const TPackage &Package)
{
	const fs::path Name = Package.Folder.filename();
	std::string Id;
	for (const fs::path::value_type Character : Name.native()) {
		if (Character < 0x20 || Character > 0x7E) return {};
		const char Letter = static_cast<char>(Character);
		Id += Letter >= 'A' && Letter <= 'Z' ? static_cast<char>(Letter - 'A' + 'a') : Letter;
	}
	return Id;
}

// ---- Files ----

std::expected<std::string, std::string> ReadSource(const fs::path &Path, std::string_view Name, std::uintmax_t MaxMB = MaxSourceMB)
{
	const auto Refuse = [Name](std::string_view Reason) { return std::unexpected(std::format("\"{}\" {}", Name, Reason)); };
	std::error_code Error;
	if (fs::status(Path, Error).type() == fs::file_type::not_found) return std::unexpected(std::format("there is no \"{}\"", Name));
	const std::uintmax_t Size = fs::file_size(Path, Error);
	if (Error) return Refuse("cannot be read");
	if (Size > MaxMB << 20) return Refuse(std::format("is larger than {} MB", MaxMB));
	std::ifstream File(Path, std::ios::binary);
	std::string Text(static_cast<std::size_t>(Size) + 1, '\0'); // one more: it may have grown
	if (File) File.read(Text.data(), static_cast<std::streamsize>(Text.size()));
	if (!File.is_open() || File.bad()) return Refuse("cannot be read");
	Text.resize(static_cast<std::size_t>(File.gcount()));
	if (Text.size() > Size) return Refuse("changed while it was read");
	return Text;
}

// What the pages of one mod read; they may live a little longer than the mod.
class TPageFiles {
public:
	explicit TPageFiles(TPackage InPackage) : Package(std::move(InPackage)) {}
	std::expected<std::string, std::string> Read(std::string_view Name)
	{
		std::expected<fs::path, std::string> Path = PathInside(Package, Name);
		if (!Path) return std::unexpected(std::move(Path.error()));
		const auto IsSame = [](char One, char Other) { return One == Other || (One >= 'A' && One <= 'Z' && One - 'A' + 'a' == Other); };
		if (Name.size() < 4 || !std::ranges::equal(Name.substr(Name.size() - 4), std::string_view(".png"), IsSame)) return ReadSource(*Path, Name);
		if (!Pictures.contains(*Path) && Pictures.size() >= MaxPictures) return std::unexpected(std::format("a mod can have at most {} pictures", MaxPictures));
		std::expected<std::string, std::string> Bytes = ReadSource(*Path, Name, MaxPictureMB);
		if (Bytes) Pictures.insert(std::move(*Path));
		return Bytes;
	}

private:
	TPackage Package;
	std::set<fs::path> Pictures; // that were read
};

// ---- Arguments of events ----

template <typename TValue>
void PushArgument(lua_State *L, const TValue &Value)
{
	if constexpr (std::is_same_v<TValue, bool>)
		lua_pushboolean(L, Value ? 1 : 0);
	else if constexpr (std::is_arithmetic_v<TValue>)
		lua_pushnumber(L, static_cast<double>(Value));
	else if constexpr (std::is_convertible_v<TValue, std::string_view>)
		lua_pushlstring(L, Value.data(), Value.size());
	else
		PushView(L, Value);
}

template <typename TValue>
void PushArgument(lua_State *L, const std::optional<TValue> &Value)
{
	if (Value)
		PushArgument(L, *Value);
	else
		lua_pushnil(L);
}

template <typename TValue>
void PushArgument(lua_State *L, const std::shared_ptr<const TValue> &Value)
{ PushArgument(L, *Value); }

using TPushArguments = std::function<int(lua_State *)>;

// Puts the values on the stack anew for each handler: what one does to a list, the next doesn't see.
template <typename... TValues>
TPushArguments Arguments(TValues... Values)
{
	return [Values...](lua_State *L) {
		luaL_checkstack(L, static_cast<int>(sizeof...(Values)), "too many arguments");
		(PushArgument(L, Values), ...);
		return static_cast<int>(sizeof...(Values));
	};
}

// ---- The player's changes ----

// Compares the values of one event, tells Changed of each difference and makes Seen what Now is.
using TChanged = std::function<void(TPushArguments)>;
using TCompare = void (*)(const TPlayerView &Now, TPlayerView &Seen, const TChanged &Changed);

template <typename TValue>
bool IsSame(const TValue &One, const TValue &Other)
{ return One == Other; }

// The creature may have moved or lost health.
bool IsSame(const std::optional<TCreatureView> &One, const std::optional<TCreatureView> &Other)
{
	return One.has_value() == Other.has_value() && (!One || One->Id == Other->Id);
}

// Others: they change with it, and their change is told, too.
template <auto Member, auto... Others>
void CompareValue(const TPlayerView &Now, TPlayerView &Seen, const TChanged &Changed)
{
	if (!IsSame(Now.*Member, Seen.*Member) || (... || !IsSame(Now.*Others, Seen.*Others))) Changed(Arguments(Now.*Member, Seen.*Member));
	Seen.*Member = Now.*Member;
	((Seen.*Others = Now.*Others), ...);
}

// For the arrays; Words has the names of their places.
template <auto Member, bool WithBefore = true>
void CompareEach(const char *Words, const TPlayerView &Now, TPlayerView &Seen, const TChanged &Changed)
{
	for (std::size_t Index = 0; Index < (Now.*Member).size(); ++Index) {
		const auto &Value = (Now.*Member)[Index];
		auto &Before = (Seen.*Member)[Index];
		if (Value == Before) continue;
		if constexpr (WithBefore)
			Changed(Arguments(Word(Words, Index), Value, Before));
		else
			Changed(Arguments(Word(Words, Index), Value));
		Before = Value;
	}
}

const TApiEntry &FindEvent(std::string_view Area, std::string_view Name)
{
	for (const TApiEntry &Entry : ApiTable())
		if (Entry.Kind == TKind::Event && Entry.Area == Area && Entry.Name == Name) return Entry;
	throw std::logic_error("there is no such event");
}

struct TPlayerEvent {
	const TApiEntry &Event;
	TCompare Compare;
};

const std::vector<TPlayerEvent> &PlayerEvents()
{
	static const std::vector<TPlayerEvent> Events = {
		{FindEvent("player", "onLevel"), CompareValue<&TPlayerView::Level, &TPlayerView::LevelPercent>},
		{FindEvent("player", "onExperience"), CompareValue<&TPlayerView::Experience>},
		{FindEvent("player", "onHealth"), CompareValue<&TPlayerView::Health, &TPlayerView::MaxHealth>},
		{FindEvent("player", "onMana"), CompareValue<&TPlayerView::Mana, &TPlayerView::MaxMana>},
		{FindEvent("player", "onMagicLevel"), CompareValue<&TPlayerView::MagicLevel, &TPlayerView::MagicLevelPercent>},
		{FindEvent("player", "onCapacity"), CompareValue<&TPlayerView::Capacity>},
		{FindEvent("player", "onSoul"), CompareValue<&TPlayerView::Soul>},
		{FindEvent("player", "onStamina"), CompareValue<&TPlayerView::Stamina>},
		{FindEvent("player", "onPosition"), CompareValue<&TPlayerView::Position>},
		{FindEvent("player", "onTarget"), CompareValue<&TPlayerView::Target>},
		{FindEvent("player", "onFollowing"), CompareValue<&TPlayerView::Following>},
		{FindEvent("player", "onSkill"), [](const TPlayerView &Now, TPlayerView &Seen, const TChanged &Changed) { CompareEach<&TPlayerView::Skills>(SkillWords, Now, Seen, Changed); }},
		{FindEvent("player", "onCondition"), [](const TPlayerView &Now, TPlayerView &Seen, const TChanged &Changed) { CompareEach<&TPlayerView::Conditions, false>(ConditionWords, Now, Seen, Changed); }},
		{FindEvent("player", "onEquipment"), [](const TPlayerView &Now, TPlayerView &Seen, const TChanged &Changed) { CompareEach<&TPlayerView::Equipment>(SlotWords, Now, Seen, Changed); }},
	};
	return Events;
}

// The other events.
struct TEvents {
	const TApiEntry &Appear = FindEvent("creatures", "onAppear");
	const TApiEntry &Disappear = FindEvent("creatures", "onDisappear");
	const TApiEntry &CreatureHealth = FindEvent("creatures", "onHealth");
	const TApiEntry &Move = FindEvent("creatures", "onMove");
	const TApiEntry &Open = FindEvent("containers", "onOpen");
	const TApiEntry &Change = FindEvent("containers", "onChange");
	const TApiEntry &Close = FindEvent("containers", "onClose");
	const TApiEntry &Talk = FindEvent("chat", "onTalk");
	const TApiEntry &Text = FindEvent("chat", "onText");
	const TApiEntry &Leave = FindEvent("game", "onLeave");
	const TApiEntry WindowClosed{"window", "onClose", TKind::Event, {}, TType::Connection, false, false, nullptr, "", nullptr}; // not in the table
};

const TEvents &Events()
{
	static const TEvents All;
	return All;
}

// ---- Lists ----

// Sorted by the number and without repetitions. Shared, so that no mod needs a copy of its own.
template <typename TView>
using TList = std::shared_ptr<const std::vector<TView>>;

template <auto Number, typename TView>
TList<TView> Sorted(std::vector<TView> Views)
{
	std::ranges::sort(Views, {}, Number);
	const auto Repeated = std::ranges::unique(Views, {}, Number);
	Views.erase(Repeated.begin(), Repeated.end());
	return std::make_shared<const std::vector<TView>>(std::move(Views));
}

TList<TCreatureView> Sorted(std::vector<TCreatureView> Views) { return Sorted<&TCreatureView::Id>(std::move(Views)); }
TList<TContainerView> Sorted(std::vector<TContainerView> Views) { return Sorted<&TContainerView::Number>(std::move(Views)); }

// Calls Visit(Before, Now) for each number that either list has; nullptr where it is missing. The pointers keep the lists.
template <auto Number, typename TView, typename TVisit>
void Match(const TList<TView> &Before, const TList<TView> &Now, TVisit Visit)
{
	const std::shared_ptr<const TView> None;
	const auto At = [](const TList<TView> &List, std::size_t Index) { return std::shared_ptr<const TView>(List, &(*List)[Index]); };
	std::size_t Old = 0;
	std::size_t New = 0;
	while (Old < Before->size() || New < Now->size()) {
		const bool HasOld = Old < Before->size() && (New == Now->size() || !((*Now)[New].*Number < (*Before)[Old].*Number));
		const bool HasNew = New < Now->size() && (Old == Before->size() || !((*Before)[Old].*Number < (*Now)[New].*Number));
		Visit(HasOld ? At(Before, Old) : None, HasNew ? At(Now, New) : None);
		if (HasOld) ++Old;
		if (HasNew) ++New;
	}
}

bool IsSame(const TContainerView &One, const TContainerView &Other)
{
	return One.Name == Other.Name && One.Capacity == Other.Capacity && One.Items == Other.Items;
}

// ---- The mod's work ----

// How long a mod has worked in the last five seconds, a quarter of a second more or less.
class TWorkload {
public:
	void Add(double Now, double Ms)
	{
		const auto Slice = static_cast<std::int64_t>(std::floor(Now / SliceMs));
		for (int Step = 0; Current < Slice && Step < static_cast<int>(Slices.size()); ++Step) {
			++Current;
			Slices[Place(Current)] = 0;
		}
		Current = (std::max)(Current, Slice);
		Slices[Place(Current)] += Ms;
	}
	[[nodiscard]] double Sum(double Now) const
	{
		const auto Slice = static_cast<std::int64_t>(std::floor(Now / SliceMs));
		double Result = 0;
		for (std::int64_t Age = (std::max)(Slice - Current, std::int64_t{0}); Age < std::int64_t{Count}; ++Age) Result += Slices[Place(Slice - Age)];
		return Result;
	}

private:
	static constexpr double SliceMs = 250;
	static constexpr std::size_t Count = 20;
	static std::size_t Place(std::int64_t Slice) { return static_cast<std::size_t>(((Slice % std::int64_t{Count}) + std::int64_t{Count}) % std::int64_t{Count}); }
	std::array<double, Count> Slices{};
	std::int64_t Current = 0;
};

[[noreturn]] void Raise(lua_State *L, const std::string &Text)
{
	lua_pushlstring(L, Text.data(), Text.size());
	lua_error(L);
}

} // namespace

// ---- One mod ----

// One of the mod's two files of stored values.
struct THost::TKept {
	std::string ModName;
	TStoredValues Values;
	double NextSave = 0;
	bool ToldOfSaving = false; // that it fails
};

class THost::TMod final : public TModContext {
public:
	struct THandler {
		int Number;
		const TApiEntry *Event; // nullptr for a key
		int Key;
		std::string Label;
		int Reference;
		int Window = 0; // whose closing it waits for
	};
	struct TTimer {
		int Number;
		int Reference;
		double Interval, Due;
		bool Repeats;
	};
	// An event on its way to the handlers.
	struct TPending {
		const TApiEntry *Event;
		TPush Push;
		int From; // the handler to be called next: the first with this number or a higher one
		int To;   // later ones came after the event
		bool IsLine;
		int Window = 0;
	};
	struct TWindow {
		int Number; // for the mod
		TWindowRequest Request;
		std::vector<std::pair<std::string, int>> Actions; // references
		std::optional<int> Shown;                         // the client's number, while it is open
	};
	enum class TPressState { None,
		Fresh,
		Used };

	TMod(THost &InHost, TPackage InPackage) : TModContext(InHost.Game, InPackage.Name), Host(InHost), Package(std::move(InPackage)), Own{ModName, {InHost.Folders.Data, Package.Id, InHost.CharacterFile}}, Shared{ModName, {InHost.Folders.Data, Package.Id, std::string(SharedValuesFile)}}, Files(std::make_shared<TPageFiles>(Package)), Counts(ApiTable().size()), Machine(TLimits{}, InHost.DeepStack)
	{
		RegisterApi(Machine, *this);
		lua_State *L = Machine.State();
		lua_pushlightuserdata(L, this);
		lua_pushcclosure(L, Require, "require", 1);
		lua_setglobal(L, "require");
		Machine.Seal();
	}

	bool MayAct() override { return std::ranges::find(Package.Permissions, std::string_view("act")) != Package.Permissions.end(); } // agreed to, or it wouldn't run
	std::string TakePress() override
	{
		if (Press == TPressState::None) return std::string(NoPress);
		if (Press == TPressState::Used) return "only one action per key press or click";
		Press = TPressState::Used;
		return {};
	}

	std::expected<int, std::string> Connect(const TApiEntry &Event, int Handler) override
	{
		if (std::string Problem = HandlerProblem(); !Problem.empty()) return std::unexpected(std::move(Problem));
		if (!Watches(Event)) StartWatching(Event);
		Handlers.push_back({LastNumber + 1, &Event, 0, {}, Handler});
		++Counts[PlaceOf(Event)];
		return ++LastNumber;
	}

	// The API has checked the label.
	std::expected<int, std::string> BindKey(int Code, std::string_view Label, int Handler) override
	{
		if (std::string Problem = HandlerProblem(); !Problem.empty()) return std::unexpected(std::move(Problem));
		if (Game.KeyTaken(Code)) return std::unexpected(std::format("{} is the client's", KeyText(Code)));
		for (const auto &Mod : Host.Mods) {
			if (Mod->IsOver || Mod->FindKey(Code) == nullptr) continue;
			if (Mod.get() == this) return std::unexpected(std::format("{} is bound already", KeyText(Code)));
			return std::unexpected(std::format("{} belongs to \"{}\"", KeyText(Code), Mod->ModName));
		}
		Handlers.push_back({LastNumber + 1, nullptr, Code, std::string(Label), Handler});
		return ++LastNumber;
	}

	std::expected<int, std::string> AddTimer(double Ms, bool Repeats, int Handler) override
	{
		if (!(Ms >= ShortestTimerMs)) return std::unexpected(std::format("ms must be at least {}", ShortestTimerMs));
		if (Timers.size() >= MaxTimers) return std::unexpected(std::format("at most {} timers", MaxTimers));
		if (std::string Problem = NumberProblem(); !Problem.empty()) return std::unexpected(std::move(Problem));
		Timers.push_back({LastNumber + 1, Handler, Ms, Game.Milliseconds() + Ms, Repeats});
		return ++LastNumber;
	}

	void Disconnect(int Connection) override
	{
		if (const auto Found = std::ranges::find(Handlers, Connection, &THandler::Number); Found != Handlers.end()) {
			Unused.push_back(Found->Reference);
			if (Found->Event != nullptr && Found->Window == 0) --Counts[PlaceOf(*Found->Event)];
			Handlers.erase(Found);
		} else if (const auto Timer = std::ranges::find(Timers, Connection, &TTimer::Number); Timer != Timers.end()) {
			Unused.push_back(Timer->Reference);
			Timers.erase(Timer);
		}
	}

	std::expected<int, TWindowRefusal> MakeWindow(TWindowWish Wish) override
	{
		using enum TWindowRequest::TKind;
		const bool IsDialog = Wish.Kind == Dialog;
		const auto Refuse = [](std::string Text) { return std::unexpected(TWindowRefusal{std::move(Text), false}); };
		if (IsDialog && Press == TPressState::None) return Refuse(std::string(NoPress));
		if (std::string Problem = NumberProblem(); !Problem.empty()) return Refuse(std::move(Problem));
		const auto Old = std::ranges::find(Windows, Wish.Name, [](const TWindow &Window) { return Window.Request.Name; });
		// A dialog that was closed makes room for the next one. The client knows whether it is: its closing may be on the way here.
		const bool Replaces = IsDialog && Old != Windows.end() && Old->Request.Kind == Dialog;
		if (Old != Windows.end() && !Replaces) return Refuse(std::format("the name \"{}\" is taken: give another one in options", Wish.Name));
		const auto Overlays = static_cast<std::size_t>(std::ranges::count(Windows, Overlay, [](const TWindow &Window) { return Window.Request.Kind; }));
		if (Wish.Kind == Overlay && Overlays >= MaxOverlays) return Refuse(std::format("at most {} overlays", MaxOverlays));
		if (Wish.Kind != Overlay && !Replaces && Windows.size() - Overlays >= MaxWindows) return Refuse(std::format("at most {} windows and dialogs", MaxWindows));

		TWindow Made{LastNumber + 1, {Wish.Kind, Package.Id, ModName, Wish.Name, Wish.Width, Wish.Height, Wish.Floats, {}}, {}, {}};
		ui::TPageSource &Source = Made.Request.Source;
		Source.FileName = std::move(Wish.File);
		Source.Read = [Its = Files](std::string_view Name) { return Its->Read(Name); };
		Source.Data = std::move(Wish.Data);
		for (const auto &[Name, Reference] : Wish.Actions) Source.Actions.push_back(Name);
		Source.IsOverlay = Wish.Kind == Overlay;
		if (TWindowRefusal Refusal = Show(Made, HasPress()); !Refusal.Text.empty()) return std::unexpected(std::move(Refusal));
		if (Replaces) Forget(Old);
		Windows.push_back(std::move(Made));
		// Last: until here they are the caller's.
		Windows.back().Actions = std::move(Wish.Actions);
		return ++LastNumber;
	}
	TWindowRefusal OpenWindow(int Number) override
	{
		const auto Window = std::ranges::find(Windows, Number, &TWindow::Number);
		if (Window == Windows.end()) return {std::string(Replaced), false};
		if (Window->Shown) return {};
		if (Window->Request.Kind == TWindowRequest::TKind::Dialog && !HasPress()) return {std::string(NoPress), false};
		return Show(*Window, HasPress());
	}
	void CloseWindow(int Number) override
	{
		const auto Window = std::ranges::find(Windows, Number, &TWindow::Number);
		if (Window == Windows.end() || !Window->Shown) return;
		Host.Windows.Close(*std::exchange(Window->Shown, std::nullopt));
	}
	bool IsWindowOpen(int Number) override
	{
		const auto Window = std::ranges::find(Windows, Number, &TWindow::Number);
		return Window != Windows.end() && Window->Shown.has_value();
	}
	std::expected<int, std::string> ConnectClose(int Number, int Handler) override
	{
		if (std::ranges::find(Windows, Number, &TWindow::Number) == Windows.end()) return std::unexpected(std::string(Replaced));
		if (std::string Problem = HandlerProblem(); !Problem.empty()) return std::unexpected(std::move(Problem));
		Handlers.push_back({LastNumber + 1, &Events().WindowClosed, 0, {}, Handler, Number});
		return ++LastNumber;
	}
	static bool CanShow(const TWindow &Window) { return !Window.Shown && Window.Request.Kind != TWindowRequest::TKind::Dialog; }
	// For the player, who gets no dialog this way.
	void ShowWindows()
	{
		for (TWindow &Window : Windows) {
			if (!CanShow(Window)) continue;
			if (const TWindowRefusal Refusal = Show(Window, true); !Refusal.Text.empty()) Host.Print(ModName, Refusal.Text, true);
		}
	}
	// The open window with the client's number, or nullptr.
	[[nodiscard]] TWindow *FindShown(int Shown)
	{
		const auto Window = std::ranges::find(Windows, Shown, &TWindow::Shown);
		return Window == Windows.end() ? nullptr : &*Window;
	}

	void PushStored(lua_State *L, std::string_view Name, bool IsShared) override
	{
		TKept &Kept = Readable(IsShared);
		if (!Kept.Values.Problem().empty()) throw std::runtime_error(Kept.Values.Problem());
		Kept.Values.Push(L, Name);
	}
	std::string Store(lua_State *L, int Index, std::string_view Name, bool IsShared) override
	{
		TKept &Kept = Readable(IsShared);
		return Kept.Values.Problem().empty() ? Kept.Values.Keep(L, Index, Name) : Kept.Values.Problem();
	}
	void Read(TKept &Kept)
	{
		const auto Newer = std::ranges::find_if(Host.Unsaved, [Path = Kept.Values.Path()](const TKept &Other) { return Other.Values.Path() == Path; });
		if (Newer != Host.Unsaved.end()) {
			Kept = std::move(*Newer);
			Host.Unsaved.erase(Newer);
			return;
		}
		if (const std::string Damage = Kept.Values.Read(); !Damage.empty()) Host.Print(ModName, Damage, true);
	}

	[[nodiscard]] bool Watches(const TApiEntry &Event) const { return Counts[PlaceOf(Event)] > 0; }

	[[nodiscard]] const THandler *FindKey(int Code) const
	{
		const auto Found = std::ranges::find(Handlers, Code, &THandler::Key);
		return Found == Handlers.end() ? nullptr : &*Found;
	}
	[[nodiscard]] const THandler *FindHandler(int Number) const
	{
		const auto Found = std::ranges::find(Handlers, Number, &THandler::Number);
		return Found == Handlers.end() ? nullptr : &*Found;
	}
	// The next of the event's handlers, or nullptr.
	[[nodiscard]] const THandler *NextHandler(const TPending &Event) const
	{
		for (const THandler &Handler : Handlers)
			if (Handler.Event == Event.Event && Handler.Window == Event.Window && Handler.Number >= Event.From && Handler.Number <= Event.To) return &Handler;
		return nullptr;
	}

	void Queue(const TApiEntry &Event, TPush Push, bool IsLine = false, int Window = 0) { Pending.push_back({&Event, std::move(Push), 0, LastNumber, IsLine, Window}); }

	// Takes the longest due timer's handler, or nothing.
	std::optional<int> TakeTimer(double Now)
	{
		const auto First = std::ranges::min_element(Timers, {}, &TTimer::Due);
		if (First == Timers.end() || First->Due > Now) return std::nullopt;
		const int Handler = First->Reference;
		if (First->Repeats) {
			First->Due += First->Interval;
			if (First->Due <= Now) First->Due = Now + First->Interval;
		} else {
			Unused.push_back(Handler);
			Timers.erase(First);
		}
		return Handler;
	}

	// Lets go of the handlers that were removed; not while Luau runs.
	void Release()
	{
		for (const int Reference : Unused) lua_unref(Machine.State(), Reference);
		Unused.clear();
	}

	TError Load()
	{
		Read(Own);
		Read(Shared);
		if (Host.Abandoned) return {};
		const std::expected<fs::path, std::string> Path = PathInside(Package, MainFile);
		if (!Path) return {Path.error(), {}};
		MainPath = *Path;
		const std::expected<std::string, std::string> Source = ReadSource(MainPath, MainFile);
		if (!Source) return {Source.error(), {}};
		Machine.TellStack(Host.IsDeveloper);
		return Machine.Load(MainFile, *Source).value_or(TError{});
	}

	THost &Host;
	const TPackage Package;
	TKept Own, Shared;              // this character's values, and those for all
	std::vector<THandler> Handlers; // by number
	std::vector<TTimer> Timers;
	std::vector<TWindow> Windows; // also those that are closed
	std::deque<TPending> Pending;
	std::size_t PendingLines = 0;
	// What its handlers know: the values of the last events. Each event has its own, as each may be watched from another time on.
	TPlayerView SeenPlayer;
	std::map<const TApiEntry *, TList<TCreatureView>> SeenCreatures;
	std::map<const TApiEntry *, TList<TContainerView>> SeenContainers;
	TPressState Press = TPressState::None;
	bool IsClickUsed = false; // the press of the last click in a window
	TWorkload Workload;
	double PassStart = 0; // Machine.SpentMs() at the beginning of this Update
	int ErrorsInARow = 0;
	bool ToldOfLines = false;
	bool IsLeaving = false; // its onLeave handlers were called
	bool IsOver = false;    // none of its code runs again; set by Finish

private:
	// A file of the mod for require.
	struct TFile {
		std::string Name;
		fs::path Path;
		std::string Source;
		std::optional<int> Value; // it ran already
		std::string Problem;
	};

	// Tries again when the file couldn't be read: another client may have been at it, or the player may have helped.
	TKept &Readable(bool IsShared)
	{
		TKept &Kept = IsShared ? Shared : Own;
		if (!Kept.Values.Problem().empty()) Read(Kept);
		return Kept;
	}

	static constexpr std::string_view NoPress = "only in answer to a key press or a click";
	static constexpr std::string_view Replaced = "a newer dialog has taken this one's name";
	static TWindowRefusal OtherDialog() { return {"another dialog is open", true}; }

	[[nodiscard]] bool HasPress() const { return Press != TPressState::None; }

	// Has the client open it. Without a problem it may stay closed.
	TWindowRefusal Show(TWindow &Window, bool Force)
	{
		std::expected<std::optional<int>, std::string> Opened = Host.Windows.Open(Window.Request, Force);
		if (Opened) {
			Window.Shown = *Opened;
			return Window.Shown || Window.Request.Kind != TWindowRequest::TKind::Dialog ? TWindowRefusal() : OtherDialog();
		}
		// An error is one line: the first mistake. The others are told here.
		std::string &Problem = Opened.error();
		const std::size_t End = Problem.find('\n');
		for (std::size_t Begin = End; Begin != std::string::npos;) {
			const std::size_t Next = Problem.find('\n', ++Begin);
			Host.Print(ModName, std::string_view(Problem).substr(Begin, Next - Begin), true);
			Begin = Next;
		}
		if (End != std::string::npos) Problem.resize(End);
		return {Problem.empty() ? "it can't be shown" : std::move(Problem), false};
	}

	void Forget(std::vector<TWindow>::iterator Window)
	{
		for (const auto &[Name, Reference] : Window->Actions) Unused.push_back(Reference);
		for (const THandler &Handler : Handlers)
			if (Handler.Window == Window->Number) Unused.push_back(Handler.Reference);
		std::erase_if(Handlers, [Number = Window->Number](const THandler &Handler) { return Handler.Window == Number; });
		Windows.erase(Window);
	}

	static std::size_t PlaceOf(const TApiEntry &Event) { return static_cast<std::size_t>(&Event - ApiTable().data()); }

	[[nodiscard]] std::string NumberProblem() const
	{
		if (Unused.size() >= MaxUnused || LastNumber == INT_MAX) return "too many handlers and timers were made and stopped";
		return {};
	}
	[[nodiscard]] std::string HandlerProblem() const
	{
		if (Handlers.size() >= MaxHandlers) return std::format("at most {} handlers", MaxHandlers);
		return NumberProblem();
	}

	// The event's first handler: it begins with the state of now.
	void StartWatching(const TApiEntry &Event)
	{
		for (const TPlayerEvent &PlayerEvent : PlayerEvents())
			if (&PlayerEvent.Event == &Event) PlayerEvent.Compare(Player(), SeenPlayer, [](const TPush &) {});
		const std::string_view Area = Event.Area;
		if (Area == "creatures") SeenCreatures[&Event] = Sorted(Creatures());
		if (Area == "containers") SeenContainers[&Event] = Sorted(Containers());
	}

	[[nodiscard]] TFile FindFile(std::string_view Name) const
	{
		TFile File;
		File.Name = std::string(Name) + ".luau";
		std::expected<fs::path, std::string> Path = PathInside(Package, File.Name);
		if (!Path) {
			File.Problem = Path.error();
			return File;
		}
		File.Path = std::move(*Path);
		if (const auto Found = Modules.find(File.Path); Found != Modules.end()) {
			File.Value = Found->second;
		} else if (File.Path == MainPath) {
			File.Problem = std::format("{} can't be loaded again", MainFile);
		} else if (std::ranges::find(Loading, File.Path, &TFile::Path) != Loading.end()) {
			File.Problem = Loading.back().Path == File.Path ? std::format("{} needs itself", File.Name) : std::format("{} and {} need each other", Loading.back().Name, File.Name);
		} else if (std::expected<std::string, std::string> Source = ReadSource(File.Path, File.Name); Source) {
			File.Source = std::move(*Source);
		} else {
			File.Problem = Source.error();
		}
		return File;
	}

	// The mods' require("name"): the value of name.luau, which runs once.
	static int Require(lua_State *L)
	{
		lua_callbacks(L)->interrupt(L, -1); // asks for the time, which reading a file takes
		auto &Mod = *static_cast<TMod *>(lua_tolightuserdata(L, lua_upvalueindex(1)));
		TFile File;
		if (lua_type(L, 1) == LUA_TSTRING) {
			std::size_t Size = 0;
			const char *Begin = lua_tolstring(L, 1, &Size);
			try {
				File = Mod.FindFile({Begin, Size});
			} catch (const std::exception &) {
				File.Problem = "not enough memory";
			}
		} else {
			File.Problem = "name must be a string";
		}
		if (!File.Problem.empty()) {
			luaL_where(L, 1);
			Raise(L, std::string(lua_tostring(L, -1)) + "require: " + File.Problem);
		}
		if (File.Value) {
			lua_getref(L, *File.Value);
			return 1;
		}
		std::optional<TError> Error;
		{
			const TLoading Entry(Mod.Loading, {File.Name, File.Path, {}, {}, {}});
			Error = Mod.Machine.Require(L, File.Name, File.Source);
		}
		if (Error) Raise(L, Error->Text);
		Mod.Modules.emplace(File.Path, lua_ref(L, -1));
		return 1;
	}

	// While a file runs that require loads.
	class TLoading {
	public:
		TLoading(std::vector<TFile> &InFiles, TFile File) : Files(InFiles) { Files.push_back(std::move(File)); }
		~TLoading() { Files.pop_back(); }
		TLoading(const TLoading &) = delete;
		TLoading &operator=(const TLoading &) = delete;

	private:
		std::vector<TFile> &Files;
	};

	std::shared_ptr<TPageFiles> Files;
	std::vector<int> Counts; // of the handlers, by the event's place in the API's table
	std::vector<int> Unused; // references of removed handlers
	int LastNumber = 0;
	fs::path MainPath;
	std::map<fs::path, int> Modules; // the values of the files that ran, as references
	std::vector<TFile> Loading;      // each required by the one before it

public:
	TMachine Machine; // the last: it goes before what its functions use
};

// Marks the mod whose code runs.
class THost::TCalling {
public:
	TCalling(TMod *&InPlace, TMod &Mod) : Place(InPlace) { Place = &Mod; }
	~TCalling() { Place = nullptr; }
	TCalling(const TCalling &) = delete;
	TCalling &operator=(const TCalling &) = delete;

private:
	TMod *&Place;
};

// ---- The state in one pass ----

// Fetched when the first mod needs it.
class THost::TSight {
public:
	explicit TSight(IModGame &InGame) : Game(InGame) {}
	const TPlayerView &Player()
	{
		if (!KnownPlayer) KnownPlayer = Game.Player();
		return *KnownPlayer;
	}
	const TList<TCreatureView> &Creatures()
	{
		if (!KnownCreatures) KnownCreatures = Sorted(Game.Creatures());
		return KnownCreatures;
	}
	const TList<TContainerView> &Containers()
	{
		if (!KnownContainers) KnownContainers = Sorted(Game.Containers());
		return KnownContainers;
	}

private:
	IModGame &Game;
	std::optional<TPlayerView> KnownPlayer;
	TList<TCreatureView> KnownCreatures;
	TList<TContainerView> KnownContainers;
};

// ---- From outside ----

THost::THost(IModGame &InGame, IModWindows &InWindows, TDeepStack InDeepStack, THostFolders InFolders, THostSettings &InSettings)
	: Game(InGame), Windows(InWindows), DeepStack(InDeepStack), Folders(std::move(InFolders)), Settings(InSettings)
{
}

THost::~THost()
{
	// The program ends in the middle of a mod's call: its machine is in use further up.
	if (Calling == nullptr) return;
	for (std::unique_ptr<TMod> &Mod : Mods) static_cast<void>(Mod.release());
}

// Everything that changes the mods goes through here, so that nothing happens while something else is halfway.
template <typename TJob>
void THost::Run(TJob Job)
{
	if (Busy || Abandoned) return;
	Busy = true;
	try {
		Job();
	} catch (...) {
		// No memory, or the client's own trouble. The next pass goes on.
	}
	Busy = false;
	if (Abandoned) return;
	std::erase_if(Presses, [](const TPress &Press) { return Press.Mod->IsOver; });
	std::erase_if(Mods, [](const std::unique_ptr<TMod> &Mod) { return Mod->IsOver; });
}

void THost::Update()
{
	Run([this] { Pass(); });
}

void THost::Stop() { Ask(TRequest::TKind::Stop, {}); }
void THost::SetOn(const std::string &Id, bool On) { Ask(On ? TRequest::TKind::On : TRequest::TKind::Off, Id); }
void THost::Reload(const std::string &Id) { Ask(TRequest::TKind::Reload, Id); }
void THost::ShowWindows(const std::string &Id) { Ask(TRequest::TKind::ShowWindows, Id); }

void THost::Abandon() noexcept
{
	Abandoned = true;
	if (Calling != nullptr) Calling->Machine.EndCall();
}

bool THost::TakeKey(int Code, bool Repeat)
{
	if (Abandoned) return false;
	// A held key stays the mod's, also when its handler has ended itself or the mod: the client would take Ctrl+Shift+Q for its
	// Ctrl+Q.
	if (Repeat && Code != 0 && Code == HeldKey) return true;
	if (!Repeat) HeldKey = 0;
	if (Mods.empty()) return false;
	try {
		for (const std::unique_ptr<TMod> &Mod : Mods) {
			if (Mod->IsOver) continue;
			const TMod::THandler *Handler = Mod->FindKey(Code);
			if (Handler == nullptr) continue;
			// The player may have given the key a hotkey since.
			if (Code == 0 || Game.KeyTaken(Code)) return false;
			if (!Repeat && Presses.size() < MaxPresses) Presses.push_back({Mod.get(), Handler->Number});
			if (!Repeat) HeldKey = Code;
			return true;
		}
	} catch (...) {
		// The client may have the key.
	}
	return false;
}

void THost::Talk(int Mode, const char *Speaker, int Level, int Channel, const char *Text)
{
	const std::string_view Kind = TalkWord(Mode);
	if (Kind.empty() || Session == TSession::Left || Abandoned) return;
	try {
		const auto Utf8 = [](const char *Given) { return text::Cp1252ToUtf8(Given == nullptr ? "" : Given); };
		auto Message = std::make_shared<TMessageView>(TMessageView{Utf8(Speaker), std::string(Kind), std::nullopt, Utf8(Text), std::nullopt});
		// The NPCs' tab has no number for act.say.
		if (Channel >= 0 && Kind != "npc") Message->Channel = Channel;
		if (Level > 0) Message->Level = Level;
		QueueLine(Events().Talk, Arguments(std::shared_ptr<const TMessageView>(std::move(Message))));
	} catch (...) {
		// No memory for it.
	}
}

void THost::ServerText(int Mode, const char *Text)
{
	const std::string_view Kind = TextWord(Mode);
	if (Kind.empty() || Session == TSession::Left || Abandoned) return;
	try {
		QueueLine(Events().Text, Arguments(Kind, std::make_shared<const std::string>(text::Cp1252ToUtf8(Text == nullptr ? "" : Text))));
	} catch (...) {
		// No memory for it.
	}
}

// Lines that come before the mods start wait for them.
void THost::QueueLine(const TApiEntry &Event, TPush Push)
{
	if (Session == TSession::Inside && Starting.empty() && std::ranges::none_of(Mods, [&Event](const std::unique_ptr<TMod> &Mod) { return Mod->Watches(Event); })) return;
	if (Lines.size() < MaxLines) {
		Lines.push_back({&Event, std::move(Push)});
	} else if (!ToldOfLines) {
		ToldOfLines = true;
		Print("Mods", "too many lines of chat at once: some did not reach the mods", true);
	}
}

std::vector<TModInfo> THost::List()
{
	if (Abandoned) return {};
	try {
		const std::vector<std::string> Entries = Settings.Mods();
		std::vector<const TMod *> Unlisted;
		for (const std::unique_ptr<TMod> &Mod : Mods)
			if (!Mod->IsOver) Unlisted.push_back(Mod.get());
		std::vector<TModInfo> Result;
		for (const TPackage &Package : FindPackages(Folders.Mods)) {
			// By the folder, too: mod.json may have been damaged since.
			const auto Is = [&Package](const TMod *Mod) { return Mod->Package.Folder == Package.Folder || (Package.Problem.empty() && Mod->Package.Id == Package.Id); };
			const auto Found = std::ranges::find_if(Unlisted, Is);
			const TMod *Running = Found == Unlisted.end() ? nullptr : *Found;
			if (Running != nullptr) Unlisted.erase(Found);
			Result.push_back(Describe(Package, Running, Entries));
		}
		// A mod runs on without its folder. The player must be able to switch it off.
		for (const TMod *Running : Unlisted) {
			TPackage Package = Running->Package;
			Package.Problem = "its files are gone";
			Result.push_back(Describe(Package, Running, Entries));
		}
		for (const TModInfo &Info : Result) Shown.insert_or_assign(Info.Id, Info.Permissions);
		return Result;
	} catch (...) {
		return {};
	}
}

std::string THost::Folder()
{
	try {
		const std::u8string Path = Folders.Mods.u8string();
		return text::Utf8ToCp1252({reinterpret_cast<const char *>(Path.data()), Path.size()});
	} catch (...) {
		return "mods"; // a name that is no Unicode
	}
}

TModInfo THost::Describe(const TPackage &Found, const TMod *Running, const std::vector<std::string> &Entries) const
{
	const auto Local = [](std::string_view Text) { return text::Utf8ToCp1252(Text); };
	const bool IsFine = Found.Problem.empty();
	const TPackage &Package = IsFine || Running == nullptr ? Found : Running->Package;
	TModInfo Info;
	Info.Id = FolderId(Package);
	Info.Name = Local(Package.Name);
	Info.Author = Local(Package.Author);
	Info.Version = Local(Package.Version);
	Info.CanTurnOn = IsFine;
	Info.Permissions = Package.Permissions;
	const std::string *Entry = Info.Id.empty() ? nullptr : FindEntry(Entries, Info.Id);
	if (IsFine) Info.NewPermissions = NewPermissions(Package, Entry);
	Info.On = Running != nullptr || (Entry != nullptr && Info.NewPermissions.empty());
	if (Running != nullptr) {
		Info.HasClosedWindows = std::ranges::any_of(Running->Windows, &TMod::CanShow);
		for (const TMod::THandler &Handler : Running->Handlers)
			if (Handler.Event == nullptr) Info.Keys += std::format("{}{} {}", Info.Keys.empty() ? "" : "\n", KeyText(Handler.Key), Local(Handler.Label));
		if (!IsFine)
			Info.State = Local(std::format("runs, but can't start again: {}", Found.Problem));
		else if (!Info.NewPermissions.empty())
			Info.State = "the old version runs; the new one waits for you to agree";
		else
			Info.State = "runs";
	} else if (!IsFine)
		Info.State = Local(Found.Problem);
	else if (Entry == nullptr)
		Info.State = "off";
	else if (!Info.On)
		Info.State = "off until you agree to what it may do now";
	else if (const auto Reason = Reasons.find(Info.Id); Reason != Reasons.end())
		Info.State = Local(Reason->second.Text);
	else if (!Settings.Allowed())
		Info.State = "mods are not allowed";
	else if (Session != TSession::Inside)
		Info.State = "waits for the game";
	else if (std::ranges::find(Starting, Info.Id) != Starting.end())
		Info.State = "starts";
	else
		Info.State = "starts at the next login"; // its files were missing at this one
	return Info;
}

// ---- Requests ----

void THost::Ask(TRequest::TKind Kind, const std::string &Id)
{
	if (Abandoned) return;
	try {
		Requests.push_back({Kind, Id});
	} catch (...) {
		return;
	}
	Run([this] { FulfilRequests(); });
}

void THost::FulfilRequests()
{
	if (Fulfilling || Requests.empty()) return;
	struct TScope {
		explicit TScope(bool &InFlag) : Flag(InFlag) { Flag = true; }
		~TScope() { Flag = false; }
		TScope(const TScope &) = delete;
		TScope &operator=(const TScope &) = delete;
		bool &Flag;
	};
	const TScope Scope(Fulfilling);
	while (!Requests.empty() && !Abandoned) {
		const TRequest Request = std::move(Requests.front());
		Requests.pop_front();
		Fulfil(Request);
	}
}

void THost::Fulfil(const TRequest &Request)
{
	if (Request.Kind == TRequest::TKind::Stop) {
		Session = TSession::Left;
		End(true);
		// The client may be about to close: no later pass tries again.
		for (TKept &Kept : Unsaved) Save(Kept, 1);
		std::erase_if(Unsaved, [](const TKept &Kept) { return !Kept.Values.IsChanged(); });
		return;
	}
	const std::string &Id = Request.Id;
	TMod *Running = Find(Id);
	if (Request.Kind == TRequest::TKind::ShowWindows) {
		if (Running != nullptr) Running->ShowWindows();
		return;
	}
	const bool IsOff = Request.Kind == TRequest::TKind::Off;
	Watched.erase(Id); // Start looks at the files anew
	if (IsOff) {
		// Before the settings: it must end also when they can't be written.
		if (Running != nullptr) Finish(*Running);
		std::erase(Starting, Id);
		Reasons.erase(Id);
	}
	try {
		if (IsOff) {
			ChangeSettings(Id, false);
			return;
		}
		if (Request.Kind == TRequest::TKind::On) {
			const std::optional<std::vector<std::string>> Agreed = ChangeSettings(Id, true);
			// One that runs starts afresh only when it may do something else now.
			if (Running != nullptr && (!Agreed || *Agreed == Running->Package.Permissions)) return;
		}
		const bool Starts = Session == TSession::Inside && FindEntry(Settings.Mods(), Id) != nullptr;
		if (Running != nullptr) Finish(*Running);
		Reasons.erase(Id);
		std::erase(Starting, Id);
		if (Starts) Starting.push_back(Id);
	} catch (...) {
		const std::string Text = CaughtText();
		Print("Mods", std::format("the choice for \"{}\" could not be saved or read: {}", Id, Text), true);
		if (IsOff) Reasons.insert_or_assign(Id, TReason{"off until the next login: the choice could not be saved", false});
	}
}

// Off, or on with the permissions the player has seen; the entries of other mods stay as they are, also of those whose folder
// is gone. For on: what it may do now, or nothing when there is no such mod to switch on.
std::optional<std::vector<std::string>> THost::ChangeSettings(const std::string &Id, bool On)
{
	std::vector<std::string> Entries = Settings.Mods();
	const auto IsIts = [&Id](const std::string &Entry) { return IdOf(Entry) == Id; };
	if (!On) {
		if (std::erase_if(Entries, IsIts) > 0) Settings.SetMods(Entries);
		return std::nullopt;
	}
	const std::vector<TPackage> Packages = FindPackages(Folders.Mods);
	const auto Package = std::ranges::find_if(Packages, [&Id](const TPackage &Found) { return Found.Id == Id && Found.Problem.empty(); });
	if (Package == Packages.end()) return std::nullopt;
	// mod.json may ask for more than when List read it. That is not agreed to, and Start tells the player.
	const std::vector<std::string> New = NewPermissions(*Package, FindEntry(Entries, Id));
	const auto Seen = Shown.find(Id);
	const auto Has = [](const std::vector<std::string> &Permissions, const std::string &Permission) { return std::ranges::find(Permissions, Permission) != Permissions.end(); };
	std::vector<std::string> Agreed;
	std::string Entry = Id;
	for (const std::string &Permission : Package->Permissions) {
		if (Has(New, Permission) && Seen != Shown.end() && !Has(Seen->second, Permission)) continue;
		Agreed.push_back(Permission);
		Entry += " " + Permission;
	}
	// One entry, in the place of the first; a file edited by hand may have several.
	const auto Place = std::ranges::find_if(Entries, IsIts) - Entries.begin();
	std::erase_if(Entries, IsIts);
	Entries.insert(Entries.begin() + Place, std::move(Entry));
	Settings.SetMods(Entries);
	return Agreed;
}

// ---- A pass ----

void THost::Pass()
{
	FulfilRequests(); // from a print of the last pass
	SaveUnsaved();
	const bool IsInGame = Game.InGame();
	if (!IsInGame || !Settings.Allowed()) {
		Session = TSession::Outside;
		End(!IsInGame);
		return;
	}
	if (Session != TSession::Inside) {
		const bool IsReady = Game.Ready();
		if (Session == TSession::Left && !IsReady) Session = TSession::Outside;
		if (Session == TSession::Left || !IsReady) return;
		Begin();
	}
	LookForChanges();
	if (!Starting.empty()) StartMods();
	if (Mods.empty()) {
		if (Starting.empty()) Lines.clear();
		return;
	}
	for (const std::unique_ptr<TMod> &Mod : Mods) Mod->PassStart = Mod->Machine.SpentMs();
	AllLeft = NoLimit;
	const double PagesMs = CountPages();
	const bool HaveAllStarted = Starting.empty(); // else the lines wait for the others
	if (!Presses.empty()) {
		DeliverPresses();
		if (!Game.InGame()) return; // the action ended the game: its values are none
	}
	TakeWindowEvents();
	if (!WindowEvents.empty()) {
		DeliverWindowEvents();
		if (!Game.InGame()) return;
	}
	if (!Lines.empty() && HaveAllStarted) DeliverLines();
	TSight Sight(Game);
	const double Now = Game.Milliseconds();
	if (Mods.size() > 1) AllLeft = (std::max)(AllPassMs - PagesMs, LeastPassMs);
	const std::size_t First = FirstMod % Mods.size();
	for (std::size_t Index = 0; Index < Mods.size(); ++Index) {
		TMod &Mod = *Mods[(First + Index) % Mods.size()];
		DeliverEvents(Mod);
		// Only once it knows all that happened before: a slow mod gets the later changes put together.
		if (Mod.Pending.empty() && MayCall(Mod)) {
			FindChanges(Mod, Sight);
			DeliverEvents(Mod);
		}
		RunTimers(Mod, Now);
	}
	// Where the time isn't enough for all, they take turns in being the first.
	if (AllLeft <= 0) FirstMod = First + 1;
	if (!Abandoned) SaveOne(Now);
}

void THost::Begin()
{
	// First what can fail: then the next pass begins again.
	std::deque<std::string> Ids;
	for (const std::string &Entry : Settings.Mods())
		if (const std::string_view Id = IdOf(Entry); !Id.empty() && std::ranges::find(Ids, Id) == Ids.end()) Ids.emplace_back(Id);
	Session = TSession::Inside;
	Starting = std::move(Ids);
	Reasons.clear();
	CharacterFile.clear();
	ToldOfLines = ToldOfGame = false;
	Watched.clear();
}

// All mods end. Tell: the game was left, and they hear of it.
void THost::End(bool Tell)
{
	AllLeft = NoLimit;
	Starting.clear();
	Presses.clear();
	WindowEvents.clear();
	Lines.clear();
	for (const std::unique_ptr<TMod> &Mod : Mods) {
		if (Mod->IsLeaving) continue; // this End was asked for by its handler
		Mod->IsLeaving = true;
		try {
			if (Tell && !Mod->IsOver && Mod->Watches(Events().Leave)) {
				Mod->PassStart = Mod->Machine.SpentMs();
				Mod->Pending.clear();
				Mod->Queue(Events().Leave, [](lua_State *) { return 0; });
				DeliverEvents(*Mod);
			}
		} catch (...) {
			// It ends without the rest of its onLeave. Were it left, it would run on in the next character's game.
		}
		if (Abandoned) return;
		Finish(*Mod);
	}
}

// Every mod that ends comes here, for whatever reason; it is deleted at the end of the pass. Abandon doesn't come here: after a
// fatal error nothing more is saved.
void THost::Finish(TMod &Mod)
{
	if (std::exchange(Mod.IsOver, true)) return;
	Windows.CloseAll(Mod.Package.Id);
	for (TKept *Kept : {&Mod.Own, &Mod.Shared}) {
		// Where another file waits already, the trouble is not a short one: the client doesn't stand still for each.
		Save(*Kept, Unsaved.empty() ? LastTries : 1);
		if (!Kept->Values.IsChanged()) continue;
		try {
			Unsaved.push_back(std::move(*Kept));
		} catch (...) {
			// No memory for it. The player was told that it isn't saved.
		}
	}
}

// Tries again what couldn't be saved when its mod ended, one file in a pass. A mod that starts takes its own over (TMod::Read).
void THost::SaveUnsaved()
{
	if (Unsaved.empty() || Abandoned) return;
	const double Now = Game.Milliseconds();
	const auto Due = std::ranges::find_if(Unsaved, [Now](const TKept &Kept) { return Now >= Kept.NextSave; });
	if (Due == Unsaved.end()) return;
	Due->NextSave = Now + SaveMs;
	Save(*Due, 1);
	if (!Due->Values.IsChanged()) Unsaved.erase(Due);
}

// Saves one of the files that are due. The others wait for the next passes, so that the client never stands still for many.
void THost::SaveOne(double Now)
{
	for (const std::unique_ptr<TMod> &Mod : Mods) {
		if (Mod->IsOver) continue;
		for (TKept *Kept : {&Mod->Own, &Mod->Shared}) {
			if (!Kept->Values.IsChanged() || Now < Kept->NextSave) continue;
			Kept->NextSave = Now + SaveMs;
			Save(*Kept, 1);
			return;
		}
	}
}

// Tells the player once when it fails; the values stay changed and are saved the next time.
void THost::Save(TKept &Kept, int Tries) noexcept
{
	if (!Kept.Values.IsChanged()) return;
	bool IsSaved = false;
	try {
		std::string Problem = Kept.Values.Save();
		while (!Problem.empty() && --Tries > 0) {
			std::this_thread::sleep_for(BetweenTries);
			Problem = Kept.Values.Save();
		}
		IsSaved = Problem.empty();
		if (!IsSaved && !Kept.ToldOfSaving) Print(Kept.ModName, std::format("its values are not saved: {}", Problem), true);
	} catch (...) {
		if (!Kept.ToldOfSaving) Print(Kept.ModName, "its values are not saved: not enough memory", true);
	}
	Kept.ToldOfSaving = !IsSaved;
}

// Developer mode: a mod whose files have changed since it started or was last looked at starts again, once a second at most.
void THost::LookForChanges()
{
	IsDeveloper = Settings.Developer();
	if (!IsDeveloper) {
		if (!Watched.empty()) Watched.clear();
		return;
	}
	const double Now = Game.Milliseconds();
	if (Now < NextLook) return;
	NextLook = Now + LookMs; // also when the look fails
	// Developer mode may have been switched on meanwhile.
	for (const std::unique_ptr<TMod> &Mod : Mods)
		if (!Mod->IsOver) Watch(Mod->Package.Id, Mod->Package.Folder, Mod->Package.Name);
	for (const auto &[Id, Reason] : Reasons)
		if (Reason.IsError) Watch(Id, Folders.Mods / Id, Id);
	struct TChange {
		std::string Id;
		TWatched Now;
		bool IsStyle; // only styles and pictures
	};
	std::vector<TChange> Changed;
	for (const auto &[Id, Mod] : Watched) {
		std::optional<std::vector<TStamp>> Files = StampsOf(Mod.Folder);
		if (!Files || *Files == Mod.Files) continue;
		const auto Rest = [](const std::vector<TStamp> &All) { return All | std::views::filter([](const TStamp &Stamp) { return !IsStyleFile(Stamp.File); }); };
		const bool IsStyle = std::ranges::equal(Rest(*Files), Rest(Mod.Files));
		Changed.push_back({Id, {Mod.Folder, Mod.Name, std::move(*Files)}, IsStyle});
	}
	// Folders with thousands of files take long.
	const double Ended = Game.Milliseconds();
	NextLook = (std::max)(NextLook, Ended + LookShare * (Ended - Now));
	for (auto &[Id, Mod, IsStyle] : Changed) {
		// One that didn't start may do so now: its style may have been the reason.
		if (IsStyle && Find(Id) != nullptr) {
			Print(Mod.Name, "has new styles or pictures", false);
			Windows.Restyle(Id);
		} else {
			Print(Mod.Name, "starts again: its files changed", false);
			Fulfil({TRequest::TKind::Reload, Id});
		}
		// Not as they are when it starts: a file that is being written now is another change.
		Watched.insert_or_assign(Id, std::move(Mod));
	}
}

void THost::Watch(const std::string &Id, const fs::path &Folder, const std::string &Name)
{
	if (Watched.contains(Id)) return;
	if (std::optional<std::vector<TStamp>> Files = StampsOf(Folder)) Watched.emplace(Id, TWatched{Folder, Name, std::move(*Files)});
}

// The files that make the mod what it is, sorted. Nothing when they can't be told, for example while the folder is away.
std::optional<std::vector<THost::TStamp>> THost::StampsOf(const fs::path &Folder)
{
	std::vector<TStamp> Stamps;
	std::size_t Entries = 0;
	std::error_code Error;
	for (fs::recursive_directory_iterator Entry(Folder, Error), End; !Error && Entry != End; Entry.increment(Error)) {
		if (++Entries > MaxWatchedEntries) return std::nullopt;
		const fs::file_status Status = Entry->symlink_status(Error);
		if (Error) break;
		// A link that a mod may use leads to a file in the same folder.
		if (IsLink(Entry->path(), Status)) {
			Entry.disable_recursion_pending();
			continue;
		}
		const bool Counts = Entry->path().extension() == ".luau" || Entry->path().extension() == ".rml" || IsStyleFile(Entry->path()) || Entry->path().filename() == "mod.json";
		if (!Counts || !fs::is_regular_file(Status)) continue;
		TStamp Stamp{Entry->path(), Entry->file_size(Error), {}};
		if (Error) break;
		Stamp.Changed = Entry->last_write_time(Error);
		if (Error) break;
		Stamps.push_back(std::move(Stamp));
	}
	if (Error) return std::nullopt;
	std::ranges::sort(Stamps, {}, &TStamp::File);
	return Stamps;
}

void THost::StartMods()
{
	std::vector<TPackage> Packages;
	std::vector<std::string> Entries;
	bool IsRead = false;
	const double Begun = Game.Milliseconds();
	// Each may take half a second: the others start in the next pass, so that the client gets a word in.
	while (!Starting.empty() && !Abandoned && Game.Milliseconds() - Begun < PassMs) {
		if (!std::exchange(IsRead, true)) {
			Packages = FindPackages(Folders.Mods);
			Entries = Settings.Mods();
		}
		const std::string Id = std::move(Starting.front());
		Starting.pop_front();
		Start(Id, Packages, Entries);
		if (Requests.empty()) continue;
		FulfilRequests();
		IsRead = false; // they may have changed the settings, or be there because a file changed
	}
}

void THost::Start(const std::string &Id, const std::vector<TPackage> &Packages, const std::vector<std::string> &Entries)
{
	if (Find(Id) != nullptr) return;
	// One without a problem before those with one, which may have another mod's id, or none: then the folder's name tells.
	auto Package = std::ranges::find_if(Packages, [&Id](const TPackage &Found) { return Found.Id == Id && Found.Problem.empty(); });
	if (Package == Packages.end()) Package = std::ranges::find_if(Packages, [&Id](const TPackage &Found) { return Found.Id == Id || FolderId(Found) == Id; });
	if (Package == Packages.end()) return;
	if (IsDeveloper) Watch(Id, Package->Folder, Package->Name);
	std::string Problem = Package->Problem;
	std::vector<std::string> Stack;
	if (Problem.empty() && !NewPermissions(*Package, FindEntry(Entries, Id)).empty()) {
		Print(Package->Name, "is off until you agree to what it may do now (options, Mods)", false);
		return;
	}
	if (Problem.empty() && CharacterFile.empty()) {
		// Now, since at the end the game may have forgotten them.
		try {
			CharacterFile = CharacterValuesFile(Game.World(), Game.Player().Name);
		} catch (...) {
			Problem = CaughtText();
		}
		if (Abandoned) return;
	}
	if (Problem.empty()) {
		TMod &Mod = *Mods.emplace_back(std::make_unique<TMod>(*this, *Package));
		{
			const TCalling Scope(Calling, Mod);
			try {
				TError Error = Mod.Load();
				Problem = std::move(Error.Text);
				Stack = std::move(Error.Stack);
			} catch (...) {
				Problem = CaughtText();
			}
		}
		if (Abandoned) return;
		Mod.Release();
		if (Problem.empty()) return;
		Finish(Mod);
	}
	Problem.insert(0, "did not start: ");
	PrintError(Package->Name, Problem, Stack);
	Reasons.insert_or_assign(Id, TReason{std::move(Problem), true});
}

void THost::SwitchOff(TMod &Mod, std::string_view Reason)
{
	Finish(Mod);
	std::string Text = std::format("switched off: {}", Reason);
	Print(Mod.ModName, Text, true);
	Reasons.insert_or_assign(Mod.Package.Id, TReason{std::move(Text), true});
}

// ---- Calls ----

bool THost::MayCall(const TMod &Mod) const
{
	return !Mod.IsOver && !Abandoned && AllLeft > 0 && Mod.Machine.SpentMs() - Mod.PassStart < PassMs;
}

// The caller finds its place again afterwards: the call may have changed the mod's handlers, or ended all mods. A press that
// several calls share says in IsUsed whether one of them used it.
void THost::Call(TMod &Mod, int Handler, const TPush &Push, bool IsPress, bool *IsUsed)
{
	Mod.Refresh();
	Mod.GameRefusal.clear();
	Mod.Press = !IsPress ? TMod::TPressState::None : IsUsed != nullptr && *IsUsed ? TMod::TPressState::Used
																				  : TMod::TPressState::Fresh;
	const double Before = Mod.Machine.SpentMs();
	Mod.Machine.TellStack(IsDeveloper);
	std::string Problem;
	std::vector<std::string> Stack;
	{
		const TCalling Scope(Calling, Mod);
		try {
			if (std::optional<TError> Error = Mod.Machine.Call(Handler, Push)) {
				Problem = std::move(Error->Text);
				Stack = std::move(Error->Stack);
			}
		} catch (...) {
			Problem = CaughtText();
		}
	}
	if (Abandoned) return;
	if (IsUsed != nullptr) *IsUsed = Mod.Press == TMod::TPressState::Used;
	Mod.Press = TMod::TPressState::None;
	Mod.Release();
	if (Problem.empty()) {
		Mod.ErrorsInARow = 0;
	} else if (!Mod.GameRefusal.empty() && Problem.ends_with(Mod.GameRefusal)) {
		Print(Mod.ModName, Problem, false);
	} else {
		++Mod.ErrorsInARow;
		PrintError(Mod.ModName, Problem, Stack);
	}
	const double Spent = Mod.Machine.SpentMs() - Before;
	const double Now = Game.Milliseconds();
	AllLeft -= Spent;
	Mod.Workload.Add(Now, Spent);
	if (Mod.ErrorsInARow >= MaxErrorsInARow)
		SwitchOff(Mod, "ten errors in a row");
	else
		Limit(Mod, Now);
	FulfilRequests();
}

void THost::Limit(TMod &Mod, double Now)
{
	if (Mod.Workload.Sum(Now) > WindowMs)
		SwitchOff(Mod, "it does too much, more than a quarter of the client's time");
	else
		LimitAll(Now);
}

// None may be over its own limit, and all together hold up the client.
void THost::LimitAll(double Now)
{
	double Sum = 0;
	double Most = 0;
	TMod *Largest = nullptr;
	for (const std::unique_ptr<TMod> &Mod : Mods) {
		if (Mod->IsOver) continue;
		const double Work = Mod->Workload.Sum(Now);
		Sum += Work;
		if (Work <= Most) continue;
		Most = Work;
		Largest = Mod.get();
	}
	if (Largest != nullptr && Sum > AllWindowMs) SwitchOff(*Largest, "all mods together take more than half of the client's time, and this one the most of it");
}

void THost::DeliverPresses()
{
	for (std::size_t Index = 0; Index < Presses.size();) {
		// The action before may have ended the game.
		if (!Game.InGame()) {
			Presses.clear();
			return;
		}
		const TPress Press = Presses[Index];
		if (!MayCall(*Press.Mod)) {
			++Index;
			continue;
		}
		Presses.erase(Presses.begin() + static_cast<std::ptrdiff_t>(Index));
		// The handler may be gone since.
		if (const TMod::THandler *Handler = Press.Mod->FindHandler(Press.Connection); Handler != nullptr) Call(*Press.Mod, Handler->Reference, [](lua_State *) { return 0; }, true);
	}
}

// The time that the mods' pages took since the last pass is the mods' own. Gives the sum.
double THost::CountPages()
{
	double Sum = 0;
	const double Now = Game.Milliseconds();
	for (const auto &[Id, Ms] : Windows.TakeSpentMs()) {
		TMod *Mod = Find(Id);
		if (Mod == nullptr || !(Ms > 0)) continue;
		Sum += Ms;
		Mod->Workload.Add(Now, Ms);
		Limit(*Mod, Now);
	}
	return Sum;
}

void THost::TakeWindowEvents()
{
	for (TWindowEvent &Event : Windows.TakeEvents()) {
		if (Event.Kind == TWindowEvent::TKind::Failed) {
			const auto Its = std::ranges::find_if(Mods, [&Event](const std::unique_ptr<TMod> &Mod) { return !Mod->IsOver && Mod->FindShown(Event.Window) != nullptr; });
			if (Its != Mods.end()) SwitchOff(**Its, Event.Problem);
		} else if (Event.Kind == TWindowEvent::TKind::Closed || WindowEvents.size() < MaxActions) {
			WindowEvents.push_back(std::move(Event));
		}
	}
}

// Each mod gets its own in their order. Those of a window that was closed since are dropped.
void THost::DeliverWindowEvents()
{
	std::vector<const TMod *> Waiting;
	for (std::size_t Index = 0; Index < WindowEvents.size();) {
		if (!Game.InGame()) {
			WindowEvents.clear();
			return;
		}
		TMod *Mod = nullptr;
		TMod::TWindow *Window = nullptr;
		for (const std::unique_ptr<TMod> &Other : Mods) {
			if (Other->IsOver) continue;
			Window = Other->FindShown(WindowEvents[Index].Window);
			if (Window == nullptr) continue;
			Mod = Other.get();
			break;
		}
		const bool IsAction = WindowEvents[Index].Kind == TWindowEvent::TKind::Action;
		if (Mod != nullptr && (std::ranges::contains(Waiting, Mod) || (IsAction && !MayCall(*Mod)))) {
			Waiting.push_back(Mod);
			++Index;
			continue;
		}
		const TWindowEvent Event = std::move(WindowEvents[Index]);
		WindowEvents.erase(WindowEvents.begin() + static_cast<std::ptrdiff_t>(Index));
		if (Mod == nullptr) continue;
		if (!IsAction) {
			Window->Shown.reset();
			Mod->Queue(Events().WindowClosed, [](lua_State *) { return 0; }, false, Window->Number);
			continue;
		}
		const bool IsPress = Event.Action.IsPress;
		if (IsPress && !Event.Action.IsSame) Mod->IsClickUsed = false;
		if (const auto Action = std::ranges::find(Window->Actions, Event.Action.Name, &std::pair<std::string, int>::first); Action != Window->Actions.end())
			Call(*Mod, Action->second, [&Event](lua_State *L) { return PushArguments(L, Event.Action); }, IsPress, IsPress ? &Mod->IsClickUsed : nullptr);
	}
}

void THost::DeliverLines()
{
	const std::vector<TLine> Received = std::exchange(Lines, {});
	for (const std::unique_ptr<TMod> &Mod : Mods) {
		if (Mod->IsOver) continue;
		for (const TLine &Line : Received) {
			if (!Mod->Watches(*Line.Event)) continue;
			if (Mod->PendingLines < MaxLines) {
				Mod->Queue(*Line.Event, Line.Push, true);
				++Mod->PendingLines;
			} else if (!Mod->ToldOfLines) {
				Mod->ToldOfLines = true;
				Print(Mod->ModName, "is too slow for the chat: some lines did not reach it", true);
			}
		}
	}
}

void THost::DeliverEvents(TMod &Mod)
{
	while (!Mod.Pending.empty() && MayCall(Mod)) {
		TMod::TPending &Event = Mod.Pending.front();
		if (const TMod::THandler *Handler = Mod.NextHandler(Event); Handler != nullptr) {
			Event.From = Handler->Number + 1;
			Call(Mod, Handler->Reference, Event.Push, false);
		} else {
			if (Event.IsLine) --Mod.PendingLines;
			Mod.Pending.pop_front();
		}
	}
}

// Queues the event for each difference between the lists, and makes Seen what Now is.
template <auto Number, typename TViews, typename TDifference>
void THost::QueueDifferences(TMod &Mod, const TApiEntry &Event, TViews &Seen, const TViews &Now, TDifference Difference)
{
	Match<Number>(Seen, Now, [&](const auto &Before, const auto &After) {
		if (TPush Push = Difference(Before, After)) Mod.Queue(Event, std::move(Push));
	});
	Seen = Now;
}

// Compares what the mod's handlers know with what is there now.
void THost::FindChanges(TMod &Mod, TSight &Sight)
{
	try {
		for (const TPlayerEvent &PlayerEvent : PlayerEvents()) {
			if (!Mod.Watches(PlayerEvent.Event)) continue;
			PlayerEvent.Compare(Sight.Player(), Mod.SeenPlayer, [&](TPush Push) { Mod.Queue(PlayerEvent.Event, std::move(Push)); });
		}
		const TEvents &All = Events();
		// Difference: from one creature or container before and now, one of which may be missing, to the event's arguments.
		const auto Creatures = [&](const TApiEntry &Event, auto Difference) {
			if (Mod.Watches(Event)) QueueDifferences<&TCreatureView::Id>(Mod, Event, Mod.SeenCreatures[&Event], Sight.Creatures(), Difference);
		};
		const auto Containers = [&](const TApiEntry &Event, auto Difference) {
			if (Mod.Watches(Event)) QueueDifferences<&TContainerView::Number>(Mod, Event, Mod.SeenContainers[&Event], Sight.Containers(), Difference);
		};
		Creatures(All.Disappear, [](const auto &Before, const auto &Now) { return Now == nullptr ? Arguments(Before->Id) : TPush(); });
		Creatures(All.Appear, [](const auto &Before, const auto &Now) { return Before == nullptr ? Arguments(Now) : TPush(); });
		Creatures(All.Move, [](const auto &Before, const auto &Now) { return Before != nullptr && Now != nullptr && Now->Position != Before->Position ? Arguments(Now, Before->Position) : TPush(); });
		Creatures(All.CreatureHealth, [](const auto &Before, const auto &Now) { return Before != nullptr && Now != nullptr && Now->HealthPercent != Before->HealthPercent ? Arguments(Now, Before->HealthPercent) : TPush(); });
		Containers(All.Close, [](const auto &Before, const auto &Now) { return Now == nullptr ? Arguments(Before->Number) : TPush(); });
		Containers(All.Open, [](const auto &Before, const auto &Now) { return Before == nullptr ? Arguments(Now) : TPush(); });
		Containers(All.Change, [](const auto &Before, const auto &Now) { return Before != nullptr && Now != nullptr && !IsSame(*Before, *Now) ? Arguments(Now) : TPush(); });
	} catch (...) {
		// The other mods and the timers go on.
		if (!std::exchange(ToldOfGame, true)) Print("Mods", std::format("the game could not be read: {}", CaughtText()), true);
	}
}

void THost::RunTimers(TMod &Mod, double Now)
{
	while (MayCall(Mod)) {
		const std::optional<int> Handler = Mod.TakeTimer(Now);
		if (!Handler) return;
		Call(Mod, *Handler, [](lua_State *) { return 0; }, false);
	}
}

// ---- Help ----

THost::TMod *THost::Find(std::string_view Id) const
{
	const auto Found = std::ranges::find_if(Mods, [Id](const std::unique_ptr<TMod> &Mod) { return !Mod->IsOver && Mod->Package.Id == Id; });
	return Found == Mods.end() ? nullptr : Found->get();
}

// Only inside a catch block. Never empty: that would mean no error.
std::string THost::CaughtText() noexcept
{
	try {
		std::string Text;
		try {
			if (std::optional<std::string> Own = Game.CaughtException())
				Text = std::move(*Own);
			else
				throw;
		} catch (const std::exception &Error) {
			Text = Error.what();
		} catch (...) {
			// Nobody knows it.
		}
		return Text.empty() ? "an error of an unknown kind" : Text;
	} catch (...) {
		return "an error"; // short enough to need no memory
	}
}

void THost::Print(std::string_view Name, std::string_view Text, bool IsError) noexcept
{
	try {
		Game.Print(std::format("[{}] {}", Name, Text), IsError);
	} catch (...) {
		// There is nobody to tell.
	}
}

// In developer mode with the calls that led to it, a line for each.
void THost::PrintError(std::string_view Name, std::string_view Text, const std::vector<std::string> &Stack) noexcept
{
	Print(Name, Text, true);
	try {
		for (const std::string &Frame : Stack) Print(Name, "    " + Frame, true);
	} catch (...) {
		// No memory for it.
	}
}

} // namespace patella::mods

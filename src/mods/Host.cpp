#include "mods/Host.h"

#include "mods/Api.h"
#include "mods/Files.h"
#include "mods/KeyName.h"
#include "mods/ModuleSet.h"
#include "mods/Storage.h"
#include "mods/UiApi.h"
#include "platform/KeyInput.h"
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
#include <functional>
#include <iterator>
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

constexpr std::size_t MaxHandlers = 200;      // of one mod, keys included
constexpr std::size_t MaxNodeHandlers = 2000; // of one module, on the screen's elements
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
constexpr std::size_t MaxEntries = 5;      // of one mod in one menu,
constexpr std::size_t MaxMenuEntries = 20; // and of all
constexpr std::size_t MaxButtons = 8;      // of one mod in the panel
constexpr std::size_t MaxMarks = 200;      // of one mod
constexpr std::string_view SettingsFile = "settings.json";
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
constexpr const char *MainFile = "main.luau";
// Of the modules.
constexpr double RetryMs = 5000;                    // after a start for which the client had no memory
constexpr double LoginMs = 500;                     // from the client's window to onEnter, before which the modules don't hear of the parts
constexpr double RepairMs = 60000;                  // a screen that fails again so soon after a new one was made ends
constexpr std::size_t MaxHeld = 1000;               // lines
constexpr std::size_t MaxScreenEvents = 1000;       // that wait
constexpr int MaxRounds = 4;                        // of telling the modules and laying out in one settling: what they make change after it waits
constexpr std::string_view StyleModule = "corelib"; // whose BaseStyleFile all pages begin with
constexpr int FirstUpdates = 3;                     // of a new screen, before it is shown: so many in a row may be too slow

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

// What the pages of one mod read; they may live a little longer than the mod.
class TPageFiles {
public:
	TPageFiles(std::shared_ptr<IPackageFiles> InFiles, std::string_view InWhose) : Files(std::move(InFiles)), Whose(InWhose) {}
	std::expected<std::string, std::string> Read(std::string_view Name)
	{
		std::expected<std::string, std::string> Key = Files->Key(Name);
		if (!Key) return std::unexpected(std::move(Key.error()));
		const auto IsSame = [](char One, char Other) { return One == Other || (One >= 'A' && One <= 'Z' && One - 'A' + 'a' == Other); };
		if (Name.size() < 4 || !std::ranges::equal(Name.substr(Name.size() - 4), std::string_view(".png"), IsSame)) return Files->Read(Name, MaxSourceMB);
		if (!Pictures.contains(*Key) && Pictures.size() >= MaxPictures) return std::unexpected(std::format("{} can have at most {} pictures", Whose, MaxPictures));
		std::expected<std::string, std::string> Bytes = Files->Read(Name, MaxPictureMB);
		if (Bytes) Pictures.insert(std::move(*Key));
		return Bytes;
	}

private:
	std::shared_ptr<IPackageFiles> Files;
	std::string_view Whose;
	std::set<std::string> Pictures; // the keys of those that were read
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
	else if constexpr (std::is_same_v<TValue, TJson>)
		PushValue(L, Value);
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

// The handler gets no values: it asks for them.
template <auto Member>
void CompareSilently(const TPlayerView &Now, TPlayerView &Seen, const TChanged &Changed)
{
	if (Now.*Member == Seen.*Member) return;
	Changed(Arguments());
	Seen.*Member = Now.*Member;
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
		{FindEvent("player", "onStates"), CompareSilently<&TPlayerView::States>},
		{FindEvent("player", "onFightModes"), CompareSilently<&TPlayerView::FightModes>},
		{FindEvent("player", "onDetails"), CompareSilently<&TPlayerView::Details>},
		{FindEvent("player", "onCooldowns"), CompareSilently<&TPlayerView::Cooldowns>},
	};
	return Events;
}

// The other events.
struct TEvents {
	const TApiEntry &Appear = FindEvent("creatures", "onAppear");
	const TApiEntry &Disappear = FindEvent("creatures", "onDisappear");
	const TApiEntry &CreatureHealth = FindEvent("creatures", "onHealth");
	const TApiEntry &Move = FindEvent("creatures", "onMove");
	const TApiEntry &ListChange = FindEvent("creatures", "onChange");
	const TApiEntry &Open = FindEvent("containers", "onOpen");
	const TApiEntry &Change = FindEvent("containers", "onChange");
	const TApiEntry &Close = FindEvent("containers", "onClose");
	const TApiEntry &VipChange = FindEvent("vips", "onChange");
	const TApiEntry &ChatChange = FindEvent("chats", "onChange");
	const TApiEntry &Hotkey = FindEvent("chats", "onHotkey");
	const TApiEntry &TradeChange = FindEvent("trades", "onChange");
	const TApiEntry &NpcTradeChange = FindEvent("trades", "onNpcChange");
	const TApiEntry &Talk = FindEvent("chat", "onTalk");
	const TApiEntry &Text = FindEvent("chat", "onText");
	const TApiEntry &Enter = FindEvent("game", "onEnter");
	const TApiEntry &Leave = FindEvent("game", "onLeave");
	const TApiEntry &PartClose = FindEvent("client", "onClose");
	const TApiEntry &OptionChange = FindEvent("options", "onChange");
	const TApiEntry &Blink = FindEvent("client", "onBlink");
	const TApiEntry &OpenChange = FindEvent("client", "onOpenChange");
	const TApiEntry &Buttons = FindEvent("ui", "onModButtons");
	const TApiEntry WindowClosed{"window", "onClose", TKind::Event, {}, TType::Connection, false, false, nullptr, "", nullptr}; // not in the table
};

const TEvents &Events()
{
	static const TEvents All;
	return All;
}

// Values that change also without a game, and that the modules compare there.
bool NeedsNoGame(const TApiEntry &Event)
{
	const TEvents &All = Events();
	return &Event == &All.OptionChange || &Event == &All.Blink || &Event == &All.OpenChange || &Event == &All.ChatChange || &Event == &All.Hotkey || &Event == &All.Buttons;
}

// Without what a hotkey did, which has its own event.
bool AreSame(const TChatsView &One, const TChatsView &Other)
{
	return One.All == Other.All && One.Current == Other.Current && One.Volume == Other.Volume && One.IsThrottled == Other.IsThrottled;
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
	return One.Name == Other.Name && One.Capacity == Other.Capacity && One.Icon == Other.Icon && One.HasUp == Other.HasUp && One.Opening == Other.Opening && One.Page == Other.Page && One.Pages == Other.Pages && One.Items == Other.Items;
}

// What the Battle window shows of a creature: not where it stands.
bool IsSame(const TCreatureView &One, const TCreatureView &Other)
{
	return One.Id == Other.Id && One.HealthPercent == Other.HealthPercent && One.Outfit == Other.Outfit && One.Skull == Other.Skull && One.SkullBlinks == Other.SkullBlinks
		&& One.Shield == Other.Shield && One.ShieldBlinks == Other.ShieldBlinks && One.Emblem == Other.Emblem && One.Name == Other.Name;
}

bool IsSame(const TList<TCreatureView> &One, const TList<TCreatureView> &Other)
{
	return std::ranges::equal(*One, *Other, [](const TCreatureView &Its, const TCreatureView &Others) { return IsSame(Its, Others); });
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

// Whether the action answers another click or key than those before it. What answers none leaves the last press as it was: more
// answers to that one may follow.
bool IsNewPress(const ui::TPageAction &Action) { return Action.IsPress && !Action.IsSame; }

bool IsOfSize(const ui::TNodeEvent &Event) { return Event.Kind == "resize" || Event.Kind == "move"; }

// "one\ntwo": the first is the error, and Others gets the rest.
std::string FirstLine(const std::string &Problem, const std::function<void(std::string_view)> &Others)
{
	const std::size_t End = Problem.find('\n');
	for (std::size_t Begin = End; Begin != std::string::npos;) {
		const std::size_t Next = Problem.find('\n', ++Begin);
		Others(std::string_view(Problem).substr(Begin, Next - Begin));
		Begin = Next;
	}
	return Problem.substr(0, End);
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

// A mod, or one of the modules: those of a set have its machine together, each with all else of its own.
class THost::TMod final : public TModContext {
public:
	static constexpr int NextKey = -1; // the key of a handler that waits for any of them
	struct THandler {
		int Number;
		const TApiEntry *Event; // nullptr for a key
		int Key;
		std::string Label;
		int Reference;
		int Window = 0;           // whose closing it waits for
		std::string Default = {}; // the key that the mod asked for; the player may have chosen another one
	};
	// An entry in one of the client's menus, or a button.
	struct THook {
		int Number; // of the connection
		int Hook;   // the host's
		std::string Menu, Text, Tooltip;
		int Reference;
	};
	struct TPick {
		int Hook;
		int Reference;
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
		bool NeedsRoom = false, IsNpcTradeOver = false; // of the parts
	};
	struct TWindow {
		int Number; // for the mod
		TWindowRequest Request;
		std::vector<std::pair<std::string, int>> Actions; // references
		std::optional<int> Shown;                         // the client's number, while it is open
		bool IsWanted = false;                            // open, once the set has taken over
		std::string Replaces = {};                        // the client's window whose place it takes; open where that is
	};
	struct TMenu {
		int Shown;                 // the client's number
		std::vector<int> Handlers; // references, one for each entry; a line's is none
	};
	// A handler of an element on the screen.
	struct TNodeHandler {
		int Number;
		ui::TNode Node;
		std::string Kind;
		int Reference;
	};
	// A file on the screen whose elements name actions.
	struct TLoaded {
		ui::TNode Node;
		std::vector<std::pair<std::string, int>> Actions; // references
	};
	TMod(THost &InHost, TPackage InPackage) : TModContext(InHost.Game, InPackage.Name), Host(InHost), Package(std::move(InPackage)), Own{ModName, {InHost.Folders.Data, Package.Id, InHost.CharacterFile}}, Shared{ModName, {InHost.Folders.Data, Package.Id, std::string(SharedValuesFile)}}, Reader(FolderFiles(Package)), Files(std::make_shared<TPageFiles>(Reader, "a mod")), Counts(ApiTable().size()), Alone(std::make_unique<TMachine>(TLimits{}, InHost.DeepStack)), Machine(*Alone)
	{
		RegisterApi(Machine, *this);
		lua_State *L = Machine.State();
		lua_pushlightuserdata(L, this);
		lua_pushcclosure(L, Require, "require", 1);
		lua_setglobal(L, "require");
		Machine.Seal();
	}
	// A module of the set.
	TMod(THost &InHost, const TModule &Module, std::shared_ptr<TModuleSet> InSet) : TModContext(InHost.Game, Module.Package.Name), Host(InHost), Package(Module.Package), Own(Values({})), Shared(Values(std::string(SharedValuesFile))), Reader(Module.Files), Files(std::make_shared<TPageFiles>(Reader, "a module")), Counts(ApiTable().size()), Set(std::move(InSet)), Machine(Set->Machine)
	{
	}
	// Makes the machine ready for its modules.
	static void Prepare(TModuleSet &Its)
	{
		RegisterApi(Its.Machine, &Its.Running);
		lua_State *L = Its.Machine.State();
		lua_pushlightuserdata(L, &Its);
		lua_pushcclosure(L, RequireInSet, "require", 1);
		lua_setglobal(L, "require");
		Its.Machine.Seal();
	}

	TMod &Running() override { return Set != nullptr && Set->Running != nullptr ? static_cast<TMod &>(*Set->Running) : *this; }
	bool IsModule() const override { return Set != nullptr; }
	bool IsInside() const override { return Set == nullptr || Set->IsInside; }
	std::string_view Layout() const override { return Host.UsedSkin.Layout; }
	// A module's keys work as long as the game's window is there, as the client's did: also before the server has told the
	// player's values, and after an error of the server.
	[[nodiscard]] bool HasKeys() const { return !IsOver && !IsStopped && (IsInside() || Game.HasWindow()); }
	[[nodiscard]] bool IsStarting() const { return Set != nullptr && Set->IsStarting; }
	std::string PlainId() const override { return Package.Id.substr(1); }
	void Show(std::string_view Line, bool InChat) override { Host.Tell(Line, false, InChat); }

	bool MayAct() override { return IsModule() || std::ranges::find(Package.Permissions, std::string_view("act")) != Package.Permissions.end(); } // agreed to, or it wouldn't run
	std::string TakePress() override
	{
		if (Press == TPressState::None) return std::string(NoPress);
		if (Press != TPressState::Fresh) return std::string(OneAction);
		Press = TPressState::Used;
		return {};
	}
	std::string TakePressToClose() override
	{
		if (Press == TPressState::None) return std::string(NoPress);
		if (Press == TPressState::Used) return std::string(OneAction);
		Press = TPressState::Closing;
		return {};
	}
	bool HasPress() override { return Running().Press != TPressState::None; }

	std::expected<int, std::string> Connect(const TApiEntry &Event, int Handler) override
	{
		if (std::string Problem = HandlerProblem(); !Problem.empty()) return std::unexpected(std::move(Problem));
		if (!Watches(Event) && (IsInside() || NeedsNoGame(Event))) StartWatching(Event);
		Handlers.push_back({LastNumber + 1, &Event, 0, {}, Handler});
		++Counts[PlaceOf(Event)];
		return ++LastNumber;
	}

	// The API has checked the label. The player's own key, where it is free, comes before the mod's.
	std::expected<int, std::string> BindKey(int Code, std::string_view Label, int Handler) override
	{
		const std::optional<int> Theirs = IsModule() ? std::nullopt : ChosenKey(KeyText(Code), Label);
		if (!Theirs || *Theirs == Code) return Bind(Code, Label, Handler);
		std::expected<int, std::string> Bound = Bind(*Theirs, Label, Handler);
		if (Bound) Handlers.back().Default = KeyText(Code);
		else if (FindKey(*Theirs) == nullptr) Host.Print(ModName, std::format("\"{}\" has its own key again: {}", Label, Bound.error()), true);
		return Bound ? std::move(Bound) : Bind(Code, Label, Handler);
	}
	static std::string KeyEntry(std::string_view Default, std::string_view Label) { return std::format("key {} {}", Default, Label); }
	[[nodiscard]] std::optional<int> ChosenKey(std::string_view Default, std::string_view Label) const
	{
		const std::optional<TJson> Its = Chosen.Values.Find(KeyEntry(Default, Label));
		const auto *const Text = Its ? std::get_if<std::string>(&Its->Value) : nullptr;
		std::string Problem;
		return Text == nullptr ? std::nullopt : KeyCode(*Text, Problem);
	}
	std::string KeyProblem(int Code) const override
	{
		for (const auto *List : {&Host.Mods, &Host.Newcomers}) {
			for (const auto &Mod : *List) {
				if (Mod->IsOver || Mod->FindKey(Code) == nullptr) continue;
				if (IsModule() && (!Mod->IsModule() || Mod->Set != Set)) continue; // a mod loses it, the old set goes when this one takes over
				if (Mod.get() == this) return std::format("{} is bound already", KeyText(Code));
				return std::format("{} belongs to \"{}\"", KeyText(Code), Mod->ModName);
			}
		}
		if (Game.KeyTaken(Code, IsModule())) return std::format("{} is the client's", KeyText(Code));
		return {};
	}
	std::expected<int, std::string> Bind(int Code, std::string_view Label, int Handler)
	{
		std::string Problem = HandlerProblem();
		if (Problem.empty()) Problem = KeyProblem(Code);
		if (!Problem.empty()) return std::unexpected(std::move(Problem));
		Handlers.push_back({LastNumber + 1, nullptr, Code, std::string(Label), Handler, 0, KeyText(Code)});
		if (IsModule() && !IsStarting()) TakeKeysFromMods();
		return ++LastNumber;
	}
	// A key that this module has bound is no mod's any more.
	void TakeKeysFromMods() noexcept
	{
		for (const THandler &Its : Handlers) {
			for (const auto &Mod : Host.Mods) {
				if (Its.Event != nullptr || Mod->IsModule() || Mod->IsOver) continue;
				const THandler *const Lost = Mod->FindKey(Its.Key);
				if (Lost == nullptr) continue;
				try {
					Mod->Disconnect(Lost->Number);
					Host.Print(Mod->ModName, std::format("has lost {}: it belongs to \"{}\" now", KeyText(Its.Key), ModName), true);
				} catch (...) {
					// No memory. The modules' keys come first anyway.
				}
			}
		}
	}

	std::expected<int, std::string> TakeNextKey(int Handler) override
	{
		if (std::string Problem = HandlerProblem(); !Problem.empty()) return std::unexpected(std::move(Problem));
		Handlers.push_back({LastNumber + 1, nullptr, NextKey, {}, Handler});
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
		} else if (const auto Node = std::ranges::find(NodeHandlers, Connection, &TNodeHandler::Number); Node != NodeHandlers.end()) {
			Unused.push_back(Node->Reference);
			NodeHandlers.erase(Node);
		} else if (const auto Hook = std::ranges::find(Hooks, Connection, &THook::Number); Hook != Hooks.end()) {
			Unused.push_back(Hook->Reference);
			if (Hook->Menu.empty()) ++Host.ButtonsVersion;
			Hooks.erase(Hook);
		}
	}

	// ---- The hooks ----

	std::expected<int, std::string> AddHook(std::string_view Menu, std::string_view Text, std::string_view Tooltip, int Handler) override
	{
		const std::size_t Most = Menu.empty() ? MaxButtons : MaxEntries;
		if (std::cmp_greater_equal(std::ranges::count(Hooks, Menu, &THook::Menu), Most)) return std::unexpected(Menu.empty() ? std::format("at most {} buttons", Most) : std::format("at most {} entries in one menu", Most));
		if (std::string Problem = NumberProblem(); !Problem.empty()) return std::unexpected(std::move(Problem));
		Hooks.push_back({LastNumber + 1, Host.LastHook + 1, std::string(Menu), std::string(Text), std::string(Tooltip), Handler});
		++Host.LastHook;
		if (Menu.empty()) ++Host.ButtonsVersion;
		return ++LastNumber;
	}
	std::string PickTarget(int Handler) override
	{
		if (IsStarting()) return "not while the modules start";
		if (std::string Problem = NumberProblem(); !Problem.empty()) return Problem;
		if (std::string Problem = Game.PickTarget(); !Problem.empty()) return Problem;
		if (Pick) Unused.push_back(Pick->Reference);
		Pick = {++Host.LastHook, Handler};
		Host.Picking = Host.LastHook;
		return {};
	}
	std::vector<TModButtonView> ModButtons() override
	{
		std::vector<TModButtonView> All;
		for (const auto &Mod : Host.Mods)
			for (const THook &Its : Mod->Hooks)
				if (Its.Menu.empty() && !Mod->IsOver && !Mod->IsStopped) All.push_back({Its.Hook, Its.Text, Its.Tooltip, Mod->ModName});
		return All;
	}
	void PressModButton(int Number) override
	{
		const TMod *const Owner = Host.OwnerOf(Number);
		if (Owner != nullptr && std::ranges::any_of(Owner->Hooks, [Number](const THook &Its) { return Its.Hook == Number && Its.Menu.empty(); })) Host.Answer(Number, std::nullopt);
	}
	[[nodiscard]] bool HasHook(int Number) const { return (Pick && Pick->Hook == Number) || std::ranges::contains(Hooks, Number, &THook::Hook); }
	// The handler; that of a pick is for once.
	std::optional<int> TakeHook(int Number)
	{
		if (Pick && Pick->Hook == Number) {
			const int Reference = Pick->Reference;
			Unused.push_back(Reference);
			Pick.reset();
			return Reference;
		}
		const auto Found = std::ranges::find(Hooks, Number, &THook::Hook);
		return Found == Hooks.end() ? std::nullopt : std::optional(Found->Reference);
	}

	std::string SetMark(TMark Mark, bool IsThere) override
	{
		const auto IsIt = [&Mark](const TMark &Other) { return Other.Kind == Mark.Kind && Other.Creature == Mark.Creature && Other.X == Mark.X && Other.Y == Mark.Y && Other.Z == Mark.Z; };
		const auto Found = std::ranges::find_if(Marked, IsIt);
		if (!IsThere) {
			if (Found == Marked.end()) return {};
			Marked.erase(Found);
		} else if (Found != Marked.end()) {
			if (Found->Look == Mark.Look) return {};
			Found->Look = std::move(Mark.Look);
		} else {
			// Those of creatures that have left make room.
			if (Marked.size() >= MaxMarks)
				std::erase_if(Marked, [this](const TMark &Its) { return Its.Kind == TMark::TKind::Creature && Its.Creature != Player().Id && !std::ranges::contains(Creatures(), Its.Creature, &TCreatureView::Id); });
			if (Marked.size() >= MaxMarks) return std::format("at most {} marks", MaxMarks);
			Marked.push_back(std::move(Mark));
		}
		Host.HaveMarksChanged = true;
		return {};
	}

	std::string AddSetting(TSetting Setting) override
	{
		if (IsModule()) return "only a mod can have settings";
		if (std::ranges::contains(Settings, Setting.Name, &TSetting::Name)) return std::format("there is a setting \"{}\" already", Setting.Name);
		if (Settings.size() >= MaxSettings) return std::format("at most {} settings", MaxSettings);
		Settings.push_back(std::move(Setting));
		return {};
	}
	static std::string SettingEntry(std::string_view Name) { return std::format("setting {}", Name); }
	[[nodiscard]] TJson ValueOf(const TSetting &Setting) const
	{
		std::optional<TJson> Its = Chosen.Values.Find(SettingEntry(Setting.Name));
		return Its && Fits(Setting, *Its) ? std::move(*Its) : Setting.Default;
	}
	std::optional<TJson> SettingValue(std::string_view Name) override
	{
		const auto Found = std::ranges::find(Settings, Name, &TSetting::Name);
		return Found == Settings.end() ? std::nullopt : std::optional(ValueOf(*Found));
	}

	// For the player's page.
	[[nodiscard]] bool HasSettings() const { return !IsModule() && (!Settings.empty() || std::ranges::contains(Handlers, nullptr, &THandler::Event)); }
	[[nodiscard]] TJson DescribeSettings() const
	{
		std::vector<TJson> All, Keys;
		for (const TSetting &Its : Settings) All.push_back(mods::Describe(Its, ValueOf(Its)));
		for (const THandler &Its : Handlers) {
			if (Its.Event != nullptr) continue;
			Keys.push_back({std::map<std::string, TJson>{{"id", {KeyEntry(Its.Default, Its.Label)}}, {"label", {Its.Label}}, {"keys", {KeyText(Its.Key)}}, {"default", {Its.Default}}}});
		}
		return {std::map<std::string, TJson>{{"mod", {ModName}}, {"settings", {std::move(All)}}, {"keys", {std::move(Keys)}}}};
	}
	// All of it, or nothing: then the answer says what is wrong.
	std::string ChangeSettings(const TJson &Values)
	{
		if (!Chosen.Values.Problem().empty()) return Chosen.Values.Problem();
		static const std::map<std::string, TJson> None;
		const auto TableOf = [&Values](const char *Name) -> const std::map<std::string, TJson> & {
			const auto *const All = std::get_if<std::map<std::string, TJson>>(&Values.Value);
			if (All == nullptr || !All->contains(Name)) return None;
			const auto *const Its = std::get_if<std::map<std::string, TJson>>(&All->at(Name).Value);
			return Its == nullptr ? None : *Its;
		};
		std::vector<std::pair<const TSetting *, TJson>> Changed;
		for (const auto &[Name, Value] : TableOf("settings")) {
			const auto Setting = std::ranges::find(Settings, Name, &TSetting::Name);
			if (Setting == Settings.end()) continue; // the mod is another one now
			if (!Fits(*Setting, Value)) return std::format("\"{}\" can't have this value.", Setting->Label);
			if (WriteJson(Value) != WriteJson(ValueOf(*Setting))) Changed.emplace_back(&*Setting, Value);
		}
		std::vector<int> Codes; // of each handler that is a key, as it will be
		for (const THandler &Its : Handlers) Codes.push_back(Its.Event == nullptr ? Its.Key : 0);
		for (const auto &[Entry, Value] : TableOf("keys")) {
			const auto Its = std::ranges::find_if(Handlers, [&Entry](const THandler &One) { return One.Event == nullptr && One.Window == 0 && KeyEntry(One.Default, One.Label) == Entry; });
			const auto *const Text = std::get_if<std::string>(&Value.Value);
			if (Its == Handlers.end() || Text == nullptr) continue;
			std::string Problem;
			const std::optional<int> Code = KeyCode(*Text, Problem);
			if (!Code) return std::format("\"{}\": {}.", Its->Label, Problem);
			if (*Code == Its->Key) continue;
			if (Game.KeyTaken(*Code, false)) return std::format("{} is the client's.", KeyText(*Code));
			for (const auto &Mod : Host.Mods)
				if (Mod.get() != this && !Mod->IsOver && Mod->FindKey(*Code) != nullptr) return std::format("{} belongs to \"{}\".", KeyText(*Code), Mod->ModName);
			Codes[static_cast<std::size_t>(Its - Handlers.begin())] = *Code;
		}
		for (std::size_t Index = 0; Index < Codes.size(); ++Index)
			if (Codes[Index] != 0 && std::ranges::count(Codes, Codes[Index]) > 1) return std::format("{} is there twice.", KeyText(Codes[Index]));
		for (const auto &[Setting, Value] : Changed) {
			if (!Chosen.Values.Keep(SettingEntry(Setting->Name), Value)) return "There is too much to keep.";
			Queue(FindEvent("settings", "onChange"), Arguments(std::make_shared<const std::string>(Setting->Name), std::make_shared<const TJson>(Value)));
		}
		for (std::size_t Index = 0; Index < Codes.size(); ++Index) {
			THandler &Its = Handlers[Index];
			if (Codes[Index] == 0 || Codes[Index] == Its.Key) continue;
			if (!Chosen.Values.Keep(KeyEntry(Its.Default, Its.Label), {KeyText(Codes[Index])})) return "There is too much to keep.";
			Its.Key = Codes[Index];
		}
		return {};
	}

	std::expected<int, TWindowRefusal> MakeWindow(TWindowWish Wish) override
	{
		using enum TWindowRequest::TKind;
		const bool IsDialog = Wish.Kind == Dialog;
		const auto Refuse = [](std::string Text) { return std::unexpected(TWindowRefusal{std::move(Text), false}); };
		if (IsDialog && !HasPress()) return Refuse(std::string(NoPress));
		if (std::string Problem = NumberProblem(); !Problem.empty()) return Refuse(std::move(Problem));
		if (!Wish.Replaces.empty()) {
			if (IsModule()) return Refuse("a module claims the window, with client.claim");
			for (const auto &Mod : Host.Mods)
				if (Mod->FindReplacing(Wish.Replaces) != nullptr) return Refuse(Mod.get() == this ? std::format("you have replaced \"{}\" already", Wish.Replaces) : std::format("\"{}\" is replaced by \"{}\" already", Wish.Replaces, Mod->ModName));
		}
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
		const TMod *Asker = Set == nullptr ? this : Asking(Wish.Caller);
		if (Asker == nullptr) return Refuse(std::string(NoAsker));
		Source.Read = [Its = Asker->Files](std::string_view Name) { return Its->Read(Name); };
		Source.Data = std::move(Wish.Data);
		for (const auto &[Name, Reference] : Wish.Actions) Source.Actions.push_back(Name);
		Source.IsOverlay = Wish.Kind == Overlay;
		Made.Replaces = std::move(Wish.Replaces);
		if (IsStarting())
			Made.IsWanted = true;
		else if (!Made.Replaces.empty())
			; // TellReplaced shows it
		else if (TWindowRefusal Refusal = Show(Made, HasPress()); !Refusal.Text.empty()) return std::unexpected(std::move(Refusal));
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
		if (!Window->Replaces.empty()) {
			if (!HasPress()) return {std::string(NoPress), false};
			if (Host.Set == nullptr || Host.Set->Parts.IsOpen(Window->Replaces)) return {};
			return {Host.Set->Parts.Toggle(Window->Replaces), false};
		}
		if (IsStarting() && CanShow(*Window)) {
			Window->IsWanted = true;
			return {};
		}
		if (Window->Request.Kind == TWindowRequest::TKind::Dialog && !HasPress()) return {std::string(NoPress), false};
		return Show(*Window, HasPress());
	}
	void CloseWindow(int Number) override
	{
		const auto Window = std::ranges::find(Windows, Number, &TWindow::Number);
		if (Window == Windows.end()) return;
		Window->IsWanted = false;
		if (!Window->Replaces.empty() && Host.Set != nullptr) Host.Set->Parts.CloseReplaced(Window->Replaces);
		if (!Window->Shown) return;
		Host.Windows.Close(*std::exchange(Window->Shown, std::nullopt));
	}
	bool IsWindowOpen(int Number) override
	{
		const auto Window = std::ranges::find(Windows, Number, &TWindow::Number);
		if (Window != Windows.end() && !Window->Replaces.empty()) return Host.Set != nullptr && Host.Set->Parts.IsOpen(Window->Replaces);
		return Window != Windows.end() && (Window->IsWanted || Window->Shown.has_value());
	}
	std::expected<int, std::string> ConnectClose(int Number, int Handler) override
	{
		if (std::ranges::find(Windows, Number, &TWindow::Number) == Windows.end()) return std::unexpected(std::string(Replaced));
		if (std::string Problem = HandlerProblem(); !Problem.empty()) return std::unexpected(std::move(Problem));
		Handlers.push_back({LastNumber + 1, &Events().WindowClosed, 0, {}, Handler, Number});
		return ++LastNumber;
	}
	TWindowRefusal OpenMenu(const std::vector<std::pair<std::string, int>> &Entries) override
	{
		if (Entries.empty()) return {};
		if (std::string Problem = NumberProblem(); !Problem.empty()) return {std::move(Problem), false};
		TMenu Made{};
		std::vector<std::string> Texts;
		for (const auto &[Text, Reference] : Entries) {
			Texts.push_back(Text);
			Made.Handlers.push_back(Reference);
		}
		Menus.reserve(Menus.size() + 1); // what can fail comes before the menu
		const std::optional<int> Opened = Host.Windows.OpenMenu(std::move(Texts));
		if (!Opened) return {"another menu or dialog is open", true};
		Made.Shown = *Opened;
		Menus.push_back(std::move(Made));
		return {};
	}
	[[nodiscard]] bool HasMenu(int Shown) const { return std::ranges::contains(Menus, Shown, &TMenu::Shown); }
	// The menu is over: lets go of its handlers. Gives the chosen one, which the next Release takes away.
	std::optional<int> EndMenu(int Shown, int Choice)
	{
		const auto Menu = std::ranges::find(Menus, Shown, &TMenu::Shown);
		if (Menu == Menus.end()) return std::nullopt;
		const std::vector<int> &Its = Menu->Handlers;
		const int Handler = std::cmp_less(Choice, Its.size()) && Choice >= 0 ? Its[static_cast<std::size_t>(Choice)] : LUA_REFNIL;
		Unused.insert(Unused.end(), Its.begin(), Its.end());
		Menus.erase(Menu);
		return Handler == LUA_REFNIL ? std::nullopt : std::optional(Handler);
	}
	// Its game or the module ends. What was chosen already does nothing.
	void CloseMenus() noexcept
	{
		for (const TMenu &Menu : std::exchange(Menus, {})) {
			Host.Windows.Close(Menu.Shown);
			try {
				Unused.insert(Unused.end(), Menu.Handlers.begin(), Menu.Handlers.end());
			} catch (...) {
				// No memory: they stay in the machine until it ends.
			}
		}
	}
	static bool CanShow(const TWindow &Window) { return !Window.Shown && Window.Replaces.empty() && Window.Request.Kind != TWindowRequest::TKind::Dialog; }
	TWindowRefusal ShowReplacing(TWindow &Window) { return Show(Window, true); } // as the client's own, it gets its room
	// For the player, who gets no dialog this way.
	void ShowWindows()
	{
		for (TWindow &Window : Windows) {
			if (!CanShow(Window)) continue;
			const TWindowRefusal Refusal = Show(Window, true);
			if (IsOver) return; // and so is the list
			if (!Refusal.Text.empty()) Host.Print(ModName, Refusal.Text, true);
		}
	}
	// Those that it opened while it started.
	void OpenWanted()
	{
		for (TWindow &Window : Windows) {
			if (!std::exchange(Window.IsWanted, false)) continue;
			if (const TWindowRefusal Refusal = Show(Window, false); !Refusal.Text.empty()) Host.Print(ModName, Refusal.Text, true);
		}
	}
	// The one that takes the place of the client's window, or nullptr. A mod that has ended has none.
	[[nodiscard]] TWindow *FindReplacing(std::string_view Name)
	{
		const auto Window = IsOver || IsStopped ? Windows.end() : std::ranges::find(Windows, Name, &TWindow::Replaces);
		return Window == Windows.end() ? nullptr : &*Window;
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
		if (IsStarting()) return Copy(Kept);
		const auto Newer = std::ranges::find_if(Host.Unsaved, [Path = Kept.Values.Path()](const TKept &Other) { return Other.Values.Path() == Path; });
		if (Newer != Host.Unsaved.end()) {
			Kept = std::move(*Newer);
			Host.Unsaved.erase(Newer);
			return;
		}
		if (const std::string Damage = Kept.Values.Read(); !Damage.empty()) Host.Print(ModName, Damage, true);
	}

	// While the old set still runs: its values as they are, those that wait to be saved, or the file's. The others notice nothing.
	void Copy(TKept &Kept)
	{
		const std::filesystem::path Path = Kept.Values.Path();
		const auto IsIt = [&Path](const TKept &Other) { return Other.Values.Path() == Path && Other.Values.Problem().empty(); };
		const TKept *From = nullptr;
		for (const auto &Mod : Host.Mods)
			for (const TKept *Its : {&Mod->Own, &Mod->Shared})
				if (!Mod->IsOver && IsIt(*Its)) From = Its;
		if (From == nullptr)
			if (const auto Waiting = std::ranges::find_if(Host.Unsaved, IsIt); Waiting != Host.Unsaved.end()) From = &*Waiting;
		if (From == nullptr) return Kept.Values.Look();
		TKept Its = *From;
		Its.ModName = ModName;
		Kept = std::move(Its);
	}
	// The set takes over: from here on the values are this one's alone.
	void TakeValues()
	{
		for (TKept *Kept : {&Own, &Shared}) {
			const std::filesystem::path Path = Kept->Values.Path();
			for (const auto &Mod : Host.Mods)
				for (TKept *Its : {&Mod->Own, &Mod->Shared})
					if (Its->Values.Path() == Path) Its->Values.Leave();
			std::erase_if(Host.Unsaved, [&Path](const TKept &Other) { return Other.Values.Path() == Path; });
			if (const std::string Damage = Kept->Values.PutAside(); !Damage.empty()) Host.Print(ModName, Damage, true);
		}
	}

	// A module's character is in the game: its values, and the state that its handlers begin with.
	void BeginGame()
	{
		Refresh();
		Own = Values(Host.CharacterFile);
		Read(Own);
		for (std::size_t Index = 0; Index < Counts.size(); ++Index)
			if (const TApiEntry &Event = ApiTable()[Index]; Counts[Index] > 0 && !NeedsNoGame(Event)) StartWatching(Event);
	}
	void EndGame()
	{
		Host.Keep(Own);
		Own = Values({});
		Host.Save(Shared, LastTries); // the client may be about to end
		DropGameEvents();
		SeenPlayer = {};
		SeenCreatures.clear();
		SeenOrder.clear();
		SeenContainers.clear();
		if (!Marked.empty()) Host.HaveMarksChanged = true;
		Marked.clear();
		if (Pick) Unused.push_back(Pick->Reference);
		Pick.reset();
	}

	// ---- The screen ----

	ui::IScreen *Screen() override { return Set == nullptr ? nullptr : Set->Screen.get(); }
	TSetParts *Parts() override { return Set == nullptr ? nullptr : &Set->Parts; }
	std::string ClaimDialog(std::string_view Kind, int Handler) override { return Set->Dialogs.Claim(*this, Kind, Handler); }
	bool IsAsked() override { return Set != nullptr && Set->Dialogs.Told.Number != 0; }
	void KeepDialog(int Number, const TJson &Values) override
	{
		Host.KeptOf.Number = Number;
		Host.KeptValues = Values;
	}

	std::expected<ui::TNode, std::string> LoadFile(TLoadWish Wish) override
	{
		// The page with its actions is the one's whose file it is, whoever's code the host runs.
		TMod *const Asker = Asking(Wish.Caller, Wish.IsCallers);
		if (Asker == nullptr) return std::unexpected(std::string(Wish.IsCallers ? NoCaller : NoAsker));
		if (std::expected<std::string, std::string> Key = Asker->Reader->Key(Wish.File); !Key) return std::unexpected(std::move(Key.error()));
		std::vector<TLoaded> &Pages = Asker->Loads;
		if (Pages.size() >= MaxNodeHandlers) Asker->SweepNodes();
		if (std::string Problem = Pages.size() < MaxNodeHandlers ? Asker->NumberProblem() : std::format("at most {} files", MaxNodeHandlers); !Problem.empty()) return std::unexpected(std::move(Problem));
		ui::TPageSource Source;
		Source.FileName = TModuleSet::FileName(Asker->PlainId(), Wish.File);
		Source.Read = [Its = Asker->Files, Folder = TModuleSet::FileName(Asker->PlainId(), {})](std::string_view Name) -> std::expected<std::string, std::string> {
			if (!Name.starts_with(Folder)) return std::unexpected(std::format("\"{}\" is not a name inside the module's folder", Name));
			return Its->Read(Name.substr(Folder.size()));
		};
		Source.Data = std::move(Wish.Data);
		for (const auto &[Name, Reference] : Wish.Actions) Source.Actions.push_back(Name);
		TLoaded &Loaded = Pages.emplace_back(ui::TNode{0}, std::vector<std::pair<std::string, int>>());
		const std::expected<ui::TNode, std::string> Node = Set->Screen->Load(Source, Wish.Parent);
		if (Node) {
			Loaded.Node = *Node;
			Loaded.Actions = std::move(Wish.Actions);
			return *Node;
		}
		Pages.pop_back();
		std::string Problem = FirstLine(Node.error(), [Asker](std::string_view Other) { Asker->Host.Print(Asker->ModName, Other, true); });
		Set->LayoutProblem = Problem;
		return std::unexpected(std::move(Problem));
	}
	std::string RemoveNode(ui::TNode Node) override
	{
		Set->HasRemoved = true;
		return Set->Screen->Remove(Node);
	}
	std::string SetNodeText(ui::TNode Node, const std::string &Text) override
	{
		Set->HasRemoved = true; // what was in it
		return Set->Screen->SetText(Node, Text);
	}
	std::expected<int, std::string> ConnectNode(ui::TNode Node, std::string_view Kind, int Handler) override
	{
		if (NodeHandlers.size() >= MaxNodeHandlers) SweepNodes();
		if (NodeHandlers.size() >= MaxNodeHandlers) return std::unexpected(std::format("at most {} handlers of elements", MaxNodeHandlers));
		if (std::string Problem = NumberProblem(); !Problem.empty()) return std::unexpected(std::move(Problem));
		NodeHandlers.push_back({LastNumber + 1, Node, std::string(Kind), Handler});
		if (std::string Problem = Set->Screen->Listen(Node, Kind); !Problem.empty()) {
			NodeHandlers.pop_back();
			return std::unexpected(std::move(Problem));
		}
		return ++LastNumber;
	}
	std::string PushModule(lua_State *L, std::string_view Id) override { return Set->Push(L, Id); }
	std::string CallOther(lua_State *L) override
	{
		const TModuleSet::TMember *Its = Set->OwnerOf(L, 1);
		if (Its == nullptr) return "modules.call: handler must be a function that stands in a module's file";
		const void *const Function = lua_topointer(L, 1);
		TMod &Other = static_cast<TMod &>(*Its->Context);
		std::optional<TError> Error;
		{
			// The press goes with the call, and comes back as it is then.
			struct TTurn {
				TTurn(TMod &It, TMod &TheOther) : Mod(It), Other(TheOther)
				{
					Mod.Set->Running = &Other;
					Other.Press = Mod.Press;
				}
				~TTurn()
				{
					Mod.Set->Running = &Mod;
					Mod.Press = Other.Press;
					if (&Mod != &Other) Other.Press = TPressState::None;
				}
				TTurn(const TTurn &) = delete;
				TTurn &operator=(const TTurn &) = delete;
				TMod &Mod, &Other;
			};
			const TTurn Turn(*this, Other);
			Other.Refresh();
			Other.GameRefusal.clear();
			Error = Machine.CallWithin(L, 1);
		}
		if (Host.Abandoned) return {};
		if (IsStarting()) return Error ? Error->Text : std::string();
		Host.Judge(Other, Error, Function);
		if (Error) Host.Judged = std::move(Error->Text);
		return {};
	}
	// Whether the function is of this one's own files, and not of a module that it uses.
	[[nodiscard]] bool IsOwn(int Reference) const
	{
		if (Set == nullptr) return true;
		lua_State *L = Machine.State();
		lua_getref(L, Reference);
		const TModuleSet::TMember *const Its = Set->OwnerOf(L, -1);
		lua_pop(L, 1);
		return Its == nullptr || Its->Context == this;
	}
	// What belonged to elements that are gone.
	void SweepNodes()
	{
		for (const TNodeHandler &Its : NodeHandlers)
			if (!Set->Screen->IsThere(Its.Node)) Unused.push_back(Its.Reference);
		std::erase_if(NodeHandlers, [this](const TNodeHandler &Its) { return !Set->Screen->IsThere(Its.Node); });
		for (const TLoaded &Its : Loads)
			if (!Set->Screen->IsThere(Its.Node))
				for (const auto &[Name, Reference] : Its.Actions) Unused.push_back(Reference);
		std::erase_if(Loads, [this](const TLoaded &Its) { return !Set->Screen->IsThere(Its.Node); });
	}
	// The reference of the function that the event is for, or nothing.
	[[nodiscard]] std::optional<int> FunctionFor(const TScreenEvent &Its) const
	{
		if (Its.Handler != 0) {
			const auto Found = std::ranges::find(NodeHandlers, Its.Handler, &TNodeHandler::Number);
			return Found == NodeHandlers.end() ? std::nullopt : std::optional(Found->Reference);
		}
		const auto Loaded = std::ranges::find(Loads, Its.Event->Node, &TLoaded::Node);
		if (Loaded == Loads.end()) return std::nullopt;
		const auto Action = std::ranges::find(Loaded->Actions, Its.Event->Action.Name, &std::pair<std::string, int>::first);
		return Action == Loaded->Actions.end() ? std::nullopt : std::optional(Action->second);
	}

	// Of client.* but what is compared: they don't end with the game.
	[[nodiscard]] static bool IsOfParts(const TPending &Event) { return std::string_view(Event.Event->Area) == Events().PartClose.Area && !NeedsNoGame(*Event.Event); }

	// Of what goes on without a game nothing is lost: windows, parts, options and blinking.
	void DropGameEvents()
	{
		std::erase_if(Pending, [](const TPending &Event) { return Event.Window == 0 && !IsOfParts(Event) && !NeedsNoGame(*Event.Event); });
		PendingLines = 0;
	}

	[[nodiscard]] bool HasWork() const { return !Handlers.empty() || !Timers.empty(); }

	[[nodiscard]] bool Watches(const TApiEntry &Event) const { return Counts[PlaceOf(Event)] > 0; }

	// By the game, and no mistake of the mod.
	[[nodiscard]] bool IsRefusal(const TError &Error) const { return !GameRefusal.empty() && Error.Text.ends_with(GameRefusal); }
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
	void QueuePart(const TApiEntry &Event, TPush Push, const TPartsBook::TNews &News)
	{
		Pending.push_back({&Event, std::move(Push), 0, LastNumber, false, 0, News.NeedsRoom, News.Kind == TPartEvent::TKind::Closed && News.Part.Name == "npc-trade"});
	}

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
		if (Set == nullptr) Read(Chosen);
		if (Host.Abandoned) return {};
		std::expected<std::string, std::string> Key = Reader->Key(MainFile);
		if (!Key) return {Key.error(), {}};
		MainKey = std::move(*Key);
		const std::expected<std::string, std::string> Source = Reader->Read(MainFile, MaxSourceMB);
		if (!Source) return {Source.error(), {}};
		Machine.TellStack(Host.IsDeveloper);
		if (Set == nullptr) return Machine.Load(MainFile, *Source).value_or(TError{});
		int Value = 0;
		if (std::optional<TError> Error = Machine.Load(FileName(MainFile), *Source, &Value)) return *Error;
		std::ranges::find(Set->Members, static_cast<TModContext *>(this), &TModuleSet::TMember::Context)->Value = Value;
		return {};
	}

	THost &Host;
	const TPackage Package;
	TKept Own, Shared;                                // this character's values, and those for all
	TKept Chosen = Values(std::string(SettingsFile)); // a mod's: what the player has set
	std::vector<TSetting> Settings;
	std::vector<THook> Hooks;
	std::optional<TPick> Pick;
	std::vector<TMark> Marked;
	int SeenButtons = 0;            // of Host.ButtonsVersion
	std::vector<THandler> Handlers; // by number
	std::vector<TTimer> Timers;
	std::vector<TNodeHandler> NodeHandlers; // by number
	std::vector<TLoaded> Loads;
	std::vector<TWindow> Windows; // also those that are closed
	std::vector<TMenu> Menus;     // whose end the host hasn't heard yet
	std::deque<TPending> Pending;
	std::size_t PendingLines = 0;
	// What its handlers know: the values of the last events. Each event has its own, as each may be watched from another time on.
	TPlayerView SeenPlayer;
	std::map<const TApiEntry *, TList<TCreatureView>> SeenCreatures;
	std::vector<std::uint32_t> SeenOrder; // of creatures.onChange
	std::map<const TApiEntry *, TList<TContainerView>> SeenContainers;
	std::vector<TVipView> SeenVips;
	TChatsView SeenChats; // not only in the game
	int SeenHotkey = 0;
	std::optional<TTradeView> SeenTrade;
	std::optional<TNpcTradeView> SeenNpcTrade;
	std::array<bool, WordCount(OptionWords)> SeenOptions{}; // not only in the game
	bool SeenBlink = false;                                 // as SeenOptions
	std::array<bool, WordCount(ToggleWords)> SeenOpen{};
	TPressState Press = TPressState::None;
	TPressState LastClick = TPressState::Fresh; // in a window
	TWorkload Workload;
	double PassSpent = 0; // milliseconds in this Update
	// Of the host's call that runs: whether functions of this one were called, and one of them failed.
	enum class TOutcome { None,
		Good,
		Bad } Outcome = TOutcome::None;
	std::string Mistake;           // of Bad: the last one
	const void *Failing = nullptr; // the function that made it, if modules.call has run it; only to compare
	int ErrorsInARow = 0;
	bool ToldOfLines = false;
	bool IsLeaving = false; // its onLeave handlers were called
	bool IsOver = false;    // none of its code runs again; set by Finish
	// Of a module: nothing of it runs until there is a new set; or its errors change nothing any more, as the others need it.
	bool IsStopped = false, IsTolerated = false;

private:
	// A file of the mod for require.
	struct TFile {
		std::string Name;
		std::string Key; // of Reader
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

	[[nodiscard]] TKept Values(std::string FileName) const { return {ModName, {Host.Folders.Data, Package.Id, std::move(FileName)}}; }
	// The module whose file asks for one of its files; nullptr: the call comes from none.
	[[nodiscard]] TMod *Asking(lua_State *L, bool IsForCaller = false) const
	{
		const TModuleSet::TMember *Its = Set->Asking(L, IsForCaller);
		return Its == nullptr ? nullptr : static_cast<TMod *>(Its->Context);
	}
	// As the machine knows it: errors name it so.
	[[nodiscard]] std::string FileName(std::string_view Name) const { return Set == nullptr ? std::string(Name) : TModuleSet::FileName(PlainId(), Name); }

	static constexpr std::string_view NoAsker = "only a file's own code can ask for another one";
	static constexpr std::string_view NoCaller = "no other module's code has called this one";
	static constexpr std::string_view OneAction = "only one action per key press or click";
	static constexpr std::string_view Replaced = "a newer dialog has taken this one's name";
	static TWindowRefusal OtherDialog() { return {"another menu or dialog is open", true}; }

	// Has the client open it. Without a problem it may stay closed.
	TWindowRefusal Show(TWindow &Window, bool Force)
	{
		// There is as much room as the modules said last: they hear first of the window that was opened before this one.
		if (Set == nullptr && Window.Request.Kind == TWindowRequest::TKind::Window) {
			if (!Host.SettleWithin()) return {"the client ends", false};
			if (IsOver) return {"the mod is switched off", false}; // a module's work was too much for all of them together
		}
		std::expected<std::optional<int>, std::string> Opened = Host.Windows.Open(Window.Request, Force);
		if (Opened) {
			Window.Shown = *Opened;
			return Window.Shown || Window.Request.Kind != TWindowRequest::TKind::Dialog ? TWindowRefusal() : OtherDialog();
		}
		// An error is one line: the first mistake. The others are told here.
		std::string Problem = FirstLine(Opened.error(), [this](std::string_view Other) { Host.Print(ModName, Other, true); });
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
		if (&Event == &Events().OptionChange) {
			for (std::size_t Index = 0; Index < SeenOptions.size(); ++Index) SeenOptions[Index] = Game.Option(Word(OptionWords, Index));
			return;
		}
		if (&Event == &Events().Blink) {
			SeenBlink = Game.BlinkState();
			return;
		}
		if (&Event == &Events().OpenChange) {
			for (std::size_t Index = 0; Index < SeenOpen.size(); ++Index) SeenOpen[Index] = Set->Parts.IsOpen(Word(ToggleWords, Index));
			return;
		}
		if (&Event == &Events().ChatChange) {
			SeenChats = Chats();
			return;
		}
		if (&Event == &Events().Buttons) {
			SeenButtons = Host.ButtonsVersion;
			return;
		}
		if (&Event == &Events().Hotkey) {
			SeenHotkey = Chats().Hotkey.Number;
			return;
		}
		for (const TPlayerEvent &PlayerEvent : PlayerEvents())
			if (&PlayerEvent.Event == &Event) PlayerEvent.Compare(Player(), SeenPlayer, [](const TPush &) {});
		const std::string_view Area = Event.Area;
		if (Area == "creatures") SeenCreatures[&Event] = Sorted(Creatures());
		if (&Event == &Events().ListChange) SeenOrder = Opponents();
		if (&Event == &Events().VipChange) SeenVips = Vips();
		if (&Event == &Events().TradeChange) SeenTrade = Trade();
		if (&Event == &Events().NpcTradeChange) SeenNpcTrade = NpcTrade();
		if (Area == "containers") SeenContainers[&Event] = Sorted(Containers());
	}

	[[nodiscard]] TFile FindFile(std::string_view Name) const
	{
		TFile File;
		File.Name = std::string(Name) + ".luau";
		std::expected<std::string, std::string> Key = Reader->Key(File.Name);
		if (!Key) {
			File.Problem = Key.error();
			return File;
		}
		File.Key = std::move(*Key);
		if (const auto Found = Modules.find(File.Key); Found != Modules.end()) {
			File.Value = Found->second;
		} else if (File.Key == MainKey) {
			File.Problem = std::format("{} can't be loaded again", MainFile);
		} else if (std::ranges::find(Loading, File.Key, &TFile::Key) != Loading.end()) {
			File.Problem = Loading.back().Key == File.Key ? std::format("{} needs itself", File.Name) : std::format("{} and {} need each other", Loading.back().Name, File.Name);
		} else if (std::expected<std::string, std::string> Source = Reader->Read(File.Name, MaxSourceMB); Source) {
			File.Source = std::move(*Source);
		} else {
			File.Problem = Source.error();
		}
		return File;
	}

	[[noreturn]] static void RaiseRequire(lua_State *L, std::string_view Problem)
	{
		luaL_where(L, 1);
		Raise(L, std::format("{}require: {}", lua_tostring(L, -1), Problem));
	}

	// The mods' require("name"): the value of name.luau, which runs once.
	static int Require(lua_State *L) { return RequireFile(L, *static_cast<TMod *>(lua_tolightuserdata(L, lua_upvalueindex(1)))); }
	// The modules': a file of the one whose file asks.
	static int RequireInSet(lua_State *L)
	{
		const TModuleSet::TMember *Its = static_cast<TModuleSet *>(lua_tolightuserdata(L, lua_upvalueindex(1)))->Asking(L);
		if (Its == nullptr) RaiseRequire(L, NoAsker);
		return RequireFile(L, static_cast<TMod &>(*Its->Context));
	}
	static int RequireFile(lua_State *L, TMod &Mod)
	{
		lua_callbacks(L)->interrupt(L, -1); // asks for the time, which reading a file takes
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
		if (!File.Problem.empty()) RaiseRequire(L, File.Problem);
		if (File.Value) {
			lua_getref(L, *File.Value);
			return 1;
		}
		std::optional<TError> Error;
		{
			const TLoading Entry(Mod.Loading, {File.Name, File.Key, {}, {}, {}});
			Error = Mod.Machine.Require(L, Mod.FileName(File.Name), File.Source);
		}
		if (Error) Raise(L, Error->Text);
		Mod.Modules.emplace(File.Key, lua_ref(L, -1));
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

	std::shared_ptr<IPackageFiles> Reader;
	std::shared_ptr<TPageFiles> Files;
	std::vector<int> Counts; // of the handlers, by the event's place in the API's table
	std::vector<int> Unused; // references of removed handlers
	int LastNumber = 0;
	std::string MainKey;
	std::map<std::string, int> Modules; // the values of the files that ran, as references
	std::vector<TFile> Loading;         // each required by the one before it

	std::unique_ptr<TMachine> Alone; // a mod's

public:
	const std::shared_ptr<TModuleSet> Set; // a module's
	TMachine &Machine;                     // the last, with the two before it: it goes before what its functions use
};

// Marks the mod whose code runs.
class THost::TCalling {
public:
	TCalling(TMod *&InPlace, TMod &Mod) : Place(InPlace), Before(InPlace), Set(Mod.Set.get())
	{
		Place = &Mod;
		if (Set != nullptr) Set->Running = &Mod;
	}
	~TCalling()
	{
		Place = Before;
		if (Set != nullptr) Set->Running = nullptr;
	}
	TCalling(const TCalling &) = delete;
	TCalling &operator=(const TCalling &) = delete;

private:
	TMod *&Place;
	TMod *const Before; // a mod that asks for a window, while the modules make room for it
	TModuleSet *Set;
};

// While a module hears of parts or sizes.
class THost::TMakingRoom {
public:
	explicit TMakingRoom(TModuleSet *InSet, bool IsNpcTradeOver = false) : Set(InSet)
	{
		if (Set == nullptr) return;
		Set->Parts.MayMakeRoom = true;
		Set->Parts.IsNpcTradeOver = IsNpcTradeOver;
	}
	~TMakingRoom()
	{
		if (Set != nullptr) Set->Parts.MayMakeRoom = Set->Parts.IsNpcTradeOver = false;
	}
	TMakingRoom(const TMakingRoom &) = delete;
	TMakingRoom &operator=(const TMakingRoom &) = delete;

private:
	TModuleSet *Set;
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
	const std::vector<std::uint32_t> &Opponents()
	{
		if (!KnownOpponents) KnownOpponents = Game.Opponents();
		return *KnownOpponents;
	}
	const TList<TContainerView> &Containers()
	{
		if (!KnownContainers) KnownContainers = Sorted(Game.Containers());
		return KnownContainers;
	}
	const std::vector<TVipView> &Vips()
	{
		if (!KnownVips) KnownVips = Game.Vips();
		return *KnownVips;
	}
	const TChatsView &Chats()
	{
		if (!KnownChats) KnownChats = Game.Chats();
		return *KnownChats;
	}
	const std::optional<TTradeView> &Trade()
	{
		if (!KnownTrade) KnownTrade = Game.Trade();
		return *KnownTrade;
	}
	const std::optional<TNpcTradeView> &NpcTrade()
	{
		if (!KnownNpcTrade) KnownNpcTrade = Game.NpcTrade();
		return *KnownNpcTrade;
	}

private:
	IModGame &Game;
	std::optional<TPlayerView> KnownPlayer;
	TList<TCreatureView> KnownCreatures;
	std::optional<std::vector<std::uint32_t>> KnownOpponents;
	TList<TContainerView> KnownContainers;
	std::optional<std::vector<TVipView>> KnownVips;
	std::optional<TChatsView> KnownChats;
	std::optional<std::optional<TTradeView>> KnownTrade;
	std::optional<std::optional<TNpcTradeView>> KnownNpcTrade;
};

// ---- From outside ----

THost::THost(IModGame &InGame, IModWindows &InWindows, TDeepStack InDeepStack, THostFolders InFolders, THostSettings &InSettings, TModuleParts InParts)
	: Game(InGame), Windows(InWindows), DeepStack(InDeepStack), Folders(std::move(InFolders)), Settings(InSettings), Parts(std::move(InParts))
{
}

THost::~THost()
{
	// The program ends in the middle of a mod's call: its machine is in use further up.
	if (Calling == nullptr) {
		if (Set != nullptr && Parts.Client != nullptr) Parts.Client->SetScreen(nullptr);
		return;
	}
	for (auto *All : {&Mods, &Newcomers})
		for (std::unique_ptr<TMod> &Mod : *All) static_cast<void>(Mod.release()); // a set lives as long as its modules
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
	// A module's press is still the key's in the next set, or the client's.
	std::erase_if(Presses, [](const TPress &Press) { return Press.Mod != nullptr && Press.Mod->IsOver && !Press.Mod->IsModule(); });
	for (TPress &Press : Presses)
		if (Press.Mod != nullptr && Press.Mod->IsOver) Press.Mod = nullptr;
	std::erase_if(ScreenEvents, [](const TScreenEvent &Event) { return Event.Mod->IsOver; });
	std::erase_if(Mods, [](const std::unique_ptr<TMod> &Mod) { return Mod->IsOver; });
}

void THost::Update()
{
	Run([this] { Pass(); });
}

void THost::Settle()
{
	if (Abandoned || (Parts.Client != nullptr && !Parts.Client->MaySettle())) return;
	Run([this] { SettleNow(); });
}

void THost::Stop() { Ask(TRequest::TKind::Stop, {}); }
void THost::SetOn(const std::string &Id, bool On) { Ask(On ? TRequest::TKind::On : TRequest::TKind::Off, Id); }
void THost::Reload(const std::string &Id) { Ask(TRequest::TKind::Reload, Id); }
void THost::ShowWindows(const std::string &Id) { Ask(TRequest::TKind::ShowWindows, Id); }

void THost::Close() noexcept
{
	try {
		Ask(TRequest::TKind::Close, {});
	} catch (...) {
		// No memory for the request: they end with the host.
	}
}

void THost::Abandon() noexcept
{
	Abandoned = true;
	if (Calling != nullptr) Calling->Machine.EndCall();
}

// Home, the arrows and so on scroll for as long as they are held, in a module.
void THost::RepeatKey(int Code)
{
	for (const std::unique_ptr<TMod> &Mod : Mods) {
		const TMod::THandler *const Handler = Mod->IsModule() ? Mod->FindKey(Code) : nullptr;
		if (Handler == nullptr) continue;
		if (std::ranges::none_of(Presses, [&](const auto &Its) { return Its.Code == Code; })) Presses.push_back({Mod.get(), Handler->Number, Code}); // one at a time
		return;
	}
}

bool THost::TakeKeyFor(int Code, bool Repeat, bool OnlyModules)
{
	if (Abandoned) return false;
	// A held key stays the mod's, also when its handler has ended itself or the mod: the client would take Ctrl+Shift+Q for its
	// Ctrl+Q.
	if (Repeat && Code != 0 && Code == HeldKey) {
		if ((Code & platform::KeyFlagAlt) != 0) RepeatKey(Code);
		return true;
	}
	if (!Repeat) HeldKey = 0;
	if (Mods.empty()) return false;
	try {
		for (const std::unique_ptr<TMod> &Mod : Mods) {
			if (!Mod->HasKeys() || (OnlyModules && !Mod->IsModule())) continue;
			const TMod::THandler *Handler = Mod->FindKey(Code);
			if (Handler == nullptr) continue;
			// The player may have given the key a hotkey since.
			if (Code == 0 || Game.KeyTaken(Code, Mod->IsModule())) return false;
			const bool HasRoom = Presses.size() < MaxPresses;
			if (!Repeat && !HasRoom && Mod->IsModule()) return false; // the client may have it
			if (!Repeat && HasRoom) Presses.push_back({Mod.get(), Handler->Number, Code});
			if (!Repeat) HeldKey = Code;
			return true;
		}
	} catch (...) {
		// The client may have the key.
	}
	return false;
}

// Escape stays the dialog's: it closes it. The repeats are nobody's (HeldKey).
bool THost::TakeNextKey(int Code)
{
	if (Abandoned) return false;
	try {
		std::string Problem;
		if (Code == platform::KeyCodeEscape || (Code != platform::KeyCodeReturn && KeyCode(KeyText(Code), Problem) != Code)) return false;
		for (const std::unique_ptr<TMod> &Mod : Mods) {
			const TMod::THandler *const Waiting = Mod->HasKeys() ? Mod->FindKey(TMod::NextKey) : nullptr;
			if (Waiting == nullptr || Presses.size() >= MaxPresses) continue;
			Presses.push_back({Mod.get(), Waiting->Number, Code});
			HeldKey = Code;
			return true;
		}
	} catch (...) {
		// It is as if nobody waited.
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
	if (Session == TSession::Inside && !ModsWait && Starting.empty() && std::ranges::none_of(Mods, [&Event](const std::unique_ptr<TMod> &Mod) { return Mod->Watches(Event); })) return;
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
			if (!Mod->IsOver && !Mod->IsModule()) Unlisted.push_back(Mod.get());
		std::vector<TModInfo> Result;
		DescribeModules(Result);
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
		Info.HasSettings = Running->HasSettings();
		Info.Keys = KeysOf(*Running);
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

// A line for each.
std::string THost::KeysOf(const TMod &Mod)
{
	std::string Keys;
	for (const TMod::THandler &Handler : Mod.Handlers)
		if (Handler.Event == nullptr) Keys += std::format("{}{} {}", Keys.empty() ? "" : "\n", KeyText(Handler.Key), text::Utf8ToCp1252(Handler.Label));
	return Keys;
}

void THost::DescribeModules(std::vector<TModInfo> &Out) const
{
	if (Shelf == nullptr) return;
	const auto First = static_cast<std::ptrdiff_t>(Out.size());
	for (const TModuleShelf::TShown &Its : Shelf->List()) {
		TModInfo Info;
		Info.Id = Its.Package.Id;
		Info.Name = text::Utf8ToCp1252(Its.Package.Name);
		Info.Author = text::Utf8ToCp1252(Its.Package.Author);
		Info.Version = Its.IsOwn ? "with the client" : text::Utf8ToCp1252(Its.Package.Version);
		Info.State = text::Utf8ToCp1252(Its.State);
		Info.IsModule = true;
		if (const TMod *Running = Find(Info.Id); Running != nullptr) {
			Info.On = true;
			Info.HasClosedWindows = std::ranges::any_of(Running->Windows, &TMod::CanShow);
			Info.Keys = KeysOf(*Running);
		}
		Out.push_back(std::move(Info));
	}
	std::ranges::stable_sort(Out.begin() + First, Out.end(), {}, &TModInfo::Name);
}

// ---- The skin ----

TSkinList THost::Skins()
{
	if (Abandoned || !Parts.SetSkinStyle) return {};
	try {
		TSkinList Result;
		Result.Chosen = Skin.value_or("");
		const std::u8string Path = Folders.Skins.u8string();
		Result.Folder = text::Utf8ToCp1252({reinterpret_cast<const char *>(Path.data()), Path.size()});
		for (const TSkinPackage &One : AllSkins(Folders.Skins, Parts.OwnSkins)) {
			const TPackage &Its = One.Package;
			std::string Problem = Its.Problem;
			if (Problem.empty()) {
				if (const auto Files = ReadSkin(One, Game.Version()); !Files) Problem = Files.error();
				else if (!Files->Problems.empty()) Problem = Files->Problems.front();
			}
			if (Problem.empty() && Its.Id == Result.Chosen) Problem = SkinProblem;
			Result.All.push_back({Its.Problem.empty() ? Its.Id : std::string(), text::Utf8ToCp1252(Its.Name), text::Utf8ToCp1252(Its.Author), text::Utf8ToCp1252(Its.Version), text::Utf8ToCp1252(Problem)});
		}
		return Result;
	} catch (...) {
		return {};
	}
}

// The next pass has it.
void THost::SelectSkin(const std::string &Id)
{
	if (Abandoned || !Parts.SetSkinStyle) return;
	try {
		Skin = Id;
		WantsSkin = true;
		Settings.SetSkin(Id);
	} catch (...) {
		// It holds until the client ends.
	}
}

void THost::MakeSkin()
{
	if (Abandoned || !Parts.SetSkinStyle || !Parts.OwnImages) return;
	try {
		const auto Images = Parts.OwnImages();
		const auto Id = Images.empty() ? std::unexpected(std::string("the client's pictures can't be read")) : WriteSkin(Folders.Skins, Images);
		if (Id) SelectSkin(*Id);
		else Print("Skins", Id.error(), true);
	} catch (...) {
		// No memory: there is no new one in the list.
	}
}

// The player's choice, or another version of the game, which has a picture of its own.
void THost::FollowSkin()
{
	if (!Parts.SetSkinStyle || IsClosed || Abandoned) return;
	try {
		if (const bool May = Settings.SkinsAllowed(); !Skin || May != HasSkins) { // the classic client has none, and may end at any time
			WantsSkin = Skin && !Skin->empty();
			Skin = May ? Settings.Skin() : std::string();
			WantsSkin = WantsSkin || !Skin->empty();
			HasSkins = May;
			SkinVersion = Game.Version();
		}
		const double Now = Game.Milliseconds();
		if (!Skin->empty() && Now >= NextSkinLook && Settings.Developer() && IsModuleId(*Skin)) {
			NextSkinLook = Now + LookMs;
			auto Stamps = StampsOf(Folders.Skins / FromUtf8(*Skin));
			if (Stamps && SkinStamps && *Stamps != *SkinStamps) WantsSkin = true;
			if (Stamps) SkinStamps = std::move(Stamps);
		}
		std::string Needed = Settings.NeededSkin();
		const bool HasOtherFiles = Needed != NeededSkin || SkinVersion != Game.Version();
		if (Needed != NeededSkin) WantsSkin = true;
		NeededSkin = std::move(Needed);
		const std::string &Seen = NeededSkin.empty() ? *Skin : NeededSkin;
		if (!WantsSkin && (Seen.empty() || !HasOtherFiles)) return;
		WantsSkin = false;
		SkinVersion = Game.Version();
		if (HasOtherFiles) { // they went with the other files
			UsedSkin.Picture.clear();
			UsedSkin.Images.clear();
			if (Parts.SetSkinImages) (void)Parts.SetSkinImages({});
		}
		SkinProblem.clear();
		std::string Name = "Skins";
		TSkinFiles Files;
		if (!Seen.empty()) {
			const std::vector<TSkinPackage> All = AllSkins(Folders.Skins, Parts.OwnSkins);
			const auto Its = std::ranges::find_if(All, [&Seen](const TSkinPackage &One) { return One.Package.Problem.empty() && One.Package.Id == Seen; });
			if (Its == All.end()) {
				SkinProblem = std::format("there is no skin \"{}\"", Seen);
			} else {
				Name = Its->Package.Name;
				if (auto Read = ReadSkin(*Its, SkinVersion))
					Files = std::move(*Read);
				else
					SkinProblem = Read.error();
			}
		}
		if (SkinProblem.empty()) SkinProblem = UseSkin(Files);
		if (!SkinProblem.empty()) {
			(void)UseSkin({}); // half a skin is none
			Print(Name, SkinProblem, true);
			return;
		}
		// But an image that can't be used is only left out.
		std::vector<std::string> &Problems = UsedSkin.Problems;
		constexpr std::size_t MostTold = 5;
		for (std::size_t Index = 0; Index < (std::min)(Problems.size(), MostTold); ++Index) Print(Name, Problems[Index], true);
		if (Problems.size() > MostTold) Print(Name, std::format("and {} more", Problems.size() - MostTold), true);
		if (!Problems.empty()) SkinProblem = Problems.front();
	} catch (...) {
		// No memory: what is seen stays until something changes.
	}
}

std::string THost::UseSkin(const TSkinFiles &Its)
{
	if (Its.Style != UsedSkin.Style) {
		if (std::string Problem = Reskin(Its.Style); !Problem.empty()) {
			(void)Reskin(UsedSkin.Style);
			return Problem;
		}
		UsedSkin.Style = Its.Style;
	}
	if (Its.Picture != UsedSkin.Picture && Parts.SetSkinPicture) {
		if (const std::string Problem = Parts.SetSkinPicture(Its.Picture); !Problem.empty()) return std::format("pictures-{}.png: {}", SkinVersion, Problem);
		UsedSkin.Picture = Its.Picture;
	}
	if (Parts.SetSkinImages && (Its.Images != UsedSkin.Images || Its.Problems != UsedSkin.Problems)) {
		UsedSkin.Problems = Its.Problems;
		std::ranges::move(Parts.SetSkinImages(Its.Images), std::back_inserter(UsedSkin.Problems));
		UsedSkin.Images = Its.Images;
	}
	if (Its.Layout != UsedSkin.Layout) { // the modules place all when they start
		UsedSkin.Layout = Its.Layout;
		if (Shelf != nullptr) Wish = TModuleShelf::TWhy::Asked;
		NextStart = 0;
	}
	return {};
}

// All pages that are there get it, too.
std::string THost::Reskin(const std::string &Text)
{
	if (std::string Problem = Parts.SetSkinStyle(Text); !Problem.empty()) return Problem;
	if (Set != nullptr)
		if (const std::vector<std::string> Problems = Set->Screen->Restyle(); !Problems.empty()) return Problems.front();
	RestyleWindows();
	return {};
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
		LeaveGame();
		End(true);
		// The client may be about to close: no later pass tries again.
		for (TKept &Kept : Unsaved) Save(Kept, 1);
		std::erase_if(Unsaved, [](const TKept &Kept) { return !Kept.Values.IsChanged(); });
		return;
	}
	if (Request.Kind == TRequest::TKind::Close) {
		Session = TSession::Left;
		LeaveGame();
		if (Abandoned) return;
		TellLast();
		if (Abandoned) return;
		EndModules();
		IsClosed = true;
		return;
	}
	const std::string &Id = Request.Id;
	TMod *Running = Find(Id);
	if (Request.Kind == TRequest::TKind::ShowWindows) {
		if (Running != nullptr) Running->ShowWindows();
		return;
	}
	if (Id.starts_with('@')) { // a module is always on
		if (Request.Kind != TRequest::TKind::Reload || Shelf == nullptr || IsClosed) return;
		Shelf->ForgiveAll();
		Wish = TModuleShelf::TWhy::Asked;
		NextStart = 0;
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
	TakeParts();
	SaveUnsaved();
	FollowSkin();
	PrepareModules();
	if (!Abandoned) FollowGame();
	if (Abandoned) return;
	// Outside there are only the modules, which have their timers and windows there, too.
	const bool IsInside = Session == TSession::Inside;
	if (IsInside && HaveModsBegun) {
		LookForChanges();
		if (!Starting.empty()) StartMods();
	}
	if (Mods.empty()) {
		if (!Presses.empty()) DeliverPresses(); // of modules that are gone
		if (IsInside && Starting.empty()) Lines.clear();
		return;
	}
	for (const std::unique_ptr<TMod> &Mod : Mods) Mod->PassSpent = 0;
	AllLeft = NoLimit;
	const double PagesMs = CountPages();
	const bool HaveAllStarted = Starting.empty();                    // else the lines wait for the others
	const auto HasLeft = [&] { return IsInside && !Game.InGame(); }; // an action ended the game: its values are none
	if (!Presses.empty()) {
		DeliverPresses();
		if (HasLeft()) return;
	}
	if (!Answers.empty()) {
		DeliverAnswers();
		if (HasLeft()) return;
	}
	TakeWindowEvents();
	if (!WindowEvents.empty()) {
		DeliverWindowEvents();
		if (HasLeft()) return;
	}
	if (Set != nullptr) TakeScreenEvents(*Set, ScreenEvents);
	if (!ScreenEvents.empty()) {
		DeliverScreenEvents(TOnly::Others);
		if (HasLeft()) return;
	}
	if (!Lines.empty() && HaveAllStarted && IsInside) DeliverLines();
	TSight Sight(Game);
	const double Now = Game.Milliseconds();
	const auto Modules = static_cast<std::size_t>(std::ranges::count_if(Mods, &TMod::IsModule, [](const std::unique_ptr<TMod> &Mod) -> const TMod & { return *Mod; }));
	const auto Workers = std::ranges::count_if(Mods, [](const std::unique_ptr<TMod> &Mod) { return !Mod->IsModule() || Mod->HasWork(); });
	if (Workers > 1) AllLeft = (std::max)(AllPassMs - PagesMs, LeastPassMs);
	const auto Visit = [&](TMod &Mod) {
		DeliverEvents(Mod);
		// Only once it knows all that happened before: a slow mod gets the later changes put together.
		if (Mod.Pending.empty() && MayCall(Mod)) {
			FindOptionChanges(Mod);
			FindBlink(Mod);
			FindOpenChanges(Mod);
			FindChatChanges(Mod, Sight);
			FindButtonChanges(Mod);
			if (IsInside && Mod.IsInside()) FindChanges(Mod, Sight);
			DeliverEvents(Mod);
		}
		RunTimers(Mod, Now);
	};
	// The modules before the mods. Where the time isn't enough for all, they take turns in being the first.
	const std::size_t First = FirstMod;
	for (std::size_t Index = 0; Index < Modules; ++Index) Visit(*Mods[(First + Index) % Modules]);
	const std::size_t Others = Mods.size() - Modules;
	for (std::size_t Index = 0; Index < Others; ++Index) Visit(*Mods[Modules + (First + Index) % Others]);
	if (AllLeft <= 0) FirstMod = First + 1;
	if (Abandoned) return;
	TellDialog();
	if (Abandoned) return;
	SettleNow();
	if (Abandoned) return;
	SaveOne(Now);
}

// Notices what the client says of the game: that it has begun, is over, or is another one.
void THost::FollowGame()
{
	const bool IsInGame = Game.InGame();
	if (!IsInGame || (Session == TSession::Inside && IsOtherLogin())) {
		Session = TSession::Outside;
		ToldModules.clear();
		LeaveGame();
		End(true);
		if (!IsInGame) return;
	}
	if (Session != TSession::Inside) {
		const bool IsReady = Game.Ready();
		if (Session == TSession::Left && !IsReady) Session = TSession::Outside;
		if (Session == TSession::Left || !IsReady) return;
		Session = TSession::Inside;
		ModsWait = true;
		CharacterFile.clear();
		ToldOfLines = ToldOfGame = false;
		TellOfModules();
	}
	EnterGame();
	if (Abandoned || Session != TSession::Inside) return;
	if (!Settings.Allowed()) {
		End(false);
		ModsWait = false;
	} else if (!HaveModsBegun) {
		Begin();
	}
}

// Without a logout that anybody told of.
bool THost::IsOtherLogin()
{
	if (!Game.Ready()) return true;
	if (Set == nullptr || CharacterFile.empty()) return false;
	try {
		const TPlayerView Now = Game.Player();
		return Now.Id != Login.Id || (!Now.Name.empty() && Now.Name != Login.Name) || Game.World() != Login.World;
	} catch (...) {
		return false; // the next pass asks again
	}
}

// Of whom the values are that are kept from now on. Early, since at the end the game may have forgotten the names.
void THost::NoteLogin()
{
	if (!CharacterFile.empty()) return;
	const TPlayerView Now = Game.Player();
	TLogin Its{Now.Id, Now.Name, Game.World()};
	CharacterFile = CharacterValuesFile(Its.World, Its.Name);
	Login = std::move(Its);
}

void THost::Begin()
{
	// First what can fail: then the next pass begins again.
	std::deque<std::string> Ids;
	for (const std::string &Entry : Settings.Mods())
		if (const std::string_view Id = IdOf(Entry); !Id.empty() && std::ranges::find(Ids, Id) == Ids.end()) Ids.emplace_back(Id);
	HaveModsBegun = true;
	ModsWait = false;
	Starting = std::move(Ids);
	Reasons.clear();
	Watched.clear();
}

// All mods end. Tell: the game was left, and they hear of it.
void THost::End(bool Tell)
{
	AllLeft = NoLimit;
	HaveModsBegun = false;
	Starting.clear();
	if (Session != TSession::Inside) { // else they are the modules'
		if (!Game.HasWindow()) Presses.clear();
		WindowEvents.clear();
		Lines.clear();
		Answers.clear();
		Picking = 0;
	}
	for (const std::unique_ptr<TMod> &Mod : Mods) {
		if (Mod->IsModule()) continue; // LeaveGame has them
		if (Mod->IsLeaving) continue;  // this End was asked for by its handler
		Mod->IsLeaving = true;
		try {
			if (Tell && !Mod->IsOver && Mod->Watches(Events().Leave)) {
				Mod->PassSpent = 0;
				Mod->Pending.clear();
				Mod->Queue(Events().Leave, [](lua_State *) { return 0; });
				DeliverEvents(*Mod);
				TellOfLost(*Mod);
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
void THost::Finish(TMod &Mod) noexcept
{
	if (std::exchange(Mod.IsOver, true)) return;
	Mod.CloseMenus();
	Windows.CloseAll(Mod.Package.Id);
	Keep(Mod.Own);
	Keep(Mod.Shared);
	Keep(Mod.Chosen);
	HaveMarksChanged = HaveMarksChanged || !Mod.Marked.empty();
	if (!Mod.Hooks.empty()) ++ButtonsVersion;
}

// The last save of the one that has them.
void THost::Keep(TKept &Kept) noexcept
{
	// Where another file waits already, the trouble is not a short one: the client doesn't stand still for each.
	Save(Kept, Unsaved.empty() ? LastTries : 1);
	if (!Kept.Values.IsChanged()) return;
	try {
		Unsaved.push_back(std::move(Kept));
	} catch (...) {
		// No memory for it. The player was told that it isn't saved.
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
		for (TKept *Kept : {&Mod->Own, &Mod->Shared, &Mod->Chosen}) {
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
		if (!Mod->IsOver && !Mod->IsModule()) Watch(Mod->Package.Id, Mod->Package.Folder, Mod->Package.Name);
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
		const bool IsStyle = IsStyleChange(*Files, Mod.Files);
		Changed.push_back({Id, {Mod.Folder, Mod.Name, std::move(*Files)}, IsStyle});
	}
	// Folders with thousands of files take long.
	const double Ended = Game.Milliseconds();
	NextLook = (std::max)(NextLook, Ended + LookShare * (Ended - Now));
	for (auto &[Id, Mod, IsStyle] : Changed) {
		// One that didn't start may do so now: its style may have been the reason.
		if (IsStyle && Find(Id) != nullptr) {
			Print(Mod.Name, "has new styles or pictures", false);
			for (const std::string &Problem : Windows.Restyle(Id)) Print(Mod.Name, Problem, true);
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
	if (Problem.empty()) {
		try {
			NoteLogin();
		} catch (...) {
			Problem = CaughtText();
		}
		if (Abandoned) return;
	}
	if (Problem.empty()) {
		TMod &Mod = *Mods.emplace_back(std::make_unique<TMod>(*this, *Package));
		WithinMs = 0;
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
	if (Mod.IsModule()) {
		// The next pass makes a new set. One fault at a time: another module makes its mistake again.
		if (Fault || Mod.IsTolerated) return;
		Fault = TModuleFault{{}, Mod.PlainId(), std::string(Reason), {}, false};
		Mod.IsStopped = true;
		return;
	}
	Finish(Mod);
	std::string Text = std::format("switched off: {}", Reason);
	Print(Mod.ModName, Text, true);
	Reasons.insert_or_assign(Mod.Package.Id, TReason{std::move(Text), true});
}

// ---- Calls ----

bool THost::MayCall(const TMod &Mod) const
{
	return !Mod.IsOver && !Mod.IsStopped && !Abandoned && AllLeft > 0 && Mod.PassSpent < PassMs;
}

// The mod's code runs, and nothing else happens: errors are the caller's.
std::optional<TError> THost::Invoke(TMod &Mod, int Handler, const TPush &Push)
{
	if (Calling == nullptr) WithinMs = 0;
	Mod.Refresh();
	Mod.GameRefusal.clear();
	const double Before = Mod.Machine.SpentMs();
	Mod.Machine.TellStack(IsDeveloper);
	std::optional<TError> Error;
	{
		const TCalling Scope(Calling, Mod);
		try {
			Error = Mod.Machine.Call(Handler, Push);
		} catch (...) {
			Error = TError{CaughtText(), {}};
		}
	}
	if (Abandoned) return Error;
	if (Mod.Set == nullptr) {
		Mod.Release();
	} else {
		const bool HasRemoved = std::exchange(Mod.Set->HasRemoved, false);
		for (const TModuleSet::TMember &Member : Mod.Set->Members) { // it may have ended another's handlers
			TMod &Its = static_cast<TMod &>(*Member.Context);
			if (HasRemoved) Its.SweepNodes();
			Its.Release();
		}
	}
	const double Spent = Mod.Machine.SpentMs() - Before;
	Mod.PassSpent += Spent;
	AllLeft -= Spent;
	return Error;
}

// What the call of one function has come to. An error is told at once, and counts when the host's call is over. Function: what
// modules.call has run. That one of them goes well says nothing of another that fails, as with the two functions of a splitter.
void THost::Judge(TMod &Mod, const std::optional<TError> &Error, const void *Function)
{
	if (!Error) {
		if (Mod.Outcome == TMod::TOutcome::None && (Function == nullptr || Mod.Failing == nullptr || Function == Mod.Failing)) Mod.Outcome = TMod::TOutcome::Good;
	} else if (Mod.IsRefusal(*Error)) {
		Print(Mod.ModName, Error->Text, false);
	} else if (!Mod.IsTolerated) {
		PrintError(Mod.ModName, Error->Text, Error->Stack);
		Mod.Outcome = TMod::TOutcome::Bad;
		Mod.Failing = Function;
		Mod.Mistake = Error->Text;
	}
}

// Once for each call of the host, whatever functions of the mod it has reached: those that went well don't make up for one that
// failed. Too many errors end the mod.
void THost::Count(TMod &Mod)
{
	const TMod::TOutcome Outcome = std::exchange(Mod.Outcome, TMod::TOutcome::None);
	if (Outcome == TMod::TOutcome::None) return;
	Mod.ErrorsInARow = Outcome == TMod::TOutcome::Good ? 0 : Mod.ErrorsInARow + 1;
	if (Outcome == TMod::TOutcome::Good) Mod.Failing = nullptr;
	if (Mod.ErrorsInARow >= MaxErrorsInARow) SwitchOff(Mod, Mod.IsModule() ? std::string_view(Mod.Mistake) : "ten errors in a row");
}

// The caller finds its place again afterwards: the call may have changed the mod's handlers, or ended all mods. Shared: the
// press, where several calls answer one.
bool THost::Call(TMod &Mod, int Handler, const TPush &Push, bool IsPress, TPressState *Shared)
{
	const TPressState Its = Shared == nullptr ? TPressState::Fresh : *Shared;
	Mod.Press = IsPress ? Its : TPressState::None;
	const double Before = Mod.PassSpent;
	const bool IsItsOwn = Mod.ErrorsInARow == 0 || Mod.IsOwn(Handler); // afterwards it may be gone
	Judged.clear();
	const std::optional<TError> Error = Invoke(Mod, Handler, Push);
	if (Abandoned) return false;
	const bool HasFailed = Error && !Mod.IsRefusal(*Error);
	if (Shared != nullptr) *Shared = Mod.Press;
	Mod.Press = TPressState::None;
	// Else the module that it called took too long, or what went well is another module's code, as that of corelib for a window.
	if (Error ? Error->Text != Judged : IsItsOwn) Judge(Mod, Error);
	if (Mod.Set == nullptr) {
		Count(Mod);
	} else {
		for (const TModuleSet::TMember &Member : Mod.Set->Members) Count(static_cast<TMod &>(*Member.Context));
	}
	const double Now = Game.Milliseconds();
	// What a mod's window makes the modules do is the mod's work, unless one of them is itself too slow.
	const double Spent = Mod.PassSpent - Before;
	if (Calling == nullptr || Spent >= TLimits{}.CallMs) Mod.Workload.Add(Now, Spent);
	++Calls;
	if (Mod.ErrorsInARow < MaxErrorsInARow && Calling == nullptr) Limit(Mod, Now);
	if (Calling == nullptr) FulfilRequests(); // else a mod waits for its window, and can't end now
	return HasFailed;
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
	TMod *Largest = nullptr;
	std::pair Most(false, 0.0); // a mod goes before any module
	for (const std::unique_ptr<TMod> &Mod : Mods) {
		if (Mod->IsOver || Mod->IsStopped) continue;
		const double Work = Mod->Workload.Sum(Now);
		Sum += Work;
		const std::pair Its(!Mod->IsModule(), Work);
		if (Work <= 0 || Mod->IsTolerated || Its <= Most) continue;
		Most = Its;
		Largest = Mod.get();
	}
	if (Largest != nullptr && Sum > AllWindowMs) SwitchOff(*Largest, "all mods together take more than half of the client's time, and this one the most of it");
}

void THost::DeliverPresses()
{
	for (std::size_t Index = 0; Index < Presses.size();) {
		// The action before may have ended the game.
		if (!Game.InGame() && (Session != TSession::Outside || !Game.HasWindow())) {
			Presses.clear();
			return;
		}
		const TPress Press = Presses[Index];
		TMod *Mod = Press.Mod;
		const bool IsModules = Mod == nullptr || Mod->IsModule();
		const bool IsStopped = Mod != nullptr && Mod->IsStopped;
		const TMod::THandler *Handler = Mod == nullptr || Mod->IsOver || IsStopped ? nullptr : Mod->FindHandler(Press.Connection);
		if (Handler == nullptr && IsModules) { // another module may have the key now
			for (const std::unique_ptr<TMod> &Other : Mods) {
				if (!Other->IsModule() || !Other->HasKeys()) continue;
				Mod = Other.get();
				Handler = Mod->FindKey(Press.Code);
				if (Handler != nullptr) break;
			}
		}
		if (Handler == nullptr) {
			// The next set may have the key of a module that is stopped.
			if (IsModules && !RunOwnKey(Press.Code) && IsStopped)
				++Index;
			else
				Presses.erase(Presses.begin() + static_cast<std::ptrdiff_t>(Index));
			continue;
		}
		if (!MayCall(*Mod)) {
			++Index;
			continue;
		}
		Presses.erase(Presses.begin() + static_cast<std::ptrdiff_t>(Index));
		if (Handler->Key == TMod::NextKey) {
			const int Reference = Handler->Reference; // let go of after the call
			Mod->Disconnect(Handler->Number);
			(void)Call(*Mod, Reference, [Name = Press.Code == platform::KeyCodeReturn ? std::string("Return") : KeyText(Press.Code)](lua_State *L) { return lua_pushlstring(L, Name.data(), Name.size()), 1; }, true);
			continue;
		}
		TPressState State = TPressState::Fresh;
		const bool HasFailed = Call(*Mod, Handler->Reference, [](lua_State *) { return 0; }, true, &State);
		// What it has done isn't done again.
		if (HasFailed && IsModules && State == TPressState::Fresh) RunOwnKey(Press.Code);
	}
}

THost::TMod *THost::OwnerOf(int Hook) const
{
	const auto Found = std::ranges::find_if(Mods, [Hook](const std::unique_ptr<TMod> &Mod) { return !Mod->IsOver && !Mod->IsStopped && Mod->HasHook(Hook); });
	return Found == Mods.end() ? nullptr : Found->get();
}

void THost::Answer(int Hook, std::optional<TTarget> Target) noexcept
{
	if (Hook == 0 || Abandoned || Answers.size() >= MaxPresses) return;
	try {
		if (OwnerOf(Hook) != nullptr) Answers.push_back({Hook, Target ? std::make_shared<const TTarget>(std::move(*Target)) : nullptr});
	} catch (...) {
		// No memory: the player clicks again.
	}
}

// Each is a press of its own. Where the entry, the button or the mod is gone since, nothing happens.
void THost::DeliverAnswers()
{
	for (std::size_t Index = 0; Index < Answers.size();) {
		if (Session == TSession::Inside && !Game.InGame()) return Answers.clear();
		TMod *const Mod = OwnerOf(Answers[Index].Hook);
		if (Mod != nullptr && !MayCall(*Mod)) {
			++Index;
			continue;
		}
		const TAnswer Its = std::move(Answers[Index]);
		Answers.erase(Answers.begin() + static_cast<std::ptrdiff_t>(Index));
		const std::optional<int> Handler = Mod == nullptr ? std::nullopt : Mod->TakeHook(Its.Hook);
		if (Handler) Call(*Mod, *Handler, [Target = Its.Target](lua_State *L) { return Target == nullptr ? 0 : (PushView(L, *Target), 1); }, true);
	}
}

void THost::FindButtonChanges(TMod &Mod)
{
	if (!Mod.Watches(Events().Buttons) || std::exchange(Mod.SeenButtons, ButtonsVersion) == ButtonsVersion) return;
	Mod.Queue(Events().Buttons, [](lua_State *) { return 0; });
}

std::vector<TModEntry> THost::MenuEntries(std::string_view Menu)
{
	std::vector<TModEntry> All;
	if (Abandoned) return All;
	try {
		for (const std::unique_ptr<TMod> &Mod : Mods)
			for (const TMod::THook &Its : Mod->Hooks)
				if (Its.Menu == Menu && !Mod->IsOver && !Mod->IsStopped && All.size() < MaxMenuEntries) All.push_back({Its.Hook, text::Utf8ToCp1252(Its.Text), text::Utf8ToCp1252(Mod->ModName)});
	} catch (...) {
		// No memory: the client's own are enough.
	}
	return All;
}

const std::vector<TMark> &THost::Marks()
{
	if (!HaveMarksChanged || Abandoned) return AllMarks;
	try {
		AllMarks.clear();
		for (const std::unique_ptr<TMod> &Mod : Mods) {
			if (Mod->IsOver || Mod->IsStopped) continue;
			for (const TMark &Its : Mod->Marked) {
				AllMarks.push_back(Its);
				AllMarks.back().Look.Text = text::Utf8ToCp1252(Its.Look.Text);
			}
		}
		HaveMarksChanged = false;
		++LastMarks;
	} catch (...) {
		// No memory: the next picture tries again.
	}
	return AllMarks;
}

std::optional<TJson> THost::SettingsOf(const std::string &Id)
{
	if (Abandoned) return std::nullopt;
	try {
		const TMod *const Mod = Find(Id);
		return Mod == nullptr || Mod->IsOver || !Mod->HasSettings() ? std::nullopt : std::optional(Mod->DescribeSettings());
	} catch (...) {
		return std::nullopt;
	}
}

std::string THost::ChangeSettings(const std::string &Id, const TJson &Values)
{
	if (Abandoned) return {};
	try {
		TMod *const Mod = Find(Id);
		return Mod == nullptr || Mod->IsOver ? std::string("The mod doesn't run any more.") : Mod->ChangeSettings(Values);
	} catch (...) {
		return "The client has no memory for it.";
	}
}

// The client's own action, for a key that a module took and did nothing with. False: the client has none.
bool THost::RunOwnKey(int Code)
{
	return !Abandoned && !IsClosed && Session != TSession::Left && Game.HasWindow() && Game.RunOwnKey(Code);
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
		} else if (Event.Kind != TWindowEvent::TKind::Action || WindowEvents.size() < MaxActions) {
			WindowEvents.push_back(std::move(Event));
		}
	}
}

// Each mod gets its own in their order. Those of a window that was closed since are dropped.
void THost::DeliverWindowEvents()
{
	std::vector<const TMod *> Waiting;
	for (std::size_t Index = 0; Index < WindowEvents.size();) {
		if (Session == TSession::Inside && !Game.InGame()) {
			WindowEvents.clear();
			return;
		}
		TMod *Mod = nullptr;
		TMod::TWindow *Window = nullptr;
		for (const std::unique_ptr<TMod> &Other : Mods) {
			if (Other->IsOver) continue;
			Window = Other->FindShown(WindowEvents[Index].Window);
			if (Window == nullptr && !Other->HasMenu(WindowEvents[Index].Window)) continue;
			Mod = Other.get();
			break;
		}
		const bool IsClosing = WindowEvents[Index].Kind == TWindowEvent::TKind::Closed;
		if (Mod != nullptr && (std::ranges::contains(Waiting, Mod) || (!IsClosing && !MayCall(*Mod)))) {
			Waiting.push_back(Mod);
			++Index;
			continue;
		}
		const TWindowEvent Event = std::move(WindowEvents[Index]);
		WindowEvents.erase(WindowEvents.begin() + static_cast<std::ptrdiff_t>(Index));
		if (Mod == nullptr) continue;
		if (Window == nullptr) {
			if (const std::optional<int> Handler = Mod->EndMenu(Event.Window, Event.Choice))
				Call(*Mod, *Handler, [](lua_State *) { return 0; }, true); // the click in the menu is a press of its own
			else
				Mod->Release();
			continue;
		}
		if (IsClosing) {
			Window->Shown.reset();
			if (!Window->Replaces.empty() && Set != nullptr) Set->Parts.CloseReplaced(Window->Replaces);
			Mod->Queue(Events().WindowClosed, [](lua_State *) { return 0; }, false, Window->Number);
			continue;
		}
		const bool IsPress = Event.Action.IsPress;
		if (IsNewPress(Event.Action)) Mod->LastClick = TPressState::Fresh;
		if (const auto Action = std::ranges::find(Window->Actions, Event.Action.Name, &std::pair<std::string, int>::first); Action != Window->Actions.end())
			Call(*Mod, Action->second, [&Event](lua_State *L) { return PushArguments(L, Event.Action); }, IsPress, IsPress ? &Mod->LastClick : nullptr);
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
			const TMakingRoom Scope(TMod::IsOfParts(Event) ? Mod.Set.get() : nullptr, Event.IsNpcTradeOver);
			Call(Mod, Handler->Reference, Event.Push, false);
		} else {
			if (Event.IsLine) --Mod.PendingLines;
			Mod.Pending.pop_front();
		}
	}
}

// Leaving waits for nobody: who takes too long for one pass doesn't hear the rest.
void THost::TellOfLost(TMod &Mod)
{
	if (Abandoned || Mod.IsOver || Mod.IsStopped) return;
	const auto IsLost = [&Mod](const TMod::TPending &Its) { return Its.Event == &Events().Leave && Mod.NextHandler(Its) != nullptr; };
	if (std::ranges::any_of(Mod.Pending, IsLost)) Print(Mod.ModName, "took too long when you left the game: the rest of its game.onLeave did not run", true);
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

// Whoever has changed them, also outside the game.
void THost::FindOptionChanges(TMod &Mod)
{
	if (!Mod.Watches(Events().OptionChange)) return;
	for (std::size_t Index = 0; Index < Mod.SeenOptions.size(); ++Index) {
		const std::string_view Name = Word(OptionWords, Index);
		const bool Now = Game.Option(Name);
		if (Now == Mod.SeenOptions[Index]) continue;
		Mod.Queue(Events().OptionChange, Arguments(std::string(Name), Now));
		Mod.SeenOptions[Index] = Now;
	}
}

void THost::FindBlink(TMod &Mod)
{
	if (!Mod.Watches(Events().Blink)) return;
	const bool IsOn = Game.BlinkState();
	if (IsOn == Mod.SeenBlink) return;
	Mod.Queue(Events().Blink, Arguments(IsOn));
	Mod.SeenBlink = IsOn;
}

void THost::FindOpenChanges(TMod &Mod)
{
	if (!Mod.Watches(Events().OpenChange)) return;
	for (std::size_t Index = 0; Index < Mod.SeenOpen.size(); ++Index) {
		const std::string_view Name = Word(ToggleWords, Index);
		const bool Now = Mod.Set->Parts.IsOpen(Name);
		if (Now == Mod.SeenOpen[Index]) continue;
		Mod.Queue(Events().OpenChange, Arguments(std::string(Name), Now));
		Mod.SeenOpen[Index] = Now;
	}
}

void THost::FindChatChanges(TMod &Mod, TSight &Sight)
{
	const TEvents &All = Events();
	if (Mod.Watches(All.ChatChange) && !AreSame(Mod.SeenChats, Sight.Chats())) {
		TChatsView Now = Sight.Chats(); // first what can fail
		Mod.Queue(All.ChatChange, Arguments());
		std::swap(Mod.SeenChats, Now);
	}
	if (Mod.Watches(All.Hotkey) && Mod.SeenHotkey != Sight.Chats().Hotkey.Number) {
		const THotkeyLine &Its = Sight.Chats().Hotkey;
		if (Its.Number != 0) Mod.Queue(All.Hotkey, Arguments(Its.Sent));
		Mod.SeenHotkey = Its.Number;
	}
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
		if (Mod.Watches(All.ListChange)) {
			TList<TCreatureView> &Seen = Mod.SeenCreatures[&All.ListChange];
			if (Seen == nullptr || Mod.SeenOrder != Sight.Opponents() || !IsSame(Seen, Sight.Creatures())) {
				std::vector<std::uint32_t> Order = Sight.Opponents();
				Mod.Queue(All.ListChange, Arguments());
				Mod.SeenOrder.swap(Order);
				Seen = Sight.Creatures();
			}
		}
		const auto Whole = [&Mod](const TApiEntry &Event, auto &Seen, const auto &Its) {
			if (Seen == Its) return;
			auto Now = Its; // first what can fail
			Mod.Queue(Event, Arguments());
			std::swap(Seen, Now);
		};
		if (Mod.Watches(All.VipChange)) Whole(All.VipChange, Mod.SeenVips, Sight.Vips());
		if (Mod.Watches(All.TradeChange)) Whole(All.TradeChange, Mod.SeenTrade, Sight.Trade());
		if (Mod.Watches(All.NpcTradeChange)) Whole(All.NpcTradeChange, Mod.SeenNpcTrade, Sight.NpcTrade());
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

// ---- The client's modules ----

// The first set, and a new one where the files, the player's choice or the version have changed, or where the running one
// failed. Never while code of a module runs.
void THost::PrepareModules()
{
	if (!Parts.MakeScreen || IsClosed) return;
	const double Now = Game.Milliseconds();
	try {
		IsDeveloper = Settings.Developer();
		if (Shelf == nullptr) {
			auto Made = std::make_unique<TModuleShelf>(Folders.Modules, Parts.Own);
			Made->Open(Settings.OwnModulesOnly());
			Shelf = std::move(Made);
			Wish = TModuleShelf::TWhy::Asked;
			if (const auto Own = StyleOf({}); Own && UseStyle(*Own).empty()) Style = *Own;
		} else if (Now >= NextModuleLook) {
			LookAtModules();
		}
		if (HasLostStyle) TakeStyleBack();
		if (Fault) {
			Wish = TModuleShelf::TWhy::Failed;
		} else if (Wish == TModuleShelf::TWhy::Failed || (!Wish && Game.Version() != ModulesVersion)) { // the set that failed is gone, but its start was not finished
			Wish = TModuleShelf::TWhy::Asked;
		}
		const bool IsRetry = !Wish && NextRepair && Now >= *NextRepair;
		if (IsRetry) Wish = TModuleShelf::TWhy::Asked;
		if (!Wish || Now < NextStart) return;
		if (IsRetry) LastRepair = Now; // a screen that fails again at once ends again
		if (!StartModules(*Wish, IsRetry)) {
			NextStart = Now + LookMs;
			return;
		}
		if (Abandoned) return;
		Wish.reset();
		Fault.reset();
		if (std::exchange(HasLostParts, false)) { // no memory: the client doesn't know all that the set wants
			Wish = TModuleShelf::TWhy::Asked;
			NextStart = Now + RetryMs;
		}
	} catch (...) {
		// No memory, or the game or Patella.ini can't be read. What runs goes on.
		DropNewcomers();
		NextStart = Now + RetryMs;
	}
	FulfilRequests(); // of the new set's handlers
}

void THost::LookAtModules()
{
	const double Now = Game.Milliseconds();
	NextModuleLook = Now + LookMs; // also when the look fails
	const TModuleShelf::TNews News = Shelf->Look();
	const double Ended = Game.Milliseconds();
	NextModuleLook = (std::max)(NextModuleLook, Ended + LookShare * (Ended - Now));
	Tell(Shelf->TakeLocked());
	if (News == TModuleShelf::TNews::Files) Wish = TModuleShelf::TWhy::Saved;
	if (News != TModuleShelf::TNews::Styles || Wish || Set == nullptr) return;
	Wish = TModuleShelf::TWhy::Saved; // unless this comes to its end: without memory a new set takes the styles
	std::vector<std::string> Problems;
	const std::expected<std::string, std::string> Its = StyleOf(Shelf->Running());
	std::string Wrong = Its ? UseStyle(*Its) : Its.error();
	if (!Wrong.empty()) {
		Problems.push_back(std::move(Wrong));
	} else if (Problems = Set->Screen->Restyle(); !Problems.empty()) {
		(void)UseStyle(Style);
	} else if (Style != *Its) {
		Style = *Its;
		RestyleWindows();
	}
	for (const std::string &Id : Shelf->HaveNewStyles())
		for (const std::string &One : Windows.Restyle("@" + Id))
			if (std::string Problem = TModuleSet::FileName(Id, One); std::ranges::find(Problems, Problem) == Problems.end()) Problems.push_back(std::move(Problem));
	std::vector<TModuleShelf::TLine> Told;
	Shelf->Restyled(Problems, Told);
	Wish.reset();
	Tell(Told);
}

// False: it must wait. IsRetry: of what has failed before, without telling the same again.
bool THost::StartModules(TModuleShelf::TWhy Why, bool IsRetry)
{
	const bool IsSoonAfter = Why == TModuleShelf::TWhy::Failed && LastRepair && Game.Milliseconds() - *LastRepair < RepairMs;
	if (!IsRetry && !IsSoonAfter) LastEnd.clear();
	if (Session == TSession::Inside) NoteLogin();
	ModulesVersion = Game.Version();
	const bool HasRunning = Set != nullptr && Why != TModuleShelf::TWhy::Failed;
	if (!Shelf->Begin(Why)) {
		if (!std::exchange(ToldOfFolder, true)) Print("modules", "the folder modules can't be read: those that run go on until it can", true);
		return false;
	}
	ToldOfFolder = false;
	if (Why == TModuleShelf::TWhy::Failed && Shelf->HasNewer() && Shelf->Begin(TModuleShelf::TWhy::Saved)) Why = TModuleShelf::TWhy::Saved; // the player may have mended it already
	Tell(Shelf->TakeLocked());
	std::vector<TModuleShelf::TLine> Told;
	try {
		if (Why == TModuleShelf::TWhy::Failed && !RepairModules(*Fault, Told)) {
			Tell(Told);
			return true;
		}
		while (true) {
			TModulePlan Plan = Shelf->Plan();
			const std::optional<TModuleFault> Wrong = Plan.Fault ? Plan.Fault : TryModules(Plan);
			if (Abandoned) return true;
			if (!Wrong) {
				TakeOver(std::move(Plan));
				Tell(Told);
				return true;
			}
			if (Wrong->IsNoMemory) throw std::bad_alloc();
			const TModuleShelf::TAnswer Answer = Shelf->Blame(*Wrong, Plan, HasRunning, Told);
			if (Answer == TModuleShelf::TAnswer::Again) {
				DropNewcomers();
				continue;
			}
			// The old ones run on, or none. What the last ones showed may help to find the mistake.
			std::vector<THeldLine> Its = std::move(Held);
			DropNewcomers();
			Held = std::move(Its);
			if (IsRetry && Answer == TModuleShelf::TAnswer::Nothing && LastEnd == Wrong->Text) Held.clear();
			ShowHeld();
			if (Answer == TModuleShelf::TAnswer::Nothing) GiveUp(*Wrong, Told);
			Tell(Told);
			return true;
		}
	} catch (...) {
		Shelf->Cancel();
		throw;
	}
}

// No module runs, until something changes or a later try does better. By value: EndModules ends Fault. What can fail comes first.
void THost::GiveUp(TModuleFault Its, std::vector<TModuleShelf::TLine> &Told)
{
	const double Next = Game.Milliseconds() + RepairMs;
	std::string Text = std::format("no module runs: {}", Its.Text);
	if (LastEnd != Its.Text) Told.push_back({"modules", Text, std::move(Its.Stack)});
	EndModules();
	GiveParts();
	Shelf->End(std::move(Text));
	LastEnd = std::move(Its.Text);
	NextRepair = Next;
}

// False: no new set is needed, or none is of use.
bool THost::RepairModules(const TModuleFault &Its, std::vector<TModuleShelf::TLine> &Told)
{
	if (Shelf->Blame(Its, Shelf->Running(), false, Told) == TModuleShelf::TAnswer::Again) return true;
	// The client's own.
	if (!Its.Owner.empty()) {
		if (Shelf->LeaveOut(Its.Owner, Its.Text, Told)) return true;
		TMod *Mod = Find("@" + Its.Owner);
		if (Mod == nullptr) return true;
		std::string Note = std::format("runs with errors: {}", Its.Text.starts_with(Its.Owner + "/") ? Its.Text.substr(Its.Owner.size() + 1) : Its.Text);
		Told.push_back({Its.Owner, Note, {}});
		Shelf->SetError(Its.Owner, std::move(Note));
		Mod->IsTolerated = true;
		Mod->IsStopped = false;
		return false;
	}
	const double Now = Game.Milliseconds();
	if (!LastRepair || Now - *LastRepair > RepairMs) {
		LastRepair = Now;
		Told.push_back({"modules", std::format("start again: {}", Its.Text), {}});
		return true;
	}
	GiveUp(Its, Told);
	return false;
}

// Of the set that starts.
TModuleFault THost::FaultOf(const std::string &Owner, std::string Text, std::vector<std::string> Stack) const
{
	// An error in Luau says where the file was asked for. What is wrong is in the file.
	const std::string &Layout = NewSet == nullptr ? std::string() : NewSet->LayoutProblem;
	if (!Layout.empty() && Text.contains(std::string_view(Layout).substr(0, 100))) Text = Layout;
	return {{}, Owner, std::move(Text), std::move(Stack), false};
}

// Starts the plan's modules beside those that run. Nothing: they are in Newcomers and may take over. Else what went wrong.
std::optional<TModuleFault> THost::TryModules(const TModulePlan &Plan)
{
	std::string Owner;
	const auto Failure = [&](std::string Text, std::vector<std::string> Stack = {}) { return FaultOf(Owner, std::move(Text), std::move(Stack)); };

	try {
		std::expected<std::string, std::string> Styles = StyleOf(Plan);
		std::string Wrong = Styles ? UseStyle(*Styles) : Styles.error();
		if (!Wrong.empty()) {
			Owner = StyleModule;
			return Failure(std::move(Wrong));
		}
		NewStyle = std::move(*Styles);
		if (Plan.Modules.empty()) return std::nullopt; // the client has none of its own
		std::expected<std::unique_ptr<ui::IScreen>, std::string> Screen = Parts.MakeScreen();
		if (!Screen) return Failure(Screen.error());
		if (Book.Size) (*Screen)->SetSize(Book.Size->Width, Book.Size->Height);
		NewSet = std::make_shared<TModuleSet>(DeepStack, std::move(*Screen), Plan);
		NewSet->Parts.StartWith(Book);
		TMod::Prepare(*NewSet);
		for (std::size_t Index = 0; Index < Plan.Modules.size(); ++Index) {
			Newcomers.push_back(std::make_unique<TMod>(*this, Plan.Modules[Index], NewSet));
			NewSet->Members[Index].Context = Newcomers.back().get();
		}
		for (const std::unique_ptr<TMod> &Mod : Newcomers) {
			Owner = Mod->PlainId();
			TError Error;
			{
				const TCalling Scope(Calling, *Mod);
				Error = Mod->Load();
			}
			if (Abandoned) return std::nullopt;
			if (!Error.Text.empty()) return Failure(std::move(Error.Text), std::move(Error.Stack));
		}
		if (Session == TSession::Inside && Game.InGame() && !IsOtherLogin()) {
			NewSet->IsInside = true;
			for (const std::unique_ptr<TMod> &Mod : Newcomers) Mod->BeginGame();
			for (const std::unique_ptr<TMod> &Mod : Newcomers) {
				Owner = Mod->PlainId();
				TMod::TPending Event{&Events().Enter, [](lua_State *) { return 0; }, 0, INT_MAX, false};
				// One that takes too long for one pass goes on in the next.
				while (const TMod::THandler *Handler = Mod->NextHandler(Event)) {
					if (Mod->PassSpent >= PassMs) {
						Mod->Pending.push_front(std::move(Event));
						break;
					}
					Event.From = Handler->Number + 1;
					const std::optional<TError> Error = Invoke(*Mod, Handler->Reference, Event.Push);
					if (Abandoned) return std::nullopt;
					if (Error) return Failure(Error->Text, Error->Stack);
				}
			}
		}
		Owner.clear();
		if (std::optional<TModuleFault> Its = LayOut()) return Abandoned ? std::nullopt : std::move(Its);
		if (Abandoned) return std::nullopt;
		// Without a map nobody can play, and without the start screen nobody gets there. The modules that make them have them from the
		// start, also while the other one is shown.
		constexpr struct {
			std::string_view Module, Part, Problem;
		} Needed[] = {{ScreenModule, "map", "the screen has no <map/>"}, {StartModule, "start", "the start screen has no <part name=\"start\"/>"}};
		for (const auto &One : Needed) {
			const auto Other = Plan.Replaced.find(One.Module);
			Owner = Other == Plan.Replaced.end() ? std::string(One.Module) : Other->second;
			if (Plan.Find(Owner) != nullptr && !NewSet->Screen->HasPart(One.Part)) return Failure(std::string(One.Problem));
		}
		if (const std::string Kind = UnclaimedDialog(Plan, Owner); !Kind.empty()) return Failure(std::format("shows no dialog \"{}\"", Kind));
		return std::nullopt;
	} catch (const std::bad_alloc &) {
		TModuleFault Its;
		Its.IsNoMemory = true;
		return Its;
	} catch (...) {
		return Failure(CaughtText());
	}
}

void THost::DropNewcomers() noexcept
{
	NewScreenEvents.clear();
	Newcomers.clear();
	NewSet.reset();
	Held.clear();
	HasLostStyle = true;
	try {
		TakeStyleBack();
	} catch (...) {
		// No memory: the next pass tries again.
	}
}

// Of the set that runs, after another one was tried.
void THost::TakeStyleBack()
{
	(void)UseStyle(Style);
	HasLostStyle = false;
}

// corelib's, or the client's copy of it where no corelib is to run. The error names the file.
std::expected<std::string, std::string> THost::StyleOf(const TModulePlan &Plan) const
{
	const TModule *const Its = Plan.Find(StyleModule);
	const std::shared_ptr<IPackageFiles> Files = Its != nullptr ? Its->Files : OwnPackageFiles(StyleModule, Parts.Own);
	std::expected<std::string, std::string> Text = Files->Read(ui::BaseStyleFile.substr(StyleModule.size() + 1), 1);
	if (!Text && Its != nullptr && Parts.SetBaseStyle) return std::unexpected(std::format("{}: {}", ui::BaseStyleFile, Text.error()));
	return Text.value_or("");
}

// Not empty: what is wrong with it, and what was there stays.
std::string THost::UseStyle(const std::string &Text)
{
	if (!Parts.SetBaseStyle || Text == UsedStyle) return {};
	std::string Its = Text;
	std::string Problem = Parts.SetBaseStyle(Text);
	if (Problem.empty()) UsedStyle = std::move(Its);
	return Problem;
}

// After a change of Style.
void THost::RestyleWindows() noexcept
{
	try {
		for (const std::unique_ptr<TMod> &Mod : Mods) {
			if (Mod->IsOver) continue;
			for (const std::string &Problem : Windows.Restyle(Mod->Package.Id)) Print(Mod->ModName, Problem, true);
		}
	} catch (...) {
		// No memory: the open windows keep their look.
	}
}

void THost::ShowHeld()
{
	const std::vector<THeldLine> Its = std::exchange(Held, {});
	for (const THeldLine &Line : Its) Tell(Line.Text, Line.IsError, Line.InChat);
}

// The newcomers' turn. First what can fail; from then on the old ones are over.
void THost::TakeOver(TModulePlan Plan)
{
	Mods.reserve(Mods.size() + Newcomers.size());
	Shelf->Accept(std::move(Plan));
	for (const std::unique_ptr<TMod> &Mod : Newcomers) {
		try {
			Mod->TakeValues();
		} catch (...) {
			// No memory for the texts. The values are there.
		}
		Mod->PassSpent = 0;
	}
	EndModules();
	NextRepair.reset();
	Set = std::move(NewSet);
	ScreenEvents = std::move(NewScreenEvents);
	NewScreenEvents.clear();
	Mods.insert(Mods.begin(), std::make_move_iterator(Newcomers.begin()), std::make_move_iterator(Newcomers.end()));
	Newcomers.clear();
	if (Set != nullptr) Set->IsStarting = false;
	for (const std::unique_ptr<TMod> &Mod : Mods)
		if (Mod->Set != nullptr && Mod->Set == Set) Mod->TakeKeysFromMods();
	if (Style != NewStyle) {
		Style.swap(NewStyle);
		RestyleWindows();
	}
	GiveParts();
	ShowHeld();
	for (const std::unique_ptr<TMod> &Mod : Mods)
		if (Mod->Set != nullptr && Mod->Set == Set) Mod->OpenWanted();
}

std::size_t THost::Machines() const
{
	std::set<const TMachine *> Different; // the modules of a set have one together
	for (const auto *All : {&Mods, &Newcomers})
		for (const std::unique_ptr<TMod> &Mod : *All) Different.insert(&Mod->Machine);
	return Different.size();
}

// Of all modules that run. Their machine and screen go at the end of the pass, so nothing here may leave Set behind.
void THost::EndModules() noexcept
{
	const std::shared_ptr<TModuleSet> Its = std::exchange(Set, nullptr);
	for (const std::unique_ptr<TMod> &Mod : Mods)
		if (Mod->IsModule()) Finish(*Mod);
	if (Its != nullptr && Parts.Client != nullptr) Parts.Client->SetScreen(nullptr);
	Fault.reset();
	ScreenEvents.clear();
	LastClick.reset();
}

// Before anything else of the game reaches them.
void THost::EnterGame()
{
	const std::shared_ptr<TModuleSet> Its = Set;
	if (Its == nullptr || Its->IsInside) return;
	const auto Read = [this](const auto &Job) {
		try {
			Job();
			return true;
		} catch (...) {
			if (!std::exchange(ToldOfGame, true)) Print("Mods", std::format("the game could not be read: {}", CaughtText()), true);
			return false;
		}
	};
	if (!Read([this] { NoteLogin(); })) return; // the next pass tries again
	TellParts(true);
	if (Abandoned || Set != Its || Session != TSession::Inside) return;
	Its->IsInside = true;
	AllLeft = NoLimit;
	for (const TModuleSet::TMember &Member : Its->Members) {
		TMod &Mod = static_cast<TMod &>(*Member.Context);
		(void)Read([&Mod] { Mod.BeginGame(); });
		Mod.PassSpent = 0;
		if (Mod.Watches(Events().Enter)) Mod.Queue(Events().Enter, [](lua_State *) { return 0; });
	}
	for (const TModuleSet::TMember &Member : Its->Members) {
		if (Abandoned || !Its->IsInside) return; // a handler ended it
		DeliverEvents(static_cast<TMod &>(*Member.Context));
	}
}

void THost::LeaveGame()
{
	const std::shared_ptr<TModuleSet> Its = Set;
	if (Its == nullptr || !Its->IsInside || std::exchange(Its->IsLeaving, true)) return;
	if (Book.WindowNumber() == LastWindow) WindowSince = -LoginMs; // the client may keep it: there was a game in it
	AllLeft = NoLimit;
	for (const TModuleSet::TMember &Member : Its->Members) {
		TMod &Mod = static_cast<TMod &>(*Member.Context);
		try {
			Mod.PassSpent = 0;
			Mod.CloseMenus();
			Mod.DropGameEvents();
			if (Mod.Watches(Events().Leave)) Mod.Queue(Events().Leave, [](lua_State *) { return 0; });
			DeliverEvents(Mod);
			TellOfLost(Mod);
		} catch (...) {
			// The rest of its onLeave is lost.
		}
		if (Abandoned) return;
	}
	Its->IsInside = Its->IsLeaving = false;
	for (const TModuleSet::TMember &Member : Its->Members) {
		TMod &Mod = static_cast<TMod &>(*Member.Context);
		try {
			if (!Mod.IsOver) Mod.EndGame();
		} catch (...) {
			// No memory. Its values are saved by then, or wait.
		}
	}
}

void THost::TakeScreenEvents(TModuleSet &From, std::deque<TScreenEvent> &To)
{
	for (ui::TNodeEvent &Its : From.Screen->TakeNodeEvents()) {
		const auto Event = std::make_shared<const ui::TNodeEvent>(std::move(Its));
		if (IsNewPress(Event->Action) || LastClick == nullptr) LastClick = std::make_shared<TPressState>(TPressState::Fresh);
		const auto Add = [&](TMod &Mod, int Handler) {
			if (To.size() < MaxScreenEvents) To.push_back({&Mod, Handler, Event, LastClick});
		};
		for (const TModuleSet::TMember &Member : From.Members) {
			TMod &Mod = static_cast<TMod &>(*Member.Context);
			if (!Event->Action.Name.empty()) {
				if (std::ranges::contains(Mod.Loads, Event->Node, &TMod::TLoaded::Node)) Add(Mod, 0);
				continue;
			}
			for (const TMod::TNodeHandler &Handler : Mod.NodeHandlers)
				if (Handler.Node == Event->Node && Handler.Kind == Event->Kind) Add(Mod, Handler.Number);
		}
	}
}

// Each module gets its own in their order, and waits for the next pass when it has worked enough in this one. New sizes come while
// it settles, all else once in a pass.
void THost::DeliverScreenEvents(TOnly Only)
{
	for (std::size_t Index = 0; Index < ScreenEvents.size();) {
		if (Session == TSession::Inside && !Game.InGame()) return ScreenEvents.clear();
		if (IsOfSize(*ScreenEvents[Index].Event) != (Only == TOnly::Sizes) || !MayCall(*ScreenEvents[Index].Mod)) {
			++Index;
			continue;
		}
		const TScreenEvent Its = std::move(ScreenEvents[Index]);
		ScreenEvents.erase(ScreenEvents.begin() + static_cast<std::ptrdiff_t>(Index));
		const std::optional<int> Function = Its.Mod->FunctionFor(Its); // it may be gone since
		if (!Function) continue;
		const bool IsPress = Its.Event->Action.IsPress;
		const TMakingRoom Scope(Only == TOnly::Sizes ? Its.Mod->Set.get() : nullptr);
		Call(*Its.Mod, *Function, PushOf(Its), IsPress, IsPress ? Its.Press.get() : nullptr);
	}
}

THost::TPush THost::PushOf(const TScreenEvent &Its)
{
	return [Shared = Its.Event, IsAction = Its.Handler == 0](lua_State *L) {
		const ui::TNodeEvent &Event = *Shared;
		if (IsAction) return PushArguments(L, Event.Action);
		lua_createtable(L, 0, 6);
		lua_pushinteger(L, Event.MouseX);
		lua_rawsetfield(L, -2, "x");
		lua_pushinteger(L, Event.MouseY);
		lua_rawsetfield(L, -2, "y");
		for (const auto &[Name, IsHeld] : {std::pair("shift", Event.Held.Shift), std::pair("alt", Event.Held.Alt), std::pair("control", Event.Held.Control)}) {
			lua_pushboolean(L, IsHeld ? 1 : 0);
			lua_rawsetfield(L, -2, Name);
		}
		if (!Event.Action.Arguments.empty()) {
			PushValue(L, Event.Action.Arguments.front());
			lua_rawsetfield(L, -2, "value");
		}
		if (Event.Action.Arguments.size() > 1) { // the event "key"
			PushValue(L, Event.Action.Arguments[1]);
			lua_rawsetfield(L, -2, "text");
		}
		return 1;
	};
}

void THost::UpdateScreen()
{
	if (Set == nullptr) return;
	std::string Problem = Set->Screen->Update();
	for (const std::string &Message : Set->Screen->TakeMessages()) {
		const std::string Id = Message.substr(0, (std::min)(Message.find('/'), Message.size()));
		const TMod *Its = Find("@" + Id);
		Print(Its == nullptr ? "modules" : Its->ModName, Message, true);
	}
	if (!Problem.empty() && !Fault) Fault = TModuleFault{{}, {}, std::move(Problem), {}, false};
}

// ---- What the client asks ----

THost::TPush THost::PushOfDialog(const TDialogView &View) const
{
	std::map<std::string, TJson> Its{{"number", {static_cast<double>(View.State.Number)}}, {"kind", {View.Kind}}, {"values", View.Values}};
	if (KeptOf.Number == View.State.Number) Its.insert_or_assign("kept", KeptValues);
	return [Value = std::make_shared<const TJson>(TJson{std::move(Its)})](lua_State *L) { return PushValue(L, *Value), 1; };
}

// Its Owner is the module that has to.
std::string THost::UnclaimedDialog(const TModulePlan &Plan, std::string &Owner) const
{
	for (const TDialogKind &Kind : DialogKinds) {
		if (NewSet->Dialogs.Find(Kind.Name) != nullptr) continue;
		const auto Other = Plan.Replaced.find(Kind.Module);
		Owner = Other == Plan.Replaced.end() ? std::string(Kind.Module) : Other->second;
		if (Plan.Find(Owner) != nullptr) return std::string(Kind.Name);
	}
	return {};
}

// No question stays without a window: a module that fails to show one is at fault at once, and the next set hears of it again.
void THost::TellDialog()
{
	const std::shared_ptr<TModuleSet> Its = Set;
	if (Its == nullptr || Fault) return;
	struct TScope { // the player waits for it, whatever else goes on
		explicit TScope(double &InLeft) : Left(InLeft), Before(std::exchange(InLeft, NoLimit)) {}
		~TScope() { Left = Before; }
		TScope(const TScope &) = delete;
		TScope &operator=(const TScope &) = delete;
		double &Left;
		const double Before;
	};
	const TScope Scope(AllLeft);
	TSetDialogs &Dialogs = Its->Dialogs;
	const TDialogState Now = Game.DialogState();
	if (Now.Number != KeptOf.Number) {
		KeptOf = {};
		KeptValues = {};
	}
	if (Dialogs.Told.Number != 0 && Dialogs.Told.Number != Now.Number) {
		const TSetDialogs::TClaim *const Claim = Dialogs.Find(Dialogs.Kind);
		Dialogs.Told = {};
		(void)Its->Screen->SetFront(0);
		if (Claim != nullptr && !static_cast<const TMod *>(Claim->Owner)->IsStopped) Call(static_cast<TMod &>(*Claim->Owner), Claim->Handler, [](lua_State *L) { return lua_pushnil(L), 1; }, false);
		if (Abandoned || Set != Its) return;
	}
	if (Now.Number == 0 || Dialogs.Told == Now) return;
	const std::optional<TDialogView> View = Game.Dialog();
	const TSetDialogs::TClaim *const Claim = View ? Dialogs.Find(View->Kind) : nullptr;
	if (Claim == nullptr) return;
	TMod &Mod = static_cast<TMod &>(*Claim->Owner);
	if (!MayCall(Mod)) return;
	const bool IsNew = Dialogs.Told.Number != Now.Number;
	Dialogs.Told = Now;
	Dialogs.Kind = View->Kind;
	const std::string Id = Mod.PlainId();
	const bool HasFailed = Call(Mod, Claim->Handler, PushOfDialog(*View), false);
	if (HasFailed && IsNew) { // it may be what was kept: the next module begins with the client's own values
		KeptOf = {};
		KeptValues = {};
	}
	if (!IsNew || Abandoned || Set != Its || Fault) return;
	const TDialogKind *const Kind = std::ranges::find(DialogKinds, View->Kind, &TDialogKind::Name);
	if (HasFailed || (Kind->IsInFront && !Its->Screen->HasFront())) Fault = FaultOf(Id, std::format("doesn't show the dialog \"{}\"", View->Kind));
}

// ---- The parts ----

// What the client has opened, changed and closed since the last time. IsOwn: because of what the modules did.
void THost::TakeParts(bool IsOwn)
{
	if (Parts.Client == nullptr) return;
	Book.Take(*Parts.Client, Set != nullptr, IsOwn);
	if (std::exchange(Book.IsResized, false) && Set != nullptr) Set->Screen->SetSize(Book.Size->Width, Book.Size->Height); // a new screen is made with it
}

void THost::QueuePart(TMod &Mod, const TPartsBook::TNews &News, const char *Event)
{
	const TApiEntry &Its = FindEvent("client", Event);
	if (!Mod.Watches(Its)) return;
	if (News.Kind == TPartEvent::TKind::Closed)
		Mod.QueuePart(Its, [Name = News.Part.Name](lua_State *L) { return lua_pushlstring(L, Name.data(), Name.size()), 1; }, News);
	else
		Mod.QueuePart(Its, [View = News.Part.View](lua_State *L) { return PushView(L, *View), 1; }, News);
}

// For a claim's handler.
THost::TPush THost::PushOfClaim(bool IsOpen, const std::optional<TPartPlace> &Place, const std::string &Name)
{
	return [IsOpen, Place, Name](lua_State *L) {
		lua_pushboolean(L, IsOpen ? 1 : 0);
		if (Place)
			PushView(L, *Place);
		else
			lua_pushnil(L);
		lua_pushlstring(L, Name.data(), Name.size());
		return 3;
	};
}

// At a login the modules hear of the client's windows after onEnter. But the server may send the map or the player's values late:
// then they hear of them before, for the player to have them.
bool THost::WaitsForGame(TModuleSet &Its)
{
	const int Window = Book.WindowNumber();
	const double Now = Game.Milliseconds();
	if (std::exchange(LastWindow, Window) != Window) {
		WindowSince = Now;
		if (Window != 0) Its.KnowsParts = false;
	}
	if (Window == 0 || Its.IsInside || Session == TSession::Left) return false;
	return Now - WindowSince < LoginMs || (Game.InGame() && Game.Ready());
}

// One after the other: all modules hear of one before any hears of the next, so that each knows what the set knows. One that is
// too slow holds up the others until the next pass. IsOfEnded: only what was in a window of the game that is gone.
void THost::TellParts(bool IsOfEnded)
{
	const std::shared_ptr<TModuleSet> Its = Set;
	if (!IsOfEnded && !Its->KnowsParts) {
		TellParts(true);
		if (Abandoned || Set != Its || Book.HasNewsOfEnded()) return;
		Book.TellAll(); // not what came and went meanwhile
		Its->KnowsParts = true;
	}
	while (IsOfEnded ? Book.HasNewsOfEnded() : !Book.News.empty()) {
		if (Session == TSession::Inside && !Game.InGame()) return; // its values are none; the next pass ends it
		for (const TModuleSet::TMember &Member : Its->Members) DeliverEvents(static_cast<TMod &>(*Member.Context));
		if (Abandoned || Set != Its || Its->IsLeaving || Book.News.empty()) return;
		if (std::ranges::any_of(Its->Members, [](const TModuleSet::TMember &Member) {
				const TMod &Mod = static_cast<const TMod &>(*Member.Context);
				return !Mod.Pending.empty() && !Mod.IsOver && !Mod.IsStopped;
			})) return;
		TPartsBook::TNews &News = Book.News.front();
		if (Its->Parts.IsReplaced(News.Part.Name)) { // TellReplaced looks at what is open
			Book.News.pop_front();
			continue;
		}
		if (!News.Hearing) News.Hearing = Its->Parts.Hear(News);
		const THearing Hearing = *News.Hearing;
		if (Hearing.Owner != nullptr) {
			TMod &Mod = static_cast<TMod &>(*Hearing.Owner);
			if (!MayCall(Mod) && !Mod.IsOver && !Mod.IsStopped) return;
			const bool IsOpening = News.Kind == TPartEvent::TKind::Opened;
			const std::string Name = News.Part.Name;
			const TPush Push = PushOfClaim(IsOpening, Its->Parts.PlaceOf(*Parts.Client, Name), Name);
			Book.News.pop_front();
			bool HasFailed = false;
			{
				const TMakingRoom Scope(Its.get());
				if (MayCall(Mod)) HasFailed = Call(Mod, Hearing.Handler, Push, false);
			}
			if (HasFailed && IsOpening && !Abandoned && Set == Its) Its->Parts.OpeningFailed(Name);
			continue;
		}
		if (Hearing.Event != nullptr)
			for (; News.Queued < Its->Members.size(); ++News.Queued) QueuePart(static_cast<TMod &>(*Its->Members[News.Queued].Context), News, Hearing.Event);
		Book.News.pop_front();
	}
	for (const TModuleSet::TMember &Member : Its->Members) {
		TMod &Mod = static_cast<TMod &>(*Member.Context);
		if (!Mod.Pending.empty() && TMod::IsOfParts(Mod.Pending.front())) DeliverEvents(Mod);
	}
	if (!IsOfEnded && !Abandoned && Set == Its && !Its->IsLeaving) TellReplaced();
}

// A mod's window in place of a module's is open exactly while the client has that one open; the module's own is closed meanwhile.
void THost::TellReplaced()
{
	const std::shared_ptr<TModuleSet> Its = Set;
	const auto TellModule = [&](std::string_view Name, bool IsOpen) {
		const THearing Hearing = Its->Parts.Hear({IsOpen ? TPartEvent::TKind::Opened : TPartEvent::TKind::Closed, {std::string(Name), 0, nullptr}});
		if (Hearing.Owner == nullptr) return;
		const TMakingRoom Scope(Its.get());
		Call(static_cast<TMod &>(*Hearing.Owner), Hearing.Handler, PushOfClaim(IsOpen, Its->Parts.PlaceOf(*Parts.Client, Name), std::string(Name)), false);
	};
	for (std::size_t Index = 0; Index < WordCount(ToggleWords); ++Index) {
		const std::string_view Name = Word(ToggleWords, Index);
		const auto IsOpen = [&] { return Book.Find(Name) != nullptr; };
		// Again where its page has a mistake, which ends the mod.
		for (bool IsAgain = true; std::exchange(IsAgain, false);) {
			TMod *Mod = nullptr;
			TMod::TWindow *Window = nullptr;
			for (const std::unique_ptr<TMod> &Other : Mods)
				if (Window == nullptr && (Window = Other->FindReplacing(Name)) != nullptr) Mod = Other.get();
			if (Its->Parts.SetReplaced(Name, Window != nullptr) && IsOpen()) TellModule(Name, Window == nullptr);
			if (Abandoned || Set != Its) return;
			if (Window == nullptr || Window->Shown.has_value() == IsOpen()) continue;
			++Calls; // it changes the room, too
			if (!IsOpen()) {
				Windows.Close(*std::exchange(Window->Shown, std::nullopt));
				Mod->Queue(Events().WindowClosed, [](lua_State *) { return 0; }, false, Window->Number);
				continue;
			}
			const TWindowRefusal Refusal = Mod->ShowReplacing(*Window);
			if (!Refusal.Text.empty()) {
				SwitchOff(*Mod, Refusal.Text);
				IsAgain = true;
			} else if (!Window->Shown) {
				Its->Parts.CloseReplaced(Name); // no room
			}
		}
	}
}

// The client ends, and its window is gone already: the modules hear of that before they go.
void THost::TellLast()
{
	if (Set == nullptr) return;
	AllLeft = NoLimit;
	for (const TModuleSet::TMember &Member : Set->Members) static_cast<TMod &>(*Member.Context).PassSpent = 0;
	try {
		TakeParts();
		TellParts(true);
	} catch (...) {
		// No memory: they end without it.
	}
}

// The modules hear what is new, and the screen is laid out, until nothing changes any more or it was often enough.
void THost::SettleNow()
{
	const std::shared_ptr<TModuleSet> Its = Set;
	if (Its == nullptr) return TakeParts();
	struct TScope {
		explicit TScope(THost &InHost) : Host(InHost), Left(std::exchange(InHost.AllLeft, NoLimit)) { Host.IsSettling = true; }
		~TScope()
		{
			Host.IsSettling = false;
			Host.AllLeft = Left - (NoLimit - Host.AllLeft);
		}
		TScope(const TScope &) = delete;
		TScope &operator=(const TScope &) = delete;
		THost &Host;
		const double Left;
	};
	const TScope Scope(*this);
	for (int Round = 0; Round < MaxRounds; ++Round) {
		const unsigned Before = Calls;
		TakeParts();
		TellParts(WaitsForGame(*Its));
		if (Abandoned || Set != Its) return;
		DeliverScreenEvents(TOnly::Sizes);
		if (Abandoned || Set != Its) return;
		if (Round > 0 && Calls == Before) break;
		UpdateScreen();
		TakeParts(true); // what the places of the parts changed
		TakeScreenEvents(*Its, ScreenEvents);
	}
	// Who was too slow may still make room in the next pass. What the modules themselves change again and again keeps it from nobody.
	const bool IsWaiting = std::ranges::any_of(Book.News, &TPartsBook::TNews::NeedsRoom) || std::ranges::any_of(ScreenEvents, [this](const TScreenEvent &Event) { return IsOfSize(*Event.Event) && !MayCall(*Event.Mod); }) || std::ranges::any_of(Its->Members, [](const TModuleSet::TMember &Member) { return std::ranges::any_of(static_cast<const TMod &>(*Member.Context).Pending, &TMod::TPending::NeedsRoom); });
	if (!IsWaiting) Book.NeedsRoom = false;
}

// For a mod that asks for a window: its machine waits, and the modules have another one. The time is the mod's, but not of the
// limit for one call; and where it had enough of it in this one, the window has the room that the modules said last. False: the
// client ends.
bool THost::SettleWithin()
{
	if (IsSettling || Set == nullptr || Parts.Client == nullptr || !Parts.Client->MaySettle()) return true;
	const auto Settle = [this] {
		try {
			SettleNow();
		} catch (...) {
			// No memory. The next time goes on.
		}
	};
	if (Calling == nullptr) { // the player asks for all that the mod has
		Settle();
		return !Abandoned;
	}
	if (WithinMs >= PassMs) return true;
	const std::shared_ptr<TModuleSet> Its = Set;
	std::vector<double> Before;
	Before.reserve(Its->Members.size());
	for (const TModuleSet::TMember &Member : Its->Members) Before.push_back(static_cast<const TMod &>(*Member.Context).PassSpent);
	const double Left = AllLeft;
	const auto Started = std::chrono::steady_clock::now();
	Settle();
	const double Ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - Started).count();
	if (Abandoned) {
		Calling->Machine.EndCall();
		return false;
	}
	for (std::size_t Index = 0; Index < Before.size(); ++Index) static_cast<TMod &>(*Its->Members[Index].Context).PassSpent = Before[Index];
	AllLeft = Left;
	WithinMs += Ms;
	Calling->Machine.LeaveOut(Ms);
	return true;
}

// An error is the start's.
std::optional<TModuleFault> THost::StartCall(TMod &Mod, int Handler, const TPush &Push)
{
	std::optional<TError> Error = Invoke(Mod, Handler, Push);
	if (Abandoned || !Error) return std::nullopt;
	return FaultOf(Mod.PlainId(), std::move(Error->Text), std::move(Error->Stack));
}

// The set that starts hears of all that is open, and lays it out. Who takes too long for one pass hears the rest in the next.
std::optional<TModuleFault> THost::LayOut()
{
	NewSet->KnowsParts = !WaitsForGame(*NewSet);
	const auto All = NewSet->KnowsParts ? Book.Open : std::vector<TPartsBook::TOpen>();
	for (const TPartsBook::TOpen &Part : All) {
		if (std::ranges::any_of(Mods, [&Part](const std::unique_ptr<TMod> &Mod) { return Mod->FindReplacing(Part.Name) != nullptr; })) {
			(void)NewSet->Parts.SetReplaced(Part.Name, true);
			continue;
		}
		const THearing Hearing = NewSet->Parts.HearOpen(Part);
		if (Hearing.Owner != nullptr) {
			std::optional<TModuleFault> Its = StartCall(static_cast<TMod &>(*Hearing.Owner), Hearing.Handler, PushOfClaim(true, NewSet->Parts.PlaceOf(*Parts.Client, Part.Name), Part.Name));
			if (Abandoned || Its) return Its;
		}
		if (Hearing.Event == nullptr) continue;
		for (const std::unique_ptr<TMod> &Mod : Newcomers) QueuePart(*Mod, {TPartEvent::TKind::Opened, Part}, Hearing.Event);
		for (const std::unique_ptr<TMod> &Mod : Newcomers) {
			while (!Mod->Pending.empty() && Mod->PassSpent < PassMs) {
				TMod::TPending &Event = Mod->Pending.front();
				const TMod::THandler *Handler = Mod->NextHandler(Event);
				if (Handler == nullptr) {
					Mod->Pending.pop_front();
					continue;
				}
				Event.From = Handler->Number + 1;
				std::optional<TModuleFault> Its = StartCall(*Mod, Handler->Reference, Event.Push);
				if (Abandoned || Its) return Its;
			}
		}
	}
	for (int Round = 0; Round < MaxRounds; ++Round) {
		if (std::string Problem = NewSet->Screen->Update(); !Problem.empty()) return FaultOf({}, std::move(Problem));
		TakeScreenEvents(*NewSet, NewScreenEvents);
		bool HasCalled = false;
		for (std::size_t Index = 0; Index < NewScreenEvents.size();) {
			const TScreenEvent Its = NewScreenEvents[Index];
			if (!IsOfSize(*Its.Event) || Its.Mod->PassSpent >= PassMs) {
				++Index;
				continue;
			}
			NewScreenEvents.erase(NewScreenEvents.begin() + static_cast<std::ptrdiff_t>(Index));
			const std::optional<int> Function = Its.Mod->FunctionFor(Its);
			if (!Function) continue;
			HasCalled = true;
			std::optional<TModuleFault> Wrong = StartCall(*Its.Mod, *Function, PushOf(Its));
			if (Abandoned || Wrong) return Wrong;
		}
		if (!HasCalled && Round + 1 >= FirstUpdates) break;
	}
	return std::nullopt;
}

// After a take-over, or where no module runs any more: the client learns what is the modules' now.
void THost::GiveParts()
{
	if (Parts.Client == nullptr) return;
	Book.EndNews(); // the new set has heard of all that is open
	if (Set == nullptr) {
		Parts.Client->SetClaims({});
		Book.EndClaims({});
		Parts.Client->SetRoom(0);
		return;
	}
	const auto TryTo = [this](const auto &Job) {
		try {
			Job();
		} catch (...) {
			HasLostParts = true;
		}
	};
	if (!Set->KnowsParts) TryTo([this] { Book.TellAll(); });
	TryTo([this] { Book.Take(*Parts.Client, true); });
	Parts.Client->SetScreen(Set->Screen.get());
	TryTo([this] {
		Book.Take(*Parts.Client, true, true);
		Set->Parts.TakeOver(*Parts.Client, Book);
	});
}

void THost::Tell(const std::vector<TModuleShelf::TLine> &Its)
{
	for (const TModuleShelf::TLine &Line : Its) {
		try {
			if (Game.InGame()) ToldModules.insert(Line.Module);
		} catch (...) {
			// No memory: it may be told twice.
		}
		PrintError(Line.Module, Line.Text, Line.Stack);
	}
}

// A new game has a new tab, without the errors from before it: a line for each module that doesn't run as saved.
void THost::TellOfModules()
{
	if (Shelf == nullptr) return;
	try {
		if (Shelf->IsFolderLocked()) Print("modules", "the folder modules can't be read: the client's own run", true);
		for (const TModuleShelf::TShown &Its : Shelf->List()) {
			if (!Its.IsError) continue;
			const std::string Id = Shelf->AnyRuns() ? Its.Package.Id.substr(1) : "modules"; // where none runs, all say the same
			if (ToldModules.insert(Id).second) Print(Id, Its.State, true);
		}
	} catch (...) {
		// No memory: the Mods page has them.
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
		Tell(std::format("[{}] {}", Name, Text), IsError, false);
	} catch (...) {
		// No memory for it.
	}
}

// What a starting set shows waits until it is known whether it takes over.
void THost::Tell(std::string_view Text, bool IsError, bool InChat) noexcept
{
	try {
		if (NewSet != nullptr) {
			if (Held.size() < MaxHeld) Held.push_back({std::string(Text), IsError, InChat});
		} else if (InChat) {
			Game.ShowLine(Text);
		} else {
			Game.Print(Text, IsError);
		}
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

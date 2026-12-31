// Api.h: the functions, values and events of the mods, in one table. The binding, the check of the arguments, the type file
// for editors and the reference are all made from it. Portable: the standard library and Luau.

#pragma once

#include "mods/ModGame.h"
#include "mods/ModWindows.h"
#include "mods/Mods.h"
#include "mods/Settings.h"
#include "ui/Screen.h"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

struct lua_State;

namespace patella::mods {

class TMachine;
class TSetParts;
struct TCallContext;
struct TPartPlace;
struct TPartView;

enum class TKind { Value,
	Event,
	Function };

enum class TType {
	Number,
	Integer,
	Id, // a creature's: up to 4294967295
	Text,
	TextOrInteger,
	Boolean,
	Handler,
	Position,
	Creature,
	Creatures,
	Item,
	Items,
	Container,
	Containers,
	Vips,
	Chats,
	Trade,
	TradeItems,
	NpcTrade,
	Ware,
	Wares,
	Skill,
	States,
	FightModes,
	Details,
	Cooldowns, // a list
	Target,
	ModButtons,
	Texts, // a list of them
	Look,  // of a mark
	Message,
	Any,
	Connection,
	Data,    // made by ui.data
	Fields,  // of ui.data, which gives them back
	Actions, // of a window: functions by name
	Options, // Words are their names
	Window,
	Element,       // of the modules' screen
	Part,          // what the client draws in it
	Place,         // of a part; given, any of its fields may be missing
	TargetHandler, // of ui.addMenuEntry and ui.pickTarget
	OpenHandler,   // of client.claim
	KeyHandler,    // of keys.next
	DialogHandler, // of dialogs.claim
	MenuEntries,   // of ui.menu
	Nothing,
};

// Words: the only texts allowed ("self target") unless OtherWords is set, used by the check, the type file ("self" | "target") and the reference.
struct TArgument {
	const char *Name;
	TType Type;
	bool Optional = false; // an event's: may be nil
	const char *Words = nullptr;
	bool OtherWords = false; // the check lets other texts pass: a later client may know them
};

struct TApiEntry {
	const char *Area, *Name;
	TKind Kind;
	std::vector<TArgument> Arguments; // an event's: what its handler gets; every other Handler takes nothing
	TType Result;
	bool ResultMayBeNil;
	bool Acts;                                              // needs "act", the server's consent and a press
	const char *Feature;                                    // game.has's word it depends on, or nullptr
	const char *Help;                                       // one line
	int (*Function)(TCallContext &);                        // null for events
	std::string (*Problem)(const TCallContext &) = nullptr; // checks what the types can't say; empty: all is well
	bool AnyTime = false;                                   // works outside the game, too, as every event can be connected there
	bool ModulesOnly = false;                               // an error in a mod
};

[[nodiscard]] std::span<const TApiEntry> ApiTable();

// What ui.window, ui.overlay and ui.dialog ask for.
struct TWindowWish {
	TWindowRequest::TKind Kind = TWindowRequest::TKind::Window;
	std::string File, Name;
	int Width = 0, Height = 0;
	bool Floats = false;
	std::string Replaces;                             // of ToggleWords: the client's window whose place it takes; or empty
	std::shared_ptr<ui::TPageData> Data;              // may be null
	std::vector<std::pair<std::string, int>> Actions; // references, as of handlers
	lua_State *Caller = nullptr;                      // whose file asks: it is a name in that one's folder
};

// What ui.load asks for.
struct TLoadWish {
	std::string File;
	ui::TNode Parent = 0; // 0: the screen itself
	std::shared_ptr<ui::TPageData> Data;
	std::vector<std::pair<std::string, int>> Actions;
	lua_State *Caller = nullptr;
	bool IsCallers = false; // the file is one of the module that called the caller's
};

// An empty text: none. IsNoMistake: such as a dialog of another mod that is open; it is no error of the mod.
struct TWindowRefusal {
	std::string Text;
	bool IsNoMistake = false;
};

inline constexpr std::string_view NoPress = "only in answer to a key press or a click";

// What the functions need of the mod or module that calls them. The host has one for each, which the machine must not outlive.
// The texts it answers with say what is wrong; the function's name is put in front.
class TModContext {
public:
	TModContext(IModGame &InGame, std::string InModName) : Game(InGame), ModName(std::move(InModName)) {}
	// The machine's functions find their context through a pointer: one to this for what belongs to one mod or module alone.
	[[nodiscard]] TModContext *const *Place() const { return &Itself; }
	// The one whose handler runs now: another module's function may be at work in it. Its press is the one that counts.
	virtual TModContext &Running() { return *this; }
	virtual ~TModContext() = default;
	TModContext(const TModContext &) = delete;
	TModContext &operator=(const TModContext &) = delete;

	// What the game shows, fetched when first asked for and kept until Refresh. The host calls Refresh before each call into
	// the mod; an action does it too.
	const TPlayerView &Player();
	const std::vector<TCreatureView> &Creatures();
	const std::vector<std::uint32_t> &Opponents();
	const std::vector<TContainerView> &Containers();
	const std::vector<TVipView> &Vips();
	const TChatsView &Chats();
	const std::optional<TTradeView> &Trade();
	const std::optional<TNpcTradeView> &NpcTrade();
	void Refresh();

	virtual bool MayAct() = 0;           // the mod has the permission "act"
	virtual std::string TakePress() = 0; // uses up the press; not empty: there is none
	// For windows with a server's side: all that are closed in answer to one press are one action together.
	virtual std::string TakePressToClose() { return TakePress(); }
	virtual bool HasPress() { return false; } // also one that is used up

	// A handler is a reference (lua_ref) for TMachine::Call. The number names the connection for Disconnect and is never
	// used again. With a number the reference is the host's, who lets go of it; with a text it isn't.
	virtual std::expected<int, std::string> Connect(const TApiEntry &Event, int Handler) = 0;
	virtual std::expected<int, std::string> BindKey(int Code, std::string_view Label, int Handler) = 0;
	[[nodiscard]] virtual std::string KeyProblem(int /*Code*/) const { return {}; }                                           // why BindKey can't have it
	virtual std::expected<int, std::string> TakeNextKey(int /*Handler*/) { return std::unexpected(std::string("not here")); } // for once, with the key's name; as Connect
	virtual std::expected<int, std::string> AddTimer(double Ms, bool Repeats, int Handler) = 0;
	virtual void Disconnect(int Connection) = 0; // may be gone already

	// Opens it, unless the player keeps it closed or there is no room. The number is the window's for the mod, also while it is
	// closed, and never used again; with it the references are the host's.
	virtual std::expected<int, TWindowRefusal> MakeWindow(TWindowWish Wish) = 0;
	virtual TWindowRefusal OpenWindow(int Window) = 0;
	virtual void CloseWindow(int Window) = 0;
	virtual bool IsWindowOpen(int Window) = 0;
	// The handler is called when the player closes the window. As Connect.
	virtual std::expected<int, std::string> ConnectClose(int Window, int Handler) = 0;
	// While there is a press: a menu of texts and what to call for each; an empty text is a line. Without a refusal the references
	// are the host's.
	virtual TWindowRefusal OpenMenu(const std::vector<std::pair<std::string, int>> & /*Entries*/) { return {"no menus here"}; }

	// ---- The hooks (Mods.h) ----

	// As Connect. Menu: of MenuWords, or empty for a button in the panel.
	virtual std::expected<int, std::string> AddHook(std::string_view /*Menu*/, std::string_view /*Text*/, std::string_view /*Tooltip*/, int /*Handler*/) { return std::unexpected(std::string("not here")); }
	virtual std::string PickTarget(int /*Handler*/) { return "not here"; } // with a problem Handler is the caller's
	virtual std::vector<TModButtonView> ModButtons() { return {}; }
	virtual void PressModButton(int /*Number*/) {}
	virtual std::string SetMark(TMark /*Mark*/, bool /*IsThere*/) { return "not here"; } // false: takes it away
	virtual std::string AddSetting(TSetting /*Setting*/) { return "not here"; }
	virtual std::optional<TJson> SettingValue(std::string_view /*Name*/) { return std::nullopt; } // nothing: there is none

	// Pushes the value kept under Name, or nil.
	virtual void PushStored(lua_State *L, std::string_view Name, bool Shared) = 0;
	// Keeps the value at Index; nil removes it. Not empty: why it can't be kept.
	virtual std::string Store(lua_State *L, int Index, std::string_view Name, bool Shared) = 0;

	// A line of print or chat.print.
	virtual void Show(std::string_view Line, bool InChat);

	// Of the client's own modules; a mod can't call what needs these.
	virtual bool IsModule() const { return false; }
	virtual std::string PlainId() const { return {}; }     // "game_skills"
	virtual bool IsInside() const { return true; }         // the game; a mod always is
	virtual std::string_view Layout() const { return {}; } // the skin's; empty: as Classic
	virtual ui::IScreen *Screen() { return nullptr; }
	virtual TSetParts *Parts() { return nullptr; }
	// Of a kind of dialog; with a problem Handler is the caller's.
	virtual std::string ClaimDialog(std::string_view /*Kind*/, int /*Handler*/) { return "there are no dialogs"; }
	virtual bool IsAsked() { return false; }                             // the module that shows it has been told of a dialog that is open
	virtual void KeepDialog(int /*Number*/, const TJson & /*Values*/) {} // for a new set, while it is open
	// With a number the references are the host's.
	virtual std::expected<ui::TNode, std::string> LoadFile(TLoadWish) { return std::unexpected(std::string()); }
	virtual std::string RemoveNode(ui::TNode) { return {}; }
	virtual std::string SetNodeText(ui::TNode, const std::string & /*Text*/) { return {}; }
	// As Connect.
	virtual std::expected<int, std::string> ConnectNode(ui::TNode, std::string_view /*Kind*/, int /*Handler*/) { return std::unexpected(std::string()); }
	// Pushes what the module's main.luau returned. Not empty: why not, and nothing is pushed.
	virtual std::string PushModule(lua_State *, std::string_view /*Id*/) { return {}; }

	// Calls the function at 1 with the value at 2 as the module in whose file it stands; its result is at 1. Not empty: an error for
	// the caller.
	virtual std::string CallOther(lua_State *) { return {}; }

	IModGame &Game;
	const std::string ModName;
	// Set where the game refused an action: the error's text without its place, "act.stop: a mouse button is held". The host
	// tells by it that the mod made no mistake.
	std::string GameRefusal;
	// What the values of the mod's ui.data count together; whoever has such data has this, too.
	const std::shared_ptr<std::size_t> ValueBytes = std::make_shared<std::size_t>(0);

private:
	TModContext *const Itself = this;
	std::optional<TPlayerView> KnownPlayer;
	std::optional<std::vector<TCreatureView>> KnownCreatures;
	std::optional<std::vector<std::uint32_t>> KnownOpponents;
	std::optional<std::vector<TContainerView>> KnownContainers;
	std::optional<std::vector<TVipView>> KnownVips;
	std::optional<TChatsView> KnownChats;
	std::optional<std::optional<TTradeView>> KnownTrade;
	std::optional<std::optional<TNpcTradeView>> KnownNpcTrade;
};

// One guarded function for each entry, and print; between the machine's making and its Seal. For several modules in one machine:
// Running is where the context of the one whose code runs stands at each call.
void RegisterApi(TMachine &Machine, TModContext *const *Running);
inline void RegisterApi(TMachine &Machine, TModContext &Context) { RegisterApi(Machine, Context.Place()); }
[[nodiscard]] inline void *ContextPointer(TModContext *const *Place) { return const_cast<void *>(static_cast<const void *>(Place)); } // as an upvalue
[[nodiscard]] TModContext &ContextOf(lua_State *L);                                                                                   // of the first upvalue

// Each pushes one read-only table, for the arguments of events.
void PushView(lua_State *L, const TPosition &View);
void PushView(lua_State *L, const TItem &View);
void PushView(lua_State *L, const TSkill &View);
void PushView(lua_State *L, const TStateView &View);
void PushView(lua_State *L, const TFightModes &View);
void PushView(lua_State *L, const TDetailsView &View);
void PushView(lua_State *L, const TCooldownView &View);
void PushView(lua_State *L, const TCreatureView &View);
void PushView(lua_State *L, const TContainerView &View);
void PushView(lua_State *L, const TVipView &View);
void PushView(lua_State *L, const TChatView &View);
void PushView(lua_State *L, const TTradeItem &View);
void PushView(lua_State *L, const TTradeView &View);
void PushView(lua_State *L, const TWareView &View);
void PushView(lua_State *L, const TNpcTradeView &View);
void PushView(lua_State *L, const TMessageView &View);
void PushView(lua_State *L, const TTarget &View);
void PushView(lua_State *L, const TModButtonView &View);
void PushView(lua_State *L, const TPartView &View);
void PushView(lua_State *L, const TPartPlace &View);

[[nodiscard]] std::string TypeFile();      // patella.d.luau
[[nodiscard]] std::string ReferenceJson(); // for the written reference

// Writes both into Folder, which must exist: patella.d.luau and reference.json. Empty, or what is wrong.
[[nodiscard]] std::string WriteTypeFiles(const std::filesystem::path &Folder);

} // namespace patella::mods

// Api.h: the functions, values and events of the mods, in one table. The binding, the check of the arguments, the type file
// for editors and the reference are all made from it. Portable: the standard library and Luau.

#pragma once

#include "mods/ModGame.h"

#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

struct lua_State;

namespace patella::mods {

class TMachine;
struct TCallContext;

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
	Skill,
	Message,
	Any,
	Connection,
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
};

[[nodiscard]] std::span<const TApiEntry> ApiTable();

// What the functions need of the mod that calls them. The host has one for each machine, which must not outlive it. The
// texts it answers with say what is wrong; the function's name is put in front.
class TModContext {
public:
	TModContext(IModGame &InGame, std::string InModName) : Game(InGame), ModName(std::move(InModName)) {}
	virtual ~TModContext() = default;
	TModContext(const TModContext &) = delete;
	TModContext &operator=(const TModContext &) = delete;

	// What the game shows, fetched when first asked for and kept until Refresh. The host calls Refresh before each call into
	// the mod; an action does it too.
	const TPlayerView &Player();
	const std::vector<TCreatureView> &Creatures();
	const std::vector<TContainerView> &Containers();
	void Refresh();

	virtual bool MayAct() = 0;           // the mod has the permission "act"
	virtual std::string TakePress() = 0; // uses up the press; not empty: there is none

	// A handler is a reference (lua_ref) for TMachine::Call. The number names the connection for Disconnect and is never
	// used again. With a number the reference is the host's, who lets go of it; with a text it isn't.
	virtual std::expected<int, std::string> Connect(const TApiEntry &Event, int Handler) = 0;
	virtual std::expected<int, std::string> BindKey(int Code, std::string_view Label, int Handler) = 0;
	virtual std::expected<int, std::string> AddTimer(double Ms, bool Repeats, int Handler) = 0;
	virtual void Disconnect(int Connection) = 0; // may be gone already

	// Pushes the value kept under Name, or nil.
	virtual void PushStored(lua_State *L, std::string_view Name, bool Shared) = 0;
	// Keeps the value at Index; nil removes it. Not empty: why it can't be kept.
	virtual std::string Store(lua_State *L, int Index, std::string_view Name, bool Shared) = 0;

	IModGame &Game;
	const std::string ModName;
	// Set where the game refused an action: the error's text without its place, "act.stop: a mouse button is held". The host
	// tells by it that the mod made no mistake.
	std::string GameRefusal;

private:
	std::optional<TPlayerView> KnownPlayer;
	std::optional<std::vector<TCreatureView>> KnownCreatures;
	std::optional<std::vector<TContainerView>> KnownContainers;
};

// One guarded function for each entry, and print; between the machine's making and its Seal.
void RegisterApi(TMachine &Machine, TModContext &Context);

// Each pushes one read-only table, for the arguments of events.
void PushView(lua_State *L, const TPosition &View);
void PushView(lua_State *L, const TItem &View);
void PushView(lua_State *L, const TSkill &View);
void PushView(lua_State *L, const TCreatureView &View);
void PushView(lua_State *L, const TContainerView &View);
void PushView(lua_State *L, const TMessageView &View);

[[nodiscard]] std::string TypeFile();      // patella.d.luau
[[nodiscard]] std::string ReferenceJson(); // for the written reference

// Writes both into Folder, which must exist: patella.d.luau and reference.json. Empty, or what is wrong.
[[nodiscard]] std::string WriteTypeFiles(const std::filesystem::path &Folder);

} // namespace patella::mods

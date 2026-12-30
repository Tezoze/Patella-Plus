#include "mods/UiApi.h"

#include "mods/Json.h"
#include "mods/ScreenApi.h"

#include <lua.h>
#include <lualib.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <expected>
#include <format>
#include <map>
#include <memory>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

namespace patella::mods {

namespace script {

void CheckTime(lua_State *L)
{
	lua_callbacks(L)->interrupt(L, -1);
}

void Raise(lua_State *L, const std::string &Text)
{
	lua_settop(L, 0);
	luaL_where(L, 1);
	lua_pushlstring(L, Text.data(), Text.size());
	lua_concat(L, 2);
	lua_error(L);
}

std::string_view TextAt(lua_State *L, int Index)
{
	std::size_t Size = 0;
	const char *Begin = lua_tolstring(L, Index, &Size);
	return {Begin, Size};
}

std::string TypeAt(lua_State *L, int Index)
{
	const std::string_view Type = luaL_typename(L, Index);
	return Type == "nil" ? "nil" : std::format("a {}", Type);
}

TReferences::~TReferences()
{
	for (const auto &[Name, Reference] : Its) lua_unref(L, Reference);
}

void TReferences::Add(std::string Name, int Index)
{
	auto &Added = Its.emplace_back(std::move(Name), LUA_NOREF);
	Added.second = lua_ref(L, Index);
}

void TReferences::AddAll(int Index)
{
	if (!lua_istable(L, Index)) return;
	for (int Place = 0; (Place = lua_rawiter(L, Index, Place)) >= 0;) {
		Add(std::string(TextAt(L, -2)), -1);
		lua_pop(L, 2);
	}
	std::ranges::sort(Its);
}

// Upvalues: the context, the connection's number.
static int CallStop(lua_State *L)
{
	CheckTime(L);
	ContextOf(L).Disconnect(lua_tointeger(L, lua_upvalueindex(2)));
	return 0;
}

// As in Api.cpp's PushConnection, all that takes the mod's memory comes first.
int PushConnection(lua_State *L, TModContext &Owner, int Index, std::string_view Function, const std::function<std::expected<int, std::string>(int Handler)> &Connect)
{
	if (lua_isnone(L, Index)) Raise(L, std::format("{}: handler is missing", Function));
	if (!lua_isfunction(L, Index)) Raise(L, std::format("{}: handler must be a function, not {}", Function, TypeAt(L, Index)));
	TReferences Handler(L);
	Handler.Add({}, Index);
	lua_createtable(L, 0, 1);
	lua_pushlightuserdata(L, ContextPointer(Owner.Place()));
	lua_pushnil(L); // the number
	lua_pushcclosure(L, CallStop, "stop", 2);
	lua_pushvalue(L, -1);
	lua_rawsetfield(L, -3, "stop");
	const std::expected<int, std::string> Made = Connect(Handler.All().front().second);
	if (!Made) Raise(L, std::format("{}: {}", Function, Made.error()));
	Handler.Take();
	lua_pushinteger(L, *Made);
	lua_setupvalue(L, -2, 2);
	lua_pop(L, 1);
	lua_setreadonly(L, -1, 1);
	return 1;
}

} // namespace script

using namespace script;

namespace {

using ui::TValue;

constexpr std::size_t MaxValueBytes = std::size_t{1} << 20; // in all data of a mod
constexpr std::size_t ValueBytes = 16;                      // what counts for each value besides its text
constexpr int MaxSide = 2000;                               // of a window
constexpr std::size_t MaxName = 40;
constexpr std::size_t MaxQuoted = 60;
constexpr int DataTag = 1; // of the userdata

// ---- From Luau to a page's value ----

// Copies a value of the mod, and stops as soon as it is too large. Reads tables as they are, without their metatables.
class TCopier {
public:
	TCopier(lua_State *State, std::size_t InRoom) : L(State), Room(InRoom) {}

	// What is wrong with the value on top of the stack, or an empty text: "holds a function".
	std::string Copy(TValue &Out)
	{
		if (!Count(ValueBytes)) return TooLarge();
		switch (lua_type(L, -1)) {
		case LUA_TBOOLEAN: Out.Value = lua_toboolean(L, -1) != 0; return {};
		case LUA_TNUMBER: {
			const double Number = lua_tonumber(L, -1);
			if (!std::isfinite(Number)) return "holds a number that is not finite (nan or infinity)";
			Out.Value = Number;
			return {};
		}
		case LUA_TSTRING: {
			std::string Text;
			std::string Problem = CopyText(-1, Text);
			Out.Value = std::move(Text);
			return Problem;
		}
		case LUA_TTABLE: return CopyTable(Out);
		default: return std::format("holds {}", TypeAt(L, -1));
		}
	}

	[[nodiscard]] std::size_t Size() const { return Used; }
	[[nodiscard]] bool IsTooLarge() const { return Failed; }

private:
	bool Count(std::size_t Bytes)
	{
		if (Bytes > Room - Used) {
			Failed = true;
			return false;
		}
		Used += Bytes;
		return true;
	}

	static std::string TooLarge() { return "is too large: all values of ui.data together can have 1 MB"; }

	std::string CopyText(int Index, std::string &Out)
	{
		const std::string_view Text = TextAt(L, Index);
		if (Text.size() > ui::MaxPageText) return std::format("holds a text of more than {} bytes", ui::MaxPageText);
		if (!Count(Text.size())) return TooLarge();
		if (!IsValidUtf8(Text)) return "holds a text that is not UTF-8";
		Out = Text;
		return {};
	}

	std::string CopyTable(TValue &Out)
	{
		CheckTime(L);
		const void *Table = lua_topointer(L, -1);
		const auto Outer = Tables.begin() + static_cast<std::ptrdiff_t>(Depth);
		if (std::find(Tables.begin(), Outer, Table) != Outer) return "holds a table inside itself";
		if (Depth == Tables.size()) return std::format("holds tables more than {} deep", MaxJsonDepth);
		luaL_checkstack(L, 4, "the tables are too deep");
		Tables[Depth++] = Table;
		std::string Problem;
		std::vector<TValue> List;
		std::map<std::string, TValue> Names;
		std::size_t Items = 0;
		for (int Place = 0; Problem.empty() && (Place = lua_rawiter(L, -1, Place)) >= 0;) {
			CheckTimeSometimes();
			const int KeyType = lua_type(L, -2);
			if (KeyType == LUA_TNUMBER) {
				++Items;
			} else if (KeyType == LUA_TSTRING) {
				std::string Name;
				Problem = CopyText(-2, Name);
				if (Problem.empty()) Problem = Copy(Names[std::move(Name)]);
			} else {
				Problem = std::format("holds a table with a {} as a key", lua_typename(L, KeyType));
			}
			if (Problem.empty() && Items > 0 && !Names.empty()) Problem = "holds a table with both names and numbers as keys";
			lua_pop(L, 2);
		}
		if (Problem.empty() && Items > 0 && static_cast<std::size_t>(lua_objlen(L, -1)) != Items) Problem = NoList();
		for (std::size_t Index = 0; Index < Items && Problem.empty(); ++Index) {
			CheckTimeSometimes();
			if (lua_rawgeti(L, -1, static_cast<int>(Index) + 1) == LUA_TNIL)
				Problem = NoList();
			else
				Problem = Copy(List.emplace_back());
			lua_pop(L, 1);
		}
		--Depth;
		if (Names.empty()) // an empty table is a list here; TPageData takes it for either
			Out.Value = std::move(List);
		else
			Out.Value = std::move(Names);
		return Problem;
	}

	static std::string NoList() { return "holds a list whose keys are not 1, 2, 3 and so on without a gap"; }

	void CheckTimeSometimes()
	{
		if (++Steps % 256 == 0) CheckTime(L);
	}

	lua_State *L;
	std::size_t Room, Used = 0;
	bool Failed = false;                                                       // for want of room
	std::array<const void *, static_cast<std::size_t>(MaxJsonDepth)> Tables{}; // from the outermost to the one being copied
	std::size_t Depth = 0;
	unsigned Steps = 0;
};

// ---- ui.data ----

// The data and what counts for it. Lives until neither the mod nor a window has it.
struct TCounted {
	TCounted(std::shared_ptr<std::size_t> InTotal, std::map<std::string, TValue> Fields, std::map<std::string, std::size_t> InSizes) : Total(std::move(InTotal)), Sizes(std::move(InSizes)), Data(std::move(Fields))
	{
		for (const auto &[Name, Size] : Sizes) *Total += Size;
	}
	~TCounted()
	{
		for (const auto &[Name, Size] : Sizes) *Total -= Size;
	}
	TCounted(const TCounted &) = delete;
	TCounted &operator=(const TCounted &) = delete;

	std::shared_ptr<std::size_t> Total; // of the mod
	std::map<std::string, std::size_t> Sizes;
	ui::TPageData Data;
};

using TCountedPointer = std::shared_ptr<TCounted>;

TCounted *DataAt(lua_State *L, int Index)
{
	const auto *Its = static_cast<const TCountedPointer *>(lua_touserdatatagged(L, Index, DataTag));
	return Its == nullptr ? nullptr : Its->get();
}

// Copies the value at Index in place of one that counts Old. Total: of the mod; Added: what it has yet to count. Not empty: "rows
// holds a function".
std::string CopyField(lua_State *L, int Index, std::string_view Name, const std::size_t &Total, std::size_t Added, std::size_t Old, TValue &Out, std::size_t &Size)
{
	luaL_checkstack(L, 1, "too many values");
	for (bool IsFirst = true;; IsFirst = false) {
		const std::size_t Others = Total + Added - Old;
		TCopier Copier(L, MaxValueBytes - (std::min)(Others, MaxValueBytes));
		lua_pushvalue(L, Index);
		const std::string Problem = Copier.Copy(Out);
		lua_pop(L, 1);
		Size = Copier.Size();
		if (Problem.empty()) return {};
		// Data that nobody has any more counts until it is collected.
		if (!IsFirst || !Copier.IsTooLarge()) return std::format("{} {}", Name, Problem);
		lua_gc(L, LUA_GCCOLLECT, 0);
	}
}

// The field that the call asks for; the data is the first argument, the name the second.
std::pair<TCounted &, std::string_view> FieldOf(lua_State *L)
{
	CheckTime(L);
	TCounted *Its = DataAt(L, 1);
	if (Its == nullptr) Raise(L, "this is no data");
	if (lua_type(L, 2) != LUA_TSTRING) Raise(L, std::format("this data has no field of this kind ({})", TypeAt(L, 2)));
	const std::string_view Name = TextAt(L, 2);
	if (Its->Data.Find(Name) == nullptr) Raise(L, Its->Data.NoSuchField(Name.substr(0, MaxQuoted)));
	return {*Its, Name};
}

int ReadData(lua_State *L)
{
	const auto [Its, Name] = FieldOf(L);
	PushValue(L, *Its.Data.Find(Name));
	return 1;
}

int WriteData(lua_State *L)
{
	const auto [Its, Name] = FieldOf(L);
	if (lua_isnoneornil(L, 3)) Raise(L, std::format("{} can't be nil", Name));
	std::size_t &Old = Its.Sizes.find(std::string(Name))->second;
	TValue Value;
	std::size_t Size = 0;
	std::string Problem = CopyField(L, 3, Name, *Its.Total, 0, Old, Value, Size);
	if (Problem.empty()) Problem = Its.Data.Set(Name, std::move(Value));
	if (!Problem.empty()) Raise(L, Problem);
	*Its.Total += Size;
	*Its.Total -= std::exchange(Old, Size);
	return 0;
}

// Gives the fields in the order of their names.
int NextField(lua_State *L)
{
	CheckTime(L);
	const TCounted *Its = DataAt(L, 1);
	if (Its == nullptr) Raise(L, "this is no data");
	const auto &All = Its->Data.All();
	const auto Next = lua_type(L, 2) == LUA_TSTRING ? All.upper_bound(TextAt(L, 2)) : All.begin();
	if (Next == All.end()) return 0;
	lua_pushlstring(L, Next->first.data(), Next->first.size());
	PushValue(L, Next->second.Value);
	return 2;
}

int IterateData(lua_State *L)
{
	lua_pushcfunction(L, NextField, "next");
	lua_pushvalue(L, 1);
	return 2;
}

// ---- Windows ----
//
// The upvalues of a window's three functions and of its metatable's __index: the context, and the window's number.

int WindowOf(lua_State *L)
{
	return lua_tointeger(L, lua_upvalueindex(2));
}

int CallOpen(lua_State *L)
{
	CheckTime(L);
	const TWindowRefusal Refusal = ContextOf(L).OpenWindow(WindowOf(L));
	if (Refusal.Text.empty()) return 0;
	const std::string Text = std::format("window.open: {}", Refusal.Text);
	if (Refusal.IsNoMistake) ContextOf(L).Running().GameRefusal = Text;
	Raise(L, Text);
}

int CallClose(lua_State *L)
{
	CheckTime(L);
	ContextOf(L).CloseWindow(WindowOf(L));
	return 0;
}

// Called as window.onClose(handler) or window:onClose(handler).
int CallOnClose(lua_State *L)
{
	CheckTime(L);
	TModContext &Owner = ContextOf(L);
	const int Window = WindowOf(L);
	return PushConnection(L, Owner, lua_istable(L, 1) ? 2 : 1, "window.onClose", [&Owner, Window](int Handler) { return Owner.ConnectClose(Window, Handler); });
}

constexpr std::pair<const char *, lua_CFunction> WindowFunctions[] = {{"open", CallOpen}, {"close", CallClose}, {"onClose", CallOnClose}};

// The window's functions are in the table that is the third upvalue.
void FindWindowField(lua_State *L)
{
	CheckTime(L);
	lua_settop(L, 2);
	if (lua_type(L, 2) != LUA_TSTRING) Raise(L, std::format("window has no field of this kind ({})", TypeAt(L, 2)));
	const std::string Name(TextAt(L, 2).substr(0, MaxQuoted));
	if (Name == "isOpen") return;
	lua_rawget(L, lua_upvalueindex(3));
	if (lua_isnil(L, -1)) Raise(L, std::format("window has no \"{}\"", Name));
}

int ReadWindow(lua_State *L)
{
	FindWindowField(L);
	if (!lua_isfunction(L, -1)) lua_pushboolean(L, ContextOf(L).IsWindowOpen(WindowOf(L)) ? 1 : 0);
	return 1;
}

int WriteWindow(lua_State *L)
{
	const std::string Name = lua_type(L, 2) == LUA_TSTRING ? std::string(TextAt(L, 2)) : std::string();
	FindWindowField(L); // it has this one
	Raise(L, std::format("window.{} is read-only", Name));
}

// "sub/Big One.rml" to "big-one"
std::string NameOfFile(std::string_view File)
{
	File.remove_prefix(File.rfind('/') + 1); // npos + 1 is 0
	File = File.substr(0, File.rfind('.'));
	std::string Name;
	for (const char Letter : File.substr(0, MaxName)) {
		if (Letter >= 'A' && Letter <= 'Z')
			Name += static_cast<char>(Letter - 'A' + 'a');
		else
			Name += (Letter >= 'a' && Letter <= 'z') || (Letter >= '0' && Letter <= '9') ? Letter : '-';
	}
	return Name.empty() ? "window" : Name;
}

// Pushes the option, or nil.
void PushOption(lua_State *L, const char *Name)
{
	if (lua_istable(L, 4))
		lua_rawgetfield(L, 4, Name);
	else
		lua_pushnil(L);
}

int SideOption(lua_State *L, const char *Name)
{
	PushOption(L, Name);
	const int Side = lua_tointeger(L, -1); // 0 for nil
	lua_pop(L, 1);
	return Side;
}

std::string TextOption(lua_State *L, const char *Name)
{
	PushOption(L, Name);
	std::string Text = lua_isstring(L, -1) ? std::string(TextAt(L, -1)) : std::string();
	lua_pop(L, 1);
	return Text;
}

} // namespace

void RegisterUi(lua_State *L)
{
	lua_setuserdatadtor(L, DataTag, [](lua_State *, void *Its) { std::destroy_at(static_cast<TCountedPointer *>(Its)); });
	lua_newtable(L);
	for (const auto &[Name, Function] : {std::pair("__index", ReadData), std::pair("__newindex", WriteData), std::pair("__iter", IterateData)}) {
		lua_pushcfunction(L, Function, Name);
		lua_rawsetfield(L, -2, Name);
	}
	lua_pushliteral(L, "locked");
	lua_rawsetfield(L, -2, "__metatable");
	lua_setreadonly(L, -1, 1);
	lua_setuserdatametatable(L, DataTag);
}

std::string ValueAt(lua_State *L, int Index, TValue &Out)
{
	luaL_checkstack(L, 1, "too many values");
	TCopier Copier(L, MaxValueBytes);
	lua_pushvalue(L, Index);
	std::string Problem = Copier.Copy(Out);
	lua_pop(L, 1);
	return Copier.IsTooLarge() ? "is too large" : Problem;
}

void PushValue(lua_State *L, const TValue &Value)
{
	luaL_checkstack(L, 3, "the tables are too deep");
	if (const auto *Truth = std::get_if<bool>(&Value.Value)) {
		lua_pushboolean(L, *Truth ? 1 : 0);
	} else if (const auto *Number = std::get_if<double>(&Value.Value)) {
		lua_pushnumber(L, *Number);
	} else if (const auto *Text = std::get_if<std::string>(&Value.Value)) {
		lua_pushlstring(L, Text->data(), Text->size());
	} else if (const auto *List = std::get_if<std::vector<TValue>>(&Value.Value)) {
		CheckTime(L);
		lua_createtable(L, static_cast<int>(List->size()), 0);
		int Index = 0;
		for (const TValue &Item : *List) {
			if (Index % 256 == 255) CheckTime(L);
			PushValue(L, Item);
			lua_rawseti(L, -2, ++Index);
		}
		lua_setreadonly(L, -1, 1);
	} else if (const auto *Table = std::get_if<std::map<std::string, TValue>>(&Value.Value)) {
		CheckTime(L);
		lua_createtable(L, 0, static_cast<int>(Table->size()));
		for (const auto &[Name, Item] : *Table) {
			lua_pushlstring(L, Name.data(), Name.size());
			PushValue(L, Item);
			lua_rawset(L, -3);
		}
		lua_setreadonly(L, -1, 1);
	} else {
		lua_pushnil(L);
	}
}

int PushArguments(lua_State *L, const ui::TPageAction &Action)
{
	luaL_checkstack(L, static_cast<int>(Action.Arguments.size()), "too many arguments");
	for (const TValue &Argument : Action.Arguments) PushValue(L, Argument);
	return static_cast<int>(Action.Arguments.size());
}

std::string DataProblem(lua_State *L, int Index, std::string_view Name)
{
	return DataAt(L, Index) != nullptr ? std::string() : std::format("{} must be made by ui.data, not {}", Name, TypeAt(L, Index));
}

std::shared_ptr<ui::TPageData> SharedData(lua_State *L, int Index)
{
	const auto *Data = static_cast<const TCountedPointer *>(lua_touserdatatagged(L, Index, DataTag));
	return Data == nullptr ? nullptr : std::shared_ptr<ui::TPageData>(*Data, &(*Data)->Data);
}

std::string ActionsProblem(lua_State *L, int Index, std::string_view Name)
{
	if (!lua_istable(L, Index)) return std::format("{} must be a table, not {}", Name, TypeAt(L, Index));
	std::string Problem;
	for (int Place = 0; Problem.empty() && (Place = lua_rawiter(L, Index, Place)) >= 0;) {
		CheckTime(L);
		if (lua_type(L, -2) != LUA_TSTRING)
			Problem = std::format("{} must have names, not {}s", Name, lua_typename(L, lua_type(L, -2)));
		else if (Problem = ui::WrongName(TextAt(L, -2)); Problem.empty() && !lua_isfunction(L, -1))
			Problem = std::format("{}.{} must be a function, not {}", Name, TextAt(L, -2), TypeAt(L, -1));
		lua_pop(L, 2);
	}
	return Problem;
}

std::string OptionsProblem(lua_State *L, int Index, std::string_view Name, std::string_view Words)
{
	if (!lua_istable(L, Index)) return std::format("{} must be a table, not {}", Name, TypeAt(L, Index));
	const auto OneProblem = [&]() -> std::string {
		if (lua_type(L, -2) != LUA_TSTRING) return std::format("{} must have names, not {}s", Name, lua_typename(L, lua_type(L, -2)));
		const std::string_view Option = TextAt(L, -2);
		if (!WordIndex(Words, Option)) {
			std::string All(Words);
			for (std::size_t Blank = 0; (Blank = All.find(' ', Blank)) != std::string::npos; Blank += 2) All.insert(Blank, 1, ',');
			return std::format("{} has no \"{}\"; it has: {}", Name, Option.substr(0, MaxQuoted), All);
		}
		if (Option == "width" || Option == "height") {
			if (lua_type(L, -1) != LUA_TNUMBER) return std::format("{}.{} must be a number, not {}", Name, Option, TypeAt(L, -1));
			const double Side = lua_tonumber(L, -1);
			if (!(Side >= 1 && Side <= MaxSide)) return std::format("{}.{} must be 1 to {}", Name, Option, MaxSide);
			return {};
		}
		const int Value = lua_gettop(L);
		if (Option == "parent") return ElementProblem(L, Value, std::format("{}.parent", Name));
		if (Option == "data") return DataProblem(L, Value, std::format("{}.data", Name));
		if (Option == "caller") return lua_isboolean(L, Value) ? "" : std::format("{}.caller must be true or false, not {}", Name, TypeAt(L, Value));
		if (Option == "actions") return ActionsProblem(L, Value, std::format("{}.actions", Name));
		if (lua_type(L, -1) != LUA_TSTRING) return std::format("{}.{} must be a string, not {}", Name, Option, TypeAt(L, -1));
		const std::string_view Text = TextAt(L, -1);
		if (Option == "place") return Text == "side" || Text == "float" ? "" : std::format("{}.place must be \"side\" or \"float\", not \"{}\"", Name, Text.substr(0, MaxQuoted));
		const bool IsGood = !Text.empty() && Text.size() <= MaxName && std::ranges::all_of(Text, [](char Letter) { return (Letter >= 'a' && Letter <= 'z') || (Letter >= '0' && Letter <= '9') || Letter == '-'; });
		return IsGood ? "" : std::format("{}.name must be 1 to {} small letters, digits or -", Name, MaxName);
	};
	std::string Problem;
	for (int Place = 0; Problem.empty() && (Place = lua_rawiter(L, Index, Place)) >= 0;) {
		CheckTime(L);
		Problem = OneProblem();
		lua_pop(L, 2);
	}
	return Problem;
}

std::string PushData(lua_State *L, TModContext &Context, int Index)
{
	std::map<std::string, TValue> Fields;
	std::map<std::string, std::size_t> Sizes;
	std::size_t Added = 0;
	for (int Place = 0; (Place = lua_rawiter(L, Index, Place)) >= 0;) {
		if (lua_type(L, -2) != LUA_TSTRING) return std::format("fields must have names, not {}s", lua_typename(L, lua_type(L, -2)));
		const std::string Name(TextAt(L, -2));
		if (std::string Problem = ui::WrongName(Name); !Problem.empty()) return Problem;
		std::size_t Size = 0;
		if (std::string Problem = CopyField(L, lua_gettop(L), Name, *Context.ValueBytes, Added, 0, Fields[Name], Size); !Problem.empty()) return Problem;
		Added += Size;
		Sizes[Name] = Size;
		lua_pop(L, 2);
	}
	TCountedPointer Its = std::make_shared<TCounted>(Context.ValueBytes, std::move(Fields), std::move(Sizes));
	new (lua_newuserdatataggedwithmetatable(L, sizeof(TCountedPointer), DataTag)) TCountedPointer(std::move(Its));
	return {};
}

TWindowRefusal PushWindow(lua_State *L, TModContext &Context, TWindowRequest::TKind Kind, std::string Replaces)
{
	TWindowWish Wish;
	Wish.Kind = Kind;
	Wish.Replaces = std::move(Replaces);
	Wish.File = TextAt(L, 1);
	Wish.Name = TextOption(L, "name");
	if (Wish.Name.empty()) Wish.Name = NameOfFile(Wish.File);
	Wish.Width = SideOption(L, "width");
	Wish.Height = SideOption(L, "height");
	Wish.Floats = TextOption(L, "place") == "float";
	Wish.Data = SharedData(L, 2);
	TReferences Actions(L);
	Actions.AddAll(3);
	Wish.Actions = Actions.All();
	Wish.Caller = L;

	// All that takes the mod's memory comes before the window: one that the mod never gets couldn't be closed.
	luaL_checkstack(L, 10, "too many values");
	const auto PushFunction = [&](lua_CFunction Function, const char *Name) {
		lua_pushlightuserdata(L, ContextPointer(Context.Place()));
		lua_pushnil(L); // the number
		lua_pushcclosure(L, Function, Name, 2);
	};
	const int First = lua_gettop(L) + 1;
	for (const auto &[Name, Function] : WindowFunctions) PushFunction(Function, Name);
	lua_newtable(L); // the window: empty, everything goes through its metatable
	lua_newtable(L); // its functions
	for (int Index = 0; const auto &[Name, Function] : WindowFunctions) {
		lua_pushvalue(L, First + Index++);
		lua_rawsetfield(L, -2, Name);
	}
	lua_newtable(L); // its metatable
	for (const auto &[Name, Function] : {std::pair("__index", ReadWindow), std::pair("__newindex", WriteWindow)}) {
		lua_pushlightuserdata(L, ContextPointer(Context.Place()));
		lua_pushnil(L);
		lua_pushvalue(L, -4); // the functions
		lua_pushcclosure(L, Function, Name, 3);
		lua_pushvalue(L, -1);
		lua_rawsetfield(L, -3, Name);
		lua_insert(L, First);
	}
	lua_pushliteral(L, "locked");
	lua_rawsetfield(L, -2, "__metatable");
	lua_setreadonly(L, -1, 1);
	lua_setmetatable(L, -3);
	lua_pop(L, 1);
	std::expected<int, TWindowRefusal> Made = Context.MakeWindow(std::move(Wish));
	if (!Made) return std::move(Made.error());
	Actions.Take();
	const int Window = lua_gettop(L);
	for (int Index = First; Index < Window; ++Index) {
		lua_pushinteger(L, *Made);
		lua_setupvalue(L, Index, 2);
	}
	return {};
}

} // namespace patella::mods

#include "mods/ScreenApi.h"

#include "mods/UiApi.h"

#include <lua.h>
#include <lualib.h>

#include <cmath>
#include <expected>
#include <format>
#include <optional>
#include <utility>

namespace patella::mods {

using namespace script;

namespace {

constexpr int ElementTag = 2; // of the userdata; UiApi.cpp has 1
constexpr std::size_t MaxQuoted = 60;

// All that a script has of an element. The screen checks the number at each use.
struct TElement {
	ui::TNode Node;
};

// Before what it changes: where there is no memory for the object, nothing has happened yet.
TElement &PushElement(lua_State *L, ui::TNode Node)
{
	return *new (lua_newuserdatataggedwithmetatable(L, sizeof(TElement), ElementTag)) TElement{Node};
}

// ---- The functions of an element ----

// One call of element:name(...).
struct TElementCall {
	lua_State *L;
	const char *Name;
	TModContext &Context;
	ui::IScreen &Screen;
	ui::TNode Node;

	[[noreturn]] void Fail(std::string_view Reason) const { Raise(L, std::format("element.{}: {}", Name, Reason)); }
	void Check(const std::string &Problem) const
	{
		if (!Problem.empty()) Fail(Problem);
	}
	[[nodiscard]] std::string Text(int Argument, const char *Its) const
	{
		if (lua_type(L, Argument) != LUA_TSTRING) Fail(lua_isnone(L, Argument) ? std::format("{} is missing", Its) : std::format("{} must be a string, not {}", Its, TypeAt(L, Argument)));
		const std::string_view Given = TextAt(L, Argument);
		if (Given.size() > ui::MaxPageText) Fail(std::format("{} is longer than {} bytes", Its, ui::MaxPageText));
		return std::string(Given);
	}
	// A text, or a number as one.
	[[nodiscard]] std::string Value(int Argument) const
	{
		if (lua_type(L, Argument) != LUA_TNUMBER) return Text(Argument, "value");
		const double Number = lua_tonumber(L, Argument);
		if (!std::isfinite(Number)) Fail("value must be a finite number");
		if (Number == std::trunc(Number) && std::abs(Number) < 1e15) return std::format("{:.0f}", Number); // the number of a creature: not "1.1e+09"
		return std::format("{}", Number);
	}
};

int Find(const TElementCall &Call)
{
	const std::string Id = Call.Text(2, "id");
	if (!Call.Screen.IsThere(Call.Node)) Call.Fail("the element is gone");
	TElement &Its = PushElement(Call.L, 0);
	Its.Node = Call.Screen.Find(Call.Node, Id);
	if (Its.Node == 0) lua_pushnil(Call.L);
	return 1;
}

int Parent(const TElementCall &Call)
{
	if (!Call.Screen.IsThere(Call.Node)) Call.Fail("the element is gone");
	TElement &Its = PushElement(Call.L, 0);
	Its.Node = Call.Screen.Parent(Call.Node);
	if (Its.Node == 0) lua_pushnil(Call.L);
	return 1;
}

int Remove(const TElementCall &Call)
{
	Call.Check(Call.Context.RemoveNode(Call.Node));
	return 0;
}

int On(const TElementCall &Call)
{
	const std::string Kind = Call.Text(2, "kind");
	return PushConnection(Call.L, Call.Context, 3, "element.on", [&](int Handler) { return Call.Context.ConnectNode(Call.Node, Kind, Handler); });
}

int SetClass(const TElementCall &Call)
{
	const std::string Name = Call.Text(2, "name");
	if (!lua_isboolean(Call.L, 3)) Call.Fail(std::format("on must be true or false, not {}", TypeAt(Call.L, 3)));
	Call.Check(Call.Screen.SetClass(Call.Node, Name, lua_toboolean(Call.L, 3) != 0));
	return 0;
}

int SetStyle(const TElementCall &Call)
{
	const std::string Name = Call.Text(2, "name");
	Call.Check(Call.Screen.SetStyle(Call.Node, Name, lua_isnil(Call.L, 3) ? std::string() : Call.Value(3)));
	return 0;
}

int SetAttribute(const TElementCall &Call)
{
	const std::string Name = Call.Text(2, "name");
	if (lua_isnil(Call.L, 3))
		Call.Check(Call.Screen.RemoveAttribute(Call.Node, Name));
	else
		Call.Check(Call.Screen.SetAttribute(Call.Node, Name, Call.Value(3)));
	return 0;
}

int ToFront(const TElementCall &Call)
{
	Call.Check(Call.Screen.ToFront(Call.Node));
	return 0;
}

int ScrollTo(const TElementCall &Call)
{
	int Its[2] = {};
	for (int Index = 0; Index < 2; ++Index) {
		const double Value = lua_tonumber(Call.L, Index + 2);
		if (lua_type(Call.L, Index + 2) != LUA_TNUMBER || !(std::abs(Value) < 1e6)) Call.Fail(std::format("{} must be a number of pixels", Index == 0 ? "y" : "height"));
		Its[Index] = static_cast<int>(Value);
	}
	Call.Check(Call.Screen.ScrollTo(Call.Node, Its[0], Its[1]));
	return 0;
}

int Focus(const TElementCall &Call)
{
	Call.Check(Call.Screen.Focus(Call.Node, lua_toboolean(Call.L, 2) != 0));
	return 0;
}

int Box(const TElementCall &Call)
{
	if (!Call.Screen.IsThere(Call.Node)) Call.Fail("the element is gone");
	const std::optional<ui::TArea> Area = Call.Screen.Box(Call.Node);
	if (!Area) {
		lua_pushnil(Call.L);
		return 1;
	}
	lua_createtable(Call.L, 0, 4);
	for (const auto &[Name, Value] : {std::pair("x", Area->x), std::pair("y", Area->y), std::pair("width", Area->Width), std::pair("height", Area->Height)}) {
		lua_pushinteger(Call.L, Value);
		lua_rawsetfield(Call.L, -2, Name);
	}
	return 1;
}

int TextWidth(const TElementCall &Call)
{
	const std::string Text = Call.Text(2, "text");
	if (!Call.Screen.IsThere(Call.Node)) Call.Fail("the element is gone");
	lua_pushinteger(Call.L, Call.Screen.TextWidth(Call.Node, Text));
	return 1;
}

int IsThere(const TElementCall &Call)
{
	lua_pushboolean(Call.L, Call.Screen.IsThere(Call.Node) ? 1 : 0);
	return 1;
}

struct TFunction {
	const char *Name;
	int (*Function)(const TElementCall &);
};
constexpr TFunction Functions[] = {{"find", Find}, {"parent", Parent}, {"remove", Remove}, {"on", On}, {"setClass", SetClass}, {"setStyle", SetStyle}, {"setAttribute", SetAttribute}, {"toFront", ToFront}, {"scrollTo", ScrollTo}, {"focus", Focus}, {"box", Box}, {"textWidth", TextWidth}, {"isThere", IsThere}};

ui::IScreen &ScreenOf(lua_State *L, TModContext &Context)
{
	ui::IScreen *const Screen = Context.Screen();
	if (Screen == nullptr) Raise(L, "there is no screen");
	return *Screen;
}

// Upvalues: the context, the function's place in Functions.
int CallFunction(lua_State *L)
{
	CheckTime(L);
	const TFunction &Its = Functions[lua_tointeger(L, lua_upvalueindex(2))];
	const ui::TNode Node = NodeAt(L, 1);
	if (Node == 0) Raise(L, std::format("call it with a colon: element:{}(...)", Its.Name));
	TModContext &Context = ContextOf(L);
	return Its.Function({L, Its.Name, Context, ScreenOf(L, Context), Node});
}

[[noreturn]] void RefuseField(lua_State *L)
{
	if (lua_type(L, 2) != LUA_TSTRING) Raise(L, std::format("element has no field of this kind ({})", TypeAt(L, 2)));
	Raise(L, std::format("element has no \"{}\"", TextAt(L, 2).substr(0, MaxQuoted)));
}

// Upvalue: the functions by name.
int ReadElement(lua_State *L)
{
	CheckTime(L);
	lua_settop(L, 2);
	if (lua_type(L, 2) == LUA_TSTRING && TextAt(L, 2) == "text") Raise(L, "element.text can only be set");
	lua_pushvalue(L, 2);
	lua_rawget(L, lua_upvalueindex(1));
	if (lua_isnil(L, -1)) RefuseField(L);
	return 1;
}

// Upvalues: the context, the functions by name.
int WriteElement(lua_State *L)
{
	CheckTime(L);
	lua_settop(L, 3);
	if (lua_type(L, 2) == LUA_TSTRING && TextAt(L, 2) == "text") {
		const ui::TNode Node = NodeAt(L, 1);
		if (Node == 0) Raise(L, "this is no element");
		TModContext &Context = ContextOf(L);
		const TElementCall Call{L, "text", Context, ScreenOf(L, Context), Node};
		Call.Check(Context.SetNodeText(Node, Call.Value(3)));
		return 0;
	}
	lua_pushvalue(L, 2);
	lua_rawget(L, lua_upvalueindex(2));
	if (lua_isnil(L, -1)) RefuseField(L);
	Raise(L, std::format("element.{} is read-only", TextAt(L, 2)));
}

int IsSameElement(lua_State *L)
{
	CheckTime(L);
	const ui::TNode Node = NodeAt(L, 1);
	lua_pushboolean(L, Node != 0 && Node == NodeAt(L, 2) ? 1 : 0);
	return 1;
}

} // namespace

void RegisterScreen(lua_State *L, TModContext *const *Running)
{
	lua_newtable(L); // the metatable
	lua_newtable(L); // the functions
	for (int Index = 0; const TFunction &Its : Functions) {
		lua_pushlightuserdata(L, ContextPointer(Running));
		lua_pushinteger(L, Index++);
		lua_pushcclosure(L, CallFunction, Its.Name, 2);
		lua_rawsetfield(L, -2, Its.Name);
	}
	lua_pushvalue(L, -1);
	lua_pushcclosure(L, ReadElement, "__index", 1);
	lua_rawsetfield(L, -3, "__index");
	lua_pushlightuserdata(L, ContextPointer(Running));
	lua_insert(L, -2);
	lua_pushcclosure(L, WriteElement, "__newindex", 2);
	lua_rawsetfield(L, -2, "__newindex");
	lua_pushcfunction(L, IsSameElement, "__eq");
	lua_rawsetfield(L, -2, "__eq");
	lua_pushliteral(L, "locked");
	lua_rawsetfield(L, -2, "__metatable");
	lua_setreadonly(L, -1, 1);
	lua_setuserdatametatable(L, ElementTag);
}

ui::TNode NodeAt(lua_State *L, int Index)
{
	const auto *Its = static_cast<const TElement *>(lua_touserdatatagged(L, Index, ElementTag));
	return Its == nullptr ? 0 : Its->Node;
}

std::string ElementProblem(lua_State *L, int Index, std::string_view Name)
{
	return NodeAt(L, Index) != 0 ? std::string() : std::format("{} must be an element, not {}", Name, TypeAt(L, Index));
}

std::string PushLoaded(lua_State *L, TModContext &Context)
{
	TLoadWish Wish;
	Wish.File = TextAt(L, 1);
	Wish.Caller = L;
	TReferences Actions(L);
	luaL_checkstack(L, 6, "too many values");
	if (lua_istable(L, 2)) {
		lua_rawgetfield(L, 2, "parent");
		Wish.Parent = NodeAt(L, -1);
		lua_rawgetfield(L, 2, "data");
		Wish.Data = SharedData(L, -1);
		lua_rawgetfield(L, 2, "caller");
		Wish.IsCallers = lua_toboolean(L, -1) != 0;
		lua_rawgetfield(L, 2, "actions");
		Actions.AddAll(lua_gettop(L));
		lua_pop(L, 4);
	}
	Wish.Actions = Actions.All();
	TElement &Its = PushElement(L, 0);
	const std::expected<ui::TNode, std::string> Loaded = Context.LoadFile(std::move(Wish));
	if (!Loaded) {
		lua_pop(L, 1);
		return Loaded.error();
	}
	Actions.Take();
	Its.Node = *Loaded;
	return {};
}

std::string PushCreated(lua_State *L, TModContext &Context, std::string_view Tag, ui::TNode Parent)
{
	TElement &Its = PushElement(L, 0);
	const std::expected<ui::TNode, std::string> Made = ScreenOf(L, Context).Create(Tag, Parent);
	if (!Made) {
		lua_pop(L, 1);
		return Made.error();
	}
	Its.Node = *Made;
	return {};
}

} // namespace patella::mods

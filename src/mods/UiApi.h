// UiApi.h: ui.data, and the mods' windows as Luau objects. Api.cpp has their places in the table. Portable: the standard
// library and Luau.

#pragma once

#include "mods/Api.h"
#include "ui/Page.h"

#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

struct lua_State;

namespace patella::mods {

// For the functions that the machine calls (here and in ScreenApi.cpp).
namespace script {

void CheckTime(lua_State *L);                                   // ends the running call when its time is over
[[noreturn]] void Raise(lua_State *L, const std::string &Text); // an error at the caller's line
[[nodiscard]] std::string_view TextAt(lua_State *L, int Index);
[[nodiscard]] std::string TypeAt(lua_State *L, int Index); // "a table"

// References that go again unless somebody takes them.
class TReferences {
public:
	explicit TReferences(lua_State *State) : L(State) {}
	~TReferences();
	TReferences(const TReferences &) = delete;
	TReferences &operator=(const TReferences &) = delete;
	void Add(std::string Name, int Index); // the value at Index
	void AddAll(int Index);                // the checked table of actions there, or nil; sorted
	[[nodiscard]] const std::vector<std::pair<std::string, int>> &All() const { return Its; }
	void Take() { Its.clear(); }

private:
	lua_State *L;
	std::vector<std::pair<std::string, int>> Its;
};

// Has Connect take the function at Index, and pushes the connection, which is Owner's. Function: for the errors.
int PushConnection(lua_State *L, TModContext &Owner, int Index, std::string_view Function, const std::function<std::expected<int, std::string>(int Handler)> &Connect);

} // namespace script

// Before the first call; the machine's.
void RegisterUi(lua_State *L);

// Both push nil for a value that isn't there, and tables that are read-only.
void PushValue(lua_State *L, const ui::TValue &Value);
int PushArguments(lua_State *L, const ui::TPageAction &Action); // the number of them

// The value at Index in Out, or what is wrong with it: "holds a function".
[[nodiscard]] std::string ValueAt(lua_State *L, int Index, ui::TValue &Out);

// What is wrong with the argument at Index, or an empty text. Words: the options that there are.
[[nodiscard]] std::string DataProblem(lua_State *L, int Index, std::string_view Name);
[[nodiscard]] std::shared_ptr<ui::TPageData> SharedData(lua_State *L, int Index); // null: there is no data
[[nodiscard]] std::string ActionsProblem(lua_State *L, int Index, std::string_view Name);
[[nodiscard]] std::string OptionsProblem(lua_State *L, int Index, std::string_view Name, std::string_view Words);

// Pushes the data made of the table at Index. Not empty: why not, and nothing is pushed.
[[nodiscard]] std::string PushData(lua_State *L, TModContext &Context, int Index);
// Opens the window that the checked arguments 1 to 4 ask for: file, data, actions, options. Pushes its object, or says why not.
[[nodiscard]] TWindowRefusal PushWindow(lua_State *L, TModContext &Context, TWindowRequest::TKind Kind, std::string Replaces = {});

} // namespace patella::mods

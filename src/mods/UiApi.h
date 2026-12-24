// UiApi.h: ui.data, and the mods' windows as Luau objects. Api.cpp has their places in the table. Portable: the standard
// library and Luau.

#pragma once

#include "mods/Api.h"
#include "ui/Page.h"

#include <string>
#include <string_view>

struct lua_State;

namespace patella::mods {

// Before the first call; the machine's.
void RegisterUi(lua_State *L);

// Both push nil for a value that isn't there, and tables that are read-only.
void PushValue(lua_State *L, const ui::TValue &Value);
int PushArguments(lua_State *L, const ui::TPageAction &Action); // the number of them

// What is wrong with the argument at Index, or an empty text. Words: the options that there are.
[[nodiscard]] std::string DataProblem(lua_State *L, int Index, std::string_view Name);
[[nodiscard]] std::string ActionsProblem(lua_State *L, int Index, std::string_view Name);
[[nodiscard]] std::string OptionsProblem(lua_State *L, int Index, std::string_view Name, std::string_view Words);

// Pushes the data made of the table at Index. Not empty: why not, and nothing is pushed.
[[nodiscard]] std::string PushData(lua_State *L, TModContext &Context, int Index);
// Opens the window that the checked arguments 1 to 4 ask for: file, data, actions, options. Pushes its object, or says why not.
[[nodiscard]] TWindowRefusal PushWindow(lua_State *L, TModContext &Context, TWindowRequest::TKind Kind);

} // namespace patella::mods

// ScreenApi.h: the elements of the modules' screen as Luau objects. Api.cpp has the places of ui.load and ui.create in the table.
// Portable: the standard library and Luau.

#pragma once

#include "mods/Api.h"
#include "ui/Screen.h"

#include <string>
#include <string_view>

struct lua_State;

namespace patella::mods {

// Between the machine's making and its Seal; Running as for RegisterApi.
void RegisterScreen(lua_State *L, TModContext *const *Running);

// What is wrong with the argument at Index, or an empty text.
[[nodiscard]] std::string ElementProblem(lua_State *L, int Index, std::string_view Name);
[[nodiscard]] ui::TNode NodeAt(lua_State *L, int Index); // 0: this is no element

// Load the file, or make the element, that the checked arguments ask for, and push it. Not empty: why not, and nothing is pushed.
[[nodiscard]] std::string PushLoaded(lua_State *L, TModContext &Context);
[[nodiscard]] std::string PushCreated(lua_State *L, TModContext &Context, std::string_view Tag, ui::TNode Parent);

} // namespace patella::mods

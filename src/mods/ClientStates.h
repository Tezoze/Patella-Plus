// ClientStates.h: the pictures beside the player's equipment, for ClientGame.cpp: the conditions, the skull and the guild war.

#pragma once

#include "mods/ModGame.h"

#include <vector>

namespace patella::mods {

// Those that are on, in the version's order; the text is UTF-8. Only in the game.
[[nodiscard]] std::vector<TStateView> PlayerStates();

} // namespace patella::mods

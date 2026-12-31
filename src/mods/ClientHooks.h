// ClientHooks.h: for the client's own windows: what a mod is told that the player has clicked. ClientGame.cpp has them.

#pragma once

#include "mods/ModGame.h"
#include "Objects.h"

#include <cstdint>
#include <optional>

namespace patella::mods {

// Nothing: the client doesn't know the creature any more.
[[nodiscard]] std::optional<TTarget> TargetOfCreature(std::uint32_t Id);
// x, y and z as in the packets: of a field, or of a bag and of what is worn. A creature isn't an item.
[[nodiscard]] TTarget TargetOfObject(const TObject &Object, int x, int y, int z);

} // namespace patella::mods

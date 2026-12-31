// Minimap.h (Patella-Plus, not in the original): the map of the island as the pages show it (<minimap/>, ui/MinimapElement.h),
// and what the mouse does there.

#pragma once

#include "Map.h"
#include "ui/Page.h"
#include "ui/Screen.h"

#include <optional>
#include <string>

namespace patella {

// ui::IPictures::Minimap's.
[[nodiscard]] bool DrawMinimap(const ui::TMinimapView &View, int Width, int Height, ui::TMinimapState &State, ui::TPixels &Out);

// The text of a mod's mark, in Windows-1252, or nothing.
[[nodiscard]] std::string ModMarkTextAt(const ui::TMinimapAt &Its, int x, int y);
// Each x, y is the mouse's place in the element.
[[nodiscard]] std::optional<TMark> MinimapMarkAt(const ui::TMinimapAt &Its, int x, int y); // within five pixels
void WalkToMinimap(const ui::TMinimapAt &Its, int x, int y);                               // to the mark, or to the place itself
void OpenMinimapMenu(const ui::TMinimapAt &Its, int x, int y);

} // namespace patella

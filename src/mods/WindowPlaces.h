// WindowPlaces.h: where the player left a mod's windows, for the next time: mod-data/<id>/windows.json. The mod's own values are
// in other files (Storage.h). Portable: the standard library only.

#pragma once

#include "mods/Storage.h"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace patella::mods {

inline constexpr std::string_view WindowPlacesFile = "windows.json"; // the names of other files have a '-', or are "shared.json"

struct TWindowPlace {
	bool Open = true, Floats = false;
	int x = 0, y = 0, Width = 0, Height = 0; // 0 wide or high: as the mod or the page wants it
	bool Minimized = false;
	bool operator==(const TWindowPlace &) const = default;
};

class TWindowPlaces {
public:
	TWindowPlaces(const std::filesystem::path &Data, std::string_view Id) : Values(Data, Id, std::string(WindowPlacesFile)) {}

	// As TStoredValues::Read and Save.
	[[nodiscard]] std::string Read() { return Values.Read(); }
	[[nodiscard]] std::string Save() { return Values.Save(); }
	[[nodiscard]] bool IsChanged() const { return Values.IsChanged(); }

	// Nothing for a window that never was there. What can't be right in the file is as if it weren't there.
	[[nodiscard]] std::optional<TWindowPlace> Find(std::string_view Name) const;
	void Set(std::string_view Name, const TWindowPlace &Place);

private:
	TStoredValues Values;
};

} // namespace patella::mods

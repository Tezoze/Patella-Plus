// Skins.h: how the client looks, chosen on a page of its own in the options. A skin has no code: a folder in skins/ with skin.json, and
// style.rcss, which comes after all other styles, or pictures-772.png and so on, whose pixels go over the client's own picture of
// its frames and buttons in that version, or both. Portable: the standard library only. Text is UTF-8.

#pragma once

#include "mods/Package.h"

#include <expected>
#include <string>

namespace patella::mods {

// The bytes of its files; empty: it has none.
struct TSkinFiles {
	std::string Style, Picture;
	bool operator==(const TSkinFiles &) const = default;
};

// Package is one of FindSkins without a Problem. A picture for another version alone is no mistake: then both are empty. The error is
// a text for the player.
[[nodiscard]] std::expected<TSkinFiles, std::string> ReadSkin(const TPackage &Package, int Version);

} // namespace patella::mods

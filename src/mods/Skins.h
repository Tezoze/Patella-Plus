// Skins.h: how the client looks, chosen on a page of its own in the options. A skin has no code: a folder in skins/ with skin.json, and
// one or more of these: style.rcss, which comes after all other styles; images/, a PNG for each frame, button and icon that is another
// (SkinImages.h); pictures-772.png and so on, whose pixels go over the client's own picture of all of them in that version. Portable:
// the standard library only. Text is UTF-8.

#pragma once

#include "mods/Package.h"
#include "mods/SkinImages.h"

#include <expected>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace patella::mods {

// The bytes of its files; empty: it has none.
struct TSkinFiles {
	std::string Style, Picture;
	std::vector<TImageFile> Images;
	std::vector<std::string> Problems; // images that are left out, each a text for the player
	bool operator==(const TSkinFiles &) const = default;
};

// Package is one of FindSkins without a Problem. A picture for another version alone is no mistake: then both are empty. The error is
// a text for the player.
[[nodiscard]] std::expected<TSkinFiles, std::string> ReadSkin(const TPackage &Package, int Version);

// A new skin with these images, each a name as TImageFile's and a PNG. Its id, or a text for the player; then there is nothing of it.
[[nodiscard]] std::expected<std::string, std::string> WriteSkin(const std::filesystem::path &SkinsFolder, const std::vector<std::pair<std::string, std::string>> &Images);

} // namespace patella::mods

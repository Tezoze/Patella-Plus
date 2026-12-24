// Package.h: finds the mods in a folder and checks their mod.json. Portable: the standard library only. Text is UTF-8.

#pragma once

#include <expected>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace patella::mods {

// The only mod.json "api" this client knows.
inline constexpr int ModApiVersion = 1;
// One mod.json is read up to this size; a mod's whole folder may hold up to MaxModFolderBytes.
inline constexpr std::size_t MaxModJsonBytes = 1024 * 1024;
inline constexpr std::size_t MaxModFolderBytes = 16 * 1024 * 1024;

struct TPackage {
	std::string Id, Name, Version, Author;
	int Api = 0;
	std::vector<std::string> Permissions; // sorted; today only "act"
	std::filesystem::path Folder;
	std::string Problem; // not empty: it is listed but can't be switched on
};

// Every folder of ModsFolder, sorted by the folder's name: the ones with a Problem too, with the reason. No folder, an
// unreadable one, or a file in its place: empty. Never throws.
[[nodiscard]] std::vector<TPackage> FindPackages(const std::filesystem::path &ModsFolder);

// True when Path, an entry found in a folder, leads somewhere else: a symbolic link or a Windows junction. Also true if that
// cannot be told. Status is its symlink_status.
[[nodiscard]] bool IsLink(const std::filesystem::path &Path, const std::filesystem::file_status &Status);

// A file inside the mod's folder, as a path to open; the error is a text for the player. Name is written with '/', has no
// "..", is not absolute, and does not lead out through a symbolic link. Never throws.
[[nodiscard]] std::expected<std::filesystem::path, std::string> PathInside(const TPackage &Package, std::string_view Name);

} // namespace patella::mods

// Package.h: finds the mods in a folder and checks their mod.json and a module's module.json. Portable: the standard
// library only. Text is UTF-8.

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
	std::string Id, Name, Version, Author; // a module's Id has the "@" in front, which no mod's has
	int Api = 0;
	std::vector<std::string> Permissions; // sorted; today only "act"
	std::vector<std::string> Needs;       // a module's: the ids (without "@") of the modules it needs, in the order written
	std::string Replaces;                 // a module's: the id of the module it takes the place of
	std::filesystem::path Folder;         // a mod's; a module has none
	std::string Problem;                  // not empty: it is listed but can't be switched on
};

// Every folder of ModsFolder, sorted by the folder's name: the ones with a Problem too, with the reason. No folder, an
// unreadable one, or a file in its place: empty. Never throws.
[[nodiscard]] std::vector<TPackage> FindPackages(const std::filesystem::path &ModsFolder);
// The same for the skins, whose file is skin.json, without permissions.
[[nodiscard]] std::vector<TPackage> FindSkins(const std::filesystem::path &SkinsFolder);

// True when Path, an entry found in a folder, leads somewhere else: a symbolic link or a Windows junction. Also true if that
// cannot be told. Status is its symlink_status.
[[nodiscard]] bool IsLink(const std::filesystem::path &Path, const std::filesystem::file_status &Status);

// A file inside the mod's folder, as a path to open; the error is a text for the player. Name is written with '/', has no
// "..", is not absolute, and does not lead out through a symbolic link. Never throws.
[[nodiscard]] std::expected<std::filesystem::path, std::string> PathInside(const TPackage &Package, std::string_view Name);

// The empty text when Name can be a name inside a package's files, else the sentence for the player ("\"x\" is not ...").
// The same for a folder's files and for the client's own.
[[nodiscard]] std::string NameProblem(std::string_view Name);

// A path as UTF-8. May throw where the path has no UTF-8.
[[nodiscard]] std::string ToUtf8(const std::filesystem::path &Path);

// The path that UTF-8 text names. May throw where the text is no UTF-8.
[[nodiscard]] std::filesystem::path FromUtf8(std::string_view Text);

// 1 to 40 of a-z, 0-9, - and _.
[[nodiscard]] bool IsModuleId(std::string_view Id);

class IPackageFiles;

// A module's package from its module.json, which Files has, in the module's folder FolderName. Like a mod's, with the
// differences that the id may have '_', "version" is optional, "needs" and "replaces" are read and "permissions" refused.
// Never throws.
[[nodiscard]] TPackage ReadModule(IPackageFiles &Files, const std::string &FolderName);
// The same for one of the client's own skins and its skin.json.
[[nodiscard]] TPackage ReadOwnSkin(IPackageFiles &Files, const std::string &FolderName);

} // namespace patella::mods

// Files.h: where one package's files come from: a mod's or module's folder, or the client's own copy of a module; and how a
// change of them is seen.
// Portable: the standard library only. Text is UTF-8.

#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "mods/OwnModules.h"
#include "mods/Package.h"

namespace patella::mods {

class IPackageFiles {
public:
	virtual ~IPackageFiles() = default;
	// A text that is the same for every way of writing one file ("a.luau" and a link to it), and differs between files. The
	// file need not be there. The error is a text for the player, never empty. Never throws.
	virtual std::expected<std::string, std::string> Key(std::string_view Name) = 0;
	// The file's bytes, of at most MaxMB megabytes. The error is a text for the player, never empty. Never throws.
	virtual std::expected<std::string, std::string> Read(std::string_view Name, std::uintmax_t MaxMB) = 0;
};

// The files of Package.Folder, found by PathInside; a Key is the resolved path.
[[nodiscard]] std::shared_ptr<IPackageFiles> FolderFiles(TPackage Package);

// The files of Module among Files, which must outlive the result (the generated OwnFiles() does).
[[nodiscard]] std::shared_ptr<IPackageFiles> OwnPackageFiles(std::string_view Module, std::span<const TOwnFile> Files);

// One file of a package, as it was looked at.
struct TStamp {
	std::filesystem::path File;
	std::uintmax_t Size;
	std::filesystem::file_time_type Changed;
	bool operator==(const TStamp &) const = default;
};

// The files that make the package what it is, sorted. Nothing when they can't be told, for example while the folder is away.
[[nodiscard]] std::optional<std::vector<TStamp>> StampsOf(const std::filesystem::path &Folder);

// Whether an open page can have the file anew.
[[nodiscard]] bool IsStyleFile(const std::filesystem::path &File);
// Whether they differ in styles and pictures alone.
[[nodiscard]] bool IsStyleChange(const std::vector<TStamp> &One, const std::vector<TStamp> &Other);

} // namespace patella::mods

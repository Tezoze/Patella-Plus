// Files.h: where one package's files come from: a mod's or module's folder, or the client's own copy of a module.
// Portable: the standard library only. Text is UTF-8.

#pragma once

#include <cstdint>
#include <expected>
#include <memory>
#include <span>
#include <string>
#include <string_view>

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

} // namespace patella::mods

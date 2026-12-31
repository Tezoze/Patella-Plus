// PlayerFiles.h: reading and writing files in folders that are the player's. Portable: the standard library, and the C library to flush.

#pragma once

#include <cstddef>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace patella::mods {

// Not empty: Folder, which the player knows as Shown, is there and is something else than a folder: "mod-data/x is a link, not a folder".
[[nodiscard]] std::string NotAFolder(const std::filesystem::path &Folder, std::string_view Shown);

// Up to one byte more than MaxBytes; nothing when it can't be read.
[[nodiscard]] std::optional<std::string> ReadTextFile(const std::filesystem::path &Path, std::size_t MaxBytes);

// False: it is not there, or not whole.
[[nodiscard]] bool WriteTextFile(const std::filesystem::path &Path, std::string_view Text);

// Writes Text beside Path and then puts it in its place at once: whenever the client ends, one whole file is there. False: Path
// is as it was. MayReplace, if there is one, is asked last, when only the renaming is left to do. IsFlushed: waits until the
// disk has the text, so that a power cut can't leave an empty file in Path's place. IsPrivate: on Linux only the player's own
// account can read it.
[[nodiscard]] bool PutTextFile(const std::filesystem::path &Path, std::string_view Text, const std::function<bool()> &MayReplace = {},
	bool IsFlushed = false, bool IsPrivate = false);

// A name for what isn't finished: "0123456789abcdef.tmp", new each time.
[[nodiscard]] std::string TemporaryName();
[[nodiscard]] bool IsTemporaryName(const std::filesystem::path &Name);

} // namespace patella::mods

// ModuleFolder.h: the folder modules/, where the player finds the client's own modules and changes them. The client writes its
// files there and brings them up to date, but never replaces or removes one that it didn't write. Portable: the standard
// library only.

#pragma once

#include <filesystem>
#include <functional>
#include <map>
#include <span>
#include <string>
#include <string_view>

#include "mods/OwnModules.h"

namespace patella::mods {

enum class TModuleState {
	Own,       // as in the executable
	Changed,   // by the player; the client's has not changed since
	Outdated,  // by the player, and the client has a newer one
	Removed,   // by the player: the whole folder is gone
	Unwritable // a link, or a folder that can't be written: the copy inside runs
};

// Writes, updates and removes what the client may, and answers for each module of Files. What was written is remembered in
// Folder/.client.json. While that can't be read, nothing is written, and what isn't as in the executable is Unwritable. The player's
// own modules aren't in the answer. Never throws.
[[nodiscard]] std::map<std::string, TModuleState, std::less<>> UpdateModules(const std::filesystem::path &Folder, std::span<const TOwnFile> Files);

// The state now; writes nothing. So Own is also an unchanged module that still has to be updated, even where that can't be
// done: only UpdateModules finds that out. Removed is any module that isn't there. One that Files doesn't have is the
// player's: Changed. Never throws.
[[nodiscard]] TModuleState ModuleState(const std::filesystem::path &Folder, std::string_view Module, std::span<const TOwnFile> Files);

// Puts the client's own module in the place of the player's, which becomes Module.old, or .old2 and so on. Not empty: why not,
// a line for the player, and the player's is where it was, or the text says where it is. Never throws.
[[nodiscard]] std::string RestoreModule(const std::filesystem::path &Folder, std::string_view Module, std::span<const TOwnFile> Files);

// A folder of modules/ that is never loaded: an old one that RestoreModule put aside ("corelib.old2"), or an unfinished new one.
[[nodiscard]] bool IsSetAside(std::string_view FolderName);

} // namespace patella::mods

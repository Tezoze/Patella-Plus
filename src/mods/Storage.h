// Storage.h: the values a mod keeps between its starts, one file of them for each character and one for all. Portable: the
// standard library, and Luau in Storage.cpp.

#pragma once

#include "mods/Json.h"

#include <cstddef>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>

struct lua_State;

namespace patella::mods {

// Of one file, as it is written.
inline constexpr std::size_t MaxStoredBytes = std::size_t{1} << 20;

inline constexpr std::string_view SharedValuesFile = "shared.json";
// "antica-sir%20bob.json", which no other character has and every system can have. The names are UTF-8.
[[nodiscard]] std::string CharacterValuesFile(std::string_view World, std::string_view Character);

// One file of values and what is in it. The texts that say what is wrong are for the player or the mod's author.
class TStoredValues {
public:
	// The file is Data/Id/FileName; the folders are made when something is saved.
	TStoredValues(const std::filesystem::path &Data, std::string_view Id, std::string InFileName);

	// Reads the file; there may be none. A damaged one is renamed to FileName.broken, or .broken2 and so on: then the result says so to the player.
	[[nodiscard]] std::string Read();
	// The two halves of Read: Look changes nothing on the disk, and PutAside does what it left: it renames a damaged file, with
	// Read's answer. In between the values can be used, but not saved.
	void Look();
	[[nodiscard]] std::string PutAside();
	// Why the file can't be read. Until another Read succeeds, nothing can be kept and nothing is written over it.
	[[nodiscard]] const std::string &Problem() const { return ReadProblem; }

	// Both run in a mod's call, within its limits, and run none of its code. Name is UTF-8.
	// Pushes a copy of the value, or nil.
	void Push(lua_State *L, std::string_view Name) const;
	// Keeps a copy of the value at Index; nil removes the old one. Not empty: why it can't be kept, and the old one stays.
	[[nodiscard]] std::string Keep(lua_State *L, int Index, std::string_view Name);

	// For the client's own values, without Luau. Keep: false when they become too large; then the old one stays.
	[[nodiscard]] std::optional<TJson> Find(std::string_view Name) const;
	bool Keep(std::string_view Name, const TJson &Value);
	[[nodiscard]] std::size_t Count() const { return Values.size(); }

	[[nodiscard]] std::filesystem::path Path() const { return Folder / FileName; }
	[[nodiscard]] bool IsChanged() const { return Changed; } // since it was read or saved
	void Leave() { Changed = false; }                        // another has a copy of the values, and saves them
	// Writes the file. Not empty: what is wrong; the old file is still there and IsChanged stays true.
	[[nodiscard]] std::string Save();

private:
	void RemoveOldTemporaries() const;
	// Takes over what the file's text says; false: it is damaged.
	bool TakeOver(const std::string &Text);
	void Put(std::string Key, std::string Text);
	[[nodiscard]] std::size_t SizeWithout(const std::string &Key) const;

	std::filesystem::path Folder;
	std::string FileName;
	std::string ShownFolder; // "mod-data/exp-tracker"
	// JSON by JSON: "\"name\"" to "[1,2]". A tree of values would take fifty times the memory of its text.
	std::map<std::string, std::string, std::less<>> Values;
	std::size_t Size; // of the file with these values
	std::string ReadProblem;
	bool Changed = false;
	bool Damaged = false; // the file is, and still in its place
};

} // namespace patella::mods

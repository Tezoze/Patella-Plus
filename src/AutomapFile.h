// AutomapFile.h: a server's whole automap in one compressed file (AutomapFile.cpp), instead of the original's file for
// every area. Portable: the standard library and miniz only.
//
// The file, its numbers little-endian:
//
//	"PATMAP01"                          "PATMAP" and other digits are a later client's format
//	and for each area, in any order:
//	"PMB1", bx (2), by (2), bz (1)      as in the old file's name, <bx><by><bz>.map
//	length (4), packed length (4)
//	CRC-32 of these 17 bytes (4), CRC-32 of the packed bytes (4)
//	the old file's bytes, packed with zlib
//
// Areas are found again after damage by their "PMB1" and the header's CRC-32, so damage costs no other area.

#pragma once

#include <compare>
#include <cstddef>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace patella {

struct TAutomapKey {
	int bx; // as in the old file's name: 0-999, 0-999, 0-99
	int by;
	int bz;
	auto operator<=>(const TAutomapKey &) const = default;
};

// "127.0.0.1_7171.automap": in lower case; anything but a-z, 0-9, '.' and '-' becomes %XX.
[[nodiscard]] std::string AutomapFileName(std::string_view Host, int Port);

// Whether Folder has an automap file of any server.
[[nodiscard]] bool HasAutomapFiles(const std::filesystem::path &Folder);

// The areas are held packed, some 700 bytes each. No function throws, std::bad_alloc aside.
class TAutomapFile {
public:
	enum class TOpened {
		New, // no file yet
		Whole,
		Damaged, // what is still whole is there; Save keeps the damaged file as "<name>.damaged"
		Refused, // it can't be read, or is a later client's: never written
	};

	// Forgets what it held.
	TOpened Open(const std::filesystem::path &File);
	// Holds nothing then, and saves nowhere.
	void Close();

	// The bytes of the area's old file.
	[[nodiscard]] std::optional<std::string> Get(const TAutomapKey &Key) const;
	// False: not the size of an area, or no such area.
	bool Put(const TAutomapKey &Key, std::string_view Bytes);

	[[nodiscard]] bool IsChanged() const;
	// Writes all areas if one has changed. What another client has saved in the meantime stays, but for the areas changed
	// here. False: not saved; the file is as it was.
	[[nodiscard]] bool Save();

	// Takes over the original's files in Folder, <bx><by><bz>.map, which stay as they are. Returns how many.
	int ImportOldFiles(const std::filesystem::path &Folder);

private:
	struct TBlock {
		std::string Packed;
		std::size_t Length = 0;
		bool Changed = false;
	};
	using TBlocks = std::map<TAutomapKey, TBlock>;

	static TOpened Read(const std::filesystem::path &File, std::string &Bytes, TBlocks &Found);

	std::filesystem::path Path;
	bool IsRefused = false;
	TBlocks Blocks;
};

} // namespace patella

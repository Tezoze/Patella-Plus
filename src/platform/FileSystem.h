// FileSystem.h: IFileSystem, the platform's files. Portable: the C library and std::filesystem only.
//
// The client's files are opened by name, a name in the client's text (Windows-1252; types/File.h): the script and
// binary files of Script.cpp (Tibia.dat, Tibia.spr, Tibia.pic, Tibia.cfg, the automap, the options), the saved
// channels of Chats.cpp, Preferences.cpp's test whether Tibia.cfg is there, Patella.ini (settings/Settings.h)
// and the developer log's file (log/Log.h). Each goes through the process's IFileSystem (platform/Platform.h), which
// is TDataFileSystem: the files of the data folder (Patella.ini of the settings folder), with the original names found
// without regard to ASCII case where asked (Linux). Until the client's start-up sets its folders
// (settings::ChooseLocations, Player.cpp InitInstance), and wherever the data folder is the working folder, it opens
// the working folder's files as the original did (TFile::Open, std::filesystem).
//
// It is portable, so the platform's file system is the same code on every system; what is Windows' is TFile's (its
// UTF-16 names, _wfsopen).

#pragma once

#include "BuildConfig.h"
#include "compat/msvc.h"
#include "types/Cp1252.h"
#include "types/File.h"

#include <cerrno>
#include <cstddef>
#include <filesystem>
#include <optional>
#include <string_view>
#include <system_error>
#include <utility>

namespace patella::platform {

class IFileSystem {
public:
	IFileSystem() = default;
	IFileSystem(const IFileSystem &) = delete;
	IFileSystem &operator=(const IFileSystem &) = delete;
	IFileSystem(IFileSystem &&) = delete;
	IFileSystem &operator=(IFileSystem &&) = delete;

	// TFile::Open(Name, Access, Content) of the file Name (the client's text): false where it failed, with errno.
	virtual bool Open(TFile &File, const char *Name, TFile::TAccess Access, TFile::TContent Content) = 0;
	// True when the file Name is there (std::filesystem::exists; false where it cannot be told).
	[[nodiscard]] virtual bool Exists(const char *Name) = 0;
	// Patella-Plus: the path Open opens Name at. Throws std::bad_alloc.
	[[nodiscard]] virtual std::filesystem::path PathOf(std::string_view Name) const = 0;
	// Patella-Plus, not in the original: Tibia.dat, Tibia.spr and Tibia.pic from Folder (ASCII, relative to the data
	// folder: data/800) where it holds Tibia.dat, else, and with nullptr, from the data folder. True where Folder was
	// taken.
	virtual bool SetGameDataFolder(const char *Folder) = 0;
	// Patella-Plus: Folder (as SetGameDataFolder's) holds Tibia.dat; nothing changes.
	[[nodiscard]] virtual bool HasGameDataFolder(const char *Folder) = 0;

protected:
	// Never destroyed through the interface (Clock.h's IClock).
	~IFileSystem() = default;
};

// The path of a name in the client's text: its UTF-16 on Windows, its UTF-8 elsewhere (as TFile::Open opens it).
inline std::filesystem::path PathOfName(std::string_view Name)
{
#if defined(_WIN32)
	return {patella::text::Cp1252ToWide(Name)};
#else
	return {patella::text::Cp1252ToUtf8(Name)};
#endif
}

// The fork's settings file (settings/Settings.h's FileName), which TDataFileSystem opens in its settings folder; every
// other name is the data folder's.
inline constexpr const char *SettingsFileName = patella::buildconfig::SettingsFileName; // Patella.ini unless a developer changed it

// Patella-Plus: beside it, the settings the client last started with (settings::Prepare): Patella.ini.backup.
inline constexpr std::string_view SettingsBackupEnding = ".backup";

// Equal without regard to ASCII case (A-Z and a-z only: the original names are ASCII, and a byte or unit outside ASCII
// is compared as it is), in the system's form of a name (std::filesystem::path's value_type).
template <class Char>
[[nodiscard]] constexpr bool SameNameNoCase(std::basic_string_view<Char> Left, std::basic_string_view<Char> Right) noexcept
{
	if (Left.size() != Right.size())
		return false;
	const auto Lower = [](Char Unit) {
		return (Unit >= Char('A') && Unit <= Char('Z')) ? static_cast<Char>(Unit - Char('A') + Char('a')) : Unit;
	};
	for (std::size_t i = 0; i < Left.size(); i++)
		if (Lower(Left[i]) != Lower(Right[i]))
			return false;
	return true;
}

// The path of Relative in Folder (the working folder when empty) with each of Relative's parts as it is on the disk:
// the part as written where it is there, else the folder's entry of the same name without regard to ASCII case (the
// first in name order, where there are several), else the part as written (a file to create, or one that is not there:
// opening it fails as it did). An absolute Relative is looked up from its root. Throws what std::filesystem::path
// throws (std::bad_alloc); a folder that cannot be read has no other entries.
// GCC's analyzer (-fanalyzer) follows a std::filesystem::path copy whose string throws length_error into "use of
// uninitialized value" after the throw: a false positive of its exception paths through libstdc++.
PATELLA_GCC_DIAGNOSTIC("GCC diagnostic push")
PATELLA_GCC_DIAGNOSTIC("GCC diagnostic ignored \"-Wanalyzer-use-of-uninitialized-value\"")
inline std::filesystem::path FindNoCase(const std::filesystem::path &Folder, const std::filesystem::path &Relative)
{
	std::filesystem::path Current = Relative.has_root_path() ? Relative.root_path() : Folder;
	for (const std::filesystem::path &Part : Relative.relative_path()) {
		std::filesystem::path Next = Current / Part;
		std::error_code Error;
		if (Part.empty() || Part == "." || Part == ".." || std::filesystem::exists(Next, Error)) {
			Current = std::move(Next);
			continue;
		}
		std::optional<std::filesystem::path> Found;
		std::filesystem::directory_iterator Entries(Current.empty() ? std::filesystem::path(".") : Current, Error);
		for (; !Error && Entries != std::filesystem::directory_iterator(); Entries.increment(Error)) {
			std::filesystem::path Name = Entries->path().filename();
			if (SameNameNoCase<std::filesystem::path::value_type>(Name.native(), Part.native())
				&& (!Found || Name.native() < Found->native()))
				Found = std::move(Name);
		}
		Current /= Found ? *Found : Part;
	}
	return Current;
}
PATELLA_GCC_DIAGNOSTIC("GCC diagnostic pop")

// Where TDataFileSystem opens the client's files.
struct TFileLocations {
	std::filesystem::path Data;     // Tibia.dat, .spr, .pic, Tibia.cfg, the automap, the channels; empty: the working folder
	std::filesystem::path Settings; // Patella.ini (SettingsFileName); empty: the data folder
	bool CaseInsensitive = false;   // the names found without regard to ASCII case (FindNoCase): Linux's
};

// The client's files in the data folder, Patella.ini in the settings folder (TFileLocations). With the default
// locations (the working folder, the names as written), Open is TFile::Open and Exists std::filesystem::exists.
class TDataFileSystem final : public IFileSystem {
public:
	TDataFileSystem() = default;
	explicit TDataFileSystem(TFileLocations Locations) : Where(std::move(Locations)) {}

	// Set once, by the client's start-up, before the first file is opened.
	void SetLocations(TFileLocations Locations) { Where = std::move(Locations); }

	bool Open(TFile &File, const char *Name, TFile::TAccess Access, TFile::TContent Content) override
	{
		if (Name == nullptr || Plain())
			return File.Open(Name, Access, Content);
		try {
			const std::filesystem::path Path = PathOf(Name);
			return File.OpenSystemName(Path.c_str(), Access, Content);
		} catch (...) { // std::bad_alloc of the path
			errno = ENOMEM;
			return false;
		}
	}
	bool SetGameDataFolder(const char *Folder) override
	{
		std::optional<std::filesystem::path> Found = GameDataPath(Folder);
		GameData = Found ? std::move(*Found) : std::filesystem::path();
		return Found.has_value();
	}
	[[nodiscard]] bool HasGameDataFolder(const char *Folder) override { return GameDataPath(Folder).has_value(); }
	[[nodiscard]] bool Exists(const char *Name) override
	{
		std::error_code Error;
		try {
			return std::filesystem::exists(Plain() ? PathOfName(Name) : PathOf(Name), Error);
		} catch (...) { // std::bad_alloc of the path
			return false;
		}
	}

	// The path Name (the client's text) opens: in the settings folder for SettingsFileName and its backup, else in the data folder;
	// found without regard to ASCII case (FindNoCase) where CaseInsensitive.
	[[nodiscard]] std::filesystem::path PathOf(std::string_view Name) const override
	{
		const std::filesystem::path Relative = PathOfName(Name);
		const std::string_view Settled = Name.ends_with(SettingsBackupEnding) ? Name.substr(0, Name.size() - SettingsBackupEnding.size()) : Name;
		const bool Settings = SameNameNoCase<char>(Settled, SettingsFileName) && !Where.Settings.empty();
		const bool Game = !GameData.empty() && IsGameDataName(Name);
		const std::filesystem::path &Folder = Settings ? Where.Settings : (Game ? GameData : Where.Data);
		return Where.CaseInsensitive ? FindNoCase(Folder, Relative) : Folder / Relative;
	}

	// Patella-Plus: the folder that Patella.ini is in, for the folders beside it.
	[[nodiscard]] std::filesystem::path SettingsFolder() const
	{
		if (!Where.Settings.empty())
			return Where.Settings;
		if (!Where.Data.empty())
			return Where.Data;
		std::error_code Error;
		return std::filesystem::current_path(Error); // empty where it fails: the working folder too
	}

private:
	TFileLocations Where;
	std::filesystem::path GameData; // Patella-Plus: SetGameDataFolder's; empty: the data folder

	[[nodiscard]] bool Plain() const { return Where.Data.empty() && Where.Settings.empty() && !Where.CaseInsensitive && GameData.empty(); }
	// The path of Folder (relative to the data folder) where it holds Tibia.dat.
	[[nodiscard]] std::optional<std::filesystem::path> GameDataPath(const char *Folder) const
	{
		if (Folder == nullptr || *Folder == 0)
			return std::nullopt;
		try {
			std::error_code Error;
			const std::filesystem::path Base = Where.Data.empty() ? std::filesystem::current_path(Error) : Where.Data;
			if (Error)
				return std::nullopt;
			std::filesystem::path Candidate = Where.CaseInsensitive ? FindNoCase(Base, PathOfName(Folder)) : Base / PathOfName(Folder);
			const std::filesystem::path DataFile = Where.CaseInsensitive ? FindNoCase(Candidate, PathOfName(patella::buildconfig::DataFileName))
																		 : Candidate / PathOfName(patella::buildconfig::DataFileName);
			if (!std::filesystem::is_regular_file(DataFile, Error))
				return std::nullopt;
			return Candidate;
		} catch (...) { // std::bad_alloc of a path
			return std::nullopt;
		}
	}
	// Tibia.dat, Tibia.spr, Tibia.pic or Objects.tbl (BuildConfig.h's names), the files of a client version.
	[[nodiscard]] static bool IsGameDataName(std::string_view Name)
	{
		return SameNameNoCase<char>(Name, patella::buildconfig::DataFileName) || SameNameNoCase<char>(Name, patella::buildconfig::SpriteFileName)
			|| SameNameNoCase<char>(Name, patella::buildconfig::PictureFileName) || SameNameNoCase<char>(Name, patella::buildconfig::ObjectTableFileName);
	}
};

} // namespace patella::platform

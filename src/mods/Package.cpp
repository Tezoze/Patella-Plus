#include "mods/Package.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <map>
#include <system_error>

#include "mods/Files.h"
#include "mods/Json.h"

namespace patella::mods {

namespace {

namespace fs = std::filesystem;

enum class TWhat { Mod,
	Module,
	Skin };

// The name of the file a package is read from.
const char *JsonFile(TWhat What)
{
	return What == TWhat::Module ? "module.json" : What == TWhat::Skin ? "skin.json"
																	   : "mod.json";
}

constexpr std::size_t MaxTextBytes = 60;
// Empty files add nothing to the size, so the number of entries is limited too.
constexpr std::size_t MaxModFolderEntries = 10000;
constexpr std::size_t MaxIdBytes = 40;
constexpr std::size_t MaxNameBytes = 200;
constexpr std::size_t ShownBytes = 40;

bool IsControl(char Character)
{
	const auto Code = static_cast<unsigned char>(Character);
	return Code < 0x20 || Code == 0x7F;
}

// Text for a message to the player: no control character, no bytes that are not UTF-8, shortened.
std::string Shown(std::string_view Text)
{
	std::string Out;
	for (const char Character : Text.substr(0, ShownBytes)) {
		Out += IsControl(Character) ? '?' : Character;
	}
	if (Text.size() > ShownBytes) {
		// Not in the middle of a character.
		while (!Out.empty() && (static_cast<unsigned char>(Out.back()) & 0xC0u) == 0x80u) {
			Out.pop_back();
		}
		if (!Out.empty() && static_cast<unsigned char>(Out.back()) >= 0xC0u) {
			Out.pop_back();
		}
		Out += "...";
	}
	if (!IsValidUtf8(Out)) {
		for (char &Character : Out) {
			if (static_cast<unsigned char>(Character) >= 0x80u) {
				Character = '?';
			}
		}
	}
	return Out;
}

std::string LowerAscii(std::string Text)
{
	for (char &Character : Text) {
		if (Character >= 'A' && Character <= 'Z') {
			Character = static_cast<char>(Character - 'A' + 'a');
		}
	}
	return Text;
}

bool IsSimpleText(std::string_view Text, std::size_t MaxBytes)
{
	return Text.size() <= MaxBytes && IsValidUtf8(Text) && std::ranges::none_of(Text, IsControl);
}

// A module's id may have '_' too.
bool IsValidId(std::string_view Id, bool IsModule)
{
	return !Id.empty() && Id.size() <= MaxIdBytes && std::ranges::all_of(Id, [IsModule](char Character) { return (Character >= 'a' && Character <= 'z') || (Character >= '0' && Character <= '9') || Character == '-' || (IsModule && Character == '_'); });
}

// A name Windows would treat as a device or would change: CON, "main.luau " and so on. Refused on every system, so a mod
// works the same everywhere.
bool IsWindowsTrouble(std::string_view Part)
{
	if (Part.ends_with('.') || Part.ends_with(' ')) {
		return true;
	}
	std::string Stem = LowerAscii(std::string(Part.substr(0, Part.find('.'))));
	// "con .txt" is CON for Windows.
	while (Stem.ends_with(' ')) {
		Stem.pop_back();
	}
	if (Stem == "con" || Stem == "prn" || Stem == "aux" || Stem == "nul" || Stem == "conin$" || Stem == "conout$") {
		return true;
	}
	return Stem.size() == 4 && (Stem.starts_with("com") || Stem.starts_with("lpt")) && Stem[3] >= '0' && Stem[3] <= '9';
}

// The empty text when Name can be a name inside a folder.
std::string NameReason(std::string_view Name)
{
	if (Name.empty() || Name.size() > MaxNameBytes || !IsValidUtf8(Name) || std::ranges::any_of(Name, IsControl)) {
		return "is not a usable file name";
	}
	if (Name.front() == '/' || Name.find('\\') != std::string_view::npos || Name.find(':') != std::string_view::npos) {
		return "is not a name inside the mod's folder (write it with '/', without a drive)";
	}
	for (std::size_t Start = 0; Start <= Name.size();) {
		std::size_t End = Name.find('/', Start);
		if (End == std::string_view::npos) {
			End = Name.size();
		}
		const std::string_view Part = Name.substr(Start, End - Start);
		if (Part.empty() || Part == "." || Part == "..") {
			return "is not a name inside the mod's folder";
		}
		if (IsWindowsTrouble(Part)) {
			return "has a part that Windows would change or treat as a device";
		}
		Start = End + 1;
	}
	return {};
}

// Folder/Name with every link resolved, if that is still inside Folder.
std::expected<fs::path, std::string> ResolveInside(const fs::path &Folder, std::string_view Name)
{
	if (std::string Problem = NameProblem(Name); !Problem.empty()) {
		return std::unexpected(std::move(Problem));
	}
	if (Folder.empty()) {
		return std::unexpected("the mod's folder is not known");
	}
	std::error_code Error;
	const fs::path Base = fs::weakly_canonical(Folder, Error);
	if (Error) {
		return std::unexpected("the mod's folder cannot be read");
	}
	// weakly_canonical leaves a link that leads nowhere as it is, and the file made through it would be outside: every part
	// that is a link must lead somewhere.
	fs::path Walked = Base;
	for (std::size_t Start = 0; Start <= Name.size();) {
		std::size_t End = Name.find('/', Start);
		if (End == std::string_view::npos) {
			End = Name.size();
		}
		Walked /= FromUtf8(Name.substr(Start, End - Start));
		Start = End + 1;
		const fs::file_status Link = fs::symlink_status(Walked, Error);
		// A part that is not there is no link; some libraries also set the error code for it.
		if (Link.type() == fs::file_type::not_found) {
			break;
		}
		if (Error) {
			return std::unexpected("\"" + Shown(Name) + "\" cannot be read");
		}
		// It is there but what it leads to is not. Not asked by type: a junction has none that every library knows.
		if (!fs::exists(Walked, Error)) {
			return std::unexpected("\"" + Shown(Name) + "\" is a link that leads nowhere");
		}
	}
	fs::path Target = fs::weakly_canonical(Base / FromUtf8(Name), Error);
	if (Error) {
		return std::unexpected("\"" + Shown(Name) + "\" cannot be read");
	}
	const fs::path Relative = Target.lexically_relative(Base);
	if (Relative.empty() || Relative == "." || *Relative.begin() == "..") {
		return std::unexpected("\"" + Shown(Name) + "\" leads out of the mod's folder");
	}
	return Target;
}

// The size of everything in Folder, links not followed, up to the limit.
std::string FolderProblem(const fs::path &Folder)
{
	std::error_code Error;
	fs::recursive_directory_iterator Iterator(Folder, fs::directory_options::none, Error);
	if (Error) {
		return "the mod's folder cannot be read";
	}
	std::uintmax_t Total = 0;
	std::size_t Entries = 0;
	for (const fs::recursive_directory_iterator End; Iterator != End; Iterator.increment(Error)) {
		if (Error) {
			return "the mod's folder cannot be read completely";
		}
		if (++Entries > MaxModFolderEntries) {
			return "the mod's folder has too many files";
		}
		std::error_code StatusError;
		const fs::file_status Status = Iterator->symlink_status(StatusError);
		if (!StatusError && IsLink(Iterator->path(), Status)) {
			// Not walked, not counted.
			Iterator.disable_recursion_pending();
			continue;
		}
		if (StatusError || !fs::is_regular_file(Status)) {
			continue;
		}
		const std::uintmax_t Size = Iterator->file_size(StatusError);
		if (!StatusError) {
			Total += Size;
			if (Total > MaxModFolderBytes) {
				return "the mod's folder is larger than 16 MB";
			}
		}
	}
	if (Error) {
		return "the mod's folder cannot be read completely";
	}
	return {};
}

// The text of the file Name (mod.json or skin.json), or the Problem.
std::expected<std::string, std::string> ReadJson(const fs::path &Folder, const std::string &Name)
{
	const auto Resolved = ResolveInside(Folder, Name);
	if (!Resolved) {
		return std::unexpected(Name + " leads out of the mod's folder");
	}
	std::error_code Error;
	const fs::file_status Status = fs::status(*Resolved, Error);
	if (Status.type() == fs::file_type::not_found) {
		return std::unexpected(Name + " is missing");
	}
	if (Error) {
		return std::unexpected(Name + " cannot be read");
	}
	if (!fs::is_regular_file(Status)) {
		return std::unexpected(Name + " is not a file");
	}
	const std::uintmax_t Size = fs::file_size(*Resolved, Error);
	if (Error) {
		return std::unexpected(Name + " cannot be read");
	}
	if (Size > MaxModJsonBytes) {
		return std::unexpected(Name + " is larger than 1 MB");
	}
	std::ifstream File(*Resolved, std::ios::binary);
	if (!File) {
		return std::unexpected(Name + " cannot be read");
	}
	// One byte more than allowed: a file that grew since file_size.
	std::string Text(MaxModJsonBytes + 1, '\0');
	File.read(Text.data(), static_cast<std::streamsize>(Text.size()));
	if (File.bad()) {
		return std::unexpected(Name + " cannot be read");
	}
	Text.resize(static_cast<std::size_t>(File.gcount()));
	if (Text.size() > MaxModJsonBytes) {
		return std::unexpected(Name + " is larger than 1 MB");
	}
	return Text;
}

using TObject = std::map<std::string, TJson>;

const TJson *Find(const TObject &Object, const char *Key)
{
	const auto Found = Object.find(Key);
	return Found == Object.end() ? nullptr : &Found->second;
}

// A text member of mod.json; a wrong one (or a missing Required one) sets Problem, unless it is set already.
void ReadText(const TObject &Object, const char *Key, bool Required, std::string &Value, std::string &Problem, TWhat What)
{
	if (!Problem.empty()) {
		return;
	}
	const TJson *Member = Find(Object, Key);
	if (Member == nullptr) {
		if (Required) {
			Problem = std::string(JsonFile(What)) + " has no \"" + Key + "\"";
		}
		return;
	}
	const auto *Text = std::get_if<std::string>(&Member->Value);
	if (Text == nullptr || !IsSimpleText(*Text, MaxTextBytes) || (Required && Text->empty())) {
		Problem = std::string(JsonFile(What)) + ": \"" + Key + "\" must be a text of up to 60 bytes without line breaks" + (Required ? ", not empty" : "");
		return;
	}
	Value = *Text;
}

// A module's "needs" and "replaces": plain ids of other modules.
void ReadModuleLinks(const TObject &Object, const std::string &Id, TPackage &Package)
{
	if (const TJson *Needs = Find(Object, "needs")) {
		const auto *List = std::get_if<std::vector<TJson>>(&Needs->Value);
		const std::string Wrong = "module.json: \"needs\" must be a list of module ids";
		if (List == nullptr) {
			Package.Problem = Wrong;
			return;
		}
		for (const TJson &Item : *List) {
			const auto *Need = std::get_if<std::string>(&Item.Value);
			if (Need == nullptr || !IsModuleId(*Need)) {
				Package.Problem = Wrong;
				return;
			}
			if (*Need == Id) {
				Package.Problem = "module.json: \"needs\" names the module itself";
				return;
			}
			if (std::ranges::find(Package.Needs, *Need) != Package.Needs.end()) {
				Package.Problem = "module.json: \"needs\" names \"" + *Need + "\" twice";
				return;
			}
			Package.Needs.push_back(*Need);
		}
	}
	if (const TJson *Replaces = Find(Object, "replaces")) {
		const auto *Replaced = std::get_if<std::string>(&Replaces->Value);
		if (Replaced == nullptr || !IsModuleId(*Replaced)) {
			Package.Problem = "module.json: \"replaces\" must be a module id";
			return;
		}
		if (*Replaced == Id) {
			Package.Problem = "module.json: \"replaces\" names the module itself";
			return;
		}
		Package.Replaces = *Replaced;
	}
}

// Fills Package from the text of mod.json, module.json or skin.json; Package.Problem is set on the first thing wrong.
void ReadPackage(const std::string &Text, const std::string &FolderName, TPackage &Package, TWhat What)
{
	const bool IsModule = What == TWhat::Module;
	const std::string File = JsonFile(What);
	auto Json = ParseJson(Text);
	if (!Json) {
		Package.Problem = File + ", " + Json.error();
		return;
	}
	const auto *Object = std::get_if<TObject>(&Json->Value);
	if (Object == nullptr) {
		Package.Problem = File + " is not an object";
		return;
	}
	std::string Id;
	ReadText(*Object, "id", true, Id, Package.Problem, What);
	ReadText(*Object, "name", true, Package.Name, Package.Problem, What);
	if (!Package.Problem.empty()) {
		return;
	}
	ReadText(*Object, "version", !IsModule, Package.Version, Package.Problem, What);
	ReadText(*Object, "author", false, Package.Author, Package.Problem, What);
	if (!Package.Problem.empty()) {
		return;
	}
	if (!IsValidId(Id, IsModule)) {
		Package.Problem = "the id \"" + Shown(Id) + (IsModule ? "\" is not allowed (1 to 40 of a-z, 0-9, - and _)" : "\" is not allowed (1 to 40 of a-z, 0-9 and -)");
		return;
	}
	Package.Id = IsModule ? "@" + Id : Id;
	if (Id != LowerAscii(FolderName)) {
		Package.Problem = "the id \"" + Id + "\" is not the folder's name \"" + FolderName + "\"";
		return;
	}
	const TJson *Api = Find(*Object, "api");
	if (Api == nullptr) {
		Package.Problem = File + " has no \"api\"";
		return;
	}
	const auto *Number = std::get_if<double>(&Api->Value);
	if (Number == nullptr || std::trunc(*Number) != *Number || *Number < 1 || *Number > 1e9) {
		Package.Problem = File + ": \"api\" must be a whole number from 1";
		return;
	}
	Package.Api = static_cast<int>(*Number);
	if (Package.Api > ModApiVersion) {
		Package.Problem = "made for a newer client (api " + std::to_string(Package.Api) + ")";
		return;
	}
	const TJson *Permissions = Find(*Object, "permissions");
	if (What != TWhat::Mod) {
		if (Permissions != nullptr)
			Package.Problem = File + ": \"permissions\" are for mods";
		else if (IsModule)
			ReadModuleLinks(*Object, Id, Package);
		return;
	}
	if (Permissions != nullptr) {
		const auto *List = std::get_if<std::vector<TJson>>(&Permissions->Value);
		if (List == nullptr) {
			Package.Problem = "mod.json: \"permissions\" must be a list of texts";
			return;
		}
		for (const TJson &Item : *List) {
			const auto *Word = std::get_if<std::string>(&Item.Value);
			if (Word == nullptr) {
				Package.Problem = "mod.json: \"permissions\" must be a list of texts";
				return;
			}
			if (*Word != "act") {
				Package.Problem = "unknown permission \"" + Shown(*Word) + "\"";
				return;
			}
			Package.Permissions.push_back(*Word);
		}
		std::ranges::sort(Package.Permissions);
		const auto Same = std::ranges::unique(Package.Permissions);
		Package.Permissions.erase(Same.begin(), Same.end());
	}
}

// The folder's name as UTF-8, and false where it has none (a name the conversion refuses): then "?".
std::string FolderNameOf(const fs::path &Folder, bool &Usable)
{
	Usable = true;
	try {
		return ToUtf8(Folder.filename());
	} catch (...) {
		Usable = false;
	}
	return "?";
}

TPackage ReadFolder(const fs::path &Folder, const std::string &FolderName, bool NameUsable, TWhat What)
{
	TPackage Package;
	Package.Folder = Folder;
	if (!NameUsable || !IsSimpleText(FolderName, MaxTextBytes) || FolderName.empty()) {
		Package.Problem = "the folder's name is too long or has characters a mod's folder may not have";
		return Package;
	}
	Package.Name = FolderName;
	Package.Problem = FolderProblem(Folder);
	if (!Package.Problem.empty()) {
		return Package;
	}
	const auto Text = ReadJson(Folder, JsonFile(What));
	if (!Text) {
		Package.Problem = Text.error();
		return Package;
	}
	ReadPackage(*Text, FolderName, Package, What);
	return Package;
}

} // namespace

std::string NameProblem(std::string_view Name)
{
	const std::string Reason = NameReason(Name);
	return Reason.empty() ? std::string() : "\"" + Shown(Name) + "\" " + Reason;
}

std::string ToUtf8(const fs::path &Path)
{
	const std::u8string Text = Path.u8string();
	return std::string(reinterpret_cast<const char *>(Text.data()), Text.size());
}

fs::path FromUtf8(std::string_view Text)
{
	return fs::path(std::u8string(reinterpret_cast<const char8_t *>(Text.data()), Text.size()));
}

bool IsModuleId(std::string_view Id)
{
	return IsValidId(Id, true);
}

// MSVC's library reports a junction as a type of its own, neither link nor folder, and others report it as a folder. So
// whatever is no file must resolve to its parent's resolved path plus its own name.
bool IsLink(const fs::path &Path, const fs::file_status &Status)
{
	if (fs::is_symlink(Status)) {
		return true;
	}
	if (fs::is_regular_file(Status) || Status.type() == fs::file_type::not_found) {
		return false;
	}
	std::error_code Error;
	const fs::path Parent = fs::canonical(Path.parent_path(), Error);
	if (Error) {
		return true;
	}
	const fs::path Resolved = fs::canonical(Path, Error);
	return Error || Resolved != Parent / Path.filename();
}

namespace {

std::vector<TPackage> FindIn(const fs::path &All, TWhat What)
{
	struct TEntry {
		std::string Key; // the folder's name, worked out once
		TPackage Package;
	};
	std::vector<TEntry> Entries;
	try {
		std::error_code Error;
		fs::directory_iterator Iterator(All, Error);
		if (Error) {
			return {};
		}
		for (const fs::directory_iterator End; Iterator != End; Iterator.increment(Error)) {
			if (Error) {
				break;
			}
			TEntry Entry;
			bool Failed = false;
			try {
				bool NameUsable = false;
				Entry.Key = FolderNameOf(Iterator->path(), NameUsable);
				std::error_code StatusError;
				const fs::file_status Link = Iterator->symlink_status(StatusError);
				if (!StatusError && IsLink(Iterator->path(), Link)) {
					// Not followed, not walked, not read.
					Entry.Package.Folder = Iterator->path();
					Entry.Package.Problem = "a link, not a folder";
					if (NameUsable) {
						Entry.Package.Name = Entry.Key;
					}
				} else if (Iterator->is_directory(StatusError)) {
					Entry.Package = ReadFolder(Iterator->path(), Entry.Key, NameUsable, What);
				} else {
					continue;
				}
			} catch (...) {
				Failed = true;
			}
			if (Failed) {
				Entry.Package = TPackage{};
				Entry.Package.Folder = Iterator->path();
				Entry.Package.Problem = "the folder could not be checked";
			}
			Entries.push_back(std::move(Entry));
		}
		std::ranges::sort(Entries, {}, &TEntry::Key);
		// Two folders that differ only in case have one id.
		std::map<std::string, std::vector<std::size_t>> ByLowerName;
		for (std::size_t Index = 0; Index < Entries.size(); ++Index) {
			ByLowerName[LowerAscii(Entries[Index].Key)].push_back(Index);
		}
		for (const auto &[LowerName, Indexes] : ByLowerName) {
			if (Indexes.size() < 2) {
				continue;
			}
			for (const std::size_t Index : Indexes) {
				if (Entries[Index].Package.Problem.empty()) {
					Entries[Index].Package.Problem = "another folder has the same id (\"" + Shown(LowerName) + "\")";
				}
			}
		}
		std::vector<TPackage> Packages;
		Packages.reserve(Entries.size());
		for (TEntry &Entry : Entries) {
			Packages.push_back(std::move(Entry.Package));
		}
		return Packages;
	} catch (...) {
		// Whatever failed here is not the fault of one folder: nothing is listed rather than a list that is partly checked.
		return {};
	}
}

} // namespace

std::vector<TPackage> FindPackages(const fs::path &ModsFolder) { return FindIn(ModsFolder, TWhat::Mod); }
std::vector<TPackage> FindSkins(const fs::path &SkinsFolder) { return FindIn(SkinsFolder, TWhat::Skin); }

namespace {

TPackage ReadFrom(IPackageFiles &Files, const std::string &FolderName, TWhat What)
{
	TPackage Package;
	try {
		Package.Name = FolderName;
		const auto Text = Files.Read(JsonFile(What), MaxModJsonBytes >> 20);
		if (!Text) {
			// Whatever Files answers, a package with no Problem is a good one.
			Package.Problem = Text.error().empty() ? JsonFile(What) + std::string(" cannot be read") : Text.error();
		} else {
			ReadPackage(*Text, FolderName, Package, What);
		}
		return Package;
	} catch (...) {
	}
	// Whatever failed (memory, most likely) is not one thing the player can mend: the module cannot be used. The text fits a
	// string's small buffer, so that it needs no memory.
	Package = TPackage{};
	Package.Problem = "cannot be used";
	return Package;
}

} // namespace

TPackage ReadModule(IPackageFiles &Files, const std::string &FolderName) { return ReadFrom(Files, FolderName, TWhat::Module); }
TPackage ReadOwnSkin(IPackageFiles &Files, const std::string &FolderName) { return ReadFrom(Files, FolderName, TWhat::Skin); }

std::expected<fs::path, std::string> PathInside(const TPackage &Package, std::string_view Name)
{
	bool Failed = false;
	try {
		auto Target = ResolveInside(Package.Folder, Name);
		if (!Target) {
			return Target;
		}
		std::error_code Error;
		const fs::file_status Status = fs::status(*Target, Error);
		if (Status.type() != fs::file_type::not_found && (Error || !fs::is_regular_file(Status))) {
			return std::unexpected("\"" + Shown(Name) + "\" is not a file");
		}
		return Target;
	} catch (...) {
		Failed = true;
	}
	// Nothing is built inside the catch: a text that cannot be made is the empty one.
	if (Failed) {
		try {
			return std::unexpected("\"" + Shown(Name) + "\" could not be checked");
		} catch (...) {
		}
	}
	return std::unexpected(std::string());
}

} // namespace patella::mods

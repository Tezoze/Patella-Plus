#include "mods/ModuleFolder.h"

#include "mods/Json.h"
#include "mods/Package.h"
#include "mods/PlayerFiles.h"

#include <algorithm>
#include <cstdint>
#include <expected>
#include <format>
#include <new>
#include <optional>
#include <system_error>
#include <utility>
#include <variant>

namespace patella::mods {

namespace {

namespace fs = std::filesystem;

constexpr std::string_view NoteFile = ".client.json";
constexpr std::size_t MaxNoteBytes = std::size_t{1} << 20;
constexpr std::size_t HashDigits = 16;
// A module's folder with more in it, folders too, isn't looked at to its end: it is no longer the client's.
constexpr int MaxEntries = 10000;
constexpr int MaxAside = 1000;

using TNames = std::map<std::string, std::string, std::less<>>; // a file's name in its module, and the hash of its bytes
using TNote = std::map<std::string, TNames, std::less<>>;       // by module: what the client wrote

// The client's copy of one module.
struct TOwnModule {
	std::map<std::string, std::string_view, std::less<>> Bytes;
	TNames Hashes;
};
using TOwnModules = std::map<std::string, TOwnModule, std::less<>>;

// FNV-1a.
std::string HashOf(std::string_view Bytes)
{
	std::uint64_t Hash = 0xcbf29ce484222325u;
	for (const char Byte : Bytes) Hash = (Hash ^ static_cast<unsigned char>(Byte)) * 0x100000001b3u;
	return std::format("{:0{}x}", Hash, HashDigits);
}

// The hash of a file, which is no link; empty when it is too large to be one of the client's; nothing when it can't be read.
std::optional<std::string> HashOfFile(const fs::path &Path)
{
	std::error_code Error;
	const std::uintmax_t Size = fs::file_size(Path, Error);
	if (Error) return std::nullopt;
	if (Size > MaxModFolderBytes) return std::string();
	const std::optional<std::string> Bytes = ReadTextFile(Path, static_cast<std::size_t>(Size));
	if (!Bytes) return std::nullopt;
	return HashOf(*Bytes);
}

TOwnModules ByModule(std::span<const TOwnFile> Files)
{
	TOwnModules Modules;
	for (const TOwnFile &File : Files) {
		TOwnModule &Module = Modules[std::string(File.Module)];
		Module.Bytes.emplace(File.Name, File.Bytes);
		Module.Hashes.emplace(File.Name, HashOf(File.Bytes));
	}
	return Modules;
}

// A path to Folder that has a parent and a name, which IsLink needs.
fs::path WithParent(const fs::path &Folder)
{
	const fs::path Whole = fs::absolute(Folder);
	return Whole.has_filename() ? Whole : Whole.parent_path();
}

bool IsThere(const fs::path &Path)
{
	std::error_code Error;
	return fs::symlink_status(Path, Error).type() != fs::file_type::not_found;
}

// ---- .client.json ----

// The note in Text, or nothing: it is damaged. The player can write there what he likes, and its names become paths.
std::optional<TNote> ParseNote(const std::string &Text)
{
	const std::expected<TJson, std::string> Json = ParseJson(Text);
	if (!Json) {
		// No memory is no reason to forget what the client wrote.
		if (!Json.error().starts_with("line ")) throw std::bad_alloc();
		return std::nullopt;
	}
	using TMembers = std::map<std::string, TJson>;
	const auto *Modules = std::get_if<TMembers>(&Json->Value);
	if (Modules == nullptr) return std::nullopt;
	TNote Note;
	for (const auto &[Module, Value] : *Modules) {
		const auto *Files = std::get_if<TMembers>(&Value.Value);
		if (Files == nullptr || !IsModuleId(Module) || !NameProblem(Module).empty()) return std::nullopt;
		for (const auto &[Name, Member] : *Files) {
			const auto *Hash = std::get_if<std::string>(&Member.Value);
			if (Hash == nullptr || Hash->size() != HashDigits || Hash->find_first_not_of("0123456789abcdef") != std::string::npos) return std::nullopt;
			if (!NameProblem(Name).empty()) return std::nullopt;
			Note[Module].emplace(Name, *Hash);
		}
	}
	return Note;
}

struct TNoteRead {
	TNote Note;       // empty when there is none, or a damaged one
	std::string Text; // as it is in the file
};

TNoteRead ReadNote(const fs::path &Folder)
{
	const fs::path Path = Folder / NoteFile;
	std::error_code Error;
	if (!fs::is_regular_file(fs::symlink_status(Path, Error))) return {};
	std::optional<std::string> Text = ReadTextFile(Path, MaxNoteBytes);
	if (!Text || Text->size() > MaxNoteBytes) return {};
	std::optional<TNote> Note = ParseNote(*Text);
	if (!Note) return {};
	return {std::move(*Note), std::move(*Text)};
}

// A line for each file, as players look into it, too.
void WriteNote(const fs::path &Folder, const TNote &Note, std::string_view OldText)
{
	std::string Text = "{";
	for (const auto &[Module, Names] : Note) {
		if (Names.empty()) continue;
		Text += std::format("{}\n\t{}: {{", Text.size() > 1 ? "," : "", WriteJson({Module}));
		bool IsFirst = true;
		for (const auto &[Name, Hash] : Names) Text += std::format("{}\n\t\t{}: {}", std::exchange(IsFirst, false) ? "" : ",", WriteJson({Name}), WriteJson({Hash}));
		Text += "\n\t}";
	}
	Text += "\n}\n";
	// When it can't be written, the modules are still what they are. The next start tries again.
	if (Text != OldText) static_cast<void>(PutTextFile(Folder / NoteFile, Text));
}

// ---- What is in a module's folder ----

struct TLook {
	enum { Missing,
		Refused,
		There } Place = Missing; // Refused: something that isn't touched, a link in it or not readable
	bool IsChanged = false;
	TNames Found; // the client's files that are there
};

// The client wrote it: before, or in an update that ended half-way.
bool IsClients(const std::string &Name, const std::string &Hash, const TNames &Noted, const TOwnModule &Own)
{
	const auto Old = Noted.find(Name);
	const auto New = Own.Hashes.find(Name);
	return (Old != Noted.end() && Old->second == Hash) || (New != Own.Hashes.end() && New->second == Hash);
}

// Path, found somewhere below Folder, as a name with '/'; empty: it has none in UTF-8, so it is not the client's.
std::string NameInside(const fs::path &Folder, const fs::path &Path)
{
	try {
		std::string Name;
		for (const fs::path &Part : Path.lexically_relative(Folder)) Name += (Name.empty() ? "" : "/") + ToUtf8(Part);
		return Name;
	} catch (const std::system_error &) {
		return {};
	}
}

TLook LookInto(const fs::path &Folder, const TNames &Noted, const TOwnModule &Own)
{
	TLook Look;
	if (!IsThere(Folder)) return Look;
	const auto Refuse = [] { return TLook{TLook::Refused, false, {}}; };
	if (!NotAFolder(Folder, {}).empty()) return Refuse();
	Look.Place = TLook::There;
	std::error_code Error;
	int Entries = 0;
	fs::recursive_directory_iterator Iterator(Folder, fs::directory_options::none, Error);
	for (const fs::recursive_directory_iterator End; !Error && Iterator != End; Iterator.increment(Error)) {
		if (++Entries > MaxEntries) {
			Look.IsChanged = true;
			return Look;
		}
		const fs::path &Path = Iterator->path();
		std::error_code StatusError;
		const fs::file_status Status = fs::symlink_status(Path, StatusError);
		if (StatusError || IsLink(Path, Status)) return Refuse();
		if (fs::is_directory(Status)) continue; // the player may have empty ones
		const std::string Name = NameInside(Folder, Path);
		if (!Noted.contains(Name) && !Own.Hashes.contains(Name)) {
			// What a client left that was killed while it wrote is no change. It isn't removed, as it could be the player's.
			if (Name.empty() || !IsTemporaryName(Path.filename())) Look.IsChanged = true;
			continue;
		}
		if (!fs::is_regular_file(Status)) {
			Look.IsChanged = true;
			continue;
		}
		std::optional<std::string> Hash = HashOfFile(Path);
		if (!Hash) return Refuse();
		if (!IsClients(Name, *Hash, Noted, Own)) Look.IsChanged = true;
		Look.Found.emplace(Name, std::move(*Hash));
	}
	return Error ? Refuse() : Look;
}

TModuleState StateOf(const TLook &Look, const TNames &Noted, const TOwnModule &Own)
{
	if (Look.Place == TLook::Missing) return TModuleState::Removed;
	if (Look.Place == TLook::Refused) return TModuleState::Unwritable;
	if (!Look.IsChanged) return TModuleState::Own;
	// The note of a changed module stays, so it tells which client's files the player began with.
	return Noted.empty() || Noted == Own.Hashes ? TModuleState::Changed : TModuleState::Outdated;
}

// ---- Bringing it up to date ----

// Just before a file is replaced or removed: the player may have saved it since it was looked at.
bool IsStillClients(const fs::path &Path, const std::string &Name, const TNames &Noted, const TOwnModule &Own)
{
	std::error_code Error;
	const fs::file_status Status = fs::symlink_status(Path, Error);
	if (Status.type() == fs::file_type::not_found) return true;
	if (Error || !fs::is_regular_file(Status)) return false;
	const std::optional<std::string> Hash = HashOfFile(Path);
	return Hash && IsClients(Name, *Hash, Noted, Own);
}

// Makes an unchanged module the client's own. Noted keeps up with it, so that it is right even when something can't be written:
// then the rest stays as it is, and the answer is false.
bool BringUpToDate(const fs::path &Folder, const TNames &Found, TNames &Noted, const TOwnModule &Own)
{
	std::error_code Error;
	// First what goes: where upper and lower case are the same, a new file can have the name of an old one.
	for (const auto &[Name, Hash] : Found) {
		if (Own.Hashes.contains(Name)) continue;
		const fs::path Inside = FromUtf8(Name);
		if (!IsStillClients(Folder / Inside, Name, Noted, Own)) return false;
		fs::remove(Folder / Inside, Error);
		if (Error) return false;
		Noted.erase(Name);
		// The folders it leaves empty; one that isn't can't be removed this way.
		for (fs::path Parent = Inside.parent_path(); !Parent.empty() && fs::remove(Folder / Parent, Error); Parent = Parent.parent_path()) {}
	}
	for (const auto &[Name, Bytes] : Own.Bytes) {
		const std::string &Hash = Own.Hashes.find(Name)->second;
		const auto Old = Found.find(Name);
		if (Old == Found.end() || Old->second != Hash) {
			const fs::path Path = Folder / FromUtf8(Name);
			fs::create_directories(Path.parent_path(), Error); // what is wrong shows when the file is written
			if (!PutTextFile(Path, Bytes, [&] { return IsStillClients(Path, Name, Noted, Own); })) return false;
		}
		Noted.insert_or_assign(Name, Hash);
	}
	Noted = Own.Hashes; // without the files that the player had removed
	return true;
}

TModuleState UpdateModule(const fs::path &Folder, TNames &Noted, const TOwnModule &Own)
{
	const TLook Look = LookInto(Folder, Noted, Own);
	TModuleState State = StateOf(Look, Noted, Own);
	if (State == TModuleState::Removed && Noted.empty()) State = TModuleState::Own; // new in this client
	if (State == TModuleState::Own && !BringUpToDate(Folder, Look.Found, Noted, Own)) State = TModuleState::Unwritable;
	// Nobody knows which client's it was. From now on a newer client can tell that it is newer.
	if (State == TModuleState::Changed && Noted.empty()) Noted = Own.Hashes;
	return State;
}

// A module that this client no longer has. False: it is still the client's, as something of it couldn't be removed.
bool DropModule(const fs::path &Folder, TNames &Noted)
{
	const TOwnModule None;
	const TLook Look = LookInto(Folder, Noted, None);
	if (Look.Place != TLook::There || Look.IsChanged) return true; // the player's own from now on
	if (!BringUpToDate(Folder, Look.Found, Noted, None)) return false;
	std::error_code Error;
	fs::remove(Folder, Error); // if it is empty
	return true;
}

// ---- Restoring ----

// A new module while it is written, which goes again unless it has been renamed.
class TStaging {
public:
	explicit TStaging(const fs::path &Modules) : Path(Modules / TemporaryName()) {}
	TStaging(const TStaging &) = delete;
	TStaging &operator=(const TStaging &) = delete;
	~TStaging()
	{
		if (!IsMade) return;
		try {
			std::error_code Error;
			fs::remove_all(Path, Error);
		} catch (...) { // it stays, and is never loaded
		}
	}

	bool Write(const TOwnModule &Own)
	{
		std::error_code Error;
		IsMade = fs::create_directory(Path, Error);
		if (!IsMade) return false;
		return std::ranges::all_of(Own.Bytes, [&](const auto &File) {
			const fs::path Place = Path / FromUtf8(File.first);
			fs::create_directories(Place.parent_path(), Error);
			return WriteTextFile(Place, File.second);
		});
	}

	bool MoveTo(const fs::path &Place)
	{
		std::error_code Error;
		fs::rename(Path, Place, Error);
		if (!Error) IsMade = false;
		return !Error;
	}

private:
	fs::path Path;
	bool IsMade = false;
};

// Not empty: why it isn't restored.
std::string PutInPlace(const fs::path &Folder, const std::string &Module, const TOwnModule &Own)
{
	const std::string Shown = "modules/" + Module;
	const fs::path Place = Folder / Module;
	if (std::string Wrong = NotAFolder(Folder, "modules"); !Wrong.empty()) return Wrong;
	if (std::string Wrong = NotAFolder(Place, Shown); !Wrong.empty()) return Wrong;
	std::error_code Error;
	fs::create_directories(Folder, Error); // what is wrong shows when the files are written
	std::string NotWritten = Shown + " can't be written";
	TStaging Staging(Folder);
	if (!Staging.Write(Own)) return NotWritten;
	if (!IsThere(Place)) return Staging.MoveTo(Place) ? std::string() : NotWritten;

	std::string Aside = Module + ".old";
	for (int Number = 2; IsThere(Folder / Aside); ++Number) {
		if (Number > MaxAside) return std::format("there are too many old folders beside {}", Shown);
		Aside = std::format("{}.old{}", Module, Number);
	}
	// All texts and paths are made before the first renaming, so that no lack of memory can end it between the two.
	const fs::path AsidePath = Folder / Aside;
	std::string NotPutBack = std::format("{}; what was there is in modules/{}", NotWritten, Aside);
	fs::rename(Place, AsidePath, Error);
	if (Error) return std::format("{} can't be renamed to {}", Shown, Aside);
	if (Staging.MoveTo(Place)) return {};
	fs::rename(AsidePath, Place, Error);
	return Error ? NotPutBack : NotWritten;
}

} // namespace

std::map<std::string, TModuleState, std::less<>> UpdateModules(const fs::path &Modules, std::span<const TOwnFile> Files)
{
	std::map<std::string, TModuleState, std::less<>> States;
	try {
		const TOwnModules Client = ByModule(Files);
		for (const auto &[Module, Own] : Client) States.emplace(Module, TModuleState::Unwritable); // until it is looked at
		const fs::path Folder = WithParent(Modules);
		if (!NotAFolder(Folder, {}).empty()) return States;
		auto [Note, OldText] = ReadNote(Folder);
		for (const auto &[Module, Own] : Client) {
			try {
				States.find(Module)->second = UpdateModule(Folder / Module, Note[Module], Own);
			} catch (...) { // no memory: the copy inside runs, and the next start tries again
			}
		}
		std::erase_if(Note, [&](auto &Noted) { return !Client.contains(Noted.first) && DropModule(Folder / Noted.first, Noted.second); });
		WriteNote(Folder, Note, OldText); // last: what a client wrote that ended before is found to be this client's
	} catch (...) {
	}
	return States;
}

TModuleState ModuleState(const fs::path &Modules, std::string_view Module, std::span<const TOwnFile> Files)
{
	try {
		const TOwnModules Client = ByModule(Files);
		const auto Own = Client.find(Module);
		if (Own == Client.end()) return TModuleState::Changed;
		const fs::path Folder = WithParent(Modules);
		if (!NotAFolder(Folder, {}).empty()) return TModuleState::Unwritable;
		const TNote Note = ReadNote(Folder).Note;
		const auto Found = Note.find(Module);
		const TNames Noted = Found == Note.end() ? TNames() : Found->second;
		return StateOf(LookInto(Folder / Own->first, Noted, Own->second), Noted, Own->second);
	} catch (...) {
		return TModuleState::Unwritable;
	}
}

std::string RestoreModule(const fs::path &Modules, std::string_view Module, std::span<const TOwnFile> Files)
{
	fs::path Folder;
	TOwnModules Client;
	try {
		Client = ByModule(Files);
		const auto Own = Client.find(Module);
		if (Own == Client.end()) return "this client has no module of that name";
		Folder = WithParent(Modules);
		if (std::string Wrong = PutInPlace(Folder, Own->first, Own->second); !Wrong.empty()) return Wrong;
	} catch (const std::bad_alloc &) {
		return "out of memory"; // both fit the small buffer of a string, so that they need no memory
	} catch (...) {
		return "cannot be saved";
	}
	// It is restored, whatever becomes of the note.
	try {
		auto [Note, OldText] = ReadNote(Folder);
		const auto Own = Client.find(Module);
		Note[Own->first] = Own->second.Hashes;
		WriteNote(Folder, Note, OldText);
	} catch (...) {
	}
	return {};
}

bool IsSetAside(std::string_view FolderName)
{
	if (FolderName.ends_with(".tmp")) return true;
	while (!FolderName.empty() && FolderName.back() >= '0' && FolderName.back() <= '9') FolderName.remove_suffix(1);
	return FolderName.ends_with(".old");
}

} // namespace patella::mods

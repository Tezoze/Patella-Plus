#include "mods/Storage.h"

#include "mods/Json.h"
#include "mods/Package.h"

#include <lua.h>
#include <lualib.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cmath>
#include <expected>
#include <format>
#include <fstream>
#include <new>
#include <optional>
#include <random>
#include <system_error>
#include <utility>
#include <variant>
#include <vector>

namespace patella::mods {

namespace {

namespace fs = std::filesystem;

constexpr std::size_t EmptySize = 2; // "{}"
constexpr std::size_t MaxQuoted = 60;
// In one value. Making tables is what takes the time when a value is read, up to twice that of writing it: with more of them a
// slow computer could keep a value in one call and never read it in another.
constexpr int MaxTables = 100000;
// A file that is still being written is never as old.
constexpr std::chrono::hours OldTemporary{1};
constexpr std::size_t TemporaryDigits = 16; // and ".tmp"
constexpr int MaxBroken = 9;

std::size_t EntrySize(std::string_view Key, std::string_view Value)
{
	return Key.size() + Value.size() + 2; // the colon and the comma
}

// Ends the running call when its time is over.
void CheckTime(lua_State *L)
{
	lua_callbacks(L)->interrupt(L, -1);
}

// ---- From Luau to JSON ----

// Writes a value of the mod as JSON, piece by piece, so that it takes no more memory than the text and stops as soon as that is
// too long. Reads tables as they are, without their metatables.
class TWriter {
public:
	TWriter(lua_State *State, std::size_t InRoom) : L(State), Room(InRoom) {}

	// What is wrong with the value on top of the stack, or an empty text: "holds a function".
	std::string Write()
	{
		switch (lua_type(L, -1)) {
		case LUA_TNIL: return Add("null");
		case LUA_TBOOLEAN: return Add(lua_toboolean(L, -1) != 0 ? "true" : "false");
		case LUA_TNUMBER: {
			const double Number = lua_tonumber(L, -1);
			if (!std::isfinite(Number)) return "holds a number that is not finite (nan or infinity)";
			return Add(WriteJson({Number}));
		}
		case LUA_TSTRING: return WriteText();
		case LUA_TTABLE: return WriteTable();
		default: return std::format("holds a {}", luaL_typename(L, -1));
		}
	}

	std::string Text;

private:
	std::string Add(std::string_view Part)
	{
		if (Part.size() > Room - Text.size()) return TooLarge();
		Text += Part;
		return {};
	}

	static std::string TooLarge() { return "is too large: a mod can keep 1 MB for each character and 1 MB for all"; }

	std::string WriteText()
	{
		std::size_t Size = 0;
		const char *Begin = lua_tolstring(L, -1, &Size);
		if (Size > Room - Text.size()) return TooLarge(); // before all of it is looked at
		if (!IsValidUtf8({Begin, Size})) return "holds a text that is not UTF-8";
		return Add(WriteJson({std::string(Begin, Size)}));
	}

	std::string WriteTable()
	{
		CheckTime(L);
		const void *Table = lua_topointer(L, -1);
		const auto Outer = Tables.begin() + static_cast<std::ptrdiff_t>(Depth);
		if (std::find(Tables.begin(), Outer, Table) != Outer) return "holds a table inside itself";
		if (Depth == Tables.size()) return std::format("holds tables more than {} deep", MaxJsonDepth);
		if (++TableCount > MaxTables) return std::format("holds more than {} tables", MaxTables);
		luaL_checkstack(L, 4, "the tables are too deep");
		Tables[Depth++] = Table;
		int Count = 0;
		std::string Problem = CountList(Count);
		if (Problem.empty()) Problem = Count > 0 ? WriteList(Count) : WriteNames();
		--Depth;
		return Problem;
	}

	// The number of the list's values; 0 when the table has names, or nothing.
	std::string CountList(int &Count)
	{
		bool HasNames = false;
		for (int Place = 0; (Place = lua_rawiter(L, -1, Place)) >= 0;) {
			CheckTimeSometimes();
			const int KeyType = lua_type(L, -2);
			lua_pop(L, 2);
			if (KeyType == LUA_TSTRING)
				HasNames = true;
			else if (KeyType == LUA_TNUMBER)
				++Count;
			else
				return std::format("holds a table with a {} as a key", lua_typename(L, KeyType));
			if (HasNames && Count > 0) return "holds a table with both names and numbers as keys";
		}
		if (Count > 0 && lua_objlen(L, -1) != Count) return NoList();
		return {};
	}

	static std::string NoList() { return "holds a list whose keys are not 1, 2, 3 and so on without a gap"; }

	std::string WriteList(int Count)
	{
		std::string Problem = Add("[");
		for (int Index = 1; Index <= Count && Problem.empty(); ++Index) {
			CheckTimeSometimes();
			if (lua_rawgeti(L, -1, Index) == LUA_TNIL) return NoList();
			if (Index > 1) Problem = Add(",");
			if (Problem.empty()) Problem = Write();
			lua_pop(L, 1);
		}
		return Problem.empty() ? Add("]") : Problem;
	}

	std::string WriteNames()
	{
		std::string Problem = Add("{");
		bool IsFirst = true;
		for (int Place = 0; Problem.empty() && (Place = lua_rawiter(L, -1, Place)) >= 0;) {
			CheckTimeSometimes();
			if (!std::exchange(IsFirst, false)) Problem = Add(",");
			lua_insert(L, -2); // the key above its value
			if (Problem.empty()) Problem = WriteText();
			lua_pop(L, 1);
			if (Problem.empty()) Problem = Add(":");
			if (Problem.empty()) Problem = Write();
			lua_pop(L, 1);
		}
		return Problem.empty() ? Add("}") : Problem;
	}

	void CheckTimeSometimes()
	{
		if (++Steps % 256 == 0) CheckTime(L);
	}

	lua_State *L;
	std::size_t Room;                                                          // for the text
	std::array<const void *, static_cast<std::size_t>(MaxJsonDepth)> Tables{}; // from the outermost to the one being written
	std::size_t Depth = 0;
	int TableCount = 0; // written so far, one that is there twice counted twice
	unsigned Steps = 0;
};

// ---- From JSON to Luau ----

// Pushes a value from text that was written here, which has no mistakes and no spaces. It takes no more memory outside the mod's
// than the longest text, and asks for the time as TWriter does.
class TReader {
public:
	TReader(lua_State *State, std::string_view InText) : L(State), Text(InText) {}

	void Push()
	{
		switch (Text[Pos]) {
		case '[': PushList(); break;
		case '{': PushNames(); break;
		case '"': PushText(); break;
		case 'n':
			Pos += 4;
			lua_pushnil(L);
			break;
		case 't':
			Pos += 4;
			lua_pushboolean(L, 1);
			break;
		case 'f':
			Pos += 5;
			lua_pushboolean(L, 0);
			break;
		default: PushNumber();
		}
	}

private:
	void PushNumber()
	{
		double Number = 0;
		const char *Begin = Text.data() + Pos;
		Pos += static_cast<std::size_t>(std::from_chars(Begin, Text.data() + Text.size(), Number).ptr - Begin);
		lua_pushnumber(L, Number);
	}

	void PushText()
	{
		const std::size_t Begin = Pos++;
		bool IsPlain = true;
		while (Text[Pos] != '"') {
			const bool IsEscape = Text[Pos] == '\\';
			if (IsEscape) IsPlain = false;
			Pos += IsEscape ? 2u : 1u;
		}
		++Pos;
		const std::string_view Quoted = Text.substr(Begin, Pos - Begin);
		if (IsPlain) {
			lua_pushlstring(L, Quoted.data() + 1, Quoted.size() - 2);
			return;
		}
		const std::expected<TJson, std::string> Json = ParseJson(Quoted);
		if (!Json) throw std::bad_alloc();
		const std::string &Plain = std::get<std::string>(Json->Value);
		lua_pushlstring(L, Plain.data(), Plain.size());
	}

	void PushList()
	{
		const bool IsEmpty = Enter(']');
		lua_createtable(L, IsEmpty ? 0 : 1, 0);
		if (IsEmpty) return;
		int Index = 0;
		do {
			CheckTimeSometimes();
			Push();
			lua_rawseti(L, -2, ++Index);
		} while (Text[Pos++] == ',');
	}

	void PushNames()
	{
		const bool IsEmpty = Enter('}');
		lua_createtable(L, 0, IsEmpty ? 0 : 1);
		if (IsEmpty) return;
		do {
			CheckTimeSometimes();
			PushText();
			++Pos; // the colon
			Push();
			lua_rawset(L, -3);
		} while (Text[Pos++] == ',');
	}

	// Goes into a table; true: it is empty, and behind us.
	bool Enter(char End)
	{
		CheckTime(L);
		luaL_checkstack(L, 4, "the tables are too deep");
		++Pos;
		if (Text[Pos] != End) return false;
		++Pos;
		return true;
	}

	void CheckTimeSometimes()
	{
		if (++Steps % 256 == 0) CheckTime(L);
	}

	lua_State *L;
	std::string_view Text;
	std::size_t Pos = 0;
	unsigned Steps = 0;
};

// ---- Files ----

// Lower case, and %xx for all but letters and digits: no name can be a device of Windows, lead elsewhere or have a '-'.
std::string Escaped(std::string_view Name)
{
	std::string Result;
	for (const char Character : Name) {
		if ((Character >= 'a' && Character <= 'z') || (Character >= '0' && Character <= '9'))
			Result += Character;
		else if (Character >= 'A' && Character <= 'Z')
			Result += static_cast<char>(Character - 'A' + 'a');
		else
			Result += std::format("%{:02x}", static_cast<unsigned>(static_cast<unsigned char>(Character)));
	}
	return Result;
}

// Up to one byte more than a file may have; nothing when it can't be read.
std::optional<std::string> ReadText(const fs::path &Path)
{
	std::ifstream File(Path, std::ios::binary);
	if (!File) return std::nullopt;
	std::string Text(MaxStoredBytes + 1, '\0');
	File.read(Text.data(), static_cast<std::streamsize>(Text.size()));
	if (File.bad()) return std::nullopt;
	Text.resize(static_cast<std::size_t>(File.gcount()));
	return Text;
}

// Short, as the file's own name may be nearly as long as names can be, and new each time: another client may be saving the
// same file.
std::string TemporaryName()
{
	std::random_device Random;
	return std::format("{:08x}{:08x}.tmp", Random(), Random());
}

bool IsTemporaryName(const fs::path &Name)
{
	const std::u8string Digits = Name.stem().u8string();
	return Name.extension() == ".tmp" && Digits.size() == TemporaryDigits && Digits.find_first_not_of(u8"0123456789abcdef") == std::u8string::npos;
}

bool WriteText(const fs::path &Path, std::string_view Text)
{
	std::ofstream File(Path, std::ios::binary | std::ios::trunc);
	File.write(Text.data(), static_cast<std::streamsize>(Text.size()));
	File.close(); // only now has everything been written, or not
	return !File.fail();
}

} // namespace

std::string CharacterValuesFile(std::string_view World, std::string_view Character)
{
	return std::format("{}-{}.json", Escaped(World), Escaped(Character));
}

TStoredValues::TStoredValues(const fs::path &Data, std::string_view Id, std::string InFileName)
	: Folder(Data / Id), FileName(std::move(InFileName)), ShownFolder(std::format("mod-data/{}", Id)), Size(EmptySize)
{
}

// Not empty: the mod's folder is something else.
std::string TStoredValues::FolderProblem() const
{
	std::error_code Error;
	const fs::file_status Status = fs::symlink_status(Folder, Error);
	if (Status.type() == fs::file_type::not_found) return {};
	if (Error) return ShownFolder + " can't be read";
	if (IsLink(Folder, Status)) return ShownFolder + " is a link, not a folder";
	if (!fs::is_directory(Status)) return ShownFolder + " is not a folder";
	return {};
}

// What clients left that were killed while they saved.
void TStoredValues::RemoveOldTemporaries() const
{
	std::error_code Error;
	fs::directory_iterator Iterator(Folder, Error);
	for (const fs::directory_iterator End; !Error && Iterator != End; Iterator.increment(Error)) {
		if (!IsTemporaryName(Iterator->path().filename())) continue;
		std::error_code Ignored;
		const fs::file_time_type Written = fs::last_write_time(Iterator->path(), Ignored);
		if (!Ignored && Written < fs::file_time_type::clock::now() - OldTemporary) fs::remove(Iterator->path(), Ignored);
	}
}

std::string TStoredValues::Read()
{
	const std::string Shown = std::format("{}/{}", ShownFolder, FileName);
	Values.clear();
	Size = EmptySize;
	Changed = false;
	ReadProblem = FolderProblem();
	if (!ReadProblem.empty()) return {};
	RemoveOldTemporaries();

	const fs::path File = Path();
	std::error_code Error;
	const fs::file_status Status = fs::symlink_status(File, Error);
	if (Status.type() == fs::file_type::not_found) return {};
	ReadProblem = Shown + " can't be read"; // until it is
	if (Error) return {};
	if (!fs::is_regular_file(Status)) {
		ReadProblem = Shown + " is not a file";
		return {};
	}
	const std::optional<std::string> Text = ReadText(File);
	if (!Text) return {};
	if (TakeOver(*Text)) {
		ReadProblem.clear();
		return {};
	}
	Values.clear();
	Size = EmptySize;
	// Beside those of earlier times, which may hold more. After so many only the last is given up.
	std::string End = ".broken";
	for (int Number = 2; Number <= MaxBroken && fs::symlink_status(fs::path(File).concat(End), Error).type() != fs::file_type::not_found; ++Number) End = std::format(".broken{}", Number);
	fs::rename(File, fs::path(File).concat(End), Error);
	if (Error) {
		ReadProblem = std::format("{} is damaged, and can't be renamed to {}{}", Shown, FileName, End);
		return {};
	}
	ReadProblem.clear();
	return std::format("the values it kept were damaged, and it starts without them; what is left of them is in {}{}", Shown, End);
}

bool TStoredValues::TakeOver(const std::string &Text)
{
	if (Text.size() > MaxStoredBytes) return false;
	// The values are one level down in the file.
	const std::expected<TJson, std::string> Json = ParseJson(Text, MaxJsonDepth + 1);
	if (!Json) {
		// No memory is no reason to put the player's file aside.
		if (!Json.error().starts_with("line ")) throw std::bad_alloc();
		return false;
	}
	const auto *Members = std::get_if<std::map<std::string, TJson>>(&Json->Value);
	if (Members == nullptr) return false;
	for (const auto &[Name, Member] : *Members) {
		if (std::holds_alternative<std::nullptr_t>(Member.Value)) continue;
		const auto Added = Values.emplace(WriteJson({Name}), WriteJson(Member)).first;
		Size += EntrySize(Added->first, Added->second);
	}
	// Written by hand it may be longer in our own way of writing, and couldn't be read again.
	return Size <= MaxStoredBytes;
}

void TStoredValues::Push(lua_State *L, std::string_view Name) const
{
	const auto Found = Values.find(WriteJson({std::string(Name)}));
	if (Found == Values.end()) {
		lua_pushnil(L);
		return;
	}
	TReader(L, Found->second).Push();
}

std::string TStoredValues::Keep(lua_State *L, int Index, std::string_view Name)
{
	std::string Key = WriteJson({std::string(Name)});
	const auto Old = Values.find(Key);
	const std::size_t Others = SizeWithout(Key);
	if (lua_isnil(L, Index)) {
		if (Old == Values.end()) return {};
		Values.erase(Old);
		Size = Others;
		Changed = true;
		return {};
	}
	const std::size_t Taken = Others + EntrySize(Key, {});
	TWriter Writer(L, MaxStoredBytes - (std::min)(Taken, MaxStoredBytes));
	luaL_checkstack(L, 1, "too many values");
	lua_pushvalue(L, Index);
	if (const std::string Problem = Writer.Write(); !Problem.empty()) {
		if (Name.size() <= MaxQuoted) return std::format("\"{}\" {}", Name, Problem);
		std::size_t Cut = MaxQuoted;
		while (Cut > 0 && (static_cast<unsigned char>(Name[Cut]) & 0xC0u) == 0x80u) --Cut; // not inside a character
		return std::format("\"{}...\" {}", Name.substr(0, Cut), Problem);
	}
	lua_pop(L, 1);
	Put(std::move(Key), std::move(Writer.Text));
	return {};
}

std::size_t TStoredValues::SizeWithout(const std::string &Key) const
{
	const auto Old = Values.find(Key);
	return Size - (Old == Values.end() ? 0 : EntrySize(Old->first, Old->second));
}

// Key and Text are JSON, and there is room for them.
void TStoredValues::Put(std::string Key, std::string Text)
{
	if (const auto Old = Values.find(Key); Old != Values.end() && Old->second == Text) return;
	Size = SizeWithout(Key) + EntrySize(Key, Text);
	Values.insert_or_assign(std::move(Key), std::move(Text));
	Changed = true;
}

std::optional<TJson> TStoredValues::Find(std::string_view Name) const
{
	const auto Found = Values.find(WriteJson({std::string(Name)}));
	if (Found == Values.end()) return std::nullopt;
	std::expected<TJson, std::string> Json = ParseJson(Found->second);
	if (!Json) return std::nullopt; // no memory: its text was written here
	return std::move(*Json);
}

bool TStoredValues::Keep(std::string_view Name, const TJson &Value)
{
	std::string Key = WriteJson({std::string(Name)});
	std::string Text = WriteJson(Value);
	if (SizeWithout(Key) + EntrySize(Key, Text) > MaxStoredBytes) return false;
	Put(std::move(Key), std::move(Text));
	return true;
}

std::string TStoredValues::Save()
{
	if (std::string Wrong = FolderProblem(); !Wrong.empty()) return Wrong;
	std::error_code Error;
	fs::create_directories(Folder, Error); // what is wrong shows when the file is written

	std::string Text = "{";
	Text.reserve(Size);
	for (const auto &[Key, Value] : Values) {
		if (Text.size() > 1) Text += ',';
		Text.append(Key).append(1, ':').append(Value);
	}
	Text += '}';

	// Written beside the file and then put in its place at once: whenever the client ends, one whole file is there.
	const fs::path Temporary = Folder / TemporaryName();
	bool IsDone = WriteText(Temporary, Text);
	if (IsDone) {
		fs::rename(Temporary, Path(), Error);
		IsDone = !Error;
	}
	if (!IsDone) {
		fs::remove(Temporary, Error);
		return std::format("{}/{} can't be written", ShownFolder, FileName);
	}
	Changed = false;
	return {};
}

} // namespace patella::mods

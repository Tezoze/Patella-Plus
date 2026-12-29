#include "AutomapFile.h"

#include "mods/PlayerFiles.h"

#include <miniz.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <format>
#include <fstream>
#include <system_error>
#include <utility>

namespace patella {

namespace fs = std::filesystem;

namespace {

constexpr std::string_view FileMark = "PATMAP01";
constexpr std::string_view AnyFileMark = "PATMAP"; // and two digits
constexpr std::string_view BlockMark = "PMB1";
constexpr std::size_t CheckedHeaderBytes = 17; // before the CRC-32s
constexpr std::size_t BlockHeaderBytes = 25;
constexpr std::size_t MinBlockBytes = std::size_t{2} * 256 * 256; // the colours and the speeds
constexpr std::size_t MaxBlockBytes = std::size_t{4} << 20;       // more marks than anyone sets
constexpr int PackLevel = 3;
constexpr int SaveTries = 5;
constexpr std::string_view Extension = ".automap";

bool IsDigit(char Character)
{
	return Character >= '0' && Character <= '9';
}

bool IsKey(const TAutomapKey &Key)
{
	return Key.bx >= 0 && Key.bx <= 999 && Key.by >= 0 && Key.by <= 999 && Key.bz >= 0 && Key.bz <= 99;
}

bool IsBlockLength(std::size_t Length)
{
	return Length >= MinBlockBytes && Length <= MaxBlockBytes;
}

const unsigned char *Raw(std::string_view Bytes)
{
	return reinterpret_cast<const unsigned char *>(Bytes.data()); // miniz's byte type
}

std::uint32_t Crc(std::string_view Bytes)
{
	return static_cast<std::uint32_t>(mz_crc32(MZ_CRC32_INIT, Raw(Bytes), Bytes.size()));
}

void AddNumber(std::string &Bytes, std::uint32_t Number, int Size)
{
	for (int i = 0; i < Size; i++)
		Bytes += static_cast<char>(Number >> (8 * i) & 0xFF);
}

std::uint32_t NumberAt(std::string_view Bytes, std::size_t At, std::size_t Size)
{
	std::uint32_t Number = 0;
	for (std::size_t i = Size; i > 0; i--)
		Number = Number << 8 | static_cast<unsigned char>(Bytes[At + i - 1]);
	return Number;
}

// Nothing: it can't be read, or not to its end.
std::optional<std::string> ReadFile(const fs::path &File)
{
	std::ifstream Stream(File, std::ios::binary);
	if (!Stream)
		return std::nullopt;
	std::string Bytes;
	std::array<char, 4096> Part{};
	do {
		Stream.read(Part.data(), static_cast<std::streamsize>(Part.size()));
		Bytes.append(Part.data(), static_cast<std::size_t>(Stream.gcount()));
	} while (Stream);
	if (Stream.bad())
		return std::nullopt;
	return Bytes;
}

std::string LowerCase(std::string Text)
{
	std::ranges::transform(Text, Text.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; });
	return Text;
}

// "12412710.map", the original's name of an area's file.
std::optional<TAutomapKey> KeyOfOldName(const fs::path &Name)
{
	const std::u8string Wide = Name.u8string();
	const std::string Text = LowerCase(std::string(Wide.begin(), Wide.end()));
	if (Text.size() != 12 || !Text.ends_with(".map") || !std::all_of(Text.begin(), Text.begin() + 8, IsDigit))
		return std::nullopt;
	const auto Number = [&Text](std::size_t From, std::size_t Digits) {
		int Value = 0;
		for (std::size_t i = From; i < From + Digits; i++)
			Value = Value * 10 + (Text[i] - '0');
		return Value;
	};
	return TAutomapKey{Number(0, 3), Number(3, 3), Number(6, 2)};
}

} // namespace

std::string AutomapFileName(std::string_view Host, int Port)
{
	std::string Name;
	for (const char Character : LowerCase(std::string(Host))) {
		if ((Character >= 'a' && Character <= 'z') || IsDigit(Character) || Character == '.' || Character == '-')
			Name += Character;
		else
			Name += std::format("%{:02X}", static_cast<unsigned char>(Character));
	}
	return std::format("{}_{}{}", Name, Port, Extension);
}

bool HasAutomapFiles(const fs::path &Folder)
{
	std::error_code Error;
	for (fs::directory_iterator Entry(Folder, Error); !Error && Entry != fs::directory_iterator(); Entry.increment(Error)) {
		if (Entry->path().extension() == Extension)
			return true;
	}
	return false;
}

// Bytes: the file's, for the check that it is still the same.
TAutomapFile::TOpened TAutomapFile::Read(const fs::path &File, std::string &Bytes, TBlocks &Found)
{
	Bytes.clear();
	Found.clear();
	std::error_code Error;
	const fs::file_status Status = fs::status(File, Error);
	if (Status.type() == fs::file_type::not_found)
		return TOpened::New;
	if (!fs::is_regular_file(Status))
		return TOpened::Refused;
	std::optional<std::string> Content = ReadFile(File);
	if (!Content)
		return TOpened::Refused;
	Bytes = std::move(*Content);
	const std::string_view All = Bytes;
	bool IsWhole = All.starts_with(FileMark);
	if (!IsWhole && All.size() >= FileMark.size() && All.starts_with(AnyFileMark) && IsDigit(All[6]) && IsDigit(All[7]))
		return TOpened::Refused;
	std::size_t At = IsWhole ? FileMark.size() : 0;
	while (At < All.size()) {
		const std::size_t Next = All.find(BlockMark, At);
		if (Next != At)
			IsWhole = false;
		if (Next == std::string_view::npos || All.size() - Next < BlockHeaderBytes) {
			IsWhole = false;
			break;
		}
		At = Next;
		const TAutomapKey Key{static_cast<int>(NumberAt(All, At + 4, 2)), static_cast<int>(NumberAt(All, At + 6, 2)),
			static_cast<int>(NumberAt(All, At + 8, 1))};
		const std::size_t Length = NumberAt(All, At + 9, 4);
		const std::size_t PackedLength = NumberAt(All, At + 13, 4);
		const std::string_view Rest = All.substr(At + BlockHeaderBytes);
		if (Crc(All.substr(At, CheckedHeaderBytes)) != NumberAt(All, At + 17, 4) || !IsKey(Key) || !IsBlockLength(Length)
			|| PackedLength > Rest.size() || Crc(Rest.substr(0, PackedLength)) != NumberAt(All, At + 21, 4)) {
			// Not past PackedLength: bytes may be missing, and the next area begin before that.
			IsWhole = false;
			At += BlockMark.size();
			continue;
		}
		Found[Key] = {.Packed = std::string(Rest.substr(0, PackedLength)), .Length = Length, .Changed = false};
		At += BlockHeaderBytes + PackedLength;
	}
	return IsWhole ? TOpened::Whole : TOpened::Damaged;
}

TAutomapFile::TOpened TAutomapFile::Open(const fs::path &File)
{
	Path = File;
	std::string Bytes;
	const TOpened Opened = Read(Path, Bytes, Blocks);
	IsRefused = Opened == TOpened::Refused;
	return Opened;
}

void TAutomapFile::Close()
{
	Path.clear();
	IsRefused = false;
	Blocks.clear();
}

std::optional<std::string> TAutomapFile::Get(const TAutomapKey &Key) const
{
	const auto Found = Blocks.find(Key);
	if (Found == Blocks.end())
		return std::nullopt;
	const TBlock &Block = Found->second;
	std::string Bytes(Block.Length, '\0');
	mz_ulong Length = static_cast<mz_ulong>(Bytes.size());
	if (mz_uncompress(reinterpret_cast<unsigned char *>(Bytes.data()), &Length, Raw(Block.Packed),
			static_cast<mz_ulong>(Block.Packed.size()))
			!= MZ_OK
		|| Length != Bytes.size())
		return std::nullopt;
	return Bytes;
}

bool TAutomapFile::Put(const TAutomapKey &Key, std::string_view Bytes)
{
	if (!IsKey(Key) || !IsBlockLength(Bytes.size()))
		return false;
	mz_ulong Length = mz_compressBound(static_cast<mz_ulong>(Bytes.size()));
	std::string Packed(Length, '\0');
	if (mz_compress2(reinterpret_cast<unsigned char *>(Packed.data()), &Length, Raw(Bytes), static_cast<mz_ulong>(Bytes.size()),
			PackLevel)
		!= MZ_OK)
		return false;
	Packed.resize(Length);
	Packed.shrink_to_fit();
	TBlock &Block = Blocks[Key];
	if (Block.Length == Bytes.size() && Block.Packed == Packed)
		return true;
	Block = {.Packed = std::move(Packed), .Length = Bytes.size(), .Changed = true};
	return true;
}

bool TAutomapFile::IsChanged() const
{
	return std::ranges::any_of(Blocks, [](const auto &Entry) { return Entry.second.Changed; });
}

bool TAutomapFile::Save()
{
	if (!IsChanged())
		return true;
	if (Path.empty() || IsRefused)
		return false;
	std::error_code Error;
	fs::create_directories(Path.parent_path(), Error); // if it fails, so does the writing
	// Again when another client has saved between the reading and the renaming.
	for (int Try = 0; Try < SaveTries; Try++) {
		std::string Before;
		TBlocks Theirs;
		const TOpened Opened = Read(Path, Before, Theirs);
		if (Opened == TOpened::Refused)
			return false;
		for (auto &[Key, Block] : Theirs) {
			TBlock &Ours = Blocks[Key];
			if (!Ours.Changed)
				Ours = std::move(Block);
		}
		if (Opened == TOpened::Damaged) {
			fs::path Kept = Path;
			Kept += ".damaged";
			if (!mods::PutTextFile(Kept, Before, {}, true))
				return false;
		}
		std::string Bytes(FileMark);
		for (const auto &[Key, Block] : Blocks) {
			std::string Header(BlockMark);
			AddNumber(Header, static_cast<std::uint32_t>(Key.bx), 2);
			AddNumber(Header, static_cast<std::uint32_t>(Key.by), 2);
			AddNumber(Header, static_cast<std::uint32_t>(Key.bz), 1);
			AddNumber(Header, static_cast<std::uint32_t>(Block.Length), 4);
			AddNumber(Header, static_cast<std::uint32_t>(Block.Packed.size()), 4);
			AddNumber(Header, Crc(Header), 4);
			AddNumber(Header, Crc(Block.Packed), 4);
			Bytes += Header;
			Bytes += Block.Packed;
		}
		bool IsTheSame = true;
		const auto MayReplace = [&] {
			const std::optional<std::string> Now = ReadFile(Path);
			IsTheSame = Now ? Opened != TOpened::New && *Now == Before : Opened == TOpened::New;
			return IsTheSame;
		};
		if (mods::PutTextFile(Path, Bytes, MayReplace, true)) {
			for (auto &Entry : Blocks)
				Entry.second.Changed = false;
			return true;
		}
		if (IsTheSame)
			return false;
	}
	return false;
}

int TAutomapFile::ImportOldFiles(const fs::path &Folder)
{
	int Count = 0;
	std::error_code Error;
	for (fs::directory_iterator Entry(Folder, Error); !Error && Entry != fs::directory_iterator(); Entry.increment(Error)) {
		const std::optional<TAutomapKey> Key = KeyOfOldName(Entry->path().filename());
		std::error_code FileError;
		if (!Key || !Entry->is_regular_file(FileError) || !IsBlockLength(Entry->file_size(FileError)) || FileError)
			continue;
		const std::optional<std::string> Bytes = ReadFile(Entry->path());
		if (Bytes && Put(*Key, *Bytes))
			Count++;
	}
	return Count;
}

} // namespace patella

#include "mods/Files.h"

#include <algorithm>
#include <filesystem>
#include <format>
#include <fstream>
#include <new>
#include <ranges>
#include <system_error>

namespace patella::mods {

namespace {

namespace fs = std::filesystem;

constexpr std::size_t MaxWatchedEntries = 10000;

std::expected<std::string, std::string> ReadSource(const fs::path &Path, std::string_view Name, std::uintmax_t MaxMB)
{
	const auto Refuse = [Name](std::string_view Reason) { return std::unexpected(std::format("\"{}\" {}", Name, Reason)); };
	std::error_code Error;
	if (fs::status(Path, Error).type() == fs::file_type::not_found) return std::unexpected(std::format("there is no \"{}\"", Name));
	const std::uintmax_t Size = fs::file_size(Path, Error);
	if (Error) return Refuse("cannot be read");
	if (Size > MaxMB << 20) return Refuse(std::format("is larger than {} MB", MaxMB));
	std::ifstream File(Path, std::ios::binary);
	std::string Text(static_cast<std::size_t>(Size) + 1, '\0'); // one more: it may have grown
	if (File) File.read(Text.data(), static_cast<std::streamsize>(Text.size()));
	if (!File.is_open() || File.bad()) return Refuse("cannot be read");
	Text.resize(static_cast<std::size_t>(File.gcount()));
	if (Text.size() > Size) return Refuse("changed while it was read");
	return Text;
}

// Runs Work, which makes the answer. What throws becomes an error, and an error is never empty, as callers read an empty one as
// no error. The texts are short enough for the small buffer of a string (15 characters), so that they need no memory.
template <typename TWork>
std::expected<std::string, std::string> Guarded(TWork Work)
{
	try {
		std::expected<std::string, std::string> Answer = Work();
		if (!Answer && Answer.error().empty()) return std::unexpected(std::string("cannot be read")); // PathInside's, when it ran out of memory
		return Answer;
	} catch (const std::bad_alloc &) {
		return std::unexpected(std::string("out of memory"));
	} catch (...) {
		return std::unexpected(std::string("cannot be read"));
	}
}

class TFolderFiles final : public IPackageFiles {
public:
	explicit TFolderFiles(TPackage InPackage) : Package(std::move(InPackage)) {}

	std::expected<std::string, std::string> Key(std::string_view Name) override
	{
		return Guarded([&]() -> std::expected<std::string, std::string> {
			const std::expected<fs::path, std::string> Path = PathInside(Package, Name);
			if (!Path) return std::unexpected(Path.error());
			return ToUtf8(*Path);
		});
	}

	std::expected<std::string, std::string> Read(std::string_view Name, std::uintmax_t MaxMB) override
	{
		return Guarded([&]() -> std::expected<std::string, std::string> {
			const std::expected<fs::path, std::string> Path = PathInside(Package, Name);
			if (!Path) return std::unexpected(Path.error());
			return ReadSource(*Path, Name, MaxMB);
		});
	}

private:
	TPackage Package;
};

class TOwnFiles final : public IPackageFiles {
public:
	TOwnFiles(std::string_view InModule, std::span<const TOwnFile> InFiles) : Module(InModule), Files(InFiles) {}

	std::expected<std::string, std::string> Key(std::string_view Name) override
	{
		return Guarded([&]() -> std::expected<std::string, std::string> {
			if (std::string Problem = NameProblem(Name); !Problem.empty()) return std::unexpected(std::move(Problem));
			return std::string(Name);
		});
	}

	std::expected<std::string, std::string> Read(std::string_view Name, std::uintmax_t MaxMB) override
	{
		return Guarded([&]() -> std::expected<std::string, std::string> {
			if (std::string Problem = NameProblem(Name); !Problem.empty()) return std::unexpected(std::move(Problem));
			const auto Found = std::ranges::find_if(Files, [&](const TOwnFile &File) { return File.Module == Module && File.Name == Name; });
			if (Found == Files.end()) return std::unexpected(std::format("there is no \"{}\"", Name));
			if (Found->Bytes.size() > MaxMB << 20) return std::unexpected(std::format("\"{}\" is larger than {} MB", Name, MaxMB));
			return std::string(Found->Bytes);
		});
	}

private:
	std::string Module;
	std::span<const TOwnFile> Files;
};

} // namespace

std::shared_ptr<IPackageFiles> FolderFiles(TPackage Package)
{
	return std::make_shared<TFolderFiles>(std::move(Package));
}

std::shared_ptr<IPackageFiles> OwnPackageFiles(std::string_view Module, std::span<const TOwnFile> Files)
{
	return std::make_shared<TOwnFiles>(Module, Files);
}

std::optional<std::vector<TStamp>> StampsOf(const fs::path &Folder)
{
	std::vector<TStamp> Stamps;
	std::size_t Entries = 0;
	std::error_code Error;
	// An editor's temporary file, for example.
	const auto IsGone = [](const std::error_code &Its) { return Its == std::errc::no_such_file_or_directory; };
	for (fs::recursive_directory_iterator Entry(Folder, Error), End; !Error && Entry != End; Entry.increment(Error)) {
		if (++Entries > MaxWatchedEntries) return std::nullopt;
		const fs::file_status Status = Entry->symlink_status(Error);
		if (IsGone(Error)) continue;
		if (Error) break;
		// A link that a package may use leads to a file in the same folder.
		if (IsLink(Entry->path(), Status)) {
			Entry.disable_recursion_pending();
			continue;
		}
		const bool Counts = Entry->path().extension() == ".luau" || Entry->path().extension() == ".rml" || IsStyleFile(Entry->path()) || Entry->path().filename() == "mod.json" || Entry->path().filename() == "module.json";
		if (!Counts || !fs::is_regular_file(Status)) continue;
		TStamp Stamp{Entry->path(), Entry->file_size(Error), {}};
		if (!Error) Stamp.Changed = Entry->last_write_time(Error);
		if (IsGone(Error)) continue;
		if (Error) break;
		Stamps.push_back(std::move(Stamp));
	}
	if (Error) return std::nullopt;
	std::ranges::sort(Stamps, {}, &TStamp::File);
	return Stamps;
}

bool IsStyleFile(const fs::path &File) { return File.extension() == ".rcss" || File.extension() == ".png"; }

bool IsStyleChange(const std::vector<TStamp> &One, const std::vector<TStamp> &Other)
{
	const auto Rest = [](const std::vector<TStamp> &All) { return All | std::views::filter([](const TStamp &Stamp) { return !IsStyleFile(Stamp.File); }); };
	return std::ranges::equal(Rest(One), Rest(Other));
}

} // namespace patella::mods

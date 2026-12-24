#include "mods/Files.h"

#include <algorithm>
#include <filesystem>
#include <format>
#include <new>
#include <fstream>
#include <system_error>

namespace patella::mods {

namespace {

namespace fs = std::filesystem;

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

} // namespace patella::mods

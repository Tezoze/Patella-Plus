#include "mods/Skins.h"

#include "mods/Files.h"

#include <algorithm>
#include <array>
#include <filesystem>
#include <format>
#include <system_error>
#include <utility>

namespace patella::mods {

namespace {

constexpr std::string_view StyleFile = "style.rcss";
constexpr std::array Versions = {740, 772, 800, 860};

std::string PictureFile(int Version) { return std::format("pictures-{}.png", Version); }

// Also where it can't be told: reading it gives the reason.
bool Has(const TPackage &Package, std::string_view Name)
{
	const auto File = PathInside(Package, Name);
	if (!File) return true;
	std::error_code Error;
	return std::filesystem::exists(*File, Error) || Error;
}

} // namespace

std::expected<TSkinFiles, std::string> ReadSkin(const TPackage &Package, int Version)
{
	const bool HasStyle = Has(Package, StyleFile);
	if (!HasStyle && std::ranges::none_of(Versions, [&Package](int Its) { return Has(Package, PictureFile(Its)); }))
		return std::unexpected(std::format("it has neither {} nor {}", StyleFile, PictureFile(Version)));
	const auto Files = FolderFiles(Package);
	TSkinFiles Result;
	const auto Read = [&](std::string_view Name, std::uintmax_t MaxMB, std::string &Into) -> std::string {
		auto Its = Files->Read(Name, MaxMB);
		if (!Its) return std::move(Its.error());
		Into = std::move(*Its);
		return {};
	};
	if (HasStyle)
		if (std::string Problem = Read(StyleFile, 1, Result.Style); !Problem.empty()) return std::unexpected(std::move(Problem));
	if (const std::string Name = PictureFile(Version); Has(Package, Name))
		if (std::string Problem = Read(Name, 8, Result.Picture); !Problem.empty()) return std::unexpected(std::move(Problem));
	return Result;
}

} // namespace patella::mods

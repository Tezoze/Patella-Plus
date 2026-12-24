#include "mods/PlayerFiles.h"

#include "mods/Package.h"

#include <format>
#include <fstream>
#include <random>
#include <system_error>

namespace patella::mods {

namespace fs = std::filesystem;

namespace {

constexpr std::size_t TemporaryDigits = 16; // and ".tmp"

} // namespace

std::string NotAFolder(const fs::path &Folder, std::string_view Shown)
{
	std::error_code Error;
	const fs::file_status Status = fs::symlink_status(Folder, Error);
	if (Status.type() == fs::file_type::not_found) return {};
	if (Error) return std::format("{} can't be read", Shown);
	if (IsLink(Folder, Status)) return std::format("{} is a link, not a folder", Shown);
	if (!fs::is_directory(Status)) return std::format("{} is not a folder", Shown);
	return {};
}

std::optional<std::string> ReadTextFile(const fs::path &Path, std::size_t MaxBytes)
{
	std::ifstream File(Path, std::ios::binary);
	if (!File) return std::nullopt;
	std::string Text(MaxBytes + 1, '\0');
	File.read(Text.data(), static_cast<std::streamsize>(Text.size()));
	if (File.bad()) return std::nullopt;
	Text.resize(static_cast<std::size_t>(File.gcount()));
	return Text;
}

bool WriteTextFile(const fs::path &Path, std::string_view Text)
{
	std::ofstream File(Path, std::ios::binary | std::ios::trunc);
	File.write(Text.data(), static_cast<std::streamsize>(Text.size()));
	File.close(); // only now has everything been written, or not
	return !File.fail();
}

bool PutTextFile(const fs::path &Path, std::string_view Text, const std::function<bool()> &MayReplace)
{
	const fs::path Temporary = Path.parent_path() / TemporaryName();
	std::error_code Error;
	bool IsDone = WriteTextFile(Temporary, Text) && (!MayReplace || MayReplace());
	if (IsDone) {
		fs::rename(Temporary, Path, Error);
		IsDone = !Error;
	}
	if (!IsDone) fs::remove(Temporary, Error);
	return IsDone;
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

} // namespace patella::mods

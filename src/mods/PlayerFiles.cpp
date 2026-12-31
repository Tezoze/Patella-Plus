#include "mods/PlayerFiles.h"

#include "mods/Package.h"

#include <format>
#include <fstream>
#include <random>
#include <system_error>

#include <fcntl.h>
#if defined(_WIN32)
#include <io.h>
#include <share.h>
#else
#include <unistd.h>
#endif

namespace patella::mods {

namespace fs = std::filesystem;

namespace {

constexpr std::size_t TemporaryDigits = 16; // and ".tmp"

// Waits until the disk has the file.
bool Flush(const fs::path &Path)
{
#if defined(_WIN32)
	int File = -1;
	if (_wsopen_s(&File, Path.c_str(), _O_RDWR | _O_BINARY, _SH_DENYNO, 0) != 0) return false;
	const bool IsDone = _commit(File) == 0;
	_close(File);
#else
	const int File = ::open(Path.c_str(), O_RDWR | O_CLOEXEC);
	if (File < 0) return false;
	const bool IsDone = ::fsync(File) == 0;
	::close(File);
#endif
	return IsDone;
}

// An empty file that only the player's own account can read, before anything is in it.
bool MakePrivate(const fs::path &Path)
{
	std::error_code Error;
	if (!WriteTextFile(Path, {})) return false;
	fs::permissions(Path, fs::perms::owner_read | fs::perms::owner_write, Error);
	return !Error;
}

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

bool PutTextFile(const fs::path &Path, std::string_view Text, const std::function<bool()> &MayReplace, bool IsFlushed, bool IsPrivate)
{
	const fs::path Temporary = Path.parent_path() / TemporaryName();
	std::error_code Error;
	bool IsDone = (!IsPrivate || MakePrivate(Temporary)) && WriteTextFile(Temporary, Text) && (!IsFlushed || Flush(Temporary)) && (!MayReplace || MayReplace());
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

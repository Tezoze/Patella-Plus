#include "mods/Skins.h"

#include "mods/Files.h"
#include "mods/Json.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <format>
#include <fstream>
#include <map>
#include <optional>
#include <system_error>
#include <utility>

namespace patella::mods {

namespace {

namespace fs = std::filesystem;
using TObject = std::map<std::string, TJson>;

constexpr std::string_view StyleFile = "style.rcss", ImageFolder = "images/";
constexpr std::array Versions = {740, 772, 800, 860};
constexpr std::string_view ReadMe = R"(These are the client's own pictures, one PNG for each frame, button and icon.

- Change the ones you like, and delete the others: the client uses its own for them.
- Options, Skins, Apply reads them again.
- A button has its pictures below each other: up, then pressed. Frames and buttons may be larger; in skin.json
  "images": {"ui/window": {"border": [17, 4, 4, 4]}} says how wide the edges are (top, right, bottom, left), and
  "images": {"ui/button": {"hover": true}} that there is one more picture at the end, for under the mouse.
- cursors, map and marks keep their size.

What you have not changed belongs to CipSoft. Delete it before you give this folder to anyone.
)";

std::string PictureFile(int Version) { return std::format("pictures-{}.png", Version); }
std::string ImageFile(std::string_view Name) { return std::format("{}{}.png", ImageFolder, Name); }

// Also where it can't be told: reading it gives the reason.
bool Has(const TPackage &Package, std::string_view Name)
{
	const auto File = PathInside(Package, Name);
	if (!File) return true;
	std::error_code Error;
	return std::filesystem::exists(*File, Error) || Error;
}

bool IsImage(std::string_view Name) { return Name == StartImage || std::ranges::contains(SkinImages(), Name, &TSkinImage::File); }

std::optional<TBorder> BorderFrom(const TJson &Its)
{
	const auto *const Sides = std::get_if<std::vector<TJson>>(&Its.Value);
	if (Sides == nullptr || Sides->size() != 4) return std::nullopt;
	std::array<int, 4> Numbers{};
	for (std::size_t Index = 0; Index < 4; ++Index) {
		const auto *const Number = std::get_if<double>(&(*Sides)[Index].Value);
		if (Number == nullptr || !(*Number >= 0 && *Number <= 1024) || std::floor(*Number) != *Number) return std::nullopt;
		Numbers[Index] = static_cast<int>(*Number);
	}
	return TBorder{Numbers[0], Numbers[1], Numbers[2], Numbers[3]};
}

// What skin.json says about the images.
void ReadLooks(IPackageFiles &Files, TSkinFiles &Into)
{
	const auto Text = Files.Read("skin.json", 1);
	const auto Json = Text ? ParseJson(*Text) : std::unexpected(Text.error());
	const auto *const All = Json ? std::get_if<TObject>(&Json->Value) : nullptr;
	if (All == nullptr || !All->contains("images")) return;
	const auto *const Images = std::get_if<TObject>(&All->at("images").Value);
	if (Images == nullptr) {
		Into.Problems.emplace_back("skin.json: \"images\" is not an object");
		return;
	}
	for (const auto &[Name, Look] : *Images) {
		const auto Tell = [&Into, &Name](std::string_view What) { Into.Problems.push_back(std::format("skin.json, \"{}\": {}", Name.substr(0, 40), What)); };
		const auto *const Its = std::get_if<TObject>(&Look.Value);
		const auto Image = std::ranges::find(Into.Images, Name, &TImageFile::Name);
		if (!IsImage(Name) || Name == StartImage) Tell("there is no such image");
		else if (Its == nullptr) Tell("it is not an object");
		else
			for (const auto &[Key, Value] : *Its) {
				const auto *const Hover = std::get_if<bool>(&Value.Value);
				const std::optional<TBorder> Border = Key == "border" ? BorderFrom(Value) : std::nullopt;
				if (Key == "border" && !Border) Tell("\"border\" is four numbers: top, right, bottom, left");
				else if (Key == "hover" && Hover == nullptr) Tell("\"hover\" is true or false");
				else if (Key != "border" && Key != "hover") Tell(std::format("\"{}\" is unknown", Key.substr(0, 40)));
				else if (Image == Into.Images.end()) continue; // it isn't there
				else if (Border) Image->Border = Border;
				else Image->HasHover = *Hover;
			}
	}
}

// A name with a mistake would never be seen.
void FindStrangers(const TPackage &Package, TSkinFiles &Into)
{
	std::error_code Error;
	const fs::path Folder = Package.Folder / "images";
	for (fs::recursive_directory_iterator Its(Folder, Error), End; !Error && Its != End; Its.increment(Error)) {
		if (Its->path().extension() != ".png") continue;
		std::string Name = ToUtf8(Its->path().lexically_relative(Folder).replace_extension());
		std::ranges::replace(Name, '\\', '/');
		if (!IsImage(Name)) Into.Problems.push_back(std::format("images/{}.png: the client has no such image", Name.substr(0, 60)));
		if (Into.Problems.size() >= 20) return;
	}
}

bool WriteBytes(const fs::path &File, std::string_view Bytes)
{
	std::error_code Error;
	fs::create_directories(File.parent_path(), Error);
	std::ofstream To(File, std::ios::binary | std::ios::trunc);
	To.write(Bytes.data(), static_cast<std::streamsize>(Bytes.size()));
	To.close();
	return !To.fail();
}

} // namespace

std::expected<TSkinFiles, std::string> ReadSkin(const TPackage &Package, int Version)
{
	const bool HasStyle = Has(Package, StyleFile), HasImages = Has(Package, "images");
	if (!HasStyle && !HasImages && std::ranges::none_of(Versions, [&Package](int Its) { return Has(Package, PictureFile(Its)); }))
		return std::unexpected(std::format("it has no {}, no images and no {}", StyleFile, PictureFile(Version)));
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
	if (!HasImages) return Result;
	const auto ReadImage = [&](std::string_view Name) {
		const std::string File = ImageFile(Name);
		if (!Has(Package, File)) return;
		TImageFile Its{.Name = std::string(Name), .Png = {}, .Border = {}};
		if (std::string Problem = Read(File, Name == StartImage ? 16 : 2, Its.Png); !Problem.empty()) Result.Problems.push_back(std::move(Problem));
		else Result.Images.push_back(std::move(Its));
	};
	ReadImage(StartImage);
	for (const TSkinImage &Its : SkinImages()) ReadImage(Its.File);
	ReadLooks(*Files, Result);
	FindStrangers(Package, Result);
	return Result;
}

std::expected<std::string, std::string> WriteSkin(const fs::path &SkinsFolder, const std::vector<std::pair<std::string, std::string>> &Images)
{
	std::error_code Error;
	fs::create_directories(SkinsFolder, Error);
	for (int Number = 1; Number < 1000; ++Number) {
		const std::string Id = Number == 1 ? "my-skin" : std::format("my-skin-{}", Number);
		const fs::path Folder = SkinsFolder / Id;
		if (!fs::create_directory(Folder, Error)) {
			if (Error) break;
			continue; // there is one
		}
		const std::string Json = std::format("{{\n\t\"id\": \"{}\",\n\t\"name\": \"My Skin{}\",\n\t\"version\": \"1.0.0\",\n\t\"api\": 1,\n\t\"images\": {{}}\n}}\n", Id, Number == 1 ? "" : std::format(" {}", Number));
		const bool IsWritten = std::ranges::all_of(Images, [&Folder](const auto &Its) { return WriteBytes(Folder / FromUtf8(ImageFile(Its.first)), Its.second); });
		if (IsWritten && WriteBytes(Folder / "read-me.txt", ReadMe) && WriteBytes(Folder / "skin.json", Json)) return Id;
		fs::remove_all(Folder, Error); // made just now
		break;
	}
	return std::unexpected("the skin can't be written: is the disk full, or the folder read-only?");
}

} // namespace patella::mods

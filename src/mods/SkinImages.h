// SkinImages.h: the images of a skin: one PNG for each frame, button and icon of the client, in the skin's folder images/. What the
// client draws in several ways, a button that is up and one that is pressed, stands in one image, one below the other. Here is
// which files there are, how one is made of the client's own picture, and how it is cut into the parts of a frame again. Portable.

#pragma once

#include "ui/Page.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <expected>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace patella::mods {

struct TSkinImage {
	std::string_view File;                  // in images/, without ".png"
	std::array<std::string_view, 4> States; // the names of skin(...), from the top; the rest is empty
	bool IsClients = false;                 // the client draws it itself, onto the map or as the mouse cursor: only in its own size

	[[nodiscard]] std::size_t Count() const { return States.size() - static_cast<std::size_t>(std::ranges::count(States, std::string_view())); }
};
[[nodiscard]] std::span<const TSkinImage> SkinImages();

// The picture of the start screen, which has any size.
inline constexpr std::string_view StartImage = "background";

// How much of an image is the edge of a frame. The middle is repeated.
struct TBorder {
	int Top = 0, Right = 0, Bottom = 0, Left = 0;
	bool operator==(const TBorder &) const = default;
};
[[nodiscard]] TBorder BorderOf(const ui::TSkinParts &Parts);

// A file of a skin, and what its skin.json says about it.
struct TImageFile {
	std::string Name; // a TSkinImage's File, or StartImage
	std::string Png;
	std::optional<TBorder> Border; // none: the client's
	bool HasHover = false;         // one more state, the last: under the mouse
	bool operator==(const TImageFile &) const = default;
};

// The client's own parts as one image. States that the client's files don't have are left out; without any the image is empty.
[[nodiscard]] ui::TPixels ComposeImage(const ui::TPixels &From, std::span<const ui::TSkinParts> States);

// What the skins of the images are, in one picture below Under. The error of an image is a text for the player.
class TImageSet {
public:
	// Own: the client's border of the first state.
	std::string Add(const TSkinImage &Its, const TImageFile &File, ui::TPixels Pixels, const TBorder &Own);
	void Clear();
	// Under gets all images below what it has, and the places in it are known from then on.
	void AppendTo(ui::TPixels &Under);
	[[nodiscard]] const ui::TSkinParts *Find(std::string_view Skin) const;

private:
	struct TPlaced {
		ui::TPixels Pixels;
		std::vector<std::string_view> Skins;
		TBorder Border;
		bool HasHover = false;
		int x = 0, y = 0; // among the images
	};
	std::vector<TPlaced> Images;
	std::map<std::string_view, ui::TSkinParts> Places;
	int x = 0, y = 0, RowHeight = 0, Width = 0;
};

} // namespace patella::mods

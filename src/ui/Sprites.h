// Sprites.h: <item id count> and <outfit type head body legs feet addons> or <outfit creature>, drawn as the client draws them.
// <item number count> is the same for one inside a list, where no element of a module may have an id.

#pragma once

#include "ui/Drawing.h"
#include "ui/Fonts.h"
#include "ui/Page.h"

#include <RmlUi/Core/ElementInstancer.h>

#include <array>
#include <cstdint>
#include <map>
#include <vector>

namespace patella::ui {

// Sprites in one image, each with a border of its own edge pixels. The least recently used makes room, but never one that this
// frame has drawn.
class TSprites {
public:
	TSprites(IPictures &From, TDrawing &To, TFonts &With) : Pictures(From), Drawing(To), Fonts(With) {}

	void Refresh();
	// In a square whose corner is at (x, y) in the page.
	void Draw(const TThing &Thing, float x, float y, float Size, float Opacity);
	[[nodiscard]] IPictures &Source() { return Pictures; }
	[[nodiscard]] TDrawing &Target() { return Drawing; }

private:
	static constexpr int Cell = 34, PerLine = 32, Side = Cell * PerLine;
	static constexpr std::size_t Cells = static_cast<std::size_t>(PerLine) * PerLine;
	struct TKey {
		int Sprite = 0, Mask = 0;
		std::array<std::uint32_t, 4> Colors{};
		auto operator<=>(const TKey &) const = default;
	};
	struct TCell {
		TKey Key; // Sprite 0: free
		std::uint64_t Used = 0;
	};
	// Its cell; Cells: there is no room in this frame, or no such sprite.
	std::size_t Find(const TKey &Key);

	IPictures &Pictures;
	TDrawing &Drawing;
	TFonts &Fonts;
	TImage Image;
	std::vector<TCell> Places;
	std::map<TKey, std::size_t> Known;
	unsigned Generation = 0;
};

class TThingInstancer final : public Rml::ElementInstancer {
public:
	explicit TThingInstancer(TSprites &Its) : Sprites(Its) {}
	Rml::ElementPtr InstanceElement(Rml::Element *Parent, const Rml::String &Tag, const Rml::XMLAttributes &Attributes) override;
	void ReleaseElement(Rml::Element *Element) override;

private:
	TSprites &Sprites;
};

} // namespace patella::ui

#include "ui/Sprites.h"

#include <RmlUi/Core/ComputedValues.h>
#include <RmlUi/Core/Element.h>

#include <algorithm>
#include <cmath>
#include <span>

namespace patella::ui {

namespace {

constexpr float UsualSize = 32;
constexpr Rml::byte CountGrey = 192; // the client's colour of the counts in its bags

// The client's rule (TSurfaceVulkan::WriteMaskedImage): where the mask is yellow, red, green or blue, the sprite's grey in the
// colour of head, body, legs or feet.
void Dye(std::span<std::uint32_t, 1024> Sprite, std::span<const std::uint32_t, 1024> Mask, const std::array<std::uint32_t, 4> &Colors)
{
	for (std::size_t Index = 0; Index < Sprite.size(); ++Index) {
		std::size_t Part = 0;
		switch (Mask[Index]) {
		case 0xFFFFFF00U: Part = 0; break;
		case 0xFFFF0000U: Part = 1; break;
		case 0xFF00FF00U: Part = 2; break;
		case 0xFF0000FFU: Part = 3; break;
		default: continue;
		}
		const std::uint32_t From = Sprite[Index], With = Colors[Part];
		const std::uint32_t Grey = ((From >> 8 & 255U) * 59U + (From >> 16 & 255U) * 30U + (From & 255U) * 11U) / 100U;
		std::uint32_t Result = 0xFF000000U;
		for (int Shift = 0; Shift < 24; Shift += 8) Result |= (With >> Shift & 255U) * Grey / 256U << Shift;
		Sprite[Index] = Result;
	}
}

class TThingElement final : public Rml::Element, private IMoving {
public:
	TThingElement(const Rml::String &Tag, TSprites &Its) : Element(Tag), Sprites(Its) {}

	bool GetIntrinsicDimensions(Rml::Vector2f &Size, float &Ratio) override
	{
		Size = {UsualSize, UsualSize};
		Ratio = 1;
		return true;
	}

protected:
	void OnRender() override
	{
		try {
			const Rml::Vector2f Place = GetAbsoluteOffset(Rml::BoxArea::Content).Round(), Room = GetBox().GetSize().Round();
			if (Sprites.Target().Visible().Shows(Place.x, Place.y, Room.x, Room.y)) Sprites.Target().Draw(*this, Sprites.Target().Visible()); // a count may be wider than its item
		} catch (...) {
			Sprites.Target().Miss();
		}
	}

private:
	void DrawNow() override
	{
		const Rml::Vector2f Place = GetAbsoluteOffset(Rml::BoxArea::Content).Round(), Room = GetBox().GetSize().Round();
		TThing Thing;
		if (Find(Thing)) Sprites.Draw(Thing, Place.x, Place.y, (std::min)(Room.x, Room.y), GetComputedValues().opacity());
	}
	[[nodiscard]] int Number(const char *Name) const { return GetAttribute<int>(Name, 0); }

	bool Find(TThing &Out)
	{
		IPictures &From = Sprites.Source();
		if (GetTagName() == "item") return From.Item(Number(HasAttribute("number") ? "number" : "id"), Number("count"), Out);
		if (const Rml::Variant *Creature = GetAttribute("creature")) return From.Creature(Creature->Get<unsigned>(0U), Out);
		return From.Outfit({Number("type"), Number("head"), Number("body"), Number("legs"), Number("feet"), Number("addons")}, Out);
	}

	TSprites &Sprites;
};

} // namespace

Rml::ElementPtr TThingInstancer::InstanceElement(Rml::Element *, const Rml::String &Tag, const Rml::XMLAttributes &)
{
	return Rml::ElementPtr(new TThingElement(Tag, Sprites));
}

void TThingInstancer::ReleaseElement(Rml::Element *Element)
{
	delete Element;
}

void TSprites::Refresh()
{
	if (Pictures.Generation() == Generation && Pictures.IsSmooth() == Image.IsSmooth) return;
	Generation = Pictures.Generation();
	Drawing.Forget(Image);
	Image.IsSmooth = Pictures.IsSmooth();
	Places.clear();
	Known.clear();
}

std::size_t TSprites::Find(const TKey &Key)
{
	const std::uint64_t Now = Pictures.Frame();
	if (const auto Found = Known.find(Key); Found != Known.end()) {
		Places[Found->second].Used = Now;
		return Found->second;
	}
	std::array<std::uint32_t, 1024> Pixels{};
	if (!Pictures.Sprite(Key.Sprite, Pixels)) return Cells;
	if (Key.Mask != 0) {
		std::array<std::uint32_t, 1024> Mask{};
		if (Pictures.Sprite(Key.Mask, Mask)) Dye(Pixels, Mask, Key.Colors);
	}
	if (Places.empty()) {
		Image.Pixels.Width = Image.Pixels.Height = Side;
		Image.Pixels.Colors.assign(static_cast<std::size_t>(Side) * Side, 0);
		Places.resize(Cells);
	}
	const auto Oldest = std::ranges::min_element(Places, {}, &TCell::Used);
	if (Oldest->Key.Sprite != 0) {
		if (Oldest->Used == Now) return Cells;
		Known.erase(Oldest->Key);
	}
	const auto Place = static_cast<std::size_t>(Oldest - Places.begin());
	Oldest->Key = Key;
	Oldest->Used = Now;
	Known.emplace(Key, Place);

	std::array<std::uint32_t, static_cast<std::size_t>(Cell) * Cell> Framed{};
	for (int y = 0; y < Cell; ++y)
		for (int x = 0; x < Cell; ++x) Framed[static_cast<std::size_t>(y * Cell + x)] = Pixels[static_cast<std::size_t>(std::clamp(y - 1, 0, 31) * 32 + std::clamp(x - 1, 0, 31))];
	Drawing.Change(Image, static_cast<int>(Place) % PerLine * Cell, static_cast<int>(Place) / PerLine * Cell, Cell, Cell, Framed);
	return Place;
}

void TSprites::Draw(const TThing &Thing, float x, float y, float Size, float Opacity)
{
	if (Size < 1 || Thing.ExactSize <= 0 || !Drawing.Visible().Shows(x, y, Size, Size)) return;
	const auto Alpha = static_cast<Rml::byte>(std::lround(std::clamp(Opacity, 0.F, 1.F) * 255));
	// As TGraphics::DrawObject, in whole pixels.
	const int Whole = static_cast<int>(Size);
	const int Scale = Whole * 32 / Thing.ExactSize;
	// Where a pixel's middle falls between two of the sprite, always the left and the lower one, so that nothing changes where it
	// is moved. In the client's own windows the graphics card's rounding decides; this is what comes nearest to them.
	const float Between = Image.IsSmooth ? 0 : 1.F / 256;
	TQuads Quads(Image);
	for (const TThing::TPart &Part : Thing.Parts) {
		if (Part.Sprite <= 0) continue;
		const std::size_t Place = Find({Part.Sprite, Part.Mask, Part.Mask != 0 ? Thing.Colors : std::array<std::uint32_t, 4>{}});
		if (Place == Cells) continue;
		const auto u = static_cast<float>(static_cast<int>(Place) % PerLine * Cell + 1) - Between, v = static_cast<float>(static_cast<int>(Place) / PerLine * Cell + 1) + Between;
		Quads.Add(x + static_cast<float>(Whole - Part.Column * Scale), y + static_cast<float>(Whole - Part.Row * Scale), static_cast<float>(Scale), static_cast<float>(Scale), u, v, 32, 32,
			Rml::ColourbPremultiplied(Alpha, Alpha));
	}
	Drawing.Draw(Quads);
	if (Thing.Count.empty()) return;
	TQuads Letters(Fonts.Image(TPageFont::Bordered));
	const auto Grey = static_cast<Rml::byte>(CountGrey * Alpha / 255);
	const float Top = Thing.CountAtTop ? 1 : Size - 1 - static_cast<float>(Fonts.Height(TPageFont::Bordered, Thing.Count));
	Fonts.AddText(Letters, TPageFont::Bordered, x + Size - 1, y + Top, Thing.Count, Rml::ColourbPremultiplied(Grey, Alpha), true);
	Drawing.Draw(Letters);
}

} // namespace patella::ui

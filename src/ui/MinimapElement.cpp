#include "ui/MinimapElement.h"

#include <RmlUi/Core/ComputedValues.h>
#include <RmlUi/Core/Element.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <string>
#include <string_view>

namespace patella::ui {

namespace {

constexpr int MostPlace = 65535, MostFloor = 15; // of the game's world

std::optional<std::array<int, 3>> PlaceIn(std::string_view Text)
{
	std::array<int, 3> Result{};
	for (std::size_t Index = 0; Index < Result.size(); ++Index) {
		const std::string_view One = Text.substr(0, Text.find(','));
		const auto [End, Error] = std::from_chars(One.data(), One.data() + One.size(), Result[Index]);
		if (Error != std::errc() || End != One.data() + One.size() || Result[Index] < 0 || Result[Index] > (Index == 2 ? MostFloor : MostPlace)) return std::nullopt;
		if ((One.size() == Text.size()) != (Index == 2)) return std::nullopt;
		Text.remove_prefix((std::min)(One.size() + 1, Text.size()));
	}
	return Result;
}

class TMinimapElement final : public Rml::Element, private IMoving {
public:
	TMinimapElement(const Rml::String &Tag, IPictures &From, TDrawing &To) : Element(Tag), Pictures(From), Drawing(To) {}
	~TMinimapElement() override { Forget(); }
	TMinimapElement(const TMinimapElement &) = delete;
	TMinimapElement &operator=(const TMinimapElement &) = delete;

protected:
	void OnRender() override
	{
		try {
			const auto [Place, Room] = Area();
			if (Drawing.Visible().Shows(Place.x, Place.y, Room.x, Room.y)) Drawing.Draw(*this, Drawing.Visible());
		} catch (...) {
			Drawing.Miss();
		}
	}

private:
	struct TPlaced {
		Rml::Vector2f Place, Room;
	};
	[[nodiscard]] TPlaced Area()
	{
		Rml::Vector2f Room = GetBox().GetSize().Round();
		Room.x = std::clamp(Room.x, 0.F, static_cast<float>(MaxMinimapSize));
		Room.y = std::clamp(Room.y, 0.F, static_cast<float>(MaxMinimapSize));
		return {GetAbsoluteOffset(Rml::BoxArea::Content).Round(), Room};
	}

	// The client says whether the map is another one than that of the last picture.
	void DrawNow() override
	{
		const auto [Place, Room] = Area();
		const int Width = static_cast<int>(Room.x), Height = static_cast<int>(Room.y);
		if (Width <= 0 || Height <= 0) return;
		const TMinimapView Its = MinimapOf(*this).value_or(TMinimapView());
		if (Image.Pixels.Width != Width || Image.Pixels.Height != Height) {
			Forget();
			Image.Pixels = {Width, Height, {}};
		}
		if (Its != Shown || Image.Pixels.Colors.empty()) State = {};
		Shown = Its;
		const TMinimapState Before = State;
		if (!Pictures.Minimap(Its, Width, Height, State, Fresh)) {
			State = {};
			return;
		}
		if (State != Before) {
			if (Image.Pixels.Colors.empty()) Image.Pixels.Colors = Fresh.Colors;
			else Drawing.Change(Image, 0, 0, Width, Height, Fresh.Colors);
		}
		const auto Alpha = static_cast<Rml::byte>(std::lround(std::clamp(GetComputedValues().opacity(), 0.F, 1.F) * 255));
		TQuads Quads(Image);
		Quads.Add(Place.x, Place.y, Room.x, Room.y, 0, 0, Room.x, Room.y, Rml::ColourbPremultiplied(Alpha, Alpha));
		Drawing.Draw(Quads);
	}

	void Forget() noexcept
	{
		try {
			Drawing.Forget(Image);
		} catch (...) {
			// No memory: the surface keeps it until it is made anew.
		}
	}

	IPictures &Pictures;
	TDrawing &Drawing;
	TImage Image;
	TPixels Fresh;
	TMinimapView Shown;
	TMinimapState State;
};

} // namespace

std::optional<TMinimapView> MinimapOf(const Rml::Element &Its)
{
	if (Its.GetTagName() != "minimap") return std::nullopt;
	TMinimapView Result;
	if (const int Zoom = Its.GetAttribute<int>("zoom", 0); Zoom == 1 || Zoom == 2 || Zoom == 4 || Zoom == 8) Result.Zoom = Zoom;
	Result.CanPan = Its.HasAttribute("pan");
	Result.At = PlaceIn(Its.GetAttribute<Rml::String>("at", ""));
	return Result;
}

Rml::ElementPtr TMinimapInstancer::InstanceElement(Rml::Element *, const Rml::String &Tag, const Rml::XMLAttributes &)
{
	return Rml::ElementPtr(new TMinimapElement(Tag, Pictures, Drawing));
}

void TMinimapInstancer::ReleaseElement(Rml::Element *Element)
{
	delete Element;
}

} // namespace patella::ui

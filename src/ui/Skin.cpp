#include "ui/Skin.h"

#include "ui/Library.h"

#include <RmlUi/Core/ComputedValues.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/PropertyDefinition.h>
#include <RmlUi/Core/PropertyDictionary.h>
#include <RmlUi/Core/PropertySpecification.h>
#include <RmlUi/Core/RenderBox.h>

#include <algorithm>
#include <cmath>
#include <format>
#include <string>

namespace patella::ui {

namespace {

class TSkinDecorator final : public Rml::Decorator {
public:
	TSkinDecorator(TSkinInstancer &Its, std::size_t Number, float ItsStart) : Owner(Its), Skin(Number), Start(ItsStart) {}
	Rml::DecoratorDataHandle GenerateElementData(Rml::Element *, Rml::BoxArea Area) const override { return static_cast<Rml::DecoratorDataHandle>(Area) + 1; }
	void ReleaseElementData(Rml::DecoratorDataHandle) const override {}
	void RenderElement(Rml::Element *Element, Rml::DecoratorDataHandle Data) const override
	{
		try {
			const Rml::RenderBox Box = Element->GetRenderBox(static_cast<Rml::BoxArea>(Data - 1));
			const Rml::Vector2f Place = (Element->GetAbsoluteOffset(Rml::BoxArea::Border) + Box.GetFillOffset()).Round(), Size = Box.GetFillSize().Round();
			Owner.Draw(Skin, Start, Place.x, Place.y, Size.x, Size.y, Element->GetComputedValues().opacity(), Element->IsPseudoClassSet("hover"));
		} catch (...) {
			Owner.Target().Miss();
		}
	}

private:
	TSkinInstancer &Owner;
	std::size_t Skin;
	float Start;
};

// Repeats a part over an area, where it can be seen. Shift: how much of the first row is cut off, less than a part.
void Fill(TQuads &Quads, const TView &View, const TArea &Part, float x, float y, float Width, float Height, Rml::ColourbPremultiplied Color, float Shift = 0)
{
	if (Part.Width <= 0 || Part.Height <= 0 || Width <= 0 || Height <= 0 || !View.Shows(x, y, Width, Height)) return;
	const auto StepX = static_cast<float>(Part.Width), StepY = static_cast<float>(Part.Height);
	const float FirstX = (std::max)(0.F, std::floor((View.Left - x) / StepX)) * StepX, FirstY = (std::max)(0.F, std::floor((View.Top - y + Shift) / StepY)) * StepY - Shift;
	const float EndX = (std::min)(Width, View.Right - x), EndY = (std::min)(Height, View.Bottom - y);
	for (float Row = FirstY; Row < EndY; Row += StepY) {
		const float Down = (std::max)(Row, 0.F), Cut = Down - Row;
		for (float Across = FirstX; Across < EndX; Across += StepX) {
			const float PartWidth = (std::min)(StepX, Width - Across), PartHeight = (std::min)(StepY - Cut, Height - Down);
			Quads.Add(x + Across, y + Down, PartWidth, PartHeight, static_cast<float>(Part.x), static_cast<float>(Part.y) + Cut, PartWidth, PartHeight, Color);
		}
	}
}

} // namespace

bool HasSkin(std::string_view Name)
{
	if (std::ranges::contains(SkinNames, Name)) return true;
	std::string All;
	for (const std::string_view Known : SkinNames) All.append(All.empty() ? "" : ", ").append(Known);
	Tell(std::format("no skin \"{}\"; there are: {}", Name.substr(0, 40), All));
	return false;
}

TSkinInstancer::TSkinInstancer(IPictures &From, TDrawing &To) : Pictures(From), Drawing(To), NameId(RegisterProperty("name", "").AddParser("string").GetId()), StartId(RegisterProperty("start", "0px").AddParser("length").GetId())
{
	RegisterShorthand("decorator", "name, start", Rml::ShorthandType::FallThrough);
	Generation = Pictures.Generation();
}

Rml::SharedPtr<Rml::Decorator> TSkinInstancer::InstanceDecorator(const Rml::String &, const Rml::PropertyDictionary &Properties, const Rml::DecoratorInstancerInterface &)
{
	try {
		const Rml::Property *Its = Properties.GetProperty(NameId);
		const std::string Name = Its != nullptr ? Its->Get<Rml::String>() : std::string();
		if (!HasSkin(Name)) return nullptr;
		const auto Found = std::ranges::find(SkinNames, std::string_view(Name));
		const Rml::Property *Start = Properties.GetProperty(StartId);
		return Rml::MakeShared<TSkinDecorator>(*this, static_cast<std::size_t>(Found - SkinNames.begin()), Start != nullptr ? Start->Get<float>() : 0.F);
	} catch (...) {
		return nullptr;
	}
}

void TSkinInstancer::Refresh()
{
	if (Pictures.Generation() == Generation) return;
	Generation = Pictures.Generation();
	Drawing.Forget(Image);
	Image.Pixels = {};
	Skins = {};
}

void TSkinInstancer::Draw(std::size_t Skin, float Start, float x, float y, float Width, float Height, float Opacity, bool IsUnderMouse)
{
	const TView View = Drawing.Visible();
	if (!View.Shows(x, y, Width, Height)) return;
	if (Image.Pixels.Colors.empty() && !Pictures.Skins(Image.Pixels)) {
		Drawing.Miss();
		return;
	}
	std::optional<TSkinParts> &Its = Skins[Skin];
	if (!Its) {
		Its.emplace();
		if (!Pictures.Skin(SkinNames[Skin], *Its)) *Its = {};
	}
	const auto Alpha = static_cast<Rml::byte>(std::lround(std::clamp(Opacity, 0.F, 1.F) * 255));
	const Rml::ColourbPremultiplied Color(Alpha, Alpha);
	const auto &Areas = IsUnderMouse && Its->Hover ? *Its->Hover : Its->Areas;
	const auto WidthOf = [&](std::size_t Part) { return static_cast<float>(Areas[Part].Width); };
	// Of a box that is lower than its frame the upper edge is cut to it, and the lower one to what is left below.
	const auto HeightOf = [&](std::size_t Part) {
		const auto Whole = [&](std::size_t One) { return static_cast<float>(Areas[One].Height); };
		if (Part < TSkinParts::Left) return (std::min)(Whole(Part), Height);
		if (Part < TSkinParts::BottomLeft) return Whole(Part);
		return (std::min)(Whole(Part), (std::max)(0.F, Height - Whole(Part - TSkinParts::BottomLeft)));
	};
	// A frame without corners: its edges reach them.
	const float Left = (std::max)(WidthOf(TSkinParts::TopLeft), WidthOf(TSkinParts::Left)), Right = (std::max)(WidthOf(TSkinParts::TopRight), WidthOf(TSkinParts::Right));
	const float Top = (std::max)(HeightOf(TSkinParts::TopLeft), HeightOf(TSkinParts::Top)), Bottom = (std::max)(HeightOf(TSkinParts::BottomLeft), HeightOf(TSkinParts::Bottom));
	const float InnerWidth = Width - Left - Right, InnerHeight = Height - Top - Bottom;
	if (Its->Fill != 0) {
		TQuads Under;
		const auto Part = [&](int Shift) { return static_cast<Rml::byte>((Its->Fill >> Shift & 255U) * Alpha / 255U); };
		Under.Add(x + Left, y + Top, InnerWidth, InnerHeight, Rml::ColourbPremultiplied(Part(16), Part(8), Part(0), Part(24)));
		if (InnerWidth > 0 && InnerHeight > 0) Drawing.Draw(Under);
	}
	TQuads Quads(Image);
	const auto Middle = static_cast<float>(Areas[TSkinParts::Middle].Height);
	const float Shift = Middle > 0 ? -Start - std::floor(-Start / Middle) * Middle : 0;
	const auto Corner = [&](std::size_t Part, float AtX, float AtY) { Fill(Quads, View, Areas[Part], AtX, AtY, WidthOf(Part), HeightOf(Part), Color); };
	const auto Across = [&](std::size_t Part, std::size_t First, std::size_t Last, float AtY) { Fill(Quads, View, Areas[Part], x + WidthOf(First), AtY, Width - WidthOf(First) - WidthOf(Last), HeightOf(Part), Color); };
	const auto Down = [&](std::size_t Part, std::size_t First, std::size_t Last, float AtX) { Fill(Quads, View, Areas[Part], AtX, y + HeightOf(First), WidthOf(Part), Height - HeightOf(First) - HeightOf(Last), Color); };
	Fill(Quads, View, Areas[TSkinParts::Middle], x + Left, y + Top, InnerWidth, InnerHeight, Color, Shift);
	Down(TSkinParts::Left, TSkinParts::TopLeft, TSkinParts::BottomLeft, x);
	Down(TSkinParts::Right, TSkinParts::TopRight, TSkinParts::BottomRight, x + Width - WidthOf(TSkinParts::Right));
	Across(TSkinParts::Top, TSkinParts::TopLeft, TSkinParts::TopRight, y);
	Across(TSkinParts::Bottom, TSkinParts::BottomLeft, TSkinParts::BottomRight, y + Height - HeightOf(TSkinParts::Bottom));
	Corner(TSkinParts::TopLeft, x, y);
	Corner(TSkinParts::TopRight, x + Width - WidthOf(TSkinParts::TopRight), y);
	Corner(TSkinParts::BottomLeft, x, y + Height - HeightOf(TSkinParts::BottomLeft));
	Corner(TSkinParts::BottomRight, x + Width - WidthOf(TSkinParts::BottomRight), y + Height - HeightOf(TSkinParts::BottomRight));
	Drawing.Draw(Quads);
}

} // namespace patella::ui

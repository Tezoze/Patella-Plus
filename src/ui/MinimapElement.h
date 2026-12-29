// MinimapElement.h: <minimap zoom="2" at="x,y,z"/>, the client's map of the island. Without "at" it is where the player is.

#pragma once

#include "ui/Drawing.h"
#include "ui/Page.h"

#include <RmlUi/Core/ElementInstancer.h>

#include <optional>

namespace patella::ui {

class TMinimapInstancer final : public Rml::ElementInstancer {
public:
	TMinimapInstancer(IPictures &From, TDrawing &To) : Pictures(From), Drawing(To) {}
	Rml::ElementPtr InstanceElement(Rml::Element *Parent, const Rml::String &Tag, const Rml::XMLAttributes &Attributes) override;
	void ReleaseElement(Rml::Element *Element) override;

private:
	IPictures &Pictures;
	TDrawing &Drawing;
};

// What it shows; none: it is another element. A zoom or a place that can't be is as if it weren't there.
[[nodiscard]] std::optional<TMinimapView> MinimapOf(const Rml::Element &Its);

} // namespace patella::ui

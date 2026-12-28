// Skin.h: decorator: skin(name). The client's frames and buttons; corners once, edges and the middle repeated, never stretched.

#pragma once

#include "ui/Drawing.h"
#include "ui/Page.h"

#include <RmlUi/Core/Decorator.h>

#include <array>
#include <optional>
#include <string_view>

namespace patella::ui {

inline constexpr std::array<std::string_view, 12> SkinNames{
	"background", "button", "button-down", "check-off", "check-on", "field", "panel", "scroll-back", "scroll-bar", "scroll-down", "scroll-up", "window"};

// False: there is none, and it is told.
bool HasSkin(std::string_view Name);

class TSkinInstancer final : public Rml::DecoratorInstancer {
public:
	TSkinInstancer(IPictures &From, TDrawing &To);
	Rml::SharedPtr<Rml::Decorator> InstanceDecorator(const Rml::String &Name, const Rml::PropertyDictionary &Properties, const Rml::DecoratorInstancerInterface &Interface) override;

	void Refresh();
	// Skin is an index of SkinNames. x, y: the place in the page.
	void Draw(std::size_t Skin, float x, float y, float Width, float Height, float Opacity);

	[[nodiscard]] TDrawing &Target() { return Drawing; }

private:
	IPictures &Pictures;
	TDrawing &Drawing;
	Rml::PropertyId NameId;
	TImage Image; // all of them; read with the first that is drawn
	std::array<std::optional<TSkinParts>, SkinNames.size()> Skins;
	unsigned Generation = 0;
};

} // namespace patella::ui

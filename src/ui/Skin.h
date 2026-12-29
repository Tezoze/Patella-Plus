// Skin.h: decorator: skin(name). The client's frames and buttons; corners once, edges and the middle repeated, never stretched.
// skin(background -30px) begins the pattern of the middle 30 pixels above the box, so that two boxes can show one pattern.

#pragma once

#include "ui/Drawing.h"
#include "ui/Page.h"

#include <RmlUi/Core/Decorator.h>

#include <array>
#include <optional>
#include <string_view>

namespace patella::ui {

inline constexpr std::array<std::string_view, 68> SkinNames{
	"background", "border", "button", "button-down", "check-off", "check-on", "close", "close-down", "emblem-1", "emblem-2", "emblem-3", "field", "frame", "icon-battle", "icon-mod", "icon-skills", "icon-trade", "icon-vip", "line", "line-vertical", "minimize", "minimize-down",
	"panel", "resizer", "restore", "restore-down", "scroll-back", "scroll-back-wide", "scroll-bar", "scroll-bar-wide", "scroll-down", "scroll-down-down", "scroll-left", "scroll-left-down", "scroll-right", "scroll-right-down", "scroll-up", "scroll-up-down", "shield-1", "shield-2", "shield-3", "shield-4", "shield-5", "shield-6", "shield-7", "shield-8",
	"skull-1", "skull-2", "skull-3", "skull-4", "skull-5", "slot", "small-button", "small-button-down", "splitter", "up", "up-down", "vip-1", "vip-10", "vip-2", "vip-3", "vip-4", "vip-5", "vip-6", "vip-7", "vip-8", "vip-9", "window"};

// False: there is none, and it is told.
bool HasSkin(std::string_view Name);

class TSkinInstancer final : public Rml::DecoratorInstancer {
public:
	TSkinInstancer(IPictures &From, TDrawing &To);
	Rml::SharedPtr<Rml::Decorator> InstanceDecorator(const Rml::String &Name, const Rml::PropertyDictionary &Properties, const Rml::DecoratorInstancerInterface &Interface) override;

	void Refresh();
	// Skin is an index of SkinNames. x, y: the place in the page. Start: where the middle's pattern begins, from the box's upper edge.
	void Draw(std::size_t Skin, float Start, float x, float y, float Width, float Height, float Opacity);

	[[nodiscard]] TDrawing &Target() { return Drawing; }

private:
	IPictures &Pictures;
	TDrawing &Drawing;
	Rml::PropertyId NameId, StartId;
	TImage Image; // all of them; read with the first that is drawn
	std::array<std::optional<TSkinParts>, SkinNames.size()> Skins;
	unsigned Generation = 0;
};

} // namespace patella::ui

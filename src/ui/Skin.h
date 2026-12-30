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

inline constexpr std::array<std::string_view, 163> SkinNames{
	"background", "balanced", "balanced-down", "bar-back", "bar-health", "bar-mana", "border", "box", "button", "button-down", "channel-close", "channel-close-down", "channel-new", "channel-new-down", "chase", "chase-down", "check-off", "check-on", "close", "close-down", "compass", "console", "console-text", "defensive", "defensive-down", "drop-area", "emblem-1", "emblem-2", "emblem-3", "empty-ammo", "empty-back", "empty-body", "empty-feet", "empty-finger", "empty-head", "empty-left", "empty-legs", "empty-neck", "empty-right", "field", "field-shut", "floor-down", "floor-down-down", "floor-up", "floor-up-down", "frame", "help", "help-down", "icon-battle", "icon-health", "icon-mana", "icon-mod", "icon-skills", "icon-trade", "icon-vip", "ignore", "ignore-down", "ignore-throttled", "line", "line-vertical", "minimize", "minimize-down", "offensive", "offensive-down", "options", "options-down", "panel", "resizer", "restore", "restore-down", "say", "say-down", "scroll-back", "scroll-back-wide", "scroll-bar", "scroll-bar-wide", "scroll-down", "scroll-down-down", "scroll-left", "scroll-left-down", "scroll-right", "scroll-right-down", "scroll-up", "scroll-up-down", "secure", "secure-down", "server-messages", "server-messages-down", "shield-1", "shield-2", "shield-3", "shield-4", "shield-5", "shield-6", "shield-7", "shield-8", "skull-1", "skull-2", "skull-3", "skull-4", "skull-5", "slot", "slot-body", "slot-highlight", "small-button", "small-button-down", "splitter", "stand", "stand-down", "state-burning", "state-cursed", "state-dazzled", "state-drowning", "state-drunk", "state-electrified", "state-fighting", "state-freezing", "state-guildWar", "state-hasted", "state-manaShield", "state-paralysed", "state-poisoned", "state-protectionZone", "state-protectionZoneBlock", "state-skull-1", "state-skull-2", "state-skull-3", "state-skull-4", "state-skull-5", "state-strengthened", "states", "states-edge", "tab", "tab-active", "tabs-left", "tabs-left-down", "tabs-left-flashing", "tabs-left-unread", "tabs-right", "tabs-right-down", "tabs-right-flashing", "tabs-right-unread", "up", "up-down", "vip-1", "vip-10", "vip-2", "vip-3", "vip-4", "vip-5", "vip-6", "vip-7", "vip-8", "vip-9", "whisper", "whisper-down", "window", "yell", "yell-down", "zoom-in", "zoom-in-down", "zoom-out", "zoom-out-down"};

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

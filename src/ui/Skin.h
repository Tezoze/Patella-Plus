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

inline constexpr std::array<std::string_view, 270> SkinNames{
	"background", "balanced", "balanced-down", "bar-back", "bar-health", "bar-mana", "blessing", "border", "box", "button", "button-battle", "button-battle-down", "button-down", "button-kills", "button-kills-down", "button-leave", "button-leave-down", "button-options", "button-options-down", "button-quests", "button-quests-down", "button-skills", "button-skills-down", "button-vip", "button-vip-down", "channel-close", "channel-close-down", "channel-new", "channel-new-down", "chase", "chase-down", "check-frame", "check-off", "check-on", "close", "close-down", "color-button", "color-button-down", "compass", "console", "console-text", "defensive", "defensive-down", "dove", "dove-down", "drop-area", "edit-list", "emblem-1", "emblem-2", "emblem-3", "emblem-4", "emblem-5", "empty-ammo", "empty-back", "empty-body", "empty-feet", "empty-finger", "empty-head", "empty-left", "empty-legs", "empty-neck", "empty-right", "experience-boost", "experience-boost-down", "expert", "expert-down", "expert-off", "field", "field-shut", "floor-down", "floor-down-down", "floor-up", "floor-up-down", "frame", "help", "help-down", "helpers", "hint-picture-0", "hint-picture-1", "hint-picture-10", "hint-picture-11", "hint-picture-12", "hint-picture-2", "hint-picture-3", "hint-picture-4", "hint-picture-5", "hint-picture-6", "hint-picture-7", "hint-picture-8", "hint-picture-9", "icon-battle", "icon-button", "icon-button-down", "icon-health", "icon-kills", "icon-mana", "icon-mod", "icon-skills", "icon-trade", "icon-vip", "ignore", "ignore-down", "ignore-throttled", "kills-few", "kills-last", "kills-many", "lag-heavy", "lag-low", "lag-medium", "large-button", "large-button-down", "line", "line-vertical", "list", "mark-0", "mark-1", "mark-10", "mark-11", "mark-12", "mark-13", "mark-14", "mark-15", "mark-16", "mark-17", "mark-18", "mark-19", "mark-2", "mark-3", "mark-4", "mark-5", "mark-6", "mark-7", "mark-8", "mark-9", "medium-button", "medium-button-down", "menu", "minimap-ring", "minimize", "minimize-down", "offensive", "offensive-down", "options", "options-down", "outfit-next", "outfit-next-down", "outfit-previous", "outfit-previous-down", "panel", "progress", "progress-filled", "red-fist", "red-fist-down", "resizer", "restore", "restore-down", "say", "say-down", "scroll-back", "scroll-back-wide", "scroll-bar", "scroll-bar-wide", "scroll-down", "scroll-down-down", "scroll-left", "scroll-left-down", "scroll-right", "scroll-right-down", "scroll-up", "scroll-up-down", "secure", "secure-down", "secure-wide", "secure-wide-down", "server-messages", "server-messages-down", "shield-1", "shield-2", "shield-3", "shield-4", "shield-5", "shield-6", "shield-7", "shield-8", "shield-9", "skull-1", "skull-2", "skull-3", "skull-4", "skull-5", "skull-6", "slot", "slot-blessed", "slot-body", "slot-highlight", "small-button", "small-button-down", "spell-groups", "spells", "splitter", "stand", "stand-down", "state-bleeding", "state-burning", "state-cursed", "state-dazzled", "state-drowning", "state-drunk", "state-electrified", "state-fighting", "state-freezing", "state-guildWar", "state-hasted", "state-manaShield", "state-paralysed", "state-poisoned", "state-protectionZone", "state-protectionZoneBlock", "state-skull-1", "state-skull-2", "state-skull-3", "state-skull-4", "state-skull-5", "state-skull-6", "state-strengthened", "states", "states-edge", "stop", "stop-down", "store", "store-down", "store-inbox", "store-inbox-down", "summon-1", "summon-2", "tab", "tab-active", "tabs-left", "tabs-left-down", "tabs-left-flashing", "tabs-left-unread", "tabs-right", "tabs-right-down", "tabs-right-flashing", "tabs-right-unread", "up", "up-down", "vip-1", "vip-10", "vip-2", "vip-3", "vip-4", "vip-5", "vip-6", "vip-7", "vip-8", "vip-9", "whisper", "whisper-down", "white-hand", "white-hand-down", "window", "yell", "yell-down", "yellow-hand", "yellow-hand-down", "zoom-in", "zoom-in-down", "zoom-out", "zoom-out-down"};

// False: there is none, and it is told.
bool HasSkin(std::string_view Name);

class TSkinInstancer final : public Rml::DecoratorInstancer {
public:
	TSkinInstancer(IPictures &From, TDrawing &To);
	Rml::SharedPtr<Rml::Decorator> InstanceDecorator(const Rml::String &Name, const Rml::PropertyDictionary &Properties, const Rml::DecoratorInstancerInterface &Interface) override;

	void Refresh();
	// Skin is an index of SkinNames. x, y: the place in the page. Start: where the middle's pattern begins, from the box's upper edge.
	void Draw(std::size_t Skin, float Start, float x, float y, float Width, float Height, float Opacity, bool IsUnderMouse);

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

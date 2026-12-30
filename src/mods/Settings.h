// Settings.h: the options that a mod gives the player, and the page that the client makes of them. Portable: the standard
// library only. Text is UTF-8.

#pragma once

#include "mods/Json.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace patella::mods {

inline constexpr std::size_t MaxSettings = 40;     // of one mod
inline constexpr std::size_t MaxSettingText = 200; // bytes of what the player types
inline constexpr std::size_t MaxChoices = 50;
inline constexpr int MaxSettingNumber = 1000000; // of a slider, and as much below 0

struct TSetting {
	enum class TKind { Check,
		Slider,
		Choice,
		Text } Kind = TKind::Check;
	std::string Name, Label;
	TJson Default = {};
	int Least = 0, Most = 0;               // of a slider
	std::vector<std::string> Choices = {}; // the value is one of them
};

// What the type file and the dialog call it: check, slider, choice, text.
[[nodiscard]] std::string_view KindName(TSetting::TKind Kind);
// Whether the setting can have the value: a file may hold anything, and the mod may have changed since.
[[nodiscard]] bool Fits(const TSetting &Setting, const TJson &Value);
// What is wrong with the setting itself, or nothing.
[[nodiscard]] std::string ProblemOf(const TSetting &Setting);
// For the dialog.
[[nodiscard]] TJson Describe(const TSetting &Setting, const TJson &Value);

} // namespace patella::mods

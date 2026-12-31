#include "mods/Settings.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <map>
#include <utility>
#include <variant>

namespace patella::mods {

namespace {

bool IsLine(std::string_view Text)
{
	return std::ranges::none_of(Text, [](char Letter) { return static_cast<unsigned char>(Letter) < 0x20 || Letter == 0x7F; });
}

TJson Json(std::string_view Text) { return {std::string(Text)}; }
TJson Json(int Number) { return {static_cast<double>(Number)}; }

} // namespace

std::string_view KindName(TSetting::TKind Kind)
{
	switch (Kind) {
	case TSetting::TKind::Check: return "check";
	case TSetting::TKind::Slider: return "slider";
	case TSetting::TKind::Choice: return "choice";
	case TSetting::TKind::Text: break;
	}
	return "text";
}

bool Fits(const TSetting &Setting, const TJson &Value)
{
	const auto *const Text = std::get_if<std::string>(&Value.Value);
	switch (Setting.Kind) {
	case TSetting::TKind::Check: return std::holds_alternative<bool>(Value.Value);
	case TSetting::TKind::Slider: {
		const auto *const Number = std::get_if<double>(&Value.Value);
		return Number != nullptr && *Number >= Setting.Least && *Number <= Setting.Most && *Number == std::floor(*Number); // NaN is none of these
	}
	case TSetting::TKind::Choice: return Text != nullptr && std::ranges::contains(Setting.Choices, *Text);
	case TSetting::TKind::Text: break;
	}
	return Text != nullptr && Text->size() <= MaxSettingText && IsLine(*Text);
}

std::string ProblemOf(const TSetting &Setting)
{
	if (Setting.Name.empty() || Setting.Name.size() > 40 || !IsLine(Setting.Name)) return "name must be a text of 1 to 40 bytes in one line";
	if (Setting.Kind == TSetting::TKind::Slider) {
		if (Setting.Least < -MaxSettingNumber || Setting.Most > MaxSettingNumber) return std::format("least and most must be {} to {}", -MaxSettingNumber, MaxSettingNumber);
		if (Setting.Least >= Setting.Most) return "least must be less than most";
	}
	if (Setting.Kind == TSetting::TKind::Choice) {
		if (Setting.Choices.empty() || Setting.Choices.size() > MaxChoices) return std::format("choices must be 1 to {} texts", MaxChoices);
		for (const std::string &Its : Setting.Choices)
			if (Its.empty() || Its.size() > MaxSettingText || !IsLine(Its)) return std::format("each of choices must be a text of 1 to {} bytes in one line", MaxSettingText);
		if (!Fits(Setting, Setting.Default)) return "default must be one of choices";
	}
	if (Setting.Kind == TSetting::TKind::Slider && !Fits(Setting, Setting.Default)) return "default must be a whole number from least to most";
	if (!Fits(Setting, Setting.Default)) return std::format("default must be one line of at most {} bytes", MaxSettingText);
	return {};
}

TJson Describe(const TSetting &Setting, const TJson &Value)
{
	std::map<std::string, TJson> Its = {{"name", Json(Setting.Name)}, {"label", Json(Setting.Label)}, {"kind", Json(KindName(Setting.Kind))}, {"value", Value}, {"default", Setting.Default}};
	if (Setting.Kind == TSetting::TKind::Slider) {
		Its["least"] = Json(Setting.Least);
		Its["most"] = Json(Setting.Most);
	}
	if (Setting.Kind == TSetting::TKind::Choice) {
		std::vector<TJson> All;
		for (const std::string &One : Setting.Choices) All.push_back(Json(One));
		Its["choices"] = {std::move(All)};
	}
	return {std::move(Its)};
}

} // namespace patella::mods

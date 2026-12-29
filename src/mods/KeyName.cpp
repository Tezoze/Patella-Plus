#include "mods/KeyName.h"

#include "platform/KeyInput.h" // the client's codes: GUI.h's KEY_CONTROL, KEY_SHIFT and KEY_F1 take their values from it

#include <algorithm>
#include <format>

namespace patella::mods {

namespace {

constexpr int FunctionKeys = 12;
static_assert(platform::KeyCodeF12 == platform::KeyCodeF1 + FunctionKeys - 1);

std::string UpperCase(std::string_view Text)
{
	std::string Result(Text);
	std::ranges::transform(Result, Result.begin(), [](char Char) { return Char >= 'a' && Char <= 'z' ? static_cast<char>(Char - 'a' + 'A') : Char; });
	return Result;
}

// Those that go with Alt, and with nothing else.
struct TAltKey {
	int Code;
	std::string_view Name;
};
constexpr TAltKey AltKeys[] = {
	{platform::KeyCodeHome, "Home"},
	{platform::KeyCodeEnd, "End"},
	{platform::KeyCodePageUp, "PageUp"},
	{platform::KeyCodePageDown, "PageDown"},
	{platform::KeyCodeUp, "Up"},
	{platform::KeyCodeDown, "Down"},
	{platform::KeyCodeLeft, "Left"},
	{platform::KeyCodeRight, "Right"},
};

bool IsLetterOrDigit(int Code)
{
	return (Code >= 'A' && Code <= 'Z') || (Code >= '0' && Code <= '9');
}

std::string PlainKeyText(int Code)
{
	if (IsLetterOrDigit(Code)) return {static_cast<char>(Code)};
	if (Code == platform::KeyCodeEscape) return "Escape";
	if (const auto *const Its = std::ranges::find(AltKeys, Code, &TAltKey::Code); Its != std::end(AltKeys)) return std::string(Its->Name);
	return std::format("F{}", Code - platform::KeyCodeF1 + 1);
}

// "U", "5", "F12" or "ESCAPE", or nothing.
std::optional<int> PlainKeyCode(std::string_view Name)
{
	if (Name.size() == 1 && IsLetterOrDigit(Name.front())) return Name.front();
	if (Name == "ESCAPE") return platform::KeyCodeEscape;
	for (const TAltKey &Its : AltKeys)
		if (Name == UpperCase(Its.Name)) return Its.Code;
	for (int Code = platform::KeyCodeF1; Code <= platform::KeyCodeF12; ++Code)
		if (Name == PlainKeyText(Code)) return Code;
	return std::nullopt;
}

} // namespace

std::optional<int> KeyCode(std::string_view Name, std::string &Problem)
{
	const auto Refuse = [&](std::string_view Reason) {
		Problem = Name.empty() ? std::string(Reason) : std::format("{}: {}", Name, Reason);
		return std::nullopt;
	};
	Problem.clear();
	if (Name.empty()) return Refuse("the key is empty, not something like Ctrl+U");

	int Flags = 0;
	std::string_view Rest = Name;
	for (std::size_t Plus = Rest.find('+'); Plus != std::string_view::npos; Plus = Rest.find('+')) {
		const std::string_view Written = Rest.substr(0, Plus);
		const std::string Modifier = UpperCase(Written);
		if (Modifier != "CTRL" && Modifier != "SHIFT" && Modifier != "ALT")
			return Refuse(std::format("there is no key \"{}\"{}", Written, PlainKeyCode(Modifier) ? " before a +" : ""));
		const int Flag = Modifier == "CTRL" ? platform::KeyFlagControl : Modifier == "ALT" ? platform::KeyFlagAlt
																						   : platform::KeyFlagShift;
		if ((Flags & Flag) != 0) return Refuse(std::format("{} is there twice", Modifier == "CTRL" ? "Ctrl" : Modifier == "ALT" ? "Alt"
																																: "Shift"));
		Flags |= Flag;
		Rest.remove_prefix(Plus + 1);
	}
	if (Rest.empty()) return Refuse("the key after the + is missing");
	const std::string Key = UpperCase(Rest);
	if (Key == "CTRL" || Key == "SHIFT" || Key == "ALT") return Refuse("a key is missing, as in Ctrl+U");
	const std::optional<int> Code = PlainKeyCode(Key);
	if (!Code) return Refuse(std::format("there is no key \"{}\"", Rest));
	if (std::ranges::contains(AltKeys, *Code, &TAltKey::Code)) {
		if (Flags != platform::KeyFlagAlt) return Refuse(std::format("{} goes with Alt alone", PlainKeyText(*Code)));
	} else if ((Flags & platform::KeyFlagAlt) != 0) {
		return Refuse("Alt only goes with Home, End, PageUp, PageDown and the arrows"); // it is AltGr on many keyboards
	} else if (*Code == platform::KeyCodeEscape) {
		if (Flags != 0) return Refuse("Escape goes without Ctrl and Shift");
	} else if (IsLetterOrDigit(*Code)) {
		if ((Flags & platform::KeyFlagControl) == 0) return Refuse("letters and digits need Ctrl");
	} else if (Flags == (platform::KeyFlagControl | platform::KeyFlagShift))
		return Refuse("F1 to F12 go with Ctrl or Shift, not with both");
	return Flags | *Code;
}

std::string KeyText(int Code)
{
	std::string Text;
	if ((Code & platform::KeyFlagControl) != 0) Text += "Ctrl+";
	if ((Code & platform::KeyFlagShift) != 0) Text += "Shift+";
	if ((Code & platform::KeyFlagAlt) != 0) Text += "Alt+";
	return Text + PlainKeyText(Code & ~(platform::KeyFlagControl | platform::KeyFlagShift | platform::KeyFlagAlt));
}

} // namespace patella::mods

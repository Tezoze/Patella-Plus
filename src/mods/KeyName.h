// KeyName.h: the keys a mod can ask for, as text and as the client's key codes. Portable: the standard library only.

#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace patella::mods {

// "Ctrl+Shift+U", in any case, as the client's key code: KEY_CONTROL | KEY_SHIFT | 'U' (letters are upper case). Letters
// and digits with Ctrl, or Ctrl and Shift; F1 to F12 alone, with Shift or with Ctrl; Escape alone. Home, End, PageUp, PageDown and
// the arrows with Alt. Nothing: Problem says why.
[[nodiscard]] std::optional<int> KeyCode(std::string_view Name, std::string &Problem);

// The one way to write a code that KeyCode gives: "Ctrl+Shift+U".
[[nodiscard]] std::string KeyText(int Code);

} // namespace patella::mods

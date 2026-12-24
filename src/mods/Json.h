// Json.h: reads and writes JSON (mod.json, a mod's stored values). Portable: the standard library only. Text is UTF-8.

#pragma once

#include <cstddef>
#include <expected>
#include <map>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace patella::mods {

struct TJson {
	std::variant<std::nullptr_t, bool, double, std::string, std::vector<TJson>, std::map<std::string, TJson>> Value;
};

// Nesting deeper than this is refused.
inline constexpr int MaxJsonDepth = 64;

// The value of Text, which must be one value and nothing else (a leading UTF-8 byte order mark is skipped). Strings must
// be valid UTF-8, and an object may not repeat a key. The error says where: "line 3: expected ','". Never
// throws: the error of a text that there was no memory to read doesn't begin with "line ", and every other one does.
[[nodiscard]] std::expected<TJson, std::string> ParseJson(std::string_view Text, int MaxDepth = MaxJsonDepth);

// Compact text for Value; everything beyond ASCII is escaped (ã, a surrogate pair above U+FFFF). A number that has no
// JSON form (NaN, infinity) is written as null; a byte sequence that is not UTF-8 as U+FFFD.
[[nodiscard]] std::string WriteJson(const TJson &Value);

// True when Text is UTF-8: no overlong forms, no surrogates, nothing above U+10FFFF.
[[nodiscard]] bool IsValidUtf8(std::string_view Text);

} // namespace patella::mods

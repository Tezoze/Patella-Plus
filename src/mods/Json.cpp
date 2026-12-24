#include "mods/Json.h"

#include <array>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <system_error>
#include <utility>

namespace patella::mods {

namespace {

constexpr char32_t ReplacementCharacter = 0xFFFD;

// The code point at Text[Pos] and its length in bytes; length 0 where the bytes there are not UTF-8.
std::pair<char32_t, std::size_t> DecodeUtf8(std::string_view Text, std::size_t Pos)
{
	const auto At = [&](std::size_t Index) { return static_cast<unsigned char>(Text[Index]); };
	const unsigned char First = At(Pos);
	if (First < 0x80) {
		return {First, 1};
	}
	std::size_t Length = 0;
	char32_t Code = 0;
	char32_t Smallest = 0;
	if (First >= 0xC2 && First <= 0xDF) {
		Length = 2;
		Code = First & 0x1Fu;
		Smallest = 0x80;
	} else if (First >= 0xE0 && First <= 0xEF) {
		Length = 3;
		Code = First & 0x0Fu;
		Smallest = 0x800;
	} else if (First >= 0xF0 && First <= 0xF4) {
		Length = 4;
		Code = First & 0x07u;
		Smallest = 0x10000;
	} else {
		return {0, 0};
	}
	if (Text.size() - Pos < Length) {
		return {0, 0};
	}
	for (std::size_t Index = 1; Index < Length; ++Index) {
		const unsigned char Next = At(Pos + Index);
		if ((Next & 0xC0u) != 0x80u) {
			return {0, 0};
		}
		Code = (Code << 6) | (Next & 0x3Fu);
	}
	if (Code < Smallest || Code > 0x10FFFF || (Code >= 0xD800 && Code <= 0xDFFF)) {
		return {0, 0};
	}
	return {Code, Length};
}

void AppendUtf8(std::string &Out, char32_t Code)
{
	if (Code < 0x80) {
		Out += static_cast<char>(Code);
	} else if (Code < 0x800) {
		Out += static_cast<char>(0xC0u | (Code >> 6));
		Out += static_cast<char>(0x80u | (Code & 0x3Fu));
	} else if (Code < 0x10000) {
		Out += static_cast<char>(0xE0u | (Code >> 12));
		Out += static_cast<char>(0x80u | ((Code >> 6) & 0x3Fu));
		Out += static_cast<char>(0x80u | (Code & 0x3Fu));
	} else {
		Out += static_cast<char>(0xF0u | (Code >> 18));
		Out += static_cast<char>(0x80u | ((Code >> 12) & 0x3Fu));
		Out += static_cast<char>(0x80u | ((Code >> 6) & 0x3Fu));
		Out += static_cast<char>(0x80u | (Code & 0x3Fu));
	}
}

struct TParseError {
	std::size_t Pos;
	std::string Message;
};

class TParser {
public:
	TParser(std::string_view Source, int InMaxDepth) : Text(Source), MaxDepth(InMaxDepth) {}

	std::expected<TJson, std::string> Run()
	{
		if (Text.starts_with("\xEF\xBB\xBF")) {
			Pos = 3;
		}
		auto Result = ParseValue(0);
		if (Result) {
			SkipSpace();
			if (Pos != Text.size()) {
				Result = std::unexpected(TParseError{Pos, "unexpected text after the value"});
			}
		}
		if (!Result) {
			return std::unexpected(Describe(Result.error()));
		}
		return std::move(*Result);
	}

private:
	using TResult = std::expected<TJson, TParseError>;

	std::string_view Text;
	int MaxDepth;
	std::size_t Pos = 0;

	std::string Describe(const TParseError &Error) const
	{
		std::size_t Line = 1;
		for (std::size_t Index = 0; Index < Error.Pos && Index < Text.size(); ++Index) {
			if (Text[Index] == '\n') {
				++Line;
			}
		}
		return "line " + std::to_string(Line) + ": " + Error.Message;
	}

	std::unexpected<TParseError> Fail(std::string Message) const { return std::unexpected(TParseError{Pos, std::move(Message)}); }

	void SkipSpace()
	{
		while (Pos < Text.size() && (Text[Pos] == ' ' || Text[Pos] == '\t' || Text[Pos] == '\n' || Text[Pos] == '\r')) {
			++Pos;
		}
	}

	bool Take(char Wanted)
	{
		if (Pos < Text.size() && Text[Pos] == Wanted) {
			++Pos;
			return true;
		}
		return false;
	}

	TResult ParseValue(int Depth)
	{
		SkipSpace();
		if (Pos >= Text.size()) {
			return Fail("expected a value");
		}
		const char Next = Text[Pos];
		if (Next == '{') {
			return ParseObject(Depth + 1);
		}
		if (Next == '[') {
			return ParseArray(Depth + 1);
		}
		if (Next == '"') {
			auto Value = ParseString();
			if (!Value) {
				return std::unexpected(std::move(Value.error()));
			}
			return TJson{std::move(*Value)};
		}
		if (Next == '-' || (Next >= '0' && Next <= '9')) {
			return ParseNumber();
		}
		if (Text.substr(Pos).starts_with("true")) {
			Pos += 4;
			return TJson{true};
		}
		if (Text.substr(Pos).starts_with("false")) {
			Pos += 5;
			return TJson{false};
		}
		if (Text.substr(Pos).starts_with("null")) {
			Pos += 4;
			return TJson{nullptr};
		}
		return Fail("expected a value");
	}

	TResult ParseNumber()
	{
		const std::size_t Start = Pos;
		Take('-');
		if (Take('0')) {
		} else if (Pos < Text.size() && Text[Pos] >= '1' && Text[Pos] <= '9') {
			while (Pos < Text.size() && Text[Pos] >= '0' && Text[Pos] <= '9') {
				++Pos;
			}
		} else {
			return Fail("expected a digit");
		}
		if (Take('.')) {
			if (Pos >= Text.size() || Text[Pos] < '0' || Text[Pos] > '9') {
				return Fail("expected a digit after '.'");
			}
			while (Pos < Text.size() && Text[Pos] >= '0' && Text[Pos] <= '9') {
				++Pos;
			}
		}
		if (Pos < Text.size() && (Text[Pos] == 'e' || Text[Pos] == 'E')) {
			++Pos;
			if (Pos < Text.size() && (Text[Pos] == '+' || Text[Pos] == '-')) {
				++Pos;
			}
			if (Pos >= Text.size() || Text[Pos] < '0' || Text[Pos] > '9') {
				return Fail("expected a digit in the exponent");
			}
			while (Pos < Text.size() && Text[Pos] >= '0' && Text[Pos] <= '9') {
				++Pos;
			}
		}
		double Number = 0;
		const auto [End, Error] = std::from_chars(Text.data() + Start, Text.data() + Pos, Number);
		if (Error != std::errc{} || End != Text.data() + Pos || !std::isfinite(Number)) {
			Pos = Start;
			return Fail("number out of range");
		}
		return TJson{Number};
	}

	std::expected<char32_t, TParseError> ParseHex4()
	{
		if (Text.size() - Pos < 4) {
			return Fail("expected four hex digits after \\u");
		}
		char32_t Code = 0;
		for (int Index = 0; Index < 4; ++Index) {
			const char Digit = Text[Pos + static_cast<std::size_t>(Index)];
			Code <<= 4;
			if (Digit >= '0' && Digit <= '9') {
				Code |= static_cast<char32_t>(Digit - '0');
			} else if (Digit >= 'a' && Digit <= 'f') {
				Code |= static_cast<char32_t>(Digit - 'a' + 10);
			} else if (Digit >= 'A' && Digit <= 'F') {
				Code |= static_cast<char32_t>(Digit - 'A' + 10);
			} else {
				return Fail("expected four hex digits after \\u");
			}
		}
		Pos += 4;
		return Code;
	}

	std::expected<std::string, TParseError> ParseString()
	{
		++Pos; // the opening quote
		std::string Out;
		while (true) {
			if (Pos >= Text.size()) {
				return Fail("the text has no closing '\"'");
			}
			const unsigned char Next = static_cast<unsigned char>(Text[Pos]);
			if (Next == '"') {
				++Pos;
				return Out;
			}
			if (Next < 0x20) {
				return Fail("a control character in a text");
			}
			if (Next == '\\') {
				++Pos;
				if (Pos >= Text.size()) {
					return Fail("the text has no closing '\"'");
				}
				const char Escape = Text[Pos++];
				switch (Escape) {
				case '"': Out += '"'; break;
				case '\\': Out += '\\'; break;
				case '/': Out += '/'; break;
				case 'b': Out += '\b'; break;
				case 'f': Out += '\f'; break;
				case 'n': Out += '\n'; break;
				case 'r': Out += '\r'; break;
				case 't': Out += '\t'; break;
				case 'u': {
					auto Code = ParseHex4();
					if (!Code) {
						return std::unexpected(std::move(Code.error()));
					}
					char32_t Character = *Code;
					if (Character >= 0xDC00 && Character <= 0xDFFF) {
						return Fail("a low surrogate without its high one");
					}
					if (Character >= 0xD800 && Character <= 0xDBFF) {
						if (!Text.substr(Pos).starts_with("\\u")) {
							return Fail("a high surrogate without its low one");
						}
						Pos += 2;
						auto Low = ParseHex4();
						if (!Low) {
							return std::unexpected(std::move(Low.error()));
						}
						if (*Low < 0xDC00 || *Low > 0xDFFF) {
							return Fail("a high surrogate without its low one");
						}
						Character = 0x10000 + ((Character - 0xD800) << 10) + (*Low - 0xDC00);
					}
					AppendUtf8(Out, Character);
					break;
				}
				default:
					--Pos;
					return Fail("an unknown escape in a text");
				}
				continue;
			}
			const auto [Code, Length] = DecodeUtf8(Text, Pos);
			if (Length == 0) {
				return Fail("a text that is not valid UTF-8");
			}
			Out.append(Text.substr(Pos, Length));
			Pos += Length;
		}
	}

	TResult ParseArray(int Depth)
	{
		if (Depth > MaxDepth) {
			return Fail("nesting deeper than " + std::to_string(MaxDepth));
		}
		++Pos; // '['
		std::vector<TJson> Items;
		SkipSpace();
		if (Take(']')) {
			return TJson{std::move(Items)};
		}
		while (true) {
			auto Item = ParseValue(Depth);
			if (!Item) {
				return Item;
			}
			Items.push_back(std::move(*Item));
			SkipSpace();
			if (Take(',')) {
				continue;
			}
			if (Take(']')) {
				return TJson{std::move(Items)};
			}
			return Fail("expected ',' or ']'");
		}
	}

	TResult ParseObject(int Depth)
	{
		if (Depth > MaxDepth) {
			return Fail("nesting deeper than " + std::to_string(MaxDepth));
		}
		++Pos; // '{'
		std::map<std::string, TJson> Members;
		SkipSpace();
		if (Take('}')) {
			return TJson{std::move(Members)};
		}
		while (true) {
			SkipSpace();
			if (Pos >= Text.size() || Text[Pos] != '"') {
				return Fail("expected a text as the name");
			}
			const std::size_t KeyPos = Pos;
			auto Key = ParseString();
			if (!Key) {
				return std::unexpected(std::move(Key.error()));
			}
			SkipSpace();
			if (!Take(':')) {
				return Fail("expected ':'");
			}
			auto Member = ParseValue(Depth);
			if (!Member) {
				return Member;
			}
			if (!Members.emplace(std::move(*Key), std::move(*Member)).second) {
				return std::unexpected(TParseError{KeyPos, "the name is repeated"});
			}
			SkipSpace();
			if (Take(',')) {
				continue;
			}
			if (Take('}')) {
				return TJson{std::move(Members)};
			}
			return Fail("expected ',' or '}'");
		}
	}
};

void WriteString(std::string &Out, std::string_view Text)
{
	static constexpr std::array<char, 16> Hex = {'0', '1', '2', '3', '4', '5', '6', '7', '8', '9', 'a', 'b', 'c', 'd', 'e', 'f'};
	const auto Unit = [&](char32_t Code) {
		Out += "\\u";
		for (int Shift = 12; Shift >= 0; Shift -= 4) {
			Out += Hex[(Code >> Shift) & 0xFu];
		}
	};
	Out += '"';
	for (std::size_t Pos = 0; Pos < Text.size();) {
		auto [Code, Length] = DecodeUtf8(Text, Pos);
		if (Length == 0) {
			Code = ReplacementCharacter;
			Length = 1;
		}
		Pos += Length;
		switch (Code) {
		case '"': Out += "\\\""; continue;
		case '\\': Out += "\\\\"; continue;
		case '\b': Out += "\\b"; continue;
		case '\f': Out += "\\f"; continue;
		case '\n': Out += "\\n"; continue;
		case '\r': Out += "\\r"; continue;
		case '\t': Out += "\\t"; continue;
		default: break;
		}
		if (Code >= 0x20 && Code < 0x7F) {
			Out += static_cast<char>(Code);
		} else if (Code < 0x10000) {
			Unit(Code);
		} else {
			Code -= 0x10000;
			Unit(0xD800 + (Code >> 10));
			Unit(0xDC00 + (Code & 0x3FFu));
		}
	}
	Out += '"';
}

void WriteNumber(std::string &Out, double Number)
{
	if (!std::isfinite(Number)) {
		Out += "null";
		return;
	}
	if (Number == 0) {
		Out += std::signbit(Number) ? "-0" : "0"; // as an integer it would lose its sign
		return;
	}
	std::array<char, 40> Buffer{};
	std::to_chars_result Result{};
	if (std::trunc(Number) == Number && std::fabs(Number) < 9007199254740992.0) {
		Result = std::to_chars(Buffer.data(), Buffer.data() + Buffer.size(), static_cast<std::int64_t>(Number));
	} else {
		Result = std::to_chars(Buffer.data(), Buffer.data() + Buffer.size(), Number);
	}
	Out.append(Buffer.data(), Result.ptr);
}

void WriteValue(std::string &Out, const TJson &Json)
{
	struct TWriter {
		std::string &Out;
		void operator()(std::nullptr_t) const { Out += "null"; }
		void operator()(bool Flag) const { Out += Flag ? "true" : "false"; }
		void operator()(double Number) const { WriteNumber(Out, Number); }
		void operator()(const std::string &Text) const { WriteString(Out, Text); }
		void operator()(const std::vector<TJson> &Items) const
		{
			Out += '[';
			for (std::size_t Index = 0; Index < Items.size(); ++Index) {
				if (Index != 0) {
					Out += ',';
				}
				WriteValue(Out, Items[Index]);
			}
			Out += ']';
		}
		void operator()(const std::map<std::string, TJson> &Members) const
		{
			Out += '{';
			bool First = true;
			for (const auto &[Key, Member] : Members) {
				if (!First) {
					Out += ',';
				}
				First = false;
				WriteString(Out, Key);
				Out += ':';
				WriteValue(Out, Member);
			}
			Out += '}';
		}
	};
	std::visit(TWriter{Out}, Json.Value);
}

} // namespace

std::expected<TJson, std::string> ParseJson(std::string_view Text, int MaxDepth)
{
	try {
		return TParser(Text, MaxDepth).Run();
	} catch (...) {
	}
	// Nothing is built inside the catch: a text that cannot be made is the empty one.
	try {
		return std::unexpected(std::string("the text could not be read"));
	} catch (...) {
	}
	return std::unexpected(std::string());
}

std::string WriteJson(const TJson &Value)
{
	std::string Out;
	WriteValue(Out, Value);
	return Out;
}

bool IsValidUtf8(std::string_view Text)
{
	for (std::size_t Pos = 0; Pos < Text.size();) {
		const std::size_t Length = DecodeUtf8(Text, Pos).second;
		if (Length == 0) {
			return false;
		}
		Pos += Length;
	}
	return true;
}

} // namespace patella::mods

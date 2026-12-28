#include "ui/Data.h"

#include "ui/Library.h"

#include <RmlUi/Core/StringUtilities.h>
#include <RmlUi/Core/Variant.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <format>
#include <utility>

namespace patella::ui {

namespace {

using TList = std::vector<TValue>;
using TTable = std::map<std::string, TValue>;

TPageData::TKind KindOf(const TValue &Value)
{
	if (std::holds_alternative<bool>(Value.Value)) return TPageData::TKind::Truth;
	if (std::holds_alternative<double>(Value.Value)) return TPageData::TKind::Number;
	if (std::holds_alternative<TList>(Value.Value)) return TPageData::TKind::List;
	if (std::holds_alternative<TTable>(Value.Value)) return TPageData::TKind::Table;
	return TPageData::TKind::Text;
}

std::string_view NameOf(TPageData::TKind Kind)
{
	switch (Kind) {
	case TPageData::TKind::Number: return "number";
	case TPageData::TKind::Truth: return "boolean";
	case TPageData::TKind::List: return "list";
	case TPageData::TKind::Table: return "table";
	case TPageData::TKind::Text: break;
	}
	return "text";
}

// The number that Text is, with nothing else around it but blanks.
std::optional<double> ReadNumber(std::string_view Text)
{
	while (!Text.empty() && Text.front() == ' ') Text.remove_prefix(1);
	while (!Text.empty() && Text.back() == ' ') Text.remove_suffix(1);
	if (Text.starts_with('+')) Text.remove_prefix(1);
	double Result = 0;
	const auto [End, Error] = std::from_chars(Text.data(), Text.data() + Text.size(), Result, std::chars_format::fixed);
	if (Text.empty() || Text.ends_with('.') || Error != std::errc() || End != Text.data() + Text.size() || !std::isfinite(Result)) return std::nullopt;
	return Result;
}

} // namespace

std::string WrongName(std::string_view Name)
{
	const auto IsLetter = [](char Letter) { return (Letter >= 'a' && Letter <= 'z') || (Letter >= 'A' && Letter <= 'Z'); };
	const bool IsGood = !Name.empty() && Name.size() <= 64 && IsLetter(Name.front()) && std::ranges::all_of(Name, [&](char Letter) { return IsLetter(Letter) || (Letter >= '0' && Letter <= '9') || Letter == '_'; });
	if (!IsGood) return std::format("\"{}\" can't be a name in a page: only letters, digits and _, a letter first, at most 64", Name.substr(0, 64));
	std::string Small(Name);
	std::ranges::transform(Small, Small.begin(), [](char Letter) { return Letter >= 'A' && Letter <= 'Z' ? static_cast<char>(Letter + ('a' - 'A')) : Letter; });
	constexpr std::array<std::string_view, 7> Taken{"it", "it_index", "ev", "true", "false", "size", "literal"};
	if (std::ranges::contains(Taken, std::string_view(Small))) return std::format("\"{}\" can't be a name in a page: it has a meaning there", Name);
	return {};
}

// ---- TPageData ----

TPageData::TPageData(std::map<std::string, TValue> Its)
{
	for (auto &[Name, Value] : Its) {
		const TKind Kind = KindOf(Value);
		Fields.emplace(Name, TField{std::move(Value), Kind});
	}
}

const TValue *TPageData::Find(std::string_view Name) const
{
	const auto Found = Fields.find(Name);
	return Found != Fields.end() ? &Found->second.Value : nullptr;
}

std::string TPageData::NoSuchField(std::string_view Name) const
{
	std::string All;
	for (const auto &[Known, Field] : Fields) All.append(All.empty() ? "" : ", ").append(Known);
	return std::format("this data has no \"{}\"; it has: {}", Name, All);
}

std::string TPageData::Set(std::string_view Name, TValue Value)
{
	const auto Found = Fields.find(Name);
	if (Found == Fields.end()) return NoSuchField(Name);
	TField &Field = Found->second;
	const TKind Kind = KindOf(Value);
	const auto IsEmpty = [&] {
		const auto *List = std::get_if<TList>(&Value.Value);
		const auto *Table = std::get_if<TTable>(&Value.Value);
		return (List != nullptr && List->empty()) || (Table != nullptr && Table->empty());
	};
	if (Kind != Field.Kind) {
		// Luau has one empty table for both.
		if (Field.Kind == TKind::List && IsEmpty()) Value = {TList{}};
		else if (Field.Kind == TKind::Table && IsEmpty()) Value = {TTable{}};
		else return std::format("{} is a {} and must stay one", Name, NameOf(Field.Kind));
	}
	Field.Value = std::move(Value);
	++Field.Version;
	return {};
}

// ---- TFieldVariable ----

bool TFieldVariable::HasNews()
{
	return std::exchange(Seen, Field.Version) != Field.Version;
}

Rml::DataVariable TFieldVariable::Variable(TValue &Value)
{
	switch (KindOf(Value)) {
	case TPageData::TKind::List: return {&List, &Value};
	case TPageData::TKind::Table: return {&Table, &Value};
	default: return {&Scalar, &Value};
	}
}

bool TFieldVariable::TDefinition::Get(void *Its, Rml::Variant &Out)
{
	const TValue &Value = *static_cast<const TValue *>(Its);
	if (const auto *Truth = std::get_if<bool>(&Value.Value)) Out = *Truth;
	else if (const auto *Number = std::get_if<double>(&Value.Value)) Out = *Number;
	else if (const auto *Text = std::get_if<std::string>(&Value.Value)) Out = *Text;
	else Out = Rml::String();
	return true;
}

// From a field that is bound with data-value, or an assignment in the page. The kind stays.
bool TFieldVariable::TDefinition::Set(void *Its, const Rml::Variant &In)
{
	TValue &Value = *static_cast<TValue *>(Its);
	if (auto *Truth = std::get_if<bool>(&Value.Value)) {
		const bool New = In.GetType() == Rml::Variant::STRING ? !In.Get<Rml::String>().empty() && In.Get<Rml::String>() != "false" && In.Get<Rml::String>() != "0" : In.Get<bool>();
		if (New == *Truth) return false;
		*Truth = New;
	} else if (auto *Number = std::get_if<double>(&Value.Value)) {
		std::optional<double> New;
		if (In.GetType() == Rml::Variant::STRING) New = ReadNumber(In.Get<Rml::String>());
		else if (const double Is = In.Get<double>(); std::isfinite(Is)) New = Is;
		if (!New || *New == *Number) return false;
		*Number = *New;
	} else if (auto *Text = std::get_if<std::string>(&Value.Value)) {
		Rml::String New = CutText(In.Get<Rml::String>());
		if (New == *Text) return false;
		*Text = std::move(New);
	} else {
		return false;
	}
	++Owner.Field.Version;
	return true;
}

int TFieldVariable::TDefinition::Size(void *Its)
{
	const auto *Rows = std::get_if<TList>(&static_cast<const TValue *>(Its)->Value);
	return Rows != nullptr ? (std::min)(static_cast<int>(Rows->size()), MaxRows) : 0;
}

Rml::DataVariable TFieldVariable::TDefinition::Child(void *Its, const Rml::DataAddressEntry &Address)
{
	TValue &Value = *static_cast<TValue *>(Its);
	if (auto *Rows = std::get_if<TList>(&Value.Value)) {
		if (Address.index >= 0 && static_cast<std::size_t>(Address.index) < Rows->size()) return Owner.Variable((*Rows)[static_cast<std::size_t>(Address.index)]);
		if (Address.index < 0 && Address.name == "size") return Rml::MakeLiteralIntVariable(static_cast<int>(Rows->size()));
	} else if (auto *Names = std::get_if<TTable>(&Value.Value); Names != nullptr && Address.index < 0) {
		if (const auto Found = Names->find(Address.name); Found != Names->end()) return Owner.Variable(Found->second);
	}
	return {&Owner.Scalar, &Owner.Nothing};
}

TValue FromVariant(const Rml::Variant &Value)
{
	switch (Value.GetType()) {
	case Rml::Variant::BOOL: return {Value.Get<bool>()};
	case Rml::Variant::BYTE:
	case Rml::Variant::CHAR:
	case Rml::Variant::FLOAT:
	case Rml::Variant::DOUBLE:
	case Rml::Variant::INT:
	case Rml::Variant::INT64:
	case Rml::Variant::UINT:
	case Rml::Variant::UINT64: return {Value.Get<double>()};
	default: return {CutText(Value.Get<Rml::String>())};
	}
}

} // namespace patella::ui

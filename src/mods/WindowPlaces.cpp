#include "mods/WindowPlaces.h"

#include "mods/Json.h"

#include <cmath>
#include <cstddef>
#include <map>
#include <variant>

namespace patella::mods {

namespace {

constexpr int MaxPlace = 20000; // pixels
constexpr int MaxSide = 2000;
constexpr std::size_t MaxNames = 100; // a mod may give its windows new names for ever

using TFields = std::map<std::string, TJson>;

void Take(const TFields &Fields, const char *Name, int Highest, int &Out)
{
	const auto Found = Fields.find(Name);
	const double *Number = Found == Fields.end() ? nullptr : std::get_if<double>(&Found->second.Value);
	if (Number != nullptr && *Number >= 0 && *Number <= Highest && std::floor(*Number) == *Number) Out = static_cast<int>(*Number);
}

void Take(const TFields &Fields, const char *Name, bool &Out)
{
	const auto Found = Fields.find(Name);
	if (Found == Fields.end()) return;
	if (const bool *Truth = std::get_if<bool>(&Found->second.Value)) Out = *Truth;
}

} // namespace

std::optional<TWindowPlace> TWindowPlaces::Find(std::string_view Name) const
{
	const std::optional<TJson> Value = Values.Find(Name);
	const TFields *Fields = Value ? std::get_if<TFields>(&Value->Value) : nullptr;
	if (Fields == nullptr) return std::nullopt;
	TWindowPlace Place;
	Take(*Fields, "open", Place.Open);
	Take(*Fields, "floats", Place.Floats);
	Take(*Fields, "minimized", Place.Minimized);
	Take(*Fields, "x", MaxPlace, Place.x);
	Take(*Fields, "y", MaxPlace, Place.y);
	Take(*Fields, "width", MaxSide, Place.Width);
	Take(*Fields, "height", MaxSide, Place.Height);
	return Place;
}

void TWindowPlaces::Set(std::string_view Name, const TWindowPlace &Place)
{
	if (Values.Count() >= MaxNames && !Values.Find(Name)) return;
	const auto Number = [](int Value) { return TJson{static_cast<double>(Value)}; };
	Values.Keep(Name, {TFields{
						  {"open", {Place.Open}},
						  {"floats", {Place.Floats}},
						  {"minimized", {Place.Minimized}},
						  {"x", Number(Place.x)},
						  {"y", Number(Place.y)},
						  {"width", Number(Place.Width)},
						  {"height", Number(Place.Height)},
					  }});
}

} // namespace patella::mods

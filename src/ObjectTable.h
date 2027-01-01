// ObjectTable.h (Patella-Plus, not in the original): the objects of a server with 7.4's rules for the Tibia.dat of 7.55, which 7.40
// is shown with (TObjectTypes::LoadTable). Numbers only. A file Objects.tbl beside that Tibia.dat is taken instead.

#pragma once

#include <cstdint>
#include <span>

namespace patella {

struct TTableObject {
	std::uint16_t Number; // in Tibia.dat
	std::uint16_t Waypoints;
	std::uint32_t Flags; // bit n: the flag n of 7.72
};

inline constexpr std::uint32_t OwnTableSignature = 0x437b2b8fU; // of the Tibia.dat it is for

// From the object type 100 on.
[[nodiscard]] std::span<const TTableObject> OwnObjectTable();

} // namespace patella

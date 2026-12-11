// ClientVersion.h (Patella-Plus, not in the original): the protocol versions the client speaks, chosen in the login
// dialog (Patella.ini's ClientVersion), and the folder of each one's Tibia.dat, Tibia.spr and Tibia.pic.

#pragma once

#include <array>

namespace patella {

inline constexpr int CLIENT_VERSION_772 = 772;
inline constexpr int CLIENT_VERSION_800 = 800;

// Every version, in the login dialog's order; the first is the default.
inline constexpr std::array<int, 2> ClientVersions{CLIENT_VERSION_772, CLIENT_VERSION_800};

[[nodiscard]] constexpr bool IsClientVersion(int Version)
{
	for (const int Known : ClientVersions)
		if (Version == Known)
			return true;
	return false;
}

// The folder of a version's data files, relative to the client's data folder: data/772, data/800. Without it (or
// without Tibia.dat in it) the files are the data folder's own, as before.
[[nodiscard]] constexpr const char *GameDataFolder(int Version)
{
	return Version == CLIENT_VERSION_800 ? "data/800" : "data/772";
}

// The version's name as the login dialog shows it.
[[nodiscard]] constexpr const char *ClientVersionName(int Version)
{
	return Version == CLIENT_VERSION_800 ? "8.00" : "7.72";
}

} // namespace patella

// SystemInformation.h (Patella-Plus, not in the original): 8.60's system information, the 47 bytes that its login
// packet carries after the password (SendLogin), as Tibia.exe 8.60's tsysteminformation.cpp gathers them (FUN_00554110,
// once at its start) and writes them (FUN_00552fd0). Portable: no platform header.
//
// SystemInformation.cpp has the portable part: the processor (cpuid and its clock against the steady clock), the
// cleaning of the processor's and the display adapter's names, and the layout. What the system tells, the original's
// Win32 calls, is ReadSystemFacts: SystemInformationWin32.cpp makes the same calls, SystemInformationLinux.cpp reads
// Linux's closest values (its comments say which).

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace patella::platform {

inline constexpr std::size_t SYSTEM_INFORMATION_SIZE = 47;

// What ReadSystemFacts reads, in the original's order.
struct TSystemFacts {
	int OperatingSystem = 3;       // FUN_00551650's number of the Windows version; 3: none it knows
	std::array<char, 3> Country{}; // the system's three-letter country abbreviation, zeros without one
	std::uint32_t MemoryMB = 0;    // the physical memory in MiB
	int NumaNodes = 0;             // FUN_00552600: GetLogicalProcessorInformation's counts
	int Packages = 0;
	int Cores = 0;
	int LogicalProcessors = 0;
	int NominalMHz = 0;  // FUN_00552760: the processor's nominal clock in MHz
	std::string Adapter; // FUN_00553c50: the primary display adapter's name as the system has it
	int Width = 0;       // the primary display's current mode
	int Height = 0;
	int Frequency = 0;
	std::uint32_t VideoMemoryMB = 0; // FUN_00552890: the display adapter's memory in MiB
};

// What the system tells (SystemInformationWin32.cpp, SystemInformationLinux.cpp).
[[nodiscard]] TSystemFacts ReadSystemFacts();

// The 47 bytes, gathered at the first call; that call takes a fifth of a second, the time the processor's clock is
// measured over.
[[nodiscard]] const std::array<std::uint8_t, SYSTEM_INFORMATION_SIZE> &SystemInformation();

} // namespace patella::platform

// SystemInformationWin32.cpp (Patella-Plus, not in the original): ReadSystemFacts (SystemInformation.h) on Windows,
// the calls of Tibia.exe 8.60's tsysteminformation.cpp. The functions that Tibia.exe looked up in kernel32.dll and
// user32.dll for the Windows versions without them (GetNativeSystemInfo, GetProductInfo, GlobalMemoryStatusEx,
// GetLogicalProcessorInformation, EnumDisplayDevicesA) are called directly: Windows 7, the client's least, has them
// all. GetVersionExA tells this client what it told Tibia.exe: neither has a manifest, so Windows 8 and later are
// 6.2.

#include "platform/SystemInformation.h"

#include "common.h"

#include <bit>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace patella::platform {

namespace {

// FUN_00551650's product tables of Windows 6.0 and 6.1: GetProductInfo's type and the number, plus one on AMD64
// (Plus64 false: the same on both).
struct TProduct {
	DWORD Type;
	int Number;
	bool Plus64;
};
constexpr TProduct Products60[] = {{1, 0x27, true}, {2, 0x2b, true}, {3, 0x29, true}, {4, 0x2d, true}, {6, 0x2f, true},
	{7, 0x42, true}, {8, 0x35, true}, {9, 0x3e, true}, {10, 0x39, true}, {11, 0x31, true}, {12, 0x37, true},
	{13, 0x44, true}, {14, 0x3b, true}, {15, 0x3d, false}, {17, 0x46, true}, {18, 0x33, true}, {25, 0x40, true}};
constexpr TProduct Products61[] = {{1, 0x4a, true}, {2, 0x4e, true}, {3, 0x4c, true}, {4, 0x50, true}, {6, 0x52, true},
	{7, 0x65, true}, {8, 0x58, true}, {9, 0x61, true}, {10, 0x5c, true}, {11, 0x54, true}, {12, 0x5a, true},
	{13, 0x67, true}, {14, 0x5e, true}, {15, 0x60, false}, {17, 0x69, true}, {18, 0x56, true}, {25, 0x63, true}};

// The number of Windows 6.0's or 6.1's product (Tibia.exe asked for 6.0 both times), else Id as it is.
template <std::size_t N>
int ProductNumber(const TProduct (&Table)[N], bool Amd64, int Id)
{
	DWORD Type = 0;
	::GetProductInfo(6, 0, 0, 0, &Type);
	for (const TProduct &Product : Table)
		if (Product.Type == Type)
			return Product.Number + (Product.Plus64 && Amd64 ? 1 : 0);
	return Id;
}

// FUN_00551650.
int OperatingSystem()
{
	int Id = 3;
	OSVERSIONINFOEXA Version{};
	Version.dwOSVersionInfoSize = sizeof(Version);
	PATELLA_MSVC_WARNING(push)
	PATELLA_MSVC_WARNING(disable : 4996) // GetVersionExA and GetVersion: deprecated, the version Tibia.exe was told
	if (::GetVersionExA(reinterpret_cast<OSVERSIONINFOA *>(&Version)) == 0) {
		const DWORD Packed = ::GetVersion();
		Version.dwPlatformId = VER_PLATFORM_WIN32_WINDOWS;
		Version.dwMajorVersion = Packed & 0xff;
		Version.dwMinorVersion = (Packed >> 8) & 0xff;
	}
	PATELLA_MSVC_WARNING(pop)
	SYSTEM_INFO System{};
	::GetNativeSystemInfo(&System);
	const DWORD Major = Version.dwMajorVersion;
	const DWORD Minor = Version.dwMinorVersion;
	const unsigned int Suite = Version.wSuiteMask;
	const bool Workstation = Version.wProductType == VER_NT_WORKSTATION;
	const WORD Architecture = System.wProcessorArchitecture;
	if (Version.dwPlatformId == VER_PLATFORM_WIN32_WINDOWS) {
		Id = 4;
		if (Major != 4)
			return Id;
		if (Minor < 10)
			Id = 5;
		if (Minor == 10)
			Id = 6;
		if (Minor == 90)
			Id = 7;
		return Id;
	}
	if (Version.dwPlatformId == VER_PLATFORM_WIN32_NT) {
		Id = 8;
		if (Major == 3)
			return 9;
		if (Major == 4)
			return 10;
		if (Major == 5) {
			if (Minor == 0) {
				if (Workstation)
					return 0xd;
				if ((Suite & VER_SUITE_DATACENTER) != 0)
					return 0xe;
				return (Suite & VER_SUITE_ENTERPRISE) != 0 ? 0xf : 0x10;
			}
			if (Minor == 1)
				return (Suite & VER_SUITE_PERSONAL) != 0 ? 0x12 : 0x13;
			if (Minor != 2)
				return 0xb;
			bool Classified = true;
			if (::GetSystemMetrics(SM_SERVERR2) != 0)
				Id = 0x15;
			else if ((Suite & 0xffff) == VER_SUITE_STORAGE_SERVER)
				Id = 0x16;
			else if ((Suite & 0xffff) == VER_SUITE_WH_SERVER)
				Id = 0x17;
			else if (Workstation && Architecture == PROCESSOR_ARCHITECTURE_AMD64) {
				Id = 0x18;
				Classified = false;
			} else
				Id = 0x19;
			if (Classified && !Workstation) {
				const bool Datacenter = (Suite & VER_SUITE_DATACENTER) != 0;
				const bool Enterprise = (Suite & VER_SUITE_ENTERPRISE) != 0;
				if (Architecture == PROCESSOR_ARCHITECTURE_IA64) {
					if (Datacenter)
						Id = 0x1a;
					else if (Enterprise)
						Id = 0x1b;
				} else if (Architecture == PROCESSOR_ARCHITECTURE_AMD64) {
					Id = Datacenter ? 0x1c : Enterprise ? 0x1d
														: 0x1e;
				} else if ((Suite & VER_SUITE_COMPUTE_SERVER) != 0) {
					Id = 0x1f;
				} else {
					Id = Datacenter ? 0x20 : Enterprise  ? 0x21
						: (Suite & VER_SUITE_BLADE) != 0 ? 0x22
														 : 0x23;
				}
			}
		}
		if (Major == 6) {
			Id = 0x24;
			const bool Amd64 = Architecture == PROCESSOR_ARCHITECTURE_AMD64;
			if (Minor == 0)
				Id = ProductNumber(Products60, Amd64, Workstation ? 0x25 : 0x26);
			if (Minor == 1)
				Id = ProductNumber(Products61, Amd64, Workstation ? 0x48 : 0x49);
		}
		if (Major > 6)
			Id = 0x6b;
	}
	if (Version.dwPlatformId == 3) // VER_PLATFORM_WIN32_CE, which the current SDKs no longer all declare
		Id = 0x6c;
	return Id;
}

// FUN_00554110's GetLocaleInfoA: the system's abbreviated country name, zeros when it does not fit 3 letters.
std::array<char, 3> Country()
{
	std::array<char, 4> Buffer{};
	std::array<char, 3> Abbreviation{};
	if (::GetLocaleInfoA(LOCALE_SYSTEM_DEFAULT, LOCALE_SABBREVCTRYNAME, Buffer.data(), static_cast<int>(Buffer.size())) != 0)
		std::memcpy(Abbreviation.data(), Buffer.data(), Abbreviation.size());
	return Abbreviation;
}

// FUN_00552600.
void ReadProcessors(TSystemFacts &Facts)
{
	DWORD Length = 0;
	if (::GetLogicalProcessorInformation(nullptr, &Length) != 0 || ::GetLastError() != ERROR_INSUFFICIENT_BUFFER)
		return;
	std::vector<SYSTEM_LOGICAL_PROCESSOR_INFORMATION> Entries(Length / sizeof(SYSTEM_LOGICAL_PROCESSOR_INFORMATION) + 1);
	if (::GetLogicalProcessorInformation(Entries.data(), &Length) == 0)
		return;
	Entries.resize(Length / sizeof(SYSTEM_LOGICAL_PROCESSOR_INFORMATION));
	for (const SYSTEM_LOGICAL_PROCESSOR_INFORMATION &Entry : Entries) {
		if (Entry.Relationship == RelationProcessorCore) {
			Facts.Cores++;
			Facts.LogicalProcessors += std::popcount(static_cast<std::uint64_t>(Entry.ProcessorMask));
		} else if (Entry.Relationship == RelationNumaNode) {
			Facts.NumaNodes++;
		} else if (Entry.Relationship == RelationProcessorPackage) {
			Facts.Packages++;
		}
	}
}

// FUN_00552760's first value: the registry's ~MHz.
int NominalMHz()
{
	HKEY Key = nullptr;
	if (::RegOpenKeyExA(HKEY_LOCAL_MACHINE, "HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", 0, KEY_READ, &Key) != ERROR_SUCCESS)
		return 0;
	DWORD Value = 0;
	DWORD Size = sizeof(Value);
	::RegQueryValueExA(Key, "~MHz", nullptr, nullptr, reinterpret_cast<LPBYTE>(&Value), &Size);
	::RegCloseKey(Key);
	return static_cast<int>(Value);
}

// FUN_00553c50's devices: the primary one's name and current mode.
void ReadAdapter(TSystemFacts &Facts)
{
	DISPLAY_DEVICEA Device{};
	Device.cb = sizeof(Device);
	for (DWORD Index = 0; ::EnumDisplayDevicesA(nullptr, Index, &Device, 0) != 0; Index++) {
		if ((Device.StateFlags & DISPLAY_DEVICE_PRIMARY_DEVICE) == 0)
			continue;
		Facts.Adapter.assign(Device.DeviceString, strnlen(Device.DeviceString, 127));
		DEVMODEA Mode{};
		Mode.dmSize = sizeof(Mode);
		if (::EnumDisplaySettingsA(Device.DeviceName, ENUM_CURRENT_SETTINGS, &Mode) != 0) {
			Facts.Width = static_cast<int>(Mode.dmPelsWidth);
			Facts.Height = static_cast<int>(Mode.dmPelsHeight);
			Facts.Frequency = static_cast<int>(Mode.dmDisplayFrequency);
		}
	}
}

// FUN_00552890: the first \Device\Video<n> whose key has HardwareInformation.MemorySize.
std::uint32_t VideoMemoryMB()
{
	HKEY Video = nullptr;
	if (::RegOpenKeyExA(HKEY_LOCAL_MACHINE, "HARDWARE\\DEVICEMAP\\VIDEO", 0, KEY_READ, &Video) != ERROR_SUCCESS)
		return 0;
	DWORD MemorySize = 0;
	DWORD Highest = 0;
	DWORD Size = sizeof(Highest);
	if (::RegQueryValueExA(Video, "MaxObjectNumber", nullptr, nullptr, reinterpret_cast<LPBYTE>(&Highest), &Size)
		== ERROR_SUCCESS) {
		std::string Name = "\\Device\\Video0";
		for (DWORD Number = 0; Number <= Highest; Number++) {
			Name[13] = static_cast<char>('0' + Number); // one digit, as Tibia.exe wrote it
			DWORD Type = 0;
			if (::RegQueryValueExA(Video, Name.c_str(), nullptr, &Type, nullptr, &Size) != ERROR_SUCCESS)
				continue;
			std::vector<char> Path(Size + 1);
			if (::RegQueryValueExA(Video, Name.c_str(), nullptr, &Type, reinterpret_cast<LPBYTE>(Path.data()), &Size)
				!= ERROR_SUCCESS)
				continue;
			for (char &Character : Path)
				if (Character >= 'A' && Character <= 'Z')
					Character = static_cast<char>(Character - 'A' + 'a');
			const char *Key = std::strstr(Path.data(), "system\\currentcontrolset");
			if (Key == nullptr)
				continue;
			HKEY Adapter = nullptr;
			if (::RegOpenKeyExA(HKEY_LOCAL_MACHINE, Key, 0, KEY_READ, &Adapter) != ERROR_SUCCESS)
				continue;
			DWORD MemorySizeSize = sizeof(MemorySize);
			const LSTATUS Status = ::RegQueryValueExA(Adapter, "HardwareInformation.MemorySize", nullptr, nullptr,
				reinterpret_cast<LPBYTE>(&MemorySize), &MemorySizeSize);
			::RegCloseKey(Adapter);
			if (Status == ERROR_SUCCESS)
				break;
			MemorySize = 0;
		}
	}
	::RegCloseKey(Video);
	return MemorySize >> 20;
}

} // namespace

TSystemFacts ReadSystemFacts()
{
	TSystemFacts Facts;
	Facts.OperatingSystem = OperatingSystem();
	Facts.Country = Country();
	MEMORYSTATUSEX Memory{};
	Memory.dwLength = sizeof(Memory);
	if (::GlobalMemoryStatusEx(&Memory) != 0)
		Facts.MemoryMB = static_cast<std::uint32_t>(Memory.ullTotalPhys >> 20);
	ReadProcessors(Facts);
	Facts.NominalMHz = NominalMHz();
	ReadAdapter(Facts);
	Facts.VideoMemoryMB = VideoMemoryMB();
	return Facts;
}

} // namespace patella::platform

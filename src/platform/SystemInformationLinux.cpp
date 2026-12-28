// SystemInformationLinux.cpp (Patella-Plus, not in the original): ReadSystemFacts (SystemInformation.h) on Linux, the
// closest real values to the Win32 calls of Tibia.exe 8.60's tsysteminformation.cpp:
// - The operating system: 3, the number FUN_00551650 keeps for a system that is no Windows it knows. Its numbers are
//   only Windows versions.
// - The country: the C library's three-letter country abbreviation of the user's address locale (glibc's
//   _NL_ADDRESS_COUNTRY_AB3: "DEU", "USA"), as GetLocaleInfoA's LOCALE_SABBREVCTRYNAME; zeros without one.
// - The memory: the physical pages times their size (GlobalMemoryStatusEx's ullTotalPhys).
// - The processor's topology from /sys/devices/system: the NUMA nodes, the packages (distinct physical_package_id),
//   the cores (distinct package and core_id) and the online logical processors (GetLogicalProcessorInformation's).
// - The nominal clock: cpufreq's base_frequency, else cpuinfo_max_freq, else /proc/cpuinfo's "cpu MHz" (the
//   registry's ~MHz).
// - The display adapter: the boot VGA device of /sys/class/drm (else the card of the lowest number), named by the
//   NVIDIA driver's Model line, else by pci.ids as "<vendor> <device>", each the short name in brackets when it has
//   one (EnumDisplayDevicesA's primary device's DeviceString); its memory, amdgpu's mem_info_vram_total, else 0 (the
//   registry's HardwareInformation.MemorySize, which only some drivers have here). The display mode: SDL3's current
//   mode of the primary display, in pixels, its refresh rate cut to whole hertz (EnumDisplaySettingsA's).

#include "platform/SystemInformation.h"

#include <SDL3/SDL_video.h>

#include <langinfo.h>
#include <locale.h>
#include <unistd.h>

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <system_error>
#include <utility>

namespace patella::platform {

namespace {

// The file's first line, empty when it cannot be read.
std::string FirstLine(const std::filesystem::path &Path)
{
	std::ifstream File(Path);
	std::string Line;
	std::getline(File, Line);
	return Line;
}

// The file's first line as a decimal number, -1 when it has none.
long long Number(const std::filesystem::path &Path)
{
	const std::string Line = FirstLine(Path);
	if (Line.empty())
		return -1;
	char *End = nullptr;
	const long long Value = std::strtoll(Line.c_str(), &End, 10);
	return End == Line.c_str() ? -1 : Value;
}

// The entries of Folder whose names are Prefix and a decimal number (cpu0, node1, card2).
template <typename TVisit>
void VisitNumbered(const std::filesystem::path &Folder, const std::string &Prefix, TVisit Visit)
{
	std::error_code Error;
	for (const std::filesystem::directory_entry &Entry : std::filesystem::directory_iterator(Folder, Error)) {
		const std::string Name = Entry.path().filename().string();
		if (Name.size() <= Prefix.size() || Name.compare(0, Prefix.size(), Prefix) != 0
			|| Name.find_first_not_of("0123456789", Prefix.size()) != std::string::npos)
			continue;
		Visit(Entry.path());
	}
}

std::array<char, 3> Country()
{
	std::array<char, 3> Abbreviation{};
#if defined(_NL_ADDRESS_COUNTRY_AB3)
	const locale_t Locale = newlocale(LC_ADDRESS_MASK, "", static_cast<locale_t>(nullptr));
	if (Locale == static_cast<locale_t>(nullptr))
		return Abbreviation;
	const char *Text = nl_langinfo_l(_NL_ADDRESS_COUNTRY_AB3, Locale);
	// GetLocaleInfoA into 4 bytes: a longer text fails and leaves zeros.
	if (Text != nullptr && std::strlen(Text) <= 3)
		std::memcpy(Abbreviation.data(), Text, std::strlen(Text));
	freelocale(Locale);
#endif
	return Abbreviation;
}

void ReadProcessors(TSystemFacts &Facts)
{
	std::set<long long> Packages;
	std::set<std::pair<long long, long long>> Cores;
	VisitNumbered("/sys/devices/system/cpu", "cpu", [&](const std::filesystem::path &Cpu) {
		const long long Package = Number(Cpu / "topology" / "physical_package_id");
		if (Package < 0)
			return; // offline: no topology
		Facts.LogicalProcessors++;
		Packages.insert(Package);
		Cores.insert({Package, Number(Cpu / "topology" / "core_id")});
	});
	Facts.Packages = static_cast<int>(Packages.size());
	Facts.Cores = static_cast<int>(Cores.size());
	VisitNumbered("/sys/devices/system/node", "node", [&](const std::filesystem::path &) { Facts.NumaNodes++; });
	// Windows has one NUMA node at least; a kernel without NUMA has no node folders.
	if (Facts.NumaNodes == 0)
		Facts.NumaNodes = 1;
	const std::filesystem::path Frequency = "/sys/devices/system/cpu/cpu0/cpufreq";
	long long KHz = Number(Frequency / "base_frequency");
	if (KHz <= 0)
		KHz = Number(Frequency / "cpuinfo_max_freq");
	if (KHz > 0) {
		Facts.NominalMHz = static_cast<int>(KHz / 1000);
		return;
	}
	std::ifstream CpuInfo("/proc/cpuinfo");
	for (std::string Line; std::getline(CpuInfo, Line);) {
		if (Line.compare(0, 7, "cpu MHz") != 0)
			continue;
		const std::size_t Colon = Line.find(':');
		if (Colon != std::string::npos)
			Facts.NominalMHz = std::atoi(Line.c_str() + Colon + 1);
		return;
	}
}

// The text of a pci.ids name: the short name in brackets when it has one.
std::string ShortName(const std::string &Name)
{
	const std::size_t Open = Name.find('[');
	const std::size_t Close = Name.find(']', Open == std::string::npos ? 0 : Open);
	if (Open == std::string::npos || Close == std::string::npos)
		return Name;
	return Name.substr(Open + 1, Close - Open - 1);
}

// "<vendor> <device>" from pci.ids for the hexadecimal ids (without 0x), empty without the file or the vendor.
std::string PciName(const std::string &VendorId, const std::string &DeviceId)
{
	for (const char *Path : {"/usr/share/hwdata/pci.ids", "/usr/share/misc/pci.ids", "/usr/share/pci.ids"}) {
		std::ifstream File(Path);
		if (!File)
			continue;
		std::string Vendor;
		for (std::string Line; std::getline(File, Line);) {
			if (Line.empty() || Line[0] == '#')
				continue;
			if (Line[0] != '\t') {
				if (!Vendor.empty())
					break; // the vendor's devices are over
				if (Line.size() > 6 && Line.compare(0, 4, VendorId) == 0)
					Vendor = ShortName(Line.substr(6));
				continue;
			}
			if (!Vendor.empty() && Line.size() > 7 && Line[1] != '\t' && Line.compare(1, 4, DeviceId) == 0)
				return Vendor + " " + ShortName(Line.substr(7));
		}
		return Vendor;
	}
	return {};
}

// The lower-case hexadecimal id of a sysfs file ("0x10de"), without its 0x.
std::string PciId(const std::filesystem::path &Path)
{
	std::string Id = FirstLine(Path);
	if (Id.compare(0, 2, "0x") == 0)
		Id.erase(0, 2);
	for (char &Character : Id)
		if (Character >= 'A' && Character <= 'F')
			Character = static_cast<char>(Character - 'A' + 'a');
	return Id;
}

void ReadAdapter(TSystemFacts &Facts)
{
	// The boot VGA device, else the card of the lowest number.
	std::filesystem::path Boot;
	std::filesystem::path Lowest;
	long long LowestNumber = -1;
	VisitNumbered("/sys/class/drm", "card", [&](const std::filesystem::path &Card) {
		const std::filesystem::path Candidate = Card / "device";
		if (FirstLine(Candidate / "vendor").empty())
			return;
		if (FirstLine(Candidate / "boot_vga") == "1")
			Boot = Candidate;
		const long long CardNumber = std::atoll(Card.filename().string().c_str() + 4);
		if (LowestNumber < 0 || CardNumber < LowestNumber) {
			LowestNumber = CardNumber;
			Lowest = Candidate;
		}
	});
	const std::filesystem::path Device = Boot.empty() ? Lowest : Boot;
	if (Device.empty())
		return;
	std::error_code Error;
	const std::filesystem::path Resolved = std::filesystem::canonical(Device, Error);
	if (!Error) {
		std::ifstream Information(std::filesystem::path("/proc/driver/nvidia/gpus") / Resolved.filename() / "information");
		for (std::string Line; std::getline(Information, Line);) {
			if (Line.compare(0, 6, "Model:") != 0)
				continue;
			const std::size_t Start = Line.find_first_not_of(" \t", 6);
			if (Start != std::string::npos)
				Facts.Adapter = Line.substr(Start);
			break;
		}
	}
	if (Facts.Adapter.empty())
		Facts.Adapter = PciName(PciId(Device / "vendor"), PciId(Device / "device"));
	// The original copied at most 127 bytes of DeviceString.
	if (Facts.Adapter.size() > 127)
		Facts.Adapter.resize(127);
	const long long Memory = Number(Device / "mem_info_vram_total");
	if (Memory > 0)
		Facts.VideoMemoryMB = static_cast<std::uint32_t>(static_cast<unsigned long long>(Memory) >> 20);
}

void ReadDisplayMode(TSystemFacts &Facts)
{
	const SDL_DisplayID Display = SDL_GetPrimaryDisplay();
	if (Display == 0)
		return;
	const SDL_DisplayMode *Mode = SDL_GetCurrentDisplayMode(Display);
	if (Mode == nullptr)
		return;
	const float Density = Mode->pixel_density > 0 ? Mode->pixel_density : 1.0F;
	Facts.Width = static_cast<int>(static_cast<float>(Mode->w) * Density + 0.5F);
	Facts.Height = static_cast<int>(static_cast<float>(Mode->h) * Density + 0.5F);
	Facts.Frequency = static_cast<int>(Mode->refresh_rate);
}

} // namespace

TSystemFacts ReadSystemFacts()
{
	TSystemFacts Facts;
	Facts.Country = Country();
	const long Pages = sysconf(_SC_PHYS_PAGES);
	const long PageSize = sysconf(_SC_PAGE_SIZE);
	if (Pages > 0 && PageSize > 0)
		Facts.MemoryMB = static_cast<std::uint32_t>(
			(static_cast<unsigned long long>(Pages) * static_cast<unsigned long long>(PageSize)) >> 20);
	ReadProcessors(Facts);
	ReadAdapter(Facts);
	ReadDisplayMode(Facts);
	return Facts;
}

} // namespace patella::platform

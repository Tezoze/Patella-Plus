// SystemInformation.cpp (Patella-Plus, not in the original): the portable part of 8.60's system information
// (SystemInformation.h): the processor through cpuid (Tibia.exe 8.60 FUN_00553520, FUN_00551de0, FUN_00551f50), its
// clock (FUN_00552760), the cleaning of the processor's and the display adapter's names (FUN_00553810, FUN_00553c50
// with FUN_00553720 and FUN_00552ef0) and the 47 bytes' layout (FUN_00552fd0).
//
// One deliberate difference: Tibia.exe measured the processor's clock by spinning on QueryPerformanceCounter for a
// fifth of a second between two rdtsc; here the thread sleeps until the steady clock has passed the fifth of a second,
// which is the same measurement without the busy loop. Off x86 (no cpuid, no rdtsc) the processor's bytes are as
// Tibia.exe wrote them when cpuid failed: vendor 2, model 2, no name, no clock.

#include "platform/SystemInformation.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <thread>

#if defined(_M_X64) || defined(_M_IX86) || defined(__x86_64__) || defined(__i386__)
#define PATELLA_SYSTEM_INFORMATION_X86 1
#if defined(_MSC_VER)
#include <intrin.h>
#else
#include <cpuid.h>
#include <x86intrin.h>
#endif
#endif

namespace patella::platform {

namespace {

// FUN_00554e30: the words taken out of the processor's name, each a bit of its mask (1 to 29).
constexpr std::array<std::string_view, 30> ProcessorWords{"", "Mobile", "Dual Core", "Quad Core", "Intel", "Pentium",
	"Extreme Edition", "Celeron", "Atom", "Xeon", "Itanium", "Core 2", "Core i7", "Core i5", "AMD", "Alchemy", "Geode",
	"Duron", "Athlon", "Sempron", "Phenom", "Turion", "Opteron", "Fusion", "Transmeta", "Crusoe", "Efficeon", "VIA",
	"Cyrix", "Eden"};

// FUN_00555180: the same for the display adapter's name.
constexpr std::array<std::string_view, 30> AdapterWords{"", "ATI", "Mobility", "3D Rage", "Rage", "Radeon HD", "Radeon",
	"NVIDIA", "Riva", "GeForce GTX", "GeForce FX", "GeForce4", "GeForce3", "GeForce2", "GeForce", "Quadro", "Mobile",
	"Intel", "Extreme Graphics", "Matrox", "Marvel", "Millennium", "Parhelia", "Voodoo", "Velocity", "Virge", "Savage",
	"Chrome", "Xabre", "Volari"};

// _strupr in the "C" locale.
void Upper(std::string &Text)
{
	for (char &Character : Text)
		if (Character >= 'a' && Character <= 'z')
			Character = static_cast<char>(Character - 'a' + 'A');
}

// FUN_00553720: the spaces at both ends off, then every two spaces one, until none are left.
void Trim(std::string &Text)
{
	if (Text.empty())
		return;
	const std::size_t First = Text.find_first_not_of(' ');
	if (First == std::string::npos) {
		Text.clear();
		return;
	}
	Text = Text.substr(First, Text.find_last_not_of(' ') - First + 1);
	for (std::size_t At = Text.find("  "); At != std::string::npos; At = Text.find("  "))
		Text.erase(At, 1);
}

// FUN_00552ef0: the first Word in Text replaced by one space (Space) or taken out; false when there is none.
bool TakeWord(std::string &Text, std::string_view Word, bool Space)
{
	const std::size_t At = Text.find(Word);
	if (At == std::string::npos)
		return false;
	if (Space)
		Text.replace(At, Word.size(), 1, ' ');
	else
		Text.erase(At, Word.size());
	return true;
}

// The table's words (upper case) taken out of Text, each found one's bit set in the mask that is returned.
std::uint32_t TakeWords(std::string &Text, const std::array<std::string_view, 30> &Words)
{
	std::uint32_t Mask = 0;
	for (std::size_t i = 1; i < Words.size(); i++) {
		std::string Word(Words[i]);
		Upper(Word);
		if (TakeWord(Text, Word, false))
			Mask |= 1U << i;
	}
	return Mask;
}

// snprintf(Name, 10, "%s", Text) into the zeroed 10 bytes, of which the 9 first are written.
std::array<char, 9> FirstNine(const std::string &Text)
{
	std::array<char, 9> Name{};
	std::memcpy(Name.data(), Text.data(), Text.size() < Name.size() ? Text.size() : Name.size());
	return Name;
}

// FUN_00553810: the processor's name (upper case) without its marks, the words of ProcessorWords (Mask) and spaces.
std::array<char, 9> ProcessorName(std::string Text, std::uint32_t &Mask)
{
	Trim(Text);
	while (TakeWord(Text, "(R)", true)) {
	}
	while (TakeWord(Text, "(TM)", true)) {
	}
	TakeWord(Text, "PROCESSOR", true);
	TakeWord(Text, "CPU", true);
	for (const std::string_view Word : {std::string_view("DUAL-CORE"), std::string_view("QUAD-CORE")}) {
		const std::size_t At = Text.find(Word);
		if (At != std::string::npos)
			Text[At + 4] = ' ';
	}
	Trim(Text);
	Mask = TakeWords(Text, ProcessorWords);
	Trim(Text);
	return FirstNine(Text);
}

// FUN_00553c50's part: the display adapter's name (upper case) without "CORPORATION", the words of AdapterWords (Mask)
// and spaces.
std::array<char, 9> AdapterName(std::string Text, std::uint32_t &Mask)
{
	Upper(Text);
	TakeWord(Text, "CORPORATION", true);
	Mask = TakeWords(Text, AdapterWords);
	Trim(Text);
	return FirstNine(Text);
}

// FUN_00551de0: the vendor's number from cpuid's vendor text.
int ProcessorVendor(std::string_view Vendor)
{
	if (Vendor == "GenuineIntel")
		return 3;
	if (Vendor == "AMDisbetter!" || Vendor == "AMD ISBETTER" || Vendor == "AuthenticAMD")
		return 4;
	if (Vendor == "UMC UMC UMC ")
		return 7;
	if (Vendor == "CyrixInstead")
		return 5;
	if (Vendor == "NexGenDriven")
		return 8;
	if (Vendor == "CentaurHauls")
		return 9;
	if (Vendor == "RiseRiseRise")
		return 10;
	if (Vendor == "GenuineTMx86" || Vendor == "TransmetaCPU")
		return 6;
	if (Vendor == "Geode By NSC")
		return 11;
	if (Vendor == "SiS SiS SiS ")
		return 12;
	if (Vendor == "VIA VIA VIA ")
		return 13;
	return 2;
}

// FUN_00551f50: the processor's number from its vendor, family, extended family, model, extended model, AMD's package
// type (cpuid 0x80000001's EBX bits 28 to 31) and its cores less one (cpuid 0x80000008's ECX bits 0 to 7).
int ProcessorModel(int Vendor, int Family, int ExtendedFamily, int Model, int ExtendedModel, int PackageType, int Cores)
{
	switch (Vendor) {
	case 3:
		switch (Family) {
		case 0: return ExtendedFamily == 2 ? (Model != 0 ? 5 : 3) : 6;
		case 3: return 7;
		case 4:
			switch (Model) {
			case 0: return 0x08;
			case 1: return 0x09;
			case 2: return 0x0a;
			case 3: return 0x0b;
			case 4: return 0x0c;
			case 5: return 0x0d;
			case 7: return 0x0e;
			case 8: return 0x0f;
			case 9: return 0x10;
			default: return 0x11;
			}
		case 5:
			switch (Model) {
			case 0: return 0x12;
			case 1: return 0x13;
			case 2: return 0x14;
			case 3: return 0x15;
			case 4: return 0x16;
			case 7: return 0x17;
			case 8: return 0x18;
			default: return 0x19;
			}
		case 6:
			if (ExtendedModel == 0) {
				switch (Model) {
				case 0: return 0x1a;
				case 1: return 0x1b;
				case 3: return 0x1c;
				case 5: return 0x1d;
				case 6: return 0x1e;
				case 7: return 0x1f;
				case 8: return 0x20;
				case 9: return 0x23;
				case 10: return 0x21;
				case 11: return 0x22;
				case 13: return 0x24;
				case 14: return 0x25;
				case 15: return 0x26;
				default: return 0x27;
				}
			}
			if (ExtendedModel != 1)
				return 0x2d;
			if (Model == 6)
				return 0x28;
			if (Model == 7)
				return 0x29;
			if (Model == 12)
				return Cores > 2 ? 0x2b : 0x2a;
			return 0x2c;
		case 7: return Model != 0 ? 0x2f : 0x2e;
		case 15:
			if (ExtendedFamily == 0) {
				switch (Model) {
				case 0: return 0x30;
				case 1: return 0x31;
				case 2: return 0x32;
				case 3: return 0x33;
				case 4: return 0x34;
				case 6: return 0x35;
				default: return 0x36;
				}
			}
			if (ExtendedFamily != 1)
				return 0x3b;
			if (Model == 0)
				return 0x37;
			if (Model == 1)
				return 0x38;
			if (Model == 2)
				return 0x39;
			return 0x3a;
		default: return 0x3c;
		}
	case 4:
		switch (Family) {
		case 4:
			switch (Model) {
			case 3: return 0x3d;
			case 7: return 0x3e;
			case 8: return 0x3f;
			case 9: return 0x40;
			case 10: return 0x41;
			case 14: return 0x42;
			case 15: return 0x43;
			default: return 0x44;
			}
		case 5:
			switch (Model) {
			case 0: return 0x45;
			case 1: return 0x46;
			case 2: return 0x47;
			case 3: return 0x48;
			case 6: return 0x49;
			case 7: return 0x4a;
			case 8: return 0x4b;
			case 9: return 0x4c;
			case 13: return 0x4d;
			default: return 0x4e;
			}
		case 6:
			switch (Model) {
			case 1: return 0x4f;
			case 2: return 0x50;
			case 3: return 0x51;
			case 4: return 0x52;
			case 6: return 0x53;
			case 7: return 0x54;
			case 8: return 0x55;
			case 10: return 0x56;
			default: return 0x57;
			}
		case 15:
			if (ExtendedFamily == 0)
				return 0x58 + (Model & 3);
			if (ExtendedFamily != 1)
				return 0x60;
			if (PackageType == 0)
				return 0x5d;
			if (PackageType == 1)
				return 0x5e;
			return 0x5f;
		default: return 0x61;
		}
	case 5:
		if (Family == 4) {
			if (Model == 4)
				return 0x62;
			return Model != 9 ? 0x64 : 0x63;
		}
		if (Family == 5) {
			if (Model == 2)
				return 0x65;
			if (Model == 4)
				return 0x66;
			return 0x67;
		}
		if (Family != 6)
			return 0x70;
		switch (Model) {
		case 0: return 0x68;
		case 5: return 0x69;
		case 6: return 0x6a;
		case 7: return 0x6b;
		case 8: return 0x6c;
		case 9: return 0x6d;
		case 10: return 0x6e;
		default: return 0x6f;
		}
	case 6:
		if (Family == 5)
			return Model != 4 ? 0x72 : 0x71;
		if (Family != 15)
			return 0x77;
		if (ExtendedFamily != 0)
			return 0x76;
		if (Model == 2)
			return 0x73;
		if (Model == 3)
			return 0x74;
		return 0x75;
	case 7: return 0x78;
	case 8: return 0x79;
	case 9: return 0x7a;
	case 10: return 0x7b;
	case 11: return 0x7c;
	case 12: return 0x7d;
	case 13: return 0x7e;
	default: return 2;
	}
}

// The processor's facts of FUN_00553520, FUN_00553810 and FUN_00552760's measured clock.
struct TProcessor {
	int Vendor = 2;
	int Model = 2;
	std::uint32_t Mask = 0;
	std::array<char, 9> Name{};
	int MeasuredMHz = 0;
};

#if defined(PATELLA_SYSTEM_INFORMATION_X86)
// cpuid's EAX, EBX, ECX and EDX.
std::array<std::uint32_t, 4> Cpuid(std::uint32_t Leaf)
{
#if defined(_MSC_VER)
	std::array<int, 4> Registers{};
	__cpuid(Registers.data(), static_cast<int>(Leaf));
	return {static_cast<std::uint32_t>(Registers[0]), static_cast<std::uint32_t>(Registers[1]),
		static_cast<std::uint32_t>(Registers[2]), static_cast<std::uint32_t>(Registers[3])};
#else
	unsigned int a = 0, b = 0, c = 0, d = 0;
	__cpuid(Leaf, a, b, c, d);
	return {a, b, c, d};
#endif
}

void AppendRegister(std::string &Text, std::uint32_t Value)
{
	for (int i = 0; i < 4; i++)
		Text.push_back(static_cast<char>((Value >> (8 * i)) & 0xff));
}

TProcessor ReadProcessor()
{
	TProcessor Processor;
	const std::array<std::uint32_t, 4> Basic = Cpuid(0);
	std::string Vendor;
	AppendRegister(Vendor, Basic[1]);
	AppendRegister(Vendor, Basic[3]);
	AppendRegister(Vendor, Basic[2]);
	// Tibia.exe read the leaves without asking for the highest one; a processor without them has no name.
	const std::uint32_t Extended = Cpuid(0x80000000)[0];
	std::string Brand;
	if (Extended >= 0x80000004) {
		for (std::uint32_t Leaf = 0x80000002; Leaf <= 0x80000004; Leaf++)
			for (const std::uint32_t Value : Cpuid(Leaf))
				AppendRegister(Brand, Value);
		Brand.resize(std::strlen(Brand.c_str()));
	}
	const std::uint32_t Version = Cpuid(1)[0];
	const std::uint32_t CoreCount = Extended >= 0x80000008 ? Cpuid(0x80000008)[2] : 0;
	const std::uint32_t BrandId = Extended > 0x7fffffff ? Cpuid(0x80000001)[1] : 0;
	Processor.Vendor = ProcessorVendor(Vendor);
	Upper(Brand);
	Processor.Model = ProcessorModel(Processor.Vendor, static_cast<int>((Version >> 8) & 0xf),
		static_cast<int>((Version >> 20) & 0xff), static_cast<int>((Version >> 4) & 0xf),
		static_cast<int>((Version >> 16) & 0xf), static_cast<int>(BrandId >> 28), static_cast<int>(CoreCount & 0xff));
	Processor.Name = ProcessorName(Brand, Processor.Mask);
	// FUN_00552760's second value: the time stamp counter's ticks over a fifth of a second, times 5 / 1000000.
	const auto End = std::chrono::steady_clock::now() + std::chrono::milliseconds(200);
	const std::uint64_t Start = __rdtsc();
	std::this_thread::sleep_until(End);
	while (std::chrono::steady_clock::now() < End) {
	}
	const std::uint64_t Ticks = __rdtsc() - Start;
	Processor.MeasuredMHz = static_cast<int>(static_cast<double>(Ticks) * static_cast<double>(5e-6F));
	return Processor;
}
#else
TProcessor ReadProcessor()
{
	return {};
}
#endif

// FUN_00552fd0's writers: a byte or a word outside its range is written as 0 (FUN_005515a0, FUN_005515c0).
class TWriter {
public:
	explicit TWriter(std::array<std::uint8_t, SYSTEM_INFORMATION_SIZE> &OutRef) : Out(OutRef) {}

	void Byte(std::int64_t Value) { Out[Position++] = static_cast<std::uint8_t>(Value < 0 || Value > 0xff ? 0 : Value); }
	void Word(std::int64_t Value)
	{
		const std::int64_t Fitting = Value < 0 || Value > 0xffff ? 0 : Value;
		Out[Position++] = static_cast<std::uint8_t>(Fitting & 0xff);
		Out[Position++] = static_cast<std::uint8_t>(Fitting >> 8);
	}
	void Quad(std::uint32_t Value)
	{
		for (int i = 0; i < 4; i++)
			Out[Position++] = static_cast<std::uint8_t>((Value >> (8 * i)) & 0xff);
	}
	template <std::size_t N>
	void Bytes(const std::array<char, N> &Text)
	{
		for (const char Character : Text)
			Out[Position++] = static_cast<std::uint8_t>(Character);
	}
	[[nodiscard]] std::size_t Written() const { return Position; }

private:
	std::array<std::uint8_t, SYSTEM_INFORMATION_SIZE> &Out;
	std::size_t Position = 0;
};

std::array<std::uint8_t, SYSTEM_INFORMATION_SIZE> Gather()
{
	const TSystemFacts Facts = ReadSystemFacts();
	const TProcessor Processor = ReadProcessor();
	std::uint32_t AdapterMask = 0;
	const std::array<char, 9> Adapter = AdapterName(Facts.Adapter, AdapterMask);
	std::array<std::uint8_t, SYSTEM_INFORMATION_SIZE> Information{};
	TWriter Writer(Information);
	Writer.Byte(Facts.OperatingSystem);
	Writer.Bytes(Facts.Country);
	Writer.Word(Facts.MemoryMB);
	Writer.Byte(Processor.Vendor);
	Writer.Byte(Processor.Model);
	Writer.Quad(Processor.Mask);
	Writer.Bytes(Processor.Name);
	Writer.Byte((Facts.NumaNodes & 0xf) * 0x10 + (Facts.Packages & 0xf));
	Writer.Byte((Facts.Cores & 0xf) * 0x10 + (Facts.LogicalProcessors & 0xf));
	Writer.Word(Facts.NominalMHz);
	Writer.Word(Processor.MeasuredMHz);
	Writer.Quad(AdapterMask);
	Writer.Bytes(Adapter);
	Writer.Word(Facts.VideoMemoryMB);
	Writer.Word(Facts.Width);
	Writer.Word(Facts.Height);
	Writer.Byte(Facts.Frequency);
	static_cast<void>(Writer.Written()); // 47, "position in byte array not matching to byte array size"
	return Information;
}

} // namespace

const std::array<std::uint8_t, SYSTEM_INFORMATION_SIZE> &SystemInformation()
{
	static const std::array<std::uint8_t, SYSTEM_INFORMATION_SIZE> Information = Gather();
	return Information;
}

} // namespace patella::platform

// Objects.cpp: the properties of objects, outfits, effects and missiles from Tibia.dat, one array<TProperties> each,
// and their accessors.

#include "Objects.h"
#include "ObjectTable.h"
#include "BuildConfig.h"
#include "ClientVersion.h"
#include "Help.h" // HELP_NONE
#include "Script.h"
#include "Status.h" // Interaction
#include "sysinc.h"
#include "platform/FileSystem.h"
#include "platform/Platform.h"
#include "Container.h"
#include "common.h"
#include <algorithm>
#include <memory>
#include <utility>

// The data is TObjectTypes' (Objects.h).

namespace {

inline bool GetEntryFlag(TProperties &Entry, int Flag)
{
	return (FlagByte(Entry, Flag) & (1 << (Flag % 8))) != 0;
}

// --- Entry accessors -------------------------------------------------------

int GetEntryWaypoints(TProperties &Entry)
{
	PATELLA_ASSERT_VALUES(GetEntryFlag(Entry,BANK), *reinterpret_cast<const int*>(Entry.Flags));
	return Entry.Waypoints;
}

int GetEntryBrightness(TProperties &Entry)
{
	PATELLA_ASSERT(GetEntryFlag(Entry,LIGHT));
	return Entry.Brightness;
}

int GetEntryLightColor(TProperties &Entry)
{
	PATELLA_ASSERT(GetEntryFlag(Entry,LIGHT));
	return Entry.LightColor;
}

int GetEntryShiftX(TProperties &Entry)
{
	PATELLA_ASSERT(GetEntryFlag(Entry,SHIFT));
	return Entry.ShiftX;
}

int GetEntryShiftY(TProperties &Entry)
{
	PATELLA_ASSERT(GetEntryFlag(Entry,SHIFT));
	return Entry.ShiftY;
}

int GetEntryElevation(TProperties &Entry)
{
	PATELLA_ASSERT(GetEntryFlag(Entry,HEIGHT));
	return Entry.Elevation;
}

int GetEntryAutomapColor(TProperties &Entry)
{
	PATELLA_ASSERT(GetEntryFlag(Entry,AUTOMAP));
	return Entry.AutomapColor;
}

int GetEntryLensHelp(TProperties &Entry)
{
	PATELLA_ASSERT(GetEntryFlag(Entry,LENSHELP));
	return Entry.LensHelp;
}

int GetEntrySpriteNumber(TProperties &Entry, int X, int Y, int Layer, int PatternX, int PatternY,
	int PatternZ, int Phase)
{
	PATELLA_ASSERT_VALUES(In(X,1,Entry.Width), X, Entry.Width);
	PATELLA_ASSERT_VALUES(In(Y,1,Entry.Height), Y, Entry.Height);
	PATELLA_ASSERT_VALUES(In(Layer,1,Entry.Layers), Layer, Entry.Layers);
	PATELLA_ASSERT_VALUES(In(PatternX,1,Entry.PatternWidth), PatternX, Entry.PatternWidth);
	PATELLA_ASSERT_VALUES(In(PatternY,1,Entry.PatternHeight), PatternY, Entry.PatternHeight);
	PATELLA_ASSERT_VALUES(In(PatternZ,1,Entry.PatternDepth), PatternZ, Entry.PatternDepth);
	PATELLA_ASSERT_VALUES(In(Phase,1,Entry.Phases), Phase, Entry.Phases);
	return Entry.Sprites[((((((Phase - 1) * Entry.PatternDepth + PatternZ - 1) * Entry.PatternHeight
								+ PatternY - 1)
								   * Entry.PatternWidth
							   + PatternX - 1)
								  * Entry.Layers
							  + Layer - 1)
								 * Entry.Height
							 + Y - 1)
			* Entry.Width
		+ X - 1];
}

} // namespace

// --- Object types ------------------------------------------------------------

// Patella-Plus, not in the original: whether the loaded Tibia.dat has the object, for numbers from Patella.ini (8.00's
// hotkey objects).
bool patella::TObjectTypes::IsObjectType(int Type) const
{
	return ObjectProperties != nullptr && In(Type, ObjectProperties->low(), ObjectProperties->high());
}

bool patella::TObjectTypes::GetObjectFlag(int Type, int Flag) const
{
	if (Type == CREATURE)
		return Flag == UNPASS;
	PATELLA_ASSERT_VALUES(In(Type,ObjectProperties->low(),ObjectProperties->high()), Type, ObjectProperties->high());
	return GetEntryFlag((*ObjectProperties)(Type), Flag);
}

// Patella-Plus: bit 31 is 8.00's CHARGES in an 8.00 Tibia.dat, 8.60's LOOKTHROUGH in an 8.60 one (Objects.h).
bool patella::TObjectTypes::GetObjectCharges(int Type) const
{
	return patella::HasChargesFlag(LoadedVersion) && GetObjectFlag(Type, CHARGES);
}

bool patella::TObjectTypes::GetObjectLookThrough(int Type) const
{
	return patella::HasLookThroughFlag(LoadedVersion) && GetObjectFlag(Type, LOOKTHROUGH);
}

int patella::TObjectTypes::GetObjectWaypoints(int Type) const
{
	return GetEntryWaypoints((*ObjectProperties)(Type));
}

int patella::TObjectTypes::GetObjectBrightness(int Type) const
{
	return GetEntryBrightness((*ObjectProperties)(Type));
}

int patella::TObjectTypes::GetObjectLightColor(int Type) const
{
	return GetEntryLightColor((*ObjectProperties)(Type));
}

int patella::TObjectTypes::GetObjectShiftX(int Type) const
{
	return GetEntryShiftX((*ObjectProperties)(Type));
}

int patella::TObjectTypes::GetObjectShiftY(int Type) const
{
	return GetEntryShiftY((*ObjectProperties)(Type));
}

int patella::TObjectTypes::GetObjectElevation(int Type) const
{
	return GetEntryElevation((*ObjectProperties)(Type));
}

int patella::TObjectTypes::GetObjectAutomapColor(int Type) const
{
	return GetEntryAutomapColor((*ObjectProperties)(Type));
}

int patella::TObjectTypes::GetObjectLensHelp(int Type) const
{
	return GetEntryLensHelp((*ObjectProperties)(Type));
}

int patella::TObjectTypes::GetObjectWidth(int Type) const
{
	return (*ObjectProperties)(Type).Width;
}

int patella::TObjectTypes::GetObjectHeight(int Type) const
{
	return (*ObjectProperties)(Type).Height;
}

int patella::TObjectTypes::GetObjectExactSize(int Type) const
{
	return (*ObjectProperties)(Type).ExactSize;
}

int patella::TObjectTypes::GetObjectLayers(int Type) const
{
	return (*ObjectProperties)(Type).Layers;
}

int patella::TObjectTypes::GetObjectPatternWidth(int Type) const
{
	return (*ObjectProperties)(Type).PatternWidth;
}

int patella::TObjectTypes::GetObjectPatternHeight(int Type) const
{
	return (*ObjectProperties)(Type).PatternHeight;
}

int patella::TObjectTypes::GetObjectPatternDepth(int Type) const
{
	return (*ObjectProperties)(Type).PatternDepth;
}

int patella::TObjectTypes::GetObjectPhases(int Type) const
{
	return (*ObjectProperties)(Type).Phases;
}

// Patella-Plus: the phase (from 1) of an entry with 10.98's times at Time, as the original's animations that play in step: the time
// modulo the length of all phases (Tibia.exe 10.98 FUN_00411810). To and fro: up and back down without the ends twice. One that
// plays a number of times is at its last.
int patella::TObjectTypes::PhaseAt(const TProperties &Entry, int Time) const
{
	if (Entry.Phases <= 1)
		return 1;
	const int *const Times = &PhaseTimes[static_cast<std::size_t>(Entry.FirstTime) - 1];
	if (Entry.Loops > 0)
		return Entry.Phases;
	const int Steps = Entry.Loops < 0 ? 2 * Entry.Phases - 2 : Entry.Phases;
	const auto PhaseOf = [&](int Step) { return Step < Entry.Phases ? Step : 2 * Entry.Phases - 2 - Step; };
	int Length = 0;
	for (int Step = 0; Step < Steps; Step++)
		Length += Times[PhaseOf(Step)];
	if (Length <= 0)
		return 1;
	int Rest = static_cast<int>(static_cast<unsigned>(Time) % static_cast<unsigned>(Length));
	for (int Step = 0; Step < Steps; Step++) {
		Rest -= Times[PhaseOf(Step)];
		if (Rest < 0)
			return PhaseOf(Step) + 1;
	}
	return 1;
}

int patella::TObjectTypes::GetObjectPhase(int Type, int Place) const
{
	const TProperties &Entry = (*ObjectProperties)(Type);
	if (Entry.FirstTime == 0)
		return Interaction().GetActionNumber() / 5 % PATELLA_DIVISOR(Entry.Phases) + 1;
	return PhaseAt(Entry, GetMilliseconds() + (Entry.IsAsync ? Place * 377 : 0));
}

int patella::TObjectTypes::GetObjectSpriteNumber(int Type, int X, int Y, int Layer, int PatternX, int PatternY, int PatternZ,
	int Phase) const
{
	return GetEntrySpriteNumber((*ObjectProperties)(Type), X, Y, Layer, PatternX, PatternY, PatternZ,
		Phase);
}

// --- Outfits -----------------------------------------------------------------

// Unlike GetObjectFlag, no range check.
bool patella::TObjectTypes::GetOutfitFlag(int Number, int Flag) const
{
	return GetEntryFlag((*OutfitProperties)(Number), Flag);
}

int patella::TObjectTypes::GetOutfitBrightness(int Number) const
{
	return GetEntryBrightness((*OutfitProperties)(Number));
}

int patella::TObjectTypes::GetOutfitLightColor(int Number) const
{
	return GetEntryLightColor((*OutfitProperties)(Number));
}

int patella::TObjectTypes::GetOutfitShiftX(int Number) const
{
	return GetEntryShiftX((*OutfitProperties)(Number));
}

int patella::TObjectTypes::GetOutfitShiftY(int Number) const
{
	return GetEntryShiftY((*OutfitProperties)(Number));
}

int patella::TObjectTypes::GetOutfitWidth(int Number) const
{
	return (*OutfitProperties)(Number).Width;
}

// Comes before the height, unlike the object accessors.
int patella::TObjectTypes::GetOutfitExactSize(int Number) const
{
	return (*OutfitProperties)(Number).ExactSize;
}

int patella::TObjectTypes::GetOutfitHeight(int Number) const
{
	return (*OutfitProperties)(Number).Height;
}

int patella::TObjectTypes::GetOutfitLayers(int Number) const
{
	return (*OutfitProperties)(Number).Layers;
}

int patella::TObjectTypes::GetOutfitPhases(int Number) const
{
	return (*OutfitProperties)(Number).Phases;
}

int patella::TObjectTypes::GetStandingOutfit(int Number) const
{
	return patella::HasFiles1098(LoadedVersion) && In(Number, 1, NumberOfOutfits) ? Number + NumberOfOutfits : Number;
}

bool patella::TObjectTypes::IsOutfit(int Number) const
{
	return In(Number, 1, NumberOfOutfits);
}

int patella::TObjectTypes::GetOutfitPhase(int Number) const
{
	const TProperties &Entry = (*OutfitProperties)(Number);
	if (Entry.FirstTime == 0)
		return Interaction().GetActionNumber() / 3 % PATELLA_DIVISOR(Entry.Phases) + 1;
	return PhaseAt(Entry, GetMilliseconds());
}

int patella::TObjectTypes::GetOutfitPatternDepth(int Number) const
{
	return (*OutfitProperties)(Number).PatternDepth;
}

int patella::TObjectTypes::GetOutfitSpriteNumber(int Number, int X, int Y, int Layer, int Direction, int Phase, int PatternY, int PatternZ) const
{
	return GetEntrySpriteNumber((*OutfitProperties)(Number), X, Y, Layer, Direction + 1, PatternY, PatternZ, Phase);
}

int patella::TObjectTypes::GetOutfitPatternWidth(int Number) const
{
	return (*OutfitProperties)(Number).PatternWidth;
}

int patella::TObjectTypes::GetOutfitPatternHeight(int Number) const
{
	return (*OutfitProperties)(Number).PatternHeight;
}

// --- Effects -----------------------------------------------------------------

bool patella::TObjectTypes::GetEffectFlag(int Number, int Flag) const
{
	return GetEntryFlag((*EffectProperties)(Number), Flag);
}

int patella::TObjectTypes::GetEffectBrightness(int Number) const
{
	return GetEntryBrightness((*EffectProperties)(Number));
}

int patella::TObjectTypes::GetEffectLightColor(int Number) const
{
	return GetEntryLightColor((*EffectProperties)(Number));
}

int patella::TObjectTypes::GetEffectWidth(int Number) const
{
	return (*EffectProperties)(Number).Width;
}

int patella::TObjectTypes::GetEffectHeight(int Number) const
{
	return (*EffectProperties)(Number).Height;
}

int patella::TObjectTypes::GetEffectLayers(int Number) const
{
	return (*EffectProperties)(Number).Layers;
}

int patella::TObjectTypes::GetEffectPhases(int Number) const
{
	return (*EffectProperties)(Number).Phases;
}

bool patella::TObjectTypes::HasEffectTimes(int Number) const
{
	return (*EffectProperties)(Number).FirstTime != 0;
}

int patella::TObjectTypes::GetEffectPhaseAt(int Number, int Age) const
{
	const TProperties &Entry = (*EffectProperties)(Number);
	PATELLA_ASSERT(Entry.FirstTime!=0);
	const int *const Times = &PhaseTimes[static_cast<std::size_t>(Entry.FirstTime) - 1];
	std::int64_t Length = 0;
	for (int Phase = 0; Phase < Entry.Phases; Phase++)
		Length += Times[Phase];
	if (Length <= 0 || Age / Length >= (std::max)(Entry.Loops, 1))
		return 0;
	std::int64_t Left = Age % Length;
	for (int Phase = 0; Phase < Entry.Phases; Phase++) {
		Left -= Times[Phase];
		if (Left < 0)
			return Phase + 1;
	}
	return 0;
}

int patella::TObjectTypes::GetEffectSpriteNumber(int Number, int X, int Y, int Layer, int Phase) const
{
	return GetEntrySpriteNumber((*EffectProperties)(Number), X, Y, Layer, 1, 1, 1, Phase);
}

// --- Missiles ----------------------------------------------------------------

bool patella::TObjectTypes::GetMissileFlag(int Number, int Flag) const
{
	return GetEntryFlag((*MissileProperties)(Number), Flag);
}

int patella::TObjectTypes::GetMissileBrightness(int Number) const
{
	return GetEntryBrightness((*MissileProperties)(Number));
}

int patella::TObjectTypes::GetMissileLightColor(int Number) const
{
	return GetEntryLightColor((*MissileProperties)(Number));
}

int patella::TObjectTypes::GetMissileWidth(int Number) const
{
	return (*MissileProperties)(Number).Width;
}

int patella::TObjectTypes::GetMissileHeight(int Number) const
{
	return (*MissileProperties)(Number).Height;
}

int patella::TObjectTypes::GetMissileLayers(int Number) const
{
	return (*MissileProperties)(Number).Layers;
}

// The 3x3 pattern holds the eight directions around its centre,
// clockwise from north (PatternX 2, PatternY 1). The default case
// cannot be reached; the binary returns 0 there.
int patella::TObjectTypes::GetMissileSpriteNumber(int Number, int X, int Y, int Layer, int Direction) const
{
	PATELLA_ASSERT_VALUES(In(Direction,0,7), Direction);
	const TProperties &Entry = (*MissileProperties)(Number);
	if (Entry.PatternWidth < 3 || Entry.PatternHeight < 3) // Patella-Plus: 10.98 has some with one picture for all directions
		Direction = 7;
	switch (Direction) {
	case 0:
		return GetEntrySpriteNumber((*MissileProperties)(Number), X, Y, Layer, 2, 1, 1, 1);
	case 1:
		return GetEntrySpriteNumber((*MissileProperties)(Number), X, Y, Layer, 3, 1, 1, 1);
	case 2:
		return GetEntrySpriteNumber((*MissileProperties)(Number), X, Y, Layer, 3, 2, 1, 1);
	case 3:
		return GetEntrySpriteNumber((*MissileProperties)(Number), X, Y, Layer, 3, 3, 1, 1);
	case 4:
		return GetEntrySpriteNumber((*MissileProperties)(Number), X, Y, Layer, 2, 3, 1, 1);
	case 5:
		return GetEntrySpriteNumber((*MissileProperties)(Number), X, Y, Layer, 1, 3, 1, 1);
	case 6:
		return GetEntrySpriteNumber((*MissileProperties)(Number), X, Y, Layer, 1, 2, 1, 1);
	case 7:
		return GetEntrySpriteNumber((*MissileProperties)(Number), X, Y, Layer, 1, 1, 1, 1);
	default: // the 0 below, as without it (bugprone-switch-missing-default-case)
		break;
	}
	return 0;
}

// --- Patterns ----------------------------------------------------------------

// Obj.Data is the count: 1, 2, 3, 4, then up to 9, 24, 49 and more in the second row. Both results wrap around the
// object's pattern size. A pattern size of 0 in Tibia.dat throws a TMyException (PATELLA_DIVISOR).
void patella::TObjectTypes::GetCumulativePattern(TObject &Obj, int *PatternX, int *PatternY) const
{
	PATELLA_ASSERT(GetObjectFlag(Obj,CUMULATIVE));
	const int Count = Obj.Data;
	if (Count < 2) {
		*PatternX = 0;
		*PatternY = 0;
	} else if (Count == 2) {
		*PatternX = 1;
		*PatternY = 0;
	} else if (Count == 3) {
		*PatternX = 2;
		*PatternY = 0;
	} else if (Count == 4) {
		*PatternX = 3;
		*PatternY = 0;
	} else {
		if (Count < 10)
			*PatternX = 0;
		else if (Count < 25)
			*PatternX = 1;
		else if (Count < 50)
			*PatternX = 2;
		else
			*PatternX = 3;
		*PatternY = 1;
	}
	*PatternX = *PatternX % PATELLA_DIVISOR(GetObjectPatternWidth(Obj.Type)) + 1;
	*PatternY = *PatternY % PATELLA_DIVISOR(GetObjectPatternHeight(Obj.Type)) + 1;
}

namespace {
// Patella-Plus: 8.00's liquids (Tibia.exe 8.00 FUN_004e9440): the server sends the liquid's type, the client draws its
// colour; 7.72's server sends the colour itself.
int LiquidColor800(int Liquid)
{
	switch (Liquid) {
	case 0: return 0;
	case 2:
	case 10: return 7;
	case 3:
	case 4:
	case 7:
	case 13:
	case 16:
	case 17: return 3;
	case 5:
	case 11: return 2;
	case 6: return 4;
	case 8:
	case 12:
	case 14: return 5;
	case 9:
	case 15: return 6;
	default: return 1;
	}
}
} // namespace

// Obj.Data is the liquid: four columns per row. A pattern size of 0 in Tibia.dat throws a TMyException
// (PATELLA_DIVISOR).
void patella::TObjectTypes::GetLiquidPattern(TObject &Obj, int *PatternX, int *PatternY) const
{
	PATELLA_ASSERT(GetObjectFlag(Obj,LIQUIDPOOL) || GetObjectFlag(Obj,LIQUIDCONTAINER));
	const int Color = patella::HasNewLiquids(LoadedVersion) ? LiquidColor800(Obj.Data) : Obj.Data;
	*PatternX = Color % 4 % PATELLA_DIVISOR(GetObjectPatternWidth(Obj.Type)) + 1;
	*PatternY = Color / 4 % PATELLA_DIVISOR(GetObjectPatternHeight(Obj.Type)) + 1;
}

// Obj.Data2 holds the wall flag the object hangs on (HOOKSOUTH or
// HOOKEAST); the second and third columns are used only when the object
// has them.
void patella::TObjectTypes::GetHangPattern(TObject &Obj, int *PatternX, int *PatternY) const
{
	PATELLA_ASSERT(GetObjectFlag(Obj,HANG));
	if (Obj.Data2 == HOOKSOUTH)
		*PatternX = (GetObjectPatternWidth(Obj.Type) >= 2) ? 2 : 1;
	else if (Obj.Data2 == HOOKEAST)
		*PatternX = (GetObjectPatternWidth(Obj.Type) >= 3) ? 3 : 1;
	else
		*PatternX = 1;
	*PatternY = 1;
}

// --- Loading -------------------------------------------------------------------

// Frees the four arrays and their sprite tables.
void patella::TObjectTypes::Release()
{
	if (ObjectProperties != nullptr) {
		for (int i = ObjectProperties->low(); i <= ObjectProperties->high(); i++)
			// NOLINTNEXTLINE(cppcoreguidelines-owning-memory): LoadProperties' sprite table
			delete[] (*ObjectProperties)(i).Sprites;
		ObjectProperties.reset();
		ObjectProperties = nullptr;
	}
	if (OutfitProperties != nullptr) {
		for (int i = OutfitProperties->low(); i <= OutfitProperties->high(); i++)
			// NOLINTNEXTLINE(cppcoreguidelines-owning-memory): LoadProperties' sprite table
			delete[] (*OutfitProperties)(i).Sprites;
		OutfitProperties.reset();
		OutfitProperties = nullptr;
	}
	if (EffectProperties != nullptr) {
		for (int i = EffectProperties->low(); i <= EffectProperties->high(); i++)
			// NOLINTNEXTLINE(cppcoreguidelines-owning-memory): LoadProperties' sprite table
			delete[] (*EffectProperties)(i).Sprites;
		EffectProperties.reset();
		EffectProperties = nullptr;
	}
	if (MissileProperties != nullptr) {
		for (int i = MissileProperties->low(); i <= MissileProperties->high(); i++)
			// NOLINTNEXTLINE(cppcoreguidelines-owning-memory): LoadProperties' sprite table
			delete[] (*MissileProperties)(i).Sprites;
		MissileProperties.reset();
		MissileProperties = nullptr;
	}
}

namespace {

// Patella-Plus, not in the original: the flag a byte of Tibia.dat stands for. 7.72's bytes are the flags; 8.00 put
// CHARGES at 8 and every flag from 8 on one higher, so its bytes above 8 are 7.72's one lower.
// 10.98 put a flag at 0x10 and every flag from there on one higher, up to LOOKTHROUGH; it and those above are NO_FLAG.
constexpr int NO_FLAG = -1;
int FlagOfByte(int Byte, int Version)
{
	if (patella::HasFiles1098(Version) && Byte >= 0x10)
		return In(Byte, 0x11, 0x20) ? Byte - 1 : NO_FLAG;
	if (!patella::HasChargesFlag(Version) || Byte < 8)
		return Byte;
	return Byte == 8 ? CHARGES : Byte - 1;
}

// Reads what follows a flag of 10.98 that has no use here: the clothes' slot, the default action; no data follows the others
// (10.98's 0x10 no animation while it moves, 0x24 and 0x25 wrap, 0x26 an effect on top, 0xfe usable). The market's entry goes to Wares:
// several objects may stand for one ware.
void SkipFlag1098(TReadBinaryFile &File, int Byte, std::vector<TMarketWare> &Wares)
{
	switch (Byte) {
	case 0x21:
	case 0x23:
		static_cast<void>(File.readWord());
		break;
	case 0x22: {
		TMarketWare Its{};
		Its.Category = File.readWord();
		Its.Ware = File.readWord();
		Its.Picture = File.readWord();
		const int Length = File.readWord();
		for (int i = 0; i < Length; i++)
			Its.Name += static_cast<char>(File.readByte());
		Its.Vocations = File.readWord();
		Its.Level = File.readWord();
		if (std::ranges::find(Wares, Its.Ware, &TMarketWare::Ware) == Wares.end())
			Wares.push_back(std::move(Its));
		break;
	}
	case 0x10:
	case 0x24:
	case 0x25:
	case 0x26:
	case 0xfe:
		break;
	default:
		TERROR1("unknown flag in an entry of Tibia.dat", Byte);
	}
}

} // namespace

// Reads an entry's flags with their values up to 0xff. Unknown flags are only recorded; a flag above 31 (not
// in Tibia.dat) sets a bit in the fields after Flags, up to offset 0x43, as
// in the original. The version (Patella-Plus) chooses the flags' numbering; 8.60
// refuses a flag above 31.
void patella::TObjectTypes::LoadProperties(TReadBinaryFile &File, TProperties &Entry)
{
	for (int i = 0; i < 4; i++)
		Entry.Flags[i] = 0;
	Entry.Waypoints = 0;
	Entry.MaxLength = 0;
	Entry.Brightness = 0;
	Entry.LightColor = 0;
	Entry.ShiftX = 0;
	Entry.ShiftY = 0;
	Entry.Elevation = 0;
	Entry.AutomapColor = 0;
	Entry.LensHelp = HELP_NONE;
	Entry.FirstTime = 0;
	Entry.Loops = 0;
	Entry.IsAsync = false;
	while (true) {
		const int Byte = File.readByte();
		if (Byte == 0xff)
			break;
		const int Flag = FlagOfByte(Byte, LoadedVersion);
		if (Flag == NO_FLAG) {
			SkipFlag1098(File, Byte, MarketWares);
			continue;
		}
		// Patella-Plus: 8.60 asserts "Flag < FLAGS" (32; Tibia.exe 8.60 FUN_00500830); 7.72 and 8.00 do not check.
		if (patella::HasLookThroughFlag(LoadedVersion) && Flag >= 32)
			TERROR1("unknown flag in an entry of Tibia.dat", Flag);
		FlagByte(Entry, Flag) |= (uint8)(1 << (Flag % 8));
		switch (Flag) {
		case BANK:
			Entry.Waypoints = File.readWord();
			break;
		case WRITE: // and WRITEONCE: the same read
		case WRITEONCE:
			Entry.MaxLength = File.readWord();
			break;
		case LIGHT:
			Entry.Brightness = File.readWord();
			Entry.LightColor = File.readWord();
			break;
		case SHIFT:
			Entry.ShiftX = File.readWord();
			Entry.ShiftY = File.readWord();
			break;
		case HEIGHT:
			Entry.Elevation = File.readWord();
			break;
		case AUTOMAP:
			Entry.AutomapColor = File.readWord();
			break;
		case LENSHELP:
			Entry.LensHelp = File.readWord();
			break;
		default: // nothing, as without it (bugprone-switch-missing-default-case)
			break;
		}
	}
}

// Reads an entry's sizes and sprite numbers; 10.98's times of its phases stand before the numbers.
void patella::TObjectTypes::LoadPictures(TReadBinaryFile &File, TProperties &Entry)
{
	Entry.Width = File.readByte();
	Entry.Height = File.readByte();
	if (Entry.Width > 1 || Entry.Height > 1)
		Entry.ExactSize = File.readByte();
	else
		Entry.ExactSize = 32;
	Entry.Layers = File.readByte();
	Entry.PatternWidth = File.readByte();
	Entry.PatternHeight = File.readByte();
	Entry.PatternDepth = File.readByte();
	Entry.Phases = File.readByte();
	if (patella::HasFiles1098(LoadedVersion) && Entry.Phases > 1) {
		Entry.IsAsync = File.readByte() == 0;
		Entry.Loops = static_cast<int>(File.readQuad());
		static_cast<void>(File.readByte()); // the first phase
		Entry.FirstTime = static_cast<int>(PhaseTimes.size()) + 1;
		for (int i = 0; i < Entry.Phases; i++) {
			PhaseTimes.push_back(static_cast<int>(File.readQuad())); // the shortest time; all but a few have the same for the longest
			static_cast<void>(File.readQuad());
		}
	}
	const long long Sprites = static_cast<long long>(Entry.Width) * Entry.Height * Entry.Layers * Entry.PatternWidth
		* Entry.PatternHeight * Entry.PatternDepth * Entry.Phases;
	// Patella-Plus: 8.00 refuses an entry of more than 0x4000 sprites (Tibia.exe 8.00 FUN_004eb010, "throw 4"); 7.72 does
	// not check.
	if (patella::HasSpriteLimit(LoadedVersion) && Sprites > 0x4000)
		TERROR1("too many sprites in an entry of Tibia.dat", Sprites);
	const int Count = static_cast<int>(Sprites);
	// NOLINTNEXTLINE(cppcoreguidelines-owning-memory): the entry's sprite table, deleted by TObjectTypes::Release
	Entry.Sprites = new uint32[Count];
	for (int i = 0; i < Count; i++)
		Entry.Sprites[i] = patella::HasFiles1098(LoadedVersion) ? static_cast<uint32>(File.readQuad()) : static_cast<uint32>(File.readWord());
}

// Patella-Plus: 10.98's outfit has one or two groups of pictures, 0 for standing and 1 for walking. The first table half gets the
// walking ones, the second (GetStandingOutfit) the standing ones; an outfit with one group has it for both.
void patella::TObjectTypes::LoadOutfit(TReadBinaryFile &File, int Number, int Outfits)
{
	TProperties &Walking = (*OutfitProperties)(Number);
	LoadProperties(File, Walking);
	if (!patella::HasFiles1098(LoadedVersion)) {
		LoadPictures(File, Walking);
		return;
	}
	TProperties &Standing = (*OutfitProperties)(Number + Outfits);
	Standing = Walking;
	Standing.Sprites = nullptr;
	Walking.Sprites = nullptr;
	const int Groups = File.readByte();
	for (int i = 0; i < Groups; i++) {
		const int Group = File.readByte();
		TProperties &Entry = Group == 0 ? Standing : Walking;
		if (!In(Group, 0, 1) || Entry.Sprites != nullptr)
			TERROR1("unknown group of pictures in an outfit of Tibia.dat", Group);
		LoadPictures(File, Entry);
	}
	if (Standing.Sprites == nullptr && Walking.Sprites == nullptr)
		TERROR1("an outfit of Tibia.dat has no pictures", Number);
	if (Standing.Sprites != nullptr && Walking.Sprites != nullptr)
		return;
	const TProperties &Source = Standing.Sprites != nullptr ? Standing : Walking;
	TProperties &Copy = Standing.Sprites != nullptr ? Walking : Standing;
	const int Count = Source.Width * Source.Height * Source.Layers * Source.PatternWidth * Source.PatternHeight * Source.PatternDepth * Source.Phases;
	Copy = Source;
	Copy.Sprites = nullptr;
	// NOLINTNEXTLINE(cppcoreguidelines-owning-memory): the entry's sprite table, deleted by TObjectTypes::Release
	Copy.Sprites = new uint32[Count];
	std::copy_n(Source.Sprites, Count, Copy.Sprites);
}

// Header: signature, then the highest object type (types start at 100)
// and the numbers of outfits, effects and missiles. The file is closed
// twice: by close() and by the destructor.
void patella::TObjectTypes::Load(const char *FileName, int Version)
{
	PATELLA_ASSERT(FileName!=nullptr);
	Release();
	IsNothing = false;
	LoadedVersion = Version;
	PhaseTimes.clear();
	MarketWares.clear();
	TReadBinaryFile File;
	File.open(FileName);
	DatSignature = File.readQuad();
	const int Objects = File.readWord();
	const int Outfits = File.readWord();
	const int Effects = File.readWord();
	const int Missiles = File.readWord();
	// A deliberate difference from the original: every entry's sprite table starts empty, each table's as soon as it is
	// allocated, so Release, after a file that ends before the last entry (or a count of 0, which the next
	// table's constructor refuses), deletes only the tables LoadProperties allocated. The original left the entries'
	// Sprites indeterminate and deleted them.
	const auto ClearSprites = [](array<TProperties> &Table) {
		for (int i = Table.low(); i <= Table.high(); i++)
			Table(i).Sprites = nullptr;
	};
	// NOLINTNEXTLINE(cppcoreguidelines-owning-memory): unique_ptr::reset, a template, is not among its owners
	ObjectProperties.reset(new array<TProperties>(100, Objects));
	ClearSprites(*ObjectProperties);
	// NOLINTNEXTLINE(cppcoreguidelines-owning-memory): unique_ptr::reset, a template, is not among its owners
	OutfitProperties.reset(new array<TProperties>(1, patella::HasFiles1098(Version) ? Outfits * 2 : Outfits));
	NumberOfOutfits = Outfits;
	ClearSprites(*OutfitProperties);
	// NOLINTNEXTLINE(cppcoreguidelines-owning-memory): unique_ptr::reset, a template, is not among its owners
	EffectProperties.reset(new array<TProperties>(1, Effects));
	ClearSprites(*EffectProperties);
	// NOLINTNEXTLINE(cppcoreguidelines-owning-memory): unique_ptr::reset, a template, is not among its owners
	MissileProperties.reset(new array<TProperties>(1, Missiles));
	ClearSprites(*MissileProperties);
	for (int i = 100; i <= Objects; i++) {
		LoadProperties(File, (*ObjectProperties)(i));
		LoadPictures(File, (*ObjectProperties)(i));
	}
	for (int i = 1; i <= Outfits; i++)
		LoadOutfit(File, i, Outfits);
	for (int i = 1; i <= Effects; i++) {
		LoadProperties(File, (*EffectProperties)(i));
		LoadPictures(File, (*EffectProperties)(i));
	}
	for (int i = 1; i <= Missiles; i++) {
		LoadProperties(File, (*MissileProperties)(i));
		LoadPictures(File, (*MissileProperties)(i));
	}
	File.close();
	if (patella::HasObjectTable(Version))
		LoadTable();
}

// Patella-Plus, not in the original: gives a Tibia.dat older than the server the server's objects. The table is the client's
// own (ObjectTable.h), or a file beside Tibia.dat: the signature of the Tibia.dat it is for, the server's highest object type, then for each type from 100: Tibia.dat's
// number, the server's Waypoints and the server's flags. The pictures and what belongs to them stay Tibia.dat's. The
// flags that say how the server reads and orders a field and how a creature walks (ServerFlags) must be the server's, or
// the client and the server disagree about the map.
void patella::TObjectTypes::LoadTable()
{
	constexpr auto Bit = [](int Flag) { return uint32{1} << Flag; };
	constexpr uint32 ServerFlags = Bit(BANK) | Bit(CLIP) | Bit(BOTTOM) | Bit(TOP) | Bit(CONTAINER) | Bit(CUMULATIVE) | Bit(FORCEUSE)
		| Bit(MULTIUSE) | Bit(LIQUIDCONTAINER) | Bit(LIQUIDPOOL) | Bit(UNPASS) | Bit(UNMOVE) | Bit(UNTHROW) | Bit(AVOID) | Bit(TAKE)
		| Bit(ROTATE);
	uint32 Signature = patella::OwnTableSignature;
	std::vector<patella::TTableObject> Rows;
	if (patella::platform::Platform().FileSystem.Exists(patella::buildconfig::ObjectTableFileName)) {
		TReadBinaryFile File;
		File.open(patella::buildconfig::ObjectTableFileName);
		Signature = static_cast<uint32>(File.readQuad());
		const int Last = File.readWord();
		for (int i = 100; i <= Last; i++) {
			const uint16 Number = File.readWord();
			const uint16 Waypoints = File.readWord();
			Rows.push_back({Number, Waypoints, static_cast<uint32>(File.readQuad())});
		}
	} else {
		const auto Own = patella::OwnObjectTable();
		Rows.assign(Own.begin(), Own.end());
	}
	if (Signature != DatSignature)
		TERROR("the object table is not for this Tibia.dat");
	const int Objects = static_cast<int>(Rows.size()) + 99;
	auto Table = std::make_unique<array<TProperties>>(100, Objects);
	for (int i = 100; i <= Objects; i++)
		(*Table)(i).Sprites = nullptr;
	try {
		for (int i = 100; i <= Objects; i++) {
			const auto [Number, Waypoints, Flags] = Rows[static_cast<std::size_t>(i) - 100];
			if (!In(Number, ObjectProperties->low(), ObjectProperties->high()))
				TERROR1("unknown object in the object table", Number);
			const TProperties &Source = (*ObjectProperties)(Number);
			TProperties &Entry = (*Table)(i);
			const int Count = Source.Width * Source.Height * Source.Layers * Source.PatternWidth * Source.PatternHeight
				* Source.PatternDepth * Source.Phases;
			Entry = Source;
			Entry.Sprites = nullptr;
			// NOLINTNEXTLINE(cppcoreguidelines-owning-memory): the entry's sprite table, deleted by TObjectTypes::Release
			Entry.Sprites = new uint32[Count];
			std::copy_n(Source.Sprites, Count, Entry.Sprites);
			Entry.Waypoints = Waypoints;
			for (int Flag = 0; Flag < 32; Flag++) {
				if ((ServerFlags & Bit(Flag)) == 0)
					continue;
				const uint8 Mask = static_cast<uint8>(1 << (Flag % 8));
				if ((Flags & Bit(Flag)) != 0)
					FlagByte(Entry, Flag) |= Mask;
				else
					FlagByte(Entry, Flag) &= static_cast<uint8>(~Mask);
			}
		}
	} catch (...) {
		for (int i = 100; i <= Objects; i++)
			delete[] (*Table)(i).Sprites; // NOLINT(cppcoreguidelines-owning-memory): the tables made above
		throw;
	}
	for (int i = ObjectProperties->low(); i <= ObjectProperties->high(); i++)
		delete[] (*ObjectProperties)(i).Sprites; // NOLINT(cppcoreguidelines-owning-memory): LoadProperties' sprite table
	ObjectProperties = std::move(Table);
}

// An exception while loading becomes PROGRAM_ERROR 1; InitControl then shuts
// down. Every exception is caught, not only a TMyException: LoadProperties'
// new[] of a size from Tibia.dat can throw std::bad_array_new_length or
// std::bad_alloc (TObjectTypes::Load throws no PROGRAM_ERROR).
void patella::TObjectTypes::Init(int Version)
{
	// Cleared, not freed, as the original does (release, not reset).
	static_cast<void>(ObjectProperties.release());  // NOLINT(bugprone-unused-return-value): the leak is the original's
	static_cast<void>(OutfitProperties.release());  // NOLINT(bugprone-unused-return-value): the leak is the original's
	static_cast<void>(EffectProperties.release());  // NOLINT(bugprone-unused-return-value): the leak is the original's
	static_cast<void>(MissileProperties.release()); // NOLINT(bugprone-unused-return-value): the leak is the original's
	try {
		Load(patella::buildconfig::DataFileName, Version);
	} catch (...) {
		throw TProgramError{PROGRAM_ERROR::OBJECTS_FILE};
	}
}

// Patella-Plus, not in the original: for a client without its files, which can't connect. One entry in each table, with a
// sprite that is nothing.
void patella::TObjectTypes::LoadNothing(int Version)
{
	Release();
	IsNothing = true;
	LoadedVersion = Version;
	DatSignature = 0;
	NumberOfOutfits = 0;
	PhaseTimes.clear();
	MarketWares.clear();
	const auto Fill = [](std::unique_ptr<array<TProperties>> &Table, int Number) {
		Table = std::make_unique<array<TProperties>>(Number, Number);
		TProperties &Entry = (*Table)(Number);
		Entry = {};
		Entry.Width = Entry.Height = Entry.Layers = Entry.PatternWidth = Entry.PatternHeight = Entry.PatternDepth = Entry.Phases = 1;
		Entry.ExactSize = 32;
		Entry.LensHelp = HELP_NONE;
		Entry.Sprites = new uint32[1]{}; // NOLINT(cppcoreguidelines-owning-memory): the entry's sprite table, deleted by TObjectTypes::Release
	};
	Fill(ObjectProperties, 100);
	Fill(OutfitProperties, 1);
	Fill(EffectProperties, 1);
	Fill(MissileProperties, 1);
}

void patella::TObjectTypes::Exit()
{
	Release();
}

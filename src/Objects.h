// Objects.h: the object, outfit, effect and missile properties read from
// Tibia.dat, and their accessors.

#pragma once

#include "common.h"
#include "Container.h"
#include "Script.h"
#include <cstddef>
#include <memory>
#include <string>
#include <vector>

// A reference to an object (passed by value); Data is the count where the object has one. The default constructor
// clears the object, written with default member initializers so that the type stays an aggregate. An object converts
// to its Type, as the original's does: MapWindow.cpp compares objects with numbers ("SrcObj!=0", "Obj!=CREATURE").
struct TObject {
	int Type = 0;
	int Data = 0;
	int Data2 = 0;
	operator int() const { return Type; }
};

// Object type of a creature on a map field ("SrcObj.Type!=CREATURE").
inline constexpr int CREATURE = 99;

// An object's position when it is not on the map, in the three coordinates of the Send functions and of the drag,
// trade and use objects: x is POSITION_NOT_ON_MAP, y an inventory slot (0: the first free one) or
// POSITION_CONTAINER_BASE plus the container number, and z the position in that container. As z,
// POSITION_PARENT_CONTAINER moves the object up to the container the y container is in. Enumerators for the reason
// in GUI.h.
enum : int { // NOLINT(cppcoreguidelines-use-enum-class): int constants
	POSITION_NOT_ON_MAP = 0xffff,
	POSITION_CONTAINER_BASE = 0x40,
	POSITION_PARENT_CONTAINER = 0xfe,
};

// The way a creature faces: TCreature::Direction and MoveDirection, the player's PlayerStepDirection (Creatures.h),
// the direction the server sends with a creature and with a refused step (TPlayerState::CancelWalk's NewDirection), and
// the Direction of GetOutfitSpriteNumber, which is the outfit's pattern column less one. Clockwise from north; the names
// are ours, from StartMovement, which turns a step's dx and dy into them (east or west for a diagonal step). The steps
// of a path have their own numbers, STEP_* in Map.h. Enumerators for the reason in GUI.h.
enum : int { // NOLINT(cppcoreguidelines-use-enum-class): int constants
	DIRECTION_NORTH = 0,
	DIRECTION_EAST = 1,
	DIRECTION_SOUTH = 2, // the outfit dialog's and DrawOutfit's
	DIRECTION_WEST = 3,
};

// Tibia.dat flags: the bit numbers in TProperties::Flags. The names of
// 1-20 follow CipSoft's game server (medium confidence); 22, 23, 26 and 27
// are ours (low).
enum : int {  // NOLINT(cppcoreguidelines-use-enum-class): int constants ("The other ten stay unscoped"), the flags' bit numbers
	BANK = 0, // ground; reads Waypoints
	CLIP = 1,
	BOTTOM = 2,
	TOP = 3,
	CONTAINER = 4,
	CUMULATIVE = 5, // stackable; the count chooses the pattern
	FORCEUSE = 6,
	MULTIUSE = 7,
	WRITE = 8,     // reads MaxLength
	WRITEONCE = 9, // reads MaxLength
	LIQUIDCONTAINER = 10,
	LIQUIDPOOL = 11,
	UNPASS = 12, // also true for creatures
	UNMOVE = 13,
	UNTHROW = 14,
	AVOID = 15,
	TAKE = 16,
	HANG = 17,
	HOOKSOUTH = 18,
	HOOKEAST = 19,
	ROTATE = 20,
	LIGHT = 21, // reads Brightness and LightColor
	DONTHIDE = 22,
	TRANSLUCENT = 23,
	SHIFT = 24,  // reads ShiftX and ShiftY
	HEIGHT = 25, // reads Elevation
	LYINGOBJECT = 26,
	ANIMATEALWAYS = 27,
	AUTOMAP = 28,  // reads AutomapColor
	LENSHELP = 29, // reads LensHelp
	FULLBANK = 30, // ours: a ground that covers the whole field; MapWindow.cpp hides the levels below
	// Patella-Plus: bit 31 means one flag or the other by the loaded Tibia.dat's version, so ask for it with
	// TObjectTypes::GetObjectCharges or GetObjectLookThrough, which check the version. CHARGES is 8.00's flag 8, a count
	// the object shows (a rune's charges); the item data byte carries it. Tibia.dat of 8.00 numbers the flags from 8 on
	// one higher than 7.72's (FlagOfByte in Objects.cpp). LOOKTHROUGH is 8.60's flag 31, no data: the object is never
	// the one looked at, and a click goes through its ground (8.60 numbers 0-30 as 7.72).
	CHARGES = 31,
	LOOKTHROUGH = 31,
};

// Patella-Plus: what 10.98's Tibia.dat says of an object that the Market trades.
struct TMarketWare {
	int Category; // 1 to 23
	int Ware;     // the object type that stands for it in the packets
	int Picture;  // the one that is shown
	std::string Name;
	int Vocations; // a bit each: 1 knight, 2 paladin, 3 sorcerer, 4 druid; 0 all
	int Level;
};

// One Tibia.dat entry; the same layout serves objects, outfits,
// effects and missiles.
struct TProperties {
	int Width;
	int Height;
	int ExactSize; // 32 unless Width or Height is above 1
	int Layers;
	int PatternWidth;
	int PatternHeight;
	int PatternDepth;
	int Phases;
	uint32 *Sprites;  // Width*Height*Layers*PatternWidth*PatternHeight*PatternDepth*Phases
	uint8 Flags[4];   // bit Flag%8 of Flags[Flag/8]; NOLINT(modernize-avoid-c-arrays): an assertion reads *(int*)Entry.Flags
	int Waypoints;    // BANK
	int MaxLength;    // WRITE and WRITEONCE
	int Brightness;   // LIGHT
	int LightColor;   // LIGHT
	int ShiftX;       // SHIFT
	int ShiftY;       // SHIFT
	int Elevation;    // HEIGHT
	int AutomapColor; // AUTOMAP
	int LensHelp;     // LENSHELP
	// Patella-Plus: 10.98's animation (0 without one): where its phases' milliseconds begin in TObjectTypes::PhaseTimes, less one,
	// and how often it plays: -1 to and fro, 0 for ever, else that many times.
	int FirstTime;
	int Loops;
	bool IsAsync; // each such object plays for itself
};

// The byte of Flag's bit, Flags[Flag / 8], for every flag up to 0xff as the original indexes it: a flag above 31 is a
// bit of the members after Flags (inside TProperties). Through the entry's bytes: Flags indexed past its four elements
// is undefined behaviour, which UBSan's bounds check reports.
inline uint8 &FlagByte(TProperties &Entry, int Flag)
{
	static_assert(offsetof(TProperties, Flags) + 0xff / 8 < sizeof(TProperties), "every flag's byte is in TProperties");
	return reinterpret_cast<uint8 *>(&Entry)[offsetof(TProperties, Flags) + static_cast<std::size_t>(Flag / 8)];
}
inline uint8 FlagByte(const TProperties &Entry, int Flag)
{
	return reinterpret_cast<const uint8 *>(&Entry)[offsetof(TProperties, Flags) + static_cast<std::size_t>(Flag / 8)];
}

namespace patella {

// Objects.cpp's data and functions: Tibia.dat's four tables, read once, then read-only, and the functions of the same
// names as members. TMapState owns it (MapState.h), first: TMap, TCreatures and TInventory read it. Of the data (every
// member starts empty) DatSignature and NoObject are public: Communication.cpp sends DatSignature and compares with
// NoObject, Inventory.cpp and Map.cpp return NoObject.
class TObjectTypes {
public:
	TObjectTypes() = default;
	TObjectTypes(const TObjectTypes &) = delete;
	TObjectTypes &operator=(const TObjectTypes &) = delete;
	TObjectTypes(TObjectTypes &&) = delete;
	TObjectTypes &operator=(TObjectTypes &&) = delete;
	~TObjectTypes() = default;

	// Object types. Type CREATURE has only UNPASS.
	[[nodiscard]] bool GetObjectFlag(int Type, int Flag) const;
	[[nodiscard]] bool IsObjectType(int Type) const; // Patella-Plus: whether Tibia.dat has the object
	[[nodiscard]] bool GetObjectFlag(const TObject &Obj, int Flag) const { return GetObjectFlag(Obj.Type, Flag); }
	[[nodiscard]] bool GetObjectCharges(int Type) const;     // Patella-Plus: 8.00's CHARGES (false for other dats)
	[[nodiscard]] bool GetObjectLookThrough(int Type) const; // Patella-Plus: 8.60's LOOKTHROUGH (false for other dats)
	[[nodiscard]] int GetObjectWaypoints(int Type) const;
	[[nodiscard]] int GetObjectBrightness(int Type) const;
	[[nodiscard]] int GetObjectLightColor(int Type) const;
	[[nodiscard]] int GetObjectShiftX(int Type) const;
	[[nodiscard]] int GetObjectShiftY(int Type) const;
	[[nodiscard]] int GetObjectElevation(int Type) const;
	[[nodiscard]] int GetObjectAutomapColor(int Type) const;
	[[nodiscard]] int GetObjectLensHelp(int Type) const;
	[[nodiscard]] int GetObjectWidth(int Type) const;
	[[nodiscard]] int GetObjectHeight(int Type) const;
	[[nodiscard]] int GetObjectExactSize(int Type) const;
	[[nodiscard]] int GetObjectLayers(int Type) const;
	[[nodiscard]] int GetObjectPatternWidth(int Type) const;
	[[nodiscard]] int GetObjectPatternHeight(int Type) const;
	[[nodiscard]] int GetObjectPatternDepth(int Type) const;
	[[nodiscard]] int GetObjectPhases(int Type) const;
	// Patella-Plus: the phase of an animated object now: each has half a second before 10.98, its own time since. Place: another number
	// for each object that should not play in step with the others.
	[[nodiscard]] int GetObjectPhase(int Type, int Place = 0) const;
	[[nodiscard]] int GetObjectSpriteNumber(int Type, int X, int Y, int Layer, int PatternX, int PatternY, int PatternZ,
		int Phase) const;

	// Outfits; Direction 0-3 selects the pattern column.
	// Patella-Plus: 10.98 has own pictures of an outfit that stands (their sizes too): as an outfit of the number this gives.
	[[nodiscard]] int GetStandingOutfit(int Number) const;
	[[nodiscard]] bool IsOutfit(int Number) const; // Patella-Plus: whether Tibia.dat has it
	// Patella-Plus: the phase of an outfit whose pictures move by the clock (10.98: all that are not walking).
	[[nodiscard]] int GetOutfitPhase(int Number) const;
	[[nodiscard]] bool GetOutfitFlag(int Number, int Flag) const;
	[[nodiscard]] int GetOutfitBrightness(int Number) const;
	[[nodiscard]] int GetOutfitLightColor(int Number) const;
	[[nodiscard]] int GetOutfitShiftX(int Number) const;
	[[nodiscard]] int GetOutfitShiftY(int Number) const;
	[[nodiscard]] int GetOutfitWidth(int Number) const;
	[[nodiscard]] int GetOutfitExactSize(int Number) const;
	[[nodiscard]] int GetOutfitHeight(int Number) const;
	[[nodiscard]] int GetOutfitLayers(int Number) const;
	[[nodiscard]] int GetOutfitPhases(int Number) const;
	// Patella-Plus: PatternY, the outfit's pattern row; rows 2 and 3 are 8.00's addons 1 and 2 (1 without them).
	[[nodiscard]] int GetOutfitSpriteNumber(int Number, int X, int Y, int Layer, int Direction, int Phase, int PatternY = 1, int PatternZ = 1) const;
	[[nodiscard]] int GetOutfitPatternHeight(int Number) const; // Patella-Plus
	[[nodiscard]] int GetOutfitPatternWidth(int Number) const;  // Patella-Plus: its directions
	[[nodiscard]] int GetOutfitPatternDepth(int Number) const;  // Patella-Plus: 2 with own pictures of a rider

	// Effects.
	[[nodiscard]] bool GetEffectFlag(int Number, int Flag) const;
	[[nodiscard]] int GetEffectBrightness(int Number) const;
	[[nodiscard]] int GetEffectLightColor(int Number) const;
	[[nodiscard]] int GetEffectWidth(int Number) const;
	[[nodiscard]] int GetEffectHeight(int Number) const;
	[[nodiscard]] int GetEffectLayers(int Number) const;
	[[nodiscard]] int GetEffectPhases(int Number) const;
	// Patella-Plus: the phase of an effect that old in milliseconds, 0 when it has ended (only 10.98 has times: HasEffectTimes).
	[[nodiscard]] int GetEffectPhaseAt(int Number, int Age) const;
	[[nodiscard]] bool HasEffectTimes(int Number) const;
	[[nodiscard]] int GetEffectSpriteNumber(int Number, int X, int Y, int Layer, int Phase) const;

	// Missiles; Direction 0-7 clockwise from north.
	[[nodiscard]] bool GetMissileFlag(int Number, int Flag) const;
	[[nodiscard]] int GetMissileBrightness(int Number) const;
	[[nodiscard]] int GetMissileLightColor(int Number) const;
	[[nodiscard]] int GetMissileWidth(int Number) const;
	[[nodiscard]] int GetMissileHeight(int Number) const;
	[[nodiscard]] int GetMissileLayers(int Number) const;
	[[nodiscard]] int GetMissileSpriteNumber(int Number, int X, int Y, int Layer, int Direction) const;

	// The pattern (1-based) that shows an object's count, liquid or wall side.
	void GetCumulativePattern(TObject &Obj, int *PatternX, int *PatternY) const;
	void GetLiquidPattern(TObject &Obj, int *PatternX, int *PatternY) const;
	void GetHangPattern(TObject &Obj, int *PatternX, int *PatternY) const;

	[[nodiscard]] const std::vector<TMarketWare> &GetMarketWares() const { return MarketWares; } // Patella-Plus: 10.98's, each ware once

	void Release();
	void Load(const char *FileName, int Version);
	void Init(int Version);
	void LoadNothing(int Version);                             // Patella-Plus: the version's files are missing
	[[nodiscard]] bool HasFiles() const { return !IsNothing; } // Patella-Plus: false after LoadNothing
	void Exit();

private:
	void LoadTable(); // Patella-Plus
	void LoadProperties(TReadBinaryFile &File, TProperties &Entry);
	void LoadPictures(TReadBinaryFile &File, TProperties &Entry);
	void LoadOutfit(TReadBinaryFile &File, int Number, int Outfits);
	[[nodiscard]] int PhaseAt(const TProperties &Entry, int Time) const;

	// The four tables own their arrays (std::unique_ptr; the entries' Sprites stay raw, freed by Release).
	std::unique_ptr<array<TProperties>> MissileProperties;
	std::unique_ptr<array<TProperties>> EffectProperties;
	std::unique_ptr<array<TProperties>> OutfitProperties;
	std::unique_ptr<array<TProperties>> ObjectProperties; // from 100
	std::vector<TMarketWare> MarketWares;                 // Patella-Plus
	std::vector<int> PhaseTimes;                          // Patella-Plus: of all animations of 10.98, each phase's milliseconds
	int NumberOfOutfits{};                                // Patella-Plus: OutfitProperties has twice as many where they stand apart
	bool IsNothing = false;                               // Patella-Plus

public:
	uint32 DatSignature{}; // sent at login
	int LoadedVersion{};   // Patella-Plus: the client version of the loaded Tibia.dat (Load's Version)
	TObject NoObject;      // never written
};

} // namespace patella

// The one client's object types (Client.cpp).
patella::TObjectTypes &ObjectTypes();

// Map.cpp: the map points and their objects, the effects, the automap and the path finder.

#include "Map.h"
#include "ClientVersion.h"
#include "Objects.h"
#include "Preferences.h"
#include "Utils.h"
#include "sysinc.h"
#include "AutomapLayer.h"
#include "Container.h"
#include "types/IndexedVector.h"
#include "MapPoint.h"
#include "common.h"
#include "compat/span.h"
#include "types/FixedString.h"
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <format>
#include <iterator>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

// The data is TMap's (Map.h).

// The initialisers of Fields, FieldNumber and AutomapBlocks are the members'.
patella::TMap::TMap(TObjectTypes &ObjectTypesRef, TMapConsole &ConsoleRef) : ObjectTypes(ObjectTypesRef), Console(ConsoleRef) {}

// --- Position --------------------------------------------------------------

void patella::TMap::SetPosition(int x, int y, int z)
{
	MapX = x;
	MapY = y;
	MapZ = z;
}

void patella::TMap::GetPosition(int *x, int *y, int *z) const
{
	*x = MapX;
	*y = MapY;
	*z = MapZ;
}

// The map level (rz) of the centre's floor: above ground all eight floors
// are on the map, below ground two above and two below.
int patella::TMap::GetLevel() const
{
	if (MapZ <= 7)
		return 7 - MapZ;
	return 2;
}

// Map coordinates to world coordinates; every floor above the centre's
// is shifted by one field to the north-west.
void patella::TMap::MapToWorld(int *x, int *y, int *z) const
{
	const int dz = *z - GetLevel();
	*x += MapX - 8 + dz;
	*y += MapY - 6 + dz;
	*z = MapZ - dz;
}

void patella::TMap::WorldToMap(int *x, int *y, int *z) const
{
	const int dz = MapZ - *z;
	*x += 8 - MapX - dz;
	*y += 6 - MapY - dz;
	*z = GetLevel() + dz;
}

// Color is a palette index. After SetAmbientLight(-1, ...) the next call
// takes effect at once instead of fading.
void patella::TMap::SetAmbientLight(int Brightness, int Color)
{
	const bool Immediately = AmbienteBrightness == -1;
	AmbienteBrightness = Brightness;
	AmbienteColor = TRGBColor(Color);
	if (Immediately) {
		AmbienteActualBrightness = Brightness;
		AmbienteActualColor = AmbienteColor;
	}
}

// One step of the fade toward the set light. Patella-Plus: none before the server's first light, which SetAmbientLight(-1, ...)
// waits for: the original fades down to -1 if that comes late, and ends with GetAmbientBrightness's assertion.
void patella::TMap::UpdateAmbientLight()
{
	if (AmbienteBrightness == -1)
		return;
	if (AmbienteActualBrightness < AmbienteBrightness)
		AmbienteActualBrightness++;
	if (AmbienteActualBrightness > AmbienteBrightness)
		AmbienteActualBrightness--;
	if (AmbienteActualColor.R < AmbienteColor.R)
		AmbienteActualColor.R++;
	if (AmbienteActualColor.R > AmbienteColor.R)
		AmbienteActualColor.R--;
	if (AmbienteActualColor.G < AmbienteColor.G)
		AmbienteActualColor.G++;
	if (AmbienteActualColor.G > AmbienteColor.G)
		AmbienteActualColor.G--;
	if (AmbienteActualColor.B < AmbienteColor.B)
		AmbienteActualColor.B++;
	if (AmbienteActualColor.B > AmbienteColor.B)
		AmbienteActualColor.B--;
}

TRGBColor patella::TMap::GetAmbientColor() const
{
	return AmbienteActualColor;
}

// --- Objects ---------------------------------------------------------------

// Starts an iteration over the objects of a point in drawing order; NoObject
// (Type 0) ends it.
TObject patella::TMap::GetFirstObject(int rx, int ry, int rz)
{
	PATELLA_ASSERT_VALUES(In(rx,0,MAPSIZE_X-1), rx);
	PATELLA_ASSERT_VALUES(In(ry,0,MAPSIZE_Y-1), ry);
	PATELLA_ASSERT_VALUES(In(rz,0,MAPSIZE_Z-1), rz);
	ObjectIteratorField = FieldNumber(rx, ry, rz);
	ObjectIteratorCount = 0;
	const TMapPoint &Point = Fields(ObjectIteratorField);
	if (PointObjectCount(Point) == 0)
		return ObjectTypes.NoObject;
	return PointObject(Point, Point.Order[0]);
}

TObject patella::TMap::GetNextObject()
{
	ObjectIteratorCount++;
	const TMapPoint &Point = Fields(ObjectIteratorField);
	if (ObjectIteratorCount >= PointObjectCount(Point))
		return ObjectTypes.NoObject;
	return PointObject(Point, Point.Order[ObjectIteratorCount]);
}

// The object at a stack position (0 is the bottom).
TObject patella::TMap::GetMapObject(int rx, int ry, int rz, int Position)
{
	PATELLA_ASSERT_VALUES(In(rx,0,MAPSIZE_X-1), rx);
	PATELLA_ASSERT_VALUES(In(ry,0,MAPSIZE_Y-1), ry);
	PATELLA_ASSERT_VALUES(In(rz,0,MAPSIZE_Z-1), rz);
	const TMapPoint &Point = Fields(FieldNumber(rx, ry, rz));
	PATELLA_ASSERT_VALUES(In(Position,0,OBJECTS_PER_POINT-1), Position);
	if (Position < PointObjectCount(Point))
		return PointObject(Point, Position);
	return ObjectTypes.NoObject;
}

// The lowest object that is no ground, border, bottom or top object and no
// creature, or the one below it when it cannot be moved.
TObject patella::TMap::GetTopMoveObject(int rx, int ry, int rz, int &Position)
{
	PATELLA_ASSERT_VALUES(In(rx,0,MAPSIZE_X-1), rx);
	PATELLA_ASSERT_VALUES(In(ry,0,MAPSIZE_Y-1), ry);
	PATELLA_ASSERT_VALUES(In(rz,0,MAPSIZE_Z-1), rz);
	const TMapPoint &Point = Fields(FieldNumber(rx, ry, rz));
	Position = 0;
	while (Position < PointObjectCount(Point) - 1) {
		const TObject &Obj = PointObject(Point, Position);
		if (!ObjectTypes.GetObjectFlag(Obj.Type, BANK) && !ObjectTypes.GetObjectFlag(Obj.Type, CLIP) && !ObjectTypes.GetObjectFlag(Obj.Type, BOTTOM)
			&& !ObjectTypes.GetObjectFlag(Obj.Type, TOP) && Obj.Type != CREATURE)
			break;
		Position++;
	}
	if (Position > 0 && ObjectTypes.GetObjectFlag(PointObject(Point, Position).Type, UNMOVE))
		Position--;
	return PointObject(Point, Position);
}

// The lowest object that is no ground, border, bottom or top object.
TObject patella::TMap::GetTopLookObject(int rx, int ry, int rz, int &Position)
{
	PATELLA_ASSERT_VALUES(In(rx,0,MAPSIZE_X-1), rx);
	PATELLA_ASSERT_VALUES(In(ry,0,MAPSIZE_Y-1), ry);
	PATELLA_ASSERT_VALUES(In(rz,0,MAPSIZE_Z-1), rz);
	const TMapPoint &Point = Fields(FieldNumber(rx, ry, rz));
	// Patella-Plus: 8.60 passes over a LOOKTHROUGH object above the lowest, keeping the object below it (Tibia.exe 8.60
	// FUN_004e06a0).
	if (patella::HasLookThroughFlag(ObjectTypes.LoadedVersion)) {
		Position = -1;
		for (int i = 0; i < PointObjectCount(Point); i++) {
			const TObject &Obj = PointObject(Point, i);
			if (Position != -1 && ObjectTypes.GetObjectLookThrough(Obj.Type))
				continue;
			Position = i;
			if (!ObjectTypes.GetObjectFlag(Obj.Type, BANK) && !ObjectTypes.GetObjectFlag(Obj.Type, CLIP)
				&& !ObjectTypes.GetObjectFlag(Obj.Type, BOTTOM) && !ObjectTypes.GetObjectFlag(Obj.Type, TOP))
				break;
		}
		if (Position == -1)
			Position = 0;
		return PointObject(Point, Position);
	}
	Position = 0;
	while (Position < PointObjectCount(Point) - 1) {
		const TObject &Obj = PointObject(Point, Position);
		if (!ObjectTypes.GetObjectFlag(Obj.Type, BANK) && !ObjectTypes.GetObjectFlag(Obj.Type, CLIP) && !ObjectTypes.GetObjectFlag(Obj.Type, BOTTOM)
			&& !ObjectTypes.GetObjectFlag(Obj.Type, TOP))
			break;
		Position++;
	}
	return PointObject(Point, Position);
}

// The first object with FORCEUSE, else the lowest object that is no
// ground, border, bottom or top object and no creature, stepping down over
// creatures and liquid pools.
TObject patella::TMap::GetTopUseObject(int rx, int ry, int rz, int &Position)
{
	PATELLA_ASSERT_VALUES(In(rx,0,MAPSIZE_X-1), rx);
	PATELLA_ASSERT_VALUES(In(ry,0,MAPSIZE_Y-1), ry);
	PATELLA_ASSERT_VALUES(In(rz,0,MAPSIZE_Z-1), rz);
	const TMapPoint &Point = Fields(FieldNumber(rx, ry, rz));
	Position = 0;
	while (Position < PointObjectCount(Point) - 1) {
		const TObject &Obj = PointObject(Point, Position);
		if (ObjectTypes.GetObjectFlag(Obj.Type, FORCEUSE))
			return Obj;
		if (!ObjectTypes.GetObjectFlag(Obj.Type, BANK) && !ObjectTypes.GetObjectFlag(Obj.Type, CLIP) && !ObjectTypes.GetObjectFlag(Obj.Type, BOTTOM)
			&& !ObjectTypes.GetObjectFlag(Obj.Type, TOP) && Obj.Type != CREATURE)
			break;
		Position++;
	}
	while (Position > 0
		&& (PointObject(Point, Position).Type == CREATURE || ObjectTypes.GetObjectFlag(PointObject(Point, Position).Type, LIQUIDPOOL)))
		Position--;
	return PointObject(Point, Position);
}

// Like GetTopUseObject, but creatures count and only one liquid pool is
// stepped over.
TObject patella::TMap::GetTopMultiUseObject(int rx, int ry, int rz, int &Position)
{
	PATELLA_ASSERT_VALUES(In(rx,0,MAPSIZE_X-1), rx);
	PATELLA_ASSERT_VALUES(In(ry,0,MAPSIZE_Y-1), ry);
	PATELLA_ASSERT_VALUES(In(rz,0,MAPSIZE_Z-1), rz);
	const TMapPoint &Point = Fields(FieldNumber(rx, ry, rz));
	Position = 0;
	while (Position < PointObjectCount(Point) - 1) {
		const TObject &Obj = PointObject(Point, Position);
		if (ObjectTypes.GetObjectFlag(Obj.Type, FORCEUSE))
			return Obj;
		if (!ObjectTypes.GetObjectFlag(Obj.Type, BANK) && !ObjectTypes.GetObjectFlag(Obj.Type, CLIP) && !ObjectTypes.GetObjectFlag(Obj.Type, BOTTOM)
			&& !ObjectTypes.GetObjectFlag(Obj.Type, TOP))
			break;
		Position++;
	}
	if (Position > 0 && ObjectTypes.GetObjectFlag(PointObject(Point, Position).Type, LIQUIDPOOL))
		Position--;
	return PointObject(Point, Position);
}

// Computes the drawing order (the ground, border and bottom objects from the
// bottom, then the rest from the top) and the side of a hanging object from
// the hook it hangs on.
void patella::TMap::SortObjects(int rx, int ry, int rz)
{
	PATELLA_ASSERT_VALUES(In(rx,0,MAPSIZE_X-1), rx);
	PATELLA_ASSERT_VALUES(In(ry,0,MAPSIZE_Y-1), ry);
	PATELLA_ASSERT_VALUES(In(rz,0,MAPSIZE_Z-1), rz);
	TMapPoint &Point = Fields(FieldNumber(rx, ry, rz));
	int n = 0;
	for (int i = 0; i < PointObjectCount(Point); i++) {
		if (!ObjectTypes.GetObjectFlag(PointObject(Point, i).Type, BANK) && !ObjectTypes.GetObjectFlag(PointObject(Point, i).Type, CLIP)
			&& !ObjectTypes.GetObjectFlag(PointObject(Point, i).Type, BOTTOM))
			break;
		Point.Order[n++] = i;
	}
	for (int i = PointObjectCount(Point) - 1; i >= 0 && n != PointObjectCount(Point); i--)
		Point.Order[n++] = i;
	TObject *Hanging = nullptr;
	const TObject *Hook = nullptr;
	for (int i = PointObjectCount(Point) - 1; i >= 0; i--) {
		TObject &Obj = Point.Objects[static_cast<std::size_t>(i)];
		if (ObjectTypes.GetObjectFlag(Obj.Type, HANG))
			Hanging = &Obj;
		if (ObjectTypes.GetObjectFlag(Obj.Type, HOOKSOUTH) || ObjectTypes.GetObjectFlag(Obj.Type, HOOKEAST))
			Hook = &Obj;
	}
	if (Hanging != nullptr && Hook != nullptr)
		Hanging->Data2 = ObjectTypes.GetObjectFlag(Hook->Type, HOOKSOUTH) ? HOOKSOUTH : HOOKEAST;
}

// Inserts an object at a stack position; on a full point the top object
// falls off.
void patella::TMap::InsertObject(int rx, int ry, int rz, int Position, TObject Obj)
{
	PATELLA_ASSERT_VALUES(In(rx,0,MAPSIZE_X-1), rx);
	PATELLA_ASSERT_VALUES(In(ry,0,MAPSIZE_Y-1), ry);
	PATELLA_ASSERT_VALUES(In(rz,0,MAPSIZE_Z-1), rz);
	PATELLA_ASSERT_VALUES(In(Position,0,OBJECTS_PER_POINT-1), Position);
	TMapPoint &Point = Fields(FieldNumber(rx, ry, rz));
	PATELLA_ASSERT_VALUES(Position<=PointObjectCount(Point), Position);
	InsertPointObject(Point, Position, Obj);
	SortObjects(rx, ry, rz);
}

// Inserts an object where it belongs: ground objects first, then borders,
// bottom objects, top objects, and new creatures above the creatures,
// other objects below them. Nothing happens on a full point.
void patella::TMap::AddObject(int rx, int ry, int rz, TObject Obj)
{
	PATELLA_ASSERT_VALUES(In(rx,0,MAPSIZE_X-1), rx);
	PATELLA_ASSERT_VALUES(In(ry,0,MAPSIZE_Y-1), ry);
	PATELLA_ASSERT_VALUES(In(rz,0,MAPSIZE_Z-1), rz);
	const TMapPoint &Point = Fields(FieldNumber(rx, ry, rz));
	const int Position = AddPosition(Point, Obj, patella::HasCreaturesOldestFirst(Preferences().GetClientVersion()), [this](int Type, int Flag) { return ObjectTypes.GetObjectFlag(Type, Flag); });
	if (Position < OBJECTS_PER_POINT)
		InsertObject(rx, ry, rz, Position, Obj);
}

// Puts an object on top of the stack.
void patella::TMap::AppendObject(int rx, int ry, int rz, TObject Obj)
{
	PATELLA_ASSERT_VALUES(In(rx,0,MAPSIZE_X-1), rx);
	PATELLA_ASSERT_VALUES(In(ry,0,MAPSIZE_Y-1), ry);
	PATELLA_ASSERT_VALUES(In(rz,0,MAPSIZE_Z-1), rz);
	const TMapPoint &Point = Fields(FieldNumber(rx, ry, rz));
	CheckPointRoom(Point, rx, ry, rz);
	InsertObject(rx, ry, rz, PointObjectCount(Point), Obj);
}

// True when the point was full, so that the objects that fell off it have to
// be requested again.
bool patella::TMap::DeleteObject(int rx, int ry, int rz, int Position)
{
	PATELLA_ASSERT_VALUES(In(rx,0,MAPSIZE_X-1), rx);
	PATELLA_ASSERT_VALUES(In(ry,0,MAPSIZE_Y-1), ry);
	PATELLA_ASSERT_VALUES(In(rz,0,MAPSIZE_Z-1), rz);
	TMapPoint &Point = Fields(FieldNumber(rx, ry, rz));
	PATELLA_ASSERT_VALUES(In(Position,0,PointObjectCount(Point)-1), Position);
	const bool WasFull = DeletePointObject(Point, Position);
	SortObjects(rx, ry, rz);
	return WasFull;
}

void patella::TMap::ChangeObject(int rx, int ry, int rz, int Position, TObject Obj)
{
	PATELLA_ASSERT_VALUES(In(rx,0,MAPSIZE_X-1), rx);
	PATELLA_ASSERT_VALUES(In(ry,0,MAPSIZE_Y-1), ry);
	PATELLA_ASSERT_VALUES(In(rz,0,MAPSIZE_Z-1), rz);
	TMapPoint &Point = Fields(FieldNumber(rx, ry, rz));
	PATELLA_ASSERT_VALUES(In(Position,0,PointObjectCount(Point)-1), Position);
	Point.Objects[static_cast<std::size_t>(Position)] = Obj;
	SortObjects(rx, ry, rz);
}

// --- Effects -----------------------------------------------------------------

// The n-th effect of the iterated point, None after the last.
TEffectId patella::TMap::GetEffectIteratorNumber(int n)
{
	const TMapPoint &Point = Fields(EffectIteratorField);
	PATELLA_ASSERT_VALUES(In(EffectNumberOf(Point.EffectNumber),-1,EFFECTS-1), EffectNumberOf(Point.EffectNumber), EffectIteratorField);
	for (const TEffectId EffectNumber : PointEffects(Point)) {
		if (n == 0)
			return EffectNumber;
		n--;
	}
	return TEffectId::None;
}

TEffectId patella::TMap::GetFirstEffect(int rx, int ry, int rz)
{
	PATELLA_ASSERT_VALUES(In(rx,0,MAPSIZE_X-1), rx);
	PATELLA_ASSERT_VALUES(In(ry,0,MAPSIZE_Y-1), ry);
	PATELLA_ASSERT_VALUES(In(rz,0,MAPSIZE_Z-1), rz);
	EffectIteratorField = FieldNumber(rx, ry, rz);
	EffectIteratorCount = 0;
	return GetEffectIteratorNumber(0);
}

TEffectId patella::TMap::GetNextEffect()
{
	EffectIteratorCount++;
	return GetEffectIteratorNumber(EffectIteratorCount);
}

int patella::TMap::GetEffectStatus(TEffectId EffectNumber) const
{
	PATELLA_ASSERT_VALUES(In(EffectNumberOf(EffectNumber),0,EFFECTS-1), EffectNumberOf(EffectNumber));
	return Effects.Get(EffectNumber).Status;
}

int patella::TMap::GetGraphicalEffectType(TEffectId EffectNumber) const
{
	PATELLA_ASSERT_VALUES(In(EffectNumberOf(EffectNumber),0,EFFECTS-1), EffectNumberOf(EffectNumber));
	PATELLA_ASSERT_VALUES(Effects.Get(EffectNumber).Status==1, Effects.Get(EffectNumber).Status);
	return Effects.Get(EffectNumber).Type;
}

int patella::TMap::GetGraphicalEffectPhase(TEffectId EffectNumber) const
{
	PATELLA_ASSERT_VALUES(In(EffectNumberOf(EffectNumber),0,EFFECTS-1), EffectNumberOf(EffectNumber));
	PATELLA_ASSERT_VALUES(Effects.Get(EffectNumber).Status==1, Effects.Get(EffectNumber).Status);
	const TEffect &Effect = Effects.Get(EffectNumber);
	if (Effect.Type > 0 && ObjectTypes.HasEffectTimes(Effect.Type)) { // Patella-Plus: at its end the last one, until ProcessEffects comes
		const int Phase = ObjectTypes.GetEffectPhaseAt(Effect.Type, GetMilliseconds() - Effect.StartTime);
		return Phase != 0 ? Phase : ObjectTypes.GetEffectPhases(Effect.Type);
	}
	return Effect.Phase;
}

int patella::TMap::GetTextualEffectColor(TEffectId EffectNumber) const
{
	PATELLA_ASSERT_VALUES(In(EffectNumberOf(EffectNumber),0,EFFECTS-1), EffectNumberOf(EffectNumber));
	PATELLA_ASSERT_VALUES(Effects.Get(EffectNumber).Status==2, Effects.Get(EffectNumber).Status);
	return Effects.Get(EffectNumber).Type;
}

char *patella::TMap::GetTextualEffectText(TEffectId EffectNumber)
{
	PATELLA_ASSERT_VALUES(In(EffectNumberOf(EffectNumber),0,EFFECTS-1), EffectNumberOf(EffectNumber));
	PATELLA_ASSERT_VALUES(Effects.Get(EffectNumber).Status==2, Effects.Get(EffectNumber).Status);
	return Effects[EffectNumber].Text; // Status 2: a taken entry
}

int patella::TMap::GetTextualEffectPhase(TEffectId EffectNumber) const
{
	PATELLA_ASSERT_VALUES(In(EffectNumberOf(EffectNumber),0,EFFECTS-1), EffectNumberOf(EffectNumber));
	PATELLA_ASSERT_VALUES(Effects.Get(EffectNumber).Status==2, Effects.Get(EffectNumber).Status);
	return Effects.Get(EffectNumber).TextPhase;
}

int patella::TMap::GetMissileEffectType(TEffectId EffectNumber) const
{
	PATELLA_ASSERT_VALUES(In(EffectNumberOf(EffectNumber),0,EFFECTS-1), EffectNumberOf(EffectNumber));
	PATELLA_ASSERT_VALUES(Effects.Get(EffectNumber).Status==3, Effects.Get(EffectNumber).Status);
	return Effects.Get(EffectNumber).Type;
}

int patella::TMap::GetMissileEffectDirection(TEffectId EffectNumber) const
{
	PATELLA_ASSERT_VALUES(In(EffectNumberOf(EffectNumber),0,EFFECTS-1), EffectNumberOf(EffectNumber));
	PATELLA_ASSERT_VALUES(Effects.Get(EffectNumber).Status==3, Effects.Get(EffectNumber).Status);
	return Effects.Get(EffectNumber).Direction;
}

// Pixels from the field the missile is linked to.
int patella::TMap::GetMissileEffectX(TEffectId EffectNumber) const
{
	PATELLA_ASSERT_VALUES(In(EffectNumberOf(EffectNumber),0,EFFECTS-1), EffectNumberOf(EffectNumber));
	PATELLA_ASSERT_VALUES(Effects.Get(EffectNumber).Status==3, Effects.Get(EffectNumber).Status);
	const TEffect &Effect = Effects.Get(EffectNumber);
	return (Effect.DestX - Effect.x) * 32 + Effect.OffsetX;
}

int patella::TMap::GetMissileEffectY(TEffectId EffectNumber) const
{
	PATELLA_ASSERT_VALUES(In(EffectNumberOf(EffectNumber),0,EFFECTS-1), EffectNumberOf(EffectNumber));
	PATELLA_ASSERT_VALUES(Effects.Get(EffectNumber).Status==3, Effects.Get(EffectNumber).Status);
	const TEffect &Effect = Effects.Get(EffectNumber);
	return (Effect.DestY - Effect.y) * 32 + Effect.OffsetY;
}

// Takes a free entry (-1 if there is none) and puts it first on the point;
// coordinates off the map mean point 0,0,0.
TEffectId patella::TMap::NewEffect(int Status, int rx, int ry, int rz)
{
	const TEffectId Number = Effects.New();
	if (Number == TEffectId::None)
		return TEffectId::None;
	if (!In(rx, 0, MAPSIZE_X - 1) || !In(ry, 0, MAPSIZE_Y - 1) || !In(rz, 0, MAPSIZE_Z - 1)) {
		rx = 0;
		ry = 0;
		rz = 0;
	}
	TEffect &Effect = Effects[Number];
	Effect.Status = Status;
	Effect.Field = FieldNumber(rx, ry, rz);
	TMapPoint &Point = Fields(FieldNumber(rx, ry, rz));
	PATELLA_ASSERT_VALUES(In(EffectNumberOf(Point.EffectNumber),-1,EFFECTS-1), EffectNumberOf(Point.EffectNumber));
	Effect.Next = Point.EffectNumber;
	Effect.Previous = TEffectId::None;
	if (Point.EffectNumber != TEffectId::None) {
		PATELLA_ASSERT_VALUES(In(EffectNumberOf(Number),-1,EFFECTS-1), EffectNumberOf(Number));
		Effects[Point.EffectNumber].Previous = Number;
	}
	Point.EffectNumber = Number;
	return Number;
}

void patella::TMap::AddGraphicalEffect(int rx, int ry, int rz, int Type)
{
	const TEffectId Number = NewEffect(1, rx, ry, rz);
	if (Number != TEffectId::None) {
		Effects[Number].Type = Type;
		Effects[Number].Phase = 1;
		Effects[Number].StartTime = GetMilliseconds();
	}
}

// Numbers that come together over one field in one colour are added up, as in Tibia.exe 10.98.
void patella::TMap::AddNumberEffect(int rx, int ry, int rz, int Color, uint32 Number)
{
	TFixedString<12> Text;
	if (In(rx, 0, MAPSIZE_X - 1) && In(ry, 0, MAPSIZE_Y - 1) && In(rz, 0, MAPSIZE_Z - 1)) {
		for (TEffectId Its = Fields(FieldNumber(rx, ry, rz)).EffectNumber; Its != TEffectId::None; Its = Effects[Its].Next) {
			TEffect &Effect = Effects[Its];
			if (Effect.Status != 2 || Effect.Type != Color || Effect.TextPhase > 1)
				continue;
			uint32 Before = 0;
			const std::string_view Old = Effect.Text.Chars;
			if (const auto [End, Error] = std::from_chars(Old.data(), Old.data() + Old.size(), Before); Error != std::errc() || End != Old.data() + Old.size())
				continue;
			Text.Format("{}", (std::min)(static_cast<std::uint64_t>(Before) + Number, std::uint64_t{999999999}));
			Effect.Text.Assign(Text);
			return;
		}
	}
	Text.Format("{}", (std::min)(Number, uint32{999999999}));
	AddTextualEffect(rx, ry, rz, Color, Text);
}

void patella::TMap::AddTextualEffect(int rx, int ry, int rz, int Color, const char *Text)
{
	PATELLA_ASSERT(Text!=nullptr);
	PATELLA_ASSERT_VALUES(strlen(Text)<10, strlen(Text));
	const TEffectId Number = NewEffect(2, rx, ry, rz);
	if (Number != TEffectId::None) {
		Effects[Number].Type = Color;
		Effects[Number].Text.Assign(Text);
		Effects[Number].TextPhase = 0;
	}
}

// Only missiles on the centre's floor are shown. The flight takes 150 ms
// times the fourth root of the squared distance, truncated; the direction
// is one of eight sectors of 45 degrees (tan 22.5 and tan 67.5 as 106/256
// and 618/256).
void patella::TMap::AddMissileEffect(int sx, int sy, int sz, int dx, int dy, int dz, int Type)
{
	PATELLA_ASSERT_VALUES(Type>0, Type);
	if (sz != GetLevel())
		return;
	if (dz != GetLevel())
		return;
	const TEffectId Number = NewEffect(3, sx, sy, sz);
	if (Number == TEffectId::None)
		return;
	TEffect &Effect = Effects[Number];
	Effect.Type = Type;
	if (dx == sx) {
		Effect.Direction = dy <= sy ? 0 : 4;
	} else if (dx > sx) {
		const int South = (dy - sy) * 256;
		if (South > (dx - sx) * 618)
			Effect.Direction = 4;
		else if (South > (dx - sx) * 106)
			Effect.Direction = 3;
		else if (South > (sx - dx) * 106)
			Effect.Direction = 2;
		else
			Effect.Direction = South > (sx - dx) * 618;
	} else {
		const int South = (dy - sy) * 256;
		if (South > (sx - dx) * 618)
			Effect.Direction = 4;
		else if (South > (sx - dx) * 106)
			Effect.Direction = 5;
		else if (South > (dx - sx) * 106)
			Effect.Direction = 6;
		else
			Effect.Direction = South <= (dx - sx) * 618 ? 0 : 7;
	}
	const int DeltaX = sx - dx;
	const int DeltaY = sy - dy;
	const int Steps = (int)sqrt(sqrt((double)DeltaX * DeltaX + DeltaY * DeltaY));
	Effect.OffsetX = DeltaX * 32;
	Effect.OffsetY = DeltaY * 32;
	Effect.EndTime = GetMilliseconds() + Steps * 150;
	Effect.DistanceX = abs(DeltaX) * 32;
	Effect.DistanceY = abs(DeltaY) * 32;
	Effect.Duration = Steps * 150;
	MapToWorld(&sx, &sy, &sz);
	MapToWorld(&dx, &dy, &dz);
	Effect.DestX = dx;
	Effect.DestY = dy;
	Effect.DestZ = dz;
	Effect.x = sx;
	Effect.y = sy;
}

void patella::TMap::DeleteEffect(TEffectId Number)
{
	PATELLA_ASSERT_VALUES(In(EffectNumberOf(Number),0,EFFECTS-1), EffectNumberOf(Number));
	PATELLA_ASSERT(Effects.Get(Number).Status!=0);
	TEffect &Effect = Effects[Number];
	Effect.Status = 0;
	if (Fields(Effect.Field).EffectNumber == Number) {
		PATELLA_ASSERT_VALUES(In(EffectNumberOf(Effect.Next),-1,EFFECTS-1), EffectNumberOf(Effect.Next));
		Fields(Effect.Field).EffectNumber = Effect.Next;
	}
	if (Effect.Previous != TEffectId::None) {
		PATELLA_ASSERT_VALUES(In(EffectNumberOf(Effect.Next),-1,EFFECTS-1), EffectNumberOf(Effect.Next));
		Effects[Effect.Previous].Next = Effect.Next;
	}
	if (Effect.Next != TEffectId::None) {
		PATELLA_ASSERT_VALUES(In(EffectNumberOf(Effect.Previous),-1,EFFECTS-1), EffectNumberOf(Effect.Previous));
		Effects[Effect.Next].Previous = Effect.Previous;
	}
}

// One animation step of the graphical effects and texts; a text lasts ten
// steps.
void patella::TMap::ProcessEffects()
{
	int i = 0;
	for (i = 0; i < Effects.Size(); i++) {
		TEffect &Effect = Effects[EffectIdOf(i)];
		switch (Effect.Status) {
		case 1:
			PATELLA_ASSERT_VALUES(Effect.Type > 0, Effect.Type);
			if (ObjectTypes.HasEffectTimes(Effect.Type)) { // Patella-Plus
				if (ObjectTypes.GetEffectPhaseAt(Effect.Type, GetMilliseconds() - Effect.StartTime) == 0)
					DeleteEffect(EffectIdOf(i));
				break;
			}
			Effect.Phase++;
			if (Effect.Phase > ObjectTypes.GetEffectPhases(Effect.Type))
				DeleteEffect(EffectIdOf(i));
			break;
		case 2:
			Effect.TextPhase++;
			if (Effect.TextPhase > 10)
				DeleteEffect(EffectIdOf(i));
			break;
		default: // nothing, as without it (bugprone-switch-missing-default-case)
			break;
		}
	}
}

// Moves the missiles toward their destinations and links them to the field
// they are over; a missile that has arrived is deleted. The offsets shrink
// by single pixels until they fit the time left.
void patella::TMap::ProcessMissileEffects()
{
	int i = 0;
	const int Now = GetMilliseconds();
	for (i = 0; i < Effects.Size(); i++) {
		TEffect &Effect = Effects[EffectIdOf(i)];
		if (Effect.Status != 3)
			continue;
		if (Effect.OffsetX != 0) {
			while (Effect.OffsetX > 0 && (Effect.EndTime - Now) * Effect.DistanceX < Effect.Duration * Effect.OffsetX)
				Effect.OffsetX--;
			while (Effect.OffsetX < 0 && (Effect.EndTime - Now) * Effect.DistanceX < -(Effect.Duration * Effect.OffsetX))
				Effect.OffsetX++;
		}
		if (Effect.OffsetY != 0) {
			while (Effect.OffsetY > 0 && (Effect.EndTime - Now) * Effect.DistanceY < Effect.Duration * Effect.OffsetY)
				Effect.OffsetY--;
			while (Effect.OffsetY < 0 && (Effect.EndTime - Now) * Effect.DistanceY < -(Effect.Duration * Effect.OffsetY))
				Effect.OffsetY++;
		}
		if (Effect.OffsetX != 0 || Effect.OffsetY != 0 || Now <= Effect.EndTime) {
			int x = (Effect.DestX * 32 + 31 + Effect.OffsetX) / 32;
			int y = (Effect.DestY * 32 + 31 + Effect.OffsetY) / 32;
			int z = Effect.DestZ;
			if (x != Effect.x || y != Effect.y) {
				if (Fields(Effect.Field).EffectNumber == EffectIdOf(i)) {
					PATELLA_ASSERT_VALUES(In(EffectNumberOf(Effect.Next),-1,EFFECTS-1), EffectNumberOf(Effect.Next));
					Fields(Effect.Field).EffectNumber = Effect.Next;
				}
				if (Effect.Previous != TEffectId::None) {
					PATELLA_ASSERT_VALUES(In(EffectNumberOf(Effect.Next),-1,EFFECTS-1), EffectNumberOf(Effect.Next));
					Effects[Effect.Previous].Next = Effect.Next;
				}
				if (Effect.Next != TEffectId::None) {
					PATELLA_ASSERT_VALUES(In(EffectNumberOf(Effect.Previous),-1,EFFECTS-1), EffectNumberOf(Effect.Previous));
					Effects[Effect.Next].Previous = Effect.Previous;
				}
				Effect.x = x;
				Effect.y = y;
				WorldToMap(&x, &y, &z);
				if (!In(x, 0, MAPSIZE_X - 1) || !In(y, 0, MAPSIZE_Y - 1) || !In(z, 0, MAPSIZE_Z - 1)) {
					x = 0;
					y = 0;
					z = 0;
				}
				TMapPoint &Point = Fields(FieldNumber(x, y, z));
				Effect.Field = FieldNumber(x, y, z);
				PATELLA_ASSERT_VALUES(In(EffectNumberOf(Point.EffectNumber),-1,EFFECTS-1), EffectNumberOf(Point.EffectNumber));
				Effect.Next = Point.EffectNumber;
				Effect.Previous = TEffectId::None;
				if (Point.EffectNumber != TEffectId::None) {
					PATELLA_ASSERT_VALUES(In(i,-1,EFFECTS-1), i);
					Effects[Point.EffectNumber].Previous = EffectIdOf(i);
				}
				Point.EffectNumber = EffectIdOf(i);
			}
		} else {
			PATELLA_ASSERT(Effect.Status!=0);
			DeleteEffect(EffectIdOf(i));
		}
	}
}

// --- Map points ----------------------------------------------------------------

// Empties a point; its creatures go to the callback.
void patella::TMap::ClearField(int rx, int ry, int rz, bool DeleteEffects)
{
	PATELLA_ASSERT_VALUES(In(rx,0,MAPSIZE_X-1), rx);
	PATELLA_ASSERT_VALUES(In(ry,0,MAPSIZE_Y-1), ry);
	PATELLA_ASSERT_VALUES(In(rz,0,MAPSIZE_Z-1), rz);
	int i = 0;
	TMapPoint &Point = Fields(FieldNumber(rx, ry, rz));
	for (i = 0; i < PointObjectCount(Point); i++) {
		if (PointObject(Point, i).Type == CREATURE)
			CreatureCallback(PointObject(Point, i).Data);
	}
	ClearPointObjects(Point);
	Point.RefreshRequested = false;
	i = -1;
	if (DeleteEffects) {
		// The original deletes the point's first effect until there is none; the range gives the same ones (its step
		// reads the deleted entry's Next, which DeleteEffect keeps and made the point's first).
		for (const TEffectId EffectNumber : PointEffects(Point)) {
			PATELLA_ASSERT(Effects.Get(EffectNumber).Status!=0);
			DeleteEffect(EffectNumber);
		}
	}
}

// Empties every point and deletes every effect.
void patella::TMap::Clear()
{
	for (int i = 0; i < MAPSIZE_X * MAPSIZE_Y * MAPSIZE_Z; i++) {
		ClearPointObjects(Fields(i));
		Fields(i).EffectNumber = TEffectId::None;
		Fields(i).RefreshRequested = false;
	}
	Effects.Clear();
}

// The points move one field west (the centre moved east); the column
// that comes in on the east is cleared.
void patella::TMap::ShiftWest()
{
	for (int z = 0; z < MAPSIZE_Z; z++) {
		for (int y = 0; y < MAPSIZE_Y; y++) {
			const int Help = FieldNumber(0, y, z);
			for (int x = 0; x < MAPSIZE_X - 1; x++)
				FieldNumber(x, y, z) = FieldNumber(x + 1, y, z);
			FieldNumber(MAPSIZE_X - 1, y, z) = Help;
			ClearField(MAPSIZE_X - 1, y, z, true);
		}
	}
}

void patella::TMap::ShiftEast()
{
	for (int z = 0; z < MAPSIZE_Z; z++) {
		for (int y = 0; y < MAPSIZE_Y; y++) {
			const int Help = FieldNumber(MAPSIZE_X - 1, y, z);
			for (int x = MAPSIZE_X - 1; x > 0; x--)
				FieldNumber(x, y, z) = FieldNumber(x - 1, y, z);
			FieldNumber(0, y, z) = Help;
			ClearField(0, y, z, true);
		}
	}
}

void patella::TMap::ShiftNorth()
{
	for (int z = 0; z < MAPSIZE_Z; z++) {
		for (int x = 0; x < MAPSIZE_X; x++) {
			const int Help = FieldNumber(x, 0, z);
			for (int y = 0; y < MAPSIZE_Y - 1; y++)
				FieldNumber(x, y, z) = FieldNumber(x, y + 1, z);
			FieldNumber(x, MAPSIZE_Y - 1, z) = Help;
			ClearField(x, MAPSIZE_Y - 1, z, true);
		}
	}
}

void patella::TMap::ShiftSouth()
{
	for (int z = 0; z < MAPSIZE_Z; z++) {
		for (int x = 0; x < MAPSIZE_X; x++) {
			const int Help = FieldNumber(x, MAPSIZE_Y - 1, z);
			for (int y = MAPSIZE_Y - 1; y > 0; y--)
				FieldNumber(x, y, z) = FieldNumber(x, y - 1, z);
			FieldNumber(x, 0, z) = Help;
			ClearField(x, 0, z, true);
		}
	}
}

// Dx, dy: how far the points move (the centre moves the other way).
void patella::TMap::Shift(int dx, int dy)
{
	MapX -= dx;
	MapY -= dy;
	for (; dx > 0; dx--)
		ShiftEast();
	for (; dx < 0; dx++)
		ShiftWest();
	for (; dy > 0; dy--)
		ShiftSouth();
	for (; dy < 0; dy++)
		ShiftNorth();
}

// The points move one level up; level 0 is cleared.
void patella::TMap::ShiftUp()
{
	for (int x = 0; x < MAPSIZE_X; x++) {
		for (int y = 0; y < MAPSIZE_Y; y++) {
			const int Help = FieldNumber(x, y, MAPSIZE_Z - 1);
			for (int z = MAPSIZE_Z - 1; z > 0; z--)
				FieldNumber(x, y, z) = FieldNumber(x, y, z - 1);
			FieldNumber(x, y, 0) = Help;
			ClearField(x, y, 0, true);
		}
	}
}

void patella::TMap::ShiftDown()
{
	for (int x = 0; x < MAPSIZE_X; x++) {
		for (int y = 0; y < MAPSIZE_Y; y++) {
			const int Help = FieldNumber(x, y, 0);
			for (int z = 0; z < MAPSIZE_Z - 1; z++)
				FieldNumber(x, y, z) = FieldNumber(x, y, z + 1);
			FieldNumber(x, y, MAPSIZE_Z - 1) = Help;
			ClearField(x, y, MAPSIZE_Z - 1, true);
		}
	}
}

// After moving up, the levels 5-7 are cleared as well (the binary decides
// this on dz before the loops count it down).
void patella::TMap::ShiftLevel(int dz)
{
	const bool Up = dz > 0;
	for (; dz > 0; dz--)
		ShiftUp();
	for (; dz < 0; dz++)
		ShiftDown();
	if (Up) {
		for (int z = 5; z < MAPSIZE_Z; z++)
			for (int x = 0; x < MAPSIZE_X; x++)
				for (int y = 0; y < MAPSIZE_Y; y++)
					ClearField(x, y, z, true);
	}
}

void patella::TMap::RequestFieldRefresh(int rx, int ry, int rz)
{
	Fields(FieldNumber(rx, ry, rz)).RefreshRequested = true;
}

// The number of objects with HEIGHT.
int patella::TMap::GetFieldHeight(int rx, int ry, int rz)
{
	int Height = 0;
	TObject Obj = GetFirstObject(rx, ry, rz);
	while (Obj.Type != 0) {
		if (ObjectTypes.GetObjectFlag(Obj.Type, HEIGHT))
			Height++;
		Obj = GetNextObject();
	}
	return Height;
}

// False if an object blocks the point. With CheckHeight, a point without
// ground above a pile of more than two HEIGHT objects, or any point while the
// centre stands on such a pile, is passable.
bool patella::TMap::IsFieldPassable(int rx, int ry, int rz, bool CheckHeight)
{
	if (CheckHeight) {
		if (rz > 0 && rx < MAPSIZE_X - 1 && ry < MAPSIZE_Y - 1) {
			const TObject Bank = GetFirstObject(rx, ry, rz);
			if ((Bank.Type == 0 || !ObjectTypes.GetObjectFlag(Bank.Type, BANK)) && GetFieldHeight(rx + 1, ry + 1, rz - 1) > 2)
				return true;
		}
		if (GetFieldHeight(8, 6, GetLevel()) > 2)
			return true;
	}
	// Patella-Plus: in 8.60 a creature blocks only when it is the field's first and unpassable (0x61, 0x62, 0x92); an
	// unknown one does not, and a creature after the first is passed over (Tibia.exe 8.60 FUN_004e89a0).
	const bool PassableCreatures = patella::HasPassableCreatures(ObjectTypes.LoadedVersion);
	bool FirstCreature = true;
	TObject Obj = GetFirstObject(rx, ry, rz);
	while (Obj.Type != 0) {
		if (PassableCreatures && Obj.Type == CREATURE) {
			if (FirstCreature) {
				if (UnpassableCallback(Obj.Data))
					return false;
				FirstCreature = false;
			}
		} else if (ObjectTypes.GetObjectFlag(Obj.Type, UNPASS)) {
			return false;
		}
		Obj = GetNextObject();
	}
	return true;
}

// False if an object blocks throwing.
bool patella::TMap::IsFieldThrowable(int rx, int ry, int rz)
{
	TObject Obj = GetFirstObject(rx, ry, rz);
	while (Obj.Type != 0) {
		if (ObjectTypes.GetObjectFlag(Obj.Type, UNTHROW))
			return false;
		Obj = GetNextObject();
	}
	return true;
}

bool patella::TMap::IsFieldTranslucent(int rx, int ry, int rz)
{
	TObject Obj = GetFirstObject(rx, ry, rz);
	while (Obj.Type != 0) {
		if (ObjectTypes.GetObjectFlag(Obj.Type, TRANSLUCENT))
			return true;
		Obj = GetNextObject();
	}
	return false;
}

bool patella::TMap::FieldRefreshRequested(int rx, int ry, int rz)
{
	return Fields(FieldNumber(rx, ry, rz)).RefreshRequested;
}

// The automap colour and speed of a point: the ground's speed (at most 250),
// the last AUTOMAP colour, 255 for an empty or blocked point.
void patella::TMap::GetFieldAutomapInfo(int rx, int ry, int rz, uint8 *Color, uint8 *Speed)
{
	*Color = 0;
	*Speed = 250;
	bool Blocked = false;
	TObject Obj = GetFirstObject(rx, ry, rz);
	if (Obj.Type == 0)
		Blocked = true;
	// Patella-Plus: 8.60 blocks a point whose first object is no ground as well (Tibia.exe 8.60 FUN_004e9010).
	else if (patella::BlocksAutomapWithoutGround(ObjectTypes.LoadedVersion) && !ObjectTypes.GetObjectFlag(Obj.Type, BANK))
		Blocked = true;
	while (Obj.Type != 0) {
		if (ObjectTypes.GetObjectFlag(Obj.Type, BANK)) {
			int Waypoints = ObjectTypes.GetObjectWaypoints(Obj.Type);
			if (Waypoints > 250)
				Waypoints = 250;
			*Speed = (uint8)Waypoints;
		}
		if (ObjectTypes.GetObjectFlag(Obj.Type, AUTOMAP))
			*Color = (uint8)ObjectTypes.GetObjectAutomapColor(Obj.Type);
		if (ObjectTypes.GetObjectFlag(Obj.Type, AVOID) || ObjectTypes.GetObjectFlag(Obj.Type, UNPASS))
			Blocked = true;
		Obj = GetNextObject();
	}
	if (Blocked)
		*Speed = 255;
}

// --- The automap -------------------------------------------------------------

// A block's bytes in the server's automap file (AutomapFile.h), those of the original's file for each block
// (<bx><by><bz>.map): 256 x 256 colour bytes, then 256 x 256 speed bytes, each as ReadBlock and BytesOfBlock read and
// write a block's Color and Speed in one piece, then the marks; in a layer the byte of x, y is at x * 256 + y. A check of
// the file format, and of the view's order (a layer's bytes are TAutomapLayer's, indexed through its mdspan view).
namespace {
constexpr std::size_t AUTOMAP_FILE_LAYER_BYTES = 256 * 256;
constexpr int AutomapFileOffset(int x, int y)
{
	return x * 256 + y;
}
} // namespace
static_assert(sizeof(TAutomapLayer::Bytes) == AUTOMAP_FILE_LAYER_BYTES,
	"the automap file's colour and speed layers (TAutomapBlock's Color and Speed): 256 x 256 bytes each");
static_assert(TAutomapLayer::TView::mapping_type()(0, 1) == AutomapFileOffset(0, 1)
		&& TAutomapLayer::TView::mapping_type()(1, 0) == AutomapFileOffset(1, 0)
		&& TAutomapLayer::TView::mapping_type()(255, 255) == AutomapFileOffset(255, 255)
		&& TAutomapLayer::TView::mapping_type().required_span_size() == static_cast<int>(AUTOMAP_FILE_LAYER_BYTES),
	"a layer's view [x, y]: the file's byte x * 256 + y");

namespace {

// Patella-Plus: how often the automap is saved during the game, in milliseconds.
constexpr unsigned int AutomapSaveInterval = 300000;
constexpr std::size_t AutomapMostCopies = 1200; // of LookAtAutomap: more than the largest map shows, 64 KiB each where there is one
constexpr const char *AutomapSaveFailedText = "The automap could not be saved!";

// The numbers are little-endian, as the original's files have them.
void AddNumber(std::string &Bytes, unsigned int Number, int Size)
{
	for (int i = 0; i < Size; i++)
		Bytes += static_cast<char>(Number >> (8 * i) & 0xFF);
}

// Reads from the front of Bytes; what reaches past the end is not read.
class TBlockReader {
public:
	explicit TBlockReader(std::string_view BytesRead) : Bytes(BytesRead) {}

	[[nodiscard]] bool AtEnd() const { return Bytes.empty(); }

	std::optional<std::string_view> Take(std::size_t Size)
	{
		if (Bytes.size() < Size)
			return std::nullopt;
		const std::string_view Taken = Bytes.substr(0, Size);
		Bytes.remove_prefix(Size);
		return Taken;
	}

	std::optional<unsigned int> Number(std::size_t Size)
	{
		const std::optional<std::string_view> Taken = Take(Size);
		if (!Taken)
			return std::nullopt;
		unsigned int Value = 0;
		for (std::size_t i = Size; i > 0; i--)
			Value = Value << 8 | static_cast<unsigned char>((*Taken)[i - 1]);
		return Value;
	}

private:
	std::string_view Bytes;
};

bool ReadLayer(TBlockReader &Reader, TAutomapLayer &Layer)
{
	const std::optional<std::string_view> Bytes = Reader.Take(sizeof(Layer.Bytes));
	if (Bytes)
		memcpy(Layer.Bytes.data(), Bytes->data(), Bytes->size());
	return Bytes.has_value();
}

void EmptyBlock(TAutomapBlock &Block)
{
	Block.Color.Bytes.fill(0);
	Block.Speed.Bytes.fill(250);
	Block.Changed = false;
	for (int i = Block.Marks.min; i <= Block.Marks.max; i++)
		Block.Marks(i) = TMark();
	Block.MarkCount = 0;
}

// False: Bytes end too early or have a negative number of marks. The original kept such a number, and AddAutomapMark then
// grew the marks down to that index.
bool ReadBlock(TAutomapBlock &Block, std::string_view Bytes)
{
	TBlockReader Reader(Bytes);
	if (!ReadLayer(Reader, Block.Color) || !ReadLayer(Reader, Block.Speed))
		return false;
	if (Reader.AtEnd())
		return true;
	const std::optional<unsigned int> Count = Reader.Number(4);
	if (!Count || static_cast<int>(*Count) < 0)
		return false;
	for (int i = 0; i < static_cast<int>(*Count); i++) {
		const std::optional<unsigned int> x = Reader.Number(4);
		const std::optional<unsigned int> y = Reader.Number(4);
		const std::optional<unsigned int> Type = Reader.Number(4);
		const std::optional<unsigned int> Length = Reader.Number(2);
		const std::optional<std::string_view> Text = Length ? Reader.Take(*Length) : std::nullopt;
		if (!x || !y || !Type || !Text)
			return false;
		TMark &Mark = Block.Marks(i);
		Mark.x = static_cast<int>(*x);
		Mark.y = static_cast<int>(*y);
		Mark.Type = static_cast<int>(*Type);
		CopyString(Mark.Text.Chars, std::string(*Text).c_str()); // cut to the mark's length
	}
	Block.MarkCount = static_cast<int>(*Count);
	return true;
}

// Marks at 0,0 are deleted ones and are skipped.
std::string BytesOfBlock(TAutomapBlock &Block)
{
	std::string Bytes;
	Bytes.reserve(sizeof(Block.Color.Bytes) + sizeof(Block.Speed.Bytes) + 4);
	Bytes.append(Block.Color.Bytes.begin(), Block.Color.Bytes.end());
	Bytes.append(Block.Speed.Bytes.begin(), Block.Speed.Bytes.end());
	std::string Marks;
	unsigned int Count = 0;
	for (int i = 0; i < Block.MarkCount; i++) {
		const TMark &Mark = Block.Marks(i);
		if (Mark.x == 0 && Mark.y == 0)
			continue;
		Count++;
		const std::string_view Text = Mark.Text.Chars;
		AddNumber(Marks, static_cast<unsigned int>(Mark.x), 4);
		AddNumber(Marks, static_cast<unsigned int>(Mark.y), 4);
		AddNumber(Marks, static_cast<unsigned int>(Mark.Type), 4);
		AddNumber(Marks, static_cast<unsigned int>(Text.size()), 2);
		Marks += Text;
	}
	AddNumber(Bytes, Count, 4);
	return Bytes + Marks;
}

} // namespace

// Loads a block into cache entry Position. A missing one leaves the block
// empty (speed 250 everywhere); so does a damaged one, which is reported in
// the default console.
void patella::TMap::LoadAutomapBlock(int Position, int bx, int by, int bz)
{
	PATELLA_ASSERT_VALUES(In(bx,0,999), bx);
	PATELLA_ASSERT_VALUES(In(by,0,999), by);
	PATELLA_ASSERT_VALUES(In(bz,0, 99), bz);
	TAutomapBlock &Block = AutomapBlocks[Position];
	Block.bx = bx;
	Block.by = by;
	Block.bz = bz;
	EmptyBlock(Block);
	const std::optional<std::string> Bytes = AutomapFile.Get({.bx = bx, .by = by, .bz = bz});
	if (!Bytes || ReadBlock(Block, *Bytes))
		return;
	EmptyBlock(Block);
	if (Console.HasDefaultConsole()) {
		TFixedString<256> Message;
		Message.Format("Map file '{:03}{:03}{:02}.map' was corrupted!", bx, by, bz);
		Console.AddDefaultConsoleLine(Message);
	}
}

// Puts a changed block into the automap file, which SaveAutomap writes; the
// block counts as saved either way.
void patella::TMap::SaveAutomapBlock(int Position)
{
	TAutomapBlock &Block = AutomapBlocks[Position];
	if (Block.bx == -1 || !Block.Changed)
		return;
	PATELLA_ASSERT_VALUES(In(Block.bx,0,999), Block.bx);
	PATELLA_ASSERT_VALUES(In(Block.by,0,999), Block.by);
	PATELLA_ASSERT_VALUES(In(Block.bz,0, 99), Block.bz);
	Block.Changed = false;
	AutomapCopies.erase({.bx = Block.bx, .by = Block.by, .bz = Block.bz});
	if (!AutomapFileName.empty() && !AutomapFile.Put({.bx = Block.bx, .by = Block.by, .bz = Block.bz}, BytesOfBlock(Block)))
		ReportAutomapNotSaved();
}

// Patella-Plus: one automap file for each server (AutomapFile.h), in Files. OldFiles: the folder of the original's files.
void patella::TMap::SetAutomapFolders(std::filesystem::path Files, std::filesystem::path OldFiles)
{
	AutomapFolder = std::move(Files);
	OldAutomapFolder = std::move(OldFiles);
}

// Patella-Plus: the automap of the server whose file is FileName, at each entering of the game. The first server ever
// takes the original's files over. Returns the lines for the player, for the default console once it is empty.
std::vector<std::string> patella::TMap::OpenAutomap(const std::string &FileName)
{
	std::vector<std::string> Lines;
	AutomapSaveReported = false;
	if (FileName == AutomapFileName && !AutomapIsRefused) // else it may be readable by now
		return Lines;
	if (!WriteAutomap())
		Lines.emplace_back(AutomapSaveFailedText);
	if (!AutomapIsRefused && AutomapFile.IsChanged())
		UnsavedAutomaps[AutomapFileName] = std::move(AutomapFile);
	for (TAutomapBlock &Block : AutomapBlocks) {
		Block.bx = -1;
		Block.Changed = false;
	}
	++AutomapChanges;
	AutomapCopies.clear();
	AutomapFileName = FileName;
	AutomapSaveTime = GetMilliseconds();
	AutomapIsRefused = false;
	if (const auto Unsaved = UnsavedAutomaps.find(FileName); Unsaved != UnsavedAutomaps.end()) {
		AutomapFile = std::move(Unsaved->second);
		UnsavedAutomaps.erase(Unsaved);
		return Lines;
	}
	const bool IsFirst = UnsavedAutomaps.empty() && !HasAutomapFiles(AutomapFolder);
	const TAutomapFile::TOpened Opened = AutomapFile.Open(AutomapFolder / FileName);
	AutomapIsRefused = Opened == TAutomapFile::TOpened::Refused;
	if (Opened == TAutomapFile::TOpened::Damaged)
		Lines.emplace_back("Parts of the automap were damaged and are lost. The old file was kept.");
	if (AutomapIsRefused)
		Lines.emplace_back("The automap of this server can't be read. It is left as it is, and nothing new is saved.");
	if (Opened == TAutomapFile::TOpened::New && IsFirst) {
		const int Count = AutomapFile.ImportOldFiles(OldAutomapFolder);
		if (Count > 0)
			Lines.push_back(std::format("{} areas of your old automap were taken over for this server.", Count));
		if (!WriteAutomap()) {
			Lines.emplace_back(AutomapSaveFailedText);
			AutomapSaveReported = true;
		}
	}
	return Lines;
}

// Also what could not be saved of other servers. False: something could not be saved. A file that can't be read is left
// alone; the player has been told.
bool patella::TMap::WriteAutomap()
{
	for (int i = 0; i < AUTOMAP_BLOCKS; i++)
		SaveAutomapBlock(i);
	const bool IsSaved = AutomapFileName.empty() || AutomapIsRefused || AutomapFile.Save();
	AutomapCopies.clear(); // the file may have areas of another client now
	std::erase_if(UnsavedAutomaps, [](auto &Unsaved) { return Unsaved.second.Save(); });
	return IsSaved && UnsavedAutomaps.empty();
}

// Once for each entering of the game.
void patella::TMap::ReportAutomapNotSaved()
{
	if (AutomapSaveReported || !Console.HasDefaultConsole())
		return;
	AutomapSaveReported = true;
	Console.AddDefaultConsoleLine(AutomapSaveFailedText);
}

void patella::TMap::SaveAutomap()
{
	if (!WriteAutomap())
		ReportAutomapNotSaved();
}

// Now: GetMilliseconds() time.
void patella::TMap::SaveAutomapWhenDue(int Now)
{
	if (AutomapFileName.empty() || static_cast<unsigned int>(Now) - static_cast<unsigned int>(AutomapSaveTime) < AutomapSaveInterval)
		return;
	AutomapSaveTime = Now;
	SaveAutomap();
}

// The cached block, loaded into the least recently used entry if necessary, becomes the most recently used one.
TAutomapBlock *patella::TMap::GetAutomapBlock(int bx, int by, int bz)
{
	PATELLA_ASSERT_VALUES(bx>=0, bx);
	PATELLA_ASSERT_VALUES(by>=0, by);
	PATELLA_ASSERT_VALUES(bz>=0, bz);
	int Position = MostRecentBlock;
	while (Position != -1) {
		const TAutomapBlock &Block = AutomapBlocks[Position];
		if (Block.bx == bx && Block.by == by && Block.bz == bz)
			break;
		Position = Block.Next;
	}
	if (Position == -1) {
		Position = LeastRecentBlock;
		SaveAutomapBlock(Position);
		LoadAutomapBlock(Position, bx, by, bz);
	}
	if (Position != MostRecentBlock) {
		TAutomapBlock &Block = AutomapBlocks[Position];
		if (Block.Next != -1)
			AutomapBlocks[Block.Next].Previous = Block.Previous;
		if (Block.Previous != -1)
			AutomapBlocks[Block.Previous].Next = Block.Next;
		if (Position == LeastRecentBlock)
			LeastRecentBlock = Block.Previous;
		Block.Next = MostRecentBlock;
		Block.Previous = -1;
		AutomapBlocks[MostRecentBlock].Previous = Position;
		MostRecentBlock = Position;
	}
	// The cache list links all AUTOMAP_BLOCKS entries (Init), so Position is one of them, the least recent at worst
	// (MSVC /analyze's C28020 sees LeastRecentBlock as any int).
	PATELLA_MSVC_WARNING(suppress : 28020)
	return &AutomapBlocks[Position];
}

// Records a point of the centre's level in the automap.
void patella::TMap::UpdateAutomap(int rx, int ry)
{
	int x = rx;
	int y = ry;
	int z = GetLevel();
	MapToWorld(&x, &y, &z);
	TAutomapBlock *Block = GetAutomapBlock(x / 256, y / 256, z);
	uint8 &Color = Block->Color.view()[x % 256, y % 256];
	const uint8 Before = Color;
	GetFieldAutomapInfo(rx, ry, GetLevel(), &Color, &Block->Speed.view()[x % 256, y % 256]);
	Block->Changed = true;
	if (Color != Before)
		++AutomapChanges;
}

// Black for negative coordinates.
TRGBColor patella::TMap::GetAutomapColor(int x, int y, int z)
{
	PATELLA_ASSERT_VALUES(In(z,0,15), z);
	if (x >= 0 && y >= 0) {
		const TAutomapBlock *Block = GetAutomapBlock(x / 256, y / 256, z);
		return TRGBColor(Block->Color.view()[x % 256, y % 256]);
	}
	return TRGBColor(0, 0, 0);
}

// Patella-Plus: a large map shows many more blocks than the client keeps, so those are copies of what the file has.
TAutomapArea patella::TMap::LookAtAutomap(int bx, int by, int bz)
{
	const TAutomapKey Key{.bx = bx, .by = by, .bz = bz};
	for (TAutomapBlock &Block : AutomapBlocks)
		if (Block.bx == bx && Block.by == by && Block.bz == bz)
			return {&Block.Color, std::span(&Block.Marks(0), static_cast<std::size_t>(Block.MarkCount))};
	auto Its = AutomapCopies.find(Key);
	if (Its == AutomapCopies.end()) {
		if (AutomapCopies.size() >= AutomapMostCopies)
			AutomapCopies.clear();
		std::unique_ptr<TAutomapCopy> Copy;
		if (const std::optional<std::string> Bytes = AutomapFile.Get(Key)) {
			const auto Block = std::make_unique<TAutomapBlock>();
			EmptyBlock(*Block);
			if (ReadBlock(*Block, *Bytes)) {
				Copy = std::make_unique<TAutomapCopy>();
				Copy->Color = Block->Color;
				for (int i = 0; i < Block->MarkCount; i++)
					Copy->Marks.push_back(Block->Marks(i));
			}
		}
		Its = AutomapCopies.emplace(Key, std::move(Copy)).first;
	}
	return Its->second ? TAutomapArea{&Its->second->Color, Its->second->Marks} : TAutomapArea{};
}

// Copies the marks of a block; x and y are block coordinates here, despite
// their names.
//
// Marks is the caller's std::vector, filled from 0 up: its entries 0 to the count - 1 are set (appended past its size),
// the others left as they were.
void patella::TMap::GetAutomapMarks(int x, int y, int z, std::vector<TMark> *Marks, int *Count)
{
	PATELLA_ASSERT_VALUES(In(z,0,15), z);
	if (x >= 0 && y >= 0) {
		TAutomapBlock *Block = GetAutomapBlock(x, y, z);
		*Count = Block->MarkCount;
		for (int i = 0; i < Block->MarkCount; i++) {
			const TMark &Mark = Block->Marks(i);
			if (i < std::ssize(*Marks))
				(*Marks)[static_cast<std::size_t>(i)] = Mark;
			else
				Marks->push_back(Mark);
		}
	}
}

// Negative coordinates are blocked.
bool patella::TMap::IsAutomapBlocked(int x, int y, int z)
{
	PATELLA_ASSERT_VALUES(In(z,0,15), z);
	if (x >= 0 && y >= 0) {
		const TAutomapBlock *Block = GetAutomapBlock(x / 256, y / 256, z);
		return Block->Speed.view()[x % 256, y % 256] == 255;
	}
	return true;
}

int patella::TMap::GetAutomapSpeed(int x, int y, int z)
{
	PATELLA_ASSERT_VALUES(In(z,0,15), z);
	if (x >= 0 && y >= 0) {
		const TAutomapBlock *Block = GetAutomapBlock(x / 256, y / 256, z);
		return Block->Speed.view()[x % 256, y % 256];
	}
	return 1;
}

void patella::TMap::AddAutomapMark(TCoordinate &Coordinate, const char *Text, int Type)
{
	PATELLA_ASSERT(Text!=nullptr);
	PATELLA_ASSERT_VALUES(Coordinate.x>0, Coordinate.x);
	PATELLA_ASSERT_VALUES(Coordinate.y>0, Coordinate.y);
	TAutomapBlock *Block = GetAutomapBlock(Coordinate.x / 256, Coordinate.y / 256, Coordinate.z);
	TMark Mark;
	Mark.x = Coordinate.x;
	Mark.y = Coordinate.y;
	Mark.Type = Type;
	CopyString(Mark.Text.Chars, Text);
	Block->Marks(Block->MarkCount) = Mark;
	Block->MarkCount++;
	Block->Changed = true;
	++AutomapChanges;
}

// Deletes the marks at the position of Deleted by moving them to 0,0; only
// its x and y are read. Its caller, ContextMenus.cpp's mark menu, passes the
// mark it was opened for.
void patella::TMap::DeleteAutomapMark(TMark &Deleted, int z)
{
	int i = 0;
	TAutomapBlock *Block = GetAutomapBlock(Deleted.x / 256, Deleted.y / 256, z);
	for (i = 0; i < Block->MarkCount; i++) {
		TMark &Mark = Block->Marks(i);
		if (Mark.x == Deleted.x && Mark.y == Deleted.y) {
			Mark.x = 0;
			Mark.y = 0;
			Block->Changed = true;
			++AutomapChanges;
		}
	}
}

// --- Paths ----------------------------------------------------------------------

// Finds a path of at most ten steps over the automap of the start's floor,
// searching from the destination (Dijkstra with an estimate, MinSpeed per
// step, sorted open list). Directions: 1 east, then counter-clockwise to 8
// south-east. Returns -1 if the destination is above, -2 below, -3 more than
// 110 fields away, -4 without a path, 0 for no step, 1 for a complete path
// and 2 for one cut off after ten steps or at the edge of the visible map.
// Without MustReach a blocked destination ends the path before it. Errors
// get the parameters added.
int patella::TMap::FindPath(int StartX, int StartY, int StartZ, int DestX, int DestY, int DestZ, bool MustReach,
	int *Steps, int *Directions, bool ForceDiagonal)
{
	try {
		if (DestZ < StartZ)
			return -1;
		if (DestZ > StartZ)
			return -2;
		const int DistanceX = abs(DestX - StartX);
		if (DistanceX > 110)
			return -3;
		const int DistanceY = abs(DestY - StartY);
		if (DistanceY > 110)
			return -3;
		if (DestX == StartX && DestY == StartY)
			return 0;
		if (DistanceY + DistanceX == 1) {
			if (DestX == StartX + 1 && DestY == StartY)
				Directions[0] = STEP_EAST;
			if (DestX == StartX && DestY == StartY - 1)
				Directions[0] = STEP_NORTH;
			if (DestX == StartX - 1 && DestY == StartY)
				Directions[0] = STEP_WEST;
			if (DestX == StartX && DestY == StartY + 1)
				Directions[0] = STEP_SOUTH;
			*Steps = 1;
			return 1;
		}
		if (ForceDiagonal && DistanceX == 1 && DistanceY == 1) {
			if (DestX == StartX + 1 && DestY == StartY - 1)
				Directions[0] = STEP_NORTHEAST;
			if (DestX == StartX - 1 && DestY == StartY - 1)
				Directions[0] = STEP_NORTHWEST;
			if (DestX == StartX - 1 && DestY == StartY + 1)
				Directions[0] = STEP_SOUTHWEST;
			if (DestX == StartX + 1 && DestY == StartY + 1)
				Directions[0] = STEP_SOUTHEAST;
			*Steps = 1;
			return 1;
		}
		matrix<TPathNode> Nodes(-111, 111, -111, 111);
		int MinSpeed = 0x7fffffff;
		for (int x = -110; x <= 110; x++) {
			for (int y = -110; y <= 110; y++) {
				Nodes(x, y).Blocked = IsAutomapBlocked(StartX + x, StartY + y, StartZ);
				Nodes(x, y).Speed = GetAutomapSpeed(x + StartX, y + StartY, StartZ);
				if (Nodes(x, y).Speed <= MinSpeed)
					MinSpeed = Nodes(x, y).Speed;
				Nodes(x, y).x = x;
				Nodes(x, y).y = y;
				Nodes(x, y).Predecessor = nullptr;
				Nodes(x, y).Next = nullptr;
				Nodes(x, y).Cost = 0x7fffffff;
				Nodes(x, y).Estimate = 0x7fffffff;
			}
		}
		for (int x = -111; x <= 111; x++) {
			Nodes(x, -111).Blocked = true;
			Nodes(x, 111).Blocked = true;
		}
		for (int y = -110; y <= 110; y++) {
			Nodes(-111, y).Blocked = true;
			Nodes(111, y).Blocked = true;
		}
		Nodes(DestX - StartX, DestY - StartY).Cost = 0;
		TPathNode *Open = &Nodes(DestX - StartX, DestY - StartY);
		while (Open != nullptr) {
			TPathNode *Current = Open;
			Open = Current->Next;
			const int Cost = Current->Speed + Current->Cost;
			if (Cost >= Nodes(0, 0).Cost)
				break;
			for (int ox = -1; ox <= 1; ox++) {
				for (int oy = -1; oy <= 1; oy++) {
					if (ox == 0 && oy == 0)
						continue;
					TPathNode *Node = &Nodes(Current->x + ox, Current->y + oy);
					int NewCost = Cost;
					if (abs(oy) + abs(ox) != 1)
						NewCost = Cost + Current->Speed * 2;
					if (Node->Cost <= NewCost)
						continue;
					Node->Cost = NewCost;
					Node->Predecessor = Current;
					if ((Node->x == 0 && Node->y == 0) || Node->Blocked)
						continue;
					// Already in the open list: take it out. A node that is
					// not found is cut out after the last node anyway.
					if (Node->Estimate != 0x7fffffff) {
						if (Open == Node) {
							Open = Node->Next;
						} else {
							TPathNode *Help = Open;
							while (Help->Next != nullptr && Help->Next != Node)
								Help = Help->Next;
							Help->Next = Node->Next;
						}
					}
					Node->Estimate = (abs(Node->y) + abs(Node->x) - 1) * MinSpeed + Node->Speed + NewCost;
					if (Open == nullptr || Node->Estimate <= Open->Estimate) {
						Node->Next = Open;
						Open = Node;
					} else {
						TPathNode *Help = Open;
						while (Help->Next != nullptr && Help->Next->Estimate < Node->Estimate)
							Help = Help->Next;
						Node->Next = Help->Next;
						Help->Next = Node;
					}
				}
			}
		}
		if (Nodes(0, 0).Cost == 0x7fffffff)
			return -4;
		int Count = -1;
		int LastX = 0;
		int LastY = 0;
		const TPathNode *Node = &Nodes(0, 0);
		while (Node != nullptr) {
			if (!MustReach && Node->x == DestX - StartX && Node->y == DestY - StartY
				&& IsAutomapBlocked(DestX, DestY, DestZ)) {
				Node = nullptr;
				break;
			}
			if (Count >= 0) {
				if (Node->x == LastX + 1 && Node->y == LastY)
					Directions[Count] = STEP_EAST;
				if (Node->x == LastX + 1 && Node->y == LastY - 1)
					Directions[Count] = STEP_NORTHEAST;
				if (Node->x == LastX && Node->y == LastY - 1)
					Directions[Count] = STEP_NORTH;
				if (Node->x == LastX - 1 && Node->y == LastY - 1)
					Directions[Count] = STEP_NORTHWEST;
				if (Node->x == LastX - 1 && Node->y == LastY)
					Directions[Count] = STEP_WEST;
				if (Node->x == LastX - 1 && Node->y == LastY + 1)
					Directions[Count] = STEP_SOUTHWEST;
				if (Node->x == LastX && Node->y == LastY + 1)
					Directions[Count] = STEP_SOUTH;
				if (Node->x == LastX + 1 && Node->y == LastY + 1)
					Directions[Count] = STEP_SOUTHEAST;
			}
			LastX = Node->x;
			LastY = Node->y;
			Node = Node->Predecessor;
			Count++;
			if (Count >= 10 || Node == nullptr || abs(Node->x) >= 9 || abs(Node->y) >= 7)
				break;
		}
		*Steps = Count;
		if (Count == 0)
			return 0;
		if (Node == nullptr)
			return 1;
		return 2;
	} catch (TMyException &Exception) {
		std::stringstream Text;
		Text << "Something failed" << " StartX: " << StartX << " StartY: " << StartY << " StartZ: " << StartZ
			 << " DestX: " << DestX << " DestY: " << DestY << " DestZ: " << DestZ
			 << " MustReach: " << (MustReach ? "true" : "false")
			 << " ForceDiagonal: " << (ForceDiagonal ? "true" : "false") << ")";
		throw TMYEXCEPTION(Text.str().c_str(), "", 0, "", 0, Exception);
	}
}

// --- Initialisation --------------------------------------------------------------

int patella::TMap::GetAmbientBrightness() const
{
	PATELLA_ASSERT_VALUES(AmbienteActualBrightness>=0, AmbienteActualBrightness);
	return AmbienteActualBrightness;
}

// Every map position gets its own point; the automap cache is empty.
// Callback receives the creatures ClearField removes; Patella-Plus: Unpassable tells IsFieldPassable whether a creature
// blocks its field.
void patella::TMap::Init(void (*Callback)(int CreatureID), bool (*Unpassable)(int CreatureID))
{
	for (int x = 0; x < MAPSIZE_X; x++)
		for (int y = 0; y < MAPSIZE_Y; y++)
			for (int z = 0; z < MAPSIZE_Z; z++)
				FieldNumber(x, y, z) = x + (z * MAPSIZE_Y + y) * MAPSIZE_X;
	Clear();
	MapX = 0;
	MapY = 0;
	MapZ = 0;
	ObjectIteratorField = -1;
	for (int i = 0; i < AUTOMAP_BLOCKS; i++) {
		AutomapBlocks[i].Previous = i - 1;
		AutomapBlocks[i].bx = -1;
		AutomapBlocks[i].Next = i + 1;
	}
	AutomapBlocks[0].Previous = -1;
	AutomapBlocks[AUTOMAP_BLOCKS - 1].Next = -1;
	MostRecentBlock = 0;
	LeastRecentBlock = AUTOMAP_BLOCKS - 1;
	++AutomapChanges;
	CreatureCallback = Callback;
	UnpassableCallback = Unpassable;
}

// Saves the automap.
void patella::TMap::Exit()
{
	SaveAutomap();
}

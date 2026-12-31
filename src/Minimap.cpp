// Minimap.cpp (Patella-Plus, not in the original): see Minimap.h. The picture is made as the original's automap window made its
// own of 106 x 106 pixels (TAutomapView, Tibia.exe 7.72): the fields' colours, a white cross at the player and the marks.

#include "Minimap.h"

#include "ClientVersion.h"
#include "Communication.h"
#include "ContextMenus.h"
#include "Creatures.h"
#include "Help.h"
#include "Preferences.h"
#include "Skins.h"
#include "Status.h"
#include "common.h"
#include "graphics.h"
#include "mods/Mods.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

namespace patella {

namespace {

constexpr int BlockSize = 256;    // of the automap, in fields
constexpr int PictureOfSkins = 4; // in Tibia.pic
constexpr int NearMark = 5;       // pixels
constexpr std::uint32_t White = 0xFFFFFFFFU, Black = 0xFF000000U;

std::array<int, 3> PlayerPlace()
{
	std::array<int, 3> Its{};
	Map().GetPosition(&Its[0], &Its[1], &Its[2]);
	return Its;
}

// The part of the world that is shown.
struct TSeen {
	TSeen(const ui::TMinimapView &View, int ItsWidth, int ItsHeight) : Centre(View.At.value_or(PlayerPlace())), Zoom(View.Zoom), Width(ItsWidth), Height(ItsHeight)
	{
		if (Zoom != 1) return; // where a pixel is two fields, always the same two
		Centre[0] = Centre[0] / 2 * 2;
		Centre[1] = Centre[1] / 2 * 2;
	}
	[[nodiscard]] int FieldX(int x) const { return (Zoom * Centre[0] + Zoom / 2 - Width + x * 2) / Zoom; }
	[[nodiscard]] int FieldY(int y) const { return (Zoom * Centre[1] + Zoom / 2 - Height + y * 2) / Zoom; }
	[[nodiscard]] int PixelX(int Field) const { return (Field - Centre[0] + Width / Zoom) * Zoom / 2; }
	[[nodiscard]] int PixelY(int Field) const { return (Field - Centre[1] + Height / Zoom) * Zoom / 2; }

	std::array<int, 3> Centre;
	int Zoom, Width, Height;
};

// Calls Job(bx, by) for each block of the automap that is seen, column by column.
template <typename TJob> void ForBlocks(const TSeen &Seen, TJob Job)
{
	const int Left = (std::max)(Seen.FieldX(0), 0) / BlockSize, Right = Seen.FieldX(Seen.Width - 1);
	const int Top = (std::max)(Seen.FieldY(0), 0) / BlockSize, Bottom = Seen.FieldY(Seen.Height - 1);
	for (int bx = Left; bx * BlockSize <= Right; ++bx)
		for (int by = Top; by * BlockSize <= Bottom; ++by) Job(bx, by);
}

// Those that are in the picture, with their pixels.
struct TShownMark {
	TMark Its;
	int x, y;
};
void AddMarks(const TSeen &Seen, int bx, int by, std::vector<TShownMark> &Out)
{
	for (const TMark &Its : Map().LookAtAutomap(bx, by, Seen.Centre[2]).Marks) {
		if (Its.x == 0 && Its.y == 0) continue; // deleted
		const int x = Seen.PixelX(Its.x), y = Seen.PixelY(Its.y);
		if (In(x, 0, Seen.Width - 1) && In(y, 0, Seen.Height - 1)) Out.push_back({Its, x, y});
	}
}

// The client's picture with the marks, read once.
const ui::TPixels &PictureOfMarks()
{
	static ui::TPixels Picture;
	static unsigned Generation = 0;
	if (Picture.Colors.empty() || Generation != Graphics().GetFileGeneration()) {
		if (!Graphics().ReadPicture(PictureOfSkins, Picture.Colors, Picture.Width, Picture.Height)) Picture = {};
		Generation = Graphics().GetFileGeneration();
	}
	return Picture;
}

class TPicture {
public:
	TPicture(int ItsWidth, int ItsHeight, std::vector<std::uint32_t> &ItsColors) : Width(ItsWidth), Height(ItsHeight), Colors(ItsColors)
	{
		Colors.assign(static_cast<std::size_t>(Width) * static_cast<std::size_t>(Height), Black);
	}
	void Set(int x, int y, std::uint32_t Color)
	{
		if (In(x, 0, Width - 1) && In(y, 0, Height - 1)) Colors[static_cast<std::size_t>(y * Width + x)] = Color;
	}
	void DrawSkin(int x, int y, int Skin)
	{
		const ui::TPixels &From = PictureOfMarks();
		const TSkin &Its = Skins()[Skin];
		if (Its.x + Its.width > From.Width || Its.y + Its.height > From.Height) return;
		for (int Row = 0; Row < Its.height; ++Row)
			for (int Column = 0; Column < Its.width; ++Column)
				if (const std::uint32_t Color = From.Colors[static_cast<std::size_t>((Its.y + Row) * From.Width + Its.x + Column)]; Color >> 24 != 0) Set(x + Column, y + Row, Color);
	}

private:
	int Width, Height;
	std::vector<std::uint32_t> &Colors;
};

// The field at the picture's pixel, from 1 on: no mark can be at 0. A step to the right or down is as wide as the original's.
TCoordinate PlaceAt(const TSeen &Seen, int x, int y)
{
	return {(std::max)(Seen.Centre[0] + (x - Seen.Width / 2) * 2 / Seen.Zoom, 1), (std::max)(Seen.Centre[1] + (y - Seen.Height / 2) * 2 / Seen.Zoom, 1), Seen.Centre[2]};
}

// The columns or rows of the picture whose fields are in one block.
struct TStretch {
	int Block, First, End;
};
template <typename TField> std::vector<TStretch> Stretches(int Size, std::vector<std::size_t> &InBlock, TField FieldOf)
{
	std::vector<TStretch> Result;
	InBlock.resize(static_cast<std::size_t>(Size));
	for (int Pixel = 0; Pixel < Size; ++Pixel) {
		const int Field = FieldOf(Pixel);
		if (Field < 0) continue; // outside the world
		InBlock[static_cast<std::size_t>(Pixel)] = static_cast<std::size_t>(Field % BlockSize);
		if (Result.empty() || Result.back().Block != Field / BlockSize) Result.push_back({Field / BlockSize, Pixel, Pixel});
		Result.back().End = Pixel + 1;
	}
	return Result;
}

// Colors is black before.
void DrawFields(const TSeen &Seen, std::vector<std::uint32_t> &Colors)
{
	static const std::array<std::uint32_t, 256> Palette = [] {
		std::array<std::uint32_t, 256> Result{};
		for (std::size_t Index = 0; Index < Result.size(); ++Index) {
			const TRGBColor Its(static_cast<uint8>(Index));
			Result[Index] = Black | static_cast<std::uint32_t>(Its.R & 255) << 16 | static_cast<std::uint32_t>(Its.G & 255) << 8 | static_cast<std::uint32_t>(Its.B & 255);
		}
		return Result;
	}();
	std::vector<std::size_t> Xs, Ys; // in the block
	const std::vector<TStretch> Columns = Stretches(Seen.Width, Xs, [&Seen](int x) { return Seen.FieldX(x); });
	const std::vector<TStretch> Rows = Stretches(Seen.Height, Ys, [&Seen](int y) { return Seen.FieldY(y); });
	for (const TStretch &Across : Columns)
		for (const TStretch &Down : Rows) {
			const TAutomapLayer *const Fields = Map().LookAtAutomap(Across.Block, Down.Block, Seen.Centre[2]).Color;
			if (Fields == nullptr) continue;
			for (int y = Down.First; y < Down.End; ++y) {
				std::uint32_t *const Row = Colors.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(Seen.Width);
				const uint8 *const Its = Fields->Bytes.data() + Ys[static_cast<std::size_t>(y)];
				for (int x = Across.First; x < Across.End; ++x) Row[x] = Palette[Its[Xs[static_cast<std::size_t>(x)] * BlockSize]];
			}
		}
}

void DrawCross(TPicture &Out, int x, int y, int Zoom)
{
	const int Before = Zoom <= 2 ? -1 : -3, After = Zoom <= 2 ? 1 : 2;
	const int Thick = Zoom <= 2 ? 1 : 2;
	for (int Along = Before; Along <= After; ++Along)
		for (int Aside = 1 - Thick; Aside <= 0; ++Aside) {
			Out.Set(x + Along, y + Aside, White);
			Out.Set(x + Aside, y + Along, White);
		}
}

// Of the map over the whole window, where the other one is hard to find.
void DrawLargeCross(TPicture &Out, int x, int y)
{
	constexpr int Arm = 7;
	for (const int Edge : {1, 0})
		for (int Along = -Arm - Edge; Along <= Arm + Edge; ++Along)
			for (int Aside = -1 - Edge; Aside <= 1 + Edge; ++Aside) {
				Out.Set(x + Along, y + Aside, Edge == 1 ? Black : White);
				Out.Set(x + Aside, y + Along, Edge == 1 ? Black : White);
			}
}

// Calls Job(mark, x, y) for each mark of a mod that is in the picture.
template <typename TJob> void ForModMarks(const TSeen &Seen, TJob Job)
{
	for (const mods::TMark &Its : Mods().Marks()) {
		// Its numbers may be any: none is calculated with before the check.
		if (Its.Kind != mods::TMark::TKind::Minimap || Its.Z != Seen.Centre[2] || !In(Its.X, Seen.FieldX(0), Seen.FieldX(Seen.Width - 1)) || !In(Its.Y, Seen.FieldY(0), Seen.FieldY(Seen.Height - 1))) continue;
		Job(Its, Seen.PixelX(Its.X), Seen.PixelY(Its.Y));
	}
}

// A dot of three pixels, in a black edge or in the mark's frame.
void DrawModMark(TPicture &Out, const mods::TMarkLook &Look, int x, int y)
{
	for (int Row = -2; Row <= 2; ++Row)
		for (int Column = -2; Column <= 2; ++Column) {
			const bool IsEdge = std::abs(Row) == 2 || std::abs(Column) == 2;
			Out.Set(x + Column, y + Row, Black | (IsEdge ? Look.Frame.value_or(0) : Look.Color));
		}
}

} // namespace

bool DrawMinimap(const ui::TMinimapView &View, int Width, int Height, ui::TMinimapState &State, ui::TPixels &Out)
{
	const TSeen Seen(View, Width, Height);
	const std::array<int, 3> Player = PlayerPlace();
	// 8.60's blinking highlight behind every mark after a tutorial hint (Tibia.exe 8.60 FUN_0042ea20).
	const bool HasHighlight = Help().IsMarksHighlighted() && Interaction().GetBlinkState();
	const ui::TMinimapState Now{Seen.Centre, Player, Map().GetAutomapChanges() + Graphics().GetFileGeneration() + Mods().MarksVersion(), HasHighlight};
	if (Now == State) return true;

	TPicture Picture(Width, Height, Out.Colors);
	std::vector<TShownMark> Marks;
	DrawFields(Seen, Out.Colors);
	ForBlocks(Seen, [&](int bx, int by) { AddMarks(Seen, bx, by, Marks); });
	if (Player[2] == Seen.Centre[2]) {
		const int x = View.At ? (Player[0] - Seen.Centre[0]) * Seen.Zoom / 2 + Width / 2 : Width / 2, y = View.At ? (Player[1] - Seen.Centre[1]) * Seen.Zoom / 2 + Height / 2 : Height / 2;
		if (View.CanPan) DrawLargeCross(Picture, x, y);
		else if (In(x, 0, Width - 1) && In(y, 0, Height - 1)) DrawCross(Picture, x, y, Seen.Zoom);
	}
	const bool Is860 = HasSkins860(Preferences().GetClientVersion());
	for (const TShownMark &Mark : Marks) {
		if (HasHighlight) Picture.DrawSkin(Mark.x - 7, Mark.y - 7, SKIN_MARK_HIGHLIGHT);
		Picture.DrawSkin(Mark.x - 5, Mark.y - 5, MarkSkin(Mark.Its.Type, Is860));
	}
	ForModMarks(Seen, [&Picture](const mods::TMark &Its, int x, int y) { DrawModMark(Picture, Its.Look, x, y); });
	Out.Width = Width;
	Out.Height = Height;
	State = Now;
	return true;
}

std::optional<TMark> MinimapMarkAt(const ui::TMinimapAt &Its, int x, int y)
{
	const TSeen Seen(Its.View, Its.Area.Width, Its.Area.Height);
	std::vector<TShownMark> Marks;
	ForBlocks(Seen, [&](int bx, int by) { AddMarks(Seen, bx, by, Marks); });
	const auto Found = std::ranges::find_if(Marks.rbegin(), Marks.rend(), [=](const TShownMark &One) { return std::abs(x - One.x) <= NearMark && std::abs(y - One.y) <= NearMark; }); // the uppermost
	return Found != Marks.rend() ? std::optional(Found->Its) : std::nullopt;
}

std::string ModMarkTextAt(const ui::TMinimapAt &Its, int x, int y)
{
	std::string Text;
	ForModMarks(TSeen(Its.View, Its.Area.Width, Its.Area.Height), [&](const mods::TMark &One, int MarkX, int MarkY) {
		if (std::abs(x - MarkX) <= NearMark && std::abs(y - MarkY) <= NearMark) Text = One.Look.Text; // the uppermost
	});
	return Text;
}

void WalkToMinimap(const ui::TMinimapAt &Its, int x, int y)
{
	const TSeen Seen(Its.View, Its.Area.Width, Its.Area.Height);
	const std::optional<TMark> Mark = MinimapMarkAt(Its, x, y);
	const TCoordinate Place = PlaceAt(Seen, x, y);
	switch (PlayerState().SetDestination(Mark ? Mark->x : Place.x, Mark ? Mark->y : Place.y, Place.z, false, false)) {
	case 1: Communication().SendWalk(); break;
	case 2: Communication().SendStopWalk(); break;
	default: break;
	}
}

void OpenMinimapMenu(const ui::TMinimapAt &Its, int x, int y)
{
	const TSeen Seen(Its.View, Its.Area.Width, Its.Area.Height);
	auto Data = std::make_unique<TMarkMenuData>();
	Data->Coordinate = PlaceAt(Seen, x, y);
	Data->Mark = MinimapMarkAt(Its, x, y).value_or(TMark());
	Interaction().AddMessage(MESSAGE_MARK_MENU, reinterpret_cast<std::intptr_t>(Data.release()), 0); // the menu deletes it
}

} // namespace patella

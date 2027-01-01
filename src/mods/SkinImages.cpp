#include "mods/SkinImages.h"

#include <algorithm>
#include <format>
#include <initializer_list>
#include <iterator>
#include <utility>

namespace patella::mods {

namespace {

constexpr TSkinImage Table[] = {
	{"ui/background", {"background"}},
	{"ui/window", {"window"}},
	{"ui/frame", {"frame"}},
	{"ui/panel", {"panel"}},
	{"ui/console", {"console"}},
	{"ui/console-text", {"console-text"}},
	{"ui/border", {"border"}},
	{"ui/splitter", {"splitter"}},
	{"ui/line", {"line"}},
	{"ui/line-vertical", {"line-vertical"}},
	{"ui/menu", {"menu"}},
	{"ui/field", {"field"}},
	{"ui/field-shut", {"field-shut"}},
	{"ui/list", {"list"}},
	{"ui/box", {"box"}},
	{"ui/drop-area", {"drop-area"}},
	{"ui/states", {"states"}},
	{"ui/states-edge", {"states-edge"}},
	{"ui/slot", {"slot"}},
	{"ui/slot-body", {"slot-body"}},
	{"ui/slot-highlight", {"slot-highlight"}},
	{"ui/slot-blessed", {"slot-blessed"}},
	{"ui/resizer", {"resizer"}},
	{"ui/kills-many", {"kills-many"}},
	{"ui/kills-few", {"kills-few"}},
	{"ui/kills-last", {"kills-last"}},
	{"ui/compass", {"compass"}},
	{"ui/minimap-ring", {"minimap-ring"}},
	{"ui/check-frame", {"check-frame"}},
	{"ui/progress", {"progress"}},
	{"ui/progress-filled", {"progress-filled"}},
	{"ui/bar-back", {"bar-back"}},
	{"ui/bar-health", {"bar-health"}},
	{"ui/bar-mana", {"bar-mana"}},
	{"ui/scroll-back", {"scroll-back"}},
	{"ui/scroll-back-wide", {"scroll-back-wide"}},
	{"ui/scroll-bar", {"scroll-bar"}},
	{"ui/scroll-bar-wide", {"scroll-bar-wide"}},
	{"ui/edit-list", {"edit-list"}},
	{"ui/tab", {"tab", "tab-active"}},
	{"ui/check", {"check-off", "check-on"}},
	{"ui/tabs-left", {"tabs-left", "tabs-left-down", "tabs-left-unread", "tabs-left-flashing"}},
	{"ui/tabs-right", {"tabs-right", "tabs-right-down", "tabs-right-unread", "tabs-right-flashing"}},
	{"ui/button", {"button", "button-down"}},
	{"ui/small-button", {"small-button", "small-button-down"}},
	{"ui/medium-button", {"medium-button", "medium-button-down"}},
	{"ui/large-button", {"large-button", "large-button-down"}},
	{"ui/icon-button", {"icon-button", "icon-button-down"}},
	{"ui/color-button", {"color-button", "color-button-down"}},
	{"ui/scroll-up", {"scroll-up", "scroll-up-down"}},
	{"ui/scroll-down", {"scroll-down", "scroll-down-down"}},
	{"ui/scroll-left", {"scroll-left", "scroll-left-down"}},
	{"ui/scroll-right", {"scroll-right", "scroll-right-down"}},
	{"buttons/offensive", {"offensive", "offensive-down"}},
	{"buttons/balanced", {"balanced", "balanced-down"}},
	{"buttons/defensive", {"defensive", "defensive-down"}},
	{"buttons/stand", {"stand", "stand-down"}},
	{"buttons/chase", {"chase", "chase-down"}},
	{"buttons/secure", {"secure", "secure-down"}},
	{"buttons/options", {"options", "options-down"}},
	{"buttons/help", {"help", "help-down"}},
	{"buttons/zoom-in", {"zoom-in", "zoom-in-down"}},
	{"buttons/zoom-out", {"zoom-out", "zoom-out-down"}},
	{"buttons/floor-up", {"floor-up", "floor-up-down"}},
	{"buttons/floor-down", {"floor-down", "floor-down-down"}},
	{"buttons/close", {"close", "close-down"}},
	{"buttons/minimize", {"minimize", "minimize-down"}},
	{"buttons/restore", {"restore", "restore-down"}},
	{"buttons/up", {"up", "up-down"}},
	{"buttons/channel-new", {"channel-new", "channel-new-down"}},
	{"buttons/channel-close", {"channel-close", "channel-close-down"}},
	{"buttons/server-messages", {"server-messages", "server-messages-down"}},
	{"buttons/say", {"say", "say-down"}},
	{"buttons/whisper", {"whisper", "whisper-down"}},
	{"buttons/yell", {"yell", "yell-down"}},
	{"buttons/outfit-previous", {"outfit-previous", "outfit-previous-down"}},
	{"buttons/outfit-next", {"outfit-next", "outfit-next-down"}},
	{"buttons/ignore", {"ignore", "ignore-down", "ignore-throttled"}},
	{"buttons/stop", {"stop", "stop-down"}},
	{"buttons/expert", {"expert", "expert-down", "expert-off"}},
	{"buttons/secure-wide", {"secure-wide", "secure-wide-down"}},
	{"buttons/dove", {"dove", "dove-down"}},
	{"buttons/white-hand", {"white-hand", "white-hand-down"}},
	{"buttons/yellow-hand", {"yellow-hand", "yellow-hand-down"}},
	{"buttons/red-fist", {"red-fist", "red-fist-down"}},
	{"buttons/battle", {"button-battle", "button-battle-down"}},
	{"buttons/quests", {"button-quests", "button-quests-down"}},
	{"buttons/vip", {"button-vip", "button-vip-down"}},
	{"buttons/leave", {"button-leave", "button-leave-down"}},
	{"buttons/skills", {"button-skills", "button-skills-down"}},
	{"buttons/row-options", {"button-options", "button-options-down"}},
	{"buttons/kills", {"button-kills", "button-kills-down"}},
	{"buttons/store", {"store", "store-down"}},
	{"buttons/store-inbox", {"store-inbox", "store-inbox-down"}},
	{"buttons/experience-boost", {"experience-boost", "experience-boost-down"}},
	{"icons/health", {"icon-health"}},
	{"icons/mana", {"icon-mana"}},
	{"icons/skills", {"icon-skills"}},
	{"icons/battle", {"icon-battle"}},
	{"icons/vip", {"icon-vip"}},
	{"icons/trade", {"icon-trade"}},
	{"icons/kills", {"icon-kills"}},
	{"icons/mod", {"icon-mod"}},
	{"icons/lag-low", {"lag-low"}},
	{"icons/lag-medium", {"lag-medium"}},
	{"icons/lag-heavy", {"lag-heavy"}},
	{"icons/blessing", {"blessing"}},
	{"slots/ammo", {"empty-ammo"}},
	{"slots/back", {"empty-back"}},
	{"slots/body", {"empty-body"}},
	{"slots/feet", {"empty-feet"}},
	{"slots/finger", {"empty-finger"}},
	{"slots/head", {"empty-head"}},
	{"slots/left", {"empty-left"}},
	{"slots/legs", {"empty-legs"}},
	{"slots/neck", {"empty-neck"}},
	{"slots/right", {"empty-right"}},
	{"spells/groups", {"spell-groups"}},
	{"spells/spells", {"spells"}},
	{"states/bleeding", {"state-bleeding"}},
	{"states/burning", {"state-burning"}},
	{"states/cursed", {"state-cursed"}},
	{"states/dazzled", {"state-dazzled"}},
	{"states/drowning", {"state-drowning"}},
	{"states/drunk", {"state-drunk"}},
	{"states/electrified", {"state-electrified"}},
	{"states/fighting", {"state-fighting"}},
	{"states/freezing", {"state-freezing"}},
	{"states/guildWar", {"state-guildWar"}},
	{"states/hasted", {"state-hasted"}},
	{"states/manaShield", {"state-manaShield"}},
	{"states/paralysed", {"state-paralysed"}},
	{"states/poisoned", {"state-poisoned"}},
	{"states/protectionZone", {"state-protectionZone"}},
	{"states/protectionZoneBlock", {"state-protectionZoneBlock"}},
	{"states/strengthened", {"state-strengthened"}},
	{"states/skull-1", {"state-skull-1"}},
	{"states/skull-2", {"state-skull-2"}},
	{"states/skull-3", {"state-skull-3"}},
	{"states/skull-4", {"state-skull-4"}},
	{"states/skull-5", {"state-skull-5"}},
	{"states/skull-6", {"state-skull-6"}},
	{"skulls/1", {"skull-1"}},
	{"skulls/2", {"skull-2"}},
	{"skulls/3", {"skull-3"}},
	{"skulls/4", {"skull-4"}},
	{"skulls/5", {"skull-5"}},
	{"skulls/6", {"skull-6"}},
	{"shields/1", {"shield-1"}},
	{"shields/2", {"shield-2"}},
	{"shields/3", {"shield-3"}},
	{"shields/4", {"shield-4"}},
	{"shields/5", {"shield-5"}},
	{"shields/6", {"shield-6"}},
	{"shields/7", {"shield-7"}},
	{"shields/8", {"shield-8"}},
	{"shields/9", {"shield-9"}},
	{"emblems/1", {"emblem-1"}},
	{"emblems/2", {"emblem-2"}},
	{"emblems/3", {"emblem-3"}},
	{"emblems/4", {"emblem-4"}},
	{"emblems/5", {"emblem-5"}},
	{"vip/1", {"vip-1"}},
	{"vip/2", {"vip-2"}},
	{"vip/3", {"vip-3"}},
	{"vip/4", {"vip-4"}},
	{"vip/5", {"vip-5"}},
	{"vip/6", {"vip-6"}},
	{"vip/7", {"vip-7"}},
	{"vip/8", {"vip-8"}},
	{"vip/9", {"vip-9"}},
	{"vip/10", {"vip-10"}},
	{"hints/0", {"hint-picture-0"}},
	{"hints/1", {"hint-picture-1"}},
	{"hints/2", {"hint-picture-2"}},
	{"hints/3", {"hint-picture-3"}},
	{"hints/4", {"hint-picture-4"}},
	{"hints/5", {"hint-picture-5"}},
	{"hints/6", {"hint-picture-6"}},
	{"hints/7", {"hint-picture-7"}},
	{"hints/8", {"hint-picture-8"}},
	{"hints/9", {"hint-picture-9"}},
	{"hints/10", {"hint-picture-10"}},
	{"hints/11", {"hint-picture-11"}},
	{"hints/12", {"hint-picture-12"}},
	{"marks/0", {"mark-0"}, true},
	{"marks/1", {"mark-1"}, true},
	{"marks/2", {"mark-2"}, true},
	{"marks/3", {"mark-3"}, true},
	{"marks/4", {"mark-4"}, true},
	{"marks/5", {"mark-5"}, true},
	{"marks/6", {"mark-6"}, true},
	{"marks/7", {"mark-7"}, true},
	{"marks/8", {"mark-8"}, true},
	{"marks/9", {"mark-9"}, true},
	{"marks/10", {"mark-10"}, true},
	{"marks/11", {"mark-11"}, true},
	{"marks/12", {"mark-12"}, true},
	{"marks/13", {"mark-13"}, true},
	{"marks/14", {"mark-14"}, true},
	{"marks/15", {"mark-15"}, true},
	{"marks/16", {"mark-16"}, true},
	{"marks/17", {"mark-17"}, true},
	{"marks/18", {"mark-18"}, true},
	{"marks/19", {"mark-19"}, true},
	{"map/skull-1", {"map-skull-1"}, true},
	{"map/skull-2", {"map-skull-2"}, true},
	{"map/skull-3", {"map-skull-3"}, true},
	{"map/skull-4", {"map-skull-4"}, true},
	{"map/skull-5", {"map-skull-5"}, true},
	{"map/skull-6", {"map-skull-6"}, true},
	{"map/shield-1", {"map-shield-1"}, true},
	{"map/shield-2", {"map-shield-2"}, true},
	{"map/shield-3", {"map-shield-3"}, true},
	{"map/shield-4", {"map-shield-4"}, true},
	{"map/shield-5", {"map-shield-5"}, true},
	{"map/shield-6", {"map-shield-6"}, true},
	{"map/shield-7", {"map-shield-7"}, true},
	{"map/shield-8", {"map-shield-8"}, true},
	{"map/shield-9", {"map-shield-9"}, true},
	{"map/emblem-1", {"map-emblem-1"}, true},
	{"map/emblem-2", {"map-emblem-2"}, true},
	{"map/emblem-3", {"map-emblem-3"}, true},
	{"map/emblem-4", {"map-emblem-4"}, true},
	{"map/emblem-5", {"map-emblem-5"}, true},
	{"map/helpers", {"map-helpers"}, true},
	{"map/summon-own", {"map-summon-own"}, true},
	{"map/summon-other", {"map-summon-other"}, true},
	{"map/bubble-1", {"map-bubble-1"}, true},
	{"map/bubble-2", {"map-bubble-2"}, true},
	{"map/bubble-3", {"map-bubble-3"}, true},
	{"map/bubble-5", {"map-bubble-5"}, true},
	{"map/mark-highlight", {"map-mark-highlight"}, true},
	{"cursors/arrow", {"cursor-arrow"}, true},
	{"cursors/resize", {"cursor-resize"}, true},
	{"cursors/use", {"cursor-use"}, true},
	{"cursors/help", {"cursor-help"}, true},
};

// All images together, which are one image of the surface.
constexpr int MaxWidth = 1024, MaxHeight = 3072;

using TParts = ui::TSkinParts;

// Its parts over an area, as ui/Skin.cpp draws them: corners once, edges and the middle repeated.
class TCanvas {
public:
	TCanvas(const ui::TPixels &ItsFrom, ui::TPixels &ItsTo, int ItsTop) : From(ItsFrom), To(ItsTo), Top(ItsTop) {}
	void Color(int x, int y, int Width, int Height, std::uint32_t Its)
	{
		for (int Row = y; Row < y + Height; ++Row)
			for (int Column = x; Column < x + Width; ++Column) Pixel(Column, Row) = Its;
	}
	void Fill(const ui::TArea &Part, int x, int y, int Width, int Height)
	{
		if (Part.Width <= 0 || Part.Height <= 0) return;
		for (int Row = 0; Row < Height; ++Row)
			for (int Column = 0; Column < Width; ++Column) {
				const int FromX = Part.x + Column % Part.Width, FromY = Part.y + Row % Part.Height;
				if (FromX < 0 || FromY < 0 || FromX >= From.Width || FromY >= From.Height) continue;
				if (const std::uint32_t Its = From.Colors[Index(FromX, FromY, From.Width)]; Its != 0) Pixel(x + Column, y + Row) = Its;
			}
	}

private:
	static std::size_t Index(int x, int y, int Width) { return static_cast<std::size_t>(y) * static_cast<std::size_t>(Width) + static_cast<std::size_t>(x); }
	std::uint32_t &Pixel(int x, int y) { return To.Colors[Index(x, Top + y, To.Width)]; }

	const ui::TPixels &From;
	ui::TPixels &To;
	int Top;
};

struct TSize {
	int Width = 0, Height = 0;
};

// Large enough for each part once.
TSize SizeOf(const TParts &Its)
{
	const TBorder Border = BorderOf(Its);
	int Width = 0, Height = 0;
	for (const auto Part : {TParts::Top, TParts::Middle, TParts::Bottom}) Width = (std::max)(Width, Its.Areas[Part].Width);
	for (const auto Part : {TParts::Left, TParts::Middle, TParts::Right}) Height = (std::max)(Height, Its.Areas[Part].Height);
	return {Border.Left + Width + Border.Right, Border.Top + Height + Border.Bottom};
}

void Paint(TCanvas To, const TParts &Its, TSize Size)
{
	const TBorder Border = BorderOf(Its);
	const auto &Areas = Its.Areas;
	const int InnerWidth = Size.Width - Border.Left - Border.Right, InnerHeight = Size.Height - Border.Top - Border.Bottom;
	if (Its.Fill != 0) To.Color(Border.Left, Border.Top, InnerWidth, InnerHeight, Its.Fill);
	To.Fill(Areas[TParts::Middle], Border.Left, Border.Top, InnerWidth, InnerHeight);
	const auto Down = [&](std::size_t Part, std::size_t First, std::size_t Last, int x) { To.Fill(Areas[Part], x, Areas[First].Height, Areas[Part].Width, Size.Height - Areas[First].Height - Areas[Last].Height); };
	const auto Across = [&](std::size_t Part, std::size_t First, std::size_t Last, int y) { To.Fill(Areas[Part], Areas[First].Width, y, Size.Width - Areas[First].Width - Areas[Last].Width, Areas[Part].Height); };
	const auto Corner = [&](std::size_t Part, bool IsRight, bool IsBelow) {
		const ui::TArea &Area = Areas[Part];
		To.Fill(Area, IsRight ? Size.Width - Area.Width : 0, IsBelow ? Size.Height - Area.Height : 0, Area.Width, Area.Height);
	};
	Down(TParts::Left, TParts::TopLeft, TParts::BottomLeft, 0);
	Down(TParts::Right, TParts::TopRight, TParts::BottomRight, Size.Width - Areas[TParts::Right].Width);
	Across(TParts::Top, TParts::TopLeft, TParts::TopRight, 0);
	Across(TParts::Bottom, TParts::BottomLeft, TParts::BottomRight, Size.Height - Areas[TParts::Bottom].Height);
	Corner(TParts::TopLeft, false, false);
	Corner(TParts::TopRight, true, false);
	Corner(TParts::BottomLeft, false, true);
	Corner(TParts::BottomRight, true, true);
}

std::array<ui::TArea, TParts::Count> Cut(int x, int y, int Width, int Height, const TBorder &Border)
{
	std::array<ui::TArea, TParts::Count> Areas;
	const std::array Lefts{x, x + Border.Left, x + Width - Border.Right}, Widths{Border.Left, Width - Border.Left - Border.Right, Border.Right};
	const std::array Tops{y, y + Border.Top, y + Height - Border.Bottom}, Heights{Border.Top, Height - Border.Top - Border.Bottom, Border.Bottom};
	for (std::size_t Row = 0; Row < 3; ++Row)
		for (std::size_t Column = 0; Column < 3; ++Column)
			if (Widths[Column] > 0 && Heights[Row] > 0) Areas[Row * 3 + Column] = {Lefts[Column], Tops[Row], Widths[Column], Heights[Row]};
	return Areas;
}

} // namespace

std::span<const TSkinImage> SkinImages() { return Table; }

TBorder BorderOf(const TParts &Parts)
{
	const auto Most = [&Parts](int ui::TArea::*Side, std::initializer_list<std::size_t> Of) {
		int Result = 0;
		for (const std::size_t Part : Of) Result = (std::max)(Result, Parts.Areas[Part].*Side);
		return Result;
	};
	return {Most(&ui::TArea::Height, {TParts::TopLeft, TParts::Top, TParts::TopRight}), Most(&ui::TArea::Width, {TParts::TopRight, TParts::Right, TParts::BottomRight}),
		Most(&ui::TArea::Height, {TParts::BottomLeft, TParts::Bottom, TParts::BottomRight}), Most(&ui::TArea::Width, {TParts::TopLeft, TParts::Left, TParts::BottomLeft})};
}

ui::TPixels ComposeImage(const ui::TPixels &From, std::span<const TParts> States)
{
	TSize Size;
	for (const TParts &Its : States) {
		const auto [Width, Height] = SizeOf(Its);
		Size = {(std::max)(Size.Width, Width), (std::max)(Size.Height, Height)};
	}
	if (Size.Width == 0 || Size.Height == 0) return {};
	ui::TPixels Result;
	Result.Width = Size.Width;
	Result.Height = Size.Height * static_cast<int>(States.size());
	Result.Colors.resize(static_cast<std::size_t>(Result.Width) * static_cast<std::size_t>(Result.Height));
	int Top = 0;
	for (const TParts &Its : States) {
		Paint({From, Result, Top}, Its, Size);
		Top += Size.Height;
	}
	return Result;
}

std::expected<ui::TLetters, std::string> LettersOf(const TImageFile &File, ui::TPixels Pixels)
{
	constexpr int PerLine = 32, Rows = 7, Most = 64;
	ui::TLetters Its;
	const int Width = Pixels.Width / PerLine, Height = Pixels.Height / Rows;
	if (Width <= 0 || Height <= 0 || Pixels.Width % PerLine != 0 || Pixels.Height % Rows != 0 || Width > Most || Height > Most)
		return std::unexpected(std::format("it has {}x{} pixels, and must have {} letters in each of {} rows", Pixels.Width, Pixels.Height, PerLine, Rows));
	if (!File.Widths.empty() && (File.Widths.size() != Its.Widths.size() || std::ranges::any_of(File.Widths, [Width](int One) { return One < 0 || One > Width; })))
		return std::unexpected(std::format("\"widths\" are {} numbers, each at most {}", Its.Widths.size(), Width));
	Its.PerLine = PerLine;
	Its.CellWidth = Width;
	Its.CellHeight = Height;
	for (std::size_t Letter = 0; Letter < Its.Widths.size(); ++Letter) {
		const int AtX = static_cast<int>(Letter) % PerLine * Width, AtY = static_cast<int>(Letter) / PerLine * Height;
		int Right = 0, Bottom = 0;
		for (int y = 0; y < Height; ++y)
			for (int x = 0; x < Width; ++x)
				if (Pixels.Colors[static_cast<std::size_t>(AtY + y) * static_cast<std::size_t>(Pixels.Width) + static_cast<std::size_t>(AtX + x)] >> 24 != 0) {
					Right = (std::max)(Right, x + 1);
					Bottom = y + 1;
				}
		Its.Widths[Letter] = File.Widths.empty() ? (std::min)(Right + 1, Width) : File.Widths[Letter];
		Its.Heights[Letter] = (std::max)(Bottom, 1);
		Its.Height = (std::max)(Its.Height, Bottom);
	}
	if (Its.Height == 0) return std::unexpected("there is no letter in it");
	Its.LineHeight = File.Line > 0 ? File.Line : Its.Height;
	Its.Image = std::move(Pixels);
	return Its;
}

std::string TImageSet::Add(const TSkinImage &Its, const TImageFile &File, ui::TPixels Pixels, const TBorder &Own)
{
	const int Rows = static_cast<int>(Its.Count()) + (File.HasHover ? 1 : 0);
	if (Pixels.Width <= 0 || Pixels.Height < Rows || Pixels.Height % Rows != 0) return std::format("it is {} pixels high, and has {} pictures below each other", Pixels.Height, Rows);
	const TBorder Border = File.Border.value_or(Own);
	if (Border.Left + Border.Right > Pixels.Width || Border.Top + Border.Bottom > Pixels.Height / Rows)
		return std::format("its border is wider than a picture of {}x{} pixels", Pixels.Width, Pixels.Height / Rows);
	if (Pixels.Width > MaxWidth) return std::format("it is wider than {} pixels", MaxWidth);
	int AtX = x, AtY = y;
	if (AtX + Pixels.Width > MaxWidth) {
		AtX = 0;
		AtY += RowHeight;
	}
	if (AtY + Pixels.Height > MaxHeight) return "there is no room left for it: the skin's images are too large";
	TPlaced New{std::move(Pixels), {Its.States.begin(), Its.States.begin() + static_cast<std::ptrdiff_t>(Its.Count())}, Border, File.HasHover, AtX, AtY};
	RowHeight = AtY == y ? (std::max)(RowHeight, New.Pixels.Height) : New.Pixels.Height;
	x = AtX + New.Pixels.Width;
	y = AtY;
	Width = (std::max)(Width, x);
	Images.push_back(std::move(New));
	return {};
}

void TImageSet::Paint(ui::TPixels &Out, const TPlaced &Its, std::size_t State, const TParts &Parts, std::uint32_t Hole)
{
	const int Height = Its.Pixels.Height / (static_cast<int>(Its.Skins.size()) + (Its.HasHover ? 1 : 0));
	const auto Own = Cut(0, static_cast<int>(State) * Height, Its.Pixels.Width, Height, Its.Border);
	const TBorder Inner = BorderOf(Parts);
	for (std::size_t Part = 0; Part < TParts::Count; ++Part) {
		const ui::TArea &From = Own[Part], &To = Parts.Areas[Part];
		// An edge and the middle are repeated: they may be longer there.
		const bool IsColumn = Part % 3 == 1, IsRow = Part / 3 == 1;
		if (From.Width <= 0 || From.Height <= 0 || (!IsColumn && From.Width != To.Width) || (!IsRow && From.Height != To.Height)) continue;
		// Where it begins in the image: beside a corner that is less wide than the border it begins before the middle.
		const bool IsMiddle = Part == TParts::Middle;
		const int Left = IsColumn ? (IsMiddle ? Inner.Left : Parts.Areas[Part - 1].Width) - Its.Border.Left : 0, Top = IsRow ? (IsMiddle ? Inner.Top : Parts.Areas[Part - 3].Height) - Its.Border.Top : 0;
		const auto In = [](int At, int Size) { return At < 0 ? At : At % Size; };
		for (int Row = 0; Row < To.Height; ++Row)
			for (int Column = 0; Column < To.Width; ++Column) {
				const int AtX = To.x + Column, AtY = To.y + Row;
				if (AtX < 0 || AtY < 0 || AtX >= Out.Width || AtY >= Out.Height) continue;
				const std::uint32_t Color = Its.Pixels.Colors[static_cast<std::size_t>(From.y + In(Row + Top, From.Height)) * static_cast<std::size_t>(Its.Pixels.Width) + static_cast<std::size_t>(From.x + In(Column + Left, From.Width))], Alpha = Color >> 24;
				const auto Whole = [&](int Shift) { return (std::min)((Color >> Shift & 255U) * 255U / Alpha, 255U) << Shift; };
				Out.Colors[static_cast<std::size_t>(AtY) * static_cast<std::size_t>(Out.Width) + static_cast<std::size_t>(AtX)] = Alpha < 128 ? Hole : 0xFF000000U | Whole(16) | Whole(8) | Whole(0);
			}
	}
}

void TImageSet::Clear() { *this = {}; }

void TImageSet::AppendTo(ui::TPixels &Under)
{
	Places.clear();
	if (Images.empty()) return;
	ui::TPixels All;
	All.Width = (std::max)(Under.Width, Width);
	All.Height = Under.Height + y + RowHeight;
	All.Colors.resize(static_cast<std::size_t>(All.Width) * static_cast<std::size_t>(All.Height));
	const auto Copy = [&All](const ui::TPixels &From, int AtX, int AtY) {
		for (int Row = 0; Row < From.Height; ++Row)
			std::copy_n(From.Colors.begin() + static_cast<std::ptrdiff_t>(Row) * From.Width, From.Width, All.Colors.begin() + static_cast<std::ptrdiff_t>(AtY + Row) * All.Width + AtX);
	};
	Copy(Under, 0, 0);
	for (const TPlaced &Its : Images) {
		const int Top = Under.Height + Its.y, Height = Its.Pixels.Height / (static_cast<int>(Its.Skins.size()) + (Its.HasHover ? 1 : 0));
		Copy(Its.Pixels, Its.x, Top);
		for (std::size_t State = 0; State < Its.Skins.size(); ++State) {
			TParts &Parts = Places[Its.Skins[State]];
			Parts.Areas = Cut(Its.x, Top + static_cast<int>(State) * Height, Its.Pixels.Width, Height, Its.Border);
			if (State == 0 && Its.HasHover) Parts.Hover = Cut(Its.x, Top + static_cast<int>(Its.Skins.size()) * Height, Its.Pixels.Width, Height, Its.Border);
		}
	}
	Under = std::move(All);
}

const TParts *TImageSet::Find(std::string_view Skin) const
{
	const auto Its = Places.find(Skin);
	return Its == Places.end() ? nullptr : &Its->second;
}

} // namespace patella::mods

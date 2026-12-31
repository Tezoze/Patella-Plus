// Page.h: a page of a mod: a window's inside, written in RML and RCSS. All that the rest of the client sees of the pages; no
// RmlUi in it. Text is UTF-8. Used on one thread. No exception leaves a function of IPage.

#pragma once

#include "mods/Json.h"
#include "platform/Surface.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace patella::ui {

// ---- The values a page shows ----

using TValue = mods::TJson; // text, number, boolean, list, table

inline constexpr std::size_t MaxPageText = 16384; // bytes of one text that is shown or typed

// One ui.data; may be shown by more than one page. The kind of a field is fixed when it is made; an empty list may also stand for
// an empty table.
class TPageData {
public:
	enum class TKind { Text,
		Number,
		Truth,
		List,
		Table };
	struct TField {
		TValue Value;
		TKind Kind;
		std::uint64_t Version = 1; // counts up with each change
	};

	explicit TPageData(std::map<std::string, TValue> Fields);
	[[nodiscard]] const TValue *Find(std::string_view Name) const;
	std::string Set(std::string_view Name, TValue Value); // not empty: why not
	[[nodiscard]] std::string NoSuchField(std::string_view Name) const;

	// For the pages. A field stays where it is as long as this lives.
	[[nodiscard]] std::map<std::string, TField, std::less<>> &All() { return Fields; }
	[[nodiscard]] const std::map<std::string, TField, std::less<>> &All() const { return Fields; }

private:
	std::map<std::string, TField, std::less<>> Fields;
};

// Why a field or an action can't have this name; empty: it can.
[[nodiscard]] std::string WrongName(std::string_view Name);

// ---- What the client gives to the pages ----

// Colours as the surface has them: D3DCOLORs, each multiplied by its alpha.
struct TPixels {
	int Width = 0, Height = 0;
	std::vector<std::uint32_t> Colors;
};

inline constexpr int MaxPictureSize = 1024; // of a mod's PNG, each side

enum class TPageFont : std::uint8_t { Smooth,
	Sharp,
	Bordered,
	Small };
inline constexpr std::size_t PageFonts = 4;

// One of the client's fonts. The letters 33 to 127 are the first 95, those from 128 on follow.
struct TLetters {
	TPixels Image; // grey on nothing
	int PerLine = 0, CellWidth = 0, CellHeight = 0;
	std::array<int, 224> Widths{}, Heights{};
	int Spacing = 0; // between two letters
	int Height = 0;  // of the highest letter
	int LineHeight = 0;
};

struct TArea {
	int x = 0, y = 0, Width = 0, Height = 0;
	bool operator==(const TArea &) const = default;
};

// A frame of the client: places in its picture of skins. Corners are drawn once, edges and the middle repeated.
struct TSkinParts {
	enum : std::size_t { TopLeft,
		Top,
		TopRight,
		Left,
		Middle,
		Right,
		BottomLeft,
		Bottom,
		BottomRight,
		Count };                                   // NOLINT(cppcoreguidelines-use-enum-class): indices
	std::array<TArea, Count> Areas;                // 0 wide: none
	std::uint32_t Fill = 0;                        // under the middle
	std::optional<std::array<TArea, Count>> Hover; // instead of Areas under the mouse
};

// An item or an outfit as the client would draw it now.
struct TThing {
	struct TPart {
		int Sprite = 0, Mask = 0; // Mask 0: the colours stay
		int Column = 1, Row = 1;  // from the bottom right corner, which is 1, 1
	};
	int ExactSize = 32;                    // pixels that the box shows
	std::vector<TPart> Parts;              // in the order of drawing
	std::array<std::uint32_t, 4> Colors{}; // head, body, legs, feet: 0xRRGGBB
	std::string Count;                     // in the bottom right corner
	bool CountAtTop = false;               // in the top right corner instead
};

struct TOutfit {
	int Type = 0, Head = 0, Body = 0, Legs = 0, Feet = 0, Addons = 0;
};

// What a map of the island shows.
struct TMinimapView {
	std::optional<std::array<int, 3>> At; // the middle's place in the world; none: the player's
	int Zoom = 2;                         // 1, 2, 4 or 8: so many pixels are two fields
	bool CanPan = false;                  // the page moves it with the left button; a click still walks
	bool operator==(const TMinimapView &) const = default;
};
inline constexpr int MaxMinimapSize = 4096; // in pixels, each side

// All else that such a picture was made of, to see whether it is still right.
struct TMinimapState {
	std::array<int, 3> Centre{-1, -1, -1}, Player{-1, -1, -1};
	unsigned Changes = 0; // of the map and of the client's files
	bool HasHighlight = false;
	bool operator==(const TMinimapState &) const = default;
};

// A line of one of the console's channels.
struct TChatLine {
	int Id = 0; // a later one has a higher number
	std::string Text;
	std::string Kind;    // what gives it its colour: mods/ClientWindows.cpp has the words
	bool IsFlat = false; // its second line isn't moved to the right
};
// Which lines there are.
struct TChatState {
	int First = 0, Last = 0; // the numbers of the oldest one and the newest
	int Count = 0;
	unsigned Version = 0; // another one: all lines are others, or look so
	bool operator==(const TChatState &) const = default;
};

// The client's pictures and what else the pages need of it. False: there is none.
class IPictures {
public:
	IPictures() = default;
	IPictures(const IPictures &) = delete;
	IPictures &operator=(const IPictures &) = delete;
	virtual ~IPictures() = default;

	virtual unsigned Generation() = 0; // another one: the client's files were read again
	virtual std::uint64_t Frame() = 0; // another one: what was drawn before is on the screen
	virtual bool IsSmooth() = 0;       // sprites that are drawn larger or smaller
	virtual bool Letters(TPageFont Font, TLetters &Out) = 0;
	virtual bool Skins(TPixels &Out) = 0;
	virtual bool Skin(std::string_view Name, TSkinParts &Out) = 0;
	virtual bool Sprite(int Number, std::span<std::uint32_t, 1024> Out) = 0;
	virtual bool Item(int Id, int Count, TThing &Out) = 0;
	virtual bool Outfit(const TOutfit &Outfit, TThing &Out) = 0;
	virtual bool Creature(std::uint32_t Id, TThing &Out) = 0; // only one that a mod may see
	// Out is drawn anew where State isn't that of now any more, and State is then. False: there is no map.
	virtual bool Minimap(const TMinimapView &View, int Width, int Height, TMinimapState &State, TPixels &Out) = 0;
	// Out: the lines after State.Last; all of them where State's Version isn't that of now. State is then that of now. False: there is
	// no such channel.
	virtual bool ChatLines(std::string_view Channel, TChatState &State, std::vector<TChatLine> &Out) = 0;
	virtual bool Png(std::string_view Bytes, TPixels &Out) = 0;
	virtual std::string ClipboardText() = 0;
	virtual void SetClipboardText(std::string_view Text) = 0;
};

// What the player types into a <secret/> of the modules' screen: the account and the password, and the server that gets them. It is
// the client's own memory, and no module sees more of it than whether it is empty, or changes it.
class ISecrets {
public:
	ISecrets() = default;
	ISecrets(const ISecrets &) = delete;
	ISecrets &operator=(const ISecrets &) = delete;
	virtual ~ISecrets() = default;

	virtual std::string *Text(std::string_view Name) = 0; // Windows-1252; nullptr: nobody asks for it now
	virtual int Most(std::string_view Name) = 0;          // letters
	virtual bool TakesDigitsOnly(std::string_view Name) = 0;
	virtual bool IsReadable(std::string_view Name) = 0; // by the player: letters, and no stars
	[[nodiscard]] virtual unsigned Changes() const = 0; // another number: not by the player's keys
};
void Wipe(std::string &Its) noexcept; // its letters, too, and not only its length

// TSurface's functions for the pages.
class IPainter {
public:
	IPainter() = default;
	IPainter(const IPainter &) = delete;
	IPainter &operator=(const IPainter &) = delete;
	virtual ~IPainter() = default;

	virtual int CreatePageImage(int Width, int Height, const std::uint32_t *Pixels, bool Smooth) = 0;
	virtual void UpdatePageImage(int Image, int x, int y, int Width, int Height, const std::uint32_t *Pixels) = 0;
	virtual void FreePageImage(int Image) = 0;
	virtual void DrawPage(std::span<const TPageVertex> Vertices, std::span<const int> Indices, float x, float y, int Image, patella::platform::TEdgeRect Clip) = 0;
	virtual unsigned PageImageGeneration() = 0;
};

// ---- A page ----

struct TPageAction {
	std::string Name;
	std::vector<TValue> Arguments;
	bool IsPress = false; // the answer to a click, or to Return in a text field
	bool IsSame = false;  // the same click or key as that of the action before it
};

struct TPageSource {
	std::string FileName;                                                               // "tracker.rml"
	std::function<std::expected<std::string, std::string>(std::string_view Name)> Read; // inside the mod's folder only
	std::shared_ptr<TPageData> Data;                                                    // may be null
	std::vector<std::string> Actions;                                                   // the names a page may use
	bool IsOverlay = false;                                                             // no background; only controls take the mouse
};

enum class TPageKey : std::uint8_t { Escape,
	Return,
	HeldReturn, // its repeats: new lines, but nothing in a field of one line
	Tab,
	Backspace,
	Delete,
	Left,
	Right,
	Up,
	Down,
	Home,
	End,
	PageUp,
	PageDown,
	A,
	C,
	V,
	X };

// The keys that are held while the mouse does something: ev.shift_key, ev.alt_key and ev.ctrl_key of its events.
struct TModifiers {
	bool Shift = false, Alt = false, Control = false;
};

class IPage {
public:
	IPage() = default;
	IPage(const IPage &) = delete;
	IPage &operator=(const IPage &) = delete;
	virtual ~IPage() = default;

	[[nodiscard]] virtual const std::string &Title() const = 0; // of <title>, else the mod's name
	virtual void SetSize(int Width, int Height) = 0;
	// The files of its styles and pictures have changed: they are read again, and all else stays. The answer is what is wrong with
	// them; where the styles are, the old ones stay.
	[[nodiscard]] virtual std::vector<std::string> Restyle() = 0;
	[[nodiscard]] virtual int ContentHeight() = 0;  // at the present width
	[[nodiscard]] virtual std::string Update() = 0; // not empty: why the page must go ("tracker.rml takes too long")
	virtual void Draw(IPainter &Painter, int x, int y, patella::platform::TEdgeRect Clip) = 0;

	// Places are inside the page. Each answers whether a part that takes the mouse is there.
	virtual bool MouseMove(int x, int y) = 0;
	virtual bool LeftButtonDown(int x, int y, TModifiers Held = {}) = 0; // sends the place as a move first
	virtual bool LeftButtonUp(int x, int y, TModifiers Held = {}) = 0;
	virtual bool RightButtonUp(int x, int y, TModifiers Held = {}) = 0; // data-event-rightclick
	// The second of both buttons was let go: data-event-bothclick, wherever they went down. A left button that is held ends without
	// a click.
	virtual void BothButtonsUp(int x, int y) = 0;
	// An item was dragged here and let go: data-event-itemdrop, a press as a click is. ev.item is its id, ev.count how many lie there.
	virtual void DropItem([[maybe_unused]] int x, [[maybe_unused]] int y, [[maybe_unused]] int Id, [[maybe_unused]] int Count) {}
	virtual bool Click(int x, int y) = 0;                     // the event "click" without a press before; the keyboard stays where it is
	virtual bool MouseWheel(int x, int y, int Direction) = 0; // above 0: down
	virtual void MouseLeave() = 0;                            // also ends a held button, without a click
	// The nearest tooltip="..." around that place, at most 255 characters; empty: none.
	[[nodiscard]] virtual std::string TooltipAt(int x, int y) = 0;

	[[nodiscard]] virtual bool HasTextFocus() const = 0;
	virtual void KeyPress(TPageKey Key, bool Shift, bool Control) = 0;
	virtual void Text(std::string_view Utf8) = 0;
	virtual void LeaveText() = 0;
	virtual void EnterText() {} // gives the keyboard to the text field with the attribute "autofocus", if there is one

	[[nodiscard]] virtual std::vector<TPageAction> TakeActions() = 0;  // in order
	[[nodiscard]] virtual std::vector<std::string> TakeMessages() = 0; // mistakes that only show in use, a few of each page
	[[nodiscard]] virtual double TakeSpentMs() = 0;
};

// Before the first page; Pictures lives until EndPages has returned. False: RmlUi refused. Again: nothing happens.
[[nodiscard]] bool StartPages(IPictures &Pictures);
// After the last page.
void EndPages() noexcept;

inline constexpr std::string_view BaseStyleFile = "corelib/style.rcss";
// The style sheet that comes before a page's own, which may change all of it; none before the first call. Pages and screens have it
// from their making or their next Restyle on. It has the limits of a page's own styles. Not empty: what is wrong, and all stays as
// it was. Without memory, too, but that is no fault of the text: std::bad_alloc.
[[nodiscard]] std::string SetBaseStyle(std::string_view Text);
// The same for a skin's, which comes last on every page; empty: none. Pages that are there have it after their Restyle.
[[nodiscard]] std::string SetSkinStyle(std::string_view Text);

[[nodiscard]] std::expected<std::unique_ptr<IPage>, std::string> LoadPage(const TPageSource &Source, std::string_view ModName);

} // namespace patella::ui

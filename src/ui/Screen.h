// Screen.h: the screen of the modules: one page as large as the main window, put together from the files of all modules, in which
// the client draws the parts that are still its own (<part name="console"/>, <map/>). As IPage: no RmlUi in it, UTF-8, one thread,
// and no exception leaves a function.
//
// What is asked for while IParts is called (it must not be, but a part's body may open or close something) is done when the picture
// or the update has ended: such a call answers that all is well, Load and Create with the number that the element will have, and
// a problem comes with TakeMessages. The screen itself may be destroyed then, too: the picture is drawn to its end.

#pragma once

#include "ui/Page.h"

#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace patella::ui {

using TNode = std::uint32_t; // an element; 0: none. A number is never used again

// What the client draws inside the screen. Called while the list is repeated and after a layout; must not call back into the
// screen. What it throws ends there.
class IParts {
public:
	IParts() = default;
	IParts(const IParts &) = delete;
	IParts &operator=(const IParts &) = delete;
	virtual ~IParts() = default;

	virtual void Place(std::string_view Name, std::optional<TArea> Area) = 0; // after each change; none: not shown
	// Area: as in Place, but in the client's window. Clip: what of it is seen; Surface.h's SetPartClip cuts at it.
	virtual void Draw(std::string_view Name, TArea Area, patella::platform::TEdgeRect Clip) = 0;
};

struct TNodeEvent {
	TNode Node = 0;   // the one that listens; of an action that a file names: the number that Load gave for the file
	std::string Kind; // one of Screen.cpp's Kinds
	int MouseX = 0, MouseY = 0;
	TPageAction Action; // Name is empty unless data-event-... named one. Of a change that is listened to: the new value as argument; of a key its name
	TModifiers Held;    // only of click, rightclick, doubleclick, mousedown and mouseup; a move and both buttons don't tell
};

// Of an element with the attribute "help": what the client's help explains there, such as "skills", and where the element is.
struct THelpArea {
	std::string Name;
	TArea Area;
};

struct TMinimapAt {
	TMinimapView View;
	TArea Area;
};

struct TChatAt {
	std::string Channel;
	int Line = 0; // its number; 0: there is none
};

class IScreen : public IPage {
public:
	// Everything is placed anew at the next Update, and nothing more goes to the old ones.
	virtual void SetParts(IParts &Parts) = 0;
	virtual void SetSecrets(ISecrets *Secrets) = 0; // for each <secret/>; nullptr: they take nothing

	// The body's children of Source's file go to the end of Parent (0: the screen itself), its styles after those there are. The
	// number is that of the first element. It stands for the whole file where that has more than one: Find looks into all of
	// them, and Remove takes them all.
	virtual std::expected<TNode, std::string> Load(const TPageSource &Source, TNode Parent) = 0;
	virtual std::expected<TNode, std::string> Create(std::string_view Tag, TNode Parent) = 0;
	virtual std::string Remove(TNode Node) = 0;                         // these answer with the problem, or nothing
	virtual std::string SetText(TNode Node, std::string_view Text) = 0; // text only, never RML
	virtual std::string SetClass(TNode Node, std::string_view Class, bool On) = 0;
	virtual std::string SetStyle(TNode Node, std::string_view Name, std::string_view Value) = 0; // empty: taken away
	virtual std::string SetAttribute(TNode Node, std::string_view Name, std::string_view Value) = 0;
	virtual std::string RemoveAttribute(TNode Node, std::string_view Name) = 0;
	virtual std::string Listen(TNode Node, std::string_view Kind) = 0;
	virtual std::string ToFront(TNode Node) = 0;                             // by z-index; it stays where it is in the tree
	virtual std::string ScrollTo(TNode Node, int y, int Height) = 0;         // no farther than needed to see so much of what is in it
	[[nodiscard]] virtual TNode Find(TNode Inside, std::string_view Id) = 0; // Inside 0: anywhere
	[[nodiscard]] virtual TNode Parent(TNode Node) = 0;                      // 0: the screen itself
	[[nodiscard]] virtual bool IsThere(TNode Node) = 0;
	[[nodiscard]] virtual bool HasPart(std::string_view Name) const = 0; // a <part/> with that name, or a <map/> for "map", shown or not

	// As the last layout, which Update makes, has it.
	[[nodiscard]] virtual std::optional<TArea> Box(TNode Node) = 0; // on the screen; none: not shown
	[[nodiscard]] virtual std::string PartAt(int x, int y) = 0;     // empty: an element of the modules, or nothing
	// The same for the right button and the wheel, which an element with the attribute "grip" leaves to what is below it.
	[[nodiscard]] virtual std::string PartBelowGrip(int x, int y) = 0;
	[[nodiscard]] virtual std::optional<THelpArea> HelpAt(int x, int y) = 0; // of the nearest that has it; below a grip, too
	// The first that is shown and has help="Name", without its scroll bar.
	[[nodiscard]] virtual std::optional<TArea> HelpArea(std::string_view Name) = 0;
	// Of the nearest element with creature="...", which stands for that creature with all that is in it. None: it is no number, or 0.
	[[nodiscard]] virtual std::optional<std::uint32_t> CreatureAt(int x, int y) = 0;
	// Of the nearest element with slot="...", which stands for a place for items with all that is in it. Empty: none.
	[[nodiscard]] virtual std::string SlotAt(int x, int y, bool IsBelowGrip) = 0;
	[[nodiscard]] virtual std::optional<TMinimapAt> MinimapAt(int x, int y, bool IsBelowGrip) = 0; // none: no <minimap/> is there
	[[nodiscard]] virtual std::optional<TChatAt> ChatAt(int x, int y, bool IsBelowGrip) = 0;       // none: no <chat/> is there
	[[nodiscard]] virtual std::string SelectedChat(std::string_view Channel) = 0;                  // what the player has selected of the channel that is shown
	virtual void SelectChat(std::string_view Channel) = 0;                                         // all of it
	[[nodiscard]] virtual int TextWidth(TNode Node, std::string_view Text) = 0;                    // in pixels, on one line in that element's font
	[[nodiscard]] virtual std::string Cursor() = 0;                                                // the style of the element that had the last MouseMove: "ns-resize"

	// A text field with the attribute "idle-keys", the console's line: what is typed goes there while no other field has the keyboard
	// (HasTextFocus is false for it) and IsOn. Return, Tab, Shift+Tab, Up and Down are the event "key" for it, with their name as the
	// value, and Return is a press; Tab and Ctrl+A, C and X, which are for a <chat/>, too, come also while it is disabled or not IsOn.
	// Return, Up and Down bring its text, and Return empties it. Nobody hears of "change": the client looks at the text before the
	// modules get it, and clears what isn't for them.
	virtual void SetIdleKeys(bool IsOn) = 0;
	[[nodiscard]] virtual bool IsTyping() = 0; // it has the keyboard now
	[[nodiscard]] virtual std::string IdleText() = 0;
	virtual bool SetIdleText(std::string_view Text) = 0;                     // the caret goes to its end. False: there is no such field
	[[nodiscard]] virtual std::optional<bool> IdleFieldAt(int x, int y) = 0; // it is there, and whether something in it is selected

	// Only this element and what is in it has the mouse and the keys, until it is gone or this is 0. A button that is held ends without
	// a click, and nothing outside of it is found at a place (but a help area is). It gets the event "key", always a press, with Return, Escape, Up,
	// Down, PageUp or PageDown as the value, and where no field in it has the keyboard, with the other keys' names, Tab and each
	// letter, too; in a <textarea> all but Escape are the field's. Else Tab goes to the next field in it. A click in it leaves the
	// keyboard to the field that has it.
	virtual std::string SetFront(TNode Node) = 0;
	[[nodiscard]] virtual bool HasFront() = 0;
	virtual std::string Focus(TNode Node, bool IsAll) = 0; // a text field gets the keyboard; all of it selected, or the caret at its end

	// What the client tells all styles: a class of the body, such as "client-dragging".
	virtual void SetState(std::string_view Class, bool On) = 0;

	// The left button was pressed there on a part, a slot or a minimap, and is the client's. The page only hears of it: the event
	// "partpress" goes to that element and those around it, and is no press.
	virtual void PartPressed(int x, int y) = 0;

	virtual std::vector<TNodeEvent> TakeNodeEvents() = 0; // in order. The actions, too: TakeActions has none
};

// After StartPages. Parts lives as long as the screen, or until SetParts; and until a Draw or an Update of it that runs has ended.
[[nodiscard]] std::expected<std::unique_ptr<IScreen>, std::string> MakeScreen(IParts &Parts);

} // namespace patella::ui

// ChatElement.h: <chat channel="default" colors="say:#f0f000; private:#60f8f8"/>, the lines of one of the console's channels. It is
// the only thing in a box that scrolls, and is as high as the box and one step for each line that has no room there: the box moves
// by whole lines, and the last one is at the bottom, as in the original (TTextWindow). Only on the modules' screen.

#pragma once

#include "ui/Drawing.h"
#include "ui/Page.h"

#include <RmlUi/Core/ElementInstancer.h>

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Rml {
class Context;
}

namespace patella::ui {

class TFonts;
class TChatElement;
struct TChatAt; // Screen.h

// One line on the screen: Length bytes of a text of the client from Start on.
struct TChatPart {
	int Start = 0, Length = 0, Indent = 0;
	bool operator==(const TChatPart &) const = default;
};
// Breaks at the last blank that has room, or in the word where there is none. Fitting: how many bytes of a text are at most so wide.
// IsFlat: the lines after the first aren't moved to the right.
[[nodiscard]] std::vector<TChatPart> BreakChatLine(std::string_view Bytes, int Width, bool IsFlat, const std::function<int(std::string_view Bytes, int Width)> &Fitting);

class TChatInstancer final : public Rml::ElementInstancer {
public:
	TChatInstancer(IPictures &From, TDrawing &To, TFonts &With) : Pictures(From), Drawing(To), Fonts(With) {}
	Rml::ElementPtr InstanceElement(Rml::Element *Parent, const Rml::String &Tag, const Rml::XMLAttributes &Attributes) override;
	void ReleaseElement(Rml::Element *Element) override;

	// For the screen that has this context, around its update. The first may be asked at any time; the others are calls into RmlUi.
	[[nodiscard]] bool HasNews(const Rml::Context &Its);
	void Take(const Rml::Context &Its);              // before: the new lines
	[[nodiscard]] bool Fit(const Rml::Context &Its); // after: true: a box has another size now, and an update must follow
	void Follow(const Rml::Context &Its);            // at the end: what was in view stays there

	// Its: an element, or null; x, y: on the screen.
	[[nodiscard]] static std::optional<TChatAt> At(Rml::Element *Its, int x, int y);
	[[nodiscard]] std::string Selected(const Rml::Context &Its, std::string_view Channel) const; // UTF-8
	[[nodiscard]] std::string Selected(const Rml::Context &Its) const;                           // of whichever is shown
	void SelectAll(const Rml::Context &Its, std::string_view Channel);
	void SelectShown(const Rml::Context &Its);
	void ClearSelections(const Rml::Context &Its);
	// The left button goes down there. In the window around the lines (help="...") it ends the selection.
	void Press(const Rml::Context &Its, const Rml::Element *Where);

private:
	friend class TChatElement;
	IPictures &Pictures;
	TDrawing &Drawing;
	TFonts &Fonts;
	std::vector<TChatElement *> All;
};

} // namespace patella::ui

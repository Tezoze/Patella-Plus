// ScreenWindow.cpp (Patella-Plus, not in the original): see ScreenWindow.h.

#include "ScreenWindow.h"

#include "ContentWindows.h"
#include "Creatures.h"
#include "Help.h"
#include "MainWindow.h"
#include "Status.h"
#include "Surface.h"
#include "mods/ClientScreen.h"

#include <algorithm>
#include <iterator>
#include <utility>

namespace patella {

TScreenWindow::~TScreenWindow()
{
	CheckClosed("TScreenWindow");
	if (Interaction().GetMouseOverText() == Tooltip.c_str()) Interaction().SetMouseOverText(nullptr);
	if (HasHighlight) Creatures().SetHighlightID(0);
}

// What the mouse holds belongs to the picture that the player saw, a scroll bar as well as a window's title.
void TScreenWindow::SetScreen(ui::IScreen *Its)
{
	if (Its == Screen) return;
	LetGoOfMouse();
	if (Page) Page->Leave();
	Page.reset();
	if (Screen != nullptr) Screen->SetParts(NoParts());
	Screen = Its;
	Areas.clear();
	for (TPart &Part : Parts) {
		Part.IsShown = false;
		Part.Covered.reset();
	}
	if (Screen == nullptr) return;
	Page.emplace(*Screen, ToUtf8);
	Screen->SetParts(*this);
}

// ---- The parts ----

void TScreenWindow::AddPart(std::string_view Name, TComponent *Part, int LeastWidth, int LeastHeight)
{
	Parts.push_back({std::string(Name), Part, LeastWidth, LeastHeight});
	AppendChild(Part);
	PlacePart(Parts.back());
}

void TScreenWindow::ExchangePart(TComponent *Old, TComponent *New, int LeastHeight)
{
	const auto Its = std::ranges::find(Parts, Old, &TPart::Its);
	if (Its == Parts.end()) return;
	Its->Its = New; // before RemoveChild looks for Old
	Its->LeastHeight = LeastHeight;
	InsertChildAfter(Old, New);
	DeleteChild(Old);
	PlacePart(*std::ranges::find(Parts, New, &TPart::Its));
}

void TScreenWindow::PlaceParts()
{
	for (TPart &Part : Parts) PlacePart(Part);
}

void TScreenWindow::PlacePart(TPart &Part)
{
	const auto Found = Areas.find(Part.Name);
	TComponent &Its = *Part.Its;
	// The map's height is rounded, so the console may get one pixel less than its minimum. It always could.
	const int Rounded = Part.Name == "console" ? 1 : 0;
	// Left of or above the edge the client can't draw.
	Part.IsShown = Found != Areas.end() && Found->second.x >= 0 && Found->second.y >= 0 && Found->second.Width >= Part.LeastWidth
		&& Found->second.Height >= (std::max)(Part.LeastHeight, Its.GetMinimumHeight() - Rounded);
	if (!Part.IsShown) {
		if (Capture == &Its) LetGoOfMouse();
		return;
	}
	const ui::TArea &Area = Found->second;
	Its.SetPosition(Area.x, Area.y);
	Its.SetSize(Area.Width, Area.Height);
	Its.Arrange();
}

void TScreenWindow::Place(std::string_view Name, std::optional<ui::TArea> Area)
{
	try {
		if (Area)
			Areas.insert_or_assign(std::string(Name), *Area);
		else if (const auto Its = Areas.find(Name); Its != Areas.end())
			Areas.erase(Its);
		if (const auto Its = std::ranges::find(Parts, Name, &TPart::Name); Its != Parts.end()) PlacePart(*Its);
	} catch (...) {
		KeepException(); // the page would swallow it
	}
}

void TScreenWindow::Draw(std::string_view Name, ui::TArea Area, platform::TEdgeRect Clip)
{
	const auto Part = std::ranges::find(Parts, Name, &TPart::Name);
	if (Part == Parts.end() || !Part->IsShown || Area.x < 0 || Area.y < 0) return;
	struct TClip {
		explicit TClip(const platform::TEdgeRect &Its) { GraphicsEngine().GetSurface()->SetPartClip(Its); }
		~TClip() { GraphicsEngine().GetSurface()->SetPartClip(std::nullopt); }
		TClip(const TClip &) = delete;
		TClip &operator=(const TClip &) = delete;
	};
	try {
		const TClip Cut(Clip);
		const TComponent &Its = *Part->Its;
		Part->Its->Draw(SCREEN_SURFACE, Area.x, Area.y);
		// These two draw every pixel of theirs, as in the original, which cleared nothing below them.
		const bool IsWhole = Clip.left <= Area.x && Clip.top <= Area.y && Clip.right >= Area.x + Its.Width && Clip.bottom >= Area.y + Its.Height;
		if (IsWhole && (Name == "map" || Name == "console")) Part->Covered = {Area.x, Area.y, Its.Width, Its.Height};
	} catch (...) {
		KeepException();
	}
}

// The release that follows does nothing: else it would go to what is under the mouse then, a click on the map. What is held needs no
// capture: neither the map nor an item that is dragged has it.
void TScreenWindow::LetGoOfMouse()
{
	if (TMainWindow *Main = GUI().MainWindow.get(); Main != nullptr) Main->StopDragging();
	switch (Interaction().GetActionState()) {
	case ACTIONSTATE_LEFT_BUTTON_DOWN:
	case ACTIONSTATE_RIGHT_BUTTON_DOWN:
	case ACTIONSTATE_BOTH_BUTTONS_DOWN:
	case ACTIONSTATE_LEFT_RELEASED:
	case ACTIONSTATE_RIGHT_RELEASED:
	case ACTIONSTATE_DRAGGING: Interaction().SetActionState(ACTIONSTATE_NONE); break;
	default: break;
	}
}

void TScreenWindow::RemoveChild(TComponent *Child)
{
	if (Child == Capture) LetGoOfMouse();
	std::erase_if(Parts, [Child](const TPart &Part) { return Part.Its == Child; });
	TWindow::RemoveChild(Child);
	PartGone(Child);
}

// ---- The picture ----

// Where the page has nothing the last picture would stay; without modules, everywhere but under the dialogs. The map and the console
// are most of the window, and the CPU driver takes a millisecond for it: not below them, where they are still where they were.
void TScreenWindow::Blacken(int Surface, int x, int y)
{
	std::vector<platform::TEdgeRect> Rest{{x, y, x + Width, y + Height}};
	for (TPart &Part : Parts) {
		const std::optional<ui::TArea> Covered = std::exchange(Part.Covered, std::nullopt);
		const TComponent &Its = *Part.Its;
		if (!IsSeen() || !Part.IsShown || Covered != ui::TArea{x + Its.OffsetX, y + Its.OffsetY, Its.Width, Its.Height}) continue;
		const platform::TEdgeRect Hole{Covered->x, Covered->y, Covered->x + Covered->Width, Covered->y + Covered->Height};
		std::vector<platform::TEdgeRect> Left;
		for (const platform::TEdgeRect &One : Rest) {
			const int Top = std::clamp(Hole.top, One.top, One.bottom), Bottom = std::clamp(Hole.bottom, Top, One.bottom);
			const platform::TEdgeRect Around[] = {{One.left, One.top, One.right, Top}, {One.left, Top, (std::min)(Hole.left, One.right), Bottom}, {(std::max)(Hole.right, One.left), Top, One.right, Bottom}, {One.left, Bottom, One.right, One.bottom}};
			std::ranges::copy_if(Around, std::back_inserter(Left), [](const platform::TEdgeRect &Side) { return Side.left < Side.right && Side.top < Side.bottom; });
		}
		Rest = std::move(Left);
	}
	for (const platform::TEdgeRect &One : Rest) GraphicsEngine().GetSurface()->FillRectangle(Surface, TRect(One.left, One.top, One.right - One.left, One.bottom - One.top), TRGBColor(0, 0, 0));
}

const TCreature *TScreenWindow::CreatureAt(int x, int y)
{
	if (!IsSeen() || PartAt(x, y) != nullptr) return nullptr;
	return Creatures().SeenCreature(Screen->CreatureAt(x, y).value_or(0));
}

// Before the map is drawn. The Battle window marks its own while it is drawn, so 0 comes only once and after one of these.
void TScreenWindow::Highlight(int x, int y)
{
	const TCreature *const Its = CreatureAt(Interaction().GetMouseX() - x, Interaction().GetMouseY() - y);
	if (Its != nullptr || HasHighlight) Creatures().SetHighlightID(Its != nullptr ? Its->CreatureID : 0);
	HasHighlight = Its != nullptr;
}

void TScreenWindow::Draw(int Surface, int x, int y)
{
	ThrowKept();
	Blacken(Surface, x, y);
	Highlight(x, y);
	if (!IsSeen()) return;
	Page->NoteMouse();
	Screen->Draw(PagePainter(), x, y, {x, y, x + Width, y + Height});
	ThrowKept();
	// 8.60's tutorial hint 7, as in the original's Battle window.
	if (Help().IsBattleHighlighted())
		if (const std::optional<ui::TArea> Its = Screen->HelpArea("battle")) DrawTutorialFrame(Surface, TRect(x + Its->x, y + Its->y, Its->Width, Its->Height));
	// Nobody can type in a field that isn't seen, also where a new screen has no place for its window.
	for (const TPart &Part : Parts)
		if (!Part.IsShown) EndPageTextIn(*Part.Its);
}

// ---- The mouse ----

TComponent *TScreenWindow::PartNamed(std::string_view Name)
{
	if (Name.empty()) return nullptr;
	const auto Part = std::ranges::find(Parts, Name, &TPart::Name);
	return Part == Parts.end() || !Part->IsShown ? nullptr : Part->Its;
}

// The page hears of it over a part, too: the window around the part is under the mouse as well.
bool TScreenWindow::MouseMove(int x, int y)
{
	if (Capture != nullptr) return TWindow::MouseMove(x, y);
	if (!IsSeen()) return false;
	const bool IsHeld = Page->IsHeld();
	Page->MouseMove(x, y);
	if (Screen->Cursor() == "ns-resize") Interaction().SetMouseCursor(CURSOR_SIZENS);
	if (IsHeld) return true;
	TComponent *Part = PartAt(x, y);
	return Part == nullptr || Part->MouseMove(x - Part->OffsetX, y - Part->OffsetY);
}

// A press that no part takes is the page's, also over a part: the window around it may be moved with it. The release then does nothing
// to what is under the mouse, as when the client's own windows were moved so.
bool TScreenWindow::PressPage(int x, int y, int Flags)
{
	Page->LeftButtonDown(x, y, Flags);
	SetCapture(nullptr);
	return true;
}

bool TScreenWindow::LeftButtonDown(int x, int y, int Flags)
{
	if (Capture != nullptr) return TWindow::LeftButtonDown(x, y, Flags);
	if (!IsSeen() || Page->IsHeld()) return IsSeen();
	TComponent *Part = PartAt(x, y);
	if (Part == nullptr || !Part->LeftButtonDown(x - Part->OffsetX, y - Part->OffsetY, Flags)) return PressPage(x, y, Flags);
	TellPress(x, y);
	return true;
}

// The part has it, and the modules hear of it: they put the window around it in front of the others.
void TScreenWindow::TellPress(int x, int y)
{
	if (Screen != nullptr) Screen->PartPressed(x, y);
}

// The second press of a fast pair. Most parts have nothing of their own for it, but the release is theirs even so: a click.
bool TScreenWindow::LeftButtonDoubleClick(int x, int y, int Flags)
{
	if (Capture != nullptr) return TWindow::LeftButtonDoubleClick(x, y, Flags);
	if (!IsSeen() || Page->IsHeld()) return IsSeen();
	TComponent *Part = PartAt(x, y);
	if (Part == nullptr) return PressPage(x, y, Flags);
	const bool Takes = Part->LeftButtonDoubleClick(x - Part->OffsetX, y - Part->OffsetY, Flags);
	TellPress(x, y);
	return Takes;
}

bool TScreenWindow::LeftButtonUp(int x, int y, int Flags)
{
	if (Capture != nullptr) return TWindow::LeftButtonUp(x, y, Flags);
	if (!IsSeen()) return false;
	const bool IsHeld = Page->IsHeld();
	TComponent *Part = PartAt(x, y);
	if (Part != nullptr && !IsHeld) return Part->LeftButtonUp(x - Part->OffsetX, y - Part->OffsetY, Flags);
	const int State = Interaction().GetActionState(); // Flags can't tell both buttons from Shift
	bool Takes = true;
	// A crosshair or a trade ends with this release, before a module hears of it.
	if (const TCreature *const Its = CreatureAt(x, y); Its == nullptr || !ReleaseOnCreature(*Its)) {
		if (Part == nullptr && (State == ACTIONSTATE_LEFT_RELEASED || State == ACTIONSTATE_RIGHT_RELEASED)) Page->BothButtonsUp(x, y);
		else Takes = Page->LeftButtonUp(x, y, Flags);
	}
	if (IsHeld) ReleaseCapture(nullptr); // which also lets the page go where it hasn't heard of the release
	return IsHeld || Takes;
}

bool TScreenWindow::RightButtonUp(int x, int y, int Flags)
{
	if (Capture != nullptr) return TWindow::RightButtonUp(x, y, Flags);
	if (!IsSeen()) return false;
	TComponent *Part = PartBelowGrip(x, y);
	return (Part != nullptr && Part->RightButtonUp(x - Part->OffsetX, y - Part->OffsetY, Flags)) || Page->RightButtonUp(x, y, Flags);
}

bool TScreenWindow::MouseWheel(int x, int y, int Direction)
{
	if (Capture != nullptr) return TWindow::MouseWheel(x, y, Direction);
	if (!IsSeen()) return false;
	TComponent *Part = Page->IsHeld() ? nullptr : PartBelowGrip(x, y);
	return (Part != nullptr && Part->MouseWheel(x - Part->OffsetX, y - Part->OffsetY, Direction)) || Page->MouseWheel(x, y, Direction);
}

void TScreenWindow::MouseHover(int x, int y)
{
	if (!IsSeen()) return;
	if (TComponent *Part = PartAt(x, y)) return Part->MouseHover(x - Part->OffsetX, y - Part->OffsetY);
	Interaction().SetMouseOverText(nullptr); // it may show the old one
	Tooltip = ToClient(Screen->TooltipAt(x, y));
	if (!Tooltip.empty()) Interaction().SetMouseOverText(Tooltip.c_str());
}

namespace {

// What the client's help knows of the windows that the modules make themselves.
int HelpNamed(std::string_view Name)
{
	if (Name == "skills") return HELP_SKILLS;
	if (Name == "battle") return HELP_BATTLE;
	if (Name == "vip") return HELP_VIP;
	if (Name == "trade") return HELP_TRADE;
	if (Name == "npc-trade") return HELP_NPC_TRADE;
	return Name == "buttons" ? HELP_CONTROL_BUTTONS : HELP_NONE;
}

} // namespace

// It shows the whole window, but only over what the window's frame is around.
bool TScreenWindow::HelpMouseMove(int x, int y)
{
	TComponent *Part = IsSeen() ? PartAt(x, y) : nullptr;
	if (Part != nullptr && Part->HelpMouseMove(x - Part->OffsetX, y - Part->OffsetY)) {
		Help().MovePosition(Part->OffsetX, Part->OffsetY);
		return true;
	}
	if (const std::optional<ui::THelpArea> Its = IsSeen() && Part == nullptr ? Screen->HelpAt(x, y) : std::nullopt; Its && HelpNamed(Its->Name) != HELP_NONE) {
		// The buttons are in no window.
		const TRect Edges = HelpNamed(Its->Name) == HELP_CONTROL_BUTTONS ? TRect(0, 0, 0, 0) : SkinProperties().SubWindow.Body;
		Help().SetHandle(HelpNamed(Its->Name));
		Help().SetSize(Its->Area.Width + Edges.x - Edges.width, Its->Area.Height + Edges.y - Edges.height);
		Help().MovePosition(Its->Area.x - Edges.x, Its->Area.y - Edges.y);
		return true;
	}
	Help().SetHandle(HELP_NONE);
	return false;
}

void TScreenWindow::ReleaseCapture(TComponent *Component)
{
	if (Page && Page->IsHeld()) Page->StopMouse();
	TWindow::ReleaseCapture(Component);
}

void TScreenWindow::StopDragging()
{
	if (Page) Page->StopMouse();
	TWindow::StopDragging();
}

} // namespace patella

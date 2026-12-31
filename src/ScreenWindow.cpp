// ScreenWindow.cpp (Patella-Plus, not in the original): see ScreenWindow.h.

#include "ScreenWindow.h"

#include "Chats.h"
#include "ClientVersion.h"
#include "Communication.h"
#include "Creatures.h"
#include "DialogModels.h"
#include "Help.h"
#include "ItemSlots.h"
#include "MainWindow.h"
#include "MapWindow.h"
#include "Minimap.h"
#include "Objects.h"
#include "Preferences.h"
#include "Status.h"
#include "Surface.h"
#include "Talk.h"
#include "types/Cp1252.h"
#include "mods/ClientHooks.h"
#include "mods/ClientScreen.h"
#include "ui/LoginSecrets.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <iterator>
#include <utility>

namespace patella {

namespace {

// 8.60's tutorial frame, orange and one pixel wide, drawn while Interaction's blink state is on (Tibia.exe 8.60
// FUN_0046c4b0, FUN_004472e0, FUN_00433d50).
void DrawTutorialFrame(int Surface, TRect Rect)
{
	if (Interaction().GetBlinkState())
		GraphicsEngine().GetSurface()->DrawFrame(Surface, Rect, 1, TRGBColor(255, 160, 0));
}

// The left button was let go on something that stands for the creature. While an object looks for its target or for
// someone to trade it with, that is what the click is for, and the answer is true, also when this creature can't be
// one. In 7.72 an object isn't used on players.
bool ReleaseOnCreature(const TCreature &Creature)
{
	if (Interaction().GetActionState() == ACTIONSTATE_USE_WITH) {
		int SrcIndex, SrcX, SrcY, SrcZ;
		const TObject &SrcObj = *Interaction().GetUseObject(&SrcIndex, &SrcX, &SrcY, &SrcZ);
		PATELLA_ASSERT(SrcObj!=0);
		PATELLA_ASSERT(SrcObj.Type!=CREATURE);
		// Patella-Plus: 8.00 uses it on players too (Tibia.exe 8.00 FUN_0043eb1b).
		if (!Creatures().IsPlayer(Creature.CreatureID) || UsesObjectsOnPlayers(Preferences().GetClientVersion()))
			Communication().SendUseObjectOnCreature(SrcX, SrcY, SrcZ, SrcObj.Type, SrcIndex, Creature.CreatureID);
		else
			Talk().SetStatusMessage("You are not allowed to shoot directly on players.", false);
		return true;
	}
	if (Interaction().GetActionState() == ACTIONSTATE_TRADE_WITH) {
		int TradeIndex, TradeX, TradeY, TradeZ;
		const TObject &Obj = *Interaction().GetTradeObject(&TradeIndex, &TradeX, &TradeY, &TradeZ);
		PATELLA_ASSERT(Obj!=0);
		if (Creatures().IsPlayer(Creature.CreatureID))
			Communication().SendRequestTrade(TradeX, TradeY, TradeZ, Obj.Type, TradeIndex, Creature.CreatureID);
		else
			Talk().SetStatusMessage("Select a player to trade with.", false);
		return true;
	}
	if (Interaction().GetActionState() == ACTIONSTATE_MOD_TARGET) {
		if (std::optional<mods::TTarget> Target = mods::TargetOfCreature(Creature.CreatureID)) Mods().Picked(std::move(*Target));
		return true;
	}
	return false;
}

} // namespace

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
	if (Screen != nullptr) {
		if (std::string Text = Screen->IdleText(); !Text.empty()) KeptLine = std::move(Text);
		Screen->SetParts(NoParts());
		Screen->SetSecrets(nullptr);
	}
	Screen = Its;
	Areas.clear();
	for (TPart &Part : Parts) {
		Part.IsShown = false;
		Part.Covered.reset();
	}
	if (Screen == nullptr) return;
	Page.emplace(*Screen, ToUtf8);
	Screen->SetParts(*this);
	Screen->SetSecrets(&LoginSecrets());
	Screen->SetState("client-outside", !IsInside);
}

// ---- The parts ----

void TScreenWindow::AddPart(std::string_view Name, TComponent *Part, int LeastWidth, int LeastHeight)
{
	Parts.push_back({std::string(Name), Part, LeastWidth, LeastHeight});
	AppendChild(Part);
	PlacePart(Parts.back());
}

void TScreenWindow::PlaceParts()
{
	for (TPart &Part : Parts) PlacePart(Part);
}

void TScreenWindow::PlacePart(TPart &Part)
{
	const auto Found = Areas.find(Part.Name);
	TComponent &Its = *Part.Its;
	// Left of or above the edge the client can't draw.
	Part.IsShown = Found != Areas.end() && Found->second.x >= 0 && Found->second.y >= 0 && Found->second.Width >= Part.LeastWidth
		&& Found->second.Height >= (std::max)(Part.LeastHeight, Its.GetMinimumHeight());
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
		// It draws every pixel of its own, as in the original, which cleared nothing below it.
		const bool IsWhole = Clip.left <= Area.x && Clip.top <= Area.y && Clip.right >= Area.x + Its.Width && Clip.bottom >= Area.y + Its.Height;
		if (IsWhole && (Name == "map" || Name == "start")) Part->Covered = {Area.x, Area.y, Its.Width, Its.Height};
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

// Where the page has nothing the last picture would stay; without modules, everywhere but under the dialogs. The map is most
// of the window, and the CPU driver takes a millisecond for it: not below it, where it is still where it was.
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
	if (const TMapFrame *const Map = GUI().MainWindow != nullptr ? GUI().MainWindow->MapFrame : nullptr; Map != nullptr) Map->MapWindow->IsUnderMouse = IsSeen() && PartAt(Interaction().GetMouseX() - x, Interaction().GetMouseY() - y) == Map;
}

// What all windows show that take part in it: the place under an item that is dragged, and 8.60's blinking hints of the tutorial.
void TScreenWindow::TellStates()
{
	const bool Blinks = Interaction().GetBlinkState();
	Screen->SetState("client-dragging", Interaction().GetActionState() == ACTIONSTATE_DRAGGING);
	Screen->SetState("client-hint-slot", Blinks && Help().IsSlotHighlighted());
	Screen->SetState("client-hint-bags", Blinks && Help().IsContainersHighlighted());
	Screen->SetState("client-hint-quests", Blinks && Help().IsQuestsButtonHighlighted());
	Screen->SetState("client-hint-chase", Blinks && Help().IsChaseButtonHighlighted());
	Screen->SetState("client-hint-status", Blinks && Help().IsStatusBarsHighlighted());
}

void TScreenWindow::Draw(int Surface, int x, int y)
{
	ThrowKept();
	Blacken(Surface, x, y);
	Highlight(x, y);
	if (!IsSeen()) return;
	TellStates();
	TendLine();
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

// ---- What is in front ----

void TScreenWindow::FrontMouseMove(int x, int y)
{
	if (Page) (void)Page->MouseMove(x, y);
}

void TScreenWindow::FrontButtonDown(int x, int y, int Flags)
{
	if (Page) Page->PressFront(x, y, Flags);
}

bool TScreenWindow::FrontButtonUp(int x, int y, int Flags) { return Page && Page->LeftButtonUp(x, y, Flags); }

bool TScreenWindow::FrontClick(int x, int y) { return Page && Page->ClickFront(x, y); }

bool TScreenWindow::FrontRightButtonUp(int x, int y, int Flags) { return Page && Page->RightButtonUp(x, y, Flags); }

void TScreenWindow::FrontMouseWheel(int x, int y, int Direction)
{
	if (Page) (void)Page->MouseWheel(x, y, Direction);
}

void TScreenWindow::FrontHover(int x, int y)
{
	Interaction().SetMouseOverText(nullptr); // it may show the old one
	Tooltip = Screen == nullptr ? std::string() : ToClient(Screen->TooltipAt(x, y));
	if (!Tooltip.empty()) Interaction().SetMouseOverText(Tooltip.c_str());
}

void TScreenWindow::FrontKey(int Key, bool IsRepeat)
{
	if (Page) Page->FrontKey(Key, IsRepeat);
}

void TScreenWindow::LeaveFront()
{
	if (Page) Page->StopMouse();
}

void TScreenWindow::EndFront()
{
	if (Screen != nullptr) (void)Screen->SetFront(0);
}

// ---- The console's line ----

// A dialog, another field and the letters that walk have the keys before it. While a menu is open nothing changes: it may be for what
// is selected there.
void TScreenWindow::TendLine()
{
	if (Screen == nullptr || Interaction().GetActionState() == ACTIONSTATE_CONTEXT_MENU) return;
	if (!KeptLine.empty() && Screen->SetIdleText(KeptLine)) KeptLine.clear(); // the player has saved a module while writing
	const TChats *const Chats = GUI().MainWindow == nullptr ? nullptr : GUI().MainWindow->Chats.get();
	Screen->SetIdleKeys(IsReady && GUI().ModalWindow == nullptr && !HasPageText() && Chats != nullptr && !Chats->IsWalking());
}

void TScreenWindow::PressLine(int Key, bool IsRepeat)
{
	if (!IsSeen() || !Page) return;
	// The modules get the line with these keys, so the account's data goes before.
	const int Code = Key & KEY_CODE_MASK;
	if ((Code == KEY_RETURN || Code == KEY_UP || Code == KEY_DOWN) && Screen->IsTyping() && Session().HoldsAccountData(ToClient(Screen->IdleText()).c_str())) {
		(void)Screen->SetIdleText("");
		if (Code == KEY_RETURN) return GUI().MainWindow->Chats->Hold();
	}
	(void)Page->KeyPress(Key, IsRepeat);
}

void TScreenWindow::WriteLine(std::string_view Text)
{
	KeptLine.clear();
	if (Screen != nullptr) (void)Screen->SetIdleText(text::Cp1252ToUtf8(Text));
}

void TScreenWindow::EditLine(ui::TPageKey Key)
{
	if (IsSeen()) Screen->KeyPress(Key, false, Key != ui::TPageKey::Delete);
}

std::string TScreenWindow::SelectedChat(const std::string &Channel) const { return Screen == nullptr ? std::string() : ToClient(Screen->SelectedChat(text::Cp1252ToUtf8(Channel))); }

void TScreenWindow::SelectChat(const std::string &Channel)
{
	if (Screen != nullptr) Screen->SelectChat(text::Cp1252ToUtf8(Channel));
}

// Of a line, or of the console's own one. In the gamemasters' channel only a line with a speaker has one.
bool TScreenWindow::OpenChatMenu(int x, int y)
{
	if (GUI().MainWindow == nullptr || GUI().MainWindow->Chats == nullptr) return false;
	TChats &Chats = *GUI().MainWindow->Chats;
	if (const std::optional<ui::TChatAt> Its = Screen->ChatAt(x, y, true)) {
		const std::string Key = ToClient(Its->Channel);
		const TChats::TChat *const Chat = Chats.Find(Key);
		if (Chat == nullptr) return true;
		const TTalkLine *const Line = Chats.FindLine(Key, Its->Line);
		const bool IsRequest = Chat->Buffer->IsRuleViolationChannel();
		if (IsRequest && (Line == nullptr || Line->Addressee[0] == 0)) return true;
		Chats.MenuKey = Key;
		Interaction().AddMessage(IsRequest ? MESSAGE_REQUEST_MENU : MESSAGE_TEXT_MENU, Its->Line, 0);
		return true;
	}
	const std::optional<bool> HasSelection = Screen->IdleFieldAt(x, y);
	if (HasSelection) Interaction().AddMessage(MESSAGE_EDIT_MENU, 0, *HasSelection ? 1 : 0);
	return HasSelection.has_value();
}

// ---- The mouse ----

TComponent *TScreenWindow::PartNamed(std::string_view Name)
{
	if (Name.empty()) return nullptr;
	const auto Part = std::ranges::find(Parts, Name, &TPart::Name);
	return Part == Parts.end() || !Part->IsShown ? nullptr : Part->Its;
}

namespace {

constexpr int LeastPan = 3; // pixels: up to so many it is a click

} // namespace

// The page hears of it over a part, too: the window around the part is under the mouse as well.
bool TScreenWindow::MouseMove(int x, int y)
{
	if (Capture != nullptr) return TWindow::MouseMove(x, y);
	if (!IsSeen()) return false;
	const bool IsHeld = Page->IsHeld();
	if (IsHeld && (std::abs(x - PressX) > LeastPan || std::abs(y - PressY) > LeastPan)) IsMinimapPressed = false; // no click any more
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
	// A click into the line while the letters walk opens it for one message.
	if (IsTyping() && GUI().MainWindow->Chats != nullptr && GUI().MainWindow->Chats->IsWalking()) GUI().MainWindow->Chats->OpenLine();
	SetCapture(nullptr);
	return true;
}

namespace {

// The release ends something else than a click.
bool HasOtherUse(int State) { return State == ACTIONSTATE_DRAGGING || State == ACTIONSTATE_USE_WITH || State == ACTIONSTATE_TRADE_WITH || State == ACTIONSTATE_HOTKEY_OBJECT || State == ACTIONSTATE_MOD_TARGET; }

} // namespace

bool TScreenWindow::PressOwn(int x, int y)
{
	if (const std::optional<ui::TMinimapAt> Its = Screen->MinimapAt(x, y, false)) {
		IsMinimapPressed = true;
		PressX = x;
		PressY = y;
		if (Its->View.CanPan) return false; // the page's, as long as the button is down
	} else if (const std::optional<TItemSlot> Slot = SlotNamed(Screen->SlotAt(x, y, false))) PressSlot(*Slot);
	else return false;
	TellPress(x, y);
	return true;
}

// A click on the map walks there. An item that is let go over it stays where it is.
bool TScreenWindow::ReleaseOnOwn(int x, int y, int Flags)
{
	const bool WasPressed = std::exchange(IsMinimapPressed, false);
	if (const std::optional<ui::TMinimapAt> Its = Screen->MinimapAt(x, y, false)) {
		if (WasPressed && !HasOtherUse(Interaction().GetActionState())) WalkToMinimap(*Its, x - Its->Area.x, y - Its->Area.y);
		return true;
	}
	const std::optional<TItemSlot> Slot = SlotNamed(Screen->SlotAt(x, y, false));
	if (Slot) ReleaseOnSlot(*Slot, Flags);
	return Slot.has_value();
}

bool TScreenWindow::RightClickOwn(int x, int y, int Flags)
{
	if (const std::optional<ui::TMinimapAt> Its = Screen->MinimapAt(x, y, true)) {
		OpenMinimapMenu(*Its, x - Its->Area.x, y - Its->Area.y);
		return true;
	}
	if (OpenChatMenu(x, y)) return true;
	const std::optional<TItemSlot> Slot = SlotNamed(Screen->SlotAt(x, y, true));
	if (Slot) UseSlot(*Slot, Flags);
	return Slot.has_value();
}

bool TScreenWindow::LeftButtonDown(int x, int y, int Flags)
{
	IsMinimapPressed = false;
	if (Capture != nullptr) return TWindow::LeftButtonDown(x, y, Flags);
	if (!IsSeen() || Page->IsHeld()) return IsSeen();
	TComponent *Part = PartAt(x, y);
	if (Part == nullptr && PressOwn(x, y)) return true;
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
	if (Part == nullptr && PressOwn(x, y)) return true;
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
	if (!IsHeld && ReleaseOnOwn(x, y, Flags)) return true;
	if (IsHeld && IsMinimapPressed) (void)ReleaseOnOwn(x, y, Flags);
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
	if (Part == nullptr && RightClickOwn(x, y, Flags)) return true;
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
	const std::optional<ui::TMinimapAt> Map = Screen->MinimapAt(x, y, false);
	const std::optional<TMark> Mark = Map ? MinimapMarkAt(*Map, x - Map->Area.x, y - Map->Area.y) : std::nullopt;
	Tooltip = Mark ? std::string(Mark->Text.Chars) : Map ? ModMarkTextAt(*Map, x - Map->Area.x, y - Map->Area.y)
														 : std::string();
	if (!Mark && Tooltip.empty()) Tooltip = ToClient(Screen->TooltipAt(x, y));
	if (!Tooltip.empty()) Interaction().SetMouseOverText(Tooltip.c_str());
}

namespace {

// What the client's help knows of the windows that the modules make themselves.
bool IsPanelRow(std::string_view Name) { return !std::ranges::contains(std::array<std::string_view, 6>{"skills", "battle", "vip", "trade", "npc-trade", "bag"}, Name); }

int HelpNamed(std::string_view Name)
{
	if (Name == "skills") return HELP_SKILLS;
	if (Name == "battle") return HELP_BATTLE;
	if (Name == "vip") return HELP_VIP;
	if (Name == "trade") return HELP_TRADE;
	if (Name == "npc-trade") return HELP_NPC_TRADE;
	if (Name == "bag") return HELP_OPEN_CONTAINERS;
	if (Name == "minimap") return HELP_AUTOMAP;
	if (Name == "console") return HELP_CONSOLE;
	if (Name == "console-channels") return HELP_CONSOLE_CHANNELS;
	if (Name == "status") return HELP_STATUS_BARS;
	if (Name == "inventory") return HELP_INVENTORY;
	if (Name == "small-inventory") return HELP_MINIMISED_INVENTORY;
	if (Name == "combat") return HELP_COMBAT_CONTROLS_LARGE;
	if (Name == "small-combat") return HELP_COMBAT_CONTROLS_SMALL;
	if (Name == "information") return HELP_INFORMATION_BUTTONS;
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
		// The rows of the panel and the console are in no window, and the combat controls belong to the inventory's.
		const TRect Edges = IsPanelRow(Its->Name) ? TRect(0, 0, 0, 0) : SkinProperties().SubWindow.Body;
		const std::string_view Around = Its->Name == "combat" || Its->Name == "information" ? "inventory" : Its->Name == "small-combat" ? "small-inventory"
			: Its->Name == "console-channels"                                                                                           ? "console"
																																		: "";
		const ui::TArea Area = Around.empty() ? Its->Area : Screen->HelpArea(Around).value_or(Its->Area);
		Help().SetHandle(HelpNamed(Its->Name));
		Help().SetSize(Area.Width + Edges.x - Edges.width, Area.Height + Edges.y - Edges.height);
		Help().MovePosition(Area.x - Edges.x, Area.y - Edges.y);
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

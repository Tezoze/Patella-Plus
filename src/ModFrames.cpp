// ModFrames.cpp (Patella-Plus, not in the original): the pages of the mods in the client's windows; see ModFrames.h.

#include "ModFrames.h"

#include "DialogModels.h"

#include "ContextMenus.h"
#include "DialogElements.h"
#include "Help.h"
#include "MainWindow.h"
#include "platform/KeyInput.h"
#include "Status.h"
#include "Surface.h"

#include <algorithm>
#include <optional>
#include <utility>

// cppcoreguidelines-owning-memory is off for the file: the window tree owns its children, as in the original.
// NOLINTBEGIN(cppcoreguidelines-owning-memory)

namespace patella {

namespace {

// The surface may be another one the next time.
class TSurfacePainter final : public ui::IPainter {
public:
	int CreatePageImage(int Width, int Height, const std::uint32_t *Pixels, bool Smooth) override
	{
		TSurface *Surface = GraphicsEngine().GetSurface();
		return Surface == nullptr ? 0 : Surface->CreatePageImage(Width, Height, Pixels, Smooth);
	}
	void UpdatePageImage(int Image, int x, int y, int Width, int Height, const std::uint32_t *Pixels) override
	{
		if (TSurface *Surface = GraphicsEngine().GetSurface()) Surface->UpdatePageImage(Image, x, y, Width, Height, Pixels);
	}
	void FreePageImage(int Image) override
	{
		if (TSurface *Surface = GraphicsEngine().GetSurface()) Surface->FreePageImage(Image);
	}
	void DrawPage(std::span<const TPageVertex> Vertices, std::span<const int> Indices, float x, float y, int Image, platform::TEdgeRect Clip) override
	{
		if (TSurface *Surface = GraphicsEngine().GetSurface()) Surface->DrawPage(Vertices, Indices, x, y, Image, Clip);
	}
	unsigned PageImageGeneration() override
	{
		TSurface *Surface = GraphicsEngine().GetSurface();
		return Surface == nullptr ? 0 : Surface->PageImageGeneration();
	}
};

// The title, cut to its place.
class TModTitle final : public TLabel {
public:
	TModTitle(TFont ItsFont, const std::string &Its, const std::string &ItsTooltip) : TLabel(ItsFont, Its.c_str()), Whole(Its), Tooltip(ItsTooltip) {}
	void SetSize(int NewWidth, int NewHeight) override
	{
		TLabel::SetSize(NewWidth, NewHeight);
		SetText(Whole.c_str(), true);
	}
	void MouseHover([[maybe_unused]] int x, [[maybe_unused]] int y) override { Interaction().SetMouseOverText(Tooltip.c_str()); }

private:
	std::string Whole;
	const std::string &Tooltip;
};

} // namespace

// The pages free their images at the client's end.
ui::IPainter &PagePainter()
{
	static TSurfacePainter Result;
	return Result;
}

// --- The keyboard ----------------------------------------------------------------

namespace {

TPageBody *TextPage = nullptr; // its field has the text focus
bool WasFieldClicked = false;  // by the press that is handled now

void SetTextPage(TPageBody *Page)
{
	if (Page == TextPage) return;
	if (TPageBody *Before = std::exchange(TextPage, Page)) Before->LeaveText();
}

} // namespace

bool HasPageText() { return TextPage != nullptr; }

// The field may have gone with a value of its page.
bool PressPageKey(int Key, bool IsRepeat)
{
	if (TextPage == nullptr) return false;
	if (TextPage->HasTextFocus()) return TextPage->KeyPress(Key, IsRepeat);
	EndPageText();
	return false;
}

void EndPageText() { SetTextPage(nullptr); }

void EndPageTextIn(const TComponent &Its)
{
	TComponent *Place = TextPage == nullptr ? nullptr : TextPage->GetPlace();
	while (Place != nullptr && Place != &Its) Place = Place->GetParent();
	if (Place != nullptr) EndPageText();
}

void BeginClick() { WasFieldClicked = false; }

void EndClick()
{
	if (!WasFieldClicked) EndPageText();
}

// --- TPageBody -------------------------------------------------------------------

TPageBody::~TPageBody()
{
	if (TextPage == this) TextPage = nullptr;
}

void TPageBody::EnterText()
{
	if (!Problem.empty()) return;
	Page.EnterText();
	if (Page.HasTextFocus()) SetTextPage(this);
}

void TPageBody::Leave()
{
	StopMouse();
	if (TextPage == this) EndPageText();
	Place = nullptr;
}

// F1 to F12, and what is pressed with Ctrl or Alt, stay the client's, but for the edit line's Ctrl+A, C, V and X. A character
// with Alt is AltGr's (as in TEditLine::KeyPress; on Windows with Ctrl, too).
bool TPageBody::KeyPress(int Key, bool IsRepeat)
{
	using ui::TPageKey;
	const int Code = Key & KEY_CODE_MASK;
	if (Code == 0 || In(Code, KEY_F1, KEY_F12)) return false;
	if (Code >= ' ' && Code < KEY_F1) {
		if ((Key & (KEY_CONTROL | KEY_ALT)) != KEY_CONTROL) {
			Page.Text(ToUtf8(static_cast<char>(Code)));
			return true;
		}
		switch (Key) {
		case KEY_CONTROL | 'a': Page.KeyPress(TPageKey::A, false, true); return true;
		case KEY_CONTROL | 'c': Page.KeyPress(TPageKey::C, false, true); return true;
		case KEY_CONTROL | 'v': Page.KeyPress(TPageKey::V, false, true); return true;
		case KEY_CONTROL | 'x': Page.KeyPress(TPageKey::X, false, true); return true;
		default: return false;
		}
	}
	switch (Key) { // the edit line's others
	case KEY_CONTROL | KEY_INSERT: Page.KeyPress(TPageKey::C, false, true); return true;
	case KEY_SHIFT | KEY_INSERT: Page.KeyPress(TPageKey::V, false, true); return true;
	case KEY_SHIFT | KEY_DELETE: Page.KeyPress(TPageKey::X, false, true); return true;
	case KEY_CONTROL | KEY_DELETE: Page.KeyPress(TPageKey::Delete, false, false); return true;
	default: break;
	}
	if ((Key & (KEY_CONTROL | KEY_ALT)) != 0) return false;
	const auto Press = [&](TPageKey Its) { Page.KeyPress(Its, (Key & KEY_SHIFT) != 0, false); };
	switch (Code) {
	case KEY_ESCAPE: EndPageText(); break;
	case KEY_RETURN: Press(IsRepeat ? TPageKey::HeldReturn : TPageKey::Return); break;
	case KEY_TAB: Press(TPageKey::Tab); break;
	case KEY_BACKSPACE: Press(TPageKey::Backspace); break;
	case KEY_DELETE: Press(TPageKey::Delete); break;
	case KEY_LEFT: Press(TPageKey::Left); break;
	case KEY_RIGHT: Press(TPageKey::Right); break;
	case KEY_UP: Press(TPageKey::Up); break;
	case KEY_DOWN: Press(TPageKey::Down); break;
	case KEY_HOME:
	case platform::KeyCodePadHome: Press(TPageKey::Home); break;
	case KEY_END:
	case platform::KeyCodePadEnd: Press(TPageKey::End); break;
	case KEY_PAGE_UP:
	case platform::KeyCodePadPageUp: Press(TPageKey::PageUp); break;
	case KEY_PAGE_DOWN:
	case platform::KeyCodePadPageDown: Press(TPageKey::PageDown); break;
	default: break; // of no use in a field, and not the client's
	}
	return true;
}

void TPageBody::PressFront(int x, int y, int Flags)
{
	(void)Page.LeftButtonDown(x, y, ModifiersOf(Flags));
	Held = true;
}

// An answer is given once, however long its key is held.
void TPageBody::FrontKey(int Key, bool IsRepeat)
{
	const int Code = Key & KEY_CODE_MASK;
	if (Code == KEY_ESCAPE) {
		if (!IsRepeat) Page.KeyPress(ui::TPageKey::Escape, false, false);
		return;
	}
	if (IsRepeat && Code >= ' ' && Code < KEY_F1 && !Page.HasTextFocus()) return;
	(void)KeyPress(Key, IsRepeat);
}

void TPageBody::Draw(int x, int y, int Width, int Height)
{
	if (!Problem.empty() || Width <= 0 || Height <= 0) return;
	NoteMouse();
	Page.SetSize(Width, Height);
	Problem = Page.Update();
	if (Problem.empty()) Page.Draw(PagePainter(), x, y, {x, y, x + Width, y + Height});
}

void TPageBody::NoteMouse()
{
	if (IsUnderMouse && !Held && (MouseX != Interaction().GetMouseX() || MouseY != Interaction().GetMouseY())) StopMouse();
}

bool TPageBody::MouseMove(int x, int y)
{
	IsUnderMouse = true;
	MouseX = Interaction().GetMouseX();
	MouseY = Interaction().GetMouseY();
	return Page.MouseMove(x, y);
}

bool TPageBody::LeftButtonDown(int x, int y, int Flags)
{
	const bool Takes = Page.LeftButtonDown(x, y, ModifiersOf(Flags));
	Held = true;
	if (Page.HasTextFocus()) {
		WasFieldClicked = true;
		SetTextPage(this);
	}
	return Takes;
}

// Only a click that began here: the button may also let go of an item or end a crosshair.
bool TPageBody::LeftButtonUp(int x, int y, int Flags)
{
	if (!Held) {
		const bool Takes = Page.MouseMove(x, y);
		if (Interaction().GetActionState() != ACTIONSTATE_DRAGGING) return Takes;
		// It stays where it is: only the mod hears of it.
		int Unused = 0;
		const TObject Its = *Interaction().GetDragObject(&Unused, &Unused, &Unused, &Unused);
		if (Its.Type != 0 && Its.Type != CREATURE) Page.DropItem(x, y, Its.Type, ObjectTypes().GetObjectFlag(Its.Type, CUMULATIVE) ? (std::max)(Its.Data, 1) : 1);
		return Takes;
	}
	if (const int State = Interaction().GetActionState(); State == ACTIONSTATE_LEFT_RELEASED || State == ACTIONSTATE_RIGHT_RELEASED) { // the other one was held, too
		StopMouse();
		return true;
	}
	Held = false;
	return Page.LeftButtonUp(x, y, ModifiersOf(Flags));
}

void TPageBody::BothButtonsUp(int x, int y)
{
	Held = false;
	Page.BothButtonsUp(x, y);
}

// The client's 1 is up, 2 down, and 6 a button that is held.
bool TPageBody::MouseWheel(int x, int y, int Direction)
{
	return Direction != 1 && Direction != 2 ? Held : Page.MouseWheel(x, y, Direction == 1 ? -1 : 1);
}

void TPageBody::StopMouse()
{
	if (!IsUnderMouse && !Held) return;
	IsUnderMouse = false;
	Held = false;
	Page.MouseLeave();
}

// --- TModWindowBody --------------------------------------------------------------

TModWindowBody::TModWindowBody(TModFrameInfo Info) : Its(Info)
{
	Its.Page.SetPlace(this);
	SetSize(SkinProperties().SideBarWidth, Its.Height);
}

void TModWindowBody::Draw(int Surface, int x, int y)
{
	DrawSkin(Surface, x, y, Width, Height, SKIN_BACKGROUND, 0, 0);
	Its.Page.Draw(x, y, Width, Height);
}

void TModWindowBody::OnClose()
{
	Its.Page.Leave();
	Its.Owner.FrameClosed(Its.Window, ClosedByPlayer);
	TSubWindowBody::OnClose();
}

// All of the mouse ends here, also where the page has nothing.
bool TModWindowBody::MouseMove(int x, int y)
{
	Its.Page.MouseMove(x, y);
	return true;
}

bool TModWindowBody::LeftButtonDown(int x, int y, int Flags)
{
	const bool WasHeld = Its.Page.IsHeld();
	Its.Page.LeftButtonDown(x, y, Flags);
	if (!WasHeld) SetCapture(nullptr);
	return true;
}

bool TModWindowBody::LeftButtonUp(int x, int y, int Flags)
{
	const bool WasHeld = Its.Page.IsHeld();
	Its.Page.LeftButtonUp(x, y, Flags);
	if (WasHeld) ReleaseCapture(nullptr);
	return true;
}

bool TModWindowBody::MouseWheel(int x, int y, int Direction)
{
	Its.Page.MouseWheel(x, y, Direction);
	return true;
}

void TModWindowBody::ReleaseCapture(TComponent *Component)
{
	if (Its.Page.IsHeld()) Its.Page.StopMouse();
	TSubWindowBody::ReleaseCapture(Component);
}

void TModWindowBody::StopDragging()
{
	Its.Page.StopMouse();
	TSubWindowBody::StopDragging();
}

void TModWindowBody::HandleEvent(int Event)
{
	if (Event != EVENT_WINDOW_CLOSE) return;
	ClosedByPlayer = true;
	Frame->HandleEvent(Event);
}

int TModWindowBody::GetMinimumHeight()
{
	return MinModWindowHeight;
}

TSubWindow *CreateModWindow(TModFrameInfo Info)
{
	auto *Body = new TModWindowBody(Info);
	auto *Window = new TSubWindow(Body);
	Body->Frame = Window;
	return Window;
}

namespace {

void DeleteFrame(TComponent *Its)
{
	auto *Parent = static_cast<TWindow *>(Its->GetParent());
	// Else the release would go to what is under it, a click on the map.
	const bool IsHeld = Parent->GetCapture() == Its;
	Parent->DeleteChild(Its);
	if (IsHeld && Interaction().GetActionState() == ACTIONSTATE_LEFT_BUTTON_DOWN) Interaction().SetActionState(ACTIONSTATE_NONE);
}

} // namespace

void CloseModWindow(TSubWindow *Window) { DeleteFrame(Window); }

void CloseModOverlay(TModOverlay *Overlay) { DeleteFrame(Overlay); }

// --- Overlays ---------------------------------------------------------------------

// Also with the map: a server that logs the player in a second time has all windows made anew.
void TModOverlay::OnClose()
{
	Page.Leave();
	Owner.FrameClosed(Window, false);
	TElement::OnClose();
}

bool TModOverlay::LeftButtonDown(int x, int y, int Flags)
{
	if (Page.IsHeld()) return true;
	if (!Page.MouseMove(x, y)) return false;
	Page.LeftButtonDown(x, y, Flags);
	SetCapture(nullptr);
	return true;
}

bool TModOverlay::LeftButtonUp(int x, int y, int Flags)
{
	const bool WasHeld = Page.IsHeld(), Takes = Page.LeftButtonUp(x, y, Flags);
	if (WasHeld) ReleaseCapture(nullptr);
	return WasHeld || Takes;
}

void TOverlayLayer::AddOverlay(TModOverlay *Overlay)
{
	InsertChild(Overlay);
	Overlay->SetSize(Width, Height);
}

void TOverlayLayer::SetSize(int NewWidth, int NewHeight)
{
	TWindow::SetSize(NewWidth, NewHeight);
	for (TComponent *Child = FirstChild; Child != nullptr; Child = Child->Next) Child->SetSize(NewWidth, NewHeight);
}

void TOverlayLayer::Draw(int Surface, int x, int y)
{
	for (TComponent *Child = GetLastChild(); Child != nullptr; Child = Child->GetPrevious()) Child->Draw(Surface, x, y);
}

// --- Dialogs ----------------------------------------------------------------------

namespace {

constexpr int DialogMargin = 20; // to each side of the main window

class TModDialogBody final : public TElement {
public:
	explicit TModDialogBody(TModDialogInfo Info) : Its(std::move(Info)), Tooltip(Its.Title + " - a dialog of the mod " + Its.ModName), Page(&Its.Page) {}
	~TModDialogBody() override;
	void Draw(int Surface, int x, int y) override;
	bool MouseMove(int x, int y) override;
	bool LeftButtonDown(int x, int y, int Flags) override;
	bool LeftButtonUp(int x, int y, int Flags) override;
	bool MouseWheel(int x, int y, int Direction) override;
	void StopDragging() override;
	void Leave(); // the page goes; nobody is told of the closing
	void Limit(); // the size, by the main window's

	const TModDialogInfo Its;
	const std::string Tooltip;
	TDialog *Frame = nullptr;

protected:
	void OnClose() override;

private:
	TPageBody *Page;
	bool HasEntered = false; // its field, at the first picture
};

std::optional<TModDialogInfo> Asked; // for the next MESSAGE_MOD_DIALOG
TModDialogBody *OpenDialog = nullptr;

} // namespace

TModDialogBody::~TModDialogBody()
{
	if (OpenDialog == this) OpenDialog = nullptr;
	if (Interaction().GetMouseOverText() == Tooltip.c_str()) Interaction().SetMouseOverText(nullptr);
}

// Who closes it but the mod is the player: the client ends the mods before it closes anything itself.
void TModDialogBody::OnClose()
{
	if (Page != nullptr) {
		Page->Leave();
		Its.Owner.FrameClosed(Its.Window, true);
		Page = nullptr;
	}
	TElement::OnClose();
}

void TModDialogBody::Leave()
{
	if (Page != nullptr) Page->Leave();
	Page = nullptr;
}

void TModDialogBody::Draw([[maybe_unused]] int Surface, int x, int y)
{
	if (Page == nullptr) return;
	Page->Draw(x, y, Width, Height);
	if (!std::exchange(HasEntered, true) && Its.IsModules) Page->EnterText();
}

bool TModDialogBody::MouseMove(int x, int y)
{
	if (Page != nullptr) Page->MouseMove(x, y);
	return true;
}

bool TModDialogBody::LeftButtonDown(int x, int y, int Flags)
{
	if (Page == nullptr || Page->IsHeld()) return true;
	Page->LeftButtonDown(x, y, Flags);
	SetCapture(nullptr);
	return true;
}

bool TModDialogBody::LeftButtonUp(int x, int y, int Flags)
{
	if (Page == nullptr) return true;
	const bool WasHeld = Page->IsHeld();
	Page->LeftButtonUp(x, y, Flags);
	if (WasHeld) ReleaseCapture(nullptr);
	return true;
}

bool TModDialogBody::MouseWheel(int x, int y, int Direction)
{
	if (Page != nullptr) Page->MouseWheel(x, y, Direction);
	return true;
}

void TModDialogBody::StopDragging()
{
	if (Page != nullptr) Page->StopMouse();
}

void TModDialogBody::Limit()
{
	const TWindow &Main = *GUI().MainWindow;
	const TRect &Edges = SkinProperties().Dialog.Body;
	const int WidestPage = Main.Width - 2 * DialogMargin - Edges.x + Edges.width, HighestPage = Main.Height - 2 * DialogMargin - Edges.y + Edges.height;
	SetSize((std::max)(1, (std::min)(Its.Width, WidestPage)), (std::max)(1, (std::min)(Its.Height, HighestPage)));
	if (Frame == nullptr) return;
	Frame->FitToChild(this, Edges, true);
	Frame->Arrange();
}

void AskForModDialog(TModDialogInfo Info)
{
	const int Window = Info.Window;
	Asked.emplace(std::move(Info));
	Interaction().AddMessage(MESSAGE_MOD_DIALOG, Window, 0);
}

PATELLA_GCC_DIAGNOSTIC("GCC diagnostic push")
PATELLA_GCC_DIAGNOSTIC("GCC diagnostic ignored \"-Wanalyzer-use-of-uninitialized-value\"") // as CreateModWindow
PATELLA_GCC_DIAGNOSTIC("GCC diagnostic ignored \"-Wanalyzer-malloc-leak\"")
TWindow *CreateModDialog(int Window)
{
	if (!Asked || Asked->Window != Window) return nullptr;
	auto *Body = new TModDialogBody(std::move(*Asked));
	Asked.reset();
	Body->Limit();
	auto *Dialog = new TDialog("", Body);
	Body->Frame = Dialog;
	Dialog->SetOkButton(nullptr, TCallback(nullptr, 0));
	Dialog->SetCancelButton("Close", TCallback(Dialog, EVENT_CANCEL));
	Dialog->DeleteChild(Dialog->CaptionLabel);
	Dialog->CaptionLabel = new TModTitle(SkinProperties().Dialog.CaptionFont, Body->Its.Title, Body->Tooltip);
	Dialog->InsertChild(Dialog->CaptionLabel);
	Dialog->Arrange();
	OpenDialog = Body;
	return Dialog;
}
PATELLA_GCC_DIAGNOSTIC("GCC diagnostic pop")

void LimitModDialog()
{
	if (OpenDialog != nullptr) OpenDialog->Limit();
}

bool IsModDialog(const TWindow *Window)
{
	return OpenDialog != nullptr && OpenDialog->Frame == Window;
}

bool IsModuleDialog(const TWindow *Window) { return IsModDialog(Window) && OpenDialog->Its.IsModules; }

// The dialog goes at once: the mod may go on with something that needs the mouse.
void CloseModDialog(int Window)
{
	if (Asked && Asked->Window == Window) Asked.reset();
	if (OpenDialog == nullptr || OpenDialog->Its.Window != Window) return;
	OpenDialog->Leave();
	TGUI &Its = GUI();
	if (!IsModDialog(Its.ModalWindow)) return;
	DeleteComponent(Its.ModalWindow);
	Its.ModalWindow = nullptr;
	Interaction().SetActionState(ACTIONSTATE_NONE);
}

// --- Menus ------------------------------------------------------------------------

namespace {

class TModMenu final : public TContextMenu {
public:
	TModMenu(int ItsMenu, const std::vector<std::string> &Entries);
	~TModMenu() override;
	void HandleEvent(int Event) override { Choice = Event; } // the menu closes next

	const int Menu;

private:
	int Choice = -1;
};

struct TAskedMenu {
	int Menu;
	std::vector<std::string> Entries;
};
std::optional<TAskedMenu> AskedMenu; // for the next MESSAGE_MOD_MENU
TModMenu *OpenMenu = nullptr;
std::optional<TModMenuEnd> MenuEnd; // that nobody has taken yet; the next menu ends later

TModMenu::TModMenu(int ItsMenu, const std::vector<std::string> &Entries) : Menu(ItsMenu)
{
	for (int Index = 0; const std::string &Text : Entries) {
		if (!Text.empty())
			AddEntry(Index, Text.c_str(), nullptr);
		else if (!Empty)
			Separator = true;
		++Index;
	}
	OpenMenu = this;
}

// Whoever closed it: a click, a key, another size of the client's window or the end of the game.
TModMenu::~TModMenu()
{
	if (OpenMenu != this) return;
	OpenMenu = nullptr;
	MenuEnd = {Menu, Choice};
}

} // namespace

void AskForModMenu(int Menu, std::vector<std::string> Entries)
{
	Interaction().AddMessage(MESSAGE_MOD_MENU, Menu, 0);
	AskedMenu.emplace(Menu, std::move(Entries));
}

TWindow *CreateModMenu(int Menu)
{
	if (!AskedMenu || AskedMenu->Menu != Menu) return nullptr;
	const TAskedMenu Its = std::move(*AskedMenu);
	AskedMenu.reset();
	return new TModMenu(Its.Menu, Its.Entries);
}

bool HasModMenu() { return AskedMenu || OpenMenu != nullptr; }

std::optional<TModMenuEnd> TakeModMenuEnd()
{
	// Its message is gone: ClearMessages took it.
	if (AskedMenu && Interaction().PeekMessageType() == 0) {
		const int Menu = AskedMenu->Menu;
		AskedMenu.reset();
		return TModMenuEnd{Menu, -1};
	}
	return std::exchange(MenuEnd, std::nullopt);
}

void CloseModMenu(int Menu)
{
	if (AskedMenu && AskedMenu->Menu == Menu) AskedMenu.reset();
	if (MenuEnd && MenuEnd->Menu == Menu) MenuEnd.reset();
	if (OpenMenu == nullptr || OpenMenu->Menu != Menu) return;
	TGUI &Its = GUI();
	if (!IsMenuIn(Its.ModalWindow, std::exchange(OpenMenu, nullptr))) return;
	DeleteComponent(Its.ModalWindow);
	Its.ModalWindow = nullptr;
	Interaction().SetActionState(ACTIONSTATE_NONE);
}

} // namespace patella
// NOLINTEND(cppcoreguidelines-owning-memory)

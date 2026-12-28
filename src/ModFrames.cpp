// ModFrames.cpp (Patella-Plus, not in the original): the pages of the mods in the client's windows; see ModFrames.h.

#include "ModFrames.h"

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

const char *TextCloseWindow = "Close this window";
const char *TextMaximiseOrMinimise = "Maximise or minimise window";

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

// The pages free their images at the client's end.
TSurfacePainter &Painter()
{
	static TSurfacePainter Result;
	return Result;
}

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

// The help button's "?" without its frame.
class TModIcon final : public TSkinIcon {
public:
	explicit TModIcon(const std::string &ItsTooltip) : TSkinIcon(SKIN_HELP_BUTTON_UP), Tooltip(ItsTooltip) {}
	void Draw(int Surface, int x, int y) override
	{
		const TSkin &Button = Skins()[Skin];
		Graphics().DrawPicturePart(Surface, x, y, 4, Button.x + (Button.width - Width) / 2, Button.y + (Button.height - Height) / 2, Width, Height);
	}
	void MouseHover([[maybe_unused]] int x, [[maybe_unused]] int y) override { Interaction().SetMouseOverText(Tooltip.c_str()); }

private:
	const std::string &Tooltip;
};

} // namespace

// --- The keyboard ----------------------------------------------------------------

namespace {

TPageBody *TextPage = nullptr; // its field has the text focus
bool WasFieldClicked = false;  // by the press that is handled now

void SetTextPage(TPageBody *Page)
{
	if (Page == TextPage) return;
	if (TPageBody *Before = std::exchange(TextPage, Page)) Before->LeaveText();
	GUI().MainWindow->SetConsoleActive(Page == nullptr && GUI().ModalWindow == nullptr);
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

void TPageBody::Leave()
{
	StopMouse();
	if (TextPage == this) EndPageText();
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

void TPageBody::Draw(int x, int y, int Width, int Height)
{
	if (!Problem.empty() || Width <= 0 || Height <= 0) return;
	// Nobody tells a component that the mouse has left it.
	if (IsUnderMouse && !Held && (MouseX != Interaction().GetMouseX() || MouseY != Interaction().GetMouseY())) StopMouse();
	Page.SetSize(Width, Height);
	Problem = Page.Update();
	if (Problem.empty()) Page.Draw(Painter(), x, y, {x, y, x + Width, y + Height});
}

bool TPageBody::MouseMove(int x, int y)
{
	IsUnderMouse = true;
	MouseX = Interaction().GetMouseX();
	MouseY = Interaction().GetMouseY();
	return Page.MouseMove(x, y);
}

bool TPageBody::LeftButtonDown(int x, int y)
{
	const bool Takes = Page.LeftButtonDown(x, y);
	Held = true;
	if (Page.HasTextFocus()) {
		WasFieldClicked = true;
		SetTextPage(this);
	}
	return Takes;
}

// Only a click that began here: the button may also let go of an item or end a crosshair.
bool TPageBody::LeftButtonUp(int x, int y)
{
	if (!Held) return Page.MouseMove(x, y);
	if (const int State = Interaction().GetActionState(); State == ACTIONSTATE_LEFT_RELEASED || State == ACTIONSTATE_RIGHT_RELEASED) { // the other one was held, too
		StopMouse();
		return true;
	}
	Held = false;
	return Page.LeftButtonUp(x, y);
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

TModWindowBody::TModWindowBody(TModFrameInfo Info) : Tooltip(Info.Title + " - a window of the mod " + Info.ModName), FloatWidth(Info.FloatWidth), Its(std::move(Info))
{
	SetSize(SkinProperties().SideBarWidth, Its.Height);
}

TModWindowBody::~TModWindowBody()
{
	if (Interaction().GetMouseOverText() == Tooltip.c_str()) Interaction().SetMouseOverText(nullptr);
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

bool TModWindowBody::LeftButtonDown(int x, int y, [[maybe_unused]] int Flags)
{
	const bool WasHeld = Its.Page.IsHeld();
	Its.Page.LeftButtonDown(x, y);
	if (!WasHeld) SetCapture(nullptr);
	return true;
}

bool TModWindowBody::LeftButtonUp(int x, int y, [[maybe_unused]] int Flags)
{
	const bool WasHeld = Its.Page.IsHeld();
	Its.Page.LeftButtonUp(x, y);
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

// GCC's analyzer takes SkinProperties()' styles, set by InitSkinProperties, as uninitialized (as MainWindow.cpp's OpenContainer).
PATELLA_GCC_DIAGNOSTIC("GCC diagnostic push")
PATELLA_GCC_DIAGNOSTIC("GCC diagnostic ignored \"-Wanalyzer-use-of-uninitialized-value\"")
PATELLA_GCC_DIAGNOSTIC("GCC diagnostic ignored \"-Wanalyzer-malloc-leak\"") // the buttons are the window's
TSubWindow *CreateModWindow(TModFrameInfo Info)
{
	const std::string Title = Info.Title;
	auto *Body = new TModWindowBody(std::move(Info));
	auto *Window = new TSubWindow(MOD_WINDOW, Body, true, false);
	Body->Frame = Window;
	Window->SetSize(SkinProperties().SideBarWidth, Body->GetInitialHeight() + TSubWindow::GetFrameHeight());
	Window->SetCloseButton(new TSkinButton(0, 0, SKIN_CLOSE_BUTTON_UP, SKIN_CLOSE_BUTTON_DOWN, TCallback(Body, EVENT_WINDOW_CLOSE), TextCloseWindow, false));
	Window->SetMinimizeButton(new TSkinButton(0, 0, SKIN_MINIMISE_BUTTON_UP, SKIN_MINIMISE_BUTTON_DOWN, TCallback(Window, EVENT_WINDOW_MINIMISE), TextMaximiseOrMinimise, false));
	Window->SetIcon(new TModIcon(Body->Tooltip));
	Window->SetTitle(new TModTitle(SkinProperties().SubWindow.TitleFont, Title, Body->Tooltip));
	Window->Arrange();
	return Window;
}
PATELLA_GCC_DIAGNOSTIC("GCC diagnostic pop")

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

// --- TFloatingLayer --------------------------------------------------------------

namespace {

constexpr int MinFloatWidth = 120;
constexpr int MaxFloatWidth = 600;
constexpr int LeaveDistance = 24; // how far a window is pulled out of the column before it floats
constexpr int CornerSize = 12;    // of the frame, on both sides of the lower right corner

TFloatingLayer *LayerOf(const TSubWindow &Window) { return Window.Floats ? static_cast<TFloatingLayer *>(Window.Parent) : nullptr; }

bool IsCorner(const TComponent &Window, int x, int y)
{
	const int Right = Window.Width - x, Bottom = Window.Height - y; // 1 is the last pixel
	return Right <= CornerSize && Bottom <= CornerSize && (Right <= -SkinProperties().SubWindow.Body.width || Bottom <= -SkinProperties().SubWindow.Body.height);
}

} // namespace

void TFloatingLayer::AddWindow(TSubWindow *Window, int x, int y, int NewHeight)
{
	Window->Floats = true;
	InsertChild(Window);
	MoveWindow(Window, x, y);
	Window->SetSize(static_cast<TModWindowBody *>(Window->Body)->FloatWidth, NewHeight);
	MoveWindow(Window, x, y);
}

void TFloatingLayer::MoveWindow(TComponent *Window, int x, int y)
{
	Window->SetPosition(std::clamp(x, 0, (std::max)(0, Width - Window->Width)), std::clamp(y, 0, (std::max)(0, Height - Window->Height)));
	Window->Arrange();
}

TComponent *TFloatingLayer::WindowAt(int x, int y) const
{
	for (TComponent *Child = FirstChild; Child != nullptr; Child = Child->Next)
		if (In(x - Child->OffsetX, 0, Child->Width - 1) && In(y - Child->OffsetY, 0, Child->Height - 1)) return Child;
	return nullptr;
}

void TFloatingLayer::RemoveChild(TComponent *Child)
{
	if (Child == Resized) {
		Resized = nullptr;
		ReleaseCapture(nullptr);
	}
	TWindow::RemoveChild(Child);
}

void TFloatingLayer::SetSize(int NewWidth, int NewHeight)
{
	TWindow::SetSize(NewWidth, NewHeight);
	for (TComponent *Child = FirstChild; Child != nullptr; Child = Child->Next) {
		MoveWindow(Child, Child->OffsetX, Child->OffsetY);
		Child->SetSize(Child->Width, Child->Height);
	}
}

void TFloatingLayer::Draw(int Surface, int x, int y)
{
	for (TComponent *Child = GetLastChild(); Child != nullptr; Child = Child->GetPrevious()) Child->Draw(Surface, x + Child->OffsetX, y + Child->OffsetY);
}

// Over a window the mouse ends there, whatever the window makes of it: else it would reach the map below.
bool TFloatingLayer::MouseMove(int x, int y)
{
	if (Resized != nullptr) {
		Resized->SetSize((std::min)(x + GripX, Width) - Resized->OffsetX, (std::min)(y + GripY, Height) - Resized->OffsetY);
		return true;
	}
	TComponent *Window = AskedAt(x, y);
	if (Window == nullptr) return false;
	Window->MouseMove(x - Window->OffsetX, y - Window->OffsetY);
	return true;
}

bool TFloatingLayer::LeftButtonDown(int x, int y, int Flags)
{
	if (Resized != nullptr) return true;
	TComponent *Window = AskedAt(x, y);
	if (Window == nullptr) return false;
	if (Capture == nullptr && Window != FirstChild) {
		TWindow::RemoveChild(Window);
		InsertChild(Window);
	}
	if (Capture == nullptr && !static_cast<TSubWindow *>(Window)->IsMinimized && IsCorner(*Window, x - Window->OffsetX, y - Window->OffsetY)) {
		Resized = Window;
		GripX = Window->OffsetX + Window->Width - x;
		GripY = Window->OffsetY + Window->Height - y;
		SetCapture(nullptr);
		return true;
	}
	Window->LeftButtonDown(x - Window->OffsetX, y - Window->OffsetY, Flags);
	return true;
}

bool TFloatingLayer::LeftButtonUp(int x, int y, int Flags)
{
	if (Resized != nullptr) {
		Resized = nullptr;
		ReleaseCapture(nullptr);
		return true;
	}
	TComponent *Window = AskedAt(x, y);
	if (Window == nullptr) return false;
	Window->LeftButtonUp(x - Window->OffsetX, y - Window->OffsetY, Flags);
	return true;
}

bool TFloatingLayer::LeftButtonDoubleClick(int x, int y, int Flags)
{
	TComponent *Window = AskedAt(x, y);
	if (Window == nullptr) return false;
	if (IsCorner(*Window, x - Window->OffsetX, y - Window->OffsetY)) return LeftButtonDown(x, y, Flags);
	Window->LeftButtonDoubleClick(x - Window->OffsetX, y - Window->OffsetY, Flags);
	return true;
}

bool TFloatingLayer::RightButtonUp(int x, int y, int Flags)
{
	TComponent *Window = AskedAt(x, y);
	if (Window == nullptr) return Resized != nullptr;
	Window->RightButtonUp(x - Window->OffsetX, y - Window->OffsetY, Flags);
	return true;
}

bool TFloatingLayer::MouseWheel(int x, int y, int Direction)
{
	TComponent *Window = AskedAt(x, y);
	if (Window == nullptr) return Resized != nullptr;
	Window->MouseWheel(x - Window->OffsetX, y - Window->OffsetY, Direction);
	return true;
}

void TFloatingLayer::MouseHover(int x, int y)
{
	if (TComponent *Window = WindowAt(x, y)) Window->MouseHover(x - Window->OffsetX, y - Window->OffsetY);
}

// The client's help knows nothing of a mod's window.
bool TFloatingLayer::HelpMouseMove(int x, int y)
{
	if (WindowAt(x, y) == nullptr) return false;
	Help().SetHandle(HELP_NONE);
	return true;
}

void TFloatingLayer::StopDragging()
{
	Resized = nullptr;
	TWindow::StopDragging();
}

// --- Overlays ---------------------------------------------------------------------

// Also with the map: a server that logs the player in a second time has all windows made anew.
void TModOverlay::OnClose()
{
	Page.Leave();
	Owner.FrameClosed(Window, false);
	TElement::OnClose();
}

bool TModOverlay::LeftButtonDown(int x, int y, [[maybe_unused]] int Flags)
{
	if (Page.IsHeld()) return true;
	if (!Page.MouseMove(x, y)) return false;
	Page.LeftButtonDown(x, y);
	SetCapture(nullptr);
	return true;
}

bool TModOverlay::LeftButtonUp(int x, int y, [[maybe_unused]] int Flags)
{
	const bool WasHeld = Page.IsHeld(), Takes = Page.LeftButtonUp(x, y);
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
	if (Page != nullptr) Page->Draw(x, y, Width, Height);
}

bool TModDialogBody::MouseMove(int x, int y)
{
	if (Page != nullptr) Page->MouseMove(x, y);
	return true;
}

bool TModDialogBody::LeftButtonDown(int x, int y, [[maybe_unused]] int Flags)
{
	if (Page == nullptr || Page->IsHeld()) return true;
	Page->LeftButtonDown(x, y);
	SetCapture(nullptr);
	return true;
}

bool TModDialogBody::LeftButtonUp(int x, int y, [[maybe_unused]] int Flags)
{
	if (Page == nullptr) return true;
	const bool WasHeld = Page->IsHeld();
	Page->LeftButtonUp(x, y);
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
	Its.MainWindow->SetConsoleActive(true);
}

bool DragModWindow(TSubWindow *Window, int x, int y)
{
	if (TFloatingLayer *Layer = LayerOf(*Window)) {
		Layer->MoveWindow(Window, Window->OffsetX + x - Window->DragX, Window->OffsetY + y - Window->DragY);
		return true;
	}
	if (Window->DragX - x <= LeaveDistance) return false;
	TMainWindow &Main = *GUI().MainWindow;
	auto *Column = static_cast<TDialogWindow *>(Window->GetParent());
	const int GripX = Window->DragX, GripY = Window->DragY;
	const int Left = Column->OffsetX + Window->OffsetX + x - GripX, Top = Column->OffsetY + Window->OffsetY + y - GripY;
	const int Height = Window->Height;
	// The mouse gives the window back and takes it again in the layer.
	Window->ReleaseCapture(nullptr);
	Column->Rearrange(1, nullptr);
	Column->RemoveChild(Window);
	Column->Rearrange(32, nullptr);
	Main.Floating->AddWindow(Window, Left, Top, Height);
	Window->DragX = (std::min)(GripX, Window->Width - 1);
	Window->DragY = GripY;
	Window->Dragging = true;
	Window->SetCapture(nullptr);
	return true;
}

void DropModWindow(TSubWindow *Window, int x, int y)
{
	TDialogWindow &Column = *GUI().MainWindow->DialogWindow;
	if (!In(Window->OffsetX + x - Column.OffsetX, 0, Column.Width - 1) || !In(Window->OffsetY + y - Column.OffsetY, 0, Column.Height - 1)) return;
	const int Room = Column.GetFreeHeight();
	if (Room < Window->GetMinimumHeight()) return;
	Window->GetParent()->RemoveChild(Window);
	Window->Floats = false;
	if (!Window->IsMinimized && Room < Window->Height) Window->SetSize(Window->Width, Room);
	Column.Rearrange(16, Window);
}

// Where the edge is pulled, it stops at the main window's; else the layer moves the window up.
void LimitFloatingWindow(const TSubWindow &Window, int &Width, int &Height)
{
	const TFloatingLayer *Layer = LayerOf(Window);
	if (Layer == nullptr) return;
	Width = std::clamp(Width, MinFloatWidth, (std::max)(MinFloatWidth, (std::min)(MaxFloatWidth, Layer->Width - Window.OffsetX)));
	const bool IsPulled = Window.Capture != nullptr && (Window.Capture == Window.Resizer1 || Window.Capture == Window.Resizer2);
	Height = (std::min)(Height, Layer->Height - (IsPulled ? Window.OffsetY : 0));
	static_cast<TModWindowBody *>(Window.Body)->FloatWidth = Width;
}

void PlaceModWindowParts(TSubWindow &Window)
{
	const auto &Its = SkinProperties().SubWindow;
	if (Window.CloseButton != nullptr) Window.SetChildPosition(Window.CloseButton, Its.CloseButton.x, Its.CloseButton.y);
	if (Window.MinimizeButton != nullptr) Window.SetChildPosition(Window.MinimizeButton, Its.MinimizeButton.x, Its.MinimizeButton.y);
	if (Window.Title != nullptr) Window.SetChildArea(Window.Title, Its.Title);
	if (TFloatingLayer *Layer = LayerOf(Window)) Window.SetPosition(Window.OffsetX, std::clamp(Window.OffsetY, 0, (std::max)(0, Layer->Height - Window.Height)));
}

} // namespace patella
// NOLINTEND(cppcoreguidelines-owning-memory)

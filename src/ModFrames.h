// ModFrames.h (Patella-Plus, not in the original): the pages of the mods (ui/Page.h) in the client's windows. The pages and
// what the mods hear of them belong to mods/ClientWindows.cpp. All text here is the client's Windows-1252.

#pragma once

#include "DialogWindow.h"
#include "Dialogs.h"
#include "GUI.h"
#include "ui/Page.h"

#include <string>

namespace patella {

// A page in a component. The page lives longer, and is never ended by one of these functions: what they find is in Problem.
class TPageBody {
public:
	using TToUtf8 = std::string (*)(char Letter);
	TPageBody(ui::IPage &ItsPage, TToUtf8 ItsToUtf8) : Page(ItsPage), ToUtf8(ItsToUtf8) {}
	TPageBody(const TPageBody &) = delete;
	TPageBody &operator=(const TPageBody &) = delete;
	~TPageBody();

	void Draw(int x, int y, int Width, int Height);
	void NoteMouse(); // before a picture: nobody tells a component that the mouse has left it

	// As TComponent's, with places inside the component; each says whether the page takes the mouse there.
	bool MouseMove(int x, int y);
	bool LeftButtonDown(int x, int y);
	bool LeftButtonUp(int x, int y);
	bool RightButtonUp(int x, int y) { return Page.RightButtonUp(x, y); }
	bool MouseWheel(int x, int y, int Direction);
	void StopMouse(); // the mouse is elsewhere; a button that is held does nothing
	void SetPlace(TComponent *Its) { Place = Its; }
	void Leave(); // its frame goes: nothing of it has the mouse or the keyboard any more

	[[nodiscard]] TComponent *GetPlace() const { return Place; }            // a mod's: the component that shows it, or nullptr
	[[nodiscard]] bool IsHeld() const { return Held; }                      // the left button went down on it
	[[nodiscard]] const std::string &GetProblem() const { return Problem; } // not empty: why the page must go

	[[nodiscard]] bool HasTextFocus() const { return Page.HasTextFocus(); }
	void LeaveText() { Page.LeaveText(); }
	bool KeyPress(int Key, bool IsRepeat); // while it has the text focus; false: the key is the client's

private:
	ui::IPage &Page;
	TToUtf8 ToUtf8;
	TComponent *Place = nullptr;
	std::string Problem;
	bool Held = false;
	bool IsUnderMouse = false;
	int MouseX = 0, MouseY = 0; // of the window, when IsUnderMouse was set
};

[[nodiscard]] ui::IPainter &PagePainter(); // draws with the surface that there is

// The text field of a page that has the keyboard. Only a click on one gives it, and any other click ends it.
[[nodiscard]] bool HasPageText();
bool PressPageKey(int Key, bool IsRepeat); // true: the key was the field's
void EndPageText();
void EndPageTextIn(const TComponent &Its); // where the page is in it
void BeginClick();                         // around a press of the left button
void EndClick();

// Who made a frame: told when it is closed, whoever closes it. Nothing may be closed during the call.
class IModFrameOwner {
public:
	IModFrameOwner() = default;
	IModFrameOwner(const IModFrameOwner &) = delete;
	IModFrameOwner &operator=(const IModFrameOwner &) = delete;
	virtual void FrameClosed(int Window, bool ByPlayer) noexcept = 0;

protected:
	~IModFrameOwner() = default;
};

struct TModFrameInfo {
	TPageBody &Page;
	IModFrameOwner &Owner;
	int Window; // the owner's number
	int Height; // of the page
};

// The part that shows a mod's page; its frame is the modules'.
class TModWindowBody final : public TSubWindowBody {
public:
	explicit TModWindowBody(TModFrameInfo Info);
	void Draw(int Surface, int x, int y) override;
	bool MouseMove(int x, int y) override;
	bool LeftButtonDown(int x, int y, int Flags) override;
	bool LeftButtonUp(int x, int y, int Flags) override;
	bool LeftButtonDoubleClick(int x, int y, int Flags) override { return LeftButtonDown(x, y, Flags); }
	bool RightButtonUp([[maybe_unused]] int x, [[maybe_unused]] int y, [[maybe_unused]] int Flags) override { return true; }
	bool MouseWheel(int x, int y, int Direction) override;
	void ReleaseCapture(TComponent *Component) override;
	void StopDragging() override;
	void HandleEvent(int Event) override; // EVENT_WINDOW_CLOSE: the player closed it
	int GetMinimumHeight() override;
	int GetInitialHeight() override { return Its.Height; }
	int GetContentHeight() override { return Its.Height; }

	TSubWindow *Frame = nullptr;

protected:
	void OnClose() override;

private:
	TModFrameInfo Its;
	bool ClosedByPlayer = false;
};

inline constexpr int MinModWindowHeight = 40; // of the page
TSubWindow *CreateModWindow(TModFrameInfo Info);
void CloseModWindow(TSubWindow *Window);

// Windows over the whole main window: each is asked for the mouse, and where none is, what is below gets it. The first child is
// the uppermost. Not used any more: the modules' screen has them.
class TFloatingLayer final : public TWindow {
public:
	void AddWindow(TSubWindow *Window, TRect Area);
	void MoveWindow(TComponent *Window, int x, int y); // inside the layer
	[[nodiscard]] TComponent *WindowAt(int x, int y) const;

	void RemoveChild(TComponent *Child) override;
	void SetSize(int NewWidth, int NewHeight) override;
	void Draw(int Surface, int x, int y) override;
	bool MouseMove(int x, int y) override;
	bool LeftButtonDown(int x, int y, int Flags) override;
	bool LeftButtonUp(int x, int y, int Flags) override;
	bool LeftButtonDoubleClick(int x, int y, int Flags) override;
	bool RightButtonUp(int x, int y, int Flags) override;
	bool MouseWheel(int x, int y, int Direction) override;
	void MouseHover(int x, int y) override;
	bool HelpMouseMove(int x, int y) override;
	void StopDragging() override;
	TComponent *GetCapture() override { return Resized != nullptr ? Resized : Capture; }

private:
	TComponent *Resized = nullptr; // its lower right corner is held; this layer has the main window's capture then
	int GripX = 0, GripY = 0;      // from that corner to the mouse

	[[nodiscard]] TComponent *AskedAt(int x, int y) const { return Capture != nullptr ? Capture : WindowAt(x, y); }
};

// A page over the map, as large as it. What the page doesn't take goes to the map.
class TModOverlay final : public TElement {
public:
	TModOverlay(TPageBody &ItsPage, IModFrameOwner &ItsOwner, int Number) : Page(ItsPage), Owner(ItsOwner), Window(Number) { Page.SetPlace(this); }
	void Draw([[maybe_unused]] int Surface, int x, int y) override { Page.Draw(x, y, Width, Height); }
	bool MouseMove(int x, int y) override { return Page.MouseMove(x, y); }
	bool LeftButtonDown(int x, int y, int Flags) override;
	bool LeftButtonUp(int x, int y, int Flags) override;
	bool RightButtonUp(int x, int y, [[maybe_unused]] int Flags) override { return Page.MouseMove(x, y); }
	bool MouseWheel(int x, int y, int Direction) override { return Page.MouseWheel(x, y, Direction); }
	void StopDragging() override { Page.StopMouse(); }

protected:
	void OnClose() override;

private:
	TPageBody &Page;
	IModFrameOwner &Owner;
	int Window; // the owner's number
};

// The map's child for the overlays; the first one is the uppermost.
class TOverlayLayer final : public TWindow {
public:
	void AddOverlay(TModOverlay *Overlay);
	void SetSize(int NewWidth, int NewHeight) override;
	void Draw(int Surface, int x, int y) override;
	void MouseHover([[maybe_unused]] int x, [[maybe_unused]] int y) override {}
	bool HelpMouseMove([[maybe_unused]] int x, [[maybe_unused]] int y) override { return false; }
};
void CloseModOverlay(TModOverlay *Overlay);

// A mod's dialog. The client opens it when nothing else is in the way (MESSAGE_MOD_DIALOG), and has one at a time.
struct TModDialogInfo {
	TPageBody &Page;
	IModFrameOwner &Owner;
	int Window; // the owner's number
	std::string Title, ModName;
	int Width, Height; // of the page, where there is room for it
};
void AskForModDialog(TModDialogInfo Info);
[[nodiscard]] TWindow *CreateModDialog(int Window); // for Control.cpp; nullptr: it was closed meanwhile
void LimitModDialog();                              // the main window has another size
void CloseModDialog(int Window);                    // asked for or open; not from its own functions
[[nodiscard]] bool IsModDialog(const TWindow *Window);

} // namespace patella

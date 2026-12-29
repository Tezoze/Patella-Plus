// SdlFrame.cpp: the client's main window and event loop on SDL3; see SdlFrame.h.
//
// Each function says which function of the original's MFC frame (MainFrm.cpp's CMainFrame) or of MFC it stands for; the
// client calls are theirs, in their order. What SDL3 does here (the window, its placement and size, the fullscreen
// switch, its activation, close and display events, the loop): SDL_CreateWindow, SDL_SetWindowPosition/Size,
// SDL_SetWindowFullscreen, the window and display events; the input's wheel, motion and IME text events,
// SDL_CaptureMouse, SDL's cursors and window coordinates (platform/KeyInput.h has the client's rules). What is Win32's
// on Windows, in the parts under _WIN32: the keys, the characters and the buttons as window messages (SDL's events
// differ from them for posted messages and keys Windows does not hold), the loss of the mouse capture
// (WM_CAPTURECHANGED: SDL has no event for it), the cursor's screen position (GetCursorPos, TSdlLoopInput: it keeps the
// last position where SDL would report (0, 0)), and the message pump itself (SDL's own is off: the loop dispatches the
// thread's messages as MFC's did, so the socket's polling timer's and the test mode's messages are dispatched in the
// same order). The host lookup's reply is no message (HostResolved, below).
//
// Events: the size, move and activation changes come through an event watch (SDL_AddEventWatch), which SDL calls as it
// sends the event, inside the window procedure, so the client sees a size change within the call that made it, as
// MFC's WM_SIZE handler did (SetDisplayMode's Resize(0, 0) comes after the fullscreen size's). What would change the
// window from inside SDL's window procedure (the close, leaving fullscreen on deactivation, a display change's move)
// is only noted there and done by the loop right after the message that caused it.

#include "SdlFrame.h"

#include "GUI.h"
#include "MainWindow.h"
#include "Map.h"
#include "Network.h"
#include "Preferences.h"
#include "Status.h"
#include "common.h"
#include "compat/span.h"
#include "log/Log.h"
#include "platform/CursorImage.h"
#include "platform/KeyInput.h"
#include "platform/Platform.h"
#include "platform/Process.h"
#include "platform/SdlPlatform.h"
#include "types/Cp1252.h"

#define SDL_MAIN_HANDLED // NOLINT(cppcoreguidelines-macro-usage): SDL_main.h's switch; WinMain (platform/EntryWin32.cpp), main (EntryLinux.cpp) are the entries
#include <SDL3/SDL_error.h>
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_keycode.h>
#include <SDL3/SDL_misc.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_rect.h>
#include <SDL3/SDL_scancode.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_version.h>
#include <SDL3/SDL_video.h>
#include <SDL3/SDL_main.h>

#if defined(_WIN32)
#include <commctrl.h>
#else
#include "platform/WindowIcon.h"
#endif

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <optional>
#include <span>
#include <string>

namespace patella::sdlframe {

namespace {

// The window's state: CMainFrame's members and MainFrm.cpp's file-local data, for this window.
SDL_Window *Window = nullptr;
HWND WindowHandle = nullptr;
bool Created = false;         // InitMainWindow done: size changes go to the client
bool CloseWanted = false;     // a close request (WM_CLOSE, SDL_EVENT_WINDOW_CLOSE_REQUESTED) to answer
bool DestroyWanted = false;   // OnClose accepted: the window is destroyed after the current message
bool Destroyed = false;       // the window is gone: the loop ends
bool LeaveFullscreen = false; // an activation change in fullscreen mode (OnActivateApp)
bool DisplayChange = false;   // a display mode change (OnDisplayChange), with the display's new size
int DisplayWidth = 0;
int DisplayHeight = 0;

// The client's input state (platform/KeyInput.h's rules over SDL's events): CMainFrame::KeyFlags and MainFrm.cpp's
// file-local button flags and wheel rest, with SDL's click counts made into Windows' double clicks.
platform::TKeyFlags Keys;
#if !defined(_WIN32)
platform::TClickCounter Clicks; // SDL's click counts as Windows' double clicks (not on Windows: OnButtonMessage)
#endif
platform::TWheel Wheel;
bool LeftButtonPressed = false; // MainFrm.cpp's
bool RightButtonPressed = false;
bool Closing = false;

// The window rectangle as the client stores it (Patella.ini's window position and size, SetWindowedMode): the MFC
// frame's outer rectangle (GetWindowRect, WINDOWPLACEMENT's rcNormalPosition).
struct TOuterRect {
	int Left = 0;
	int Top = 0;
	int Right = 0;
	int Bottom = 0;
};

// CMainFrame::Placement: the windowed placement while fullscreen, and the normal (not maximized) rectangle.
TOuterRect Placement;
bool PlacementMaximized = false;
TOuterRect NormalRect; // the last rectangle the window had while neither maximized, minimized nor fullscreen
bool NormalKnown = false;

// The frame around the client area, which the client's stored rectangles include: the window's borders (GetWindowRect
// against GetClientRect, the original's AddFrameSize). The window has the MFC frame's client edge (SetFrameStyle).
struct TFrame {
	int Top = 0;
	int Left = 0;
	int Bottom = 0;
	int Right = 0;
};

TFrame FrameSize()
{
#if !defined(_WIN32)
	// A scripted run on Linux has the Windows frame of the recordings (WS_OVERLAPPEDWINDOW with its client edge on the
	// recording machine's metrics, 33 above the client area and 10 on each other side), so Patella.ini's 800 x 600
	// outer window is the recording's 780 x 557 client area, under any X11 or Wayland window manager or none (SDL
	// reports no borders under Xvfb or the dummy driver).
	if (platform::Platform().Input.IgnoreCaptureChange())
		return TFrame{33, 10, 10, 10};
#endif
	TFrame Frame;
	if (!SDL_GetWindowBordersSize(Window, &Frame.Top, &Frame.Left, &Frame.Bottom, &Frame.Right))
		Frame = TFrame{};
	return Frame;
}

// Win32's: the extended styles of the original's frame window, which SDL3 does not set. MFC's frame windows have a
// client edge (CFrameWnd::PreCreateWindow's WS_EX_CLIENTEDGE: 2 pixels around the client area), which SetDisplayMode
// takes away with WS_EX_APPWINDOW for fullscreen mode and gives back for windowed mode (ModifyStyleEx). SDL3 reads the
// window's extended styles when it computes the outer rectangle, so its sizes stay the client area's, and the outer
// rectangle (Patella.ini's) is the MFC frame's for the same client area.
void SetFrameStyle([[maybe_unused]] DWORD Remove, [[maybe_unused]] DWORD Add)
{
#if defined(_WIN32)
	const LONG_PTR Style = GetWindowLongPtrA(WindowHandle, GWL_EXSTYLE);
	SetWindowLongPtrA(WindowHandle, GWL_EXSTYLE, static_cast<LONG_PTR>((static_cast<DWORD>(Style) & ~Remove) | Add));
	SetWindowPos(WindowHandle, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
#endif
}

// GetSystemMetrics(SM_CXSCREEN), SM_CYSCREEN: the primary display's size.
void ScreenSize(int &Width, int &Height)
{
	SDL_Rect Bounds{};
	if (!SDL_GetDisplayBounds(SDL_GetPrimaryDisplay(), &Bounds))
		Bounds = SDL_Rect{};
	Width = Bounds.w;
	Height = Bounds.h;
}

// GetWindowPlacement's rcNormalPosition is in workspace coordinates: relative to the primary display's work area,
// which differs from the screen where the taskbar is at the top or the left. The offset, to keep the stored numbers
// the original's (its window then moves by the taskbar at each start, as Tibia.exe's does).
void WorkspaceOffset(int &X, int &Y)
{
	const SDL_DisplayID Display = SDL_GetPrimaryDisplay();
	SDL_Rect Bounds{};
	SDL_Rect Usable{};
	X = 0;
	Y = 0;
	if (SDL_GetDisplayBounds(Display, &Bounds) && SDL_GetDisplayUsableBounds(Display, &Usable)) {
		X = Usable.x - Bounds.x;
		Y = Usable.y - Bounds.y;
	}
}

// GetWindowRect: the outer rectangle on the screen.
TOuterRect WindowRect()
{
	int X = 0;
	int Y = 0;
	int Width = 0;
	int Height = 0;
	SDL_GetWindowPosition(Window, &X, &Y);
	SDL_GetWindowSize(Window, &Width, &Height);
	const TFrame Frame = FrameSize();
	return TOuterRect{X - Frame.Left, Y - Frame.Top, X + Width + Frame.Right, Y + Height + Frame.Bottom};
}

bool IsNormal()
{
	const SDL_WindowFlags Flags = SDL_GetWindowFlags(Window);
	return (Flags & (SDL_WINDOW_MAXIMIZED | SDL_WINDOW_MINIMIZED | SDL_WINDOW_FULLSCREEN)) == 0;
}

bool IsMaximized()
{
	return (SDL_GetWindowFlags(Window) & SDL_WINDOW_MAXIMIZED) != 0;
}

void NoteNormalRect()
{
	if (Window != nullptr && IsNormal()) {
		NormalRect = WindowRect();
		NormalKnown = true;
	}
}

// GetWindowPlacement: the normal rectangle (in workspace coordinates) and whether the window is maximized.
void ReadPlacement()
{
	NoteNormalRect();
	TOuterRect Rect = NormalKnown ? NormalRect : WindowRect();
	int X = 0;
	int Y = 0;
	WorkspaceOffset(X, Y);
	Rect.Left -= X;
	Rect.Right -= X;
	Rect.Top -= Y;
	Rect.Bottom -= Y;
	Placement = Rect;
	PlacementMaximized = IsMaximized();
}

// MoveWindow(x, y, Width, Height, TRUE) with the outer rectangle: the client area inside the frame.
void MoveWindowTo(int X, int Y, int Width, int Height)
{
	const TFrame Frame = FrameSize();
	SDL_SetWindowPosition(Window, X + Frame.Left, Y + Frame.Top);
	SDL_SetWindowSize(Window, Width - Frame.Left - Frame.Right, Height - Frame.Top - Frame.Bottom);
	NoteNormalRect();
}

// SetWindowPlacement(&Placement): the normal rectangle back (from workspace coordinates), maximized again if it was.
void RestorePlacement()
{
	int X = 0;
	int Y = 0;
	WorkspaceOffset(X, Y);
	if (IsMaximized())
		SDL_RestoreWindow(Window);
	MoveWindowTo(Placement.Left + X, Placement.Top + Y, Placement.Right - Placement.Left, Placement.Bottom - Placement.Top);
	if (PlacementMaximized)
		SDL_MaximizeWindow(Window);
}

// CMainFrame::AddFrameSize.
void AddFrameSize(int *Width, int *Height)
{
	const TFrame Frame = FrameSize();
	*Width += Frame.Left + Frame.Right;
	*Height += Frame.Top + Frame.Bottom;
}

// CMainFrame::SetDefaultWindowPosition: 600x450 client area, centred.
void SetDefaultWindowPosition()
{
	int Width = 600;
	int Height = 450;
	AddFrameSize(&Width, &Height);
	int ScreenWidth = 0;
	int ScreenHeight = 0;
	ScreenSize(ScreenWidth, ScreenHeight);
	const int x = (ScreenWidth - Width) / 2;
	const int y = (ScreenHeight - Height) / 2;
	Preferences().SetWindowedMode(x, y, Width, Height, false);
	MoveWindowTo(x, y, Width, Height);
}

// CMainFrame::OnSize: the client area at least 550x450 (SDL_SetWindowMinimumSize keeps the window there; a size below
// it still reaches the client as 550x450).
void OnSize(int cx, int cy)
{
	if ((SDL_GetWindowFlags(Window) & SDL_WINDOW_MINIMIZED) != 0)
		return;
	GUI().Resize(cx < 550 ? 550 : cx, cy < 450 ? 450 : cy);
}

// CMainFrame::OnActivateApp: forgets the held modifiers and leaves fullscreen mode (after the message). Patella-Plus:
// the GUI forgets its held keys too, whose releases may go to another window.
void OnActivateApp()
{
	Keys.Reset();
	GUI().ReleaseKeys();
	if (Preferences().GetViewMode() == 2)
		LeaveFullscreen = true;
}

// CMainFrame::OnDisplayChange: a screen smaller than the window in windowed mode moves it back to the default place.
void OnDisplayChange(int Width, int Height)
{
	if (Preferences().GetViewMode() == 1) {
		const TOuterRect Rect = WindowRect();
		if (Width < Rect.Right - Rect.Left || Height < Rect.Bottom - Rect.Top)
			SetDefaultWindowPosition();
	}
}

void Input(const SDL_Event &Event);

// The event watch (above): called by SDL as it sends each event.
bool SDLCALL WatchEvent([[maybe_unused]] void *UserData, SDL_Event *Event)
{
	if (Window == nullptr)
		return true;
	switch (Event->type) {
	case SDL_EVENT_WINDOW_RESIZED:
		if (Event->window.windowID == SDL_GetWindowID(Window)) {
			NoteNormalRect();
			if (Created)
				OnSize(Event->window.data1, Event->window.data2);
		}
		break;
	case SDL_EVENT_WINDOW_RESTORED:
		// WM_SIZE with SIZE_RESTORED after a minimize: Resize with the size the window has.
		if (Event->window.windowID == SDL_GetWindowID(Window) && Created) {
			int Width = 0;
			int Height = 0;
			SDL_GetWindowSize(Window, &Width, &Height);
			OnSize(Width, Height);
		}
		break;
	case SDL_EVENT_WINDOW_MOVED:
		if (Event->window.windowID == SDL_GetWindowID(Window))
			NoteNormalRect();
		break;
	case SDL_EVENT_WINDOW_FOCUS_GAINED:
	case SDL_EVENT_WINDOW_FOCUS_LOST:
		if (Event->window.windowID == SDL_GetWindowID(Window) && Created)
			OnActivateApp();
		break;
	case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
		if (Event->window.windowID == SDL_GetWindowID(Window))
			CloseWanted = true;
		break;
	case SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED:
		if (const SDL_DisplayMode *Mode = SDL_GetCurrentDisplayMode(Event->display.displayID); Mode != nullptr) {
			DisplayChange = true;
			DisplayWidth = Mode->w;
			DisplayHeight = Mode->h;
		}
		break;
	case SDL_EVENT_KEY_DOWN:
	case SDL_EVENT_KEY_UP:
	case SDL_EVENT_TEXT_INPUT:
	case SDL_EVENT_MOUSE_BUTTON_DOWN:
	case SDL_EVENT_MOUSE_BUTTON_UP:
	case SDL_EVENT_MOUSE_WHEEL:
	case SDL_EVENT_MOUSE_MOTION:
		// The input, as it comes (WM_KEYDOWN, WM_CHAR, WM_LBUTTONDOWN ... in SDL's window procedure); the test build
		// drops the desktop's with a script (IInput::IgnoreDesktopInput, as its message filter DropInput).
		if (!platform::Platform().Input.IgnoreDesktopInput())
			Input(*Event);
		break;
	default: break;
	}
	return true;
}

// CMainFrame::OnClose: Control.cpp may refuse (the logout warning in the game).
void OnClose()
{
	if (!Closing && !GUI().CloseRequest())
		return;
	DestroyWanted = true;
}

// The cursors (MainFrm.cpp's: CMainFrame's constructor loaded them, UpdateMouseCursor sets them) as SDL's.
SDL_Cursor *HandCursor = nullptr;    // cursor resource 0x89 (mouse cursor 6)
SDL_Cursor *SizeCursor = nullptr;    // IDC_SIZENS (mouse cursor 2)
SDL_Cursor *WaitCursor = nullptr;    // IDC_WAIT (mouse cursor 3)
SDL_Cursor *ArrowCursor = nullptr;   // IDC_ARROW (mouse cursor 1)
SDL_Cursor *DefaultCursor = nullptr; // cursor resource 0x84 (the others)

// LoadCursorA(GetModuleHandleA(nullptr), Id) as an SDL cursor: the group's image for the system's cursor size (as
// LoadCursor picks it: LookupIconIdFromDirectoryEx), a monochrome RT_CURSOR resource, decoded (platform/CursorImage.h)
// into SDL_CreateCursor's bitmaps (which make the colour cursor, SDL_CreateColorCursor, with Windows' inverted
// pixels). Null where the resource is missing or not monochrome, as LoadCursor's null cursor.
SDL_Cursor *LoadClientCursor(int Id)
{
#if defined(_WIN32)
	const HMODULE Module = GetModuleHandleA(nullptr);
	HRSRC Group = FindResourceA(Module, MAKEINTRESOURCEA(Id), MAKEINTRESOURCEA(12)); // RT_GROUP_CURSOR
	HGLOBAL GroupData = Group != nullptr ? LoadResource(Module, Group) : nullptr;
	auto *Directory = GroupData != nullptr ? static_cast<PBYTE>(LockResource(GroupData)) : nullptr;
	const int ImageId = Directory != nullptr ? LookupIconIdFromDirectoryEx(Directory, FALSE, 0, 0, LR_DEFAULTCOLOR) : 0;
	HRSRC Image = ImageId != 0 ? FindResourceA(Module, MAKEINTRESOURCEA(ImageId), MAKEINTRESOURCEA(1)) : nullptr; // RT_CURSOR
	HGLOBAL ImageData = Image != nullptr ? LoadResource(Module, Image) : nullptr;
	const auto *Bytes = ImageData != nullptr ? static_cast<const std::uint8_t *>(LockResource(ImageData)) : nullptr;
	const std::size_t BytesSize = Bytes != nullptr ? SizeofResource(Module, Image) : 0;
#else
	// The cursor resources of the local Tibia.exe (or the placeholders), built in (cmake/LinuxX64.cmake,
	// tools/embed_cursors.py): the RT_CURSOR image of the first matching size, as LoadCursor picks one for the
	// system's cursor size.
	const std::span<const std::uint8_t> Resource = platform::EmbeddedCursor(Id);
	const std::uint8_t *Bytes = Resource.empty() ? nullptr : Resource.data();
	const std::size_t BytesSize = Resource.size();
#endif
	if (Bytes == nullptr) {
		log::Warn("cursor resource {} not found", Id);
		return nullptr;
	}
	const std::optional<platform::TMonochromeCursor> Decoded =
		platform::DecodeMonochromeCursor(std::span<const std::uint8_t>(Bytes, BytesSize));
	if (!Decoded) {
		log::Warn("cursor resource {} is not a monochrome cursor", Id);
		return nullptr;
	}
	SDL_Cursor *Cursor = SDL_CreateCursor(Decoded->Data.data(), Decoded->Mask.data(), Decoded->Width, Decoded->Height,
		Decoded->HotX, Decoded->HotY);
	if (Cursor == nullptr)
		log::Warn("SDL_CreateCursor of cursor resource {} failed: {}", Id, SDL_GetError());
	return Cursor;
}

#if defined(_WIN32)
constexpr UINT_PTR InputSubclassId = 122;
#endif

#if !defined(_WIN32)
// SDL's scan code as one of the keys the client tells apart: the position on the keyboard, as Windows' scan code; the
// virtual keys TranslateKey reads follow from it (the keypad's with NumLock: platform::PadNavigates).
platform::TKey KeyOf(SDL_Scancode Code)
{
	using platform::TKey;
	if (Code >= SDL_SCANCODE_F1 && Code <= SDL_SCANCODE_F12)
		return static_cast<TKey>(static_cast<int>(TKey::F1) + (Code - SDL_SCANCODE_F1));
	switch (Code) {
	case SDL_SCANCODE_LSHIFT:
	case SDL_SCANCODE_RSHIFT: return TKey::Shift;
	case SDL_SCANCODE_LCTRL:
	case SDL_SCANCODE_RCTRL: return TKey::Control;
	case SDL_SCANCODE_LALT:
	case SDL_SCANCODE_RALT: return TKey::Alt;
	case SDL_SCANCODE_PAGEUP: return TKey::PageUp;
	case SDL_SCANCODE_PAGEDOWN: return TKey::PageDown;
	case SDL_SCANCODE_END: return TKey::End;
	case SDL_SCANCODE_HOME: return TKey::Home;
	case SDL_SCANCODE_LEFT: return TKey::Left;
	case SDL_SCANCODE_UP: return TKey::Up;
	case SDL_SCANCODE_RIGHT: return TKey::Right;
	case SDL_SCANCODE_DOWN: return TKey::Down;
	case SDL_SCANCODE_INSERT: return TKey::Insert;
	case SDL_SCANCODE_DELETE: return TKey::Delete;
	case SDL_SCANCODE_KP_9: return TKey::PadPageUp;
	case SDL_SCANCODE_KP_3: return TKey::PadPageDown;
	case SDL_SCANCODE_KP_1: return TKey::PadEnd;
	case SDL_SCANCODE_KP_7: return TKey::PadHome;
	case SDL_SCANCODE_KP_4: return TKey::PadLeft;
	case SDL_SCANCODE_KP_8: return TKey::PadUp;
	case SDL_SCANCODE_KP_6: return TKey::PadRight;
	case SDL_SCANCODE_KP_2: return TKey::PadDown;
	case SDL_SCANCODE_KP_0: return TKey::PadInsert;
	case SDL_SCANCODE_KP_PERIOD: return TKey::PadDelete;
	case SDL_SCANCODE_RETURN: return TKey::Return;
	case SDL_SCANCODE_KP_ENTER: return TKey::PadEnter;
	case SDL_SCANCODE_ESCAPE: return TKey::Escape;
	case SDL_SCANCODE_TAB: return TKey::Tab;
	case SDL_SCANCODE_BACKSPACE: return TKey::Backspace;
	default: return TKey::Other;
	}
}

// An SDL key event as the client's key: the key, its letter in the active layout (SDL's key code without modifiers:
// with SDL's default "latin_letters" the Latin letter of a letter key in every layout, as Windows' virtual keys A-Z),
// and SDL's modifier state at the key.
platform::TKeyEvent DescribeKey(const SDL_KeyboardEvent &Key)
{
	platform::TKeyEvent Event;
	Event.Key = KeyOf(Key.scancode);
	const SDL_Keycode Letter = SDL_GetKeyFromScancode(Key.scancode, SDL_KMOD_NONE, true);
	if (Letter >= SDLK_A && Letter <= SDLK_Z)
		Event.Letter = static_cast<char>('a' + (Letter - SDLK_A));
	if (Key.scancode >= SDL_SCANCODE_1 && Key.scancode <= SDL_SCANCODE_9)
		Event.Digit = static_cast<char>('1' + (Key.scancode - SDL_SCANCODE_1));
	else if (Key.scancode == SDL_SCANCODE_0)
		Event.Digit = '0';
	Event.Repeat = Key.repeat;
	Event.NumLock = (Key.mod & SDL_KMOD_NUM) != 0;
	Event.Shift = (Key.mod & SDL_KMOD_SHIFT) != 0;
	Event.Control = (Key.mod & SDL_KMOD_CTRL) != 0;
	Event.Alt = (Key.mod & SDL_KMOD_ALT) != 0;
	return Event;
}
#endif

bool IsModifier(platform::TKey Key) // Patella-Plus
{
	return Key == platform::TKey::Shift || Key == platform::TKey::Control || Key == platform::TKey::Alt;
}

// CMainFrame::OnChar: a character of the client's code page.
void OnChar(unsigned int Char)
{
	const int Code = Keys.Character(Char);
	if (Code >= 0)
		GUI().KeyPress(Code);
}

// Whether a key down makes its control character here (platform::KeyCharacter): where SDL's text input is the only
// source of characters, which delivers printable characters only. Not on Windows: there the window's WM_CHAR stays the
// characters' source (OnWindowChar below), control characters included.
#if defined(_WIN32)
constexpr bool KeysMakeCharacters = false;
#else
constexpr bool KeysMakeCharacters = true;
#endif

// CMainFrame::KeyDown with its key's character: a modifier remembered, Alt+F4 closes, the other translated keys go to
// KeyPress; then, where keys make their characters (KeysMakeCharacters), the control character TranslateMessage made
// of the key (WM_CHAR right after the WM_KEYDOWN).
void KeyDown(const platform::TKeyEvent &Key)
{
	const platform::TKeyAction Action = Keys.Down(Key);
	// Patella-Plus
	GUI().NoteKey(Key.Repeat, IsModifier(Key.Key), Key.Letter != 0);
	if (Action.Kind == platform::TKeyAction::TKind::Close) {
		OnClose();
		return;
	}
	if (Action.Kind == platform::TKeyAction::TKind::Press)
		GUI().KeyPress(Action.Code);
	else if (Key.Digit != 0 && (Keys.Flags() & (KEY_CONTROL | KEY_ALT)) == KEY_CONTROL)
		GUI().PressDigit(Keys.Flags() | Key.Digit); // Patella-Plus: its character, where there is one, is dropped (TKeyFlags::Character)
	if (KeysMakeCharacters) {
		const int Char = platform::KeyCharacter(Key);
		if (Char >= 0)
			OnChar(static_cast<unsigned int>(Char));
	}
}

// CMainFrame::KeyUp: a modifier forgotten. Patella-Plus, not in the original: the released key also goes to
// TGUI::KeyRelease, named as KeyPress got it but without the flags (a modifier its flag, a letter in lower case), so
// that a walk the key holds ends.
void KeyUp(const platform::TKeyEvent &Key)
{
	Keys.Up(Key);
	GUI().NoteKey(false, true, false); // Patella-Plus: a character that comes without a key down (an IME's) is no repeat
	const int Code = platform::TranslateKey(Key, 0);
	if (Code > 0)
		GUI().KeyRelease(Code);
	else if (Key.Letter != 0)
		GUI().KeyRelease(Key.Letter);
}

#if !defined(_WIN32)
// SDL_EVENT_KEY_DOWN and SDL_EVENT_KEY_UP, where SDL's key events are the keys' source (not on Windows: OnKeyMessage).
// SDL's repeats are the platform's repeated presses. Patella-Plus: when the window loses the focus, SDL lets go of every key
// by itself (such an event has no raw code), and when it gets the focus back, SDL takes the next repeat of a key that is
// still held for a new press.
SDL_Scancode LastKey = SDL_SCANCODE_UNKNOWN; // the last that went down, no modifier
SDL_Scancode LostKey = SDL_SCANCODE_UNKNOWN; // held when the focus went

void OnKey(const SDL_KeyboardEvent &Event)
{
	platform::TKeyEvent Key = DescribeKey(Event);
	if (Event.down && !IsModifier(Key.Key)) {
		if (Event.scancode == LostKey)
			Key.Repeat = true;
		LostKey = SDL_SCANCODE_UNKNOWN;
		LastKey = Event.scancode;
	} else if (!Event.down && Event.raw == 0 && Event.scancode == LastKey) {
		LostKey = LastKey;
	}
	if (Event.down)
		KeyDown(Key);
	else
		KeyUp(Key);
}
#endif

#if defined(_WIN32)
// On Windows the key messages (WM_KEYDOWN, WM_SYSKEYDOWN, WM_KEYUP, WM_SYSKEYUP), as CMainFrame's
// KeyDown and KeyUp got them: the virtual key with lParam's extended flag, as TranslateKey read them, through the same
// rules (platform/KeyInput.h). SDL's key events would differ from the messages: SDL keeps its own key state and makes or
// drops key events from it (its pump releases a Shift or Windows key that Windows' keyboard state does not hold, such as
// one posted by another program, and then drops that key's WM_KEYUP; a key down of a key it holds is a repeat; it drops
// AltGr's left Control, which the original counted). So on Windows SDL never sees the key messages, as the MFC frame's
// DefWindowProc never did (no menu from Alt or F10).
platform::TKeyEvent KeyOfMessage(WPARAM VirtualKey, LPARAM LParam)
{
	using platform::TKey;
	const bool Extended = ((static_cast<std::uint32_t>(LParam) >> 24) & 1U) != 0;
	platform::TKeyEvent Key;
	Key.Repeat = ((static_cast<std::uint32_t>(LParam) >> 30) & 1U) != 0; // Patella-Plus: the key was down before
	// NumLock off: the keypad's keys come here only as the navigation keys Windows made them
	switch (VirtualKey) {
	case VK_SHIFT: Key.Key = TKey::Shift; break;
	case VK_CONTROL: Key.Key = TKey::Control; break;
	case VK_MENU: Key.Key = TKey::Alt; break;
	case VK_PRIOR: Key.Key = Extended ? TKey::PageUp : TKey::PadPageUp; break;
	case VK_NEXT: Key.Key = Extended ? TKey::PageDown : TKey::PadPageDown; break;
	case VK_END: Key.Key = Extended ? TKey::End : TKey::PadEnd; break;
	case VK_HOME: Key.Key = Extended ? TKey::Home : TKey::PadHome; break;
	case VK_LEFT: Key.Key = TKey::Left; break;
	case VK_UP: Key.Key = TKey::Up; break;
	case VK_RIGHT: Key.Key = TKey::Right; break;
	case VK_DOWN: Key.Key = TKey::Down; break;
	case VK_INSERT: Key.Key = TKey::Insert; break;
	case VK_DELETE: Key.Key = TKey::Delete; break;
	case VK_RETURN: Key.Key = TKey::Return; break;
	default:
		if (VirtualKey >= VK_F1 && VirtualKey <= VK_F12)
			Key.Key = static_cast<TKey>(static_cast<int>(TKey::F1) + static_cast<int>(VirtualKey - VK_F1));
		// Patella-Plus: the digit keys' digits.
		if (VirtualKey >= '0' && VirtualKey <= '9')
			Key.Digit = static_cast<char>(VirtualKey);
		// Patella-Plus: the letter keys' letters, for KeyUp (their characters still come as WM_CHAR).
		if (VirtualKey >= 'A' && VirtualKey <= 'Z')
			Key.Letter = static_cast<char>('a' + (VirtualKey - 'A'));
		break;
	}
	return Key;
}

void OnKeyMessage(UINT Message, WPARAM WParam, LPARAM LParam)
{
	const platform::TKeyEvent Key = KeyOfMessage(WParam, LParam);
	if (Message == WM_KEYDOWN || Message == WM_SYSKEYDOWN)
		KeyDown(Key);
	else
		KeyUp(Key);
}
#endif

// SDL_EVENT_TEXT_INPUT: the characters of the typed text (WM_CHAR, which an ANSI window got in the code page), each
// converted to the client's Windows-1252 (a character it does not have is '?', as Windows' conversion for the ANSI
// window made it on this code page).
void OnText(const char *Text)
{
	if (Text == nullptr)
		return;
	for (const char Byte : text::Utf8ToCp1252(Text))
		OnChar(static_cast<unsigned char>(Byte));
}

#if defined(_WIN32)
// On Windows: the window's WM_CHAR (a UTF-16 unit: SDL's window is a Unicode window; a surrogate pair comes as two), as
// CMainFrame::OnChar got it, converted to the client's Windows-1252 and handed to OnChar. SDL's text events would
// differ from the original's WM_CHAR: SDL delivers text only to the window with the keyboard focus and drops every text
// that starts with a control character, but the original handled every WM_CHAR its window got, focused or not, posted
// by another program or made by TranslateMessage (Return, Tab, Ctrl+letter ...). So on Windows SDL never sees WM_CHAR;
// its text events still bring the IME's results (SDL takes those from WM_IME_COMPOSITION itself) and the test mode's
// scripted characters (OnText).
char16_t HighSurrogate = 0;

void OnWindowChar(WPARAM WParam)
{
	const auto Unit = static_cast<char16_t>(WParam & 0xffff);
	if (Unit >= 0xd800 && Unit <= 0xdbff) {
		HighSurrogate = Unit;
		return;
	}
	std::u16string Text;
	if (HighSurrogate != 0 && Unit >= 0xdc00 && Unit <= 0xdfff)
		Text.push_back(HighSurrogate);
	HighSurrogate = 0;
	Text.push_back(Unit);
	for (const char Byte : text::Utf16ToCp1252(Text))
		OnChar(static_cast<unsigned char>(Byte));
}
#endif

bool InsideClient(float X, float Y)
{
	int Width = 0;
	int Height = 0;
	SDL_GetWindowSize(Window, &Width, &Height);
	return X >= 0.0F && Y >= 0.0F && X < static_cast<float>(Width) && Y < static_cast<float>(Height);
}

// CMainFrame::OnSetCursor's moment: Windows sends WM_SETCURSOR as the mouse moves or a button goes down over the
// window, when no window has the capture; in the client area (always in fullscreen mode) the client sets its cursor.
// SDL sets the cursor UpdateMouseCursor chose at each WM_SETCURSOR itself; this keeps the original's updates in between
// (a change of the client's cursor or of its Windows-pointer option, read again at the next move).
void OnSetCursor(float X, float Y)
{
	if (LeftButtonPressed || RightButtonPressed)
		return;
	if (Preferences().GetViewMode() != 2 && !InsideClient(X, Y))
		return;
	UpdateMouseCursor();
}

// The mouse capture (SetCapture, ReleaseCapture): SDL_CaptureMouse. SDL refuses it while no window of the process has
// the keyboard focus, and takes none while the mouse is not over the window as SDL saw it, where SetCapture took it (a
// click posted to the window by another program, or one in the test mode); on Windows the capture is then
// SetCapture's, as the original's, and released with ReleaseCapture.
#if defined(_WIN32)
bool Win32Capture = false;
#endif

void TakeCapture()
{
	if (SDL_CaptureMouse(true) && (SDL_GetWindowFlags(Window) & SDL_WINDOW_MOUSE_CAPTURE) != 0)
		return;
#if defined(_WIN32)
	::SetCapture(WindowHandle);
	Win32Capture = true;
#endif
}

void FreeCapture()
{
	SDL_CaptureMouse(false);
#if defined(_WIN32)
	if (Win32Capture) {
		Win32Capture = false;
		::ReleaseCapture();
	}
#endif
}

// The button handlers of CMainFrame: the first button down takes the mouse, the last one up releases it. A left double
// click is LeftButtonDoubleClick; a right double click is a click (OnRButtonDblClk).
void ButtonDown(const POINT &Point, bool Left, bool Double)
{
	if (Left) {
		if (Double)
			GUI().LeftButtonDoubleClick(Point.x, Point.y, Keys.Flags());
		else
			GUI().LeftButtonDown(Point.x, Point.y, Keys.Flags());
		LeftButtonPressed = true;
		if (!RightButtonPressed)
			TakeCapture();
	} else {
		GUI().RightButtonDown(Point.x, Point.y, Keys.Flags());
		RightButtonPressed = true;
		if (!LeftButtonPressed)
			TakeCapture();
	}
}

void ButtonUp(const POINT &Point, bool Left)
{
	if (Left) {
		if (LeftButtonPressed) {
			GUI().LeftButtonUp(Point.x, Point.y, Keys.Flags());
			LeftButtonPressed = false;
			if (!RightButtonPressed)
				FreeCapture();
		}
	} else if (RightButtonPressed) {
		GUI().RightButtonUp(Point.x, Point.y, Keys.Flags());
		RightButtonPressed = false;
		if (!LeftButtonPressed)
			FreeCapture();
	}
}

#if !defined(_WIN32)
// The window's point of a mouse event (window coordinates; negative or past the size while the mouse is captured): in
// fullscreen mode a screen point (ClientToScreen), as the button handlers of CMainFrame passed them.
POINT EventPoint(float X, float Y)
{
	int x = static_cast<int>(std::floor(X));
	int y = static_cast<int>(std::floor(Y));
	if (Preferences().GetViewMode() == 2)
		ClientToScreen(x, y);
	return POINT{x, y};
}

// SDL_EVENT_MOUSE_BUTTON_DOWN and _UP, where SDL's button events are the buttons' source (not on Windows: OnButtonMessage
// below). The point is SDL's mouse position at the button (its last motion's). Whether a press is a double click:
// Windows' rule over SDL's click counts (platform::TClickCounter; every button's presses count, as every button's
// messages reset Windows' double click). The middle and side buttons have no
// handler, as in the original.
void OnButton(const SDL_MouseButtonEvent &Event)
{
	if (Event.down) {
		const bool Double = Clicks.IsDouble(Event.button, Event.clicks);
		if (Event.button != SDL_BUTTON_LEFT && Event.button != SDL_BUTTON_RIGHT)
			return;
		OnSetCursor(Event.x, Event.y);
		ButtonDown(EventPoint(Event.x, Event.y), Event.button == SDL_BUTTON_LEFT, Double);
	} else if (Event.button == SDL_BUTTON_LEFT || Event.button == SDL_BUTTON_RIGHT) {
		ButtonUp(EventPoint(Event.x, Event.y), Event.button == SDL_BUTTON_LEFT);
	}
}
#endif

#if defined(_WIN32)
// On Windows: the button messages, as CMainFrame's handlers got them (OnLButtonDown, OnLButtonDblClk, OnLButtonUp,
// OnRButtonDown, OnRButtonDblClk, OnRButtonUp), after SDL's window procedure has seen them (their Default()). SDL's
// button events would differ from the original's messages: their point is SDL's last mouse position, not the message's
// (a click posted by another program comes without the cursor there: SDL had the real cursor's place, clamped to the
// window), their double clicks SDL's own count over its clock, not the message Windows made (WM_LBUTTONDBLCLK), and SDL
// makes or drops presses from the message's MK_ flags against its own button state. So on Windows SDL's button events
// are not used, and each button message is the press or release it says, at its point (in fullscreen mode a screen
// point).
void OnButtonMessage(UINT Message, LPARAM LParam)
{
	int x = static_cast<short>(LOWORD(LParam));
	int y = static_cast<short>(HIWORD(LParam));
	if (Preferences().GetViewMode() == 2)
		ClientToScreen(x, y);
	const POINT Point{x, y};
	switch (Message) {
	case WM_LBUTTONDOWN: ButtonDown(Point, true, false); break;
	case WM_LBUTTONDBLCLK: ButtonDown(Point, true, true); break;
	case WM_RBUTTONDOWN:
	case WM_RBUTTONDBLCLK: ButtonDown(Point, false, false); break;
	case WM_LBUTTONUP: ButtonUp(Point, true); break;
	case WM_RBUTTONUP: ButtonUp(Point, false); break;
	default: break;
	}
}
#endif

// CMainFrame::OnMouseWheel: one MouseWheel call per notch (WM_MOUSEWHEEL's 120; SDL's wheel distance is notches) at
// the client's mouse position. The horizontal wheel has no handler.
void OnWheel(const SDL_MouseWheelEvent &Event)
{
	float Distance = Event.y * 120.0F;
	if (Event.direction == SDL_MOUSEWHEEL_FLIPPED)
		Distance = -Distance;
	const int Notches = Wheel.Notches(static_cast<int>(std::lround(Distance)));
	for (int i = 0; i < std::abs(Notches); i++) {
		// The original's order: a call's arguments right to left (MSVC; GCC and Clang may differ).
		const int MouseY = Interaction().GetMouseY();
		GUI().MouseWheel(Interaction().GetMouseX(), MouseY, Notches > 0 ? 1 : 2);
	}
}

// Every input event of the window (the event watch's), once the client has its window (InitMainWindow).
void Input(const SDL_Event &Event)
{
	if (!Created)
		return;
	switch (Event.type) {
	case SDL_EVENT_KEY_DOWN:
	case SDL_EVENT_KEY_UP:
#if !defined(_WIN32)
		OnKey(Event.key); // on Windows the key messages (OnKeyMessage)
#endif
		break;
	case SDL_EVENT_TEXT_INPUT: OnText(Event.text.text); break;
	case SDL_EVENT_MOUSE_BUTTON_DOWN:
	case SDL_EVENT_MOUSE_BUTTON_UP:
#if !defined(_WIN32)
		OnButton(Event.button); // on Windows the button messages (OnButtonMessage)
#endif
		break;
	case SDL_EVENT_MOUSE_WHEEL: OnWheel(Event.wheel); break;
	case SDL_EVENT_MOUSE_MOTION: OnSetCursor(Event.motion.x, Event.motion.y); break;
	default: break;
	}
}

#if defined(_WIN32)
// CMainFrame::OnCaptureChanged: another window took the mouse; the held buttons are released at the cursor. SDL has no
// event for a lost capture, so on Windows it is still the window's WM_CAPTURECHANGED (the subclass below), which comes
// also when the client releases the capture itself, after it has cleared its button flags (nothing to do then).
// SDL's capture state is then set free too (FreeCapture), so that the next press takes the mouse again.
void OnCaptureChanged()
{
	if (platform::Platform().Input.IgnoreCaptureChange())
		return;
	POINT Point;
	platform::ReadCursorPosition(platform::Platform().Input, Point); // GetCursorPos
	if (Preferences().GetViewMode() == 1) {
		int x = Point.x;
		int y = Point.y;
		ScreenToClient(x, y);
		Point = POINT{x, y};
	}
	if (LeftButtonPressed) {
		GUI().LeftButtonUp(Point.x, Point.y, Keys.Flags());
		LeftButtonPressed = false;
	}
	if (RightButtonPressed) {
		GUI().RightButtonUp(Point.x, Point.y, Keys.Flags());
		RightButtonPressed = false;
	}
	FreeCapture();
}
#endif

// CMainFrame::OnHostResolved: the name lookup is done (Error 0: the address is there). The portable socket's Poll calls
// it (HostResolved, below), where WSAAsyncGetHostByName posted WM_USER + 1 to the window.
void OnHostResolved(int Error)
{
	if (Error == 0) {
		if (Session().GetConnectionState() != CONNECTION_RESOLVING_LOGIN_SERVER) {
			Network().SetConnectionTimeout(0);
			Session().SetConnectionState(CONNECTION_OFFLINE);
			Network().Disconnect(true);
			// NOLINTNEXTLINE(cppcoreguidelines-owning-memory): a block of the message queue, freed with its message
			char *Text = new char[1024];
			Network().GetErrorMessage(patella::TSpan<char, ERROR_MESSAGE_SIZE>(Text, ERROR_MESSAGE_SIZE), -1, 1);
			Interaction().AddMessage(1, reinterpret_cast<INT_PTR>("Connection failed"),
				reinterpret_cast<INT_PTR>(Text));
			return;
		}
		Network().SetConnectionTimeout(0);
		Network().SetServerIPAddress(Network().GetResolvedIPAddress());
		Session().SetConnectionState(CONNECTION_CONNECTING_LOGIN_SERVER);
	} else {
		Network().SetConnectionTimeout(0);
		Session().SetConnectionState(CONNECTION_OFFLINE);
		Network().SetServerError(Error);
	}
	Network().ConnectToLoginServer();
}

#if defined(_WIN32)
// The SDL window's subclass, for what SDL3 has no event for or gives otherwise: the loss of the mouse capture
// (WM_CAPTURECHANGED, then SDL's own handling of it), the typed characters (WM_CHAR, OnWindowChar), the mouse buttons
// (OnButtonMessage), the keys (OnKeyMessage), the test mode's main timer ticks (WM_TIMER 1: with a script the driver
// dispatches them) and the fullscreen window's hit test. The wheel, the cursors, the capture, the window's coordinates
// and the IME's text are SDL's.
LRESULT CALLBACK InputProc(HWND Hwnd, UINT Message, WPARAM WParam, LPARAM LParam, [[maybe_unused]] UINT_PTR Id,
	[[maybe_unused]] DWORD_PTR Data)
{
	switch (Message) {
	case WM_CAPTURECHANGED: OnCaptureChanged(); break;
	case WM_KEYDOWN:
	case WM_SYSKEYDOWN:
	case WM_KEYUP:
	case WM_SYSKEYUP:
		if (Created)
			OnKeyMessage(Message, WParam, LParam);
		return 0;
	case WM_CHAR:
		// CMainFrame::OnChar called Default() first (DefWindowProc: nothing for WM_CHAR).
		::DefWindowProcW(Hwnd, Message, WParam, LParam);
		if (Created)
			OnWindowChar(WParam);
		return 0;
	case WM_LBUTTONDOWN:
	case WM_LBUTTONDBLCLK:
	case WM_LBUTTONUP:
	case WM_RBUTTONDOWN:
	case WM_RBUTTONDBLCLK:
	case WM_RBUTTONUP: {
		const LRESULT Result = DefSubclassProc(Hwnd, Message, WParam, LParam); // SDL's (its button events unused)
		if (Created)
			OnButtonMessage(Message, LParam);
		return Result;
	}
	case WM_TIMER:
		// CMainFrame::OnTimer: the test mode's ticks (with a script the driver dispatches WM_TIMER 1); the loop's own
		// timer does not use WM_TIMER.
		::DefWindowProcA(Hwnd, Message, WParam, LParam);
		GUI().TimerEvent();
		return 0;
	case WM_NCHITTEST:
		if (Preferences().GetViewMode() == 2)
			return HTCLIENT;
		break;
	case WM_NCDESTROY: RemoveWindowSubclass(Hwnd, InputProc, InputSubclassId); break;
	default: break;
	}
	return DefSubclassProc(Hwnd, Message, WParam, LParam);
}

#endif // _WIN32

// What a message noted for the loop (above): a close answered (OnClose), fullscreen left (OnActivateApp), a display
// change (OnDisplayChange), the window destroyed (OnDestroy and the frame's destructor).
void DestroyFrame();

void HandleNoted()
{
	if (LeaveFullscreen) {
		LeaveFullscreen = false;
		if (Window != nullptr && Preferences().GetViewMode() == 2)
			SetDisplayMode(1);
	}
	if (DisplayChange) {
		DisplayChange = false;
		if (Window != nullptr)
			OnDisplayChange(DisplayWidth, DisplayHeight);
	}
	if (CloseWanted) {
		CloseWanted = false;
		if (Window != nullptr)
			OnClose();
	}
	if (DestroyWanted) {
		DestroyWanted = false;
		DestroyFrame();
	}
}

// CMainFrame::DestroyWindow (fullscreen mode left first), OnDestroy (the windowed position saved for Patella.ini, the
// timer stopped, the cursors destroyed), the window destroyed, and the frame's destructor (ExitControl).
void DestroyFrame()
{
	if (Window == nullptr)
		return;
	if (Preferences().GetViewMode() == 2)
		SetDisplayMode(1);
	if (Preferences().GetViewMode() == 1)
		ReadPlacement();
	Preferences().SetWindowedMode(Placement.Left, Placement.Top, Placement.Right - Placement.Left,
		Placement.Bottom - Placement.Top, IsMaximized());
	platform::Platform().Input.StopTimer(WindowHandle, 1); // KillTimer (the loop's timer)
	// The cursors (OnDestroy destroyed the two of the client's resources; all five are SDL's).
	for (SDL_Cursor **Cursor : {&DefaultCursor, &HandCursor, &ArrowCursor, &SizeCursor, &WaitCursor}) {
		SDL_DestroyCursor(*Cursor);
		*Cursor = nullptr;
	}
	Created = false;
	SDL_DestroyWindow(Window);
	Window = nullptr;
	WindowHandle = nullptr;
	Destroyed = true;
	GUI().ExitControl();
}

} // namespace

bool Create(bool Gamemaster, const char *Title, const char *ClassName)
{
	// SDL3's settings for the client (before SDL_Init): its own message pump stays off on Windows (the loop below
	// pumps); no DPI awareness (the original's process is not DPI aware: no manifest; SDL3 would declare per-monitor
	// awareness); no mouse capture of its own (the client takes the capture itself); the class icon is the client's
	// (resource 128, which InitInstance gave the MFC frame's class and WM_SETICON); a fullscreen window is not
	// minimized when it loses the focus (the client leaves fullscreen mode instead, OnActivateApp); Alt+F4 is the
	// client's key (KeyDown).
	// The input as Windows gave it to the MFC frame: the click that activates the window is a click (Windows'
	// WM_MOUSEACTIVATE default; SDL would drop it from its own button state); the system menu's keys (Alt+Space:
	// WM_SYSCHAR, SC_KEYMENU) work, as DefWindowProc gave them; the frame keeps Windows' cursors while the client's is
	// hidden.
	SDL_SetHint(SDL_HINT_WINDOWS_ENABLE_MESSAGELOOP, "0");
	SDL_SetHint("SDL_WINDOWS_DPI_AWARENESS", "unaware");
	SDL_SetHint(SDL_HINT_MOUSE_AUTO_CAPTURE, "0");
	SDL_SetHint(SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH, "1");
	SDL_SetHint(SDL_HINT_WINDOWS_ENABLE_MENU_MNEMONICS, "1");
	SDL_SetHint(SDL_HINT_WINDOW_FRAME_USABLE_WHILE_CURSOR_HIDDEN, "1");
	SDL_SetHint(SDL_HINT_WINDOWS_INTRESOURCE_ICON, "128");
	SDL_SetHint(SDL_HINT_WINDOWS_INTRESOURCE_ICON_SMALL, "128");
	SDL_SetHint(SDL_HINT_VIDEO_MINIMIZE_ON_FOCUS_LOSS, "0");
	SDL_SetHint(SDL_HINT_WINDOWS_CLOSE_ON_ALT_F4, "0");
	SDL_SetHint(SDL_HINT_QUIT_ON_LAST_WINDOW_CLOSE, "0");
	SDL_SetMainReady();
#if defined(_WIN32)
	// The window class: InitInstance's (the client's class name, CS_OWNDC | CS_DBLCLKS | CS_HREDRAW | CS_VREDRAW), so
	// that the start's count of the Tibia windows (CountTibiaWindows) finds this window by its class as by its title,
	// and Windows makes the double clicks the client handles.
	if (!SDL_RegisterApp(ClassName, CS_OWNDC | CS_DBLCLKS | CS_HREDRAW | CS_VREDRAW, GetModuleHandleA(nullptr))) {
		log::Error("SDL_RegisterApp failed: {}", SDL_GetError());
		return false;
	}
#else
	static_cast<void>(ClassName);
	// A headless test client (--test-headless) has no display at all: SDL's dummy video driver.
	if (platform::Platform().Window.Headless())
		SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy"); // read at SDL_Init; a display-less run never probes X11 or Wayland
#endif
	if (!SDL_Init(SDL_INIT_VIDEO)) {
		log::Error("SDL_Init failed: {}", SDL_GetError());
		return false;
	}
	log::Info("SDL {}.{}.{} (built with {}.{}.{})", SDL_VERSIONNUM_MAJOR(SDL_GetVersion()),
		SDL_VERSIONNUM_MINOR(SDL_GetVersion()), SDL_VERSIONNUM_MICRO(SDL_GetVersion()), SDL_MAJOR_VERSION,
		SDL_MINOR_VERSION, SDL_MICRO_VERSION);
	SDL_AddEventWatch(WatchEvent, nullptr);

	// CMainFrame's constructor.
	Keys.Reset();
	memset(Network().PacketHeader.data(), 0, sizeof(Network().PacketHeader));
	// The cursors (SDL's system cursors for IDC_ARROW, IDC_SIZENS and IDC_WAIT, which SDL loads as those on Windows;
	// the client's two from its resources, LoadClientCursor).
	ArrowCursor = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_DEFAULT);
	SizeCursor = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_NS_RESIZE);
	WaitCursor = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_WAIT);
	DefaultCursor = LoadClientCursor(0x84);
	HandCursor = LoadClientCursor(0x89);
	Preferences().SetWindowedMode(-1, -1, 0, 0, false);
	// Patella-Plus: the servers' automap files, and the folder of the original's.
	const patella::platform::TDataFileSystem &Files = patella::platform::SystemFileSystem();
	const std::filesystem::path OldFiles = Files.PathOf("00000000.map").parent_path();
	Map().SetAutomapFolders(Files.SettingsFolder() / "automap", OldFiles.empty() ? "." : OldFiles);
	GUI().InitControl(Gamemaster);
	Preferences().SetViewMode(1);

	// Create (CFrameWnd::Create with WS_OVERLAPPEDWINDOW: SDL's resizable window), hidden, as the MFC frame is until
	// InitInstance shows it.
	// On Linux SDL_Vulkan_CreateSurface needs the Vulkan flag (the surface is the main window's own there,
	// PresentWindow.h; on Windows each device has a window of its own).
#if defined(_WIN32)
	constexpr SDL_WindowFlags VulkanFlag = 0;
#else
	// A headless run has SDL's dummy video driver, which has no Vulkan surfaces and no use for them.
	const SDL_WindowFlags VulkanFlag = platform::Platform().Window.Headless() ? 0 : SDL_WINDOW_VULKAN;
#endif
	Window = SDL_CreateWindow(Title, 600, 450, SDL_WINDOW_HIDDEN | SDL_WINDOW_RESIZABLE | VulkanFlag);
	if (Window == nullptr) {
		log::Error("SDL_CreateWindow failed: {}", SDL_GetError());
		return false;
	}
#if defined(_WIN32)
	WindowHandle = static_cast<HWND>(
		SDL_GetPointerProperty(SDL_GetWindowProperties(Window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
	if (WindowHandle == nullptr || !SetWindowSubclass(WindowHandle, InputProc, InputSubclassId, 0)) {
		log::Error("the SDL window has no window handle to subclass");
		SDL_DestroyWindow(Window);
		Window = nullptr;
		WindowHandle = nullptr;
		return false;
	}
#else
	// Linux: the client knows the window by the SDL_Window itself (platform/SdlPlatform.cpp SdlWindowOf).
	WindowHandle = reinterpret_cast<HWND>(Window);
	// The window icon, which on Windows is the window class's (resource 128). SDL's dummy driver has none.
	if (!platform::Platform().Window.Headless())
		platform::ApplyWindowIcon(Window);
#endif
	SetFrameStyle(0, WS_EX_CLIENTEDGE); // CFrameWnd::PreCreateWindow's
	// OnGetMinMaxInfo: the client area at least 550x450.
	SDL_SetWindowMinimumSize(Window, 550, 450);
	// The typed characters as SDL_EVENT_TEXT_INPUT (WM_CHAR, the IME's results, dead keys combined), for as long as the
	// window lives.
	if (!SDL_StartTextInput(Window))
		log::Warn("SDL_StartTextInput failed: {}", SDL_GetError());

	// CMainFrame::OnCreate.
	int ClientWidth = 0;
	int ClientHeight = 0;
	SDL_GetWindowSize(Window, &ClientWidth, &ClientHeight);
	GUI().InitMainWindow(ClientWidth, ClientHeight, ExitProgram, SetDisplayMode, OpenURL);
	GUI().InitWindow(WindowHandle, ExitProgram, SetDisplayMode, OpenURL);
	Created = true;
	int x, y, Width, Height;
	bool Maximized;
	Preferences().GetWindowedMode(&x, &y, &Width, &Height, &Maximized);
	int ScreenWidth = 0;
	int ScreenHeight = 0;
	ScreenSize(ScreenWidth, ScreenHeight);
	if (x >= 0 && y >= 0 && x + Width <= ScreenWidth && y + Height <= ScreenHeight)
		MoveWindowTo(x, y, Width, Height);
	else
		SetDefaultWindowPosition();
	platform::Platform().Input.StartTimer(WindowHandle, 1, 100); // the loop's timer
	// The WM_SIZE that CreateWindowEx sends after WM_CREATE: the client gets the window's size once more.
	SDL_GetWindowSize(Window, &ClientWidth, &ClientHeight);
	OnSize(ClientWidth, ClientHeight);
	return true;
}

platform::TWindowHandle Handle()
{
	return WindowHandle;
}

void Show(bool Maximized)
{
	if (Window == nullptr)
		return;
	// A headless test client's window is never shown (nor maximized: SDL keeps a hidden window's maximize for its
	// show); it keeps its place and size and gets its messages as a shown one.
	if (platform::Platform().Window.Headless()) {
		if (Maximized)
			log::Warn("headless: the window stays hidden, so it is not maximized");
	} else {
		SDL_ShowWindow(Window);
		if (Maximized)
			SDL_MaximizeWindow(Window);
	}
	SDL_SyncWindow(Window);
	HandleNoted();
}

void Hide()
{
	if (Window != nullptr)
		SDL_HideWindow(Window);
}

int Run(void (*Idle)())
{
	while (!Destroyed) {
#if defined(_WIN32)
		// Win32's on Windows: the thread's messages, as MFC's PumpMessage dispatched them (the test build drops the
		// desktop's input with a script), each followed by what it noted; SDL's own pump is off
		// (SDL_HINT_WINDOWS_ENABLE_MESSAGELOOP: its order differs).
		MSG Message = {};
		while (!Destroyed && ::PeekMessageA(&Message, nullptr, 0, 0, PM_REMOVE)) {
			if (Message.message == WM_QUIT) {
				SDL_Quit();
				return static_cast<int>(Message.wParam);
			}
			::TranslateMessage(&Message);
			::DispatchMessageA(&Message);
			HandleNoted();
		}
		if (Destroyed)
			break;
#endif
		// The rest of SDL's work; its events have been seen by the watch.
		SDL_PumpEvents();
		SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
		HandleNoted();
		if (Destroyed)
			break;
		// The main timer in the loop: WM_TIMER came when the queue was otherwise empty.
		if (platform::SdlLoopInput().TimerDue(platform::Platform().Clock.Milliseconds()))
			GUI().TimerEvent();
		Idle();
	}
	SDL_Quit();
	return 0;
}

void HostResolved(int Error)
{
	OnHostResolved(Error);
}

// MainFrm.cpp's ExitProgram: closes the client without asking. Win32's: a posted WM_CLOSE (SDL's
// window procedure makes it the close request), so that it comes after the messages already queued, as MFC's.
void ExitProgram()
{
	Closing = true;
#if defined(_WIN32)
	if (WindowHandle != nullptr)
		PostMessageA(WindowHandle, WM_CLOSE, 0, 0);
#else
	// The close request SDL_EVENT_WINDOW_CLOSE_REQUESTED would make, for the loop.
	CloseWanted = true;
#endif
}

// MainFrm.cpp's SetDisplayMode: view mode 2 is fullscreen (SDL's fullscreen desktop window, the original's topmost
// popup window over the whole screen; the Vulkan engine then switches the display's mode through IWindow), 1 a normal
// window at its old placement.
void SetDisplayMode(int ViewMode)
{
	if (Window == nullptr)
		return;
	if (Preferences().GetViewMode() == 1)
		ReadPlacement();
	Preferences().SetViewMode(ViewMode);
	if (ViewMode == 2) {
		SetFrameStyle(WS_EX_APPWINDOW | WS_EX_CLIENTEDGE, 0);
		GUI().Redraw(false);
		SDL_SetWindowFullscreen(Window, true);
		SDL_SyncWindow(Window);
		GUI().Resize(0, 0);
	} else {
		SetFrameStyle(0, WS_EX_APPWINDOW | WS_EX_CLIENTEDGE);
		GUI().Redraw(false);
		// The display back in the desktop's mode first, by the one path that makes sure of it (not SDL's own when the
		// window leaves fullscreen); the Vulkan engine's ExitDisplay finds nothing left to do.
		platform::SdlSetFullscreenMode(WindowHandle, nullptr);
		SDL_SetWindowFullscreen(Window, false);
		SDL_SyncWindow(Window);
		RestorePlacement();
	}
}

// MainFrm.cpp's OpenURL: leaves fullscreen mode first. SDL_OpenURL (on Windows ShellExecuteW's "open", the default
// verb, with SW_SHOWNORMAL) gets the URL (the client's text) in UTF-8. A failure is not reported to the client.
void OpenURL(const char *URL)
{
	if (Preferences().GetViewMode() == 2)
		SetDisplayMode(1);
	if (!SDL_OpenURL(text::Cp1252ToUtf8(URL).c_str()))
		log::Warn("SDL_OpenURL failed: {}", SDL_GetError());
}

// MainFrm.cpp's UpdateMouseCursor: the cursor for the client's mouse cursor (Status.cpp), or none when the client draws
// its own (SetCursor(NULL): SDL_HideCursor). They are SDL's cursors, which SDL sets in the client area (its
// WM_SETCURSOR); a cursor that could not be made is none, as SetCursor of LoadCursor's null cursor.
void UpdateMouseCursor()
{
	SDL_Cursor *Cursor = nullptr;
	if (Preferences().GetWindowsMousepointer()) {
		Cursor = DefaultCursor;
		switch (Interaction().GetMouseCursor()) {
		case CURSOR_ARROW: Cursor = ArrowCursor; break;
		case CURSOR_SIZENS: Cursor = SizeCursor; break;
		case CURSOR_WAIT: Cursor = WaitCursor; break;
		case CURSOR_CROSSHAIR:
		case CURSOR_DRAG: break;
		case CURSOR_MAGNIFIER: Cursor = HandCursor; break;
		default: return;
		}
	}
	if (Cursor == nullptr) {
		SDL_HideCursor();
		return;
	}
	SDL_SetCursor(Cursor);
	SDL_ShowCursor();
}

void ScreenToClient(int &X, int &Y)
{
	if (Window == nullptr)
		return;
	int Left = 0;
	int Top = 0;
	SDL_GetWindowPosition(Window, &Left, &Top);
	X -= Left;
	Y -= Top;
}

void ClientToScreen(int &X, int &Y)
{
	if (Window == nullptr)
		return;
	int Left = 0;
	int Top = 0;
	SDL_GetWindowPosition(Window, &Left, &Top);
	X += Left;
	Y += Top;
}

} // namespace patella::sdlframe

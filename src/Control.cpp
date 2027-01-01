// Control.cpp: the client's main control flow: graphics device changes, redrawing the screen, mouse and keyboard input,
// the timer, the event queue that opens dialogs and starts connections, the network callbacks with the packet
// dispatcher, and start-up and shutdown of all modules.
//
// The functions are TGUI's members (GUI.h), the data they read TGUI's and,
// through its constructor references, TNetwork's and TCommunication's.
//
// Errors pass through the functions here, but for three that catch them:
// CheckSurface (an error of the surface becomes PROGRAM_ERROR 12),
// ChangeDevice (each step's error with its message) and InitControl (a
// PROGRAM_ERROR shuts the modules down again).
//
// The event queue (Status.cpp, AddMessage and FetchMessage) carries a type
// and two parameters; ProcessEvents turns each event into a dialog, a context
// menu or an action. Parameters that are strings or arrays belong to the
// event and are deleted here.

#include "Chats.h" // first: its common.h configures the CRT for the headers after it
#include "AutomapFile.h"
#include "BuildTexts.h"
#include "ClientVersion.h"
#include "log/Log.h"
#include "LoginPasswords.h"
#include "ContextMenus.h"
#include "Dialogs.h"
#include "DialogModels.h"
#include "DialogWindow.h" // Patella-Plus: BATTLE_WINDOW, 8.60's tutorial hint 7
#include "Help.h"
#include "Inventory.h"
#include "MainWindow.h"
#include "ModFrames.h"
#include "Network.h"
#include "NpcTradeWindow.h"
#include "Map.h"
#include "Objects.h"
#include "Communication.h"
#include "mods/ClientScreen.h"
#include "mods/Mods.h"
#include "Creatures.h"
#include "graphics.h"
#include "Preferences.h"
#include "Skins.h"
#include "Status.h"
#include "Surface.h"
#include "Talk.h"
#include "sysinc.h"
#include "GUI.h"
#include "common.h"
#include "compat/span.h"
#include "platform/Platform.h"
#include "types/FixedString.h"
#include <chrono>
#include <cstdint>
#include <array>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <format>
#include <optional>
#include <string>
#include <vector>
#include <ranges>
#include <string_view>
#include <algorithm>
#include "vulkan/DeviceSettings.h"
#include "vulkan/DeviceChoice.h"

namespace {

// The texts of the user interface that this file shows. The numbers are their places in the original's table of
// texts, a header every file included.
const char *TextCharacterListLoading = "Your character list is being loaded. Please wait."; // 109
const char *TextConnectingGameWorld = "Connecting to the game world. Please wait.";         // 110
const char *TextWaitForCharacterList = "Please wait for your character list.";              // 111
const char *TextLinkCopyWarning =                                                           // 114
	"Warning!\n"
	"You are about to copy a link. Keep in mind that unofficial\n"
	"websites may be used to hack your account! Continue?";
const char *TextRuleViolations = "Rule Violations"; // 145

} // namespace

// cppcoreguidelines-owning-memory and cppcoreguidelines-pro-type-vararg are off for the file, for the original's raw
// owners (the window tree owns its children, the message queue its blocks, the lists their entries) and its varargs
// (TMultiStateButton's constructor, _snprintf).
// NOLINTBEGIN(cppcoreguidelines-owning-memory,cppcoreguidelines-pro-type-vararg)

// The client area changed size (SdlFrame.cpp); in fullscreen mode (view
// mode 2) the screen size counts. An open context menu (action state 11)
// is closed, a dialog (10) is centred again and a help bubble (9)
// follows the main window.
void patella::TGUI::Resize(int Width, int Height)
{
	Interaction.SetMouseCursor(CURSOR_ARROW);
	if (Preferences().GetViewMode() == 2) {
		const TFullscreenMode *Mode = Preferences().GetFullscreenMode();
		Width = Mode->Width;
		Height = Mode->Height;
	}
	MainWindow->SetSize(Width, Height);
	Mods().Settle(); // Patella-Plus: for each size, because the console's height depends on the one before
	if (ModalWindow != nullptr) {
		if (Interaction.GetActionState() == ACTIONSTATE_CONTEXT_MENU) {
			DeleteComponent(ModalWindow);
			ModalWindow = nullptr;
			Interaction.SetActionState(ACTIONSTATE_NONE);
		}
		patella::LimitModDialog(); // Patella-Plus
		if (ModalWindow != nullptr && Interaction.GetActionState() == ACTIONSTATE_DIALOG)
			ModalWindow->SetPosition(MainWindow->Width / 2 - ModalWindow->Width / 2,
				MainWindow->Height / 2 - ModalWindow->Height / 2);
		if (ModalWindow != nullptr && Interaction.GetActionState() == ACTIONSTATE_HELP)
			patella::PlaceHelp(ModalWindow);
	}
}

// Lets the surface check the window and display mode; chooses the
// automatic device when that fails.
void patella::TGUI::CheckSurface(bool Force)
{
	TFullscreenMode *Resolution = Preferences().GetFullscreenMode();
	bool Success;
	try {
		Success = GraphicsEngine().GetSurface()->Init(&WindowHandle, Preferences().GetViewMode(), Resolution, Force);
	} catch (...) {
		throw TProgramError{PROGRAM_ERROR::SURFACE};
	}
	if (!Success)
		ChangeDevice(patella::vulkan::TDeviceButton::Automatic);
	if (GraphicsEngine().GetSurface()->SurfaceRecreated(1))
		Graphics().ResetVideoCache();
}

// A click on one of the advanced graphics options' three device buttons (MainWindow.cpp); CheckSurface
// makes the automatic one's when the surface cannot be set up. A new choice is applied at once: the
// surface is released and the new device tested on a new one (the next CheckSurface creates its
// surfaces). When the test fails, the old choice stays; when it passes, Patella.ini gets the new choice
// as its Device. The button's number becomes the preferences' Engine (vulkan/DeviceSettings.h) when the
// click leaves the choice as it was and when the new device passed its test. In fullscreen mode the
// dialog disables the buttons.
void patella::TGUI::ChangeDevice(patella::vulkan::TDeviceButton Button)
{
	const patella::vulkan::TDeviceChoice OldChoice = GetDeviceChoice();
	const patella::vulkan::TDeviceChoice NewChoice = patella::vulkan::ChoiceAfterButton(OldChoice, Button,
		GetNumberOfGpus(), GetBestGpu());
	if (NewChoice == OldChoice) {
		Preferences().SetEngine(EngineNumberOfButton(Button));
		return;
	}
	SetDeviceChoice(NewChoice);
	GraphicsEngine().GetSurface()->ExitSurfaces();
	GraphicsEngine().SurfaceExitInstance();
	const bool Success = GraphicsEngine().GetSurface()->TestEngine();
	if (!Success) {
		SetDeviceChoice(OldChoice);
		GraphicsEngine().SurfaceExitInstance();
	}
	GraphicsEngine().GetSurface()->InitSurfaces();
	if (Success) {
		Preferences().SetEngine(EngineNumberOfButton(Button));
		SaveDeviceChoice();
	}
}

// Draws the windows, the tooltip, the frame rate and the mouse cursor, then
// shows the frame. The tooltip is kept inside the screen; when it is wider or
// higher than the screen, the order of the two limits is swapped and it ends
// at 1.
void patella::TGUI::Redraw(bool Force)
{
	CheckSurface(Force);
	Map().SaveAutomapWhenDue(GetMilliseconds()); // Patella-Plus
	PollPasswords();
	if (GraphicsEngine().GetSurface()->IsUnavailable()) {
		patella::platform::Platform().Clock.FrameWait(10); // Sleep(10): the platform's frame wait
		return;
	}
	Mods().Settle(); // Patella-Plus
	{
		const patella::TPartsWait Wait; // Patella-Plus
		MainWindow->Draw(1, 0, 0);
		if (ModalWindow != nullptr)
			ModalWindow->Draw(1, ModalWindow->OffsetX, ModalWindow->OffsetY);
	}
	Interaction.UpdateBlinkState();
	const char *Tooltip = Interaction.GetMouseOverText();
	if (Tooltip != nullptr) {
		int x, y;
		Interaction.GetMouseOverTextPosition(&x, &y);
		// Patella-Plus: 10.98's have several lines.
		const int Font = SkinProperties().TooltipFont.FontNumber;
		std::vector<std::string> Lines;
		for (const auto Line : std::views::split(std::string_view(Tooltip), '\n'))
			Lines.emplace_back(Line.begin(), Line.end());
		int Width = 0;
		for (const std::string &Line : Lines)
			Width = (std::max)(Width, Graphics().GetTextWidth(Font, Line.c_str()));
		Width += SkinProperties().TooltipBorder * 2;
		const int LineHeight = Graphics().GetFontHeight(Font);
		const int Height = Graphics().GetTextHeight(Font, Tooltip) + (static_cast<int>(Lines.size()) - 1) * LineHeight + SkinProperties().TooltipBorder * 2;
		y -= Height;
		const int MaxX = Interaction.GetWindowWidth() - Width - 1;
		if (MaxX >= 1) {
			if (x < 1)
				x = 1;
			if (x > MaxX)
				x = MaxX;
		} else {
			if (x < MaxX)
				x = MaxX;
			if (x > 1)
				x = 1;
		}
		const int MaxY = Interaction.GetWindowHeight() - Height - 1;
		if (MaxY >= 1) {
			if (y < 1)
				y = 1;
			if (y > MaxY)
				y = MaxY;
		} else {
			if (y < MaxY)
				y = MaxY;
			if (y > 1)
				y = 1;
		}
		const TRect Rect = {x, y, Width, Height};
		GraphicsEngine().GetSurface()->FillRectangle(1, Rect, SkinProperties().TooltipBackground);
		GraphicsEngine().GetSurface()->DrawFrame(1, Rect, 1, SkinProperties().TooltipFrame);
		for (int LineY = SkinProperties().TooltipBorder + y; const std::string &Line : Lines) {
			Graphics().PrintFormattedText(1, SkinProperties().TooltipBorder + x, LineY, SkinProperties().TooltipFont, Line.c_str());
			LineY += LineHeight;
		}
	}
	const bool HasTopBar = MainWindow != nullptr && Mods().HasTopBar(); // Patella-Plus: which shows both
	if (ShowFPS || (Preferences().GetShowFramerate() && !HasTopBar)) {
		const double FPS = GraphicsEngine().GetSurface()->GetFPS();
		TFixedString<64> Text;
		// Stays _snprintf: printf's %f and std::format's differ for NaN ("-nan(ind)"), and a rate with more
		// than 10 digits fills the 20 characters (no NUL), which the type would cut.
		MsvcSnprintf(Text, 20, "DX9 %.02f fps", FPS);
		const TRGBColor Color = {200, 200, 200};
		int Left = 4;
		// Patella-Plus: 10.98's sign of how long the way to the server is (Tibia.exe 10.98 FUN_0049b880).
		if (HasFiles1098(Preferences().GetClientVersion()) && Session().GetConnectionState() == CONNECTION_IN_GAME) {
			const int Way = GetPing();
			const int Sign = Way < 0 || Way >= 500 ? SKIN_LAG_HEAVY : Way < 200 ? SKIN_LAG_LOW
																				: SKIN_LAG_MEDIUM;
			const TSkin &Its = Skins()[Sign];
			DrawSkin(1, Left, 4, Its.width, Its.height, Sign, 0, 0);
			Left += Its.width + 4;
		}
		Graphics().PrintText(1, Left, 4, FONT_BORDERED, Color, Text, 0);
	}
	// Patella-Plus: a new number each second, below the framerate where that is shown.
	if (Preferences().GetShowPing() && MainWindow != nullptr && !HasTopBar) {
		const int Shown = GetPing();
		const TRGBColor Color = Shown < 0 ? TRGBColor(200, 200, 200) : Shown < 150 ? TRGBColor(0, 192, 0)
			: Shown < 300                                                          ? TRGBColor(192, 192, 0)
																				   : TRGBColor(224, 64, 64);
		std::string Text = Shown < 0 ? "Ping: ?" : std::format("Ping: {} ms", Shown);
		if (PingOfServer >= 0 && Ping >= 0)
			Text += std::format(" (network {})", Ping);
		Graphics().PrintText(1, 4, ShowFPS || Preferences().GetShowFramerate() ? 4 + Graphics().GetFontHeight(FONT_BORDERED) : 4, FONT_BORDERED, Color, Text.c_str(), 0);
	}
	if (!Preferences().GetWindowsMousepointer()) {
		const int Cursor = Interaction.GetMouseCursor();
		if (Interaction.GetMouseX() >= 0 && Interaction.GetMouseY() >= 0) {
			int x = Interaction.GetMouseX();
			int y = Interaction.GetMouseY();
			switch (Cursor) {
			case CURSOR_ARROW:
				x -= SkinProperties().CursorHotspot1.x;
				y -= SkinProperties().CursorHotspot1.y;
				break;
			case CURSOR_SIZENS:
				x -= SkinProperties().CursorHotspot2.x;
				y -= SkinProperties().CursorHotspot2.y;
				break;
			case CURSOR_WAIT:
				x -= SkinProperties().CursorHotspot3.x;
				y -= SkinProperties().CursorHotspot3.y;
				break;
			case CURSOR_CROSSHAIR:
				x -= SkinProperties().CursorHotspot4.x;
				y -= SkinProperties().CursorHotspot4.y;
				break;
			case CURSOR_DRAG:
				x -= SkinProperties().CursorHotspot5.x;
				y -= SkinProperties().CursorHotspot5.y;
				break;
			case CURSOR_MAGNIFIER:
				x -= SkinProperties().CursorHotspot6.x;
				y -= SkinProperties().CursorHotspot6.y;
				break;
			default:
				break;
			}
			const TSkin *Picture = &Skins()[Cursor];
			Graphics().DrawPicturePart(1, x, y, 4, Picture->x, Picture->y, Picture->width, Picture->height);
		}
	}
	GraphicsEngine().GetSurface()->FinishFrame();
	Frames++;
}

// Patella-Plus: asked by the mods' top bar and by Redraw.
int patella::TGUI::GetPing()
{
	if (const int Now = GetMilliseconds(); PingTime == 0 || Now - PingTime >= 1000 || Now < PingTime) {
		PingTime = Now;
		Ping = Network.GetPing();
		PingOfServer = -1;
		// The dead are not answered.
		if (Preferences().GetShowPing() && Preferences().GetServerPing() && Session().GetConnectionState() == CONNECTION_IN_GAME && PlayerState().GetHealth() > 0) {
			PingOfServer = ServerPing.Get(Now);
			if (ServerPing.Ask(Now))
				Communication.SendServerPing();
		}
	}
	return PingOfServer >= 0 ? PingOfServer : Ping;
}

// Game packet 0x0a, once the connection state is 8.
void patella::TGUI::EnterGame()
{
	// Patella-Plus: the server's automap. Its lines come after Talk.Reset, which empties the console.
	const TServerName Server = Network.LoginServerName();
	const std::vector<std::string> AutomapLines = Map().OpenAutomap(patella::AutomapFileName(Server.Host, Server.Port));
	MainWindow->ChangeMode(true);
	if (ModalWindow == nullptr) {
		Interaction.SetActionState(ACTIONSTATE_NONE);
	}
	ServerPing.Reset(); // Patella-Plus
	Map().Clear();
	Inventory().Init();
	Creatures().Reset();
	Talk.Reset();
	Talk.ShowPermanentIgnoreWarning();
	for (const std::string &Line : AutomapLines) { // Patella-Plus
		if (Talk.MessagesBuffer() != nullptr)
			Talk.AddTextBufferLine(Talk.MessagesBuffer(), 0, Line.c_str(), TALK_EVENT_STATUS_MESSAGE, nullptr, 0);
		Talk.SetConsoleChanged();
	}
	Map().SetAmbientLight(-1, 0);
}

// The game connection was closed.
void patella::TGUI::LeaveGame()
{
	Mods().Stop();       // Patella-Plus
	Map().SaveAutomap(); // Patella-Plus
	MainWindow->ChangeMode(false);
	if (ModalWindow != nullptr) {
		DeleteComponent(ModalWindow);
		ModalWindow = nullptr;
	}
	Interaction.SetActionState(ACTIONSTATE_NONE);
	// Patella-Plus: 8.60's NPC trade and automap marks end with the game.
	Communication.NpcTradeOpen = false;
	Communication.NpcTradeOffers.clear();
	Communication.NpcTradeGoods.clear();
	Communication.NpcTradeMoney = 0;
	Communication.NpcTradeChanges++;
	Communication.AutomapMarks.clear();
	ResetNpcTradeWindow();
	Preferences().SavePreferences(Talk);
	if (!Network.Reconnect)
		Interaction.AddMessage(MESSAGE_CHARACTER_LIST_DIALOG, 300, 0);
}

// In help mode (action state 9) the help bubble is replaced when the help
// text has changed.
void patella::TGUI::MouseMove(int x, int y)
{
	Interaction.SetMousePosition(x, y);
	Interaction.SetMouseCursor(CURSOR_ARROW);
	switch (Interaction.GetActionState()) {
	case ACTIONSTATE_LEFT_BUTTON_DOWN:
		Interaction.CheckDragStart(x, y);
		[[fallthrough]];
	default:
		Mods().Settle(); // Patella-Plus: as before every MainWindow-> of the mouse below, so that it finds what is there now
		MainWindow->MouseMove(x, y);
		break;
	case ACTIONSTATE_DIALOG:
	case ACTIONSTATE_CONTEXT_MENU:
		PATELLA_ASSERT_VALUES(ModalWindow!=nullptr, Interaction.GetActionState());
		ModalWindow->MouseMove(x - ModalWindow->OffsetX, y - ModalWindow->OffsetY);
		break;
	case ACTIONSTATE_HELP: {
		Mods().Settle(); // Patella-Plus
		Help.SetPosition(0, 0);
		Help.SetSize(0, 0);
		MainWindow->HelpMouseMove(x, y);
		// The bubble is kept in a local: ModalWindow is read after
		// HelpMouseMove and written only after Place, so an exception before
		// that leaves it as it was.
		TWindow *Bubble = ModalWindow;
		if (Help.TakeHandleChanged()) {
			DeleteComponent(Bubble);
			Bubble = nullptr;
			if (Help.GetHandle() != HELP_NONE)
				Bubble = patella::MakeModuleHelp();
		}
		if (Bubble != nullptr)
			patella::PlaceHelp(Bubble);
		ModalWindow = Bubble;
		break;
	}
	}
	LastMouseMove = Interaction.GetActionNumber();
	Interaction.SetMouseOverText(nullptr);
}

void patella::TGUI::LeftButtonDown(int x, int y, int Flags)
{
	patella::BeginClick(); // Patella-Plus
	switch (Interaction.GetActionState()) {
	case ACTIONSTATE_NONE:
		Mods().Settle(); // Patella-Plus
		Interaction.SetDragStart(x, y);
		MainWindow->LeftButtonDown(x, y, Flags);
		Interaction.SetActionState(ACTIONSTATE_LEFT_BUTTON_DOWN);
		break;
	case ACTIONSTATE_RIGHT_BUTTON_DOWN:
		if (Preferences().GetClassicControl())
			Interaction.SetActionState(ACTIONSTATE_BOTH_BUTTONS_DOWN);
		break;
	case ACTIONSTATE_DIALOG:
	case ACTIONSTATE_CONTEXT_MENU:
		PATELLA_ASSERT(ModalWindow!=nullptr);
		ModalWindow->LeftButtonDown(x - ModalWindow->OffsetX, y - ModalWindow->OffsetY, Flags);
		break;
	default:
		break;
	}
	patella::EndClick(); // Patella-Plus
	Interaction.SetPendingAction(6, Interaction.GetActionNumber());
	LastMouseMove = 0;
	Interaction.SetMouseOverText(nullptr);
}

// Releasing the second of both buttons (state 4) sends a left button
// release with Flags 0x200.
void patella::TGUI::LeftButtonUp(int x, int y, int Flags)
{
	if (ModalWindow == nullptr)
		Mods().Settle(); // Patella-Plus
	switch (Interaction.GetActionState()) {
	case ACTIONSTATE_NONE:
		if (MainWindow->GetCapture() != nullptr) {
			MainWindow->LeftButtonUp(x, y, Flags);
			MainWindow->StopDragging();
		}
		break;
	case ACTIONSTATE_BOTH_BUTTONS_DOWN:
		Interaction.SetActionState(ACTIONSTATE_LEFT_RELEASED);
		break;
	case ACTIONSTATE_RIGHT_RELEASED:
		MainWindow->LeftButtonUp(x, y, BOTH_BUTTONS_RELEASED);
		Interaction.SetActionState(ACTIONSTATE_NONE);
		break;
	case ACTIONSTATE_LEFT_BUTTON_DOWN:
	case ACTIONSTATE_DRAGGING:
	case ACTIONSTATE_USE_WITH:
	case ACTIONSTATE_TRADE_WITH:
	case ACTIONSTATE_HOTKEY_OBJECT: // Patella-Plus: these two
	case ACTIONSTATE_MOD_TARGET:
		MainWindow->LeftButtonUp(x, y, Flags);
		Interaction.SetActionState(ACTIONSTATE_NONE);
		break;
	case ACTIONSTATE_DIALOG:
	case ACTIONSTATE_CONTEXT_MENU:
		PATELLA_ASSERT(ModalWindow!=nullptr);
		ModalWindow->LeftButtonUp(x - ModalWindow->OffsetX, y - ModalWindow->OffsetY, Flags);
		if (Interaction.GetActionState() == ACTIONSTATE_NONE || Interaction.GetActionState() == ACTIONSTATE_USE_WITH || Interaction.GetActionState() == ACTIONSTATE_TRADE_WITH
			|| Interaction.GetActionState() == ACTIONSTATE_HOTKEY_OBJECT || Interaction.GetActionState() == ACTIONSTATE_MOD_TARGET) {
			DeleteComponent(ModalWindow);
			ModalWindow = nullptr;
		}
		break;
	case ACTIONSTATE_HELP:
		DeleteComponent(ModalWindow);
		ModalWindow = nullptr;
		Interaction.SetActionState(ACTIONSTATE_NONE);
		break;
	default:
		break;
	}
	Interaction.SetPendingAction(0, 0);
	LastMouseMove = 0;
	Interaction.SetMouseOverText(nullptr);
}

void patella::TGUI::LeftButtonDoubleClick(int x, int y, int Flags)
{
	patella::BeginClick(); // Patella-Plus
	switch (Interaction.GetActionState()) {
	case ACTIONSTATE_NONE:
		Mods().Settle(); // Patella-Plus
		Interaction.SetDragStart(x, y);
		MainWindow->LeftButtonDoubleClick(x, y, Flags);
		Interaction.SetActionState(ACTIONSTATE_LEFT_BUTTON_DOWN);
		break;
	case ACTIONSTATE_RIGHT_BUTTON_DOWN:
		if (Preferences().GetClassicControl())
			Interaction.SetActionState(ACTIONSTATE_BOTH_BUTTONS_DOWN);
		break;
	case ACTIONSTATE_DIALOG:
	case ACTIONSTATE_CONTEXT_MENU:
		PATELLA_ASSERT(ModalWindow!=nullptr);
		ModalWindow->LeftButtonDoubleClick(x - ModalWindow->OffsetX, y - ModalWindow->OffsetY, Flags);
		if (Interaction.GetActionState() == ACTIONSTATE_NONE || Interaction.GetActionState() == ACTIONSTATE_USE_WITH || Interaction.GetActionState() == ACTIONSTATE_TRADE_WITH
			|| Interaction.GetActionState() == ACTIONSTATE_HOTKEY_OBJECT || Interaction.GetActionState() == ACTIONSTATE_MOD_TARGET) {
			DeleteComponent(ModalWindow);
			ModalWindow = nullptr;
		}
		break;
	default:
		break;
	}
	patella::EndClick(); // Patella-Plus
	Interaction.SetPendingAction(6, Interaction.GetActionNumber());
	LastMouseMove = 0;
	Interaction.SetMouseOverText(nullptr);
}

// Only changes the action state; the windows are not told (the position and
// flags are not used).
void patella::TGUI::RightButtonDown([[maybe_unused]] int x, [[maybe_unused]] int y, [[maybe_unused]] int Flags)
{
	patella::EndPageText(); // Patella-Plus
	switch (Interaction.GetActionState()) {
	case ACTIONSTATE_NONE:
		Interaction.SetActionState(ACTIONSTATE_RIGHT_BUTTON_DOWN);
		break;
	case ACTIONSTATE_LEFT_BUTTON_DOWN:
		if (Preferences().GetClassicControl())
			Interaction.SetActionState(ACTIONSTATE_BOTH_BUTTONS_DOWN);
		break;
	default:
		break;
	}
	LastMouseMove = 0;
	Interaction.SetMouseOverText(nullptr);
}

// Releasing the second of both buttons (state 5) sends a left button
// release with Flags 0x200.
void patella::TGUI::RightButtonUp(int x, int y, int Flags)
{
	if (ModalWindow == nullptr)
		Mods().Settle(); // Patella-Plus
	switch (Interaction.GetActionState()) {
	case ACTIONSTATE_NONE:
		if (MainWindow->GetCapture() != nullptr)
			MainWindow->StopDragging();
		break;
	case ACTIONSTATE_RIGHT_BUTTON_DOWN:
		MainWindow->RightButtonUp(x, y, Flags);
		Interaction.SetActionState(ACTIONSTATE_NONE);
		break;
	case ACTIONSTATE_BOTH_BUTTONS_DOWN:
		Interaction.SetActionState(ACTIONSTATE_RIGHT_RELEASED);
		break;
	case ACTIONSTATE_LEFT_RELEASED:
		MainWindow->LeftButtonUp(x, y, BOTH_BUTTONS_RELEASED);
		Interaction.SetActionState(ACTIONSTATE_NONE);
		break;
	case ACTIONSTATE_DIALOG:
	case ACTIONSTATE_CONTEXT_MENU:
		PATELLA_ASSERT(ModalWindow!=nullptr);
		ModalWindow->RightButtonUp(x - ModalWindow->OffsetX, y - ModalWindow->OffsetY, Flags);
		if (Interaction.GetActionState() == ACTIONSTATE_NONE) {
			DeleteComponent(ModalWindow);
			ModalWindow = nullptr;
		}
		break;
	case ACTIONSTATE_HELP:
		DeleteComponent(ModalWindow);
		ModalWindow = nullptr;
		Interaction.SetActionState(ACTIONSTATE_NONE);
		break;
	case ACTIONSTATE_USE_WITH:
	case ACTIONSTATE_TRADE_WITH:
	case ACTIONSTATE_HOTKEY_OBJECT: // Patella-Plus: these two
	case ACTIONSTATE_MOD_TARGET:
		Interaction.SetActionState(ACTIONSTATE_NONE);
		break;
	default:
		break;
	}
	LastMouseMove = 0;
	Interaction.SetMouseOverText(nullptr);
}

// Direction 1 up, 2 down (SdlFrame.cpp's OnWheel).
void patella::TGUI::MouseWheel(int x, int y, int Direction)
{
	switch (Interaction.GetActionState()) {
	case ACTIONSTATE_HELP:
		break;
	case ACTIONSTATE_DIALOG:
	case ACTIONSTATE_CONTEXT_MENU:
		PATELLA_ASSERT(ModalWindow!=nullptr);
		ModalWindow->MouseWheel(x - ModalWindow->OffsetX, y - ModalWindow->OffsetY, Direction);
		break;
	default:
		Mods().Settle(); // Patella-Plus
		MainWindow->MouseWheel(x, y, Direction);
		break;
	}
	LastMouseMove = 0;
	Interaction.SetMouseOverText(nullptr);
}

// Patella-Plus, not in the original: a key goes down.
void patella::TGUI::NoteKey(bool Repeat, bool IsModifier, bool IsLetter)
{
	KeyRepeats = Repeat;
	KeyIsLetter = IsLetter;
	if (!Repeat && !IsModifier)
		ModHoldsKey = false;
}

// Patella-Plus, not in the original: whether a mod takes the key. Only with the game's window and without a dialog, but the
// repeats of a key that a mod took go nowhere else, whatever has opened or whichever modifier was let go since:
// Ctrl+Shift+Q would become the client's Ctrl+Q.
bool patella::TGUI::TakeModKey(int Key)
{
	const bool IsModifier = (Key & ~(KEY_SHIFT | KEY_CONTROL | KEY_ALT)) == 0;
	if (KeyRepeats && ModHoldsKey && !IsModifier) {
		// A module's key with Alt goes on: they scroll the minimap for as long as they are held.
		if ((Key & KEY_ALT) != 0 && ModalWindow == nullptr && MainWindow->IsOfGame() && !Mods().TakeKey(Key, true))
			Mods().TakeModuleKey(Key & ~KEY_SHIFT, true);
		return true;
	}
	const int Code = Key & KEY_CODE_MASK;
	const bool IsLetter = Code >= 'a' && Code <= 'z';
	// Return with Ctrl makes the character of Ctrl+J, which nobody pressed.
	const bool IsOtherKey = IsLetter && !KeyIsLetter && (Key & KEY_CONTROL) != 0;
	if (!KeyRepeats && !IsModifier && !IsOtherKey && IsModuleDialog(ModalWindow) && Mods().TakeNextKey(IsLetter ? Key - ('a' - 'A') : Key)) {
		ModHoldsKey = true;
		return true;
	}
	if (IsOtherKey || ModalWindow != nullptr || !MainWindow->IsOfGame()) {
		if (!KeyRepeats)
			Mods().TakeKey(0, false); // no mod's key, but it ends the one held before
		return false;
	}
	// The WASD walking's keys are nobody else's, but with Shift a mod may have one.
	const bool Walks = MainWindow->WasdKey(Key) != 0;
	const bool IsShifted = (Key & KEY_SHIFT) != 0;
	if (IsLetter)
		Key -= 'a' - 'A';
	if (Walks && !IsShifted) {
		if (!KeyRepeats)
			Mods().TakeKey(0, false);
		return false;
	}
	// A module's key does the same with Shift, as every key of the client (CheckHotkey), unless that is bound itself.
	if (!Mods().TakeKey(Key, KeyRepeats) && (Walks || !IsShifted || Code >= KEY_F1 || !Mods().TakeModuleKey(Key & ~KEY_SHIFT, KeyRepeats)))
		return false;
	ModHoldsKey = true;
	if (!KeyRepeats && Interaction.GetActionState() == ACTIONSTATE_HELP) // as every key ends it (KeyPress)
		Interaction.SetActionState(ACTIONSTATE_NONE);
	return true;
}

// Patella-Plus, not in the original: a digit with Ctrl; Key has the flags too. It goes to the mods and never further.
void patella::TGUI::PressDigit(int Key)
{
	TakeModKey(Key);
}

// Key 0x907 switches the frame rate display. Patella-Plus: every key notes the modifiers held with it (KeyFlags), and one
// that a mod takes goes no further.
void patella::TGUI::KeyPress(int Key)
{
	KeyFlags = Key & (KEY_SHIFT | KEY_CONTROL | KEY_ALT);
	if (Key == (KEY_ALT | KEY_F8)) {
		ShowFPS = !ShowFPS;
		return;
	}
	// Patella-Plus: a mod's page that has the keyboard gets Escape before a module's key does.
	if ((Key & KEY_CODE_MASK) == KEY_ESCAPE && !(KeyRepeats && ModHoldsKey) && patella::PressPageKey(Key, KeyRepeats)) {
		if (!KeyRepeats)
			Mods().TakeKey(0, false);
		LastMouseMove = 0;
		Interaction.SetMouseOverText(nullptr);
		return;
	}
	if (TakeModKey(Key)) {
		LastMouseMove = 0; // as after every key
		Interaction.SetMouseOverText(nullptr);
		return;
	}
	// Patella-Plus: a mod's page may have the keyboard; the repeats of a key that walks since before go on walking.
	if ((!KeyRepeats || !MainWindow->IsHeld(Key)) && patella::PressPageKey(Key, KeyRepeats)) {
		LastMouseMove = 0;
		Interaction.SetMouseOverText(nullptr);
		return;
	}
	if (Interaction.GetActionState() == ACTIONSTATE_HELP)
		Interaction.SetActionState(ACTIONSTATE_NONE);
	if (ModalWindow != nullptr) {
		ModalWindow->KeyPress(Key);
		if (Interaction.GetActionState() == ACTIONSTATE_NONE) {
			DeleteComponent(ModalWindow);
			ModalWindow = nullptr;
		}
	} else if (MainWindow->WasdKey(Key) != 0 || !CheckHotkey(Key)) {
		// Patella-Plus: a key of the WASD walking is not looked up as a hotkey (Ctrl+W, Ctrl+S and Ctrl+D turn).
		MainWindow->KeyPress(Key);
	}
	LastMouseMove = 0;
	Interaction.SetMouseOverText(nullptr);
}

// Patella-Plus, not in the original: a key released (SdlFrame.cpp's KeyUp), named as KeyPress got it but without the
// flags (a modifier its flag, a letter in lower case). A modifier leaves KeyFlags, any other key goes to the main
// window, whose walk it may hold (TMainWindow::KeyRelease), whichever window took its press.
void patella::TGUI::KeyRelease(int Key)
{
	if ((Key & (KEY_SHIFT | KEY_CONTROL | KEY_ALT)) != 0)
		KeyFlags &= ~Key;
	else
		MainWindow->KeyRelease(Key);
}

// Patella-Plus, not in the original: the window lost or got the focus (SdlFrame.cpp's OnActivateApp), so the releases
// of the keys held now may never come: no key counts as held any more.
void patella::TGUI::ReleaseKeys()
{
	KeyFlags = 0;
	MainWindow->ReleaseKeys();
	patella::EndPageText();
}

// False while a character is in the game; then the logout warning is posted (event 7) unless another window is open.
// The array is allocated with new[]; ProcessEvents deletes it. GCC's analyzer: the message queue owns the block it gets
// as an integer (AddMessage; the message's handler deletes it).
PATELLA_GCC_DIAGNOSTIC("GCC diagnostic push")
PATELLA_GCC_DIAGNOSTIC("GCC diagnostic ignored \"-Wanalyzer-malloc-leak\"")
bool patella::TGUI::CloseRequest()
{
	if (Session().GetConnectionState() == CONNECTION_IN_GAME) {
		if (ModalWindow == nullptr) {
			std::intptr_t *Data = new std::intptr_t[4];
			Data[0] = reinterpret_cast<std::intptr_t>("Warning");
			Data[1] = reinterpret_cast<std::intptr_t>("If you shut down the program, your character might stay in the game.\n"
													  "Click on \"Logout\" to ensure that your character leaves the game properly.\n"
													  "Click on \"Exit\" if you want to exit the program without logging out your character.");
			Data[2] = 0;
			Data[3] = 0;
			Interaction.AddMessage(MESSAGE_LOGOUT_DIALOG, reinterpret_cast<std::intptr_t>(Data), 0);
		}
		return false;
	}
	return true;
}
PATELLA_GCC_DIAGNOSTIC("GCC diagnostic pop")

// Callback for InitStatus.
void patella::TGUI::LinkCopyWarning()
{
	::Interaction().SetActionState(ACTIONSTATE_NONE);
	::Interaction().AddMessage(MESSAGE_LINK_COPY_WARNING, reinterpret_cast<std::intptr_t>("Link Copy Warning"), 0);
}

// The connect handler for TNetwork::Init: sends the login packet to the login
// server (state 2) or the game server (state 5).
void patella::TGUI::ConnectionEstablished()
{
	if (Session().GetConnectionState() == CONNECTION_CONNECTING_LOGIN_SERVER) {
		Session().SetConnectionState(CONNECTION_LOGIN_SENT);
		// The original's order: a call's arguments right to left (MSVC; GCC and Clang may differ).
		const char *Password = Session().GetAccountPassword();
		Communication.SendLogin(Session().GetAccountNumber(), Password);
		return;
	}
	if (Session().GetConnectionState() == CONNECTION_CONNECTING_GAME_SERVER) {
		const int OldConnectionState = Session().GetConnectionState();
		Session().SetConnectionState(CONNECTION_GAME_LOGIN_SENT);
		Communication.OutfitRequested = false;
		// The original's order: In's arguments right to left (MSVC; GCC and Clang may differ).
		const int AccountCharacters = Session().GetAccountCharacters();
		PATELLA_ASSERT_VALUES(In(Session().GetActiveCharacter(),0,AccountCharacters-1), Session().GetActiveCharacter(), OldConnectionState);
		// Patella-Plus: 8.60 sends nothing here (Tibia.exe 8.60 FUN_004587d0): the game server speaks first, its
		// challenge (GAME_RECEIVE_CHALLENGE) comes unencrypted in this state (TNetwork::PrepareFrame860), and the game
		// login answers it.
		if (patella::HasLoginChallenge(Preferences().GetClientVersion()))
			return;
		// The original's order: a call's arguments right to left (MSVC; GCC and Clang may differ).
		const char *Password = Session().GetAccountPassword();
		const char *Name = Session().GetCharacterName(Session().GetActiveCharacter());
		Communication.SendGameLogin(Session().GetAccountNumber(), Name, Password);
		return;
	}
	Session().SetConnectionState(CONNECTION_OFFLINE);
	Network.Disconnect(true);
	Interaction.SetActionState(ACTIONSTATE_NONE);
}

// The receive handler for TNetwork::Init. The connection state chooses the
// table: 4 the login server, otherwise the game server. The first packet
// moves state 3 to 4 and state 6 to 7.
void patella::TGUI::ReceivePackets()
{
	std::optional<patella::TPartsWait> Wait(std::in_place); // Patella-Plus
	int Type = -1;
	while ((Type = Network.GetNextCommand()) != -1) {
		Communication.LastPacketTypes[Communication.LastPacketIndex] = (uint8)Type;
		// Patella-Plus: the desync trace, every packet with where the client has the player.
		if (patella::log::Enabled(patella::log::TLevel::Debug)) {
			int x = 0, y = 0, z = 0;
			if (PlayerState().GetID() != 0)
				PlayerState().GetPosition(&x, &y, &z);
			patella::log::Debug("receive 0x{:02x}, player at [{},{},{}]", Type, x, y, z);
		}
		Communication.LastPacketIndex++;
		if (Communication.LastPacketIndex >= 10)
			Communication.LastPacketIndex -= 10;
		if (Session().GetConnectionState() == CONNECTION_LOGIN_SENT)
			Session().SetConnectionState(CONNECTION_LOGIN_ANSWERED);
		if (Session().GetConnectionState() == CONNECTION_LOGIN_ANSWERED) {
			switch (Type) {
			case LOGIN_RECEIVE_ERROR: Communication.ReceiveLoginError(); break;
			case LOGIN_RECEIVE_MESSAGE:
				if (patella::HasSessionKey(Preferences().GetClientVersion())) // Patella-Plus: an error too in 10.98
					Communication.ReceiveLoginError();
				else
					Communication.ReceiveLoginMessage();
				break;
			case LOGIN_RECEIVE_MESSAGE_OF_THE_DAY:
				Communication.ReceiveMessageOfTheDay();
				break;
			// The patch packets (Tibia.exe: ReceivePatch, ReceiveWholeFile, ReceivePatchBlock) end the login.
			case LOGIN_RECEIVE_PATCH:
			case LOGIN_RECEIVE_WHOLE_FILE:
			case LOGIN_RECEIVE_PATCH_BLOCK: Communication.ReceiveUpdateRequest(); break;
			case LOGIN_RECEIVE_TOKEN_SUCCESS:
			case LOGIN_RECEIVE_TOKEN_ERROR:
				if (!patella::HasSessionKey(Preferences().GetClientVersion()))
					TERROR1("unknown packet type during login", Type);
				Communication.ReceiveTokenAnswer(Type == LOGIN_RECEIVE_TOKEN_SUCCESS);
				break;
			case LOGIN_RECEIVE_SERVER_OVERLOADED:
				if (patella::HasSessionKey(Preferences().GetClientVersion())) { // Patella-Plus: LOGIN_RECEIVE_SESSION_KEY
					Communication.ReceiveSessionKey();
					break;
				}
				// Patella-Plus: not an 8.60 login packet (Tibia.exe 8.60 FUN_0045c370 has no 0x28).
				if (patella::HasLoginChallenge(Preferences().GetClientVersion()))
					TERROR1("unknown packet type during login", Type);
				Communication.ReceiveLoginServerOverloaded();
				break;
			case LOGIN_RECEIVE_CHARACTER_LIST: Communication.ReceiveCharacterList(); break;
			default:
				TERROR1("unknown packet type during login", Type);
			}
		} else {
			if (Session().GetConnectionState() == CONNECTION_GAME_LOGIN_SENT)
				Session().SetConnectionState(CONNECTION_GAME_LOGIN_ANSWERED);
			switch (Type) {
			case GAME_RECEIVE_LOGIN:
				if (patella::HasPendingState(Preferences().GetClientVersion())) { // Patella-Plus: GAME_RECEIVE_PENDING_STATE
					Communication.SendEnterWorld();
					break;
				}
				Session().SetConnectionState(CONNECTION_IN_GAME);
				EnterGame();
				Communication.ReceiveGameLogin();
				if (patella::HasEventHelp(Preferences().GetClientVersion())) // Patella-Plus: 8.60 has none
					Help.AddEventHelp(HINT_FIRST_LOGIN);
				Communication.SendFightModes();
				break;
			case GAME_RECEIVE_GAMEMASTER_ACTIONS: Communication.ReceiveGamemasterActions(); break;
			case GAME_RECEIVE_ERROR: Communication.ReceiveGameError(); break;
			case GAME_RECEIVE_MESSAGE: Communication.ReceiveGameMessage(); break;
			case GAME_RECEIVE_LOGIN_WAIT: Communication.ReceiveLoginWait(); break;
			case GAME_RECEIVE_PING:
				ServerPing.Answer(GetMilliseconds()); // Patella-Plus: answered all the same, it may be the server's own
				if (!patella::HasPingAnswer(Preferences().GetClientVersion()))
					Communication.ReceivePing();
				break;
			case GAME_RECEIVE_CHALLENGE: {
				// Patella-Plus: 8.60's challenge (Tibia.exe 8.60 FUN_0045c370's case 0x1f): the game login answers it.
				if (!patella::HasLoginChallenge(Preferences().GetClientVersion()))
					TERROR1("unknown packet type during game", Type);
				uint32 Timestamp = 0;
				uint8 Random = 0;
				Communication.ReceiveChallenge(Timestamp, Random);
				const char *Password = Session().GetAccountPassword();
				const char *Name = Session().GetCharacterName(Session().GetActiveCharacter());
				Communication.SendGameLogin(Session().GetAccountNumber(), Name, Password, Timestamp, Random);
				break;
			}
			case GAME_RECEIVE_MAP: Communication.ReceiveMap(); break;
			case GAME_RECEIVE_MAP_NORTH: Communication.ReceiveMapNorth(); break;
			case GAME_RECEIVE_MAP_EAST: Communication.ReceiveMapEast(); break;
			case GAME_RECEIVE_MAP_SOUTH: Communication.ReceiveMapSouth(); break;
			case GAME_RECEIVE_MAP_WEST: Communication.ReceiveMapWest(); break;
			case GAME_RECEIVE_FIELD: Communication.ReceiveField(); break;
			case GAME_RECEIVE_ADD_OBJECT: Communication.ReceiveAddObject(); break;
			case GAME_RECEIVE_CHANGE_OBJECT: Communication.ReceiveChangeObject(); break;
			case GAME_RECEIVE_DELETE_OBJECT: Communication.ReceiveDeleteObject(); break;
			case GAME_RECEIVE_MOVE_CREATURE: Communication.ReceiveMoveCreature(); break;
			case GAME_RECEIVE_OPEN_CONTAINER: {
				int Container;
				Communication.ReceiveOpenContainer(Container);
				MainWindow->OpenContainer(Container);
				break;
			}
			case GAME_RECEIVE_CLOSE_CONTAINER: {
				int Container;
				Communication.ReceiveCloseContainer(Container);
				MainWindow->CloseContainer(Container);
				break;
			}
			case GAME_RECEIVE_CONTAINER_ADD_OBJECT: Communication.ReceiveContainerAddObject(); break;
			case GAME_RECEIVE_CONTAINER_CHANGE_OBJECT: Communication.ReceiveContainerChangeObject(); break;
			case GAME_RECEIVE_CONTAINER_DELETE_OBJECT: Communication.ReceiveContainerDeleteObject(); break;
			case GAME_RECEIVE_INVENTORY_OBJECT: Communication.ReceiveInventoryObject(); break;
			case GAME_RECEIVE_DELETE_INVENTORY_OBJECT:
				Communication.ReceiveDeleteInventoryObject();
				break;
				// clang-format off
			case GAME_RECEIVE_OWN_TRADE: Communication.ReceiveOwnTrade(); MainWindow->OpenTrade(); break;
			case GAME_RECEIVE_COUNTER_TRADE: Communication.ReceiveCounterTrade(); break;
			case GAME_RECEIVE_CLOSE_TRADE: Communication.ReceiveCloseTrade(); MainWindow->CloseTrade(); break;
			// clang-format on
			case GAME_RECEIVE_WORLD_LIGHT: Communication.ReceiveWorldLight(); break;
			case GAME_RECEIVE_MAGIC_EFFECT: Communication.ReceiveMagicEffect(); break;
			case GAME_RECEIVE_ANIMATED_TEXT: Communication.ReceiveAnimatedText(); break;
			case GAME_RECEIVE_DISTANCE_EFFECT: Communication.ReceiveDistanceEffect(); break;
			case GAME_RECEIVE_CREATURE_MARK: Communication.ReceiveCreatureMark(); break;
			case GAME_RECEIVE_CREATURE_HEALTH: Communication.ReceiveCreatureHealth(); break;
			case GAME_RECEIVE_CREATURE_LIGHT: Communication.ReceiveCreatureLight(); break;
			case GAME_RECEIVE_CREATURE_OUTFIT: Communication.ReceiveCreatureOutfit(); break;
			case GAME_RECEIVE_CREATURE_SPEED: Communication.ReceiveCreatureSpeed(); break;
			case GAME_RECEIVE_CREATURE_SKULL: Communication.ReceiveCreatureSkull(); break;
			case GAME_RECEIVE_CREATURE_SHIELD: Communication.ReceiveCreatureShield(); break;
			case GAME_RECEIVE_EDIT_TEXT: Communication.ReceiveEditText(); break;
			case GAME_RECEIVE_EDIT_HOUSE_TEXT: Communication.ReceiveEditHouseText(); break;
			case GAME_RECEIVE_PLAYER_STATS: Communication.ReceivePlayerStats(); break;
			case GAME_RECEIVE_PLAYER_SKILLS: Communication.ReceivePlayerSkills(); break;
			case GAME_RECEIVE_PLAYER_ICONS: Communication.ReceivePlayerIcons(); break;
			case GAME_RECEIVE_CANCEL_ATTACK: Communication.ReceiveCancelAttack(); break;
			case GAME_RECEIVE_TALK: Communication.ReceiveTalk(); break;
			case GAME_RECEIVE_CHANNEL_LIST: Communication.ReceiveChannelList(); break;
			case GAME_RECEIVE_OPEN_CHANNEL: Communication.ReceiveOpenChannel(); break;
			case GAME_RECEIVE_OPEN_PRIVATE_CONVERSATION: Communication.ReceiveOpenPrivateConversation(); break;
			case GAME_RECEIVE_RULE_VIOLATION_CHANNEL: Communication.ReceiveRuleViolationChannel(); break;
			case GAME_RECEIVE_REMOVE_RULE_VIOLATION: Communication.ReceiveRemoveRuleViolation(); break;
			case GAME_RECEIVE_CANCEL_RULE_VIOLATION: Communication.ReceiveCancelRuleViolation(); break;
			case GAME_RECEIVE_LOCK_RULE_VIOLATION: Communication.ReceiveLockRuleViolation(); break;
			case GAME_RECEIVE_OWN_CHANNEL: Communication.ReceiveOwnChannel(); break;
			case GAME_RECEIVE_CLOSE_CHANNEL: Communication.ReceiveCloseChannel(); break;
			case GAME_RECEIVE_TEXT_MESSAGE: Communication.ReceiveTextMessage(); break;
			case GAME_RECEIVE_CANCEL_WALK: Communication.ReceiveCancelWalk(); break;
			case GAME_RECEIVE_FLOOR_UP: Communication.ReceiveFloorUp(); break;
			case GAME_RECEIVE_FLOOR_DOWN: Communication.ReceiveFloorDown(); break;
			case GAME_RECEIVE_OUTFIT: Communication.ReceiveOutfit(); break;
			case GAME_RECEIVE_BUDDY: Communication.ReceiveBuddy(); break;
			case GAME_RECEIVE_BUDDY_LOGIN: Communication.ReceiveBuddyLogin(); break;
			case GAME_RECEIVE_BUDDY_LOGOUT: Communication.ReceiveBuddyLogout(); break;
			// Patella-Plus: 8.00's packets, unknown to a 7.72 server's client as before.
			case GAME_RECEIVE_DEATH:
			case GAME_RECEIVE_QUEST_LOG:
			case GAME_RECEIVE_QUEST_LINE:
				if (Type == GAME_RECEIVE_DEATH ? !patella::HasDeathDialog(Preferences().GetClientVersion())
											   : !patella::HasQuestLog(Preferences().GetClientVersion()))
					TERROR1("unknown packet type during game", Type);
				if (Type == GAME_RECEIVE_DEATH)
					Communication.ReceiveDeath();
				else if (Type == GAME_RECEIVE_QUEST_LOG)
					Communication.ReceiveQuestLog();
				else
					Communication.ReceiveQuestLine();
				break;
			// Patella-Plus: 8.60's packets, unknown to a 7.72 or 8.00 server's client as before.
			case GAME_RECEIVE_NPC_TRADE_OPEN:
			case GAME_RECEIVE_NPC_TRADE_GOODS:
			case GAME_RECEIVE_NPC_TRADE_CLOSE:
				if (!patella::HasNpcTrade(Preferences().GetClientVersion()))
					TERROR1("unknown packet type during game", Type);
				// Patella-Plus: 8.60's messages 0x3a, 0x3b and 0x3d (NpcTradeWindow.h).
				if (Type == GAME_RECEIVE_NPC_TRADE_OPEN) {
					Communication.ReceiveNpcTradeOpen();
					Wait.reset(); // it is read, and the modules make room while the window opens
					OpenNpcTradeWindow(*MainWindow);
					Wait.emplace();
				} else if (Type == GAME_RECEIVE_NPC_TRADE_GOODS) {
					Communication.ReceiveNpcTradeGoods();
				} else {
					Communication.ReceiveNpcTradeClose();
					CloseNpcTradeWindow(*MainWindow);
				}
				break;
			case GAME_RECEIVE_CREATURE_UNPASSABLE:
				if (!patella::HasCreatureMarks860(Preferences().GetClientVersion()))
					TERROR1("unknown packet type during game", Type);
				Communication.ReceiveCreatureUnpassable();
				break;
			case GAME_RECEIVE_TUTORIAL_HINT:
				if (!patella::HasTutorialHints(Preferences().GetClientVersion()))
					TERROR1("unknown packet type during game", Type);
				Communication.ReceiveTutorialHint();
				break;
			case GAME_RECEIVE_AUTOMAP_MARK:
				if (!patella::HasAutomapMarks(Preferences().GetClientVersion()))
					TERROR1("unknown packet type during game", Type);
				Communication.ReceiveAutomapMark();
				// Patella-Plus: 8.60 adds the server's mark to the automap as the mark dialog does (kept in the automap
				// file with the others) and highlights the marks for ten seconds (Tibia.exe 8.60 FUN_00414780:
				// FUN_004dd540, FUN_004c7af0).
				for (const TServerAutomapMark &Mark : Communication.AutomapMarks) {
					TCoordinate Coordinate{Mark.x, Mark.y, Mark.z};
					Map().AddAutomapMark(Coordinate, Mark.Text.c_str(), Mark.Icon);
				}
				Communication.AutomapMarks.clear();
				::Help().StartMarksHighlight();
				break;
			case GAME_RECEIVE_REPORT_ANSWER:
				if (patella::HasPackets1098(Preferences().GetClientVersion())) { // Patella-Plus: GAME_RECEIVE_UPDATING_BALANCE
					Communication.ReceiveUnshown(Type);
					break;
				}
				if (!patella::HasReportOffence(Preferences().GetClientVersion()))
					TERROR1("unknown packet type during game", Type);
				Communication.ReceiveReportAnswer();
				break;
			default:
				// Patella-Plus: 10.98's.
				if (patella::HasPackets1098(Preferences().GetClientVersion())) {
					if (Type == GAME_RECEIVE_LOGIN_1098) {
						Session().SetConnectionState(CONNECTION_IN_GAME);
						EnterGame();
						Communication.ReceiveGameLogin();
						break;
					}
					if (Type == GAME_RECEIVE_ENTER_WORLD) {
						Communication.SendFightModes();
						break;
					}
					if (Type == GAME_RECEIVE_SERVER_PING) {
						Communication.ReceivePing();
						break;
					}
					if (Type == GAME_RECEIVE_CREATURE_FRAME) {
						Communication.ReceiveCreatureFrame();
						break;
					}
					if (Type == GAME_RECEIVE_CREATURE_HELPERS) {
						Communication.ReceiveCreatureHelpers();
						break;
					}
					if (Type == GAME_RECEIVE_CREATURE_TYPE) {
						Communication.ReceiveCreatureType();
						break;
					}
					if (Type == GAME_RECEIVE_FIGHT_MODES) {
						Communication.ReceiveFightModes();
						break;
					}
					if (Communication.ReceiveUnshown(Type))
						break;
				}
				TERROR1("unknown packet type during game", Type);
			}
		}
	}
}

// The close handler for TNetwork::Init. A pending reconnect (event 0x3f) logs in again: to the game server if the
// character was in the game and the 5 seconds have not passed, else to the login server. GCC's analyzer: the message
// queue owns the block it gets as an integer (AddMessage; the message's handler deletes it).
PATELLA_GCC_DIAGNOSTIC("GCC diagnostic push")
PATELLA_GCC_DIAGNOSTIC("GCC diagnostic ignored \"-Wanalyzer-malloc-leak\"")
void patella::TGUI::ConnectionClosed()
{
	const bool InGame = Session().GetConnectionState() == CONNECTION_IN_GAME;
	if (Session().GetConnectionState() == CONNECTION_IN_GAME) {
		LeaveGame();
	} else if (Session().GetConnectionState() == CONNECTION_GAME_LOGIN_SENT) {
		char *Message = new char[1024];
		Network.GetErrorMessage(patella::TSpan<char, ERROR_MESSAGE_SIZE>(Message, ERROR_MESSAGE_SIZE),
			ERROR_DISCONNECTED, 2);
		Interaction.AddMessage(1, reinterpret_cast<std::intptr_t>("Connection failed"),
			reinterpret_cast<std::intptr_t>(Message));
		Interaction.AddMessage(MESSAGE_CHARACTER_LIST_DIALOG, 300, 0);
	} else if (Session().GetConnectionState() == CONNECTION_LOGIN_SENT) {
		char *Message = new char[1024];
		Network.GetErrorMessage(patella::TSpan<char, ERROR_MESSAGE_SIZE>(Message, ERROR_MESSAGE_SIZE),
			ERROR_DISCONNECTED, 1);
		Interaction.AddMessage(1, reinterpret_cast<std::intptr_t>("Connection failed"),
			reinterpret_cast<std::intptr_t>(Message));
	}
	Session().SetConnectionState(CONNECTION_OFFLINE);
	if (Network.Reconnect) {
		Network.Reconnect = false;
		if (InGame) {
			if (GetMilliseconds() < Network.ReconnectTimeout) {
				Interaction.AddMessage(MESSAGE_CONNECT_GAME_SERVER, 0, 0);
				Interaction.AddMessage(MESSAGE_CONNECTING_GAME_DIALOG, 0, 0);
			}
		} else {
			Interaction.AddMessage(MESSAGE_CONNECT_LOGIN_SERVER, 0, 0);
			Interaction.AddMessage(MESSAGE_CONNECTING_LOGIN_DIALOG, 0, 0);
		}
	}
}
PATELLA_GCC_DIAGNOSTIC("GCC diagnostic pop")

// The mouse position for the context menus' constructors, the y first: the original's order of their arguments, right
// to left (MSVC; GCC and Clang may differ).
namespace {
struct TMousePosition {
	int x, y;
};
TMousePosition MousePosition()
{
	const int y = Interaction().GetMouseY();
	return {Interaction().GetMouseX(), y};
}
} // namespace

// Called by the main frame's timer. Ten ticks after the last mouse move the
// window under the mouse is told (hover). While the left button is held
// (button event 6), it is told again every tick from the seventh tick on;
// before that the function returns early and skips the connection timeout
// check and the two calls after it.
void patella::TGUI::TimerEvent()
{
	Interaction.IncrementActionNumber();
	if (LastMouseMove != 0 && LastMouseMove == Interaction.GetActionNumber() - 10) {
		// The original's order: a call's arguments right to left (MSVC; GCC and Clang may differ).
		const int MouseY = Interaction.GetMouseY();
		const int MouseX = Interaction.GetMouseX();
		if (ModalWindow != nullptr) {
			ModalWindow->MouseHover(MouseX - ModalWindow->OffsetX, MouseY - ModalWindow->OffsetY);
		} else {
			Mods().Settle(); // Patella-Plus
			MainWindow->MouseHover(MouseX, MouseY);
		}
		if (Interaction.GetMouseOverText() != nullptr) {
			const int TextY = Interaction.GetMouseY();
			Interaction.SetMouseOverTextPosition(Interaction.GetMouseX(), TextY);
		}
	}
	Talk.UpdateTalkboxes();
	Talk.UpdateStatusMessage();
	if (Interaction.GetActionNumber() % 10 == 0)
		Map().UpdateAmbientLight();
	Map().ProcessEffects();
	if (Interaction.GetPendingActionNumber() != 0 && Interaction.GetPendingActionState() == 6) {
		if (Interaction.GetActionNumber() - Interaction.GetPendingActionNumber() < 7)
			return;
		if (Interaction.GetPendingActionState() == 6) {
			// The original's order: a call's arguments right to left (MSVC; GCC and Clang may differ).
			const int MouseY = Interaction.GetMouseY();
			const int MouseX = Interaction.GetMouseX();
			if (ModalWindow != nullptr) {
				ModalWindow->MouseWheel(MouseX - ModalWindow->OffsetX, MouseY - ModalWindow->OffsetY, 6);
			} else {
				Mods().Settle(); // Patella-Plus
				MainWindow->MouseWheel(MouseX, MouseY, 6);
			}
		}
	}
	Network.CheckConnectionTimeout();
	UpdateTimers();
	Creatures().UpdateSkulls();
}

// Handles queued events until a window is open, the main window is dragging
// or the queue is empty. Events below 0x34 that open a window open a
// centred dialog (action state 10), 0x34-0x3c open a context menu at the
// mouse (state 11). Event 0x40 (logout) is posted again while connected and
// ends the loop; 0x48 ended the program and is a module's menu here. Odd cases kept from the binary:
// event 0x2f passes Param2 twice to OpenChannel, and event 0x32 deletes
// Param2 after using Param1.
void patella::TGUI::ProcessEvents()
{
	int Type = 0;
	patella::DoLater(); // Patella-Plus
	// Patella-Plus: a module's answer may have begun something else, a crosshair, and that goes on.
	if (ModalWindow != nullptr && (Interaction.GetActionState() == ACTIONSTATE_NONE || patella::IsAnswered(ModalWindow))) {
		DeleteComponent(ModalWindow);
		ModalWindow = nullptr;
		Redraw(false);
	}
	while (MainWindow->GetCapture() == nullptr && ModalWindow == nullptr && Interaction.PeekMessageType() != 0) {
		std::intptr_t Param1, Param2;
		Interaction.FetchMessage(&Type, &Param1, &Param2);
		switch (Type) {
		case 0x01:
			ModalWindow = CreateMessageDialog(reinterpret_cast<const char *>(Param1), reinterpret_cast<const char *>(Param2));
			delete[] reinterpret_cast<char *>(Param2);
			break;
		case MESSAGE_FORMATTED_DIALOG:
			ModalWindow = CreateFormattedMessageDialog(reinterpret_cast<const char *>(Param1), reinterpret_cast<const char *>(Param2));
			delete[] reinterpret_cast<char *>(Param2);
			break;
		case MESSAGE_CONNECTING_LOGIN_DIALOG:
			ModalWindow = CreateConnectingDialog("Connecting", TextCharacterListLoading, MainWindow.get());
			break;
		case MESSAGE_CONNECTING_GAME_DIALOG:
			ModalWindow = CreateConnectingDialog("Connecting", TextConnectingGameWorld, MainWindow.get());
			break;
		case MESSAGE_RECONNECT_DIALOG:
			ModalWindow = CreateReconnectDialog("Please wait", reinterpret_cast<const char *>(Param1), (int)Param2);
			delete[] reinterpret_cast<char *>(Param1);
			break;
		case MESSAGE_QUESTION_DIALOG: {
			const std::intptr_t *Data = reinterpret_cast<std::intptr_t *>(Param1);
			ModalWindow = CreateQuestionDialog(reinterpret_cast<const char *>(Data[0]), reinterpret_cast<const char *>(Data[1]), reinterpret_cast<TWindow *>(Data[2]),
				(int)Data[3], EVENT_CANCEL);
			delete[] Data;
			break;
		}
		case MESSAGE_LOGOUT_DIALOG: {
			const std::intptr_t *Data = reinterpret_cast<std::intptr_t *>(Param1);
			ModalWindow = CreateLogoutDialog(reinterpret_cast<const char *>(Data[0]), reinterpret_cast<const char *>(Data[1]), MainWindow.get());
			delete[] Data;
			break;
		}
		case MESSAGE_LOGIN_DIALOG:
			ModalWindow = CreateLoginDialog(URLCallback);
			break;
		case MESSAGE_WAIT_DIALOG:
			ModalWindow = CreateWaitDialog("Please wait", TextWaitForCharacterList, (int)Param1);
			break;
		case MESSAGE_CHARACTER_LIST_DIALOG:
			ModalWindow = CreateCharacterListDialog((int)Param1);
			break;
		case MESSAGE_LINK_COPY_WARNING:
			ModalWindow = CreateQuestionDialog(reinterpret_cast<const char *>(Param1), TextLinkCopyWarning, MainWindow.get(), EVENT_COPY_LINK, EVENT_CANCEL);
			break;
		case MESSAGE_MOVE_OBJECTS_DIALOG:
			ModalWindow = CreateMoveObjectsDialog();
			break;
		case MESSAGE_TEXT_DIALOG: {
			const std::intptr_t *Texts = reinterpret_cast<std::intptr_t *>(Param2);
			ModalWindow = CreateTextDialog(reinterpret_cast<int *>(Param1), reinterpret_cast<const char *>(Texts[0]), reinterpret_cast<const char *>(Texts[1]));
			delete[] reinterpret_cast<char *>(Param1);
			delete[] reinterpret_cast<char *>(Texts[0]);
			delete[] reinterpret_cast<char *>(Texts[1]);
			delete[] Texts;
			break;
		}
		case MESSAGE_EDIT_LIST_DIALOG:
			ModalWindow = CreateEditListDialog(reinterpret_cast<int *>(Param1), reinterpret_cast<const char *>(Param2));
			delete[] reinterpret_cast<char *>(Param1);
			delete[] reinterpret_cast<char *>(Param2);
			break;
		case MESSAGE_OUTFIT_DIALOG:
			Communication.OutfitRequested = false;
			ModalWindow = CreateOutfitDialog(reinterpret_cast<int *>(Param1), reinterpret_cast<const char *>(Param2));
			delete[] reinterpret_cast<char *>(Param1);
			delete[] reinterpret_cast<char *>(Param2); // Patella-Plus: 8.00's outfit names, else none
			break;
		case MESSAGE_QUEST_LOG_DIALOG:                       // Patella-Plus
			ModalWindow = CreateQuestLogDialog((int)Param1); // the quest to select, -1 none
			break;
		case MESSAGE_QUEST_LINE_DIALOG:                       // Patella-Plus
			ModalWindow = CreateQuestLineDialog((int)Param1); // the quest
			break;
		// Patella-Plus: 10.98's. The server may have ended the first two before they came.
		case MESSAGE_SERVER_DIALOG:
			if (Communication.ServerDialogs.contains(static_cast<uint32>(Param1))) ModalWindow = CreateServerDialog(static_cast<uint32>(Param1));
			break;
		case MESSAGE_MARKET_DIALOG:
			if (Communication.Market.IsOpen) ModalWindow = CreateMarketDialog();
			break;
		case MESSAGE_STORE_DIALOG:
			ModalWindow = CreateStoreDialog();
			break;
		case MESSAGE_PREMIUM_DIALOG:
			ModalWindow = CreatePremiumDialog();
			break;
		case MESSAGE_DEATH_DIALOG: // Patella-Plus
			ModalWindow = CreateDeathDialog();
			break;
		case MESSAGE_BUG_REPORT_DIALOG:
			ModalWindow = CreateBugReportDialog();
			break;
		case MESSAGE_NEW_CHANNEL_DIALOG: {
			// ReceiveChannelList's int[]: the count, then the channel IDs.
			int *Data = reinterpret_cast<int *>(Param1);
			ModalWindow = CreateNewChannelDialog(Data[0], &Data[1], reinterpret_cast<const char (*)[30]>(Param2)); // NOLINT(modernize-avoid-c-arrays): CreateNewChannelDialog's parameter (Dialogs.h)
			delete[] Data;
			if (Param2 != 0)
				delete[] reinterpret_cast<char *>(Param2);
			break;
		}
		case MESSAGE_INVITE_DIALOG:
			ModalWindow = CreateInviteDialog();
			break;
		case MESSAGE_EXCLUDE_DIALOG:
			ModalWindow = CreateExcludeDialog();
			break;
		case MESSAGE_IGNORE_LIST_DIALOG:
			ModalWindow = CreateIgnoreListDialog();
			break;
		case MESSAGE_REPORT_DIALOG:
			ModalWindow = CreateReportDialog();
			break;
		case MESSAGE_ADD_BUDDY_DIALOG:
			ModalWindow = CreateAddBuddyDialog();
			break;
		case MESSAGE_EDIT_BUDDY_DIALOG:
			ModalWindow = CreateEditBuddyDialog((int)Param1);
			break;
		case MESSAGE_TEMPORARY_IGNORE:
			Talk.AddTemporaryIgnore(reinterpret_cast<const char *>(Param1));
			// Patella-Plus: freed as allocated, MsvcStrdup's malloc (the original's delete[], which MSVC 7.1 allowed).
			free(reinterpret_cast<char *>(Param1)); // NOLINT(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory)
			break;
		case MESSAGE_TEMPORARY_UNIGNORE:
			Talk.RemoveTemporaryIgnore(reinterpret_cast<const char *>(Param1));
			free(reinterpret_cast<char *>(Param1)); // NOLINT(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory)
			break;
		case MESSAGE_INFO_DIALOG:
			ModalWindow = CreateInfoDialog(URLCallback);
			break;
		case MESSAGE_RULE_VIOLATION_DIALOG:
			ModalWindow = CreateRuleViolationDialog(reinterpret_cast<const char *>(Param1), reinterpret_cast<TTalkLine *>(Param2));
			if (Param1 != 0)
				delete[] reinterpret_cast<char *>(Param1);
			if (Param2 != 0)
				delete[] reinterpret_cast<char *>(Param2);
			break;
		case MESSAGE_SET_MARK_DIALOG:
			ModalWindow = CreateEditMarkDialog(reinterpret_cast<TCoordinate *>(Param1), nullptr);
			break;
		case MESSAGE_EDIT_MARK_DIALOG:
			ModalWindow = CreateEditMarkDialog(reinterpret_cast<TCoordinate *>(Param1), reinterpret_cast<TMark *>(Param2));
			break;
		case MESSAGE_HELP_DIALOG:
			ModalWindow = CreateHelpDialog(URLCallback);
			break;
		case MESSAGE_HINTS_DIALOG:
			ModalWindow = CreateHintsDialog();
			break;
		case MESSAGE_OPTIONS_DIALOG:
			ModalWindow = CreateOptionsDialog({URLCallback, DisplayModeCallback, MainWindow.get()});
			break;
		case MESSAGE_NETWORK_OPTIONS_DIALOG:
			ModalWindow = CreateNetworkOptionsDialog(URLCallback);
			break;
		case MESSAGE_GRAPHICS_OPTIONS_DIALOG:
			ModalWindow = CreateGraphicsOptionsDialog(URLCallback, DisplayModeCallback, MainWindow.get());
			break;
		case MESSAGE_ADVANCED_GRAPHICS_DIALOG:
			ModalWindow = CreateAdvancedGraphicsDialog(URLCallback, reinterpret_cast<TComponent *>(Param1));
			break;
		case MESSAGE_CONSOLE_OPTIONS_DIALOG:
			ModalWindow = CreateConsoleOptionsDialog(URLCallback);
			break;
		case MESSAGE_HOTKEY_DIALOG:
			ModalWindow = CreateHotkeyDialog({URLCallback, DisplayModeCallback, MainWindow.get()}, (int)Param1, (int)Param2); // Patella-Plus: 8.00's picked object
			break;
		case MESSAGE_GENERAL_OPTIONS_DIALOG:
			ModalWindow = CreateGeneralOptionsDialog(URLCallback);
			break;
		case MESSAGE_MESSAGE_OF_THE_DAY:
			ModalWindow = CreateMessageDialog("Message of the Day", Preferences().GetMessageOfTheDay());
			break;
		case MESSAGE_USE_WITH:
			Interaction.SetActionState(ACTIONSTATE_USE_WITH);
			break;
		case MESSAGE_TRADE_WITH:
			Interaction.SetActionState(ACTIONSTATE_TRADE_WITH);
			break;
		case MESSAGE_HELP_MODE:
			Interaction.SetActionState(ACTIONSTATE_HELP);
			Help.SetHandle(HELP_NONE);
			break;
		case MESSAGE_OPEN_PRIVATE_CONVERSATION:
			MainWindow->Chats->Open(TALK_PRIVATE_MESSAGE, TALK_PRIVATE_MESSAGE, reinterpret_cast<const char *>(Param2), -1, reinterpret_cast<const char *>(Param2));
			delete[] reinterpret_cast<char *>(Param2);
			break;
		case MESSAGE_OPEN_CHANNEL:
			MainWindow->Chats->Open(TALK_CHANNEL_CALL, TALK_CHANNEL_CALL, nullptr, (int)Param1, reinterpret_cast<const char *>(Param2));
			delete[] reinterpret_cast<char *>(Param2);
			break;
		case MESSAGE_OPEN_OWN_CHANNEL:
			MainWindow->Chats->Open(TALK_CHANNEL_CALL, TALK_CHANNEL_CALL, nullptr, (int)Param1, reinterpret_cast<const char *>(Param2))->SetSelected(true);
			delete[] reinterpret_cast<char *>(Param2);
			break;
		case MESSAGE_RULE_VIOLATION_CHANNEL:
			MainWindow->Chats->Add(reinterpret_cast<TTalkBuffer *>(Param1), TextRuleViolations);
			delete[] reinterpret_cast<char *>(Param2);
			break;
		case MESSAGE_REPORT_RULE_VIOLATION:
			MainWindow->Chats->ReportRuleViolation(reinterpret_cast<const char *>(Param1));
			delete[] reinterpret_cast<char *>(Param1);
			break;
		case MESSAGE_OBJECT_MENU:
			ModalWindow = new TObjectContextMenu();
			break;
		case MESSAGE_CREATURE_MENU:
			ModalWindow = new TCreatureContextMenu((uint32)Param1);
			break;
		case MESSAGE_BUDDY_MENU:
			ModalWindow = new TBuddyContextMenu((uint32)Param1);
			break;
		case MESSAGE_TEXT_MENU:
			if (MainWindow->Chats->Find(MainWindow->Chats->MenuKey) == nullptr) break; // Patella-Plus: these three: it may be gone again
			ModalWindow = new TTextContextMenu(MainWindow->Chats->MenuKey, (int)Param1);
			break;
		case MESSAGE_CHANNEL_MENU:
			if (MainWindow->Chats->Find(MainWindow->Chats->MenuKey) == nullptr) break;
			ModalWindow = new TChannelContextMenu(MainWindow->Chats->MenuKey);
			break;
		case MESSAGE_REQUEST_MENU:
			if (MainWindow->Chats->FindLine(MainWindow->Chats->MenuKey, (int)Param1) == nullptr) break;
			ModalWindow = new TRequestContextMenu(MainWindow->Chats->MenuKey, (int)Param1);
			break;
		case MESSAGE_EDIT_MENU:
			if (Param1 != 0)
				ModalWindow = new TEditContextMenu(reinterpret_cast<TEditLine *>(Param1));
			else // Patella-Plus: the console's line
				ModalWindow = new TLineContextMenu(Param2 != 0);
			break;
		case MESSAGE_MARK_MENU:
			ModalWindow = new TMarkContextMenu(reinterpret_cast<TMarkMenuData *>(Param1));
			break;
		// Patella-Plus: 8.60's NPC trade window's menu (message 0x4a) and its close (message 0x3e).
		case MESSAGE_NPC_TRADE_MENU:
			ModalWindow = new TNpcTradeContextMenu(Param1 != 0);
			break;
		case MESSAGE_NPC_TRADE_CLOSED:
			RestoreNpcTradeInventory(*MainWindow);
			break;
		case MESSAGE_CONNECT_LOGIN_SERVER:
			Redraw(false);
			Network.ConnectToLoginServer();
			break;
		case MESSAGE_CONNECT_GAME_SERVER:
			Redraw(false);
			Network.ConnectToGameServer();
			break;
		case MESSAGE_RECONNECT:
			if (Session().GetConnectionState() != CONNECTION_OFFLINE) {
				Network.Reconnect = true;
				Network.ReconnectTimeout = GetMilliseconds() + 5000;
			} else {
				Interaction.AddMessage(MESSAGE_CONNECT_LOGIN_SERVER, 0, 0);
				Interaction.AddMessage(MESSAGE_CONNECTING_LOGIN_DIALOG, 0, 0);
			}
			break;
		// Patella-Plus: 8.60's tutorial hint (Tibia.exe 8.60 FUN_0045a660's message 0x3f, FUN_004c7980), from the server
		// or picked in the "Tutorial Hints" list: it is known from now on (FUN_00510280); 12 clears the queue and asks
		// for the outfit dialog, 3, 7, 18 and 19 make something blink (7 opens the battle window first), 15 and 17 do
		// nothing, every other shows its dialog, whose Close starts the highlight (FUN_004c7a40).
		case MESSAGE_TUTORIAL_HINT: {
			const int Hint = (int)Param1;
			patella::log::Info("tutorial hint {}", Hint);
			Preferences().AddKnownTutorialHint(Hint);
			switch (Hint) {
			case 3:
			case 18:
			case 19:
				Help.StartTutorialAction(Hint);
				break;
			case 7:
				MainWindow->OpenContentWindow(BATTLE_WINDOW);
				Help.StartTutorialAction(Hint);
				break;
			case 12:
				Interaction.ClearMessages();
				Communication.SendRequestOutfit();
				break;
			case 15:
			case 17:
				break;
			default:
				ModalWindow = CreateTutorialHintDialog(Hint);
				break;
			}
			break;
		}
		case MESSAGE_MODS_DIALOG: // Patella-Plus
			ModalWindow = CreateModsDialog();
			break;
		case MESSAGE_MOD_SETTINGS_DIALOG: // Patella-Plus; it may not run any more
			ModalWindow = CreateModSettingsDialog();
			break;
		case MESSAGE_MOD_DIALOG: // Patella-Plus; it may be gone again
			ModalWindow = patella::CreateModDialog((int)Param1);
			break;
		case MESSAGE_MOD_MENU: // Patella-Plus; it may be gone again
			ModalWindow = patella::CreateModMenu((int)Param1);
			break;
		case MESSAGE_REPORT_OFFENCE_DIALOG: // Patella-Plus: 8.60's
			ModalWindow = CreateReportOffenceDialog((int)Param1);
			break;
		// Patella-Plus: 8.60's NPCs tab, opened by the first NPC talk (message 0x37) and kept (OpenChannel takes the
		// buffer that ReceiveTalk made). With 1 it is only brought to the front, if it is still open (FUN_00427950).
		case MESSAGE_OPEN_NPC_CHANNEL:
			if (Param1 == 0) MainWindow->Chats->Open(TALK_NPC_FROM, TALK_NPC_TO, nullptr, TALK_NPC_CHANNEL, "NPCs");
			else MainWindow->Chats->Show("npcs");
			break;
		// Patella-Plus: 8.60's "Server Log" shown (message 0x39, FUN_00427ce0).
		case MESSAGE_SHOW_SERVER_LOG:
			MainWindow->Chats->Show("log");
			break;
		default:
			TERROR1("unknown message type", Type);
		}
		if (ModalWindow != nullptr) {
			patella::EndPageText(); // Patella-Plus
			// Patella-Plus: 8.60's dialogs come after the menus, its NPC trade menu and the modules' menus after them.
			if ((Type < MESSAGE_FIRST_MENU || Type > MESSAGE_LAST_MENU) && Type != MESSAGE_NPC_TRADE_MENU && Type != MESSAGE_MOD_MENU) {
				ModalWindow->SetPosition(MainWindow->Width / 2 - ModalWindow->Width / 2,
					MainWindow->Height / 2 - ModalWindow->Height / 2);
				Interaction.SetActionState(ACTIONSTATE_DIALOG);
			} else {
				const TMousePosition Mouse = MousePosition();
				ModalWindow = patella::MakeModuleMenu(static_cast<TContextMenu *>(ModalWindow), Mouse.x, Mouse.y); // Patella-Plus: a module shows it
				Interaction.SetActionState(ACTIONSTATE_CONTEXT_MENU);
			}
		}
	}
	if (Session().GetConnectionState() == CONNECTION_IN_GAME && Creatures().MoveCreatures())
		Communication.SendWalk();
	// Patella-Plus, not in the original: a walking key still held walks on as soon as the step is over, not when the
	// keyboard's repeat starts (TMainWindow::WalkHeldKey); not while a dialog or menu is open, which takes the keys.
	if (Session().GetConnectionState() == CONNECTION_IN_GAME && ModalWindow == nullptr)
		MainWindow->WalkHeldKey(KeyFlags);
	// Patella-Plus: the mods' point. Player.cpp's OnIdle calls this function between the packets, so no packet is being read
	// or written when a mod's action sends one.
	Mods().Update();
	Redraw(false);
}

// Called when the main frame window is created.
void patella::TGUI::InitWindow(platform::TWindowHandle Window, void (*ExitProgram)(), void (*SetDisplayMode)(int Mode), void (*OpenURL)(const char *URL))
{
	WindowHandle = Window;
	Network.SetWindow(Window);
	ExitCallback = ExitProgram;
	DisplayModeCallback = SetDisplayMode;
	URLCallback = OpenURL;
	Interaction.SetMouseCursor(CURSOR_ARROW);
	memset(Communication.LastPacketTypes.data(), 0, sizeof(patella::TCommunication::LastPacketTypes));
	Communication.LastPacketIndex = 0;
	Network.Reconnect = false;
}

namespace {

// The callbacks the map and the network are given at start-up. Functions and not lambdas: GCC's analyzer reports the
// function a lambda without captures converts to as a call on a null object.
void CallHideCreature(int CreatureID)
{
	Creatures().HideCreature(CreatureID);
}

// Patella-Plus: whether a creature on the map blocks its field, false for one that is not known (Tibia.exe 8.60
// FUN_004e89a0: FUN_0045e720, the creature's unpassable byte).
bool CallCreatureUnpassable(int CreatureID)
{
	const TCreature *Creature = Creatures().GetCreature(static_cast<uint32>(CreatureID));
	return Creature != nullptr && Creature->Unpassable;
}

void CallConnectionEstablished()
{
	GUI().ConnectionEstablished();
}

void CallReceivePackets()
{
	GUI().ReceivePackets();
}

void CallConnectionClosed()
{
	GUI().ConnectionClosed();
}

} // namespace

// Initialises the modules; on a PROGRAM_ERROR it shuts them down again
// (ignoring any error from that) and passes the error on.
void patella::TGUI::InitControl(bool Gamemaster)
{
	try {
		InitSysinc();
		Map().Init(CallHideCreature, CallCreatureUnpassable);
		Inventory().Reset();
		Creatures().Init();
		::Interaction().InitStatus(Gamemaster, LinkCopyWarning);
		::Help().Init();
		Preferences().Init(::Talk());
		// Patella-Plus: Tibia.dat after the options, which choose the client version and its data folder. Without that
		// version's folder the data folder's own files are read, as 7.72's (the files the client had before).
		if (!Preferences().SelectGameData() && Preferences().GetClientVersion() != patella::CLIENT_VERSION_772) {
			patella::log::Warn("client version {}: its data files are missing; 7.72 instead", Preferences().GetClientVersion());
			Preferences().SetClientVersion(patella::CLIENT_VERSION_772);
			Preferences().SelectGameData();
		}
		ObjectTypes().Init(Preferences().GetClientVersion());
		::Talk().Init();
		Graphics().Init(0xa00000);
		SkinData().Init(Preferences().GetClientVersion());
		InitSkinProperties();
		::Network().Init(CallConnectionEstablished, CallReceivePackets, CallConnectionClosed);
		::Communication().Init();
		GUI().InitHotkeys();
		MoveOldPasswords(); // Patella-Plus: once the server is known
	} catch (const TProgramError &Error) {
		try {
			ExitControl();
		} catch (...) { // NOLINT(bugprone-empty-catch): the original's; the start-up's own error is thrown on
		}
		throw Error;
	}
}

// Called when the main frame is destroyed, and from InitControl after a
// failed step. GetSurface has a surface only once SurfaceInitInstance has run
// (after InitControl), so after a failed InitControl there is none and the
// surface step is skipped.
void patella::TGUI::ExitControl()
{
	Mods().Stop(); // Patella-Plus
	GUI().ExitMainWindow();
	Mods().Close(); // Patella-Plus: the modules' screen, then all pages' images, before the surfaces
	ExitHotkeys();
	::Communication().Exit();
	::Network().Exit();
	SkinData().Exit();
	Graphics().Exit();
	TSurface *const Current = GraphicsEngine().GetSurface();
	if (Current != nullptr)
		Current->ExitSurfaces();
	GraphicsEngine().SurfaceExitInstance();
	FinishPasswords(std::chrono::seconds(2)); // Patella-Plus
	Preferences().Exit(::Talk());
	::Talk().Exit();
	::Help().Exit();
	::Interaction().ExitStatus();
	Creatures().Exit();
	Inventory().Exit();
	Map().Exit();
	ObjectTypes().Exit();
	ExitSysinc();
}

// LastPacketTypes, the newest first: the slot before LastPacketIndex, then back round the ring.
std::array<uint8, 10> patella::TGUI::GetLastPacketTypes() const
{
	std::array<uint8, 10> Types{};
	for (std::size_t i = 0; i < Types.size(); i++)
		Types[i] = Communication.LastPacketTypes[(static_cast<std::size_t>(Communication.LastPacketIndex) + 9 - i) % 10];
	return Types;
}

// NOLINTEND(cppcoreguidelines-owning-memory,cppcoreguidelines-pro-type-vararg)

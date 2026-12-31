// Status.h: the client's shared state (Status.cpp). Account, character list
// and connection state; the message queue that the network code and the GUI
// use to talk to the main loop; mouse and drag state; the player's rights;
// the clipboard link check.
//
// The session (the connection state, the account, the character list, the rights) is TSession's, which TCommunication
// owns (Communication.h). The rest of the file's data, the user interaction (the action, drag, trade and use state,
// the mouse, the message queue, the blink, the mouse-over text, the clipboard's link check), is TInteraction's, which
// TGUI owns (GUI.h). A caller that holds neither calls Session() or Interaction() (Client.cpp).

#pragma once

#include "common.h"
#include "compat/span.h"
#include "types/FixedString.h"
#include "Objects.h" // TObject
#include "types/Regexp.h"
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

// "In(rightid,0,RIGHT_ANY-1)"; CheckRight treats RIGHT_ANY as "any right".
inline constexpr int RIGHT_ANY = 50;

// "In(Type,MESSAGE_NONE,MESSAGE_STARTPATCHER)". Other values seen: 1 shows
// a message box (Param1 title, Param2 text, which the queue owns), 10 with
// Param1 300 follows a failed game server connection.
// The other numbers' names: Events.h.
inline constexpr int MESSAGE_NONE = 0;
inline constexpr int MESSAGE_STARTPATCHER = 72;

// One queued message. Type is named in the assertions.
struct TMessage {
	int Type;
	std::intptr_t Param1;
	std::intptr_t Param2;
};

// One entry of the character list. The 30-byte limits come
// from "strlen(Name)<30" and "strlen(World)<30".
struct TCharacter {
	TFixedString<30> Name;
	TFixedString<30> World;
	uint32 IP;                   // as received
	TFixedString<100> IPAddress; // dotted text; Patella-Plus: 10.98's may be a host's name
	int Port;
};

namespace patella {

// Status.cpp's session: the globals of the original are the members, with the same initial values (0), and the
// functions that read and write only them the members of the same names. Init and Exit are InitStatus's
// and ExitStatus's part of them (not functions of the original).
class TSession {
public:
	TSession() = default;
	TSession(const TSession &) = delete;
	TSession &operator=(const TSession &) = delete;
	TSession(TSession &&) = delete;
	TSession &operator=(TSession &&) = delete;
	~TSession() = default;

	[[nodiscard]] bool CheckAnyRight() const;
	void ClearRights();
	void SetConnectionState(int State);
	[[nodiscard]] int GetConnectionState() const;
	[[nodiscard]] int GetAccountNumber() const;
	[[nodiscard]] const char *GetAccountName() const;
	[[nodiscard]] const char *GetAccountPassword() const;
	void SetAccountCharacters(int Number);
	void SetPremiumDays(int Days);
	[[nodiscard]] int GetAccountCharacters() const;
	[[nodiscard]] int GetPremiumDays() const;
	[[nodiscard]] int GetActiveCharacter() const;
	[[nodiscard]] bool IsGamemaster() const;
	void SetRight(int rightid, int Value);
	[[nodiscard]] bool CheckRight(int rightid, int Bit) const;
	void SetAccount(int Number, const char *Password);
	void SetAccountName(const char *Name, const char *Password);
	void SetCharacter(int Number, const char *Name, const char *World, const uint8 *Address, int Port);
	void SetCharacter(int Number, const char *Name, const char *World, const char *Host, int Port); // Patella-Plus: 10.98's
	// Patella-Plus: what 10.98's login server gives for the game login, in the place of the account and its password.
	void SetSessionKey(std::string Key) { SessionKey = std::move(Key); }
	[[nodiscard]] const std::string &GetSessionKey() const { return SessionKey; }
	void SetActiveCharacter(int Number);
	[[nodiscard]] const char *GetCharacterName(int Number) const;
	[[nodiscard]] const char *GetCharacterWorld(int Number) const;
	[[nodiscard]] const char *GetCharacterIPAddress(int Number) const;
	[[nodiscard]] int GetCharacterPort(int Number) const;
	void Init(bool Value);
	void Exit();

private:
	std::array<int, RIGHT_ANY> Rights{};
	bool Gamemaster{}; // sent in the game login packet
	int PremiumDays{};
	int ActiveCharacter{};
	std::unique_ptr<TCharacter[]> Characters;
	int AccountCharacters{}; // name from an assertion
	TFixedString<30> AccountPassword{};
	int AccountNumber{};
	// Patella-Plus: 8.60's account name (Tibia.exe 8.60 DAT_0079cf04, 31 bytes), empty with an account number.
	TFixedString<31> AccountName{};
	std::string SessionKey; // Patella-Plus
	int ConnectionState{};  // see SetConnectionState

	// SetAccount copies up to 30 bytes of the password.
	static_assert(sizeof(AccountPassword) == 30, "SetAccount's buffer");
};

// Status.cpp's user interaction: the globals that are not the session's are the members, with the same initial values
// (0), and the functions that read and write them the members of the same names. TGUI owns it (GUI.h). GetRightName and
// GetActionName read no data and stay free functions.
class TInteraction {
public:
	TInteraction() = default;
	TInteraction(const TInteraction &) = delete;
	TInteraction &operator=(const TInteraction &) = delete;
	TInteraction(TInteraction &&) = delete;
	TInteraction &operator=(TInteraction &&) = delete;
	~TInteraction() = default;

	[[nodiscard]] int GetActionNumber() const;
	void IncrementActionNumber();
	void SetActionState(int State);
	[[nodiscard]] int GetActionState() const;
	void SetMousePosition(int x, int y);
	[[nodiscard]] int GetMouseX() const;
	[[nodiscard]] int GetMouseY() const;
	void SetMouseCursor(int Cursor);
	[[nodiscard]] int GetMouseCursor() const;
	void SetPendingAction(int State, int Number);
	[[nodiscard]] int GetPendingActionState() const;
	[[nodiscard]] int GetPendingActionNumber() const;
	void SetWindowSize(int Width, int Height);
	[[nodiscard]] int GetWindowWidth() const;
	[[nodiscard]] int GetWindowHeight() const;
	void SetDragStart(int x, int y);
	void SetDragObject(TObject Obj, int Index, int x, int y, int z);
	void SetDragTarget(int x, int y, int z);
	void CheckDragStart(int x, int y);
	TObject *GetDragObject(int *Index, int *x, int *y, int *z);
	void GetDragTarget(int *x, int *y, int *z) const;
	void SetTradeObject(TObject Obj, int Index, int x, int y, int z);
	void SetUseObject(TObject Obj, int Index, int x, int y, int z);
	void SetTradeInfo(int Info);
	TObject *GetTradeObject(int *Index, int *x, int *y, int *z);
	TObject *GetUseObject(int *Index, int *x, int *y, int *z);
	[[nodiscard]] int GetTradeInfo() const;
	void SetMouseOverText(const char *Text);
	void SetMouseOverTextPosition(int x, int y);
	[[nodiscard]] const char *GetMouseOverText() const;
	void GetMouseOverTextPosition(int *x, int *y) const;
	void UpdateBlinkState();
	[[nodiscard]] bool GetBlinkState() const;
	int PeekMessageType();
	void FetchMessage(int *Type, std::intptr_t *Param1, std::intptr_t *Param2);
	void ClearMessages();
	void ExitStatus();
	void AddMessage(int Type, std::intptr_t Param1, std::intptr_t Param2);
	void AddMessageFirst(int Type, std::intptr_t Param1, std::intptr_t Param2);
	void CheckClipboardText(TSpan<const char> Characters); // the copied characters, no NUL needed
	void CopyToClipboard(const char *text);
	void CopyTaintedClipboardText();
	void InitStatus(bool Gamemaster, void (*linkwarningeventhandler)());
	// Patella-Plus: 8.60's link masking of a text (Status.cpp).
	bool MaskLinks(char *Text);

private:
	TRegexp LinkRegexp;                  // LinkPattern compiled (owned)
	TRegexp LinkRegexp860;               // Patella-Plus: LinkPattern860 compiled (owned)
	char *TaintedClipboardText{};        // name from an assertion
	void (*LinkWarningEventHandler)(){}; // from "linkwarningeventhandler!=NULL"
	bool BlinkState{};                   // toggled every 300 ms
	int BlinkTime{};
	int MouseOverTextY{};
	int MouseOverTextX{};
	const char *MouseOverText{};
	int TradeInfo{};
	int UseZ{};
	int UseY{};
	int UseX{};
	int UseIndex{};
	int TradeZ{};
	int TradeY{};
	int TradeX{};
	int TradeIndex{};
	int DragTargetZ{};
	int DragTargetY{};
	int DragTargetX{};
	int DragZ{};
	int DragY{};
	int DragX{};
	int DragIndex{};
	int DragStartY{};
	int DragStartX{};
	int PendingActionNumber{};
	int PendingActionState{};
	int WindowHeight{};
	int WindowWidth{};
	int MouseCursor{};
	int ActionState{}; // from "GetActionState()" in Control.cpp
	int ActionNumber{};
	// NumberOfMessages and the original's vector<TMessage>(0, 9, 10): a queue that appends at its count (AddMessage),
	// inserts at 0 (AddMessageFirst), pops at 0 and reads below the count only, so a std::vector, its size the count.
	std::vector<TMessage> Messages;
	int MouseX{};
	int MouseY{};
	TObject DraggedObject{};
	TObject TradeObject{}; // from "TradeObject!=0" in MapWindow.cpp
	TObject UseObject{};   // "SrcObj" in MapWindow.cpp
};

} // namespace patella

// The one client's session, which is its communication's, and user interaction, which is its GUI's (Client.cpp).
patella::TSession &Session();
patella::TInteraction &Interaction();

// The action states. ACTIONSTATE_NONE, no action, is the original's name
// (MainWindow.cpp's "GetActionState()==ACTIONSTATE_NONE"); the other states
// are named from what the code does with them. 4 and 5: both buttons were
// down (classic control) and one has gone up; the release of the other
// sends the left button up of BOTH_BUTTONS_RELEASED.
enum : int { // NOLINT(cppcoreguidelines-use-enum-class): int constants, enumerators for the reason in GUI.h
	ACTIONSTATE_NONE = 0,
	ACTIONSTATE_LEFT_BUTTON_DOWN = 1, // on the main window; moving the mouse may start a drag (CheckDragStart)
	ACTIONSTATE_RIGHT_BUTTON_DOWN = 2,
	ACTIONSTATE_BOTH_BUTTONS_DOWN = 3,
	ACTIONSTATE_RIGHT_RELEASED = 4, // the left button is still down
	ACTIONSTATE_LEFT_RELEASED = 5,  // the right button is still down
	ACTIONSTATE_DRAGGING = 6,
	ACTIONSTATE_USE_WITH = 7,   // the player chooses what to use the use object on (message 0x2c)
	ACTIONSTATE_TRADE_WITH = 8, // the player chooses whom to trade with (message 0x2d)
	ACTIONSTATE_HELP = 9,
	ACTIONSTATE_DIALOG = 10,        // a centred dialog is the modal window
	ACTIONSTATE_CONTEXT_MENU = 11,  // a context menu is the modal window
	ACTIONSTATE_HOTKEY_OBJECT = 12, // Patella-Plus: 8.00's "Select Object", the player picks an object in the inventory
	ACTIONSTATE_MOD_TARGET = 13,    // Patella-Plus: the player picks something for a mod (IModGame::PickTarget)
};
// The mouse cursors of SetMouseCursor and GetMouseCursor. The number is also the skin the client draws as its own
// cursor (Control.cpp) and chooses the Windows cursor otherwise (SdlFrame.cpp's UpdateMouseCursor), whose resource
// identifiers the names follow: IDC_ARROW, IDC_SIZENS, IDC_WAIT, and res/resource.h's IDC_CROSSHAIR and IDC_MAGNIFIER.
// GetMouseCursor gives the last three for an action state, whatever was set. Enumerators for the reason in GUI.h.
enum : int { // NOLINT(cppcoreguidelines-use-enum-class): int constants
	CURSOR_ARROW = 1,
	CURSOR_SIZENS = 2,    // the vertical size arrow of the splitter and the resizers
	CURSOR_WAIT = 3,      // never set
	CURSOR_CROSSHAIR = 4, // the player chooses what to use an object on or whom to trade with
	CURSOR_DRAG = 5,      // dragging: the crosshair's picture, as skin and as Windows cursor
	CURSOR_MAGNIFIER = 6, // help mode
};
const char *GetRightName(int rightid);
const char *GetActionName(int actionid);


// Events.h, the message and event numbers, comes last on purpose: included at the top of this file, its enumerators
// moved data in the executable (measured when the build was compared with the original byte for byte).
#include "Events.h"

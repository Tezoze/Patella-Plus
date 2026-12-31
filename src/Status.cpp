// Status.cpp: the client's shared state: the session (the account, the character list, the connection state, the
// rights) and the user interaction (the action, drag, trade and use state, the mouse, the message queue, the clipboard
// link check).

#include "Status.h"
#include "ClientVersion.h"
#include "Preferences.h"
#include "Utils.h"
#include "sysinc.h"
#include "types/Regexp.h"
#include "Objects.h"
#include "common.h"
#include "compat/span.h"
#include "types/FixedString.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <vector>

// cppcoreguidelines-owning-memory off for the file: the original's raw owners: the window tree owns its children, the
// message queue its blocks, the lists their entries
// NOLINTBEGIN(cppcoreguidelines-owning-memory)

// The data is TInteraction's (the user interaction) and TSession's (the session), both in Status.h.

namespace {

// The regular expression of a link (a domain or an IPv4 address), which
// CheckClipboardText looks for in copied text; InitStatus compiles it. The name is ours.
const char *LinkPattern =
	"(^|[ .,:;/@<>|()\"\n\r%])(([a-z0-9-]+(\\.|\\%2e))+(ac|ad|ae|aero|af|ag|ai|al|am|an|ao|aq|a"
	"r|arpa|as|at|au|aw|az|ba|bb|bd|be|bf|bg|bh|bi|biz|bj|bm|bn|bo|br|bs|bt|bv|bw|by|bz|ca|cc|c"
	"d|cf|cg|ch|ci|ck|cl|cm|cn|co|com|coop|cr|cu|cv|cx|cy|cz|de|dj|dk|dm|do|dz|ec|edu|ee|eg|er|"
	"es|et|eu|fi|fj|fk|fm|fo|fr|ga|gb|gd|ge|gf|gg|gh|gi|gl|gm|gn|gov|gp|gq|gr|gs|gt|gu|gw|gy|hk"
	"|hm|hn|hr|ht|hu|id|ie|il|im|in|info|int|io|iq|ir|is|it|je|jm|jo|jobs|jp|ke|kg|kh|ki|km|kn|"
	"kr|kw|ky|kz|la|lb|lc|li|lk|lr|ls|lt|lu|lv|ly|ma|mc|md|mg|mh|mil|mk|ml|mm|mn|mo|mobi|mp|mq|"
	"mr|ms|mt|mu|museum|mv|mw|mx|my|mz|na|name|nc|ne|net|nf|ng|ni|nl|no|np|nr|nu|nz|om|org|pa|p"
	"e|pf|pg|ph|pk|pl|pm|pn|pr|pro|ps|pt|pw|py|qa|re|ro|ru|rw|sa|sb|sc|sd|se|sg|sh|si|sj|sk|sl|"
	"sm|sn|so|sr|st|su|sv|sy|sz|tc|td|tf|tg|th|tj|tk|tl|tm|tn|to|tp|tr|travel|tt|tv|tw|tz|ua|ug"
	"|uk|um|us|uy|uz|va|vc|ve|vg|vi|vn|vu|wf|ws|ye|yt|yu|za|zm|zw)\\.?|[0-9][0-9]?[0-9]?(\\.|\\"
	"%2e)[0-9][0-9]?[0-9]?(\\.|\\%2e)[0-9][0-9]?[0-9]?(\\.|\\%2e)[0-9][0-9]?[0-9]?)([?#& .,:;/@"
	"<>|()\"\r\n%]|$)";

// Patella-Plus: 8.60's link pattern (Tibia.exe 8.60 at 0x5cef40, compiled by FUN_00522720), which MaskLinks looks for.
const char *LinkPattern860 =
	"(([a-z0-9_$\\+-]+\\.)+(xn\\-\\-hlcj6aya9esc7a|xn\\-\\-hgbk6aj7f53bba|xn\\-\\-11b5bs3a9aj6g|xn\\-\\-80akhbyknj4"
	"f|xn\\-\\-9t4b11yi5a|xn\\-\\-kgbechtv|xn\\-\\-jxalpdlp|xn\\-\\-g6w251d|xn\\-\\-deba0ad|xn\\-\\-0zwm56d|xn\\-\\-zck"
	"zah|travel|museum|name|mobi|jobs|info|coop|asia|arpa|aero|tel|pro|org|net|mil|int|gov|edu|com|cat|bi"
	"z|zw|zm|za|yu|yt|ye|ws|wf|vu|vn|vi|vg|ve|vc|va|uz|uy|us|uk|ug|ua|tz|tw|tv|tt|tr|tp|to|tn|tm|tl|tk|tj"
	"|th|tg|tf|td|tc|sz|sy|sv|su|st|sr|so|sn|sm|sl|sk|sj|si|sh|sg|se|sd|sc|sb|sa|rw|ru|rs|ro|re|qa|py|pw|"
	"pt|ps|pr|pn|pm|pl|pk|ph|pg|pf|pe|pa|om|nz|nu|nr|np|no|nl|ni|ng|nf|ne|nc|na|mz|my|mx|mw|mv|mu|mt|ms|m"
	"r|mq|mp|mo|mn|mm|ml|mk|mh|mg|me|md|mc|ma|ly|lv|lu|lt|ls|lr|lk|li|lc|lb|la|kz|ky|kw|kr|kp|kn|km|ki|kh"
	"|kg|ke|jp|jo|jm|je|it|is|ir|iq|io|in|im|il|ie|id|hu|ht|hr|hn|hm|hk|gy|gw|gu|gt|gs|gr|gq|gp|gn|gm|gl|"
	"gi|gh|gg|gf|ge|gd|gb|ga|fr|fo|fm|fk|fj|fi|eu|et|es|er|eg|ee|ec|dz|do|dm|dk|dj|de|cz|cy|cx|cv|cu|cr|c"
	"o|cn|cm|cl|ck|ci|ch|cg|cf|cd|cc|ca|bz|by|bw|bv|bt|bs|br|bo|bn|bm|bj|bi|bh|bg|bf|be|bd|bb|ba|az|ax|aw"
	"|au|at|as|ar|aq|ao|an|am|al|ai|ag|af|ae|ad|ac)|[0-9][0-9]?[0-9]?\\.[0-9][0-9]?[0-9]?\\.[0-9][0-9]?[0-9"
	"]?\\.[0-9][0-9]?[0-9]?)";

// Patella-Plus: a character a link may have (Tibia.exe 8.60 FUN_005558b0).
bool IsLinkCharacter(char c)
{
	return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '$' || c == '+'
		|| c == '-' || c == '_' || c == '.' || c == ';' || c == ':' || c == '/' || c == '?' || c == '&' || c == '=';
}

// Patella-Plus: replaces the characters among the first Count of Text that a link may not have, except blanks, '@'
// and line breaks, with Replacement (Tibia.exe 8.60 FUN_00558250).
void ReplaceNonLinkCharacters(char *Text, char Replacement, std::size_t Count)
{
	PATELLA_ASSERT(Text!=nullptr);
	const std::size_t Length = (std::min)(strlen(Text), Count);
	for (std::size_t i = 0; i < Length; i++) {
		const char c = Text[i];
		if (!IsLinkCharacter(c) && c != ' ' && c != '@' && c != '\n')
			Text[i] = Replacement;
	}
}

} // namespace

// Only the first 32 rights are checked, the ones GetRightName has names
// for; rights 32-49 never count.
bool patella::TSession::CheckAnyRight() const
{
	for (int i = 0; i < 32; i++) {
		if (Rights[i] != 0)
			return true;
	}
	return false;
}

void patella::TSession::ClearRights()
{
	for (int i = 0; i < RIGHT_ANY; i++)
		Rights[i] = 0;
}

int patella::TInteraction::GetActionNumber() const
{
	return ActionNumber;
}

void patella::TInteraction::IncrementActionNumber()
{
	ActionNumber++;
}

// Values seen: 1 normal, 6 dragging, 7 use with, 8 trade with, 9, 10 and
// 11 (a modal window has the mouse).
void patella::TInteraction::SetActionState(int State)
{
	ActionState = State;
}

int patella::TInteraction::GetActionState() const
{
	return ActionState;
}

void patella::TInteraction::SetMousePosition(int x, int y)
{
	MouseX = x;
	MouseY = y;
}

int patella::TInteraction::GetMouseX() const
{
	return MouseX;
}

int patella::TInteraction::GetMouseY() const
{
	return MouseY;
}

void patella::TInteraction::SetMouseCursor(int Cursor)
{
	MouseCursor = Cursor;
}

// The action state overrides the cursor that was set.
int patella::TInteraction::GetMouseCursor() const
{
	if (ActionState == ACTIONSTATE_HELP)
		return CURSOR_MAGNIFIER;
	if (ActionState == ACTIONSTATE_DRAGGING)
		return CURSOR_DRAG;
	if (ActionState == ACTIONSTATE_USE_WITH || ActionState == ACTIONSTATE_TRADE_WITH || ActionState == ACTIONSTATE_HOTKEY_OBJECT || ActionState == ACTIONSTATE_MOD_TARGET)
		return CURSOR_CROSSHAIR;
	return MouseCursor;
}

void patella::TInteraction::SetPendingAction(int State, int Number)
{
	PendingActionState = State;
	PendingActionNumber = Number;
}

int patella::TInteraction::GetPendingActionState() const
{
	return PendingActionState;
}

int patella::TInteraction::GetPendingActionNumber() const
{
	return PendingActionNumber;
}

void patella::TInteraction::SetWindowSize(int Width, int Height)
{
	WindowWidth = Width;
	WindowHeight = Height;
}

int patella::TInteraction::GetWindowWidth() const
{
	return WindowWidth;
}

int patella::TInteraction::GetWindowHeight() const
{
	return WindowHeight;
}

// Clears the drag object; SetDragObject sets it afterwards.
void patella::TInteraction::SetDragStart(int x, int y)
{
	DragStartX = x;
	DragStartY = y;
	DraggedObject.Type = 0;
	DraggedObject.Data = 0;
	DraggedObject.Data2 = 0;
}

void patella::TInteraction::SetDragObject(TObject Obj, int Index, int x, int y, int z)
{
	DraggedObject = Obj;
	DragIndex = Index;
	DragX = x;
	DragY = y;
	DragZ = z;
}

void patella::TInteraction::SetDragTarget(int x, int y, int z)
{
	DragTargetX = x;
	DragTargetY = y;
	DragTargetZ = z;
}

// Starts dragging once the mouse is more than 3 pixels away from where the
// button went down.
void patella::TInteraction::CheckDragStart(int x, int y)
{
	if (ActionState != ACTIONSTATE_DRAGGING && DraggedObject.Type != 0
		&& (abs(x - DragStartX) > 3 || abs(y - DragStartY) > 3))
		ActionState = ACTIONSTATE_DRAGGING;
}

TObject *patella::TInteraction::GetDragObject(int *Index, int *x, int *y, int *z)
{
	*Index = DragIndex;
	*x = DragX;
	*y = DragY;
	*z = DragZ;
	return &DraggedObject;
}

void patella::TInteraction::GetDragTarget(int *x, int *y, int *z) const
{
	*x = DragTargetX;
	*y = DragTargetY;
	*z = DragTargetZ;
}

void patella::TInteraction::SetTradeObject(TObject Obj, int Index, int x, int y, int z)
{
	TradeObject = Obj;
	TradeIndex = Index;
	TradeX = x;
	TradeY = y;
	TradeZ = z;
}

void patella::TInteraction::SetUseObject(TObject Obj, int Index, int x, int y, int z)
{
	UseObject = Obj;
	UseIndex = Index;
	UseX = x;
	UseY = y;
	UseZ = z;
}

// Set together with the trade and use objects; meaning unknown.
void patella::TInteraction::SetTradeInfo(int Info)
{
	TradeInfo = Info;
}

TObject *patella::TInteraction::GetTradeObject(int *Index, int *x, int *y, int *z)
{
	*Index = TradeIndex;
	*x = TradeX;
	*y = TradeY;
	*z = TradeZ;
	return &TradeObject;
}

TObject *patella::TInteraction::GetUseObject(int *Index, int *x, int *y, int *z)
{
	*Index = UseIndex;
	*x = UseX;
	*y = UseY;
	*z = UseZ;
	return &UseObject;
}

int patella::TInteraction::GetTradeInfo() const
{
	return TradeInfo;
}

// 0 offline, 1 resolving the login server name, 2 connecting to a login server,
// 4 talking to the login server, 5 connecting to the game server; the game uses
// higher values. All are named in Events.h (CONNECTION_*).
void patella::TSession::SetConnectionState(int State)
{
	ConnectionState = State;
}

int patella::TSession::GetConnectionState() const
{
	return ConnectionState;
}

int patella::TSession::GetAccountNumber() const
{
	return AccountNumber;
}

const char *patella::TSession::GetAccountNumberString() const
{
	return AccountNumberString;
}

// Patella-Plus: 8.60's account name, empty with an account number (SetAccount).
const char *patella::TSession::GetAccountName() const
{
	return AccountName;
}

const char *patella::TSession::GetAccountPassword() const
{
	return AccountPassword;
}

// Patella-Plus: the console's check of what the player writes (ChatSending.cpp), for the mods too: the account
// number or the password, if one is set. 8.60 checks the password alone (Tibia.exe 8.60 FUN_004244a0).
bool patella::TSession::HoldsAccountData(const char *Text) const
{
	PATELLA_ASSERT(Text!=nullptr);
	return (!patella::HasLinkMasking(Preferences().GetClientVersion()) && strstr(Text, GetAccountNumberString()) != nullptr)
		|| (strstr(Text, GetAccountPassword()) != nullptr && strlen(GetAccountPassword()) != 0);
}

// Replaces the character list with Number empty entries.
void patella::TSession::SetAccountCharacters(int Number)
{
	AccountCharacters = Number;
	if (Characters != nullptr)
		Characters.reset();
	Characters = nullptr;
	if (Number > 0)
		Characters.reset(new TCharacter[Number]);
}

void patella::TSession::SetPremiumDays(int Days)
{
	PremiumDays = Days;
}

int patella::TSession::GetAccountCharacters() const
{
	return AccountCharacters;
}

int patella::TSession::GetPremiumDays() const
{
	return PremiumDays;
}

int patella::TSession::GetActiveCharacter() const
{
	return ActiveCharacter;
}

bool patella::TSession::IsGamemaster() const
{
	return Gamemaster;
}

// The text is not copied.
void patella::TInteraction::SetMouseOverText(const char *Text)
{
	MouseOverText = Text;
}

void patella::TInteraction::SetMouseOverTextPosition(int x, int y)
{
	MouseOverTextX = x;
	MouseOverTextY = y;
}

const char *patella::TInteraction::GetMouseOverText() const
{
	return MouseOverText;
}

void patella::TInteraction::GetMouseOverTextPosition(int *x, int *y) const
{
	*x = MouseOverTextX;
	*y = MouseOverTextY;
}

// Called once per main loop iteration.
void patella::TInteraction::UpdateBlinkState()
{
	const int Now = GetMilliseconds();
	if (BlinkTime + 300 < Now) {
		BlinkState = !BlinkState;
		BlinkTime = Now;
	}
}

bool patella::TInteraction::GetBlinkState() const
{
	return BlinkState;
}

// Type of the first message, 0 when the queue is empty.
int patella::TInteraction::PeekMessageType()
{
	if (Messages.empty())
		return 0;
	return Messages.front().Type;
}

// Removes the first message; all zero when the queue is empty. The
// parameters now belong to the caller.
void patella::TInteraction::FetchMessage(int *Type, std::intptr_t *Param1, std::intptr_t *Param2)
{
	if (!Messages.empty()) {
		*Type = Messages.front().Type;
		*Param1 = Messages.front().Param1;
		*Param2 = Messages.front().Param2;
		Messages.erase(Messages.begin());
		return;
	}
	*Type = 0;
	*Param1 = 0;
	*Param2 = 0;
}

// Frees the parameters that each message type owns. Type 14's Param2
// points to two more blocks.
void patella::TInteraction::ClearMessages()
{
	for (const TMessage &Message : Messages) {
		const int Type = Message.Type;
		void *Param1 = reinterpret_cast<void *>(Message.Param1);
		void *Param2 = reinterpret_cast<void *>(Message.Param2);
		switch (Type) {
		case 1:
		case 2:
		case 47:
		case 48:
		case 49:
		case 50:
			delete[] static_cast<char *>(Param2);
			break;
		case 5:
		case 6:
		case 7:
		case 16:
		case 25:
		case 26:
		case 51:
			delete[] static_cast<char *>(Param1);
			break;
		case 14:
			delete[] static_cast<char *>(Param1);
			delete[] (static_cast<char **>(Param2))[0];
			delete[] (static_cast<char **>(Param2))[1];
			delete[] static_cast<char *>(Param2);
			break;
		case 15:
			delete[] static_cast<char *>(Param1);
			delete[] static_cast<char *>(Param2);
			break;
		case 18:
			delete[] static_cast<char *>(Param1);
			if (Param2 != nullptr)
				delete[] static_cast<char *>(Param2);
			break;
		case 28:
			if (Param1 != nullptr)
				delete[] static_cast<char *>(Param1);
			if (Param2 != nullptr)
				delete[] static_cast<char *>(Param2);
			break;
		default:
			break;
		}
	}
	Messages.clear();
}

// TaintedClipboardText is freed but not cleared, and the queued messages are
// not freed. LinkRegexp is freed and cleared (TRegexp): the original left it
// dangling until InitStatus.
void patella::TInteraction::ExitStatus()
{
	Session().Exit(); // the character list
	if (TaintedClipboardText != nullptr)
		delete[] TaintedClipboardText;
	LinkRegexp.Reset();
	LinkRegexp860.Reset(); // Patella-Plus
}

void patella::TSession::SetRight(int rightid, int Value)
{
	PATELLA_ASSERT_VALUES(In(rightid,0,RIGHT_ANY-1), rightid);
	Rights[rightid] = Value;
}

// Bit -1 asks for any bit. The RIGHT_ANY branch cannot be reached after
// the assertion; it is in the binary.
bool patella::TSession::CheckRight(int rightid, int Bit) const
{
	PATELLA_ASSERT_VALUES(In(rightid,0,RIGHT_ANY-1), rightid);
	if (rightid == RIGHT_ANY)
		return CheckAnyRight();
	if (Bit == -1)
		return Rights[rightid] != 0;
	return (Rights[rightid] & (1 << Bit)) != 0;
}

// Reasons of the gamemaster report dialog.
const char *GetRightName(int rightid)
{
	switch (rightid) {
	case 0: return "1a) Offensive name";
	case 1: return "1b) Name containing part of sentence";
	case 2: return "1b) Name with nonsensical letter combination";
	case 3: return "1b) Invalid name format";
	case 4: return "1c) Name not describing person";
	case 5: return "1c) Name of celebrity";
	case 6: return "1c) Name referring to country";
	case 7: return "1c) Name to fake player identity";
	case 8: return "1c) Name to fake official position";
	case 9: return "2a) Offensive statement";
	case 10: return "2b) Spamming";
	case 11: return "2c) Advertisement not related to game";
	case 12: return "2c) Real money advertisement";
	case 13: return "2d) Non-English public statement";
	case 14: return "2d) Off-topic public statement";
	case 15: return "2e) Inciting rule violation";
	case 16: return "3a) Bug abuse";
	case 17: return "3b) Game weakness abuse";
	case 18: return "3c) Macro use";
	case 19: return "3d) Using unofficial software to play";
	case 20: return "3e) Hacking";
	case 21: return "3f) Multi-clienting";
	case 22: return "3g) Account trading";
	case 23: return "3g) Account sharing";
	case 24: return "4a) Threatening gamemaster";
	case 25: return "4b) Pretending to have official position";
	case 26: return "4b) Pretending to have influence on gamemaster";
	case 27: return "4c) False report to gamemaster";
	case 28: return "Excessive unjustified player killing";
	case 29: return "Destructive behaviour";
	case 30: return "Spoiling auction";
	case 31: return "Invalid payment";
	default:
		TERROR1("unknown right", rightid);
	}
}

const char *GetActionName(int actionid)
{
	switch (actionid) {
	case 0: return "Notation";
	case 1: return "Name Report";
	case 2: return "Banishment";
	case 3: return "Name Report + Banishment";
	case 4: return "Banishment + Final Warning";
	case 5: return "Name Report + Banishment + Final Warning";
	case 6: return "Statement Report";
	case 7: return "IP Banishment";
	default:
		TERROR1("unknown action", actionid);
	}
}

// Appends a message; the queue takes ownership of the parameters that
// ClearMessages frees.
void patella::TInteraction::AddMessage(int Type, std::intptr_t Param1, std::intptr_t Param2)
{
	PATELLA_ASSERT_VALUES(In(Type,MESSAGE_NONE,MESSAGE_LAST), Type);
	Messages.push_back({Type, Param1, Param2});
}

// Inserts a message at the front of the queue.
void patella::TInteraction::AddMessageFirst(int Type, std::intptr_t Param1, std::intptr_t Param2)
{
	PATELLA_ASSERT_VALUES(In(Type,MESSAGE_NONE,MESSAGE_LAST), Type);
	Messages.insert(Messages.begin(), {Type, Param1, Param2});
}

void patella::TSession::SetAccount(int Number, const char *Password)
{
	PATELLA_ASSERT(Password!=nullptr);
	PATELLA_ASSERT_VALUES(strlen(Password)<30, strlen(Password));
	AccountNumber = Number;
	TStringBuffer(AccountNumberString, sizeof(AccountNumberString)).Format("{}", Number); // at most 11 characters
	AccountNumberString[11] = 0;
	AccountName[0] = 0; // Patella-Plus: no 8.60 account name with a number
	// The original's copy, up to the buffer's 30 bytes (the assertion keeps the password shorter; GCC's
	// -Wstringop-truncation sees the bound only).
	PATELLA_GCC_DIAGNOSTIC("GCC diagnostic push")
	PATELLA_GCC_DIAGNOSTIC("GCC diagnostic ignored \"-Wstringop-truncation\"")
	strncpy(AccountPassword, Password, 30);
	PATELLA_GCC_DIAGNOSTIC("GCC diagnostic pop")
}

// Patella-Plus: 8.60's SetAccount (Tibia.exe 8.60 FUN_0051ff30): the account is a name of up to 30 characters, the
// password up to 29. The number is 0 and its text empty.
void patella::TSession::SetAccountName(const char *Name, const char *Password)
{
	PATELLA_ASSERT(Name!=nullptr);
	PATELLA_ASSERT(Password!=nullptr);
	PATELLA_ASSERT_VALUES(strlen(Name)<31, strlen(Name));
	PATELLA_ASSERT_VALUES(strlen(Password)<30, strlen(Password));
	AccountNumber = 0;
	AccountNumberString[0] = 0;
	AccountName.Assign(Name);
	AccountPassword.Assign(Password);
}

// Address is the IPv4 address in network order.
void patella::TSession::SetCharacter(int Number, const char *Name, const char *World, const uint8 *Address, int Port)
{
	PATELLA_ASSERT_VALUES(In(Number,0,AccountCharacters-1), Number);
	PATELLA_ASSERT(Name!=nullptr);
	PATELLA_ASSERT_VALUES(strlen(Name)<30, strlen(Name));
	PATELLA_ASSERT(World!=nullptr);
	PATELLA_ASSERT_VALUES(strlen(World)<30, strlen(World));
	TCharacter *Character = &Characters[Number];
	Character->Name.Assign(Name);
	Character->World.Assign(World);
	Character->IP = *reinterpret_cast<const uint32 *>(Address);
	TStringBuffer(Character->IPAddress, sizeof(Character->IPAddress))
		.Format("{}.{}.{}.{}", Address[0], Address[1], Address[2], Address[3]); // at most 15 characters
	Character->IPAddress[15] = 0;
	Character->Port = Port;
}

void patella::TSession::SetActiveCharacter(int Number)
{
	PATELLA_ASSERT_VALUES(In(Number,0,AccountCharacters-1), Number);
	ActiveCharacter = Number;
}

const char *patella::TSession::GetCharacterName(int Number) const
{
	PATELLA_ASSERT_VALUES(In(Number,0,AccountCharacters-1), Number);
	return Characters[Number].Name;
}

const char *patella::TSession::GetCharacterWorld(int Number) const
{
	PATELLA_ASSERT_VALUES(In(Number,0,AccountCharacters-1), Number);
	return Characters[Number].World;
}

const char *patella::TSession::GetCharacterIPAddress(int Number) const
{
	PATELLA_ASSERT_VALUES(In(Number,0,AccountCharacters-1), Number);
	return Characters[Number].IPAddress;
}

int patella::TSession::GetCharacterPort(int Number) const
{
	PATELLA_ASSERT_VALUES(In(Number,0,AccountCharacters-1), Number);
	return Characters[Number].Port;
}

// Keeps a copy of the text; if its lower-case form contains something like a web or IP address, the link warning
// handler is called instead of copying (it can copy later with CopyTaintedClipboardText). Text and Length are the
// span's pointer and its size as an int.
void patella::TInteraction::CheckClipboardText(patella::TSpan<const char> Characters)
{
	const char *const Text = Characters.data();
	const int Length = static_cast<int>(Characters.size());
	if (TaintedClipboardText != nullptr)
		delete[] TaintedClipboardText;
	TaintedClipboardText = new char[Length + 1];
	memcpy(TaintedClipboardText, Text, Length);
	TaintedClipboardText[Length] = 0;
	// Patella-Plus: 8.60 masks the links of the kept copy and warns if it has one (Tibia.exe 8.60 FUN_005218b0).
	if (patella::HasLinkMasking(Preferences().GetClientVersion())) {
		if (MaskLinks(TaintedClipboardText)) {
			LinkWarningEventHandler();
			return;
		}
		SetClipboardText(TaintedClipboardText);
		return;
	}
	char *Lower = new char[Length + 1];
	memcpy(Lower, TaintedClipboardText, Length + 1);
	LowerString(Lower);
	const int Match = LinkRegexp.Execute(Lower);
	delete[] Lower;
	if (Match == 1) {
		LinkWarningEventHandler();
		return;
	}
	SetClipboardText(TaintedClipboardText);
}

// Patella-Plus, 8.60's (Tibia.exe 8.60 FUN_00520ff0, Status.cpp): finds the links in Text, in a copy lower-cased and
// with the characters a link may not have made '_', and in each replaces those characters (but blanks, '@' and line
// breaks) with '?', so that no link hides behind characters that look like others. True if it found one. 8.60 runs it
// on every received talk and text message, on the talk it sends and on copied text.
bool patella::TInteraction::MaskLinks(char *Text)
{
	PATELLA_ASSERT(Text!=nullptr);
	const std::size_t Length = strlen(Text);
	const std::unique_ptr<char[]> Copy(new char[Length + 1]);
	memcpy(Copy.get(), Text, Length + 1);
	LowerString(Copy.get());
	ReplaceNonLinkCharacters(Copy.get(), '_', Length);
	const char *const CopyEnd = Copy.get() + Length;
	const char *Search = Copy.get();
	bool Found = false;
	while (LinkRegexp860.Execute(Search) == 1) {
		Found = true;
		// The match is the widest of the subexpressions' ranges.
		const regexp *Program = LinkRegexp860.Get();
		const char *Begin = CopyEnd;
		const char *End = Search;
		for (int i = 0; i < NSUBEXP; i++) {
			if (Program->startp[i] != nullptr && Program->startp[i] < Begin)
				Begin = Program->startp[i];
			if (Program->endp[i] != nullptr && Program->endp[i] > End)
				End = Program->endp[i];
		}
		if (End <= Begin)
			break;
		ReplaceNonLinkCharacters(Text + (Begin - Copy.get()), '?', static_cast<std::size_t>(End - Begin));
		Search = End;
	}
	return Found;
}

void patella::TInteraction::CopyToClipboard(const char *text)
{
	PATELLA_ASSERT(text);
	CheckClipboardText(patella::TSpan<const char>(text, strlen(text)));
}

void patella::TInteraction::CopyTaintedClipboardText()
{
	PATELLA_ASSERT(TaintedClipboardText);
	SetClipboardText(TaintedClipboardText);
}

// Not everything is reset: the mouse, window and drag positions keep their
// values.
void patella::TInteraction::InitStatus(bool Gamemaster, void (*linkwarningeventhandler)())
{
	PATELLA_ASSERT(linkwarningeventhandler!=nullptr);
	LinkWarningEventHandler = linkwarningeventhandler;
	TaintedClipboardText = nullptr;
	// The original set LinkRegexp to NULL first, so a second InitStatus without ExitStatus leaked the program;
	// TRegexp's assignment frees it.
	LinkRegexp = patella::TRegexp(LinkPattern);
	// Patella-Plus: 8.60's link pattern too.
	LinkRegexp860 = patella::TRegexp(LinkPattern860);
	Session().Init(Gamemaster); // the session's part, in its order below
	Messages.clear();           // the parameters not freed, as the original
	ActionNumber = 0;
	DraggedObject.Type = 0;
	DraggedObject.Data = 0;
	DraggedObject.Data2 = 0;
	TradeObject.Type = 0;
	TradeObject.Data = 0;
	TradeObject.Data2 = 0;
	UseObject.Type = 0;
	UseObject.Data = 0;
	UseObject.Data2 = 0;
	TradeInfo = 0;
	ActionState = ACTIONSTATE_NONE;
	MouseOverText = nullptr;
	PendingActionState = 0;
	PendingActionNumber = 0;
}

// InitStatus's part: the session's members in the order InitStatus wrote them (Gamemaster and the rights first, the
// rest after its other data).
void patella::TSession::Init(bool Value)
{
	Gamemaster = Value;
	ClearRights();
	ConnectionState = CONNECTION_OFFLINE;
	AccountNumber = 0;
	AccountName[0] = 0;
	AccountPassword[0] = 0;
	AccountCharacters = 0;
	Characters = nullptr;
	PremiumDays = 0;
	ActiveCharacter = 0;
}

// ExitStatus's part: the character list, freed first.
void patella::TSession::Exit()
{
	if (Characters != nullptr)
		Characters.reset();
	Characters = nullptr;
}

// NOLINTEND(cppcoreguidelines-owning-memory)

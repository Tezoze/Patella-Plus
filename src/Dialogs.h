// Dialogs.h: the dialogs of the client.
//
// Every dialog is a TDialog (the frame: caption, separator, the OK, Cancel
// and extra buttons, dragging) around a body window that builds the
// dialog's controls and handles its keys and events. The creators make the
// body and the frame and return the frame as the new modal window
// (Control.cpp's ProcessEvents); a body closes the dialog with
// SetActionState(0), which makes ProcessEvents delete the modal window.

#pragma once

#include "common.h"
#include "types/FixedString.h"
#include "types/IndexedVector.h"
#include "GUI.h"
#include "graphics.h"
#include "DialogElements.h"
#include "mods/Mods.h"
#include "Communication.h" // TQuestEntry, TMissionEntry
#include "Map.h"           // TCoordinate, TMark
#include "Preferences.h"   // TFullscreenMode, HOTKEYS
#include <array>
#include <cstddef>
#include <vector>
#include <memory>
#include <optional>
#include <string>

// cppcoreguidelines-pro-type-vararg is off for the file, for the original's varargs (TMultiStateButton's constructor,
// _snprintf).
// NOLINTBEGIN(cppcoreguidelines-pro-type-vararg)

class TDialog;
struct TTalkLine;

// --- Creators ------------------------------------------------------------------------

// Each makes a dialog and returns it as the new modal window (Control.cpp's
// ProcessEvents); the Move Objects and Report dialogs return NULL when they
// cannot be opened.
TDialog *CreateMessageDialog(const char *Caption, const char *Text);
TDialog *CreateFormattedMessageDialog(const char *Caption, const char *Text);
TDialog *CreateConnectingDialog(const char *Caption, const char *Text, TComponent *Receiver);
TDialog *CreateWaitDialog(const char *Caption, const char *Text, int Timeout);
TDialog *CreateReconnectDialog(const char *Caption, const char *Text, int timeout);
TDialog *CreateQuestionDialog(const char *Caption, const char *Text, TComponent *Receiver, int YesEvent,
	int NoEvent);
TDialog *CreateLogoutDialog(const char *Caption, const char *Text, TComponent *Receiver);
TDialog *CreateInfoDialog(void (*OpenURL)(const char *URL));
TDialog *CreateMoveObjectsDialog();
TDialog *CreateLoginDialog(void (*OpenURL)(const char *URL));
TDialog *CreateCharacterListDialog(int Timeout);
TDialog *CreateTextDialog(const int *ObjectData, const char *Author, const char *Text);
TDialog *CreateEditListDialog(int *HouseData, const char *Text);
TDialog *CreateOutfitDialog(int *Data, const char *Names); // Names: 8.00's (Patella-Plus), else nullptr
TDialog *CreateQuestLogDialog(int SelectedQuest);          // Patella-Plus: 8.00
TDialog *CreateQuestLineDialog(int QuestID);               // Patella-Plus: 8.00
TDialog *CreateDeathDialog();                              // Patella-Plus: 8.00
TDialog *CreateBugReportDialog();
TDialog *CreateNewChannelDialog(int NumberOfChannels, int *ChannelIDs, const char (*ChannelNames)[30]); // NOLINT(modernize-avoid-c-arrays): the names as Communication.cpp allocates them, 30 bytes each
TDialog *CreateInviteDialog();
TDialog *CreateExcludeDialog();
TDialog *CreateIgnoreListDialog();
TDialog *CreateReportDialog();
TDialog *CreateAddBuddyDialog();
TDialog *CreateEditBuddyDialog(int CharacterID);
TDialog *CreateHelpDialog(void (*OpenURL)(const char *URL));
TDialog *CreateHintsDialog();
TDialog *CreateRuleViolationDialog(const char *Name, TTalkLine *Statement);
TDialog *CreateEditMarkDialog(TCoordinate *Coordinate, TMark *Mark);
TDialog *CreateOptionsDialog();
TDialog *CreateGeneralOptionsDialog(void (*OpenURL)(const char *URL));
TDialog *CreateGraphicsOptionsDialog(void (*OpenURL)(const char *URL), void (*SetDisplayMode)(int Mode),
	TWindow *Parent);
TDialog *CreateAdvancedGraphicsDialog(void (*OpenURL)(const char *URL), TComponent *Receiver);
TDialog *CreateConsoleOptionsDialog(void (*OpenURL)(const char *URL));
TDialog *CreateNetworkOptionsDialog(void (*OpenURL)(const char *URL));
TDialog *CreateHotkeyDialog(int ObjectType = 0, int ObjectData = 0);
TDialog *CreateModsDialog(); // Patella-Plus
// Patella-Plus: 8.60's tutorial hint (1 to TUTORIALHINTS, Help.h).
TDialog *CreateTutorialHintDialog(int Hint);
// Patella-Plus: 8.60's "Report Rule Violation" wizard (Tibia.exe 8.60 FUN_004a3cf0, message 0x40): step 1 to 4 of the
// kept report; NULL, with a message, while the last report sent waits for its answer (ten minutes at most).
TDialog *CreateReportOffenceDialog(int Step);
// Patella-Plus: 8.60's "Report Offence" of a context menu (Tibia.exe 8.60 FUN_0044e960 and others, case 0x2729): a new
// report for a character (BotAllowed: the bot/macro report too, as for creatures on the map or the battle list), for a
// statement in the console (Statement, the name its speaker) or for nobody (Name NULL), and its wizard's first step
// (MESSAGE_REPORT_OFFENCE_DIALOG).
void OpenReportOffence(const char *Name, bool BotAllowed, const TTalkLine *Statement);

// --- The frame ------------------------------------------------------------------

// The frame of every dialog: a caption over a separator, the body Dialog
// and up to three buttons in the bottom right corner (Cancel, OK, the extra
// button, from the right). Return sends OkCallback while there is an OK
// button with a callback, Escape sends CancelCallback; every other key goes
// to the body. The caption line drags the dialog inside the game window.
class TDialog : public TWindow {
public:
	TDialog(const char *_Caption, TComponent *_Dialog);
	int GetMinimumWidth() override { return SkinProperties().Dialog.MinimumWidth; }
	int GetMinimumHeight() override { return SkinProperties().Dialog.MinimumHeight; }
	void Arrange() override;
	bool MouseMove(int x, int y) override;
	bool LeftButtonDown(int x, int y, int Flags) override;
	bool LeftButtonUp(int x, int y, int Flags) override;
	void KeyPress(int Key) override;
	void HandleEvent(int Event) override;
	// A NULL text removes the button. The OK button's callback NoCallback
	// becomes (this, 1) for Return; the buttons themselves keep the callback
	// given.
	void SetOkButton(const char *Text, TCallback Callback);
	void SetCancelButton(const char *Text, TCallback Callback);
	void SetExtraButton(const char *Text, TCallback Callback);

	TComponent *Dialog; // the body (a window or a label)
	TTextButton *OkButton;
	TTextButton *CancelButton;
	TTextButton *ExtraButton;
	TLabel *CaptionLabel;
	TSeparator *Separator;
	bool Dragging;
	int DragX; // where the drag started
	int DragY;
	TFixedString<100> Caption;
	TCallback OkCallback;     // Return
	TCallback CancelCallback; // Escape
};

// --- Question labels -------------------------------------------------------------

// A question whose keys answer it: Return, y and Y send YesCallback,
// Escape, n and N send NoAnswerCallback.
class TQuestionLabel final : public TLabel {
public:
	TQuestionLabel(TFont &_Font, const char *_Text, TCallback _YesCallback, TCallback _NoAnswerCallback)
		: TLabel(_Font, _Text)
	{
		YesCallback = _YesCallback;
		NoAnswerCallback = _NoAnswerCallback;
	}
	void KeyPress(int Key) override;

	TCallback YesCallback;
	TCallback NoAnswerCallback;
};

// The logout question: Return, l and L send LogoutCallback and close the
// dialog, e and E send ExitCallback, Escape, c and C close it.
class TLogoutLabel final : public TLabel {
public:
	TLogoutLabel(TFont &_Font, const char *_Text, TCallback _LogoutCallback, TCallback _ExitCallback)
		: TLabel(_Font, _Text)
	{
		LogoutCallback = _LogoutCallback;
		ExitCallback = _ExitCallback;
	}
	void KeyPress(int Key) override;

	TCallback LogoutCallback;
	TCallback ExitCallback;
};

// A message to wait on: the "Connecting" dialogs. Event 31 is its
// timer, 29 the Abort button; both close the dialog (an Abort first
// clears the message queue when ClearOnAbort is set). With
// CloseOnMessage, the next queued message closes it.
class TWaitLabel final : public TLabel {
public:
	TWaitLabel(const TWaitLabel &) = delete;
	TWaitLabel &operator=(const TWaitLabel &) = delete;
	TWaitLabel(const char *_Text, bool _CloseOnMessage, bool _ClearOnAbort)
		: TLabel(SkinProperties().Dialog.TextFont, _Text)
	{
		ClearOnAbort = _ClearOnAbort;
		Timer = nullptr;
		CloseOnMessage = _CloseOnMessage;
	}
	~TWaitLabel() override { Timer.reset(); }
	void Draw(int Surface, int x, int y) override;
	void HandleEvent(int Event) override;
	virtual void SetTimer(int Time, TCallback Callback);

	std::unique_ptr<TTimer> Timer;
	bool CloseOnMessage;
	bool ClearOnAbort;
};

// --- Connecting -----------------------------------------------------------------

// The reconnect countdown: a text, a progress bar and the time left. When
// the timer runs out it connects again.
class TReconnectWindow final : public TWindow {
public:
	TReconnectWindow(const TReconnectWindow &) = delete;
	TReconnectWindow &operator=(const TReconnectWindow &) = delete;
	TReconnectWindow(const char *Text, int timeout);
	~TReconnectWindow() override { Timer.reset(); }
	void Draw(int Surface, int x, int y) override;
	void HandleEvent(int Event) override;
	// Time in tenths of a second.
	void SetTime(int Time);

	int Timeout;                   // tenths of a second
	TFixedString<512> Text;        // the time left
	std::unique_ptr<TTimer> Timer; // event 31
	TProgressBar *ProgressBar;
	TLabel *TimeLabel;
};

// --- Login and character list ------------------------------------------------

// "Enter Game": account number (8.60: name) and password, both shown as stars, and a
// link to the account creation. Patella-Plus: above them the client version
// (a drop-down list of the versions whose data files are there; a choice
// reads them at once) and the server as host:port, each gone when a
// developer forced it (BuildConfig.h).
class TLoginDialog final : public TWindow {
public:
	TLoginDialog(const TLoginDialog &) = delete;
	TLoginDialog &operator=(const TLoginDialog &) = delete;
	TLoginDialog(void (*OpenURL)(const char *URL));
	~TLoginDialog() override { FocusGroup.reset(); }
	void KeyPress(int Key) override;
	void HandleEvent(int Event) override;

	TPasswordEditLine *Account; // Patella-Plus: room for 8.60's name (30), MaxLength 8 for 7.72's and 8.00's number
	TPasswordEditLine *Password;
	TLabel *AccountLabel;      // Patella-Plus: "Account number:" or 8.60's "Account name:"
	TCheckBox *Remember;       // Patella-Plus, not in the original
	TDropDown *VersionList;    // Patella-Plus, not in the original; nullptr: forced
	TEditLine *Server;         // Patella-Plus, not in the original: host:port; nullptr: both forced
	std::vector<int> Versions; // Patella-Plus: VersionList's entries, the versions with their data files
	std::unique_ptr<TFocusGroup> FocusGroup;

private:
	bool ShowAccount(); // Patella-Plus: the account row and the saved login of the client's version
};

// "Select Character": the account's characters and its premium state. With a
// timeout the selection is confirmed when the timer runs out; every key and
// click starts it again.
class TCharacterListDialog final : public TWindow {
public:
	TCharacterListDialog(const TCharacterListDialog &) = delete;
	TCharacterListDialog &operator=(const TCharacterListDialog &) = delete;
	TCharacterListDialog();
	~TCharacterListDialog() override
	{
		Timer.reset();
		Timer = nullptr;
	}
	bool LeftButtonDown(int x, int y, int Flags) override;
	bool RightButtonUp(int x, int y, int Flags) override;
	bool MouseWheel(int x, int y, int Code) override;
	void KeyPress(int Key) override;
	void HandleEvent(int Event) override;
	void PositionChanged() override;
	virtual void SetTimeout(int seconds);

	TListBox *ListBox;
	std::unique_ptr<TTimer> Timer; // event 31
	int Seconds;
};

// --- Moving objects -------------------------------------------------------------

// "Move Objects": the number of a dragged pile to move, chosen with a scroll
// bar or typed.
class TMoveObjectsDialog final : public TWindow {
public:
	TMoveObjectsDialog();
	void Draw(int Surface, int x, int y) override;
	void KeyPress(int Key) override;
	void HandleEvent(int Event) override;

	TObject DraggedObject;
	int SourceIndex; // GetDragObject's Index
	int SourceX;
	int SourceY;
	int SourceZ;
	int DestinationX;
	int DestinationY;
	int DestinationZ;
	THorizontalScrollBar *ScrollBar;
	int LastDigit; // the digit typed before
};

// --- Outfit -------------------------------------------------------------------

// "Select Outfit": the outfit in a frame, a Next button, the four parts
// (head, body, legs, feet) as a radio group and the 133 colours as another.
// Data holds the outfit, its four colours and the first and last outfit the
// player may choose.
class TOutfitDialog final : public TWindow {
public:
	TOutfitDialog(const TOutfitDialog &) = delete;
	TOutfitDialog &operator=(const TOutfitDialog &) = delete;
	TOutfitDialog(const int *Data, const char *Names);
	void Draw(int Surface, int x, int y) override;
	~TOutfitDialog() override
	{
		ColorGroup.reset();
		PartGroup.reset();
	}
	void HandleEvent(int Event) override;

	TOutfitIcon *OutfitIcon;
	std::array<TTextButton *, 4> PartButtons; // events 1000-1003
	std::unique_ptr<TRadioButtonGroup> PartGroup;
	std::array<TColorButton *, 133> ColorButtons; // events 2000-2132
	std::unique_ptr<TRadioButtonGroup> ColorGroup;
	std::array<int, 4> Colors;
	int Outfit;
	int FirstOutfit;
	int LastOutfit;
	int Part; // the part whose colour the buttons show
	// Patella-Plus: 8.00's list of outfits (empty for 7.72's range), the one shown, its name and addon boxes.
	std::vector<int> ListTypes;
	std::vector<int> ListAddons; // the addons each may wear
	std::vector<std::string> ListNames;
	int ListIndex{};
	TLabel *NameLabel{};
	std::array<TCheckBox *, 3> AddonBoxes{};
	void BuildListLayout(int Addons);
	void ShowListOutfit(int Addons);
	[[nodiscard]] int GetAddons() const;
};

// Patella-Plus, not in the original: 8.00's quest log (Tibia.exe 8.00 FUN_0048b130), the kept quests (Communication's
// QuestLog) with whether each is completed, again whenever they change; Show asks for the missions of the one selected
// and opens them.
class TQuestLogDialog final : public TWindow {
public:
	explicit TQuestLogDialog(int _SelectedQuest);
	void Draw(int Surface, int x, int y) override;
	void HandleEvent(int Event) override;
	void Fill();

	TListBox *ListBox;
	int SelectedQuest; // the quest's ID, -1 none
	int ShownChanges;
};

// Patella-Plus, not in the original: the missions of one of 8.00's quest lines (Tibia.exe 8.00 FUN_0048b3a0), the
// description of the one selected; Close goes back to the quest log.
class TQuestLineDialog final : public TWindow {
public:
	explicit TQuestLineDialog(int _QuestID);
	void Draw(int Surface, int x, int y) override;
	void HandleEvent(int Event) override;
	void Fill();

	int QuestID;
	TLabel *NameLabel;
	TListBox *ListBox;
	TEditText *Description;
	int ShownChanges;
};

// Patella-Plus, not in the original: 8.00's "You are dead". Ok logs the character in again, Cancel leaves the game.
class TDeathDialog final : public TWindow {
public:
	TDeathDialog();
	void HandleEvent(int Event) override;
};

// --- Texts --------------------------------------------------------------------

// "Show Text" and "Edit Text": the text of a readable or writable object,
// with its icon and a line about who wrote it. The text can be edited when
// the object is writable, or writable once and still empty.
class TTextDialog final : public TWindow {
public:
	TTextDialog(int MaximumLength, const char *Text, uint32 _ObjectNumber, TObject _Obj,
		const char *Description);
	void KeyPress(int Key) override { EditText->KeyPress(Key); }
	void HandleEvent(int Event) override;

	uint32 ObjectNumber; // the server's number for SendEditText
	TObject Obj;
	TObjectIcon *ObjectIcon;
	TEditText *EditText;
};

// "Edit List": a house list, one name per line.
class TEditListDialog final : public TWindow {
public:
	TEditListDialog(int MaxLength, const char *Text, int _Type, uint32 _Identifier,
		const char *Description);
	void Arrange() override;
	void KeyPress(int Key) override { EditText->KeyPress(Key); }
	void HandleEvent(int Event) override;

	int Type; // for SendEditHouseText
	uint32 Identifier;
	TEditText *EditText;
};

// --- Ignore list --------------------------------------------------------------

// A name of the ignore or white list with its permanent flag (31 bytes).
struct TIgnoreEntry {
	// Inline: the vector's constructor and operator() clear every new entry
	// (and init) this way.
	TIgnoreEntry()
	{
		Name[0] = 0;
		Permanent = false;
	}
	// strcpy(Name, Text) as the original wrote it: the text and its NUL within the entry's 31 bytes. A name of 30
	// characters, the most the lists' edit line takes, is kept whole, and its NUL lands in Permanent, which every
	// caller sets next (Name.Assign would keep 29 characters).
	void AssignName(const char *Text) noexcept
	{
		TStringBuffer(reinterpret_cast<char *>(this), sizeof(TIgnoreEntry)).Assign(Text);
	}
	// The name as a C string, at most its 30 characters: one of 30 has no NUL of its own (its 31st byte is Permanent).
	// Tibia.exe read on past it, so with Permanent set the rebuilt list's line had the byte 1 and the next entry's name
	// after it.
	[[nodiscard]] TFixedString<31> NameText() const noexcept
	{
		TFixedString<31> Text;
		Text.Assign(Name.View());
		return Text;
	}

	TFixedString<30> Name;
	bool Permanent;
};
// AssignName writes through the entry's bytes: the name first, Permanent right after it, and nothing else.
static_assert(sizeof(TIgnoreEntry) == 0x1f && offsetof(TIgnoreEntry, Name) == 0 && offsetof(TIgnoreEntry, Permanent) == 0x1e,
	"TIgnoreEntry's layout");

// "Edit Ignore List and White List": both lists as editable font list boxes
// (permanent entries in their own colour), the Add and Delete buttons and the
// global settings. The entries are kept in two vectors next to the lists; OK
// (602) writes everything back to Talk.cpp.
class TIgnoreListDialog final : public TWindow {
public:
	TIgnoreListDialog();
	void Arrange() override;
	bool LeftButtonUp(int x, int y, int Flags) override;
	void KeyPress(int Key) override;
	void HandleEvent(int Event) override;

	TCheckBox *IgnoreListCheckBox;   // "Activate Ignore List"
	TFontListBox *IgnoreList;        // event 11
	TTextButton *AddIgnoreButton;    // event 709
	TTextButton *DeleteIgnoreButton; // event 710
	TCheckBox *IgnorePermanently;
	TCheckBox *IgnoreYelling;
	TCheckBox *IgnorePrivate;
	TCheckBox *WhiteListCheckBox;   // "Activate White List"
	TFontListBox *WhiteList;        // event 11
	TTextButton *AddWhiteButton;    // event 712
	TTextButton *DeleteWhiteButton; // event 713
	TCheckBox *AllowPermanently;
	TCheckBox *AllowBuddies; // "Allow VIPs to message you"
	TIndexedVector<TIgnoreEntry> IgnoreEntries;
	TIndexedVector<TIgnoreEntry> WhiteEntries;
};

// The qsort order of the names (an inline function: its address is
// taken).
inline int CompareNames(const void *Name1, const void *Name2)
{
	return MsvcStricmp(*static_cast<const char *const *>(Name1), *static_cast<const char *const *>(Name2));
}

// --- Bug report and channels ----------------------------------------------------

// "Reporting": a bug report.
class TBugReportDialog final : public TWindow {
public:
	TBugReportDialog();
	void KeyPress(int Key) override { EditText->KeyPress(Key); }
	void HandleEvent(int Event) override;

	TEditText *EditText;
};

// The channel ID of the offer that opens an own private channel, and the premium days of a gratis premium account.
// Enumerators for the reason in GUI.h.
enum : int { // NOLINT(cppcoreguidelines-use-enum-class): int constants
	CHANNEL_NEW_PRIVATE = 0xffff,
	PREMIUM_DAYS_GRATIS = 0xffff,
};

// "New Channel": the channels the server offers (ID 0xffff opens an own
// private channel) and a name for a private conversation.
class TNewChannelDialog final : public TWindow {
public:
	TNewChannelDialog(const TNewChannelDialog &) = delete;
	TNewChannelDialog &operator=(const TNewChannelDialog &) = delete;
	TNewChannelDialog(int _NumberOfChannels, const int *_ChannelIDs, const char (*ChannelNames)[30]); // NOLINT(modernize-avoid-c-arrays): as CreateNewChannelDialog
	~TNewChannelDialog() override { ChannelIDs.reset(); }
	void KeyPress(int Key) override;
	void HandleEvent(int Event) override;

	TListBox *ListBox; // double click 301
	TEditLine *NameEdit;
	int NumberOfChannels;
	std::unique_ptr<int[]> ChannelIDs;
};

// "Invite player to private chat channel" and "Exclude player from private
// chat channel".
class TPrivateChannelDialog final : public TWindow {
public:
	TPrivateChannelDialog(bool _Exclude);
	void KeyPress(int Key) override;
	void HandleEvent(int Event) override;

	bool Exclude;
	TEditLine *NameEdit;
};

// "Report Rule Violation": a player's request to the gamemasters, one
// sentence.
class TReportDialog final : public TWindow {
public:
	TReportDialog();
	void KeyPress(int Key) override;
	void HandleEvent(int Event) override;

	TEditLine *TextEdit;
};

// --- VIP list -----------------------------------------------------------------

// "Add to VIP list".
class TAddBuddyDialog final : public TWindow {
public:
	TAddBuddyDialog();
	void KeyPress(int Key) override;
	void HandleEvent(int Event) override;

	TEditLine *NameEdit;
};

// "Change player in VIP list": the icon, the description and the login
// notification of a VIP.
class TEditBuddyDialog final : public TWindow {
public:
	TEditBuddyDialog(const TEditBuddyDialog &) = delete;
	TEditBuddyDialog &operator=(const TEditBuddyDialog &) = delete;
	TEditBuddyDialog(int _CharacterID);
	~TEditBuddyDialog() override { IconGroup.reset(); }
	void KeyPress(int Key) override { Description->KeyPress(Key); }
	void HandleEvent(int Event) override;

	int CharacterID;
	std::unique_ptr<TRadioButtonGroup> IconGroup;
	TCheckBox *Notify;
	TEditText *Description;
	std::array<TIconButton *, 11> IconButtons;
};

// --- Help and hints -------------------------------------------------------------

// "Help": six buttons with their texts.
class THelpDialog final : public TWindow {
public:
	THelpDialog(void (*_OpenURL)(const char *URL));
	void KeyPress(int Key) override;
	void HandleEvent(int Event) override;

	void (*OpenURL)(const char *URL);
};

// "Hints for Tibia": the hints shown so far.
class THintsDialog final : public TWindow {
public:
	THintsDialog();
	void KeyPress(int Key) override;
	void HandleEvent(int Event) override;

	TListBox *ListBox; // double click 1
};

// "Tutorial Hint" (Patella-Plus: 8.60's, Tibia.exe 8.60 FUN_004a3ac0 and FUN_00495ee0): the hint's formatted text.
// Close puts the text, without its tokens, into the console and starts its highlight (FUN_00496310).
class TTutorialHintDialog final : public TWindow {
public:
	TTutorialHintDialog(int _Hint);
	void HandleEvent(int Event) override;

	int Hint;
};

// --- Report Offence (Patella-Plus: 8.60's) ---------------------------------------

// The report the wizard builds (Tibia.exe 8.60 FUN_0051ce50, FUN_0051d920, FUN_0051cea0, kept in DAT_0079ce00), and
// the kind chosen in step 1 with its reason and texts (FUN_0051da40: a new kind starts them anew).
struct TReportOffence {
	TFixedString<30> Name{};
	bool NameEditable{true}; // no character was given
	TFixedString<256> Statement{};
	uint32 StatementID{};
	bool BotAllowed{};
	int Type{-1};   // 0 character name, 1 statement, 2 bot/macro; -1 none chosen
	int Reason{-1}; // the line of the kind's reason list
	TFixedString<301> Comment{};
	TFixedString<301> Translation{};
};

// Step 1 (FUN_0049c660): what is reported, one button per kind the report allows.
class TReportOffenceStep1 final : public TWindow {
public:
	TReportOffenceStep1(TReportOffence *_Report);
	void Draw(int Surface, int x, int y) override;
	void KeyPress(int Key) override;
	void HandleEvent(int Event) override;

	TReportOffence *Report;
	TEditLine *NameEdit{};
	TLabel *NameHint{};     // "%d characters left" or "Please enter a name." (FUN_00496730)
	int NameHintLength{-1}; // the name's length NameHint shows
};

// Step 2 (FUN_0049d220): the reason, with its explanation below.
class TReportOffenceStep2 final : public TWindow {
public:
	TReportOffenceStep2(TReportOffence *_Report);
	void KeyPress(int Key) override;
	void HandleEvent(int Event) override;
	void ShowReason();

	TReportOffence *Report;
	TListBox *ReasonList;
	TEditText *Explanation;
	TLabel *Warning; // "Please select a reason." (FUN_00496c00)
};

// Step 3 (FUN_0049d8c0): the statement, the translation and the comment.
class TReportOffenceStep3 final : public TWindow {
public:
	TReportOffenceStep3(const TReportOffenceStep3 &) = delete;
	TReportOffenceStep3 &operator=(const TReportOffenceStep3 &) = delete;
	TReportOffenceStep3(TReportOffence *_Report);
	~TReportOffenceStep3() override { FocusGroup.reset(); }
	void Draw(int Surface, int x, int y) override;
	void KeyPress(int Key) override;
	void HandleEvent(int Event) override;
	void Keep();

	TReportOffence *Report;
	std::unique_ptr<TFocusGroup> FocusGroup;
	TEditText *TranslationEdit{};
	TEditText *CommentEdit{};
	TLabel *TranslationHint{};
	TLabel *CommentHint{};         // "%d characters left" or "Please enter a comment." (FUN_00497050)
	int TranslationHintLength{-1}; // the lengths the hints show
	int CommentHintLength{-1};
};

// Step 4 (FUN_00497480, events FUN_00498070): everything once more, Send sends it.
class TReportOffenceStep4 final : public TWindow {
public:
	TReportOffenceStep4(TReportOffence *_Report);
	void HandleEvent(int Event) override;

	TReportOffence *Report;
};

// --- Rule violations (gamemasters) ----------------------------------------------

// "Rule Violation": a gamemaster's report of a player, optionally about a
// statement: the reasons are the rights the player has (Reasons maps the
// list's lines to them), the actions those the selected reason allows.
class TRuleViolationDialog final : public TWindow {
public:
	TRuleViolationDialog(const TRuleViolationDialog &) = delete;
	TRuleViolationDialog &operator=(const TRuleViolationDialog &) = delete;
	TRuleViolationDialog(const char *Name, TTalkLine *Statement);
	~TRuleViolationDialog() override { FocusGroup.reset(); }
	void KeyPress(int Key) override;
	void HandleEvent(int Event) override;
	void UpdateActions();
	int GetReason();
	[[nodiscard]] int GetAction() const;

	std::unique_ptr<TFocusGroup> FocusGroup;
	TEditLine *NameEdit;
	TListBox *ReasonList; // event 21
	TListBox *ActionList;
	TEditLine *CommentEdit;
	TEditLine *StatementEdit;
	TCheckBox *IPBanishment;
	uint32 StatementID;
	std::array<int, 50> Reasons; // the right of each reason line, -1 after the last
};

// --- Automap marks ---------------------------------------------------------------

// "Edit Mark": the text and the symbol of an automap mark. It takes the
// coordinate and the mark (if any) and deletes them.
class TEditMarkDialog final : public TWindow {
public:
	TEditMarkDialog(const TEditMarkDialog &) = delete;
	TEditMarkDialog &operator=(const TEditMarkDialog &) = delete;
	TEditMarkDialog(TCoordinate *_Coordinate, TMark *_Mark);
	~TEditMarkDialog() override { TypeGroup.reset(); }
	void KeyPress(int Key) override;
	void HandleEvent(int Event) override;

	TCoordinate Coordinate;
	TMark Mark;
	TEditLine *TextEdit;
	std::unique_ptr<TRadioButtonGroup> TypeGroup;
	std::array<TIconButton *, 20> TypeButtons{}; // Patella-Plus: 8.60's 20, 14 in the others (AutomapMarkTypes)
};

// --- Options -----------------------------------------------------------------------

// "Options": buttons that open the option dialogs (each reopens this one
// when it closes) and the message of the day.
class TOptionsDialog final : public TWindow {
public:
	TOptionsDialog();
	void KeyPress(int Key) override;
	void HandleEvent(int Event) override;
};

// "General Options". Patella-Plus: in this dialog and the other options dialogs, the login dialog's Remember too, the
// check box of an option a developer forced (BuildConfig.h) is nullptr.
class TGeneralOptionsDialog final : public TWindow {
public:
	TGeneralOptionsDialog(void (*_OpenURL)(const char *URL));
	void HandleEvent(int Event) override;

	TCheckBox *TextualEffects;
	TCheckBox *CreatureNames;
	TCheckBox *ShowHints;
	TCheckBox *ClassicControl;
	TCheckBox *AutoChaseOff;
	void (*OpenURL)(const char *URL); // the Help button (701)
	TCheckBox *DragFullStacks;        // Patella-Plus, not in the original
	TCheckBox *HeldKeyWalking;        // Patella-Plus, not in the original
	TCheckBox *FloatingWindows;       // Patella-Plus, not in the original
};

// "Graphics Options": fullscreen and its resolution; Advanced (407)
// opens the advanced options.
class TGraphicsOptionsDialog final : public TWindow {
public:
	TGraphicsOptionsDialog(const TGraphicsOptionsDialog &) = delete;
	TGraphicsOptionsDialog &operator=(const TGraphicsOptionsDialog &) = delete;
	TGraphicsOptionsDialog(void (*_OpenURL)(const char *URL), void (*_SetDisplayMode)(int Mode),
		TWindow *_Parent);
	~TGraphicsOptionsDialog() override { Modes.reset(); }
	void KeyPress(int Key) override;
	void HandleEvent(int Event) override;

	TCheckBox *Fullscreen;
	TListBox *ResolutionList;
	int NumberOfModes;
	std::unique_ptr<TFullscreenMode[]> Modes; // the surface's list
	void (*SetDisplayMode)(int Mode);         // 1 windowed, 2 fullscreen
	TWindow *Parent;                          // passed on to the advanced options
	TTextButton *AdvancedButton;
	void (*OpenURL)(const char *URL);
};

// "Advanced Graphics Options": light, stretching, the mouse pointer, the
// frame rate limit and the graphics device. The device buttons send 800-802
// to Receiver (the main window).
class TAdvancedGraphicsDialog final : public TWindow {
public:
	TAdvancedGraphicsDialog(const TAdvancedGraphicsDialog &) = delete;
	TAdvancedGraphicsDialog &operator=(const TAdvancedGraphicsDialog &) = delete;
	TAdvancedGraphicsDialog(void (*_OpenURL)(const char *URL), TComponent *_Receiver);
	~TAdvancedGraphicsDialog() override { DeviceGroup.reset(); }
	void Draw(int Surface, int x, int y) override;
	void HandleEvent(int Event) override;

	TComponent *Receiver;
	TCheckBox *LightEffects;
	TCheckBox *NoStretching;
	TCheckBox *Antialiasing; // Patella-Plus, not in the original
	int RowPitch;            // Patella-Plus: how far the frame rate's bar and texts move down (Anti-aliasing's row, less the hidden rows)
	TCheckBox *WindowsMousepointer;
	THorizontalScrollBar *Framerate;      // 10-201 (201 is no limit), event 30
	THorizontalScrollBar *AmbientLight{}; // Patella-Plus: 8.00's, 0-128
	int AmbientShift{};                   // Patella-Plus: how far 8.00's ambient light moves the rows down
	void (*OpenURL)(const char *URL);
	TTextButton *AutomaticButton;
	TTextButton *GpuButton;
	TTextButton *CpuButton;
	std::unique_ptr<TRadioButtonGroup> DeviceGroup;
	// The three buttons choose the graphics device ("Automatic", "GPU", "CPU", in the places of the original's
	// DirectX 5, DirectX 9 and OpenGL buttons), and the line above them names the device in use.
	void ShowDevice();                 // the selected button and the device's name
	TLabel *DeviceLabel;               // the line above the buttons (the original's "Select graphics engine:")
	TFixedString<128> DeviceLabelName; // the device the line names
};

// "Console Options".
class TConsoleOptionsDialog final : public TWindow {
public:
	TConsoleOptionsDialog(void (*_OpenURL)(const char *URL));
	void HandleEvent(int Event) override;

	TCheckBox *InfoMessages;
	TCheckBox *EventMessages;
	TCheckBox *StatusMessages;
	TCheckBox *TimeStamps;
	TCheckBox *LevelsInConsole{}; // Patella-Plus: 8.00's
	TCheckBox *PrivateMessages;
	void (*OpenURL)(const char *URL);
};

// "Network Options".
class TNetworkOptionsDialog final : public TWindow {
public:
	TNetworkOptionsDialog(void (*_OpenURL)(const char *URL));
	void HandleEvent(int Event) override;

	TCheckBox *TestServerLogin;
	void (*OpenURL)(const char *URL);
};

// "Hotkey Options": the texts of the 36 hotkeys (F1-F12 with Shift and
// Control), edited one at a time.
class THotkeyDialog final : public TWindow {
public:
	THotkeyDialog(const THotkeyDialog &) = delete;
	THotkeyDialog &operator=(const THotkeyDialog &) = delete;
	THotkeyDialog(int ObjectType, int ObjectData);
	~THotkeyDialog() override { UseGroup.reset(); }
	bool LeftButtonUp(int x, int y, int Flags) override;
	void KeyPress(int Key) override;
	void HandleEvent(int Event) override;
	void UpdateLine(int Number);

	std::array<TFixedString<256>, HOTKEYS> Texts;
	std::array<bool, HOTKEYS> AutoSend;
	TFontListBox *ListBox; // event 11
	TEditLine *TextEdit;
	TCheckBox *AutoSendCheckBox;
	int Selected; // -1 for none
	// Patella-Plus: 8.00's object hotkeys (Tibia.exe 8.00 FUN_0048ba30): each hotkey's object (type, data, use mode),
	// the object shown, Select Object and Clear Object, and the three ways to use it (events 34-38). Null for 7.72.
	std::array<std::array<int, 3>, HOTKEYS> Objects{};
	TObjectIcon *ObjectIcon{};
	TTextButton *SelectButton{};
	TTextButton *ClearButton{};
	std::array<TTextButton *, 3> UseButtons{}; // yourself, target, crosshairs
	std::unique_ptr<TRadioButtonGroup> UseGroup;
	void ShowSelected(); // the selected hotkey's text, check box, object and use buttons
};

// The mods of the page. Remarks, the client's words about a mod, stand in a column of their own that no name reaches: a
// stranger's name can hold any sentence.
class TModList final : public TListBox {
public:
	explicit TModList(TCallback InSelectCallback);
	void Draw(int Surface, int x, int y) override;
	void MouseHover(int x, int y) override;
	void SetMods(const std::vector<patella::mods::TModInfo> &Infos);

private:
	struct TRow {
		std::string Name, Remark, CutRemark; // the first two in full, for the tooltips
	};
	std::vector<TRow> Rows; // LineText has the names, cut
};

// Patella-Plus, not in the original: "Mods": the client's modules, the mods in the folder and what the selected one may do,
// to switch it on and off. What is done here applies at once, and the page follows the mods, which run on behind it.
class TModsDialog final : public TWindow {
public:
	TModsDialog(const TModsDialog &) = delete;
	TModsDialog &operator=(const TModsDialog &) = delete;
	TModsDialog();
	~TModsDialog() override;
	void Draw(int Surface, int x, int y) override;
	bool LeftButtonUp(int x, int y, int Flags) override;
	void KeyPress(int Key) override;
	void HandleEvent(int Event) override;

private:
	enum : int { ROW_NAME,
		ROW_VERSION,
		ROW_AUTHOR,
		ROW_RIGHTS,
		ROW_STATE,
		ROW_KEYS,
		ROWS };

	void Read();
	void ShowList();
	void ShowSelected();
	void SetRow(int Row, const std::string &Text);
	void ShowBoxes(bool Shown);
	void ShowWindowsButton(bool Shown);
	void ShowRestoreButton(bool Shown);
	void ChooseModule(int Event, const patella::mods::TModInfo &Module);
	[[nodiscard]] const patella::mods::TModInfo *GetSelected() const;
	[[nodiscard]] bool HasNoMods() const;
	[[nodiscard]] bool IsAsked(const patella::mods::TModInfo &Mod) const;
	[[nodiscard]] bool CanAgree() const;

	std::vector<patella::mods::TModInfo> Infos; // as ListBox shows them
	std::string SelectedId, SelectedName;       // the selection, wherever its line goes; both empty for none
	std::vector<std::string> AskedFor;          // the permissions the player is asked for: the next click agrees
	bool AskedOn = false;                       // whether the mod was on then, which tells the button that asks
	std::optional<int> AgreeFrom;               // GetMilliseconds() time, once the question was drawn
	int NextRead;                               // GetMilliseconds() time
	TModList *ListBox;                          // event 11
	std::array<TLabel *, ROWS> Names{};         // the client's words, "State:"
	std::array<TLabel *, ROW_STATE> Values{};   // the rows below have a box
	TLabel *EmptyLabel;                         // where to put mods, while there are none and nothing is selected
	TListBox *StateBox, *KeyBox;                // no children of the page while EmptyLabel says something
	TTextButton *TurnButton;                    // "Turn on", "Agree and turn on" or "Turn off"
	TTextButton *ReloadButton;                  // or the way to a running mod's new version
	TTextButton *WindowsButton;                 // "Show windows", right of the state; a child only while the mod has closed ones
	TTextButton *RestoreButton;                 // right of the keys; a child only while a module is selected
	TCheckBox *Developer;                       // nullptr: forced
};
// NOLINTEND(cppcoreguidelines-pro-type-vararg)

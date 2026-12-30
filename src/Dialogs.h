// Dialogs.h: the dialogs of the client.
//
// Every creator returns the new modal window (Control.cpp's ProcessEvents).
// Patella-Plus: a module shows the dialogs (DialogModels.h). The login, the
// character list and the page of the mods are a TDialog (the frame: caption,
// separator, the OK, Cancel and extra buttons, dragging) around a body
// window that builds the controls and handles its keys and events; a body
// closes the dialog with SetActionState(0), which makes ProcessEvents delete
// the modal window.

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
TWindow *CreateMessageDialog(const char *Caption, const char *Text);
TWindow *CreateFormattedMessageDialog(const char *Caption, const char *Text);
TWindow *CreateConnectingDialog(const char *Caption, const char *Text, TComponent *Receiver);
TWindow *CreateWaitDialog(const char *Caption, const char *Text, int Timeout);
TWindow *CreateReconnectDialog(const char *Caption, const char *Text, int timeout);
TWindow *CreateQuestionDialog(const char *Caption, const char *Text, TComponent *Receiver, int YesEvent,
	int NoEvent);
TWindow *CreateLogoutDialog(const char *Caption, const char *Text, TComponent *Receiver);
TWindow *CreateInfoDialog(void (*OpenURL)(const char *URL));
TWindow *CreateMoveObjectsDialog();
TDialog *CreateLoginDialog(void (*OpenURL)(const char *URL));
TDialog *CreateCharacterListDialog(int Timeout);
TWindow *CreateTextDialog(const int *ObjectData, const char *Author, const char *Text);
TWindow *CreateEditListDialog(int *HouseData, const char *Text);
TWindow *CreateOutfitDialog(int *Data, const char *Names); // Names: 8.00's (Patella-Plus), else nullptr
TWindow *CreateQuestLogDialog(int SelectedQuest);          // Patella-Plus: 8.00
TWindow *CreateQuestLineDialog(int QuestID);               // Patella-Plus: 8.00
TWindow *CreateDeathDialog();                              // Patella-Plus: 8.00
TWindow *CreateBugReportDialog();
TWindow *CreateNewChannelDialog(int NumberOfChannels, int *ChannelIDs, const char (*ChannelNames)[30]); // NOLINT(modernize-avoid-c-arrays): the names as Communication.cpp allocates them, 30 bytes each
TWindow *CreateInviteDialog();
TWindow *CreateExcludeDialog();
TWindow *CreateIgnoreListDialog();
TWindow *CreateReportDialog();
TWindow *CreateAddBuddyDialog();
TWindow *CreateEditBuddyDialog(int CharacterID);
TWindow *CreateHelpDialog(void (*OpenURL)(const char *URL));
TWindow *CreateHintsDialog();
TWindow *CreateRuleViolationDialog(const char *Name, TTalkLine *Statement);
TWindow *CreateEditMarkDialog(TCoordinate *Coordinate, TMark *Mark);
TWindow *CreateOptionsDialog();
TWindow *CreateGeneralOptionsDialog(void (*OpenURL)(const char *URL));
TWindow *CreateGraphicsOptionsDialog(void (*OpenURL)(const char *URL), void (*SetDisplayMode)(int Mode),
	TWindow *Parent);
TWindow *CreateAdvancedGraphicsDialog(void (*OpenURL)(const char *URL), TComponent *Receiver);
TWindow *CreateConsoleOptionsDialog(void (*OpenURL)(const char *URL));
TWindow *CreateNetworkOptionsDialog(void (*OpenURL)(const char *URL));
TWindow *CreateHotkeyDialog(int ObjectType = 0, int ObjectData = 0);
TDialog *CreateModsDialog(); // Patella-Plus
// Patella-Plus: 8.60's tutorial hint (1 to TUTORIALHINTS, Help.h).
TWindow *CreateTutorialHintDialog(int Hint);
// Patella-Plus: 8.60's "Report Rule Violation" wizard (Tibia.exe 8.60 FUN_004a3cf0, message 0x40): step 1 to 4 of the
// kept report; NULL, with a message, while the last report sent waits for its answer (ten minutes at most).
TWindow *CreateReportOffenceDialog(int Step);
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

// The channel ID of the offer that opens an own private channel, and the premium days of a gratis premium account.
// Enumerators for the reason in GUI.h.
enum : int { // NOLINT(cppcoreguidelines-use-enum-class): int constants
	CHANNEL_NEW_PRIVATE = 0xffff,
	PREMIUM_DAYS_GRATIS = 0xffff,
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

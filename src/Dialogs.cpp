// Dialogs.cpp: the dialogs of the client; see Dialogs.h. The creators come
// first, then the frame TDialog and the dialog bodies.

#include "Dialogs.h"
#include "sysinc.h" // GetMilliseconds (Patella-Plus: the death dialog)
#include "BuildTexts.h"
#include "vulkan/DeviceSettings.h"
#include "vulkan/DeviceChoice.h"

namespace {

// The graphics device choice in the advanced options: the line above the buttons before a device exists,
// and the buttons' help texts.
const char *TextSelectDevice = "Select graphics device:";
const char *TextUseAutomaticDevice = "Use the best graphics device: a GPU, else the CPU";
const char *TextUseGpuDevice = "Use the graphics card (GPU); with several, each click takes the next";
const char *TextUseCpuDevice = "CPU (compatibility): draw without the graphics card";

} // namespace

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "Communication.h"
#include "Creatures.h"
#include "Help.h"
#include "Map.h"
#include "mods/Mods.h"
#include "Objects.h"
#include "Preferences.h"
#include "Status.h"
#include "Surface.h"
#include "Talk.h"
#include "Utils.h"
#include "DialogElements.h"
#include "GUI.h"
#include "BuildConfig.h"
#include "ClientVersion.h"
#include "Network.h"
#include "platform/Platform.h" // Patella-Plus: the wall clock of the Report Offence wizard
#include "Skins.h"
#include "common.h"
#include "compat/span.h"
#include "types/FixedString.h"
#include "graphics.h"
#include <algorithm>
#include <array>
#include <optional>
#include <cstddef>
#include <memory>
#include <string>
#include <string_view>

namespace {

// The texts of the user interface that this file shows. The numbers are their places in the original's table of
// texts, a header every file included.
const char *TextAccountNumber = "Account number:";                               // 58
const char *TextPassword = "Password:";                                          // 59
const char *TextNoAccountYet = "If you don't have\nan account yet:";             // 60
const char *TextSelectCharacter = "Select character:";                           // 61
const char *TextTryingToReconnect = "Trying to reconnect in %d %s.";             // 62
const char *TextSetNumberOfItems = "Set the number of\nitems you want to move:"; // 63
// Patella-Plus: 8.60's (Tibia.exe 8.60 PTR_s_Account_name__0063a5d4).
const char *TextAccountName = "Account name:";
// Patella-Plus: 8.00's.
const char *TextSelectOutfit800 = "Select an outfit and determine the colours of the\nvarious parts of your character's body.\nTo activate an addon, tick the corresponding box.\nAddons are outfit accessories that can be earned in\nthe game by premium players.";
const char *TextChooseOutfit = "Choose an outfit and determine the colours of the various\nparts of your character's body"; // 64
const char *TextSelectChannel = "Select a channel:";                                                                        // 65
const char *TextOpenPrivateChannel = "Open a private message channel:";                                                     // 66
const char *TextEnterCharacterName = "Please enter a character name:";                                                      // 67
const char *TextStateRuleViolation =                                                                                        // 68
	"Please state the rule violation in one\n"
	"clear sentence and wait for a reply\n"
	"from a gamemaster.\n"
	"Please note that your message will\n"
	"disappear if you close this channel.";
const char *TextReportBugsOnly = "Please use this dialog only to report bugs.\nDo not report rule violations here!"; // 69
const char *TextSelectType = "Select a type:";                                                                       // 70
const char *TextEnterCharacterName2 = "Please enter a character name:";                                              // 71
const char *TextEnterShortDescription = "Enter a short description:";                                                // 72
const char *TextClientInfo = "Click here to get\ninfo on the client.";                                               // 77
const char *TextShowPreviousHints = "Show previous hints";                                                           // 78
const char *TextAskTutor = "Ask a tutor for help";                                                                   // 79
const char *TextReportRuleViolations = "Report rule violations";                                                     // 80
const char *TextReadManual = "Read the manual on\nthe website";                                                      // 81
const char *TextReadFAQ = "Read the FAQ on\nthe website.";                                                           // 82
const char *TextAvailableHints = "Available hints:";                                                                 // 83
const char *TextChangeGeneralOptions = "Change general\ngame options";                                               // 84
const char *TextChangeGraphicsOptions = "Change graphics and\nperformance settings";                                 // 85
const char *TextCustomiseConsole = "Customise the console";                                                          // 86
const char *TextChangeNetworkSettings = "Change network settings";                                                   // 87
const char *TextEditHotkeys = "Edit your hotkey texts";                                                              // 88
const char *TextShowMotD = "Show the most recent\nMessage of the Day";                                               // 89
const char *TextAdvancedSettings = "Advanced settings";                                                              // 92
const char *TextAvailableResolutions = "Available resolutions:";                                                     // 93
const char *TextAvailableHotkeys = "Available hotkeys:";                                                             // 95
const char *TextEditHotkeyText = "Edit hotkey text:";                                                                // 96
const char *TextClientVersion = patella::buildtexts::ClientVersion;                                                  // 97
const char *TextOfficialWebsite = "Official Website";                                                                // 98
const char *TextCharactersToIgnore = "Characters you wish to ignore:";                                               // 99
const char *TextGlobalIgnoreSettings = "Global settings for ignoring messages:";                                     // 100
const char *TextCharactersToAllow = "Characters you allow to message you:";                                          // 101
const char *TextGlobalAllowSettings = "Global settings for allowing messages:";                                      // 102
const char *TextEnterOneNamePerLine = "Enter one name per line.";                                                    // 103
const char *TextItIsEmpty = "It is empty.";                                                                          // 104
const char *TextItIsCurrentlyEmpty = "It is currently empty.";                                                       // 105
const char *TextYouReadTheFollowing = "You read the following.";                                                     // 106
const char *TextYouCanEnterNewText = "You can enter new text.";                                                      // 107
const char *TextYouReadWrittenBy = "You read the following, written by";                                             // 108
const char *TextSelectType2 = "Select a type:";                                                                      // 112
const char *TextEnterShortDescription2 = "Enter a short description:";                                               // 113
const char *TextRequestAlreadySubmitted = "You have already submitted a request. Please close the current request."; // 121
const char *TextNoPrivateChannelWithYourself = "You cannot set up a private message channel with yourself.";         // 123
const char *TextNoPlayerName = "No playername given.";                                                               // 128
const char *TextNoReason = "No reason has been selected.";                                                           // 129
const char *TextNoAction = "No action has been selected.";                                                           // 130
const char *TextNoComment = "You must enter a comment.";                                                             // 131
const char *TextNoStatement = "No statement has been selected.";                                                     // 132
const char *TextCannotReportStatement = "You cannot report this statement.";                                         // 133
const char *TextTibiaURL = patella::buildconfig::LinkWebsite;                                                        // 135
const char *TextManualURL = patella::buildconfig::LinkManual;                                                        // 136
const char *TextFAQURL = patella::buildconfig::LinkFAQ;                                                              // 137
const char *TextOptionsURL = patella::buildconfig::LinkOptionsHelp;                                                  // 138
const char *TextGraphicsOptionsURL = patella::buildconfig::LinkGraphicsHelp;                                         // 139
const char *TextAdvancedGraphicsURL = patella::buildconfig::LinkGraphicsHelp;                                        // 140
const char *TextConsoleOptionsURL = patella::buildconfig::LinkConsoleHelp;                                           // 141
const char *TextNetworkOptionsURL = patella::buildconfig::LinkNetworkHelp;                                           // 142
const char *TextSignupURL = patella::buildconfig::LinkSignup;                                                        // 144

} // namespace

// cppcoreguidelines-owning-memory and cppcoreguidelines-pro-type-vararg are off for the file, for the original's raw
// owners (the window tree owns its children, the message queue its blocks, the lists their entries) and its varargs
// (TMultiStateButton's constructor, _snprintf).
// NOLINTBEGIN(cppcoreguidelines-owning-memory,cppcoreguidelines-pro-type-vararg)


namespace {

// NOLINTNEXTLINE(bugprone-throwing-static-initialization): the binary's global; TCallback's constructor (GUI.cpp) stores two values
TCallback NoCallback(nullptr, 0);

// Patella-Plus: the check box of an option of Patella.ini, none when a developer forced the option (BuildConfig.h).
template <typename T>
TCheckBox *NewOptionCheckBox(const char *Text, const std::optional<T> &Option)
{
	return patella::buildconfig::IsForced(Option) ? nullptr : new TCheckBox(Text);
}

// Patella-Plus: an options dialog's column of check boxes, top to bottom. Each box that is shown takes the next of
// Rows, so the boxes below a forced option (no box) move up a row. Returns the number of rows left empty at the bottom,
// by which the dialog shrinks.
struct TOptionRow {
	TCheckBox *Box; // nullptr: forced
	bool Greyed;    // shown but not to be changed (Light without a surface that shades rectangles)
};

template <std::size_t Count>
int PlaceOptionRows(TWindow &Dialog, const std::array<TOptionRow, Count> &Boxes, const std::array<TRect, Count> &Rows)
{
	auto Row = Rows.begin(); // never passes the box it is placing: one row per box at most
	for (const TOptionRow &Entry : Boxes) {
		if (Entry.Box == nullptr)
			continue;
		Dialog.InsertChild(Entry.Box);
		Dialog.SetChildArea(Entry.Box, *Row);
		++Row;
		if (Entry.Greyed)
			Entry.Box->SetEnabled(false);
	}
	return static_cast<int>(Rows.end() - Row);
}

// Patella-Plus: the login dialog's event of its version list.
constexpr int EVENT_LOGIN_VERSION = 900; // not EVENT_CANCEL (2) or another of Events.h's

// Patella-Plus: the login dialog's texts.
constexpr const char *TextLoginVersion = "Client version:";
constexpr const char *TextLoginServer = "Server:";

// Patella-Plus: a message dialog (Control.cpp's message 0x01) with a copy of Text.
void ShowLoginProblem(const char *Text)
{
	const std::size_t Length = strlen(Text);
	char *Copy = new char[Length + 1];
	memcpy(Copy, Text, Length + 1);
	Interaction().AddMessage(0x01, reinterpret_cast<std::intptr_t>("Enter Game"), reinterpret_cast<std::intptr_t>(Copy));
}

// Patella-Plus: the login dialog's server box, host:port (nullptr: forced, not shown), as the server every login goes to
// (TNetwork::ApplyServerOverride). Without ":port" the build's port stays; empty, the build's server. False, with a
// message, for a bad one.
bool ApplyServer(TEditLine *Server)
{
	if (Server == nullptr)
		return true;
	const std::string_view Text(Server->Text.get());
	std::string Host(Text);
	int Port = 0;
	if (const std::size_t Colon = Text.rfind(':'); Colon != std::string_view::npos) {
		Host = std::string(Text.substr(0, Colon));
		const std::string_view Digits = Text.substr(Colon + 1);
		for (const char c : Digits) {
			if (c < '0' || c > '9' || Port > 65535) {
				Port = -1;
				break;
			}
			Port = Port * 10 + (c - '0');
		}
		if (Digits.empty() || !patella::buildconfig::check::IsPort(Port)) {
			ShowLoginProblem("The port after the colon must be a number\nfrom 1 to 65535, as in 127.0.0.1:7171.");
			return false;
		}
	}
	if (!Host.empty() && !patella::buildconfig::check::IsHost(Host.c_str())) {
		ShowLoginProblem("The server must be a host name or an IP address\nwith its port, as in 127.0.0.1:7171.");
		return false;
	}
	if (Host.empty() && Port != 0) {
		ShowLoginProblem("The server needs its address before the port,\nas in 127.0.0.1:7171.");
		return false;
	}
	Preferences().SetServer(Host.c_str(), Port);
	::Network().InitServerList(); // the build's servers again, then this one over them
	return true;
}

// Patella-Plus: makes Version the client's version: its data files (data/772, data/800) are read where it is not the
// current one. False, with a message, where the version's folder has no Tibia.dat; the current version stays.
bool SwitchClientVersion(int Version)
{
	const int Current = Preferences().GetClientVersion();
	if (Version == Current)
		return true;
	Preferences().SetClientVersion(Version);
	if (!Preferences().SelectGameData() && Version != patella::CLIENT_VERSION_772) {
		Preferences().SetClientVersion(Current);
		Preferences().SelectGameData();
		TFixedString<200> Text;
		if (patella::HasObjectTable(Version))
			Text.Format("The data files of {} are missing.\nPut Tibia.dat, Tibia.spr, Tibia.pic and {}\ninto the folder {}.",
				patella::ClientVersionName(Version), patella::buildconfig::ObjectTableFileName, patella::GameDataFolder(Version));
		else
			Text.Format("The data files of {} are missing.\nPut Tibia.dat, Tibia.spr and Tibia.pic of {} into\nthe folder {}.",
				patella::ClientVersionName(Version), patella::ClientVersionName(Version), patella::GameDataFolder(Version));
		ShowLoginProblem(Text);
		return false;
	}
	try {
		ObjectTypes().Load(patella::buildconfig::DataFileName, Version);
	} catch (...) {
		throw TProgramError{PROGRAM_ERROR::OBJECTS_FILE};
	}
	Graphics().ReloadFiles();
	SetInventoryLayout(Version);
	Preferences().SavePreferences(Talk());
	return true;
}

} // namespace

// --- Creators ----------------------------------------------------------------------

// A message; OK and Escape close it.
TDialog *CreateMessageDialog(const char *Caption, const char *Text)
{
	TLabel *Label = new TLabel(0, 0, SkinProperties().Dialog.TextFont, Text);
	TDialog *Dialog = new TDialog(Caption, Label);
	Dialog->SetOkButton("Ok", TCallback(Dialog, 1));
	Dialog->SetCancelButton(nullptr, TCallback(Dialog, 1));
	return Dialog;
}

// A message with formatting tokens.
TDialog *CreateFormattedMessageDialog(const char *Caption, const char *Text)
{
	TFormattedText *FormattedText = new TFormattedText(Text);
	FormattedText->SetSize(SkinProperties().FormattedMessageWidth, SkinProperties().FormattedMessageHeight);
	FormattedText->FitToChildren(TRect(0, 0, 0, 0), false);
	TDialog *Dialog = new TDialog(Caption, FormattedText);
	Dialog->SetOkButton("Ok", TCallback(Dialog, 1));
	Dialog->SetCancelButton(nullptr, TCallback(Dialog, 1));
	return Dialog;
}

// "Connecting": Abort (and Escape) send 29 to the receiver (the main
// window); the next queued message closes it.
TDialog *CreateConnectingDialog(const char *Caption, const char *Text, TComponent *Receiver)
{
	TWaitLabel *Label = new TWaitLabel(Text, true, false);
	TDialog *Dialog = new TDialog(Caption, Label);
	Dialog->SetOkButton("Abort", TCallback(Receiver, EVENT_ABORT));
	Dialog->SetCancelButton(nullptr, TCallback(Receiver, EVENT_ABORT));
	Dialog->CancelCallback = TCallback(Receiver, EVENT_ABORT);
	return Dialog;
}

// "Please wait": Abort clears the message queue; a timeout (tenths of
// a second) closes the dialog.
TDialog *CreateWaitDialog(const char *Caption, const char *Text, int Timeout)
{
	TWaitLabel *Label = new TWaitLabel(Text, false, true);
	TDialog *Dialog = new TDialog(Caption, Label);
	Dialog->SetOkButton("Abort", TCallback(Label, EVENT_ABORT));
	Dialog->SetCancelButton(nullptr, TCallback(Label, EVENT_ABORT));
	Dialog->CancelCallback = TCallback(Label, EVENT_ABORT);
	if (Timeout > 0)
		Label->SetTimer(Timeout, TCallback(Label, EVENT_TIMER));
	return Dialog;
}

// The reconnect countdown (timeout in seconds).
TDialog *CreateReconnectDialog(const char *Caption, const char *Text, int timeout)
{
	TReconnectWindow *Window = new TReconnectWindow(Text, timeout);
	TDialog *Dialog = new TDialog(Caption, Window);
	Dialog->SetOkButton("Abort", TCallback(Window, EVENT_ABORT));
	Dialog->SetCancelButton(nullptr, TCallback(Window, EVENT_ABORT));
	Dialog->CancelCallback = TCallback(Window, EVENT_ABORT);
	return Dialog;
}

// A yes/no question whose answers go to the receiver.
TDialog *CreateQuestionDialog(const char *Caption, const char *Text, TComponent *Receiver, int YesEvent,
	int NoEvent)
{
	TQuestionLabel *Label = new TQuestionLabel(SkinProperties().Dialog.TextFont, Text, TCallback(Receiver, YesEvent),
		TCallback(Receiver, NoEvent));
	TDialog *Dialog = new TDialog(Caption, Label);
	Dialog->SetOkButton("Yes", TCallback(Receiver, YesEvent));
	Dialog->SetCancelButton("No", TCallback(Receiver, NoEvent));
	return Dialog;
}

// Logout (506), Cancel (2) and Exit (7) go to the receiver.
TDialog *CreateLogoutDialog(const char *Caption, const char *Text, TComponent *Receiver)
{
	TLogoutLabel *Label = new TLogoutLabel(SkinProperties().Dialog.TextFont, Text, TCallback(Receiver, EVENT_LOGOUT),
		TCallback(Receiver, EVENT_EXIT_PROGRAM));
	TDialog *Dialog = new TDialog(Caption, Label);
	Dialog->SetOkButton("Logout", TCallback(Receiver, EVENT_LOGOUT));
	Dialog->SetCancelButton("Cancel", TCallback(Receiver, EVENT_CANCEL));
	Dialog->SetExtraButton("Exit", TCallback(Receiver, EVENT_EXIT_PROGRAM));
	return Dialog;
}

// BuildConfig.h's limit for a caption is what TTextButton's text holds.
static_assert(sizeof(TTextButton::Text) == patella::buildconfig::MaxCaption + 1, "TTextButton::Text and MaxCaption");

// "Info": the client version and a link to the web site, in a frame of
// skins.
TDialog *CreateInfoDialog(void (*OpenURL)(const char *URL))
{
	TWindow *Window = new TWindow();
	Window->SetSize(SkinProperties().InfoDialog.Width, SkinProperties().InfoDialog.Height);
	TLabel *Label = new TLabel(0, 0, SkinProperties().InfoDialog.LabelFont,
		Preferences().GetClientVersion() == patella::CLIENT_VERSION_860       ? patella::buildtexts::ClientVersion860
			: Preferences().GetClientVersion() == patella::CLIENT_VERSION_800 ? patella::buildtexts::ClientVersion800
			: Preferences().GetClientVersion() == patella::CLIENT_VERSION_740 ? patella::buildtexts::ClientVersion740
																			  : TextClientVersion);
	TLink *Link = new TLink(TextOfficialWebsite, patella::buildconfig::WebsiteCaption, TextTibiaURL, OpenURL,
		SkinProperties().InfoDialog.LinkFont);
	TSeparator *Separator = new TSeparator(true);
	Window->InsertChild(Label);
	Window->InsertChild(Separator);
	Window->InsertChild(Link);
	Window->SetChildArea(Label, SkinProperties().InfoDialog.Label);
	Window->SetChildArea(Separator, SkinProperties().InfoDialog.Separator);
	Window->SetChildArea(Link, SkinProperties().InfoDialog.Link);
	TBorder *Border = new TBorder(Window, SKIN_NONE, SKIN_FRAME_EDGE_TOP, SKIN_NONE, SKIN_FRAME_EDGE_LEFT, SKIN_FRAME_EDGE_RIGHT, SKIN_NONE, SKIN_FRAME_EDGE_BOTTOM, SKIN_NONE, SkinProperties().InfoDialog.Border);
	Border->FitToWindow();
	TDialog *Dialog = new TDialog("Info", Border);
	Dialog->SetOkButton("Ok", TCallback(Dialog, 1));
	Dialog->SetCancelButton(nullptr, TCallback(Dialog, 1));
	return Dialog;
}

// Only for a dragged pile of 1-100 objects; otherwise it ends the drag
// and makes no dialog.
TDialog *CreateMoveObjectsDialog()
{
	int Unused;
	const TObject *Obj = Interaction().GetDragObject(&Unused, &Unused, &Unused, &Unused);
	if (*Obj != 0 && Obj->Data >= 1 && Obj->Data <= 100) {
		TMoveObjectsDialog *Body = new TMoveObjectsDialog();
		TDialog *Dialog = new TDialog("Move Objects", Body);
		Dialog->SetOkButton("Ok", TCallback(Body, 1));
		Dialog->SetCancelButton("Cancel", TCallback(Body, EVENT_CANCEL));
		return Dialog;
	}
	Interaction().SetActionState(ACTIONSTATE_NONE);
	return nullptr;
}

TDialog *CreateLoginDialog(void (*OpenURL)(const char *URL))
{
	TLoginDialog *Body = new TLoginDialog(OpenURL);
	TDialog *Dialog = new TDialog("Enter Game", Body);
	Dialog->SetOkButton("Ok", TCallback(Body, 1));
	Dialog->SetCancelButton("Cancel", TCallback(Body, EVENT_CANCEL));
	return Dialog;
}

// Timeout in tenths of a second, 0 for none.
TDialog *CreateCharacterListDialog(int Timeout)
{
	TCharacterListDialog *Body = new TCharacterListDialog();
	TDialog *Dialog = new TDialog("Select Character", Body);
	Dialog->SetOkButton("Ok", TCallback(Body, 1));
	if (Timeout > 0)
		Body->SetTimeout(Timeout);
	return Dialog;
}

// ObjectData holds the server's object number, the object type and the
// maximum length. The text can be edited when the object is writable,
// or writable once and still empty; Return does not close either form
// (OkCallback is cleared).
TDialog *CreateTextDialog(const int *ObjectData, const char *Author, const char *Text)
{
	const int ObjectNumber = ObjectData[0];
	const int Type = ObjectData[1];
	const int MaximumLength = ObjectData[2];
	TFixedString<500> Description;
	Description[0] = 0;
	TTextDialog *Body;
	TDialog *Dialog;
	if (ObjectTypes().GetObjectFlag(Type, WRITE)
		|| (ObjectTypes().GetObjectFlag(Type, WRITEONCE) && strlen(Text) == 0)) {
		if (strlen(Text) == 0)
			TStringBuffer(Description, 255).Format("{}\n{}", TextItIsCurrentlyEmpty, TextYouCanEnterNewText);
		else if (strlen(Author) != 0)
			MsvcSnprintf(Description, 255, "%s\n%s.\n%s", TextYouReadWrittenBy, Author, TextYouCanEnterNewText);
		else
			TStringBuffer(Description, 255).Format("{}\n{}", TextYouReadTheFollowing, TextYouCanEnterNewText);
		TObject Obj;
		Obj.Type = Type;
		Body = new TTextDialog(MaximumLength, Text, ObjectNumber, Obj, Description);
		Dialog = new TDialog("Edit Text", Body);
		Dialog->SetOkButton("Ok", TCallback(Body, 1));
	} else {
		if (strlen(Text) == 0)
			TStringBuffer(Description, 255).Assign(TextItIsEmpty);
		else if (strlen(Author) != 0)
			MsvcSnprintf(Description, 255, "%s\n%s.", TextYouReadWrittenBy, Author);
		else
			TStringBuffer(Description, 255).Assign(TextYouReadTheFollowing);
		TObject Obj;
		Obj.Type = Type;
		Body = new TTextDialog(MaximumLength, Text, ObjectNumber, Obj, Description);
		Dialog = new TDialog("Show Text", Body);
		Dialog->SetOkButton("Ok", TCallback(Body, EVENT_CANCEL));
		Dialog->SetCancelButton(nullptr, TCallback(Body, EVENT_CANCEL));
	}
	Dialog->OkCallback = NoCallback;
	return Dialog;
}

// HouseData holds the list's type and identifier.
TDialog *CreateEditListDialog(int *HouseData, const char *Text)
{
	TEditListDialog *Body = new TEditListDialog(2000, Text, HouseData[0], HouseData[1], TextEnterOneNamePerLine);
	TDialog *Dialog = new TDialog("Edit List", Body);
	Dialog->SetOkButton("Ok", TCallback(Body, 1));
	Dialog->OkCallback = NoCallback;
	return Dialog;
}

TDialog *CreateOutfitDialog(int *Data, const char *Names)
{
	TOutfitDialog *Body = new TOutfitDialog(Data, Names);
	TDialog *Dialog = new TDialog("Select Outfit", Body);
	Dialog->SetOkButton("Ok", TCallback(Body, 1));
	return Dialog;
}

TDialog *CreateQuestLogDialog(int SelectedQuest)
{
	TQuestLogDialog *Body = new TQuestLogDialog(SelectedQuest);
	TDialog *Dialog = new TDialog("Quest Log", Body);
	Dialog->SetOkButton("Show", TCallback(Body, 1));
	Dialog->SetCancelButton("Close", TCallback(Body, 2));
	return Dialog;
}

// Close and Escape go back to the quest log (Tibia.exe 8.00 FUN_004907c0).
TDialog *CreateQuestLineDialog(int QuestID)
{
	TQuestLineDialog *Body = new TQuestLineDialog(QuestID);
	TDialog *Dialog = new TDialog("Quest Line", Body);
	Dialog->SetOkButton("Close", TCallback(Body, 1));
	Dialog->SetCancelButton(nullptr, TCallback(Body, 1));
	return Dialog;
}

TDialog *CreateDeathDialog()
{
	TDeathDialog *Body = new TDeathDialog();
	TDialog *Dialog = new TDialog("You are dead", Body);
	Dialog->SetOkButton("Ok", TCallback(Body, 1));
	Dialog->SetCancelButton("Cancel", TCallback(Body, EVENT_CANCEL));
	return Dialog;
}

TDialog *CreateBugReportDialog()
{
	TBugReportDialog *Body = new TBugReportDialog();
	TDialog *Dialog = new TDialog("Reporting", Body);
	Dialog->SetOkButton("Send", TCallback(Body, 1));
	Dialog->OkCallback = NoCallback;
	return Dialog;
}

TDialog *CreateNewChannelDialog(int NumberOfChannels, int *ChannelIDs, const char (*ChannelNames)[30]) // NOLINT(modernize-avoid-c-arrays): Dialogs.h
{
	TNewChannelDialog *Body = new TNewChannelDialog(NumberOfChannels, ChannelIDs, ChannelNames);
	TDialog *Dialog = new TDialog("New Channel", Body);
	Dialog->SetOkButton("Open", TCallback(Body, 1));
	return Dialog;
}

TDialog *CreateInviteDialog()
{
	TPrivateChannelDialog *Body = new TPrivateChannelDialog(false);
	TDialog *Dialog = new TDialog("Invite player to private chat channel", Body);
	Dialog->SetOkButton("Add", TCallback(Body, 1));
	return Dialog;
}

// The OK button says "Add" here too.
TDialog *CreateExcludeDialog()
{
	TPrivateChannelDialog *Body = new TPrivateChannelDialog(true);
	TDialog *Dialog = new TDialog("Exclude player from private chat channel", Body);
	Dialog->SetOkButton("Add", TCallback(Body, 1));
	return Dialog;
}

// OK sends 602.
TDialog *CreateIgnoreListDialog()
{
	TIgnoreListDialog *Body = new TIgnoreListDialog();
	TDialog *Dialog = new TDialog("Edit Ignore List and White List", Body);
	Dialog->SetOkButton("Ok", TCallback(Body, EVENT_IGNORE_LIST_OK));
	Dialog->OkCallback = NoCallback;
	Dialog->SetCancelButton("Cancel", TCallback(Body, EVENT_CANCEL));
	return Dialog;
}

// Only one open request at a time (a rule violation channel buffer
// exists while one is open).
TDialog *CreateReportDialog()
{
	if (Talk().GetTextBuffer(TALK_GAMEMASTER_ANSWER, nullptr, -1) != nullptr) {
		Talk().SetStatusMessage(TextRequestAlreadySubmitted, false);
		return nullptr;
	}
	TReportDialog *Body = new TReportDialog();
	TDialog *Dialog = new TDialog("Report Rule Violation", Body);
	Dialog->SetOkButton("Ok", TCallback(Body, 1));
	return Dialog;
}

TDialog *CreateAddBuddyDialog()
{
	TAddBuddyDialog *Body = new TAddBuddyDialog();
	TDialog *Dialog = new TDialog("Add to VIP list", Body);
	Dialog->SetOkButton("Add", TCallback(Body, 1));
	return Dialog;
}

TDialog *CreateEditBuddyDialog(int CharacterID)
{
	TEditBuddyDialog *Body = new TEditBuddyDialog(CharacterID);
	TDialog *Dialog = new TDialog("Change player in VIP list", Body);
	Dialog->SetOkButton("Ok", TCallback(Body, 1));
	Dialog->OkCallback = NoCallback;
	return Dialog;
}

// OK goes to the frame (which closes the dialog).
TDialog *CreateHelpDialog(void (*OpenURL)(const char *URL))
{
	THelpDialog *Body = new THelpDialog(OpenURL);
	TDialog *Dialog = new TDialog("Help", Body);
	Dialog->SetOkButton("Ok", TCallback(Dialog, 1));
	Dialog->SetCancelButton(nullptr, TCallback(Dialog, 1));
	return Dialog;
}

// Cancel goes to the frame. Patella-Plus: 8.60's is "Tutorial Hints" (Tibia.exe 8.60 FUN_004a2670).
TDialog *CreateHintsDialog()
{
	THintsDialog *Body = new THintsDialog();
	TDialog *Dialog = new TDialog(patella::HasEventHelp(Preferences().GetClientVersion()) ? patella::buildtexts::HintsCaption : "Tutorial Hints", Body);
	Dialog->SetOkButton("Ok", TCallback(Body, 1));
	Dialog->SetCancelButton("Cancel", TCallback(Dialog, EVENT_CANCEL));
	return Dialog;
}

// Patella-Plus: only Close, which goes to the body (Tibia.exe 8.60 FUN_004a3ac0).
TDialog *CreateTutorialHintDialog(int Hint)
{
	TTutorialHintDialog *Body = new TTutorialHintDialog(Hint);
	TDialog *Dialog = new TDialog("Tutorial Hint", Body);
	Dialog->SetOkButton(nullptr, NoCallback);
	Dialog->SetCancelButton("Close", TCallback(Body, EVENT_CANCEL));
	return Dialog;
}

namespace {
// Patella-Plus: 8.60's report (Tibia.exe 8.60 DAT_0079ce00), kept between the steps of its wizard until the next one.
std::unique_ptr<TReportOffence> KeptReport;
// The wizard's events: its Next and Send, its Previous, step 1's buttons, step 2's list.
constexpr int EVENT_REPORT_NEXT = 0x195;
constexpr int EVENT_REPORT_PREVIOUS = 0x324;
constexpr int EVENT_REPORT_NAME = 1000; // then the statement and the bot/macro
constexpr int EVENT_REPORT_REASON = 11;
} // namespace

void OpenReportOffence(const char *Name, bool BotAllowed, const TTalkLine *Statement)
{
	KeptReport = std::make_unique<TReportOffence>();
	if (Statement != nullptr) {
		KeptReport->Name.Assign(Statement->Addressee.View());
		KeptReport->Statement.Assign(Statement->Text);
		KeptReport->StatementID = Statement->StatementID;
	} else if (Name != nullptr) {
		KeptReport->Name.Assign(Name);
	}
	KeptReport->NameEditable = KeptReport->Name.Length() == 0;
	KeptReport->BotAllowed = BotAllowed;
	Interaction().AddMessage(MESSAGE_REPORT_OFFENCE_DIALOG, 1, 0);
}

// Patella-Plus: Tibia.exe 8.60 FUN_004a3cf0. A report sent less than ten minutes ago whose answer (0xf2) has not come
// stops it; a step after the first needs the kind chosen there. Return goes to the body (the text fields' lines).
TDialog *CreateReportOffenceDialog(int Step)
{
	Limit(&Step, 1, 4);
	const std::int64_t Sent = Communication().ReportOffenceTime;
	const std::int64_t Since = patella::platform::Platform().Clock.WallSeconds() - Sent;
	if (Sent != 0 && Since > -600 && Since < 600) {
		const char *Text = "Report failed. Please wait a few minutes before you report again as your previous report is currently still processed.";
		Talk().AddMessageTalkbox(TALK_INFO_MESSAGE, Text);
		Talk().AddConsoleText(0, Text, TALK_INFO_MESSAGE, nullptr, -1, 0);
		return nullptr;
	}
	if (KeptReport == nullptr) {
		KeptReport = std::make_unique<TReportOffence>();
		Step = 1;
	}
	if (Step > 1 && KeptReport->Type == -1)
		Step = 1;
	TWindow *Body = nullptr;
	switch (Step) {
	case 1: Body = new TReportOffenceStep1(KeptReport.get()); break;
	case 2: Body = new TReportOffenceStep2(KeptReport.get()); break;
	case 3: Body = new TReportOffenceStep3(KeptReport.get()); break;
	default: Body = new TReportOffenceStep4(KeptReport.get()); break;
	}
	TDialog *Dialog = new TDialog("Report Rule Violation", Body);
	if (Step == 1) {
		Dialog->SetOkButton(nullptr, NoCallback);
	} else {
		Dialog->SetExtraButton("Previous", TCallback(Body, EVENT_REPORT_PREVIOUS));
		Dialog->SetOkButton(Step == 4 ? "Send" : "Next", TCallback(Body, EVENT_REPORT_NEXT));
	}
	Dialog->OkCallback = NoCallback;
	Dialog->SetCancelButton("Cancel", TCallback(Body, EVENT_CANCEL));
	return Dialog;
}

// Name and Statement may be NULL.
TDialog *CreateRuleViolationDialog(const char *Name, TTalkLine *Statement)
{
	TRuleViolationDialog *Body = new TRuleViolationDialog(Name, Statement);
	TDialog *Dialog = new TDialog("Rule Violation", Body);
	Dialog->SetOkButton("Ok", TCallback(Body, 1));
	Dialog->SetCancelButton("Cancel", TCallback(Body, EVENT_CANCEL));
	return Dialog;
}

// The body deletes the coordinate and the mark.
TDialog *CreateEditMarkDialog(TCoordinate *Coordinate, TMark *Mark)
{
	TEditMarkDialog *Body = new TEditMarkDialog(Coordinate, Mark);
	TDialog *Dialog = new TDialog("Edit Mark", Body);
	Dialog->SetOkButton("Ok", TCallback(Body, 1));
	Dialog->SetCancelButton("Cancel", TCallback(Body, EVENT_CANCEL));
	return Dialog;
}

// Escape is OK here (both save the options).
TDialog *CreateOptionsDialog()
{
	TOptionsDialog *Body = new TOptionsDialog();
	TDialog *Dialog = new TDialog("Options", Body);
	Dialog->SetOkButton("Ok", TCallback(Body, 1));
	Dialog->SetCancelButton(nullptr, TCallback(Body, 1));
	Dialog->CancelCallback = TCallback(Body, 1);
	return Dialog;
}

TDialog *CreateGeneralOptionsDialog(void (*OpenURL)(const char *URL))
{
	TGeneralOptionsDialog *Body = new TGeneralOptionsDialog(OpenURL);
	TDialog *Dialog = new TDialog("General Options", Body);
	Dialog->SetOkButton("Ok", TCallback(Body, 1));
	Dialog->SetExtraButton("Help", TCallback(Body, EVENT_HELP));
	return Dialog;
}

TDialog *CreateGraphicsOptionsDialog(void (*OpenURL)(const char *URL), void (*SetDisplayMode)(int Mode),
	TWindow *Parent)
{
	TGraphicsOptionsDialog *Body = new TGraphicsOptionsDialog(OpenURL, SetDisplayMode, Parent);
	TDialog *Dialog = new TDialog("Graphics Options", Body);
	Dialog->SetOkButton("Ok", TCallback(Body, 1));
	Dialog->SetExtraButton("Help", TCallback(Body, EVENT_HELP));
	return Dialog;
}

TDialog *CreateAdvancedGraphicsDialog(void (*OpenURL)(const char *URL), TComponent *Receiver)
{
	TAdvancedGraphicsDialog *Body = new TAdvancedGraphicsDialog(OpenURL, Receiver);
	TDialog *Dialog = new TDialog("Advanced Graphics Options", Body);
	Dialog->SetOkButton("Ok", TCallback(Body, 1));
	Dialog->SetCancelButton("Cancel", TCallback(Body, EVENT_CANCEL));
	Dialog->SetExtraButton("Help", TCallback(Body, EVENT_HELP));
	return Dialog;
}

TDialog *CreateConsoleOptionsDialog(void (*OpenURL)(const char *URL))
{
	TConsoleOptionsDialog *Body = new TConsoleOptionsDialog(OpenURL);
	TDialog *Dialog = new TDialog("Console Options", Body);
	Dialog->SetOkButton("Ok", TCallback(Body, 1));
	Dialog->SetExtraButton("Help", TCallback(Body, EVENT_HELP));
	return Dialog;
}

TDialog *CreateNetworkOptionsDialog(void (*OpenURL)(const char *URL))
{
	TNetworkOptionsDialog *Body = new TNetworkOptionsDialog(OpenURL);
	TDialog *Dialog = new TDialog("Network Options", Body);
	Dialog->SetOkButton("Ok", TCallback(Body, 1));
	Dialog->SetExtraButton("Help", TCallback(Body, EVENT_HELP));
	return Dialog;
}

TDialog *CreateHotkeyDialog(int ObjectType, int ObjectData)
{
	THotkeyDialog *Body = new THotkeyDialog(ObjectType, ObjectData);
	TDialog *Dialog = new TDialog("Hotkey Options", Body);
	Dialog->SetOkButton("Ok", TCallback(Body, 1));
	return Dialog;
}

// Escape is Ok: what the page does is done at once.
TDialog *CreateModsDialog()
{
	TModsDialog *Body = new TModsDialog();
	TDialog *Dialog = new TDialog(Preferences().GetModsAllowed() ? "Mods" : "Modules", Body);
	Dialog->SetOkButton("Ok", TCallback(Body, 1));
	Dialog->SetCancelButton(nullptr, TCallback(Body, 1));
	Dialog->CancelCallback = TCallback(Body, 1);
	return Dialog;
}

// --- TDialog ----------------------------------------------------------------------

// The frame has nine skins (43-51, Arrange); the caption is copied, the buttons are OK and
// Cancel until the creator changes them.
TDialog::TDialog(const char *_Caption, TComponent *_Dialog)
{
	PATELLA_ASSERT(_Caption!=nullptr);
	PATELLA_ASSERT_VALUES(strlen(_Caption)<100, strlen(_Caption));
	PATELLA_ASSERT(_Dialog!=nullptr);
	DrawingListLength = 9;
	DrawingList.reset(new TDrawing[9]);
	Caption.Assign(_Caption);
	Dragging = false;
	OkCallback = NoCallback;
	CancelCallback = NoCallback;
	OkButton = nullptr;
	CancelButton = nullptr;
	ExtraButton = nullptr;
	Dialog = _Dialog;
	CaptionLabel = new TLabel(0, 0, SkinProperties().Dialog.CaptionFont, Caption);
	Separator = new TSeparator(true);
	InsertChild(Dialog);
	InsertChild(CaptionLabel);
	InsertChild(Separator);
	FitToChild(Dialog, SkinProperties().Dialog.Body, true);
	SetOkButton("Ok", TCallback(this, 1));
	SetCancelButton("Cancel", TCallback(this, EVENT_CANCEL));
}

void TDialog::SetOkButton(const char *Text, TCallback Callback)
{
	if (Text == nullptr) {
		PATELLA_ASSERT(OkButton!=nullptr);
		DeleteChild(OkButton);
		OkButton = nullptr;
		OkCallback = NoCallback;
	} else {
		if (OkButton != nullptr)
			DeleteChild(OkButton);
		OkButton = new TTextButton(0, 0, Text, Callback, nullptr);
		if (Callback.Event == NoCallback.Event && Callback.Receiver == NoCallback.Receiver)
			Callback = TCallback(this, 1);
		OkCallback = Callback;
		InsertChild(OkButton);
	}
	Arrange();
}

// Without a button Escape still sends (this, 2).
void TDialog::SetCancelButton(const char *Text, TCallback Callback)
{
	if (Text == nullptr) {
		PATELLA_ASSERT(CancelButton!=nullptr);
		DeleteChild(CancelButton);
		CancelButton = nullptr;
		CancelCallback = TCallback(this, EVENT_CANCEL);
	} else {
		if (CancelButton != nullptr)
			DeleteChild(CancelButton);
		CancelButton = new TTextButton(0, 0, Text, Callback, nullptr);
		if (Callback.Event == NoCallback.Event && Callback.Receiver == NoCallback.Receiver)
			Callback = TCallback(this, EVENT_CANCEL);
		CancelCallback = Callback;
		InsertChild(CancelButton);
	}
	Arrange();
}

void TDialog::SetExtraButton(const char *Text, TCallback Callback)
{
	if (Text == nullptr) {
		PATELLA_ASSERT(ExtraButton!=nullptr);
		DeleteChild(ExtraButton);
		ExtraButton = nullptr;
	} else {
		if (ExtraButton != nullptr)
			DeleteChild(ExtraButton);
		ExtraButton = new TTextButton(0, 0, Text, Callback, nullptr);
		InsertChild(ExtraButton);
	}
	Arrange();
}

// The buttons take the positions from the right in the order Cancel, OK,
// extra. The bottom edge starts at Skins[45].height (the corner's height
// where its width would fit; kept).
void TDialog::Arrange()
{
	SetChildArea(Dialog, SkinProperties().Dialog.Body);
	SetChildArea(CaptionLabel, SkinProperties().Dialog.Caption);
	SetChildArea(Separator, SkinProperties().Dialog.Separator);
	int Button = 0;
	if (CancelButton != nullptr) {
		SetChildPosition(CancelButton, SkinProperties().Dialog.Buttons[Button].x,
			SkinProperties().Dialog.Buttons[Button].y);
		Button++;
	}
	if (OkButton != nullptr) {
		SetChildPosition(OkButton, SkinProperties().Dialog.Buttons[Button].x,
			SkinProperties().Dialog.Buttons[Button].y);
		Button++;
	}
	if (ExtraButton != nullptr) {
		SetChildPosition(ExtraButton, SkinProperties().Dialog.Buttons[Button].x,
			SkinProperties().Dialog.Buttons[Button].y);
	}
	DrawingList[0] = TDrawing(SKIN_DIALOG_CORNER_TOPLEFT, 0, 0, 0, 0, 0, 0);
	DrawingList[1] = TDrawing(SKIN_DIALOG_EDGE_TOP, Skins()[SKIN_DIALOG_CORNER_TOPLEFT].width, 0, Width - Skins()[SKIN_DIALOG_CORNER_TOPRIGHT].width - Skins()[SKIN_DIALOG_CORNER_TOPLEFT].width,
		Skins()[SKIN_DIALOG_EDGE_TOP].height, 0, 0);
	DrawingList[2] = TDrawing(SKIN_DIALOG_CORNER_TOPRIGHT, Width - Skins()[SKIN_DIALOG_CORNER_TOPRIGHT].width, 0, 0, 0, 0, 0);
	DrawingList[3] = TDrawing(SKIN_DIALOG_EDGE_LEFT, 0, Skins()[SKIN_DIALOG_CORNER_TOPLEFT].height, Skins()[SKIN_DIALOG_EDGE_LEFT].width,
		Height - Skins()[SKIN_DIALOG_CORNER_BOTTOMLEFT].height - Skins()[SKIN_DIALOG_CORNER_TOPLEFT].height, 0, 0);
	DrawingList[4] = TDrawing(SKIN_DIALOG_EDGE_RIGHT, Width - Skins()[SKIN_DIALOG_EDGE_RIGHT].width, Skins()[SKIN_DIALOG_EDGE_TOP].height, Skins()[SKIN_DIALOG_EDGE_RIGHT].width,
		Height - Skins()[SKIN_DIALOG_CORNER_BOTTOMRIGHT].height - Skins()[SKIN_DIALOG_CORNER_TOPRIGHT].height, 0, 0);
	DrawingList[5] = TDrawing(SKIN_DIALOG_CORNER_BOTTOMLEFT, 0, Height - Skins()[SKIN_DIALOG_CORNER_BOTTOMLEFT].height, 0, 0, 0, 0);
	DrawingList[6] = TDrawing(SKIN_DIALOG_EDGE_BOTTOM, Skins()[SKIN_DIALOG_CORNER_BOTTOMLEFT].height, Height - Skins()[SKIN_DIALOG_EDGE_BOTTOM].height,
		Width - Skins()[SKIN_DIALOG_CORNER_BOTTOMRIGHT].width - Skins()[SKIN_DIALOG_CORNER_BOTTOMLEFT].width, Skins()[SKIN_DIALOG_EDGE_BOTTOM].height, 0, 0);
	DrawingList[7] = TDrawing(SKIN_DIALOG_CORNER_BOTTOMRIGHT, Width - Skins()[SKIN_DIALOG_CORNER_BOTTOMRIGHT].width, Height - Skins()[SKIN_DIALOG_CORNER_BOTTOMRIGHT].height, 0, 0, 0, 0);
	DrawingList[8] = TDrawing(SKIN_DIALOG_BACKGROUND, Skins()[SKIN_DIALOG_EDGE_LEFT].width, Skins()[SKIN_DIALOG_EDGE_TOP].height, Width - Skins()[SKIN_DIALOG_EDGE_RIGHT].width - Skins()[SKIN_DIALOG_EDGE_LEFT].width,
		Height - Skins()[SKIN_DIALOG_EDGE_BOTTOM].height - Skins()[SKIN_DIALOG_EDGE_TOP].height, 0, 0);
}

void TDialog::KeyPress(int Key)
{
	if (Key == KEY_RETURN) {
		if (OkButton != nullptr
			&& !(OkCallback.Event == NoCallback.Event && OkCallback.Receiver == NoCallback.Receiver)) {
			OkCallback.Send();
			return;
		}
	} else if (Key == KEY_ESCAPE) {
		CancelCallback.Send();
		return;
	}
	Dialog->KeyPress(Key);
}

// A drag keeps the dialog inside the game window.
bool TDialog::MouseMove(int x, int y)
{
	if (!Dragging)
		return TWindow::MouseMove(x, y);
	int NewX = OffsetX - DragX + x;
	int NewY = OffsetY - DragY + y;
	Limit(&NewX, 0, Interaction().GetWindowWidth() - Width);
	Limit(&NewY, 0, Interaction().GetWindowHeight() - Height);
	SetPosition(NewX, NewY);
	return true;
}

// A press on the caption line that no child takes starts a drag.
bool TDialog::LeftButtonDown(int x, int y, int Flags)
{
	if (!TWindow::LeftButtonDown(x, y, Flags) && In(x, 0, Width - 1) && In(y, 0, Skins()[SKIN_DIALOG_EDGE_TOP].height - 1)) {
		Dragging = true;
		DragX = x;
		DragY = y;
	}
	return true;
}

bool TDialog::LeftButtonUp(int x, int y, int Flags)
{
	if (!Dragging)
		return TWindow::LeftButtonUp(x, y, Flags);
	Dragging = false;
	return true;
}

// Events 1 and 2 (the default callbacks) close the dialog, and so does
// every other.
void TDialog::HandleEvent([[maybe_unused]] int Event)
{
	Interaction().SetActionState(ACTIONSTATE_NONE);
}

// --- TQuestionLabel, TLogoutLabel ----------------------------------------------

void TQuestionLabel::KeyPress(int Key)
{
	if (Key == KEY_RETURN || Key == 'y' || Key == 'Y')
		YesCallback.Send();
	if (Key == KEY_ESCAPE || Key == 'n' || Key == 'N')
		NoAnswerCallback.Send();
}

void TLogoutLabel::KeyPress(int Key)
{
	if (Key == KEY_RETURN || Key == 'l' || Key == 'L') {
		LogoutCallback.Send();
		Interaction().SetActionState(ACTIONSTATE_NONE);
	}
	if (Key == 'e' || Key == 'E')
		ExitCallback.Send();
	if (Key == KEY_ESCAPE || Key == 'c' || Key == 'C')
		Interaction().SetActionState(ACTIONSTATE_NONE);
}

// --- TWaitLabel ---------------------------------------------------------------------

void TWaitLabel::SetTimer(int Time, TCallback Callback)
{
	Timer.reset();
	Timer.reset(new TTimer(Time, Callback));
}

// The timer's ticks wait until it runs out.
void TWaitLabel::HandleEvent(int Event)
{
	if (Event == EVENT_TIMER) {
		if (!Timer->IsExpired())
			return;
	} else if (Event == EVENT_ABORT && ClearOnAbort) {
		Interaction().ClearMessages();
	}
	Interaction().SetActionState(ACTIONSTATE_NONE);
}

void TWaitLabel::Draw(int Surface, int x, int y)
{
	TLabel::Draw(Surface, x, y);
	if (CloseOnMessage && Interaction().PeekMessageType() != 0)
		HandleEvent(EVENT_ABORT);
}

// --- TReconnectWindow ----------------------------------------------------------

// The width is the widest of the text, the bar and the time label with room
// for four digits (each compared twice, as with a max macro).
TReconnectWindow::TReconnectWindow(const char *Text, int timeout)
{
	Timeout = timeout * 10;
	Timer.reset(new TTimer(Timeout, TCallback(this, EVENT_TIMER)));
	SetTime(Timeout + 10);
	TLabel *TextLabel = new TLabel(SkinProperties().Dialog.TextFont, Text);
	ProgressBar = new TProgressBar();
	TimeLabel = new TLabel(SkinProperties().Dialog.TextFont, this->Text);
	int FullWidth = TextLabel->Width > ProgressBar->GetMinimumWidth() ? TextLabel->Width
																	  : ProgressBar->GetMinimumWidth();
	FullWidth = FullWidth > TimeLabel->Width + Graphics().GetTextWidth(SkinProperties().Dialog.TextFont.FontNumber, "8888")
		? FullWidth
		: TimeLabel->Width + Graphics().GetTextWidth(SkinProperties().Dialog.TextFont.FontNumber, "8888");
	const int TextHeight = TextLabel->Height;
	InsertChild(TextLabel);
	const int BarY = TextHeight + SkinProperties().ReconnectWindowSpacing;
	InsertChild(ProgressBar);
	const int BarHeight = ProgressBar->GetMinimumHeight();
	const int TimeY = BarY + ProgressBar->GetMinimumHeight() + SkinProperties().ReconnectWindowSpacing;
	InsertChild(TimeLabel);
	const int TimeHeight = TimeLabel->Height;
	TComponent::SetSize(FullWidth, TimeY + TimeHeight);
	SetChildArea(TextLabel, TRect(0, 0, FullWidth, TextHeight));
	SetChildArea(ProgressBar, TRect(0, BarY, FullWidth, BarHeight));
	SetChildArea(TimeLabel, TRect(0, TimeY, FullWidth, TimeHeight));
	ProgressBar->SetMaximum(Timeout);
	ProgressBar->SetCurrent(0);
	Arrange();
}

void TReconnectWindow::SetTime(int Time)
{
	if (Time > 600) {
		const int Minutes = Time / 600 + 1;
		MsvcSnprintf(Text, sizeof(Text), TextTryingToReconnect, Minutes, Minutes < 2 ? "minute" : "minutes");
	} else {
		MsvcSnprintf(Text, sizeof(Text), TextTryingToReconnect, Time / 10, Time / 10 < 2 ? "second" : "seconds");
	}
}

void TReconnectWindow::Draw(int Surface, int x, int y)
{
	TWindow::Draw(Surface, x, y);
	if (Interaction().PeekMessageType() != 0)
		Interaction().SetActionState(ACTIONSTATE_NONE);
}

// When the time is up it logs out of a running game (states 7 and 8) or
// connects to the game world again; Abort (29) gives up and shows the
// character list again.
void TReconnectWindow::HandleEvent(int Event)
{
	if (Event == EVENT_TIMER) {
		if (!Timer->IsExpired()) {
			const int Time = Timer->GetTime();
			ProgressBar->SetCurrent(Timeout - Time);
			SetTime(Time + 10);
			TimeLabel->SetText(Text, false);
		} else if (Session().GetConnectionState() == CONNECTION_IN_GAME || Session().GetConnectionState() == CONNECTION_GAME_LOGIN_ANSWERED) {
			Interaction().AddMessage(MESSAGE_RECONNECT, 0, 0);
			Communication().SendLogout();
		} else {
			Interaction().AddMessage(MESSAGE_CONNECT_GAME_SERVER, 0, 0);
			Interaction().AddMessage(MESSAGE_CONNECTING_GAME_DIALOG, 0, 0);
		}
	} else {
		if (Event == EVENT_ABORT) {
			Interaction().AddMessage(MESSAGE_WAIT_DIALOG, 20, 0);
			Interaction().AddMessage(MESSAGE_CHARACTER_LIST_DIALOG, 300, 0);
		}
		Interaction().SetActionState(ACTIONSTATE_NONE);
	}
}

// --- TLoginDialog -------------------------------------------------------------------

// Patella-Plus: "Remember login" is a row below the link, a gap apart. The body grows by both, and TDialog fits itself
// and its bottom-anchored buttons around the body. With a saved account the fields are filled in and the
// password has the focus, so Enter logs in. A developer's forced "Remember login" (BuildConfig.h) has no row.
TLoginDialog::TLoginDialog(void (*OpenURL)(const char *URL))
{
	constexpr int RememberGap = 8;
	constexpr int RememberRowHeight = 22;
	constexpr bool RememberShown = !patella::buildconfig::IsForced(patella::buildconfig::OptionRememberLogin);
	// Patella-Plus: the rows of the client version and of the server (host:port), above the account's. Each is gone where
	// a developer forced its value (the server's where both its address and its port are); the original's rows move up
	// by the rows not shown.
	constexpr int ServerRowHeight = 29;
	constexpr bool VersionShown = !patella::buildconfig::IsForced(patella::buildconfig::OptionClientVersion);
	constexpr bool ServerShown = !patella::buildconfig::IsServerForced(patella::buildconfig::ServerAddressOverride, patella::buildconfig::ServerPortOverride);
	constexpr int Shift = ServerRowHeight * ((VersionShown ? 1 : 0) + (ServerShown ? 1 : 0));
	const auto Shifted = [](TRect Area) {
		Area.y += Shift;
		return Area;
	};
	TRect RememberArea = Shifted(SkinProperties().LoginDialogLink);
	RememberArea.y += RememberArea.height + RememberGap;
	RememberArea.height = RememberRowHeight;
	TComponent::SetSize(SkinProperties().LoginDialogWidth,
		SkinProperties().LoginDialogHeight + Shift + (RememberShown ? RememberGap + RememberRowHeight : 0));
	FocusGroup.reset(new TFocusGroup());
	// The rows, top to bottom: each label in the account label's column, its control in the account's.
	int RowY = 0;
	const auto PlaceRow = [this, &RowY](const char *Text, TComponent *Control) {
		TRect LabelArea = SkinProperties().LoginDialogAccountLabel;
		LabelArea.y += RowY;
		TLabel *RowLabel = new TLabel(SkinProperties().Dialog.TextFont, Text);
		InsertChild(RowLabel);
		SetChildArea(RowLabel, LabelArea);
		InsertChild(Control);
		TRect ControlArea = SkinProperties().LoginDialogAccount;
		ControlArea.y += RowY;
		SetChildArea(Control, ControlArea);
		RowY += ServerRowHeight;
	};
	VersionList = nullptr;
	Server = nullptr;
	if (VersionShown) {
		VersionList = new TDropDown(TCallback(this, EVENT_LOGIN_VERSION));
		for (const int Known : patella::ClientVersions) {
			if (!Preferences().HasGameData(Known) && Known != Preferences().GetClientVersion())
				continue;
			Versions.push_back(Known);
			VersionList->AddEntry(patella::ClientVersionName(Known));
			if (Known == Preferences().GetClientVersion())
				VersionList->SetSelection(static_cast<int>(Versions.size()) - 1);
		}
		PlaceRow(TextLoginVersion, VersionList);
	}
	if (ServerShown) {
		Server = new TEditLine(patella::buildconfig::MaxHostName + 6, false);
		Server->SetFocusGroup(FocusGroup.get());
		const patella::settings::TServerValues &Values = Preferences().GetServerValues();
		TFixedString<patella::buildconfig::MaxHostName + 8> Text;
		if (Values.Port != 0 && !Values.Address.empty())
			Text.Format("{}:{}", Values.Address, Values.Port);
		else
			Text.Assign(Values.Address.c_str());
		Server->SetText(Text);
		Server->SetCursor((int)strlen(Server->Text.get()));
		PlaceRow(TextLoginServer, Server);
	}
	Account = new TPasswordEditLine(30); // Patella-Plus: 8.60's name, Tibia.exe 8.60 FUN_004715b0(0x1e); ShowAccount
	Account->SetFocusGroup(FocusGroup.get());
	Password = new TPasswordEditLine(29);
	Password->SetFocusGroup(FocusGroup.get());
	TLink *Link = new TLink(TextNoAccountYet, "Create Account", TextSignupURL, OpenURL, SkinProperties().Dialog.TextFont);
	InsertChild(Account);
	SetChildArea(Account, Shifted(SkinProperties().LoginDialogAccount));
	InsertChild(Password);
	SetChildArea(Password, Shifted(SkinProperties().LoginDialogPassword));
	InsertChild(Link);
	SetChildArea(Link, Shifted(SkinProperties().LoginDialogLink));
	AccountLabel = new TLabel(SkinProperties().Dialog.TextFont, TextAccountNumber);
	InsertChild(AccountLabel);
	SetChildArea(AccountLabel, Shifted(SkinProperties().LoginDialogAccountLabel));
	TLabel *Label = new TLabel(SkinProperties().Dialog.TextFont, TextPassword);
	InsertChild(Label);
	SetChildArea(Label, Shifted(SkinProperties().LoginDialogPasswordLabel));
	Remember = NewOptionCheckBox("Remember login", patella::buildconfig::OptionRememberLogin);
	PlaceOptionRows(*this, std::array<TOptionRow, 1>{{{Remember, false}}},
		std::array<TRect, 1>{RememberArea});
	if (Remember != nullptr)
		Remember->SetChecked(Preferences().GetRememberLogin());
	if (ShowAccount()) {
		FocusGroup->SetActive(Password);
	} else if (Server != nullptr && Server->Text[0] == 0) {
		FocusGroup->SetActive(Server); // Patella-Plus: no server yet
	} else {
		FocusGroup->SetActive(Account);
	}
	Arrange();
}

// Patella-Plus: the account row of the client's version: 7.72's and 8.00's number of up to 8 digits ("Account
// number:"), 8.60's name of up to 30 characters ("Account name:", Tibia.exe 8.60 FUN_00485850), each masked; and that
// version's saved login, each kept apart in Patella.ini. True when one is filled in.
bool TLoginDialog::ShowAccount()
{
	const bool Name = patella::HasAccountNames(Preferences().GetClientVersion());
	AccountLabel->SetText(Name ? TextAccountName : TextAccountNumber, false);
	Account->MaxLength = Name ? 30 : 8;
	Account->SetText("");
	if (!Preferences().GetRememberLogin())
		return false;
	if (Name) {
		if (Preferences().GetLoginAccountName()[0] == 0)
			return false;
		Account->SetText(Preferences().GetLoginAccountName());
	} else {
		if (Preferences().GetLoginAccount() <= 0)
			return false;
		TFixedString<16> Number;
		Number.Format("{}", Preferences().GetLoginAccount());
		Account->SetText(Number);
	}
	Password->SetText(Name ? Preferences().GetLoginNamePassword() : Preferences().GetLoginPassword());
	Account->SetCursor((int)strlen(Account->Text.get()));
	Password->SetCursor((int)strlen(Password->Text.get()));
	return true;
}

void TLoginDialog::KeyPress(int Key)
{
	if (Key == KEY_RETURN) {
		HandleEvent(1);
	} else if (Key == KEY_ESCAPE) {
		HandleEvent(EVENT_CANCEL);
	} else {
		TEditLine *FocusEdit = FocusGroup->Active;
		PATELLA_ASSERT(FocusEdit!=nullptr);
		FocusEdit->KeyPress(Key);
	}
}

// OK (1) logs in with the account and password. Patella-Plus: it saves them, or forgets saved ones, by the check box;
// before that it takes the server box's host:port, and a bad one shows why and logs in to nothing.
// EVENT_LOGIN_VERSION (Patella-Plus): a version chosen in the list is the client's at once, its data files read.
void TLoginDialog::HandleEvent(int Event)
{
	if (Event == EVENT_LOGIN_VERSION) {
		const int Chosen = VersionList != nullptr ? VersionList->GetSelection() : -1;
		if (Chosen >= 0 && Chosen < static_cast<int>(Versions.size()) && !SwitchClientVersion(Versions[static_cast<std::size_t>(Chosen)])) {
			for (std::size_t i = 0; i < Versions.size(); i++)
				if (Versions[i] == Preferences().GetClientVersion())
					VersionList->SetSelection(static_cast<int>(i));
		}
		// Patella-Plus: the account row is the version's (8.60: a name); a switch between versions of the same kind of
		// account keeps what was typed.
		if (patella::HasAccountNames(Preferences().GetClientVersion()) != (Account->MaxLength == 30)) {
			Password->SetText("");
			if (ShowAccount())
				FocusGroup->SetActive(Password);
			else
				FocusGroup->SetActive(Account);
		}
		return;
	}
	if (Event == 1) {
		if (!ApplyServer(Server)) {
			Interaction().SetActionState(ACTIONSTATE_NONE);
			return;
		}
		// Without a box (forced) the developer's value decides.
		const bool Remembered = Remember != nullptr ? Remember->IsChecked() : Preferences().GetRememberLogin();
		if (patella::HasAccountNames(Preferences().GetClientVersion())) {
			// Patella-Plus: 8.60's name as typed (Tibia.exe 8.60 FUN_00485fb0, no conversion).
			Session().SetAccountName(Account->Text.get(), Password->Text.get());
			if (Remembered || Preferences().GetRememberLogin())
				Preferences().SetLoginName(Remembered, Account->Text.get(), Password->Text.get());
		} else {
			const int Number = atoi(Account->Text.get()); // NOLINT(bugprone-unchecked-string-to-number-conversion): the original's; the field takes digits only
			Session().SetAccount(Number, Password->Text.get());
			if (Remembered || Preferences().GetRememberLogin())
				Preferences().SetLogin(Remembered, Number, Password->Text.get());
		}
		Preferences().SavePreferences(Talk()); // Patella-Plus: also the server and the version
		Interaction().AddMessage(MESSAGE_CONNECT_LOGIN_SERVER, 0, 0);
		Interaction().AddMessage(MESSAGE_CONNECTING_LOGIN_DIALOG, 0, 0);
	}
	Interaction().SetActionState(ACTIONSTATE_NONE);
}

// --- TCharacterListDialog ------------------------------------------------------

// The selection is the character played last while still in the game,
// else the first.
TCharacterListDialog::TCharacterListDialog()
{
	Timer = nullptr;
	TComponent::SetSize(SkinProperties().CharacterListDialogWidth, SkinProperties().CharacterListDialogHeight);
	TLabel *Label = new TLabel(SkinProperties().Dialog.TextFont, TextSelectCharacter);
	InsertChild(Label);
	SetChildArea(Label, SkinProperties().CharacterListDialogLabel);
	ListBox = new TListBox(NoCallback, TCallback(this, 1));
	InsertChild(ListBox);
	SetChildArea(ListBox, SkinProperties().CharacterListDialogList);
	const int Characters = Session().GetAccountCharacters();
	for (int i = 0; i < Characters; i++) {
		TFixedString<372> Line;
		Line[0] = 0;
		Line.Format("{} ({})", Session().GetCharacterName(i), Session().GetCharacterWorld(i));
		ListBox->AddLine(Line);
	}
	if (Session().GetConnectionState() == CONNECTION_IN_GAME && Session().GetActiveCharacter() < Characters)
		ListBox->SetSelection(Session().GetActiveCharacter());
	else
		ListBox->SetSelection(0);
	TFixedString<256> Status;
	const int PremiumDays = Session().GetPremiumDays();
	if (PremiumDays == 0) {
		Status.Format("<font=4><red={}><green={}><blue={}>Account Status:\nFree Account",
			SkinProperties().Dialog.TextFont.Color.R, SkinProperties().Dialog.TextFont.Color.G,
			SkinProperties().Dialog.TextFont.Color.B);
	} else if (PremiumDays == PREMIUM_DAYS_GRATIS) {
		Status.Format("<font=4><red={}><green={}><blue={}>Account Status:\nGratis Premium Account\n",
			SkinProperties().Dialog.TextFont.Color.R, SkinProperties().Dialog.TextFont.Color.G,
			SkinProperties().Dialog.TextFont.Color.B);
	} else if (PremiumDays < 14) {
		Status.Format(
			"<font=4><red={}><green={}><blue={}>Account Status:\nPremium Account (<red={}><green={}><blue={}>{} day{} left<red={}><green={}><blue={}>)",
			SkinProperties().Dialog.TextFont.Color.R, SkinProperties().Dialog.TextFont.Color.G,
			SkinProperties().Dialog.TextFont.Color.B, 248, 96, 96, PremiumDays, PremiumDays < 2 ? "" : "s",
			SkinProperties().Dialog.TextFont.Color.R, SkinProperties().Dialog.TextFont.Color.G,
			SkinProperties().Dialog.TextFont.Color.B);
	} else {
		Status.Format("<font=4><red={}><green={}><blue={}>Account Status:\nPremium Account ({} day{} left)",
			SkinProperties().Dialog.TextFont.Color.R, SkinProperties().Dialog.TextFont.Color.G,
			SkinProperties().Dialog.TextFont.Color.B, PremiumDays, PremiumDays < 2 ? "" : "s");
	}
	TFormattedText *StatusText = new TFormattedText(Status);
	InsertChild(StatusText);
	SetChildArea(StatusText, SkinProperties().CharacterListDialogStatus);
	Arrange();
}

// Every click starts the timeout again.
bool TCharacterListDialog::LeftButtonDown(int x, int y, int Flags)
{
	SetTimeout(Seconds);
	return TWindow::LeftButtonDown(x, y, Flags);
}

bool TCharacterListDialog::RightButtonUp(int x, int y, int Flags)
{
	SetTimeout(Seconds);
	return TWindow::RightButtonUp(x, y, Flags);
}

bool TCharacterListDialog::MouseWheel(int x, int y, int Code)
{
	SetTimeout(Seconds);
	return TWindow::MouseWheel(x, y, Code);
}

void TCharacterListDialog::PositionChanged()
{
	SetTimeout(Seconds);
}

// Another key stops the timer before the list gets it; SetTimeout starts it
// again.
void TCharacterListDialog::KeyPress(int Key)
{
	if (Key == KEY_RETURN) {
		HandleEvent(1);
	} else if (Key == KEY_ESCAPE) {
		HandleEvent(EVENT_CANCEL);
	} else {
		Timer.reset();
		Timer = nullptr;
		ListBox->KeyPress(Key);
	}
	SetTimeout(Seconds);
}

// OK (1) or a double click enters the game with the selected character
// (logging out of a running game first).
void TCharacterListDialog::HandleEvent(int Event)
{
	if (Event == 1) {
		const int Selection = ListBox->GetSelection();
		if (Selection >= 0) {
			Session().SetActiveCharacter(Selection);
			if (Session().GetConnectionState() == CONNECTION_IN_GAME
				|| Session().GetConnectionState() == CONNECTION_GAME_LOGIN_ANSWERED) {
				Interaction().AddMessage(MESSAGE_RECONNECT, 0, 0);
				Communication().SendLogout();
			} else {
				Interaction().AddMessage(MESSAGE_CONNECT_GAME_SERVER, 0, 0);
				Interaction().AddMessage(MESSAGE_CONNECTING_GAME_DIALOG, 0, 0);
			}
		}
	} else if (Event == EVENT_TIMER && !Timer->IsExpired()) {
		return;
	}
	Interaction().SetActionState(ACTIONSTATE_NONE);
}

void TCharacterListDialog::SetTimeout(int seconds)
{
	Timer.reset();
	Timer.reset(new TTimer(seconds, TCallback(this, EVENT_TIMER)));
	Seconds = seconds;
}

// --- TMoveObjectsDialog ---------------------------------------------------------

TMoveObjectsDialog::TMoveObjectsDialog()
{
	LastDigit = 0;
	DraggedObject = *Interaction().GetDragObject(&SourceIndex, &SourceX, &SourceY, &SourceZ);
	Interaction().GetDragTarget(&DestinationX, &DestinationY, &DestinationZ);
	PATELLA_ASSERT(DraggedObject!=0);
	PATELLA_ASSERT_VALUES(In(DraggedObject.Data,1,100), DraggedObject.Data, DraggedObject);
	TComponent::SetSize(SkinProperties().MoveObjectsDialogWidth, SkinProperties().MoveObjectsDialogHeight);
	TLabel *Label = new TLabel(0, 0, SkinProperties().Dialog.TextFont, TextSetNumberOfItems);
	InsertChild(Label);
	SetChildArea(Label, SkinProperties().MoveObjectsDialogLabel);
	ScrollBar = new THorizontalScrollBar(1, DraggedObject.Data, DraggedObject.Data, 11, 1, NoCallback);
	InsertChild(ScrollBar);
	SetChildArea(ScrollBar, SkinProperties().MoveObjectsDialogScrollBar);
	Arrange();
}

// The pile is drawn with the chosen count; the cumulative pattern
// is computed and not used.
void TMoveObjectsDialog::Draw(int Surface, int x, int y)
{
	DraggedObject.Data = ScrollBar->Range->Value;
	int PatternX = 1;
	int PatternY = 1;
	if (ObjectTypes().GetObjectFlag(DraggedObject, CUMULATIVE))
		ObjectTypes().GetCumulativePattern(DraggedObject, &PatternX, &PatternY);
	Graphics().DrawObject(Surface, SkinProperties().MoveObjectsDialogObject.x + x, SkinProperties().MoveObjectsDialogObject.y + y, 32, DraggedObject,
		TRGBColor(0, 0, 0), TRect(SkinProperties().MoveObjectsDialogObject.x + x, SkinProperties().MoveObjectsDialogObject.y + y, 32, 32),
		SkinProperties().ObjectCountFont, true);
	TWindow::Draw(Surface, x, y);
}

// Digits type the count (the last two digits); PageUp/PageDown change it
// by 10, Home/End and the arrow keys as they do in a list.
void TMoveObjectsDialog::KeyPress(int Key)
{
	if (Key == KEY_RETURN) {
		HandleEvent(1);
	} else if (Key == KEY_ESCAPE) {
		HandleEvent(EVENT_CANCEL);
	} else if (Key >= '0' && Key <= '9') {
		ScrollBar->Range->SetValue(LastDigit * 10 + Key - '0');
		LastDigit = Key - '0';
	} else if (Key == KEY_PAGE_UP) {
		ScrollBar->Range->SetValue(ScrollBar->Range->Value + 10);
	} else if (Key == KEY_PAGE_DOWN) {
		ScrollBar->Range->SetValue(ScrollBar->Range->Value - 10);
	} else if (Key == KEY_HOME) {
		ScrollBar->Range->SetValue(ScrollBar->Range->Max);
	} else if (Key == KEY_END) {
		ScrollBar->Range->SetValue(1);
	} else if (Key == KEY_UP) {
		ScrollBar->Range->SetValue(ScrollBar->Range->Value + 1);
	} else if (Key == KEY_DOWN) {
		ScrollBar->Range->SetValue(ScrollBar->Range->Value - 1);
	} else {
		ScrollBar->KeyPress(Key);
	}
}

void TMoveObjectsDialog::HandleEvent(int Event)
{
	if (Event == 1) {
		const int Count = ScrollBar->Range->Value;
		if (Count > 0)
			Communication().SendMoveObject(SourceX, SourceY, SourceZ, DraggedObject.Type, SourceIndex, DestinationX,
				DestinationY, DestinationZ, Count);
	}
	Interaction().SetActionState(ACTIONSTATE_NONE);
}

// --- TOutfitDialog ------------------------------------------------------------------

namespace {

// The colour of an outfit colour button.
inline TRGBColor OutfitColor(int Color)
{
	int R, G, B;
	GetOutfitColor(Color, &R, &G, &B);
	return TRGBColor(R, G, B);
}

// Patella-Plus: the addons an outfit has, by its pattern rows (Tibia.exe 8.00 FUN_004ee9f0): one, two or three.
int AddonMask(int OutfitType)
{
	switch (ObjectTypes().GetOutfitPatternHeight(OutfitType)) {
	case 2:
		return 1;
	case 3:
		return 3;
	case 4:
		return 7;
	default:
		return 0;
	}
}

} // namespace

// The colour buttons are laid out in rows of 19 from
// SkinProperties.OutfitDialogColorButtons; the head is the first part shown.
TOutfitDialog::TOutfitDialog(const int *Data, const char *Names)
{
	PATELLA_ASSERT(Data!=nullptr);
	Outfit = Data[0];
	if (Data[5] == OUTFIT_LIST && Names != nullptr) {
		// Patella-Plus: 8.00's list (ReceiveOutfit), starting at the outfit worn where it is in the list.
		for (int i = 0; i < Data[6]; i++) {
			ListTypes.push_back(Data[8 + 2 * i]);
			ListAddons.push_back(Data[9 + 2 * i]);
			ListNames.emplace_back(Names + 32 * i);
			if (Data[8 + 2 * i] == Outfit)
				ListIndex = i;
		}
		Outfit = ListTypes[static_cast<std::size_t>(ListIndex)];
		FirstOutfit = Outfit;
		LastOutfit = Outfit;
	} else {
		FirstOutfit = Data[5];
		LastOutfit = Data[6];
	}
	Limit(&Outfit, FirstOutfit, LastOutfit);
	Colors[0] = Data[1];
	Colors[1] = Data[2];
	Colors[2] = Data[3];
	Colors[3] = Data[4];
	if (!ListTypes.empty()) {
		BuildListLayout(Data[7]);
		return;
	}
	TComponent::SetSize(SkinProperties().OutfitDialogWidth, SkinProperties().OutfitDialogHeight);
	OutfitIcon = new TOutfitIcon(Outfit, DIRECTION_SOUTH, Colors.data(), &SkinProperties().OutfitDialogIconHighlight);
	TBorder *Border = new TBorder(OutfitIcon, SKIN_NONE, SKIN_FRAME_EDGE_TOP, SKIN_NONE, SKIN_FRAME_EDGE_LEFT, SKIN_FRAME_EDGE_RIGHT, SKIN_NONE, SKIN_FRAME_EDGE_BOTTOM, SKIN_NONE, SkinProperties().OutfitDialogIconBorder);
	InsertChild(Border);
	SetChildArea(Border, SkinProperties().OutfitDialogIcon);
	TTextButton *NextButton = new TTextButton(0, 0, "Next", TCallback(this, EVENT_OUTFIT_NEXT), nullptr);
	InsertChild(NextButton);
	SetChildPosition(NextButton, SkinProperties().OutfitDialogNextButton.x, SkinProperties().OutfitDialogNextButton.y);
	PartGroup.reset(new TRadioButtonGroup);
	for (int i = 0; i < 4; i++) {
		const char *PartName = "";
		switch (i) {
		case 0:
			PartName = "Head";
			break;
		case 1:
			PartName = "Body";
			break;
		case 2:
			PartName = "Legs";
			break;
		case 3:
			PartName = "Feet";
			break;
		default:
			break;
		}
		PartButtons[i] = new TTextButton(70, i * 25, PartName, TCallback(this, i + EVENT_OUTFIT_PART), nullptr);
		InsertChild(PartButtons[i]);
		SetChildPosition(PartButtons[i], SkinProperties().OutfitDialogPartButtons[i].x, SkinProperties().OutfitDialogPartButtons[i].y);
		PartButtons[i]->SetRadioButtonGroup(PartGroup.get());
	}
	ColorGroup.reset(new TRadioButtonGroup);
	for (int i = 0; i < 133; i++) {
		ColorButtons[i] = new TColorButton(0, 0, OutfitColor(i), SKIN_COLOR_BUTTON_UP, SKIN_COLOR_BUTTON_DOWN, TCallback(this, i + EVENT_OUTFIT_COLOR), nullptr);
		ColorButtons[i]->SetRadioButtonGroup(ColorGroup.get());
		InsertChild(ColorButtons[i]);
		SetChildPosition(ColorButtons[i], SkinProperties().OutfitDialogColorButtons.x, SkinProperties().OutfitDialogColorButtons.y);
		ColorButtons[i]->SetPosition(i % 19 * SkinProperties().OutfitDialogColorColumnWidth + ColorButtons[i]->OffsetX,
			i / 19 * SkinProperties().OutfitDialogColorRowHeight + ColorButtons[i]->OffsetY);
	}
	TLabel *Label = new TLabel(SkinProperties().Dialog.TextFont, TextChooseOutfit);
	InsertChild(Label);
	SetChildPosition(Label, SkinProperties().OutfitDialogLabel.x, SkinProperties().OutfitDialogLabel.y);
	PartGroup->Selected = PartButtons[0];
	HandleEvent(EVENT_OUTFIT_PART);
}

// Patella-Plus: 8.00's dialog (Tibia.exe 8.00 FUN_00488f00, its layout FUN_004a86c0): 413x227, the outfit framed at
// 0,0 (92x92), its name framed below, Prev. and Next, the parts Head, Primary, Secondary and Detail, the colours, the three
// addon boxes and the text. 8.60's (Tibia.exe 8.60 FUN_004988f0, its layout FUN_004b9ef0 from 0x64b6ec) is 461x251, the
// outfit 140x140, the arrow buttons "Previous outfit" and "Next outfit" (skins 70-73 of 8.60) on both sides of the name.
void TOutfitDialog::BuildListLayout(int Addons)
{
	const bool Arrows = patella::HasOutfitArrows(Preferences().GetClientVersion());
	const int IconSize = Arrows ? 140 : 92;
	const int PartX = Arrows ? 153 : 105;
	TComponent::SetSize(Arrows ? 461 : 413, Arrows ? 251 : 227);
	OutfitIcon = new TOutfitIcon(Outfit, DIRECTION_SOUTH, Colors.data(), &SkinProperties().OutfitDialogIconHighlight);
	OutfitIcon->Sized800 = true;
	TBorder *Border = new TBorder(OutfitIcon, SKIN_NONE, SKIN_FRAME_EDGE_TOP, SKIN_NONE, SKIN_FRAME_EDGE_LEFT, SKIN_FRAME_EDGE_RIGHT, SKIN_NONE, SKIN_FRAME_EDGE_BOTTOM, SKIN_NONE, 0);
	InsertChild(Border);
	SetChildArea(Border, TRect(0, 0, IconSize, IconSize));
	TFont NameFont = SkinProperties().Dialog.TextFont;
	NameFont.Alignment = CENTER_ALIGN;
	NameLabel = new TLabel(0, 0, 84, 12, NameFont, "", true);
	TBorder *NameBorder = new TBorder(NameLabel, SKIN_NONE, SKIN_FRAME_EDGE_TOP, SKIN_NONE, SKIN_FRAME_EDGE_LEFT, SKIN_FRAME_EDGE_RIGHT, SKIN_NONE, SKIN_FRAME_EDGE_BOTTOM, SKIN_NONE, 0);
	InsertChild(NameBorder);
	if (Arrows) {
		SetChildArea(NameBorder, TRect(24, 144, 92, 20));
		TSkinButton *PrevButton = new TSkinButton(0, 0, SKIN_PREVIOUS_OUTFIT_BUTTON_UP, SKIN_PREVIOUS_OUTFIT_BUTTON_DOWN, TCallback(this, EVENT_OUTFIT_PREV), "Previous outfit", false);
		InsertChild(PrevButton);
		SetChildPosition(PrevButton, 0, 144);
		TSkinButton *NextButton = new TSkinButton(0, 0, SKIN_NEXT_OUTFIT_BUTTON_UP, SKIN_NEXT_OUTFIT_BUTTON_DOWN, TCallback(this, EVENT_OUTFIT_NEXT), "Next outfit", false);
		InsertChild(NextButton);
		SetChildPosition(NextButton, 120, 144);
	} else {
		SetChildArea(NameBorder, TRect(0, 96, 92, 20));
		TTextButton *PrevButton = new TTextButton(0, 0, "Prev.", TCallback(this, EVENT_OUTFIT_PREV), nullptr);
		InsertChild(PrevButton);
		SetChildPosition(PrevButton, 0, 120);
		TTextButton *NextButton = new TTextButton(0, 0, "Next", TCallback(this, EVENT_OUTFIT_NEXT), nullptr);
		InsertChild(NextButton);
		SetChildPosition(NextButton, 49, 120);
	}
	PartGroup.reset(new TRadioButtonGroup);
	const std::array<const char *, 4> PartNames{"Head", "Primary", "Secondary", "Detail"};
	for (int i = 0; i < 4; i++) {
		PartButtons[i] = new TTextButton(0, 0, PartNames[static_cast<std::size_t>(i)], TCallback(this, i + EVENT_OUTFIT_PART), nullptr);
		InsertChild(PartButtons[i]);
		SetChildPosition(PartButtons[i], PartX, i * 24);
		PartButtons[i]->SetRadioButtonGroup(PartGroup.get());
	}
	ColorGroup.reset(new TRadioButtonGroup);
	for (int i = 0; i < 133; i++) {
		ColorButtons[i] = new TColorButton(0, 0, OutfitColor(i), SKIN_COLOR_BUTTON_UP, SKIN_COLOR_BUTTON_DOWN, TCallback(this, i + EVENT_OUTFIT_COLOR), nullptr);
		ColorButtons[i]->SetRadioButtonGroup(ColorGroup.get());
		InsertChild(ColorButtons[i]);
		SetChildPosition(ColorButtons[i], Arrows ? 215 : 167, 0);
		ColorButtons[i]->SetPosition(i % 19 * SkinProperties().OutfitDialogColorColumnWidth + ColorButtons[i]->OffsetX,
			i / 19 * SkinProperties().OutfitDialogColorRowHeight + ColorButtons[i]->OffsetY);
	}
	for (std::size_t i = 0; i < AddonBoxes.size(); i++) {
		TFixedString<8> Caption;
		Caption.Format("Addon {}", i + 1);
		AddonBoxes[i] = new TCheckBox(Caption);
		InsertChild(AddonBoxes[i]);
		SetChildArea(AddonBoxes[i], TRect(0, (Arrows ? 177 : 153) + static_cast<int>(i) * 26, IconSize, 22));
	}
	TLabel *Label = new TLabel(SkinProperties().Dialog.TextFont, TextSelectOutfit800);
	InsertChild(Label);
	SetChildPosition(Label, PartX, 105);
	PartGroup->Selected = PartButtons[0];
	HandleEvent(EVENT_OUTFIT_PART);
	ShowListOutfit(Addons);
	Arrange(); // the children's frames (the addon boxes') at their sizes
}

// Patella-Plus: the list's outfit ListIndex, its name and the addon boxes it may wear, checked by Addons.
void TOutfitDialog::ShowListOutfit(int Addons)
{
	const std::size_t Index = static_cast<std::size_t>(ListIndex);
	Outfit = ListTypes[Index];
	OutfitIcon->SetOutfit(Outfit);
	NameLabel->SetText(ListNames[Index].c_str(), false);
	for (std::size_t i = 0; i < AddonBoxes.size(); i++) {
		const bool Available = (ListAddons[Index] & AddonMask(Outfit) & (1 << i)) != 0;
		AddonBoxes[i]->SetEnabled(Available);
		AddonBoxes[i]->SetChecked(Available && (Addons & (1 << i)) != 0);
	}
	OutfitIcon->SetAddons(GetAddons());
	OutfitIcon->Arrange();
}

int TOutfitDialog::GetAddons() const
{
	int Addons = 0;
	for (std::size_t i = 0; i < AddonBoxes.size(); i++)
		if (AddonBoxes[i] != nullptr && AddonBoxes[i]->IsChecked())
			Addons |= 1 << i;
	return Addons;
}

// Patella-Plus: the icon wears the addons checked.
void TOutfitDialog::Draw(int Surface, int x, int y)
{
	if (!ListTypes.empty())
		OutfitIcon->SetAddons(GetAddons());
	TWindow::Draw(Surface, x, y);
}

// A part button selects the colour button of its colour; the loop runs
// over 216 colours and reads past the 133 buttons (into the members
// after them) when a part has a higher colour (kept).
void TOutfitDialog::HandleEvent(int Event)
{
	if (Event >= EVENT_OUTFIT_PART && Event <= EVENT_OUTFIT_PART_LAST) {
		Part = Event - EVENT_OUTFIT_PART;
		for (int i = 0; i < 216; i++) {
			if (Colors[Part] == i)
				ColorGroup->Selected = ColorButtons[i];
		}
	} else if (Event >= EVENT_OUTFIT_COLOR && Event <= EVENT_OUTFIT_COLOR_LAST) {
		Colors[Part] = Event - EVENT_OUTFIT_COLOR;
		OutfitIcon->SetColor(Part + 1, Colors[Part]);
		OutfitIcon->Arrange();
	} else if ((Event == EVENT_OUTFIT_NEXT || Event == EVENT_OUTFIT_PREV) && !ListTypes.empty()) {
		const int Count = static_cast<int>(ListTypes.size());
		ListIndex = (ListIndex + (Event == EVENT_OUTFIT_NEXT ? 1 : Count - 1)) % Count;
		ShowListOutfit(GetAddons());
	} else if (Event == EVENT_OUTFIT_NEXT) {
		Outfit++;
		if (Outfit > LastOutfit)
			Outfit = FirstOutfit;
		OutfitIcon->SetOutfit(Outfit);
		OutfitIcon->Arrange();
	} else if (Event == 1) {
		Communication().SendOutfit(Outfit, Colors.data(), GetAddons());
		Interaction().SetActionState(ACTIONSTATE_NONE);
	} else if (Event == EVENT_CANCEL) {
		Interaction().SetActionState(ACTIONSTATE_NONE);
	}
}

// --- TQuestLogDialog, TQuestLineDialog, TDeathDialog (Patella-Plus) ------------------

namespace {
constexpr int EVENT_QUEST_SELECT = 11; // a quest or a mission selected (8.00's event 0xb)
} // namespace

// Tibia.exe 8.00 FUN_0048b130: 300x268, the list all of it (its layout, FUN_004a86c0); SelectedQuest is selected again.
TQuestLogDialog::TQuestLogDialog(int _SelectedQuest)
{
	SelectedQuest = _SelectedQuest;
	ShownChanges = Communication().QuestLogChanges;
	TComponent::SetSize(300, 268);
	ListBox = new TListBox(TCallback(this, EVENT_QUEST_SELECT), NoCallback);
	InsertChild(ListBox);
	SetChildArea(ListBox, TRect(0, 0, 0, 268));
	Fill();
	Arrange();
}

// The kept quests, " (completed)" after the finished ones (Tibia.exe 8.00 FUN_0047f4c0), the selected one again.
void TQuestLogDialog::Fill()
{
	ListBox->Clear();
	const std::vector<TQuestEntry> &Quests = Communication().QuestLog;
	for (std::size_t i = 0; i < Quests.size(); i++) {
		TFixedString<80> Line;
		Line.Format("{}{}", Quests[i].Name, Quests[i].Completed ? " (completed)" : "");
		ListBox->AddLine(Line);
		if (Quests[i].ID == SelectedQuest)
			ListBox->SetSelection(static_cast<int>(i));
	}
}

void TQuestLogDialog::Draw(int Surface, int x, int y)
{
	if (ShownChanges != Communication().QuestLogChanges) {
		ShownChanges = Communication().QuestLogChanges;
		Fill();
	}
	TWindow::Draw(Surface, x, y);
}

// Show (1) asks for the selected quest's missions and opens them; Close (2) closes (Tibia.exe 8.00 FUN_0047fa10).
void TQuestLogDialog::HandleEvent(int Event)
{
	if (Event == EVENT_QUEST_SELECT) {
		const int Selected = ListBox->GetSelection();
		const std::vector<TQuestEntry> &Quests = Communication().QuestLog;
		if (Selected >= 0 && Selected < static_cast<int>(Quests.size()))
			SelectedQuest = Quests[static_cast<std::size_t>(Selected)].ID;
		return;
	}
	if (Event == 1) {
		if (SelectedQuest < 0)
			return;
		Interaction().SetActionState(ACTIONSTATE_NONE);
		Communication().SendRequestQuestLine(SelectedQuest);
		Interaction().AddMessage(MESSAGE_QUEST_LINE_DIALOG, SelectedQuest, 0);
		return;
	}
	Interaction().SetActionState(ACTIONSTATE_NONE);
}

// Tibia.exe 8.00 FUN_0048b3a0: 300x258, the quest's name, the missions and the selected one's description (its layout,
// FUN_004a86c0).
TQuestLineDialog::TQuestLineDialog(int _QuestID)
{
	QuestID = _QuestID;
	ShownChanges = Communication().QuestLineChanges;
	TComponent::SetSize(300, 258);
	const char *Name = "";
	for (const TQuestEntry &Quest : Communication().QuestLog)
		if (Quest.ID == QuestID)
			Name = Quest.Name;
	NameLabel = new TLabel(0, 0, SkinProperties().Dialog.TextFont, Name);
	InsertChild(NameLabel);
	SetChildArea(NameLabel, TRect(0, 0, 0, 14));
	ListBox = new TListBox(TCallback(this, EVENT_QUEST_SELECT), NoCallback);
	InsertChild(ListBox);
	SetChildArea(ListBox, TRect(0, 18, 0, 118));
	Description = new TEditText(200, true);
	InsertChild(Description);
	SetChildArea(Description, TRect(0, 140, 0, 118));
	Fill();
	Arrange();
}

// The kept missions, if they are this quest's (Tibia.exe 8.00 FUN_00480240).
void TQuestLineDialog::Fill()
{
	ListBox->Clear();
	Description->SetText("", false);
	if (Communication().QuestLineID != QuestID)
		return;
	for (const TMissionEntry &Mission : Communication().QuestLine)
		ListBox->AddLine(Mission.Name);
}

void TQuestLineDialog::Draw(int Surface, int x, int y)
{
	if (ShownChanges != Communication().QuestLineChanges) {
		ShownChanges = Communication().QuestLineChanges;
		Fill();
	}
	TWindow::Draw(Surface, x, y);
}

// A mission selected shows its description; Close (1) goes back to the quest log with this quest selected (Tibia.exe
// 8.00 FUN_004806f0).
void TQuestLineDialog::HandleEvent(int Event)
{
	if (Event == EVENT_QUEST_SELECT) {
		const int Selected = ListBox->GetSelection();
		const std::vector<TMissionEntry> &Missions = Communication().QuestLine;
		if (Communication().QuestLineID == QuestID && Selected >= 0 && Selected < static_cast<int>(Missions.size()))
			Description->SetText(Missions[static_cast<std::size_t>(Selected)].Description, false);
		return;
	}
	Interaction().SetActionState(ACTIONSTATE_NONE);
	Interaction().AddMessage(MESSAGE_QUEST_LOG_DIALOG, QuestID, 0);
}

TDeathDialog::TDeathDialog()
{
	TLabel *Label = new TLabel(0, 0, SkinProperties().Dialog.TextFont,
		"Alas! Brave adventurer, you have met a sad fate.\nBut do not despair, for the gods will bring you back\ninto the world in exchange for a small sacrifice.\n\nSimply click on 'Ok' to resume your journeys in Tibia!"); // 8.00's
	InsertChild(Label);
	Fit(false);
}

// Ok and Cancel both log out (Tibia.exe 8.00 FUN_004c2690, 8.60 FUN_004d4ea0: events 0x1fe and 0x1fa, SendLogout); Ok
// also asks for the reconnect (MESSAGE_RECONNECT, 8.00's message 0x41, 8.60's 0x4d): the game login again when the
// server has closed the connection within 5 seconds (Control.cpp's ConnectionClosed), the login at once when it is
// already closed.
void TDeathDialog::HandleEvent(int Event)
{
	Interaction().SetActionState(ACTIONSTATE_NONE);
	Communication().SendLogout();
	if (Event == 1)
		Interaction().AddMessage(MESSAGE_RECONNECT, 0, 0);
}

// --- TTextDialog ----------------------------------------------------------------

// A read-only text keeps its scroll position (SetText's second
// argument).
TTextDialog::TTextDialog(int MaximumLength, const char *Text, uint32 _ObjectNumber, TObject _Obj,
	const char *Description)
{
	PATELLA_ASSERT(Text!=nullptr);
	ObjectNumber = _ObjectNumber;
	Obj = _Obj;
	// Patella-Plus: 8.00's description is 14 pixels taller (the writer and the date), the text below it.
	const int Extra = patella::HasWritingDate(Preferences().GetClientVersion()) ? 14 : 0;
	TRect TextArea = SkinProperties().TextDialogText;
	TextArea.y += Extra;
	TRect DescriptionArea = SkinProperties().TextDialogDescription;
	DescriptionArea.height += Extra;
	TComponent::SetSize(SkinProperties().TextDialogWidth, SkinProperties().TextDialogHeight + Extra);
	const bool ReadOnly = !ObjectTypes().GetObjectFlag(Obj, WRITE)
		&& !(ObjectTypes().GetObjectFlag(Obj, WRITEONCE) && strlen(Text) == 0);
	EditText = new TEditText(MaximumLength, ReadOnly);
	InsertChild(EditText);
	SetChildArea(EditText, TextArea);
	EditText->SetActive(true);
	EditText->SetText(Text, ReadOnly);
	ObjectIcon = new TObjectIcon(Obj, &SkinProperties().TextDialogObjectHighlight, false);
	InsertChild(ObjectIcon);
	SetChildArea(ObjectIcon, SkinProperties().TextDialogObjectIcon);
	if (Description != nullptr) {
		TLabel *Label = new TLabel(SkinProperties().Dialog.TextFont, Description);
		InsertChild(Label);
		SetChildArea(Label, DescriptionArea);
	}
	Arrange();
}

void TTextDialog::HandleEvent(int Event)
{
	if (Event == 1)
		Communication().SendEditText(ObjectNumber, EditText->Text.get());
	Interaction().SetActionState(ACTIONSTATE_NONE);
}

// --- TEditListDialog ----------------------------------------------------------

TEditListDialog::TEditListDialog(int MaxLength, const char *Text, int _Type, uint32 _Identifier,
	const char *Description)
{
	PATELLA_ASSERT(Text!=nullptr);
	PATELLA_ASSERT_VALUES((int)strlen(Text)<MaxLength, strlen(Text), MaxLength);
	Type = _Type;
	Identifier = _Identifier;
	TComponent::SetSize(SkinProperties().EditListDialogWidth, SkinProperties().EditListDialogHeight);
	EditText = new TEditText(MaxLength - 1, false);
	InsertChild(EditText);
	SetChildArea(EditText, SkinProperties().EditListDialogText);
	EditText->SetActive(true);
	EditText->SetText(Text, false);
	DrawingListLength = 1;
	DrawingList.reset(new TDrawing[1]);
	if (Description != nullptr) {
		TLabel *Label = new TLabel(SkinProperties().Dialog.TextFont, Description);
		InsertChild(Label);
		SetChildArea(Label, SkinProperties().EditListDialogDescription);
	}
	Arrange();
}

// The children keep their areas (TWindow::Arrange is not called).
void TEditListDialog::Arrange()
{
	DrawingList[0] = TDrawing(SKIN_EDIT_LIST_PICTURE, SkinProperties().EditListDialogPicture.x, SkinProperties().EditListDialogPicture.y, Skins()[SKIN_EDIT_LIST_PICTURE].width,
		Skins()[SKIN_EDIT_LIST_PICTURE].height, 0, 0);
}

void TEditListDialog::HandleEvent(int Event)
{
	if (Event == 1)
		Communication().SendEditHouseText(Type, Identifier, EditText->Text.get());
	Interaction().SetActionState(ACTIONSTATE_NONE);
}

// --- TIgnoreListDialog --------------------------------------------------------

// Talk.cpp's lists come as one text with a name on every line; the names
// are sorted, each into an entry and a line.
TIgnoreListDialog::TIgnoreListDialog()
	: IgnoreEntries(0, 9, 10), WhiteEntries(0, 9, 10)
{
	TComponent::SetSize(SkinProperties().IgnoreListDialog.Width, SkinProperties().IgnoreListDialog.Height);
	IgnoreListCheckBox = new TCheckBox("Activate Ignore List");
	InsertChild(IgnoreListCheckBox);
	SetChildArea(IgnoreListCheckBox, SkinProperties().IgnoreListDialog.IgnoreListCheckBox);
	TLabel *Label = new TLabel(SkinProperties().Dialog.TextFont, TextCharactersToIgnore);
	InsertChild(Label);
	SetChildArea(Label, SkinProperties().IgnoreListDialog.IgnoreListLabel);
	IgnoreList = new TFontListBox(TCallback(this, EVENT_LIST_SELECTED), NoCallback);
	IgnoreList->SetEditable(true);
	InsertChild(IgnoreList);
	SetChildArea(IgnoreList, SkinProperties().IgnoreListDialog.IgnoreList);
	AddIgnoreButton = new TTextButton(SkinProperties().IgnoreListDialog.AddIgnoreButton.x, SkinProperties().IgnoreListDialog.AddIgnoreButton.y, "Add",
		SKIN_SMALL_BUTTON_UP, SKIN_SMALL_BUTTON_DOWN, TCallback(this, EVENT_IGNORE_ADD), nullptr);
	InsertChild(AddIgnoreButton);
	DeleteIgnoreButton = new TTextButton(SkinProperties().IgnoreListDialog.DeleteIgnoreButton.x, SkinProperties().IgnoreListDialog.DeleteIgnoreButton.y,
		"Delete", SKIN_SMALL_BUTTON_UP, SKIN_SMALL_BUTTON_DOWN, TCallback(this, EVENT_IGNORE_DELETE), nullptr);
	InsertChild(DeleteIgnoreButton);
	IgnorePermanently = new TCheckBox("Ignore Permanently");
	InsertChild(IgnorePermanently);
	SetChildArea(IgnorePermanently, SkinProperties().IgnoreListDialog.IgnorePermanently);
	Label = new TLabel(SkinProperties().Dialog.TextFont, TextGlobalIgnoreSettings);
	InsertChild(Label);
	SetChildArea(Label, SkinProperties().IgnoreListDialog.GlobalIgnoreLabel);
	IgnoreYelling = new TCheckBox("Ignore Yelling");
	InsertChild(IgnoreYelling);
	SetChildArea(IgnoreYelling, SkinProperties().IgnoreListDialog.IgnoreYelling);
	IgnorePrivate = new TCheckBox("Ignore Private Messages");
	InsertChild(IgnorePrivate);
	SetChildArea(IgnorePrivate, SkinProperties().IgnoreListDialog.IgnorePrivate);
	IgnoreListCheckBox->SetChecked(Talk().GetIgnoreListEnabled());
	IgnoreYelling->SetChecked(Talk().IsModeIgnored(TALK_YELL));
	IgnorePrivate->SetChecked(Talk().IsModeIgnored(TALK_PRIVATE_MESSAGE));
	char *Text = Talk().GetIgnoreListText();
	if (Text != nullptr) {
		const int Length = (int)strlen(Text);
		int AllocationNumber = 0;
		for (int i = 0; i < Length; i++) {
			if (Text[i] == '\n')
				AllocationNumber++;
		}
		char **Names = new char *[AllocationNumber];
		memset(static_cast<void *>(Names), 0, AllocationNumber * sizeof(char *));
		int Number = 0;
		bool NewLine = true;
		for (int i = 0; i < Length; i++) {
			if (Text[i] == '\n') {
				Text[i] = 0;
				NewLine = true;
			} else if (NewLine) {
				PATELLA_ASSERT_VALUES(Number < AllocationNumber, Number, AllocationNumber);
				Names[Number] = Text + i;
				Number++;
				NewLine = false;
			}
		}
		qsort(static_cast<void *>(Names), Number, sizeof(char *), CompareNames);
		for (int i = 0; i < Number; i++) {
			CopyString(patella::TSpan<char>(IgnoreEntries(i).Name.Chars).first(29), Names[i]);
			IgnoreEntries(i).Permanent = Talk().IsPermanentIgnore(Names[i]);
			TFont Font;
			if (IgnoreEntries(i).Permanent)
				Font.Color = SkinProperties().IgnoreListDialog.PermanentColor;
			IgnoreList->AddLine(Names[i], Font);
		}
		delete[] Names;
		if (Number > 0)
			IgnoreList->SetSelection(0);
	}
	if (Text != nullptr)
		delete[] Text;
	WhiteListCheckBox = new TCheckBox("Activate White List");
	InsertChild(WhiteListCheckBox);
	SetChildArea(WhiteListCheckBox, SkinProperties().IgnoreListDialog.WhiteListCheckBox);
	Label = new TLabel(SkinProperties().Dialog.TextFont, TextCharactersToAllow);
	InsertChild(Label);
	SetChildArea(Label, SkinProperties().IgnoreListDialog.WhiteListLabel);
	WhiteList = new TFontListBox(TCallback(this, EVENT_LIST_SELECTED), NoCallback);
	WhiteList->SetEditable(true);
	InsertChild(WhiteList);
	SetChildArea(WhiteList, SkinProperties().IgnoreListDialog.WhiteList);
	AddWhiteButton = new TTextButton(SkinProperties().IgnoreListDialog.AddWhiteButton.x, SkinProperties().IgnoreListDialog.AddWhiteButton.y, "Add",
		SKIN_SMALL_BUTTON_UP, SKIN_SMALL_BUTTON_DOWN, TCallback(this, EVENT_WHITELIST_ADD), nullptr);
	InsertChild(AddWhiteButton);
	DeleteWhiteButton = new TTextButton(SkinProperties().IgnoreListDialog.DeleteWhiteButton.x, SkinProperties().IgnoreListDialog.DeleteWhiteButton.y,
		"Delete", SKIN_SMALL_BUTTON_UP, SKIN_SMALL_BUTTON_DOWN, TCallback(this, EVENT_WHITELIST_DELETE), nullptr);
	InsertChild(DeleteWhiteButton);
	AllowPermanently = new TCheckBox("Allow Permanently");
	InsertChild(AllowPermanently);
	SetChildArea(AllowPermanently, SkinProperties().IgnoreListDialog.AllowPermanently);
	Label = new TLabel(SkinProperties().Dialog.TextFont, TextGlobalAllowSettings);
	InsertChild(Label);
	SetChildArea(Label, SkinProperties().IgnoreListDialog.GlobalAllowLabel);
	AllowBuddies = new TCheckBox("Allow VIPs to message you");
	InsertChild(AllowBuddies);
	SetChildArea(AllowBuddies, SkinProperties().IgnoreListDialog.AllowBuddies);
	WhiteListCheckBox->SetChecked(Talk().GetIgnoreEnabled());
	AllowBuddies->SetChecked(Talk().GetBuddyIgnore());
	Text = Talk().GetBuddyIgnoreText();
	if (Text != nullptr) {
		const int Length = (int)strlen(Text);
		int AllocationNumber = 0;
		for (int i = 0; i < Length; i++) {
			if (Text[i] == '\n')
				AllocationNumber++;
		}
		char **Names = new char *[AllocationNumber];
		memset(static_cast<void *>(Names), 0, AllocationNumber * sizeof(char *));
		int Number = 0;
		bool NewLine = true;
		for (int i = 0; i < Length; i++) {
			if (Text[i] == '\n') {
				Text[i] = 0;
				NewLine = true;
			} else if (NewLine) {
				PATELLA_ASSERT_VALUES(Number < AllocationNumber, Number, AllocationNumber);
				Names[Number] = Text + i;
				Number++;
				NewLine = false;
			}
		}
		qsort(static_cast<void *>(Names), Number, sizeof(char *), CompareNames);
		for (int i = 0; i < Number; i++) {
			CopyString(patella::TSpan<char>(WhiteEntries(i).Name.Chars).first(29), Names[i]);
			WhiteEntries(i).Permanent = Talk().IsPermanentBuddyIgnore(Names[i]);
			TFont Font;
			if (WhiteEntries(i).Permanent)
				Font.Color = SkinProperties().IgnoreListDialog.PermanentColor;
			WhiteList->AddLine(Names[i], Font);
		}
		delete[] Names;
		if (Number > 0)
			WhiteList->SetSelection(0);
	}
	if (Text != nullptr)
		delete[] Text;
	Arrange();
	HandleEvent(EVENT_LIST_SELECTED);
}

void TIgnoreListDialog::Arrange()
{
	TWindow::Arrange();
}

// OK (602) replaces Talk.cpp's lists with the lines of the list boxes
// (except empty lines and "new entry") and sets the global switches; OK
// then closes the dialog like every event not handled below. Add (709, 712)
// keeps the line being edited in its entry and appends "new entry" for
// editing; Delete (710, 713) removes the selected entry and rebuilds the
// list from the entries (the loops stop one short of the vector's last
// index, so they never see the entry moved last). A selection (11) shows
// the selected entries' permanent flags; it computes each entry once more
// without using it (kept).
void TIgnoreListDialog::HandleEvent(int Event)
{
	if (Event == EVENT_IGNORE_LIST_OK) {
		IgnoreList->StopEdit();
		Talk().ClearIgnoreList();
		for (int i = 0; i < IgnoreList->GetNumberOfLines(); i++) {
			TFont Font;
			const char *Name = IgnoreList->GetLine(i, &Font);
			if (strlen(Name) != 0 && strcmp(Name, "new entry") != 0)
				Talk().IgnoreName(Name, IgnoreEntries(i).Permanent);
		}
		Talk().SetIgnoreListEnabled(IgnoreListCheckBox->IsChecked());
		if (IgnoreYelling->IsChecked())
			Talk().IgnoreMode(TALK_YELL);
		else
			Talk().UnignoreMode(TALK_YELL);
		if (IgnorePrivate->IsChecked())
			Talk().IgnoreMode(TALK_PRIVATE_MESSAGE);
		else
			Talk().UnignoreMode(TALK_PRIVATE_MESSAGE);
		WhiteList->StopEdit();
		Talk().ClearBuddyIgnore();
		for (int i = 0; i < WhiteList->GetNumberOfLines(); i++) {
			TFont Font;
			const char *Name = WhiteList->GetLine(i, &Font);
			if (strlen(Name) != 0 && strcmp(Name, "new entry") != 0)
				Talk().AddBuddyIgnore(Name, WhiteEntries(i).Permanent);
		}
		Talk().SetIgnoreEnabled(WhiteListCheckBox->IsChecked());
		Talk().SetBuddyIgnore(AllowBuddies->IsChecked());
	}
	if (Event == EVENT_IGNORE_ADD) {
		WhiteList->StopEdit();
		IgnoreList->StopEdit();
		const int Selection = IgnoreList->GetSelection();
		if (Selection > -1) {
			TFont Font;
			const char *Name = IgnoreList->GetLine(Selection, &Font);
			IgnoreEntries(Selection).AssignName(Name);
			IgnoreEntries(Selection).Permanent = IgnorePermanently->IsChecked();
		}
		const TFont Font;
		TIgnoreEntry Entry;
		CopyString(Entry.Name.Chars, "new entry");
		IgnoreEntries(IgnoreList->GetNumberOfLines()) = Entry;
		IgnoreList->AddLine("new entry", Font);
		IgnoreList->SetSelection(IgnoreList->GetNumberOfLines() - 1);
		IgnorePermanently->SetChecked(false);
		IgnoreList->StartEdit();
	} else if (Event == EVENT_WHITELIST_ADD) {
		IgnoreList->StopEdit();
		WhiteList->StopEdit();
		const int Selection = WhiteList->GetSelection();
		if (Selection > -1) {
			TFont Font;
			const char *Name = WhiteList->GetLine(Selection, &Font);
			WhiteEntries(Selection).AssignName(Name);
			WhiteEntries(Selection).Permanent = AllowPermanently->IsChecked();
		}
		const TFont Font;
		TIgnoreEntry Entry;
		CopyString(Entry.Name.Chars, "new entry");
		WhiteEntries(WhiteList->GetNumberOfLines()) = Entry;
		WhiteList->AddLine("new entry", Font);
		WhiteList->SetSelection(WhiteList->GetNumberOfLines() - 1);
		AllowPermanently->SetChecked(false);
		WhiteList->StartEdit();
	} else if (Event == EVENT_IGNORE_DELETE) {
		IgnoreList->StopEdit();
		const int Selection = IgnoreList->GetSelection();
		if (Selection > -1) {
			TFont Font;
			const char *Name = IgnoreList->GetLine(Selection, &Font);
			IgnoreEntries(Selection).AssignName(Name);
			IgnoreEntries(Selection).Permanent = IgnorePermanently->IsChecked();
			IgnoreList->Clear();
			int i;
			for (i = 0; i < IgnoreEntries.max - IgnoreEntries.min; i++) {
				if (i >= Selection)
					IgnoreEntries(i) = IgnoreEntries(i + 1);
			}
			IgnoreEntries(i).Name[0] = 0;
			for (i = 0; i < IgnoreEntries.max - IgnoreEntries.min; i++) {
				if (IgnoreEntries(i).Name.Length() != 0) {
					TFont LineFont;
					if (IgnoreEntries(i).Permanent)
						LineFont.Color = SkinProperties().IgnoreListDialog.PermanentColor;
					IgnoreList->AddLine(IgnoreEntries(i).NameText(), LineFont);
				}
			}
		}
		IgnoreList->SetSelection(-1);
	} else if (Event == EVENT_WHITELIST_DELETE) {
		WhiteList->StopEdit();
		const int Selection = WhiteList->GetSelection();
		if (Selection > -1) {
			TFont Font;
			const char *Name = WhiteList->GetLine(Selection, &Font);
			WhiteEntries(Selection).AssignName(Name);
			WhiteEntries(Selection).Permanent = AllowPermanently->IsChecked();
			WhiteList->Clear();
			int i;
			for (i = 0; i < WhiteEntries.max - WhiteEntries.min; i++) {
				if (i >= Selection)
					WhiteEntries(i) = WhiteEntries(i + 1);
			}
			WhiteEntries(i).Name[0] = 0;
			for (i = 0; i < WhiteEntries.max - WhiteEntries.min; i++) {
				if (WhiteEntries(i).Name.Length() != 0) {
					TFont LineFont;
					if (WhiteEntries(i).Permanent)
						LineFont.Color = SkinProperties().IgnoreListDialog.PermanentColor;
					WhiteList->AddLine(WhiteEntries(i).NameText(), LineFont);
				}
			}
		}
		WhiteList->SetSelection(-1);
	} else if (Event == EVENT_LIST_SELECTED) {
		int Selection = IgnoreList->GetSelection();
		if (Selection != -1) {
			IgnoreEntries(Selection);
			IgnorePermanently->SetChecked(IgnoreEntries(Selection).Permanent);
		}
		Selection = WhiteList->GetSelection();
		if (Selection != -1) {
			WhiteEntries(Selection);
			AllowPermanently->SetChecked(WhiteEntries(Selection).Permanent);
		}
	} else {
		Interaction().SetActionState(ACTIONSTATE_NONE);
	}
}

// A click that changes a permanent check box recolours the selected line
// and stores the flag in its entry.
bool TIgnoreListDialog::LeftButtonUp(int x, int y, int Flags)
{
	const bool Result = TWindow::LeftButtonUp(x, y, Flags);
	int Selection = IgnoreList->GetSelection();
	if (Result && Selection > -1 && IgnoreEntries(Selection).Permanent != IgnorePermanently->IsChecked()) {
		TFont Font;
		IgnoreList->StopEdit();
		TFixedString<30> Name;
		CopyString(Name.Chars, IgnoreList->GetLine(Selection, &Font));
		TFont LineFont;
		if (IgnorePermanently->IsChecked())
			LineFont.Color = SkinProperties().IgnoreListDialog.PermanentColor;
		IgnoreList->SetLine(Selection, Name, LineFont);
		TIgnoreEntry Entry;
		Entry.Permanent = IgnorePermanently->IsChecked();
		CopyString(Entry.Name.Chars, Name);
		IgnoreEntries(Selection) = Entry;
	}
	Selection = WhiteList->GetSelection();
	if (Result && Selection > -1 && WhiteEntries(Selection).Permanent != AllowPermanently->IsChecked()) {
		TFont Font;
		WhiteList->StopEdit();
		TFixedString<30> Name;
		CopyString(Name.Chars, WhiteList->GetLine(Selection, &Font));
		TFont LineFont;
		if (AllowPermanently->IsChecked())
			LineFont.Color = SkinProperties().IgnoreListDialog.PermanentColor;
		WhiteList->SetLine(Selection, Name, LineFont);
		TIgnoreEntry Entry;
		Entry.Permanent = AllowPermanently->IsChecked();
		CopyString(Entry.Name.Chars, Name);
		WhiteEntries(Selection) = Entry;
	}
	return Result;
}

void TIgnoreListDialog::KeyPress(int Key)
{
	IgnoreList->KeyPress(Key);
	WhiteList->KeyPress(Key);
}

// --- TBugReportDialog ------------------------------------------------------------

TBugReportDialog::TBugReportDialog()
{
	TComponent::SetSize(SkinProperties().BugReportDialogWidth, SkinProperties().BugReportDialogHeight);
	EditText = new TEditText(1024, false);
	InsertChild(EditText);
	SetChildArea(EditText, SkinProperties().BugReportDialogText);
	TLabel *Label = new TLabel(SkinProperties().Dialog.TextFont, TextReportBugsOnly);
	InsertChild(Label);
	SetChildArea(Label, SkinProperties().BugReportDialogLabel);
	EditText->SetActive(true);
	Arrange();
}

void TBugReportDialog::HandleEvent(int Event)
{
	if (Event == 1) {
		const char *Text = EditText->Text.get();
		if (strlen(Text) != 0)
			Communication().SendBugReport(Text);
	}
	Interaction().SetActionState(ACTIONSTATE_NONE);
}

// --- TNewChannelDialog -----------------------------------------------------------

TNewChannelDialog::TNewChannelDialog(int _NumberOfChannels, const int *_ChannelIDs, const char (*ChannelNames)[30]) // NOLINT(modernize-avoid-c-arrays): Dialogs.h
{
	PATELLA_ASSERT(_ChannelIDs!=nullptr);
	PATELLA_ASSERT_VALUES(_NumberOfChannels>0, _NumberOfChannels);
	TComponent::SetSize(SkinProperties().NewChannelDialogWidth, SkinProperties().NewChannelDialogHeight);
	ListBox = new TListBox(NoCallback, TCallback(this, EVENT_NEW_CHANNEL_JOIN));
	TLabel *Label = new TLabel(SkinProperties().Dialog.TextFont, TextSelectChannel);
	InsertChild(ListBox);
	InsertChild(Label);
	SetChildArea(ListBox, SkinProperties().NewChannelDialogList);
	SetChildArea(Label, SkinProperties().NewChannelDialogListLabel);
	NameEdit = new TEditLine(29, false);
	Label = new TLabel(SkinProperties().Dialog.TextFont, TextOpenPrivateChannel);
	InsertChild(NameEdit);
	InsertChild(Label);
	SetChildArea(NameEdit, SkinProperties().NewChannelDialogName);
	SetChildArea(Label, SkinProperties().NewChannelDialogNameLabel);
	NumberOfChannels = _NumberOfChannels;
	ChannelIDs.reset(new int[_NumberOfChannels]);
	for (int i = 0; i < NumberOfChannels; i++) {
		ChannelIDs[i] = _ChannelIDs[i];
		ListBox->AddLine(ChannelNames[i]);
	}
	NameEdit->SetActive(true);
	Arrange();
}

// Return sends 301 (join the selected channel) without a name and 302
// (nothing but closing) with one; the frame's OK button takes Return
// first.
void TNewChannelDialog::KeyPress(int Key)
{
	if (Key == KEY_RETURN) {
		if (strlen(NameEdit->Text.get()) != 0)
			HandleEvent(EVENT_NEW_CHANNEL_CLOSE);
		else
			HandleEvent(EVENT_NEW_CHANNEL_JOIN);
	} else if (Key == KEY_ESCAPE) {
		HandleEvent(EVENT_CANCEL);
	} else {
		NameEdit->KeyPress(Key);
	}
}

// OK (1) with a name opens a private conversation (not with
// oneself), without one it joins the selected channel like a double
// click (301).
void TNewChannelDialog::HandleEvent(int Event)
{
	if (Event == 1) {
		const char *Name = NameEdit->Text.get();
		if (strlen(Name) != 0) {
			TCreature *Creature = Creatures().GetCreature(PlayerState().GetID());
			PATELLA_ASSERT(Creature!=nullptr);
			if (CompareStrings(Creature->Name, Name, -1) == 0)
				Talk().SetStatusMessage(TextNoPrivateChannelWithYourself, false);
			else
				Communication().SendOpenPrivateConversation(Name);
		} else {
			Event = EVENT_NEW_CHANNEL_JOIN;
		}
	}
	if (Event == EVENT_NEW_CHANNEL_JOIN) {
		const int Selection = ListBox->GetSelection();
		if (Selection != -1) {
			const int ChannelID = ChannelIDs[Selection];
			if (ChannelID == CHANNEL_NEW_PRIVATE)
				Communication().SendOpenPrivateChannel();
			else if (ChannelID == TALK_NPC_CHANNEL && patella::UsesTalkModes860(Preferences().GetClientVersion()))
				Interaction().AddMessage(MESSAGE_OPEN_NPC_CHANNEL, 0, 0); // Patella-Plus: 8.60 opens it itself (Tibia.exe 8.60 FUN_0048ad00, message 0x36)
			else
				Communication().SendJoinChannel(ChannelID);
		}
	}
	Interaction().SetActionState(ACTIONSTATE_NONE);
}

// --- TPrivateChannelDialog -------------------------------------------------------

TPrivateChannelDialog::TPrivateChannelDialog(bool _Exclude)
{
	Exclude = _Exclude;
	TComponent::SetSize(SkinProperties().PrivateChannelDialogWidth, SkinProperties().PrivateChannelDialogHeight);
	NameEdit = new TEditLine(29, false);
	TLabel *Label = new TLabel(SkinProperties().Dialog.TextFont, TextEnterCharacterName);
	InsertChild(NameEdit);
	InsertChild(Label);
	SetChildArea(NameEdit, SkinProperties().PrivateChannelDialogName);
	SetChildArea(Label, SkinProperties().PrivateChannelDialogLabel);
	NameEdit->SetActive(true);
	Arrange();
}

void TPrivateChannelDialog::KeyPress(int Key)
{
	if (Key == KEY_RETURN)
		HandleEvent(1);
	else if (Key == KEY_ESCAPE)
		HandleEvent(EVENT_CANCEL);
	else
		NameEdit->KeyPress(Key);
}

void TPrivateChannelDialog::HandleEvent(int Event)
{
	if (Event == 1) {
		const char *Name = NameEdit->Text.get();
		if (strlen(Name) != 0) {
			if (!Exclude)
				Communication().SendInviteToPrivateChannel(Name);
			else
				Communication().SendExcludeFromPrivateChannel(Name);
		}
	}
	Interaction().SetActionState(ACTIONSTATE_NONE);
}

// --- TReportDialog ----------------------------------------------------------------

TReportDialog::TReportDialog()
{
	TComponent::SetSize(SkinProperties().ReportDialogWidth, SkinProperties().ReportDialogHeight);
	TextEdit = new TEditLine(255, false);
	TLabel *Label = new TLabel(SkinProperties().Dialog.TextFont, TextStateRuleViolation);
	InsertChild(TextEdit);
	InsertChild(Label);
	SetChildArea(TextEdit, SkinProperties().ReportDialogText);
	SetChildArea(Label, SkinProperties().ReportDialogLabel);
	TextEdit->SetActive(true);
	Arrange();
}

void TReportDialog::KeyPress(int Key)
{
	if (Key == KEY_RETURN)
		HandleEvent(1);
	else if (Key == KEY_ESCAPE)
		HandleEvent(EVENT_CANCEL);
	else
		TextEdit->KeyPress(Key);
}

// The request goes to Control.cpp's event queue as a copy (event 0x33).
void TReportDialog::HandleEvent(int Event)
{
	if (Event == 1 && strlen(TextEdit->Text.get()) != 0) {
		const std::size_t Size = strlen(TextEdit->Text.get()) + 1;
		char *Text = new char[Size];
		TStringBuffer(Text, Size).Assign(TextEdit->Text.get());
		Interaction().AddMessage(MESSAGE_REPORT_RULE_VIOLATION, reinterpret_cast<std::intptr_t>(Text), 0);
	}
	Interaction().SetActionState(ACTIONSTATE_NONE);
}

// --- TAddBuddyDialog ------------------------------------------------------------

TAddBuddyDialog::TAddBuddyDialog()
{
	TComponent::SetSize(SkinProperties().AddBuddyDialogWidth, SkinProperties().AddBuddyDialogHeight);
	NameEdit = new TEditLine(29, false);
	TLabel *Label = new TLabel(SkinProperties().Dialog.TextFont, TextEnterCharacterName2);
	InsertChild(NameEdit);
	InsertChild(Label);
	SetChildArea(NameEdit, SkinProperties().AddBuddyDialogName);
	SetChildArea(Label, SkinProperties().AddBuddyDialogLabel);
	NameEdit->SetActive(true);
	Arrange();
}

void TAddBuddyDialog::KeyPress(int Key)
{
	if (Key == KEY_RETURN)
		HandleEvent(1);
	else if (Key == KEY_ESCAPE)
		HandleEvent(EVENT_CANCEL);
	else
		NameEdit->KeyPress(Key);
}

void TAddBuddyDialog::HandleEvent(int Event)
{
	if (Event == 1) {
		const char *Name = NameEdit->Text.get();
		if (strlen(Name) != 0)
			Communication().SendAddBuddy(Name);
	}
	Interaction().SetActionState(ACTIONSTATE_NONE);
}

// --- TEditBuddyDialog -----------------------------------------------------------

// The icons are skins 218-227 after "none".
TEditBuddyDialog::TEditBuddyDialog(int _CharacterID)
{
	CharacterID = _CharacterID;
	const int Position = Creatures().GetBuddyPosition(_CharacterID);
	PATELLA_ASSERT_VALUES(Position >= 0, Position, CharacterID);
	TComponent::SetSize(SkinProperties().EditBuddyDialog.Width, SkinProperties().EditBuddyDialog.Height);
	TLabel *Label = new TLabel(SkinProperties().Dialog.TextFont, Creatures().GetBuddyListName(Position));
	InsertChild(Label);
	SetChildArea(Label, SkinProperties().EditBuddyDialog.Name);
	TSeparator *Separator = new TSeparator(true);
	InsertChild(Separator);
	SetChildArea(Separator, SkinProperties().EditBuddyDialog.Separator);
	Label = new TLabel(SkinProperties().Dialog.TextFont, TextSelectType);
	InsertChild(Label);
	SetChildArea(Label, SkinProperties().EditBuddyDialog.TypeLabel);
	IconGroup.reset(new TRadioButtonGroup);
	for (int i = 0; i < 11; i++) {
		int Icon;
		if (i == 0)
			Icon = SKIN_NONE;
		else
			Icon = i + SKIN_BUDDY_ICON_BASE;
		IconButtons[i] = new TIconButton(0, 0, Icon, SKIN_ICON_BUTTON_UP, SKIN_ICON_BUTTON_DOWN, NoCallback, nullptr);
		InsertChild(IconButtons[i]);
		IconButtons[i]->SetRadioButtonGroup(IconGroup.get());
		if (Creatures().GetBuddyListIcon(Position) == i)
			IconGroup->Selected = IconButtons[i];
		SetChildPosition(IconButtons[i], SkinProperties().EditBuddyDialog.IconButtons[i].x, SkinProperties().EditBuddyDialog.IconButtons[i].y);
	}
	Label = new TLabel(SkinProperties().Dialog.TextFont, TextEnterShortDescription);
	InsertChild(Label);
	SetChildArea(Label, SkinProperties().EditBuddyDialog.DescriptionLabel);
	Description = new TEditText(127, false);
	InsertChild(Description);
	SetChildArea(Description, SkinProperties().EditBuddyDialog.Description);
	if (Creatures().GetBuddyListDescription(Position) != nullptr)
		Description->SetText(Creatures().GetBuddyListDescription(Position), false);
	Notify = new TCheckBox("Notify at login");
	InsertChild(Notify);
	SetChildArea(Notify, SkinProperties().EditBuddyDialog.Notify);
	Notify->SetChecked(Creatures().GetBuddyListNotify(Position));
	Description->SetActive(true);
	Arrange();
}

// Without a selected icon the icon is 0.
void TEditBuddyDialog::HandleEvent(int Event)
{
	if (Event == 1) {
		int Icon = 0;
		for (int i = 0; i < 11; i++) {
			if (IconGroup->Selected == IconButtons[i]) {
				Icon = i;
				break;
			}
		}
		Creatures().EditBuddy(CharacterID, Icon, Description->Text.get(), Notify->IsChecked());
	}
	Interaction().SetActionState(ACTIONSTATE_NONE);
}

// --- THelpDialog -------------------------------------------------------------------

// No Arrange at the end.
THelpDialog::THelpDialog(void (*_OpenURL)(const char *URL))
{
	OpenURL = _OpenURL;
	// Patella-Plus: 8.60's is 226 wide, its hints are the tutorial hints (Tibia.exe 8.60 FUN_0048eb10).
	const bool Tutorial = !patella::HasEventHelp(Preferences().GetClientVersion());
	TComponent::SetSize(Tutorial ? 226 : SkinProperties().HelpDialog.Width, SkinProperties().HelpDialog.Height);
	TTextButton *Button = new TTextButton(0, 0, "Client Help", SKIN_LARGE_BUTTON_UP, SKIN_LARGE_BUTTON_DOWN, TCallback(this, EVENT_HELP_MODE), nullptr);
	// Patella-Plus: 8.00's two texts have no full stop.
	const bool Texts800 = patella::UsesInterface800(Preferences().GetClientVersion());
	TLabel *Label = new TLabel(SkinProperties().Dialog.TextFont, Texts800 ? "Click here to get\ninfo on the client" : TextClientInfo);
	InsertChild(Button);
	SetChildPosition(Button, SkinProperties().HelpDialog.ClientHelpButton.x, SkinProperties().HelpDialog.ClientHelpButton.y);
	InsertChild(Label);
	SetChildPosition(Label, SkinProperties().HelpDialog.ClientHelpLabel.x, SkinProperties().HelpDialog.ClientHelpLabel.y);
	Button = new TTextButton(0, 0, Tutorial ? "Tutorial Hints" : "Hints", SKIN_LARGE_BUTTON_UP, SKIN_LARGE_BUTTON_DOWN, TCallback(this, EVENT_HINTS), nullptr);
	Label = new TLabel(SkinProperties().Dialog.TextFont, Tutorial ? "Show previous\ntutorial hints" : TextShowPreviousHints);
	InsertChild(Button);
	SetChildPosition(Button, SkinProperties().HelpDialog.HintsButton.x, SkinProperties().HelpDialog.HintsButton.y);
	InsertChild(Label);
	SetChildPosition(Label, SkinProperties().HelpDialog.HintsLabel.x, SkinProperties().HelpDialog.HintsLabel.y);
	Button = new TTextButton(0, 0, "Tutor Help", SKIN_LARGE_BUTTON_UP, SKIN_LARGE_BUTTON_DOWN, TCallback(this, EVENT_TUTOR_HELP), nullptr);
	Label = new TLabel(SkinProperties().Dialog.TextFont, TextAskTutor);
	InsertChild(Button);
	SetChildPosition(Button, SkinProperties().HelpDialog.TutorHelpButton.x, SkinProperties().HelpDialog.TutorHelpButton.y);
	InsertChild(Label);
	SetChildPosition(Label, SkinProperties().HelpDialog.TutorHelpLabel.x, SkinProperties().HelpDialog.TutorHelpLabel.y);
	Button = new TTextButton(0, 0, "Rule Violation", SKIN_LARGE_BUTTON_UP, SKIN_LARGE_BUTTON_DOWN, TCallback(this, EVENT_REPORT), nullptr);
	Label = new TLabel(SkinProperties().Dialog.TextFont, TextReportRuleViolations);
	InsertChild(Button);
	SetChildPosition(Button, SkinProperties().HelpDialog.RuleViolationButton.x, SkinProperties().HelpDialog.RuleViolationButton.y);
	InsertChild(Label);
	SetChildPosition(Label, SkinProperties().HelpDialog.RuleViolationLabel.x, SkinProperties().HelpDialog.RuleViolationLabel.y);
	Button = new TTextButton(0, 0, "Manual", SKIN_LARGE_BUTTON_UP, SKIN_LARGE_BUTTON_DOWN, TCallback(this, EVENT_MANUAL), nullptr);
	Label = new TLabel(SkinProperties().Dialog.TextFont, TextReadManual);
	InsertChild(Button);
	SetChildPosition(Button, SkinProperties().HelpDialog.ManualButton.x, SkinProperties().HelpDialog.ManualButton.y);
	InsertChild(Label);
	SetChildPosition(Label, SkinProperties().HelpDialog.ManualLabel.x, SkinProperties().HelpDialog.ManualLabel.y);
	Button = new TTextButton(0, 0, "FAQ", SKIN_LARGE_BUTTON_UP, SKIN_LARGE_BUTTON_DOWN, TCallback(this, EVENT_FAQ), nullptr);
	Label = new TLabel(SkinProperties().Dialog.TextFont, Texts800 ? "Read the FAQ on\nthe website" : TextReadFAQ);
	InsertChild(Button);
	SetChildPosition(Button, SkinProperties().HelpDialog.FAQButton.x, SkinProperties().HelpDialog.FAQButton.y);
	InsertChild(Label);
	SetChildPosition(Label, SkinProperties().HelpDialog.FAQLabel.x, SkinProperties().HelpDialog.FAQLabel.y);
}

void THelpDialog::KeyPress(int Key)
{
	if (Key == KEY_RETURN)
		HandleEvent(1);
	else if (Key == KEY_ESCAPE)
		HandleEvent(EVENT_CANCEL);
}

// Client Help (702) closes first and then asks for the client info; Hints
// (703) opens the hints dialog (0x1f) after closing the help menu (0x20).
void THelpDialog::HandleEvent(int Event)
{
	switch (Event) {
	case 1:
	case EVENT_CANCEL:
		Interaction().SetActionState(ACTIONSTATE_NONE);
		break;
	case EVENT_HELP_MODE:
		Interaction().SetActionState(ACTIONSTATE_NONE);
		Interaction().AddMessage(MESSAGE_HELP_MODE, 0, 0);
		break;
	case EVENT_HINTS:
		Interaction().AddMessage(MESSAGE_HINTS_DIALOG, 0, 0);
		Interaction().AddMessage(MESSAGE_HELP_DIALOG, 0, 0);
		Interaction().SetActionState(ACTIONSTATE_NONE);
		break;
	case EVENT_TUTOR_HELP:
		Communication().SendJoinChannel(patella::TutorChannel(Preferences().GetClientVersion())); // Patella-Plus: 8.60's 9
		Interaction().SetActionState(ACTIONSTATE_NONE);
		break;
	case EVENT_REPORT:
		Interaction().AddMessage(MESSAGE_REPORT_DIALOG, 0, 0);
		Interaction().SetActionState(ACTIONSTATE_NONE);
		break;
	case EVENT_MANUAL:
		OpenURL(TextManualURL);
		Interaction().SetActionState(ACTIONSTATE_NONE);
		break;
	case EVENT_FAQ:
		OpenURL(TextFAQURL);
		Interaction().SetActionState(ACTIONSTATE_NONE);
		break;
	default:
		TERROR1("unknown event", Event);
	}
}

// --- THintsDialog ------------------------------------------------------------------

// The hints 1-14 the player has seen. Patella-Plus: in 8.60 the tutorial hints the server has sent, the last one
// selected, in a taller dialog (Tibia.exe 8.60 FUN_0048f7e0).
THintsDialog::THintsDialog()
{
	const bool Tutorial = !patella::HasEventHelp(Preferences().GetClientVersion());
	TComponent::SetSize(SkinProperties().HintsDialogWidth, Tutorial ? 258 : SkinProperties().HintsDialogHeight);
	TLabel *Label = new TLabel(SkinProperties().Dialog.TextFont, Tutorial ? "Previous tutorial hints:" : TextAvailableHints);
	InsertChild(Label);
	SetChildArea(Label, SkinProperties().HintsDialogLabel);
	ListBox = new TListBox(NoCallback, TCallback(this, 1));
	InsertChild(ListBox);
	SetChildArea(ListBox, Tutorial ? TRect(0, 15, 0, 0) : SkinProperties().HintsDialogList);
	if (Tutorial) {
		for (int i = 1; i <= TUTORIALHINTS; i++) {
			if (Preferences().IsKnownTutorialHint(i))
				ListBox->AddLine(patella::THelp::GetTutorialHintTitle(i));
		}
		if (ListBox->GetNumberOfLines() > 0)
			ListBox->SetSelection(ListBox->GetNumberOfLines() - 1);
		return;
	}
	for (int i = HINT_FIRST; i <= HINT_LAST; i++) {
		if (Preferences().IsKnownHint(i))
			ListBox->AddLine(Help().GetEventHelpTitle(i));
	}
}

void THintsDialog::KeyPress(int Key)
{
	if (Key == KEY_RETURN)
		HandleEvent(1);
	else if (Key == KEY_ESCAPE)
		HandleEvent(EVENT_CANCEL);
	else
		ListBox->KeyPress(Key);
}

// The selected hint is shown again: the help menu (0x20) and the hint
// (2) are put first in the event queue.
void THintsDialog::HandleEvent(int Event)
{
	if (Event == 1 && ListBox->GetSelection() != -1) {
		const char *Title = ListBox->GetLine(ListBox->GetSelection());
		int Number = -1;
		// Patella-Plus: 8.60's tutorial hint again, then this list (Tibia.exe 8.60 FUN_0048fcd0).
		if (!patella::HasEventHelp(Preferences().GetClientVersion())) {
			for (int i = 1; i <= TUTORIALHINTS; i++) {
				if (CompareStrings(Title, patella::THelp::GetTutorialHintTitle(i), -1) == 0) {
					Number = i;
					break;
				}
			}
			PATELLA_ASSERT(Number!=-1);
			Interaction().AddMessageFirst(MESSAGE_HINTS_DIALOG, 0, 0);
			Interaction().AddMessageFirst(MESSAGE_TUTORIAL_HINT, Number, 0);
			Interaction().SetActionState(ACTIONSTATE_NONE);
			return;
		}
		for (int i = HINT_FIRST; i <= HINT_LAST; i++) {
			if (CompareStrings(Title, Help().GetEventHelpTitle(i), -1) == 0) {
				Number = i;
				break;
			}
		}
		PATELLA_ASSERT(Number!=-1);
		const char *HelpText = Help().GetEventHelpText(Number);
		const std::size_t Size = strlen(HelpText) + 1;
		char *Text = new char[Size];
		TStringBuffer(Text, Size).Assign(HelpText);
		Interaction().AddMessageFirst(MESSAGE_HINTS_DIALOG, 0, 0);
		Interaction().AddMessageFirst(MESSAGE_FORMATTED_DIALOG, reinterpret_cast<std::intptr_t>(Help().GetEventHelpTitle(Number)), reinterpret_cast<std::intptr_t>(Text));
	}
	Interaction().SetActionState(ACTIONSTATE_NONE);
}

// --- TTutorialHintDialog (Patella-Plus) ------------------------------------------

// The text in a window of the formatted message's size, the window shrunk to it (Tibia.exe 8.60 FUN_00495ee0).
TTutorialHintDialog::TTutorialHintDialog(int _Hint) : Hint(_Hint)
{
	TComponent::SetSize(SkinProperties().FormattedMessageWidth, SkinProperties().FormattedMessageHeight);
	TFormattedText *Text = new TFormattedText(patella::THelp::GetTutorialHintText(Hint));
	Text->SetSize(SkinProperties().FormattedMessageWidth, SkinProperties().FormattedMessageHeight);
	Text->FitToChildren(TRect(0, 0, 0, 0), false);
	InsertChild(Text);
	FitToChild(Text, TRect(0, 0, 0, 0), true);
}

// Close (FUN_00496310): in the game the text goes to the console as an event message, without its tokens and with
// spaces for its line breaks, and the default tab is shown; then the hint's highlight starts.
void TTutorialHintDialog::HandleEvent(int Event)
{
	if (Event != EVENT_CANCEL)
		return;
	if (Session().GetConnectionState() == CONNECTION_IN_GAME) {
		std::string Text;
		bool InToken = false;
		for (const char c : std::string_view(patella::THelp::GetTutorialHintText(Hint))) {
			if (c == '<')
				InToken = true;
			else if (c == '>')
				InToken = false;
			else if (!InToken)
				Text.push_back(c == '\n' ? ' ' : c);
		}
		Talk().AddConsoleText(0, Text.c_str(), TALK_EVENT_STATUS_MESSAGE, nullptr, -1, 0);
		Interaction().AddMessage(MESSAGE_SHOW_DEFAULT_CHANNEL, 0, 0);
	}
	Help().StartTutorialHighlight(Hint);
	Interaction().SetActionState(ACTIONSTATE_NONE);
}

// --- The Report Offence wizard (Patella-Plus) ------------------------------------

namespace {
// Its layout (Tibia.exe 8.60 FUN_004b9ef0's values from 0x64c0f0): a 512x356 body; the fields from x 104, 318 wide in
// step 1, where the buttons (86 wide) stand at x 426.
constexpr int ReportWidth = 512;
constexpr int ReportHeight = 356;
constexpr int ReportFieldX = 104;
constexpr int ReportFieldWidth = 318;
constexpr int ReportButtonX = 426;
constexpr int ReportCommentLength = 300;

// The number each reason sends, by kind (the third word of the tables' entries).
constexpr std::array<int, 12> ReportNameCodes{0, 0, 0, 0, 0, 1, 1, 1, 2, 2, 2, 3};
constexpr std::array<int, 21> ReportStatementCodes{4, 4, 4, 4, 4, 4, 5, 5, 6, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17};
constexpr std::array<int, 1> ReportBotCodes{12};

int GetReportReasons(int Type)
{
	return Type == 0 ? (int)ReportNameCodes.size() : Type == 1 ? (int)ReportStatementCodes.size()
															   : (int)ReportBotCodes.size();
}

const char *GetReportReason(int Type, int Number)
{
	return Type == 0 ? patella::buildtexts::ReportNameReasons[Number] : Type == 1 ? patella::buildtexts::ReportStatementReasons[Number]
																				  : patella::buildtexts::ReportBotReasons[Number];
}

const char *GetReportExplanation(int Type, int Number)
{
	return Type == 0 ? patella::buildtexts::ReportNameExplanations[Number] : Type == 1 ? patella::buildtexts::ReportStatementExplanations[Number]
																					   : patella::buildtexts::ReportBotExplanations[Number];
}

int GetReportCode(int Type, int Number)
{
	return Type == 0 ? ReportNameCodes[Number] : Type == 1 ? ReportStatementCodes[Number]
														   : ReportBotCodes[Number];
}

bool HasReportReason(const TReportOffence &Report)
{
	return Report.Type != -1 && In(Report.Reason, 0, GetReportReasons(Report.Type) - 1);
}

// The kinds that can be reported (FUN_0051d9d0): a character name always, a statement with its ID and text, a bot
// or macro of a named character where the report allows it.
bool CanReport(const TReportOffence &Report, int Type)
{
	if (Type == 1)
		return Report.StatementID != 0 && Report.Statement.Length() != 0;
	if (Type == 2)
		return Report.BotAllowed && Report.Name.Length() != 0;
	return true;
}

// The grey "%d characters left" and the red warnings, right-aligned (0x64c138, 0x64c14c).
TFont GetReportHintFont(bool Warning)
{
	TFont Font = SkinProperties().Dialog.TextFont;
	Font.Alignment = RIGHT_ALIGN;
	Font.Color = Warning ? TRGBColor(192, 64, 64) : TRGBColor(192, 192, 192);
	return Font;
}

void SetReportHint(TLabel *Label, bool Warning, const char *WarningText, int Left)
{
	Label->Font = GetReportHintFont(Warning);
	if (Warning) {
		Label->SetText(WarningText, false);
	} else {
		TFixedString<20> Text;
		Text.Format("{} characters left", Left);
		Label->SetText(Text, false);
	}
}

// The step's text over a separator (the label LabelHeight high).
void AddReportHeader(TWindow *Window, const char *Text, int LabelHeight)
{
	TLabel *Label = new TLabel(SkinProperties().Dialog.TextFont, Text);
	Window->InsertChild(Label);
	Window->SetChildArea(Label, TRect(0, 0, 0, LabelHeight));
	TSeparator *Separator = new TSeparator(true);
	Window->InsertChild(Separator);
	Window->SetChildArea(Separator, TRect(0, LabelHeight + 3, 0, 2));
}

void AddReportLabel(TWindow *Window, const char *Text, int x, int y)
{
	TLabel *Label = new TLabel(SkinProperties().Dialog.TextFont, Text);
	Window->InsertChild(Label);
	Window->SetChildPosition(Label, x, y);
}

// A read-only text field with a text.
void AddReportText(TWindow *Window, const char *Text, int MaxLength, TRect Area)
{
	TEditText *Field = new TEditText(MaxLength, true);
	Window->InsertChild(Field);
	Window->SetChildArea(Field, Area);
	Field->SetText(Text, false);
}

// The wizard goes on with another step.
void ShowReportStep(int Step)
{
	Interaction().AddMessage(MESSAGE_REPORT_OFFENCE_DIALOG, Step, 0);
	Interaction().SetActionState(ACTIONSTATE_NONE);
}
} // namespace

// The rows from y 35: the name, editable with its hint where no character was given; the statement; the bot/macro.
TReportOffenceStep1::TReportOffenceStep1(TReportOffence *_Report) : Report(_Report)
{
	TComponent::SetSize(ReportWidth, ReportHeight);
	AddReportHeader(this, patella::buildtexts::ReportOffenceStep1, 28);
	int y = 35;
	const int RowHeight = Report->NameEditable ? 31 : 16;
	const int FieldY = y + (std::max)((20 - RowHeight) / 2, 0);
	AddReportLabel(this, "Character Name:", 0, FieldY + 1);
	NameEdit = new TEditLine(29, !Report->NameEditable);
	InsertChild(NameEdit);
	SetChildArea(NameEdit, TRect(ReportFieldX, FieldY, ReportFieldWidth, 16));
	NameEdit->SetText(Report->Name);
	TTextButton *Button = new TTextButton(0, 0, "Report Name", SKIN_LARGE_BUTTON_UP, SKIN_LARGE_BUTTON_DOWN, TCallback(this, EVENT_REPORT_NAME), nullptr);
	InsertChild(Button);
	SetChildPosition(Button, ReportButtonX, y);
	if (Report->NameEditable) {
		NameHint = new TLabel(GetReportHintFont(false), "");
		InsertChild(NameHint);
		SetChildArea(NameHint, TRect(ReportFieldX, FieldY + 17, ReportFieldWidth, 14));
		NameEdit->SetActive(true);
	}
	y += 16 + (std::max)(RowHeight, 20);
	if (CanReport(*Report, 1)) {
		AddReportLabel(this, "Statement:", 0, y + 1);
		AddReportText(this, Report->Statement, 255, TRect(ReportFieldX, y, ReportFieldWidth, 118));
		Button = new TTextButton(0, 0, "Report Statement", SKIN_LARGE_BUTTON_UP, SKIN_LARGE_BUTTON_DOWN, TCallback(this, EVENT_REPORT_NAME + 1), nullptr);
		InsertChild(Button);
		SetChildPosition(Button, ReportButtonX, y);
		y += 118 + 16;
	}
	if (CanReport(*Report, 2)) {
		AddReportLabel(this, "Bot/Macro:", 0, y + 3);
		TEditLine *BotEdit = new TEditLine(29, true);
		InsertChild(BotEdit);
		SetChildArea(BotEdit, TRect(ReportFieldX, y + 2, ReportFieldWidth, 16));
		BotEdit->SetText(Report->Name);
		Button = new TTextButton(0, 0, "Report Bot/Macro", SKIN_LARGE_BUTTON_UP, SKIN_LARGE_BUTTON_DOWN, TCallback(this, EVENT_REPORT_NAME + 2), nullptr);
		InsertChild(Button);
		SetChildPosition(Button, ReportButtonX, y);
	}
}

// The name's hint follows the name (FUN_00496730).
void TReportOffenceStep1::Draw(int Surface, int x, int y)
{
	if (NameHint != nullptr) {
		const int Length = (int)strlen(NameEdit->Text.get());
		if (Length != NameHintLength) {
			NameHintLength = Length;
			SetReportHint(NameHint, Length == 0, "Please enter a name.", 29 - Length);
		}
	}
	TWindow::Draw(Surface, x, y);
}

void TReportOffenceStep1::KeyPress(int Key)
{
	if (Report->NameEditable) {
		NameEdit->KeyPress(Key);
		Report->Name.Assign(NameEdit->Text.get());
	}
}

// A kind other than the one chosen before starts its reason and texts anew (FUN_00496520, FUN_0051da40).
void TReportOffenceStep1::HandleEvent(int Event)
{
	if (Event == EVENT_CANCEL) {
		Interaction().SetActionState(ACTIONSTATE_NONE);
		return;
	}
	const int Type = Event - EVENT_REPORT_NAME;
	if (!In(Type, 0, 2) || (Type == 0 && Report->Name.Length() == 0) || !CanReport(*Report, Type))
		return;
	if (Report->Type != Type) {
		Report->Type = Type;
		Report->Reason = -1;
		Report->Comment.Assign("");
		Report->Translation.Assign("");
	}
	ShowReportStep(2);
}

// The kind's reasons over the selected one's explanation (FUN_0049d220).
TReportOffenceStep2::TReportOffenceStep2(TReportOffence *_Report) : Report(_Report)
{
	TComponent::SetSize(ReportWidth, ReportHeight);
	AddReportHeader(this, patella::buildtexts::ReportOffenceStep2, 28);
	ReasonList = new TListBox(TCallback(this, EVENT_REPORT_REASON), NoCallback);
	InsertChild(ReasonList);
	SetChildArea(ReasonList, TRect(0, 34, 0, 161));
	Explanation = new TEditText(0x400, true);
	InsertChild(Explanation);
	SetChildArea(Explanation, TRect(0, 196, 0, 146));
	Warning = new TLabel(GetReportHintFont(true), "");
	InsertChild(Warning);
	SetChildArea(Warning, TRect(0, 342, 0, 14));
	for (int i = 0; i < GetReportReasons(Report->Type); i++)
		ReasonList->AddLine(GetReportReason(Report->Type, i));
	if (HasReportReason(*Report)) {
		ReasonList->SetSelection(Report->Reason);
		Explanation->SetText(GetReportExplanation(Report->Type, Report->Reason), false);
	}
	ShowReason();
}

void TReportOffenceStep2::ShowReason()
{
	Warning->SetText(HasReportReason(*Report) ? "" : "Please select a reason.", false);
}

void TReportOffenceStep2::KeyPress(int Key)
{
	ReasonList->KeyPress(Key);
}

// FUN_0049d670.
void TReportOffenceStep2::HandleEvent(int Event)
{
	switch (Event) {
	case EVENT_REPORT_REASON: {
		const int Selection = ReasonList->GetSelection();
		if (In(Selection, 0, GetReportReasons(Report->Type) - 1)) {
			Explanation->SetText(GetReportExplanation(Report->Type, Selection), false);
			Report->Reason = Selection;
		}
		ShowReason();
		break;
	}
	case EVENT_REPORT_NEXT:
		if (HasReportReason(*Report))
			ShowReportStep(3);
		break;
	case EVENT_REPORT_PREVIOUS:
		ShowReportStep(1);
		break;
	case EVENT_CANCEL:
		Interaction().SetActionState(ACTIONSTATE_NONE);
		break;
	default:
		break;
	}
}

// From y 35: the statement (read only) for a statement report, the translation unless it is a bot/macro report, the
// comment; the fields share the height left by the labels, the hints and 2 pixel gaps (FUN_0049d8c0).
TReportOffenceStep3::TReportOffenceStep3(TReportOffence *_Report) : Report(_Report)
{
	TComponent::SetSize(ReportWidth, ReportHeight);
	TFixedString<256> Header;
	if (Report->Type == 1)
		Header.Assign("Step 3 of 4:\nAdd details on the statement report.");
	else
		Header.Format("Step 3 of 4:\nAdd details on the report of \"{}\".", Report->Name);
	AddReportHeader(this, Header, 28);
	FocusGroup = std::make_unique<TFocusGroup>();
	const bool HasStatement = Report->Type == 1;
	const bool HasTranslation = Report->Type != 2;
	const int Fields = (HasTranslation ? 1 : 0) + 1 + (HasStatement ? 1 : 0);
	const int Rows = (HasTranslation ? 2 : 0) + 2 + (HasStatement ? 1 : 0);
	int y = 35;
	const int FieldHeight = (ReportHeight - Rows * 14 - (Fields * 4 - 3) * 2 - y) / Fields;
	if (HasStatement) {
		AddReportLabel(this, "Statement:", 0, y);
		y += 14 + 2;
		TEditText *Statement = new TEditText(255, true);
		Statement->SetFocusGroup(FocusGroup.get());
		InsertChild(Statement);
		SetChildArea(Statement, TRect(0, y, 0, FieldHeight));
		Statement->SetText(Report->Statement, false);
		y += FieldHeight + 4;
	}
	if (HasTranslation) {
		AddReportLabel(this, "Please give a translation if you report something that is not in English:", 0, y);
		y += 14 + 2;
		TranslationEdit = new TEditText(ReportCommentLength, false);
		TranslationEdit->SetFocusGroup(FocusGroup.get());
		InsertChild(TranslationEdit);
		SetChildArea(TranslationEdit, TRect(0, y, 0, FieldHeight));
		TranslationEdit->SetText(Report->Translation, false);
		TranslationHint = new TLabel(GetReportHintFont(false), "");
		InsertChild(TranslationHint);
		SetChildArea(TranslationHint, TRect(0, y + FieldHeight, 0, 14));
		y += FieldHeight + 14 + 4;
	}
	AddReportLabel(this, "Please give us more details about your report:", 0, y);
	y += 14 + 2;
	CommentEdit = new TEditText(ReportCommentLength, false);
	CommentEdit->SetFocusGroup(FocusGroup.get());
	InsertChild(CommentEdit);
	SetChildArea(CommentEdit, TRect(0, y, 0, FieldHeight));
	CommentEdit->SetText(Report->Comment, false);
	CommentHint = new TLabel(GetReportHintFont(false), "");
	InsertChild(CommentHint);
	SetChildArea(CommentHint, TRect(0, y + FieldHeight, 0, 14));
	FocusGroup->SetActive(TranslationEdit != nullptr ? TranslationEdit : CommentEdit);
}

// The hints follow the texts (FUN_00497050).
void TReportOffenceStep3::Draw(int Surface, int x, int y)
{
	if (TranslationEdit != nullptr) {
		const int Length = (int)strlen(TranslationEdit->Text.get());
		if (Length != TranslationHintLength) {
			TranslationHintLength = Length;
			SetReportHint(TranslationHint, false, nullptr, ReportCommentLength - Length);
		}
	}
	const int Length = (int)strlen(CommentEdit->Text.get());
	if (Length != CommentHintLength) {
		CommentHintLength = Length;
		SetReportHint(CommentHint, Length == 0, "Please enter a comment.", ReportCommentLength - Length);
	}
	TWindow::Draw(Surface, x, y);
}

void TReportOffenceStep3::KeyPress(int Key)
{
	if (FocusGroup->Active != nullptr)
		FocusGroup->Active->KeyPress(Key);
	Keep();
}

// The texts stay with the report, as 8.60's fields write into it.
void TReportOffenceStep3::Keep()
{
	if (TranslationEdit != nullptr)
		Report->Translation.Assign(TranslationEdit->Text.get());
	Report->Comment.Assign(CommentEdit->Text.get());
}

// Next needs a comment (FUN_00496e60).
void TReportOffenceStep3::HandleEvent(int Event)
{
	Keep();
	switch (Event) {
	case EVENT_REPORT_NEXT:
		if (Report->Comment.Length() != 0)
			ShowReportStep(4);
		break;
	case EVENT_REPORT_PREVIOUS:
		ShowReportStep(2);
		break;
	case EVENT_CANCEL:
		Interaction().SetActionState(ACTIONSTATE_NONE);
		break;
	default:
		break;
	}
}

// From y 49: the name and the reason, then the statement, the translation and the comment in read-only fields that
// share the height left (FUN_00497480).
TReportOffenceStep4::TReportOffenceStep4(TReportOffence *_Report) : Report(_Report)
{
	TComponent::SetSize(ReportWidth, ReportHeight);
	TFixedString<200> Header;
	Header.Format("Step 4 of 4:\nPlease verify your {} report. If everything is correct, click on \"Send\"\nto forward the report to customer support.",
		Report->Type == 0 ? "character name" : Report->Type == 1 ? "statement"
																 : "bot/macro");
	AddReportHeader(this, Header, 42);
	const bool HasStatement = Report->Type == 1;
	const bool HasTranslation = Report->Type != 2;
	const int Fields = 1 + (HasStatement ? 1 : 0) + (HasTranslation ? 1 : 0);
	int y = 49;
	const int FieldHeight = (ReportHeight - (Fields + 1) * 2 - 14 - 14 - y) / Fields;
	AddReportLabel(this, "Name:", 0, y + 1);
	TEditLine *Line = new TEditLine(29, true);
	InsertChild(Line);
	SetChildArea(Line, TRect(ReportFieldX, y, 0, 14));
	Line->SetText(Report->Name);
	y += 14 + 2;
	AddReportLabel(this, "Reason:", 0, y + 1);
	Line = new TEditLine(0x200, true);
	InsertChild(Line);
	SetChildArea(Line, TRect(ReportFieldX, y, 0, 14));
	if (HasReportReason(*Report))
		Line->SetText(GetReportReason(Report->Type, Report->Reason));
	y += 14 + 2;
	if (HasStatement) {
		AddReportLabel(this, "Statement:", 0, y + 1);
		AddReportText(this, Report->Statement, 255, TRect(ReportFieldX, y, 0, FieldHeight));
		y += FieldHeight + 2;
	}
	if (HasTranslation) {
		AddReportLabel(this, "Translation:", 0, y + 1);
		AddReportText(this, Report->Translation, ReportCommentLength, TRect(ReportFieldX, y, 0, FieldHeight));
		y += FieldHeight + 2;
	}
	AddReportLabel(this, "Comment:", 0, y);
	AddReportText(this, Report->Comment, ReportCommentLength, TRect(ReportFieldX, y, 0, FieldHeight));
}

// Send sends the report (0xf2), whose time Communication keeps (FUN_00498070).
void TReportOffenceStep4::HandleEvent(int Event)
{
	switch (Event) {
	case EVENT_REPORT_NEXT:
		if (HasReportReason(*Report) && Report->Comment.Length() != 0)
			Communication().SendReportOffence(Report->Type, GetReportCode(Report->Type, Report->Reason), Report->Name,
				Report->Comment, Report->Type != 2 ? Report->Translation.Chars : nullptr, Report->StatementID);
		break;
	case EVENT_REPORT_PREVIOUS:
		ShowReportStep(3);
		return;
	default:
		break;
	}
	Interaction().SetActionState(ACTIONSTATE_NONE);
}

// --- TRuleViolationDialog --------------------------------------------------------

// A given name (or the statement's author) cannot be changed; the
// statement line is read-only and as long as its text.
TRuleViolationDialog::TRuleViolationDialog(const char *Name, TTalkLine *Statement)
{
	for (int i = 0; i < 50; i++)
		Reasons[i] = -1;
	StatementID = Statement != nullptr ? Statement->StatementID : 0;
	TComponent::SetSize(SkinProperties().RuleViolationDialog.Width, SkinProperties().RuleViolationDialog.Height);
	FocusGroup.reset(new TFocusGroup());
	TLabel *Label = new TLabel(SkinProperties().Dialog.TextFont, "Name");
	InsertChild(Label);
	SetChildArea(Label, SkinProperties().RuleViolationDialog.NameLabel);
	NameEdit = new TEditLine(29, Name != nullptr || Statement != nullptr);
	if (Name != nullptr)
		NameEdit->SetText(Name);
	if (Statement != nullptr)
		NameEdit->SetText(Statement->Addressee);
	NameEdit->SetFocusGroup(FocusGroup.get());
	InsertChild(NameEdit);
	SetChildArea(NameEdit, SkinProperties().RuleViolationDialog.Name);
	Label = new TLabel(SkinProperties().Dialog.TextFont, "Reason");
	InsertChild(Label);
	SetChildArea(Label, SkinProperties().RuleViolationDialog.ReasonLabel);
	ReasonList = new TListBox(TCallback(this, EVENT_REASON_SELECTED), NoCallback);
	InsertChild(ReasonList);
	SetChildArea(ReasonList, SkinProperties().RuleViolationDialog.ReasonList);
	Label = new TLabel(SkinProperties().Dialog.TextFont, "Action");
	InsertChild(Label);
	SetChildArea(Label, SkinProperties().RuleViolationDialog.ActionLabel);
	ActionList = new TListBox(NoCallback, NoCallback);
	InsertChild(ActionList);
	SetChildArea(ActionList, SkinProperties().RuleViolationDialog.ActionList);
	Label = new TLabel(SkinProperties().Dialog.TextFont, "Comment");
	InsertChild(Label);
	SetChildArea(Label, SkinProperties().RuleViolationDialog.CommentLabel);
	CommentEdit = new TEditLine(100, false);
	CommentEdit->SetFocusGroup(FocusGroup.get());
	InsertChild(CommentEdit);
	SetChildArea(CommentEdit, SkinProperties().RuleViolationDialog.Comment);
	Label = new TLabel(SkinProperties().Dialog.TextFont, "Statement");
	InsertChild(Label);
	SetChildArea(Label, SkinProperties().RuleViolationDialog.StatementLabel);
	StatementEdit = new TEditLine(Statement != nullptr ? (int)strlen(Statement->Text) : 0, true);
	if (Statement != nullptr)
		StatementEdit->SetText(Statement->Text);
	StatementEdit->SetFocusGroup(FocusGroup.get());
	InsertChild(StatementEdit);
	SetChildArea(StatementEdit, SkinProperties().RuleViolationDialog.Statement);
	IPBanishment = new TCheckBox("IP Address Banishment");
	IPBanishment->SetChecked(false);
	IPBanishment->SetEnabled(false);
	InsertChild(IPBanishment);
	SetChildArea(IPBanishment, SkinProperties().RuleViolationDialog.IPBanishment);
	int Number = 0;
	for (int i = 0; i < 32; i++) {
		if (Session().CheckRight(i, -1)) {
			ReasonList->AddLine(GetRightName(i));
			Reasons[Number] = i;
			Number++;
		}
	}
	UpdateActions();
	FocusGroup->SetActive(NameEdit->ReadOnly ? CommentEdit : NameEdit);
	Arrange();
}

void TRuleViolationDialog::KeyPress(int Key)
{
	if (Key == KEY_RETURN) {
		HandleEvent(1);
	} else if (Key == KEY_ESCAPE) {
		HandleEvent(EVENT_CANCEL);
	} else if (FocusGroup->Active != nullptr) {
		FocusGroup->Active->KeyPress(Key);
	}
}

// Every missing part gets a status message; the dialog closes in any case.
// A disabled statement line sends statement 0.
void TRuleViolationDialog::HandleEvent(int Event)
{
	switch (Event) {
	case 1: {
		bool Valid = true;
		const int Reason = GetReason();
		const int Action = GetAction();
		if (strlen(NameEdit->Text.get()) == 0) {
			Talk().SetStatusMessage(TextNoPlayerName, false);
			Valid = false;
		}
		if (Reason == -1) {
			Talk().SetStatusMessage(TextNoReason, false);
			Valid = false;
		}
		if (Action == -1) {
			Talk().SetStatusMessage(TextNoAction, false);
			Valid = false;
		}
		if (strlen(CommentEdit->Text.get()) == 0) {
			Talk().SetStatusMessage(TextNoComment, false);
			Valid = false;
		}
		if (Action == 6) {
			if (strlen(StatementEdit->Text.get()) == 0) {
				Talk().SetStatusMessage(TextNoStatement, false);
				Valid = false;
			} else if (StatementID == 0) {
				Talk().SetStatusMessage(TextCannotReportStatement, false);
				Valid = false;
			}
		}
		if (Valid) {
			const uint32 ID = StatementEdit->IsDisabled() ? 0 : StatementID;
			Communication().SendRuleViolationReport(NameEdit->Text.get(), Reason, Action, CommentEdit->Text.get(), ID,
				IPBanishment->IsChecked());
		}
		break;
	}
	case EVENT_CANCEL:
		break;
	case EVENT_REASON_SELECTED:
		UpdateActions();
		return;
	default:
		TERROR1("unknown event", Event);
	}
	Interaction().SetActionState(ACTIONSTATE_NONE);
}

// The actions the reason allows; the statement line is enabled for reasons
// with action 0, 2 or 6 among the statement reasons 9-27 and 29.
void TRuleViolationDialog::UpdateActions()
{
	const int Reason = GetReason();
	if (Reason != -1) {
		ActionList->Clear();
		for (int i = 0; i < 7; i++) {
			if (Session().CheckRight(Reason, i))
				ActionList->AddLine(GetActionName(i));
		}
		const bool IPBanishmentAllowed = Session().CheckRight(Reason, 7);
		IPBanishment->SetChecked(false);
		IPBanishment->SetEnabled(IPBanishmentAllowed);
		StatementEdit->SetDisabled(!(Session().CheckRight(Reason, 0) || Session().CheckRight(Reason, 2)
									   || Session().CheckRight(Reason, 6))
			|| ((Reason < 9 || Reason > 27) && Reason != 29));
	}
}

int TRuleViolationDialog::GetReason()
{
	const int Selection = ReasonList->GetSelection();
	if (Selection == -1)
		return -1;
	return Reasons[Selection];
}

// The action of the selected line, by its name.
int TRuleViolationDialog::GetAction() const
{
	const int Selection = ActionList->GetSelection();
	if (Selection == -1)
		return -1;
	for (int i = 0; i < 7; i++) {
		if (strcmp(ActionList->GetLine(Selection), GetActionName(i)) == 0)
			return i;
	}
	return -1;
}

// --- TEditMarkDialog ------------------------------------------------------------

// The symbols are skins 74-87. Patella-Plus: 8.60 has 20, the last six its skins 88-93 (Tibia.exe 8.60 FUN_00490700).
TEditMarkDialog::TEditMarkDialog(TCoordinate *_Coordinate, TMark *_Mark)
{
	Coordinate.x = 0;
	Coordinate.y = 0;
	Coordinate.z = 0;
	TComponent::SetSize(SkinProperties().EditMarkDialogWidth, SkinProperties().EditMarkDialogHeight);
	PATELLA_ASSERT(_Coordinate != nullptr);
	Coordinate = *_Coordinate;
	if (_Mark != nullptr)
		Mark = *_Mark;
	TLabel *Label = new TLabel(SkinProperties().Dialog.TextFont, TextEnterShortDescription2);
	InsertChild(Label);
	SetChildArea(Label, SkinProperties().EditMarkDialogDescriptionLabel);
	TextEdit = new TEditLine(100, false);
	if (Mark.Text != nullptr)
		TextEdit->SetText(Mark.Text);
	InsertChild(TextEdit);
	SetChildArea(TextEdit, SkinProperties().EditMarkDialogDescription);
	Label = new TLabel(SkinProperties().Dialog.TextFont, TextSelectType2);
	InsertChild(Label);
	SetChildArea(Label, SkinProperties().EditMarkDialogTypeLabel);
	TypeGroup.reset(new TRadioButtonGroup);
	const int Version = Preferences().GetClientVersion();
	for (int i = 0; i < patella::AutomapMarkTypes(Version); i++) {
		TypeButtons[i] = new TIconButton(0, 0, MarkSkin(i, patella::HasSkins860(Version)), SKIN_ICON_BUTTON_UP, SKIN_ICON_BUTTON_DOWN, NoCallback, nullptr);
		InsertChild(TypeButtons[i]);
		TypeButtons[i]->SetRadioButtonGroup(TypeGroup.get());
		if (Mark.Type == i)
			TypeGroup->Selected = TypeButtons[i];
		SetChildPosition(TypeButtons[i], SkinProperties().EditMarkDialogTypeButtons[i].x, SkinProperties().EditMarkDialogTypeButtons[i].y);
	}
	TextEdit->SetActive(true);
	Arrange();
	delete _Coordinate;
	if (_Mark != nullptr)
		delete _Mark;
}

void TEditMarkDialog::KeyPress(int Key)
{
	if (Key == KEY_RETURN)
		HandleEvent(1);
	else if (Key == KEY_ESCAPE)
		HandleEvent(EVENT_CANCEL);
	else
		TextEdit->KeyPress(Key);
}

// An edited mark is deleted and added again at its own position.
void TEditMarkDialog::HandleEvent(int Event)
{
	if (Event == 1) {
		CopyString(Mark.Text.Chars, TextEdit->Text.get());
		// Patella-Plus: a mark of a type this version has no button for (8.60's 14..19 in 7.72 and 8.00) keeps it.
		int Type = Mark.Type;
		for (int i = 0; i < patella::AutomapMarkTypes(Preferences().GetClientVersion()); i++) {
			if (TypeGroup->Selected == TypeButtons[i]) {
				Type = i;
				break;
			}
		}
		if (Mark.x != 0 && Mark.y != 0) {
			Map().DeleteAutomapMark(Mark, Coordinate.z);
			Coordinate.x = Mark.x;
			Coordinate.y = Mark.y;
		}
		Map().AddAutomapMark(Coordinate, Mark.Text, Type);
	} else if (Event != EVENT_CANCEL) {
		TERROR1("unknown event", Event);
	}
	Interaction().SetActionState(ACTIONSTATE_NONE);
}

// --- TOptionsDialog -----------------------------------------------------------------

// The labels of Network and Motd use the label constructor with a
// position.
TOptionsDialog::TOptionsDialog()
{
	// Patella-Plus: 8.00 has no Network row (Tibia.exe 8.00 FUN_00483a20): the rows below it, the separator and the
	// body are a row shorter.
	const bool Network = !patella::UsesInterface800(Preferences().GetClientVersion());
	const int Shift = Network ? 0 : SkinProperties().OptionsDialog.NetworkButton.y - SkinProperties().OptionsDialog.ConsoleButton.y;
	// Patella-Plus: a row for the mods and modules below Hotkeys', unless a developer forbade both: what is below it moves down.
	const bool HasMods = Preferences().GetModsAllowed();
	const int ModsPitch = HasMods || Preferences().GetModulesInFolder() ? SkinProperties().OptionsDialog.HotkeysButton.y - SkinProperties().OptionsDialog.NetworkButton.y : 0;
	TComponent::SetSize(SkinProperties().OptionsDialog.Width, SkinProperties().OptionsDialog.Height - Shift + ModsPitch);
	TTextButton *Button = new TTextButton(0, 0, "General", SKIN_LARGE_BUTTON_UP, SKIN_LARGE_BUTTON_DOWN, TCallback(this, EVENT_OPTIONS_GENERAL), nullptr);
	TLabel *Label = new TLabel(SkinProperties().Dialog.TextFont, TextChangeGeneralOptions);
	InsertChild(Button);
	SetChildPosition(Button, SkinProperties().OptionsDialog.GeneralButton.x, SkinProperties().OptionsDialog.GeneralButton.y);
	InsertChild(Label);
	SetChildPosition(Label, SkinProperties().OptionsDialog.GeneralLabel.x, SkinProperties().OptionsDialog.GeneralLabel.y);
	Button = new TTextButton(0, 0, "Graphics", SKIN_LARGE_BUTTON_UP, SKIN_LARGE_BUTTON_DOWN, TCallback(this, EVENT_OPTIONS_GRAPHICS), nullptr);
	Label = new TLabel(SkinProperties().Dialog.TextFont, TextChangeGraphicsOptions);
	InsertChild(Button);
	SetChildPosition(Button, SkinProperties().OptionsDialog.GraphicsButton.x, SkinProperties().OptionsDialog.GraphicsButton.y);
	InsertChild(Label);
	SetChildPosition(Label, SkinProperties().OptionsDialog.GraphicsLabel.x, SkinProperties().OptionsDialog.GraphicsLabel.y);
	Button = new TTextButton(0, 0, "Console", SKIN_LARGE_BUTTON_UP, SKIN_LARGE_BUTTON_DOWN, TCallback(this, EVENT_OPTIONS_CONSOLE), nullptr);
	Label = new TLabel(SkinProperties().Dialog.TextFont, TextCustomiseConsole);
	InsertChild(Button);
	SetChildPosition(Button, SkinProperties().OptionsDialog.ConsoleButton.x, SkinProperties().OptionsDialog.ConsoleButton.y);
	InsertChild(Label);
	SetChildPosition(Label, SkinProperties().OptionsDialog.ConsoleLabel.x, SkinProperties().OptionsDialog.ConsoleLabel.y);
	if (Network) {
		Button = new TTextButton(0, 0, "Network", SKIN_LARGE_BUTTON_UP, SKIN_LARGE_BUTTON_DOWN, TCallback(this, EVENT_OPTIONS_NETWORK), nullptr);
		Label = new TLabel(0, 0, SkinProperties().Dialog.TextFont, TextChangeNetworkSettings);
		InsertChild(Button);
		SetChildPosition(Button, SkinProperties().OptionsDialog.NetworkButton.x, SkinProperties().OptionsDialog.NetworkButton.y);
		InsertChild(Label);
		SetChildPosition(Label, SkinProperties().OptionsDialog.NetworkLabel.x, SkinProperties().OptionsDialog.NetworkLabel.y);
	}
	Button = new TTextButton(0, 0, "Hotkeys", SKIN_LARGE_BUTTON_UP, SKIN_LARGE_BUTTON_DOWN, TCallback(this, EVENT_OPTIONS_HOTKEYS), nullptr);
	Label = new TLabel(SkinProperties().Dialog.TextFont, TextEditHotkeys);
	InsertChild(Button);
	SetChildPosition(Button, SkinProperties().OptionsDialog.HotkeysButton.x, SkinProperties().OptionsDialog.HotkeysButton.y - Shift);
	InsertChild(Label);
	SetChildPosition(Label, SkinProperties().OptionsDialog.HotkeysLabel.x, SkinProperties().OptionsDialog.HotkeysLabel.y - Shift);
	if (ModsPitch != 0) {
		Button = new TTextButton(0, 0, HasMods ? "Mods" : "Modules", SKIN_LARGE_BUTTON_UP, SKIN_LARGE_BUTTON_DOWN, TCallback(this, EVENT_OPTIONS_MODS), nullptr);
		Label = new TLabel(SkinProperties().Dialog.TextFont, HasMods ? "Turn mods on and off" : "Turn modules on and off");
		InsertChild(Button);
		SetChildPosition(Button, SkinProperties().OptionsDialog.HotkeysButton.x, SkinProperties().OptionsDialog.HotkeysButton.y - Shift + ModsPitch);
		InsertChild(Label);
		SetChildPosition(Label, SkinProperties().OptionsDialog.HotkeysLabel.x, SkinProperties().OptionsDialog.HotkeysLabel.y - Shift + ModsPitch);
	}
	Button = new TTextButton(0, 0, "Motd", SKIN_LARGE_BUTTON_UP, SKIN_LARGE_BUTTON_DOWN, TCallback(this, EVENT_OPTIONS_MOTD), nullptr);
	Label = new TLabel(0, 0, SkinProperties().Dialog.TextFont, TextShowMotD);
	InsertChild(Button);
	SetChildPosition(Button, SkinProperties().OptionsDialog.MotdButton.x, SkinProperties().OptionsDialog.MotdButton.y - Shift + ModsPitch);
	InsertChild(Label);
	SetChildPosition(Label, SkinProperties().OptionsDialog.MotdLabel.x, SkinProperties().OptionsDialog.MotdLabel.y - Shift + ModsPitch);
	TSeparator *Separator = new TSeparator(true);
	InsertChild(Separator);
	TRect SeparatorArea = SkinProperties().OptionsDialog.Separator;
	SeparatorArea.y += ModsPitch - Shift;
	SetChildArea(Separator, SeparatorArea);
	Arrange();
}

void TOptionsDialog::KeyPress(int Key)
{
	if (Key == KEY_RETURN)
		HandleEvent(1);
	else if (Key == KEY_ESCAPE)
		HandleEvent(EVENT_CANCEL);
}

// Closing saves the options; each button opens its dialog and this one
// again after it (0x21).
void TOptionsDialog::HandleEvent(int Event)
{
	switch (Event) {
	case 1:
	case EVENT_CANCEL:
		Preferences().SavePreferences(Talk());
		break;
	case EVENT_OPTIONS_NETWORK:
		Interaction().AddMessage(MESSAGE_NETWORK_OPTIONS_DIALOG, 0, 0);
		Interaction().AddMessage(MESSAGE_OPTIONS_DIALOG, 0, 0);
		break;
	case EVENT_OPTIONS_GRAPHICS:
		Interaction().AddMessage(MESSAGE_GRAPHICS_OPTIONS_DIALOG, 0, 0);
		Interaction().AddMessage(MESSAGE_OPTIONS_DIALOG, 0, 0);
		break;
	case EVENT_OPTIONS_CONSOLE:
		Interaction().AddMessage(MESSAGE_CONSOLE_OPTIONS_DIALOG, 0, 0);
		Interaction().AddMessage(MESSAGE_OPTIONS_DIALOG, 0, 0);
		break;
	case EVENT_OPTIONS_HOTKEYS:
		Interaction().AddMessage(MESSAGE_HOTKEY_DIALOG, 0, 0);
		Interaction().AddMessage(MESSAGE_OPTIONS_DIALOG, 0, 0);
		break;
	case EVENT_OPTIONS_MODS: // Patella-Plus
		Interaction().AddMessage(MESSAGE_MODS_DIALOG, 0, 0);
		Interaction().AddMessage(MESSAGE_OPTIONS_DIALOG, 0, 0);
		break;
	case EVENT_OPTIONS_GENERAL:
		Interaction().AddMessage(MESSAGE_GENERAL_OPTIONS_DIALOG, 0, 0);
		Interaction().AddMessage(MESSAGE_OPTIONS_DIALOG, 0, 0);
		break;
	case EVENT_OPTIONS_MOTD:
		Interaction().AddMessage(MESSAGE_MESSAGE_OF_THE_DAY, 0, 0);
		Interaction().AddMessage(MESSAGE_OPTIONS_DIALOG, 0, 0);
		break;
	default:
		TERROR1("unknown event", Event);
	}
	Interaction().SetActionState(ACTIONSTATE_NONE);
}

// --- TGeneralOptionsDialog ------------------------------------------------------

TGeneralOptionsDialog::TGeneralOptionsDialog(void (*_OpenURL)(const char *URL))
{
	OpenURL = _OpenURL;
	// Patella-Plus: Drag Full Stacks, Continuous Key Walking and Floating Windows are three more rows below the original five,
	// a row's pitch apart. The body grows by those pitches, and TDialog fits itself and its bottom-anchored buttons around the body. The options a
	// developer forced (BuildConfig.h) have no box: the rows below move up and the body shrinks by a pitch each.
	using namespace patella::buildconfig;
	const int RowPitch = SkinProperties().GeneralOptionsDialogAutoChaseOff.y - SkinProperties().GeneralOptionsDialogClassicControl.y;
	TRect DragFullStacksArea = SkinProperties().GeneralOptionsDialogTextualEffects;
	DragFullStacksArea.y += RowPitch;
	TRect HeldKeyWalkingArea = DragFullStacksArea;
	HeldKeyWalkingArea.y += RowPitch;
	TRect FloatingWindowsArea = HeldKeyWalkingArea;
	FloatingWindowsArea.y += RowPitch;
	ClassicControl = NewOptionCheckBox(patella::buildtexts::ClassicControlLabel, OptionClassicControl);
	AutoChaseOff = NewOptionCheckBox("Auto Chase Off", OptionAutoChaseOff);
	// Patella-Plus: 8.60 has no event help and no box for it (Tibia.exe 8.60 FUN_00491d30).
	ShowHints = patella::HasEventHelp(Preferences().GetClientVersion()) ? NewOptionCheckBox("Show Hints", OptionShowNewHints) : nullptr;
	CreatureNames = NewOptionCheckBox("Show Names of Creatures", OptionCreatureInfo);
	TextualEffects = NewOptionCheckBox("Show Textual Effects", OptionTextualEffects);
	DragFullStacks = NewOptionCheckBox("Drag Full Stacks", OptionDragFullStacks);
	HeldKeyWalking = NewOptionCheckBox("Continuous Key Walking", OptionHeldKeyWalking);
	FloatingWindows = NewOptionCheckBox("Floating Windows", OptionFloatingWindows);
	// SetChildArea needs the dialog's size: the full one first, the forced options' rows taken off below.
	TComponent::SetSize(SkinProperties().GeneralOptionsDialogWidth, SkinProperties().GeneralOptionsDialogHeight + 3 * RowPitch);
	const int EmptyRows = PlaceOptionRows(*this,
		std::array<TOptionRow, 8>{{{ClassicControl, false}, {AutoChaseOff, false},
			{ShowHints, false}, {CreatureNames, false},
			{TextualEffects, false}, {DragFullStacks, false}, {HeldKeyWalking, false},
			{FloatingWindows, false}}},
		std::array<TRect, 8>{SkinProperties().GeneralOptionsDialogClassicControl, SkinProperties().GeneralOptionsDialogAutoChaseOff,
			SkinProperties().GeneralOptionsDialogShowHints, SkinProperties().GeneralOptionsDialogCreatureNames,
			SkinProperties().GeneralOptionsDialogTextualEffects, DragFullStacksArea, HeldKeyWalkingArea, FloatingWindowsArea});
	TComponent::SetSize(SkinProperties().GeneralOptionsDialogWidth,
		SkinProperties().GeneralOptionsDialogHeight + 3 * RowPitch - EmptyRows * RowPitch);
	if (ClassicControl != nullptr)
		ClassicControl->SetChecked(Preferences().GetClassicControl());
	if (AutoChaseOff != nullptr)
		AutoChaseOff->SetChecked(Preferences().GetAutoChaseOff());
	if (ShowHints != nullptr)
		ShowHints->SetChecked(Preferences().GetShowNewHints());
	if (CreatureNames != nullptr)
		CreatureNames->SetChecked(Preferences().GetCreatureInfo() != 0);
	if (TextualEffects != nullptr)
		TextualEffects->SetChecked(Preferences().GetTextualEffects());
	if (DragFullStacks != nullptr)
		DragFullStacks->SetChecked(Preferences().GetDragFullStacks());
	if (HeldKeyWalking != nullptr)
		HeldKeyWalking->SetChecked(Preferences().GetHeldKeyWalking());
	if (FloatingWindows != nullptr)
		FloatingWindows->SetChecked(Preferences().GetFloatingWindows());
	Arrange();
}

// The creature names are creature info 2 (names and bars) or 0. Help (701)
// keeps the dialog open. Patella-Plus: a forced option has no box and keeps its value.
void TGeneralOptionsDialog::HandleEvent(int Event)
{
	switch (Event) {
	case 1:
		if (ClassicControl != nullptr)
			Preferences().SetClassicControl(ClassicControl->IsChecked());
		if (AutoChaseOff != nullptr)
			Preferences().SetAutoChaseOff(AutoChaseOff->IsChecked());
		if (ShowHints != nullptr)
			Preferences().SetShowNewHints(ShowHints->IsChecked());
		if (CreatureNames != nullptr)
			Preferences().SetCreatureInfo(CreatureNames->IsChecked() ? 2 : 0);
		if (TextualEffects != nullptr)
			Preferences().SetTextualEffects(TextualEffects->IsChecked());
		if (DragFullStacks != nullptr)
			Preferences().SetDragFullStacks(DragFullStacks->IsChecked());
		if (HeldKeyWalking != nullptr)
			Preferences().SetHeldKeyWalking(HeldKeyWalking->IsChecked());
		if (FloatingWindows != nullptr)
			Preferences().SetFloatingWindows(FloatingWindows->IsChecked());
		Interaction().SetActionState(ACTIONSTATE_NONE);
		break;
	case EVENT_CANCEL:
		Interaction().SetActionState(ACTIONSTATE_NONE);
		break;
	case EVENT_HELP:
		OpenURL(TextOptionsURL);
		break;
	default:
		TERROR1("unknown event", Event);
	}
}

// --- TGraphicsOptionsDialog ------------------------------------------------------

// The selection is the configured fullscreen mode (by size and depth),
// else the first.
TGraphicsOptionsDialog::TGraphicsOptionsDialog(void (*_OpenURL)(const char *URL), void (*_SetDisplayMode)(int Mode),
	TWindow *_Parent)
{
	OpenURL = _OpenURL;
	SetDisplayMode = _SetDisplayMode;
	Parent = _Parent;
	Fullscreen = new TCheckBox("Fullscreen");
	ResolutionList = new TListBox(NoCallback, NoCallback);
	AdvancedButton = new TTextButton(0, 0, "Advanced", SKIN_LARGE_BUTTON_UP, SKIN_LARGE_BUTTON_DOWN, TCallback(this, EVENT_OPTIONS_ADVANCED), nullptr);
	TLabel *ResolutionLabel = new TLabel(0, 0, SkinProperties().Dialog.TextFont, TextAvailableResolutions);
	TLabel *AdvancedLabel = new TLabel(0, 0, SkinProperties().Dialog.TextFont, TextAdvancedSettings);
	InsertChild(Fullscreen);
	InsertChild(ResolutionList);
	InsertChild(ResolutionLabel);
	InsertChild(AdvancedLabel);
	InsertChild(AdvancedButton);
	TComponent::SetSize(SkinProperties().GraphicsOptionsDialogWidth, SkinProperties().GraphicsOptionsDialogHeight);
	SetChildArea(Fullscreen, SkinProperties().GraphicsOptionsDialogFullscreen);
	SetChildArea(ResolutionList, SkinProperties().GraphicsOptionsDialogResolutionList);
	SetChildArea(ResolutionLabel, SkinProperties().GraphicsOptionsDialogResolutionLabel);
	SetChildArea(AdvancedLabel, SkinProperties().GraphicsOptionsDialogAdvancedLabel);
	SetChildPosition(AdvancedButton, SkinProperties().GraphicsOptionsDialogAdvancedButton.x, SkinProperties().GraphicsOptionsDialogAdvancedButton.y);
	Fullscreen->SetChecked(Preferences().GetViewMode() == 2);
	// GetFullscreenModes stores its new[] list (or NULL) through the pointer it is given; Modes takes it over. The
	// surface writes the pointer before anything else.
	TFullscreenMode *List = nullptr;
	NumberOfModes = GraphicsEngine().GetSurface()->GetFullscreenModes(&List);
	Modes.reset(List);
	const TFullscreenMode *Current = Preferences().GetFullscreenMode();
	for (int i = 0; i < NumberOfModes; i++) {
		TFixedString<16> Frequency;
		Frequency.Format(", {} Hz", Modes[i].Frequency);
		TFixedString<244> Line;
		Line.Format("{}*{}, {} Bits{}", Modes[i].Width, Modes[i].Height, Modes[i].Depth,
			Modes[i].Frequency != 0 ? Frequency.Chars : "");
		ResolutionList->AddLine(Line);
		if (i == 0
			|| (Current->Width == Modes[i].Width && Current->Height == Modes[i].Height
				&& Current->Depth == Modes[i].Depth))
			ResolutionList->SetSelection(i);
	}
	Arrange();
}

// Only the arrow keys up and down reach the list.
void TGraphicsOptionsDialog::KeyPress(int Key)
{
	switch (Key) {
	case KEY_RETURN:
		HandleEvent(1);
		break;
	case KEY_ESCAPE:
		HandleEvent(EVENT_CANCEL);
		break;
	case KEY_UP:
		ResolutionList->KeyPress(KEY_UP);
		break;
	case KEY_DOWN:
		ResolutionList->KeyPress(KEY_DOWN);
		break;
	default:
		break;
	}
}

// OK stores the selected mode and switches the display mode when the
// fullscreen setting changed (to fullscreen only with a selected mode); with
// fullscreen checked the windows are then arranged for the screen's size.
// Advanced (407) closes and opens the advanced options and this dialog again;
// Help (701) keeps it open.
void TGraphicsOptionsDialog::HandleEvent(int Event)
{
	if (Event == 1) {
		const int ViewMode = Preferences().GetViewMode();
		const bool FullscreenChecked = Fullscreen->IsChecked();
		if (ResolutionList->GetSelection() != -1)
			Preferences().SetFullscreenMode(&Modes[ResolutionList->GetSelection()]);
		if ((ViewMode == 2) != FullscreenChecked
			&& (!Fullscreen->IsChecked() || ResolutionList->GetSelection() != -1))
			SetDisplayMode(Fullscreen->IsChecked() + 1);
		if (Fullscreen->IsChecked())
			GUI().Resize(0, 0); // Control.cpp's
	} else if (Event == EVENT_OPTIONS_ADVANCED) {
		Interaction().AddMessageFirst(MESSAGE_GRAPHICS_OPTIONS_DIALOG, 0, 0);
		Interaction().AddMessageFirst(MESSAGE_ADVANCED_GRAPHICS_DIALOG, reinterpret_cast<std::intptr_t>(Parent), 0);
	} else if (Event == EVENT_HELP) {
		OpenURL(TextGraphicsOptionsURL);
		return;
	}
	Interaction().SetActionState(ACTIONSTATE_NONE);
}

// --- TAdvancedGraphicsDialog ------------------------------------------------------

// Fullscreen allows no change of the graphics device; otherwise the GPU
// button needs a GPU and the CPU button the CPU driver. ShowDevice selects
// the button of the device choice.
TAdvancedGraphicsDialog::TAdvancedGraphicsDialog(void (*_OpenURL)(const char *URL), TComponent *_Receiver)
{
	OpenURL = _OpenURL;
	Receiver = _Receiver;
	DeviceGroup.reset(new TRadioButtonGroup);
	// Patella-Plus: Anti-aliasing is a fourth row below the original three, one row's pitch further down. The frame
	// rate's bar and texts move down by that pitch and the body grows by it (TDialog fits itself around the body). The
	// options a developer forced (BuildConfig.h) have no box: the rows below, the bar and its texts move up a pitch each.
	using namespace patella::buildconfig;
	const int Pitch = SkinProperties().AdvancedGraphicsDialog.NoStretching.y - SkinProperties().AdvancedGraphicsDialog.LightEffects.y;
	// Patella-Plus: 8.00's "Set ambient light" text and bar (Tibia.exe 8.00 FUN_004857d0) are above the rows, which
	// move 40 pixels down; the frame rate's texts and bar 33, the body 29 (its layout, FUN_004a86c0).
	const bool Ambient = patella::HasAmbientLight(Preferences().GetClientVersion()) && !patella::buildconfig::IsForced(OptionAmbientLight);
	AmbientShift = Ambient ? 40 : 0;
	const int AmbientBodyShift = Ambient ? 29 : 0;
	const int AmbientFramerateShift = Ambient ? 33 : 0;
	TRect LightEffectsArea = SkinProperties().AdvancedGraphicsDialog.LightEffects;
	TRect NoStretchingArea = SkinProperties().AdvancedGraphicsDialog.NoStretching;
	TRect MousepointerArea = SkinProperties().AdvancedGraphicsDialog.WindowsMousepointer;
	LightEffectsArea.y += AmbientShift;
	NoStretchingArea.y += AmbientShift;
	MousepointerArea.y += AmbientShift;
	TRect AntialiasingArea = MousepointerArea;
	AntialiasingArea.y += Pitch;
	LightEffects = NewOptionCheckBox("Show Light Effects", OptionLightEffects);
	NoStretching = NewOptionCheckBox(patella::UsesInterface800(Preferences().GetClientVersion()) ? "Don't Stretch/Shrink Game Window" : "Don't stretch/shrink the Map", OptionNoStretching); // 8.00's, 7.72's
	Antialiasing = NewOptionCheckBox("Anti-aliasing", OptionAntialiasing);
	WindowsMousepointer = NewOptionCheckBox("Windows Mouse Pointer", OptionWindowsMousepointer);
	// SetChildArea needs the dialog's size: the full one first, the forced options' rows taken off below.
	// Patella-Plus: 8.00's is 230 wide (Tibia.exe 8.00 FUN_004a86c0's DAT_006162e8), for its longer stretch text.
	const int Width = patella::UsesInterface800(Preferences().GetClientVersion()) ? 230 : SkinProperties().AdvancedGraphicsDialog.Width;
	TComponent::SetSize(Width, SkinProperties().AdvancedGraphicsDialog.Height + Pitch + AmbientBodyShift);
	// Light needs a surface that shades rectangles; without one its box is greyed, as the original's.
	const int EmptyRows = PlaceOptionRows(*this,
		std::array<TOptionRow, 4>{{{LightEffects, !GraphicsEngine().GetSurface()->CanShadeRectangles()},
			{NoStretching, false}, {WindowsMousepointer, false},
			{Antialiasing, false}}},
		std::array<TRect, 4>{LightEffectsArea, NoStretchingArea, MousepointerArea, AntialiasingArea});
	RowPitch = Pitch - EmptyRows * Pitch + AmbientFramerateShift;
	TRect FramerateArea = SkinProperties().AdvancedGraphicsDialog.Framerate;
	FramerateArea.y += RowPitch;
	Framerate = new THorizontalScrollBar(10, 201, 10, 11, 1, TCallback(this, EVENT_FRAMERATE));
	// The graphics device choice in the original's engine buttons' places, with their events (MainWindow.cpp:
	// 800, 801, 802; Control.cpp ChangeDevice). The buttons are 58 pixels wide (skin 16), which
	// "CPU (compatibility)" does not fit: its help text says it. The line above them is as wide as the dialog;
	// a longer device name is shortened, the whole one is its help.
	DeviceLabelName[0] = 0;
	DeviceLabel = new TLabel(SkinProperties().AdvancedGraphicsDialog.DeviceLabel.x, SkinProperties().AdvancedGraphicsDialog.DeviceLabel.y,
		Width - SkinProperties().AdvancedGraphicsDialog.DeviceLabel.x,
		Graphics().GetFontLineHeight(SkinProperties().Dialog.TextFont.FontNumber), SkinProperties().Dialog.TextFont,
		TextSelectDevice, true);
	TLabel *Label = DeviceLabel;
	AutomaticButton = new TTextButton(SkinProperties().AdvancedGraphicsDialog.DirectX5Button.x, SkinProperties().AdvancedGraphicsDialog.DirectX5Button.y,
		"Automatic", SKIN_MEDIUM_BUTTON_UP, SKIN_MEDIUM_BUTTON_DOWN, TCallback(_Receiver, EVENT_DEVICE_AUTOMATIC), TextUseAutomaticDevice);
	AutomaticButton->SetRadioButtonGroup(DeviceGroup.get());
	GpuButton = new TTextButton(SkinProperties().AdvancedGraphicsDialog.DirectX9Button.x, SkinProperties().AdvancedGraphicsDialog.DirectX9Button.y,
		"GPU", SKIN_MEDIUM_BUTTON_UP, SKIN_MEDIUM_BUTTON_DOWN, TCallback(_Receiver, EVENT_DEVICE_GPU), TextUseGpuDevice);
	GpuButton->SetRadioButtonGroup(DeviceGroup.get());
	CpuButton = new TTextButton(SkinProperties().AdvancedGraphicsDialog.OpenGLButton.x, SkinProperties().AdvancedGraphicsDialog.OpenGLButton.y,
		"CPU", SKIN_MEDIUM_BUTTON_UP, SKIN_MEDIUM_BUTTON_DOWN, TCallback(_Receiver, EVENT_DEVICE_CPU), TextUseCpuDevice);
	CpuButton->SetRadioButtonGroup(DeviceGroup.get());
	InsertChild(Label);
	InsertChild(AutomaticButton);
	InsertChild(GpuButton);
	InsertChild(CpuButton);
	InsertChild(Framerate);
	TComponent::SetSize(Width, SkinProperties().AdvancedGraphicsDialog.Height + RowPitch - AmbientFramerateShift + AmbientBodyShift);
	SetChildArea(Framerate, FramerateArea);
	if (Ambient) {
		AmbientLight = new THorizontalScrollBar(0, 128, Preferences().GetAmbientLight(), 8, 1, NoCallback);
		InsertChild(AmbientLight);
		SetChildArea(AmbientLight, TRect(0, 66, 0, 12));
		AmbientLight->Range->SetValue(Preferences().GetAmbientLight());
	}
	if (LightEffects != nullptr)
		LightEffects->SetChecked(Preferences().GetLightEffects());
	if (NoStretching != nullptr)
		NoStretching->SetChecked(Preferences().GetNoStretching());
	if (WindowsMousepointer != nullptr)
		WindowsMousepointer->SetChecked(Preferences().GetWindowsMousepointer());
	if (Antialiasing != nullptr)
		Antialiasing->SetChecked(Preferences().GetAntialiasing());
	int FramerateLimit = Preferences().GetConfineFramerate();
	if (FramerateLimit < 10)
		FramerateLimit = 201;
	Framerate->Range->SetValue(FramerateLimit);
	if (Preferences().GetViewMode() == 2) {
		AutomaticButton->SetEnabled(false);
		GpuButton->SetEnabled(false);
		CpuButton->SetEnabled(false);
	} else {
		// GPU without a GPU, CPU without the CPU driver next to the executable (vulkan/DeviceSettings.h).
		if (GetNumberOfGpus() == 0)
			GpuButton->SetEnabled(false);
		if (GetCpuDriverManifest().empty())
			CpuButton->SetEnabled(false);
	}
	ShowDevice();
	Arrange();
}

// The device choice's button selected, and the line above the buttons naming the device in use, when
// that changed.
void TAdvancedGraphicsDialog::ShowDevice()
{
	switch (patella::vulkan::ButtonOf(GetDeviceChoice())) {
	case patella::vulkan::TDeviceButton::Automatic:
		DeviceGroup->Selected = AutomaticButton;
		break;
	case patella::vulkan::TDeviceButton::Gpu:
		DeviceGroup->Selected = GpuButton;
		break;
	case patella::vulkan::TDeviceButton::Cpu:
		DeviceGroup->Selected = CpuButton;
		break;
	}
	const char *Name = GetDeviceName();
	if (strncmp(Name, DeviceLabelName, sizeof(DeviceLabelName) - 1) == 0)
		return;
	snprintf(DeviceLabelName, sizeof(DeviceLabelName), "%s", Name);
	TFixedString<sizeof(DeviceLabelName) + 16> Text;
	if (DeviceLabelName[0] != 0)
		snprintf(Text, sizeof(Text), "Device: %s", DeviceLabelName.Chars);
	else
		snprintf(Text, sizeof(Text), "%s", TextSelectDevice);
	DeviceLabel->SetText(Text, true);
}

// Draws the frame rate texts over the children and shows the device
// choice's button as selected and the device in use (ShowDevice).
void TAdvancedGraphicsDialog::Draw(int Surface, int x, int y)
{
	TWindow::Draw(Surface, x, y);
	TFixedString<612> Text;
	if (AmbientLight != nullptr) {
		Text.Format("Set ambient light: {} %", AmbientLight->Range->Value * 100 / 128);
		Graphics().PrintFormattedText(Surface, x, 51 + y, SkinProperties().Dialog.TextFont, Text);
	}
	if (Framerate->Range->Value < 201)
		Text.Format("Adjust framerate limit: {}", Framerate->Range->Value);
	else
		Text.Assign("Adjust framerate limit: max");
	Graphics().PrintFormattedText(Surface, SkinProperties().AdvancedGraphicsDialog.FramerateLimitText.x + x, SkinProperties().AdvancedGraphicsDialog.FramerateLimitText.y + RowPitch + y,
		SkinProperties().Dialog.TextFont, Text);
	const double FPS = GraphicsEngine().GetSurface()->GetFPS();
	Text.Format("Current framerate: {:2.2f}", FPS);
	Graphics().PrintFormattedText(Surface, SkinProperties().AdvancedGraphicsDialog.CurrentFramerateText.x + x, SkinProperties().AdvancedGraphicsDialog.CurrentFramerateText.y + RowPitch + y,
		SkinProperties().Dialog.TextFont, Text);
	ShowDevice();
}

// The frame rate bar (30) sets the limit while it moves; Cancel (2)
// restores the configured one. Turning on "don't stretch" makes the
// receiver arrange the game window again (event 9).
void TAdvancedGraphicsDialog::HandleEvent(int Event)
{
	if (Event == 1) {
		// Patella-Plus: a forced option has no box and keeps its value.
		const bool Rearrange = NoStretching != nullptr && !Preferences().GetNoStretching() && NoStretching->IsChecked();
		if (NoStretching != nullptr)
			Preferences().SetNoStretching(NoStretching->IsChecked());
		if (WindowsMousepointer != nullptr)
			Preferences().SetWindowsMousepointer(WindowsMousepointer->IsChecked());
		if (LightEffects != nullptr)
			Preferences().SetLightEffects(LightEffects->IsChecked());
		if (Antialiasing != nullptr)
			Preferences().SetAntialiasing(Antialiasing->IsChecked());
		if (AmbientLight != nullptr)
			Preferences().SetAmbientLight(AmbientLight->Range->Value);
		Preferences().SetConfineFramerate(Framerate->Range->Value);
		GraphicsEngine().GetSurface()->SetFramerateLimit(Preferences().GetConfineFramerate());
		if (Rearrange)
			Receiver->HandleEvent(EVENT_REARRANGE);
	} else if (Event == EVENT_HELP) {
		OpenURL(TextAdvancedGraphicsURL);
		return;
	} else if (Event == EVENT_FRAMERATE) {
		GraphicsEngine().GetSurface()->SetFramerateLimit(Framerate->Range->Value);
		return;
	} else if (Event == EVENT_CANCEL) {
		GraphicsEngine().GetSurface()->SetFramerateLimit(Preferences().GetConfineFramerate());
	}
	Interaction().SetActionState(ACTIONSTATE_NONE);
}

// --- TConsoleOptionsDialog --------------------------------------------------------

TConsoleOptionsDialog::TConsoleOptionsDialog(void (*_OpenURL)(const char *URL))
{
	OpenURL = _OpenURL;
	// Patella-Plus: the options a developer forced (BuildConfig.h) have no box; the rows below move up and the body shrinks
	// by a row's pitch each.
	using namespace patella::buildconfig;
	const int RowPitch = SkinProperties().ConsoleOptionsDialogEventMessages.y - SkinProperties().ConsoleOptionsDialogInfoMessages.y;
	InfoMessages = NewOptionCheckBox("Show Info Messages in Console", OptionInfoMessages);
	EventMessages = NewOptionCheckBox("Show Event Messages in Console", OptionEventMessages);
	StatusMessages = NewOptionCheckBox("Show Status Messages in Console", OptionStatusMessages);
	int EmptyRows = 0;
	if (patella::UsesInterface800(Preferences().GetClientVersion())) {
		// Patella-Plus: 8.00's (Tibia.exe 8.00 FUN_004865f0): "Timestamps", and the speaker levels before the last row.
		TimeStamps = NewOptionCheckBox("Show Timestamps in Console", OptionTimeStamps);
		LevelsInConsole = NewOptionCheckBox("Show Levels in Console", OptionLevelsInConsole);
		PrivateMessages = NewOptionCheckBox("Show Private Messages in Game Window", OptionPrivateMessages);
		const int Height = SkinProperties().ConsoleOptionsDialogHeight + RowPitch;
		TRect LevelsRow = SkinProperties().ConsoleOptionsDialogPrivateMessages;
		TRect PrivateRow = LevelsRow;
		PrivateRow.y += RowPitch;
		TComponent::SetSize(SkinProperties().ConsoleOptionsDialogWidth, Height);
		EmptyRows = PlaceOptionRows(*this,
			std::array<TOptionRow, 6>{{{InfoMessages, false}, {EventMessages, false}, {StatusMessages, false},
				{TimeStamps, false}, {LevelsInConsole, false}, {PrivateMessages, false}}},
			std::array<TRect, 6>{SkinProperties().ConsoleOptionsDialogInfoMessages, SkinProperties().ConsoleOptionsDialogEventMessages,
				SkinProperties().ConsoleOptionsDialogStatusMessages, SkinProperties().ConsoleOptionsDialogTimeStamps, LevelsRow,
				PrivateRow});
		TComponent::SetSize(SkinProperties().ConsoleOptionsDialogWidth, Height - EmptyRows * RowPitch);
	} else {
		TimeStamps = NewOptionCheckBox("Show Timestamp in Console", OptionTimeStamps);
		PrivateMessages = NewOptionCheckBox("Show Private Messages in Game Window", OptionPrivateMessages);
		// SetChildArea needs the dialog's size: the full one first, the forced options' rows taken off below.
		TComponent::SetSize(SkinProperties().ConsoleOptionsDialogWidth, SkinProperties().ConsoleOptionsDialogHeight);
		EmptyRows = PlaceOptionRows(*this,
			std::array<TOptionRow, 5>{{{InfoMessages, false}, {EventMessages, false},
				{StatusMessages, false}, {TimeStamps, false},
				{PrivateMessages, false}}},
			std::array<TRect, 5>{SkinProperties().ConsoleOptionsDialogInfoMessages, SkinProperties().ConsoleOptionsDialogEventMessages,
				SkinProperties().ConsoleOptionsDialogStatusMessages, SkinProperties().ConsoleOptionsDialogTimeStamps,
				SkinProperties().ConsoleOptionsDialogPrivateMessages});
		TComponent::SetSize(SkinProperties().ConsoleOptionsDialogWidth, SkinProperties().ConsoleOptionsDialogHeight - EmptyRows * RowPitch);
	}
	if (LevelsInConsole != nullptr)
		LevelsInConsole->SetChecked(Preferences().GetLevelsInConsole());
	if (InfoMessages != nullptr)
		InfoMessages->SetChecked(Preferences().GetInfoMessages());
	if (EventMessages != nullptr)
		EventMessages->SetChecked(Preferences().GetEventMessages());
	if (StatusMessages != nullptr)
		StatusMessages->SetChecked(Preferences().GetStatusMessages());
	if (TimeStamps != nullptr)
		TimeStamps->SetChecked(Preferences().GetTimeStamps());
	if (PrivateMessages != nullptr)
		PrivateMessages->SetChecked(Preferences().GetPrivateMessages());
	Arrange();
}

// Patella-Plus: a forced option has no box and keeps its value.
void TConsoleOptionsDialog::HandleEvent(int Event)
{
	if (Event == 1) {
		if (InfoMessages != nullptr)
			Preferences().SetInfoMessages(InfoMessages->IsChecked());
		if (EventMessages != nullptr)
			Preferences().SetEventMessages(EventMessages->IsChecked());
		if (StatusMessages != nullptr)
			Preferences().SetStatusMessages(StatusMessages->IsChecked());
		if (TimeStamps != nullptr)
			Preferences().SetTimeStamps(TimeStamps->IsChecked());
		if (LevelsInConsole != nullptr)
			Preferences().SetLevelsInConsole(LevelsInConsole->IsChecked());
		if (PrivateMessages != nullptr)
			Preferences().SetPrivateMessages(PrivateMessages->IsChecked());
		Talk().SetConsoleChanged();
	} else if (Event == EVENT_HELP) {
		OpenURL(TextConsoleOptionsURL);
		return;
	}
	Interaction().SetActionState(ACTIONSTATE_NONE);
}

// --- TNetworkOptionsDialog ---------------------------------------------------------

TNetworkOptionsDialog::TNetworkOptionsDialog(void (*_OpenURL)(const char *URL))
{
	OpenURL = _OpenURL;
	TComponent::SetSize(SkinProperties().NetworkOptionsDialogWidth, SkinProperties().NetworkOptionsDialogHeight);
	// Patella-Plus: a forced option (BuildConfig.h) leaves the dialog with its buttons only.
	TestServerLogin = NewOptionCheckBox("Test Server Login", patella::buildconfig::OptionTestServerLogin);
	PlaceOptionRows(*this, std::array<TOptionRow, 1>{{{TestServerLogin, false}}},
		std::array<TRect, 1>{SkinProperties().NetworkOptionsDialogTestServerLogin});
	if (TestServerLogin != nullptr)
		TestServerLogin->SetChecked(Preferences().GetTestServerLogin());
	Arrange();
}

void TNetworkOptionsDialog::HandleEvent(int Event)
{
	if (Event == 1) {
		if (TestServerLogin != nullptr)
			Preferences().SetTestServerLogin(TestServerLogin->IsChecked());
	} else if (Event == EVENT_HELP) {
		OpenURL(TextNetworkOptionsURL);
		return;
	}
	Interaction().SetActionState(ACTIONSTATE_NONE);
}

// --- THotkeyDialog -------------------------------------------------------------------

// Every hotkey gets a line (271 characters at most) that UpdateLine
// fills. Patella-Plus: 8.00's is 251x313 with an object below the text (Tibia.exe 8.00 FUN_0048ba30, its layout
// FUN_004a86c0); ObjectType, when not 0, is the object picked for the hotkey whose Select Object was pressed.
namespace {
int PendingHotkeyObject = -1; // Patella-Plus: the hotkey whose object the player picks (8.00's DAT_006095b4)
enum : int {
	EVENT_HOTKEY_SELECT_OBJECT = 34,
	EVENT_HOTKEY_CLEAR_OBJECT = 35,
	EVENT_HOTKEY_USE_YOURSELF = 36,
	EVENT_HOTKEY_USE_TARGET = 37,
	EVENT_HOTKEY_USE_CROSSHAIRS = 38,
};
} // namespace

THotkeyDialog::THotkeyDialog(int ObjectType, int ObjectData)
{
	const bool Objects800 = patella::HasObjectHotkeys(Preferences().GetClientVersion());
	if (Objects800)
		TComponent::SetSize(251, 313);
	else
		TComponent::SetSize(SkinProperties().HotkeyDialogWidth, SkinProperties().HotkeyDialogHeight);
	TLabel *Label = new TLabel(0, 0, SkinProperties().Dialog.TextFont, TextAvailableHotkeys);
	InsertChild(Label);
	SetChildArea(Label, SkinProperties().HotkeyDialogListLabel);
	Label = new TLabel(0, 0, SkinProperties().Dialog.TextFont, TextEditHotkeyText);
	InsertChild(Label);
	SetChildArea(Label, SkinProperties().HotkeyDialogTextLabel);
	ListBox = new TFontListBox(TCallback(this, EVENT_LIST_SELECTED), NoCallback);
	InsertChild(ListBox);
	SetChildArea(ListBox, SkinProperties().HotkeyDialogList);
	for (int i = 0; i < HOTKEYS; i++) {
		Texts[i].Assign(Preferences().GetHotkey(i, &AutoSend[i]));
		if (Objects800) {
			std::array<int, 3> &Object = Objects[static_cast<std::size_t>(i)];
			Preferences().GetHotkeyObject(i, &Object[0], &Object[1], &Object[2]);
			if (Object[0] != 0 && !ObjectTypes().IsObjectType(Object[0])) // not in this Tibia.dat (Patella.ini's)
				Object = {0, 0, 0};
			if (i == PendingHotkeyObject && ObjectType > 0) {
				Texts[i][0] = 0;
				AutoSend[i] = false;
				Object[0] = ObjectType;
				Object[1] = ObjectTypes().GetObjectFlag(ObjectType, LIQUIDCONTAINER) ? ObjectData : 0;
			}
		}
		ListBox->AddLine(271);
		UpdateLine(i);
	}
	TextEdit = new TEditLine(255, false);
	InsertChild(TextEdit);
	SetChildArea(TextEdit, SkinProperties().HotkeyDialogText);
	AutoSendCheckBox = new TCheckBox("Send automatically");
	InsertChild(AutoSendCheckBox);
	SetChildArea(AutoSendCheckBox, SkinProperties().HotkeyDialogAutoSend);
	Selected = -1;
	if (Objects800) {
		AutoSendCheckBox->SetChecked(false);
		AutoSendCheckBox->SetEnabled(false);
		Label = new TLabel(0, 0, SkinProperties().Dialog.TextFont, "Edit hotkey object:");
		InsertChild(Label);
		SetChildArea(Label, TRect(0, 211, 0, 14));
		ObjectIcon = new TObjectIcon(TObject(), &SkinProperties().TextDialogObjectHighlight, false);
		TBorder *Border = new TBorder(ObjectIcon, SKIN_NONE, SKIN_FRAME_EDGE_TOP, SKIN_NONE, SKIN_FRAME_EDGE_LEFT, SKIN_FRAME_EDGE_RIGHT, SKIN_NONE, SKIN_FRAME_EDGE_BOTTOM, SKIN_NONE, 9);
		InsertChild(Border);
		SetChildArea(Border, TRect(0, 226, 53, 53));
		SelectButton = new TTextButton(0, 0, "Select Object", SKIN_LARGE_BUTTON_UP, SKIN_LARGE_BUTTON_DOWN, TCallback(this, EVENT_HOTKEY_SELECT_OBJECT), nullptr);
		InsertChild(SelectButton);
		SetChildPosition(SelectButton, 66, 226);
		ClearButton = new TTextButton(0, 0, "Clear Object", SKIN_LARGE_BUTTON_UP, SKIN_LARGE_BUTTON_DOWN, TCallback(this, EVENT_HOTKEY_CLEAR_OBJECT), nullptr);
		InsertChild(ClearButton);
		SetChildPosition(ClearButton, 66, 259);
		UseGroup.reset(new TRadioButtonGroup);
		const std::array<const char *, 3> UseNames{"Use on yourself", "Use on target", "With crosshairs"};
		const std::array<int, 3> UseY{226, 259, 293};
		for (std::size_t i = 0; i < UseButtons.size(); i++) {
			UseButtons[i] = new TTextButton(0, 0, UseNames[i], SKIN_LARGE_BUTTON_UP, SKIN_LARGE_BUTTON_DOWN,
				TCallback(this, EVENT_HOTKEY_USE_YOURSELF + static_cast<int>(i)), nullptr);
			UseButtons[i]->SetRadioButtonGroup(UseGroup.get());
			InsertChild(UseButtons[i]);
			SetChildPosition(UseButtons[i], 165, UseY[i]);
			UseButtons[i]->SetEnabled(false);
		}
		UseGroup->Selected = nullptr;
	}
	Arrange();
	if (Objects800 && In(PendingHotkeyObject, 0, HOTKEYS - 1)) {
		ListBox->SetSelection(PendingHotkeyObject);
		HandleEvent(EVENT_LIST_SELECTED);
	}
	PendingHotkeyObject = -1;
}

// Hotkeys sent automatically are drawn in their own colour. Patella-Plus: an object hotkey (8.00's) shows how it is
// used, in that way's colour (Tibia.exe 8.00 FUN_00486da0).
void THotkeyDialog::UpdateLine(int Number)
{
	PATELLA_ASSERT_VALUES(In(Number,0,HOTKEYS-1), Number);
	TFont Font = SkinProperties().ListBox.Font;
	const char *Text = Texts[Number];
	const std::array<int, 3> &Object = Objects[static_cast<std::size_t>(Number)];
	if (Object[0] != 0) {
		if (!ObjectTypes().GetObjectFlag(Object[0], MULTIUSE)) {
			Text = "(use object)";
			Font.Color = TRGBColor(176, 176, 255);
		} else if (Object[2] == patella::HOTKEY_USE_TARGET) {
			Text = "(use object on target)";
			Font.Color = TRGBColor(255, 176, 176);
		} else if (Object[2] == patella::HOTKEY_USE_YOURSELF) {
			Text = "(use object on yourself)";
			Font.Color = TRGBColor(176, 255, 176);
		} else {
			Text = "(use object with crosshairs)";
			Font.Color = TRGBColor(200, 125, 125);
		}
	} else if (AutoSend[Number]) {
		Font.Color = SkinProperties().HotkeyDialogAutoSendColor;
	}
	TFixedString<732> Line;
	if (Number < 12)
		Line.Format("F{}{}: {}", Number + 1, "", Text);
	if (Number >= 12 && Number <= 23)
		Line.Format("Shift+F{}{}: {}", Number - 11, "", Text);
	if (Number >= 24)
		Line.Format("Control+F{}{}: {}", Number - 23, "", Text);
	ListBox->SetLine(Number, Line, Font);
}

// Patella-Plus: the selected hotkey shown: a text hotkey's text and check box, an object hotkey's object and, for an
// object used with another, the way it is used (Tibia.exe 8.00 FUN_00487600, its event 11).
void THotkeyDialog::ShowSelected()
{
	const std::array<int, 3> &Object = Objects[static_cast<std::size_t>(Selected)];
	if (ObjectIcon == nullptr || Object[0] == 0) {
		TextEdit->SetText(Texts[Selected]);
		TextEdit->SetActive(true);
		AutoSendCheckBox->SetChecked(AutoSend[Selected]);
		AutoSendCheckBox->SetEnabled(strlen(Texts[Selected]) != 0);
		if (strlen(Texts[Selected]) == 0)
			AutoSendCheckBox->SetChecked(false);
		if (ObjectIcon != nullptr) {
			ObjectIcon->Obj = TObject();
			for (TTextButton *Button : UseButtons)
				Button->SetEnabled(false);
			UseGroup->Selected = nullptr;
		}
		return;
	}
	TextEdit->SetText("");
	AutoSendCheckBox->SetChecked(false);
	AutoSendCheckBox->SetEnabled(false);
	ObjectIcon->Obj = TObject();
	ObjectIcon->Obj.Type = Object[0];
	ObjectIcon->Obj.Data = Object[1];
	const bool MultiUse = ObjectTypes().GetObjectFlag(Object[0], MULTIUSE);
	for (TTextButton *Button : UseButtons)
		Button->SetEnabled(MultiUse);
	if (!MultiUse)
		UseGroup->Selected = nullptr;
	else if (Object[2] == patella::HOTKEY_USE_YOURSELF)
		UseGroup->Selected = UseButtons[0];
	else if (Object[2] == patella::HOTKEY_USE_TARGET)
		UseGroup->Selected = UseButtons[1];
	else
		UseGroup->Selected = UseButtons[2];
}

// Every other key edits the selected hotkey's text; an empty text cannot be
// sent automatically.
void THotkeyDialog::KeyPress(int Key)
{
	switch (Key) {
	case KEY_RETURN:
		HandleEvent(1);
		break;
	case KEY_ESCAPE:
		HandleEvent(EVENT_CANCEL);
		break;
	case KEY_UP:
		ListBox->KeyPress(KEY_UP);
		break;
	case KEY_DOWN:
		ListBox->KeyPress(KEY_DOWN);
		break;
	default:
		if (Selected != -1 && Objects[static_cast<std::size_t>(Selected)][0] == 0) {
			TextEdit->KeyPress(Key);
			Texts[Selected].Assign(TextEdit->Text.get());
			AutoSendCheckBox->SetEnabled(strlen(Texts[Selected]) != 0);
			if (strlen(Texts[Selected]) == 0) {
				AutoSend[Selected] = false;
				AutoSendCheckBox->SetChecked(false);
			}
			UpdateLine(Selected);
		}
		break;
	}
}

// OK stores the hotkeys and saves the options unless the options dialog
// comes next (it saves them itself). A selection (11) stores the check box
// of the hotkey left and edits the new one; no selection (-1) reads before
// the texts (kept).
void THotkeyDialog::HandleEvent(int Event)
{
	switch (Event) {
	case 1:
		if (Selected != -1)
			AutoSend[Selected] = AutoSendCheckBox->IsChecked();
		for (int i = 0; i < HOTKEYS; i++) {
			Preferences().SetHotkey(i, Texts[i], AutoSend[i]);
			if (ObjectIcon != nullptr) {
				const std::array<int, 3> &Object = Objects[static_cast<std::size_t>(i)];
				Preferences().SetHotkeyObject(i, Object[0], Object[1], Object[2]);
			}
		}
		Interaction().SetActionState(ACTIONSTATE_NONE);
		if (Interaction().PeekMessageType() != MESSAGE_OPTIONS_DIALOG)
			Preferences().SavePreferences(Talk());
		break;
	case EVENT_CANCEL:
		Interaction().SetActionState(ACTIONSTATE_NONE);
		break;
	case EVENT_LIST_SELECTED:
		if (Selected != -1)
			AutoSend[Selected] = AutoSendCheckBox->IsChecked();
		Selected = ListBox->GetSelection();
		ShowSelected();
		break;
	case EVENT_HOTKEY_SELECT_OBJECT:
		// Patella-Plus: 8.00's: the hotkeys kept, the dialog closed, the object picked in the inventory (a container
		// or a body slot), which opens the dialog again (ContentWindows.cpp).
		if (Selected == -1)
			return;
		AutoSend[Selected] = AutoSendCheckBox->IsChecked();
		for (int i = 0; i < HOTKEYS; i++) {
			Preferences().SetHotkey(i, Texts[i], AutoSend[i]);
			const std::array<int, 3> &Object = Objects[static_cast<std::size_t>(i)];
			Preferences().SetHotkeyObject(i, Object[0], Object[1], Object[2]);
		}
		// The queue emptied, as 8.00's (FUN_00508400): the options dialog queued after this one (Options' Hotkeys) would
		// open at once and end the pick.
		Interaction().ClearMessages();
		PendingHotkeyObject = Selected;
		Interaction().SetActionState(ACTIONSTATE_HOTKEY_OBJECT);
		break;
	case EVENT_HOTKEY_CLEAR_OBJECT:
		if (Selected == -1 || Objects[static_cast<std::size_t>(Selected)][0] == 0)
			return;
		Texts[Selected][0] = 0;
		AutoSend[Selected] = false;
		Objects[static_cast<std::size_t>(Selected)] = {0, 0, 0};
		UpdateLine(Selected);
		ShowSelected();
		break;
	case EVENT_HOTKEY_USE_YOURSELF:
	case EVENT_HOTKEY_USE_TARGET:
	case EVENT_HOTKEY_USE_CROSSHAIRS:
		if (Selected != -1) {
			Objects[static_cast<std::size_t>(Selected)][2] = Event == EVENT_HOTKEY_USE_YOURSELF ? patella::HOTKEY_USE_YOURSELF
				: Event == EVENT_HOTKEY_USE_TARGET                                              ? patella::HOTKEY_USE_TARGET
																								: patella::HOTKEY_USE_CROSSHAIRS;
			UpdateLine(Selected);
		}
		break;
	default:
		TERROR1("unknown event", Event);
	}
}

// A click may have changed the check box.
bool THotkeyDialog::LeftButtonUp(int x, int y, int Flags)
{
	const bool Result = TWindow::LeftButtonUp(x, y, Flags);
	if (Selected != -1) {
		AutoSend[Selected] = AutoSendCheckBox->IsChecked();
		UpdateLine(Selected);
	}
	return Result;
}

// --- TModsDialog (Patella-Plus) -------------------------------------------------------

// Names, authors, versions and errors are the texts of strangers. Each stands in a place of its own beside the client's
// words ("Author:"), and what a mod may do has a colour of its own, so that none of them passes for the client's. In the list
// they have the left half, and the client's remarks the right one.
namespace {

enum : int {
	EVENT_MODS_TURN = 34,
	EVENT_MODS_RELOAD = 35,
	EVENT_MODS_WINDOWS = 36,
	EVENT_MODS_RESTORE = 37,
};

constexpr int ModsWidth = 330;
constexpr int ModsLines = 11;
constexpr int ModsValueX = 58; // the values, right of their names
constexpr int ModsRemarkGap = 8;
constexpr int ModsStateLines = 3;
constexpr int ModsKeyLines = 3;
constexpr int ModsReadMs = 1000; // between two looks at the mods
constexpr int ModsAgreeMs = 700; // that a question is shown before a click agrees: the second one of a double click doesn't

int ModsLineHeight() { return Graphics().GetFontLineHeight(SkinProperties().Dialog.TextFont.FontNumber); }
int ModsListHeight(int Lines) { return Lines * Graphics().GetFontLineHeight(SkinProperties().ListBox.Font.FontNumber) + 2 * SkinProperties().ListBox.TextMargin; }

// One line without control characters, and without rows of blanks that could push a text to where another begins.
std::string OneLine(const std::string &Text)
{
	std::string Line;
	for (const char Character : Text) {
		const auto Code = static_cast<unsigned char>(Character);
		const bool IsUndefined = Code == 0x81 || Code == 0x8D || Code == 0x8F || Code == 0x90 || Code == 0x9D;
		const bool IsBlank = Code <= 0x20 || Code == 0x7F || Code == 0xA0 || IsUndefined;
		if (!IsBlank)
			Line += Character;
		else if (!Line.empty() && Line.back() != ' ')
			Line += ' ';
	}
	return Line;
}

// Cut to Width, with "..." at its end then.
std::string CutToWidth(std::string Text, const TFont &Font, int Width)
{
	if (ShortenString(Text.data(), Graphics().GetFittingTextLength(Font.FontNumber, Text.c_str(), Width)))
		Text.resize(strlen(Text.c_str()));
	return Text;
}

// In lines of at most Width, broken at blanks where there are any.
std::vector<std::string> Wrap(std::string Text, const TFont &Font, int Width)
{
	std::vector<std::string> Result;
	while (!Text.empty()) {
		const auto Fitting = static_cast<std::size_t>((std::max)(Graphics().GetFittingTextLength(Font.FontNumber, Text.c_str(), Width), 1));
		const std::size_t Blank = Fitting < Text.size() ? Text.rfind(' ', Fitting) : std::string::npos;
		const bool AtBlank = Blank != std::string::npos && Blank > 0;
		Result.push_back(Text.substr(0, AtBlank ? Blank : Fitting));
		Text.erase(0, AtBlank ? Blank + 1 : Fitting);
	}
	return Result;
}

// Keeps the place it was scrolled to.
void SetLines(TListBox *Box, const std::vector<std::string> &Lines)
{
	const int First = Box->ScrollBar->Range->Value;
	Box->Clear();
	for (const std::string &Line : Lines)
		Box->AddLine(Line.c_str());
	Box->ScrollBar->Range->SetValue(First);
	Box->Selected = -1;
}

// What a mod may do, in the client's words. Of one that has a problem it may be unknown.
std::string RightsText(const patella::mods::TModInfo &Mod)
{
	if (Mod.IsModule)
		return "Part of the client.";
	if (Mod.Permissions.empty() && !Mod.On && !Mod.CanTurnOn)
		return {};
	std::string Text;
	for (const std::string &Permission : Mod.Permissions)
		Text += (Text.empty() ? "" : " ") + (Permission == "act" ? std::string("May act: one action per key press or click.") : "May " + Permission + ".");
	return Text.empty() ? "Can't act in the game." : Text;
}

} // namespace

TModList::TModList(TCallback InSelectCallback)
	: TListBox(InSelectCallback, NoCallback)
{
}

void TModList::SetMods(const std::vector<patella::mods::TModInfo> &Infos)
{
	const int First = ScrollBar->Range->Value;
	const TFont &Font = SkinProperties().ListBox.Font;
	const int RemarkWidth = TextWidth - TextWidth / 2;
	Clear();
	Rows.clear();
	for (const patella::mods::TModInfo &Mod : Infos) {
		const std::string Remark = Mod.IsModule ? Mod.Remark : Mod.CanTurnOn ? std::string()
																			 : OneLine(Mod.State);
		Rows.push_back({OneLine(Mod.Name), Remark, CutToWidth(Remark, Font, RemarkWidth)});
		AddLine(CutToWidth((Mod.On ? "[x] " : "[ ] ") + Rows.back().Name, Font, TextWidth / 2 - ModsRemarkGap).c_str());
	}
	ScrollBar->Range->SetValue(First);
}

void TModList::Draw(int Surface, int x, int y)
{
	TListBox::Draw(Surface, x, y);
	const TListBoxProperties &Style = SkinProperties().ListBox;
	const int First = ScrollBar->Range->Value;
	for (int Line = First; Line < Lines && Line < First + VisibleLines; Line++)
		Graphics().PrintFormattedText(Surface, x + Style.TextMargin + TextWidth / 2, y + Style.TextMargin + (Line - First) * Graphics().GetFontLineHeight(Style.Font.FontNumber),
			Line == Selected ? Style.SelectedFont : Style.Font, Rows[static_cast<std::size_t>(Line)].CutRemark.c_str());
}

// The full name or the full remark, whichever was cut and is under the mouse.
void TModList::MouseHover(int x, int y)
{
	const int Line = GetLineAt(x, y);
	if (Line == -1)
		return;
	const TRow &Row = Rows[static_cast<std::size_t>(Line)];
	if (x >= SkinProperties().ListBox.TextMargin + TextWidth / 2) {
		if (Row.CutRemark != Row.Remark)
			Interaction().SetMouseOverText(Row.Remark.c_str());
	} else if (!std::string_view(GetLine(Line)).ends_with(Row.Name)) {
		Interaction().SetMouseOverText(Row.Name.c_str());
	}
}

TModsDialog::TModsDialog()
{
	const TFont &Font = SkinProperties().Dialog.TextFont;
	const int LineHeight = ModsLineHeight();
	const int ListHeight = ModsListHeight(ModsLines);
	const int RowsY = ListHeight + 20;
	const int StateY = RowsY + ROW_STATE * LineHeight + 2;
	const int StateHeight = ModsListHeight(ModsStateLines);
	const int KeysY = StateY + StateHeight + 4;
	const int KeysHeight = ModsListHeight(ModsKeyLines);
	const int ButtonsY = KeysY + KeysHeight + 11;
	TurnButton = new TTextButton(0, 0, "Turn on", SKIN_LARGE_BUTTON_UP, SKIN_LARGE_BUTTON_DOWN, TCallback(this, EVENT_MODS_TURN), nullptr);
	TComponent::SetSize(ModsWidth, ButtonsY + (std::max)(TurnButton->Height, 22));
	ListBox = new TModList(TCallback(this, EVENT_LIST_SELECTED));
	InsertChild(ListBox);
	SetChildArea(ListBox, TRect(0, 0, 0, ListHeight));
	TSeparator *Separator = new TSeparator(true);
	InsertChild(Separator);
	SetChildArea(Separator, TRect(0, ListHeight + 10, 0, 2));
	EmptyLabel = new TLabel(0, 0, ModsWidth, ButtonsY - RowsY, Font, "", false);
	InsertChild(EmptyLabel); // before the others: it lies behind them, and the mouse reaches them
	SetChildPosition(EmptyLabel, 0, RowsY);
	const std::array<const char *, ROWS> RowNames{"Name:", "Version:", "Author:", "Rights:", "State:", "Keys:"};
	TFont RightsFont = Font;
	RightsFont.Color = SkinProperties().HotkeyDialogAutoSendColor;
	for (int Row = 0; Row < ROWS; Row++) {
		const auto Index = static_cast<std::size_t>(Row);
		const int BoxY = Row == ROW_STATE ? StateY : KeysY;
		const int y = Row >= ROW_STATE ? BoxY + SkinProperties().ListBox.TextMargin : RowsY + Row * LineHeight;
		Names[Index] = new TLabel(0, 0, ModsValueX, LineHeight, Font, RowNames[Index], false);
		InsertChild(Names[Index]);
		SetChildPosition(Names[Index], 0, y);
		if (Row >= ROW_STATE)
			continue;
		Values[Index] = new TLabel(0, 0, ModsWidth - ModsValueX, LineHeight, Row == ROW_RIGHTS ? RightsFont : Font, "", false);
		InsertChild(Values[Index]);
		SetChildPosition(Values[Index], ModsValueX, y);
	}
	StateBox = new TListBox(NoCallback, NoCallback);
	KeyBox = new TListBox(NoCallback, NoCallback);
	WindowsButton = new TTextButton(0, 0, "Show windows", SKIN_LARGE_BUTTON_UP, SKIN_LARGE_BUTTON_DOWN, TCallback(this, EVENT_MODS_WINDOWS), nullptr);
	WindowsButton->SetPosition(ModsWidth - WindowsButton->Width, StateY);
	RestoreButton = new TTextButton(0, 0, "Restore", SKIN_LARGE_BUTTON_UP, SKIN_LARGE_BUTTON_DOWN, TCallback(this, EVENT_MODS_RESTORE), nullptr);
	RestoreButton->SetPosition(ModsWidth - RestoreButton->Width, KeysY);
	ShowBoxes(true);
	SetChildArea(StateBox, TRect(ModsValueX, StateY, 0, StateHeight));
	SetChildArea(KeyBox, TRect(ModsValueX, KeysY, 0, KeysHeight));
	InsertChild(TurnButton);
	SetChildPosition(TurnButton, 0, ButtonsY);
	ReloadButton = new TTextButton(0, 0, "Reload", SKIN_LARGE_BUTTON_UP, SKIN_LARGE_BUTTON_DOWN, TCallback(this, EVENT_MODS_RELOAD), nullptr);
	InsertChild(ReloadButton);
	SetChildPosition(ReloadButton, TurnButton->Width + 8, ButtonsY);
	Developer = NewOptionCheckBox("Developer mode", patella::buildconfig::OptionModDeveloper);
	if (Developer != nullptr) {
		InsertChild(Developer);
		SetChildArea(Developer, TRect(2 * (TurnButton->Width + 8), ButtonsY, 0, 22));
		Developer->SetChecked(Preferences().GetModDeveloper());
	}
	Read();
	if (!HasNoMods()) { // else the page says first where to put them
		ListBox->SetSelection(0);
		HandleEvent(EVENT_LIST_SELECTED);
	}
	Arrange();
}

// The tooltip may be a text of this page.
TModsDialog::~TModsDialog()
{
	Interaction().SetMouseOverText(nullptr);
	ShowBoxes(true); // it deletes its children
	for (TTextButton *Button : {WindowsButton, RestoreButton})
		if (Button->GetParent() == nullptr)
			InsertChild(Button);
}

void TModsDialog::ShowBoxes(bool Shown)
{
	if (Shown == (KeyBox->GetParent() != nullptr))
		return;
	for (TListBox *Box : {StateBox, KeyBox}) {
		if (Shown)
			InsertChild(Box);
		else
			RemoveChild(Box);
	}
}

// The box of the state makes room for it.
void TModsDialog::ShowWindowsButton(bool Shown)
{
	if (Shown == (WindowsButton->GetParent() != nullptr))
		return;
	if (Shown)
		InsertChild(WindowsButton);
	else
		RemoveChild(WindowsButton);
	StateBox->SetSize(ModsWidth - ModsValueX - (Shown ? WindowsButton->Width + 8 : 0), StateBox->Height);
}

// The box of the keys makes room for it.
void TModsDialog::ShowRestoreButton(bool Shown)
{
	if (Shown == (RestoreButton->GetParent() != nullptr))
		return;
	if (Shown)
		InsertChild(RestoreButton);
	else
		RemoveChild(RestoreButton);
	KeyBox->SetSize(ModsWidth - ModsValueX - (Shown ? RestoreButton->Width + 8 : 0), KeyBox->Height);
}

// Between two looks nothing is read: a look goes through the mods' folders. Where that takes long, looks are rarer.
void TModsDialog::Draw(int Surface, int x, int y)
{
	if (GetMilliseconds() - NextRead >= 0)
		Read();
	if (CanAgree())
		(AskedOn ? ReloadButton : TurnButton)->SetEnabled(true);
	TWindow::Draw(Surface, x, y);
	if (!AskedFor.empty() && !AgreeFrom)
		AgreeFrom = GetMilliseconds() + ModsAgreeMs;
}

void TModsDialog::Read()
{
	const int Begun = GetMilliseconds();
	std::vector<patella::mods::TModInfo> Found = Mods().List();
	// What a developer has fixed isn't the player's to choose.
	std::erase_if(Found, [](const patella::mods::TModInfo &Mod) { return Mod.IsModule ? !Preferences().GetModulesInFolder() : !Preferences().GetModsAllowed(); });
	for (patella::mods::TModInfo &Mod : Found)
		if (Mod.Name.empty())
			Mod.Name = "?"; // a folder whose name can't be shown
	const int Now = GetMilliseconds();
	NextRead = Now + (std::max)(ModsReadMs, 20 * (Now - Begun));
	if (Found == Infos && !Infos.empty())
		return;
	Infos = std::move(Found);
	ShowList();
	ShowSelected();
}

// The selected mod's line may be another one now; where the mod is gone, none is selected.
void TModsDialog::ShowList()
{
	ListBox->SetMods(Infos);
	const auto Is = [this](const patella::mods::TModInfo &Mod) { return Mod.Id == SelectedId && Mod.Name == SelectedName; };
	auto Place = std::ranges::find_if(Infos, Is);
	if (Place == Infos.end() && !SelectedId.empty())
		Place = std::ranges::find(Infos, SelectedId, &patella::mods::TModInfo::Id);
	ListBox->Selected = Place == Infos.end() ? -1 : static_cast<int>(Place - Infos.begin());
	if (Place == Infos.end())
		SelectedId.clear();
	SelectedName = Place == Infos.end() ? std::string() : Place->Name;
}

const patella::mods::TModInfo *TModsDialog::GetSelected() const
{
	const int Selected = ListBox->GetSelection();
	return Selected == -1 ? nullptr : &Infos[static_cast<std::size_t>(Selected)];
}

// Where there could be some.
bool TModsDialog::HasNoMods() const
{
	return Preferences().GetModsAllowed() && std::ranges::all_of(Infos, &patella::mods::TModInfo::IsModule);
}

// Whether the question stands for exactly what the mod asks for now, on the same button. A running mod's is not the button that
// turns it off: when the mod ends meanwhile, that one must not become "Agree and turn on" under the player's mouse.
bool TModsDialog::IsAsked(const patella::mods::TModInfo &Mod) const
{
	return !AskedFor.empty() && AskedFor == Mod.NewPermissions && AskedOn == Mod.On;
}

// Whether the player had the time to read the question.
bool TModsDialog::CanAgree() const
{
	return !AskedFor.empty() && AgreeFrom && GetMilliseconds() - *AgreeFrom >= 0;
}

void TModsDialog::SetRow(int Row, const std::string &Text)
{
	Values[static_cast<std::size_t>(Row)]->SetText(OneLine(Text).c_str(), true);
}

void TModsDialog::ShowSelected()
{
	Interaction().SetMouseOverText(nullptr); // it may be a text that goes now
	const patella::mods::TModInfo *Mod = GetSelected();
	const bool IsEmpty = Mod == nullptr && HasNoMods();
	const std::array<const char *, ROWS> RowNames{"Name:", "Version:", "Author:", "Rights:", "State:", "Keys:"};
	for (std::size_t Row = 0; Row < Names.size(); Row++)
		Names[Row]->SetText(IsEmpty ? "" : RowNames[Row], false);
	std::string Empty;
	if (IsEmpty) {
		Empty = "There are no mods. Put mods into";
		for (const std::string &Line : Wrap(Mods().Folder(), EmptyLabel->Font, EmptyLabel->Width))
			Empty += "\n" + Line;
	}
	EmptyLabel->SetText(Empty.c_str(), false);
	ShowBoxes(!IsEmpty);
	SetRow(ROW_NAME, Mod == nullptr ? "" : Mod->Name);
	SetRow(ROW_VERSION, Mod == nullptr ? "" : Mod->Version);
	SetRow(ROW_AUTHOR, Mod == nullptr ? "" : Mod->Author);
	SetRow(ROW_RIGHTS, Mod == nullptr ? "" : RightsText(*Mod));
	std::vector<std::string> KeyLines;
	const std::string Keys = Mod == nullptr ? std::string() : Mod->Keys;
	for (std::size_t Begin = 0; Begin < Keys.size();) {
		const std::size_t End = (std::min)(Keys.find('\n', Begin), Keys.size());
		KeyLines.push_back(OneLine(Keys.substr(Begin, End - Begin)));
		Begin = End + 1;
	}
	SetLines(KeyBox, KeyLines);

	const bool HasId = Mod != nullptr && !Mod->Id.empty();
	const bool IsNew = HasId && Mod->CanTurnOn && !Mod->NewPermissions.empty(); // the player must agree to something
	const bool Asks = IsNew && IsAsked(*Mod);
	if (!Asks)
		AskedFor.clear();
	const bool IsModule = HasId && Mod->IsModule;
	ShowWindowsButton(HasId && Mod->HasClosedWindows);
	ShowRestoreButton(IsModule);
	RestoreButton->SetEnabled(IsModule && Mod->CanRestore);
	const std::string State = Asks ? "Do you agree to these rights?" : (Mod == nullptr ? "" : Mod->State);
	std::vector<std::string> StateLines = Wrap(OneLine(State), SkinProperties().ListBox.Font, StateBox->TextWidth);
	if (IsModule && Mod->IsNeeded)
		StateLines.emplace_back("The screen needs it.");
	SetLines(StateBox, StateLines);
	const char *Agree = "Agree and turn on";
	const bool MayClick = !Asks || CanAgree(); // else Draw enables the button that asks
	TurnButton->SetText(HasId && Mod->On ? "Turn off" : (Asks ? Agree : "Turn on"));
	TurnButton->SetEnabled(HasId && (Mod->On ? !Mod->IsNeeded : Mod->CanTurnOn && MayClick));
	const bool IsUpdate = IsNew && Mod->On; // its old version runs
	ReloadButton->SetText(IsUpdate ? (Asks ? Agree : "New version") : "Reload");
	// The modules run outside the game, too, and one that failed gets another chance.
	ReloadButton->SetEnabled(IsModule ? Mod->On : (IsUpdate && MayClick) || (!IsUpdate && HasId && Mod->On && Mod->CanTurnOn && Session().GetConnectionState() == CONNECTION_IN_GAME));
}

void TModsDialog::KeyPress(int Key)
{
	if ((Key == KEY_UP || Key == KEY_DOWN) && !Infos.empty())
		ListBox->KeyPress(Key);
}

// The first click of two agrees to nothing: only what the player has seen since then, for a while, can be agreed to. That click
// alone brings "Agree and turn on" under the mouse, never a mod that changes meanwhile.
void TModsDialog::HandleEvent(int Event)
{
	const patella::mods::TModInfo *Mod = GetSelected();
	switch (Event) {
	case 1:
	case EVENT_CANCEL:
		Interaction().SetActionState(ACTIONSTATE_NONE);
		if (Interaction().PeekMessageType() != MESSAGE_OPTIONS_DIALOG)
			Preferences().SavePreferences(Talk());
		break;
	case EVENT_LIST_SELECTED:
		if (Mod == nullptr)
			return;
		SelectedId = Mod->Id;
		SelectedName = Mod->Name;
		AskedFor.clear();
		StateBox->ScrollBar->Range->SetValue(0);
		KeyBox->ScrollBar->Range->SetValue(0);
		ShowSelected();
		break;
	case EVENT_MODS_WINDOWS:
		if (Mod == nullptr)
			return;
		Mods().ShowWindows(Mod->Id);
		NextRead = GetMilliseconds();
		break;
	case EVENT_MODS_RESTORE:
	case EVENT_MODS_TURN:
	case EVENT_MODS_RELOAD: {
		if (Mod == nullptr || Mod->Id.empty())
			return;
		if (Mod->IsModule) {
			ChooseModule(Event, *Mod);
			return;
		}
		const std::string Id = Mod->Id;
		if (Event == EVENT_MODS_TURN && Mod->On) {
			Mods().SetOn(Id, false);
		} else if (!Mod->CanTurnOn) {
			return;
		} else if (!Mod->NewPermissions.empty() && !IsAsked(*Mod)) {
			AskedFor = Mod->NewPermissions;
			AskedOn = Mod->On;
			AgreeFrom.reset();
			ShowSelected();
			return;
		} else if (!Mod->NewPermissions.empty() && !CanAgree()) {
			return;
		} else if (Event == EVENT_MODS_TURN || !Mod->NewPermissions.empty()) {
			Mods().SetOn(Id, true);
		} else {
			Mods().Reload(Id);
		}
		AskedFor.clear();
		ShowSelected();
		NextRead = GetMilliseconds(); // in the next picture, when the mods have had their turn
		break;
	}
	default:
		TERROR1("unknown event", Event);
	}
}

// There is nothing to agree to: a module is a part of the client.
void TModsDialog::ChooseModule(int Event, const patella::mods::TModInfo &Module)
{
	const std::string Id = Module.Id;
	if (Event == EVENT_MODS_RESTORE) {
		if (Module.CanRestore)
			Mods().Restore(Id);
	} else if (Event == EVENT_MODS_RELOAD) {
		if (Module.On)
			Mods().Reload(Id);
	} else if (Module.On ? !Module.IsNeeded : Module.CanTurnOn) {
		Mods().SetOn(Id, !Module.On);
	}
	NextRead = GetMilliseconds(); // as for a mod
}

// A click may have changed the check box.
bool TModsDialog::LeftButtonUp(int x, int y, int Flags)
{
	const bool Result = TWindow::LeftButtonUp(x, y, Flags);
	if (Developer != nullptr && Developer->IsChecked() != Preferences().GetModDeveloper())
		Preferences().SetModDeveloper(Developer->IsChecked());
	return Result;
}
// NOLINTEND(cppcoreguidelines-owning-memory,cppcoreguidelines-pro-type-vararg)

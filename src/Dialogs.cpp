// Dialogs.cpp: the dialogs of the client; see Dialogs.h. The creators come
// first, then the frame TDialog and the bodies that are the client's own.

#include "Dialogs.h"
#include "DialogModels.h"
#include "sysinc.h" // GetMilliseconds
#include "BuildTexts.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "Communication.h"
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

// cppcoreguidelines-owning-memory and cppcoreguidelines-pro-type-vararg are off for the file, for the original's raw
// owners (the window tree owns its children, the message queue its blocks, the lists their entries) and its varargs
// (TMultiStateButton's constructor, _snprintf).
// NOLINTBEGIN(cppcoreguidelines-owning-memory,cppcoreguidelines-pro-type-vararg)


namespace {

// NOLINTNEXTLINE(bugprone-throwing-static-initialization): the binary's global; TCallback's constructor (GUI.cpp) stores two values
TCallback NoCallback(nullptr, 0);

} // namespace

// --- Creators ----------------------------------------------------------------------

TWindow *CreateMessageDialog(const char *Caption, const char *Text)
{
	return patella::MakeModuleDialog(patella::MessageModel(Caption, Text));
}

TWindow *CreateFormattedMessageDialog(const char *Caption, const char *Text)
{
	return patella::MakeModuleDialog(patella::FormattedModel(Caption, Text));
}

TWindow *CreateConnectingDialog(const char *Caption, const char *Text, TComponent *Receiver)
{
	return patella::MakeModuleDialog(patella::ConnectingModel(Caption, Text, Receiver));
}

TWindow *CreateWaitDialog(const char *Caption, const char *Text, int Timeout)
{
	return patella::MakeModuleDialog(patella::WaitModel(Caption, Text, Timeout));
}

TWindow *CreateReconnectDialog(const char *Caption, const char *Text, int timeout)
{
	return patella::MakeModuleDialog(patella::ReconnectModel(Caption, Text, timeout));
}

TWindow *CreateQuestionDialog(const char *Caption, const char *Text, TComponent *Receiver, int YesEvent,
	int NoEvent)
{
	return patella::MakeModuleDialog(patella::QuestionModel(Caption, Text, Receiver, YesEvent, NoEvent));
}

TWindow *CreateLogoutDialog(const char *Caption, const char *Text, TComponent *Receiver)
{
	return patella::MakeModuleDialog(patella::LogoutModel(Caption, Text, Receiver));
}

TWindow *CreateInfoDialog(void (*OpenURL)(const char *URL))
{
	return patella::MakeModuleDialog(patella::InfoModel(OpenURL));
}

TWindow *CreateMoveObjectsDialog()
{
	return patella::MakeModuleDialog(patella::MoveObjectsModel());
}

TWindow *CreateLoginDialog(void (*OpenURL)(const char *URL))
{
	return patella::MakeModuleDialog(patella::LoginModel(OpenURL));
}

// Timeout in tenths of a second, 0 for none.
TWindow *CreateCharacterListDialog(int Timeout)
{
	return patella::MakeModuleDialog(patella::CharactersModel(Timeout));
}

TWindow *CreateTextDialog(const int *ObjectData, const char *Author, const char *Text)
{
	return patella::MakeModuleDialog(patella::LetterModel(ObjectData, Author, Text));
}

TWindow *CreateEditListDialog(int *HouseData, const char *Text)
{
	return patella::MakeModuleDialog(patella::EditListModel(HouseData[0], static_cast<uint32>(HouseData[1]), Text));
}

TWindow *CreateOutfitDialog(int *Data, const char *Names)
{
	return patella::MakeModuleDialog(patella::OutfitModel(Data, Names));
}

TWindow *CreateQuestLogDialog(int SelectedQuest)
{
	return patella::MakeModuleDialog(patella::QuestsModel(SelectedQuest));
}

TWindow *CreateQuestLineDialog(int QuestID)
{
	return patella::MakeModuleDialog(patella::QuestModel(QuestID));
}

TWindow *CreateDeathDialog()
{
	return patella::MakeModuleDialog(patella::DeathModel());
}

TWindow *CreateBugReportDialog()
{
	return patella::MakeModuleDialog(patella::BugReportModel());
}

TWindow *CreateNewChannelDialog(int NumberOfChannels, int *ChannelIDs, const char (*ChannelNames)[30]) // NOLINT(modernize-avoid-c-arrays): Dialogs.h
{
	return patella::MakeModuleDialog(patella::NewChannelModel(NumberOfChannels, ChannelIDs, ChannelNames));
}

TWindow *CreateInviteDialog()
{
	return patella::MakeModuleDialog(patella::InviteModel());
}

TWindow *CreateExcludeDialog()
{
	return patella::MakeModuleDialog(patella::ExcludeModel());
}

TWindow *CreateIgnoreListDialog()
{
	return patella::MakeModuleDialog(patella::IgnoreListModel());
}

TWindow *CreateReportDialog()
{
	return patella::MakeModuleDialog(patella::RequestModel());
}

TWindow *CreateAddBuddyDialog()
{
	return patella::MakeModuleDialog(patella::AddVipModel());
}

TWindow *CreateEditBuddyDialog(int CharacterID)
{
	return patella::MakeModuleDialog(patella::EditVipModel(CharacterID));
}

TWindow *CreateHelpDialog(void (*OpenURL)(const char *URL))
{
	return patella::MakeModuleDialog(patella::HelpModel(OpenURL));
}

TWindow *CreateHintsDialog()
{
	return patella::MakeModuleDialog(patella::HintsModel());
}

TWindow *CreateTutorialHintDialog(int Hint)
{
	return patella::MakeModuleDialog(patella::TutorialHintModel(Hint));
}

void OpenReportOffence(const char *Name, bool BotAllowed, const TTalkLine *Statement)
{
	patella::BeginReport(Name, BotAllowed, Statement);
	Interaction().AddMessage(MESSAGE_REPORT_OFFENCE_DIALOG, 1, 0);
}

TWindow *CreateReportOffenceDialog(int Step)
{
	return patella::MakeModuleDialog(patella::ReportModel(Step));
}

TWindow *CreateRuleViolationDialog(const char *Name, TTalkLine *Statement)
{
	return patella::MakeModuleDialog(patella::RuleViolationModel(Name, Statement));
}

// It deletes both.
TWindow *CreateEditMarkDialog(TCoordinate *Coordinate, TMark *Mark)
{
	TWindow *const Dialog = patella::MakeModuleDialog(patella::MarkModel(*Coordinate, Mark));
	delete Coordinate;
	delete Mark;
	return Dialog;
}

TWindow *CreateOptionsDialog()
{
	return patella::MakeModuleDialog(patella::OptionsModel());
}

TWindow *CreateGeneralOptionsDialog(void (*OpenURL)(const char *URL))
{
	return patella::MakeModuleDialog(patella::GeneralOptionsModel(OpenURL));
}

TWindow *CreateGraphicsOptionsDialog(void (*OpenURL)(const char *URL), void (*SetDisplayMode)(int Mode),
	TWindow *Parent)
{
	return patella::MakeModuleDialog(patella::GraphicsOptionsModel(OpenURL, SetDisplayMode, Parent));
}

TWindow *CreateAdvancedGraphicsDialog(void (*OpenURL)(const char *URL), TComponent *Receiver)
{
	return patella::MakeModuleDialog(patella::AdvancedGraphicsModel(OpenURL, Receiver));
}

TWindow *CreateConsoleOptionsDialog(void (*OpenURL)(const char *URL))
{
	return patella::MakeModuleDialog(patella::ConsoleOptionsModel(OpenURL));
}

TWindow *CreateNetworkOptionsDialog(void (*OpenURL)(const char *URL))
{
	return patella::MakeModuleDialog(patella::NetworkOptionsModel(OpenURL));
}

TWindow *CreateHotkeyDialog(int ObjectType, int ObjectData)
{
	return patella::MakeModuleDialog(patella::HotkeysModel(ObjectType, ObjectData));
}

TWindow *CreateSkinsDialog()
{
	return patella::MakeModuleDialog(patella::SkinsModel());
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

namespace {
std::string SettledMod; // the id of the mod whose settings are asked, for the page after them
}

TWindow *CreateModSettingsDialog()
{
	patella::TDialogModelOwner Model = patella::ModSettingsModel(SettledMod);
	return Model == nullptr ? nullptr : patella::MakeModuleDialog(std::move(Model));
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
	Developer = patella::buildconfig::IsForced(patella::buildconfig::OptionModDeveloper) ? nullptr : new TCheckBox("Developer mode");
	if (Developer != nullptr) {
		InsertChild(Developer);
		SetChildArea(Developer, TRect(2 * (TurnButton->Width + 8), ButtonsY, 0, 22));
		Developer->SetChecked(Preferences().GetModDeveloper());
	}
	Read();
	if (!HasNoMods()) { // else the page says first where to put them
		const auto Before = std::ranges::find(Infos, std::exchange(SettledMod, {}), &patella::mods::TModInfo::Id);
		ListBox->SetSelection(Before == Infos.end() ? 0 : static_cast<int>(Before - Infos.begin()));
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
	ShowRestoreButton(IsModule || (HasId && Mod->HasSettings));
	RestoreButton->SetText(IsModule ? "Restore" : "Settings");
	RestoreButton->SetEnabled(!IsModule || Mod->CanRestore);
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
		if (Event == EVENT_MODS_RESTORE) { // this page comes again after them, before whatever waits
			SettledMod = Mod->Id;
			Interaction().AddMessageFirst(MESSAGE_MODS_DIALOG, 0, 0);
			Interaction().AddMessageFirst(MESSAGE_MOD_SETTINGS_DIALOG, 0, 0);
			Interaction().SetActionState(ACTIONSTATE_NONE);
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

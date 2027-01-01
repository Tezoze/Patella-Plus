// DialogModels.cpp (Patella-Plus, not in the original): see DialogModels.h. The simple dialogs are here, too.

#include "DialogModels.h"

#include "BuildConfig.h"
#include "BuildTexts.h"
#include "ClientVersion.h"
#include "ContextMenus.h"
#include "Communication.h"
#include "DialogElements.h"
#include "Events.h"
#include "Help.h"
#include "MainWindow.h"
#include "Preferences.h"
#include "ScreenWindow.h"
#include "Status.h"
#include "Talk.h"
#include "graphics.h"
#include "mods/ClientScreen.h"
#include "mods/ClientWindows.h"
#include "types/Cp1252.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace patella {

// ---- For the models ----

namespace model {

TJson Text(std::string_view Its) { return {text::Cp1252ToUtf8(Its)}; }
TJson Number(double Its) { return {Its}; }
TJson Flag(bool Is) { return {Is}; }

namespace {

template <typename TWanted> const TWanted *FieldOf(const TJson &Table, const std::string &Name)
{
	const auto *const Fields = std::get_if<TTable>(&Table.Value);
	const auto Its = Fields == nullptr ? TTable::const_iterator() : Fields->find(Name);
	return Fields == nullptr || Its == Fields->end() ? nullptr : std::get_if<TWanted>(&Its->second.Value);
}

} // namespace

std::string TextOf(const TJson &Table, const std::string &Name)
{
	const auto *const Its = FieldOf<std::string>(Table, Name);
	return Its == nullptr ? std::string() : text::Utf8ToCp1252(*Its);
}

int NumberOf(const TJson &Table, const std::string &Name, int Without)
{
	const auto *const Its = FieldOf<double>(Table, Name);
	return Its == nullptr || !(std::abs(*Its) < 1e9) ? Without : static_cast<int>(*Its);
}

bool FlagOf(const TJson &Table, const std::string &Name)
{
	const auto *const Its = FieldOf<bool>(Table, Name);
	return Its != nullptr && *Its;
}

bool HasFlag(const TJson &Table, const std::string &Name) { return FieldOf<bool>(Table, Name) != nullptr; }
bool HasText(const TJson &Table, const std::string &Name) { return FieldOf<std::string>(Table, Name) != nullptr; }
bool HasNumber(const TJson &Table, const std::string &Name) { return FieldOf<double>(Table, Name) != nullptr; }
bool HasList(const TJson &Table, const std::string &Name)
{
	const auto *const Empty = FieldOf<TTable>(Table, Name); // Luau has one kind of table
	return FieldOf<TList>(Table, Name) != nullptr || (Empty != nullptr && Empty->empty());
}

const TList &ListOf(const TJson &Table, const std::string &Name)
{
	static const TList None;
	const auto *const Its = FieldOf<TList>(Table, Name);
	return Its == nullptr ? None : *Its;
}

// The client's own layout says where they are; the pieces of it are its components.
void AddParts(TTable &To, const char *Formatted, int Width, int MostHeight)
{
	const TPageMeasures Measures;
	const auto Delete = [](TFormattedText *Its) { DeleteComponent(Its); };
	const std::unique_ptr<TFormattedText, decltype(Delete)> Laid(new TFormattedText(Formatted), Delete);
	Laid->SetSize(Width, MostHeight);
	TList Parts;
	int Right = 0, Bottom = 0;
	for (TComponent *Its = Laid->GetFirstChild(); Its != nullptr; Its = Its->GetNext()) {
		TTable Part{{"x", Number(Its->OffsetX)}, {"y", Number(Its->OffsetY)}};
		if (const auto *const Label = dynamic_cast<const TLabel *>(Its)) {
			std::string Lines;
			for (int Line = 0; Line < Label->Lines; ++Line) Lines += (Line > 0 ? "\n" : "") + std::string(Label->Line[static_cast<std::size_t>(Line)]);
			constexpr const char *Fonts[] = {"smooth", "sharp", "bordered", "small", "smooth"}; // by FONT_*
			Part.insert_or_assign("text", Text(Lines));
			Part.insert_or_assign("font", TJson{std::string(Fonts[In(Label->Font.FontNumber, 1, 4) ? Label->Font.FontNumber : 0])});
			Part.insert_or_assign("color", TJson{std::format("rgb({}, {}, {})", Label->Font.Color.R, Label->Font.Color.G, Label->Font.Color.B)});
		} else if (const auto *const Image = dynamic_cast<const TTutorialHintImage *>(Its)) {
			Part.insert_or_assign("skin", TJson{std::format("hint-picture-{}", Image->Image)});
			Part.insert_or_assign("width", Number(Its->Width));
			Part.insert_or_assign("height", Number(Its->Height));
		} else if (const auto *const Icon = dynamic_cast<const TSkinIcon *>(Its); Icon != nullptr && !mods::SkinName(Icon->Skin).empty()) {
			Part.insert_or_assign("skin", TJson{std::string(mods::SkinName(Icon->Skin))});
			Part.insert_or_assign("width", Number(Its->Width));
			Part.insert_or_assign("height", Number(Its->Height));
		} else {
			continue; // its place stays free
		}
		Right = (std::max)(Right, Its->OffsetX + Its->Width);
		Bottom = (std::max)(Bottom, Its->OffsetY + Its->Height);
		Parts.push_back({std::move(Part)});
	}
	To.insert_or_assign("parts", TJson{std::move(Parts)});
	To.insert_or_assign("width", Number(Right));
	To.insert_or_assign("height", Number(Bottom));
}

void AddMessageParts(TTable &To, const char *Formatted)
{
	constexpr int Step = 20, Widest = 600, Unlimited = 10000;
	int Width = SkinProperties().FormattedMessageWidth;
	const int MostHeight = SkinProperties().FormattedMessageHeight;
	for (; Graphics().HasPageFont() && Width < Widest; Width += Step) {
		TTable Its;
		AddParts(Its, Formatted, Width, Unlimited);
		if (NumberOf({Its}, "height", 0) <= MostHeight) break;
	}
	AddParts(To, Formatted, Width, MostHeight);
}

void Close() { Interaction().SetActionState(ACTIONSTATE_NONE); }

namespace {
std::vector<std::function<void()>> LeftToDo;
}
void Later(std::function<void()> Does) { LeftToDo.push_back(std::move(Does)); }

} // namespace model

void DoLater()
{
	for (const std::function<void()> &Does : std::exchange(model::LeftToDo, {})) Does();
}

void TDialogModel::Cancel() { model::Close(); }

namespace {

using namespace model;

constexpr std::string_view HelpKind = "help-bubble";

// ---- The window ----

class TModuleDialog final : public TWindow {
public:
	explicit TModuleDialog(std::unique_ptr<TDialogModel> ItsModel) : Model(std::move(ItsModel)), Number(++Last) {}
	~TModuleDialog() override { CheckClosed("TModuleDialog"); }

	const std::unique_ptr<TDialogModel> Model;
	const int Number;

	[[nodiscard]] bool IsAnswered() const
	{
		const int State = Interaction().GetActionState();
		return State != ACTIONSTATE_DIALOG && State != ACTIONSTATE_CONTEXT_MENU && (State != ACTIONSTATE_HELP || Model->Kind != HelpKind);
	}
	[[nodiscard]] static bool IsMenu() { return Interaction().GetActionState() == ACTIONSTATE_CONTEXT_MENU; }

	void Draw([[maybe_unused]] int Surface, [[maybe_unused]] int x, [[maybe_unused]] int y) override
	{
		if (IsAnswered()) return;
		Model->Tick();
		// The mouse may be on it already when it comes.
		if (TScreenWindow *const Page = DialogPage(); Looks > 0 && Page != nullptr && Page->HasFront()) {
			--Looks;
			Page->FrontMouseMove(Interaction().GetMouseX(), Interaction().GetMouseY());
		}
	}
	bool MouseMove(int x, int y) override
	{
		if (TScreenWindow *const Page = FrontPage()) Page->FrontMouseMove(x + OffsetX, y + OffsetY);
		return true;
	}
	bool LeftButtonDown(int x, int y, int Flags) override
	{
		Model->Pressed();
		HadEscape = false;
		if (TScreenWindow *const Page = FrontPage(); Page != nullptr && !IsMenu()) Page->FrontButtonDown(x + OffsetX, y + OffsetY, Flags);
		return true;
	}
	bool LeftButtonDoubleClick(int x, int y, int Flags) override { return LeftButtonDown(x, y, Flags); }
	bool LeftButtonUp(int x, int y, int Flags) override
	{
		TScreenWindow *const Page = FrontPage();
		if (!IsMenu()) {
			if (Page != nullptr) (void)Page->FrontButtonUp(x + OffsetX, y + OffsetY, Flags);
		} else if (Page == nullptr || !Page->FrontClick(x + OffsetX, y + OffsetY)) {
			Model->Cancel(); // beside it
		}
		return true;
	}
	bool RightButtonUp(int x, int y, int Flags) override
	{
		Model->Pressed();
		if (IsMenu()) Model->Cancel();
		else if (TScreenWindow *const Page = FrontPage()) (void)Page->FrontRightButtonUp(x + OffsetX, y + OffsetY, Flags);
		return true;
	}
	bool MouseWheel(int x, int y, int Direction) override
	{
		Model->Pressed();
		if (TScreenWindow *const Page = FrontPage()) Page->FrontMouseWheel(x + OffsetX, y + OffsetY, Direction);
		return true;
	}
	void MouseHover(int x, int y) override
	{
		if (TScreenWindow *const Page = FrontPage()) Page->FrontHover(x + OffsetX, y + OffsetY);
	}
	// Escape is the way out also where no module shows it, or where one doesn't answer the first time.
	void KeyPress(int Key) override
	{
		if (IsAnswered()) return;
		Model->Pressed();
		TScreenWindow *const Page = FrontPage();
		const bool IsEscape = (Key & KEY_CODE_MASK) == KEY_ESCAPE && !GUI().IsKeyRepeat();
		if ((Key & KEY_CODE_MASK) != KEY_ESCAPE) HadEscape = false; // the one before has only ended a search
		if (IsEscape && (Page == nullptr || IsMenu() || std::exchange(HadEscape, true))) Model->Cancel();
		else if (Page != nullptr && !IsMenu()) Page->FrontKey(Key, GUI().IsKeyRepeat());
	}

protected:
	void OnClose() override
	{
		if (TScreenWindow *const Page = DialogPage()) Page->LeaveFront();
		TWindow::OnClose();
	}

private:
	// While nothing is in front the game behind it gets nothing either.
	static TScreenWindow *FrontPage()
	{
		TScreenWindow *const Page = DialogPage();
		return Page != nullptr && Page->HasFront() ? Page : nullptr;
	}

	static inline int Last = 0;
	int Looks = 10; // pictures
	bool HadEscape = false;
};

const TModuleDialog *OpenOne()
{
	const auto *const Its = dynamic_cast<const TModuleDialog *>(GUI().ModalWindow);
	return Its == nullptr || Its->IsAnswered() ? nullptr : Its;
}

} // namespace

TWindow *MakeModuleDialog(std::unique_ptr<TDialogModel> Model) { return Model == nullptr ? nullptr : new TModuleDialog(std::move(Model)); } // NOLINT(cppcoreguidelines-owning-memory): ModalWindow's

bool IsAnswered(const TComponent *Its)
{
	const auto *const Dialog = dynamic_cast<const TModuleDialog *>(Its);
	return Dialog != nullptr && Dialog->IsAnswered();
}

mods::TDialogState DialogStateNow()
{
	const TModuleDialog *const Its = OpenOne();
	return Its == nullptr ? mods::TDialogState() : mods::TDialogState{Its->Number, Its->Model->Version};
}

std::optional<mods::TDialogView> DialogNow()
{
	const TModuleDialog *const Its = OpenOne();
	if (Its == nullptr) return std::nullopt;
	return mods::TDialogView{DialogStateNow(), Its->Model->Kind, Its->Model->Values()};
}

std::string AnswerDialog(int Number, std::string_view Button, const mods::TJson &Its)
{
	const TModuleDialog *const Dialog = OpenOne();
	return Dialog == nullptr || Dialog->Number != Number ? std::string() : Dialog->Model->Answer(Button, Its);
}

void NoteDialog(int Number, const mods::TJson &Its)
{
	if (const TModuleDialog *const Dialog = OpenOne(); Dialog != nullptr && Dialog->Number == Number) Dialog->Model->Note(Its);
}

// ---- Menus, and the help bubble ----

namespace {

// Owns one of the client's own windows that says what there is, and is never drawn.
template <typename TIts> class TWindowModel : public TDialogModel {
public:
	TWindowModel(std::string_view ItsKind, TIts *ItsWindow) : TDialogModel(ItsKind), Its(ItsWindow) {}
	~TWindowModel() override { DeleteComponent(Its); }
	TIts *const Its;
};

class TMenuModel final : public TWindowModel<TContextMenu> {
public:
	TMenuModel(TContextMenu *Menu, int x, int y) : TWindowModel("menu", Menu), MouseX(x), MouseY(y) {}
	TJson Values() override
	{
		TList Entries;
		int Index = 0;
		for (TComponent *One = Its->GetFirstChild(); One != nullptr; One = One->GetNext()) {
			++Index;
			if (const auto *const Entry = dynamic_cast<const TContextMenuEntry *>(One))
				Entries.push_back({TTable{{"id", Number(Index)}, {"text", Text(Entry->Text.Chars)}, {"shortcut", Text(Entry->Shortcut.Chars)}}});
			else
				Entries.push_back({TTable{{"id", Number(Index)}, {"isLine", Flag(true)}}});
		}
		return {TTable{{"x", Number(MouseX)}, {"y", Number(MouseY)}, {"entries", {std::move(Entries)}}}};
	}
	// "choose" with an "id"; all else only closes it. The screen has its keys again before: an entry may be for the line that is typed.
	std::string Answer(std::string_view Button, const TJson &Values) override
	{
		if (TScreenWindow *const Page = DialogPage()) Page->EndFront();
		int Index = Button == "choose" ? NumberOf(Values, "id", 0) : 0;
		TComponent *One = Its->GetFirstChild();
		while (One != nullptr && --Index > 0) One = One->GetNext();
		if (const auto *const Entry = Index == 0 ? dynamic_cast<const TContextMenuEntry *>(One) : nullptr) Entry->Callback.Send();
		Close();
		return {};
	}

private:
	int MouseX, MouseY;
};

THelpBubble *NewBubble()
{
	const TPageMeasures Measures;
	return new THelpBubble(Help().GetCurrentText());
}

class THelpModel final : public TWindowModel<THelpBubble> {
public:
	THelpModel() : TWindowModel(HelpKind, NewBubble())
	{
		const TRect Margins = SkinProperties().HelpBubbleTextMargins;
		AddParts(Fields, Help().GetCurrentText(), Its->Width - Margins.x + Margins.width, SkinProperties().HelpBubbleMaximumHeight);
	}
	void Place()
	{
		Its->Place(GUI().MainWindow.get());
		int x, y, Width, Height;
		Help().GetArea(&x, &y, &Width, &Height);
		const std::vector<int> Now{Its->OffsetX, Its->OffsetY, Its->Width, Its->Height, x, y, Width, Height};
		if (std::exchange(Places, Now) == Now) return;
		constexpr const char *Names[] = {"x", "y", "boxWidth", "boxHeight", "areaX", "areaY", "areaWidth", "areaHeight"};
		for (std::size_t Index = 0; Index < Now.size(); ++Index) Fields.insert_or_assign(Names[Index], Number(Now[Index]));
		++Version;
	}
	TJson Values() override { return {Fields}; }
	std::string Answer([[maybe_unused]] std::string_view Button, [[maybe_unused]] const TJson &Values) override { return {}; }

private:
	TTable Fields;
	std::vector<int> Places;
};

} // namespace

TWindow *MakeModuleMenu(TContextMenu *Menu, int MouseX, int MouseY)
{
	if (Menu->GetFirstChild() == nullptr) Menu->AddEntry(0, "", nullptr);
	return new TModuleDialog(std::make_unique<TMenuModel>(Menu, MouseX, MouseY)); // NOLINT(cppcoreguidelines-owning-memory): ModalWindow's
}

bool IsMenuIn(const TComponent *Window, const TContextMenu *Menu)
{
	const auto *const Dialog = dynamic_cast<const TModuleDialog *>(Window);
	const auto *const Its = Dialog == nullptr ? nullptr : dynamic_cast<const TMenuModel *>(Dialog->Model.get());
	return Window != nullptr && (Window == Menu || (Its != nullptr && Its->Its == Menu));
}

TWindow *MakeModuleHelp() { return new TModuleDialog(std::make_unique<THelpModel>()); } // NOLINT(cppcoreguidelines-owning-memory): ModalWindow's

void PlaceHelp(TComponent *Bubble)
{
	if (const auto *const Dialog = dynamic_cast<const TModuleDialog *>(Bubble)) dynamic_cast<THelpModel &>(*Dialog->Model).Place();
}

// ---- The simple ones ----

namespace {

using TAnswers = std::map<std::string, std::function<void()>, std::less<>>;

// One whose answers have no values. Every button that isn't there does what Leave says.
class TPlainModel : public TDialogModel {
public:
	TPlainModel(std::string_view ItsKind, TTable ItsValues, TAnswers ItsAnswers, std::string ItsLeave)
		: TDialogModel(ItsKind), Fields(std::move(ItsValues)), Answers(std::move(ItsAnswers)), Leave(std::move(ItsLeave))
	{
	}
	TJson Values() override { return {Fields}; }
	std::string Answer(std::string_view Button, [[maybe_unused]] const TJson &Its) override
	{
		if (const auto Found = Answers.find(Button); Found != Answers.end()) Found->second();
		return {};
	}
	void Cancel() override { (void)Answer(Leave, {}); }

protected:
	TTable Fields;

private:
	TAnswers Answers;
	std::string Leave;
};

TTable Titled(const char *Caption, const char *Its) { return {{"title", Text(Caption)}, {"text", Text(Its)}}; }

std::function<void()> Sends(TComponent *Receiver, int Event)
{
	return [=] { TCallback(Receiver, Event).Send(); };
}

// Another message that waits ends it.
class TConnectingModel final : public TPlainModel {
public:
	using TPlainModel::TPlainModel;
	void Tick() override
	{
		if (Interaction().PeekMessageType() != 0) Close();
	}
};

// Closes itself after a time in tenths of a second; 0: never.
class TWaitModel final : public TPlainModel {
public:
	TWaitModel(TTable ItsValues, TAnswers ItsAnswers, int Time) : TPlainModel("wait", std::move(ItsValues), std::move(ItsAnswers), "abort")
	{
		if (Time > 0) Timer = std::make_unique<TTimer>(Time, TCallback(nullptr, 0));
	}
	void Tick() override
	{
		if (Timer != nullptr && Timer->IsExpired()) Close();
	}

private:
	std::unique_ptr<TTimer> Timer;
};

// When the time is up it logs out of a running game or connects to the game world again.
class TReconnectModel final : public TPlainModel {
public:
	TReconnectModel(TTable ItsValues, TAnswers ItsAnswers, int Seconds)
		: TPlainModel("reconnect", std::move(ItsValues), std::move(ItsAnswers), "abort"), Most(Seconds * 10), Timer(Seconds * 10, TCallback(nullptr, 0))
	{
		Fields.insert_or_assign("most", Number(Most));
		Show(Most);
	}
	void Tick() override
	{
		if (Interaction().PeekMessageType() != 0) return Close();
		if (!Timer.IsExpired()) {
			if (const int Left = Timer.GetTime(); Left != Shown) {
				Show(Left);
				++Version;
			}
			return;
		}
		if (Session().GetConnectionState() == CONNECTION_IN_GAME || Session().GetConnectionState() == CONNECTION_GAME_LOGIN_ANSWERED) {
			Interaction().AddMessage(MESSAGE_RECONNECT, 0, 0);
			Communication().SendLogout();
		} else {
			Interaction().AddMessage(MESSAGE_CONNECT_GAME_SERVER, 0, 0);
			Interaction().AddMessage(MESSAGE_CONNECTING_GAME_DIALOG, 0, 0);
		}
	}

private:
	int Most, Shown = -1;
	TTimer Timer;

	void Show(int Left)
	{
		Shown = Left;
		const int Time = Left + 10;
		const bool IsLong = Time > 600;
		const int Count = IsLong ? Time / 600 + 1 : Time / 10;
		Fields.insert_or_assign("now", Number(Most - Left));
		Fields.insert_or_assign("time", Text(std::format("Trying to reconnect in {} {}{}.", Count, IsLong ? "minute" : "second", Count < 2 ? "" : "s")));
	}
};

class TMoveObjectsModel final : public TDialogModel {
public:
	TMoveObjectsModel() : TDialogModel("move-objects")
	{
		Dragged = *Interaction().GetDragObject(&SourceIndex, &SourceX, &SourceY, &SourceZ);
		Interaction().GetDragTarget(&TargetX, &TargetY, &TargetZ);
	}
	TJson Values() override
	{
		TTable Its = Titled("Move Objects", "Set the number of\nitems you want to move:");
		Its.insert_or_assign("item", Number(Dragged.Type));
		Its.insert_or_assign("most", Number(Dragged.Data));
		return {std::move(Its)};
	}
	std::string Answer(std::string_view Button, const TJson &Its) override
	{
		const int Amount = NumberOf(Its, "amount", 0);
		if (Button == "ok" && Amount >= 1 && Amount <= Dragged.Data) Communication().SendMoveObject(SourceX, SourceY, SourceZ, Dragged.Type, SourceIndex, TargetX, TargetY, TargetZ, Amount);
		Close();
		return {};
	}

private:
	TObject Dragged;
	int SourceIndex = 0, SourceX = 0, SourceY = 0, SourceZ = 0, TargetX = 0, TargetY = 0, TargetZ = 0;
};

// The hints that the player has seen; before 8.60 those of the client, and from then on the server's, the last one selected.
class THintsModel final : public TDialogModel {
public:
	THintsModel() : TDialogModel("hints"), IsTutorial(!HasEventHelp(Preferences().GetClientVersion()))
	{
		for (int Hint = IsTutorial ? 1 : HINT_FIRST; Hint <= (IsTutorial ? TUTORIALHINTS : HINT_LAST); ++Hint)
			if (IsTutorial ? Preferences().IsKnownTutorialHint(Hint) : Preferences().IsKnownHint(Hint)) Hints.push_back(Hint);
	}
	TJson Values() override
	{
		TList Titles;
		for (const int Hint : Hints) Titles.push_back(Text(IsTutorial ? THelp::GetTutorialHintTitle(Hint) : Help().GetEventHelpTitle(Hint)));
		TTable Its = Titled(IsTutorial ? "Tutorial Hints" : buildtexts::HintsCaption, IsTutorial ? "Previous tutorial hints:" : "Available hints:");
		Its.insert_or_assign("height", Number(IsTutorial ? 258 : 119));
		Its.insert_or_assign("selected", Number(IsTutorial ? static_cast<double>(Hints.size()) : 0));
		Its.insert_or_assign("hints", TJson{std::move(Titles)});
		return {std::move(Its)};
	}
	// The hint is shown, then this list again.
	std::string Answer(std::string_view Button, const TJson &Its) override
	{
		const int Index = NumberOf(Its, "hint", 0);
		if (Button == "ok" && Index >= 1 && static_cast<std::size_t>(Index) <= Hints.size()) {
			const int Hint = Hints[static_cast<std::size_t>(Index) - 1];
			Interaction().AddMessageFirst(MESSAGE_HINTS_DIALOG, 0, 0);
			if (IsTutorial) {
				Interaction().AddMessageFirst(MESSAGE_TUTORIAL_HINT, Hint, 0);
			} else {
				const std::string_view HelpText = Help().GetEventHelpText(Hint);
				char *const Copy = new char[HelpText.size() + 1]; // NOLINT(cppcoreguidelines-owning-memory): the message's, whose handler deletes it
				Copy[HelpText.copy(Copy, HelpText.size())] = 0;
				Interaction().AddMessageFirst(MESSAGE_FORMATTED_DIALOG, reinterpret_cast<std::intptr_t>(Help().GetEventHelpTitle(Hint)), reinterpret_cast<std::intptr_t>(Copy));
			}
		}
		Close();
		return {};
	}

private:
	bool IsTutorial;
	std::vector<int> Hints;
};

// In the game its text goes to the console, without the tokens and in one line, and then what it speaks of begins to blink.
void EndTutorialHint(int Hint)
{
	if (Session().GetConnectionState() == CONNECTION_IN_GAME) {
		std::string Line;
		bool InToken = false;
		for (const char Letter : std::string_view(THelp::GetTutorialHintText(Hint))) {
			if (Letter == '<') InToken = true;
			else if (Letter == '>') InToken = false;
			else if (!InToken) Line.push_back(Letter == '\n' ? ' ' : Letter);
		}
		Talk().AddConsoleText(0, Line.c_str(), TALK_EVENT_STATUS_MESSAGE, nullptr, -1, 0);
		Interaction().AddMessage(MESSAGE_SHOW_SERVER_LOG, 0, 0);
	}
	Help().StartTutorialHighlight(Hint);
	Close();
}

TDialogModelOwner Plain(std::string_view Kind, TTable Its, TAnswers Answers, std::string Leave) { return std::make_unique<TPlainModel>(Kind, std::move(Its), std::move(Answers), std::move(Leave)); }

} // namespace

TDialogModelOwner MessageModel(const char *Caption, const char *Text) { return Plain("message", Titled(Caption, Text), {{"ok", Close}}, "ok"); }

TDialogModelOwner FormattedModel(const char *Caption, const char *Text)
{
	TTable Its{{"title", model::Text(Caption)}};
	AddMessageParts(Its, Text);
	return Plain("formatted", std::move(Its), {{"ok", Close}}, "ok");
}

TDialogModelOwner ConnectingModel(const char *Caption, const char *Text, TComponent *Receiver)
{
	return std::make_unique<TConnectingModel>("connecting", Titled(Caption, Text), TAnswers{{"abort", Sends(Receiver, EVENT_ABORT)}}, "abort");
}

TDialogModelOwner WaitModel(const char *Caption, const char *Text, int Timeout)
{
	return std::make_unique<TWaitModel>(Titled(Caption, Text), TAnswers{{"abort", [] {
																			 Interaction().ClearMessages();
																			 Close();
																		 }}},
		Timeout);
}

TDialogModelOwner ReconnectModel(const char *Caption, const char *Text, int Timeout)
{
	return std::make_unique<TReconnectModel>(Titled(Caption, Text), TAnswers{{"abort", [] {
																				  Interaction().AddMessage(MESSAGE_WAIT_DIALOG, 20, 0);
																				  Interaction().AddMessage(MESSAGE_CHARACTER_LIST_DIALOG, 300, 0);
																				  Close();
																			  }}},
		Timeout);
}

TDialogModelOwner QuestionModel(const char *Caption, const char *Text, TComponent *Receiver, int YesEvent, int NoEvent)
{
	return Plain("question", Titled(Caption, Text), {{"yes", Sends(Receiver, YesEvent)}, {"no", Sends(Receiver, NoEvent)}}, "no");
}

TDialogModelOwner LogoutModel(const char *Caption, const char *Text, TComponent *Receiver)
{
	return Plain("logout", Titled(Caption, Text), {{"logout", Sends(Receiver, EVENT_LOGOUT)}, {"cancel", Sends(Receiver, EVENT_CANCEL)}, {"exit", Sends(Receiver, EVENT_EXIT_PROGRAM)}}, "cancel");
}

TDialogModelOwner InfoModel(void (*OpenURL)(const char *URL))
{
	const int Version = Preferences().GetClientVersion();
	TTable Its = Titled("Info", Version == CLIENT_VERSION_1098 ? buildtexts::ClientVersion1098 : Version == CLIENT_VERSION_860 ? buildtexts::ClientVersion860
			: Version == CLIENT_VERSION_800                                                                                    ? buildtexts::ClientVersion800
			: Version == CLIENT_VERSION_740                                                                                    ? buildtexts::ClientVersion740
																															   : buildtexts::ClientVersion);
	Its.insert_or_assign("website", Text("Official Website"));
	Its.insert_or_assign("button", Text(buildconfig::WebsiteCaption));
	return Plain("info", std::move(Its), {{"ok", Close}, {"website", [OpenURL] { OpenURL(buildconfig::LinkWebsite); }}}, "ok");
}

TDialogModelOwner MoveObjectsModel()
{
	int Unused = 0;
	const TObject *const Its = Interaction().GetDragObject(&Unused, &Unused, &Unused, &Unused);
	if (*Its != 0 && Its->Data >= 1 && Its->Data <= 100) return std::make_unique<TMoveObjectsModel>();
	Close();
	return nullptr;
}

// Both log out; Ok also asks for the reconnect (MESSAGE_RECONNECT), as 8.00 and 8.60.
TDialogModelOwner DeathModel()
{
	return Plain("death",
		Titled("You are dead", "Alas! Brave adventurer, you have met a sad fate.\nBut do not despair, for the gods will bring you back\ninto the world in exchange for a small sacrifice.\n\nSimply click on 'Ok' to resume your journeys in Tibia!"),
		{{"ok", [] {
			  Close();
			  Communication().SendLogout();
			  Interaction().AddMessage(MESSAGE_RECONNECT, 0, 0);
		  }},
			{"cancel", [] {
				 Close();
				 Communication().SendLogout();
			 }}},
		"cancel");
}

TDialogModelOwner HelpModel(void (*OpenURL)(const char *URL))
{
	const int Version = Preferences().GetClientVersion();
	const bool IsTutorial = !HasEventHelp(Version), Is800 = UsesInterface800(Version); // 8.00's two texts have no full stop
	TList Entries;
	TAnswers Answers{{"ok", Close}};
	const auto Add = [&](const char *Id, const char *Button, const char *Its, std::function<void()> ItsDoes) {
		Entries.push_back({TTable{{"id", Text(Id)}, {"button", Text(Button)}, {"text", Text(Its)}}});
		Answers.emplace(Id, [Does = std::move(ItsDoes)] {
			Does();
			Close();
		});
	};
	Add("client", "Client Help", Is800 ? "Click here to get\ninfo on the client" : "Click here to get\ninfo on the client.", [] { Interaction().AddMessage(MESSAGE_HELP_MODE, 0, 0); });
	Add("hints", IsTutorial ? "Tutorial Hints" : "Hints", IsTutorial ? "Show previous\ntutorial hints" : "Show previous hints", [] {
		Interaction().AddMessage(MESSAGE_HINTS_DIALOG, 0, 0);
		Interaction().AddMessage(MESSAGE_HELP_DIALOG, 0, 0);
	});
	Add("tutor", "Tutor Help", "Ask a tutor for help", [Version] { Communication().SendJoinChannel(TutorChannel(Version)); });
	Add("report", "Rule Violation", "Report rule violations", [] { Interaction().AddMessage(MESSAGE_REPORT_DIALOG, 0, 0); });
	Add("manual", "Manual", "Read the manual on\nthe website", [OpenURL] { OpenURL(buildconfig::LinkManual); });
	Add("faq", "FAQ", Is800 ? "Read the FAQ on\nthe website" : "Read the FAQ on\nthe website.", [OpenURL] { OpenURL(buildconfig::LinkFAQ); });
	return Plain("help", {{"title", Text("Help")}, {"width", Number(IsTutorial ? 226 : 250)}, {"entries", {std::move(Entries)}}}, std::move(Answers), "ok");
}

TDialogModelOwner HintsModel() { return std::make_unique<THintsModel>(); }

TDialogModelOwner TutorialHintModel(int Hint)
{
	TTable Its{{"title", Text("Tutorial Hint")}};
	AddMessageParts(Its, THelp::GetTutorialHintText(Hint));
	return Plain("tutorial-hint", std::move(Its), {{"cancel", [Hint] { EndTutorialHint(Hint); }}}, "cancel");
}

} // namespace patella

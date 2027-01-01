// DialogModels.h (Patella-Plus, not in the original): what the client asks the player, without a look: the values that a module shows
// and what each answer does (mods/ModGame.h). The modal window of such a dialog draws nothing and passes the mouse and the keys on to
// the modules' page.

#pragma once

#include "GUI.h"
#include "mods/ModGame.h"

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

class TContextMenu;
struct TCoordinate;
struct TMark;
struct TTalkLine;

namespace patella {

namespace ui {
class TLoginSecrets; // ui/LoginSecrets.h
}

class TDialogModel {
public:
	explicit TDialogModel(std::string_view ItsKind) : Kind(ItsKind) {}
	TDialogModel(const TDialogModel &) = delete;
	TDialogModel &operator=(const TDialogModel &) = delete;
	virtual ~TDialogModel() = default;

	[[nodiscard]] virtual mods::TJson Values() = 0; // the texts are UTF-8
	// Button: what the module calls the answer. The problem, for the player to read, or nothing. An answer that isn't known does nothing.
	virtual std::string Answer(std::string_view Button, const mods::TJson &Its) = 0;
	virtual void Note([[maybe_unused]] const mods::TJson &Its) {} // what is chosen so far
	virtual void Tick() {}                                        // with each picture
	virtual void Pressed() {}                                     // each key and click of the player, before what it does
	virtual void Cancel();                                        // Escape, where no module shows it

	const std::string Kind; // of mods::DialogKinds
	int Version = 1;        // another one: the values are others
};

// The new modal window (Control.cpp's ProcessEvents).
[[nodiscard]] TWindow *MakeModuleDialog(std::unique_ptr<TDialogModel> Model);
// A menu, which it owns. Its entries do what they always did.
[[nodiscard]] TWindow *MakeModuleMenu(TContextMenu *Menu, int MouseX, int MouseY);
[[nodiscard]] bool IsMenuIn(const TComponent *Window, const TContextMenu *Menu);
// The help bubble, for THelp's text and area of now.
[[nodiscard]] TWindow *MakeModuleHelp();
// Beside what it explains.
void PlaceHelp(TComponent *Bubble);
// It has its answer, and waits to be deleted. False for all other windows.
[[nodiscard]] bool IsAnswered(const TComponent *Its);

// mods/ClientGame.cpp's side of the one that is open.
[[nodiscard]] mods::TDialogState DialogStateNow();
[[nodiscard]] std::optional<mods::TDialogView> DialogNow();
std::string AnswerDialog(int Number, std::string_view Button, const mods::TJson &Its);
void NoteDialog(int Number, const mods::TJson &Its);

// The models, as Dialogs.h's creators.
using TDialogModelOwner = std::unique_ptr<TDialogModel>;
[[nodiscard]] TDialogModelOwner MessageModel(const char *Caption, const char *Text);
[[nodiscard]] TDialogModelOwner FormattedModel(const char *Caption, const char *Text);
[[nodiscard]] TDialogModelOwner ConnectingModel(const char *Caption, const char *Text, TComponent *Receiver);
[[nodiscard]] TDialogModelOwner WaitModel(const char *Caption, const char *Text, int Timeout);
[[nodiscard]] TDialogModelOwner ReconnectModel(const char *Caption, const char *Text, int Timeout);
[[nodiscard]] TDialogModelOwner QuestionModel(const char *Caption, const char *Text, TComponent *Receiver, int YesEvent, int NoEvent);
[[nodiscard]] TDialogModelOwner LogoutModel(const char *Caption, const char *Text, TComponent *Receiver);
[[nodiscard]] TDialogModelOwner InfoModel(void (*OpenURL)(const char *URL));
[[nodiscard]] TDialogModelOwner MoveObjectsModel(); // only while such a pile is dragged
[[nodiscard]] TDialogModelOwner DeathModel();
[[nodiscard]] TDialogModelOwner HelpModel(void (*OpenURL)(const char *URL));
[[nodiscard]] TDialogModelOwner HintsModel();
[[nodiscard]] TDialogModelOwner TutorialHintModel(int Hint);
// LoginDialogModels.cpp's.
[[nodiscard]] TDialogModelOwner LoginModel(void (*OpenURL)(const char *URL));
[[nodiscard]] TDialogModelOwner CharactersModel(int Timeout); // tenths of a second, 0: none
[[nodiscard]] ui::TLoginSecrets &LoginSecrets();              // the one login window's
// TextDialogModels.cpp's.
[[nodiscard]] TDialogModelOwner LetterModel(const int *ObjectData, const char *Author, const char *Text); // CreateTextDialog's three numbers
[[nodiscard]] TDialogModelOwner EditListModel(int Type, std::uint32_t Identifier, const char *Text);
[[nodiscard]] TDialogModelOwner IgnoreListModel();
[[nodiscard]] TDialogModelOwner NewChannelModel(int Count, const int *Ids, const char (*Names)[30]); // NOLINT(modernize-avoid-c-arrays): Dialogs.h
[[nodiscard]] TDialogModelOwner InviteModel();
[[nodiscard]] TDialogModelOwner ExcludeModel();
[[nodiscard]] TDialogModelOwner AddVipModel();
[[nodiscard]] TDialogModelOwner EditVipModel(int CharacterId);
[[nodiscard]] TDialogModelOwner MarkModel(const TCoordinate &Place, const TMark *Mark); // Mark: nullptr for a new one
[[nodiscard]] TDialogModelOwner BugReportModel();
[[nodiscard]] TDialogModelOwner RequestModel(); // nothing while there is an open one

// OptionDialogModels.cpp's.
struct TOptionsLinks {
	void (*OpenURL)(const char *URL);
	void (*SetDisplayMode)(int Mode);
	TComponent *Receiver; // the main window: another device, and the map's new place
};
[[nodiscard]] TDialogModelOwner OptionsModel(const TOptionsLinks &Links); // all pages; the classic client's: the list of its windows
[[nodiscard]] TDialogModelOwner GeneralOptionsModel(void (*OpenURL)(const char *URL));
[[nodiscard]] TDialogModelOwner GraphicsOptionsModel(void (*OpenURL)(const char *URL), void (*SetDisplayMode)(int Mode), TWindow *Parent);
[[nodiscard]] TDialogModelOwner AdvancedGraphicsModel(void (*OpenURL)(const char *URL), TComponent *Receiver);
[[nodiscard]] TDialogModelOwner ConsoleOptionsModel(void (*OpenURL)(const char *URL));
[[nodiscard]] TDialogModelOwner NetworkOptionsModel(void (*OpenURL)(const char *URL));
[[nodiscard]] TDialogModelOwner HotkeysModel(const TOptionsLinks &Links, int ObjectType, int ObjectData); // CreateHotkeyDialog's
[[nodiscard]] TDialogModelOwner ModSettingsModel(const std::string &ModId);                               // nothing: it doesn't run, or has none

// GameDialogModels.cpp's.
[[nodiscard]] TDialogModelOwner OutfitModel(const int *Data, const char *Names); // CreateOutfitDialog's
[[nodiscard]] TDialogModelOwner QuestsModel(int Selected);                       // the quest, or -1
[[nodiscard]] TDialogModelOwner QuestModel(int Id);
[[nodiscard]] TDialogModelOwner RuleViolationModel(const char *Name, const TTalkLine *Statement); // each may be nullptr
void BeginReport(const char *Name, bool CanBot, const TTalkLine *Statement);                      // as OpenReportOffence
[[nodiscard]] TDialogModelOwner ReportModel(int Step);                                            // of it; nothing while one is unanswered

// ShopDialogModels.cpp's.
[[nodiscard]] TDialogModelOwner ServerDialogModel(std::uint32_t Id); // of TCommunication::ServerDialogs
[[nodiscard]] TDialogModelOwner MarketModel();
[[nodiscard]] TDialogModelOwner StoreModel();
[[nodiscard]] TDialogModelOwner PremiumModel();

// What the answers have left to be done where nothing is drawn or laid out (Control.cpp's ProcessEvents, first).
void DoLater();

// ---- For the models ----

namespace model {

using mods::TJson;

[[nodiscard]] TJson Text(std::string_view Its); // the client's text
[[nodiscard]] TJson Number(double Its);
[[nodiscard]] TJson Flag(bool Is);
using TTable = std::map<std::string, TJson>;
using TList = std::vector<TJson>;

// A field of a table, or what it is without one of that type. NaN is no number.
[[nodiscard]] std::string TextOf(const TJson &Table, const std::string &Name); // as the client has it
[[nodiscard]] int NumberOf(const TJson &Table, const std::string &Name, int Without);
[[nodiscard]] bool FlagOf(const TJson &Table, const std::string &Name);
[[nodiscard]] bool HasFlag(const TJson &Table, const std::string &Name); // true or false
[[nodiscard]] bool HasText(const TJson &Table, const std::string &Name);
[[nodiscard]] bool HasNumber(const TJson &Table, const std::string &Name);
[[nodiscard]] bool HasList(const TJson &Table, const std::string &Name);
// The problem of an answer without them: a module's mistake must not empty what the player has.
constexpr const char *NoValues = "This window gave no values.";
[[nodiscard]] const TList &ListOf(const TJson &Table, const std::string &Name);

// Where each piece of a text with the client's tokens stands, for a width: "parts", "width" and "height". What is below MostHeight is
// left out.
void AddParts(TTable &To, const char *Formatted, int Width, int MostHeight);
void AddMessageParts(TTable &To, const char *Formatted); // for a window of its own, which gets wider where a skin's larger letters need it

void Close();                             // the dialog that is open
void Later(std::function<void()> Does);   // another screen, another device: DoLater
void TellProblem(const std::string &Its); // LoginDialogModels.cpp's: a message about the login, when no window is open

} // namespace model

} // namespace patella

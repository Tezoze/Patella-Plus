// GameDialogModels.cpp (Patella-Plus, not in the original): what the dialogs about the game itself ask (DialogModels.h): the outfit, the
// quest log, and the reports for the gamemasters.

#include "DialogModels.h"

#include "BuildTexts.h"
#include "ClientVersion.h"
#include "Communication.h"
#include "Events.h"
#include "Objects.h"
#include "Preferences.h"
#include "Protocol.h"
#include "Status.h"
#include "Talk.h"
#include "Utils.h"
#include "platform/Platform.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace patella {

namespace {

using namespace model;

// What the player has typed for a field of one line, never more than it may be.
std::string LineOf(const TJson &Table, const std::string &Name, std::size_t Most)
{
	std::string Its = TextOf(Table, Name);
	std::erase_if(Its, [](char Letter) { return static_cast<unsigned char>(Letter) < ' '; });
	return Its.substr(0, Most);
}

// ---- The outfit ----

constexpr int OutfitColors = 133;
const char *TextChooseOutfit = "Choose an outfit and determine the colours of the various\nparts of your character's body";
const char *TextSelectOutfit1098 = "Select an outfit by clicking on the arrows below the\ncharacter box. Individualise the single parts by\nusing the colour palette. If you are premium and\nhave earned an outfit addon, you can activate it by\nchecking the corresponding box. Mounts earned in\nthe game can be selected from the right-hand box."; // 10.98's
const char *TextSelectOutfit = "Select an outfit and determine the colours of the\nvarious parts of your character's body.\nTo activate an addon, tick the corresponding box.\nAddons are outfit accessories that can be earned in\nthe game by premium players.";                                                                                       // 8.00's

// The addons that there are for it, by its pattern (Tibia.exe 8.00 FUN_004ee9f0).
int AddonsOf(int Type)
{
	const int Height = ObjectTypes().GetOutfitPatternHeight(Type);
	return Height == 2 ? 1 : Height == 3 ? 3
		: Height == 4                    ? 7
										 : 0;
}

// Either all from a first one to a last one, or from 8.00 on a list with names and addons.
class TOutfitModel final : public TDialogModel {
public:
	// Data and Names are TCommunication::ReceiveOutfit's.
	TOutfitModel(const int *Data, const char *Names) : TDialogModel("outfit"), IsList(Data[5] == OUTFIT_LIST && Names != nullptr), Outfit(Data[0]), Colors{Data[1], Data[2], Data[3], Data[4]}
	{
		if (!IsList) {
			First = Data[5];
			Last = (std::max)(Data[6], First);
			Outfit = std::clamp(Outfit, First, Last);
			return;
		}
		Addons = Data[7];
		for (int Index = 0; Index < Data[6]; ++Index) {
			const int Type = Data[8 + 2 * Index];
			List.push_back({Type, Data[9 + 2 * Index] & AddonsOf(Type), Names + static_cast<std::ptrdiff_t>(32) * Index});
		}
		if (std::ranges::none_of(List, [this](const TOne &Its) { return Its.Type == Outfit; })) Outfit = List.front().Type;
	}
	TJson Values() override
	{
		TTable Its{{"title", Text("Select Outfit")}, {"type", Number(Outfit)}, {"text", Text(IsList ? TextSelectOutfit : TextChooseOutfit)}, {"addons", Number(Addons)}, {"hasArrows", Flag(HasOutfitArrows(Preferences().GetClientVersion()))}};
		TList Now, Palette, Parts;
		for (const int Color : Colors) Now.push_back(Number(Color));
		for (int Color = 0; Color < OutfitColors; ++Color) {
			int R, G, B;
			GetOutfitColor(Color, &R, &G, &B);
			Palette.push_back(Text(std::format("rgb({}, {}, {})", R, G, B)));
		}
		for (const char *const Part : IsList ? std::array{"Head", "Primary", "Secondary", "Detail"} : std::array{"Head", "Body", "Legs", "Feet"}) Parts.push_back(Text(Part));
		Its.insert_or_assign("colors", TJson{std::move(Now)});
		Its.insert_or_assign("palette", TJson{std::move(Palette)});
		Its.insert_or_assign("parts", TJson{std::move(Parts)});
		if (IsList) {
			TList All;
			// size: how many of its 64 pixels it needs.
			for (const TOne &One : List) All.push_back({TTable{{"type", Number(One.Type)}, {"name", Text(One.Name)}, {"addons", Number(One.Addons)}, {"size", Number(One.Type == 0 ? 0 : ObjectTypes().GetOutfitExactSize(ObjectTypes().GetStandingOutfit(One.Type)))}}});
			Its.insert_or_assign("list", TJson{std::move(All)});
		} else {
			Its.insert_or_assign("first", Number(First));
			Its.insert_or_assign("last", Number(Last));
		}
		if (HasMounts(Preferences().GetClientVersion())) {
			Its.insert_or_assign("text", Text(TextSelectOutfit1098));
			TList All;
			for (const TMountEntry &One : Mounts) All.push_back({TTable{{"type", Number(One.Type)}, {"name", Text(One.Name)}, {"size", Number(ObjectTypes().IsOutfit(One.Type) ? ObjectTypes().GetOutfitExactSize(ObjectTypes().GetStandingOutfit(One.Type)) : 0)}}});
			Its.insert_or_assign("mounts", TJson{std::move(All)});
			Its.insert_or_assign("mount", Number(Communication().CurrentMount));
		}
		return {std::move(Its)};
	}
	std::string Answer(std::string_view Button, const TJson &Its) override
	{
		if (Button == "ok") Send(Its);
		Close();
		return {};
	}

private:
	struct TOne {
		int Type, Addons;
		std::string Name;
	};
	void Send(const TJson &Its) const
	{
		const int Type = NumberOf(Its, "type", -1);
		int May = 0;
		if (IsList) {
			bool IsThere = false;
			for (const TOne &One : List) { // the server may send one more than once
				if (One.Type != Type) continue;
				IsThere = true;
				May |= One.Addons;
			}
			if (!IsThere) return;
		} else if (!In(Type, First, Last)) {
			return;
		}
		std::array<int, 4> New = Colors;
		const std::string Name = "colors";
		const TList &Chosen = ListOf(Its, Name);
		for (std::size_t Part = 0; Part < (std::min)(Chosen.size(), New.size()); ++Part)
			if (const auto *const Color = std::get_if<double>(&Chosen[Part].Value); Color != nullptr && *Color >= 0 && *Color < OutfitColors) New[Part] = static_cast<int>(*Color);
		Communication().SendOutfit(Type, New.data(), NumberOf(Its, "addons", 0) & May, MountOf(Its));
	}

	// The server hears of no mount that it has not offered.
	int MountOf(const TJson &Its) const
	{
		const int Mount = NumberOf(Its, "mount", 0);
		return std::ranges::any_of(Mounts, [Mount](const TMountEntry &One) { return One.Type == Mount; }) ? Mount : 0;
	}

	bool IsList;
	int Outfit, First = 0, Last = 0, Addons = 0;
	std::array<int, 4> Colors;
	std::vector<TOne> List;
	std::vector<TMountEntry> Mounts = Communication().Mounts; // Patella-Plus: 10.98's
};

// ---- The quest log ----

// The quests come after the dialog, and again when it is opened anew.
class TQuestsModel final : public TDialogModel {
public:
	explicit TQuestsModel(int Selected) : TDialogModel("quests"), Chosen(Selected) {}
	TJson Values() override
	{
		TList All;
		for (const TQuestEntry &Its : Communication().QuestLog) All.push_back({TTable{{"id", Number(Its.ID)}, {"text", Text(std::format("{}{}", Its.Name, Its.Completed ? " (completed)" : ""))}}});
		return {TTable{{"title", Text("Quest Log")}, {"chosen", Number(Chosen)}, {"quests", {std::move(All)}}}};
	}
	// Without a chosen one "show" does nothing.
	std::string Answer(std::string_view Button, const TJson &Its) override
	{
		if (Button == "show") {
			const int Id = NumberOf(Its, "chosen", -1);
			if (std::ranges::none_of(Communication().QuestLog, [Id](const TQuestEntry &One) { return One.ID == Id; })) return {};
			Communication().SendRequestQuestLine(Id);
			Interaction().AddMessage(MESSAGE_QUEST_LINE_DIALOG, Id, 0);
		}
		Close();
		return {};
	}
	void Note(const TJson &Its) override { Chosen = NumberOf(Its, "chosen", Chosen); }
	void Tick() override
	{
		if (std::exchange(Changes, Communication().QuestLogChanges) != Communication().QuestLogChanges) ++Version;
	}

private:
	int Chosen, Changes = Communication().QuestLogChanges;
};

// The missions of one, and back to the log.
class TQuestModel final : public TDialogModel {
public:
	explicit TQuestModel(int ItsId) : TDialogModel("quest"), Id(ItsId)
	{
		for (const TQuestEntry &Quest : Communication().QuestLog)
			if (Quest.ID == Id) Name = Quest.Name;
	}
	TJson Values() override
	{
		TList All;
		if (Communication().QuestLineID == Id)
			for (const TMissionEntry &Its : Communication().QuestLine) All.push_back({TTable{{"name", Text(Its.Name)}, {"description", Text(Its.Description)}}});
		return {TTable{{"title", Text("Quest Line")}, {"name", Text(Name)}, {"missions", {std::move(All)}}}};
	}
	std::string Answer([[maybe_unused]] std::string_view Button, [[maybe_unused]] const TJson &Its) override
	{
		Cancel();
		return {};
	}
	void Cancel() override
	{
		Close();
		Interaction().AddMessage(MESSAGE_QUEST_LOG_DIALOG, Id, 0);
	}
	void Tick() override
	{
		if (std::exchange(Changes, Communication().QuestLineChanges) != Communication().QuestLineChanges) ++Version;
	}

private:
	int Id, Changes = Communication().QuestLineChanges;
	std::string Name;
};

// ---- A gamemaster's report ----

constexpr std::size_t MostName = 29, MostComment = 100;
constexpr int Actions = 7, IpBanishment = 7, ReportsStatement = 6; // of GetActionName; the statement's own is the sixth

// What is missing is told in the game, and the dialog closes, as it always did.
class TRuleViolationModel final : public TDialogModel {
public:
	TRuleViolationModel(const char *ItsName, const TTalkLine *Line)
		: TDialogModel("rule-violation"), Name(Line != nullptr ? std::string(Line->Addressee.View()) : ItsName != nullptr ? ItsName
																														  : ""),
		  Statement(Line != nullptr ? Line->Text : ""), StatementId(Line != nullptr ? Line->StatementID : 0),
		  CanName(ItsName == nullptr && Line == nullptr)
	{
	}
	TJson Values() override
	{
		TList Reasons;
		for (int Reason = 0; Reason < MostReasons; ++Reason) {
			if (!Session().CheckRight(Reason, -1)) continue;
			TList May;
			for (int Action = 0; Action < Actions; ++Action)
				if (Session().CheckRight(Reason, Action)) May.push_back({TTable{{"id", Number(Action)}, {"text", Text(GetActionName(Action))}}});
			Reasons.push_back({TTable{{"id", Number(Reason)}, {"text", Text(GetRightName(Reason))}, {"actions", {std::move(May)}}, {"canBanIp", Flag(Session().CheckRight(Reason, IpBanishment))}, {"hasStatement", Flag(TakesStatement(Reason))}}});
		}
		return {TTable{{"title", Text("Rule Violation")}, {"name", Text(Name)}, {"canName", Flag(CanName)}, {"mostName", Number(MostName)}, {"statement", Text(Statement)}, {"most", Number(MostComment)}, {"reasons", {std::move(Reasons)}}}};
	}
	std::string Answer(std::string_view Button, const TJson &Its) override
	{
		if (Button == "ok") Send(Its);
		Close();
		return {};
	}

private:
	static constexpr int MostReasons = 32;
	static bool TakesStatement(int Reason) { return (Session().CheckRight(Reason, 0) || Session().CheckRight(Reason, 2) || Session().CheckRight(Reason, ReportsStatement)) && (In(Reason, 9, 27) || Reason == 29); }
	void Send(const TJson &Its) const
	{
		const std::string Who = CanName ? LineOf(Its, "name", MostName) : Name, Comment = LineOf(Its, "comment", MostComment);
		int Reason = NumberOf(Its, "reason", -1), Action = NumberOf(Its, "action", -1);
		if (!In(Reason, 0, MostReasons - 1) || !Session().CheckRight(Reason, -1)) Reason = -1;
		if (Reason == -1 || !In(Action, 0, Actions - 1) || !Session().CheckRight(Reason, Action)) Action = -1;
		bool IsWhole = true;
		const auto Needs = [&IsWhole](bool Is, const char *Problem) {
			if (Is) return;
			Talk().SetStatusMessage(Problem, false);
			IsWhole = false;
		};
		Needs(!Who.empty(), "No playername given.");
		Needs(Reason != -1, "No reason has been selected.");
		Needs(Action != -1, "No action has been selected.");
		Needs(!Comment.empty(), "You must enter a comment.");
		if (Action == ReportsStatement) {
			if (Statement.empty()) Needs(false, "No statement has been selected.");
			else Needs(StatementId != 0, "You cannot report this statement.");
		}
		if (!IsWhole) return;
		Communication().SendRuleViolationReport(Who.c_str(), static_cast<uint8>(Reason), static_cast<uint8>(Action), Comment.c_str(), TakesStatement(Reason) ? StatementId : 0,
			FlagOf(Its, "bansIp") && Session().CheckRight(Reason, IpBanishment));
	}

	std::string Name, Statement;
	std::uint32_t StatementId;
	bool CanName;
};

// ---- 8.60's report, in four steps ----

constexpr std::array NameCodes{0, 0, 0, 0, 0, 1, 1, 1, 2, 2, 2, 3};
constexpr std::array StatementCodes{4, 4, 4, 4, 4, 4, 5, 5, 6, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17};
constexpr std::array BotCodes{12};
constexpr int MostReport = 300;

struct TReportReason {
	const char *Name, *About;
	int Code;
};

template <std::size_t Count> std::vector<TReportReason> ReasonsOf(const std::array<const char *, Count> &Names, const std::array<const char *, Count> &Abouts, const std::array<int, Count> &Codes)
{
	std::vector<TReportReason> Its;
	for (std::size_t Index = 0; Index < Count; ++Index) Its.push_back({Names[Index], Abouts[Index], Codes[Index]});
	return Its;
}

std::vector<TReportReason> ReasonsOf(int Type)
{
	using namespace buildtexts;
	switch (Type) {
	case 0: return ReasonsOf(ReportNameReasons, ReportNameExplanations, NameCodes);
	case 1: return ReasonsOf(ReportStatementReasons, ReportStatementExplanations, StatementCodes);
	case 2: return ReasonsOf(ReportBotReasons, ReportBotExplanations, BotCodes);
	default: return {};
	}
}

// It stays from step to step: going back finds everything as it was.
struct TReport {
	std::string Name, Statement, Comment, Translation;
	bool CanName = true, CanBot = false;
	std::uint32_t StatementId = 0;
	int Type = -1, Reason = -1; // 0 a name, 1 a statement, 2 a bot
	[[nodiscard]] bool Has(int Its) const { return Its == 0 || (Its == 1 && StatementId != 0 && !Statement.empty()) || (Its == 2 && CanBot && !Name.empty()); }
};
TReport Report;

constexpr const char *StepKinds[] = {"report-1", "report-2", "report-3", "report-4"};

class TReportModel final : public TDialogModel {
public:
	explicit TReportModel(int ItsStep) : TDialogModel(StepKinds[ItsStep - 1]), Step(ItsStep), Reasons(ReasonsOf(Report.Type)) {}
	TJson Values() override
	{
		TTable Its{{"title", Text("Report Rule Violation")}, {"text", Text(Header())}, {"name", Text(Report.Name)}, {"isOfStatement", Flag(Report.Type == 1)}, {"hasTranslation", Flag(Report.Type != 2)}};
		if (Step == 1) {
			Its.insert_or_assign("canName", Flag(Report.CanName));
			Its.insert_or_assign("most", Number(MostName));
			Its.insert_or_assign("hasStatement", Flag(Report.Has(1)));
			Its.insert_or_assign("hasBot", Flag(Report.Has(2)));
		} else if (Step == 2) {
			TList All;
			for (const TReportReason &One : Reasons) All.push_back({TTable{{"text", Text(One.Name)}, {"about", Text(One.About)}}});
			Its.insert_or_assign("reasons", TJson{std::move(All)});
			Its.insert_or_assign("chosen", Number(Report.Reason + 1));
		} else {
			Its.insert_or_assign("most", Number(MostReport));
			Its.insert_or_assign("translation", Text(Report.Translation));
			Its.insert_or_assign("comment", Text(Report.Comment));
			Its.insert_or_assign("reason", Text(HasReason() ? Reasons[static_cast<std::size_t>(Report.Reason)].Name : ""));
		}
		if (Step != 2) Its.insert_or_assign("statement", Text(Report.Statement));
		return {std::move(Its)};
	}
	// What is missing the module shows all the time; without it an answer does nothing.
	std::string Answer(std::string_view Button, const TJson &Its) override
	{
		if (Button == "cancel") {
			Close();
			return {};
		}
		if (std::string Problem = Keep(Its); !Problem.empty()) return Problem;
		if (Step == 1) {
			constexpr std::string_view Buttons[] = {"name", "statement", "bot"};
			for (int Type = 0; Type < 3; ++Type)
				if (Button == Buttons[Type] && Report.Has(Type) && (Type != 0 || !Report.Name.empty())) Begin(Type);
		} else if (Button == "previous") {
			Show(Step - 1);
		} else if (Button == "next" && (Step == 2 ? HasReason() : Step == 3 && !Report.Comment.empty())) {
			Show(Step + 1);
		} else if (Button == "send" && Step == 4) {
			if (HasReason() && !Report.Comment.empty())
				Communication().SendReportOffence(Report.Type, Reasons[static_cast<std::size_t>(Report.Reason)].Code, Report.Name.c_str(), Report.Comment.c_str(), Report.Type != 2 ? Report.Translation.c_str() : nullptr, Report.StatementId);
			Close();
		}
		return {};
	}
	void Note(const TJson &Its) override { (void)Keep(Its); }

private:
	[[nodiscard]] bool HasReason() const { return Report.Reason >= 0 && std::cmp_less(Report.Reason, Reasons.size()); }
	[[nodiscard]] std::string Header() const
	{
		if (Step == 1) return buildtexts::ReportOffenceStep1;
		if (Step == 2) return buildtexts::ReportOffenceStep2;
		if (Step == 3) return Report.Type == 1 ? "Step 3 of 4:\nAdd details on the statement report." : std::format("Step 3 of 4:\nAdd details on the report of \"{}\".", Report.Name);
		return std::format("Step 4 of 4:\nPlease verify your {} report. If everything is correct, click on \"Send\"\nto forward the report to customer support.", Report.Type == 0 ? "character name" : Report.Type == 1 ? "statement"
																																																						 : "bot/macro");
	}
	std::string Keep(const TJson &Its) const
	{
		if (Step == 1 && Report.CanName) Report.Name = LineOf(Its, "name", MostName);
		if (Step == 2) {
			const int Chosen = NumberOf(Its, "chosen", 0);
			if (Chosen >= 1 && std::cmp_less_equal(Chosen, Reasons.size())) Report.Reason = Chosen - 1;
		}
		if (Step != 3) return {};
		std::string Comment = TextOf(Its, "comment"), Translation = TextOf(Its, "translation");
		if (Comment.size() > MostReport || Translation.size() > MostReport) return std::format("The text is too long: {} letters are the most.", MostReport);
		Report.Comment = std::move(Comment);
		if (Report.Type != 2) Report.Translation = std::move(Translation);
		return {};
	}
	// Another kind than before starts anew.
	static void Begin(int Type)
	{
		if (Report.Type != Type) {
			Report.Type = Type;
			Report.Reason = -1;
			Report.Comment.clear();
			Report.Translation.clear();
		}
		Show(2);
	}
	static void Show(int To)
	{
		Interaction().AddMessage(MESSAGE_REPORT_OFFENCE_DIALOG, To, 0);
		Close();
	}

	int Step;
	std::vector<TReportReason> Reasons;
};

} // namespace

TDialogModelOwner OutfitModel(const int *Data, const char *Names) { return std::make_unique<TOutfitModel>(Data, Names); }
TDialogModelOwner QuestsModel(int Selected) { return std::make_unique<TQuestsModel>(Selected); }
TDialogModelOwner QuestModel(int Id) { return std::make_unique<TQuestModel>(Id); }
TDialogModelOwner RuleViolationModel(const char *Name, const TTalkLine *Statement) { return std::make_unique<TRuleViolationModel>(Name, Statement); }

void BeginReport(const char *Name, bool CanBot, const TTalkLine *Statement)
{
	Report = {};
	if (Statement != nullptr) {
		Report.Name = Statement->Addressee.View();
		Report.Statement = Statement->Text;
		Report.StatementId = Statement->StatementID;
	} else if (Name != nullptr) {
		Report.Name = Name;
	}
	Report.CanName = Report.Name.empty();
	Report.CanBot = CanBot;
}

// One that was sent less than ten minutes ago, and has no answer yet, stops it. A step after the first needs a kind.
TDialogModelOwner ReportModel(int Step)
{
	const std::int64_t Sent = Communication().ReportOffenceTime, Since = platform::Platform().Clock.WallSeconds() - Sent;
	if (Sent != 0 && Since > -600 && Since < 600) {
		const char *const Text = "Report failed. Please wait a few minutes before you report again as your previous report is currently still processed.";
		Talk().AddMessageTalkbox(TALK_INFO_MESSAGE, Text);
		Talk().AddConsoleText(0, Text, TALK_INFO_MESSAGE, nullptr, -1, 0);
		return nullptr;
	}
	return std::make_unique<TReportModel>(Report.Type == -1 ? 1 : std::clamp(Step, 1, 4));
}

} // namespace patella

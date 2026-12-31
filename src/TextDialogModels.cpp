// TextDialogModels.cpp (Patella-Plus, not in the original): what the dialogs with fields ask (DialogModels.h): letters, lists of names,
// channels, VIPs, marks on the map and reports. A text that is too long is told, never cut.

#include "DialogModels.h"

#include "ClientVersion.h"
#include "Communication.h"
#include "Creatures.h"
#include "Dialogs.h"
#include "Events.h"
#include "Map.h"
#include "Objects.h"
#include "Preferences.h"
#include "Status.h"
#include "Talk.h"
#include "Utils.h"
#include "types/Cp1252.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <format>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace patella {

namespace {

using namespace model;

constexpr int MostName = 29;
constexpr int MostList = 1999; // of a house
constexpr int MostBugReport = 1024;
constexpr int MostRequest = 255;
constexpr int MostDescription = 127; // of a VIP
constexpr int MostMark = 100;
constexpr std::size_t MostShown = 16000; // bytes of UTF-8 in one field of the page

std::string LengthProblem(std::string_view Its, int Most) { return std::cmp_greater(Its.size(), Most) ? std::format("The text is too long: {} letters are the most.", Most) : std::string(); }

// A text of one line: nothing else gets into such a field.
std::string LineOf(const TJson &Table, const std::string &Name)
{
	std::string Its = TextOf(Table, Name);
	std::erase_if(Its, [](char Letter) { return static_cast<unsigned char>(Letter) < ' '; });
	return Its;
}

// A letter, or what is written on a thing.
class TLetterModel final : public TDialogModel {
public:
	TLetterModel(const int *ObjectData, const char *Author, const char *ItsText)
		: TDialogModel("text"), Number(static_cast<std::uint32_t>(ObjectData[0])), Type(ObjectData[1]), Most((std::max)(ObjectData[2], 0)), Letter(std::string_view(ItsText).substr(0, static_cast<std::size_t>(Most)))
	{
		const bool IsEmpty = *ItsText == 0;
		CanWrite = ObjectTypes().GetObjectFlag(Type, WRITE) || (ObjectTypes().GetObjectFlag(Type, WRITEONCE) && IsEmpty);
		const std::string By = *Author == 0 ? std::string("You read the following.") : std::format("You read the following, written by\n{}.", Author);
		if (CanWrite) Description = (IsEmpty ? "It is currently empty." : By) + "\nYou can enter new text.";
		else Description = IsEmpty ? "It is empty." : By;
		// Longer than a page can show it: it can be read as far as that, and not be lost by writing.
		if (text::Cp1252ToUtf8(Letter).size() <= MostShown) return;
		std::size_t Bytes = 0, End = 0;
		while (End < Letter.size() && (Bytes += text::Cp1252ToUtf8(std::string_view(Letter).substr(End, 1)).size()) <= MostShown) ++End;
		Letter.resize(End);
		CanWrite = false;
		Description = By + "\nIt is too long to be shown to its end.";
	}
	TJson Values() override
	{
		return {TTable{
			{"title", Text(CanWrite ? "Edit Text" : "Show Text")}, {"item", model::Number(Type)}, {"description", Text(Description)}, {"text", Text(Letter)}, {"most", model::Number(Most)},
			{"canWrite", Flag(CanWrite)}, {"extra", model::Number(HasWritingDate(Preferences().GetClientVersion()) ? 14 : 0)}}};
	}
	std::string Answer(std::string_view Button, const TJson &Its) override
	{
		if (Button == "ok" && CanWrite) {
			if (!HasText(Its, "text")) return NoValues;
			const std::string New = TextOf(Its, "text");
			if (std::string Problem = LengthProblem(New, Most); !Problem.empty()) return Problem;
			Communication().SendEditText(Number, New.c_str());
		}
		Close();
		return {};
	}

private:
	std::uint32_t Number;
	int Type, Most;
	std::string Letter, Description;
	bool CanWrite = false;
};

// One or two texts, and what is done with them.
class TFieldsModel final : public TDialogModel {
public:
	struct TField {
		std::string Name;
		int Most;
		bool IsLong;
	};
	using TDoes = std::function<void(const std::string &Its)>;

	TFieldsModel(std::string_view ItsKind, TTable ItsValues, TField ItsField, TDoes ItsDoes) : TDialogModel(ItsKind), Fields(std::move(ItsValues)), Field(std::move(ItsField)), Does(std::move(ItsDoes))
	{
		Fields.insert_or_assign("most", Number(Field.Most));
	}
	TJson Values() override { return {Fields}; }
	std::string Answer(std::string_view Button, const TJson &Its) override
	{
		if (Button == "ok") {
			if (!HasText(Its, Field.Name)) return NoValues;
			const std::string New = Field.IsLong ? TextOf(Its, Field.Name) : LineOf(Its, Field.Name);
			if (std::string Problem = LengthProblem(New, Field.Most); !Problem.empty()) return Problem;
			Does(New);
		}
		Close();
		return {};
	}

private:
	TTable Fields;
	TField Field;
	TDoes Does;
};

TDialogModelOwner OneName(std::string_view Kind, const char *Caption, std::function<void(const char *Name)> Sends)
{
	return std::make_unique<TFieldsModel>(Kind, TTable{{"title", Text(Caption)}}, TFieldsModel::TField{"name", MostName, false}, [Does = std::move(Sends)](const std::string &Name) {
		if (!Name.empty()) Does(Name.c_str());
	});
}

// The players whose messages aren't shown, and those whose are.
class TIgnoreModel final : public TDialogModel {
public:
	TIgnoreModel() : TDialogModel("ignore-list") {}
	TJson Values() override
	{
		TTalk &Its = Talk();
		return {TTable{
			{"title", Text("Edit Ignore List and White List")}, {"most", Number(MostName)},
			{"ignores", Flag(Its.GetIgnoreListEnabled())}, {"ignoresYelling", Flag(Its.IsModeIgnored(TALK_YELL))}, {"ignoresPrivate", Flag(Its.IsModeIgnored(TALK_PRIVATE_MESSAGE))},
			{"allows", Flag(Its.GetIgnoreEnabled())}, {"allowsVips", Flag(Its.GetBuddyIgnore())},
			{"ignored", Names(Its.GetIgnoreListText(), [&Its](const char *Name) { return Its.IsPermanentIgnore(Name); })},
			{"allowed", Names(Its.GetBuddyIgnoreText(), [&Its](const char *Name) { return Its.IsPermanentBuddyIgnore(Name); })}}};
	}
	std::string Answer(std::string_view Button, const TJson &Its) override
	{
		if (Button == "ok") {
			for (const char *const Name : {"ignores", "ignoresYelling", "ignoresPrivate", "allows", "allowsVips"})
				if (!HasFlag(Its, Name)) return NoValues;
			for (const char *const List : {"ignored", "allowed"})
				if (!HasList(Its, List)) return NoValues;
			for (const char *const List : {"ignored", "allowed"})
				for (const TJson &One : ListOf(Its, List))
					if (std::string Problem = LengthProblem(LineOf(One, "name"), MostName); !Problem.empty()) return Problem;
			TTalk &To = Talk();
			To.ClearIgnoreList();
			for (const TJson &One : ListOf(Its, "ignored"))
				if (const std::string Name = LineOf(One, "name"); !Name.empty()) To.IgnoreName(Name.c_str(), FlagOf(One, "isForever"));
			To.SetIgnoreListEnabled(FlagOf(Its, "ignores"));
			for (const auto &[Mode, Name] : {std::pair(TALK_YELL, "ignoresYelling"), std::pair(TALK_PRIVATE_MESSAGE, "ignoresPrivate")}) {
				if (FlagOf(Its, Name)) To.IgnoreMode(Mode);
				else To.UnignoreMode(Mode);
			}
			To.ClearBuddyIgnore();
			for (const TJson &One : ListOf(Its, "allowed"))
				if (const std::string Name = LineOf(One, "name"); !Name.empty()) To.AddBuddyIgnore(Name.c_str(), FlagOf(One, "isForever"));
			To.SetIgnoreEnabled(FlagOf(Its, "allows"));
			To.SetBuddyIgnore(FlagOf(Its, "allowsVips"));
		}
		Close();
		return {};
	}

private:
	// Lines is TTalk's, a name in each, and is deleted here; or nothing.
	template <typename TIsForever> static TJson Names(const char *Lines, TIsForever IsForever)
	{
		const std::unique_ptr<const char[]> Owner(Lines); // NOLINT(modernize-avoid-c-arrays): new char[]'s
		std::vector<std::string> Sorted;
		for (std::string_view Rest = Lines == nullptr ? std::string_view() : Lines; !Rest.empty();) {
			const std::size_t End = (std::min)(Rest.find('\n'), Rest.size());
			if (End > 0) Sorted.emplace_back(Rest.substr(0, End));
			Rest.remove_prefix((std::min)(End + 1, Rest.size()));
		}
		std::ranges::stable_sort(Sorted, [](const std::string &A, const std::string &B) { return CompareStrings(A.c_str(), B.c_str(), -1) < 0; });
		TList Out;
		for (const std::string &Name : Sorted) Out.push_back({TTable{{"name", Text(Name)}, {"isForever", Flag(IsForever(Name.c_str()))}}});
		return {std::move(Out)};
	}
};

// The channels of the server, or the name of a player for a private one.
class TNewChannelModel final : public TDialogModel {
public:
	TNewChannelModel(int Count, const int *ItsIds, const char (*ItsNames)[30]) : TDialogModel("new-channel") // NOLINT(modernize-avoid-c-arrays): Dialogs.h
	{
		for (int Index = 0; Index < Count; ++Index) {
			Ids.push_back(ItsIds[Index]);
			Channels.push_back(Text(ItsNames[Index]));
		}
	}
	TJson Values() override { return {TTable{{"title", Text("New Channel")}, {"most", Number(MostName)}, {"channels", {Channels}}}}; }
	// "ok": the name, or without one the channel, as "join" always.
	std::string Answer(std::string_view Button, const TJson &Its) override
	{
		const std::string Name = Button == "ok" ? LineOf(Its, "name") : std::string();
		if (std::string Problem = LengthProblem(Name, MostName); !Problem.empty()) return Problem;
		const int Index = NumberOf(Its, "channel", 0);
		if (!Name.empty()) {
			const TCreature *const Me = Creatures().GetCreature(PlayerState().GetID());
			if (Me != nullptr && CompareStrings(Me->Name, Name.c_str(), -1) == 0) Talk().SetStatusMessage("You cannot set up a private message channel with yourself.", false);
			else Communication().SendOpenPrivateConversation(Name.c_str());
		} else if ((Button == "ok" || Button == "join") && Index >= 1 && std::cmp_less_equal(Index, Ids.size())) {
			const int Id = Ids[static_cast<std::size_t>(Index) - 1];
			if (Id == CHANNEL_NEW_PRIVATE) Communication().SendOpenPrivateChannel();
			else if (Id == TALK_NPC_CHANNEL && UsesTalkModes860(Preferences().GetClientVersion())) Interaction().AddMessage(MESSAGE_OPEN_NPC_CHANNEL, 0, 0); // 8.60 opens it itself
			else Communication().SendJoinChannel(Id);
		}
		Close();
		return {};
	}

private:
	std::vector<int> Ids;
	TList Channels;
};

class TEditVipModel final : public TDialogModel {
public:
	explicit TEditVipModel(int ItsId) : TDialogModel("edit-vip"), Id(ItsId) {}
	TJson Values() override
	{
		const int Position = Creatures().GetBuddyPosition(Id);
		const bool IsThere = Position >= 0;
		const char *const Description = IsThere ? Creatures().GetBuddyListDescription(Position) : nullptr;
		return {TTable{
			{"title", Text("Change player in VIP list")}, {"most", Number(MostDescription)}, {"icons", Number(MostIcon)}, {"name", Text(IsThere ? Creatures().GetBuddyListName(Position) : "")},
			{"icon", Number(IsThere ? Creatures().GetBuddyListIcon(Position) : 0)}, {"description", Text(Description == nullptr ? "" : Description)}, {"notifies", Flag(IsThere && Creatures().GetBuddyListNotify(Position))}}};
	}
	std::string Answer(std::string_view Button, const TJson &Its) override
	{
		if (Button == "ok") {
			if (!HasText(Its, "description") || !HasNumber(Its, "icon") || !HasFlag(Its, "notifies")) return NoValues;
			const std::string Description = TextOf(Its, "description");
			if (std::string Problem = LengthProblem(Description, MostDescription); !Problem.empty()) return Problem;
			const int Icon = NumberOf(Its, "icon", 0);
			const int Kept = Icon >= 0 && Icon <= MostIcon ? Icon : 0;
			Creatures().EditBuddy(Id, Kept, Description.c_str(), FlagOf(Its, "notifies"));
			if (HasPackets1098(Preferences().GetClientVersion())) Communication().SendEditBuddy(static_cast<uint32>(Id), Description.c_str(), Kept, FlagOf(Its, "notifies"));
		}
		Close();
		return {};
	}

private:
	static constexpr int MostIcon = 10;
	int Id;
};

// A new mark at a place of the map, or one that is there: it is taken away and set again.
class TMarkModel final : public TDialogModel {
public:
	TMarkModel(const TCoordinate &ItsPlace, const TMark *ItsMark) : TDialogModel("mark"), Place(ItsPlace)
	{
		if (ItsMark != nullptr) Mark = *ItsMark;
	}
	TJson Values() override
	{
		return {TTable{{"title", Text("Edit Mark")}, {"most", Number(MostMark)}, {"text", Text(Mark.Text.Chars)}, {"icon", Number(Mark.Type)}, {"icons", Number(AutomapMarkTypes(Preferences().GetClientVersion()))}}};
	}
	std::string Answer(std::string_view Button, const TJson &Its) override
	{
		if (Button == "ok") {
			if (!HasText(Its, "text")) return NoValues;
			const std::string New = LineOf(Its, "text");
			if (std::string Problem = LengthProblem(New, MostMark); !Problem.empty()) return Problem;
			const int Icon = NumberOf(Its, "icon", Mark.Type);
			// A mark whose icon this version has no button for (8.60's in 7.72 and 8.00) keeps it.
			const int Type = Icon >= 0 && Icon < AutomapMarkTypes(Preferences().GetClientVersion()) ? Icon : Mark.Type;
			if (Mark.x != 0 && Mark.y != 0) {
				Map().DeleteAutomapMark(Mark, Place.z);
				Place.x = Mark.x;
				Place.y = Mark.y;
			}
			Map().AddAutomapMark(Place, New.c_str(), Type);
		}
		Close();
		return {};
	}

private:
	TCoordinate Place;
	TMark Mark;
};

} // namespace

TDialogModelOwner LetterModel(const int *ObjectData, const char *Author, const char *Text) { return std::make_unique<TLetterModel>(ObjectData, Author, Text); }

TDialogModelOwner EditListModel(int Type, std::uint32_t Identifier, const char *ItsText)
{
	return std::make_unique<TFieldsModel>("edit-list", TTable{{"title", Text("Edit List")}, {"text", Text(ItsText)}}, TFieldsModel::TField{"text", MostList, true},
		[=](const std::string &Its) { Communication().SendEditHouseText(Type, Identifier, Its.c_str()); });
}

TDialogModelOwner BugReportModel()
{
	return std::make_unique<TFieldsModel>("bug-report", TTable{{"title", Text("Reporting")}}, TFieldsModel::TField{"text", MostBugReport, true}, [](const std::string &Its) {
		if (!Its.empty()) Communication().SendBugReport(Its.c_str());
	});
}

// Only one request at a time: as long as it has its channel, the next is refused.
TDialogModelOwner RequestModel()
{
	if (Talk().GetTextBuffer(TALK_GAMEMASTER_ANSWER, nullptr, -1) != nullptr) {
		Talk().SetStatusMessage("You have already submitted a request. Please close the current request.", false);
		return nullptr;
	}
	return std::make_unique<TFieldsModel>("request", TTable{{"title", Text("Report Rule Violation")}}, TFieldsModel::TField{"text", MostRequest, false}, [](const std::string &Its) {
		if (Its.empty()) return;
		char *const Copy = new char[Its.size() + 1]; // NOLINT(cppcoreguidelines-owning-memory): the message's, whose handler deletes it
		std::memcpy(Copy, Its.c_str(), Its.size() + 1);
		Interaction().AddMessage(MESSAGE_REPORT_RULE_VIOLATION, reinterpret_cast<std::intptr_t>(Copy), 0);
	});
}

TDialogModelOwner InviteModel()
{
	return OneName("invite", "Invite player to private chat channel", [](const char *Name) { Communication().SendInviteToPrivateChannel(Name); });
}
TDialogModelOwner ExcludeModel()
{
	return OneName("exclude", "Exclude player from private chat channel", [](const char *Name) { Communication().SendExcludeFromPrivateChannel(Name); });
}
TDialogModelOwner AddVipModel()
{
	return OneName("add-vip", "Add to VIP list", [](const char *Name) { Communication().SendAddBuddy(Name); });
}
TDialogModelOwner EditVipModel(int CharacterId) { return std::make_unique<TEditVipModel>(CharacterId); }
TDialogModelOwner IgnoreListModel() { return std::make_unique<TIgnoreModel>(); }
TDialogModelOwner NewChannelModel(int Count, const int *Ids, const char (*Names)[30]) { return std::make_unique<TNewChannelModel>(Count, Ids, Names); } // NOLINT(modernize-avoid-c-arrays): Dialogs.h
TDialogModelOwner MarkModel(const TCoordinate &Place, const TMark *Mark) { return std::make_unique<TMarkModel>(Place, Mark); }

} // namespace patella

#include "Chats.h"

#include "BuildConfig.h"
#include "ChatSending.h"
#include "ClientVersion.h"
#include "Communication.h"
#include "Creatures.h"
#include "GUI.h"
#include "MainWindow.h"
#include "Objects.h"
#include "Preferences.h"
#include "ScreenWindow.h"
#include "Status.h"
#include "Talk.h"
#include "Utils.h"
#include "compat/crt71.h"
#include "platform/Platform.h"
#include "types/File.h"
#include "types/FixedString.h"

#include <algorithm>
#include <cstdint>
#include <format>
#include <iterator>
#include <ranges>
#include <utility>

namespace patella {

namespace {

// ChatSending.cpp's numbers, since it includes nothing of the client.
static_assert(TALK_NONE == 0 && TALK_SAY == 1 && TALK_WHISPER == 2 && TALK_YELL == 3 && TALK_PRIVATE_MESSAGE == 4 && TALK_CHANNEL_CALL == 5);
static_assert(TALK_GAMEMASTER_ANSWER == 7 && TALK_PLAYER_ANSWER == 8 && TALK_GAMEMASTER_BROADCAST == 9 && TALK_GAMEMASTER_CHANNELCALL == 10 && TALK_GAMEMASTER_MESSAGE == 11);
static_assert(TALK_ANONYMOUS_BROADCAST == 13 && TALK_ANONYMOUS_CHANNELCALL == 14 && TALK_ANONYMOUS_MESSAGE == 15 && TALK_NPC_TO == 27 && TALK_NPC_CHANNEL == 0xfffe);

constexpr int FlashActions = 10;
constexpr int QuietActions = 50; // the channels of the last session open in them

const char *const TextWaitForGamemaster = "Please wait patiently for a gamemaster to reply.";
const char *const TextRequestSubmitted = "You have already submitted a request. Please be patient.";
const char *const TextHelpChannelWelcome =
	"Welcome to the help channel! Feel free to ask questions concerning client controls, "
	"general game play, use of accounts and the official homepage. In-depth questions about "
	"the content of the game will not be answered. Experienced players will be glad to help "
	"you to the best of their knowledge. Keep in mind that this is not a chat channel for "
	"general conversations. Therefore please limit your statements to relevant questions and "
	"answers.";
const char *const TextReportRuleViolation = "Report Rule Violation";
const char *const TextWalking = "Walking with W, A, S and D. Press Enter to write.";

std::string KeyOf(TTalkBuffer &Buffer)
{
	if (Buffer.IsDefault()) return "default";
	if (Buffer.IsRuleViolationChannel()) return "violations";
	if (Buffer.IsRuleViolation()) return Buffer.GetReceiveTalkMode() == TALK_GAMEMASTER_ANSWER ? "request" : std::format("report-{}", Buffer.GetAddressee());
	if (Buffer.GetReceiveTalkMode() == TALK_MODS) return "mods";
	if (Buffer.GetChannelID() == TALK_NPC_CHANNEL) return "npcs";
	if (Buffer.GetChannelID() != -1) return std::format("channel-{}", Buffer.GetChannelID());
	return std::format("private-{}", Buffer.GetAddressee() == nullptr ? "" : Buffer.GetAddressee());
}

std::string Trimmed(const char *Text)
{
	std::string Result(Text);
	TrimString(Result.data(), Text);
	Result.resize(Result.find('\0') == std::string::npos ? Result.size() : Result.find('\0'));
	return Result;
}

const TCreature *Player() { return ::Creatures().GetCreature(::PlayerState().GetID()); }

// Leaves the channel on the server: the player's own request is cancelled, a gamemaster's open one closed. The player's own
// private channel is only left when the player closed its tab, and private ones only where the player may write.
void Leave(TTalkBuffer &Buffer)
{
	TCommunication &Server = ::Communication();
	const int Channel = Buffer.GetChannelID();
	if (Buffer.IsRuleViolation() && Buffer.GetReceiveTalkMode() == TALK_GAMEMASTER_ANSWER) {
		Server.SendCancelRuleViolation();
	} else if (Buffer.IsRuleViolation() && Buffer.GetReceiveTalkMode() == TALK_PLAYER_ANSWER && Buffer.CanWrite()) {
		Server.SendCloseRuleViolation(Buffer.GetAddressee());
	} else if (!Buffer.IsPrivateChannel()) {
		if (Channel == TALK_NPC_CHANNEL) Server.SendCloseNpcChannel();
		else if (Channel != -1) Server.SendLeaveChannel(Channel);
	} else if ((!Buffer.IsSelected() || Buffer.IsLocked()) && Buffer.CanWrite()) {
		Server.SendLeaveChannel(Channel);
	}
}

// A send may end the game, so the player is asked before.
class TSending final : public IChatSending {
public:
	bool HoldsAccountData(std::string_view Text) override { return ::Session().HoldsAccountData(std::string(Text).c_str()); }
	void WarnOfAccountData() override { ::Interaction().AddMessage(MESSAGE_ACCOUNT_DATA_WARNING, reinterpret_cast<std::intptr_t>("Account Data Warning"), 0); }
	std::string MaskLinks(std::string Text) override
	{
		if (HasLinkMasking(::Preferences().GetClientVersion())) ::Interaction().MaskLinks(Text.data());
		return Text;
	}
	std::string OwnName() override { return Own.Name.Chars; }
	bool IsSameName(std::string_view One, std::string_view Other) override { return CompareStrings(std::string(One).c_str(), std::string(Other).c_str(), -1) == 0; }
	bool HasOwnChannel() override { return ::Talk().HasOwnPrivateChannel(); }
	void Invite(std::string_view Name) override { ::Communication().SendInviteToPrivateChannel(std::string(Name).c_str()); }
	void Exclude(std::string_view Name) override { ::Communication().SendExcludeFromPrivateChannel(std::string(Name).c_str()); }
	void Status(std::string_view Text) override { ::Talk().SetStatusMessage(std::string(Text).c_str(), false); }
	void Talk(int Mode, std::string_view Text) override { ::Communication().SendTalk(Mode, std::string(Text).c_str()); }
	void TalkTo(int Mode, std::string_view Name, std::string_view Text) override { ::Communication().SendTalk(Mode, std::string(Name).c_str(), std::string(Text).c_str()); }
	void TalkIn(int Mode, int Channel, std::string_view Text) override { ::Communication().SendTalk(Mode, Channel, std::string(Text).c_str()); }
	void Note(std::string_view Text, int Mode, std::optional<std::string_view> Name, int Channel) override
	{
		const std::string To(Name.value_or(""));
		::Talk().AddChannelNotice(Own.Name, std::string(Text).c_str(), Mode, Name ? To.c_str() : nullptr, Channel);
	}

private:
	const TCreature Own = *Player();
};

} // namespace

bool TChats::TChat::IsFlashing() const { return IsUnread && FlashEnd != 0 && ::Interaction().GetActionNumber() <= FlashEnd; }

TChats::TChats() : InFront(::Talk().DefaultTextBuffer), SwitchTime(::Interaction().GetActionNumber() + QuietActions), NextVolume(TALK_SAY), Walks(::Preferences().GetWasdWalking()), WalksAgain(false)
{
	Append(::Talk().DefaultTextBuffer, "Default");
	int *Channels = nullptr;
	const int Count = ::Preferences().GetOpenChannels(&Channels);
	const std::vector<int> Stored(Channels, Channels + Count);
	if (Count > 0) delete[] Channels; // as GetOpenChannels allocates it
	for (const int Channel : Stored) ::Communication().SendJoinChannel(Channel);
}

// The NPCs' channel is the client's own, and a private one isn't there in the next session.
void TChats::End()
{
	::Preferences().ClearOpenChannels();
	for (const TChat &Its : Chats)
		if (const int Channel = Its.Buffer->GetChannelID(); Channel != -1 && Channel != TALK_NPC_CHANNEL && !Its.Buffer->IsPrivateChannel()) ::Preferences().AddOpenChannel(Channel);
	if (!::Preferences().GetClassicClient()) ::Preferences().SetWasdWalking(Walks || WalksAgain); // else the player's own value stays
	for (const TChat &Its : std::exchange(Chats, {})) {
		Leave(*Its.Buffer);
		::Talk().DeleteTextBuffer(Its.Buffer);
	}
}

// ---- Which there are ----

const TChats::TChat &TChats::Current() const { return *std::ranges::find(Chats, InFront, &TChat::Buffer); }

TChats::TChat *TChats::Get(std::string_view Key)
{
	const auto Its = std::ranges::find(Chats, Key, &TChat::Key);
	return Its == Chats.end() ? nullptr : &*Its;
}

TChats::TChat *TChats::Get(const TTalkBuffer *Buffer)
{
	const auto Its = std::ranges::find(Chats, Buffer, &TChat::Buffer);
	return Its == Chats.end() ? nullptr : &*Its;
}

const TChats::TChat *TChats::Find(std::string_view Key) const
{
	const auto Its = std::ranges::find(Chats, Key, &TChat::Key);
	return Its == Chats.end() ? nullptr : &*Its;
}

TTalkLine *TChats::FindLine(std::string_view Key, int Id) const
{
	const TChat *const Its = Find(Key);
	TTalkLine *Line = Its == nullptr ? nullptr : Its->Buffer->first;
	while (Line != nullptr && Line->Id != Id) Line = Line->Next;
	return Line;
}

void TChats::Look()
{
	for (TChat &Its : Chats) {
		if (Its.Buffer->TakeChanged()) {
			if (Its.Buffer->LastId != Its.SeenLines) Its.FlashEnd = ::Interaction().GetActionNumber() + FlashActions;
			Its.SeenLines = Its.Buffer->LastId;
			Its.IsUnread = Its.Buffer != InFront;
		}
		if (Its.Buffer->TakeClosed()) {
			Its.IsUnread = false;
			Its.FlashEnd = 0;
		}
	}
}

// It begins as read.
TChats::TChat &TChats::Append(TTalkBuffer *Buffer, const char *Title)
{
	Chats.push_back({KeyOf(*Buffer), Trimmed(Title), Buffer});
	(void)Buffer->TakeChanged();
	Chats.back().SeenLines = Buffer->LastId;
	Chats.back().Opening = ++LastOpening;
	return Chats.back();
}

void TChats::BringToFront(TChat &Chat)
{
	Look();
	if (TChat *const Before = Get(InFront)) Before->IsUnread = false;
	Chat.IsUnread = false;
	InFront = Chat.Buffer;
}

void TChats::Show(std::string_view Key)
{
	if (TChat *const Its = Get(Key)) BringToFront(*Its);
}

void TChats::ShowDefault() { Show("default"); }

void TChats::Move(std::string_view Key, int Place)
{
	const auto Its = std::ranges::find(Chats, Key, &TChat::Key);
	if (Its == Chats.end()) return;
	const auto To = Chats.begin() + std::clamp(Place, 0, static_cast<int>(Chats.size()) - 1);
	if (To < Its) std::rotate(To, Its, Its + 1);
	else std::rotate(Its, Its + 1, To + 1);
}

void TChats::Close(std::string_view Key)
{
	const auto Its = std::ranges::find(Chats, Key, &TChat::Key);
	if (Its == Chats.end() || Its->Buffer->IsDefault()) return;
	if (Its->Buffer == InFront) BringToFront(std::next(Its) != Chats.end() ? *std::next(Its) : *std::prev(Its)); // the first one is never closed
	TTalkBuffer *const Buffer = Its->Buffer;
	Buffer->SetLocked(true);
	Chats.erase(Its);
	Leave(*Buffer);
	::Talk().DeleteTextBuffer(Buffer);
}

void TChats::Clear(std::string_view Key)
{
	if (const TChat *const Its = Find(Key)) ::Talk().ClearTextBuffer(Its->Buffer);
}

bool TChats::Save(std::string_view Key) const
{
	const TChat *const Its = Find(Key);
	if (Its == nullptr) return false;
	TFixedString<1024> FileName;
	FileName.Format("{}.txt", Its->Title);
	TFile File;
	if (!platform::Platform().FileSystem.Open(File, FileName, TFile::TAccess::Append, TFile::TContent::Text)) return false;
	// ctime's text, the day as MSVC 7.1 writes it, of the 64-bit time; where there is none (before 1970), printf wrote "(null)"
	TCRT71TimeText Stamp;
	const char *const Saved = FormatCRT71Time(Stamp, platform::Platform().Clock.WallSeconds());
	File.Print("\nChannel saved at {}", Saved != nullptr ? Saved : "(null)");
	Its->Buffer->Write(File);
	File.Close();
	TFixedString<100> Message;
	if (UsesInterface800(::Preferences().GetClientVersion())) Message.Format("Channel appended to '{}'.", FileName); // 8.00's
	else Message.Format("Channel appended to {}", FileName);
	::Talk().SetStatusMessage(Message, false);
	return true;
}

// ---- New ones ----

TTalkBuffer *TChats::Open(int ReceiveMode, int SendMode, const char *Name, int Channel, const char *Title)
{
	TTalkBuffer *Buffer = ::Talk().CreateTextBuffer(ReceiveMode, SendMode, Name, Channel);
	if (Buffer == nullptr) Buffer = ::Talk().GetTextBuffer(ReceiveMode, Name, Channel);
	PATELLA_ASSERT(Buffer!=nullptr);
	Add(Buffer, Title);
	return Buffer;
}

void TChats::Add(TTalkBuffer *Buffer, const char *Title)
{
	PATELLA_ASSERT(Buffer!=nullptr);
	TChat *Its = Get(Buffer);
	if (Its == nullptr) {
		Its = &Append(Buffer, Title);
		// The help channel is the version's tutor channel, 8.60 writes its welcome as an event message (Tibia.exe 8.60 FUN_004282c0:
		// channel 9, mode 0x17). It is read.
		const int Version = ::Preferences().GetClientVersion();
		if (Buffer->GetChannelID() == TutorChannel(Version)) {
			::Talk().AddTextBufferLine(Buffer, 0, TextHelpChannelWelcome, UsesTalkModes860(Version) ? TALK_EVENT_STATUS_MESSAGE : TALK_ADMIN_MESSAGE, nullptr, 0);
			Buffer->Close();
		}
	}
	Buffer->SetWriteEnabled(true);
	if (::Interaction().GetActionNumber() >= SwitchTime) BringToFront(*Its);
}

// With a request open it is shown, and the player is told to wait.
void TChats::ReportRuleViolation(const char *Question)
{
	if (TTalkBuffer *const Request = ::Talk().GetTextBuffer(TALK_GAMEMASTER_ANSWER, nullptr, -1)) {
		if (TChat *const Its = Get(Request)) BringToFront(*Its);
		::Talk().SetStatusMessage(TextRequestSubmitted, false);
		return;
	}
	PATELLA_ASSERT(Question!=nullptr);
	PATELLA_ASSERT(*Question!=0);
	TTalkBuffer *const Request = Open(TALK_GAMEMASTER_ANSWER, TALK_PLAYER_ANSWER, nullptr, -1, TextReportRuleViolation);
	PATELLA_ASSERT_VALUES(Player(), ::PlayerState().GetID());
	::Talk().AddTextBufferLine(Request, 0, Question, TALK_PLAYER_ANSWER, Player()->Name, 0);
	::Talk().AddTextBufferLine(Request, 0, TextWaitForGamemaster, TALK_ADMIN_MESSAGE, nullptr, 0);
	Request->SetWriteEnabled(false); // first: a send may end the game, and with it the channels
	::Communication().SendTalk(TALK_GAMEMASTER_REQUEST, Question);
}

// A line of the mods, in a tab of their own that opens with the first line and never comes to the front by itself. Once the player
// has closed it, only an error opens it again in this game.
bool TChats::AddModsLine(const char *Text, bool IsError)
{
	TTalkBuffer *Buffer = ::Talk().GetTextBuffer(TALK_MODS, nullptr, -1);
	if (Buffer == nullptr) {
		if (HasModsTab && !IsError) return false;
		Buffer = ::Talk().CreateTextBuffer(TALK_MODS, TALK_MODS, nullptr, -1);
		PATELLA_ASSERT(Buffer!=nullptr);
		Buffer->Closed = false;
		Buffer->SendTalkMode = TALK_SAY; // what the player writes there
		Append(Buffer, "Mods");
		HasModsTab = true;
	}
	::Talk().AddTextBufferLine(Buffer, 0, Text, IsError ? TALK_ADMIN_MESSAGE : TALK_EVENT_STATUS_MESSAGE, nullptr, 0);
	return true;
}

// ---- Writing ----

std::optional<std::string> TChats::Send(const TChat &Chat, std::string_view Line)
{
	if (::Session().GetConnectionState() != CONNECTION_IN_GAME || Player() == nullptr) return std::string(Line);
	TTalkBuffer &Buffer = *Chat.Buffer;
	TChatTarget Where{.Mode = Buffer.CanWrite() ? Buffer.GetSendTalkMode() : int{TALK_NONE}, .Channel = Buffer.GetChannelID(), .HasVolume = Buffer.AcceptMessages(), .Name = {}};
	if (Buffer.GetAddressee() != nullptr) Where.Name = Buffer.GetAddressee();
	if (Where.HasVolume) Where.Channel = -1;
	const int Volume = Where.HasVolume ? std::exchange(NextVolume, int{TALK_SAY}) : int{TALK_SAY};
	TSending Client;
	TSentLine Its = SendChatLine(Client, Where, Line, Volume);
	if (Its.IsHeld) return std::nullopt;
	return std::move(Its.Rest);
}

std::optional<std::string> TChats::Return(std::string_view Key, std::string_view Line)
{
	if (Line.empty()) {
		Walk(true, false);
		if (Walks) ::Talk().SetStatusMessage(TextWalking, false); // not where it is forced to be off
		return std::string();
	}
	const TChat *const Its = Find(Key);
	if (Its == nullptr || !Its->Buffer->CanWrite()) return std::string(Line);
	const bool Again = WalksAgain;
	if (Again) Walk(true, false); // first: a send may end the game
	return Send(*Its, Line);
}

void TChats::Hold()
{
	if (WalksAgain) Walk(true, false);
	TSending().WarnOfAccountData();
}

// ---- The keys ----

std::optional<int> HotkeyNumber(int Key)
{
	const int Code = Key & KEY_CODE_MASK;
	if (!In(Code, KEY_F1, KEY_F12)) return std::nullopt;
	const int Number = Code - KEY_F1;
	if ((Key & KEY_SHIFT) != 0) return Number + 12;
	return (Key & KEY_CONTROL) != 0 ? Number + 24 : Number;
}

bool TChats::KeyPress(int Key)
{
	if (Key == KEY_RETURN && Walks) {
		OpenLine();
		return true;
	}
	const std::optional<int> Number = HotkeyNumber(Key);
	if (Number && Current().Buffer->CanWrite()) UseHotkey(*Number);
	return Number.has_value();
}

namespace {

// 8.00's object hotkey (Tibia.exe 8.00 FUN_00426c30): used at once, on the attacked creature (with crosshairs without one), on the
// player, or with crosshairs. False for a text.
bool UseHotkeyObject(int Number)
{
	if (!HasObjectHotkeys(::Preferences().GetClientVersion())) return false;
	int Type = 0, Data = 0, UseMode = 0;
	::Preferences().GetHotkeyObject(Number, &Type, &Data, &UseMode);
	if (Type == 0 || !::ObjectTypes().IsObjectType(Type)) return false; // none, or not in this Tibia.dat (Patella.ini's)
	UseObjectWithoutPlace(Type, Data, UseMode);
	return true;
}

void WriteLine(std::string_view Text)
{
	if (::GUI().MainWindow != nullptr && ::GUI().MainWindow->Screen != nullptr) ::GUI().MainWindow->Screen->WriteLine(Text);
}

} // namespace

// Its text takes the place of what the player was writing, also an empty one, as in the original.
void TChats::UseHotkey(int Number)
{
	if (UseHotkeyObject(Number)) return;
	bool IsSent = false;
	const std::string Text(std::string_view(::Preferences().GetHotkey(Number, &IsSent)).substr(0, MaxChatLine));
	WriteLine(IsSent ? "" : Text);
	if (!IsSent) {
		if (Walks) OpenLine();
		return;
	}
	if (WalksAgain) Walk(true, false);
	const std::optional<std::string> Rest = Send(Current(), Text);
	if (::GUI().MainWindow == nullptr || ::GUI().MainWindow->Chats.get() != this) return; // the send has ended the game
	if (!Rest) return;
	if (!Rest->empty()) WriteLine(*Rest);
	if (!Text.empty()) LastHotkey = {LastHotkey.Number + 1, Text};
}

void UseObjectWithoutPlace(int Type, int Data, int UseMode)
{
	if (!::ObjectTypes().GetObjectFlag(Type, MULTIUSE)) {
		::Communication().SendUseObject(POSITION_NOT_ON_MAP, 0, 0, Type, Data, 0);
		return;
	}
	if (UseMode == HOTKEY_USE_TARGET && ::Creatures().GetAttackID() != 0) {
		::Communication().SendUseObjectOnCreature(POSITION_NOT_ON_MAP, 0, 0, Type, Data, ::Creatures().GetAttackID());
		return;
	}
	if (UseMode == HOTKEY_USE_YOURSELF) {
		::Communication().SendUseObjectOnCreature(POSITION_NOT_ON_MAP, 0, 0, Type, Data, ::PlayerState().GetID());
		return;
	}
	TObject Obj;
	Obj.Type = Type;
	Obj.Data = Data;
	::Interaction().SetUseObject(Obj, 0, POSITION_NOT_ON_MAP, 0, 0); // index 0, as 8.00's
	::Interaction().AddMessage(MESSAGE_USE_WITH, 0, 0);
}

// ---- Walking with the letters ----

// Where a developer has fixed it (BuildConfig.h): always off, or always on but for one message at a time.
void TChats::Walk(bool Walking, bool Again)
{
	if constexpr (buildconfig::IsForced(buildconfig::OptionWasdWalking)) {
		if (!*buildconfig::OptionWasdWalking) Walking = Again = false;
		else if (!Walking && !Again) Walking = true;
	} else if (::Preferences().GetClassicClient()) {
		Walking = Again = false;
	}
	Walks = Walking;
	WalksAgain = Again && !Walking;
}

void TChats::SetWalking(bool Walking)
{
	Walk(Walking, false);
	if (Walks) ::Talk().SetStatusMessage(TextWalking, false);
}

void TChats::SetClassicClient(bool Is)
{
	if (Is == ::Preferences().GetClassicClient()) return;
	if (Is) ::Preferences().SetWasdWalking(Walks || WalksAgain);
	::Preferences().SetClassicClient(Is);
	Walk(::Preferences().GetWasdWalking(), false);
}

void TChats::OpenLine()
{
	if (Walks) Walk(false, true);
}

} // namespace patella

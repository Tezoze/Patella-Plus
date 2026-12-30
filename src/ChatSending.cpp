#include "ChatSending.h"

#include <algorithm>
#include <format>
#include <utility>

namespace patella {

namespace {

// The numbers of TALK_MODE; Chats.cpp compares them.
constexpr int None = 0, Say = 1, Whisper = 2, Yell = 3, Private = 4, ChannelCall = 5, GamemasterAnswer = 7, PlayerAnswer = 8, Broadcast = 9, GamemasterCall = 10, GamemasterMessage = 11,
			  AnonymousBroadcast = 13, AnonymousCall = 14, AnonymousMessage = 15, NpcTo = 27;
constexpr int NpcChannel = 0xfffe;
constexpr std::size_t MostOfName = 29; // in the field's next line

constexpr std::string_view Blanks = " \f\n\r\t\v";

struct TRead {
	int Mode = None;
	char Command = 0; // the letter after '#', in upper case
	std::string Name; // empty: none
	std::string Text; // empty: there is nothing to send
};

int ModeOf(char Command, int Other)
{
	switch (Command) {
	case 'A': return AnonymousBroadcast;
	case 'B': return Broadcast;
	case 'C': return GamemasterCall;
	case 'D': return AnonymousCall;
	case 'I':
	case 'X': return None;
	case 'S': return Say;
	case 'W': return Whisper;
	case 'Y': return Yell;
	default: return Other;
	}
}

// Its is what the line does without a command. The text keeps the blanks before it: what is looked at for the account's data has them.
void Read(std::string_view Line, TRead &Its)
{
	Line.remove_prefix((std::min)(Line.find_first_not_of(Blanks), Line.size()));
	if (Line.empty()) return;
	const char First = Line.front();
	if (First == '#') {
		const char Letter = Line.size() > 1 ? Line[1] : '\0';
		Its.Command = Letter >= 'a' && Letter <= 'z' ? static_cast<char>(Letter - 32) : Letter;
		Its.Mode = ModeOf(Its.Command, Its.Mode);
		Line.remove_prefix((std::min)(Line.find_first_of(Blanks, 1), Line.size()));
	} else if (First == '*' || First == '@' || First == '$') {
		const std::size_t End = Line.find(First, 1);
		Its.Name.clear();
		if (End == std::string_view::npos || End == 1) return;
		Its.Name = Line.substr(1, End - 1);
		Its.Mode = First == '*' ? Private : First == '@' ? GamemasterMessage
														 : AnonymousMessage;
		Line.remove_prefix(End + 1);
	}
	Its.Text = Line;
}

void Send(IChatSending &Client, const TRead &Its, int Channel)
{
	const std::string &Text = Its.Text;
	switch (Its.Mode) {
	case Say:
	case Whisper:
	case Yell:
	case Broadcast:
	case AnonymousBroadcast: Client.Talk(Its.Mode, Text); break;
	case Private:
	case GamemasterMessage:
	case AnonymousMessage:
		if (Its.Name.empty()) break;
		Client.Note(Text, Its.Mode, Its.Name, Channel);
		if (!Client.IsSameName(Its.Name, Client.OwnName())) Client.TalkTo(Its.Mode, Its.Name, Text);
		break;
	case ChannelCall:
	case GamemasterCall:
	case AnonymousCall: Client.TalkIn(Its.Mode, Channel, Text); break;
	case GamemasterAnswer:
		if (Its.Name.empty()) break;
		Client.TalkTo(GamemasterAnswer, Its.Name, Text);
		Client.Note(Text, PlayerAnswer, Its.Name, -1);
		break;
	case PlayerAnswer:
		Client.Talk(PlayerAnswer, Text);
		Client.Note(Text, GamemasterAnswer, "", -1);
		break;
	case NpcTo:
		Client.Note(Text, NpcTo, std::nullopt, Channel);
		Client.Talk(NpcTo, Text);
		break;
	default: break;
	}
}

} // namespace

TSentLine SendChatLine(IChatSending &Client, const TChatTarget &Where, std::string_view Line, int Volume)
{
	std::string Whole(Line.substr(0, Line.find('\0')).substr(0, MaxChatLine));
	std::ranges::replace_if(Whole, [](char Letter) { return static_cast<unsigned char>(Letter) < ' '; }, ' '); // the field takes none
	TRead Its;
	Its.Mode = !Where.HasVolume ? Where.Mode : Volume == Whisper || Volume == Yell ? Volume
																				   : Say;
	Its.Name = Where.Name;
	// All of it, also the name of the one who is to get it: more than the original looked at.
	if (Client.HoldsAccountData(Whole)) {
		Client.WarnOfAccountData();
		return {.Rest = {}, .IsHeld = true};
	}
	Read(Whole, Its);
	if (!Its.Text.empty()) {
		Its.Text = Client.MaskLinks(std::move(Its.Text));
		Its.Text.erase(0, Its.Text.find_first_not_of(Blanks));
	}
	if ((Where.Channel == -1 || Where.Channel == NpcChannel) && (Its.Mode == GamemasterCall || Its.Mode == AnonymousCall)) {
		Client.Status("This is not a chat channel.");
		return {};
	}
	if (!Its.Text.empty()) {
		if (Its.Command == 'I' && Client.HasOwnChannel()) Client.Invite(Its.Text);
		if (Its.Command == 'X' && Client.HasOwnChannel()) Client.Exclude(Its.Text);
		Send(Client, Its, Where.Channel);
	}
	if (Its.Mode != Private || Its.Name.empty() || Client.IsSameName(Where.Name, Its.Name)) return {};
	return {.Rest = std::format("*{}* ", std::string_view(Its.Name).substr(0, MostOfName))};
}

} // namespace patella

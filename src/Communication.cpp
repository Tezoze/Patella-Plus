// Communication.cpp: the client-to-server packets (Send*) and the handlers of the server's packets (Receive*), which
// ReceivePackets in Control.cpp dispatches.
//
// Three functions catch errors: SendLogin and SendGameLogin the encryption's failure (TRSA's const char *), and
// ReceiveMoveCreature an error while listing the fields of its cylinder loop, which goes into the message. Any other
// exception passes to the caller.

#include "Communication.h"
#include "BuildConfig.h"
#include "Help.h"
#include "Inventory.h"
#include "Creatures.h"
#include "Map.h"
#include "MapState.h"
#include "Network.h"
#include "Objects.h"
#include "Utils.h"
#include "TRSA.h"
#include "Preferences.h"
#include "ClientVersion.h"
#include "Status.h"
#include "Talk.h"
#include "common.h"
#include "log/Log.h"
#include "mods/Mods.h"
#include "platform/Platform.h"
#include "compat/span.h"
#include "platform/SystemInformation.h"
#include "types/FixedString.h"
#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <format>
#include <memory>
#include <ostream>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

// The texts of the user interface that this file shows. The numbers are their places in the original's table of
// texts, a header every file included.
const char *TextRequestClosed = "Your request has been closed.";                                                    // 126
const char *TextChannelClosed = "The channel has been closed. You need to re-join the channel if you get invited."; // 127

} // namespace

// The data is TCommunication's (Communication.h).

namespace {

// The login server's request to update the client: the patch packets end the login with this text in the login error
// dialog.
constexpr std::string_view TextUpdateRefused = "This server wants to update the client";

// Patella-Plus: a talk mode of the packets (0xaa and 0xb4 received, 0x96 sent) as Talk.h numbers it, -1 for one the
// version does not know. 7.72's and 8.00's numbers are Talk.h's; 8.60 has 4 (the player to the NPCs), 5 (an NPC) and
// 8 (a channel line without a name) new, so its private message and channel call are 6 and 7 and every later mode is
// three higher (Tibia.exe 8.60 FUN_00412480, FUN_00413a80; rea-out/notes/860-receive.md).
int ReceivedTalkMode(int Mode)
{
	if (patella::UsesTalkModes1098(Preferences().GetClientVersion())) {
		// 10.98's table (Tibia.exe 10.98 0x5f44b8). The caller treats 6, 33 to 35 (a channel's) and 23 to 29 and 43 (with numbers).
		switch (Mode) {
		case 1:
		case 9: return TALK_SAY; // 9: what the player said to an NPC
		case 2: return TALK_WHISPER;
		case 3: return TALK_YELL;
		case 4: return TALK_PRIVATE_MESSAGE;
		case 7: return TALK_CHANNEL_CALL;
		case 8: return TALK_ORANGE_CHANNELCALL;
		case 10:
		case 11: return TALK_NPC_FROM;
		case 13: return TALK_GAMEMASTER_BROADCAST;
		case 14: return TALK_GAMEMASTER_CHANNELCALL;
		case 15: return TALK_GAMEMASTER_MESSAGE;
		case 17: return TALK_EVENT_STATUS_MESSAGE;
		case 18:
		case 20: return TALK_ADMIN_MESSAGE;
		case 19:
		case 38:
		case 41: return TALK_EVENT_MESSAGE;
		case 21: return TALK_STATUS_ONLY_MESSAGE;
		case 23:
		case 24:
		case 25:
		case 26:
		case 27:
		case 28:
		case 29:
		case 30:
		case 43: return TALK_STATUS_MESSAGE;
		case 6:
		case 22:
		case 31:
		case 32:
		case 33:
		case 34:
		case 35:
		case 39: return TALK_INFO_MESSAGE;
		case 36: return TALK_ANIMAL_LOW;
		case 37: return TALK_ANIMAL_LOUD;
		case 42: return TALK_NONE;
		default: return -1;
		}
	}
	if (!patella::UsesTalkModes860(Preferences().GetClientVersion()))
		return Mode < TALK_NPC_TO ? Mode : -1;
	switch (Mode) {
	case 4: return TALK_NPC_TO;
	case 5: return TALK_NPC_FROM;
	case 6: return TALK_PRIVATE_MESSAGE;
	case 7: return TALK_CHANNEL_CALL;
	case 8: return TALK_CHANNEL_MESSAGE;
	default: break;
	}
	if (Mode < 4)
		return Mode;
	return Mode < 30 ? Mode - 3 : -1;
}

// Patella-Plus: the mode byte the server gets for a talk mode (Tibia.exe 8.60 FUN_004073f0, FUN_004077a0,
// FUN_00407c50: TALK_TO_NPC 4, TALK_PRIVATE_MESSAGE 6, TALK_CHANNEL_CALL 7, TALK_GAMEMASTER_REQUEST 9, ...).
int SentTalkMode(int Mode)
{
	if (patella::UsesTalkModes1098(Preferences().GetClientVersion())) {
		switch (Mode) {
		case TALK_PRIVATE_MESSAGE: return 5;
		case TALK_CHANNEL_CALL: return 7;
		case TALK_NPC_TO: return 12;
		case TALK_GAMEMASTER_BROADCAST:
		case TALK_ANONYMOUS_BROADCAST: return 13;
		case TALK_GAMEMASTER_CHANNELCALL:
		case TALK_ANONYMOUS_CHANNELCALL: return 14;
		case TALK_GAMEMASTER_MESSAGE:
		case TALK_ANONYMOUS_MESSAGE:
		case TALK_GAMEMASTER_ANSWER: return 16;
		default: return Mode <= TALK_YELL ? Mode : TALK_SAY;
		}
	}
	if (!patella::UsesTalkModes860(Preferences().GetClientVersion()))
		return Mode;
	switch (Mode) {
	case TALK_NPC_TO: return 4;
	case TALK_NPC_FROM: return 5;
	case TALK_PRIVATE_MESSAGE: return 6;
	case TALK_CHANNEL_CALL: return 7;
	case TALK_CHANNEL_MESSAGE: return 8;
	default: return Mode < TALK_PRIVATE_MESSAGE ? Mode : Mode + 3;
	}
}

} // namespace

patella::TCommunication::TCommunication(TNetwork &NetworkRef, TMapState &MapState, TLoginSignatures &SignaturesRef)
	: Network(NetworkRef), ObjectTypes(MapState.ObjectTypes), Map(MapState.Map), Creatures(MapState.Creatures),
	  PlayerState(MapState.PlayerState), Inventory(MapState.Inventory), Signatures(SignaturesRef)
{
}

// Called by InitControl. The original cleared the patch transfer's buffer; with the patcher removed there is nothing
// left to set up.
void patella::TCommunication::Init()
{
}

namespace {
// Raw RSA, no padding: the protocol's block is the plain text (a zero byte, the XTEA key, the login data, rand()'s filler)
// raised to 65537 modulo the key, as the server expects. Server: "login" or "game", for the error's text.
void EncryptLoginBlock(std::array<uint8, 128> &Data, const char *Server)
{
	const auto Bytes = [&Data] {
		std::string Text;
		for (int i = 0; i < 128; i++) {
			if (i % 16 == 0)
				Text += '\n';
			Text += std::format("{:03} ", static_cast<unsigned>(Data[i]));
		}
		return Text;
	};
	try {
		TRSA RSA;
		RSA.SetPublicKey(Preferences().GetRsaModulus());
		RSA.Encrypt(Data);
	} catch (const char *Error) {
		const std::string Text = std::format("Asymmetric encryption for {} server failed{}\n", Server, Bytes());
		throw TMYEXCEPTION(Text.c_str(), "", 0, "", 0, Error);
	} catch (...) {
		const std::string Text = std::format("Asymmetric encryption for {} server failed with unknown exception{}", Server, Bytes());
		TERROR(Text.c_str());
	}
}

// Patella-Plus: 10.98 sends its number a second time, as a quad.
void SendVersion(patella::TNetwork &Network)
{
	const int Version = patella::ProtocolVersion(Preferences().GetClientVersion());
	Network.SendWord(static_cast<uint16>(Version));
	if (patella::HasSessionKey(Version))
		Network.SendQuad(static_cast<uint32>(Version));
}
} // namespace

void patella::TCommunication::SendLogin(uint32 AccountID, const char *Password)
{
	PATELLA_ASSERT(Password!=nullptr);
	std::array<uint8, 16> Key;
	for (int i = 0; i < 16; i++)
		Key[i] = (uint8)rand();
	Network.SetSymmetricKey(Key.data());
	std::array<uint8, 128> Data;
	for (int i = 0; i < 128; i++)
		Data[i] = (uint8)rand();
	TWriteBuffer Buffer(Data);
	Buffer.PutByte(0);
	Buffer.PutBytes(Key);
	if (patella::HasAccountNames(Preferences().GetClientVersion())) {
		// Patella-Plus: 8.60's block (Tibia.exe 8.60 FUN_00415c70): the account's name, the password, then the system's
		// information (platform/SystemInformation.h) if its 47 bytes fit, else 0xff.
		Buffer.PutString(Session.GetAccountName());
		Buffer.PutString(Password);
		const std::array<uint8, patella::platform::SYSTEM_INFORMATION_SIZE> &Information =
			patella::platform::SystemInformation();
		if (Buffer.Position + static_cast<int>(Information.size()) <= static_cast<int>(Data.size()))
			Buffer.PutBytes(Information);
		else
			Buffer.PutByte(0xff);
	} else {
		Buffer.PutQuad(AccountID);
		Buffer.PutString(Password);
	}
	EncryptLoginBlock(Data, "login");
	Network.BeginCommand(LOGIN_SEND_LOGIN);
	Network.SendWord(CLIENT_OS_WINDOWS);
	SendVersion(Network); // Patella-Plus: the login dialog's
	Network.SendQuad(ObjectTypes.DatSignature);
	Network.SendQuad(Signatures.SpriteSignature());
	Network.SendQuad(Signatures.PictureSignature());
	const bool Keyed = patella::HasSessionKey(Preferences().GetClientVersion());
	if (Keyed)
		Network.SendByte(0); // no preview of a coming version
	Network.SendBytes(Data);
	if (Keyed) {
		// Patella-Plus: 10.98's second half: two flags and the graphics card's names (none are told), then a second block with the
		// authenticator's token, whether to stay logged in, and two numbers.
		Network.SendByte(1);
		Network.SendByte(1);
		Network.SendString("");
		Network.SendString("");
		for (uint8 &Byte : Data)
			Byte = static_cast<uint8>(rand());
		TWriteBuffer Second(Data);
		Second.PutByte(0);
		Second.PutString("");
		Second.PutByte(0);
		Second.PutQuad(0);
		Second.PutQuad(0);
		EncryptLoginBlock(Data, "login");
		Network.SendBytes(Data);
	}
	Network.SendCommand(false);
}

// Patella-Plus: Timestamp and Random are 8.60's challenge (ReceiveChallenge), which its block ends with.
void patella::TCommunication::SendGameLogin(uint32 AccountID, const char *Name, const char *Password, uint32 Timestamp,
	uint8 Random)
{
	PATELLA_ASSERT(Name!=nullptr);
	PATELLA_ASSERT(Password!=nullptr);
	std::array<uint8, 16> Key;
	for (int i = 0; i < 16; i++)
		Key[i] = (uint8)rand();
	Network.SetSymmetricKey(Key.data());
	std::array<uint8, 128> Data;
	for (int i = 0; i < 128; i++)
		Data[i] = (uint8)rand();
	TWriteBuffer Buffer(Data);
	Buffer.PutByte(0);
	Buffer.PutBytes(Key);
	Buffer.PutByte(Session.IsGamemaster() != 0);
	const bool Keyed = patella::HasSessionKey(Preferences().GetClientVersion());
	if (Keyed) {
		// Patella-Plus: 10.98's: what the login server gave instead of the account and the password.
		// One too long for the block is cut, so that the server refuses it with its own text.
		constexpr std::size_t KeyAndName = 128 - 1 - 16 - 1 - 2 - 2 - 4 - 1;
		Buffer.PutString(Session.GetSessionKey().substr(0, KeyAndName - strlen(Name)).c_str());
		Buffer.PutString(Name);
		Buffer.PutQuad(Timestamp);
		Buffer.PutByte(Random);
	} else if (patella::HasAccountNames(Preferences().GetClientVersion())) {
		// Patella-Plus: 8.60's block (Tibia.exe 8.60 FUN_004162d0): the account's name, the character's, the password and
		// the server's challenge.
		Buffer.PutString(Session.GetAccountName());
		Buffer.PutString(Name);
		Buffer.PutString(Password);
		Buffer.PutQuad(Timestamp);
		Buffer.PutByte(Random);
	} else {
		Buffer.PutQuad(AccountID);
		Buffer.PutString(Name);
		Buffer.PutString(Password);
	}
	EncryptLoginBlock(Data, "game");
	Network.BeginCommand(GAME_SEND_LOGIN);
	Network.SendWord(CLIENT_OS_WINDOWS);
	SendVersion(Network); // Patella-Plus: the login dialog's
	if (Keyed) {
		Network.SendWord(static_cast<uint16>(ObjectTypes.DatSignature & 0xffff));
		Network.SendByte(0); // no preview
	}
	Network.SendBytes(Data);
	Network.SendCommand(false);
}

void patella::TCommunication::SendLogout()
{
	Network.BeginCommand(GAME_SEND_LOGOUT);
	Network.SendCommand(true);
}

void patella::TCommunication::SendPing()
{
	Network.BeginCommand(GAME_SEND_PING);
	Network.SendCommand(true);
}

// Patella-Plus: ServerPing.h's question. A server that does not know it may end the connection.
void patella::TCommunication::SendServerPing()
{
	Network.BeginCommand(GAME_SEND_SERVER_PING);
	Network.SendCommand(true);
}

void patella::TCommunication::SendEnterWorld()
{
	Network.BeginCommand(GAME_SEND_ENTER_WORLD);
	Network.SendCommand(true);
}

void patella::TCommunication::PrepareMovement()
{
	// Patella-Plus: not with a chase mode a developer fixed (BuildConfig.h), which would only send the same modes again.
	if (Preferences().GetAutoChaseOff() && !patella::buildconfig::IsForced(patella::buildconfig::OptionChaseMode)) {
		if (Creatures.GetAttackID() != 0) {
			if (Preferences().GetChaseMode() != CHASE_STAND) {
				Preferences().SetChaseMode(CHASE_STAND);
				SendFightModes();
			}
		}
	}
	if (Creatures.GetFollowID() != 0) {
		Creatures.SetFollowID(0);
		SendFollow(0);
	}
}

// An invalid single-step direction still sends the existing command buffer.
void patella::TCommunication::SendWalk()
{
	PrepareMovement();
	const int Steps = PlayerState.GetNumberOfSteps();
	PATELLA_ASSERT_VALUES(Steps>0, Steps);
	if (patella::log::Enabled(patella::log::TLevel::Debug)) { // Patella-Plus: the desync trace
		int x, y, z;
		PlayerState.GetPosition(&x, &y, &z);
		std::string StepList;
		for (int i = 0; i < Steps; i++)
			StepList += std::format(" {}", PlayerState.GetStep(i));
		patella::log::Debug("walk from [{},{},{}], steps:{}", x, y, z, StepList);
	}
	if (Steps == 1) {
		switch (PlayerState.GetStep(0)) {
		case STEP_EAST: Network.BeginCommand(GAME_SEND_WALK_EAST); break;
		case STEP_NORTHEAST: Network.BeginCommand(GAME_SEND_WALK_NORTH_EAST); break;
		case STEP_NORTH: Network.BeginCommand(GAME_SEND_WALK_NORTH); break;
		case STEP_NORTHWEST: Network.BeginCommand(GAME_SEND_WALK_NORTH_WEST); break;
		case STEP_WEST: Network.BeginCommand(GAME_SEND_WALK_WEST); break;
		case STEP_SOUTHWEST: Network.BeginCommand(GAME_SEND_WALK_SOUTH_WEST); break;
		case STEP_SOUTH: Network.BeginCommand(GAME_SEND_WALK_SOUTH); break;
		case STEP_SOUTHEAST: Network.BeginCommand(GAME_SEND_WALK_SOUTH_EAST); break;
		default: break; // another step sends nothing, as without it (bugprone-switch-missing-default-case)
		}
	} else {
		Network.BeginCommand(GAME_SEND_WALK);
		Network.SendByte(Steps);
		for (int i = 0; i < Steps; i++)
			Network.SendByte(PlayerState.GetStep(i));
	}
	Network.SendCommand(true);
}

// The server ends the walk it carries out for the player: the steps of the last SendWalk that it has not taken yet.
// Sent when a new destination is set while those steps are still being walked (TPlayerState::SetDestination's
// result 2).
void patella::TCommunication::SendStopWalk()
{
	PrepareMovement();
	Network.BeginCommand(GAME_SEND_STOP_WALK);
	Network.SendCommand(true);
}

void patella::TCommunication::SendTurnNorth()
{
	Network.BeginCommand(GAME_SEND_TURN_NORTH);
	Network.SendCommand(true);
}

void patella::TCommunication::SendTurnEast()
{
	Network.BeginCommand(GAME_SEND_TURN_EAST);
	Network.SendCommand(true);
}

void patella::TCommunication::SendTurnSouth()
{
	Network.BeginCommand(GAME_SEND_TURN_SOUTH);
	Network.SendCommand(true);
}

void patella::TCommunication::SendTurnWest()
{
	Network.BeginCommand(GAME_SEND_TURN_WEST);
	Network.SendCommand(true);
}

void patella::TCommunication::SendMoveObject(int x, int y, int z, int ObjectType, int Position, int DestinationX, int DestinationY, int DestinationZ, int Count)
{
	if (ObjectTypes.GetObjectFlag(ObjectType, 13)) {
		Talk().SetStatusMessage("You cannot move this object.", false);
		return;
	}
	if (x != POSITION_NOT_ON_MAP)
		PlayerState.ClearSteps();
	Network.BeginCommand(GAME_SEND_MOVE_OBJECT);
	Network.SendWord(x);
	Network.SendWord(y);
	Network.SendByte(z);
	Network.SendWord(ObjectType);
	Network.SendByte(Position);
	Network.SendWord(DestinationX);
	Network.SendWord(DestinationY);
	Network.SendByte(DestinationZ);
	Network.SendByte(Count);
	Network.SendCommand(true);
}

void patella::TCommunication::SendRequestTrade(int x, int y, int z, int ObjectType, int Position, uint32 CreatureID)
{
	PlayerState.ClearSteps();
	Network.BeginCommand(GAME_SEND_REQUEST_TRADE);
	Network.SendWord(x);
	Network.SendWord(y);
	Network.SendByte(z);
	Network.SendWord(ObjectType);
	Network.SendByte(Position);
	Network.SendQuad(CreatureID);
	Network.SendCommand(true);
}

void patella::TCommunication::SendInspectTrade(int Side, int Position)
{
	Network.BeginCommand(GAME_SEND_INSPECT_TRADE);
	Network.SendByte(Side);
	Network.SendByte(Position);
	Network.SendCommand(true);
}

void patella::TCommunication::SendAcceptTrade()
{
	Network.BeginCommand(GAME_SEND_ACCEPT_TRADE);
	Network.SendCommand(true);
}

void patella::TCommunication::SendRejectTrade()
{
	Network.BeginCommand(GAME_SEND_REJECT_TRADE);
	Network.SendCommand(true);
}

void patella::TCommunication::SendUseObject(int x, int y, int z, int ObjectType, int Position, int Container)
{
	if (x != POSITION_NOT_ON_MAP)
		PlayerState.ClearSteps();
	Network.BeginCommand(GAME_SEND_USE_OBJECT);
	Network.SendWord(x);
	Network.SendWord(y);
	Network.SendByte(z);
	Network.SendWord(ObjectType);
	Network.SendByte(Position);
	Network.SendByte(Container);
	Network.SendCommand(true);
}

void patella::TCommunication::SendUseObjectWith(int x1, int y1, int z1, int ObjectType1, int Position1, int x2, int y2, int z2, int ObjectType2, int Position2)
{
	if (x1 != POSITION_NOT_ON_MAP || x2 != POSITION_NOT_ON_MAP)
		PlayerState.ClearSteps();
	Network.BeginCommand(GAME_SEND_USE_OBJECT_WITH);
	Network.SendWord(x1);
	Network.SendWord(y1);
	Network.SendByte(z1);
	Network.SendWord(ObjectType1);
	Network.SendByte(Position1);
	Network.SendWord(x2);
	Network.SendWord(y2);
	Network.SendByte(z2);
	Network.SendWord(ObjectType2);
	Network.SendByte(Position2);
	Network.SendCommand(true);
}

void patella::TCommunication::SendUseObjectOnCreature(int x, int y, int z, int ObjectType, int Position, uint32 CreatureID)
{
	PlayerState.ClearSteps();
	Network.BeginCommand(GAME_SEND_USE_OBJECT_ON_CREATURE);
	Network.SendWord(x);
	Network.SendWord(y);
	Network.SendByte(z);
	Network.SendWord(ObjectType);
	Network.SendByte(Position);
	Network.SendQuad(CreatureID);
	Network.SendCommand(true);
}

void patella::TCommunication::SendRotateObject(int x, int y, int z, int ObjectType, int Position)
{
	Network.BeginCommand(GAME_SEND_ROTATE_OBJECT);
	Network.SendWord(x);
	Network.SendWord(y);
	Network.SendByte(z);
	Network.SendWord(ObjectType);
	Network.SendByte(Position);
	Network.SendCommand(true);
}

void patella::TCommunication::SendCloseContainer(int Container)
{
	Network.BeginCommand(GAME_SEND_CLOSE_CONTAINER);
	Network.SendByte(Container);
	Network.SendCommand(true);
}

void patella::TCommunication::SendContainerUp(int Container)
{
	Network.BeginCommand(GAME_SEND_CONTAINER_UP);
	Network.SendByte(Container);
	Network.SendCommand(true);
}

void patella::TCommunication::SendEditText(uint32 ObjectNumber, const char *Text)
{
	Network.BeginCommand(GAME_SEND_EDIT_TEXT);
	Network.SendQuad(ObjectNumber);
	Network.SendString(Text);
	Network.SendCommand(true);
}

void patella::TCommunication::SendEditHouseText(int Type, uint32 Identifier, const char *Text)
{
	Network.BeginCommand(GAME_SEND_EDIT_HOUSE_TEXT);
	Network.SendByte(Type);
	Network.SendQuad(Identifier);
	Network.SendString(Text);
	Network.SendCommand(true);
}

void patella::TCommunication::SendLook(int x, int y, int z, int ObjectType, int Position)
{
	Network.BeginCommand(GAME_SEND_LOOK);
	Network.SendWord(x);
	Network.SendWord(y);
	Network.SendByte(z);
	Network.SendWord(ObjectType);
	Network.SendByte(Position);
	Network.SendCommand(true);
}

// Patella-Plus: the modes are Talk.h's, the packet gets the version's numbers (SentTalkMode); 8.60's TALK_NPC_TO is
// sent here too.
void patella::TCommunication::SendTalk(int Mode, const char *Text)
{
	PATELLA_ASSERT_VALUES(Mode==TALK_SAY || Mode==TALK_WHISPER || Mode==TALK_YELL || Mode==TALK_GAMEMASTER_REQUEST || Mode==TALK_PLAYER_ANSWER || Mode==TALK_GAMEMASTER_BROADCAST || Mode==TALK_ANONYMOUS_BROADCAST || Mode==TALK_NPC_TO, Mode);
	PATELLA_ASSERT(Text!=nullptr);
	Network.BeginCommand(GAME_SEND_TALK);
	Network.SendByte(SentTalkMode(Mode));
	Network.SendString(Text);
	Network.SendCommand(true);
}

void patella::TCommunication::SendTalk(int Mode, const char *Addressee, const char *Text)
{
	PATELLA_ASSERT_VALUES(Mode==TALK_PRIVATE_MESSAGE || Mode==TALK_GAMEMASTER_ANSWER || Mode==TALK_GAMEMASTER_MESSAGE || Mode==TALK_ANONYMOUS_MESSAGE, Mode);
	PATELLA_ASSERT(Addressee!=nullptr);
	PATELLA_ASSERT(Text!=nullptr);
	Network.BeginCommand(GAME_SEND_TALK);
	Network.SendByte(SentTalkMode(Mode));
	Network.SendString(Addressee);
	Network.SendString(Text);
	Network.SendCommand(true);
}

void patella::TCommunication::SendTalk(int Mode, int ChannelID, const char *Text)
{
	PATELLA_ASSERT_VALUES(Mode==TALK_CHANNEL_CALL || Mode==TALK_GAMEMASTER_CHANNELCALL || Mode==TALK_ANONYMOUS_CHANNELCALL, Mode);
	PATELLA_ASSERT(Text!=nullptr);
	Network.BeginCommand(GAME_SEND_TALK);
	Network.SendByte(SentTalkMode(Mode));
	Network.SendWord(ChannelID);
	Network.SendString(Text);
	Network.SendCommand(true);
}

void patella::TCommunication::SendRequestChannels()
{
	Network.BeginCommand(GAME_SEND_REQUEST_CHANNELS);
	Network.SendCommand(true);
}

void patella::TCommunication::SendJoinChannel(int ChannelID)
{
	Network.BeginCommand(GAME_SEND_JOIN_CHANNEL);
	Network.SendWord(ChannelID);
	Network.SendCommand(true);
}

void patella::TCommunication::SendLeaveChannel(int ChannelID)
{
	Network.BeginCommand(GAME_SEND_LEAVE_CHANNEL);
	Network.SendWord(ChannelID);
	Network.SendCommand(true);
}

void patella::TCommunication::SendOpenPrivateConversation(const char *Name)
{
	Network.BeginCommand(GAME_SEND_OPEN_PRIVATE_CONVERSATION);
	Network.SendString(Name);
	Network.SendCommand(true);
}

void patella::TCommunication::SendProcessRuleViolation(const char *Name)
{
	Network.BeginCommand(GAME_SEND_PROCESS_RULE_VIOLATION);
	Network.SendString(Name);
	Network.SendCommand(true);
}

void patella::TCommunication::SendCloseRuleViolation(const char *Name)
{
	Network.BeginCommand(GAME_SEND_CLOSE_RULE_VIOLATION);
	Network.SendString(Name);
	Network.SendCommand(true);
}

void patella::TCommunication::SendCancelRuleViolation()
{
	Network.BeginCommand(GAME_SEND_CANCEL_RULE_VIOLATION);
	Network.SendCommand(true);
}

void patella::TCommunication::SendFightModes()
{
	Network.BeginCommand(GAME_SEND_FIGHT_MODES);
	Network.SendByte(Preferences().GetAttackMode());
	Network.SendByte(Preferences().GetChaseMode());
	Network.SendByte(Preferences().GetSecureMode());
	if (patella::HasPvpMode(Preferences().GetClientVersion()))
		Network.SendByte(PvpMode); // Patella-Plus
	Network.SendCommand(true);
}

void patella::TCommunication::SendAttack(uint32 CreatureID)
{
	if (CreatureID != 0)
		PlayerState.ClearSteps();
	Network.BeginCommand(GAME_SEND_ATTACK);
	Network.SendQuad(CreatureID);
	if (patella::HasAttackSequence(Preferences().GetClientVersion()))
		Network.SendQuad(++AttackSequence); // Patella-Plus: 8.60's sequence number (Tibia.exe 8.60 FUN_00408f20)
	Network.SendCommand(true);
}

void patella::TCommunication::SendFollow(uint32 CreatureID)
{
	if (CreatureID != 0)
		PlayerState.ClearSteps();
	Network.BeginCommand(GAME_SEND_FOLLOW);
	Network.SendQuad(CreatureID);
	if (patella::HasAttackSequence(Preferences().GetClientVersion()))
		Network.SendQuad(++AttackSequence); // Patella-Plus: 8.60's sequence number (Tibia.exe 8.60 FUN_004090f0)
	Network.SendCommand(true);
}

void patella::TCommunication::SendOpenPrivateChannel()
{
	Network.BeginCommand(GAME_SEND_OPEN_PRIVATE_CHANNEL);
	Network.SendCommand(true);
}

void patella::TCommunication::SendInviteToPrivateChannel(const char *Name)
{
	Network.BeginCommand(GAME_SEND_INVITE_TO_PRIVATE_CHANNEL);
	Network.SendString(Name);
	if (patella::UsesTalkModes1098(Preferences().GetClientVersion()))
		Network.SendWord(static_cast<uint16>(OwnChannel)); // Patella-Plus: 10.98's players may have several
	Network.SendCommand(true);
}

void patella::TCommunication::SendExcludeFromPrivateChannel(const char *Name)
{
	Network.BeginCommand(GAME_SEND_EXCLUDE_FROM_PRIVATE_CHANNEL);
	Network.SendString(Name);
	if (patella::UsesTalkModes1098(Preferences().GetClientVersion()))
		Network.SendWord(static_cast<uint16>(OwnChannel)); // Patella-Plus: 10.98's players may have several
	Network.SendCommand(true);
}

void patella::TCommunication::SendInviteToParty(uint32 CharacterID)
{
	Network.BeginCommand(GAME_SEND_INVITE_TO_PARTY);
	Network.SendQuad(CharacterID);
	Network.SendCommand(true);
}

void patella::TCommunication::SendJoinParty(uint32 CharacterID)
{
	Network.BeginCommand(GAME_SEND_JOIN_PARTY);
	Network.SendQuad(CharacterID);
	Network.SendCommand(true);
}

void patella::TCommunication::SendRevokePartyInvitation(uint32 CharacterID)
{
	Network.BeginCommand(GAME_SEND_REVOKE_PARTY_INVITATION);
	Network.SendQuad(CharacterID);
	Network.SendCommand(true);
}

void patella::TCommunication::SendPassPartyLeadership(uint32 CharacterID)
{
	Network.BeginCommand(GAME_SEND_PASS_PARTY_LEADERSHIP);
	Network.SendQuad(CharacterID);
	Network.SendCommand(true);
}

void patella::TCommunication::SendLeaveParty()
{
	Network.BeginCommand(GAME_SEND_LEAVE_PARTY);
	Network.SendCommand(true);
}

// The server ends the player's attack or following and the walk. The callers (the Stop button, Escape, and a walk
// the server keeps refusing on one field) clear the same on the client's side first. The code shows only what the
// client clears; that the server ends all of it is known from the 7.72 protocol.
void patella::TCommunication::SendStopAttackAndWalk()
{
	Network.BeginCommand(GAME_SEND_STOP_ATTACK_AND_WALK);
	Network.SendCommand(true);
}

// Patella-Plus, not in the original: a field's objects for the desync log, " (type,data)" each from the top of its
// stack (at most ten), " (empty)" without any.
namespace {
std::string FieldContents(patella::TMap &Map, int NoObjectType, int rx, int ry, int rz)
{
	std::string Text;
	try {
		for (int i = 0; i < 10; i++) {
			const TObject Object = Map.GetMapObject(rx, ry, rz, i);
			if (Object.Type == NoObjectType)
				break;
			Text += std::format(" ({},{})", Object.Type, Object.Data);
		}
	} catch (...) { // NOLINT(bugprone-empty-catch): a field outside the map, said so
		Text += " (outside the map)";
	}
	return Text.empty() ? " (empty)" : Text;
}

// Patella-Plus, not in the original: whether the client's map already holds the creature on some field, and where (map
// coordinates), for the desync log.
bool FindCreatureOnMap(patella::TMap &Map, int NoObjectType, uint32 CreatureID, int *FoundX, int *FoundY, int *FoundZ, int *Position = nullptr)
{
	for (int rz = 0; rz < MAPSIZE_Z; rz++) {
		for (int rx = 0; rx < MAPSIZE_X; rx++) {
			for (int ry = 0; ry < MAPSIZE_Y; ry++) {
				for (int i = 0; i < 10; i++) {
					const TObject Object = Map.GetMapObject(rx, ry, rz, i);
					if (Object.Type == NoObjectType)
						break;
					if (Object.Type == CREATURE && static_cast<uint32>(Object.Data) == CreatureID) {
						*FoundX = rx;
						*FoundY = ry;
						*FoundZ = rz;
						if (Position != nullptr)
							*Position = i;
						return true;
					}
				}
			}
		}
	}
	return false;
}
} // namespace

// Patella-Plus: 8.60 has no refresh of a field (no 0xc9 in Tibia.exe 8.60): nothing is asked for, and no field waits
// for it, so a later packet for an object the client lacks fails as 8.60's does ("Object is not where it should be").
void patella::TCommunication::SendRefreshField(int x, int y, int z)
{
	if (!patella::HasRefreshField(Preferences().GetClientVersion()))
		return;
	patella::log::Info("desync: asked the server to send field [{},{},{}] again", x, y, z); // Patella-Plus
	Network.BeginCommand(GAME_SEND_REFRESH_FIELD);
	Network.SendWord(x);
	Network.SendWord(y);
	Network.SendByte(z);
	Network.SendCommand(true);
	Map.WorldToMap(&x, &y, &z);
	Map.RequestFieldRefresh(x, y, z);
}

void patella::TCommunication::SendRefreshContainer(int Container)
{
	Network.BeginCommand(GAME_SEND_REFRESH_CONTAINER);
	Network.SendByte(Container);
	Network.SendCommand(true);
}

void patella::TCommunication::SendBrowseField(int x, int y, int z)
{
	Network.BeginCommand(GAME_SEND_BROWSE_FIELD);
	Network.SendWord(static_cast<uint16>(x));
	Network.SendWord(static_cast<uint16>(y));
	Network.SendByte(z);
	Network.SendCommand(true);
}

void patella::TCommunication::SendContainerPage(int Container, int First)
{
	Network.BeginCommand(GAME_SEND_CONTAINER_PAGE);
	Network.SendByte(Container);
	Network.SendWord(static_cast<uint16>(First));
	Network.SendCommand(true);
}

void patella::TCommunication::SendMount(bool Mounts)
{
	Network.BeginCommand(GAME_SEND_MOUNT);
	Network.SendByte(Mounts ? 1 : 0);
	Network.SendCommand(true);
}

// The request flag is set before sending and is not rolled back on an exception.
void patella::TCommunication::SendRequestOutfit()
{
	if (!OutfitRequested) {
		OutfitRequested = true;
		Network.BeginCommand(GAME_SEND_REQUEST_OUTFIT);
		Network.SendCommand(true);
	}
}

void patella::TCommunication::SendOutfit(int OutfitType, const int *Colors, int Addons, int Mount)
{
	PATELLA_ASSERT(Colors!=nullptr);
	Network.BeginCommand(GAME_SEND_OUTFIT);
	Network.SendWord(OutfitType);
	Network.SendByte(Colors[0]);
	Network.SendByte(Colors[1]);
	Network.SendByte(Colors[2]);
	Network.SendByte(Colors[3]);
	if (patella::HasAddons(Preferences().GetClientVersion()))
		Network.SendByte(Addons); // Patella-Plus: 8.00's addons
	if (patella::HasMounts(Preferences().GetClientVersion()))
		Network.SendWord(static_cast<uint16>(Mount));
	Network.SendCommand(true);
}

// Patella-Plus, not in the original: 8.00's quest log (Tibia.exe 8.00 FUN_0040a9a0), asked for once until it comes
// (ReceiveQuestLog); the kept log is emptied until then.
void patella::TCommunication::SendRequestQuestLog()
{
	if (QuestLogRequested) {
		patella::log::Info("quest log: still waiting for the server's answer (0xf0)");
		return;
	}
	QuestLogRequested = true;
	QuestLog.clear();
	QuestLogChanges++;
	patella::log::Info("quest log: asked the server (0xf0)");
	Network.BeginCommand(GAME_SEND_REQUEST_QUEST_LOG);
	Network.SendCommand(true);
}

// Patella-Plus, not in the original: the missions of one of 8.00's quest lines (Tibia.exe 8.00 FUN_0040ab60, ReceiveQuestLine),
// not again while the same one is awaited; the kept missions are emptied until they come.
void patella::TCommunication::SendRequestQuestLine(int QuestID)
{
	if (QuestLineRequested == QuestID)
		return;
	QuestLineRequested = QuestID;
	QuestLine.clear();
	QuestLineID = QuestID;
	QuestLineChanges++;
	Network.BeginCommand(GAME_SEND_REQUEST_QUEST_LINE);
	Network.SendWord(QuestID);
	Network.SendCommand(true);
}

void patella::TCommunication::SendAddBuddy(const char *Name)
{
	PATELLA_ASSERT(Name!=nullptr);
	Network.BeginCommand(GAME_SEND_ADD_BUDDY);
	Network.SendString(Name);
	Network.SendCommand(true);
}

void patella::TCommunication::SendRemoveBuddy(uint32 CharacterID)
{
	Network.BeginCommand(GAME_SEND_REMOVE_BUDDY);
	Network.SendQuad(CharacterID);
	Network.SendCommand(true);
}

// Patella-Plus, not in the original: 10.98's server keeps what the VIP dialog edits (Tibia.exe 10.98 FUN_004238a0).
void patella::TCommunication::SendEditBuddy(uint32 CharacterID, const char *Description, int Icon, bool Notify)
{
	Network.BeginCommand(GAME_SEND_EDIT_BUDDY);
	Network.SendQuad(CharacterID);
	Network.SendString(Description);
	Network.SendQuad(Icon);
	Network.SendByte(Notify ? 1 : 0);
	Network.SendCommand(true);
}

void patella::TCommunication::SendBugReport(const char *Text)
{
	Network.BeginCommand(GAME_SEND_BUG_REPORT);
	if (patella::HasPackets1098(Preferences().GetClientVersion()))
		Network.SendByte(BUG_CATEGORY_OTHER); // Patella-Plus: without a place, a text or a name
	Network.SendString(Text);
	Network.SendCommand(true);
}

void patella::TCommunication::SendRuleViolationReport(const char *Name, uint8 Reason, uint8 Action, const char *Comment, uint32 StatementID, bool IPBanishment)
{
	Network.BeginCommand(GAME_SEND_RULE_VIOLATION_REPORT);
	Network.SendString(Name);
	Network.SendByte(Reason);
	Network.SendByte(Action);
	Network.SendString(Comment);
	Network.SendQuad(StatementID);
	Network.SendByte(IPBanishment);
	Network.SendCommand(true);
}

// Patella-Plus: 8.60's close of the NPCs tab (Tibia.exe 8.60 FUN_00408b90).
void patella::TCommunication::SendCloseNpcChannel()
{
	Network.BeginCommand(GAME_SEND_CLOSE_NPC_CHANNEL);
	Network.SendCommand(true);
}

// Patella-Plus: 8.60's party leader switches the shared experience, a quad 1 or 0 (Tibia.exe 8.60 FUN_0040a020).
void patella::TCommunication::SendSharedExperience(bool Enabled)
{
	Network.BeginCommand(GAME_SEND_SHARED_EXPERIENCE);
	Network.SendQuad(Enabled ? 1 : 0);
	Network.SendCommand(true);
}

// Patella-Plus: 8.60's NPC trade window: a look at a ware (Tibia.exe 8.60 FUN_00405560), the object type and its data.
void patella::TCommunication::SendLookInShop(int ObjectType, int Data)
{
	Network.BeginCommand(GAME_SEND_LOOK_IN_SHOP);
	Network.SendWord(ObjectType);
	Network.SendByte(Data);
	Network.SendCommand(true);
}

// Patella-Plus: 8.60's NPC trade window's Buy (Tibia.exe 8.60 FUN_00405710; the window keeps Amount within 1-100).
void patella::TCommunication::SendPurchase(int ObjectType, int Data, int Amount, bool IgnoreCapacity, bool BuyWithBackpacks)
{
	PATELLA_ASSERT_VALUES(In(Amount,1,100), Amount);
	Network.BeginCommand(GAME_SEND_PURCHASE);
	Network.SendWord(ObjectType);
	Network.SendByte(Data);
	Network.SendByte(Amount);
	Network.SendByte(IgnoreCapacity ? 1 : 0);
	Network.SendByte(BuyWithBackpacks ? 1 : 0);
	Network.SendCommand(true);
}

// Patella-Plus: 8.60's NPC trade window's Sell (Tibia.exe 8.60 FUN_004058f0): the last byte is 1 unless equipped
// objects may be sold too (its option SellEquipped).
void patella::TCommunication::SendSell(int ObjectType, int Data, int Amount, bool SellEquipped)
{
	PATELLA_ASSERT_VALUES(In(Amount,1,100), Amount);
	Network.BeginCommand(GAME_SEND_SELL);
	Network.SendWord(ObjectType);
	Network.SendByte(Data);
	Network.SendByte(Amount);
	Network.SendByte(SellEquipped ? 0 : 1);
	Network.SendCommand(true);
}

// Patella-Plus: 8.60's NPC trade window closed by the player (Tibia.exe 8.60 FUN_00405ac0, from its destructor); the
// kept trade ends with it.
void patella::TCommunication::SendCloseNpcTrade()
{
	Network.BeginCommand(GAME_SEND_CLOSE_NPC_TRADE);
	Network.SendCommand(true);
	NpcTradeOpen = false;
	NpcTradeChanges++;
}

// Patella-Plus: the Send of 8.60's "Report Offence" wizard (Tibia.exe 8.60 FUN_0040b720): byte type (0 a name, 1 a
// statement, 2 a bot or macro), byte reason, the name (for a statement its speaker), the comment, then for type 0 the
// translation and for type 1 the translation and the statement's ID. Its time is kept until the answer (0xf2).
void patella::TCommunication::SendReportOffence(int Type, int Reason, const char *Name, const char *Comment,
	const char *Translation, uint32 StatementID)
{
	PATELLA_ASSERT_VALUES(In(Type,0,2), Type);
	PATELLA_ASSERT(Name!=nullptr);
	PATELLA_ASSERT(Comment!=nullptr);
	PATELLA_ASSERT(Type==2 || Translation!=nullptr);
	Network.BeginCommand(GAME_SEND_REPORT_OFFENCE);
	Network.SendByte(Type);
	Network.SendByte(Reason);
	Network.SendString(Name);
	Network.SendString(Comment);
	if (Type == 0 || Type == 1)
		Network.SendString(Translation);
	if (Type == 1)
		Network.SendQuad(StatementID);
	Network.SendCommand(true);
	ReportOffenceTime = patella::platform::Platform().Clock.WallSeconds();
}

void patella::TCommunication::ReceiveLoginError()
{
	const char *Text = Network.GetString();
	Interaction().AddMessage(1, reinterpret_cast<std::intptr_t>("Sorry"), reinterpret_cast<std::intptr_t>(Text));
	if (patella::ReopensLoginDialogs(Preferences().GetClientVersion()))
		Interaction().AddMessage(MESSAGE_LOGIN_DIALOG, 0, 0); // Patella-Plus: 8.00 opens the login dialog again after it
	Network.Disconnect(false);
	Session.SetConnectionState(CONNECTION_OFFLINE);
}

void patella::TCommunication::ReceiveLoginMessage()
{
	const char *Text = Network.GetString();
	Interaction().AddMessage(1, reinterpret_cast<std::intptr_t>("For Your Information"),
		reinterpret_cast<std::intptr_t>(Text));
}

void patella::TCommunication::ReceiveMessageOfTheDay()
{
	const char *Text = Network.GetString();
	if (Preferences().SetMessageOfTheDay(Text))
		Interaction().AddMessage(MESSAGE_MESSAGE_OF_THE_DAY, 0, 0);
	// NOLINTNEXTLINE(cppcoreguidelines-owning-memory): GetString's text, the caller's
	delete[] Text;
}

// The login server's patch packets (0x1e: a difference patch of a file, 0x1f: a whole file, 0x20: a block of either)
// are not carried out: with them a login server could rewrite Tibia.exe (as Tibia.bak), Tibia.dat, Tibia.spr, Tibia.pic
// and Patch.exe, and have Patch.exe run. ReceiveUpdateRequest takes all three: the login ends as a login error does, in
// the same dialog ("Sorry"), with TextUpdateRefused. The rest of what the server sent (the patch's header or block, the
// packets after it in this frame and in the frames already received) is read and dropped, so that nothing of it reaches
// the game server's table once the connection state is 0.
void patella::TCommunication::ReceiveUpdateRequest()
{
	while (Network.GetNextCommand() != -1) {
	}
	// NOLINTNEXTLINE(cppcoreguidelines-owning-memory): a block of the message queue (AddMessage), freed by its reader
	char *Text = new char[TextUpdateRefused.size() + 1];
	memcpy(Text, TextUpdateRefused.data(), TextUpdateRefused.size());
	Text[TextUpdateRefused.size()] = 0;
	Interaction().AddMessage(1, reinterpret_cast<std::intptr_t>("Sorry"), reinterpret_cast<std::intptr_t>(Text));
	Network.Disconnect(false);
	Session.SetConnectionState(CONNECTION_OFFLINE);
}

// Patella-Plus: 10.98's login server.
void patella::TCommunication::ReceiveSessionKey()
{
	const std::unique_ptr<char[]> Key(Network.GetString());
	Session.SetSessionKey(Key.get());
}

// The worlds, then the characters with the number of theirs. The premium account's end is a time.
void patella::TCommunication::ReceiveWorldsAndCharacters()
{
	struct TWorld {
		int ID;
		TFixedString<32> Name;
		TFixedString<100> Host;
		int Port;
	};
	std::vector<TWorld> Worlds(Network.GetByte());
	for (TWorld &World : Worlds) {
		World.ID = Network.GetByte();
		Network.GetString(patella::TSpan<char>(World.Name.Chars).first(30));
		Network.GetString(patella::TSpan<char>(World.Host.Chars).first(100));
		World.Port = Network.GetWord();
		static_cast<void>(Network.GetByte()); // whether it runs a coming version
	}
	struct TCharacterOfWorld {
		TFixedString<40> Name;
		const TWorld *World;
	};
	std::vector<TCharacterOfWorld> Characters;
	for (int i = Network.GetByte(); i > 0; i--) {
		const int ID = Network.GetByte();
		TFixedString<40> Name;
		Network.GetString(patella::TSpan<char>(Name.Chars).first(30));
		const auto World = std::ranges::find(Worlds, ID, &TWorld::ID);
		if (World == Worlds.end())
			patella::log::Warn("the character {} is left out: the server names no world {}", Name.Chars, ID);
		else
			Characters.push_back({Name, &*World});
	}
	Session.SetAccountCharacters(static_cast<int>(Characters.size()));
	for (int i = 0; i < static_cast<int>(Characters.size()); i++) {
		const TWorld &World = *Characters[i].World;
		Session.SetCharacter(i, Characters[i].Name, World.Name, World.Host.Chars, World.Port);
	}
	static_cast<void>(Network.GetByte()); // the account's state
	const bool IsPremium = Network.GetByte() != 0;
	const std::int64_t Until = Network.GetQuad();
	const std::int64_t Left = Until - patella::platform::Platform().Clock.WallSeconds();
	Session.SetPremiumDays(IsPremium && Left > 0 ? static_cast<int>((Left + 86399) / 86400) : 0);
	Interaction().AddMessage(MESSAGE_CHARACTER_LIST_DIALOG, 300, 0);
}

// The authenticator's answers: nothing follows a token that is right; for one that is missing or wrong the client has no dialog.
void patella::TCommunication::ReceiveTokenAnswer(bool IsRight)
{
	static_cast<void>(Network.GetByte());
	if (IsRight)
		return;
	constexpr std::string_view Its = "This account needs the code of an authenticator, which this client cannot send.";
	while (Network.GetNextCommand() != -1) {
	}
	// NOLINTNEXTLINE(cppcoreguidelines-owning-memory): a block of the message queue (AddMessage), freed by its reader
	char *Text = new char[Its.size() + 1];
	memcpy(Text, Its.data(), Its.size());
	Text[Its.size()] = 0;
	Interaction().AddMessage(1, reinterpret_cast<std::intptr_t>("Sorry"), reinterpret_cast<std::intptr_t>(Text));
	Interaction().AddMessage(MESSAGE_LOGIN_DIALOG, 0, 0);
	Network.Disconnect(false);
	Session.SetConnectionState(CONNECTION_OFFLINE);
}

void patella::TCommunication::ReceiveCharacterList()
{
	if (patella::HasSessionKey(Preferences().GetClientVersion())) {
		ReceiveWorldsAndCharacters();
		return;
	}
	int Count = 0;
	Count = Network.GetByte();
	Session.SetAccountCharacters(Count);
	for (int i = 0; i < Count; i++) {
		TFixedString<40> Name;
		TFixedString<32> World;
		std::array<uint8, 8> Address;
		Network.GetString(patella::TSpan<char>(Name.Chars).first(30));
		Network.GetString(patella::TSpan<char>(World.Chars).first(30));
		for (int j = 0; j < 4; j++)
			Address[j] = Network.GetByte();
		const int Port = Network.GetWord();
		Session.SetCharacter(i, Name, World, Address.data(), Port);
	}
	const int PremiumDays = Network.GetWord();
	Session.SetPremiumDays(PremiumDays);
	Interaction().AddMessage(MESSAGE_CHARACTER_LIST_DIALOG, 300, 0);
}

void patella::TCommunication::ReceiveLoginServerOverloaded()
{
	Network.SetConnectionTimeout(0);
	Network.Disconnect(false);
	Session.SetConnectionState(CONNECTION_OFFLINE);
	Network.SetServerError(ERROR_LOGINSERVER_OVERLOADED);
	Network.ConnectToLoginServer();
}

void patella::TCommunication::ReceiveGameLogin()
{
	Session.ClearRights();
	Creatures.SetSpeedLaw(0, 0, 0);
	if (patella::HasPendingState(Preferences().GetClientVersion())) {
		// Patella-Plus: 10.98's (Tibia.exe 10.98 FUN_00429a40): then the numbers of the speed (a digit count, then a number around the
		// middle of a quad's range), whether bugs may be reported, two flags, the store's address and its packet of coins.
		PlayerState.SetID(Network.GetQuad());
		Creatures.SetBeat(Network.GetWord());
		std::array<double, 3> Law{};
		for (double &Number : Law) {
			const int Digits = Network.GetByte();
			Number = (static_cast<double>(Network.GetQuad()) - 2147483647.0) / std::pow(10.0, Digits);
		}
		Creatures.SetSpeedLaw(Law[0], Law[1], Law[2]);
		Session.SetRight(40, Network.GetByte());
		static_cast<void>(Network.GetByte());
		HasExpertMode = Network.GetByte() != 0;
		IsBlessed = false;
		const std::unique_ptr<char[]> Store(Network.GetString());
		static_cast<void>(Network.GetWord());
		PvpMode = 0;
		OwnChannel = 0;
		ClearServerWindows();
		Interaction().SetActionState(ACTIONSTATE_NONE);
		return;
	}
	const uint32 CreatureID = Network.GetQuad();
	PlayerState.SetID(CreatureID);
	const int Beat = Network.GetWord();
	Creatures.SetBeat(Beat);
	const uint8 value = Network.GetByte();
	Session.SetRight(40, value);
	Interaction().SetActionState(ACTIONSTATE_NONE);
}

// Patella-Plus: 8.60 sends 20 bytes (Tibia.exe 8.60 FUN_0040d430), 7.72 and 8.00 32.
void patella::TCommunication::ReceiveGamemasterActions()
{
	int i;
	uint8 value = 0;
	const int Rights = patella::GamemasterRights(Preferences().GetClientVersion());
	for (i = 0; i < Rights; i++) {
		value = Network.GetByte();
		Session.SetRight(i, value);
	}
}

// Patella-Plus: 8.60's challenge (Tibia.exe 8.60 FUN_0040dca0), the game server's first packet: a timestamp and a
// random byte, which the game login sends back (SendGameLogin). The session does not keep them.
void patella::TCommunication::ReceiveChallenge(uint32 &Timestamp, uint8 &Random)
{
	Timestamp = Network.GetQuad();
	Random = Network.GetByte();
}

void patella::TCommunication::ReceiveGameError()
{
	Mods().Stop(); // Patella-Plus: while the player's values are still there
	const char *Text = Network.GetString();
	Interaction().AddMessage(1, reinterpret_cast<std::intptr_t>("Sorry"), reinterpret_cast<std::intptr_t>(Text));
	if (patella::ReopensLoginDialogs(Preferences().GetClientVersion()))
		Interaction().AddMessage(MESSAGE_CHARACTER_LIST_DIALOG, 300, 0); // Patella-Plus: 8.00 opens the character list (300 seconds) again after it
	Network.Disconnect(false);
	Session.SetConnectionState(CONNECTION_OFFLINE);
}

void patella::TCommunication::ReceiveGameMessage()
{
	const char *Text = Network.GetString();
	Interaction().AddMessage(1, reinterpret_cast<std::intptr_t>("For Your Information"),
		reinterpret_cast<std::intptr_t>(Text));
}

void patella::TCommunication::ReceiveLoginWait()
{
	const char *Text = Network.GetString();
	const int Delay = Network.GetByte();
	Interaction().AddMessage(MESSAGE_RECONNECT_DIALOG, reinterpret_cast<std::intptr_t>(Text), Delay);
}

void patella::TCommunication::ReceivePing()
{
	SendPing(); // 0x1e in every version: 10.98's answer too
}

// A missing known creature consumes a byte, not a word, for outfit type and skips no skull/shield bytes.
// Patella-Plus, not in the original: an object's data byte, after its type wherever the server sends an object. 7.72
// reads a byte for each of CUMULATIVE, LIQUIDPOOL and LIQUIDCONTAINER the type has (the last one counts), as the
// original did inline; 8.00 and 8.60 read one byte if the type has any of them, 8.00 also for its CHARGES. 0 without a
// byte.
int patella::TCommunication::ReadObjectData(int Type)
{
	int Data = 0;
	const int Version = Preferences().GetClientVersion();
	const bool Marks = patella::HasObjectMarks(Version);
	if (Marks)
		static_cast<void>(Network.GetByte()); // Patella-Plus: 10.98's coloured frame of the object, 0xff none
	if (patella::HasOneObjectDataByte(Version)) {
		if (ObjectTypes.GetObjectFlag(Type, CUMULATIVE) || ObjectTypes.GetObjectFlag(Type, LIQUIDPOOL)
			|| ObjectTypes.GetObjectFlag(Type, LIQUIDCONTAINER)
			|| (patella::HasChargesFlag(Version) && ObjectTypes.GetObjectFlag(Type, CHARGES)))
			Data = Network.GetByte();
		if (Marks && ObjectTypes.GetObjectPhases(Type) > 1)
			static_cast<void>(Network.GetByte()); // Patella-Plus: the phase its animation begins with; the clock tells it here
		return Data;
	}
	if (ObjectTypes.GetObjectFlag(Type, 5))
		Data = Network.GetByte();
	if (ObjectTypes.GetObjectFlag(Type, 11))
		Data = Network.GetByte();
	if (ObjectTypes.GetObjectFlag(Type, 10))
		Data = Network.GetByte();
	return Data;
}

// Patella-Plus, not in the original: 8.00's addons byte after an outfit's four colours; 0 in 7.72, which has none.
// With OutfitType (a creature's), 8.00's check first: an outfit of a creature has four directions (its pattern width;
// Tibia.exe 8.00's assertion "GetOutfitPatternWidth(Creature->OutfitType)").
int patella::TCommunication::ReadAddons(int OutfitType)
{
	if (!patella::HasAddons(Preferences().GetClientVersion()))
		return 0;
	if (OutfitType != 0 && ObjectTypes.GetOutfitPatternWidth(OutfitType) != 4)
		TERROR1("creature outfit without four directions", OutfitType);
	return Network.GetByte();
}

// Patella-Plus: 10.98's outfit with its mount (packets 0x61, 0x62, 0x8e).
void patella::TCommunication::ReadOutfit1098(TCreature &Creature)
{
	Creature.OutfitType = Network.GetWord();
	Creature.Addons = 0;
	if (Creature.OutfitType == 0) {
		Creature.Colors[0] = Network.GetWord();
	} else {
		if (!ObjectTypes.IsOutfit(Creature.OutfitType))
			TERROR1("unknown outfit of a creature", Creature.OutfitType);
		for (int &Color : Creature.Colors)
			Color = Network.GetByte();
		Creature.Addons = ReadAddons(Creature.OutfitType);
	}
	Creature.Mount = Network.GetWord();
	if (Creature.Mount != 0 && !ObjectTypes.IsOutfit(Creature.Mount))
		TERROR1("unknown mount of a creature", Creature.Mount);
}

// Patella-Plus: 10.98's creatures 0x61 and 0x62. One the client does not know is read all the same (0 for it, as on the map).
uint32 patella::TCommunication::ReadCreature1098(int Type, int x, int y, int z)
{
	TCreature Skipped{};
	TCreature *Creature = nullptr;
	uint32 CreatureID = 0;
	if (Type == UNKNOWNCREATURE) {
		const uint32 RemoveID = Network.GetQuad();
		CreatureID = Network.GetQuad();
		Creature = Creatures.AddCreature(RemoveID, CreatureID);
		Creature->CreatureType = Network.GetByte();
		Network.GetString(patella::TSpan<char>(Creature->Name.Chars).first(30));
		if (!Creatures.IsPlayer(CreatureID))
			CapitalizeString(Creature->Name);
	} else {
		CreatureID = Network.GetQuad();
		Creature = Creatures.GetCreature(CreatureID);
		if (Creature == nullptr) {
			patella::log::Warn("desync: the server sends creature {} as known, but the client does not know it", CreatureID);
			Creature = &Skipped;
		}
	}
	Creature->Health = Network.GetByte();
	Creature->Direction = Network.GetByte();
	ReadOutfit1098(*Creature);
	Creature->LightStrength = Network.GetByte();
	Creature->LightColor = Network.GetByte();
	Creature->Speed = Network.GetWord();
	Creature->SetSkull(Network.GetByte(), false);
	Creatures.NotifySkull(Creature->PKFlag);
	Creature->PARTYFlag = Network.GetByte();
	if (Type == UNKNOWNCREATURE)
		Creature->WarEmblem = Network.GetByte();
	Creature->CreatureType = Network.GetByte();
	Creature->SpeechBubble = Network.GetByte();
	const int Mark = Network.GetByte();
	Creature->PermanentMark = Mark == 0xff ? 0 : Mark + 1;
	Creature->Helpers = Network.GetWord();
	Creature->Unpassable = Network.GetByte() != 0;
	if (Creature != &Skipped) {
		Map.MapToWorld(&x, &y, &z);
		Creature->SetPosition(x, y, z);
		Creature->Visible = true;
	}
	return CreatureID;
}

uint32 patella::TCommunication::ReadCreature(int Type, int x, int y, int z)
{
	if (patella::HasMounts(Preferences().GetClientVersion()) && Type != CREATURE)
		return ReadCreature1098(Type, x, y, z);
	uint32 CreatureID = 0;
	TCreature *Creature;
	if (Type == UNKNOWNCREATURE) {
		const uint32 RemoveID = Network.GetQuad();
		CreatureID = Network.GetQuad();
		Creature = Creatures.AddCreature(RemoveID, CreatureID);
		PATELLA_ASSERT_VALUES(Creature!=nullptr, CreatureID);
		Network.GetString(patella::TSpan<char>(Creature->Name.Chars).first(30));
		if (!Creatures.IsPlayer(CreatureID))
			CapitalizeString(Creature->Name);
		Creature->Health = Network.GetByte();
		Creature->Direction = Network.GetByte();
		Creature->OutfitType = Network.GetWord();
		if (Creature->OutfitType == 0) {
			Creature->Colors[0] = Network.GetWord();
			Creature->Addons = 0;
		} else {
			Creature->Colors[0] = Network.GetByte();
			Creature->Colors[1] = Network.GetByte();
			Creature->Colors[2] = Network.GetByte();
			Creature->Colors[3] = Network.GetByte();
			Creature->Addons = ReadAddons(Creature->OutfitType);
		}
		Creature->LightStrength = Network.GetByte();
		Creature->LightColor = Network.GetByte();
		Creature->Speed = Network.GetWord();
		const int Skull = Network.GetByte();
		Creature->SetSkull(Skull, false);
		Creatures.NotifySkull(Creature->PKFlag);
		Creature->PARTYFlag = Network.GetByte();
		if (patella::HasCreatureMarks860(Preferences().GetClientVersion())) {
			// Patella-Plus: 8.60's guild war emblem and unpassable byte (Tibia.exe 8.60 FUN_0040dff0).
			Creature->WarEmblem = Network.GetByte();
			Creature->Unpassable = Network.GetByte() != 0;
		}
	} else if (Type == OUTDATEDCREATURE) {
		CreatureID = Network.GetQuad();
		Creature = Creatures.GetCreature(CreatureID);
		if (Creature == nullptr && patella::HasAddons(Preferences().GetClientVersion())) {
			// Patella-Plus: 8.00's unknown creature skipped by its real size (health, direction, outfit with its
			// colours and addons or its object, light, speed, skull, shield); the original's skip below is kept for
			// 7.72.
			Network.GetByte();
			Network.GetByte();
			if (Network.GetWord() == 0) {
				Network.GetWord();
			} else {
				for (int i = 0; i < 5; i++)
					Network.GetByte();
			}
			Network.GetByte();
			Network.GetByte();
			Network.GetWord();
			Network.GetByte();
			Network.GetByte();
			if (patella::HasCreatureMarks860(Preferences().GetClientVersion()))
				Network.GetByte(); // Patella-Plus: 8.60's unpassable byte (16 or 13 bytes in all)
		} else if (Creature == nullptr) {
			Network.GetByte();
			Network.GetByte();
			if (Network.GetByte() == 0) {
				Network.GetWord();
				Network.GetByte();
				Network.GetByte();
				Network.GetWord();
			} else {
				Network.GetByte();
				Network.GetByte();
				Network.GetByte();
				Network.GetByte();
				Network.GetByte();
				Network.GetByte();
				Network.GetWord();
			}
		} else {
			Creature->Health = Network.GetByte();
			Creature->Direction = Network.GetByte();
			Creature->OutfitType = Network.GetWord();
			if (Creature->OutfitType == 0) {
				Creature->Colors[0] = Network.GetWord();
				Creature->Addons = 0;
			} else {
				Creature->Colors[0] = Network.GetByte();
				Creature->Colors[1] = Network.GetByte();
				Creature->Colors[2] = Network.GetByte();
				Creature->Colors[3] = Network.GetByte();
				Creature->Addons = ReadAddons(Creature->OutfitType);
			}
			Creature->LightStrength = Network.GetByte();
			Creature->LightColor = Network.GetByte();
			Creature->Speed = Network.GetWord();
			const int Skull = Network.GetByte();
			Creature->SetSkull(Skull, false);
			Creatures.NotifySkull(Creature->PKFlag);
			Creature->PARTYFlag = Network.GetByte();
			if (patella::HasCreatureMarks860(Preferences().GetClientVersion()))
				Creature->Unpassable = Network.GetByte() != 0; // Patella-Plus: 8.60's, no emblem here
		}
	} else {
		if (Type != CREATURE)
			return 0;
		CreatureID = Network.GetQuad();
		Creature = Creatures.GetCreature(CreatureID);
		if (Creature == nullptr)
			Network.GetByte();
		else
			Creature->Direction = Network.GetByte();
		if (patella::HasMounts(Preferences().GetClientVersion())) { // Patella-Plus
			const bool Unpassable = Network.GetByte() != 0;
			if (Creature != nullptr)
				Creature->Unpassable = Unpassable;
		}
	}
	if (Creature != nullptr) {
		Map.MapToWorld(&x, &y, &z);
		Creature->SetPosition(x, y, z);
		Creature->Visible = true;
	}
	return CreatureID;
}

// OldType is only written: the original read it where it reported an error.
void patella::TCommunication::ReadField(int rx, int ry, int rz)
{
	uint16 Type = 0;
	[[maybe_unused]] uint16 OldType = 0;
	if (SkipFields < 1) {
		bool IsEnvironment = patella::HasObjectMarks(Preferences().GetClientVersion()); // Patella-Plus: 10.98's first word, not shown
		for (;;) {
			OldType = Type;
			Type = Network.GetWord();
			if (Type >= FIELD_END) {
				SkipFields = Type - FIELD_END;
				break;
			}
			if (IsEnvironment) {
				IsEnvironment = false;
				continue;
			}
			if (Type == 0) {
				std::stringstream Text;
				Text << "client recieved field with type 0 (" << rx << "," << ry << "," << rz << ")";
				TERROR(Text.str().c_str());
			}
			if (Type == UNKNOWNCREATURE || Type == OUTDATEDCREATURE || Type == CREATURE) {
				const uint32 CreatureID = ReadCreature(Type, rx, ry, rz);
				Map.AppendObject(rx, ry, rz, TObject{CREATURE, (int)CreatureID, 0});
			} else {
				int Data = 0;
				Data = ReadObjectData(Type);
				Map.AppendObject(rx, ry, rz, TObject{Type, Data, 0});
			}
		}
	} else {
		SkipFields--;
	}
	if (rz == Map.GetLevel())
		Map.UpdateAutomap(rx, ry);
}

void patella::TCommunication::ReadMap(int xmin, int ymin, int xmax, int ymax)
{
	int PlayerX;
	int PlayerY;
	int PlayerZ;
	Map.GetPosition(&PlayerX, &PlayerY, &PlayerZ);
	int Floor;
	int EndFloor;
	int Step;
	if (PlayerZ < 8) {
		Floor = 0;
		EndFloor = 8;
		Step = 1;
	} else {
		Floor = 4;
		EndFloor = PlayerZ - 14;
		if (EndFloor < -1)
			EndFloor = -1;
		Step = -1;
	}
	SkipFields = 0;
	for (; Floor != EndFloor; Floor += Step) {
		for (int x = xmin; x <= xmax; x++) {
			for (int y = ymin; y <= ymax; y++)
				ReadField(x, y, Floor);
		}
	}
}

void patella::TCommunication::ReceiveMap()
{
	uint16 PlayerX = 0;
	uint16 PlayerY = 0;
	PlayerX = Network.GetWord();
	PlayerY = Network.GetWord();
	const int PlayerZ = Network.GetByte();
	Map.SetPosition(PlayerX, PlayerY, PlayerZ);
	Map.Clear();
	Creatures.HideAll();
	ReadMap(0, 0, 17, 13);
	Talk().SetTalkChanged();
	PlayerState.Stop();
	Help().CheckEventHelpPosition(PlayerX, PlayerY, PlayerZ);
}

void patella::TCommunication::ReceiveMapNorth()
{
	Map.Shift(0, 1);
	ReadMap(0, 0, 17, 0);
	Talk().SetTalkChanged();
	int x;
	int y;
	int z;
	Map.GetPosition(&x, &y, &z);
	Help().CheckEventHelpPosition(x, y, z);
}

void patella::TCommunication::ReceiveMapEast()
{
	Map.Shift(-1, 0);
	ReadMap(17, 0, 17, 13);
	Talk().SetTalkChanged();
	int x;
	int y;
	int z;
	Map.GetPosition(&x, &y, &z);
	Help().CheckEventHelpPosition(x, y, z);
}

void patella::TCommunication::ReceiveMapSouth()
{
	Map.Shift(0, -1);
	ReadMap(0, 13, 17, 13);
	Talk().SetTalkChanged();
	int x;
	int y;
	int z;
	Map.GetPosition(&x, &y, &z);
	Help().CheckEventHelpPosition(x, y, z);
}

void patella::TCommunication::ReceiveMapWest()
{
	Map.Shift(1, 0);
	ReadMap(0, 0, 0, 13);
	Talk().SetTalkChanged();
	int x;
	int y;
	int z;
	Map.GetPosition(&x, &y, &z);
	Help().CheckEventHelpPosition(x, y, z);
}

// ReadField already refreshes visible-floor lighting; this handler deliberately does it again.
void patella::TCommunication::ReceiveField()
{
	int rx = 0;
	int ry = 0;
	int rz = 0;
	rx = Network.GetWord();
	ry = Network.GetWord();
	rz = Network.GetByte();
	const int wx = rx, wy = ry, wz = rz; // Patella-Plus: the desync log's
	Map.WorldToMap(&rx, &ry, &rz);
	Map.ClearField(rx, ry, rz, false);
	SkipFields = 0;
	ReadField(rx, ry, rz);
	patella::log::Debug("field [{},{},{}] sent again:{}", wx, wy, wz, FieldContents(Map, ObjectTypes.NoObject.Type, rx, ry, rz));
	if (rz == Map.GetLevel())
		Map.UpdateAutomap(rx, ry);
}

void patella::TCommunication::ReceiveAddObject()
{
	int rx = 0;
	int ry = 0;
	int rz = 0;
	rx = Network.GetWord();
	ry = Network.GetWord();
	rz = Network.GetByte();
	// Patella-Plus: 8.60's stack position, 0xff where the client places the object itself (Tibia.exe 8.60 FUN_0040e5e0).
	const int Position = patella::HasAddObjectPosition(Preferences().GetClientVersion()) ? Network.GetByte() : 0xff;
	const int wx = rx, wy = ry, wz = rz; // Patella-Plus: the desync log's
	Map.WorldToMap(&rx, &ry, &rz);
	const int Type = Network.GetWord();
	TObject Object;
	if (Type == UNKNOWNCREATURE || Type == OUTDATEDCREATURE || Type == CREATURE) {
		Object.Type = CREATURE;
		Object.Data = ReadCreature(Type, rx, ry, rz);
		Object.Data2 = 0;
	} else {
		int Data = 0;
		Data = ReadObjectData(Type);
		Object.Type = Type;
		Object.Data = Data;
		Object.Data2 = 0;
	}
	if (Object.Type == CREATURE && Object.Data != 0) {
		// Patella-Plus: a creature the map has already, which the server adds without removing it first: the old field
		// keeps a copy that never moves again (the server took the creature's step for one the player could not see).
		int ox = 0, oy = 0, oz = 0;
		if (FindCreatureOnMap(Map, ObjectTypes.NoObject.Type, static_cast<uint32>(Object.Data), &ox, &oy, &oz)) {
			Map.MapToWorld(&ox, &oy, &oz);
			const TCreature *Creature = Creatures.GetCreature(static_cast<uint32>(Object.Data));
			patella::log::Warn("desync: the server adds creature {} ({}) at [{},{},{}], but the client has it at [{},{},{}] "
							   "already and the server never removed it there: a frozen copy stays",
				Object.Data, Creature != nullptr ? Creature->Name.Chars : "unknown", wx, wy, wz, ox, oy, oz);
		}
	}
	if (Position == 0xff)
		Map.AddObject(rx, ry, rz, Object);
	else
		Map.InsertObject(rx, ry, rz, Position, Object);
	patella::log::Debug("add ({},{}) at [{},{},{}], field now:{}", Object.Type, Object.Data, wx, wy, wz,
		FieldContents(Map, ObjectTypes.NoObject.Type, rx, ry, rz));
	if (rz == Map.GetLevel())
		Map.UpdateAutomap(rx, ry);
}

// Patella-Plus: 10.98's place of a creature that is not among the first ten objects of its field: 0xffff and its ID. True when the
// packet has one; then its map coordinates and position, or -1 for a position if no field has it.
bool patella::TCommunication::ReadCreaturePlace(int &rx, int &ry, int &rz, int &Position, uint32 &CreatureID)
{
	if (rx != 0xffff || !patella::HasCreaturePlaces(Preferences().GetClientVersion()))
		return false;
	CreatureID = Network.GetQuad();
	Position = -1;
	if (!FindCreatureOnMap(Map, ObjectTypes.NoObject.Type, CreatureID, &rx, &ry, &rz, &Position)) {
		const TCreature *Creature = CreatureID != 0 ? Creatures.GetCreature(CreatureID) : nullptr;
		if (Creature != nullptr) {
			rx = Creature->RealX;
			ry = Creature->RealY;
			rz = Creature->RealZ;
			Map.WorldToMap(&rx, &ry, &rz);
		}
	}
	return true;
}

void patella::TCommunication::ReceiveChangeObject()
{
	int rx = 0;
	int ry = 0;
	int rz = 0;
	int Position = 0;
	uint32 PlaceID = 0;
	rx = Network.GetWord();
	if (ReadCreaturePlace(rx, ry, rz, Position, PlaceID)) {
		const int Type = Network.GetWord();
		if (Type == UNKNOWNCREATURE || Type == OUTDATEDCREATURE || Type == CREATURE) {
			const TObject Object{CREATURE, static_cast<int>(ReadCreature(Type, rx, ry, rz)), 0};
			if (Position >= 0)
				Map.ChangeObject(rx, ry, rz, Position, Object);
		} else {
			const int Data = ReadObjectData(Type);
			if (Position >= 0)
				Map.ChangeObject(rx, ry, rz, Position, TObject{Type, Data, 0});
		}
		return;
	}
	ry = Network.GetWord();
	rz = Network.GetByte();
	Position = Network.GetByte();        // read before the conversion
	const int wx = rx, wy = ry, wz = rz; // Patella-Plus: the desync log's
	Map.WorldToMap(&rx, &ry, &rz);
	const TObject OldObject = Map.GetMapObject(rx, ry, rz, Position);
	if (OldObject.Type == ObjectTypes.NoObject.Type) {
		patella::log::Warn("desync: the server changes stack position {} of [{},{},{}], which the client does not have{}; "
						   "field:{}",
			Position, wx, wy, wz, Map.FieldRefreshRequested(rx, ry, rz) ? " (field already asked for again)" : "",
			FieldContents(Map, ObjectTypes.NoObject.Type, rx, ry, rz));
		PATELLA_ASSERT_VALUES(Map.FieldRefreshRequested(rx,ry,rz), rx, ry);
		const int Type = Network.GetWord();
		if (Type == UNKNOWNCREATURE || Type == OUTDATEDCREATURE || Type == CREATURE) {
			ReadCreature(Type, rx, ry, rz);
			return;
		}
		static_cast<void>(ReadObjectData(Type));
	} else {
		if (OldObject.Type == CREATURE) {
			TCreature *Creature = Creatures.GetCreature(OldObject.Data);
			if (Creature != nullptr)
				Creature->Visible = false;
		}
		const int Type = Network.GetWord();
		TObject Object;
		if (Type == UNKNOWNCREATURE || Type == OUTDATEDCREATURE || Type == CREATURE) {
			Object.Type = CREATURE;
			Object.Data = ReadCreature(Type, rx, ry, rz);
			Object.Data2 = 0;
		} else {
			int Data = 0;
			Data = ReadObjectData(Type);
			Object.Type = Type;
			Object.Data = Data;
			Object.Data2 = 0;
		}
		Map.ChangeObject(rx, ry, rz, Position, Object);
		patella::log::Debug("change [{},{},{}] stack {}: ({},{}) to ({},{})", wx, wy, wz, Position, OldObject.Type,
			OldObject.Data, Object.Type, Object.Data);
		if (rz == Map.GetLevel())
			Map.UpdateAutomap(rx, ry);
	}
}

void patella::TCommunication::ReceiveDeleteObject()
{
	int rx = 0;
	int ry = 0;
	int rz = 0;
	int Position = 0;
	uint32 PlaceID = 0;
	rx = Network.GetWord();
	if (ReadCreaturePlace(rx, ry, rz, Position, PlaceID)) {
		TCreature *Creature = PlaceID != 0 ? Creatures.GetCreature(PlaceID) : nullptr;
		if (Creature != nullptr)
			Creature->Visible = false;
		if (Position >= 0)
			static_cast<void>(Map.DeleteObject(rx, ry, rz, Position));
		return;
	}
	ry = Network.GetWord();
	rz = Network.GetByte();
	Position = Network.GetByte();
	const int wx = rx, wy = ry, wz = rz; // Patella-Plus: the desync log's
	Map.WorldToMap(&rx, &ry, &rz);
	const TObject Object = Map.GetMapObject(rx, ry, rz, Position);
	if (Object.Type == ObjectTypes.NoObject.Type) {
		patella::log::Warn("desync: the server deletes stack position {} of [{},{},{}], which the client does not have{}; "
						   "field:{}",
			Position, wx, wy, wz, Map.FieldRefreshRequested(rx, ry, rz) ? " (field already asked for again)" : "",
			FieldContents(Map, ObjectTypes.NoObject.Type, rx, ry, rz));
		PATELLA_ASSERT_VALUES(Map.FieldRefreshRequested(rx,ry,rz), rx, ry);
	} else {
		if (Object.Type == CREATURE) {
			TCreature *Creature = Creatures.GetCreature(Object.Data);
			if (Creature != nullptr)
				Creature->Visible = false;
		}
		const bool Refresh = Map.DeleteObject(rx, ry, rz, Position);
		patella::log::Debug("delete [{},{},{}] stack {}: ({},{}), field now:{}{}", wx, wy, wz, Position, Object.Type,
			Object.Data, FieldContents(Map, ObjectTypes.NoObject.Type, rx, ry, rz),
			Refresh ? " (it was full: asked for again)" : "");
		if (rz == Map.GetLevel())
			Map.UpdateAutomap(rx, ry);
		Map.MapToWorld(&rx, &ry, &rz);
		if (Refresh)
			SendRefreshField(rx, ry, rz);
	}
}

// The creature's own part of a move: its direction, its walk and its place. False when it walks to a field whose first object is
// no bank; it has its new place then too.
bool patella::TCommunication::MoveCreature(TCreature &Creature, int dx, int dy, int dz, const TObject &Bank)
{
	bool HasBank = true;
	if (dz != 0 || abs(dx) >= 2 || abs(dy) >= 2) {
		if (Creature.CreatureID == PlayerState.GetID())
			PlayerState.Stop();
		if (dx > 0)
			Creature.Direction = DIRECTION_EAST;
		else if (dx < 0)
			Creature.Direction = DIRECTION_WEST;
		else if (dy < 0)
			Creature.Direction = DIRECTION_NORTH;
		else if (dy > 0)
			Creature.Direction = DIRECTION_SOUTH;
		if (Creature.CreatureID != PlayerState.GetID())
			Creature.StartMovement(0, 0, 0);
	} else {
		HasBank = ObjectTypes.GetObjectFlag(Bank.Type, 0);
		if (HasBank)
			Creature.StartMovement(dx, dy, ObjectTypes.GetObjectWaypoints(Bank.Type));
	}
	Creature.RealX += dx;
	Creature.RealY += dy;
	Creature.RealZ += dz;
	Creatures.CheckMonsterHint(&Creature);
	return HasBank;
}

// Diagnostics may follow creature mutation; a missing creature record still moves the map object.
void patella::TCommunication::ReceiveMoveCreature()
{
	int sx = Network.GetWord();
	int sy = 0;
	int sz = 0;
	int Position = 0;
	uint32 PlaceID = 0;
	if (ReadCreaturePlace(sx, sy, sz, Position, PlaceID)) {
		if (Position < 0) { // on no field, which held ten objects without it: it comes from there
			int nx = Network.GetWord();
			int ny = Network.GetWord();
			int nz = Network.GetByte();
			TCreature *Creature = PlaceID != 0 ? Creatures.GetCreature(PlaceID) : nullptr;
			if (Creature == nullptr)
				return;
			const int dx = nx - Creature->RealX;
			const int dy = ny - Creature->RealY;
			const int dz = nz - Creature->RealZ;
			Map.WorldToMap(&nx, &ny, &nz);
			if (!MoveCreature(*Creature, dx, dy, dz, Map.GetFirstObject(nx, ny, nz)))
				patella::log::Warn("desync: creature {} moves to a field without a bank", PlaceID);
			Creature->Visible = true;
			Map.AddObject(nx, ny, nz, TObject{CREATURE, static_cast<int>(PlaceID), 0});
			return;
		}
		Map.MapToWorld(&sx, &sy, &sz);
	} else {
		sy = Network.GetWord();
		sz = Network.GetByte();
		Position = Network.GetByte();
	}
	int zx = Network.GetWord();
	int zy = Network.GetWord();
	int zz = Network.GetByte();
	const int dx = zx - sx;
	const int dy = zy - sy;
	const int dz = zz - sz;
	const int abs_sx = sx;
	const int abs_sy = sy;
	const int abs_sz = sz;
	const int abs_zx = zx;
	const int abs_zy = zy;
	const int abs_zz = zz;
	const bool Teleport = dz != 0 || abs(dx) >= 2 || abs(dy) >= 2;
	Map.WorldToMap(&sx, &sy, &sz);
	Map.WorldToMap(&zx, &zy, &zz);
	const TObject Object = Map.GetMapObject(sx, sy, sz, Position);
	patella::log::Debug("move creature [{},{},{}] stack {} to [{},{},{}]{}: ({},{})", abs_sx, abs_sy, abs_sz, Position,
		abs_zx, abs_zy, abs_zz, Teleport ? " (teleport)" : "", Object.Type, Object.Data); // Patella-Plus
	std::string Error;
	TCreature *Creature = nullptr;
	if (Object.Type == ObjectTypes.NoObject.Type || Object.Type != CREATURE) {
		if (Map.FieldRefreshRequested(sx, sy, sz)) {
			patella::log::Warn("desync: the server moves a creature from stack position {} of [{},{},{}], where the client "
							   "has none (field already asked for again); field:{}",
				Position, abs_sx, abs_sy, abs_sz, FieldContents(Map, ObjectTypes.NoObject.Type, sx, sy, sz));
			Map.MapToWorld(&zx, &zy, &zz);
			SendRefreshField(zx, zy, zz);
			return;
		}
		std::stringstream Text;
		Text << "MoveCreature has been received for a coordinate where there is no creature anymore [bug0000017]";
		if (Object.Type != ObjectTypes.NoObject.Type) {
			if (Object.Type == UNKNOWNCREATURE)
				Text << " (UNKNOWNCREATURE, ";
			else if (Object.Type == OUTDATEDCREATURE)
				Text << " (OUTDATEDCREATURE, ";
			else if (Object.Type == CREATURE)
				Text << " (CREATURE, ";
			else
				Text << " (" << Object.Type << ", ";
			Text << Object.Data << ")";
		}
		Error = Text.str();
	} else {
		Creature = Creatures.GetCreature(Object.Data);
		if (Creature != nullptr) {
			if (!MoveCreature(*Creature, dx, dy, dz, Map.GetFirstObject(zx, zy, zz)))
				Error = "MoveCreature has been received for a coordinate where there is no bank as first object [bug0000484]";
		}
	}
	if (!Error.empty()) {
		std::stringstream Text;
		Text << " sx: " << sx << " sy: " << sy << " sz: " << sz << std::endl;
		Text << " Position: " << Position << std::endl;
		Text << " zx: " << zx << " zy: " << zy << " zz: " << zz << std::endl;
		Text << " dx: " << dx << " dy: " << dy << " dz: " << dz << std::endl;
		Text << " abs_sx: " << abs_sx << " abs_sy: " << abs_sy << " abs_sz: " << abs_sz << std::endl;
		Text << " abs_zx: " << abs_zx << " abs_zy: " << abs_zy << " abs_zz: " << abs_zz << std::endl;
		Text << " Start Cylinder (1): ";
		try {
			TObject Current = Map.GetFirstObject(sx, sy, sz);
			while (Current.Type != 0) {
				Text << " (" << Current.Type << "," << Current.Data << ")";
				Current = Map.GetNextObject();
			}
			Text << std::endl
				 << " Start Cylinder (2): ";
			for (int i = 0; i < 10; i++) {
				Current = Map.GetMapObject(sx, sy, sz, i);
				if (Current.Type == ObjectTypes.NoObject.Type)
					Text << "(-)";
				else
					Text << " (" << Current.Type << "," << Current.Data << ")";
			}
			Text << std::endl
				 << " Destination Cylinder (1): ";
			Current = Map.GetFirstObject(zx, zy, zz);
			while (Current.Type != 0) {
				Text << " (" << Current.Type << "," << Current.Data << ")";
				Current = Map.GetNextObject();
			}
			Text << std::endl
				 << " Destination Cylinder (2): ";
			for (int i = 0; i < 10; i++) {
				Current = Map.GetMapObject(zx, zy, zz, i);
				if (Current.Type == ObjectTypes.NoObject.Type)
					Text << "(-)";
				else
					Text << " (" << Current.Type << "," << Current.Data << ")";
			}
		} catch (TMyException &Exception) {
			Text << std::endl
				 << "Exception during cylinder looping: " << std::endl
				 << Exception.GetMessage();
		}
		if (Creature != nullptr) {
			Text << std::endl
				 << " ID: " << Creature->CreatureID << " Name: " << Creature->Name.Chars;
			Text << std::endl
				 << " RealX: " << Creature->RealX << " RealY: " << Creature->RealY << " RealZ: " << Creature->RealZ;
			Text << std::endl
				 << " DeltaX: " << Creature->DeltaX << " DeltaY: " << Creature->DeltaY;
		}
		patella::log::Error("desync: {}\n{}", Error, Text.str()); // Patella-Plus: the details, which the box leaves out
		throw TMYEXCEPTION(Error.c_str(), "", 0, "", 0, Text.str().c_str());
	}
	if (Map.DeleteObject(sx, sy, sz, Position)) {
		int x = sx;
		int y = sy;
		int z = sz;
		Map.MapToWorld(&x, &y, &z);
		SendRefreshField(x, y, z);
	}
	if (sz == Map.GetLevel())
		Map.UpdateAutomap(sx, sy);
	Map.AddObject(zx, zy, zz, Object);
	if (zz == Map.GetLevel())
		Map.UpdateAutomap(zx, zy);
}

void patella::TCommunication::ReceiveOpenContainer(int &Container)
{
	Container = Network.GetByte();
	const bool WasOpen = Inventory.IsContainerOpen(Container);
	const int LastType = WasOpen ? Inventory.GetContainerObject(Container).Type : 0;
	const int LastFirst = WasOpen ? Inventory.GetContainerFirst(Container) : 0;
	const int LastOpening = WasOpen ? Inventory.GetContainerOpening(Container) : 0;
	if (WasOpen)
		Inventory.CloseContainer(Container);
	const int Type = Network.GetWord();
	if (patella::HasContainerObjectData(Preferences().GetClientVersion()))
		static_cast<void>(ReadObjectData(Type)); // Patella-Plus: 8.00's data byte of the container itself
	TFixedString<40> Name;
	Network.GetString(patella::TSpan<char>(Name.Chars).first(30));
	const int Capacity = Network.GetByte();
	const bool HasParent = Network.GetByte() != 0;
	Inventory.OpenContainer(Container, TObject{Type, 0, 0}, Name, Capacity, HasParent);
	if (patella::HasContainerPages(Preferences().GetClientVersion())) {
		static_cast<void>(Network.GetByte()); // whether objects may be put in
		const bool HasPages = Network.GetByte() != 0;
		const int Total = Network.GetWord();
		const int First = Network.GetWord();
		Inventory.SetContainerPage(Container, HasPages, Total, First);
		// A server may send a page again for each change on it: the window stays where it is scrolled to.
		if (WasOpen && HasPages && Type == LastType && First == LastFirst)
			Inventory.KeepContainerOpening(Container, LastOpening);
	}
	const int Count = Network.GetByte();
	for (int i = 0; i < Count; i++) {
		const int ObjectType = Network.GetWord();
		int Data = 0;
		Data = ReadObjectData(ObjectType);
		Inventory.AppendContainerObject(Container, TObject{ObjectType, (int)Data, 0});
	}
}

void patella::TCommunication::ReceiveCloseContainer(int &Container)
{
	Container = Network.GetByte();
	if (Inventory.IsContainerOpen(Container))
		Inventory.CloseContainer(Container);
}

void patella::TCommunication::ReceiveContainerAddObject()
{
	int Container = 0;
	int Type = 0;
	Container = Network.GetByte();
	const bool Pages = patella::HasContainerPages(Preferences().GetClientVersion());
	const int Place = Pages ? Network.GetWord() : 0;
	Type = Network.GetWord();
	int Data = 0;
	Data = ReadObjectData(Type);
	if (Pages) {
		if (Inventory.IsContainerOpen(Container))
			Inventory.InsertContainerObjectAt(Container, Place, TObject{Type, Data, 0});
		return;
	}
	if (Inventory.IsContainerOpen(Container))
		Inventory.InsertContainerObject(Container, TObject{Type, (int)Data, 0});
}

void patella::TCommunication::ReceiveContainerChangeObject()
{
	int Container = 0;
	int Type = 0;
	Container = Network.GetByte();
	const bool Pages = patella::HasContainerPages(Preferences().GetClientVersion());
	int Position = Pages ? Network.GetWord() : Network.GetByte();
	Type = Network.GetWord();
	int Data = 0;
	Data = ReadObjectData(Type);
	if (Pages && Inventory.IsContainerOpen(Container))
		Position -= Inventory.GetContainerFirst(Container);
	if (Inventory.IsContainerOpen(Container))
		Inventory.ChangeContainerObject(Container, Position, TObject{Type, (int)Data, 0});
}

void patella::TCommunication::ReceiveContainerDeleteObject()
{
	int Container = 0;
	int Position = 0;
	Container = Network.GetByte();
	if (patella::HasContainerPages(Preferences().GetClientVersion())) {
		Position = Network.GetWord();
		const int Type = Network.GetWord();
		const TObject Next{Type, Type != 0 ? ReadObjectData(Type) : 0, 0};
		if (Inventory.IsContainerOpen(Container))
			Inventory.DeleteContainerObjectAt(Container, Position, Type != 0 ? &Next : nullptr);
		return;
	}
	Position = Network.GetByte();
	if (Inventory.IsContainerOpen(Container)) {
		if (Inventory.DeleteContainerObject(Container, Position))
			SendRefreshContainer(Container);
	}
}

void patella::TCommunication::ReceiveInventoryObject()
{
	int Position = 0;
	int Type = 0;
	Position = Network.GetByte();
	Type = Network.GetWord();
	int Data = 0;
	Data = ReadObjectData(Type);
	if (Position > BODY_POSITIONS && patella::HasPackets1098(Preferences().GetClientVersion())) {
		if (Position == STORE_INBOX_POSITION)
			StoreInbox = Type; // Patella-Plus: 10.98's
		return;
	}
	Inventory.SetBodyObject(Position, TObject{Type, (int)Data, 0});
}

void patella::TCommunication::ReceiveDeleteInventoryObject()
{
	int Position = 0;
	Position = Network.GetByte();
	if (Position > BODY_POSITIONS && patella::HasPackets1098(Preferences().GetClientVersion())) {
		if (Position == STORE_INBOX_POSITION)
			StoreInbox = 0; // Patella-Plus: 10.98's
		return;
	}
	Inventory.DeleteBodyObject(Position);
}

void patella::TCommunication::ReceiveOwnTrade()
{
	TFixedString<40> Name;
	Network.GetString(patella::TSpan<char>(Name.Chars).first(30));
	Inventory.SetOwnOffer(Name);
	const int Count = Network.GetByte();
	for (int i = 0; i < Count; i++) {
		const int Type = Network.GetWord();
		int Data = 0;
		Data = ReadObjectData(Type);
		Inventory.AddOwnOfferObject(TObject{Type, (int)Data, 0});
	}
}

void patella::TCommunication::ReceiveCounterTrade()
{
	TFixedString<40> Name;
	Network.GetString(patella::TSpan<char>(Name.Chars).first(30));
	const bool Open = Inventory.SetCounterOffer(Name);
	const int Count = Network.GetByte();
	for (int i = 0; i < Count; i++) {
		const int Type = Network.GetWord();
		int Data = 0;
		Data = ReadObjectData(Type);
		if (Open)
			Inventory.AddCounterOfferObject(TObject{Type, (int)Data, 0});
	}
}

void patella::TCommunication::ReceiveCloseTrade()
{
	Inventory.ClearOffers();
}

void patella::TCommunication::ReceiveWorldLight()
{
	const int Brightness = Network.GetByte();
	const int Color = Network.GetByte();
	Map.SetAmbientLight(Brightness, Color);
}

void patella::TCommunication::ReceiveMagicEffect()
{
	int rx = 0;
	int ry = 0;
	int rz = 0;
	rx = Network.GetWord();
	ry = Network.GetWord();
	rz = Network.GetByte();
	Map.WorldToMap(&rx, &ry, &rz);
	const int Effect = Network.GetByte();
	Map.AddGraphicalEffect(rx, ry, rz, Effect);
}

void patella::TCommunication::ReceiveAnimatedText()
{
	int rx = 0;
	int ry = 0;
	int rz = 0;
	rx = Network.GetWord();
	ry = Network.GetWord();
	rz = Network.GetByte();
	Map.WorldToMap(&rx, &ry, &rz);
	const int Color = Network.GetByte();
	TFixedString<24> Text;
	Network.GetString(patella::TSpan<char>(Text.Chars).first(10));
	Map.AddTextualEffect(rx, ry, rz, Color, Text);
}

void patella::TCommunication::ReceiveDistanceEffect()
{
	int sx = 0;
	int sy = 0;
	int sz = 0;
	sx = Network.GetWord();
	sy = Network.GetWord();
	sz = Network.GetByte();
	Map.WorldToMap(&sx, &sy, &sz);
	int dx = Network.GetWord();
	int dy = Network.GetWord();
	int dz = Network.GetByte();
	Map.WorldToMap(&dx, &dy, &dz);
	const int Effect = Network.GetByte();
	Map.AddMissileEffect(sx, sy, sz, dx, dy, dz, Effect);
}

void patella::TCommunication::ReceiveCreatureMark()
{
	uint32 CreatureID = 0;
	CreatureID = Network.GetQuad();
	TCreature *Creature = Creatures.GetCreature(CreatureID);
	if (Creature != nullptr) {
		const int Value = Network.GetByte();
		Creature->SetMark(Value);
		return;
	}
	Network.GetByte();
}

void patella::TCommunication::ReceiveCreatureHealth()
{
	uint32 CreatureID = 0;
	CreatureID = Network.GetQuad();
	TCreature *Creature = Creatures.GetCreature(CreatureID);
	if (Creature != nullptr) {
		const int Value = Network.GetByte();
		Creature->Health = Value;
		return;
	}
	Network.GetByte();
}

void patella::TCommunication::ReceiveCreatureLight()
{
	uint32 CreatureID = 0;
	CreatureID = Network.GetQuad();
	TCreature *Creature = Creatures.GetCreature(CreatureID);
	if (Creature != nullptr) {
		Creature->LightStrength = Network.GetByte();
		Creature->LightColor = Network.GetByte();
		return;
	}
	Network.GetByte();
	Network.GetByte();
}

void patella::TCommunication::ReceiveCreatureOutfit()
{
	uint32 CreatureID = 0;
	CreatureID = Network.GetQuad();
	TCreature *Creature = Creatures.GetCreature(CreatureID);
	if (patella::HasMounts(Preferences().GetClientVersion())) { // Patella-Plus
		TCreature Skipped{};
		ReadOutfit1098(Creature != nullptr ? *Creature : Skipped);
		return;
	}
	const int Type = Network.GetWord();
	if (Creature == nullptr) {
		if (Type != 0) {
			Network.GetByte();
			Network.GetByte();
			Network.GetByte();
			Network.GetByte();
			static_cast<void>(ReadAddons());
			return;
		}
		Network.GetWord();
		return;
	}
	Creature->OutfitType = Type;
	if (Type != 0) {
		Creature->Colors[0] = Network.GetByte();
		Creature->Colors[1] = Network.GetByte();
		Creature->Colors[2] = Network.GetByte();
		Creature->Colors[3] = Network.GetByte();
		Creature->Addons = ReadAddons(Creature->OutfitType);
		return;
	}
	Creature->Colors[0] = Network.GetWord();
	Creature->Addons = 0;
}

void patella::TCommunication::ReceiveCreatureSpeed()
{
	uint32 CreatureID = 0;
	CreatureID = Network.GetQuad();
	TCreature *Creature = Creatures.GetCreature(CreatureID);
	if (patella::HasMounts(Preferences().GetClientVersion()))
		static_cast<void>(Network.GetWord()); // Patella-Plus: 10.98's speed without spells and equipment
	if (Creature != nullptr) {
		const int Value = Network.GetWord();
		Creature->Speed = Value;
		return;
	}
	Network.GetWord();
}

void patella::TCommunication::ReceiveCreatureSkull()
{
	uint32 CreatureID = 0;
	CreatureID = Network.GetQuad();
	TCreature *Creature = Creatures.GetCreature(CreatureID);
	if (Creature != nullptr) {
		const int Skull = Network.GetByte();
		Creature->SetSkull(Skull, true);
		Creatures.NotifySkull(Creature->PKFlag);
		return;
	}
	Network.GetByte();
}

void patella::TCommunication::ReceiveCreatureShield()
{
	uint32 CreatureID = 0;
	CreatureID = Network.GetQuad();
	TCreature *Creature = Creatures.GetCreature(CreatureID);
	if (Creature != nullptr) {
		const int Value = Network.GetByte();
		Creature->PARTYFlag = Value;
		return;
	}
	Network.GetByte();
}

// Patella-Plus: 8.60's creature unpassable (Tibia.exe 8.60 FUN_00411770): 0 lets the player walk through it.
void patella::TCommunication::ReceiveCreatureUnpassable()
{
	const uint32 CreatureID = Network.GetQuad();
	TCreature *Creature = Creatures.GetCreature(CreatureID);
	const int Value = Network.GetByte();
	if (Creature != nullptr)
		Creature->Unpassable = Value != 0;
}

// Patella-Plus: 10.98's frame around a creature: one that goes after a second, or one that stays until 0xff takes it away.
void patella::TCommunication::ReceiveCreatureFrame()
{
	const uint32 CreatureID = Network.GetQuad();
	const bool IsShort = Network.GetByte() == 1;
	const int Color = Network.GetByte();
	TCreature *Creature = Creatures.GetCreature(CreatureID);
	if (Creature == nullptr)
		return;
	if (IsShort)
		Creature->SetMark(Color);
	else
		Creature->PermanentMark = Color == 0xff ? 0 : Color + 1;
}

void patella::TCommunication::ReceiveCreatureHelpers()
{
	const uint32 CreatureID = Network.GetQuad();
	const int Helpers = Network.GetWord();
	TCreature *Creature = Creatures.GetCreature(CreatureID);
	if (Creature != nullptr)
		Creature->Helpers = Helpers;
}

void patella::TCommunication::ReceiveCreatureType()
{
	const uint32 CreatureID = Network.GetQuad();
	const int Type = Network.GetByte();
	TCreature *Creature = Creatures.GetCreature(CreatureID);
	if (Creature != nullptr)
		Creature->CreatureType = Type;
}

void patella::TCommunication::ReceiveFightModes()
{
	static_cast<void>(Network.GetByte());
	static_cast<void>(Network.GetByte());
	static_cast<void>(Network.GetByte());
	PvpMode = static_cast<uint8>((std::min)(static_cast<int>(Network.GetByte()), 3)); // the other three are the player's own settings, which the client told the server
}

// Patella-Plus: 10.98's packets that Control.cpp does not know, also those the client reads but does not show: false for a packet it does not know.
bool patella::TCommunication::ReceiveUnshown(int Type)
{
	const auto Skip = [this](int Bytes) {
		for (int i = 0; i < Bytes; i++)
			static_cast<void>(Network.GetByte());
	};
	const auto SkipText = [this] { const std::unique_ptr<char[]> Text(Network.GetString()); };
	switch (Type) {
	case GAME_RECEIVE_GAMEMASTER_STATE: Skip(2); return true;
	case GAME_RECEIVE_BLESSINGS: IsBlessed = (Network.GetWord() & 1) != 0; return true;
	case GAME_RECEIVE_SWITCH_PRESET: Skip(4); return true;
	case GAME_RECEIVE_PREMIUM_TRIGGER: Skip(Network.GetByte()); return true;
	case GAME_RECEIVE_PLAYER_BASIC_DATA: ReceiveBasicData(); return true;
	case GAME_RECEIVE_SPELL_COOLDOWN:
	case GAME_RECEIVE_SPELL_GROUP_COOLDOWN: {
		const int Number = Network.GetByte();
		PlayerState.StartCooldown(Type == GAME_RECEIVE_SPELL_GROUP_COOLDOWN, Number, Network.GetQuad());
		return true;
	}
	case GAME_RECEIVE_MULTI_USE_COOLDOWN: Skip(4); return true;
	case GAME_RECEIVE_STORE_LINK: Skip(1); return true;
	case GAME_RECEIVE_WAIT: Skip(2); return true;
	case GAME_RECEIVE_UNJUSTIFIED_POINTS: ReceiveUnjustifiedPoints(); return true;
	case GAME_RECEIVE_PVP_SITUATIONS: Skip(1); return true;
	case GAME_RECEIVE_COIN_BALANCE:
		if (Network.GetByte() == 1)
			ReadCoins();
		return true;
	case GAME_RECEIVE_STORE_ERROR: ReceiveStoreAnswer(false); return true;
	case GAME_RECEIVE_PURCHASE_DATA: ReceivePurchaseData(); return true;
	case GAME_RECEIVE_UPDATING_BALANCE:
		Store.IsUpdating = Network.GetByte() != 0;
		Store.Changes++;
		return true;
	case GAME_RECEIVE_CHANNEL_EVENT:
		Skip(2);
		SkipText();
		Skip(1);
		return true;
	case GAME_RECEIVE_OBJECT_INFO:
		for (int i = Network.GetByte(); i > 0; i--) {
			Skip(3);
			SkipText();
		}
		return true;
	case GAME_RECEIVE_PLAYER_INVENTORY:
		for (int i = Network.GetWord(); i > 0; i--)
			Skip(5);
		return true;
	case GAME_RECEIVE_SERVER_DIALOG: ReceiveServerDialog(); return true;
	case GAME_RECEIVE_MARKET_ENTER: ReceiveMarketEnter(); return true;
	case GAME_RECEIVE_MARKET_LEAVE: Market = {}; return true;
	case GAME_RECEIVE_MARKET_DETAIL: ReceiveMarketDetail(); return true;
	case GAME_RECEIVE_MARKET_BROWSE: ReceiveMarketBrowse(); return true;
	case GAME_RECEIVE_STORE: ReceiveStore(); return true;
	case GAME_RECEIVE_STORE_OFFERS: ReceiveStoreOffers(); return true;
	case GAME_RECEIVE_TRANSACTION_HISTORY: ReceiveStoreHistory(); return true;
	case GAME_RECEIVE_STORE_SUCCESS: ReceiveStoreAnswer(true); return true;
	default: return false;
	}
}

void patella::TCommunication::ReceiveEditText()
{
	// NOLINTNEXTLINE(cppcoreguidelines-owning-memory): a block of the message queue (AddMessage), freed by its reader
	uint32 *Info = new uint32[3];
	Info[0] = Network.GetQuad();
	Info[1] = Network.GetWord();
	if (patella::HasObjectMarks(Preferences().GetClientVersion()))
		static_cast<void>(ReadObjectData(static_cast<int>(Info[1]))); // Patella-Plus: 10.98 sends the whole object
	Info[2] = Network.GetWord();
	char *Text = Network.GetString();
	char *Writer = Network.GetString();
	if (patella::HasWritingDate(Preferences().GetClientVersion())) {
		// Patella-Plus: 8.00's date of the writing, shown after the writer's name ("written by <writer> on <date>").
		char *Date = Network.GetString();
		if (Writer[0] != 0 && Date[0] != 0) {
			const std::size_t WriterLength = strlen(Writer);
			const std::size_t DateLength = strlen(Date);
			// NOLINTNEXTLINE(cppcoreguidelines-owning-memory): replaces Writer in the message queue's block
			char *Both = new char[WriterLength + 4 + DateLength + 1];
			memcpy(Both, Writer, WriterLength);
			memcpy(Both + WriterLength, " on ", 4);
			memcpy(Both + WriterLength + 4, Date, DateLength + 1);
			delete[] Writer; // NOLINT(cppcoreguidelines-owning-memory): GetString's block
			Writer = Both;
		}
		delete[] Date; // NOLINT(cppcoreguidelines-owning-memory): GetString's block
	}
	// NOLINTNEXTLINE(cppcoreguidelines-owning-memory): a block of the message queue (AddMessage), freed by its reader
	char **Strings = new char *[2];
	Strings[0] = Writer;
	Strings[1] = Text;
	Interaction().AddMessage(MESSAGE_TEXT_DIALOG, reinterpret_cast<std::intptr_t>(Info),
		reinterpret_cast<std::intptr_t>(Strings));
}

void patella::TCommunication::ReceiveEditHouseText()
{
	// NOLINTNEXTLINE(cppcoreguidelines-owning-memory): a block of the message queue (AddMessage), freed by its reader
	uint32 *Info = new uint32[2];
	Info[0] = Network.GetByte();
	Info[1] = Network.GetQuad();
	const char *Text = Network.GetString();
	Interaction().AddMessage(MESSAGE_EDIT_LIST_DIALOG, reinterpret_cast<std::intptr_t>(Info),
		reinterpret_cast<std::intptr_t>(Text));
}

// Patella-Plus: 10.98's statistics. The client keeps experience as an int: more is shown as the highest one.
void patella::TCommunication::ReceivePlayerStats1098()
{
	const int Health = Network.GetWord();
	const int MaxHealth = Network.GetWord();
	const int Capacity = static_cast<int>(Network.GetQuad());
	static_cast<void>(Network.GetQuad()); // the whole capacity
	const std::uint64_t Low = Network.GetQuad();
	const std::uint64_t Experience = Low | static_cast<std::uint64_t>(Network.GetQuad()) << 32;
	const int Level = Network.GetWord();
	const int LevelPercent = Network.GetByte();
	TPlayerDetails Details = PlayerState.GetDetails();
	std::int64_t Rate = 0;
	for (int i = 0; i < 4; i++) // the usual rate, and what a voucher, a low level and the store add
		Rate += Network.GetWord();
	Details.ExperienceRate = static_cast<int>(Rate * Network.GetWord() / 100); // the stamina's part
	const int Mana = Network.GetWord();
	const int MaxMana = Network.GetWord();
	const int MagicLevel = Network.GetByte();
	Details.BaseMagicLevel = Network.GetByte();
	const int MagicLevelPercent = Network.GetByte();
	const int Soul = Network.GetByte();
	PlayerState.SetStamina(Network.GetWord());
	Details.BaseSpeed = Network.GetWord();
	Details.Food = Network.GetWord();
	Details.OfflineTraining = Network.GetWord();
	const int Boost = Network.GetWord(); // the seconds left of the one from the Store
	Details.CanBoost = Network.GetByte() != 0 && Boost == 0;
	PlayerState.SetDetails(Details);
	PlayerState.SetHealth(Health, MaxHealth);
	PlayerState.SetCapacityHundredths(Capacity);
	PlayerState.SetMana(Mana, MaxMana);
	PlayerState.SetSoul(Soul);
	PlayerState.SetExperience(static_cast<int>((std::min)(Experience, std::uint64_t{INT_MAX})), Level, LevelPercent);
	PlayerState.SetMagicLevel(MagicLevel, MagicLevelPercent);
	PlayerState.NoteStats();
}

void patella::TCommunication::ReceivePlayerStats()
{
	if (patella::HasStats1098(Preferences().GetClientVersion())) {
		ReceivePlayerStats1098();
		return;
	}
	const int Health = Network.GetWord();
	const int MaxHealth = Network.GetWord();
	// Patella-Plus: 8.60's capacity is a quad in 1/100 oz (Tibia.exe 8.60 FUN_00411d00), shown in whole ounces.
	const bool Hundredths = patella::HasCapacityHundredths(Preferences().GetClientVersion());
	const int Capacity = Hundredths ? static_cast<int>(Network.GetQuad()) : Network.GetWord();
	const uint32 Experience = Network.GetQuad();
	const int Level = Network.GetWord();
	const int LevelPercent = Network.GetByte();
	const int Mana = Network.GetWord();
	const int MaxMana = Network.GetWord();
	const int MagicLevel = Network.GetByte();
	const int MagicLevelPercent = Network.GetByte();
	const int Soul = Network.GetByte();
	if (patella::HasStamina(Preferences().GetClientVersion()))
		PlayerState.SetStamina(Network.GetWord()); // Patella-Plus: 8.00's stamina in minutes
	PlayerState.SetHealth(Health, MaxHealth);
	if (Hundredths)
		PlayerState.SetCapacityHundredths(Capacity);
	else
		PlayerState.SetCapacity(Capacity);
	PlayerState.SetMana(Mana, MaxMana);
	PlayerState.SetSoul(Soul);
	PlayerState.SetExperience(Experience, Level, LevelPercent);
	PlayerState.SetMagicLevel(MagicLevel, MagicLevelPercent);
	PlayerState.NoteStats(); // Patella-Plus
}

void patella::TCommunication::ReceivePlayerSkills()
{
	int i;
	if (patella::HasStats1098(Preferences().GetClientVersion())) {
		// Patella-Plus: 10.98's: each with its value without spells and equipment, then six without a percentage (critical hits, leech).
		TPlayerDetails Details = PlayerState.GetDetails();
		for (i = 0; i < 13; i++) {
			const int Level = Network.GetWord();
			const int Base = Network.GetWord();
			if (i < SKILLS) {
				Details.BaseSkills[i] = Base;
				PlayerState.SetSkill(i, Level, Network.GetByte());
			} else {
				Details.Bonuses[i - SKILLS] = Level;
			}
		}
		PlayerState.SetDetails(Details);
		PlayerState.NoteSkills();
		return;
	}
	for (i = 0; i < 7; i++) {
		const int Level = Network.GetByte();
		const int Percent = Network.GetByte();
		PlayerState.SetSkill(i, Level, Percent);
	}
	PlayerState.NoteSkills(); // Patella-Plus
}

void patella::TCommunication::ReceivePlayerIcons()
{
	// Patella-Plus: 8.00's icons are a word (bit 8: drowning).
	const int Icons = patella::HasStateWord(Preferences().GetClientVersion()) ? Network.GetWord() : Network.GetByte();
	PlayerState.SetState(Icons);
}

// Patella-Plus: 8.60's carries a sequence number: the attack ends only for 0 or the number of the last attack or
// follow sent (Tibia.exe 8.60 FUN_004122d0), not for an older one.
void patella::TCommunication::ReceiveCancelAttack()
{
	if (patella::HasAttackSequence(Preferences().GetClientVersion())) {
		const uint32 Sequence = Network.GetQuad();
		if (Sequence != 0 && Sequence != AttackSequence)
			return;
	}
	Creatures.SetAttackID(0);
}

namespace {
// Patella-Plus: 8.60 masks the links of every received talk and text message (Tibia.exe 8.60 FUN_00412480,
// FUN_00413a80: FUN_00520ff0).
void MaskReceivedLinks(char *Text)
{
	if (patella::HasLinkMasking(Preferences().GetClientVersion()))
		Interaction().MaskLinks(Text);
}
} // namespace

void patella::TCommunication::ReceiveTalk()
{
	int Mode = TALK_SAY;
	int Channel = 0;
	const uint32 StatementID = Network.GetQuad();
	TFixedString<36> Name;
	Network.GetString(patella::TSpan<char>(Name.Chars).first(30));
	int Level = 0; // Patella-Plus: 8.00's speaker level, shown after the name in the console
	if (patella::HasSpeakerLevel(Preferences().GetClientVersion()))
		Level = Network.GetWord();
	const int WireMode = Network.GetByte(); // Patella-Plus: the packet's number, Mode Talk.h's
	Mode = ReceivedTalkMode(WireMode);
	TFixedString<632> Text;
	int Time = 0;
	int TargetChannel = -1;
	switch (Mode) {
	case TALK_SAY:
	case TALK_WHISPER:
	case TALK_YELL:
	case TALK_NPC_FROM: {
		// Patella-Plus: 10.98's 11 is an NPC's line without a place, only for the NPCs tab.
		const bool HasPlace = WireMode != 11 || !patella::UsesTalkModes1098(Preferences().GetClientVersion());
		const int x = HasPlace ? Network.GetWord() : 0;
		const int y = HasPlace ? Network.GetWord() : 0;
		const int z = HasPlace ? Network.GetByte() : 0;
		Network.GetString(patella::TSpan<char>(Text.Chars).first(512));
		MaskReceivedLinks(Text.Chars);
		if (Talk().IsIgnored(Mode, Name, -1)) {
			Talk().StartThrottle();
			return;
		}
		if (HasPlace)
			Talk().AddTalkbox(Mode, Name, x, y, z, Text);
		if (Mode == TALK_NPC_FROM) {
			// Patella-Plus: 8.60's NPC talks in the NPCs tab, which opens when there is none (Tibia.exe 8.60
			// FUN_0054e820: FUN_0054d5c0(5, 4, NULL, 0xfffe) and message 0x37).
			if (Talk().GetTextBuffer(TALK_NPC_FROM, nullptr, TALK_NPC_CHANNEL) == nullptr) {
				Talk().CreateTextBuffer(TALK_NPC_FROM, TALK_NPC_TO, nullptr, TALK_NPC_CHANNEL);
				Interaction().AddMessage(MESSAGE_OPEN_NPC_CHANNEL, 0, 0);
			}
			// Each line brings the tab to the front, from any other one (Tibia.exe 8.60 FUN_00412480).
			Interaction().AddMessage(MESSAGE_OPEN_NPC_CHANNEL, 1, 0);
			TargetChannel = TALK_NPC_CHANNEL;
		}
		break;
	}
	case TALK_PRIVATE_MESSAGE:
	case TALK_GAMEMASTER_BROADCAST:
	case TALK_GAMEMASTER_MESSAGE:
		Network.GetString(patella::TSpan<char>(Text.Chars).first(512));
		MaskReceivedLinks(Text.Chars);
		if (Talk().IsIgnored(Mode, Name, -1)) {
			Talk().StartThrottle();
			return;
		}
		Talk().AddTalkbox(Mode, Name, 0, 0, 0, Text);
		break;
	case TALK_CHANNEL_CALL:
	case TALK_GAMEMASTER_CHANNELCALL:
	case TALK_ORANGE_CHANNELCALL:
	case TALK_ANONYMOUS_CHANNELCALL:
	case TALK_CHANNEL_MESSAGE: // Patella-Plus: 8.60's
		Channel = Network.GetWord();
		Network.GetString(patella::TSpan<char>(Text.Chars).first(512));
		MaskReceivedLinks(Text.Chars);
		if (Talk().IsIgnored(Mode, Name, -1)) {
			Talk().StartThrottle();
			return;
		}
		TargetChannel = Channel;
		break;
	case TALK_GAMEMASTER_REQUEST:
		Time = -(int)Network.GetQuad();
		Network.GetString(patella::TSpan<char>(Text.Chars).first(512));
		MaskReceivedLinks(Text.Chars);
		break;
	case TALK_GAMEMASTER_ANSWER:
	case TALK_PLAYER_ANSWER:
		Network.GetString(patella::TSpan<char>(Text.Chars).first(512));
		MaskReceivedLinks(Text.Chars);
		break;
	case TALK_ANIMAL_LOW:
	case TALK_ANIMAL_LOUD: {
		const int x = Network.GetWord();
		const int y = Network.GetWord();
		const int z = Network.GetByte();
		Network.GetString(patella::TSpan<char>(Text.Chars).first(512));
		MaskReceivedLinks(Text.Chars);
		if (!Talk().IsIgnored(Mode, Name, -1)) {
			Talk().AddTalkbox(Mode, Name, x, y, z, Text);
			Mods().Talk(Mode, Name, Level, TargetChannel, Text); // Patella-Plus
			return;
		}
		Talk().StartThrottle();
		return;
	}
	default:
		TERROR1_REASON("unknown talk mode", WireMode, "[bug0000649]");
	}
	// Patella-Plus: only noted here, the mods get it in ProcessEvents; without the name where AddConsoleText shows none.
	if (Mode == TALK_ANONYMOUS_CHANNELCALL || Mode == TALK_CHANNEL_MESSAGE)
		Mods().Talk(Mode, nullptr, 0, TargetChannel, Text);
	else
		Mods().Talk(Mode, Name, Level, TargetChannel, Text);
	Talk().AddConsoleText(StatementID, Text, Mode, Name, TargetChannel, Time, Level);
}

void patella::TCommunication::ReceiveChannelList()
{
	int Count = 0;
	Count = Network.GetByte();
	// NOLINTNEXTLINE(cppcoreguidelines-owning-memory): a block of the message queue (AddMessage), freed by its reader
	int *Channels = new int[Count + 1];
	char *Names = nullptr;
	if (Count != 0)
		// NOLINTNEXTLINE(cppcoreguidelines-owning-memory): a block of the message queue (AddMessage), freed by its reader
		Names = new char[Count * 30];
	Channels[0] = Count;
	for (int i = 0; i < Count; i++) {
		Channels[i + 1] = Network.GetWord();
		Network.GetString(patella::TSpan<char>(Names + i * 30, 30));
	}
	Interaction().AddMessage(MESSAGE_NEW_CHANNEL_DIALOG, reinterpret_cast<std::intptr_t>(Channels), reinterpret_cast<std::intptr_t>(Names));
}

// Patella-Plus: 10.98 names a channel's members and those who are invited.
void patella::TCommunication::SkipChannelMembers()
{
	if (!patella::UsesTalkModes1098(Preferences().GetClientVersion()))
		return;
	for (int List = 0; List < 2; List++)
		for (int i = Network.GetWord(); i > 0; i--)
			const std::unique_ptr<char[]> Name(Network.GetString());
}

void patella::TCommunication::ReceiveOpenChannel()
{
	int ChannelID = 0;
	ChannelID = Network.GetWord();
	// NOLINTNEXTLINE(cppcoreguidelines-owning-memory): a block of the message queue (AddMessage), freed by its reader
	char *Name = new char[30];
	Network.GetString(patella::TSpan<char>(Name, 30));
	SkipChannelMembers();
	Interaction().AddMessage(MESSAGE_OPEN_CHANNEL, ChannelID, reinterpret_cast<std::intptr_t>(Name));
}

void patella::TCommunication::ReceiveOpenPrivateConversation()
{
	// NOLINTNEXTLINE(cppcoreguidelines-owning-memory): a block of the message queue (AddMessage), freed by its reader
	char *Name = new char[30];
	Network.GetString(patella::TSpan<char>(Name, 30));
	Interaction().AddMessage(MESSAGE_OPEN_PRIVATE_CONVERSATION, 0, reinterpret_cast<std::intptr_t>(Name));
}

void patella::TCommunication::ReceiveRuleViolationChannel()
{
	int ChannelID = 0;
	ChannelID = Network.GetWord();
	const TTalkBuffer *Channel = Talk().CreateTextBuffer(TALK_GAMEMASTER_REQUEST, TALK_SAY, nullptr, ChannelID);
	if (Channel == nullptr)
		Channel = Talk().GetTextBuffer(TALK_GAMEMASTER_REQUEST, nullptr, -1);
	Interaction().AddMessage(MESSAGE_RULE_VIOLATION_CHANNEL, reinterpret_cast<std::intptr_t>(Channel), 0);
}

void patella::TCommunication::ReceiveRemoveRuleViolation()
{
	TFixedString<44> Name;
	Network.GetString(patella::TSpan<char>(Name.Chars).first(30));
	TTalkBuffer *Channel = Talk().GetTextBuffer(TALK_GAMEMASTER_REQUEST, nullptr, -1);
	if (Channel != nullptr) {
		Channel->cursor = Channel->first;
		TTalkLine *Statement = Channel->first;
		while (Statement != nullptr) {
			TTalkLine *Current = Statement;
			Statement = Channel->GetNext();
			if (CompareStrings(Current->Addressee, Name, -1) == 0) {
				Channel->Remove(Current);
			}
		}
		Talk().SetConsoleChanged();
	}
}

void patella::TCommunication::ReceiveCancelRuleViolation()
{
	TFixedString<44> Name;
	Network.GetString(patella::TSpan<char>(Name.Chars).first(30));
	TTalkBuffer *Channel = Talk().GetTextBuffer(TALK_PLAYER_ANSWER, Name, -1);
	if (Channel != nullptr) {
		TFixedString<444> Text;
		Text.Format("{} has finished the request.", Name);
		Talk().AddTextBufferLine(Channel, 0, Text, TALK_ADMIN_MESSAGE, nullptr, 0);
		Channel->SetWriteEnabled(false);
	}
}

void patella::TCommunication::ReceiveLockRuleViolation()
{
	TTalkBuffer *Channel = Talk().GetTextBuffer(TALK_GAMEMASTER_ANSWER, nullptr, -1);
	if (Channel != nullptr) {
		const char *Text = TextRequestClosed;
		Talk().AddTextBufferLine(Channel, 0, Text, TALK_ADMIN_MESSAGE, nullptr, 0);
		Channel->SetWriteEnabled(false);
	}
}

void patella::TCommunication::ReceiveOwnChannel()
{
	int ChannelID = 0;
	ChannelID = Network.GetWord();
	// NOLINTNEXTLINE(cppcoreguidelines-owning-memory): a block of the message queue (AddMessage), freed by its reader
	char *Name = new char[40];
	Network.GetString(patella::TSpan<char>(Name, 40));
	SkipChannelMembers();
	OwnChannel = ChannelID;
	Interaction().AddMessage(MESSAGE_OPEN_OWN_CHANNEL, ChannelID, reinterpret_cast<std::intptr_t>(Name));
}

void patella::TCommunication::ReceiveCloseChannel()
{
	int ChannelID = 0;
	ChannelID = Network.GetWord();
	TTalkBuffer *Channel = Talk().GetTextBuffer(TALK_CHANNEL_CALL, nullptr, ChannelID);
	if (Channel != nullptr) {
		const char *Text = TextChannelClosed;
		Talk().AddTextBufferLine(Channel, 0, Text, TALK_ADMIN_MESSAGE, nullptr, 0);
		Channel->SetWriteEnabled(false);
	}
}

// Patella-Plus: the classes are Talk.h's after ReceivedTalkMode; 8.60 numbers them three higher, up to 29 (Tibia.exe
// 8.60 FUN_00413a80), 7.72 and 8.00 up to 26.
void patella::TCommunication::ReceiveTextMessage()
{
	int WireMode = TALK_NONE;
	WireMode = Network.GetByte();
	const bool Modes1098 = patella::UsesTalkModes1098(Preferences().GetClientVersion());
	const int BeyondLast = Modes1098 ? 44 : patella::UsesTalkModes860(Preferences().GetClientVersion()) ? 30
																										: TALK_NPC_TO;
	PATELLA_ASSERT_VALUES(WireMode>=0&&WireMode<BeyondLast, WireMode);
	int Mode = ReceivedTalkMode(WireMode);
	int Channel = -1;
	if (Modes1098) {
		if (Mode == -1)
			TERROR1("unknown message mode", WireMode);
		if (WireMode == 6 || In(WireMode, 33, 35)) {
			// Shown in the channel's tab; without one it is a message as any other.
			Channel = Network.GetWord();
			if (Talk().GetTextBuffer(TALK_CHANNEL_CALL, nullptr, Channel) != nullptr)
				Mode = TALK_CHANNEL_MESSAGE;
			else
				Channel = -1;
		} else if (In(WireMode, 23, 29) || WireMode == 43) {
			// Numbers over a field: damage (what it did to the health, then to the mana), healing, experience.
			int rx = Network.GetWord();
			int ry = Network.GetWord();
			int rz = Network.GetByte();
			Map.WorldToMap(&rx, &ry, &rz);
			for (int Numbers = WireMode == 23 || WireMode == 24 || WireMode == 27 ? 2 : 1; Numbers > 0; Numbers--) {
				const uint32 Number = Network.GetQuad();
				const int Color = Network.GetByte();
				if (Number != 0)
					Map.AddNumberEffect(rx, ry, rz, Color, Number);
			}
		}
	}
	TFixedString<632> Text;
	Network.GetString(patella::TSpan<char>(Text.Chars).first(512));
	MaskReceivedLinks(Text.Chars);
	if (Mode == TALK_NONE && Modes1098)
		return; // Patella-Plus: 10.98's 42 shows nothing
	if (Channel != -1) {
		Mods().Talk(Mode, nullptr, 0, Channel, Text);
		Talk().AddConsoleText(0, Text, Mode, nullptr, Channel, 0);
		return;
	}
	Mods().ServerText(Mode, Text); // Patella-Plus
	if (Mode == TALK_ADMIN_MESSAGE || Mode == TALK_EVENT_MESSAGE || Mode == TALK_INFO_MESSAGE)
		Talk().AddMessageTalkbox(Mode, Text);
	// Patella-Plus: of 10.98's status messages only 30 comes on the status line, the ones with numbers do not.
	if (Mode == TALK_STATUS_ONLY_MESSAGE || (Mode == TALK_STATUS_MESSAGE && (!Modes1098 || WireMode == 30)) || Mode == TALK_EVENT_STATUS_MESSAGE)
		Talk().SetStatusMessage(Text, false);
	if (Mode != TALK_STATUS_ONLY_MESSAGE)
		Talk().AddConsoleText(0, Text, Mode, nullptr, -1, 0);
	// Patella-Plus: 8.60 shows the server log for an event message on its tutorial island (Tibia.exe 8.60 FUN_00413a80,
	// FUN_004d76e0's area, message 0x39: FUN_00427ce0).
	if (Mode == TALK_EVENT_MESSAGE && patella::UsesTalkModes860(Preferences().GetClientVersion())) {
		int x, y, z;
		Map.GetPosition(&x, &y, &z);
		if (In(x, 0x7ce0, 0x7d67) && In(y, 0x7dfc, 0x7e2c) && In(z, 4, 9))
			Interaction().AddMessage(MESSAGE_SHOW_SERVER_LOG, 0, 0);
	}
}

void patella::TCommunication::ReceiveCancelWalk()
{
	const int Direction = Network.GetByte();
	int x;
	int y;
	int z;
	PlayerState.GetPosition(&x, &y, &z);
	if (x == LastCancelX && y == LastCancelY && z == LastCancelZ)
		CancelCount++;
	else
		CancelCount = 0;
	LastCancelX = x;
	LastCancelY = y;
	LastCancelZ = z;
	patella::log::Info("desync: the server refused a step towards direction {} at [{},{},{}] ({} in a row here)", Direction,
		x, y, z, CancelCount + 1); // Patella-Plus
	if (CancelCount > 15) {
		PlayerState.ClearSteps();
		Creatures.SetAttackID(0);
		SendStopAttackAndWalk();
		CancelCount = 0;
	}
	if (PlayerState.CancelWalk(Direction))
		SendWalk();
}

void patella::TCommunication::ReadFloor(int rz)
{
	for (int rx = 0; rx < 18; rx++) {
		for (int ry = 0; ry < 14; ry++)
			ReadField(rx, ry, rz);
	}
}

void patella::TCommunication::ReceiveFloorUp()
{
	int x;
	int y;
	int z;
	Map.GetPosition(&x, &y, &z);
	z += -1;
	x += 1;
	y += 1;
	Map.SetPosition(x, y, z);
	if (z < 8) {
		if (z == 7) {
			Map.ShiftLevel(-3);
			SkipFields = 0;
			for (int rz = 2; rz < 8; rz++)
				ReadFloor(rz);
		}
	} else {
		Map.ShiftLevel(-1);
		SkipFields = 0;
		ReadFloor(4);
	}
	Talk().SetTalkChanged();
	PlayerState.Stop();
	Help().CheckEventHelpPosition(x, y, z);
	for (int rx = 0; rx < 18; rx++) {
		for (int ry = 0; ry < 14; ry++)
			Map.UpdateAutomap(rx, ry);
	}
}

void patella::TCommunication::ReceiveFloorDown()
{
	int x;
	int y;
	int z;
	Map.GetPosition(&x, &y, &z);
	z += 1;
	x += -1;
	y += -1;
	Map.SetPosition(x, y, z);
	if (z < 9) {
		if (z == 8) {
			Map.ShiftLevel(3);
			SkipFields = 0;
			for (int rz = 2; rz >= 0; rz--)
				ReadFloor(rz);
		}
	} else {
		Map.ShiftLevel(1);
		SkipFields = 0;
		if (z < 14)
			ReadFloor(0);
	}
	Talk().SetTalkChanged();
	PlayerState.Stop();
	Help().CheckEventHelpPosition(x, y, z);
	for (int rx = 0; rx < 18; rx++) {
		for (int ry = 0; ry < 14; ry++)
			Map.UpdateAutomap(rx, ry);
	}
}

void patella::TCommunication::ReceiveOutfit()
{
	// NOLINTNEXTLINE(cppcoreguidelines-owning-memory): a block of the message queue (AddMessage), freed by its reader
	if (patella::HasAddons(Preferences().GetClientVersion())) {
		// Patella-Plus: 8.00's list: the current outfit, its colours and addons, then up to 25 outfits with their
		// names and the addons the player may wear. The block (TOutfitDialog): type, four colours, OUTFIT_LIST, count,
		// addons, then type and addons per outfit; the names, 32 bytes each, go in a second block.
		const int Type = Network.GetWord();
		std::array<int, 4> Colors{};
		for (int &Color : Colors)
			Color = Network.GetByte();
		const int Addons = Network.GetByte();
		const bool WithMounts = patella::HasMounts(Preferences().GetClientVersion());
		const int Mount = WithMounts ? Network.GetWord() : 0;
		const int Count = Network.GetByte();
		if (Count < 1 || (Count > 25 && !WithMounts))
			TERROR1("bad number of outfits", Count);
		// NOLINTNEXTLINE(cppcoreguidelines-owning-memory): a block of the message queue (AddMessage), freed by its reader
		int *Outfit = new int[8 + 2 * Count];
		// NOLINTNEXTLINE(cppcoreguidelines-owning-memory): a block of the message queue (AddMessage), freed by its reader
		char *Names = new char[32 * Count];
		Outfit[0] = Type;
		for (int i = 0; i < 4; i++)
			Outfit[1 + i] = Colors[i];
		Outfit[5] = OUTFIT_LIST;
		Outfit[6] = Count;
		Outfit[7] = Addons;
		for (int i = 0; i < Count; i++) {
			Outfit[8 + 2 * i] = Network.GetWord();
			Network.GetString(patella::TSpan<char>(Names + 32 * i, 31));
			Names[32 * i + 31] = 0;
			Outfit[9 + 2 * i] = Network.GetByte();
		}
		if (WithMounts) {
			CurrentMount = Mount;
			Mounts.clear();
			for (int i = Network.GetByte(); i > 0; i--) {
				const int Its = Network.GetWord();
				const std::unique_ptr<char[]> Name(Network.GetString());
				Mounts.push_back({Its, Name.get()});
			}
		}
		Interaction().AddMessage(MESSAGE_OUTFIT_DIALOG, reinterpret_cast<std::intptr_t>(Outfit),
			reinterpret_cast<std::intptr_t>(Names));
		return;
	}
	int *Outfit = new int[7];
	Outfit[0] = Network.GetWord();
	Outfit[1] = Network.GetByte();
	Outfit[2] = Network.GetByte();
	Outfit[3] = Network.GetByte();
	Outfit[4] = Network.GetByte();
	Outfit[5] = Network.GetWord();
	Outfit[6] = Network.GetWord();
	Interaction().AddMessage(MESSAGE_OUTFIT_DIALOG, reinterpret_cast<std::intptr_t>(Outfit), 0);
}

// Only the byte value 1 means online, not every nonzero value.
void patella::TCommunication::ReceiveBuddy()
{
	uint32 CharacterID = 0;
	CharacterID = Network.GetQuad();
	TFixedString<44> Name;
	Network.GetString(patella::TSpan<char>(Name.Chars).first(30));
	if (patella::HasPackets1098(Preferences().GetClientVersion())) {
		// Patella-Plus: 10.98's server keeps the description, the icon and the notification.
		const std::unique_ptr<char[]> Text(Network.GetString());
		TFixedString<BUDDYDESCRIPTION_LENGTH> Description; // 127 characters of it
		Description.Assign(Text.get());
		const uint32 Icon = Network.GetQuad();
		const bool Notify = Network.GetByte() != 0;
		Creatures.EditBuddy(static_cast<int>(CharacterID), Icon <= 10 ? static_cast<int>(Icon) : 0, Description, Notify);
	}
	const int State = Network.GetByte();
	Creatures.AddBuddy(CharacterID, Name, State == 1);
	const char *Copy = MsvcStrdup(Name);
	Interaction().AddMessage(MESSAGE_TEMPORARY_IGNORE, reinterpret_cast<std::intptr_t>(Copy), 0);
}

void patella::TCommunication::ReceiveBuddyLogin()
{
	uint32 CharacterID = 0;
	CharacterID = Network.GetQuad();
	// Patella-Plus: 10.98 sends the state, for the logout too.
	const bool Online = !patella::HasPackets1098(Preferences().GetClientVersion()) || Network.GetByte() == 1;
	Creatures.SetBuddyState(CharacterID, Online);
}

void patella::TCommunication::ReceiveBuddyLogout()
{
	uint32 CharacterID = 0;
	CharacterID = Network.GetQuad();
	Creatures.SetBuddyState(CharacterID, false);
}

// Empty. ExitControl calls it where Communication.cpp's exit belongs in the reverse order of InitControl.
// Patella-Plus, not in the original: 8.00's death (no data): the "You are dead" dialog.
void patella::TCommunication::ReceiveDeath()
{
	if (patella::HasPackets1098(Preferences().GetClientVersion()) && Network.GetByte() == 0)
		static_cast<void>(Network.GetByte()); // Patella-Plus: 10.98's kind of death, and how much of the penalty an unfair fight left
	Interaction().AddMessage(MESSAGE_DEATH_DIALOG, 0, 0);
}

// Patella-Plus, not in the original: 8.00's quest log (Tibia.exe 8.00 FUN_004137d0): a word count, then per quest its
// word ID, its name and a byte whether it is completed. It replaces the kept log, which an open quest log shows.
void patella::TCommunication::ReceiveQuestLog()
{
	const int Count = Network.GetWord();
	QuestLog.clear();
	for (int i = 0; i < Count; i++) {
		TQuestEntry Entry{};
		Entry.ID = Network.GetWord();
		Network.GetString(patella::TSpan<char>(Entry.Name).first(51));
		Entry.Completed = Network.GetByte() != 0;
		QuestLog.push_back(Entry);
	}
	QuestLogRequested = false;
	QuestLogChanges++;
	patella::log::Info("quest log: the server sent {} quests", Count);
}

// Patella-Plus, not in the original: one of 8.00's quest lines (Tibia.exe 8.00 FUN_004139c0): its word ID, a byte count,
// then per mission its name and its description. Kept only if it is the quest line asked for last (SendRequestQuestLine).
void patella::TCommunication::ReceiveQuestLine()
{
	const int QuestID = Network.GetWord();
	const int Count = Network.GetByte();
	const bool Wanted = QuestID == QuestLineRequested;
	for (int i = 0; i < Count; i++) {
		TMissionEntry Entry{};
		Network.GetString(patella::TSpan<char>(Entry.Name).first(51));
		Network.GetString(patella::TSpan<char>(Entry.Description).first(201));
		if (Wanted)
			QuestLine.push_back(Entry);
	}
	if (Wanted)
		QuestLineChanges++;
	QuestLineRequested = -1;
}

// Patella-Plus, not in the original: 8.60's NPC trade window opened (Tibia.exe 8.60 FUN_0040f6a0): a byte count, then
// per ware its word type, byte data, name (at most 35), weight in 1/100 oz and the buy and sell prices. The goods come
// after it (0x7b).
void patella::TCommunication::ReceiveNpcTradeOpen()
{
	const bool Long = patella::HasPackets1098(Preferences().GetClientVersion()); // Patella-Plus: 10.98's, with the NPC's name first
	if (Long)
		const std::unique_ptr<char[]> Npc(Network.GetString());
	const int Count = Long ? Network.GetWord() : Network.GetByte();
	NpcTradeOffers.clear();
	NpcTradeGoods.clear();
	NpcTradeMoney = 0;
	for (int i = 0; i < Count; i++) {
		TNpcTradeOffer Offer{};
		Offer.Type = Network.GetWord();
		Offer.Data = Network.GetByte();
		TFixedString<40> Name;
		Network.GetString(patella::TSpan<char>(Name.Chars).first(35));
		Offer.Name = Name.Chars;
		Offer.Weight = Network.GetQuad();
		Offer.BuyPrice = Network.GetQuad();
		Offer.SellPrice = Network.GetQuad();
		NpcTradeOffers.push_back(std::move(Offer));
	}
	NpcTradeOpen = true;
	NpcTradeChanges++;
	patella::log::Info("NPC trade: the server opened it with {} wares", Count);
}

// Patella-Plus, not in the original: 8.60's player's money and the sellable goods the player owns (Tibia.exe 8.60
// FUN_0040f900): quad money, byte count, then per type its word type and byte amount.
void patella::TCommunication::ReceiveNpcTradeGoods()
{
	NpcTradeMoney = Network.GetQuad();
	if (patella::HasPackets1098(Preferences().GetClientVersion()) && Network.GetQuad() != 0)
		NpcTradeMoney = 0xffffffff; // Patella-Plus: 10.98's money has eight bytes
	const int Count = Network.GetByte();
	NpcTradeGoods.clear();
	for (int i = 0; i < Count; i++) {
		TNpcTradeGood Good{};
		Good.Type = Network.GetWord();
		Good.Amount = Network.GetByte();
		NpcTradeGoods.push_back(Good);
	}
	NpcTradeChanges++;
}

// Patella-Plus, not in the original: 8.60's NPC trade window closed by the server (Tibia.exe 8.60 FUN_0040fb60).
void patella::TCommunication::ReceiveNpcTradeClose()
{
	NpcTradeOpen = false;
	NpcTradeOffers.clear();
	NpcTradeGoods.clear();
	NpcTradeChanges++;
}

// Patella-Plus, not in the original: one of 8.60's tutorial hints, a byte ID (Tibia.exe 8.60 FUN_004145d0), for the
// message queue (MESSAGE_TUTORIAL_HINT).
void patella::TCommunication::ReceiveTutorialHint()
{
	const int HintID = Network.GetByte();
	Interaction().AddMessage(MESSAGE_TUTORIAL_HINT, HintID, 0);
}

// Patella-Plus, not in the original: a mark 8.60's server sets on the automap (Tibia.exe 8.60 FUN_00414780): the
// position, a byte icon (0-19, else 9 as FUN_004dd540 takes it) and the description.
void patella::TCommunication::ReceiveAutomapMark()
{
	TServerAutomapMark Mark{};
	Mark.x = Network.GetWord();
	Mark.y = Network.GetWord();
	Mark.z = Network.GetByte();
	Mark.Icon = Network.GetByte();
	if (!In(Mark.Icon, 0, 19))
		Mark.Icon = 9;
	TFixedString<516> Text;
	Network.GetString(patella::TSpan<char>(Text.Chars).first(512));
	Mark.Text = Text.Chars;
	AutomapMarks.push_back(std::move(Mark));
	AutomapMarkChanges++;
}

// Patella-Plus, not in the original: 8.60's answer to a Report Offence (Tibia.exe 8.60 FUN_00414d70): the pending report
// ends, the text is an info message in a talk box and in the console.
void patella::TCommunication::ReceiveReportAnswer()
{
	ReportOffenceTime = 0;
	TFixedString<632> Text;
	Network.GetString(patella::TSpan<char>(Text.Chars).first(512));
	Talk().AddMessageTalkbox(TALK_INFO_MESSAGE, Text);
	Talk().AddConsoleText(0, Text, TALK_INFO_MESSAGE, nullptr, -1, 0);
}

void patella::TCommunication::Exit()
{
}

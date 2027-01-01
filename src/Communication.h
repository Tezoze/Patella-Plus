// Communication.h: the senders of the client's packets and the handlers of the server's (Tibia 7.72's protocol).
//
// The data is TCommunication's, which TClient owns (Client.h); a caller that holds no reference to it calls
// Communication() (Client.cpp).

#pragma once

#include "common.h"
// Nothing of Talk.h is used here: it is included to keep the order in which the files that include this header declare
// its names.
#include "Talk.h" // IWYU pragma: keep
#include "Status.h"
#include "Protocol.h" // the packet types of the Send functions and of ReceivePackets (Control.cpp), named
#include "Shops.h"
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

// Patella-Plus: one of 10.98's mounts that the player has (ReceiveOutfit).
struct TMountEntry {
	int Type;
	std::string Name;
};
// Patella-Plus: 8.00's quest log (ReceiveQuestLog), a block of the message queue for the quest log dialog.
struct TQuestEntry {
	int ID;
	bool Completed;
	char Name[52]; // NOLINT(modernize-avoid-c-arrays): a plain block of the message queue
};

// Patella-Plus: one mission of 8.00's quest line (ReceiveQuestLine), for the quest line dialog.
struct TMissionEntry {
	char Name[52];         // NOLINT(modernize-avoid-c-arrays): a plain block of the message queue
	char Description[204]; // NOLINT(modernize-avoid-c-arrays): a plain block of the message queue
};

// Patella-Plus: one ware of 8.60's NPC trade window (ReceiveNpcTradeOpen, Tibia.exe 8.60 FUN_0040f6a0's 0x40-byte
// record): the object type and its data (count or fluid), its name, its weight in 1/100 oz, the prices in gold (0 where
// the NPC does not buy or sell it).
struct TNpcTradeOffer {
	int Type;
	int Data;
	std::string Name;
	uint32 Weight;
	uint32 BuyPrice;
	uint32 SellPrice;
};

// Patella-Plus: how many of one sellable object type the player owns (ReceiveNpcTradeGoods, FUN_0040f900).
struct TNpcTradeGood {
	int Type;
	int Amount;
};

// Patella-Plus: a mark the 8.60 server sets on the automap (ReceiveAutomapMark, FUN_00414780): the world position, the
// icon (0-19, another one taken as 9 as FUN_004dd540 does) and its description.
struct TServerAutomapMark {
	int x, y, z;
	int Icon;
	std::string Text;
};

class TCreature;

namespace patella {

class TCreatures;
class TInventory;
class TMap;
class TMapState;
class TNetwork;
class TObjectTypes;
class TPlayerState;

// The signatures of Tibia.spr and Tibia.pic that the login packet sends (SendLogin): TGraphics' data (graphics.h), and
// TGraphics is made after TCommunication, so an interface this header declares, which Client.cpp's adapter implements
// by reading the one TClient's TGraphics. Communication.cpp does not include graphics.h (whose engine part is the
// platform's surface): patella_core compiles it.
class TLoginSignatures {
public:
	TLoginSignatures() = default;
	TLoginSignatures(const TLoginSignatures &) = delete;
	TLoginSignatures &operator=(const TLoginSignatures &) = delete;
	TLoginSignatures(TLoginSignatures &&) = delete;
	TLoginSignatures &operator=(TLoginSignatures &&) = delete;

	virtual uint32 SpriteSignature() = 0;
	virtual uint32 PictureSignature() = 0;

protected:
	~TLoginSignatures() = default;
};

// Communication.cpp's data and functions: the globals of the original, with Control.cpp's LastPacketIndex and
// LastPacketTypes, are the members, with the same initial values, and the functions the members of the same names;
// Status.cpp's session is its TSession (Status.h). It sends and reads through its TNetwork; the packet handlers write
// the game state through TMapState's five objects and call the windows through those files' functions.
class TCommunication {
public:
	TCommunication(TNetwork &NetworkRef, TMapState &MapState, TLoginSignatures &SignaturesRef);
	TCommunication(const TCommunication &) = delete;
	TCommunication &operator=(const TCommunication &) = delete;
	TCommunication(TCommunication &&) = delete;
	TCommunication &operator=(TCommunication &&) = delete;
	~TCommunication() = default;

	// Empty, so static.
	static void Init();
	static void Exit();
	void SendLogin(uint32 AccountID, const char *Password);
	void SendGameLogin(uint32 AccountID, const char *Name, const char *Password, uint32 Timestamp = 0, uint8 Random = 0);
	void SendLogout();
	void SendPing();
	void SendServerPing(); // Patella-Plus
	void SendEnterWorld(); // Patella-Plus: 10.98
	void PrepareMovement();
	void SendWalk();
	void SendStopWalk();
	void SendTurnNorth();
	void SendTurnEast();
	void SendTurnSouth();
	void SendTurnWest();
	void SendMoveObject(int x, int y, int z, int ObjectType, int Position, int DestinationX, int DestinationY, int DestinationZ, int Count);
	void SendRequestTrade(int x, int y, int z, int ObjectType, int Position, uint32 CreatureID);
	void SendInspectTrade(int Side, int Position);
	void SendAcceptTrade();
	void SendRejectTrade();
	void SendUseObject(int x, int y, int z, int ObjectType, int Position, int Container);
	void SendUseObjectWith(int x1, int y1, int z1, int ObjectType1, int Position1, int x2, int y2, int z2, int ObjectType2, int Position2);
	void SendUseObjectOnCreature(int x, int y, int z, int ObjectType, int Position, uint32 CreatureID);
	void SendRotateObject(int x, int y, int z, int ObjectType, int Position);
	void SendCloseContainer(int Container);
	void SendContainerUp(int Container);
	void SendEditText(uint32 ObjectNumber, const char *Text);
	void SendEditHouseText(int Type, uint32 Identifier, const char *Text);
	void SendLook(int x, int y, int z, int ObjectType, int Position);
	void SendTalk(int Mode, const char *Text);
	void SendTalk(int Mode, const char *Addressee, const char *Text);
	void SendTalk(int Mode, int ChannelID, const char *Text);
	void SendRequestChannels();
	void SendJoinChannel(int ChannelID);
	void SendLeaveChannel(int ChannelID);
	void SendOpenPrivateConversation(const char *Name);
	void SendProcessRuleViolation(const char *Name);
	void SendCloseRuleViolation(const char *Name);
	void SendCancelRuleViolation();
	void SendFightModes();
	void SendAttack(uint32 CreatureID);
	void SendFollow(uint32 CreatureID);
	void SendOpenPrivateChannel();
	void SendInviteToPrivateChannel(const char *Name);
	void SendExcludeFromPrivateChannel(const char *Name);
	void SendInviteToParty(uint32 CharacterID);
	void SendJoinParty(uint32 CharacterID);
	void SendRevokePartyInvitation(uint32 CharacterID);
	void SendPassPartyLeadership(uint32 CharacterID);
	void SendLeaveParty();
	void SendStopAttackAndWalk();
	void SendRefreshField(int x, int y, int z);
	void SendRefreshContainer(int Container);
	void SendBrowseField(int x, int y, int z);        // Patella-Plus: 10.98's, what lies there in a window as a container's
	void SendContainerPage(int Container, int First); // Patella-Plus: 10.98's, First: the place of the page's first object
	void SendMount(bool Mounts);                      // Patella-Plus: 10.98's, onto the mount or down from it
	void SendRequestOutfit();
	void SendOutfit(int OutfitType, const int *Colors, int Addons = 0, int Mount = 0); // Addons: 8.00's; Mount: 10.98's
	void SendRequestQuestLog();                                                        // Patella-Plus: 8.00
	void SendRequestQuestLine(int QuestID);                                            // Patella-Plus: 8.00
	void SendAddBuddy(const char *Name);
	void SendRemoveBuddy(uint32 CharacterID);
	void SendEditBuddy(uint32 CharacterID, const char *Description, int Icon, bool Notify);
	void SendBugReport(const char *Text);
	void SendRuleViolationReport(const char *Name, uint8 Reason, uint8 Action, const char *Comment, uint32 StatementID, bool IPBanishment);
	// Patella-Plus: 8.60's.
	void SendCloseNpcChannel();
	void SendSharedExperience(bool Enabled);
	void SendLookInShop(int ObjectType, int Data);
	void SendPurchase(int ObjectType, int Data, int Amount, bool IgnoreCapacity, bool BuyWithBackpacks);
	void SendSell(int ObjectType, int Data, int Amount, bool SellEquipped);
	void SendCloseNpcTrade();
	void SendReportOffence(int Type, int Reason, const char *Name, const char *Comment, const char *Translation,
		uint32 StatementID);
	// Patella-Plus: 10.98's (ServerPackets.cpp).
	void SendServerDialog(std::uint32_t Id, int Button, int Choice); // Choice: 0 where there was none
	void SendLeaveMarket();
	void SendBrowseMarket(int What); // a ware, or MARKET_OWN_*
	void SendCreateOffer(bool Sells, int Ware, int Amount, std::uint32_t Price, bool IsAnonymous);
	void SendCancelOffer(const TMarketOffer &Offer);
	void SendAcceptOffer(const TMarketOffer &Offer, int Amount);
	void SendOpenStore(const std::string &Category = {});
	void SendBrowseStore(const std::string &Category);
	void SendBuyOffer(std::uint32_t Offer, const std::string &NewName = {});
	void SendGiftCoins(const std::string &Name, std::uint32_t Amount);
	void SendRequestHistory(std::uint32_t Page);
	void SendOpenStoreInbox();
	void ReceiveLoginError();
	void ReceiveLoginMessage();
	void ReceiveMessageOfTheDay();
	void ReceiveUpdateRequest(); // packets 0x1e, 0x1f and 0x20 (the patcher removed)
	void ReceiveCharacterList();
	void ReceiveSessionKey(); // Patella-Plus: 10.98's, as the two after it
	void ReceiveWorldsAndCharacters();
	void ReceiveTokenAnswer(bool IsRight);
	void ReceiveLoginServerOverloaded();
	void ReceiveGameLogin();
	void ReceiveGamemasterActions();
	void ReceiveChallenge(uint32 &Timestamp, uint8 &Random); // Patella-Plus: 8.60
	void ReceiveGameError();
	void ReceiveGameMessage();
	void ReceiveLoginWait();
	void ReceivePing();
	int ReadObjectData(int Type);       // Patella-Plus
	int ReadAddons(int OutfitType = 0); // Patella-Plus
	uint32 ReadCreature(int Type, int x, int y, int z);
	uint32 ReadCreature1098(int Type, int x, int y, int z);                               // Patella-Plus
	void ReadOutfit1098(TCreature &Creature);                                             // Patella-Plus
	bool ReadCreaturePlace(int &rx, int &ry, int &rz, int &Position, uint32 &CreatureID); // Patella-Plus: 10.98
	void ReadField(int rx, int ry, int rz);
	void ReadMap(int xmin, int ymin, int xmax, int ymax);
	void ReceiveMap();
	void ReceiveMapNorth();
	void ReceiveMapEast();
	void ReceiveMapSouth();
	void ReceiveMapWest();
	void ReceiveField();
	void ReceiveAddObject();
	void ReceiveChangeObject();
	void ReceiveDeleteObject();
	void ReceiveMoveCreature();
	bool MoveCreature(TCreature &Creature, int dx, int dy, int dz, const TObject &Bank);
	void ReceiveOpenContainer(int &Container);
	void ReceiveCloseContainer(int &Container);
	void ReceiveContainerAddObject();
	void ReceiveContainerChangeObject();
	void ReceiveContainerDeleteObject();
	void ReceiveInventoryObject();
	void ReceiveDeleteInventoryObject();
	void ReceiveOwnTrade();
	void ReceiveCounterTrade();
	void ReceiveCloseTrade();
	void ReceiveWorldLight();
	void ReceiveMagicEffect();
	void ReceiveAnimatedText();
	void ReceiveDistanceEffect();
	void ReceiveCreatureMark();
	void ReceiveCreatureHealth();
	void ReceiveCreatureLight();
	void ReceiveCreatureOutfit();
	void ReceiveCreatureSpeed();
	void ReceiveCreatureSkull();
	void ReceiveCreatureShield();
	void ReceiveEditText();
	void ReceiveEditHouseText();
	void ReceivePlayerStats();
	void ReceivePlayerStats1098(); // Patella-Plus
	void ReceivePlayerSkills();
	void ReceivePlayerIcons();
	void ReceiveCancelAttack();
	void ReceiveTalk();
	void ReceiveChannelList();
	void SkipChannelMembers(); // Patella-Plus: 10.98
	void ReceiveOpenChannel();
	void ReceiveOpenPrivateConversation();
	void ReceiveRuleViolationChannel();
	void ReceiveRemoveRuleViolation();
	void ReceiveCancelRuleViolation();
	void ReceiveLockRuleViolation();
	void ReceiveOwnChannel();
	void ReceiveCloseChannel();
	void ReceiveTextMessage();
	void ReceiveCancelWalk();
	void ReadFloor(int rz);
	void ReceiveFloorUp();
	void ReceiveFloorDown();
	void ReceiveOutfit();
	void ReceiveBuddy();
	void ReceiveBuddyLogin();
	void ReceiveBuddyLogout();
	void ReceiveDeath();     // Patella-Plus: 8.00
	void ReceiveQuestLog();  // Patella-Plus: 8.00
	void ReceiveQuestLine(); // Patella-Plus: 8.00
	// Patella-Plus: 8.60's.
	void ReceiveCreatureUnpassable();
	void ReceiveNpcTradeOpen();
	void ReceiveNpcTradeGoods();
	void ReceiveNpcTradeClose();
	void ReceiveTutorialHint();
	void ReceiveAutomapMark();
	void ReceiveReportAnswer();
	// Patella-Plus: 10.98's.
	void ReceiveCreatureFrame();
	void ReceiveCreatureHelpers();
	void ReceiveCreatureType();
	void ReceiveFightModes();
	bool ReceiveUnshown(int Type);
	void ClearServerWindows(); // at the login
	std::string ReadText();
	void ReadCoins();
	void SkipPictures();
	void ReceiveServerDialog();
	void ReceiveMarketEnter();
	void ReceiveMarketDetail();
	void ReceiveMarketBrowse();
	void ReceiveStore();
	void ReceiveStoreOffers();
	void ReceiveStoreHistory();
	void ReceiveStoreAnswer(bool IsGood);
	void ReceivePurchaseData();
	void ReceiveUnjustifiedPoints();
	void ReceiveBasicData();

	// Data. Public: Control.cpp writes OutfitRequested and the packet types (ReceivePackets, InitWindow), and Session
	// is what the accessor Session() gives.
	bool OutfitRequested{};     // also reset by Control.cpp
	bool QuestLogRequested{};   // Patella-Plus: 8.00's quest log asked for and not received yet
	int QuestLineRequested{-1}; // Patella-Plus: the quest line asked for, -1 none
	// Patella-Plus: 8.00's quests as the client keeps them (Tibia.exe 8.00 FUN_004fc030 and FUN_004fc910 clear them,
	// the answers fill them): the quest log and the missions of QuestLineID. The dialogs show them and redraw when
	// the change counts move.
	std::vector<TQuestEntry> QuestLog;
	int QuestLogChanges{};
	std::vector<TMissionEntry> QuestLine;
	int QuestLineID{-1};
	int QuestLineChanges{};
	// Patella-Plus: 8.60's NPC trade as the server sent it, for the NPC trade window, which redraws when NpcTradeChanges
	// moves. NpcTradeOpen: from the wares (0x7a) until the close (0x7c, or SendCloseNpcTrade); the wares (0x7a); the
	// player's money and owned sellable goods (0x7b, which may come again while it is open).
	bool NpcTradeOpen{};
	std::vector<TNpcTradeOffer> NpcTradeOffers;
	uint32 NpcTradeMoney{};
	std::vector<TNpcTradeGood> NpcTradeGoods;
	int NpcTradeChanges{};
	// Patella-Plus: the automap marks the 8.60 server sent (0xdd), in their order, kept until the automap takes them;
	// AutomapMarkChanges moves with each.
	std::vector<TServerAutomapMark> AutomapMarks;
	int AutomapMarkChanges{};
	// Patella-Plus: the wall clock's time of the last Report Offence sent (SendReportOffence), 0 when its answer came
	// (0xf2) or none was sent: 8.60 keeps it the same way (Tibia.exe 8.60 FUN_0051d1a0) [inference: to throttle reports].
	std::int64_t ReportOffenceTime{};
	// Patella-Plus: 10.98's.
	std::vector<TMountEntry> Mounts;                      // Patella-Plus: 10.98's, that the outfit dialog offers
	std::map<std::uint32_t, TServerDialog> ServerDialogs; // those that are open or wait for it, by their numbers
	TMarket Market;
	TStore Store;
	TUnjustifiedPoints Unjustified;
	uint8 PvpMode{};      // 10.98's, 0 the most careful
	bool HasExpertMode{}; // the player may choose it
	bool IsBlessed{};     // the Adventurer's Blessing
	TPremium Premium;
	int StoreInbox{};                        // the object in the place STORE_INBOX_POSITION, 0 none
	int CurrentMount{};                      // the player's, as the outfit dialog's packet has it
	int LastPacketIndex{};                   // Control.cpp's: next slot in LastPacketTypes
	std::array<uint8, 10> LastPacketTypes{}; // Control.cpp's: the last ten packet types, a ring
	TSession Session;                        // Status.cpp's

private:
	int SkipFields{};
	int CancelCount{};
	int LastCancelZ{};
	int LastCancelY{};
	int LastCancelX{};
	// Patella-Plus: 8.60's sequence number of attack and follow (Tibia.exe 8.60 DAT_0063da40): one counter for both,
	// raised before each SendAttack and SendFollow, never reset; 0xa3 cancels the attack only for 0 or the last number.
	uint32 AttackSequence{};
	int OwnChannel{}; // Patella-Plus: the player's private channel, for its invitations

	TNetwork &Network;
	// TMapState's objects.
	TObjectTypes &ObjectTypes;
	TMap &Map;
	TCreatures &Creatures;
	TPlayerState &PlayerState;
	TInventory &Inventory;
	TLoginSignatures &Signatures;

	// Control.cpp clears LastPacketTypes with a memset over its size.
	static_assert(sizeof(LastPacketTypes) == 10, "LastPacketTypes");
};

} // namespace patella

// The one client's communication (Client.cpp).
patella::TCommunication &Communication();

// ModGame.h: what the mods need from the game. ClientGame.cpp has it over the client's classes, the tests in memory. All
// text is UTF-8. Portable: the standard library only.

#pragma once

#include "mods/Json.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace patella::mods {

// ---- Words ----

// The names mods use, in the order of the arrays below. "api": 1 promises them: more may come at the end, none may go.
inline constexpr const char *SkillWords = "fist club sword axe distance shielding fishing";
inline constexpr const char *SlotWords = "head neck back body right left legs feet finger ammo";
inline constexpr const char *ConditionWords = "poisoned burning electrified drunk manaShield paralysed hasted fighting drowning freezing dazzled cursed "
											  "strengthened protectionZoneBlock protectionZone bleeding";
inline constexpr const char *TalkWords = "say whisper yell private channel npc monster gamemaster";
inline constexpr const char *SayWords = "say whisper yell private channel npc"; // the talk that a player can send
inline constexpr const char *TextWords = "admin event eventStatus status info statusOnly red blue";
inline constexpr const char *DirectionWords = "north east south west";
inline constexpr const char *FeatureWords = "soul stamina itemHotkeys quests npcTrade addons experienceBar reportOffence details cooldowns store pvpModes";
// Of the client's own modules: the client's commands, the windows that a key or button opens and closes, and the player's
// options that they show and set.
inline constexpr const char *CommandWords = "logout askLogout characterList options quests fullscreen bugReport help helpMode tutorChannel report ruleViolation reportOffence "
											"channels ignoreList hotkeyOptions store storeInbox premium";
inline constexpr const char *StartWords = "enterGame account options info exit"; // the buttons of the start screen
inline constexpr const char *ToggleWords = "skills battle vip";
inline constexpr const char *OptionWords = "experienceBar levelBar magicLevelBar staminaBar fistBar clubBar swordBar axeBar distanceBar shieldingBar fishingBar floatingWindows wasdWalking actionBar leftSidePanel rightSidePanel classicClient actionBarLocked actionBarKeys "
										   "actionBar2 actionBar3 actionBar4 actionBar5 actionBar6 actionBar7 actionBar8 actionBar9 cooldownBar offlineTrainingBar";

inline constexpr const char *MenuWords = "creature player item vip"; // the client's menus that take entries of mods
inline constexpr const char *VolumeWords = "say whisper yell";
inline constexpr const char *SortBuyWords = "name price weight";
inline constexpr const char *SortSellWords = "name price amount";
inline constexpr const char *SideWords = "own partner"; // of a trade
inline constexpr const char *AttackWords = "offensive balanced defensive";
inline constexpr const char *PvpWords = "dove whiteHand yellowHand redFist"; // 10.98's, the most careful first

// The word at Index, counted from 0; empty behind the last.
[[nodiscard]] constexpr std::string_view Word(std::string_view Words, std::size_t Index)
{
	for (; Index > 0; --Index) {
		const std::size_t Space = Words.find(' ');
		if (Space == std::string_view::npos) return {};
		Words.remove_prefix(Space + 1);
	}
	return Words.substr(0, Words.find(' '));
}

[[nodiscard]] constexpr std::size_t WordCount(std::string_view Words)
{
	std::size_t Count = 0;
	while (!Word(Words, Count).empty()) ++Count;
	return Count;
}

// The place of Name among Words.
[[nodiscard]] constexpr std::optional<std::size_t> WordIndex(std::string_view Words, std::string_view Name)
{
	for (std::size_t Index = 0; !Word(Words, Index).empty(); ++Index)
		if (Word(Words, Index) == Name) return Index;
	return std::nullopt;
}

static_assert(std::string_view(TalkWords).starts_with(SayWords));

// ---- What a mod sees ----

struct TPosition {
	int X = 0, Y = 0, Z = 0;
	bool operator==(const TPosition &) const = default;
};

struct TItem {
	int Id = 0, Count = 0;
	int Data = 0;              // for <item>: its count is also the kind of a liquid
	std::string Label = {};    // the number on the picture as the client draws it; empty for none
	bool IsLabelOnTop = false; // charges are at the top, a pile's count at the bottom
	bool operator==(const TItem &) const = default;
};

struct TSkill {
	int Level = 0, Percent = 0;
	int Base = 0; // without spells and equipment; before 10.98 the level
	bool operator==(const TSkill &) const = default;
};

struct TCreatureView {
	std::uint32_t Id = 0;
	std::string Name;
	int HealthPercent = 0;
	TPosition Position;
	int Outfit = 0;
	int Skull = 0;
	int Speed = 0;
	bool IsPlayer = false;
	int Shield = 0;            // the number of its picture, 1 to 8; 0: none
	bool ShieldBlinks = false; // from 8.60 on
	bool SkullBlinks = false;  // the skull is about to go
	int Emblem = 0;            // 1 to 3, from 8.60 on; 0: none
	int Summon = 0;            // 10.98's: 1 the player's, 2 another's; 0: none
	bool HasHelpers = false;   // 10.98's: five or more fight beside it
};

// A line of the VIP window.
struct TVipView {
	std::uint32_t Id = 0;
	std::string Name;
	int Icon = 0; // the number of its picture, 1 to 10; 0: none
	bool IsOnline = false;
	bool IsNew = false; // came online a moment ago
	bool operator==(const TVipView &) const = default;
};

// The trade with another player.
struct TTradeItem {
	int Id = 0, Count = 0; // for <item>: the count is also the kind of a liquid
	std::string Label;     // as TItem's
	bool IsLabelOnTop = false;
	bool operator==(const TTradeItem &) const = default;
};
struct TTradeView {
	int Number = 0; // another one with each offer that comes, of either side
	std::string OwnName, PartnerName;
	std::vector<TTradeItem> Own, Partner;
	bool HasAnswer = false;  // the partner's offer has come
	bool IsAccepted = false; // by this player
	bool operator==(const TTradeView &) const = default;
};

// The trade with an NPC, from 8.60 on.
struct TWareView {
	int Id = 0, Data = 0;
	std::string Name;
	std::int64_t Weight = 0;                  // of one, in 1/100 oz
	std::int64_t BuyPrice = 0, SellPrice = 0; // 0: not traded that way
	int Owned = 0, MaxBuy = 0, MaxSell = 0;   // the last two with the player's options, 0 to 100
	int PerBackpack = 20;                     // so many go into one
	std::string Label = {};                   // as TTradeItem's
	bool IsLabelOnTop = false;
	bool operator==(const TWareView &) const = default;
};
struct TNpcTradeView {
	int Number = 0; // another one each time the NPC sends its wares
	std::int64_t Money = 0;
	std::vector<TWareView> Wares;  // in the server's order; empty until the client has made room for them
	std::string SortBuy, SortSell; // of SortBuyWords and SortSellWords
	bool WithBackpacks = false;
	bool operator==(const TNpcTradeView &) const = default;
};

// A channel of the console.
struct TChatView {
	std::string Key; // the same as long as it is open
	std::string Title;
	bool CanClose = false;            // not the first one
	bool CanWrite = false;            // now
	bool HasVolume = false;           // the player says, whispers or yells there
	bool ShowsServerMessages = false; // besides its own
	int Lines = 0;                    // so many have come in all
	bool IsUnread = false;            // some of them while another one was in front
	bool IsFlashing = false;          // the last of these a moment ago
	bool operator==(const TChatView &) const = default;
};
// The text that a hotkey has sent last, for the lines sent before.
struct THotkeyLine {
	int Number = 0; // another one each time
	std::string Sent;
	bool operator==(const THotkeyLine &) const = default;
};
struct TChatsView {
	std::vector<TChatView> All; // in the order of the tabs
	std::string Current;        // the key of the one in front
	std::string Volume;         // of VolumeWords
	bool IsThrottled = false;   // the player has said too much
	THotkeyLine Hotkey;
};

struct TContainerView {
	int Number = 0;
	std::string Name;
	int Capacity = 0;
	std::vector<TItem> Items;
	int Icon = 0;            // the number of the container's own item
	bool HasUp = false;      // it lies in another one
	int Opening = 0;         // another one each time the server opens it, also with the same number
	int Page = 0, Pages = 0; // from 1 on, where it shows its items in pages; else 0
};

// What a menu was opened for, or what the player has picked: each where there is one.
struct TTarget {
	std::optional<TCreatureView> Creature;
	std::optional<TItem> Item;
	std::optional<TPosition> Position; // none for what lies in a bag or is worn
	std::string Name;                  // of a VIP
};

// A button that a mod has put into the panel.
struct TModButtonView {
	int Number = 0;
	std::string Text, Tooltip, ModName;
	bool operator==(const TModButtonView &) const = default;
};

// What the client shows beside the equipment: a condition, the skull or the guild war.
struct TStateView {
	std::string Icon; // the end of the skin's name, as in "state-poisoned"
	std::string Text;
	bool operator==(const TStateView &) const = default;
};

struct TFightModes {
	std::string Attack; // of AttackWords
	bool IsChasing = false, IsSecure = false;
	std::string Pvp = "dove"; // of PvpWords
	bool HasExpert = false;   // the server lets the player choose it
	bool operator==(const TFightModes &) const = default;
};

// What 10.98 tells of the player besides.
struct TDetailsView {
	int Speed = 0, BaseSpeed = 0;
	int Food = 0;            // seconds
	int OfflineTraining = 0; // minutes
	int ExperienceRate = 0;  // percent
	int BaseMagicLevel = 0;
	int CriticalChance = 0, CriticalDamage = 0, LifeLeechChance = 0, LifeLeech = 0, ManaLeechChance = 0, ManaLeech = 0; // percent
	int DayKills = 0, DayKillsLeft = 0, WeekKills = 0, WeekKillsLeft = 0, MonthKills = 0, MonthKillsLeft = 0, SkullDays = 0;
	bool CanBoost = false;  // the Store sells more experience now
	bool IsBlessed = false; // with the Adventurer's Blessing
	bool operator==(const TDetailsView &) const = default;
};

struct TCooldownView {
	bool IsGroup = false;              // of spells
	int Number = 0;                    // the group's, 1 to 4, or the spell's
	std::int64_t Length = 0, Left = 0; // milliseconds
	std::int64_t End = 0;
	bool operator==(const TCooldownView &Its) const { return IsGroup == Its.IsGroup && Number == Its.Number && End == Its.End; }
};

struct TPlayerView {
	std::uint32_t Id = 0;
	std::string Name;
	int Level = 0, LevelPercent = 0;
	std::int64_t Experience = 0;
	int Health = 0, MaxHealth = 0;
	int Mana = 0, MaxMana = 0;
	int MagicLevel = 0, MagicLevelPercent = 0;
	int Capacity = 0;
	int Soul = 0;
	int Stamina = 0; // minutes
	TPosition Position;
	std::optional<TCreatureView> Target, Following;
	std::array<TSkill, WordCount(SkillWords)> Skills{};
	std::array<bool, WordCount(ConditionWords)> Conditions{};
	std::array<std::optional<TItem>, WordCount(SlotWords)> Equipment{};
	std::vector<TStateView> States; // in this version's order
	TFightModes FightModes;
	TDetailsView Details;
	std::vector<TCooldownView> Cooldowns; // the groups first, then the spells in the order of their use
};

// A line of chat, for chat.onTalk.
struct TMessageView {
	std::string Speaker;
	std::string Kind; // of TalkWords
	std::optional<int> Channel;
	std::string Text;
	std::optional<int> Level; // the speaker's, where the server tells it
};

// ---- What the client asks ----

// A dialog, a menu or the help bubble that is open; there is one at a time.
struct TDialogState {
	int Number = 0;  // another one for each; 0: none is open
	int Version = 0; // another one: its values have changed
	bool operator==(const TDialogState &) const = default;
};
struct TDialogView {
	TDialogState State;
	std::string Kind; // of DialogKinds
	TJson Values;     // a table
};

// The kinds, and the module that ships with the client for each. Such a module, or one in its place, always runs and claims them all.
struct TDialogKind {
	std::string_view Name, Module;
	bool IsInFront = true; // false: the client's windows keep the mouse and the keys
};
inline constexpr TDialogKind DialogKinds[] = {
	{"add-vip", "client_texts"},
	{"bug-report", "client_texts"},
	{"characters", "client_login"},
	{"connecting", "client_dialogs"},
	{"death", "client_dialogs"},
	{"edit-list", "client_texts"},
	{"edit-vip", "client_texts"},
	{"exclude", "client_texts"},
	{"formatted", "client_dialogs"},
	{"help", "client_dialogs"},
	{"help-bubble", "client_menus", false},
	{"hints", "client_dialogs"},
	{"hotkeys", "client_options"},
	{"ignore-list", "client_texts"},
	{"info", "client_dialogs"},
	{"invite", "client_texts"},
	{"login", "client_login"},
	{"logout", "client_dialogs"},
	{"mark", "client_texts"},
	{"market", "game_market"},
	{"menu", "client_menus"},
	{"message", "client_dialogs"},
	{"mod-settings", "client_options"},
	{"move-objects", "client_dialogs"},
	{"new-channel", "client_texts"},
	{"options", "client_options"},
	{"options-console", "client_options"},
	{"options-general", "client_options"},
	{"options-graphics", "client_options"},
	{"options-graphics-advanced", "client_options"},
	{"options-menu", "client_options"},
	{"options-network", "client_options"},
	{"outfit", "game_outfit"},
	{"quest", "game_questlog"},
	{"premium", "game_store"},
	{"question", "client_dialogs"},
	{"quests", "game_questlog"},
	{"reconnect", "client_dialogs"},
	{"report-1", "game_reports"},
	{"report-2", "game_reports"},
	{"report-3", "game_reports"},
	{"report-4", "game_reports"},
	{"request", "client_texts"},
	{"rule-violation", "game_reports"},
	{"server-dialog", "client_dialogs"},
	{"store", "game_store"},
	{"text", "client_texts"},
	{"tutorial-hint", "client_dialogs"},
	{"wait", "client_dialogs"},
};

// ---- The game ----

// Every call is safe at any time, and gives nothing or false where the game has none.
class IModGame {
public:
	IModGame() = default;
	virtual ~IModGame() = default;
	IModGame(const IModGame &) = delete;
	IModGame &operator=(const IModGame &) = delete;

	virtual bool InGame() = 0;                      // state 8 and the player's creature is known; false stops the mods
	virtual bool Ready() = 0;                       // InGame, and stats and skills have arrived; the mods start
	virtual bool HasWindow() = 0;                   // the game's window is there: from the login until the player leaves, also after an error of the server
	virtual std::string World() = 0;                // for the storage's file name
	virtual int Version() = 0;                      // 772
	virtual bool Has(std::string_view Feature) = 0; // of FeatureWords
	virtual TPlayerView Player() = 0;
	virtual std::vector<TCreatureView> Creatures() = 0; // what the Battle window would list
	virtual std::vector<std::uint32_t> Opponents() = 0; // the same creatures' ids in the Battle window's order
	virtual std::vector<TContainerView> Containers() = 0;
	virtual std::vector<TVipView> Vips() = 0;      // as the VIP window lists them: in its order, without those that the player hides
	virtual std::optional<TTradeView> Trade() = 0; // nothing: there is none
	virtual std::optional<TNpcTradeView> NpcTrade() = 0;
	virtual TChatsView Chats() = 0; // as long as there is the window; without any channel: there is none
	virtual std::optional<std::vector<TItem>> Tile(TPosition Position) = 0;
	virtual bool KeyTaken(int Code, bool IsModule) = 0;          // the client's, or an F-key with the player's hotkey; for a module Ctrl+L, Ctrl+Q and Escape are free
	virtual void Print(std::string_view Text, bool IsError) = 0; // a line of the "Mods" tab
	virtual void ShowLine(std::string_view Text) = 0;            // chat.print: a line only the player sees
	// The actions; an empty result means done, else a text saying why not.
	virtual std::string Say(std::string_view Text, std::string_view Kind, std::string_view To) = 0; // Kind is of SayWords; To: "", a name or a channel's number
	virtual std::string WalkTo(TPosition Position) = 0;
	virtual std::string Turn(std::string_view Direction) = 0; // of DirectionWords
	virtual std::string Stop() = 0;
	virtual std::string Attack(std::uint32_t Id) = 0;
	virtual std::string StopAttack() = 0;             // nothing is sent when nobody is attacked
	virtual std::string LookAt(std::uint32_t Id) = 0; // at a creature
	virtual std::string Follow(std::uint32_t Id) = 0;
	virtual std::string Look(TPosition Position) = 0;
	virtual std::string UseItem(int ItemId, std::string_view On) = 0; // On: "", "self", "target"
	virtual std::string Crosshair(int ItemId) = 0;
	virtual std::string UseInPlace(int ItemId) = 0; // as a click on it where the player has it
	virtual bool NeedsTarget(int ItemId) = 0;       // it is used on something
	virtual std::string PickTarget() = 0;           // the crosshair for IMods::Picked; answers as an action
	virtual double Milliseconds() = 0;
	// For the client's own modules.
	virtual std::string Command(std::string_view Name) = 0; // of CommandWords; answers as an action
	virtual std::string Start(std::string_view Name) = 0;   // of StartWords; answers as an action. Nothing happens while there is a connection
	virtual bool RunOwnKey(int Code) = 0;                   // of the three keys of KeyTaken: does what the client's own does; false: it is none
	virtual bool Option(std::string_view Name) = 0;         // of OptionWords
	virtual bool IsOptionForced(std::string_view Name) = 0; // by who built the client: SetOption does nothing
	virtual void SetOption(std::string_view Name, bool Value) = 0;
	virtual int ExperiencePerHour() = 0; // 0: not known yet
	virtual void ResetExperiencePerHour() = 0;
	virtual int Ping() { return -1; } // milliseconds to the server and back; -1: not known
	virtual int Framerate() { return 0; }
	virtual std::string CreatureMenu(std::uint32_t Id) = 0; // the client's menu of a creature, at the mouse; answers as an action
	virtual std::string VipMenu(std::uint32_t Id) = 0;      // that of the VIP list, 0: of its free space; as CreatureMenu
	virtual std::string OpenPrivateChat(std::string_view Name) = 0;
	virtual std::string InspectTrade(bool IsPartner, int Index) = 0; // Index: from 1. These answer as actions
	virtual std::string AcceptTrade(int Number) = 0;                 // TTradeView's: only the offers that the player saw
	virtual std::string LookAtWare(int Id, int Data) = 0;
	virtual std::string BuyWare(int Id, int Data, int Amount) = 0;
	virtual std::string SellWare(int Id, int Data, int Amount) = 0;
	virtual std::string NpcTradeMenu(bool IsBuying) = 0;                                                                 // as VipMenu; none where the builder has fixed all its entries
	virtual std::string SetFightModes(std::string_view Attack, bool IsChasing, bool IsSecure, std::string_view Pvp) = 0; // Attack: of AttackWords; Pvp: of PvpWords, or empty for the one it is; tells the server
	// Of a channel by its key. These answer as actions; only what goes to the server is one.
	virtual std::string ShowChat(std::string_view Key) = 0;
	virtual std::string MoveChat(std::string_view Key, int Index) = 0; // from 1; past the last: to the end
	virtual std::string CloseChat(std::string_view Key) = 0;
	virtual std::string SetServerMessages(std::string_view Key, bool IsOn) = 0;
	virtual std::string ChatMenu(std::string_view Key) = 0; // as VipMenu
	// As the console's line. Rest: what stands in it next.
	virtual std::string SendChat(std::string_view Key, std::string_view Text, std::string &Rest) = 0;
	virtual void SetVolume(std::string_view Volume) = 0; // of VolumeWords; "say" again after a line
	virtual void OpenLine() = 0;                         // where the letters walk: they write until the line is sent
	// Of what the client asks. Answer: a button's name, or the number of a menu's entry; what is wrong with the values, for the player to read, or
	// nothing: it is answered. One that isn't open any more does nothing. Note: what the player has chosen so far.
	virtual TDialogState DialogState() = 0;
	virtual std::optional<TDialogView> Dialog() = 0;
	virtual std::string AnswerDialog(int Number, std::string_view Answer, const TJson &Values) = 0;
	virtual void NoteDialog(int Number, const TJson &Values) = 0;
	virtual bool BlinkState() = 0; // whether blinking marks are shown now

	// Called inside a catch block: the text of the exception being handled when it is of the client's own kinds, which are
	// no std::exception and whose types the mods' code doesn't know. Nothing for every other: it is passed on.
	virtual std::optional<std::string> CaughtException() = 0;
};

} // namespace patella::mods

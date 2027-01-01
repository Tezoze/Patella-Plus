// ClientGame.cpp: the mods' side of the client: the game as the mods see it (IModGame) over the client's classes, the
// player's choice (THostSettings) over Preferences(), and the one IMods. Nothing here knows Luau.
//
// The client's text is Windows-1252, the mods' UTF-8. Most of the client's functions throw for an argument that is out of
// their range or outside the game, so everything is checked before they are called. An action may end the connection and with
// it the game (a send that fails calls LeaveGame): the send is always the last thing it does.

#include "BuildConfig.h"
#include "ClientVersion.h"
#include "Chats.h"
#include "Communication.h"
#include "ContextMenus.h"
#include "Creatures.h"
#include "DialogModels.h"
#include "GUI.h"
#include "Inventory.h"
#include "MainWindow.h"
#include "Map.h"
#include "MapWindow.h"
#include "ModFrames.h"
#include "NpcTradeWindow.h"
#include "Objects.h"
#include "Preferences.h"
#include "Status.h"
#include "Surface.h"
#include "Talk.h"
#include "Utils.h"
#include "common.h"
#include "mods/ClientHooks.h"
#include "mods/ClientScreen.h"
#include "mods/ClientStates.h"
#include "mods/ClientWindows.h"
#include "mods/Host.h"
#include "mods/ModGame.h"
#include "mods/Mods.h"
#include "mods/OwnModules.h"
#include "platform/KeyInput.h"
#include "platform/Process.h"
#include "sysinc.h"
#include "types/Cp1252.h"

#include <SDL3/SDL_properties.h>
#include <SDL3/SDL_thread.h>

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace patella::mods {

namespace {

std::optional<int> FramerateAsked; // when a module last did

// Host.h's words are for numbers, since it can't include Talk.h.
static_assert(TalkWord(TALK_SAY) == "say" && TalkWord(TALK_WHISPER) == "whisper" && TalkWord(TALK_YELL) == "yell");
static_assert(TalkWord(TALK_PRIVATE_MESSAGE) == "private");
static_assert(TalkWord(TALK_CHANNEL_CALL) == "channel" && TalkWord(TALK_ORANGE_CHANNELCALL) == "channel" && TalkWord(TALK_CHANNEL_MESSAGE) == "channel");
static_assert(TalkWord(TALK_GAMEMASTER_REQUEST) == "gamemaster" && TalkWord(TALK_GAMEMASTER_ANSWER) == "gamemaster");
static_assert(TalkWord(TALK_PLAYER_ANSWER) == "gamemaster" && TalkWord(TALK_GAMEMASTER_BROADCAST) == "gamemaster");
static_assert(TalkWord(TALK_GAMEMASTER_CHANNELCALL) == "gamemaster" && TalkWord(TALK_GAMEMASTER_MESSAGE) == "gamemaster");
static_assert(TalkWord(TALK_ANONYMOUS_BROADCAST) == "gamemaster" && TalkWord(TALK_ANONYMOUS_CHANNELCALL) == "gamemaster");
static_assert(TalkWord(TALK_ANONYMOUS_MESSAGE) == "gamemaster");
static_assert(TalkWord(TALK_ANIMAL_LOW) == "monster" && TalkWord(TALK_ANIMAL_LOUD) == "monster");
static_assert(TalkWord(TALK_NPC_TO) == "npc" && TalkWord(TALK_NPC_FROM) == "npc");
static_assert(TalkWord(TALK_NONE).empty() && TalkWord(TALK_ADMIN_MESSAGE).empty() && TalkWord(TALK_MODS).empty());
static_assert(TextWord(TALK_ADMIN_MESSAGE) == "admin" && TextWord(TALK_EVENT_MESSAGE) == "event");
static_assert(TextWord(TALK_EVENT_STATUS_MESSAGE) == "eventStatus" && TextWord(TALK_STATUS_MESSAGE) == "status");
static_assert(TextWord(TALK_INFO_MESSAGE) == "info" && TextWord(TALK_STATUS_ONLY_MESSAGE) == "statusOnly");
static_assert(TextWord(TALK_BLUE_CONSOLE_MESSAGE) == "blue" && TextWord(TALK_RED_CONSOLE_MESSAGE) == "red");
static_assert(TextWord(TALK_SAY).empty() && TextWord(TALK_MODS).empty());

// KeyName.cpp makes its codes of platform/KeyInput.h's.
static_assert(KEY_CONTROL == platform::KeyFlagControl && KEY_SHIFT == platform::KeyFlagShift);
static_assert(KEY_F1 == platform::KeyCodeF1 && KEY_F12 == platform::KeyCodeF12 && KEY_F12 - KEY_F1 == 11);
static_assert((KEY_CODE_MASK & (KEY_SHIFT | KEY_CONTROL | KEY_ALT)) == 0 && KEY_F12 <= KEY_CODE_MASK);

static_assert(WordCount(SkillWords) == static_cast<std::size_t>(SKILLS));
static_assert(WordCount(SlotWords) == static_cast<std::size_t>(BODY_POSITIONS));

constexpr int ViewX = 7; // fields to each side of the player, as IsOpponent's
constexpr int ViewY = 5;
constexpr std::size_t MaxText = 255;   // the edit line's
constexpr std::size_t MaxName = 29;    // of a player
constexpr int LinesInASecond = 100;    // of all mods together
constexpr int LinesInASecondKept = 10; // of these, for errors: a mod that prints all the time can't hide its own
constexpr std::int64_t DeepStackBytes = std::int64_t{8} << 20;

const char *const DialogIsOpen = "a dialog is open";
const char *const NotInGame = "there is no character in the game";
const char *const OutOfView = "this place is not in view on your floor";
const char *const NotAtHand = "this item is not in your equipment or in an open container";
const char *const NoSuchItem = "there is no item with this number";
const char *const NoSuchCreature = "there is no such creature in view";
const char *const ButtonIsHeld = "a mouse button is held";
const char *const NoPlayerName = "this is no player's name";
const char *const NoTrade = "there is no trade";
const char *const NoSuchWare = "the NPC has no such ware";
const char *const OffersChanged = "the offers have changed";
const char *const NoSuchChat = "there is no such channel";
const char *const MenuIsOpen = "another menu or dialog is open";
const char *const TooManyLines = "[Mods] the mods write too many lines: some are left out";

// ---- Reading ----

const TCreature *PlayerCreature()
{
	const uint32 Id = ::PlayerState().GetID();
	return Id == 0 ? nullptr : ::Creatures().GetCreature(Id);
}

bool IsInGame()
{
	return ::Session().GetConnectionState() == CONNECTION_IN_GAME && PlayerCreature() != nullptr;
}

bool HasGameWindow() { return ::GUI().MainWindow != nullptr && ::GUI().MainWindow->IsOfGame(); }

TPosition PlayerPosition() // the server's: not the step that it hasn't confirmed
{
	TPosition Result;
	::Map().GetPosition(&Result.X, &Result.Y, &Result.Z);
	return Result;
}

// The field of the map's grid, for a place on the player's floor that is in view.
struct TField {
	int X, Y, Level;
};

std::optional<TField> FieldInView(TPosition Position)
{
	const TPosition Player = PlayerPosition();
	// No difference of the two before the check: the mod's numbers may be any.
	if (Position.Z != Player.Z || !In(Position.X, Player.X - ViewX, Player.X + ViewX) || !In(Position.Y, Player.Y - ViewY, Player.Y + ViewY))
		return std::nullopt;
	int X = Position.X, Y = Position.Y, Level = Position.Z;
	::Map().WorldToMap(&X, &Y, &Level);
	return TField{X, Y, Level};
}

// The number on it as TGraphics::DrawObject writes it.
TItem ItemView(const TObject &Object)
{
	const bool IsType = ::ObjectTypes().IsObjectType(Object.Type);
	const bool IsPile = IsType && ::ObjectTypes().GetObjectFlag(Object.Type, CUMULATIVE);
	TItem View{Object.Type, IsPile ? (std::max)(Object.Data, 1) : 1, Object.Data};
	if (Object.Data > 1 && (IsPile || (IsType && ::ObjectTypes().GetObjectCharges(Object.Type)))) {
		View.Label = std::format("{}", Object.Data);
		View.IsLabelOnTop = !IsPile;
	}
	return View;
}

TTradeItem TradeItemView(const TObject &Object)
{
	TItem Its = ItemView(Object);
	return {Its.Id, Its.Data, std::move(Its.Label), Its.IsLabelOnTop};
}

// What the NPC sent of it, and what the player can do with it now.
TWareView WareView(const TNpcTradeOffer &Offer)
{
	TWareView View;
	View.Id = Offer.Type;
	View.Data = Offer.Data;
	View.Name = text::Cp1252ToUtf8(Offer.Name);
	View.Weight = Offer.Weight;
	View.BuyPrice = Offer.BuyPrice;
	View.SellPrice = Offer.SellPrice;
	View.PerBackpack = WaresPerBackpackOf(Offer.Type);
	TTradeItem Picture = TradeItemView(TObject{Offer.Type, Offer.Data, 0});
	View.Label = std::move(Picture.Label);
	View.IsLabelOnTop = Picture.IsLabelOnTop;
	const std::vector<TNpcTradeGood> &Goods = ::Communication().NpcTradeGoods;
	if (const auto Good = std::ranges::find(Goods, Offer.Type, &TNpcTradeGood::Type); Good != Goods.end() && Offer.Type != 0) View.Owned = Good->Amount;
	if (Offer.BuyPrice > 0) {
		View.MaxBuy = 100;
		LimitAmount(::Communication().NpcTradeMoney, true, Offer.Type, Offer.Weight, Offer.BuyPrice, &View.MaxBuy);
	}
	if (Offer.SellPrice > 0) {
		View.MaxSell = View.Owned;
		LimitAmount(0, false, Offer.Type, Offer.Weight, Offer.SellPrice, &View.MaxSell);
	}
	return View;
}

// The wares are there once their window has room.
bool IsNpcTradeOn() { return ::Communication().NpcTradeOpen && patella::IsPartOpen(NPC_TRADE_WINDOW); }

// Of all entries of this ware, since an NPC may list one twice, the one that allows the most; nothing: there is none.
std::optional<TWareView> FindWare(int Id, int Data, int TWareView::*Most)
{
	std::optional<TWareView> Best;
	if (!IsNpcTradeOn() || ShownNpcTradeWares() == 0) return Best;
	for (const TNpcTradeOffer &Offer : ::Communication().NpcTradeOffers) {
		if (Offer.Type != Id || Offer.Data != Data) continue;
		TWareView Its = WareView(Offer);
		if (!Best || Its.*Most > (*Best).*Most) Best = std::move(Its);
	}
	return Best;
}

// A click is the crosshair's, or lets go of what is dragged.
bool IsMouseBusy()
{
	const int State = ::Interaction().GetActionState();
	return State == ACTIONSTATE_DRAGGING || State == ACTIONSTATE_USE_WITH || State == ACTIONSTATE_TRADE_WITH || State == ACTIONSTATE_HOTKEY_OBJECT || State == ACTIONSTATE_MOD_TARGET;
}

TCreatureView CreatureView(const TCreature &Creature)
{
	TCreatureView View;
	View.Id = Creature.CreatureID;
	View.Name = text::Cp1252ToUtf8(Creature.Name.Chars);
	View.HealthPercent = Creature.Health;
	View.Position = {Creature.RealX, Creature.RealY, Creature.RealZ};
	View.Outfit = Creature.OutfitType;
	View.Speed = Creature.Speed;
	View.IsPlayer = patella::TCreatures::IsPlayer(Creature.CreatureID);
	const TCreatureMarks Marks = ::PlayerState().GetMarks(Creature);
	View.Shield = Marks.Shield;
	View.ShieldBlinks = Marks.ShieldBlinks;
	View.Skull = Marks.Skull;
	View.SkullBlinks = Marks.SkullBlinks;
	View.Emblem = Marks.Emblem;
	if (HasFiles1098(::Preferences().GetClientVersion())) {
		View.Summon = Creature.CreatureType == CREATURE_TYPE_OWN_SUMMON ? 1 : Creature.CreatureType == CREATURE_TYPE_OTHER_SUMMON ? 2
																																  : 0;
		View.HasHelpers = Creature.Helpers >= 5;
	}
	return View;
}

// A mod may know the creatures of the Battle window.
std::optional<TCreatureView> OpponentView(std::uint32_t Id)
{
	const TCreature *Creature = Id == 0 ? nullptr : ::Creatures().FindOpponent(Id);
	if (Creature == nullptr) return std::nullopt;
	return CreatureView(*Creature);
}

// An item of the player's with its place, as TInteraction::SetUseObject takes it.
struct TPlace {
	TObject Object;
	int Index, X, Y, Z;
};

std::optional<TPlace> FindItem(int ItemId)
{
	for (int Slot = 1; Slot <= BODY_POSITIONS; ++Slot)
		if (const TObject &Object = *::Inventory().GetBodyObject(Slot); Object.Type == ItemId)
			return TPlace{Object, 0, POSITION_NOT_ON_MAP, Slot, 0};
	for (int Container = 0; Container < OPEN_CONTAINERS; ++Container) {
		if (!::Inventory().IsContainerOpen(Container)) continue;
		for (int Index = 0; Index < ::Inventory().GetContainerObjectCount(Container); ++Index)
			if (const TObject Object = ::Inventory().GetContainerContent(Container, Index); Object.Type == ItemId)
				return TPlace{Object, Index, POSITION_NOT_ON_MAP, Container + POSITION_CONTAINER_BASE, Index};
	}
	return std::nullopt;
}

// ---- Actions ----

// Why no action is possible now; nullptr where one is. A mod's own dialog is no obstacle: its buttons are to do something.
const char *Obstacle()
{
	if (!IsInGame()) return NotInGame;
	if (::GUI().ModalWindow != nullptr && !IsModDialog(::GUI().ModalWindow)) return DialogIsOpen;
	return nullptr;
}

bool IsControl(char Char)
{
	const auto Code = static_cast<unsigned char>(Char);
	return Code < 0x20 || Code == 0x7F;
}

bool IsPlayerName(const std::string &Name) { return !Name.empty() && Name.size() <= MaxName && std::ranges::none_of(Name, IsControl); }

// Tibia.dat's item, and no creature.
bool IsItem(int ItemId)
{
	return ItemId > CREATURE && ::ObjectTypes().IsObjectType(ItemId);
}

// What the client sends for an item without its place: the count or the liquid, as the hotkey dialog stores it.
int ItemData(int ItemId)
{
	const std::optional<TPlace> Place = FindItem(ItemId);
	return Place ? Place->Object.Data : 0;
}

// ---- The options for the modules ----

struct TOption {
	std::string_view Name;
	bool IsForced;
	bool (*Get)();
	void (*Set)(bool Value);
	bool IsAddition = false; // of Patella-Plus: the classic client has it off, and nobody can turn it on there
};

template <int Skill>
constexpr TOption SkillOption(std::string_view Name)
{
	return {Name, buildconfig::IsForced(buildconfig::OptionSkillBars), [] { return ::Preferences().GetSkillBar(Skill); }, [](bool Value) { ::Preferences().SetSkillBar(Skill, Value); }};
}

// Index: from 0, for the second bar.
template <std::size_t Index>
constexpr TOption BarOption(std::string_view Name)
{
	return {Name, buildconfig::IsForced(buildconfig::OptionMoreActionBars[Index]), [] { return ::Preferences().GetMoreActionBar(Index); }, [](bool Value) { ::Preferences().SetMoreActionBar(Index, Value); }, true};
}

// In the game it is the console's (Chats.h), which keeps it at the end.
TChats *OpenChats() { return HasGameWindow() ? ::GUI().MainWindow->Chats.get() : nullptr; }

constexpr TOption Options[] = {
	{"experienceBar", buildconfig::IsForced(buildconfig::OptionExperienceBar), [] { return ::Preferences().GetExperienceBar(); }, [](bool Value) { ::Preferences().SetExperienceBar(Value); }},
	{"levelBar", buildconfig::IsForced(buildconfig::OptionLevelBar), [] { return ::Preferences().GetLevelBar(); }, [](bool Value) { ::Preferences().SetLevelBar(Value); }},
	{"magicLevelBar", buildconfig::IsForced(buildconfig::OptionMagLevelBar), [] { return ::Preferences().GetMagLevelBar(); }, [](bool Value) { ::Preferences().SetMagLevelBar(Value); }},
	{"staminaBar", buildconfig::IsForced(buildconfig::OptionStaminaBar), [] { return ::Preferences().GetStaminaBar(); }, [](bool Value) { ::Preferences().SetStaminaBar(Value); }},
	SkillOption<0>("fistBar"),
	SkillOption<1>("clubBar"),
	SkillOption<2>("swordBar"),
	SkillOption<3>("axeBar"),
	SkillOption<4>("distanceBar"),
	SkillOption<5>("shieldingBar"),
	SkillOption<6>("fishingBar"),
	{"floatingWindows", buildconfig::IsForced(buildconfig::OptionFloatingWindows), [] { return ::Preferences().GetFloatingWindows(); }, [](bool Value) { ::Preferences().SetFloatingWindows(Value); }, true},
	{"wasdWalking", buildconfig::IsForced(buildconfig::OptionWasdWalking), [] { return OpenChats() != nullptr ? OpenChats()->IsWalking() : ::Preferences().GetWasdWalking(); },
		[](bool Value) { OpenChats() != nullptr ? OpenChats()->SetWalking(Value) : ::Preferences().SetWasdWalking(Value); }, true},
	{"actionBar", buildconfig::IsForced(buildconfig::OptionActionBar), [] { return ::Preferences().GetActionBar(); }, [](bool Value) { ::Preferences().SetActionBar(Value); }, true},
	{"leftSidePanel", buildconfig::IsForced(buildconfig::OptionLeftSidePanel), [] { return ::Preferences().GetLeftSidePanel(); }, [](bool Value) { ::Preferences().SetLeftSidePanel(Value); }, true},
	{"rightSidePanel", buildconfig::IsForced(buildconfig::OptionRightSidePanel), [] { return ::Preferences().GetRightSidePanel(); }, [](bool Value) { ::Preferences().SetRightSidePanel(Value); }, true},
	{"classicClient", buildconfig::IsForced(buildconfig::OptionClassicClient), [] { return ::Preferences().GetClassicClient(); }, [](bool Value) { OpenChats() != nullptr ? OpenChats()->SetClassicClient(Value) : ::Preferences().SetClassicClient(Value); }},
	{"actionBarLocked", buildconfig::IsForced(buildconfig::OptionActionBarLocked), [] { return ::Preferences().GetActionBarLocked(); }, [](bool Value) { ::Preferences().SetActionBarLocked(Value); }, true},
	{"actionBarKeys", buildconfig::IsForced(buildconfig::OptionActionBarKeys), [] { return ::Preferences().GetActionBarKeys(); }, [](bool Value) { ::Preferences().SetActionBarKeys(Value); }},
	BarOption<0>("actionBar2"),
	BarOption<1>("actionBar3"),
	BarOption<2>("actionBar4"),
	BarOption<3>("actionBar5"),
	BarOption<4>("actionBar6"),
	BarOption<5>("actionBar7"),
	BarOption<6>("actionBar8"),
	BarOption<7>("actionBar9"),
	{"cooldownBar", buildconfig::IsForced(buildconfig::OptionCooldownBar), [] { return ::Preferences().GetCooldownBar(); }, [](bool Value) { ::Preferences().SetCooldownBar(Value); }},
	{"offlineTrainingBar", buildconfig::IsForced(buildconfig::OptionOfflineTrainingBar), [] { return ::Preferences().GetOfflineTrainingBar(); }, [](bool Value) { ::Preferences().SetOfflineTrainingBar(Value); }},
};
static_assert(std::size(Options) == WordCount(OptionWords));
static_assert(std::ranges::all_of(Options, [](const TOption &Its) { return WordIndex(OptionWords, Its.Name) == static_cast<std::size_t>(&Its - Options); }));

bool IsFixed(const TOption &Its) { return Its.IsForced || (Its.IsAddition && ::Preferences().GetClassicClient()); }

const TOption *FindOption(std::string_view Name)
{
	const TOption *const Found = std::ranges::find(Options, Name, &TOption::Name);
	return Found == std::end(Options) ? nullptr : Found;
}

// The main window's events, in the order of CommandWords.
constexpr int CommandEvents[] = {EVENT_LOGOUT, EVENT_LEAVE_QUESTION, EVENT_CHARACTER_LIST, EVENT_OPTIONS, EVENT_QUESTS, EVENT_TOGGLE_FULLSCREEN, EVENT_BUG_REPORT, EVENT_HELP, EVENT_HELP_MODE, EVENT_TUTOR_HELP, EVENT_REPORT,
	EVENT_RULE_VIOLATION, EVENT_REPORT_OFFENCE, EVENT_REQUEST_CHANNELS, EVENT_IGNORE_LIST, EVENT_OPTIONS_HOTKEYS, EVENT_STORE, EVENT_STORE_INBOX, EVENT_PREMIUM};
static_assert(std::size(CommandEvents) == WordCount(CommandWords));

class TClientGame final : public IModGame {
public:
	// Before each pass: what is asked for once in each game.
	void NoteGame()
	{
		if (!IsInGame()) {
			GameWorld.reset();
			ToldOfLines = false;
		} else if (!GameWorld) {
			GameWorld = CharacterWorld();
		}
	}

	bool InGame() override { return IsInGame(); }
	bool HasWindow() override { return HasGameWindow(); }
	bool Ready() override { return IsInGame() && ::PlayerState().HasStatsAndSkills(); }

	// The one noted: the character list names the next character while a logout is still to be granted.
	std::string World() override { return GameWorld ? *GameWorld : CharacterWorld(); }

	int Version() override { return ::Preferences().GetClientVersion(); }

	bool Has(std::string_view Feature) override
	{
		const int Client = Version();
		if (Feature == "soul") return HasSoulPoints(Client);
		if (Feature == "stamina") return HasStamina(Client);
		if (Feature == "itemHotkeys") return HasObjectHotkeys(Client);
		if (Feature == "quests") return HasQuestLog(Client);
		if (Feature == "npcTrade") return HasNpcTrade(Client);
		if (Feature == "addons") return HasAddons(Client);
		if (Feature == "reportOffence") return HasReportOffence(Client);
		if (Feature == "details") return HasStats1098(Client);
		if (Feature == "store") return HasStore(Client);
		if (Feature == "pvpModes") return HasPvpMode(Client);
		if (Feature == "cooldowns") return HasCooldowns(Client);
		return Feature == "experienceBar" && HasExperienceBar(Client);
	}

	TPlayerView Player() override
	{
		TPlayerView View;
		const TCreature *Creature = PlayerCreature();
		if (!IsInGame() || Creature == nullptr) return View;
		TPlayerState &State = ::PlayerState();
		View.Id = Creature->CreatureID;
		View.Name = text::Cp1252ToUtf8(Creature->Name.Chars);
		View.Level = State.GetLevel();
		View.LevelPercent = State.GetLevelProgress();
		View.Experience = static_cast<std::uint32_t>(State.GetExperience()); // the client keeps the packet's 32 bits in an int
		View.Health = State.GetHealth();
		View.MaxHealth = State.GetMaxHealth();
		View.Mana = State.GetMana();
		View.MaxMana = State.GetMaxMana();
		View.MagicLevel = State.GetMagicLevel();
		View.MagicLevelPercent = State.GetMagicLevelProgress();
		View.Capacity = State.GetCapacity();
		if (HasSoulPoints(Version())) View.Soul = State.GetSoul();
		if (HasStamina(Version())) View.Stamina = State.GetStamina();
		View.Position = PlayerPosition();
		View.Target = OpponentView(::Creatures().GetAttackID());
		View.Following = OpponentView(::Creatures().GetFollowID());
		for (int Skill = 0; Skill < SKILLS; ++Skill)
			View.Skills[static_cast<std::size_t>(Skill)] = {State.GetSkillValue(Skill), State.GetSkillProgress(Skill), HasStats1098(Version()) ? State.GetDetails().BaseSkills[static_cast<std::size_t>(Skill)] : State.GetSkillValue(Skill)};
		if (HasStats1098(Version())) {
			const TPlayerDetails &Its = State.GetDetails();
			View.Details = {Creature->Speed, Its.BaseSpeed, Its.Food, Its.OfflineTraining, Its.ExperienceRate, Its.BaseMagicLevel, Its.Bonuses[0], Its.Bonuses[1], Its.Bonuses[2], Its.Bonuses[3], Its.Bonuses[4], Its.Bonuses[5]};
			const TUnjustifiedPoints &Kills = ::Communication().Unjustified;
			View.Details.DayKills = Kills.Percent[0];
			View.Details.DayKillsLeft = Kills.Left[0];
			View.Details.WeekKills = Kills.Percent[1];
			View.Details.WeekKillsLeft = Kills.Left[1];
			View.Details.MonthKills = Kills.Percent[2];
			View.Details.MonthKillsLeft = Kills.Left[2];
			View.Details.SkullDays = Kills.SkullDays;
			View.Details.CanBoost = Its.CanBoost;
			View.Details.IsBlessed = ::Communication().IsBlessed;
		}
		if (HasCooldowns(Version()))
			for (const std::int64_t Now = TPlayerState::CooldownClock(); const TCooldown &Its : State.GetCooldowns())
				View.Cooldowns.push_back({Its.IsGroup, Its.Number, Its.Length, Its.End - Now, Its.End});
		View.Conditions = {State.IsPoisoned(), State.IsBurning(), State.IsElectrified(), State.IsDrunk(), State.IsManaShielded(),
			State.IsParalyzed(), State.IsHasted(), State.IsInFight(), State.IsDrowning(), State.IsFreezing(), State.IsDazzled(),
			State.IsCursed(), State.IsStrengthened(), State.IsPZBlocked(), State.IsInPZ(), State.IsBleeding()};
		for (int Slot = 1; Slot <= BODY_POSITIONS; ++Slot)
			if (const TObject &Object = *::Inventory().GetBodyObject(Slot); Object.Type != 0)
				View.Equipment[static_cast<std::size_t>(Slot) - 1] = ItemView(Object);
		View.States = PlayerStates();
		View.FightModes = {std::string(Word(AttackWords, static_cast<std::size_t>(::Preferences().GetAttackMode() - ATTACK_OFFENSIVE))), ::Preferences().GetChaseMode() != CHASE_STAND, ::Preferences().GetSecureMode(),
			std::string(Word(PvpWords, ::Communication().PvpMode)), ::Communication().HasExpertMode};
		return View;
	}

	std::vector<TCreatureView> Creatures() override
	{
		if (!IsInGame()) return {};
		std::vector<const TCreature *> Found;
		::Creatures().ListOpponents(Found);
		std::vector<TCreatureView> Views;
		Views.reserve(Found.size());
		for (const TCreature *Creature : Found) Views.push_back(CreatureView(*Creature));
		return Views;
	}

	// Brings the client's list up to date, as each picture of the Battle window does.
	std::vector<std::uint32_t> Opponents() override
	{
		if (!IsInGame()) return {};
		const int Number = ::Creatures().GetNumberOfOpponents();
		std::vector<std::uint32_t> Ids;
		Ids.reserve(static_cast<std::size_t>(Number));
		for (int Index = 0; Index < Number; ++Index)
			if (const TCreature *Creature = ::Creatures().GetOpponent(Index)) Ids.push_back(Creature->CreatureID);
		return Ids;
	}

	std::vector<TVipView> Vips() override
	{
		if (!IsInGame()) return {};
		const TCreatures &All = ::Creatures();
		const int Number = All.GetNumberOfBuddies();
		std::vector<TVipView> Views;
		Views.reserve(static_cast<std::size_t>(Number));
		for (int Index = 0; Index < Number; ++Index)
			Views.push_back({All.GetBuddyListID(Index), text::Cp1252ToUtf8(All.GetBuddyListName(Index)), All.GetBuddyListIcon(Index), All.IsBuddyOnline(Index), All.IsBuddyNewlyOnline(Index)});
		return Views;
	}

	std::optional<TTradeView> Trade() override
	{
		TInventory &All = ::Inventory();
		if (!IsInGame() || !All.IsTrading()) return std::nullopt;
		TTradeView View;
		View.Number = All.GetOffersNumber();
		View.HasAnswer = All.HasCounterOffer();
		View.IsAccepted = All.IsTradeAccepted();
		if (All.GetOwnOfferCount() > 0) View.OwnName = text::Cp1252ToUtf8(All.GetOwnOfferName());
		if (All.GetCounterOfferCount() > 0) View.PartnerName = text::Cp1252ToUtf8(All.GetCounterOfferName());
		for (int Index = 0; Index < All.GetOwnOfferCount(); ++Index) View.Own.push_back(TradeItemView(All.GetOwnOfferObject(Index)));
		for (int Index = 0; Index < All.GetCounterOfferCount(); ++Index) View.Partner.push_back(TradeItemView(All.GetCounterOfferObject(Index)));
		return View;
	}

	std::optional<TNpcTradeView> NpcTrade() override
	{
		if (!IsInGame() || !IsNpcTradeOn()) return std::nullopt;
		TNpcTradeView View;
		View.Number = ShownNpcTradeWares();
		View.Money = ::Communication().NpcTradeMoney;
		View.SortBuy = Word(SortBuyWords, static_cast<std::size_t>(::Preferences().GetSortOrderBuy()));
		View.SortSell = Word(SortSellWords, static_cast<std::size_t>(::Preferences().GetSortOrderSell()));
		View.WithBackpacks = ::Preferences().GetBuyWithBackpacks();
		if (View.Number != 0)
			for (const TNpcTradeOffer &Offer : ::Communication().NpcTradeOffers) View.Wares.push_back(WareView(Offer));
		return View;
	}

	TChatsView Chats() override
	{
		TChatsView View;
		TChats *const All = OpenChats();
		if (All == nullptr) return View;
		All->Look();
		const TChats::TChat &Current = All->Current();
		for (const TChats::TChat &Its : All->All()) {
			TTalkBuffer &Buffer = *Its.Buffer;
			TChatView &Chat = View.All.emplace_back();
			Chat.Key = text::Cp1252ToUtf8(Its.Key);
			Chat.Title = text::Cp1252ToUtf8(Its.Title);
			Chat.CanClose = !Buffer.IsDefault() && !Buffer.IsServerLog();
			Chat.CanWrite = Buffer.CanWrite();
			Chat.HasVolume = Buffer.AcceptMessages();
			Chat.ShowsServerMessages = Buffer.ShowMessages;
			Chat.Lines = Buffer.LastId;
			Chat.IsUnread = Its.IsUnread && &Its != &Current;
			Chat.IsFlashing = Chat.IsUnread && Its.IsFlashing();
		}
		View.Current = text::Cp1252ToUtf8(Current.Key);
		static_assert(TALK_SAY == 1 && TALK_WHISPER == 2 && TALK_YELL == 3); // VolumeWords
		View.Volume = Word(VolumeWords, static_cast<std::size_t>(All->Volume() - TALK_SAY));
		View.IsThrottled = ::Talk().IsThrottled();
		const TChats::THotkey &Hotkey = All->Hotkey();
		View.Hotkey = {Hotkey.Number, text::Cp1252ToUtf8(Hotkey.Sent)};
		return View;
	}

	std::vector<TContainerView> Containers() override
	{
		std::vector<TContainerView> Views;
		if (!IsInGame()) return Views;
		for (int Container = 0; Container < OPEN_CONTAINERS; ++Container) {
			if (!::Inventory().IsContainerOpen(Container)) continue;
			TContainerView View;
			View.Number = Container;
			View.Name = text::Cp1252ToUtf8(::Inventory().GetContainerName(Container));
			View.Capacity = ::Inventory().GetContainerCapacity(Container);
			View.Icon = ::Inventory().GetContainerObject(Container).Type;
			View.HasUp = ::Inventory().HasContainerParent(Container);
			View.Opening = ::Inventory().GetContainerOpening(Container);
			if (::Inventory().HasContainerPages(Container)) {
				const int Places = (std::max)(View.Capacity, 1);
				View.Page = ::Inventory().GetContainerFirst(Container) / Places + 1;
				View.Pages = (std::max)((::Inventory().GetContainerTotal(Container) + Places - 1) / Places, 1);
			}
			for (int Index = 0; Index < ::Inventory().GetContainerObjectCount(Container); ++Index)
				View.Items.push_back(ItemView(::Inventory().GetContainerContent(Container, Index)));
			Views.push_back(std::move(View));
		}
		return Views;
	}

	std::optional<std::vector<TItem>> Tile(TPosition Position) override
	{
		if (!IsInGame()) return std::nullopt;
		const std::optional<TField> Field = FieldInView(Position);
		if (!Field) return std::nullopt;
		std::vector<TItem> Items;
		for (int Index = 0; Index < OBJECTS_PER_POINT; ++Index) {
			const TObject Object = ::Map().GetMapObject(Field->X, Field->Y, Field->Level, Index); // GetFirstObject's place is the client's
			if (Object.Type == 0) break;
			if (Object.Type != CREATURE) Items.push_back(ItemView(Object));
		}
		return Items;
	}

	// Asked at each press: the player may have given an F-key something since.
	bool KeyTaken(int Code, bool IsModule) override
	{
		if (IsModule && std::ranges::contains(FallbackKeys, Code, &TFallbackKey::Key)) return false;
		if ((Code & KEY_SHIFT) == 0) { // with it the client has no keys of its own, only those without it
			if (::GUI().HasHotkey(Code)) return true;
			for (const char Letter : {'A', 'C', 'V', 'X'}) // the edit line's
				if (Code == (KEY_CONTROL | Letter)) return true;
		}
		const std::optional<int> Number = HotkeyNumber(Code);
		if (!Number) return false;
		bool AutoSend = false;
		if (const char *Text = ::Preferences().GetHotkey(*Number, &AutoSend); Text != nullptr && *Text != 0) return true;
		if (!HasObjectHotkeys(Version())) return false;
		int Type = 0, Data = 0, UseMode = 0;
		::Preferences().GetHotkeyObject(*Number, &Type, &Data, &UseMode);
		return Type != 0;
	}

	void Print(std::string_view Text, bool IsError) override
	{
		TChats *const Console = ConsoleForLine(IsError);
		if (Console != nullptr && Console->AddModsLine(ConsoleLine(Text).c_str(), IsError)) ++Lines;
	}

	// Into the first tab alone: AddConsoleText would write into others and ask the ignore list.
	void ShowLine(std::string_view Text) override
	{
		if (ConsoleForLine(false) == nullptr || ::Talk().DefaultTextBuffer == nullptr) return;
		++Lines;
		::Talk().AddTextBufferLine(::Talk().DefaultTextBuffer, 0, ConsoleLine(Text).c_str(), TALK_BLUE_CONSOLE_MESSAGE, nullptr, 0);
	}

	std::string Say(std::string_view Text, std::string_view Kind, std::string_view To) override
	{
		if (const char *Reason = Obstacle()) return Reason;
		std::string Line = text::Utf8ToCp1252(Text);
		if (Line.size() > MaxText) return "the text is longer than 255 characters";
		if (std::ranges::any_of(Line, IsControl)) return "the text has a line break or another control character";
		if (Line.find_first_not_of(' ') == std::string::npos) return "the text is empty";
		if (HasLinkMasking(Version())) ::Interaction().MaskLinks(Line.data());
		Line.erase(0, Line.find_first_not_of(' ')); // as ParseInput sends it
		if (Kind == "private") return SayTo(text::Utf8ToCp1252(To), Line);
		if (Kind == "channel") return SayInChannel(To, Line);
		if (Kind == "npc") {
			if (!UsesTalkModes860(Version())) return "this version has no talk of its own for NPCs: use \"say\"";
			::Talk().AddChannelNotice(PlayerCreature()->Name, Line.c_str(), TALK_NPC_TO, nullptr, TALK_NPC_CHANNEL);
			::Communication().SendTalk(TALK_NPC_TO, Line.c_str());
			return {};
		}
		const int Mode = Kind == "say" ? TALK_SAY : (Kind == "whisper" ? TALK_WHISPER : (Kind == "yell" ? TALK_YELL : TALK_NONE));
		if (Mode == TALK_NONE) return "there is no such kind of talk";
		::Communication().SendTalk(Mode, Line.c_str());
		return {};
	}

	// As a click on the map (TMapWindow::LeftButtonUp).
	std::string WalkTo(TPosition Position) override
	{
		if (const char *Reason = Obstacle()) return Reason;
		if (!FieldInView(Position)) return OutOfView;
		switch (::PlayerState().SetDestination(Position.X, Position.Y, Position.Z, true, false)) {
		case 1: ::Communication().SendWalk(); return {};
		case 2: ::Communication().SendStopWalk(); return {};
		default: break;
		}
		// Nothing to send: the player is there, the walk waits for a step to be confirmed, the client has ignored the field without
		// a word, or there is no way, which it has already said on its status line.
		TPosition Player;
		::PlayerState().GetPosition(&Player.X, &Player.Y, &Player.Z);
		if (Player == Position || ::PlayerState().IsOnTheWayTo(Position.X, Position.Y, Position.Z)) return {};
		if (::PlayerState().IsBeyondStep(Position.X, Position.Y, Position.Z)) return "a step is not over yet: try again";
		return "there is no way";
	}

	std::string Turn(std::string_view Direction) override
	{
		if (const char *Reason = Obstacle()) return Reason;
		if (Direction == "north")
			::Communication().SendTurnNorth();
		else if (Direction == "east")
			::Communication().SendTurnEast();
		else if (Direction == "south")
			::Communication().SendTurnSouth();
		else if (Direction == "west")
			::Communication().SendTurnWest();
		else
			return "there is no such direction";
		return {};
	}

	// As the key Escape (TMainWindow::HandleEvent).
	std::string Stop() override
	{
		// As the client's Escape did: also with the game's window alone.
		if (const char *Reason = Obstacle(); Reason != nullptr && (!HasGameWindow() || ::GUI().ModalWindow != nullptr)) return Reason;
		::PlayerState().ClearSteps();
		::Creatures().SetAttackID(0);
		::Communication().SendStopAttackAndWalk();
		return {};
	}

	std::string Attack(std::uint32_t Id) override
	{
		if (const char *Reason = Obstacle()) return Reason;
		if (::Creatures().FindOpponent(Id) == nullptr) return NoSuchCreature;
		if (::Creatures().GetAttackID() == Id) return {}; // a second time would end the attack
		::Creatures().SetAttackID(Id);
		::Communication().SendAttack(Id);
		return {};
	}

	// As a click on the attacked creature in the Battle window.
	std::string StopAttack() override
	{
		if (const char *Reason = Obstacle()) return Reason;
		if (::Creatures().GetAttackID() == 0) return {};
		::Creatures().SetAttackID(0);
		::Communication().SendAttack(0);
		return {};
	}

	// As a click with Shift in the Battle window.
	std::string LookAt(std::uint32_t Id) override
	{
		if (const char *Reason = Obstacle()) return Reason;
		const TCreature *Creature = ::Creatures().FindOpponent(Id);
		if (Creature == nullptr) return NoSuchCreature;
		::Communication().SendLook(Creature->RealX, Creature->RealY, Creature->RealZ, CREATURE, 0);
		return {};
	}

	std::string Follow(std::uint32_t Id) override
	{
		if (const char *Reason = Obstacle()) return Reason;
		if (::Creatures().FindOpponent(Id) == nullptr) return NoSuchCreature;
		if (::Creatures().GetFollowID() == Id) return {};
		::Creatures().SetFollowID(Id);
		::Communication().SendFollow(Id);
		return {};
	}

	// As a click on the map (TMapWindow::RightButtonUp), which shows nothing of a dark field either.
	std::string Look(TPosition Position) override
	{
		if (const char *Reason = Obstacle()) return Reason;
		const std::optional<TField> Field = FieldInView(Position);
		if (!Field) return OutOfView;
		const TPosition Player = PlayerPosition();
		const bool IsBeside = In(Position.X - Player.X, -1, 1) && In(Position.Y - Player.Y, -1, 1);
		const TMapFrame *Frame = ::GUI().MainWindow->MapFrame;
		if (!IsBeside && Frame != nullptr && Frame->MapWindow->Light[static_cast<std::size_t>(Field->X)][static_cast<std::size_t>(Field->Y)].R == 0)
			return "this place is too dark";
		int Index = 0;
		const TObject Object = ::Map().GetTopLookObject(Field->X, Field->Y, Field->Level, Index);
		if (Object.Type == 0) return "there is nothing to look at";
		::Communication().SendLook(Position.X, Position.Y, Position.Z, Object.Type, Index);
		return {};
	}

	// As an object hotkey of 8.00, which may name an item that isn't in view: the server knows whether the player has it.
	std::string UseItem(int ItemId, std::string_view On) override
	{
		if (const char *Reason = Obstacle()) return Reason;
		if (!HasObjectHotkeys(Version())) return "this version can't use an item by key";
		if (!IsItem(ItemId)) return NoSuchItem;
		const bool NeedsTarget = ::ObjectTypes().GetObjectFlag(ItemId, MULTIUSE);
		int UseMode = HOTKEY_USE_CROSSHAIRS; // of no use for an item that needs no target
		if (On.empty()) {
			if (NeedsTarget) return "this item needs a target: use act.useOn or act.crosshair";
		} else {
			if (!NeedsTarget) return "this item can't be used on a creature";
			if (On == "self")
				UseMode = HOTKEY_USE_YOURSELF;
			else if (On != "target")
				return "an item can only be used on \"self\" or \"target\"";
			else if (::Creatures().GetAttackID() == 0)
				return "you attack nobody";
			else
				UseMode = HOTKEY_USE_TARGET;
		}
		UseObjectWithoutPlace(ItemId, ItemData(ItemId), UseMode);
		return {};
	}

	// As UseSlot's click (ItemSlots.cpp): what opens on the body gets a window of its own, what is in a bag opens in that bag's window.
	std::string UseInPlace(int ItemId) override
	{
		if (const char *Reason = Obstacle()) return Reason;
		if (!IsItem(ItemId)) return NoSuchItem;
		if (NeedsTarget(ItemId)) return "this item needs a target: use act.useOn or act.crosshair";
		const std::optional<TPlace> Place = FindItem(ItemId);
		if (!Place) return NotAtHand;
		const bool IsInBag = Place->Y >= POSITION_CONTAINER_BASE;
		::Communication().SendUseObject(Place->X, Place->Y, Place->Z, ItemId, Place->Index, IsInBag ? Place->Y - POSITION_CONTAINER_BASE : ::Inventory().GetFreeContainer());
		return {};
	}

	bool NeedsTarget(int ItemId) override { return IsItem(ItemId) && ::ObjectTypes().GetObjectFlag(ItemId, MULTIUSE); }

	// Letting go of a button would choose the target at once, wherever the mouse is. The left one may be down in every state: it went
	// down in a dialog that a key has closed. The pending action knows it.
	static std::string CrosshairProblem(int Own)
	{
		const int State = ::Interaction().GetActionState();
		if (In(State, ACTIONSTATE_LEFT_BUTTON_DOWN, ACTIONSTATE_DRAGGING) || ::Interaction().GetPendingActionNumber() != 0
			|| ::GUI().MainWindow->GetCapture() != nullptr)
			return ButtonIsHeld;
		return State == ACTIONSTATE_NONE || State == Own ? "" : "you are choosing something else with the mouse";
	}

	std::string PickTarget() override
	{
		if (!HasGameWindow()) return NotInGame;
		if (::GUI().ModalWindow != nullptr) return DialogIsOpen;
		std::string Problem = CrosshairProblem(ACTIONSTATE_MOD_TARGET);
		if (Problem.empty()) ::Interaction().SetActionState(ACTIONSTATE_MOD_TARGET);
		return Problem;
	}

	std::string Crosshair(int ItemId) override
	{
		if (const char *Reason = Obstacle()) return Reason;
		if (::GUI().ModalWindow != nullptr) return DialogIsOpen; // it has the mouse
		if (!IsItem(ItemId)) return NoSuchItem;
		if (!::ObjectTypes().GetObjectFlag(ItemId, MULTIUSE)) return "this item needs no target";
		if (std::string Problem = CrosshairProblem(ACTIONSTATE_USE_WITH); !Problem.empty()) return Problem;
		if (HasObjectHotkeys(Version())) {
			::Interaction().SetUseObject(TObject{ItemId, ItemData(ItemId)}, 0, POSITION_NOT_ON_MAP, 0, 0);
		} else {
			const std::optional<TPlace> Place = FindItem(ItemId);
			if (!Place) return NotAtHand;
			::Interaction().SetUseObject(Place->Object, Place->Index, Place->X, Place->Y, Place->Z);
		}
		// Not MESSAGE_USE_WITH, which would come later: a button may be down by then.
		::Interaction().SetActionState(ACTIONSTATE_USE_WITH);
		return {};
	}

	std::string Command(std::string_view Name) override
	{
		if (!HasGameWindow()) return NotInGame;
		if (::GUI().ModalWindow != nullptr) return DialogIsOpen;
		const std::optional<std::size_t> Index = WordIndex(CommandWords, Name);
		if (!Index) return "there is no such command";
		if (CommandEvents[*Index] == EVENT_TOGGLE_FULLSCREEN)
			WantsFullscreen = true;
		else
			::GUI().MainWindow->HandleEvent(CommandEvents[*Index]);
		return {};
	}

	std::string Start(std::string_view Name) override
	{
		if (HasGameWindow()) return "only outside of the game";
		if (::GUI().ModalWindow != nullptr) return DialogIsOpen;
		if (Session().GetConnectionState() != CONNECTION_OFFLINE) return {};
		constexpr int Messages[] = {MESSAGE_LOGIN_DIALOG, 0, MESSAGE_OPTIONS_DIALOG, MESSAGE_INFO_DIALOG, 0};
		static_assert(std::size(Messages) == WordCount(StartWords) && Word(StartWords, 1) == "account" && Word(StartWords, 4) == "exit");
		const std::optional<std::size_t> Index = WordIndex(StartWords, Name);
		if (!Index) return "there is no such button";
		if (Name == "account") ::GUI().OpenURLCallback(buildconfig::LinkAccount);
		else if (Name == "exit") ::GUI().ExitProgramCallback();
		else Interaction().AddMessage(Messages[*Index], 0, 0);
		return {};
	}

	bool RunOwnKey(int Code) override
	{
		const auto *const Its = std::ranges::find(FallbackKeys, Code, &TFallbackKey::Key);
		if (Its == std::end(FallbackKeys)) return false;
		if (!HasGameWindow() || ::GUI().ModalWindow != nullptr) return true; // a dialog has all keys
		try {
			::GUI().MainWindow->HandleEvent(Its->Event);
		} catch (...) {
			KeepException();
		}
		return true;
	}

	// Once no script runs any more: the change takes longer than a script may, and draws the window anew.
	void ToggleFullscreen()
	{
		if (std::exchange(WantsFullscreen, false)) ::GUI().MainWindow->HandleEvent(EVENT_TOGGLE_FULLSCREEN);
	}

	double Milliseconds() override
	{
		return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
	}

	bool Option(std::string_view Name) override
	{
		const TOption *const Its = FindOption(Name);
		return Its != nullptr && Its->Get();
	}

	bool IsOptionForced(std::string_view Name) override
	{
		const TOption *const Its = FindOption(Name);
		return Its != nullptr && IsFixed(*Its);
	}

	void SetOption(std::string_view Name, bool Value) override
	{
		const TOption *const Its = FindOption(Name);
		if (Its == nullptr || IsFixed(*Its)) return;
		Its->Set(Value);
	}

	int Ping() override { return IsInGame() ? ::GUI().GetPing() : -1; }
	int Framerate() override
	{
		FramerateAsked = GetMilliseconds();
		return static_cast<int>(std::lround(::GraphicsEngine().GetSurface()->GetFPS()));
	}
	int ExperiencePerHour() override { return IsInGame() ? ::PlayerState().GetExperiencePerHour() : 0; }
	void ResetExperiencePerHour() override
	{
		if (IsInGame()) ::PlayerState().ResetExperienceCounter();
	}

	// It opens before the next pass. One at a time: what already waits in the queue is a dialog or a menu, too.
	std::string CreatureMenu(std::uint32_t Id) override
	{
		if (!IsInGame()) return NotInGame;
		if (::GUI().ModalWindow != nullptr || ::Interaction().PeekMessageType() != 0) return MenuIsOpen;
		if (::Creatures().FindOpponent(Id) == nullptr) return NoSuchCreature;
		::Interaction().AddMessage(MESSAGE_CREATURE_MENU, static_cast<std::intptr_t>(Id), 0);
		return {};
	}

	// One that has gone meanwhile gets the menu of the free space.
	std::string VipMenu(std::uint32_t Id) override
	{
		if (!IsInGame()) return NotInGame;
		if (::GUI().ModalWindow != nullptr || ::Interaction().PeekMessageType() != 0) return MenuIsOpen;
		::Interaction().AddMessage(MESSAGE_BUDDY_MENU, static_cast<std::intptr_t>(Id), 0);
		return {};
	}

	// As a double click in the VIP window.
	std::string OpenPrivateChat(std::string_view Name) override
	{
		if (const char *Reason = Obstacle()) return Reason;
		const std::string Player = text::Utf8ToCp1252(Name);
		if (!IsPlayerName(Player)) return NoPlayerName;
		::Communication().SendOpenPrivateConversation(Player.c_str());
		return {};
	}

	// As a click in the trade's window.
	std::string InspectTrade(bool IsPartner, int Index) override
	{
		if (const char *Reason = Obstacle()) return Reason;
		if (!::Inventory().IsTrading()) return NoTrade;
		if (!In(Index, 1, IsPartner ? ::Inventory().GetCounterOfferCount() : ::Inventory().GetOwnOfferCount())) return "there is no such item in this offer";
		if (!IsMouseBusy()) ::Communication().SendInspectTrade(IsPartner ? 1 : 0, Index - 1);
		return {};
	}

	std::string AcceptTrade(int Number) override
	{
		if (const char *Reason = Obstacle()) return Reason;
		if (!::Inventory().HasCounterOffer() || ::Inventory().IsTradeAccepted()) return "there is no offer to accept";
		if (Number != ::Inventory().GetOffersNumber()) return OffersChanged;
		::Inventory().SetTradeAccepted();
		::Communication().SendAcceptTrade();
		return {};
	}

	std::string LookAtWare(int Id, int Data) override
	{
		if (const char *Reason = Obstacle()) return Reason;
		if (!FindWare(Id, Data, &TWareView::MaxBuy)) return NoSuchWare;
		if (!IsMouseBusy()) ::Communication().SendLookInShop(Id, Data);
		return {};
	}

	std::string BuyWare(int Id, int Data, int Amount) override
	{
		if (const char *Reason = Obstacle()) return Reason;
		const std::optional<TWareView> Ware = FindWare(Id, Data, &TWareView::MaxBuy);
		if (!Ware) return NoSuchWare;
		if (!In(Amount, 1, Ware->MaxBuy)) return "you can't buy so many of this";
		::Communication().SendPurchase(Id, Data, Amount, ::Preferences().GetIgnoreCapacity(), ::Preferences().GetBuyWithBackpacks());
		return {};
	}

	std::string SellWare(int Id, int Data, int Amount) override
	{
		if (const char *Reason = Obstacle()) return Reason;
		const std::optional<TWareView> Ware = FindWare(Id, Data, &TWareView::MaxSell);
		if (!Ware) return NoSuchWare;
		if (!In(Amount, 1, Ware->MaxSell)) return "you can't sell so many of this";
		::Communication().SendSell(Id, Data, Amount, ::Preferences().GetSellEquipped());
		return {};
	}

	std::string NpcTradeMenu(bool IsBuying) override
	{
		using namespace buildconfig;
		if (!IsInGame()) return NotInGame;
		if (::GUI().ModalWindow != nullptr || ::Interaction().PeekMessageType() != 0) return MenuIsOpen;
		constexpr bool HasBuyMenu = !IsForced(OptionSortOrderBuy) || !IsForced(OptionBuyWithBackpacks) || !IsForced(OptionIgnoreCapacity);
		constexpr bool HasSellMenu = !IsForced(OptionSortOrderSell) || !IsForced(OptionSellEquipped);
		if (IsBuying ? HasBuyMenu : HasSellMenu) ::Interaction().AddMessage(MESSAGE_NPC_TRADE_MENU, IsBuying ? 1 : 0, 0);
		return {};
	}

	std::string SetFightModes(std::string_view Attack, bool IsChasing, bool IsSecure, std::string_view Pvp) override
	{
		if (const char *Reason = Obstacle()) return Reason;
		if (!Pvp.empty() && Pvp != "dove" && !::Communication().HasExpertMode) return "the server has no expert mode";
		::Preferences().SetAttackMode(ATTACK_OFFENSIVE + static_cast<int>(WordIndex(AttackWords, Attack).value_or(1)));
		::Preferences().SetChaseMode(IsChasing ? CHASE_ON : CHASE_STAND);
		::Preferences().SetSecureMode(IsSecure);
		if (!Pvp.empty()) ::Communication().PvpMode = static_cast<uint8>(WordIndex(PvpWords, Pvp).value_or(0));
		::Communication().SendFightModes();
		return {};
	}

	std::string ShowChat(std::string_view Key) override
	{
		return WithChat(Key, [](TChats &All, const std::string &Its) {
			All.Show(Its);
			return std::string();
		});
	}
	std::string MoveChat(std::string_view Key, int Index) override
	{
		return WithChat(Key, [Index](TChats &All, const std::string &Its) {
			All.Move(Its, (std::max)(Index, 1) - 1);
			return std::string();
		});
	}
	std::string CloseChat(std::string_view Key) override
	{
		return WithChat(Key, [](TChats &All, const std::string &Its) -> std::string {
			if (All.Find(Its)->Buffer->IsDefault() || All.Find(Its)->Buffer->IsServerLog()) return "this channel can't be closed";
			if (const char *Reason = Obstacle()) return Reason;
			All.Close(Its);
			return {};
		});
	}
	std::string SetServerMessages(std::string_view Key, bool IsOn) override
	{
		return WithChat(Key, [IsOn](const TChats &All, const std::string &Its) -> std::string {
			TTalkBuffer &Buffer = *All.Find(Its)->Buffer;
			if (Buffer.IsServerLog()) return "this channel always has them";
			if (Buffer.IsDefault()) return HasServerLog(::Preferences().GetClientVersion()) ? "this channel never has them" : "this channel always has them";
			Buffer.ShowMessages = IsOn;
			return {};
		});
	}
	std::string ChatMenu(std::string_view Key) override
	{
		return WithChat(Key, [](TChats &All, const std::string &Its) -> std::string {
			if (::GUI().ModalWindow != nullptr || ::Interaction().PeekMessageType() != 0) return MenuIsOpen;
			All.MenuKey = Its;
			::Interaction().AddMessage(MESSAGE_CHANNEL_MENU, 0, 0);
			return {};
		});
	}
	std::string SendChat(std::string_view Key, std::string_view Text, std::string &Rest) override
	{
		return WithChat(Key, [&](TChats &All, const std::string &Its) -> std::string {
			if (const char *Reason = Obstacle()) return Reason;
			const std::string Line = text::Utf8ToCp1252(Text);
			if (Line.size() > MaxText) return "the text is longer than 255 characters";
			if (std::ranges::any_of(Line, IsControl)) return "the text has a line break or another control character";
			if (!Line.empty() && !All.Find(Its)->Buffer->CanWrite()) return "nobody can write in this channel now";
			Rest = text::Cp1252ToUtf8(All.Return(Its, Line));
			return {};
		});
	}
	void SetVolume(std::string_view Volume) override
	{
		TChats *const All = OpenChats();
		if (const std::optional<std::size_t> Its = WordIndex(VolumeWords, Volume); All != nullptr && Its) All->SetVolume(TALK_SAY + static_cast<int>(*Its));
	}
	void OpenLine() override
	{
		if (TChats *const All = OpenChats(); All != nullptr) All->OpenLine();
	}

	TDialogState DialogState() override { return DialogStateNow(); }
	std::optional<TDialogView> Dialog() override { return DialogNow(); }
	std::string AnswerDialog(int Number, std::string_view Answer, const TJson &Values) override { return patella::AnswerDialog(Number, Answer, Values); }
	void NoteDialog(int Number, const TJson &Values) override { patella::NoteDialog(Number, Values); }
	bool BlinkState() override { return ::Interaction().GetBlinkState(); }

	std::optional<std::string> CaughtException() override
	{
		try {
			throw;
		} catch (const TMyException &Error) {
			return text::Cp1252ToUtf8(Error.GetMessage());
		} catch (const TProgramError &Error) {
			const char *Text = GetErrorText(static_cast<int>(Error.Code));
			return Text == nullptr ? std::string("the client's error") : text::Cp1252ToUtf8(Text);
		} catch (const char *Error) {
			return Error == nullptr ? std::string("the client's error") : text::Cp1252ToUtf8(Error);
		} catch (...) {
			return std::nullopt;
		}
	}

private:
	double Second = 0; // when the count of Lines began
	int Lines = 0;     // that were written in it
	bool ToldOfLines = false;
	bool WantsFullscreen = false;
	std::optional<std::string> GameWorld; // while a character is in the game

	template <typename TJob> static std::string WithChat(std::string_view Key, const TJob &Job)
	{
		TChats *const All = OpenChats();
		if (All == nullptr) return NotInGame;
		const std::string Its = text::Utf8ToCp1252(Key);
		return All->Find(Its) == nullptr ? std::string(NoSuchChat) : Job(*All, Its);
	}

	static std::string CharacterWorld()
	{
		const int Character = ::Session().GetActiveCharacter();
		if (!In(Character, 0, ::Session().GetAccountCharacters() - 1)) return {};
		const char *Name = ::Session().GetCharacterWorld(Character);
		return Name == nullptr ? std::string() : text::Cp1252ToUtf8(Name);
	}

	// The console, where it may have one more line in this second.
	TChats *ConsoleForLine(bool IsError)
	{
		TChats *const Console = OpenChats();
		if (Console == nullptr) return nullptr;
		const double Now = Milliseconds();
		if (Now - Second >= 1000) {
			Second = Now;
			Lines = 0;
		}
		if (Lines < (IsError ? LinesInASecond : LinesInASecond - LinesInASecondKept)) return Console;
		if (!IsError && !std::exchange(ToldOfLines, true) && Console->AddModsLine(TooManyLines, true)) ++Lines;
		return nullptr;
	}

	static std::string ConsoleLine(std::string_view Text)
	{
		std::string Line = text::Utf8ToCp1252(Text);
		std::ranges::replace_if(Line, IsControl, ' ');
		if (Line.size() > MaxText) Line.resize(MaxText);
		return Line;
	}

	static std::string SayTo(const std::string &Name, const std::string &Line)
	{
		if (!IsPlayerName(Name)) return NoPlayerName;
		const TCreature *Player = PlayerCreature();
		if (CompareStrings(Name.c_str(), Player->Name, -1) == 0) return "you can't send a message to yourself";
		::Talk().AddChannelNotice(Player->Name, Line.c_str(), TALK_PRIVATE_MESSAGE, Name.c_str(), -1);
		::Communication().SendTalk(TALK_PRIVATE_MESSAGE, Name.c_str(), Line.c_str());
		return {};
	}

	static std::string SayInChannel(std::string_view To, const std::string &Line)
	{
		int Channel = -1;
		const std::from_chars_result Read = std::from_chars(To.data(), To.data() + To.size(), Channel);
		TTalkBuffer *Buffer = nullptr;
		if (Read.ec == std::errc() && Read.ptr == To.data() + To.size() && Channel >= 0)
			Buffer = ::Talk().GetTextBuffer(TALK_CHANNEL_CALL, nullptr, Channel);
		if (Buffer == nullptr) return "this channel is not open";
		if (!Buffer->CanWrite()) return "this channel is closed";
		::Communication().SendTalk(TALK_CHANNEL_CALL, Channel, Line.c_str());
		return {};
	}
};

class TClientSettings final : public THostSettings {
public:
	explicit TClientSettings(TClientGame &InGame) : Game(InGame) {}

	bool Allowed() override { return ::Preferences().GetModsAllowed(); }
	bool Developer() override { return ::Preferences().GetModDeveloper(); }
	std::vector<std::string> Mods() override { return ::Preferences().GetMods(); }

	void SetMods(const std::vector<std::string> &Entries) override
	{
		if (!::Preferences().SetMods(Entries)) throw std::runtime_error("Patella.ini can't hold this list of mods");
		Save();
	}

	bool OwnModulesOnly() override { return !::Preferences().GetModulesInFolder() || platform::HasArgument("--own-modules"); }
	bool SkinsAllowed() override { return ::Preferences().GetSkinsAllowed(); }
	std::string Skin() override { return platform::HasArgument("--own-modules") ? std::string() : ::Preferences().GetSkin(); }

	void SetSkin(const std::string &Id) override
	{
		::Preferences().SetSkin(Id);
		Save();
	}

	// Without its files the client has no pictures: those of the look "modern".
	std::string NeededSkin() override { return ::ObjectTypes().HasFiles() ? std::string() : "modern"; }

private:
	TClientGame &Game;

	void Save()
	{
		if (!::Preferences().SavePreferences(::Talk())) Game.Print("[Mods] Patella.ini can't be read or written: your choice holds until the client ends", true);
	}
};

// ---- The deep stack ----

struct TDeepJob {
	void (*Job)(void *);
	void *Data;
};

int SDLCALL RunDeepJob(void *Data)
{
	const auto *Job = static_cast<const TDeepJob *>(Data);
	Job->Job(Job->Data);
	return 0;
}

// TDeepStack.
bool RunOnDeepStack(void (*Job)(void *), void *Data)
{
	TDeepJob Work{Job, Data};
	const SDL_PropertiesID Properties = SDL_CreateProperties();
	if (Properties == 0) return false;
	SDL_Thread *Thread = nullptr;
	if (SDL_SetPointerProperty(Properties, SDL_PROP_THREAD_CREATE_ENTRY_FUNCTION_POINTER, reinterpret_cast<void *>(RunDeepJob))
		&& SDL_SetPointerProperty(Properties, SDL_PROP_THREAD_CREATE_USERDATA_POINTER, &Work)
		&& SDL_SetStringProperty(Properties, SDL_PROP_THREAD_CREATE_NAME_STRING, "mods")
		&& SDL_SetNumberProperty(Properties, SDL_PROP_THREAD_CREATE_STACKSIZE_NUMBER, DeepStackBytes))
		Thread = SDL_CreateThreadWithProperties(Properties);
	SDL_DestroyProperties(Properties);
	if (Thread == nullptr) return false;
	SDL_WaitThread(Thread, nullptr);
	return true;
}

// ---- The one IMods ----

// The host is made where it is first needed, never by the functions that only pass something on.
class TClientMods final : public IMods {
public:
	void Update() override
	{
		THost *Used = MakeHost();
		if (Used == nullptr) return;
		try {
			Game.NoteGame();
		} catch (...) {
			return; // no memory: the next pass tries again
		}
		Used->Update();
		ShowScreen();
		try {
			Game.ToggleFullscreen();
		} catch (...) {
			KeepException();
		}
	}
	void Settle() override
	{
		if (Host) Host->Settle();
	}
	void Stop() override
	{
		if (Host) Host->Stop();
	}
	void Close() noexcept override
	{
		IsOver = true;
		if (Host) Host->Close(); // the modules' screen goes before the library that draws it
		if (Windows) Windows->End();
	}
	void Abandon() noexcept override
	{
		IsOver = true;
		if (Host) Host->Abandon();
		static_cast<void>(Host.release()); // NOLINT(bugprone-unused-return-value): as the windows, all of it is left
		if (Windows) Windows->Abandon();
	}
	bool TakeKey(int Code, bool Repeat) override { return Host && Host->TakeKey(Code, Repeat); }
	bool TakeModuleKey(int Code, bool Repeat) override { return Host && Host->TakeModuleKey(Code, Repeat); }
	bool TakeNextKey(int Code) override { return Host && Host->TakeNextKey(Code); }
	void Talk(int Mode, const char *Speaker, int Level, int Channel, const char *Text) override
	{
		if (Host) Host->Talk(Mode, Speaker, Level, Channel, Text);
	}
	void ServerText(int Mode, const char *Text) override
	{
		if (Host) Host->ServerText(Mode, Text);
	}
	std::vector<TModInfo> List() override
	{
		THost *Used = MakeHost();
		return Used == nullptr ? std::vector<TModInfo>() : Used->List();
	}
	std::string Folder() override
	{
		THost *Used = MakeHost();
		return Used == nullptr ? std::string() : Used->Folder();
	}
	void SetOn(const std::string &Id, bool On) override
	{
		if (THost *Used = MakeHost()) Used->SetOn(Id, On);
	}
	void Reload(const std::string &Id) override
	{
		if (THost *Used = MakeHost()) Used->Reload(Id);
	}
	void ShowWindows(const std::string &Id) override
	{
		if (Host) Host->ShowWindows(Id);
	}
	std::vector<TModEntry> MenuEntries(std::string_view Menu) override { return Host ? Host->MenuEntries(Menu) : std::vector<TModEntry>(); }
	void ChooseEntry(int Number, TTarget Target) override
	{
		if (Host) Host->ChooseEntry(Number, std::move(Target));
	}
	void Picked(TTarget Target) override
	{
		if (Host) Host->Picked(std::move(Target));
	}
	const std::vector<TMark> &Marks() override
	{
		static const std::vector<TMark> None;
		return Host ? Host->Marks() : None;
	}
	unsigned MarksVersion() override { return Host ? Host->MarksVersion() : 0; }
	std::optional<TJson> SettingsOf(const std::string &Id) override { return Host ? Host->SettingsOf(Id) : std::nullopt; }
	std::string ChangeSettings(const std::string &Id, const TJson &Values) override { return Host ? Host->ChangeSettings(Id, Values) : std::string(); }
	TSkinList Skins() override
	{
		THost *Used = MakeHost();
		return Used == nullptr ? TSkinList() : Used->Skins();
	}
	void SelectSkin(const std::string &Id) override
	{
		if (THost *Used = MakeHost()) Used->SelectSkin(Id);
	}
	// The row asks each second: without it, or after an error in it, the client shows both itself.
	bool HasTopBar() const override
	{
		const int Ago = FramerateAsked ? GetMilliseconds() - *FramerateAsked : -1;
		return Host != nullptr && Host->HasTopBar() && Ago >= 0 && Ago < 3000;
	}
	void MakeSkin() override
	{
		if (THost *Used = MakeHost()) Used->MakeSkin();
	}


private:
	TClientGame Game;
	TClientSettings Settings{Game};
	std::unique_ptr<IClientWindows> Windows;
	std::unique_ptr<THost> Host;
	bool IsOver = false;

	THost *MakeHost()
	{
		if (Host || IsOver) return Host.get();
		try {
			const std::filesystem::path Folder = platform::SystemFileSystem().SettingsFolder();
			Windows = MakeClientWindows(Game, Folder / "mod-data");
			TModuleParts Parts{OwnFiles(), [this] { return Windows->MakeScreen(); }, [this](std::string_view Text) { return Windows->SetBaseStyle(Text); }, {}, {}, &ClientParts()};
			if (buildconfig::Enforce(buildconfig::OptionSkins, true)) { // the classic client may end at any time
				Parts.SetSkinStyle = [this](std::string_view Text) { return Windows->SetSkinStyle(Text); };
				Parts.SetSkinPicture = [this](std::string_view Png) { return Windows->SetSkinPicture(Png); };
				Parts.SetSkinImages = [this](const std::vector<TImageFile> &Files) { return Windows->SetSkinImages(Files); };
				Parts.OwnImages = [this] { return Windows->OwnImages(); };
				Parts.OwnSkins = OwnSkins();
			}
			Host = std::make_unique<THost>(Game, *Windows, RunOnDeepStack, THostFolders{Folder / "mods", Folder / "mod-data", Folder / "modules", Folder / "skins"}, Settings, std::move(Parts));
		} catch (...) {
			return nullptr; // no memory: the next pass tries again
		}
		return Host.get();
	}
};

} // namespace

std::optional<TTarget> TargetOfCreature(std::uint32_t Id)
{
	const TCreature *const Its = ::Creatures().SeenCreature(Id); // the client still knows those that have left
	if (Its == nullptr) return std::nullopt;
	TTarget Target;
	Target.Creature = CreatureView(*Its);
	Target.Position = Target.Creature->Position;
	return Target;
}

TTarget TargetOfObject(const TObject &Object, int x, int y, int z)
{
	TTarget Target;
	if (Object.Type != 0 && Object.Type != CREATURE) Target.Item = ItemView(Object);
	if (x != POSITION_NOT_ON_MAP) Target.Position = TPosition{x, y, z};
	return Target;
}

} // namespace patella::mods

patella::mods::IMods &Mods()
{
	static patella::mods::TClientMods TheMods;
	return TheMods;
}

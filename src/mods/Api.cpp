#include "mods/Api.h"

#include "mods/ClientApi.h"
#include "mods/Json.h"
#include "mods/KeyName.h"
#include "mods/Machine.h"
#include "mods/Package.h"
#include "mods/ScreenApi.h"
#include "mods/UiApi.h"
#include "types/Cp1252.h"

#include <lua.h>
#include <lualib.h>

#include <algorithm>
#include <charconv>
#include <climits>
#include <cmath>
#include <cstring>
#include <exception>
#include <format>
#include <fstream>
#include <iterator>
#include <map>
#include <new>
#include <stdexcept>
#include <system_error>
#include <type_traits>
#include <variant>

namespace patella::mods {

// One call from a mod. The accessors are for arguments that were checked; they count from 1.
struct TCallContext {
	lua_State *L;
	TModContext &Context;
	const TApiEntry &Entry;

	[[nodiscard]] bool Has(int Argument) const { return !lua_isnoneornil(L, Argument); }
	[[nodiscard]] std::string_view Text(int Argument) const
	{
		std::size_t Size = 0;
		const char *Begin = lua_tolstring(L, Argument, &Size);
		return {Begin, Size};
	}
	[[nodiscard]] double Number(int Argument) const { return lua_tonumber(L, Argument); }
	[[nodiscard]] int Integer(int Argument) const { return static_cast<int>(Number(Argument)); }
	[[nodiscard]] std::uint32_t Id(int Argument) const { return static_cast<std::uint32_t>(Number(Argument)); }
	[[nodiscard]] std::uint32_t CreatureId(int Argument) const { return static_cast<std::uint32_t>(Field(Argument, "id")); }
	[[nodiscard]] int WareId(int Argument) const { return static_cast<int>(Field(Argument, "id")); }
	[[nodiscard]] int WareData(int Argument) const { return static_cast<int>(Field(Argument, "data")); }
	[[nodiscard]] TPosition Position(int Argument) const
	{
		return {static_cast<int>(Field(Argument, "x")), static_cast<int>(Field(Argument, "y")), static_cast<int>(Field(Argument, "z"))};
	}
	// The place of the text among the words that the argument allows.
	[[nodiscard]] std::size_t WordAt(int Argument) const
	{
		return WordIndex(Entry.Arguments[static_cast<std::size_t>(Argument) - 1].Words, Text(Argument)).value_or(0);
	}

	// "act.say: Reason"
	[[nodiscard]] std::string Message(std::string_view Reason) const
	{
		return std::format("{}{}{}: {}", Entry.Area, *Entry.Area != '\0' ? "." : "", Entry.Name, Reason);
	}
	// Ends the call with "main.luau:12: act.say: Reason".
	[[noreturn]] void Fail(std::string_view Reason) const
	{
		const std::string Whole = Message(Reason);
		lua_settop(L, 0);
		luaL_where(L, 1);
		lua_pushlstring(L, Whole.data(), Whole.size());
		lua_concat(L, 2);
		lua_error(L);
	}

private:
	[[nodiscard]] double Field(int Argument, const char *Name) const
	{
		lua_rawgetfield(L, Argument, Name);
		const double Value = lua_tonumber(L, -1);
		lua_pop(L, 1);
		return Value;
	}
};

namespace {

// Longer texts are refused: none of the functions has a use for them.
constexpr std::size_t MaxText = std::size_t{64} << 10;
// What print and chat.print show of a text.
constexpr std::size_t MaxLine = 1000;
// Of the game's answer to an action; an error's text is cut at 300 bytes, its place included.
constexpr std::size_t MaxRefusal = 200;
// Characters of what keys.bind says of a key, and of a menu's entry.
constexpr std::size_t MaxLabel = 60;
constexpr int MaxMenuEntries = 40;
constexpr const char *NotInVersion = "not in this version";
constexpr const char *NoTrade = "there is no trade";

// ---- Values for the mod ----

// One field of a view: how it is pushed, and what the type file says of it.
template <typename TView>
struct TViewField {
	const char *Name;
	TType Type;
	bool MayBeNil;
	const char *Words;
	const char *Help;
	void (*Push)(lua_State *, const TView &);
};

template <typename TValue>
void PushValue(lua_State *L, const std::optional<TValue> &Value);
template <typename TValue>
void PushValue(lua_State *L, const std::vector<TValue> &Values);

template <typename TValue>
void PushValue(lua_State *L, const TValue &Value)
{
	if constexpr (std::is_same_v<TValue, bool>)
		lua_pushboolean(L, Value ? 1 : 0);
	else if constexpr (std::is_arithmetic_v<TValue>)
		lua_pushnumber(L, static_cast<double>(Value));
	else if constexpr (std::is_same_v<TValue, std::string>)
		lua_pushlstring(L, Value.data(), Value.size());
	else if constexpr (std::is_same_v<TValue, std::variant<std::string, int>>)
		std::visit([L](const auto &Its) { PushValue(L, Its); }, Value);
	else
		PushView(L, Value);
}

template <typename TValue>
void PushValue(lua_State *L, const std::optional<TValue> &Value)
{
	if (Value)
		PushValue(L, *Value);
	else
		lua_pushnil(L);
}

template <typename TValue>
void PushValue(lua_State *L, const std::vector<TValue> &Values)
{
	lua_createtable(L, static_cast<int>(Values.size()), 0);
	int Index = 0;
	for (const TValue &Value : Values) {
		PushValue(L, Value);
		lua_rawseti(L, -2, ++Index);
	}
}

template <auto Member, typename TView>
void PushMember(lua_State *L, const TView &View)
{
	PushValue(L, View.*Member);
}

template <typename TView>
void PushNothing(lua_State *L, const TView &)
{
	lua_pushnil(L);
}

constexpr TViewField<TPosition> PositionFields[] = {
	{"x", TType::Integer, false, nullptr, "Grows to the east.", PushMember<&TPosition::X>},
	{"y", TType::Integer, false, nullptr, "Grows to the south.", PushMember<&TPosition::Y>},
	{"z", TType::Integer, false, nullptr, "The floor: 7 is the ground, less is higher.", PushMember<&TPosition::Z>},
};

constexpr TViewField<TItem> ItemFields[] = {
	{"id", TType::Integer, false, nullptr, "The number of the kind of item.", PushMember<&TItem::Id>},
	{"count", TType::Integer, false, nullptr, "How many are in the pile; 1 for an item that doesn't pile up.", PushMember<&TItem::Count>},
	{"data", TType::Integer, false, nullptr, "The count for <item>: how many, or the kind of a liquid.", PushMember<&TItem::Data>},
	{"label", TType::Text, false, nullptr, "The number that the client writes on the picture; empty for none.", PushMember<&TItem::Label>},
	{"isLabelOnTop", TType::Boolean, false, nullptr, "Whether that is at the top, as charges are, and not at the bottom.", PushMember<&TItem::IsLabelOnTop>},
};

constexpr TViewField<TSkill> SkillFields[] = {
	{"level", TType::Integer, false, nullptr, "The skill's level.", PushMember<&TSkill::Level>},
	{"percent", TType::Integer, false, nullptr, "How much of the way to the next level is done, 0 to 100.", PushMember<&TSkill::Percent>},
	{"base", TType::Integer, false, nullptr, "The level without spells and equipment, where the server tells it; else the level.", PushMember<&TSkill::Base>},
};

constexpr TViewField<TDetailsView> DetailsFields[] = {
	{"speed", TType::Integer, false, nullptr, "How fast you walk.", PushMember<&TDetailsView::Speed>},
	{"baseSpeed", TType::Integer, false, nullptr, "The same without spells and equipment.", PushMember<&TDetailsView::BaseSpeed>},
	{"food", TType::Integer, false, nullptr, "For so many seconds you regenerate.", PushMember<&TDetailsView::Food>},
	{"offlineTraining", TType::Integer, false, nullptr, "The minutes of offline training that you have left.", PushMember<&TDetailsView::OfflineTraining>},
	{"experienceRate", TType::Integer, false, nullptr, "How much of the usual experience you gain, in percent.", PushMember<&TDetailsView::ExperienceRate>},
	{"baseMagicLevel", TType::Integer, false, nullptr, "Your magic level without spells and equipment.", PushMember<&TDetailsView::BaseMagicLevel>},
	{"criticalChance", TType::Integer, false, nullptr, "The chance of a critical hit, in percent.", PushMember<&TDetailsView::CriticalChance>},
	{"criticalDamage", TType::Integer, false, nullptr, "How much more damage it causes, in percent.", PushMember<&TDetailsView::CriticalDamage>},
	{"lifeLeechChance", TType::Integer, false, nullptr, "The chance to gain hit points by a hit, in percent.", PushMember<&TDetailsView::LifeLeechChance>},
	{"lifeLeech", TType::Integer, false, nullptr, "How much of the damage you gain then, in percent.", PushMember<&TDetailsView::LifeLeech>},
	{"manaLeechChance", TType::Integer, false, nullptr, "The chance to gain mana by a hit, in percent.", PushMember<&TDetailsView::ManaLeechChance>},
	{"manaLeech", TType::Integer, false, nullptr, "How much of the damage you gain then, in percent.", PushMember<&TDetailsView::ManaLeech>},
	{"dayKills", TType::Integer, false, nullptr, "How near your unjustified kills of 24 hours are to the next skull, in percent.", PushMember<&TDetailsView::DayKills>},
	{"dayKillsLeft", TType::Integer, false, nullptr, "How many are left until then.", PushMember<&TDetailsView::DayKillsLeft>},
	{"weekKills", TType::Integer, false, nullptr, "How near your unjustified kills of 7 days are to the next skull, in percent.", PushMember<&TDetailsView::WeekKills>},
	{"weekKillsLeft", TType::Integer, false, nullptr, "How many are left until then.", PushMember<&TDetailsView::WeekKillsLeft>},
	{"monthKills", TType::Integer, false, nullptr, "How near your unjustified kills of 30 days are to the next skull, in percent.", PushMember<&TDetailsView::MonthKills>},
	{"monthKillsLeft", TType::Integer, false, nullptr, "How many are left until then.", PushMember<&TDetailsView::MonthKillsLeft>},
	{"skullDays", TType::Integer, false, nullptr, "For so many days you still have your red or black skull.", PushMember<&TDetailsView::SkullDays>},
	{"canBoost", TType::Boolean, false, nullptr, "Whether the Store sells you more experience now.", PushMember<&TDetailsView::CanBoost>},
	{"isBlessed", TType::Boolean, false, nullptr, "Whether you have the Adventurer's Blessing.", PushMember<&TDetailsView::IsBlessed>},
};

constexpr TViewField<TCooldownView> CooldownFields[] = {
	{"isGroup", TType::Boolean, false, nullptr, "Whether it is of a group of spells.", PushMember<&TCooldownView::IsGroup>},
	{"number", TType::Integer, false, nullptr, "The group's number, 1 attack, 2 healing, 3 support, 4 special; or the spell's.", PushMember<&TCooldownView::Number>},
	{"length", TType::Number, false, nullptr, "All of its milliseconds.", PushMember<&TCooldownView::Length>},
	{"left", TType::Number, false, nullptr, "Those that were left when you asked.", PushMember<&TCooldownView::Left>},
};

constexpr TViewField<TStateView> StateFields[] = {
	{"icon", TType::Text, false, nullptr, "The end of its skin's name, such as \"poisoned\" of \"state-poisoned\".", PushMember<&TStateView::Icon>},
	{"text", TType::Text, false, nullptr, "What the client says of it.", PushMember<&TStateView::Text>},
};

constexpr TViewField<TFightModes> FightModesFields[] = {
	{"attack", TType::Text, false, AttackWords, "How you fight.", PushMember<&TFightModes::Attack>},
	{"isChasing", TType::Boolean, false, nullptr, "Whether you run after the creature that you attack.", PushMember<&TFightModes::IsChasing>},
	{"isSecure", TType::Boolean, false, nullptr, "Whether you can't attack unmarked characters.", PushMember<&TFightModes::IsSecure>},
	{"pvp", TType::Text, false, PvpWords, "Whom you may attack in secure mode; always dove unless game.has(\"pvpModes\").", PushMember<&TFightModes::Pvp>},
	{"hasExpert", TType::Boolean, false, nullptr, "Whether the server lets you choose pvp.", PushMember<&TFightModes::HasExpert>},
};

constexpr TViewField<TCreatureView> CreatureFields[] = {
	{"id", TType::Id, false, nullptr, "Stays the same while the creature is in the game.", PushMember<&TCreatureView::Id>},
	{"name", TType::Text, false, nullptr, "The creature's name.", PushMember<&TCreatureView::Name>},
	{"healthPercent", TType::Integer, false, nullptr, "Its health, 0 to 100.", PushMember<&TCreatureView::HealthPercent>},
	{"position", TType::Position, false, nullptr, "Where it stands.", PushMember<&TCreatureView::Position>},
	{"outfit", TType::Integer, false, nullptr, "The number of its outfit.", PushMember<&TCreatureView::Outfit>},
	{"skull", TType::Integer, false, nullptr, "The number of its skull; 0 for none.", PushMember<&TCreatureView::Skull>},
	{"speed", TType::Integer, false, nullptr, "Its walking speed.", PushMember<&TCreatureView::Speed>},
	{"isPlayer", TType::Boolean, false, nullptr, "True for a player, false for a monster or an NPC.", PushMember<&TCreatureView::IsPlayer>},
	{"shield", TType::Integer, false, nullptr, "The number of its party shield, 1 to 8; 0 for none.", PushMember<&TCreatureView::Shield>},
	{"shieldBlinks", TType::Boolean, false, nullptr, "Whether the client blinks its shield.", PushMember<&TCreatureView::ShieldBlinks>},
	{"skullBlinks", TType::Boolean, false, nullptr, "Whether the client blinks its skull, which is about to go.", PushMember<&TCreatureView::SkullBlinks>},
	{"emblem", TType::Integer, false, nullptr, "The number of its guild war emblem, 1 to 3; 0 for none.", PushMember<&TCreatureView::Emblem>},
	{"summon", TType::Integer, false, nullptr, "1 for your own summoned creature, 2 for another's; 0 for none, and always before 10.98.", PushMember<&TCreatureView::Summon>},
	{"hasHelpers", TType::Boolean, false, nullptr, "Whether five or more fight beside it, from 10.98 on.", PushMember<&TCreatureView::HasHelpers>},
};

constexpr TViewField<TContainerView> ContainerFields[] = {
	{"number", TType::Integer, false, nullptr, "The number of its window, for containers.get.", PushMember<&TContainerView::Number>},
	{"name", TType::Text, false, nullptr, "The title of its window.", PushMember<&TContainerView::Name>},
	{"capacity", TType::Integer, false, nullptr, "How many places it has.", PushMember<&TContainerView::Capacity>},
	{"items", TType::Items, false, nullptr, "What lies in it, from the first place on. The list is your copy.", PushMember<&TContainerView::Items>},
	{"icon", TType::Integer, false, nullptr, "The number of the container's own item.", PushMember<&TContainerView::Icon>},
	{"hasUp", TType::Boolean, false, nullptr, "Whether it lies in another container, which can be opened in its place.", PushMember<&TContainerView::HasUp>},
	{"opening", TType::Integer, false, nullptr, "Another one each time the container is opened, also in the same window.", PushMember<&TContainerView::Opening>},
	{"page", TType::Integer, false, nullptr, "The number of the page that items has, from 1 on; 0 where it has no pages.", PushMember<&TContainerView::Page>},
	{"pages", TType::Integer, false, nullptr, "How many pages it has; 0 where it has none.", PushMember<&TContainerView::Pages>},
};

constexpr TViewField<TVipView> VipFields[] = {
	{"id", TType::Id, false, nullptr, "The number of this character, for ui.vipMenu.", PushMember<&TVipView::Id>},
	{"name", TType::Text, false, nullptr, "The character's name.", PushMember<&TVipView::Name>},
	{"icon", TType::Integer, false, nullptr, "The number of the picture that the player chose, 1 to 10; 0 for none.", PushMember<&TVipView::Icon>},
	{"isOnline", TType::Boolean, false, nullptr, "Whether the character is in the game.", PushMember<&TVipView::IsOnline>},
	{"isNew", TType::Boolean, false, nullptr, "Whether it has come online a moment ago.", PushMember<&TVipView::IsNew>},
};

constexpr TViewField<TChatView> ChatFields[] = {
	{"key", TType::Text, false, nullptr, "Its name for the functions of chats and for <chat>: the same as long as it is open.", PushMember<&TChatView::Key>},
	{"title", TType::Text, false, nullptr, "What its tab says.", PushMember<&TChatView::Title>},
	{"canClose", TType::Boolean, false, nullptr, "Whether it can be closed: not the first one.", PushMember<&TChatView::CanClose>},
	{"canWrite", TType::Boolean, false, nullptr, "Whether you can write there now.", PushMember<&TChatView::CanWrite>},
	{"hasVolume", TType::Boolean, false, nullptr, "Whether chats.volume counts there.", PushMember<&TChatView::HasVolume>},
	{"showsServerMessages", TType::Boolean, false, nullptr, "Whether the server's messages are shown there, too.", PushMember<&TChatView::ShowsServerMessages>},
	{"lines", TType::Integer, false, nullptr, "How many lines have come since it was opened; it never goes down.", PushMember<&TChatView::Lines>},
	{"isUnread", TType::Boolean, false, nullptr, "Whether lines have come while another one was in front.", PushMember<&TChatView::IsUnread>},
	{"isFlashing", TType::Boolean, false, nullptr, "Whether the last of these came a moment ago.", PushMember<&TChatView::IsFlashing>},
};

constexpr TViewField<TTradeItem> TradeItemFields[] = {
	{"id", TType::Integer, false, nullptr, "The item's number, for <item>.", PushMember<&TTradeItem::Id>},
	{"count", TType::Integer, false, nullptr, "For <item>: how many, or the kind of a liquid.", PushMember<&TTradeItem::Count>},
	{"label", TType::Text, false, nullptr, "The number that the client writes on the picture; empty for none.", PushMember<&TTradeItem::Label>},
	{"isLabelOnTop", TType::Boolean, false, nullptr, "Whether that is at the top, as charges are, and not at the bottom.", PushMember<&TTradeItem::IsLabelOnTop>},
};

constexpr TViewField<TTradeView> TradeFields[] = {
	{"number", TType::Integer, false, nullptr, "Another one with each offer that comes, yours or the other player's.", PushMember<&TTradeView::Number>},
	{"ownName", TType::Text, false, nullptr, "Your name; empty while you offer nothing.", PushMember<&TTradeView::OwnName>},
	{"partnerName", TType::Text, false, nullptr, "The other player's name; empty while nothing is offered.", PushMember<&TTradeView::PartnerName>},
	{"own", TType::TradeItems, false, nullptr, "What you offer.", PushMember<&TTradeView::Own>},
	{"partner", TType::TradeItems, false, nullptr, "What the other player offers.", PushMember<&TTradeView::Partner>},
	{"hasAnswer", TType::Boolean, false, nullptr, "Whether the other player's offer has come, even one of nothing.", PushMember<&TTradeView::HasAnswer>},
	{"isAccepted", TType::Boolean, false, nullptr, "Whether you have accepted the trade.", PushMember<&TTradeView::IsAccepted>},
};

constexpr TViewField<TWareView> WareFields[] = {
	{"id", TType::Integer, false, nullptr, "The item's number, for <item>.", PushMember<&TWareView::Id>},
	{"data", TType::Integer, false, nullptr, "For <item>, as its count: the kind of a liquid. With id it tells one ware from another.", PushMember<&TWareView::Data>},
	{"name", TType::Text, false, nullptr, "The name the NPC gives it.", PushMember<&TWareView::Name>},
	{"weight", TType::Integer, false, nullptr, "The weight of one, in hundredths of an oz.", PushMember<&TWareView::Weight>},
	{"buyPrice", TType::Integer, false, nullptr, "What you pay for one; 0 where the NPC doesn't sell it.", PushMember<&TWareView::BuyPrice>},
	{"sellPrice", TType::Integer, false, nullptr, "What you get for one; 0 where the NPC doesn't buy it.", PushMember<&TWareView::SellPrice>},
	{"owned", TType::Integer, false, nullptr, "How many you have.", PushMember<&TWareView::Owned>},
	{"maxBuy", TType::Integer, false, nullptr, "The most you can buy now, 0 to 100: by your money, your capacity and your options.", PushMember<&TWareView::MaxBuy>},
	{"maxSell", TType::Integer, false, nullptr, "The most you can sell now, 0 to 100: with your options.", PushMember<&TWareView::MaxSell>},
	{"perBackpack", TType::Integer, false, nullptr, "How many go into one backpack.", PushMember<&TWareView::PerBackpack>},
	{"label", TType::Text, false, nullptr, "The number that the client writes on the picture; empty for none.", PushMember<&TWareView::Label>},
	{"isLabelOnTop", TType::Boolean, false, nullptr, "Whether that is at the top, as charges are, and not at the bottom.", PushMember<&TWareView::IsLabelOnTop>},
};

constexpr TViewField<TNpcTradeView> NpcTradeFields[] = {
	{"number", TType::Integer, false, nullptr, "Another one each time an NPC sends its wares; 0 until the client has made room for them.", PushMember<&TNpcTradeView::Number>},
	{"money", TType::Number, false, nullptr, "The gold you have.", PushMember<&TNpcTradeView::Money>},
	{"wares", TType::Wares, false, nullptr, "In the NPC's order; empty until the client has made room for them.", PushMember<&TNpcTradeView::Wares>},
	{"sortBuy", TType::Text, false, SortBuyWords, "The order that the player chose for buying.", PushMember<&TNpcTradeView::SortBuy>},
	{"sortSell", TType::Text, false, SortSellWords, "The order that the player chose for selling; by amount the most first.", PushMember<&TNpcTradeView::SortSell>},
	{"withBackpacks", TType::Boolean, false, nullptr, "Whether what you buy comes in backpacks, for 20 gold each.", PushMember<&TNpcTradeView::WithBackpacks>},
};

constexpr TViewField<TMessageView> MessageFields[] = {
	{"speaker", TType::Text, false, nullptr, "Who said it; empty where the server doesn't tell.", PushMember<&TMessageView::Speaker>},
	{"kind", TType::Text, false, TalkWords, "How it was said.", PushMember<&TMessageView::Kind>},
	{"channel", TType::Integer, true, nullptr, "The channel's number, for act.say; nil outside channels.", PushMember<&TMessageView::Channel>},
	{"text", TType::Text, false, nullptr, "What was said.", PushMember<&TMessageView::Text>},
	{"level", TType::Integer, true, nullptr, "The speaker's level; nil where the server doesn't tell.", PushMember<&TMessageView::Level>},
};

constexpr TViewField<TTarget> TargetFields[] = {
	{"creature", TType::Creature, true, nullptr, "The creature there, or nil. It may have gone since.", PushMember<&TTarget::Creature>},
	{"item", TType::Item, true, nullptr, "The item there, or nil.", PushMember<&TTarget::Item>},
	{"position", TType::Position, true, nullptr, "The field; nil for what you wear or have in a bag, and for a VIP. Of a creature clicked in a list it is where it stands.", PushMember<&TTarget::Position>},
	{"name", TType::Text, false, nullptr, "Of a VIP: the character's name; else empty.", PushMember<&TTarget::Name>},
};

constexpr TViewField<TModButtonView> ModButtonFields[] = {
	{"number", TType::Integer, false, nullptr, "For ui.pressModButton; no other button gets it again.", PushMember<&TModButtonView::Number>},
	{"text", TType::Text, false, nullptr, "What is written on it.", PushMember<&TModButtonView::Text>},
	{"tooltip", TType::Text, false, nullptr, "What the mouse shows over it.", PushMember<&TModButtonView::Tooltip>},
	{"mod", TType::Text, false, nullptr, "The name of its mod.", PushMember<&TModButtonView::ModName>},
};

constexpr TViewField<TPartPlace> PlaceFields[] = {
	{"height", TType::Integer, true, nullptr, "The height of what is in the window's frame, while it isn't minimized.", PushMember<&TPartPlace::Height>},
	{"width", TType::Integer, true, nullptr, "The window's width while it floats.", PushMember<&TPartPlace::Width>},
	{"x", TType::Integer, true, nullptr, "Where it floats.", PushMember<&TPartPlace::x>},
	{"y", TType::Integer, true, nullptr, "Where it floats.", PushMember<&TPartPlace::y>},
	{"isMinimized", TType::Boolean, true, nullptr, "Whether only its title is shown.", PushMember<&TPartPlace::IsMinimized>},
	{"isFloating", TType::Boolean, true, nullptr, "Whether it is in no column.", PushMember<&TPartPlace::IsFloating>},
	{"column", TType::Text, true, nullptr, "The name of its column. Only corelib says it, in window:onPlace: the client doesn't keep it.", PushNothing},
	{"index", TType::Integer, true, nullptr, "Its place there, 1 is the top. The client opens its own windows in this order at the next login, and doesn't give it back.", PushNothing},
};

constexpr TViewField<TPartView> PartFields[] = {
	{"name", TType::Text, false, nullptr, "The name for <part name=\"...\"/> and for the functions of client, such as \"battle\", \"bag-0\" or \"mod-1\".", PushMember<&TPartView::Name>},
	{"key", TType::Text, false, nullptr, "The same at each start of the client, for what you keep about it: the number in a mod's name isn't.", PushMember<&TPartView::Key>},
	{"title", TType::Text, false, nullptr, "The title of its window.", PushMember<&TPartView::Title>},
	{"titleTooltip", TType::Text, false, nullptr, "What the mouse shows over the title; may be empty.", PushMember<&TPartView::TitleTooltip>},
	{"icon", TType::TextOrInteger, false, nullptr, "The name of a skin, or an item's number.", PushMember<&TPartView::Icon>},
	{"height", TType::Integer, false, nullptr, "The height that it wants inside a window's frame.", PushMember<&TPartView::Height>},
	{"minHeight", TType::Integer, false, nullptr, "The least height that it can be drawn with.", PushMember<&TPartView::MinHeight>},
	{"maxHeight", TType::Integer, false, nullptr, "It needs no more than this.", PushMember<&TPartView::MaxHeight>},
	{"hasUp", TType::Boolean, false, nullptr, "Whether client.press has \"up\" for it: a bag that lies in another one.", PushMember<&TPartView::HasUp>},
	{"canFloat", TType::Boolean, false, nullptr, "Whether it may be outside of the columns.", PushMember<&TPartView::CanFloat>},
	{"isForced", TType::Boolean, false, nullptr, "Whether others make room for it: not for a mod's window that opened by itself.", PushMember<&TPartView::IsForced>},
	{"place", TType::Place, true, nullptr, "What client.remember kept of it, or nil.", PushMember<&TPartView::Place>},
};

// The kinds of views are also the names of their types and, in the registry, of their metatables.
template <typename TView, std::size_t Count>
void PushFields(lua_State *L, const TView &View, const TViewField<TView> (&Fields)[Count], const char *Kind)
{
	luaL_checkstack(L, 4, "the tables are too deep");
	lua_createtable(L, 0, static_cast<int>(Count));
	for (const TViewField<TView> &Field : Fields) {
		Field.Push(L, View);
		lua_rawsetfield(L, -2, Field.Name);
	}
	luaL_getmetatable(L, Kind);
	lua_setmetatable(L, -2);
	lua_setreadonly(L, -1, 1);
}

// ---- Texts ----

// One line of UTF-8, cut to Max bytes.
std::string OneLine(std::string_view Text, std::size_t Max)
{
	std::string Result;
	while (!Text.empty() && Result.size() < Max) {
		std::size_t Length = 1;
		while (Length <= 4 && !IsValidUtf8(Text.substr(0, Length))) ++Length;
		if (Length > 4) {
			Result += '?';
			Length = 1;
		} else if (const auto First = static_cast<unsigned char>(Text.front()); First < 0x20 || First == 0x7F)
			Result += ' ';
		else
			Result += Text.substr(0, Length);
		Text.remove_prefix((std::min)(Length, Text.size()));
	}
	if (!Text.empty()) Result += "...";
	return Result;
}

// With the mod's name in front.
std::string Line(const TModContext &Context, std::string_view Text)
{
	return std::format("[{}] {}", Context.ModName, OneLine(Text, MaxLine));
}

std::string Quoted(std::string_view Text)
{
	constexpr std::size_t MaxQuoted = 60;
	return Text.size() <= MaxQuoted ? std::format("\"{}\"", Text) : std::format("\"{}...\"", Text.substr(0, MaxQuoted));
}

std::string WithArticle(std::string_view TypeName)
{
	if (TypeName == "nil") return "nil";
	return std::format("{} {}", TypeName.find_first_of("aeio") == 0 ? "an" : "a", TypeName); // "a userdata"
}

// "a", "b" or "c"
std::string WordList(std::string_view Words)
{
	const std::size_t Count = WordCount(Words);
	std::string Result;
	for (std::size_t Index = 0; Index < Count; ++Index) {
		if (Index > 0) Result += Index + 1 < Count ? ", " : " or ";
		Result += Quoted(Word(Words, Index));
	}
	return Result;
}

// ---- Checking arguments ----
//
// Each answers with what is wrong with the value at Index, or with an empty text. Name is the argument's.

std::string WrongType(lua_State *L, int Index, std::string_view Name, std::string_view Wanted)
{
	if (lua_isnone(L, Index)) return std::format("{} is missing", Name);
	return std::format("{} must be {}, not {}", Name, Wanted, WithArticle(luaL_typename(L, Index)));
}

std::string NumberProblem(lua_State *L, int Index, std::string_view Name, TType Type)
{
	if (lua_type(L, Index) != LUA_TNUMBER) return WrongType(L, Index, Name, "a number");
	const double Value = lua_tonumber(L, Index);
	if (!std::isfinite(Value)) return std::format("{} must be a finite number", Name);
	if (Type != TType::Number && std::floor(Value) != Value) return std::format("{} must be a whole number, not {}", Name, Value);
	const double Lowest = Type == TType::Id ? 0.0 : static_cast<double>(INT_MIN);
	const double Highest = Type == TType::Id ? static_cast<double>(UINT_MAX) : static_cast<double>(INT_MAX);
	if (Value < Lowest || Value > Highest) return std::format("{} is out of range", Name);
	return {};
}

std::string TextProblem(lua_State *L, int Index, std::string_view Name, const char *Words = nullptr)
{
	if (lua_type(L, Index) != LUA_TSTRING) return WrongType(L, Index, Name, "a string");
	std::size_t Size = 0;
	const char *Begin = lua_tolstring(L, Index, &Size);
	const std::string_view Text(Begin, Size);
	if (Words != nullptr && !WordIndex(Words, Text)) return std::format("{} must be {}, not {}", Name, WordList(Words), Quoted(Text));
	if (Size > MaxText) return std::format("{} is too long", Name);
	if (!IsValidUtf8(Text)) return std::format("{} is not valid UTF-8", Name);
	return {};
}

// A text for one place on the screen, whose type was checked. Name: "label".
std::string LabelProblem(std::string_view Text, std::string_view Name)
{
	const auto IsControl = [](char Char) { return static_cast<unsigned char>(Char) < 0x20 || Char == 0x7F; };
	const auto Begins = [](char Char) { return (static_cast<unsigned char>(Char) & 0xC0) != 0x80; }; // a character of UTF-8
	if (Text.find_first_not_of(' ') == std::string_view::npos) return std::format("{} is empty", Name);
	if (std::ranges::any_of(Text, IsControl)) return std::format("{} must be one line, without control characters", Name);
	if (std::ranges::count_if(Text, Begins) > static_cast<std::ptrdiff_t>(MaxLabel)) return std::format("{} must have at most {} characters", Name, MaxLabel);
	return {};
}

// How many keys the table at Index has; it stops above Most.
int CountKeys(lua_State *L, int Index, int Most)
{
	int Count = 0;
	for (int Place = 0; Count <= Most && (Place = lua_rawiter(L, Index, Place)) >= 0; ++Count) lua_pop(L, 2);
	return Count;
}

// A list of "-" and { text, handler }, read as it is, like the fields below.
std::string MenuProblem(lua_State *L, int Index, std::string_view Name)
{
	if (!lua_istable(L, Index)) return WrongType(L, Index, Name, "a list");
	const int Count = CountKeys(L, Index, MaxMenuEntries);
	for (int Place = 1; Place <= Count; ++Place) {
		if (Place > MaxMenuEntries) return std::format("at most {} entries", MaxMenuEntries);
		const std::string Which = std::format("{}[{}]", Name, Place);
		lua_rawgeti(L, Index, Place);
		const int Entry = lua_gettop(L);
		std::string Problem;
		if (lua_isnil(L, Entry)) {
			Problem = std::format("{} must be a list, without gaps and names", Name);
		} else if (lua_istable(L, Entry)) {
			lua_rawgeti(L, Entry, 1);
			lua_rawgeti(L, Entry, 2);
			if (lua_type(L, -2) != LUA_TSTRING || !lua_isfunction(L, -1) || CountKeys(L, Entry, 2) != 2)
				Problem = std::format("{} must be \"-\" or {{ text, handler }}", Which);
			else if (const std::string Text = std::format("the text of {}", Which); (Problem = TextProblem(L, Entry + 1, Text)).empty())
				Problem = LabelProblem(script::TextAt(L, Entry + 1), Text);
		} else if (lua_type(L, Entry) != LUA_TSTRING || script::TextAt(L, Entry) != "-") {
			Problem = std::format("{} must be \"-\" or {{ text, handler }}", Which);
		}
		lua_settop(L, Entry - 1);
		if (!Problem.empty()) return Problem;
	}
	return {};
}

// The fields are read as they are: no metamethod of the mod runs here.
std::string FieldsProblem(lua_State *L, int Index, std::string_view Name, std::string_view Wanted, std::initializer_list<const char *> Fields, TType Type)
{
	if (lua_type(L, Index) != LUA_TTABLE) return WrongType(L, Index, Name, Wanted);
	for (const char *Field : Fields) {
		lua_rawgetfield(L, Index, Field);
		std::string Problem = NumberProblem(L, lua_gettop(L), std::format("{}.{}", Name, Field), Type);
		lua_pop(L, 1);
		if (!Problem.empty()) return Problem;
	}
	return {};
}

// "#f0c040"
std::optional<std::uint32_t> ColorOf(std::string_view Text)
{
	std::uint32_t Color = 0;
	if (Text.size() != 7 || Text.front() != '#') return std::nullopt;
	const auto [End, Error] = std::from_chars(Text.data() + 1, Text.data() + Text.size(), Color, 16);
	if (Error != std::errc() || End != Text.data() + Text.size()) return std::nullopt;
	return Color;
}

constexpr std::size_t MaxMarkText = 60; // characters

// Out gets the look of a mark, where it isn't nullptr.
std::string LookProblem(lua_State *L, int Index, std::string_view Name, TMarkLook *Out = nullptr)
{
	if (!lua_istable(L, Index)) return WrongType(L, Index, Name, "a table");
	const auto OneProblem = [&](std::string_view Field) -> std::string {
		if (Field == "frame" || Field == "color") {
			const std::optional<std::uint32_t> Color = lua_type(L, -1) == LUA_TSTRING ? ColorOf(lua_tostring(L, -1)) : std::nullopt;
			if (!Color) return std::format("{}.{} must be a colour such as \"#f0c040\"", Name, Field);
			if (Out != nullptr && Field == "frame") Out->Frame = Color;
			if (Out != nullptr && Field == "color") Out->Color = *Color;
			return {};
		}
		if (Field == "text") {
			if (std::string Problem = TextProblem(L, lua_gettop(L), std::format("{}.text", Name)); !Problem.empty()) return Problem;
			std::size_t Size = 0;
			const char *Begin = lua_tolstring(L, -1, &Size);
			if (Size > 4 * MaxMarkText) return std::format("{}.text must have at most {} characters", Name, MaxMarkText);
			if (std::string Problem = Size == 0 ? std::string() : LabelProblem({Begin, Size}, std::format("{}.text", Name)); !Problem.empty()) return Problem;
			if (Out != nullptr) Out->Text.assign(Begin, Size);
			return {};
		}
		if (Field == "bar") {
			const double Bar = lua_type(L, -1) == LUA_TNUMBER ? lua_tonumber(L, -1) : -1;
			if (!(Bar >= 0 && Bar <= 100)) return std::format("{}.bar must be a number from 0 to 100", Name);
			if (Out != nullptr) Out->Bar = static_cast<int>(Bar);
			return {};
		}
		return std::format("{} has no {}; it has: frame, color, text, bar", Name, Quoted(Field));
	};
	std::string Problem;
	bool IsEmpty = true;
	for (int Place = 0; Problem.empty() && (Place = lua_rawiter(L, Index, Place)) >= 0; IsEmpty = false) {
		Problem = lua_type(L, -2) == LUA_TSTRING ? OneProblem(lua_tostring(L, -2)) : std::format("{} must have names", Name);
		lua_pop(L, 2);
	}
	return Problem.empty() && IsEmpty ? std::format("{} is empty: it needs a frame, a text or a bar", Name) : Problem;
}

// Out gets the texts of the list.
std::string TextsProblem(lua_State *L, int Index, std::string_view Name, std::vector<std::string> *Out = nullptr)
{
	if (!lua_istable(L, Index)) return WrongType(L, Index, Name, "a list of texts");
	const int Count = lua_objlen(L, Index);
	if (Count < 1 || std::cmp_greater(Count, MaxChoices)) return std::format("{} must be a list of 1 to {} texts", Name, MaxChoices);
	std::string Problem;
	for (int Place = 1; Place <= Count && Problem.empty(); ++Place) {
		lua_rawgeti(L, Index, Place);
		Problem = TextProblem(L, lua_gettop(L), std::format("{}[{}]", Name, Place));
		if (Problem.empty() && Out != nullptr) Out->emplace_back(lua_tostring(L, -1));
		lua_pop(L, 1);
	}
	return Problem;
}

std::string ArgumentProblem(lua_State *L, int Index, const TArgument &Argument)
{
	if (Argument.Optional && lua_isnoneornil(L, Index)) return {};
	switch (Argument.Type) {
	case TType::Number:
	case TType::Integer:
	case TType::Id: return NumberProblem(L, Index, Argument.Name, Argument.Type);
	case TType::Text: return TextProblem(L, Index, Argument.Name, Argument.OtherWords ? nullptr : Argument.Words);
	case TType::TextOrInteger:
		if (lua_type(L, Index) == LUA_TNUMBER) return NumberProblem(L, Index, Argument.Name, TType::Integer);
		if (lua_type(L, Index) == LUA_TSTRING) return TextProblem(L, Index, Argument.Name);
		return WrongType(L, Index, Argument.Name, "a string or a number");
	case TType::Boolean: return lua_isboolean(L, Index) ? std::string() : WrongType(L, Index, Argument.Name, "true or false");
	case TType::Handler:
	case TType::TargetHandler:
	case TType::OpenHandler:
	case TType::KeyHandler:
	case TType::DialogHandler: return lua_isfunction(L, Index) ? std::string() : WrongType(L, Index, Argument.Name, "a function");
	case TType::Position: return FieldsProblem(L, Index, Argument.Name, "a position", {"x", "y", "z"}, TType::Integer);
	case TType::Creature: return FieldsProblem(L, Index, Argument.Name, "a creature", {"id"}, TType::Id);
	case TType::Ware: return FieldsProblem(L, Index, Argument.Name, "a ware", {"id", "data"}, TType::Integer);
	case TType::Data: return DataProblem(L, Index, Argument.Name);
	case TType::Element: return ElementProblem(L, Index, Argument.Name);
	case TType::Place: return PlaceProblem(L, Index, Argument.Name);
	case TType::Fields: return lua_istable(L, Index) ? std::string() : WrongType(L, Index, Argument.Name, "a table");
	case TType::Actions: return ActionsProblem(L, Index, Argument.Name);
	case TType::Options: return OptionsProblem(L, Index, Argument.Name, Argument.Words);
	case TType::MenuEntries: return MenuProblem(L, Index, Argument.Name);
	case TType::Look: return LookProblem(L, Index, Argument.Name);
	case TType::Texts: return TextsProblem(L, Index, Argument.Name);
	case TType::Any: return lua_isnone(L, Index) ? WrongType(L, Index, Argument.Name, "a value") : std::string();
	default: break;
	}
	return std::format("{} can't be given", Argument.Name); // no function takes the other types
}

// Values beyond the last argument are refused, so that a later client may give them a meaning.
std::string CountProblem(lua_State *L, std::size_t Count)
{
	for (int Index = static_cast<int>(Count) + 1; Index <= lua_gettop(L); ++Index) {
		if (lua_isnil(L, Index)) continue;
		if (Count == 0) return "takes no arguments";
		return std::format("takes at most {} argument{}", Count, Count == 1 ? "" : "s");
	}
	return {};
}

// ---- The functions ----

template <auto Member>
int PlayerValue(TCallContext &Call)
{
	PushValue(Call.L, Call.Context.Player().*Member);
	return 1;
}

int PlayerSkill(TCallContext &Call)
{
	PushView(Call.L, Call.Context.Player().Skills[Call.WordAt(1)]);
	return 1;
}

int PlayerCondition(TCallContext &Call)
{
	PushValue(Call.L, Call.Context.Player().Conditions[Call.WordAt(1)]);
	return 1;
}

int PlayerEquipment(TCallContext &Call)
{
	PushValue(Call.L, Call.Context.Player().Equipment[Call.WordAt(1)]);
	return 1;
}

int CreaturesAll(TCallContext &Call)
{
	PushValue(Call.L, Call.Context.Creatures());
	return 1;
}

int CreaturesGet(TCallContext &Call)
{
	const std::vector<TCreatureView> &All = Call.Context.Creatures();
	const auto Found = std::ranges::find(All, Call.Id(1), &TCreatureView::Id);
	if (Found == All.end())
		lua_pushnil(Call.L);
	else
		PushView(Call.L, *Found);
	return 1;
}

int CreaturesOpponents(TCallContext &Call)
{
	const std::vector<TCreatureView> &All = Call.Context.Creatures();
	const std::vector<std::uint32_t> &Order = Call.Context.Opponents();
	lua_createtable(Call.L, static_cast<int>(Order.size()), 0);
	int Index = 0;
	for (const std::uint32_t Id : Order) {
		const auto Found = std::ranges::find(All, Id, &TCreatureView::Id);
		if (Found == All.end()) continue;
		PushView(Call.L, *Found);
		lua_rawseti(Call.L, -2, ++Index);
	}
	return 1;
}

int ContainersAll(TCallContext &Call)
{
	PushValue(Call.L, Call.Context.Containers());
	return 1;
}

int ContainersGet(TCallContext &Call)
{
	const std::vector<TContainerView> &All = Call.Context.Containers();
	const auto Found = std::ranges::find(All, Call.Integer(1), &TContainerView::Number);
	if (Found == All.end())
		lua_pushnil(Call.L);
	else
		PushView(Call.L, *Found);
	return 1;
}

int VipsAll(TCallContext &Call)
{
	PushValue(Call.L, Call.Context.Vips());
	return 1;
}

int ChatsAll(TCallContext &Call)
{
	PushValue(Call.L, Call.Context.Chats().All);
	return 1;
}

int ChatsCurrent(TCallContext &Call)
{
	const TChatsView &Its = Call.Context.Chats();
	if (Its.All.empty()) lua_pushnil(Call.L);
	else PushValue(Call.L, Its.Current);
	return 1;
}

int ChatsVolume(TCallContext &Call)
{
	const std::string &Its = Call.Context.Chats().Volume;
	PushValue(Call.L, Its.empty() ? std::string(Word(VolumeWords, 0)) : Its);
	return 1;
}

int ChatsIsThrottled(TCallContext &Call)
{
	PushValue(Call.L, Call.Context.Chats().IsThrottled);
	return 1;
}

int TradesCurrent(TCallContext &Call)
{
	PushValue(Call.L, Call.Context.Trade());
	return 1;
}

int TradesNpc(TCallContext &Call)
{
	PushValue(Call.L, Call.Context.NpcTrade());
	return 1;
}

int MapItems(TCallContext &Call)
{
	PushValue(Call.L, Call.Context.Game.Tile(Call.Position(1)));
	return 1;
}

int ChatPrint(TCallContext &Call)
{
	Call.Context.Show(Line(Call.Context, Call.Text(1)), true);
	return 0;
}

int ActAllowed(TCallContext &Call)
{
	PushValue(Call.L, Call.Context.MayAct());
	return 1;
}

// The game's answer to an action. Made one line here, as the error's text will be: the host compares the two.
int Done(const TCallContext &Call, const std::string &Refusal)
{
	if (Refusal.empty()) return 0;
	const std::string Reason = OneLine(Refusal, MaxRefusal);
	Call.Context.GameRefusal = Call.Message(Reason);
	Call.Fail(Reason);
}

std::string_view SayKind(const TCallContext &Call)
{
	return Call.Has(2) ? Call.Text(2) : Word(SayWords, 0);
}

std::string SayProblem(const TCallContext &Call)
{
	const std::string_view Kind = SayKind(Call);
	const bool IsNumber = lua_type(Call.L, 3) == LUA_TNUMBER;
	if (Kind == "private") return Call.Has(3) && !IsNumber && !Call.Text(3).empty() ? "" : "to must be the player's name for \"private\"";
	if (Kind == "channel") return IsNumber ? "" : "to must be the channel's number for \"channel\"";
	return Call.Has(3) ? std::format("to must be left out for {}", Quoted(Kind)) : "";
}

int ActSay(TCallContext &Call)
{
	std::string To;
	if (lua_type(Call.L, 3) == LUA_TNUMBER)
		To = std::format("{}", Call.Integer(3));
	else if (Call.Has(3))
		To = Call.Text(3);
	return Done(Call, Call.Context.Game.Say(Call.Text(1), SayKind(Call), To));
}

int ActWalk(TCallContext &Call) { return Done(Call, Call.Context.Game.WalkTo(Call.Position(1))); }
int ActTurn(TCallContext &Call) { return Done(Call, Call.Context.Game.Turn(Call.Text(1))); }
int ActStop(TCallContext &Call) { return Done(Call, Call.Context.Game.Stop()); }
int ActAttack(TCallContext &Call) { return Done(Call, Call.Context.Game.Attack(Call.CreatureId(1))); }
int ActStopAttack(TCallContext &Call) { return Done(Call, Call.Context.Game.StopAttack()); }
int ActLookAt(TCallContext &Call) { return Done(Call, Call.Context.Game.LookAt(Call.CreatureId(1))); }
int ActFollow(TCallContext &Call) { return Done(Call, Call.Context.Game.Follow(Call.CreatureId(1))); }
int ActOpenPrivateChat(TCallContext &Call) { return Done(Call, Call.Context.Game.OpenPrivateChat(Call.Text(1))); }
int ActInspectTrade(TCallContext &Call) { return Done(Call, Call.Context.Game.InspectTrade(Call.WordAt(1) == 1, Call.Integer(2))); }
int ActAcceptTrade(TCallContext &Call) { return Done(Call, Call.Context.Game.AcceptTrade(Call.Integer(1))); }
int ActLookAtWare(TCallContext &Call) { return Done(Call, Call.Context.Game.LookAtWare(Call.WareId(1), Call.WareData(1))); }
int ActBuyWare(TCallContext &Call) { return Done(Call, Call.Context.Game.BuyWare(Call.WareId(1), Call.WareData(1), Call.Integer(2))); }
int ActSellWare(TCallContext &Call) { return Done(Call, Call.Context.Game.SellWare(Call.WareId(1), Call.WareData(1), Call.Integer(2))); }

// What is wrong is told before the press is used up. By what the game has now, not when the handler began.

std::string InspectProblem(const TCallContext &Call)
{
	const std::optional<TTradeView> Trade = Call.Context.Game.Trade();
	if (!Trade) return NoTrade;
	const int Index = Call.Integer(2);
	return Index >= 1 && static_cast<std::size_t>(Index) <= (Call.WordAt(1) == 1 ? Trade->Partner : Trade->Own).size() ? "" : "there is no such item in this offer";
}

std::string AcceptProblem(const TCallContext &Call)
{
	const std::optional<TTradeView> Trade = Call.Context.Game.Trade();
	if (!Trade) return NoTrade;
	if (!Trade->HasAnswer) return "the partner has offered nothing yet";
	if (Trade->IsAccepted) return "you have accepted this trade already";
	return Call.Integer(1) == Trade->Number ? "" : "the offers have changed";
}

// An NPC may list one twice, as for buying and for selling: what one of them allows is allowed.
template <int TWareView::*Most = nullptr>
std::string WareProblem(const TCallContext &Call)
{
	const std::optional<TNpcTradeView> Trade = Call.Context.Game.NpcTrade();
	if (!Trade) return NoTrade;
	bool IsThere = false;
	int Highest = 0;
	for (const TWareView &Ware : Trade->Wares) {
		if (Ware.Id != Call.WareId(1) || Ware.Data != Call.WareData(1)) continue;
		IsThere = true;
		if constexpr (Most != nullptr) Highest = std::max(Highest, Ware.*Most);
	}
	if (!IsThere) return "the NPC has no such ware";
	if constexpr (Most != nullptr) {
		const int Amount = Call.Integer(2);
		if (Highest < 1) return Most == &TWareView::MaxBuy ? "you can't buy any of this now" : "you can't sell any of this now";
		if (Amount < 1 || Amount > Highest) return std::format("amount must be 1 to {}", Highest);
	}
	return {};
}

int ActSetFightModes(TCallContext &Call) { return Done(Call, Call.Context.Game.SetFightModes(Call.Text(1), lua_toboolean(Call.L, 2) != 0, lua_toboolean(Call.L, 3) != 0, lua_isnoneornil(Call.L, 4) ? std::string_view() : Call.Text(4))); }
int ActLook(TCallContext &Call) { return Done(Call, Call.Context.Game.Look(Call.Position(1))); }
int ActCrosshair(TCallContext &Call) { return Done(Call, Call.Context.Game.Crosshair(Call.Integer(1))); }
int ActUse(TCallContext &Call) { return Done(Call, Call.Context.Game.UseItem(Call.Integer(1), "")); }
int ActUseOn(TCallContext &Call) { return Done(Call, Call.Context.Game.UseItem(Call.Integer(1), Call.Text(2))); }
int ActUseInPlace(TCallContext &Call) { return Done(Call, Call.Context.Game.UseInPlace(Call.Integer(1))); }

int ActNeedsTarget(TCallContext &Call)
{
	lua_pushboolean(Call.L, Call.Context.Game.NeedsTarget(Call.Integer(1)) ? 1 : 0);
	return 1;
}

// Lets go of a handler that nobody took.
class THandler {
public:
	THandler(lua_State *State, int Index) : L(State), Reference(lua_ref(State, Index)) {}
	~THandler()
	{
		if (!Taken) lua_unref(L, Reference);
	}
	THandler(const THandler &) = delete;
	THandler &operator=(const THandler &) = delete;
	[[nodiscard]] int Get() const { return Reference; }
	void Take() { Taken = true; }

private:
	lua_State *L;
	int Reference;
	bool Taken = false;
};

int StopConnection(TCallContext &Call)
{
	Call.Context.Disconnect(lua_tointeger(Call.L, lua_upvalueindex(2)));
	return 0;
}

int CallStopConnection(lua_State *L);

// Has the host connect the function at Index, and pushes the connection. All that takes the mod's memory comes first: a
// connection that the mod never gets couldn't be ended.
template <typename TMake>
int PushConnection(TCallContext &Call, int Index, TMake Make)
{
	THandler Handler(Call.L, Index);
	lua_createtable(Call.L, 0, 1);
	lua_pushlightuserdata(Call.L, ContextPointer(Call.Context.Place()));
	lua_pushnil(Call.L); // the number
	lua_pushcclosure(Call.L, CallStopConnection, "stop", 2);
	lua_pushvalue(Call.L, -1);
	lua_rawsetfield(Call.L, -3, "stop");
	const std::expected<int, std::string> Made = Make(Handler.Get());
	if (!Made) Call.Fail(Made.error());
	Handler.Take();
	lua_pushinteger(Call.L, *Made);
	lua_setupvalue(Call.L, -2, 2);
	lua_pop(Call.L, 1);
	lua_setreadonly(Call.L, -1, 1);
	return 1;
}

int ConnectEvent(TCallContext &Call)
{
	return PushConnection(Call, 1, [&Call](int Handler) { return Call.Context.Connect(Call.Entry, Handler); });
}

std::string KeyProblem(const TCallContext &Call)
{
	std::string Problem;
	(void)KeyCode(Call.Text(1), Problem);
	if (!Problem.empty()) return Problem;
	return LabelProblem(Call.Text(2), "label");
}

int KeysBind(TCallContext &Call)
{
	std::string Problem;
	const int Code = KeyCode(Call.Text(1), Problem).value_or(0);
	return PushConnection(Call, 3, [&Call, Code](int Handler) { return Call.Context.BindKey(Code, Call.Text(2), Handler); });
}

int KeysProblem(TCallContext &Call)
{
	std::string Problem;
	if (const std::optional<int> Code = KeyCode(Call.Text(1), Problem)) Problem = Call.Context.KeyProblem(*Code);
	if (Problem.empty()) return 0;
	lua_pushlstring(Call.L, Problem.data(), Problem.size());
	return 1;
}

int KeysNext(TCallContext &Call)
{
	return PushConnection(Call, 1, [&Call](int Handler) { return Call.Context.TakeNextKey(Handler); });
}

// ---- The hooks ----

std::string EntryProblem(const TCallContext &Call) { return LabelProblem(Call.Text(2), "text"); }

int UiAddMenuEntry(TCallContext &Call)
{
	return PushConnection(Call, 3, [&Call](int Handler) { return Call.Context.AddHook(Call.Text(1), Call.Text(2), {}, Handler); });
}

std::string ButtonProblem(const TCallContext &Call)
{
	if (std::string Problem = LabelProblem(Call.Text(1), "text"); !Problem.empty()) return Problem;
	return Call.Text(2).empty() ? std::string() : LabelProblem(Call.Text(2), "tooltip");
}

int UiAddButton(TCallContext &Call)
{
	return PushConnection(Call, 3, [&Call](int Handler) { return Call.Context.AddHook({}, Call.Text(1), Call.Text(2), Handler); });
}

int UiPickTarget(TCallContext &Call)
{
	THandler Handler(Call.L, 1);
	const int Refused = Done(Call, Call.Context.PickTarget(Handler.Get()));
	Handler.Take();
	return Refused;
}

int UiModButtons(TCallContext &Call)
{
	PushValue(Call.L, Call.Context.ModButtons());
	return 1;
}

int UiPressModButton(TCallContext &Call)
{
	Call.Context.PressModButton(Call.Integer(1));
	return 0;
}

int SetMark(const TCallContext &Call, TMark Mark)
{
	if (Call.Has(2)) (void)LookProblem(Call.L, 2, "look", &Mark.Look); // it was checked
	if (const std::string Problem = Call.Context.SetMark(std::move(Mark), Call.Has(2)); !Problem.empty()) Call.Fail(Problem);
	return 0;
}

int MarksCreature(TCallContext &Call) { return SetMark(Call, {TMark::TKind::Creature, Call.CreatureId(1)}); }

template <TMark::TKind Kind>
int MarksPlace(TCallContext &Call)
{
	const TPosition Its = Call.Position(1);
	return SetMark(Call, {Kind, 0, Its.X, Its.Y, Its.Z});
}

template <TSetting::TKind Kind>
int SettingsAdd(TCallContext &Call)
{
	TSetting Its;
	Its.Kind = Kind;
	Its.Name = Call.Text(1);
	Its.Label = Call.Text(2);
	if constexpr (Kind == TSetting::TKind::Check) Its.Default.Value = lua_toboolean(Call.L, 3) != 0;
	if constexpr (Kind == TSetting::TKind::Choice || Kind == TSetting::TKind::Text) Its.Default.Value = std::string(Call.Text(3));
	if constexpr (Kind == TSetting::TKind::Slider) {
		Its.Default.Value = Call.Number(3);
		Its.Least = Call.Integer(4);
		Its.Most = Call.Integer(5);
	}
	if constexpr (Kind == TSetting::TKind::Choice) (void)TextsProblem(Call.L, 4, "choices", &Its.Choices); // it was checked
	std::string Problem = ProblemOf(Its);
	if (Problem.empty()) Problem = Call.Context.AddSetting(std::move(Its));
	if (!Problem.empty()) Call.Fail(Problem);
	return 0;
}

int SettingsGet(TCallContext &Call)
{
	const std::optional<TJson> Value = Call.Context.SettingValue(Call.Text(1));
	if (!Value) Call.Fail(std::format("there is no setting {}", Quoted(Call.Text(1))));
	script::CheckTime(Call.L);
	PushValue(Call.L, *Value);
	return 1;
}

template <bool Repeats>
int TimersAdd(TCallContext &Call)
{
	return PushConnection(Call, 2, [&Call](int Handler) { return Call.Context.AddTimer(Call.Number(1), Repeats, Handler); });
}

template <bool Shared>
int StorageGet(TCallContext &Call)
{
	Call.Context.PushStored(Call.L, Call.Text(1), Shared);
	if (lua_isnil(Call.L, -1) && Call.Has(2)) lua_pushvalue(Call.L, 2);
	return 1;
}

template <bool Shared>
int StorageSet(TCallContext &Call)
{
	const std::string Problem = Call.Context.Store(Call.L, 2, Call.Text(1), Shared);
	if (!Problem.empty()) Call.Fail(Problem);
	return 0;
}

int UiData(TCallContext &Call)
{
	const std::string Problem = PushData(Call.L, Call.Context, 1);
	if (!Problem.empty()) Call.Fail(Problem);
	return 1;
}

template <TWindowRequest::TKind Kind>
int UiWindow(TCallContext &Call)
{
	lua_settop(Call.L, 4);
	const TWindowRefusal Refusal = PushWindow(Call.L, Call.Context, Kind);
	if (Refusal.Text.empty()) return 1;
	if (Refusal.IsNoMistake) Call.Context.GameRefusal = Call.Message(Refusal.Text);
	Call.Fail(Refusal.Text);
}

int UiReplace(TCallContext &Call)
{
	std::string Name(Call.Text(1));
	lua_remove(Call.L, 1); // the others are where ui.window has them
	lua_settop(Call.L, 4);
	const TWindowRefusal Refusal = PushWindow(Call.L, Call.Context, TWindowRequest::TKind::Window, std::move(Name));
	if (!Refusal.Text.empty()) Call.Fail(Refusal.Text);
	return 1;
}

int UiMenu(TCallContext &Call)
{
	script::TReferences Entries(Call.L);
	for (int Place = 1; Place <= lua_objlen(Call.L, 1); ++Place) {
		lua_rawgeti(Call.L, 1, Place);
		if (lua_istable(Call.L, -1)) {
			lua_rawgeti(Call.L, -1, 1);
			lua_rawgeti(Call.L, -2, 2);
			Entries.Add(std::string(script::TextAt(Call.L, -2)), -1);
		} else {
			lua_pushnil(Call.L); // a line: there is nothing to call
			Entries.Add({}, -1);
		}
		lua_settop(Call.L, 1);
	}
	const TWindowRefusal Refusal = Call.Context.OpenMenu(Entries.All());
	if (Refusal.Text.empty()) {
		Entries.Take();
		return 0;
	}
	if (Refusal.IsNoMistake) Call.Context.GameRefusal = Call.Message(Refusal.Text);
	Call.Fail(Refusal.Text);
}

int UiCreatureMenu(TCallContext &Call) { return Done(Call, Call.Context.Game.CreatureMenu(Call.CreatureId(1))); }

int UiVipMenu(TCallContext &Call) { return Done(Call, Call.Context.Game.VipMenu(Call.Has(1) ? Call.Id(1) : 0)); }

int UiNpcTradeMenu(TCallContext &Call) { return Done(Call, Call.Context.Game.NpcTradeMenu(lua_toboolean(Call.L, 1) != 0)); }

int ChatsShow(TCallContext &Call) { return Done(Call, Call.Context.Game.ShowChat(Call.Text(1))); }
int ChatsMove(TCallContext &Call) { return Done(Call, Call.Context.Game.MoveChat(Call.Text(1), Call.Integer(2))); }
int ChatsClose(TCallContext &Call) { return Done(Call, Call.Context.Game.CloseChat(Call.Text(1))); }
int ChatsSetServerMessages(TCallContext &Call) { return Done(Call, Call.Context.Game.SetServerMessages(Call.Text(1), lua_toboolean(Call.L, 2) != 0)); }
int ChatsMenu(TCallContext &Call) { return Done(Call, Call.Context.Game.ChatMenu(Call.Text(1))); }

int ChatsOpenLine(TCallContext &Call)
{
	Call.Context.Game.OpenLine();
	Call.Context.Refresh();
	return 0;
}

int ChatsSetVolume(TCallContext &Call)
{
	Call.Context.Game.SetVolume(Call.Text(1));
	Call.Context.Refresh();
	return 0;
}

int ChatsSend(TCallContext &Call)
{
	std::string Rest;
	Done(Call, Call.Context.Game.SendChat(Call.Text(1), Call.Text(2), Rest));
	PushValue(Call.L, Rest);
	return 1;
}

std::string PlaceProblem(const TCallContext &Call) { return Call.Integer(2) >= 1 ? std::string() : "index must be 1 or more"; }

// The press last, as for every action.
std::string ChatProblem(const TCallContext &Call)
{
	Call.Context.Refresh();
	return Call.Context.TakePress();
}

int UiLoad(TCallContext &Call)
{
	lua_settop(Call.L, 2);
	const std::string Problem = PushLoaded(Call.L, Call.Context);
	if (!Problem.empty()) Call.Fail(Problem);
	return 1;
}

int UiCreate(TCallContext &Call)
{
	const std::string Problem = PushCreated(Call.L, Call.Context, Call.Text(1), Call.Has(2) ? NodeAt(Call.L, 2) : 0);
	if (!Problem.empty()) Call.Fail(Problem);
	return 1;
}

// ---- What the client asks ----

TJson ValuesAt(const TCallContext &Call, int Argument)
{
	TJson Values;
	if (!Call.Has(Argument)) return Values;
	if (const std::string Problem = ValueAt(Call.L, Argument, Values); !Problem.empty()) Call.Fail("values " + Problem);
	return Values;
}

int DialogsClaim(TCallContext &Call)
{
	THandler Handler(Call.L, 2);
	const std::string Problem = Call.Context.ClaimDialog(Call.Text(1), Handler.Get());
	if (!Problem.empty()) Call.Fail(Problem);
	Handler.Take();
	return 0;
}

bool IsDialogOpen(const TCallContext &Call) { return Call.Integer(1) != 0 && Call.Context.Game.DialogState().Number == Call.Integer(1); }

int DialogsAnswer(TCallContext &Call)
{
	const TJson Values = ValuesAt(Call, 3);
	if (IsDialogOpen(Call)) {
		if (const std::string Problem = Call.Context.TakePress(); !Problem.empty()) Call.Fail(Problem);
		const std::string Wrong = Call.Context.Game.AnswerDialog(Call.Integer(1), Call.Text(2), Values);
		Call.Context.Refresh();
		if (!Wrong.empty()) return lua_pushlstring(Call.L, Wrong.data(), Wrong.size()), 1;
	}
	lua_pushnil(Call.L);
	return 1;
}

int DialogsNote(TCallContext &Call)
{
	const TJson Values = ValuesAt(Call, 2);
	if (!IsDialogOpen(Call)) return 0;
	Call.Context.KeepDialog(Call.Integer(1), Values);
	Call.Context.Game.NoteDialog(Call.Integer(1), Values);
	return 0;
}

int UiSetFront(TCallContext &Call)
{
	const ui::TNode Node = Call.Has(1) ? NodeAt(Call.L, 1) : 0;
	if (Node != 0 && !Call.Context.IsAsked()) Call.Fail("only while the client asks something");
	if (const std::string Problem = Call.Context.Screen()->SetFront(Node); !Problem.empty()) Call.Fail(Problem);
	return 0;
}

// What client.* answers: nothing, or why not.
int Checked(const TCallContext &Call, const std::string &Problem)
{
	if (!Problem.empty()) Call.Fail(Problem);
	return 0;
}

int ClientClose(TCallContext &Call) { return Checked(Call, Call.Context.Parts()->Close(Call.Context, Call.Text(1))); }
int ClientPress(TCallContext &Call) { return Checked(Call, Call.Context.Parts()->Press(Call.Context, Call.Text(1), Call.Text(2))); }
int ClientSetOpen(TCallContext &Call) { return Checked(Call, Call.Context.Parts()->SetOpen(Call.Text(1), lua_toboolean(Call.L, 2) != 0)); }
int ClientRemember(TCallContext &Call) { return Checked(Call, Call.Context.Parts()->Remember(Call.Text(1), PlaceAt(Call.L, 2))); }

int ClientClaim(TCallContext &Call)
{
	THandler Handler(Call.L, 2);
	const std::string Problem = Call.Context.Parts()->Claim(Call.Context, Call.Text(1), Handler.Get());
	if (Problem.empty()) Handler.Take();
	return Checked(Call, Problem);
}

int ClientClaimedBy(TCallContext &Call)
{
	const std::string Id = Call.Context.Parts()->ClaimedBy(Call.Text(1));
	if (Id.empty()) lua_pushnil(Call.L);
	else lua_pushlstring(Call.L, Id.data(), Id.size());
	return 1;
}

int ClientToggle(TCallContext &Call) { return Checked(Call, Call.Context.Parts()->Toggle(Call.Text(1))); }

int ClientIsOpen(TCallContext &Call)
{
	PushValue(Call.L, Call.Context.Parts()->IsOpen(Call.Text(1)));
	return 1;
}

// Two are only in some versions. The press last, as for every action.
std::string CommandProblem(const TCallContext &Call)
{
	const std::string_view Command = Call.Text(1);
	if ((Command == "quests" || Command == "reportOffence" || Command == "store") && !Call.Context.Game.Has(Command)) return NotInVersion;
	if ((Command == "storeInbox" || Command == "premium") && !Call.Context.Game.Has("store")) return NotInVersion;
	Call.Context.Refresh();
	return Call.Context.TakePress();
}

std::string StartProblem(const TCallContext &Call)
{
	if (Call.Context.Game.HasWindow()) return "only outside of the game";
	Call.Context.Refresh();
	return Call.Context.TakePress();
}

int ClientStart(TCallContext &Call) { return Done(Call, Call.Context.Game.Start(Call.Text(1))); }

int ClientRun(TCallContext &Call) { return Done(Call, Call.Context.Game.Command(Call.Text(1))); }

std::string RoomProblem(const TCallContext &Call)
{
	return Call.Number(1) >= 0 && Call.Number(1) <= MaxPartSide ? std::string() : std::format("pixels must be 0 to {}", MaxPartSide);
}

int ClientSetRoom(TCallContext &Call)
{
	Call.Context.Parts()->SetRoom(Call.Integer(1));
	return 0;
}

int ModulesRequire(TCallContext &Call)
{
	const std::string Problem = Call.Context.PushModule(Call.L, Call.Text(1));
	if (!Problem.empty()) Call.Fail(Problem);
	return 1;
}

int ModulesCall(TCallContext &Call)
{
	if (!lua_isfunction(Call.L, 1)) Call.Fail("handler must be a function");
	lua_settop(Call.L, 2);
	const std::string Problem = Call.Context.CallOther(Call.L);
	if (Problem.empty()) return 1;
	// Without the place of this call: the mistake is elsewhere, and the text begins with where.
	lua_pushlstring(Call.L, Problem.data(), Problem.size());
	lua_error(Call.L);
}

int GameIsInside(TCallContext &Call)
{
	PushValue(Call.L, Call.Context.IsInside());
	return 1;
}

int GameWorld(TCallContext &Call)
{
	PushValue(Call.L, text::Cp1252ToUtf8(Call.Context.Game.World()));
	return 1;
}

int GamePing(TCallContext &Call)
{
	const int Ping = Call.Context.Game.Ping();
	if (Ping < 0) lua_pushnil(Call.L);
	else PushValue(Call.L, Ping);
	return 1;
}

int GameFramerate(TCallContext &Call)
{
	PushValue(Call.L, Call.Context.Game.Framerate());
	return 1;
}

int ClientLayout(TCallContext &Call)
{
	const std::string_view Its = Call.Context.Layout();
	PushValue(Call.L, std::string(Its.empty() ? "classic" : Its));
	return 1;
}

int GameVersion(TCallContext &Call)
{
	PushValue(Call.L, Call.Context.Game.Version());
	return 1;
}

int GameHas(TCallContext &Call)
{
	const std::string_view Feature = Call.Text(1);
	PushValue(Call.L, WordIndex(FeatureWords, Feature) && Call.Context.Game.Has(Feature));
	return 1;
}

// Of what a press allows as often as the module likes: the one action is left to it.
std::string PressProblem(const TCallContext &Call) { return std::string(Call.Context.HasPress() ? "" : NoPress); }

int OptionsGet(TCallContext &Call)
{
	PushValue(Call.L, Call.Context.Game.Option(Call.Text(1)));
	return 1;
}

int OptionsIsForced(TCallContext &Call)
{
	PushValue(Call.L, Call.Context.Game.IsOptionForced(Call.Text(1)));
	return 1;
}

std::string OptionProblem(const TCallContext &Call)
{
	if (Call.Context.Game.IsOptionForced(Call.Text(1))) return std::format("{} can't be changed in this client", Call.Text(1));
	return PressProblem(Call);
}

int OptionsSet(TCallContext &Call)
{
	Call.Context.Game.SetOption(Call.Text(1), lua_toboolean(Call.L, 2) != 0);
	return 0;
}

// Read each time: it isn't among what a mod sees of the player.
int PlayerPerHour(TCallContext &Call)
{
	PushValue(Call.L, Call.Context.Game.ExperiencePerHour());
	return 1;
}

int PlayerResetPerHour(TCallContext &Call)
{
	Call.Context.Game.ResetExperiencePerHour();
	return 0;
}

int Print(TCallContext &Call)
{
	std::string Text;
	const int Count = lua_gettop(Call.L);
	for (int Index = 1; Index <= Count && Text.size() <= MaxLine; ++Index) {
		std::size_t Size = 0;
		const char *Begin = luaL_tolstring(Call.L, Index, &Size); // may run the mod's __tostring
		if (Index > 1) Text += ' ';
		Text += std::string_view(Begin, (std::min)(Size, MaxLine + 1));
		lua_pop(Call.L, 1);
	}
	Call.Context.Show(Line(Call.Context, Text), false);
	return 0;
}

// ---- The table ----

TApiEntry MakeValue(const char *Area, const char *Name, TType Type, const char *Help, int (*Function)(TCallContext &), const char *Feature = nullptr, bool MayBeNil = false)
{
	return {Area, Name, TKind::Value, {}, Type, MayBeNil, false, Feature, Help, Function};
}

TApiEntry MakeEvent(const char *Area, const char *Name, std::vector<TArgument> Arguments, const char *Help, const char *Feature = nullptr)
{
	return {Area, Name, TKind::Event, std::move(Arguments), TType::Connection, false, false, Feature, Help, nullptr};
}

// An event that gives the new and the old value.
TApiEntry MakeChange(const char *Area, const char *Name, TType Type, const char *Help, const char *Feature = nullptr, bool MayBeNil = false)
{
	return MakeEvent(Area, Name, {{"now", Type, MayBeNil}, {"before", Type, MayBeNil}}, Help, Feature);
}

TApiEntry MakeFunction(const char *Area, const char *Name, std::vector<TArgument> Arguments, TType Result, const char *Help, int (*Function)(TCallContext &),
	bool MayBeNil = false, std::string (*Problem)(const TCallContext &) = nullptr)
{
	return {Area, Name, TKind::Function, std::move(Arguments), Result, MayBeNil, false, nullptr, Help, Function, Problem};
}

TApiEntry MakeAction(const char *Name, std::vector<TArgument> Arguments, const char *Help, int (*Function)(TCallContext &), const char *Feature = nullptr,
	std::string (*Problem)(const TCallContext &) = nullptr)
{
	return {"act", Name, TKind::Function, std::move(Arguments), TType::Nothing, false, true, Feature, Help, Function, Problem};
}

TApiEntry Acting(TApiEntry Entry)
{
	Entry.Acts = true;
	return Entry;
}

TApiEntry AtAnyTime(TApiEntry Entry)
{
	Entry.AnyTime = true;
	return Entry;
}

TApiEntry ForModulesInGame(TApiEntry Entry)
{
	Entry.ModulesOnly = true;
	return Entry;
}

TApiEntry ForModules(TApiEntry Entry) { return AtAnyTime(ForModulesInGame(std::move(Entry))); }

std::vector<TApiEntry> MakeTable()
{
	using enum TType;
	constexpr bool MayBeNil = true;
	constexpr bool Optional = true;
	return {
		MakeValue("player", "id", Id, "Your creature's id.", PlayerValue<&TPlayerView::Id>),
		MakeValue("player", "name", Text, "Your character's name.", PlayerValue<&TPlayerView::Name>),
		MakeValue("player", "level", Integer, "Your level.", PlayerValue<&TPlayerView::Level>),
		MakeValue("player", "levelPercent", Integer, "How much of the way to the next level is done, 0 to 100.", PlayerValue<&TPlayerView::LevelPercent>),
		MakeValue("player", "experience", Number, "Your experience points.", PlayerValue<&TPlayerView::Experience>),
		MakeValue("player", "health", Integer, "Your hit points.", PlayerValue<&TPlayerView::Health>),
		MakeValue("player", "maxHealth", Integer, "Your hit points when unhurt.", PlayerValue<&TPlayerView::MaxHealth>),
		MakeValue("player", "mana", Integer, "Your mana.", PlayerValue<&TPlayerView::Mana>),
		MakeValue("player", "maxMana", Integer, "Your mana when full.", PlayerValue<&TPlayerView::MaxMana>),
		MakeValue("player", "magicLevel", Integer, "Your magic level.", PlayerValue<&TPlayerView::MagicLevel>),
		MakeValue("player", "magicLevelPercent", Integer, "How much of the way to the next magic level is done, 0 to 100.", PlayerValue<&TPlayerView::MagicLevelPercent>),
		MakeValue("player", "capacity", Integer, "How much more you can carry, in oz.", PlayerValue<&TPlayerView::Capacity>),
		MakeValue("player", "soul", Integer, "Your soul points. An error unless game.has(\"soul\").", PlayerValue<&TPlayerView::Soul>, "soul"),
		MakeValue("player", "stamina", Integer, "Your stamina in minutes. An error unless game.has(\"stamina\").", PlayerValue<&TPlayerView::Stamina>, "stamina"),
		MakeValue("player", "position", Position, "Where you stand.", PlayerValue<&TPlayerView::Position>),
		MakeValue("player", "target", Creature, "The creature you attack, or nil.", PlayerValue<&TPlayerView::Target>, nullptr, MayBeNil),
		MakeValue("player", "following", Creature, "The creature you follow, or nil.", PlayerValue<&TPlayerView::Following>, nullptr, MayBeNil),
		MakeFunction("player", "skill", {{"name", Text, false, SkillWords}}, Skill, "The level and percent of one of your skills.", PlayerSkill),
		MakeFunction("player", "condition", {{"name", Text, false, ConditionWords}}, Boolean, "Whether you are in this condition now.", PlayerCondition),
		MakeFunction("player", "equipment", {{"slot", Text, false, SlotWords}}, Item, "The item you wear in this slot, or nil.", PlayerEquipment, MayBeNil),
		ForModulesInGame(MakeFunction("player", "states", {}, States, "What the client shows beside the equipment, in this version's order: your conditions, your skull and the guild war. In a new table.", PlayerValue<&TPlayerView::States>)),
		ForModulesInGame(MakeFunction("player", "fightModes", {}, FightModes, "How you fight.", PlayerValue<&TPlayerView::FightModes>)),
		ForModulesInGame(MakeFunction("player", "details", {}, Details, "What 10.98 tells of you besides. Only zeros unless game.has(\"details\").", PlayerValue<&TPlayerView::Details>)),
		ForModulesInGame(MakeFunction("player", "cooldowns", {}, Cooldowns, "The groups of spells and the spells that you can't use yet, in a new table. Empty unless game.has(\"cooldowns\").", PlayerValue<&TPlayerView::Cooldowns>)),
		ForModulesInGame(MakeValue("player", "experiencePerHour", Integer, "The experience points that you gain in an hour, or 0 while that isn't known.", PlayerPerHour)),
		ForModulesInGame(MakeFunction("player", "resetExperiencePerHour", {}, Nothing, "Begins to count experiencePerHour anew. Only in answer to a press, which it doesn't use up.",
			PlayerResetPerHour, false, PressProblem)),
		MakeChange("player", "onLevel", Integer, "Calls handler when your level or levelPercent changes; now and before are the level."),
		MakeChange("player", "onExperience", Number, "Calls handler when your experience points change."),
		MakeChange("player", "onHealth", Integer, "Calls handler when your health or maxHealth changes; now and before are the health."),
		MakeChange("player", "onMana", Integer, "Calls handler when your mana or maxMana changes; now and before are the mana."),
		MakeChange("player", "onMagicLevel", Integer, "Calls handler when your magicLevel or magicLevelPercent changes; now and before are the magicLevel."),
		MakeChange("player", "onCapacity", Integer, "Calls handler when your free capacity changes."),
		MakeChange("player", "onSoul", Integer, "Calls handler when your soul points change. An error unless game.has(\"soul\").", "soul"),
		MakeChange("player", "onStamina", Integer, "Calls handler when your stamina changes. An error unless game.has(\"stamina\").", "stamina"),
		MakeChange("player", "onPosition", Position, "Calls handler when you have moved."),
		MakeChange("player", "onTarget", Creature, "Calls handler when you attack another creature, or none.", nullptr, MayBeNil),
		MakeChange("player", "onFollowing", Creature, "Calls handler when you follow another creature, or none.", nullptr, MayBeNil),
		MakeEvent("player", "onSkill", {{"name", Text, false, SkillWords}, {"now", Skill}, {"before", Skill}}, "Calls handler when the level or percent of a skill changes."),
		MakeEvent("player", "onCondition", {{"name", Text, false, ConditionWords}, {"active", Boolean}}, "Calls handler when a condition begins or ends."),
		MakeEvent("player", "onEquipment", {{"slot", Text, false, SlotWords}, {"now", Item, Optional}, {"before", Item, Optional}}, "Calls handler when the item in a slot changes."),
		ForModulesInGame(MakeEvent("player", "onStates", {}, "Calls handler once for all that has changed in player.states.")),
		ForModulesInGame(MakeEvent("player", "onFightModes", {}, "Calls handler when player.fightModes has changed, whoever changed it.")),
		ForModulesInGame(MakeEvent("player", "onDetails", {}, "Calls handler once for all that has changed in player.details.")),
		ForModulesInGame(MakeEvent("player", "onCooldowns", {}, "Calls handler when a cooldown of player.cooldowns begins or ends.")),

		MakeFunction("creatures", "all", {}, Creatures, "The creatures the Battle window can list, in a new table.", CreaturesAll),
		MakeFunction("creatures", "opponents", {}, Creatures, "The creatures of the Battle window in its order, in a new table.", CreaturesOpponents),
		MakeFunction("creatures", "get", {{"id", Id}}, Creature, "The creature with this id, or nil when you don't see it.", CreaturesGet, MayBeNil),
		MakeEvent("creatures", "onAppear", {{"creature", Creature}}, "Calls handler when a creature comes into view."),
		MakeEvent("creatures", "onDisappear", {{"id", Id}}, "Calls handler when a creature has left the view or died."),
		MakeEvent("creatures", "onHealth", {{"creature", Creature}, {"before", Integer}}, "Calls handler when a creature's healthPercent changes; before is the old one."),
		MakeEvent("creatures", "onMove", {{"creature", Creature}, {"from", Position}}, "Calls handler when a creature has moved; from is where it stood."),
		MakeEvent("creatures", "onChange", {}, "Calls handler once for all that has changed: which creatures there are, their order, a name, health, outfit's number (not its colours) or mark. Not for steps."),

		MakeFunction("containers", "all", {}, Containers, "Your open containers, in a new table.", ContainersAll),
		MakeFunction("containers", "get", {{"number", Integer}}, Container, "The open container with this number, or nil.", ContainersGet, MayBeNil),
		MakeEvent("containers", "onOpen", {{"container", Container}}, "Calls handler when a container was opened."),
		MakeEvent("containers", "onChange", {{"container", Container}}, "Calls handler when the items in an open container change."),
		MakeEvent("containers", "onClose", {{"number", Integer}}, "Calls handler when a container was closed."),

		ForModulesInGame(MakeFunction("vips", "all", {}, Vips, "The VIP list as its window shows it: in its order, without those that the player hides. In a new table.", VipsAll)),
		ForModules(MakeEvent("vips", "onChange", {}, "Calls handler once for all that has changed in vips.all: who is listed, the order, or what is known of one.")),

		// Also while there is only the game's window: the player reads what was said.
		ForModules(MakeFunction("chats", "all", {}, Chats, "The channels of the console in the order of their tabs, in a new table.", ChatsAll)),
		ForModules(MakeFunction("chats", "current", {}, Text, "The key of the channel in front, or nil outside the game.", ChatsCurrent, MayBeNil)),
		ForModules(MakeFunction("chats", "volume", {}, Text, "\"say\", \"whisper\" or \"yell\": how the next line is said where a channel has a volume.", ChatsVolume)),
		ForModules(MakeFunction("chats", "isThrottled", {}, Boolean, "Whether you have said too much and must wait.", ChatsIsThrottled)),
		ForModules(MakeEvent("chats", "onChange", {}, "Calls handler once for all that has changed: a channel, a new line, the order, the one in front, the volume or isThrottled.")),
		ForModules(MakeEvent("chats", "onHotkey", {{"sent", Text}}, "Calls handler with the text that a hotkey has sent.")),
		ForModules(MakeFunction("chats", "show", {{"key", Text}}, Nothing, "Puts a channel in front.", ChatsShow)),
		ForModules(MakeFunction("chats", "move", {{"key", Text}, {"index", Integer}}, Nothing, "Puts a channel's tab at another place, 1 is the first.", ChatsMove, false, PlaceProblem)),
		ForModules(MakeFunction("chats", "close", {{"key", Text}}, Nothing, "Closes a channel and leaves it. An action: one per key press or click.", ChatsClose, false, ChatProblem)),
		ForModules(MakeFunction("chats", "setServerMessages", {{"key", Text}, {"isOn", Boolean}}, Nothing, "Whether a channel shows the server's messages, too.", ChatsSetServerMessages)),
		ForModules(MakeFunction("chats", "openLine", {}, Nothing, "With W, A, S and D walking: letters are written until the line is sent, as after a click into it.", ChatsOpenLine)),
		ForModules(MakeFunction("chats", "setVolume", {{"volume", Text, false, VolumeWords}}, Nothing, "How the next line is said; \"say\" again after it.", ChatsSetVolume)),
		ForModules(MakeFunction("chats", "menu", {{"key", Text}}, Nothing, "Opens the client's menu of a channel at the mouse. Only in answer to a press, which it doesn't use up.", ChatsMenu, false, PressProblem)),
		ForModules(MakeFunction("chats", "send", {{"key", Text}, {"text", Text}}, Text,
			"Sends a written line as the console did, #y and *name* too, and gives the next one. One per press.",
			ChatsSend, false, ChatProblem)),

		ForModulesInGame(MakeFunction("trades", "current", {}, Trade, "The trade with another player, or nil.", TradesCurrent, MayBeNil)),
		ForModules(MakeEvent("trades", "onChange", {}, "Calls handler once for all that has changed in trades.current.")),
		ForModulesInGame(MakeFunction("trades", "npc", {}, NpcTrade, "The trade with an NPC, or nil.", TradesNpc, MayBeNil)),
		ForModules(MakeEvent("trades", "onNpcChange", {}, "Calls handler once for all that has changed in trades.npc, also by your capacity or an option.")),

		MakeFunction("map", "items", {{"position", Position}}, Items, "The items on a field in view on your floor, the ground first, or nil.", MapItems, MayBeNil),

		MakeFunction("chat", "print", {{"text", Text}}, Nothing, "Shows a line in the chat that only you see, with the mod's name in front.", ChatPrint),
		MakeEvent("chat", "onTalk", {{"message", Message}}, "Calls handler when somebody says something that you can read."),
		MakeEvent("chat", "onText", {{"kind", Text, false, TextWords}, {"text", Text}}, "Calls handler when the server shows you a text."),

		MakeValue("act", "allowed", Boolean, "Whether this mod may act for you.", ActAllowed),
		MakeAction("say", {{"text", Text}, {"kind", Text, Optional, SayWords}, {"to", TextOrInteger, Optional}},
			"Says text. For \"private\", to is the player's name; for \"channel\", the channel's number.", ActSay, nullptr, SayProblem),
		MakeAction("walk", {{"position", Position}}, "Walks to a field in view on your floor.", ActWalk),
		MakeAction("turn", {{"direction", Text, false, DirectionWords}}, "Turns you around.", ActTurn),
		MakeAction("stop", {}, "Stops walking, attacking and following.", ActStop),
		MakeAction("attack", {{"creature", Creature}}, "Attacks a creature.", ActAttack),
		MakeAction("stopAttack", {}, "Stops attacking, and nothing else.", ActStopAttack),
		MakeAction("follow", {{"creature", Creature}}, "Follows a creature.", ActFollow),
		MakeAction("look", {{"position", Position}}, "Looks at a field in view.", ActLook),
		MakeAction("lookAt", {{"creature", Creature}}, "Looks at a creature.", ActLookAt),
		ForModulesInGame(MakeAction("openPrivateChat", {{"name", Text}}, "Opens a private chat with a player, in a tab of its own.", ActOpenPrivateChat)),
		ForModulesInGame(MakeAction("inspectTrade", {{"side", Text, false, SideWords}, {"index", Integer}}, "Looks at an item of one side of the trade, 1 is the first.", ActInspectTrade, nullptr, InspectProblem)),
		ForModulesInGame(MakeAction("acceptTrade", {{"number", Integer}}, "Accepts the trade with another player, once and after trades.current().hasAnswer. number: the trade's, as the player saw it.", ActAcceptTrade, nullptr, AcceptProblem)),
		ForModulesInGame(MakeAction("lookAtWare", {{"ware", Ware}}, "Looks at a ware of the NPC.", ActLookAtWare, nullptr, WareProblem)),
		ForModulesInGame(MakeAction("buyWare", {{"ware", Ware}, {"amount", Integer}}, "Buys 1 to ware.maxBuy of a ware, with the player's options.", ActBuyWare, nullptr, WareProblem<&TWareView::MaxBuy>)),
		ForModulesInGame(MakeAction("sellWare", {{"ware", Ware}, {"amount", Integer}}, "Sells 1 to ware.maxSell of a ware, with the player's options.", ActSellWare, nullptr, WareProblem<&TWareView::MaxSell>)),
		ForModulesInGame(MakeAction("setFightModes", {{"attack", Text, false, AttackWords}, {"isChasing", Boolean}, {"isSecure", Boolean}, {"pvp", Text, Optional, PvpWords}}, "Sets how you fight and tells the server, also when nothing is another. Without pvp that stays.", ActSetFightModes)),
		MakeAction("crosshair", {{"itemId", Integer}}, "Starts the crosshair with an item you have; you click the target.", ActCrosshair),
		MakeAction("use", {{"itemId", Integer}}, "Uses an item you have. An error unless game.has(\"itemHotkeys\").", ActUse, "itemHotkeys"),
		MakeAction("useOn", {{"itemId", Integer}, {"on", Text, false, "self target"}},
			"Uses an item you have on yourself or on the creature you attack. An error unless game.has(\"itemHotkeys\").", ActUseOn, "itemHotkeys"),
		ForModulesInGame(MakeAction("useInPlace", {{"itemId", Integer}}, "Uses an item from your equipment or an open container, as a click on it there does. In each version.", ActUseInPlace)),
		MakeFunction("act", "needsTarget", {{"itemId", Integer}}, Boolean, "Whether an item is used on something, as a rune: then act.use refuses it.", ActNeedsTarget),

		AtAnyTime(MakeFunction("keys", "bind", {{"keys", Text}, {"label", Text}, {"handler", Handler}}, Connection,
			"Calls handler when you press the keys, such as \"Shift+F5\"; label, 60 characters at most, says what they do. A module's may come while game.isInside is false.", KeysBind, false, KeyProblem)),
		ForModules(MakeFunction("keys", "problem", {{"key", Text}}, Text, "Why keys.bind can't have that key now, or nil.", KeysProblem, MayBeNil)),
		ForModules(MakeFunction("keys", "next", {{"handler", KeyHandler}}, Connection,
			"While a dialog of a module is open: handler gets the name of the next key that keys.bind takes, or \"Return\", once. Escape closes the dialog.", KeysNext)),

		MakeFunction("settings", "check", {{"name", Text}, {"label", Text}, {"default", Boolean}}, Nothing, "Gives the player a box to check, on a page that the client makes.", SettingsAdd<TSetting::TKind::Check>, false, EntryProblem),
		MakeFunction("settings", "slider", {{"name", Text}, {"label", Text}, {"default", Integer}, {"least", Integer}, {"most", Integer}}, Nothing, "Gives the player a whole number to choose.", SettingsAdd<TSetting::TKind::Slider>, false, EntryProblem),
		MakeFunction("settings", "choice", {{"name", Text}, {"label", Text}, {"default", Text}, {"choices", Texts}}, Nothing, "Gives the player one of these texts to choose.", SettingsAdd<TSetting::TKind::Choice>, false, EntryProblem),
		MakeFunction("settings", "text", {{"name", Text}, {"label", Text}, {"default", Text}}, Nothing, "Gives the player a line to write, of 200 bytes at most.", SettingsAdd<TSetting::TKind::Text>, false, EntryProblem),
		MakeFunction("settings", "get", {{"name", Text}}, Any, "What the player has chosen, for all characters; the default until then.", SettingsGet),
		MakeEvent("settings", "onChange", {{"name", Text}, {"now", Any}}, "Calls handler when the player has changed one of the mod's settings."),

		MakeFunction("marks", "creature", {{"creature", Creature}, {"look", Look, Optional}}, Nothing,
			"Marks a creature on the map, in place of the mark that this mod gave it before; nil takes that away. Seen only while the client shows the creature.", MarksCreature),
		MakeFunction("marks", "field", {{"position", Position}, {"look", Look, Optional}}, Nothing, "The same for a field, on your own floor.", MarksPlace<TMark::TKind::Field>),
		MakeFunction("marks", "minimap", {{"position", Position}, {"look", Look, Optional}}, Nothing, "The same for a place on the minimap: a dot in the colour. The mouse shows its text; a bar isn't shown.", MarksPlace<TMark::TKind::Minimap>),

		AtAnyTime(MakeFunction("timers", "after", {{"ms", Number}, {"handler", Handler}}, Connection, "Calls handler once, after so many milliseconds (50 or more).", TimersAdd<false>)),
		AtAnyTime(MakeFunction("timers", "every", {{"ms", Number}, {"handler", Handler}}, Connection, "Calls handler again and again, every so many milliseconds (50 or more).", TimersAdd<true>)),

		MakeFunction("storage", "get", {{"name", Text}, {"default", Any, Optional}}, Any, "The value kept under name for this character, or default.", StorageGet<false>, MayBeNil),
		MakeFunction("storage", "set", {{"name", Text}, {"value", Any}}, Nothing, "Keeps a value for this character: a boolean, number, text or table. nil removes it, but must be written out.", StorageSet<false>),
		AtAnyTime(MakeFunction("storage", "getShared", {{"name", Text}, {"default", Any, Optional}}, Any, "The value kept under name for all characters, or default.", StorageGet<true>, MayBeNil)),
		AtAnyTime(MakeFunction("storage", "setShared", {{"name", Text}, {"value", Any}}, Nothing, "Keeps a value for all characters. nil removes it, but must be written out.", StorageSet<true>)),

		AtAnyTime(MakeFunction("ui", "data", {{"fields", Fields}}, Fields, "The values that a page shows: assign to a field and the page follows. A list or table is a copy: change yours and assign it again.", UiData)),
		AtAnyTime(MakeFunction("ui", "window", {{"file", Text}, {"data", Data, Optional}, {"actions", Actions, Optional}, {"options", Options, Optional, "name height width place"}}, Window,
			"Opens a window with an RML page, unless the player closed it before. The page can call the actions.", UiWindow<TWindowRequest::TKind::Window>)),
		AtAnyTime(MakeFunction("ui", "overlay", {{"file", Text}, {"data", Data, Optional}, {"actions", Actions, Optional}, {"options", Options, Optional, "name"}}, Window,
			"Shows a page over the map, without a frame. Clicks go through it, except on its buttons.", UiWindow<TWindowRequest::TKind::Overlay>)),
		AtAnyTime(MakeFunction("ui", "dialog", {{"file", Text}, {"data", Data, Optional}, {"actions", Actions, Optional}, {"options", Options, Optional, "name width height"}}, Window,
			"Opens a page in front of everything, only in answer to a key press or a click. An error while another menu or dialog is open.", UiWindow<TWindowRequest::TKind::Dialog>)),
		MakeFunction("ui", "replace", {{"name", Text, false, ToggleWords}, {"file", Text}, {"data", Data, Optional}, {"actions", Actions, Optional}, {"options", Options, Optional, "name height width place"}}, Window,
			"Your page in place of the client's window: its button opens and closes yours. The client's comes back when the mod ends.", UiReplace),
		MakeFunction("ui", "addMenuEntry", {{"menu", Text, false, MenuWords}, {"text", Text}, {"handler", TargetHandler}}, Connection,
			"Puts an entry at the end of the client's menus of a creature, of a player, of an item or of a VIP, with the mod's name beside it. The click on it is a press.", UiAddMenuEntry, false, EntryProblem),
		MakeFunction("ui", "addButton", {{"text", Text}, {"tooltip", Text}, {"handler", Handler}}, Connection,
			"Puts a button below the client's in the panel; about six letters have room. The click on it is a press.", UiAddButton, false, ButtonProblem),
		MakeFunction("ui", "pickTarget", {{"handler", TargetHandler}}, Nothing,
			"Shows the crosshair and calls handler with what the player clicks: that is a press, and does nothing else. Only in answer to a press, which it leaves unused.", UiPickTarget, false, PressProblem),
		ForModulesInGame(MakeFunction("ui", "modButtons", {}, ModButtons, "The buttons that mods have added, in a new table.", UiModButtons)),
		ForModules(MakeEvent("ui", "onModButtons", {}, "Calls handler when ui.modButtons has changed.")),
		ForModulesInGame(Acting(MakeFunction("ui", "pressModButton", {{"number", Integer}}, Nothing, "Presses a mod's button. An action: one per key press or click.", UiPressModButton))),
		ForModules(MakeFunction("ui", "load", {{"file", Text}, {"options", Options, Optional, "parent data actions caller"}}, Element,
			"Puts the elements of an RML file at the end of parent, or of the screen; gives the first. caller = true: the file is one of the module that called yours.", UiLoad)),
		ForModules(MakeFunction("ui", "create", {{"tag", Text}, {"parent", Element, Optional}}, Element, "Makes one element at the end of parent, or of the screen.", UiCreate)),
		ForModules(MakeFunction("ui", "setFront", {{"element", Element, Optional}}, Nothing,
			"Only this element gets the mouse and the keys (its event key). Only while the client asks something; it ends with that, or with nil.", UiSetFront)),
		ForModulesInGame(MakeFunction("ui", "menu", {{"entries", MenuEntries}}, Nothing,
			"Opens a menu at the mouse, of { text, handler } and \"-\". Only in answer to a press, which it doesn't use up; the chosen handler answers a new one.", UiMenu, false, PressProblem)),
		ForModulesInGame(MakeFunction("ui", "creatureMenu", {{"creature", Creature}}, Nothing,
			"Opens the client's menu of a creature at the mouse. Only in answer to a press, which it doesn't use up.", UiCreatureMenu, false, PressProblem)),
		ForModulesInGame(MakeFunction("ui", "vipMenu", {{"id", Id, Optional}}, Nothing,
			"Opens the client's menu of a VIP at the mouse, or without id that of the list. Only in answer to a press, which it doesn't use up.", UiVipMenu, false, PressProblem)),
		ForModulesInGame(MakeFunction("ui", "npcTradeMenu", {{"isBuying", Boolean}}, Nothing,
			"Opens the client's menu of the NPC trade at the mouse. Only in answer to a press, which it doesn't use up.", UiNpcTradeMenu, false, PressProblem)),

		ForModules(MakeFunction("options", "get", {{"name", Text, false, OptionWords}}, Boolean, "Whether one of the player's options is on.", OptionsGet)),
		ForModules(MakeFunction("options", "isForced", {{"name", Text, false, OptionWords}}, Boolean, "Whether this client leaves the player no choice: then options.set is an error.", OptionsIsForced)),
		ForModules(MakeFunction("options", "set", {{"name", Text, false, OptionWords}, {"value", Boolean}}, Nothing,
			"Sets one of the player's options. Only in answer to a press, which it doesn't use up.", OptionsSet, false, OptionProblem)),
		ForModules(MakeEvent("options", "onChange", {{"name", Text, false, OptionWords}, {"now", Boolean}}, "Calls handler when an option has changed, whoever changed it. A change that is taken back before the module has its next turn is not told.")),

		AtAnyTime(MakeValue("game", "version", Integer, "The game's version, such as 772. To find out what it can do, use game.has.", GameVersion)),
		AtAnyTime(MakeFunction("game", "has", {{"feature", Text, false, FeatureWords, true}}, Boolean, "Whether this version of the game has a feature; false for one that this client doesn't know.", GameHas)),
		AtAnyTime(MakeValue("game", "isInside", Boolean, "Whether you are in the game. Always true for a mod, which runs only there.", GameIsInside)),
		ForModulesInGame(MakeValue("game", "world", Text, "The name of the world you are in.", GameWorld)),
		ForModulesInGame(MakeValue("game", "ping", Integer, "The milliseconds to the server and back, or nil while they aren't known. A new number each second.", GamePing, nullptr, MayBeNil)),
		ForModules(MakeValue("game", "framerate", Integer, "How many pictures the client draws in a second.", GameFramerate)),
		MakeEvent("game", "onEnter", {}, "Calls handler when you have entered the game and its values are there. Never in a mod: it starts only then."),
		MakeEvent("game", "onLeave", {}, "Calls handler when you leave the game, just before a mod ends."),

		ForModules(MakeEvent("client", "onOpen", {{"part", Part}}, "Calls handler when the client wants a window shown, and for each that is open at the start. At a login after game.onEnter, unless the map is late.")),
		ForModules(MakeEvent("client", "onChange", {{"part", Part}}, "Calls handler when the title, icon, heights or buttons of an open window have changed; of the map also after a resize to the same size.")),
		ForModules(MakeEvent("client", "onClose", {{"name", Text}}, "Calls handler when a window is gone. All go with the client's game window: after game.onLeave, or later where the server ended the game.")),
		ForModules(MakeEvent("client", "onBlink", {{"isOn", Boolean}}, "Calls handler when the client's blinking marks change between shown and hidden; isOn: they are shown.")),
		ForModules(MakeEvent("client", "onOpenChange", {{"name", Text, false, ToggleWords}, {"isOpen", Boolean}}, "Calls handler when client.isOpen of a window has changed, whoever changed it.")),
		ForModules(MakeValue("client", "layout", Text, "How the chosen skin wants the screen: \"classic\" or \"modern\". Another one starts the modules anew.", ClientLayout)),
		ForModulesInGame(MakeFunction("client", "run", {{"command", Text, false, CommandWords}}, Nothing,
			"Runs one of the client's commands. An action: one per key press or click. An error while a dialog is open, or in a version without it.", ClientRun, false, CommandProblem)),
		ForModules(MakeFunction("client", "start", {{"button", Text, false, StartWords}}, Nothing,
			"Does what a button of the start screen does. An action: one per key press or click. Nothing happens while a connection is made.", ClientStart, false, StartProblem)),
		ForModules(MakeFunction("client", "toggle", {{"name", Text, false, ToggleWords}}, Nothing,
			"Opens or closes a window, also one that a module makes. Only in answer to a press, which it doesn't use up.", ClientToggle, false, PressProblem)),
		ForModules(MakeFunction("client", "isOpen", {{"name", Text, false, ToggleWords}}, Boolean, "Whether a window is open, as its button shows it; also of one that a module makes.", ClientIsOpen)),
		ForModules(MakeFunction("client", "close", {{"name", Text}}, Nothing,
			"Closes a window as its close button does. Bags and trades use up a press, one for all of them, unless there is no room for what was opened.", ClientClose)),
		ForModules(MakeFunction("client", "claim", {{"name", Text}, {"handler", OpenHandler}}, Nothing,
			"This module makes that window; \"bags\" are all of them. The client calls handler where it opens, fills again, resizes or closes one. Not yet the map.", ClientClaim)),
		ForModules(MakeFunction("client", "claimedBy", {{"name", Text}}, Text, "The id of the module that has claimed that window, or nil.", ClientClaimedBy, MayBeNil)),
		ForModules(MakeFunction("client", "setOpen", {{"name", Text}, {"isOpen", Boolean}}, Nothing, "Whether a claimed window is open, for its button and the next login.", ClientSetOpen)),
		ForModules(MakeFunction("client", "remember", {{"name", Text}, {"place", Place}}, Nothing,
			"Keeps the place of a window for the next time; fields that are missing stay. The client keeps only the height of its own.", ClientRemember)),
		ForModules(MakeFunction("client", "setRoom", {{"pixels", Integer}}, Nothing, "The free height for one more window, its frame included. ui.window of mods asks for it.", ClientSetRoom, false, RoomProblem)),
		ForModules(MakeFunction("client", "press", {{"name", Text}, {"button", Text, false, "up previous next small large"}}, Nothing,
			"Presses \"up\", or \"previous\" or \"next\" for its pages, of a bag, which uses up a press, or \"small\" or \"large\" of the inventory. While the modules start it does nothing.", ClientPress)),

		ForModules(MakeFunction("dialogs", "claim", {{"kind", Text}, {"handler", DialogHandler}}, Nothing,
			"Your module shows this kind of dialog. Calls handler when one opens and when its values change; with nil when it is gone.", DialogsClaim)),
		ForModules(MakeFunction("dialogs", "answer", {{"number", Integer}, {"button", Text}, {"values", Any, Optional}}, Text,
			"Answers the open dialog, which uses up a press. Gives what is wrong with the values, or nil. One that is gone does nothing.", DialogsAnswer, MayBeNil)),
		ForModules(MakeFunction("dialogs", "note", {{"number", Integer}, {"values", Any}}, Nothing,
			"Tells what the player has typed and chosen so far. When a module is saved, the dialog comes again with it as kept.", DialogsNote)),

		ForModules(MakeFunction("modules", "require", {{"id", Text}}, Any, "What another module's main.luau returned; module.json must have its id in \"needs\".", ModulesRequire, MayBeNil)),
		ForModules(MakeFunction("modules", "call", {{"handler", Any}, {"value", Any, Optional}}, Any,
			"Calls a function of another module as that module's: a mistake in it is told as its own and gives nil. While the modules start it is an error.",
			ModulesCall)),
	};
}

// ---- Calling ----

std::string FirstProblem(const TCallContext &Call)
{
	if (Call.Entry.ModulesOnly && !Call.Context.IsModule()) return "only the client's own modules can use it";
	// The game says itself what of the actions is possible while there is only its window.
	const bool IsAction = Call.Entry.Acts || Call.Entry.Function == &ClientRun;
	if (!Call.Entry.AnyTime && Call.Entry.Kind != TKind::Event && !Call.Context.IsInside() && !(IsAction && Call.Context.Game.HasWindow())) return "only in the game";
	if (Call.Entry.Feature != nullptr && !Call.Context.Game.Has(Call.Entry.Feature)) return NotInVersion;
	static const std::vector<TArgument> HandlerAlone = {{"handler", TType::Handler}};
	const std::vector<TArgument> &Arguments = Call.Entry.Kind == TKind::Event ? HandlerAlone : Call.Entry.Arguments;
	int Index = 0;
	for (const TArgument &Argument : Arguments)
		if (std::string Problem = ArgumentProblem(Call.L, ++Index, Argument); !Problem.empty()) return Problem;
	if (std::string Problem = CountProblem(Call.L, Arguments.size()); !Problem.empty()) return Problem;
	if (Call.Entry.Problem != nullptr)
		if (std::string Problem = Call.Entry.Problem(Call); !Problem.empty()) return Problem;
	if (!Call.Entry.Acts) return {};
	// The press last: a mistake doesn't use it up.
	if (!Call.Context.MayAct()) return "this mod's mod.json must ask for the permission \"act\"";
	Call.Context.Refresh();
	return Call.Context.TakePress();
}

int CheckAndRun(TCallContext &Call)
{
	if (const std::string Problem = FirstProblem(Call); !Problem.empty()) Call.Fail(Problem);
	return Call.Entry.Kind == TKind::Event ? ConnectEvent(Call) : Call.Entry.Function(Call);
}

// Runs Body. An exception of the client or the library becomes an error of the mod; what Luau and the machine throw goes on,
// the end of the call's time among it.
int Guarded(TCallContext Call, int (*Body)(TCallContext &))
{
	// Asks for the time: a metamethod is called without that.
	lua_callbacks(Call.L)->interrupt(Call.L, -1);
	std::string Problem;
	try {
		return Body(Call);
	} catch (const std::bad_alloc &) {
		Problem = "not enough memory";
	} catch (const std::logic_error &Error) {
		Problem = Error.what();
	} catch (const std::runtime_error &Error) {
		Problem = Error.what();
	} catch (const std::exception &) {
		throw; // Luau's own errors are among these. It makes an error of the others, too.
	} catch (...) {
		std::optional<std::string> Text = Call.Context.Game.CaughtException();
		if (!Text) throw;
		Problem = std::move(*Text);
	}
	Call.Fail(Problem);
}

const TApiEntry &EntryAt(int Index)
{
	return ApiTable()[static_cast<std::size_t>(Index)];
}

// Upvalues: the context, the entry's place in the table.
int CallEntry(lua_State *L)
{
	return Guarded({L, ContextOf(L), EntryAt(lua_tointeger(L, lua_upvalueindex(2)))}, CheckAndRun);
}

// Upvalues: the context, the connection's number.
int CallStopConnection(lua_State *L)
{
	static const TApiEntry Stop = MakeFunction("connection", "stop", {}, TType::Nothing, "", StopConnection);
	return Guarded({L, ContextOf(L), Stop}, StopConnection);
}

int CallPrint(lua_State *L)
{
	static const TApiEntry Entry = MakeFunction("", "print", {}, TType::Nothing, "", Print);
	return Guarded({L, ContextOf(L), Entry}, Print);
}

[[noreturn]] void Raise(lua_State *L, const std::string &Text)
{
	luaL_where(L, 1);
	lua_pushlstring(L, Text.data(), Text.size());
	lua_concat(L, 2);
	lua_error(L);
}

// What an area says about a field that it doesn't have; the key is the second argument.
std::string NoSuchField(lua_State *L, const char *Area)
{
	const int Type = lua_type(L, 2);
	if (Type == LUA_TSTRING) return std::format("{} has no {}", Area, Quoted(lua_tostring(L, 2)));
	if (Type == LUA_TNUMBER) return std::format("{} has no \"{}\"", Area, lua_tonumber(L, 2));
	return std::format("{} has no field of this kind ({})", Area, WithArticle(luaL_typename(L, 2)));
}

// The areas' __index and __newindex. Upvalues: the context, the area's name, its fields: the functions, and the values' places
// in the API's table. Pushes the field, or ends the call.
void FindField(lua_State *L)
{
	lua_settop(L, 2);
	lua_pushvalue(L, 2);
	lua_rawget(L, lua_upvalueindex(3));
	if (lua_isnil(L, -1)) Raise(L, NoSuchField(L, lua_tostring(L, lua_upvalueindex(2))));
}

int ReadField(lua_State *L)
{
	FindField(L);
	if (lua_isfunction(L, -1)) {
		lua_callbacks(L)->interrupt(L, -1); // as in Guarded
		return 1;
	}
	const int Index = lua_tointeger(L, -1);
	lua_settop(L, 0);
	return Guarded({L, ContextOf(L), EntryAt(Index)}, CheckAndRun);
}

int WriteField(lua_State *L)
{
	FindField(L);
	Raise(L, std::format("{}.{} is read-only", lua_tostring(L, lua_upvalueindex(2)), lua_tostring(L, 2)));
}

// ---- The views' metatables ----
//
// Each of their functions has the kind as its upvalue. A mod can get at them and give them anything.

// The view at Index is of this kind.
bool IsView(lua_State *L, int Index, const char *Kind)
{
	if (!lua_istable(L, Index) || lua_getmetatable(L, Index) == 0) return false;
	luaL_getmetatable(L, Kind);
	const bool Result = lua_rawequal(L, -1, -2) != 0;
	lua_pop(L, 2);
	return Result;
}

// Two are the same when their first Keys fields are.
template <const auto &Fields, std::size_t Keys>
int IsSameView(lua_State *L)
{
	lua_callbacks(L)->interrupt(L, -1); // as in Guarded
	const char *Kind = lua_tostring(L, lua_upvalueindex(1));
	bool Result = IsView(L, 1, Kind) && IsView(L, 2, Kind);
	for (std::size_t Index = 0; Index < Keys && Result; ++Index) {
		lua_rawgetfield(L, 1, Fields[Index].Name);
		lua_rawgetfield(L, 2, Fields[Index].Name);
		Result = lua_rawequal(L, -1, -2) != 0;
		lua_pop(L, 2);
	}
	lua_pushboolean(L, Result ? 1 : 0);
	return 1;
}

// For a field that is nil, or that there isn't.
template <const auto &Fields>
int MissingField(lua_State *L)
{
	lua_callbacks(L)->interrupt(L, -1);
	lua_settop(L, 2);
	if (lua_type(L, 2) == LUA_TSTRING) {
		const std::string_view Name = lua_tostring(L, 2);
		if (std::ranges::any_of(Fields, [Name](const auto &Field) { return Name == Field.Name; })) {
			lua_pushnil(L);
			return 1;
		}
	}
	Raise(L, NoSuchField(L, lua_tostring(L, lua_upvalueindex(1))));
}

// "Position(x = 100, y = 200, z = 7)"; without lists. The limit is for what a mod gave this metatable.
constexpr std::size_t LongestValue = 200;
template <const auto &Fields>
int ViewText(lua_State *L)
{
	lua_callbacks(L)->interrupt(L, -1);
	const char *Kind = lua_tostring(L, lua_upvalueindex(1));
	std::string Text = Kind;
	Text += '(';
	bool IsFirst = true;
	for (const auto &Field : Fields) {
		if (Field.Type == TType::Items || !IsView(L, 1, Kind)) continue;
		lua_rawgetfield(L, 1, Field.Name);
		std::size_t Size = 0;
		const char *Value = luaL_tolstring(L, -1, &Size);
		Text += std::format("{}{} = {}", std::exchange(IsFirst, false) ? "" : ", ", Field.Name, std::string_view(Value, (std::min)(Size, LongestValue)));
		lua_pop(L, 2);
	}
	Text += ')';
	lua_pushlstring(L, Text.data(), Text.size());
	return 1;
}

template <const auto &Fields, std::size_t Keys>
void MakeView(lua_State *L, const char *Kind)
{
	luaL_newmetatable(L, Kind);
	const auto Add = [L, Kind](const char *Name, lua_CFunction Function) {
		lua_pushstring(L, Kind);
		lua_pushcclosure(L, Function, Name, 1);
		lua_rawsetfield(L, -2, Name);
	};
	if constexpr (Keys > 0) Add("__eq", IsSameView<Fields, Keys>);
	Add("__index", MissingField<Fields>);
	Add("__tostring", ViewText<Fields>);
	lua_setreadonly(L, -1, 1);
	lua_pop(L, 1);
}

// Pushes the area's table. It is empty and everything goes through its metatable, so that an assignment to a function gets
// a text that names it.
void PushArea(lua_State *L, TModContext *const *Running, const char *Area)
{
	lua_newtable(L);
	lua_newtable(L); // the fields
	int Index = 0;
	for (const TApiEntry &Entry : ApiTable()) {
		if (std::strcmp(Entry.Area, Area) == 0) {
			if (Entry.Kind != TKind::Value) lua_pushlightuserdata(L, ContextPointer(Running));
			lua_pushinteger(L, Index);
			if (Entry.Kind != TKind::Value) lua_pushcclosure(L, CallEntry, Entry.Name, 2);
			lua_rawsetfield(L, -2, Entry.Name);
		}
		++Index;
	}
	lua_newtable(L); // the metatable
	for (const auto &[Name, Access] : {std::pair("__index", ReadField), std::pair("__newindex", WriteField)}) {
		lua_pushlightuserdata(L, ContextPointer(Running));
		lua_pushstring(L, Area);
		lua_pushvalue(L, -4);
		lua_pushcclosure(L, Access, Name, 3);
		lua_rawsetfield(L, -2, Name);
	}
	lua_pushliteral(L, "locked"); // what getmetatable gives; setmetatable refuses
	lua_rawsetfield(L, -2, "__metatable");
	lua_setreadonly(L, -1, 1);
	lua_setmetatable(L, -3);
	lua_pop(L, 1);
}

// ---- The type file and the reference ----

std::string TypeText(TType Type, const char *Words)
{
	switch (Type) {
	case TType::Number:
	case TType::Integer:
	case TType::Id: return "number";
	case TType::Text: {
		if (Words == nullptr) return "string";
		std::string Result;
		for (std::size_t Index = 0; Index < WordCount(Words); ++Index) Result += std::format("{}\"{}\"", Index > 0 ? " | " : "", Word(Words, Index));
		return Result;
	}
	case TType::TextOrInteger: return "string | number";
	case TType::Boolean: return "boolean";
	case TType::Handler: return "() -> ()";
	case TType::DialogHandler: return "(dialog: { read number: number, read kind: string, read values: any, read kept: any }?) -> ()";
	case TType::TargetHandler: return "(target: Target) -> ()";
	case TType::KeyHandler: return "(keys: string) -> ()";
	case TType::OpenHandler: return "(isOpen: boolean, place: Place?, name: string) -> ()";
	case TType::Position: return "Position";
	case TType::Creature: return "Creature";
	case TType::Creatures: return "{ Creature }";
	case TType::Item: return "Item";
	case TType::Items: return "{ Item }";
	case TType::Container: return "Container";
	case TType::Containers: return "{ Container }";
	case TType::Vips: return "{ Vip }";
	case TType::Chats: return "{ Chat }";
	case TType::Trade: return "Trade";
	case TType::TradeItems: return "{ TradeItem }";
	case TType::NpcTrade: return "NpcTrade";
	case TType::Ware: return "Ware";
	case TType::Wares: return "{ Ware }";
	case TType::Skill: return "Skill";
	case TType::States: return "{ State }";
	case TType::FightModes: return "FightModes";
	case TType::Details: return "Details";
	case TType::Cooldowns: return "{ Cooldown }";
	case TType::Message: return "Message";
	case TType::Target: return "Target";
	case TType::ModButtons: return "{ ModButton }";
	case TType::Texts: return "{ string }";
	case TType::Look: return "{ frame: string?, color: string?, text: string?, bar: number? }";
	case TType::Any: return "any";
	case TType::Connection: return "Connection";
	case TType::Data: return "any";
	case TType::Fields: return "T";
	case TType::Actions: return "{ [string]: (...any) -> () }";
	case TType::Options: {
		std::string Result = "{ ";
		for (std::size_t Index = 0; Index < WordCount(Words); ++Index) {
			const std::string_view Option = Word(Words, Index);
			const std::string_view Its = Option == "name" ? "string?"
				: Option == "place"                       ? "(\"side\" | \"float\")?"
				: Option == "parent"                      ? "Element?"
				: Option == "data"                        ? "any"
				: Option == "caller"                      ? "boolean?"
				: Option == "actions"                     ? "{ [string]: (...any) -> () }?"
														  : "number?";
			Result += std::format("{}{}: {}", Index > 0 ? ", " : "", Option, Its);
		}
		return Result + ", [string]: nil }"; // so that a misspelt one is a mistake
	}
	case TType::Window: return "Window";
	case TType::Element: return "Element";
	case TType::Part: return "Part";
	case TType::Place: return "Place";
	case TType::MenuEntries: return "{ MenuEntry }";
	case TType::Nothing: break;
	}
	return "()";
}

std::string TypeText(TType Type, const char *Words, bool MayBeNil)
{
	std::string Text = TypeText(Type, Words);
	if (!MayBeNil) return Text;
	return Text.contains(" | ") ? std::format("({})?", Text) : Text + "?";
}

// "(now: number, before: number)". IsGiven: by the mod, and then of a creature only the id is asked, and of a ware what tells it.
std::string ArgumentsText(const std::vector<TArgument> &Arguments, bool IsGiven)
{
	std::string Text = "(";
	for (const TArgument &Argument : Arguments) {
		if (Text.size() > 1) Text += ", ";
		std::string Its = TypeText(Argument.Type, Argument.Words, Argument.Optional);
		if (IsGiven && Argument.Type == TType::Creature) Its = "{ read id: number }";
		if (IsGiven && Argument.Type == TType::Ware) Its = "{ read id: number, read data: number }";
		Text += std::format("{}: {}", Argument.Name, Its);
	}
	return Text + ")";
}

std::string EntryTypeText(const TApiEntry &Entry)
{
	const std::string Result = TypeText(Entry.Result, nullptr, Entry.ResultMayBeNil);
	switch (Entry.Kind) {
	case TKind::Value: return Result;
	case TKind::Event: return std::format("(handler: {} -> ()) -> {}", ArgumentsText(Entry.Arguments, false), Result);
	case TKind::Function: break;
	}
	if (Entry.Result == TType::Fields) return std::format("<{0}>{1} -> DataOf<{0}>", Result, ArgumentsText(Entry.Arguments, true));
	return std::format("{} -> {}", ArgumentsText(Entry.Arguments, true), Result);
}

struct TFieldText {
	const char *Name;
	std::string Type;
	const char *Help;
	bool IsWritten = false; // the mod gives it, and can't read it
};

struct TViewText {
	const char *Name;
	const char *Help;
	std::vector<TFieldText> Fields;
};

template <typename TView, std::size_t Count>
TViewText DescribeView(const char *Name, const char *Help, const TViewField<TView> (&Fields)[Count])
{
	TViewText View{Name, Help, {}};
	for (const TViewField<TView> &Field : Fields) View.Fields.push_back({Field.Name, TypeText(Field.Type, Field.Words, Field.MayBeNil), Field.Help});
	return View;
}

// Of ScreenApi.cpp's elements.
std::vector<TFieldText> ElementFields()
{
	return {
		{"text", "string", "Puts this text into it, in place of all that was in it. Set it only: it can't be read.", true},
		{"find", "(self: Element, id: string) -> Element?", "The element inside it with this id, or nil."},
		{"parent", "(self: Element) -> Element?", "The element that it is directly in, or nil."},
		{"remove", "(self: Element) -> ()", "Takes it off the screen, with all that is in it."},
		{"on", "(self: Element, kind: string, handler: (event: { read x: number, read y: number, read shift: boolean, read alt: boolean, read control: boolean, read value: any, read text: string? }) -> ()) -> Connection",
			"Calls handler when this happens to it: click, rightclick, bothclick, doubleclick, mousedown, mouseup, mouseover, mouseout, dragstart, drag, dragend, partpress, resize, move, change or key. bothclick is both buttons together, and no other click. Only of click, rightclick, doubleclick, mousedown and mouseup do shift, alt and control tell whether the key was held. Of partpress it hears when the client's part in it takes the left button: that is no press. key is for a text field with the attribute idle-keys, which has the keyboard while nothing else wants it: value is Return, Tab, Shift+Tab, Up or Down, and with Return, Up and Down text is what stood in it: Return empties it. Such a field has no change. key is also for the element of ui.setFront, and is a press there: value is Return, Escape, Up, Down, PageUp or PageDown, and where no text field in it has the keyboard, any other key's name or the letter."},
		{"setClass", "(self: Element, name: string, on: boolean) -> ()", "Gives it a class of the style sheet, or takes it away."},
		{"setStyle", "(self: Element, name: string, value: (string | number)?) -> ()", "Sets one property of its style; nil gives it back to the style sheet."},
		{"setAttribute", "(self: Element, name: string, value: (string | number)?) -> ()", "Sets one of its attributes, or takes it away with nil."},
		{"toFront", "(self: Element) -> ()", "Puts it in front of the others in its parent."},
		{"scrollTo", "(self: Element, y: number, height: number) -> ()", "Scrolls it, no farther than needed, until these pixels of what is in it are seen."},
		{"focus", "(self: Element, isAll: boolean?) -> ()", "Gives a text field the keyboard, with the caret at the end, or all of it selected."},
		{"box", "(self: Element) -> { read x: number, read y: number, read width: number, read height: number }?", "Its place on the screen at the last layout; nil while it isn't shown."},
		{"textWidth", "(self: Element, text: string) -> number", "How wide the text is on one line in the element's font, in pixels; 0 before its first layout."},
		{"isThere", "(self: Element) -> boolean", "Whether it is still on the screen."},
	};
}

// Each type is behind those it uses.
std::vector<TViewText> ViewTexts()
{
	return {
		DescribeView("Position", "A copy that never changes. == compares x, y and z; as a key of a table use a text or number made of them. One from storage is a plain table: compare its x, y and z.", PositionFields),
		DescribeView("Item", "A copy that never changes. == compares id and count.", ItemFields),
		DescribeView("Skill", "A copy that never changes. == compares level, percent and base.", SkillFields),
		DescribeView("State", "A picture beside the equipment: a copy that never changes.", StateFields),
		DescribeView("FightModes", "How you fight, as it was when you asked: a copy that never changes.", FightModesFields),
		DescribeView("Details", "What 10.98 tells of you, as it was when you asked: a copy that never changes.", DetailsFields),
		DescribeView("Cooldown", "How long you can't use a spell, or the spells of a group: a copy that never changes.", CooldownFields),
		DescribeView("Creature", "The creature as it was when you asked: a copy that never changes. == tells whether it is the same creature, whatever else has changed; as a key of a table use its id.", CreatureFields),
		DescribeView("Container", "The container as it was when you asked: a copy that never changes. == compares the numbers alone.", ContainerFields),
		DescribeView("Vip", "A character of the VIP list as it was when you asked: a copy that never changes. == compares the ids alone.", VipFields),
		DescribeView("Chat", "A channel of the console as it was when you asked: a copy that never changes. == compares the keys alone.", ChatFields),
		DescribeView("TradeItem", "An item that is offered to or by another player: a copy that never changes.", TradeItemFields),
		DescribeView("Trade", "The trade with another player as it was when you asked: a copy that never changes.", TradeFields),
		DescribeView("Ware", "What an NPC sells or buys, as it was when you asked: a copy that never changes.", WareFields),
		DescribeView("NpcTrade", "The trade with an NPC as it was when you asked: a copy that never changes.", NpcTradeFields),
		DescribeView("Message", "Something that somebody said.", MessageFields),
		DescribeView("Target", "What the player has clicked, or a menu was opened for.", TargetFields),
		DescribeView("ModButton", "A button that a mod has added to the panel.", ModButtonFields),
		DescribeView("Place", "Where the player left a window. Given to client.remember, it is a table with any of these.", PlaceFields),
		DescribeView("Part", "A window that is the client's inside, as it was when you were told: a copy that never changes.", PartFields),
		{"Connection", "What keeps a handler connected.", {{"stop", "(self: Connection) -> ()", "Ends it: the handler isn't called again."}}},
		{"Window", "A window, overlay or dialog of the mod.", {
																  {"open", "(self: Window) -> ()", "Opens it again. One that the player closed only opens in answer to a key press or a click."},
																  {"close", "(self: Window) -> ()", "Closes it."},
																  {"isOpen", "boolean", "Whether it is there now."},
																  {"onClose", "(self: Window, handler: () -> ()) -> Connection", "Calls handler when the player closes it."},
															  }},
		{"Element", "Something on the screen of the client's own modules. One that is gone is an error, except for isThere. == tells whether it is the same.", ElementFields()},
	};
}

// What a mod needs besides, for the help of an entry.
std::string FullHelp(const TApiEntry &Entry)
{
	std::string Help = Entry.Help;
	if (Entry.ModulesOnly) Help += " Only for the client's own modules.";
	if (Entry.Acts) Help += " Needs the permission \"act\"; one action per key press or click, also when the game refuses it.";
	return Help;
}

TJson Json(std::string Text) { return {std::move(Text)}; }
TJson Json(bool Value) { return {Value}; }

TJson EntryJson(const TApiEntry &Entry)
{
	std::vector<TJson> Arguments;
	for (const TArgument &Argument : Entry.Arguments) {
		Arguments.push_back({std::map<std::string, TJson>{
			{"name", Json(std::string(Argument.Name))},
			{"type", Json(TypeText(Argument.Type, Argument.Words))},
			{"optional", Json(Argument.Optional)},
		}});
	}
	const char *Kind = Entry.Kind == TKind::Value ? "value" : Entry.Kind == TKind::Event ? "event"
																						 : "function";
	std::map<std::string, TJson> Result = {
		{"area", Json(std::string(Entry.Area))},
		{"name", Json(std::string(Entry.Name))},
		{"kind", Json(std::string(Kind))},
		{"arguments", {std::move(Arguments)}},
		{"result", Json(TypeText(Entry.Result, nullptr, Entry.ResultMayBeNil))},
		{"type", Json(EntryTypeText(Entry))},
		{"acts", Json(Entry.Acts)},
		{"anyTime", Json(Entry.AnyTime || Entry.Kind == TKind::Event)},
		{"modulesOnly", Json(Entry.ModulesOnly)},
		{"help", Json(FullHelp(Entry))},
	};
	if (Entry.Feature != nullptr) Result["feature"] = Json(std::string(Entry.Feature));
	return {std::move(Result)};
}

TJson ViewJson(const TViewText &View)
{
	std::vector<TJson> Fields;
	for (const TFieldText &Field : View.Fields)
		Fields.push_back({std::map<std::string, TJson>{{"name", Json(std::string(Field.Name))}, {"type", Json(Field.Type)}, {"help", Json(std::string(Field.Help))}}});
	return {std::map<std::string, TJson>{{"name", Json(std::string(View.Name))}, {"help", Json(std::string(View.Help))}, {"fields", {std::move(Fields)}}}};
}

} // namespace

// ---- The context ----

const TPlayerView &TModContext::Player()
{
	if (!KnownPlayer) KnownPlayer = Game.Player();
	return *KnownPlayer;
}

const std::vector<TCreatureView> &TModContext::Creatures()
{
	if (!KnownCreatures) KnownCreatures = Game.Creatures();
	return *KnownCreatures;
}

const std::vector<std::uint32_t> &TModContext::Opponents()
{
	if (!KnownOpponents) KnownOpponents = Game.Opponents();
	return *KnownOpponents;
}

const std::vector<TContainerView> &TModContext::Containers()
{
	if (!KnownContainers) KnownContainers = Game.Containers();
	return *KnownContainers;
}

const std::vector<TVipView> &TModContext::Vips()
{
	if (!KnownVips) KnownVips = Game.Vips();
	return *KnownVips;
}

const TChatsView &TModContext::Chats()
{
	if (!KnownChats) KnownChats = Game.Chats();
	return *KnownChats;
}

const std::optional<TTradeView> &TModContext::Trade()
{
	if (!KnownTrade) KnownTrade = Game.Trade();
	return *KnownTrade;
}

const std::optional<TNpcTradeView> &TModContext::NpcTrade()
{
	if (!KnownNpcTrade) KnownNpcTrade = Game.NpcTrade();
	return *KnownNpcTrade;
}

void TModContext::Refresh()
{
	KnownPlayer.reset();
	KnownCreatures.reset();
	KnownOpponents.reset();
	KnownContainers.reset();
	KnownVips.reset();
	KnownChats.reset();
	KnownTrade.reset();
	KnownNpcTrade.reset();
}

void TModContext::Show(std::string_view Line, bool InChat)
{
	if (InChat)
		Game.ShowLine(Line);
	else
		Game.Print(Line, false);
}

// ---- Outside ----

std::span<const TApiEntry> ApiTable()
{
	static const std::vector<TApiEntry> Table = MakeTable();
	return Table;
}

TModContext &ContextOf(lua_State *L)
{
	return **static_cast<TModContext *const *>(lua_tolightuserdata(L, lua_upvalueindex(1)));
}

void RegisterApi(TMachine &Machine, TModContext *const *Running)
{
	lua_State *L = Machine.State();
	MakeView<PositionFields, 3>(L, "Position");
	MakeView<ItemFields, 2>(L, "Item");
	MakeView<SkillFields, 3>(L, "Skill");
	MakeView<StateFields, 2>(L, "State");
	MakeView<FightModesFields, 5>(L, "FightModes");
	MakeView<DetailsFields, 21>(L, "Details");
	MakeView<CooldownFields, 4>(L, "Cooldown");
	MakeView<CreatureFields, 1>(L, "Creature");
	MakeView<ContainerFields, 1>(L, "Container");
	MakeView<VipFields, 1>(L, "Vip");
	MakeView<ChatFields, 1>(L, "Chat");
	MakeView<TradeItemFields, 0>(L, "TradeItem");
	MakeView<TradeFields, 0>(L, "Trade");
	MakeView<WareFields, 0>(L, "Ware");
	MakeView<NpcTradeFields, 0>(L, "NpcTrade");
	MakeView<MessageFields, 0>(L, "Message");
	MakeView<TargetFields, 0>(L, "Target");
	MakeView<ModButtonFields, 1>(L, "ModButton");
	MakeView<PlaceFields, 0>(L, "Place");
	MakeView<PartFields, 0>(L, "Part");
	RegisterUi(L);
	RegisterScreen(L, Running);
	const char *Area = "";
	for (const TApiEntry &Entry : ApiTable()) { // an area's entries stand together
		if (std::strcmp(Entry.Area, Area) == 0) continue;
		Area = Entry.Area;
		PushArea(L, Running, Area);
		lua_setglobal(L, Area);
	}
	lua_pushlightuserdata(L, ContextPointer(Running));
	lua_pushcclosure(L, CallPrint, "print", 1);
	lua_setglobal(L, "print");
}

void PushView(lua_State *L, const TPosition &View) { PushFields(L, View, PositionFields, "Position"); }
void PushView(lua_State *L, const TItem &View) { PushFields(L, View, ItemFields, "Item"); }
void PushView(lua_State *L, const TSkill &View) { PushFields(L, View, SkillFields, "Skill"); }
void PushView(lua_State *L, const TStateView &View) { PushFields(L, View, StateFields, "State"); }
void PushView(lua_State *L, const TFightModes &View) { PushFields(L, View, FightModesFields, "FightModes"); }
void PushView(lua_State *L, const TDetailsView &View) { PushFields(L, View, DetailsFields, "Details"); }
void PushView(lua_State *L, const TCooldownView &View) { PushFields(L, View, CooldownFields, "Cooldown"); }
void PushView(lua_State *L, const TCreatureView &View) { PushFields(L, View, CreatureFields, "Creature"); }
void PushView(lua_State *L, const TContainerView &View) { PushFields(L, View, ContainerFields, "Container"); }
void PushView(lua_State *L, const TVipView &View) { PushFields(L, View, VipFields, "Vip"); }
void PushView(lua_State *L, const TChatView &View) { PushFields(L, View, ChatFields, "Chat"); }
void PushView(lua_State *L, const TTradeItem &View) { PushFields(L, View, TradeItemFields, "TradeItem"); }
void PushView(lua_State *L, const TTradeView &View) { PushFields(L, View, TradeFields, "Trade"); }
void PushView(lua_State *L, const TWareView &View) { PushFields(L, View, WareFields, "Ware"); }
void PushView(lua_State *L, const TNpcTradeView &View) { PushFields(L, View, NpcTradeFields, "NpcTrade"); }
void PushView(lua_State *L, const TMessageView &View) { PushFields(L, View, MessageFields, "Message"); }
void PushView(lua_State *L, const TTarget &View) { PushFields(L, View, TargetFields, "Target"); }
void PushView(lua_State *L, const TModButtonView &View) { PushFields(L, View, ModButtonFields, "ModButton"); }
void PushView(lua_State *L, const TPartView &View) { PushFields(L, View, PartFields, "Part"); }
void PushView(lua_State *L, const TPartPlace &View) { PushFields(L, View, PlaceFields, "Place"); }

std::string TypeFile()
{
	std::string Text = std::format("-- The functions a mod has (api {}), for editors. Written by --mod-types.\n"
								   "-- It needs Luau's new type checker (the new solver); the old one refuses the whole file.\n",
		ModApiVersion);
	for (const TViewText &View : ViewTexts()) {
		Text += std::format("\n--- {}\nexport type {} = {{\n", View.Help, View.Name);
		for (const TFieldText &Field : View.Fields) Text += std::format("\t--- {}\n\t{} {}: {},\n", Field.Help, Field.IsWritten ? "write" : "read", Field.Name, Field.Type);
		Text += "}\n";
	}
	// Were it the table that the mod wrote down, the checker would take data.gaind = 5 for a new field.
	Text += "\n--- What ui.data gives: the same fields and no others.\n"
			"type function DataOf(fields)\n"
			"\tlocal made = types.newtable()\n"
			"\tfor key, property in fields:properties() do made:setproperty(key, property.read) end\n"
			"\treturn made\n"
			"end\n"
			"\n--- Of ui.menu: \"-\", or { text, handler }. The checker doesn't find a { text } without a handler, nor a text alone that isn't \"-\".\n"
			"export type MenuEntry = string | { string | (() -> ()) }\n";
	const char *Area = "";
	for (const TApiEntry &Entry : ApiTable()) {
		if (std::strcmp(Entry.Area, Area) != 0) {
			if (*Area != '\0') Text += "}\n";
			Area = Entry.Area;
			Text += std::format("\ndeclare {}: {{\n", Area);
		}
		Text += std::format("\t--- {}\n\tread {}: {},\n", FullHelp(Entry), Entry.Name, EntryTypeText(Entry));
	}
	return Text + "}\n";
}

std::string ReferenceJson()
{
	std::vector<TJson> Entries;
	for (const TApiEntry &Entry : ApiTable()) Entries.push_back(EntryJson(Entry));
	std::vector<TJson> Types;
	for (const TViewText &View : ViewTexts()) Types.push_back(ViewJson(View));
	return WriteJson({std::map<std::string, TJson>{
			   {"api", {static_cast<double>(ModApiVersion)}},
			   {"entries", {std::move(Entries)}},
			   {"types", {std::move(Types)}},
		   }})
		+ "\n";
}

std::string WriteTypeFiles(const std::filesystem::path &Folder)
{
	if (Folder.empty()) return "the folder to write to is missing";
	std::error_code Error;
	if (!std::filesystem::is_directory(Folder, Error)) return "there is no such folder";
	const std::pair<const char *, std::string> Files[] = {{"patella.d.luau", TypeFile()}, {"reference.json", ReferenceJson()}};
	for (const auto &[Name, Text] : Files) {
		std::ofstream File(Folder / Name, std::ios::binary);
		File << Text;
		File.close();
		if (!File) return std::format("{} can't be written", Name);
	}
	return {};
}

} // namespace patella::mods

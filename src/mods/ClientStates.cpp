// ClientStates.cpp: see ClientStates.h. The orders and texts are the original's of each version.

#include "mods/ClientStates.h"

#include "ClientVersion.h"
#include "Creatures.h"
#include "Preferences.h"
#include "common.h"

#include <iterator>
#include <string_view>

namespace patella::mods {

namespace {

struct TState {
	std::string_view Icon; // of ConditionWords, "skull" or "guildWar"
	std::string_view Text;
};

constexpr TState States772[] = {
	{"poisoned", "You are poisoned"},
	{"burning", "You are on fire"},
	{"manaShield", "You are protected by a magic shield"},
	{"paralysed", "You are paralysed"},
	{"skull", {}},
	{"fighting", "You may not logout during a fight"},
	{"drunk", "You are drunk"},
	{"electrified", "You are struck by magical energy"},
	{"hasted", "You are hasted"},
	{"drowning", "You are drowning"},
};

// Tibia.exe 8.00 FUN_0042c910
constexpr TState States800[] = {
	{"poisoned", "You are poisoned"},
	{"burning", "You are on fire"},
	{"electrified", "You are struck by magical energy"},
	{"drowning", "You are drowning"},
	{"drunk", "You are drunk"},
	{"manaShield", "You are protected by a magic shield"},
	{"paralysed", "You are paralysed"},
	{"hasted", "You are hasted"},
	{"fighting", "You may not logout during a fight"},
	{"skull", {}},
};

// Tibia.exe 8.60 FUN_00430f50
constexpr TState States860[] = {
	{"burning", "You are burning"},
	{"poisoned", "You are poisoned"},
	{"electrified", "You are electrified"},
	{"freezing", "You are freezing"},
	{"dazzled", "You are dazzled"},
	{"cursed", "You are cursed"},
	{"drowning", "You are drowning"},
	{"drunk", "You are drunk"},
	{"manaShield", "You are protected by a magic shield"},
	{"paralysed", "You are paralysed"},
	{"hasted", "You are hasted"},
	{"strengthened", "You are strengthened"},
	{"fighting", "You may not logout during a fight"}, // not while the next one is on
	{"protectionZoneBlock", "You may not logout or enter a protection zone"},
	{"protectionZone", "You are within a protection zone"},
	{"skull", {}},
	{"guildWar", "You are involved in a guild war"},
	{"bleeding", "You are bleeding"}, // 10.98's bit 15: never set in 8.60
};

struct TSkull {
	int Flag; // of PlayerState().GetSkull()
	TState State;
};
constexpr TSkull Skulls[] = {
	{PK_YELLOW, {"skull-1", "You may be attacked by other players"}},
	{PK_GREEN, {"skull-2", "You are a member of a party"}},
	{PK_WHITE, {"skull-3", "You have attacked an unmarked player"}},
	{PK_RED, {"skull-4", "You have killed too many unmarked players"}},
	{PK_BLACK, {"skull-5", "You have excessively killed unmarked players"}},
	{PK_ORANGE, {"skull-6", "You may suffer revenge from your former victim"}},
};

using TCondition = bool (*)(const TPlayerState &);
constexpr TCondition Conditions[] = {
	// in the order of ConditionWords
	[](const TPlayerState &Its) { return Its.IsPoisoned(); },
	[](const TPlayerState &Its) { return Its.IsBurning(); },
	[](const TPlayerState &Its) { return Its.IsElectrified(); },
	[](const TPlayerState &Its) { return Its.IsDrunk(); },
	[](const TPlayerState &Its) { return Its.IsManaShielded(); },
	[](const TPlayerState &Its) { return Its.IsParalyzed(); },
	[](const TPlayerState &Its) { return Its.IsHasted(); },
	[](const TPlayerState &Its) { return Its.IsInFight(); },
	[](const TPlayerState &Its) { return Its.IsDrowning(); },
	[](const TPlayerState &Its) { return Its.IsFreezing(); },
	[](const TPlayerState &Its) { return Its.IsDazzled(); },
	[](const TPlayerState &Its) { return Its.IsCursed(); },
	[](const TPlayerState &Its) { return Its.IsStrengthened(); },
	[](const TPlayerState &Its) { return Its.IsPZBlocked(); },
	[](const TPlayerState &Its) { return Its.IsInPZ(); },
	[](const TPlayerState &Its) { return Its.IsBleeding(); },
};
static_assert(std::size(Conditions) == WordCount(ConditionWords));

bool IsInGuildWar()
{
	const TCreature *const Player = ::Creatures().GetCreature(::PlayerState().GetID());
	return Player != nullptr && Player->WarEmblem != 0;
}

} // namespace

std::vector<TStateView> PlayerStates()
{
	const int Version = ::Preferences().GetClientVersion();
	const TPlayerState &Player = ::PlayerState();
	std::vector<TStateView> Views;
	const auto Add = [&Views](const TState &Its) { Views.push_back({std::string(Its.Icon), std::string(Its.Text)}); };
	const auto AddAll = [&](const auto &States) {
		for (const TState &Its : States) {
			if (Its.Icon == "skull") {
				for (const TSkull &Skull : Skulls)
					if (Skull.Flag == Player.GetSkull() && (Skull.Flag != PK_BLACK || HasSkins860(Version)) && (Skull.Flag != PK_ORANGE || HasMounts(Version))) Add(Skull.State);
			} else if (Its.Icon == "guildWar") {
				if (IsInGuildWar()) Add(Its);
			} else if (const auto Condition = WordIndex(ConditionWords, Its.Icon); Condition && Conditions[*Condition](Player)) {
				if (Its.Icon != "fighting" || !HasSkins860(Version) || !Player.IsPZBlocked()) Add(Its);
			}
		}
	};
	if (HasSkins860(Version))
		AddAll(States860);
	else if (HasStateWord(Version))
		AddAll(States800);
	else
		AddAll(States772);
	return Views;
}

} // namespace patella::mods

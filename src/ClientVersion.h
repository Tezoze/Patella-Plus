// ClientVersion.h (Patella-Plus, not in the original): the protocol versions the client speaks, chosen in the login
// dialog (Patella.ini's ClientVersion), the folder of each one's Tibia.dat, Tibia.spr and Tibia.pic, and what each
// version has that 7.72 does not. Code branches on these, not on a version number.

#pragma once

#include <array>

namespace patella {

inline constexpr int CLIENT_VERSION_740 = 740;
inline constexpr int CLIENT_VERSION_772 = 772;
inline constexpr int CLIENT_VERSION_800 = 800;
inline constexpr int CLIENT_VERSION_860 = 860;
inline constexpr int CLIENT_VERSION_1098 = 1098;

// Every version, in the login dialog's order; 7.72 is the default.
inline constexpr std::array<int, 5> ClientVersions{CLIENT_VERSION_740, CLIENT_VERSION_772, CLIENT_VERSION_800, CLIENT_VERSION_860, CLIENT_VERSION_1098};

[[nodiscard]] constexpr bool IsClientVersion(int Version)
{
	for (const int Known : ClientVersions)
		if (Version == Known)
			return true;
	return false;
}

// The folder of a version's data files, relative to the client's data folder: data/740, data/772, data/800, data/860,
// data/1098. Without it (or without Tibia.dat in it) the files are the data folder's own, as before.
[[nodiscard]] constexpr const char *GameDataFolder(int Version)
{
	switch (Version) {
	case CLIENT_VERSION_1098:
		return "data/1098";
	case CLIENT_VERSION_860:
		return "data/860";
	case CLIENT_VERSION_800:
		return "data/800";
	case CLIENT_VERSION_740:
		return "data/740";
	default:
		return "data/772";
	}
}

// The version's name as the login dialog shows it.
[[nodiscard]] constexpr const char *ClientVersionName(int Version)
{
	switch (Version) {
	case CLIENT_VERSION_1098:
		return "10.98";
	case CLIENT_VERSION_860:
		return "8.60";
	case CLIENT_VERSION_800:
		return "8.00";
	case CLIENT_VERSION_740:
		return "7.40";
	default:
		return "7.72";
	}
}

// --- Only 7.40 ------------------------------------------------------------------------------------------------------
// 7.40 is 7.72's protocol, for a server with 7.4's rules, shown with the data files of 7.55.

// The version the client names at both logins: 7.40 is a 7.72 client to the server.
[[nodiscard]] constexpr int ProtocolVersion(int Version) { return Version == CLIENT_VERSION_740 ? CLIENT_VERSION_772 : Version; }
// Tibia.dat ends before the server's last object: ObjectTableFileName (BuildConfig.h) says which picture each one has.
[[nodiscard]] constexpr bool HasObjectTable(int Version) { return Version == CLIENT_VERSION_740; }
// The soul points in the inventory and the skills window; 7.4 had none.
[[nodiscard]] constexpr bool HasSoulPoints(int Version) { return Version != CLIENT_VERSION_740; }

// --- Since 8.00 (rea-out/notes/800-*.md) ---------------------------------------------------------------------------

// Outfit addons: a byte after an outfit's colours, the outfit dialog's list with names and addon boxes (0xc8, 0xd3).
[[nodiscard]] constexpr bool HasAddons(int Version) { return Version >= CLIENT_VERSION_800; }
// Stamina in the player's statistics (0xa0) and its bar in the skills window.
[[nodiscard]] constexpr bool HasStamina(int Version) { return Version >= CLIENT_VERSION_800; }
// The lowest level's field is black below everything that isn't a full ground (FULLBANK), not only where it is empty: else
// what was there before shows through (Tibia.exe 8.00 FUN_004dc110, 8.60 FUN_004f1620).
[[nodiscard]] constexpr bool IsBlackBelowPartGround(int Version) { return Version >= CLIENT_VERSION_800; }
// The speaker's level after the name in talk (0xaa), shown in the console.
[[nodiscard]] constexpr bool HasSpeakerLevel(int Version) { return Version >= CLIENT_VERSION_800; }
// The player's states are a word (0xa2), bit 8 drowning.
[[nodiscard]] constexpr bool HasStateWord(int Version) { return Version >= CLIENT_VERSION_800; }
// The date after the writer of a text (0x96).
[[nodiscard]] constexpr bool HasWritingDate(int Version) { return Version >= CLIENT_VERSION_800; }
// The quest log and its quest lines (0xf0, 0xf1), with the Quests button.
[[nodiscard]] constexpr bool HasQuestLog(int Version) { return Version >= CLIENT_VERSION_800; }
// The death packet (0x28) and its "You are dead" dialog.
[[nodiscard]] constexpr bool HasDeathDialog(int Version) { return Version >= CLIENT_VERSION_800; }
// The data byte of an opened container's own object (0x6e).
[[nodiscard]] constexpr bool HasContainerObjectData(int Version) { return Version >= CLIENT_VERSION_800; }
// The login dialog after a login error, the character list after a game error.
[[nodiscard]] constexpr bool ReopensLoginDialogs(int Version) { return Version >= CLIENT_VERSION_800; }
// Hotkeys that use an object.
[[nodiscard]] constexpr bool HasObjectHotkeys(int Version) { return Version >= CLIENT_VERSION_800; }
// The "Set ambient light" option.
[[nodiscard]] constexpr bool HasAmbientLight(int Version) { return Version >= CLIENT_VERSION_800; }
// Liquids numbered as 8.00 does (Objects.cpp's LiquidColor800).
[[nodiscard]] constexpr bool HasNewLiquids(int Version) { return Version >= CLIENT_VERSION_800; }
// One data byte after an object's type however many of CUMULATIVE, LIQUIDPOOL and LIQUIDCONTAINER it has.
[[nodiscard]] constexpr bool HasOneObjectDataByte(int Version) { return Version >= CLIENT_VERSION_800; }
// Tibia.dat refuses an entry of more than 0x4000 sprites.
[[nodiscard]] constexpr bool HasSpriteLimit(int Version) { return Version >= CLIENT_VERSION_800; }
// An object hotkey or rune can be used on a player too.
[[nodiscard]] constexpr bool UsesObjectsOnPlayers(int Version) { return Version >= CLIENT_VERSION_800; }
// The texts, dialog layouts and options that 8.00 changed (the option dialogs, help texts, messages).
[[nodiscard]] constexpr bool UsesInterface800(int Version) { return Version >= CLIENT_VERSION_800; }

// --- Only 8.00 ------------------------------------------------------------------------------------------------------

// Tibia.dat's charges flag at 8, every later flag one higher; charged objects carry a data byte and show their count.
[[nodiscard]] constexpr bool HasChargesFlag(int Version) { return Version == CLIENT_VERSION_800; }

// --- Since 8.60 (rea-out/notes/860-*.md) ---------------------------------------------------------------------------

// An Adler-32 checksum after every packet's length, both ways.
[[nodiscard]] constexpr bool HasChecksum(int Version) { return Version >= CLIENT_VERSION_860; }
// The account is a name (a string of up to 30 characters), not a number.
[[nodiscard]] constexpr bool HasAccountNames(int Version) { return Version >= CLIENT_VERSION_860; }
// The game server speaks first (0x1f: timestamp, random byte), the game login echoes it; the login carries the
// system's information.
[[nodiscard]] constexpr bool HasLoginChallenge(int Version) { return Version >= CLIENT_VERSION_860; }
// The number of gamemaster right bytes (0x0b).
[[nodiscard]] constexpr int GamemasterRights(int Version) { return Version >= CLIENT_VERSION_860 ? 20 : 32; }
// A new creature's guild war emblem, every creature's unpassable byte (0x61, 0x62, 0x92), black skull, shields 5-10.
[[nodiscard]] constexpr bool HasCreatureMarks860(int Version) { return Version >= CLIENT_VERSION_860; }
// A creature that steps on a field goes behind those already there (Tibia.exe 8.60 FUN_004e2d60); 7.72's and 8.00's newest is in front
// (8.00 FUN_004ce0f0). The server counts the same way, so another order would move the wrong creature.
[[nodiscard]] constexpr bool HasCreaturesOldestFirst(int Version) { return Version >= CLIENT_VERSION_860; }
// Info and status messages in the console and the time before each line begin on, and are kept apart from the older versions'.
[[nodiscard]] constexpr bool HasConsoleOptions860(int Version) { return Version >= CLIENT_VERSION_860; }
// The stack position after the field in AddObject (0x6a).
[[nodiscard]] constexpr bool HasAddObjectPosition(int Version) { return Version >= CLIENT_VERSION_860; }
// Capacity a quad in hundredths of an ounce (0xa0).
[[nodiscard]] constexpr bool HasCapacityHundredths(int Version) { return Version >= CLIENT_VERSION_860; }
// The minutes of a full stamina bar.
[[nodiscard]] constexpr int StaminaMinutes(int Version) { return Version >= CLIENT_VERSION_860 ? 2520 : 3360; }
// Attack and follow carry a sequence number, cancel attack (0xa3) the creature.
[[nodiscard]] constexpr bool HasAttackSequence(int Version) { return Version >= CLIENT_VERSION_860; }
// 8.60's talk modes and text message classes, the NPCs channel (0xfffe), its close packet 0x9e.
[[nodiscard]] constexpr bool UsesTalkModes860(int Version) { return Version >= CLIENT_VERSION_860; }
// The console's second tab, "Server Log": it gets the server's and the client's own messages, not "Default".
[[nodiscard]] constexpr bool HasServerLog(int Version) { return Version >= CLIENT_VERSION_860; }
// The NPC trade window (0x79-0x7c both ways).
[[nodiscard]] constexpr bool HasNpcTrade(int Version) { return Version >= CLIENT_VERSION_860; }
// Tutorial hints (0xdc).
[[nodiscard]] constexpr bool HasTutorialHints(int Version) { return Version >= CLIENT_VERSION_860; }
// Automap marks (0xdd).
[[nodiscard]] constexpr bool HasAutomapMarks(int Version) { return Version >= CLIENT_VERSION_860; }
// The "Report Offence" wizard (0xf2 sent) and the answer to a report (0xf2 received).
[[nodiscard]] constexpr bool HasReportOffence(int Version) { return Version == CLIENT_VERSION_860; }
// Shared experience in the party menu (0xa8).
[[nodiscard]] constexpr bool HasSharedExperience(int Version) { return Version >= CLIENT_VERSION_860; }
// Tibia.dat's flag 31, "look through": no data, not the object looked at.
[[nodiscard]] constexpr bool HasLookThroughFlag(int Version) { return Version >= CLIENT_VERSION_860; }
// The refresh field request (0xc9); 8.60 has none.
[[nodiscard]] constexpr bool HasRefreshField(int Version) { return Version < CLIENT_VERSION_860; }
// The original's event help (the hints shown at events); 8.60 has none, its tutorial hints come from the server.
[[nodiscard]] constexpr bool HasEventHelp(int Version) { return Version < CLIENT_VERSION_860; }
// The channel the Tutor help joins.
[[nodiscard]] constexpr int TutorChannel(int Version) { return Version >= CLIENT_VERSION_860 ? 9 : 7; }
// The VIP edit dialog (icon, description, notify at login), kept in the client's settings.
[[nodiscard]] constexpr bool HasVipEdit(int Version) { return Version >= CLIENT_VERSION_860; }
// The experience bar in the skills window.
[[nodiscard]] constexpr bool HasExperienceBar(int Version) { return Version >= CLIENT_VERSION_860; }
// The outfit dialog's arrow buttons.
[[nodiscard]] constexpr bool HasOutfitArrows(int Version) { return Version >= CLIENT_VERSION_860; }
// 8.60's skin table: Tibia.pic's picture 4 with 8.60's new rectangles.
[[nodiscard]] constexpr bool HasSkins860(int Version) { return Version >= CLIENT_VERSION_860; }
// The automap mark types: 8.60's 20 (its Tibia.pic's mark pictures 14-19, the mark dialog's 20 buttons), else 14.
[[nodiscard]] constexpr int AutomapMarkTypes(int Version) { return Version >= CLIENT_VERSION_860 ? 20 : 14; }
// An automap point whose first object is no ground (BANK) is blocked, not only an empty one.
[[nodiscard]] constexpr bool BlocksAutomapWithoutGround(int Version) { return Version >= CLIENT_VERSION_860; }
// Only the first creature of a field can block it, and only when unpassable; another creature does not.
[[nodiscard]] constexpr bool HasPassableCreatures(int Version) { return Version >= CLIENT_VERSION_860; }
// Links in received talk and text messages, in sent talk and in copied text get the characters a link cannot have
// replaced by '?', found by 8.60's link pattern (which the clipboard's link warning uses too); the console's account
// data warning checks the password alone, not the account.
[[nodiscard]] constexpr bool HasLinkMasking(int Version) { return Version >= CLIENT_VERSION_860; }

// --- Since 10.98 (rea-out/notes/1098-wire.md) -----------------------------------------------------------------------

// Tibia.dat's flags of 10.98 (FlagOfByte in Objects.cpp), the time of each animation phase, an outfit's own pictures for
// standing and for walking and the row of its rider; sprite numbers are quads, here and in Tibia.spr.
[[nodiscard]] constexpr bool HasFiles1098(int Version) { return Version >= CLIENT_VERSION_1098; }
// The login server gives a session key for the game login, and the worlds apart from the characters (0x28, 0x64).
[[nodiscard]] constexpr bool HasSessionKey(int Version) { return Version >= CLIENT_VERSION_1098; }
// The game login is answered in two steps: 0x17 and 0x0a, which the client answers with 0x0f, then the server's 0x0f.
[[nodiscard]] constexpr bool HasPendingState(int Version) { return Version >= CLIENT_VERSION_1098; }
// After an object's type a mark byte, then its data byte, then an animation phase if it is animated; a field begins with
// a word of its environment.
[[nodiscard]] constexpr bool HasObjectMarks(int Version) { return Version >= CLIENT_VERSION_1098; }
// Mounts, creature types, speech bubbles, the marks that stay and the helpers (0x61, 0x62, 0x8e, 0x90-0x95).
[[nodiscard]] constexpr bool HasMounts(int Version) { return Version >= CLIENT_VERSION_1098; }
// A creature that is not among a field's first ten objects is named by its ID instead of its place (0x6b, 0x6c, 0x6d).
[[nodiscard]] constexpr bool HasCreaturePlaces(int Version) { return Version >= CLIENT_VERSION_1098; }
// Containers with more objects than they show, their places words (0x6e, 0x70-0x72).
[[nodiscard]] constexpr bool HasContainerPages(int Version) { return Version >= CLIENT_VERSION_1098; }
// 10.98's statistics and skills (0xa0, 0xa1): words, two more numbers of capacity, each skill with its own value.
[[nodiscard]] constexpr bool HasStats1098(int Version) { return Version >= CLIENT_VERSION_1098; }
// The time until a spell and its group can be used again (0xa4, 0xa5), and the bar that shows it.
[[nodiscard]] constexpr bool HasCooldowns(int Version) { return Version >= CLIENT_VERSION_1098; }
// The Store with its coins and its inbox, the Market, the server's own dialogs and the unjustified kills (ServerPackets.cpp).
[[nodiscard]] constexpr bool HasStore(int Version) { return Version >= CLIENT_VERSION_1098; }
// 10.98's numbers of the talk modes and message classes, and the numbers of damage that come with a message (0xb4).
[[nodiscard]] constexpr bool UsesTalkModes1098(int Version) { return Version >= CLIENT_VERSION_1098; }
// The answer to a ping is a packet of its own (0x1e); the client sends its own pings with 0x1d.
[[nodiscard]] constexpr bool HasPingAnswer(int Version) { return Version >= CLIENT_VERSION_1098; }
// Whom the player may attack is a mode of its own (0xa0 sent, 0xa7 received).
[[nodiscard]] constexpr bool HasPvpMode(int Version) { return Version >= CLIENT_VERSION_1098; }
// The packets of 10.98's own windows (0xd2 with icons, store, market, server dialogs): read here, not yet all shown.
[[nodiscard]] constexpr bool HasPackets1098(int Version) { return Version >= CLIENT_VERSION_1098; }

} // namespace patella

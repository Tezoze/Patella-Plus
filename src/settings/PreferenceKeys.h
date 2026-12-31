// PreferenceKeys.h: the options of Tibia.cfg as keys of Patella.ini.
//
// The x64 client keeps every option the original kept in Tibia.cfg (Preferences.cpp) in
// Patella.ini (settings/Settings.h), one `key=value` line each, and writes Tibia.cfg no more. The keys are
// Tibia.cfg's names (ASCII case-insensitive, as every key of Patella.ini), written in this case:
//
//	PreferencesVersion=2                  the file has the options (without it an existing Tibia.cfg is imported);
//	                                      2: the file is UTF-8, 1: Windows-1252 (below)
//	TestServer=no                         yes or no, as every flag below
//	FullscreenMode=640,480,32             width, height, depth; no line while none was chosen (width 0)
//	WindowsMousepointer, LightEffects, TextualEffects, NoStretching
//	CreatureInfo, ConfineFramerate, Engine, ConsoleHeight, LastMotD, AttackMode, ChaseMode
//	Hotkey<N>="text",no                   N 0-35 (Tibia.cfg's numbers: F1 is 0), the text, sent at once (yes/no);
//	                                      a line only for a hotkey with a text
//	WindowedMode=10,10,800,600,no         x, y, width, height, maximized
//	ContentWindow<n>=ID,Size              n 1, 2, ...: the side bar's window sizes, in their order
//	BuddySortmethods=2,1,0
//	BuddyHideOffline, InfoMessages, EventMessages, StatusMessages, TimeStamps, PrivateMessages
//	InfoMessages860, StatusMessages860, TimeStamps860   Patella-Plus: the same options with 8.60 (yes)
//	LevelsInConsole, LevelsInConsole800   Patella-Plus: the level behind a speaker's name, with 8.60 (yes) and with 8.00 (no)
//	OpenDialogs=1,4                       the numbers, in their order (empty: none)
//	OpenChannel=5,7                       the same
//	ClassicControl, AutoChaseOff, SecureMode
//	DragFullStacks                        Patella-Plus, not in Tibia.cfg
//	HeldKeyWalking                        Patella-Plus, not in Tibia.cfg: a held walking key walks on at once (yes)
//	FloatingWindows                       Patella-Plus, not in Tibia.cfg: the client's own windows can leave their column (yes)
//	ActionBar                             Patella-Plus, not in Tibia.cfg: the slots between the map and the console (no)
//	ActionBar2 to ActionBar9              Patella-Plus: more of them: 2 and 3 are there too, 4 to 6 left and 7 to 9 right of the map (no)
//	LeftSidePanel, RightSidePanel         Patella-Plus, not in Tibia.cfg: one more column of windows at that side (no)
//	ActionBarLocked, ActionBarKeys        Patella-Plus: nothing on it can be changed (no); its slots show their keys (yes)
//	HighlightMouse                        Patella-Plus: a frame round what is under the mouse (no)
//	ManaBar                               Patella-Plus: the mana bar below the player's own health bar on the map (no)
//	HealthCircle                          Patella-Plus: the health as an arc left of the player on the map (no)
//	ManaCircle                            Patella-Plus: the mana as an arc right of the player on the map (no)
//	ClassicClient                         Patella-Plus: the original's options windows, and nothing that Patella-Plus has added (no)
//	ShowFramerate, ShowPing, VSync        Patella-Plus (no)
//	ServerPing                            Patella-Plus: ShowPing asks the server too, which must know OTClient's ping (no)
//	Antialiasing                          Patella-Plus, not in Tibia.cfg: stretched pictures are smoothed
//	WasdWalking                           Patella-Plus, not in Tibia.cfg: W, A, S and D walk, Enter opens the console's line
//	RememberLogin                         Patella-Plus, not in Tibia.cfg: the login window fills in the account
//	RememberPassword                      Patella-Plus: and the password, which the system's password store has (src/LoginPasswords.h)
//	ForgetPasswords=yes                   Patella-Plus: the store has not yet forgotten the passwords; else no line
//	LoginAccount=123456                   Patella-Plus: the account number, a line only with RememberLogin
//	LoginAccountName="text"               Patella-Plus: 8.60's account name, a line only with RememberLogin and a name
//	LoginNamePassword="text"              Patella-Plus: 8.60's password as typed, from a client before the password store. Read, and
//	                                      kept only until the store has it
//	LoginPassword="text"                  Patella-Plus: the same for the account number
//	WalkFrameTime=0                       Patella-Plus, not in Tibia.cfg: the shortest time a walking frame is shown, in
//	                                      ms, 0 to 1000 (0: the original); no control sets it, the user writes it
//	Buddy<n>=CharacterID,Icon,"description",notify   n 1, 2, ...
//	White="name","name"                   the permanent entries of the buddy (white) list
//	Ignore="name"                         the permanent entries of the ignore list
//	KnownHints=1,2,3
//	KnownTutorialHints=1,2,3              Patella-Plus: 8.60's tutorial hints the server has sent
//	ShowNewHints, LevelBar, MagLevelBar
//	CooldownBar, OfflineTrainingBar       Patella-Plus: 10.98's (yes)
//	SkillBars=0,1,2,3,4,5,6               the skills whose bars are shown
//	SortOrderBuy=0, SortOrderSell=2       Patella-Plus: 8.60's NPC trade window's sort orders, 0-2
//	BuyWithBackpacks, IgnoreCapacity, SellEquipped   Patella-Plus: its other options
//	Mods="id permission","id"             Patella-Plus: the mods that are on, each with what the player lets it do; no line
//	                                      while there never was one
//	ModDeveloper=no                       Patella-Plus: a mod whose files change starts again by itself
//	Skin="dark-skin"                      Patella-Plus: the folder in skins/ with the client's look; no line while there never was one
//
// A value is a list of fields separated by ',' (spaces and tabs around them dropped): a number (decimal,
// 32 bits, optionally '-'), yes or no, or a text in double quotes. In a text `\\` is a backslash, `\"` a quote,
// `\n`, `\r` and `\t` line feed, carriage return and tab, `\xHH` the byte HH (two hex digits); the writer
// writes every other byte below 0x20 and 0x7f as `\xHH`, and so the five bytes Windows-1252 leaves undefined (0x81,
// 0x8d, 0x8f, 0x90, 0x9d: the C1 controls of their value, types/Cp1252.h). `\xHH` is always the client's byte HH.
//
// The encoding: the client's texts are Windows-1252, the file is UTF-8. Every other character of a text is written as
// the UTF-8 of its Windows-1252 byte, and read back as the byte of its character: '?' for a character Windows-1252
// does not have (typed in an editor) and for each ill-formed part of the UTF-8 (Utf8ToCp1252). A file of
// PreferencesVersion 1 has the bytes from 0x80 on as they are; ReadPreferences reads it so (TEncoding::Cp1252,
// Settings.h EncodingOf), and WritePreferences converts the whole file to UTF-8 first (its comments and other keys
// too) and writes it as version 2: a version-1 file is converted once, at the next save, its options unchanged by
// value.
//
// The reading mirrors the original's Tibia.cfg reader (Preferences.cpp ReadTibiaCfg), so the options after a restart
// are the original's: ChaseMode 2 reads as 0, a repeated OpenDialogs number once, a hotkey's line breaks as spaces (a
// final one: sent at once), its text cut to 255 bytes. Unlike the original's reader, a line it cannot read leaves
// that option as it was (the client passes the defaults) and is reported, instead of resetting every option. Keys it
// does not know are not its own (Device, LogLevel, ...): left alone, as the comments.
//
// Mods is not the client's text: its entries are the file's UTF-8, so one the client does not understand (an unknown mod
// or permission, characters Windows-1252 does not have) is written back as it was. The line changes only with the list: one
// that cannot be read counts as no mods and stays until the player switches a mod on.
//
// No platform header.

#pragma once

#include "settings/Settings.h"

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The fight modes of the combat controls: "AttackMode" and "ChaseMode" in the configuration, and the first two bytes
// that SendFightModes sends (Communication.cpp). The names are ours, from the buttons of the
// inventory (offensive, balanced, defensive; stand, chase). They are here, below Preferences.h, because the reader of the configuration names them as well.
enum : int { // NOLINT(cppcoreguidelines-use-enum-class): int constants, enumerators for the reason in GUI.h
	ATTACK_OFFENSIVE = 1,
	ATTACK_BALANCED = 2, // the default
	ATTACK_DEFENSIVE = 3,
};
enum : int {         // NOLINT(cppcoreguidelines-use-enum-class): int constants, enumerators for the reason in GUI.h
	CHASE_STAND = 0, // the default; PrepareMovement's with AutoChaseOff, when the player walks while attacking
	CHASE_ON = 1,    // chase the opponent
	// No button sets it and the client never sends it. A configuration that holds it is read as CHASE_STAND, as the
	// original's reader read it; the code does not show what the mode was.
	CHASE_OBSOLETE = 2,
};

namespace patella::settings {

// Preferences.h's HOTKEYS and SKILLS (Preferences.cpp checks that they are the same).
inline constexpr int PreferenceHotkeys = 36;
inline constexpr int PreferenceSkills = 7;
// The longest hotkey text (Preferences.h HOTKEY_LENGTH - 1).
inline constexpr std::size_t PreferenceHotkeyLength = 255;
// Patella-Plus: the longest value of Mods in the file, over a thousand mods: far below Settings.h's MaxFileSize, above
// which none of the options could be read.
inline constexpr std::size_t MaxModsLength = std::size_t{64} * 1024;

inline constexpr const char *PreferencesVersionKey = VersionKey;
inline constexpr int PreferencesVersion = 2;

struct TContentWindowValue {
	int ID = 0;
	int Size = 0;
	bool operator==(const TContentWindowValue &) const = default;
};

struct TBuddyValue {
	int CharacterID = 0;
	int Icon = 0;
	std::string Description;
	bool Notify = false;
	bool operator==(const TBuddyValue &) const = default;
};

// The options as Tibia.cfg's writer writes them (Preferences.cpp TPreferences::GetValues fills it, after which
// TPreferences::SetValues gives the client the options the original's reader would give it).
struct TPreferenceValues {
	bool TestServer = false;
	std::optional<std::array<int, 3>> FullscreenMode; // width, height, depth
	bool WindowsMousepointer = true;
	bool LightEffects = true;
	bool TextualEffects = true;
	int CreatureInfo = 2; // 0 nothing, 1 bars, 2 names and bars, 3 names (Patella-Plus)
	bool NoStretching = false;
	int ConfineFramerate = 0;
	int Engine = -1;
	std::array<std::string, PreferenceHotkeys> Hotkeys;
	std::array<bool, PreferenceHotkeys> HotkeyAutoSend{};
	// Patella-Plus: 8.00's object hotkeys, HotkeyObject<N>=type,data,mode (mode 0 crosshairs, 1 target, 2 yourself).
	std::array<std::array<int, 3>, PreferenceHotkeys> HotkeyObjects{};
	std::array<int, 4> WindowedMode{0, 0, 600, 400}; // x, y, width, height
	bool WindowedMaximized = false;
	int ConsoleHeight = 0;
	std::vector<TContentWindowValue> ContentWindows;
	std::array<int, 3> BuddySortmethods{2, 1, 0};
	bool BuddyHideOffline = false;
	std::vector<int> OpenDialogs;
	int LastMotD = 0;
	bool InfoMessages = false;
	bool EventMessages = true;
	bool StatusMessages = false;
	bool TimeStamps = false;
	bool InfoMessages860 = true; // Patella-Plus: the same three with 8.60, whose original begins with them on
	bool StatusMessages860 = true;
	bool TimeStamps860 = true;
	bool PrivateMessages = true;
	std::vector<int> OpenChannels;
	bool ClassicControl = false;
	bool AutoChaseOff = true;
	bool DragFullStacks = false;
	bool HeldKeyWalking = true;
	bool FloatingWindows = true;
	bool ActionBar = false;
	std::array<bool, 8> MoreActionBars{}; // ActionBar2 to ActionBar9
	bool LeftSidePanel = false;
	bool RightSidePanel = false;
	bool ActionBarLocked = false;
	bool ActionBarKeys = true;
	bool HighlightMouse = false;
	bool ManaBar = false;
	bool HealthCircle = false;
	bool ManaCircle = false;
	bool ClassicClient = false;
	bool ShowFramerate = false;
	bool ShowPing = false;
	bool ServerPing = false;
	bool VSync = false;
	bool Antialiasing = false;
	bool WasdWalking = false;
	bool RememberLogin = false;
	int LoginAccount = 0;          // with RememberLogin
	std::string LoginAccountName;  // with RememberLogin, 8.60's account
	bool RememberPassword = false; // with RememberLogin
	bool ForgetPasswords = false;
	std::string LoginNamePassword; // 8.60's password that an earlier client left in the file
	std::string LoginPassword;     // the account number's
	int WalkFrameTime = 0;
	int ClientVersion = 772; // Patella-Plus: ClientVersion.h's
	int AttackMode = ATTACK_BALANCED;
	int ChaseMode = CHASE_STAND;
	bool SecureMode = true;
	std::vector<TBuddyValue> Buddies;
	std::vector<std::string> White;
	std::vector<std::string> Ignore;
	std::vector<int> KnownHints;
	std::vector<int> KnownTutorialHints; // Patella-Plus: 8.60's
	bool ShowNewHints = true;
	bool LevelBar = true;
	bool MagLevelBar = true;
	bool StaminaBar = true;          // Patella-Plus: 8.00
	bool ExperienceBar = true;       // Patella-Plus: 8.60
	bool CooldownBar = true;         // Patella-Plus: 10.98
	bool OfflineTrainingBar = true;  // Patella-Plus: 10.98
	bool LevelsInConsole = true;     // Patella-Plus: 8.60's
	bool LevelsInConsole800 = false; // Patella-Plus: 8.00's, whose original begins with it off
	int AmbientLight = 32;           // Patella-Plus: 8.00, 0-128
	// Patella-Plus: 8.60's NPC trade window; the sort orders 0-2.
	int SortOrderBuy = 0;
	int SortOrderSell = 2;
	bool BuyWithBackpacks = false;
	bool IgnoreCapacity = false;
	bool SellEquipped = false;
	std::array<bool, PreferenceSkills> SkillBars{true, true, true, true, true, true, true};
	std::vector<std::string> Mods; // Patella-Plus: "id permission permission" each, in UTF-8
	bool ModDeveloper = false;     // Patella-Plus
	std::string Skin;              // Patella-Plus: an id

	bool operator==(const TPreferenceValues &) const = default;
};

// Patella-Plus, not in Tibia.cfg: where the client logs in, instead of BuildConfig.h's login servers and test server.
// Nothing writes the keys: the user adds them, and each works without the other.
//
//	ServerAddress=127.0.0.1               an IP address or a host name
//	ServerPort=7171                       1 to 65535
//	RsaModulus=1091...1413                the server's RSA modulus, 306 to 309 decimal digits
//
// BuildConfig.h's ServerAddressOverride, ServerPortOverride and RsaModulusOverride win over them (Network.cpp
// ApplyServerOverride, Preferences.cpp GetRsaModulus).
struct TServerValues {
	std::string Address;    // empty: no key
	int Port = 0;           // 0: no key
	std::string RsaModulus; // empty: no key
};

// Reads the three keys of File into Values; the problems, one line per value it could not use (that value stays as it was).
std::vector<std::string> ReadServerValues(const TSettingsFile &File, TServerValues &Values);

// Writes ServerAddress and ServerPort of Values into File, or removes the key of an empty address or a port of 0;
// RsaModulus stays as the file has it (Patella-Plus: the login dialog's server).
void WriteServerValues(TSettingsFile &File, const TServerValues &Values);

// The file has the options (PreferencesVersionKey).
[[nodiscard]] bool HasPreferences(const TSettingsFile &File);

// Writes every option into File, as version 2 (UTF-8): a file of version 1 is converted to UTF-8 first, every line
// (ConvertToUtf8). The keys it has are set where they are, the others appended; the Hotkey<N>, ContentWindow<n> and
// Buddy<n> lines of entries that are gone are removed, and so is FullscreenMode while none is chosen. Other keys and
// lines stay.
void WritePreferences(TSettingsFile &File, const TPreferenceValues &Values);

// Patella-Plus: writes into File, as it is now, what differs between Known, the file as this client last read or wrote it, and the
// values; Known is so written then. What another client or the player has changed in the file since stays. A list with a line
// for each entry (ContentWindow<n>, Buddy<n>) is written whole. A File without the options, or of version 1, gets everything.
void UpdatePreferences(TSettingsFile &File, TSettingsFile &Known, const TPreferenceValues &Values, const TServerValues &Server);

// Reads the options of File into Values, the texts in File's encoding (EncodingOf); an option without a line keeps
// its value. Returns the problems: a line per value it could not read (that option kept as well), and one for a
// PreferencesVersion other than 1 or 2 (read as 2).
std::vector<std::string> ReadPreferences(const TSettingsFile &File, TPreferenceValues &Values);

// A file of version 1 (Windows-1252) as UTF-8: every line's text converted (a byte order mark kept as it is); a file
// in UTF-8 is left as it is. Its PreferencesVersion stays: WritePreferences sets it.
void ConvertToUtf8(TSettingsFile &File);

// Patella-Plus: the value of Mods for a list; nothing for one that could not be read back: longer than
// MaxModsLength, or with a NUL.
[[nodiscard]] std::optional<std::string> ModsValue(const std::vector<std::string> &Mods);

// A text (the client's Windows-1252) as a quoted field in Encoding, and the fields of a value in Encoding (nothing
// when it is not a list of fields), their texts the client's Windows-1252.
std::string QuoteText(std::string_view Text, TEncoding Encoding = TEncoding::Utf8);

struct TField {
	enum class TKind { Number,
		Flag,
		Text } Kind = TKind::Number;
	int Number = 0;
	bool Flag = false;
	std::string Text;
};
std::optional<std::vector<TField>> ParseFields(std::string_view Value, TEncoding Encoding = TEncoding::Utf8);

} // namespace patella::settings

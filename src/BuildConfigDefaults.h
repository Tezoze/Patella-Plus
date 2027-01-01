// BuildConfigDefaults.h: the values someone fixes when building the client for their own server. BuildConfig.h includes
// this file and checks every value at compile time; include BuildConfig.h, not this.
//
// To build for your own server, copy this file somewhere outside the repository, change the values in the copy and
// configure with -DPATELLA_BUILD_CONFIG=<your copy>: your file replaces this one, so pulling updates never conflicts with
// your values, and it goes through the same checks. The login servers and the test server are 127.0.0.1, port 7171
// (Patella-Plus); the other values are the original's, byte for byte. README.md, "Building for your own server".
//
// Every value must be ASCII. A bad value fails the compile with a message that says what is wrong. Nothing here is read
// from Patella.ini or the environment, but Patella.ini's ServerAddress, ServerPort and RsaModulus replace those values
// unless the overrides below are set. The values end up as plain text in the program: they are not a secret.
//
// The texts players read (the ones naming the game, the hints, the help) are in BuildTextsDefaults.h, the same way.

#pragma once

#include "BuildConfigTypes.h"

#include <array>
#include <optional>

namespace patella::buildconfig {

// The login servers: always four entries (if you have fewer, repeat one), each at most 99 characters without spaces.
inline constexpr std::array<const char *, 4> LoginServers = {"127.0.0.1", "127.0.0.1", "127.0.0.1", "127.0.0.1"};

// Their port, 1 to 65535.
inline constexpr int LoginPort = 7171;

// The RSA modulus of the login, in decimal digits: the public half of your server's 1024-bit key (306 to 309 digits).
// Patella-Plus: the key that Open Tibia servers use. The original client's is CipSoft's, for which no server has the other half.
inline constexpr const char *RsaModulus = "109120132967399429278860960508995541528237502902798129123468757937266291492576446330739696001110603907230888610072655818825358503429057592827629436413108566029093628212635953836686562675849720620786279431090218017681061521755056710823876476444260558147179707119674283982419152118103759076030616683978566631413";

// The test server (Network Options' "Test Server Login"): its name and port.
inline constexpr const char *TestServerHost = "127.0.0.1";
inline constexpr int TestServerPort = 7171;

// Patella-Plus: the one server every login goes to, the test server's included, whatever Patella.ini's ServerAddress and
// ServerPort say. An empty address or a port of 0 leaves that value to Patella.ini, and without its key to the values above.
inline constexpr const char *ServerAddressOverride = "";
inline constexpr int ServerPortOverride = 0;

// Patella-Plus: the RSA modulus every login uses, whatever Patella.ini's RsaModulus says. Empty leaves it to Patella.ini,
// and without its key to RsaModulus above.
inline constexpr const char *RsaModulusOverride = "";

// Where the buttons that open a web page go. Each must start with http:// or https:// (ASCII case-insensitive), have
// something after that, and hold no space or control character: a program path or a file: address would be started by a
// button (SDL_OpenURL is ShellExecute's default verb on Windows).
inline constexpr const char *LinkWebsite = "http://www.tibia.com/";                                           // Info's button
inline constexpr const char *LinkManual = "http://www.tibia.com/guide/?subtopic=manual";                      // Help
inline constexpr const char *LinkFAQ = "http://www.tibia.com/guide/?subtopic=faq";                            // Help
inline constexpr const char *LinkOptionsHelp = "http://www.tibia.com/guide/?subtopic=manual&section=options"; // General Options
// Graphics Options and Advanced Graphics
inline constexpr const char *LinkGraphicsHelp = "http://www.tibia.com/guide/?subtopic=manual&section=options#graphicsoptions";
inline constexpr const char *LinkConsoleHelp = "http://www.tibia.com/guide/?subtopic=manual&section=options#consoleoptions"; // Console Options
inline constexpr const char *LinkNetworkHelp = "http://www.tibia.com/guide/?subtopic=manual&section=options#networkoptions"; // Network Options
inline constexpr const char *LinkAccount = "http://www.tibia.com/home/?subtopic=account";                                    // the title screen's Access Account
inline constexpr const char *LinkSignup = "http://www.tibia.com/home/?subtopic=signup";                                      // Login's Create Account

// The caption of Info's website button: at most 49 characters. The button is 86 pixels wide and its text is not clipped,
// so keep it to about 17 characters or it runs over the text beside it.
inline constexpr const char *WebsiteCaption = "www.tibia.com";

// The site the connection errors and the first hint name, and the address the error text gives for bug reports.
inline constexpr const char *SiteName = "www.tibia.com";
inline constexpr const char *BugReportAddress = "cip@tibia.com";

// --- Names ---------------------------------------------------------------------------------------------------------

// The program's name: the executable (<ClientName>.exe on Windows, <ClientName> on Linux), its version information and
// the name the client gives Vulkan. 1 to 31 letters, digits, '-' or '_'.
// cmake/BuildConfig.cmake reads this line from the file: keep it on one line, in this form.
inline constexpr const char *ClientName = "Patella";

// The window's title, and its class name on Windows. The start counts the windows with either and refuses a second
// client (except with "gamemaster"), so a client of another name runs beside this one. 1 to 29 printable ASCII
// characters each (the original's "Tibia" has three spaces after it).
inline constexpr const char *WindowTitle = "Patella";
inline constexpr const char *WindowClassName = "PatellaClient";

// The settings file, and on Linux the folder in ~/.config (or $XDG_CONFIG_HOME) that holds it when the data folder
// cannot, and the start's lock file on Linux ($XDG_RUNTIME_DIR or /tmp, <SettingsFolderName>-client-<uid>.lock), which
// keeps a second client of this name from starting there.
inline constexpr const char *SettingsFileName = "Patella.ini";
inline constexpr const char *SettingsFolderName = "patella";

// The data files the client reads: the objects, the sprites and the pictures. Their contents' formats stay 7.72's.
inline constexpr const char *DataFileName = "Tibia.dat";
inline constexpr const char *SpriteFileName = "Tibia.spr";
inline constexpr const char *PictureFileName = "Tibia.pic";
// Patella-Plus: beside them in data/740, a server's own objects instead of the client's table (TObjectTypes::LoadTable); not needed.
inline constexpr const char *ObjectTableFileName = "Objects.tbl";

// The original's options file, read once when the settings file has no options (it is never written). Empty: none is read.
inline constexpr const char *ImportFileName = "Tibia.cfg";

// The file names above: 1 to 63 letters, digits, '.', '-' or '_', not starting with '.'.

// --- Options -------------------------------------------------------------------------------------------------------
//
// Each option of Patella.ini is either optional (the player sets it in the dialog, the menu or the button named
// beside it, starting from the value in brackets) or a value you force: the client then always uses your value,
// whatever Patella.ini says (it is written back there), and the option's check box or menu entry is gone, the rows
// below it moving up. Lights that are always on and cannot be turned off, for example:
//	inline constexpr std::optional<bool> OptionLightEffects = true;
// The value is enforced where the client reads it, not only in its dialog. It is plain data in the program and on the
// player's computer: anything that would give a player an advantage must be checked by the server as well.

// General Options.
inline constexpr std::optional<bool> OptionClassicControl = optional; // (false)
inline constexpr std::optional<bool> OptionAutoChaseOff = optional;   // (true)
inline constexpr std::optional<bool> OptionShowNewHints = optional;   // (true) "Show Hints"
inline constexpr std::optional<int> OptionCreatureInfo = optional;    // (2) names and bars of creatures: 2 both, 3 names, 0 neither; forced, their key does nothing
inline constexpr std::optional<bool> OptionTextualEffects = optional; // (true)
inline constexpr std::optional<bool> OptionDragFullStacks = optional; // (false) Patella-Plus
// Patella-Plus: a held walking key walks on as soon as a step is over; off, only the keyboard's repeat walks on.
inline constexpr std::optional<bool> OptionHeldKeyWalking = optional; // (true)
// Patella-Plus: the player can pull the client's own windows (bags, Battle, Skills, ...) out of their column, so that they float
// over the map; off, they stay in it as in the original. Mods' windows can float in either case.
inline constexpr std::optional<bool> OptionFloatingWindows = optional; // (true)
// Patella-Plus: a row of slots for items and texts between the map and the console, and one more column for windows at the left, and
// at the right beside the first one.
inline constexpr std::optional<bool> OptionActionBar = optional;      // (false)
inline constexpr std::optional<bool> OptionLeftSidePanel = optional;  // (false)
inline constexpr std::optional<bool> OptionRightSidePanel = optional; // (false)
// Patella-Plus: the other eight action bars: the second and third below the map, then three left of it and three right of it.
inline constexpr std::array<std::optional<bool>, 8> OptionMoreActionBars{}; // (all false)
inline constexpr std::optional<bool> OptionActionBarLocked = optional;      // (false) nothing can be put on it, moved or taken away
inline constexpr std::optional<bool> OptionActionBarKeys = optional;        // (true) its slots show their keys
inline constexpr std::optional<bool> OptionHighlightMouse = optional;       // (false) Patella-Plus: a frame round what is under the mouse
inline constexpr std::optional<bool> OptionManaBar = optional;              // (false) Patella-Plus: the mana bar below the player's own health bar on the map
inline constexpr std::optional<bool> OptionHealthCircle = optional;         // (false) Patella-Plus: the health as an arc left of the player on the map
inline constexpr std::optional<bool> OptionManaCircle = optional;           // (false) Patella-Plus: the mana as an arc right of the player on the map
// Patella-Plus: the original's options windows, and none of what Patella-Plus has added to the game: no action bar, side panels, floating
// windows, full stacks, held or WASD walking, anti-aliasing, mods or skins, nor the options that came with the new window. The player's
// values for them stay. What you force elsewhere in this file holds here too. Forced, there is no switch and no way back.
inline constexpr std::optional<bool> OptionClassicClient = optional; // (false)
// Advanced Graphics.
inline constexpr std::optional<bool> OptionShowFramerate = optional; // (false) Patella-Plus
inline constexpr std::optional<bool> OptionShowPing = optional;      // (false) Patella-Plus: how long the way to the server and back takes
// Patella-Plus: the ping asks the game server too, with OTClient's message (0x1d, answered with 0x1e). Only for servers that know it, as
// TFS does; another may end the connection.
inline constexpr std::optional<bool> OptionServerPing = optional;          // (false)
inline constexpr std::optional<bool> OptionVSync = optional;               // (false) Patella-Plus
inline constexpr std::optional<bool> OptionLightEffects = optional;        // (true) off: the original's dithered darkness
inline constexpr std::optional<int> OptionNoStretching = optional;         // (chosen at the first start) 1 don't stretch the map, 0 stretch it
inline constexpr std::optional<bool> OptionWindowsMousepointer = optional; // (true)
inline constexpr std::optional<bool> OptionAntialiasing = optional;        // (false) Patella-Plus
// Console Options.
inline constexpr std::optional<bool> OptionInfoMessages = optional;    // (false; true with 8.60)
inline constexpr std::optional<bool> OptionEventMessages = optional;   // (true)
inline constexpr std::optional<bool> OptionStatusMessages = optional;  // (false; true with 8.60)
inline constexpr std::optional<bool> OptionTimeStamps = optional;      // (false; true with 8.60)
inline constexpr std::optional<bool> OptionPrivateMessages = optional; // (true)
// Network Options.
inline constexpr std::optional<bool> OptionTestServerLogin = optional; // (false)
// The login window's "Remember account" (Patella-Plus). Forced false also forgets a saved account and password.
inline constexpr std::optional<bool> OptionRememberLogin = optional; // (false)
// The login window's "Remember password" (Patella-Plus), only with the account; the system's password store has it. Forced false
// also forgets the saved passwords.
inline constexpr std::optional<bool> OptionRememberPassword = optional; // (false)
// The console's WASD check box (Patella-Plus). Forced true: Enter still opens the line for one message. Forced false:
// Enter never switches to walking.
inline constexpr std::optional<bool> OptionWasdWalking = optional; // (false)
// The combat controls: 1 offensive, 2 balanced, 3 defensive; 0 stand, 1 chase; the secure mode. Their buttons stay (the
// window has no room without them), and a click on a forced one changes nothing.
inline constexpr std::optional<int> OptionAttackMode = optional;  // (2)
inline constexpr std::optional<int> OptionChaseMode = optional;   // (0)
inline constexpr std::optional<bool> OptionSecureMode = optional; // (true)
// The skills window's menu: the level's and the magic level's bars, and the skills' (fist, club, sword, axe, distance,
// shielding, fishing), for example std::array{true, true, true, true, true, true, false}.
inline constexpr std::optional<bool> OptionLevelBar = optional;                 // (true)
inline constexpr std::optional<bool> OptionMagLevelBar = optional;              // (true)
inline constexpr std::optional<std::array<bool, 7>> OptionSkillBars = optional; // (all true)
inline constexpr std::optional<bool> OptionStaminaBar = optional;               // (true) Patella-Plus: 8.00's stamina bar
inline constexpr std::optional<bool> OptionExperienceBar = optional;            // (true) Patella-Plus: 8.60's experience bar
inline constexpr std::optional<bool> OptionCooldownBar = optional;              // (true) Patella-Plus: 10.98's bar of cooldowns above the console
inline constexpr std::optional<bool> OptionOfflineTrainingBar = optional;       // (true) Patella-Plus: 10.98's bar of offline training
inline constexpr std::optional<bool> OptionLevelsInConsole = optional;          // (true; false with 8.00) Patella-Plus: 8.00's speaker levels
inline constexpr std::optional<int> OptionAmbientLight = optional;              // (32) Patella-Plus: 8.00's ambient light, 0-128
// The VIP list's menu: "Hide offline VIPs".
inline constexpr std::optional<bool> OptionBuddyHideOffline = optional; // (false)
// Patella-Plus: the menu of 8.60's NPC trade window: the sort orders to buy (0 name, 1 price, 2 weight) and to sell
// (0 name, 1 price, 2 amount), "Buy with backpacks", "Ignore capacity", "Sell equipped".
inline constexpr std::optional<int> OptionSortOrderBuy = optional;      // (0)
inline constexpr std::optional<int> OptionSortOrderSell = optional;     // (2)
inline constexpr std::optional<bool> OptionBuyWithBackpacks = optional; // (false)
inline constexpr std::optional<bool> OptionIgnoreCapacity = optional;   // (false)
inline constexpr std::optional<bool> OptionSellEquipped = optional;     // (false)
// Only in Patella.ini, no control (Patella-Plus): WalkFrameTime, the shortest time in milliseconds a walking creature
// shows each frame of its walk, 0 to 1000. 0 is the original: a step changes the frame every 8 pixels, however fast, so a
// very fast creature's legs flicker. With a value, a creature whose frames would change sooner changes them every
// WalkFrameTime instead; a slower one looks as before. 60 calms the fastest walkers down a little.
inline constexpr std::optional<int> OptionWalkFrameTime = optional; // (0)
// The login dialog's client version (Patella-Plus): 740, 772, 800, 860 or 1098, the protocol spoken and the data files read
// (data/740, data/772, data/800, data/860, data/1098). Forced, the dialog has no version button.
inline constexpr std::optional<int> OptionClientVersion = optional; // (772)
// Mods (Patella-Plus): small programs in the folder mods beside Patella.ini, which the player switches on one by one on the
// Mods page. Forced false, the client has no mods and no such page. true is the same as optional: the player can always
// leave every mod off, and there is no key for it in Patella.ini.
inline constexpr std::optional<bool> OptionMods = optional;
// The client's own modules, which make its windows (Patella-Plus), in the folder modules beside Patella.ini, where the
// player may change them and add more; they are always on. Forced false, the client runs the copies in its executable and never touches the
// folder; so does --own-modules on the command line, for once. true is the same as optional: there is no key for it in
// Patella.ini.
inline constexpr std::optional<bool> OptionModules = optional;
// Skins (Patella-Plus): other looks of the client, in the folder skins beside Patella.ini, of which the player chooses one on
// the options' page "Skins"; --own-modules on the command line starts without it, for once. Forced false, the client has no
// skins and no such page. true is the same as optional: the player can always keep the client's own look.
inline constexpr std::optional<bool> OptionSkins = optional;
// The Mods page's "Developer mode" (Patella-Plus), for people who write mods: a mod starts again by itself when one of its
// files changes.
inline constexpr std::optional<bool> OptionModDeveloper = optional; // (false)

} // namespace patella::buildconfig

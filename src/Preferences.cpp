// Preferences.cpp: the options. Patella.ini is the client's only settings file: TPreferences::Init, SavePreferences and
// TPreferences::Exit read and write it (settings/PreferenceKeys.h). ReadTibiaCfg, the original's loader, imports an
// existing Tibia.cfg once; the client never writes Tibia.cfg.
//
// The data and the functions are TPreferences' (Preferences.h), which TClient owns. Talk's lists (White, Ignore) are
// reached through TTalkLists, so this file does not include Talk.h.

#include "Preferences.h"
#include "BuildConfig.h"
#include "ClientVersion.h"
#include "Help.h" // Patella-Plus: TUTORIALHINTS
#include "ObjectTable.h"
#include "Script.h"
#include "Utils.h"
#include "types/IndexedVector.h"
#include "common.h"
#include "types/FixedString.h"
#include "log/Log.h"
#include "settings/PreferenceKeys.h"
#include "settings/Settings.h"
#include "types/Cp1252.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <filesystem>
#include <system_error>
#include <utility>
#include <vector>

// cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory off for the file: the original's malloc'd entries and
// texts, freed by their lists; the original's raw owners: the window tree owns its children, the message queue its
// blocks, the lists their entries
// NOLINTBEGIN(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory)


// Patella.ini's keys have the same numbers of hotkeys and skills.
static_assert(HOTKEYS == patella::settings::PreferenceHotkeys && SKILLS == patella::settings::PreferenceSkills
		&& HOTKEY_LENGTH - 1 == patella::settings::PreferenceHotkeyLength,
	"Preferences.h and settings/PreferenceKeys.h");

namespace patella {

bool TPreferences::GetTestServerLogin() const
{
	return patella::buildconfig::Enforce(patella::buildconfig::OptionTestServerLogin, TestServerLogin);
}

void TPreferences::SetTestServerLogin(bool Value)
{
	TestServerLogin = Value;
}

void TPreferences::SetViewMode(int Value)
{
	ViewMode = Value;
}

void TPreferences::SetFullscreenMode(const TFullscreenMode *Mode)
{
	FullscreenMode = *Mode;
}

void TPreferences::SetWindowsMousepointer(bool Value)
{
	WindowsMousepointer = Value;
}

void TPreferences::SetLightEffects(bool Value)
{
	LightEffects = Value;
}

void TPreferences::SetTextualEffects(bool Value)
{
	TextualEffects = Value;
}

void TPreferences::SetCreatureInfo(int Value)
{
	CreatureInfo = Value;
}

void TPreferences::SetNoStretching(bool Value)
{
	NoStretching = Value ? 1 : 0;
}

// Only takes effect while the option has never been set.
void TPreferences::SetDefaultNoStretching(bool Value)
{
	if (NoStretching == 2)
		NoStretching = Value ? 1 : 0;
}

void TPreferences::SetConfineFramerate(int Value)
{
	ConfineFramerate = Value;
}

void TPreferences::SetEngine(int Value)
{
	Engine = Value;
}

int TPreferences::GetViewMode() const
{
	return ViewMode;
}

TFullscreenMode *TPreferences::GetFullscreenMode()
{
	return &FullscreenMode;
}

bool TPreferences::GetWindowsMousepointer() const
{
	return patella::buildconfig::Enforce(patella::buildconfig::OptionWindowsMousepointer, WindowsMousepointer);
}

bool TPreferences::GetLightEffects() const
{
	return patella::buildconfig::Enforce(patella::buildconfig::OptionLightEffects, LightEffects);
}

bool TPreferences::GetTextualEffects() const
{
	return patella::buildconfig::Enforce(patella::buildconfig::OptionTextualEffects, TextualEffects);
}

int TPreferences::GetCreatureInfo() const
{
	const int Info = patella::buildconfig::Enforce(patella::buildconfig::OptionCreatureInfo, CreatureInfo);
	return Info == 3 && !patella::buildconfig::IsForced(patella::buildconfig::OptionCreatureInfo) && GetClassicClient() ? 2 : Info;
}

// "Not set yet" (2) reads as false.
bool TPreferences::GetNoStretching() const
{
	return patella::buildconfig::Enforce(patella::buildconfig::OptionNoStretching, NoStretching) == 1;
}

int TPreferences::GetConfineFramerate() const
{
	return ConfineFramerate;
}

int TPreferences::GetEngine() const
{
	return Engine;
}

void TPreferences::SetWindowedMode(int x, int y, int Width, int Height, bool Maximized)
{
	WindowedX = x;
	WindowedY = y;
	WindowedWidth = Width;
	WindowedHeight = Height;
	WindowedMaximized = Maximized;
}

void TPreferences::GetWindowedMode(int *x, int *y, int *Width, int *Height, bool *Maximized) const
{
	*x = WindowedX;
	*y = WindowedY;
	*Width = WindowedWidth;
	*Height = WindowedHeight;
	*Maximized = WindowedMaximized;
}

void TPreferences::SetConsoleHeight(int Value)
{
	ConsoleHeight = Value;
}

int TPreferences::GetConsoleHeight() const
{
	return ConsoleHeight;
}

void TPreferences::SetBuddySortmethods(const int *Methods)
{
	BuddySortmethods[0] = Methods[0];
	BuddySortmethods[1] = Methods[1];
	BuddySortmethods[2] = Methods[2];
}

void TPreferences::GetBuddySortmethods(int *Methods) const
{
	Methods[0] = BuddySortmethods[0];
	Methods[1] = BuddySortmethods[1];
	Methods[2] = BuddySortmethods[2];
}

void TPreferences::SetBuddyHideOffline(bool Value)
{
	BuddyHideOffline = Value;
}

bool TPreferences::GetBuddyHideOffline() const
{
	return patella::buildconfig::Enforce(patella::buildconfig::OptionBuddyHideOffline, BuddyHideOffline);
}

void TPreferences::ClearOpenDialogs()
{
	NumberOfOpenDialogs = 0;
}

const char *TPreferences::GetMessageOfTheDay() const
{
	if (MotD == nullptr)
		return "No current information.";
	return MotD;
}

void TPreferences::SetInfoMessages(bool Value)
{
	(patella::HasConsoleOptions860(GetClientVersion()) ? InfoMessages860 : InfoMessages) = Value;
}

void TPreferences::SetEventMessages(bool Value)
{
	EventMessages = Value;
}

void TPreferences::SetStatusMessages(bool Value)
{
	(patella::HasConsoleOptions860(GetClientVersion()) ? StatusMessages860 : StatusMessages) = Value;
}

void TPreferences::SetTimeStamps(bool Value)
{
	(patella::HasConsoleOptions860(GetClientVersion()) ? TimeStamps860 : TimeStamps) = Value;
}

void TPreferences::SetPrivateMessages(bool Value)
{
	PrivateMessages = Value;
}

bool TPreferences::GetInfoMessages() const
{
	return patella::buildconfig::Enforce(patella::buildconfig::OptionInfoMessages, patella::HasConsoleOptions860(GetClientVersion()) ? InfoMessages860 : InfoMessages);
}

bool TPreferences::GetEventMessages() const
{
	return patella::buildconfig::Enforce(patella::buildconfig::OptionEventMessages, EventMessages);
}

bool TPreferences::GetStatusMessages() const
{
	return patella::buildconfig::Enforce(patella::buildconfig::OptionStatusMessages, patella::HasConsoleOptions860(GetClientVersion()) ? StatusMessages860 : StatusMessages);
}

bool TPreferences::GetTimeStamps() const
{
	return patella::buildconfig::Enforce(patella::buildconfig::OptionTimeStamps, patella::HasConsoleOptions860(GetClientVersion()) ? TimeStamps860 : TimeStamps);
}

bool TPreferences::GetPrivateMessages() const
{
	return patella::buildconfig::Enforce(patella::buildconfig::OptionPrivateMessages, PrivateMessages);
}

void TPreferences::ClearOpenChannels()
{
	OpenChannels.clear();
}

void TPreferences::SetClassicControl(bool Value)
{
	ClassicControl = Value;
}

void TPreferences::SetAutoChaseOff(bool Value)
{
	AutoChaseOff = Value;
}

bool TPreferences::GetClassicControl() const
{
	return patella::buildconfig::Enforce(patella::buildconfig::OptionClassicControl, ClassicControl);
}

bool TPreferences::GetAutoChaseOff() const
{
	return patella::buildconfig::Enforce(patella::buildconfig::OptionAutoChaseOff, AutoChaseOff);
}

// Patella-Plus, not in the original.
void TPreferences::SetDragFullStacks(bool Value)
{
	DragFullStacks = Value;
}

// Patella-Plus, not in the original.
bool TPreferences::GetDragFullStacks() const
{
	return Addition(patella::buildconfig::OptionDragFullStacks, DragFullStacks);
}

// Patella-Plus, not in the original: a held walking key walks on as soon as a step is over (TMainWindow::WalkHeldKey).
void TPreferences::SetHeldKeyWalking(bool Value)
{
	HeldKeyWalking = Value;
}

// Patella-Plus, not in the original.
bool TPreferences::GetHeldKeyWalking() const
{
	return Addition(patella::buildconfig::OptionHeldKeyWalking, HeldKeyWalking);
}

// Patella-Plus, not in the original: the client's own windows can leave their column. The modules hear of it with their next turn.
void TPreferences::SetFloatingWindows(bool Value)
{
	FloatingWindows = Value;
}

// Patella-Plus, not in the original.
bool TPreferences::GetFloatingWindows() const
{
	return Addition(patella::buildconfig::OptionFloatingWindows, FloatingWindows);
}

// Patella-Plus, not in the original: the slots below the map, and the other columns. The modules make them.
void TPreferences::SetActionBar(bool Value) { ActionBar = Value; }
bool TPreferences::GetActionBar() const { return Addition(patella::buildconfig::OptionActionBar, ActionBar); }
void TPreferences::SetMoreActionBar(size_t Index, bool Value) { MoreActionBars.at(Index) = Value; }
bool TPreferences::GetMoreActionBar(size_t Index) const { return Addition(patella::buildconfig::OptionMoreActionBars.at(Index), MoreActionBars.at(Index)); }
void TPreferences::SetLeftSidePanel(bool Value) { LeftSidePanel = Value; }
bool TPreferences::GetLeftSidePanel() const { return Addition(patella::buildconfig::OptionLeftSidePanel, LeftSidePanel); }
void TPreferences::SetRightSidePanel(bool Value) { RightSidePanel = Value; }
bool TPreferences::GetRightSidePanel() const { return Addition(patella::buildconfig::OptionRightSidePanel, RightSidePanel); }

// Patella-Plus, not in the original: the original's options windows and nothing that Patella-Plus has added. The getters of all that
// (Addition) give then what the original does, and Patella.ini keeps the player's values.
void TPreferences::SetClassicClient(bool Value) { ClassicClient = Value; }
bool TPreferences::GetClassicClient() const { return patella::buildconfig::Enforce(patella::buildconfig::OptionClassicClient, ClassicClient); }

// Patella-Plus, not in the original.
void TPreferences::SetActionBarLocked(bool Value) { ActionBarLocked = Value; }
bool TPreferences::GetActionBarLocked() const { return Addition(patella::buildconfig::OptionActionBarLocked, ActionBarLocked); }
void TPreferences::SetActionBarKeys(bool Value) { ActionBarKeys = Value; }
bool TPreferences::GetActionBarKeys() const { return patella::buildconfig::Enforce(patella::buildconfig::OptionActionBarKeys, ActionBarKeys); }
void TPreferences::SetHighlightMouse(bool Value) { HighlightMouse = Value; }
void TPreferences::SetManaBar(bool Value) { ManaBar = Value; }
void TPreferences::SetHealthCircle(bool Value) { HealthCircle = Value; }
void TPreferences::SetManaCircle(bool Value) { ManaCircle = Value; }
bool TPreferences::GetHighlightMouse() const { return Addition(patella::buildconfig::OptionHighlightMouse, HighlightMouse); }
bool TPreferences::GetManaBar() const { return Addition(patella::buildconfig::OptionManaBar, ManaBar); }
bool TPreferences::GetHealthCircle() const { return Addition(patella::buildconfig::OptionHealthCircle, HealthCircle); }
bool TPreferences::GetManaCircle() const { return Addition(patella::buildconfig::OptionManaCircle, ManaCircle); }
void TPreferences::SetShowFramerate(bool Value) { ShowFramerate = Value; }
void TPreferences::SetShowPing(bool Value) { ShowPing = Value; }
void TPreferences::SetServerPing(bool Value) { ServerPing = Value; }
bool TPreferences::GetShowFramerate() const { return Addition(patella::buildconfig::OptionShowFramerate, ShowFramerate); }
bool TPreferences::GetShowPing() const { return Addition(patella::buildconfig::OptionShowPing, ShowPing); }
bool TPreferences::GetServerPing() const { return Addition(patella::buildconfig::OptionServerPing, ServerPing); }
void TPreferences::SetVSync(bool Value) { VSync = Value; }
bool TPreferences::GetVSync() const { return Addition(patella::buildconfig::OptionVSync, VSync); }

// Patella-Plus, not in the original: W, A, S and D walk and the console's edit line takes no keys.
void TPreferences::SetWasdWalking(bool Value)
{
	WasdWalking = Value;
}

// Patella-Plus, not in the original.
bool TPreferences::GetWasdWalking() const
{
	return Addition(patella::buildconfig::OptionWasdWalking, WasdWalking);
}

// Patella-Plus, not in the original: the login window's "Remember account". Without Remember it is forgotten.
void TPreferences::SetLogin(bool Remember, int Account)
{
	RememberLogin = Remember;
	LoginAccount = Remember ? Account : 0;
	if (!Remember)
		LoginAccountName.clear();
}

// Patella-Plus, not in the original: SetLogin for 8.60's account name. The account number of 7.72 and 8.00 stays as
// it is, so that switching the version mangles neither.
void TPreferences::SetLoginName(bool Remember, const char *AccountName)
{
	RememberLogin = Remember;
	if (!Remember)
		LoginAccount = 0;
	LoginAccountName = Remember ? AccountName : "";
}

// Patella-Plus, not in the original.
void TPreferences::SetRememberPassword(bool Value)
{
	RememberPassword = Value;
}

// Patella-Plus, not in the original: only with the account.
bool TPreferences::GetRememberPassword() const
{
	return GetRememberLogin() && patella::buildconfig::Enforce(patella::buildconfig::OptionRememberPassword, RememberPassword);
}

// Patella-Plus, not in the original.
void TPreferences::DropOldPassword(bool IsOfName)
{
	std::string &Its = IsOfName ? LoginNamePassword : LoginPassword;
	std::fill(Its.begin(), Its.end(), '\0');
	Its.clear();
}

// Patella-Plus, not in the original: empty when none is saved.
const char *TPreferences::GetLoginAccountName() const
{
	return GetRememberLogin() ? LoginAccountName.c_str() : "";
}

// Patella-Plus, not in the original.
bool TPreferences::GetRememberLogin() const
{
	return patella::buildconfig::Enforce(patella::buildconfig::OptionRememberLogin, RememberLogin);
}

// Patella-Plus, not in the original: 0 when none is saved.
int TPreferences::GetLoginAccount() const
{
	return GetRememberLogin() ? LoginAccount : 0;
}

// Patella-Plus, not in the original: the engine smooths what it stretches (the original always does).
void TPreferences::SetAntialiasing(bool Value)
{
	Antialiasing = Value;
}

// Patella-Plus, not in the original.
bool TPreferences::GetAntialiasing() const
{
	return Addition(patella::buildconfig::OptionAntialiasing, Antialiasing);
}

// Patella-Plus, not in the original: the shortest time in milliseconds a walking creature shows each frame of its walk
// (TCreature::GetAnimationPhase), 0 for the original's frames. Patella.ini's WalkFrameTime: no control sets it.
int TPreferences::GetWalkFrameTime() const
{
	return Addition(patella::buildconfig::OptionWalkFrameTime, WalkFrameTime);
}

// Patella-Plus, not in the original.
const patella::settings::TServerValues &TPreferences::GetServerValues() const
{
	return ServerValues;
}

// Patella-Plus, not in the original: the login dialog's server. An empty Address or a Port of 0 leaves the build's
// login servers' value (the key is removed at the next save).
void TPreferences::SetServer(const char *Address, int Port)
{
	ServerValues.Address = Address != nullptr ? Address : "";
	ServerValues.Port = Port;
}

// Patella-Plus, not in the original: the protocol version the client speaks, and whose data files it reads (772 or
// 800, ClientVersion.h). Forced (OptionClientVersion), the developer's.
int TPreferences::GetClientVersion() const
{
	return patella::buildconfig::Enforce(patella::buildconfig::OptionClientVersion, ClientVersion);
}

void TPreferences::SetClientVersion(int Version)
{
	if (patella::IsClientVersion(Version))
		ClientVersion = patella::buildconfig::Enforce(patella::buildconfig::OptionClientVersion, Version);
}

// Patella-Plus, not in the original: Tibia.dat, Tibia.spr and Tibia.pic from the version's folder (data/772, data/800)
// where it has Tibia.dat, else from the data folder as before. True where the version's folder was taken.
bool TPreferences::SelectGameData()
{
	const int Version = GetClientVersion();
	const char *Folder = patella::GameDataFolder(Version);
	if (FileSystem.SetGameDataFolder(Folder)) {
		patella::log::Info("client version {}: data files from {}", Version, Folder);
		return true;
	}
	FileSystem.SetGameDataFolder(nullptr);
	patella::log::Info("client version {}: no {} with {}; the data folder's files", Version, Folder, patella::buildconfig::DataFileName);
	return false;
}

// Patella-Plus, not in the original: SelectGameData, and whether all files of the version are there. The data folder's own
// files are only 7.72's.
bool TPreferences::FindGameFiles()
{
	const int Version = GetClientVersion();
	if (!(SelectGameData() || Version == patella::CLIENT_VERSION_772) || !FileSystem.Exists(patella::buildconfig::DataFileName)
		|| !FileSystem.Exists(patella::buildconfig::SpriteFileName) || !FileSystem.Exists(patella::buildconfig::PictureFileName)) return false;
	// The client's own table is only for the Tibia.dat of 7.55.
	if (!patella::HasObjectTable(Version) || FileSystem.Exists(patella::buildconfig::ObjectTableFileName)) return true;
	try {
		TReadBinaryFile File;
		File.open(patella::buildconfig::DataFileName);
		return static_cast<uint32>(File.readQuad()) == patella::OwnTableSignature;
	} catch (TMyException &) {
		return false;
	}
}

// Patella-Plus, not in the original: the version has a folder with a Tibia.dat.
bool TPreferences::HasGameFolder(int Version) { return FileSystem.HasGameDataFolder(patella::GameDataFolder(Version)); }

// Patella-Plus, not in the original: the whole path of the version's folder, which may not be there, for a text.
std::string TPreferences::GetGameFolder(int Version) const
{
	std::error_code Error;
	const std::filesystem::path Folder = std::filesystem::absolute(FileSystem.PathOf(patella::GameDataFolder(Version)), Error).make_preferred();
	const std::u8string Path = Folder.u8string();
	return patella::text::Utf8ToCp1252(std::string(Path.begin(), Path.end()));
}

// Patella-Plus, not in the original: at the start. Where the player's version has no files, another one that has them: 7.72
// first. Where none has, the player's stays, and it is false.
bool TPreferences::ChooseGameFiles()
{
	if (FindGameFiles()) return true;
	const int Chosen = ClientVersion;
	const auto Has = [this](int Version) {
		ClientVersion = Version;
		return GetClientVersion() == Version && FindGameFiles();
	};
	if (Chosen != patella::CLIENT_VERSION_772 && Has(patella::CLIENT_VERSION_772)) return true;
	if (std::ranges::any_of(patella::ClientVersions, [&](int Version) { return Version != Chosen && Version != patella::CLIENT_VERSION_772 && Has(Version); })) return true;
	ClientVersion = Chosen;
	return FindGameFiles();
}

// Patella-Plus, not in the original: the modulus of the login's RSA. BuildConfig.h's override, else Patella.ini's
// RsaModulus, else BuildConfig.h's RsaModulus.
const char *TPreferences::GetRsaModulus() const
{
	if constexpr (patella::buildconfig::RsaModulusOverride[0] != '\0')
		return patella::buildconfig::RsaModulusOverride;
	else
		return ServerValues.RsaModulus.empty() ? patella::buildconfig::RsaModulus : ServerValues.RsaModulus.c_str();
}

void TPreferences::SetAttackMode(int Value)
{
	AttackMode = Value;
}

void TPreferences::SetChaseMode(int Value)
{
	ChaseMode = Value;
}

// A byte, although it is saved as a number like AttackMode.
void TPreferences::SetSecureMode(bool Value)
{
	SecureMode = Value;
}

int TPreferences::GetAttackMode() const
{
	return patella::buildconfig::Enforce(patella::buildconfig::OptionAttackMode, AttackMode);
}

int TPreferences::GetChaseMode() const
{
	return patella::buildconfig::Enforce(patella::buildconfig::OptionChaseMode, ChaseMode);
}

bool TPreferences::GetSecureMode() const
{
	return patella::buildconfig::Enforce(patella::buildconfig::OptionSecureMode, SecureMode);
}

void TPreferences::SetShowNewHints(bool Value)
{
	ShowNewHints = Value;
}

bool TPreferences::GetShowNewHints() const
{
	return patella::buildconfig::Enforce(patella::buildconfig::OptionShowNewHints, ShowNewHints);
}

bool TPreferences::GetLevelBar() const
{
	return patella::buildconfig::Enforce(patella::buildconfig::OptionLevelBar, LevelBar);
}

bool TPreferences::GetMagLevelBar() const
{
	return patella::buildconfig::Enforce(patella::buildconfig::OptionMagLevelBar, MagLevelBar);
}

void TPreferences::SetLevelBar(bool Value)
{
	LevelBar = Value;
}

bool TPreferences::GetStaminaBar() const
{
	return patella::buildconfig::Enforce(patella::buildconfig::OptionStaminaBar, StaminaBar);
}

void TPreferences::SetStaminaBar(bool Value)
{
	StaminaBar = Value;
}

// Patella-Plus: 8.60
bool TPreferences::GetExperienceBar() const
{
	return patella::buildconfig::Enforce(patella::buildconfig::OptionExperienceBar, ExperienceBar);
}

// Patella-Plus: 8.60
void TPreferences::SetExperienceBar(bool Value)
{
	ExperienceBar = Value;
}

// Patella-Plus: 10.98
bool TPreferences::GetCooldownBar() const { return patella::buildconfig::Enforce(patella::buildconfig::OptionCooldownBar, CooldownBar); }
void TPreferences::SetCooldownBar(bool Value) { CooldownBar = Value; }
bool TPreferences::GetOfflineTrainingBar() const { return patella::buildconfig::Enforce(patella::buildconfig::OptionOfflineTrainingBar, OfflineTrainingBar); }
void TPreferences::SetOfflineTrainingBar(bool Value) { OfflineTrainingBar = Value; }

bool TPreferences::GetLevelsInConsole() const
{
	return patella::buildconfig::Enforce(patella::buildconfig::OptionLevelsInConsole, patella::HasConsoleOptions860(GetClientVersion()) ? LevelsInConsole : LevelsInConsole800);
}

void TPreferences::SetLevelsInConsole(bool Value)
{
	(patella::HasConsoleOptions860(GetClientVersion()) ? LevelsInConsole : LevelsInConsole800) = Value;
}

int TPreferences::GetAmbientLight() const
{
	return patella::buildconfig::Enforce(patella::buildconfig::OptionAmbientLight, AmbientLight);
}

// Patella-Plus: 0-128, as Tibia.exe 8.00's FUN_004f6ce0 keeps it.
void TPreferences::SetAmbientLight(int Value)
{
	AmbientLight = std::clamp(Value, 0, 128);
}

// Patella-Plus: 8.60's NPC trade window's options (Tibia.exe 8.60 FUN_0050cc00-FUN_0050cc90; Tibia.cfg's
// SortOrderBuy, SortOrderSell, BuyWithBackpacks, IgnoreCapacity, SellEquipped).
int TPreferences::GetSortOrderBuy() const
{
	return patella::buildconfig::Enforce(patella::buildconfig::OptionSortOrderBuy, SortOrderBuy);
}

void TPreferences::SetSortOrderBuy(int Value)
{
	SortOrderBuy = std::clamp(Value, 0, 2);
}

int TPreferences::GetSortOrderSell() const
{
	return patella::buildconfig::Enforce(patella::buildconfig::OptionSortOrderSell, SortOrderSell);
}

void TPreferences::SetSortOrderSell(int Value)
{
	SortOrderSell = std::clamp(Value, 0, 2);
}

bool TPreferences::GetBuyWithBackpacks() const
{
	return patella::buildconfig::Enforce(patella::buildconfig::OptionBuyWithBackpacks, BuyWithBackpacks);
}

void TPreferences::SetBuyWithBackpacks(bool Value)
{
	BuyWithBackpacks = Value;
}

bool TPreferences::GetIgnoreCapacity() const
{
	return patella::buildconfig::Enforce(patella::buildconfig::OptionIgnoreCapacity, IgnoreCapacity);
}

void TPreferences::SetIgnoreCapacity(bool Value)
{
	IgnoreCapacity = Value;
}

bool TPreferences::GetSellEquipped() const
{
	return patella::buildconfig::Enforce(patella::buildconfig::OptionSellEquipped, SellEquipped);
}

void TPreferences::SetSellEquipped(bool Value)
{
	SellEquipped = Value;
}

// Patella-Plus: the mods. That there are any is the developer's choice, without a key in Patella.ini, and the classic client has none.
bool TPreferences::GetModsAllowed() const
{
	return patella::buildconfig::Enforce(patella::buildconfig::OptionMods, true) && !GetClassicClient();
}

bool TPreferences::GetModDeveloper() const
{
	return patella::buildconfig::Enforce(patella::buildconfig::OptionModDeveloper, ModDeveloper);
}

void TPreferences::SetModDeveloper(bool Value)
{
	ModDeveloper = Value;
}

const std::vector<std::string> &TPreferences::GetMods() const
{
	return Mods;
}

bool TPreferences::SetMods(std::vector<std::string> Value)
{
	if (!patella::settings::ModsValue(Value))
		return false;
	Mods = std::move(Value);
	return true;
}

// As GetModsAllowed: the developer's choice, without a key.
bool TPreferences::GetModulesInFolder() const
{
	return patella::buildconfig::Enforce(patella::buildconfig::OptionModules, true);
}

// As GetModsAllowed; the choice itself is Patella.ini's.
bool TPreferences::GetSkinsAllowed() const
{
	return patella::buildconfig::Enforce(patella::buildconfig::OptionSkins, true) && !GetClassicClient();
}

std::string TPreferences::GetSkin() const
{
	return GetSkinsAllowed() ? Skin : std::string();
}

void TPreferences::SetSkin(std::string Value)
{
	Skin = std::move(Value);
}

void TPreferences::SetMagLevelBar(bool Value)
{
	MagLevelBar = Value;
}

// Not reset: the windowed position and size, and the hotkey texts past
// their first byte. MotD is cleared without being freed. Patella-Plus: the options a developer forced (BuildConfig.h)
// take their values in ApplyFixedOptions, and their getters return them whatever the members hold.
void TPreferences::SetDefaults(TTalkLists &Lists)
{
	memset(HotkeyAutoSend.data(), 0, sizeof(HotkeyAutoSend));
	ViewMode = 1;
	FullscreenMode.Width = 0;
	WindowsMousepointer = true;
	LightEffects = true;
	TextualEffects = true;
	CreatureInfo = 2;
	NoStretching = 2;
	ConfineFramerate = 0;
	Engine = -1;
	for (int i = 0; i < HOTKEYS; i++)
		Hotkeys[i][0] = 0;
	HotkeyObjects = {};
	WindowedMaximized = false;
	ConsoleHeight = 0;
	ContentWindows.clear();
	BuddySortmethods[0] = 2;
	BuddySortmethods[1] = 1;
	BuddySortmethods[2] = 0;
	BuddyHideOffline = false;
	NumberOfOpenDialogs = 0;
	LastMotD = 0;
	MotD = nullptr;
	InfoMessages = false;
	InfoMessages860 = true;
	EventMessages = true;
	StatusMessages = false;
	StatusMessages860 = true;
	TimeStamps = false;
	TimeStamps860 = true;
	PrivateMessages = true;
	OpenChannels.clear();
	ClassicControl = false;
	AutoChaseOff = true;
	DragFullStacks = false;
	HeldKeyWalking = true;
	FloatingWindows = true;
	ActionBar = LeftSidePanel = RightSidePanel = false;
	MoreActionBars.fill(false);
	ActionBarLocked = HighlightMouse = ManaBar = HealthCircle = ManaCircle = ClassicClient = ShowFramerate = ShowPing = ServerPing = VSync = false;
	ActionBarKeys = true;
	Antialiasing = false;
	WalkFrameTime = 0;
	ClientVersion = patella::CLIENT_VERSION_772;
	WasdWalking = false;
	RememberLogin = false;
	LoginAccount = 0;
	LoginAccountName.clear();
	RememberPassword = ForgetPasswords = false;
	LoginNamePassword.clear();
	LoginPassword.clear();
	AttackMode = ATTACK_BALANCED;
	ChaseMode = CHASE_STAND;
	SecureMode = true;
	Buddies.clear();
	KnownHints.clear();
	KnownTutorialHints.clear();
	ShowNewHints = true;
	LevelBar = true;
	MagLevelBar = true;
	StaminaBar = true;
	ExperienceBar = true; // Patella-Plus: 8.60
	CooldownBar = OfflineTrainingBar = true;
	LevelsInConsole = true;
	LevelsInConsole800 = false;
	AmbientLight = 32;
	SortOrderBuy = 0;  // Patella-Plus: 8.60's (Tibia.exe 8.60 FUN_00513970)
	SortOrderSell = 2; // Patella-Plus: 8.60's
	BuyWithBackpacks = false;
	IgnoreCapacity = false;
	SellEquipped = false;
	Mods.clear(); // Patella-Plus
	Skin.clear();
	ModDeveloper = false;
	for (int i = 0; i < SKILLS; i++)
		SkillBars[i] = true;
	TestServerLogin = false;
	Lists.ClearIgnoreList();
}

// Updates the entry for ID or appends one.
void TPreferences::SetContentWindowSize(int ID, int Size)
{
	for (TContentWindowSize &Entry : ContentWindows) {
		if (Entry.ID == ID) {
			Entry.Size = Size;
			return;
		}
	}
	ContentWindows.push_back({ID, Size});
}

// 0 for an unknown ID.
int TPreferences::GetContentWindowSize(int ID)
{
	for (const TContentWindowSize &Entry : ContentWindows) {
		if (Entry.ID == ID)
			return Entry.Size;
	}
	return 0;
}

// Returns a new array in *List (left unchanged when there are none) and
// the number of entries.
int TPreferences::GetOpenDialogs(int **List)
{
	if (NumberOfOpenDialogs == 0)
		return 0;
	*List = new int[NumberOfOpenDialogs];
	for (int i = 0; i < NumberOfOpenDialogs; i++)
		(*List)[i] = OpenDialogs(i);
	return NumberOfOpenDialogs;
}

// Like GetOpenDialogs.
int TPreferences::GetOpenChannels(int **List)
{
	if (OpenChannels.empty())
		return 0;
	*List = new int[OpenChannels.size()];
	std::ranges::copy(OpenChannels, *List);
	return static_cast<int>(OpenChannels.size());
}

// Does not check for duplicates.
void TPreferences::AddKnownHint(int Hint)
{
	KnownHints.push_back(Hint);
}

bool TPreferences::IsKnownHint(int Hint)
{
	return std::ranges::find(KnownHints, Hint) != KnownHints.end();
}

void TPreferences::AddKnownTutorialHint(int Hint)
{
	if (In(Hint, 1, TUTORIALHINTS) && !IsKnownTutorialHint(Hint))
		KnownTutorialHints.push_back(Hint);
}

bool TPreferences::IsKnownTutorialHint(int Hint)
{
	return std::ranges::find(KnownTutorialHints, Hint) != KnownTutorialHints.end();
}

void TPreferences::SetHotkey(int Number, const char *Text, bool AutoSend)
{
	PATELLA_ASSERT_VALUES(In(Number,0,HOTKEYS-1), Number);
	PATELLA_ASSERT(Text!=nullptr);
	PATELLA_ASSERT_VALUES(strlen(Text)<HOTKEY_LENGTH, strlen(Text));
	Hotkeys[Number].Assign(Text);
	HotkeyAutoSend[Number] = AutoSend;
}

const char *TPreferences::GetHotkey(int Number, bool *AutoSend) const
{
	PATELLA_ASSERT_VALUES(In(Number,0,HOTKEYS-1), Number);
	*AutoSend = HotkeyAutoSend[Number];
	return Hotkeys[Number];
}

void TPreferences::SetHotkeyObject(int Number, int Type, int Data, int UseMode)
{
	PATELLA_ASSERT_VALUES(In(Number,0,HOTKEYS-1), Number);
	HotkeyObjects[static_cast<std::size_t>(Number)] = {Type, Type == 0 ? 0 : Data, Type == 0 ? 0 : UseMode};
}

void TPreferences::GetHotkeyObject(int Number, int *Type, int *Data, int *UseMode) const
{
	PATELLA_ASSERT_VALUES(In(Number,0,HOTKEYS-1), Number);
	const std::array<int, 3> &Object = HotkeyObjects[static_cast<std::size_t>(Number)];
	*Type = Object[0];
	*Data = Object[1];
	*UseMode = Object[2];
}

void TPreferences::AddOpenDialog(int Identifier)
{
	PATELLA_ASSERT_VALUES(Identifier>=0, Identifier);
	OpenDialogs(NumberOfOpenDialogs) = Identifier;
	NumberOfOpenDialogs++;
}

// Text is "<number>\n<message>"; without a line break nothing changes.
// Returns true when the number differs from the last one.
bool TPreferences::SetMessageOfTheDay(const char *Text)
{
	PATELLA_ASSERT(Text != nullptr);
	const char *Break = strchr(Text, '\n');
	if (Break == nullptr)
		return false;
	const int Number = atoi(Text); // NOLINT(bugprone-unchecked-string-to-number-conversion): the original's; no number is 0
	const bool New = Number != LastMotD;
	LastMotD = Number;
	if (MotD != nullptr)
		delete[] MotD;
	const std::size_t Size = strlen(Break + 1) + 1;
	MotD = new char[Size];
	TStringBuffer(MotD, Size).Assign(Break + 1);
	return New;
}

void TPreferences::AddOpenChannel(int Identifier)
{
	PATELLA_ASSERT_VALUES(Identifier>=0, Identifier);
	OpenChannels.push_back(Identifier);
}

// Index of the buddy entry, -1 if there is none.
int TPreferences::FindBuddy(int CharacterID)
{
	PATELLA_ASSERT_VALUES(CharacterID!=0, CharacterID);
	for (int i = 0; i < std::ssize(Buddies); i++) {
		if (Buddies[static_cast<std::size_t>(i)].CharacterID == CharacterID)
			return i;
	}
	return -1;
}

// Deleted entries are not reused.
void TPreferences::SetBuddy(int CharacterID, int Icon, const char *Description, bool Notify)
{
	PATELLA_ASSERT_VALUES(CharacterID!=0, CharacterID);
	PATELLA_ASSERT(Description!=nullptr);
	PATELLA_ASSERT_VALUES(strlen(Description)<BUDDYDESCRIPTION_LENGTH, strlen(Description));
	const int Number = FindBuddy(CharacterID);
	TBuddy *Buddy = Number == -1 ? &Buddies.emplace_back() : &Buddies[static_cast<std::size_t>(Number)];
	Buddy->CharacterID = CharacterID;
	Buddy->Icon = Icon;
	Buddy->Description.Assign(Description);
	Buddy->Notify = Notify;
}

// Only marks the entry as free.
void TPreferences::DeleteBuddy(int CharacterID)
{
	PATELLA_ASSERT_VALUES(CharacterID!=0, CharacterID);
	const int Number = FindBuddy(CharacterID);
	if (Number != -1)
		Buddies[static_cast<std::size_t>(Number)].CharacterID = 0;
}

int TPreferences::GetBuddyIcon(int CharacterID)
{
	PATELLA_ASSERT_VALUES(CharacterID!=0, CharacterID);
	const int Number = FindBuddy(CharacterID);
	if (Number == -1)
		return 0;
	return Buddies[static_cast<std::size_t>(Number)].Icon;
}

// NULL for an unknown character.
const char *TPreferences::GetBuddyDescription(int CharacterID)
{
	PATELLA_ASSERT_VALUES(CharacterID!=0, CharacterID);
	const int Number = FindBuddy(CharacterID);
	if (Number == -1)
		return nullptr;
	BuddyDescription = Buddies[static_cast<std::size_t>(Number)].DescriptionText();
	return BuddyDescription;
}

bool TPreferences::GetBuddyNotify(int CharacterID)
{
	PATELLA_ASSERT_VALUES(CharacterID!=0, CharacterID);
	const int Number = FindBuddy(CharacterID);
	if (Number == -1)
		return false;
	return Buddies[static_cast<std::size_t>(Number)].Notify;
}

bool TPreferences::GetSkillBar(int SkillNumber) const
{
	PATELLA_ASSERT_VALUES(In(SkillNumber,0,SKILLS-1), SkillNumber);
	if constexpr (patella::buildconfig::IsForced(patella::buildconfig::OptionSkillBars))
		return (*patella::buildconfig::OptionSkillBars)[SkillNumber];
	else
		return SkillBars[SkillNumber];
}

void TPreferences::SetSkillBar(int SkillNumber, bool Value)
{
	PATELLA_ASSERT_VALUES(In(SkillNumber,0,SKILLS-1), SkillNumber);
	SkillBars[SkillNumber] = Value;
}

// TPreferences::Init in the original. Loads Tibia.cfg. Every key is tested on its own (no else), so
// a key runs one block only because the names differ. Unknown keys raise
// no error but leave their value unread, which then fails as the next key.
// Any error (also a missing file) resets everything to the defaults. In
// both cases the options count as loaded, so SavePreferences writes them.
// ServerAddress, ServerPort and LoginMessages are read and dropped.
void TPreferences::ReadTibiaCfg(TTalkLists &Lists)
{
	SetDefaults(Lists);
	try {
		TReadScriptFile Script;
		Script.open(patella::buildconfig::ImportFileName); // BuildConfig.h: Tibia.cfg unless a developer changed it
		for (;;) {
			Script.nextToken();
			if (Script.Token == TOKEN::ENDOFFILE) {
				Script.close();
				break;
			}
			if (Script.Token != TOKEN::IDENTIFIER)
				Script.error("Identifier expected");
			TFixedString<MAX_IDENT_LENGTH> Identifier;
			CopyString(Identifier.Chars, Script.getIdentifier());
			Script.readSymbol('=');
			if (strcmp(Identifier, "testserver") == 0)
				TestServerLogin = strcmp(Script.readIdentifier(), "yes") == 0;
			if (strcmp(Identifier, "serveraddress") == 0)
				Script.readString();
			if (strcmp(Identifier, "serverport") == 0)
				Script.readNumber();
			if (strcmp(Identifier, "fullscreenmode") == 0) {
				Script.readSymbol('(');
				FullscreenMode.Width = Script.readNumber();
				Script.readSymbol(',');
				FullscreenMode.Height = Script.readNumber();
				Script.readSymbol(',');
				FullscreenMode.Depth = Script.readNumber();
				Script.readSymbol(')');
			}
			if (strcmp(Identifier, "windowsmousepointer") == 0)
				WindowsMousepointer = strcmp(Script.readIdentifier(), "yes") == 0;
			if (strcmp(Identifier, "lighteffects") == 0)
				LightEffects = strcmp(Script.readIdentifier(), "yes") == 0;
			if (strcmp(Identifier, "textualeffects") == 0)
				TextualEffects = strcmp(Script.readIdentifier(), "yes") == 0;
			if (strcmp(Identifier, "creatureinfo") == 0)
				CreatureInfo = Script.readNumber();
			if (strcmp(Identifier, "nostretching") == 0)
				NoStretching = strcmp(Script.readIdentifier(), "yes") == 0;
			if (strcmp(Identifier, "confineframerate") == 0)
				ConfineFramerate = Script.readNumber();
			if (strcmp(Identifier, "engine") == 0)
				Engine = Script.readNumber();
			if (strcmp(Identifier, "hotkey") == 0) {
				// A trailing line break marks a hotkey that is sent at once;
				// other line breaks become spaces.
				Script.readSymbol('(');
				const int Number = Script.readNumber();
				if (Number < 0 || Number >= HOTKEYS)
					Script.error("Illegal number");
				Script.readSymbol(',');
				char *Text = Hotkeys[Number];
				CopyString(Hotkeys[Number].Chars, Script.readString());
				int Length = (int)strlen(Text);
				if (Length != 0) {
					if (Text[Length - 1] == '\n') {
						Text[Length - 1] = 0;
						HotkeyAutoSend[Number] = true;
						Length--;
					}
					for (int i = 0; i < Length; i++) {
						if (Text[i] == '\n')
							Text[i] = ' ';
					}
				}
				Script.readSymbol(')');
			}
			if (strcmp(Identifier, "windowedmode") == 0) {
				Script.readSymbol('(');
				WindowedX = Script.readNumber();
				Script.readSymbol(',');
				WindowedY = Script.readNumber();
				Script.readSymbol(',');
				WindowedWidth = Script.readNumber();
				Script.readSymbol(',');
				WindowedHeight = Script.readNumber();
				Script.readSymbol(',');
				WindowedMaximized = strcmp(Script.readIdentifier(), "yes") == 0;
				Script.readSymbol(')');
			}
			if (strcmp(Identifier, "consoleheight") == 0)
				ConsoleHeight = Script.readNumber();
			if (strcmp(Identifier, "automapzoom") == 0)
				Script.readNumber(); // the module game_minimap keeps its own
			if (strcmp(Identifier, "contentwindow") == 0) {
				// Appended when it is complete; the original wrote the entry in place and counted it then (an error on
				// the way resets the options, TPreferences::SetDefaults, so a partial entry was never read).
				TContentWindowSize Entry{};
				Script.readSymbol('(');
				Entry.ID = Script.readNumber();
				Script.readSymbol(',');
				Entry.Size = Script.readNumber();
				Script.readSymbol(')');
				ContentWindows.push_back(Entry);
			}
			if (strcmp(Identifier, "buddysortmethods") == 0) {
				Script.readSymbol('(');
				BuddySortmethods[0] = Script.readNumber();
				Script.readSymbol(',');
				BuddySortmethods[1] = Script.readNumber();
				Script.readSymbol(',');
				BuddySortmethods[2] = Script.readNumber();
				Script.readSymbol(')');
			}
			if (strcmp(Identifier, "buddyhideoffline") == 0)
				BuddyHideOffline = strcmp(Script.readIdentifier(), "yes") == 0;
			if (strcmp(Identifier, "opendialogs") == 0) {
				// The duplicate check reads the vector's fields directly: from
				// min to max-1 (not up to NumberOfOpenDialogs) and without the
				// start offset that operator() subtracts.
				const int Dialog = Script.readNumber();
				int i = OpenDialogs.min;
				for (;;) {
					if (i >= OpenDialogs.max) {
						OpenDialogs(NumberOfOpenDialogs) = Dialog;
						NumberOfOpenDialogs++;
						break;
					}
					if (OpenDialogs.entry[i++] == Dialog)
						break;
				}
			}
			if (strcmp(Identifier, "lastmotd") == 0)
				LastMotD = Script.readNumber();
			if (strcmp(Identifier, "infomessages") == 0)
				InfoMessages = strcmp(Script.readIdentifier(), "yes") == 0;
			if (strcmp(Identifier, "eventmessages") == 0)
				EventMessages = strcmp(Script.readIdentifier(), "yes") == 0;
			if (strcmp(Identifier, "loginmessages") == 0)
				Script.readIdentifier();
			if (strcmp(Identifier, "statusmessages") == 0)
				StatusMessages = strcmp(Script.readIdentifier(), "yes") == 0;
			if (strcmp(Identifier, "timestamps") == 0)
				TimeStamps = strcmp(Script.readIdentifier(), "yes") == 0;
			if (strcmp(Identifier, "privatemessages") == 0)
				PrivateMessages = strcmp(Script.readIdentifier(), "yes") == 0;
			if (strcmp(Identifier, "openchannel") == 0) {
				OpenChannels.push_back(Script.readNumber());
			}
			if (strcmp(Identifier, "classiccontrol") == 0)
				ClassicControl = strcmp(Script.readIdentifier(), "yes") == 0;
			if (strcmp(Identifier, "autochaseoff") == 0)
				AutoChaseOff = strcmp(Script.readIdentifier(), "yes") == 0;
			if (strcmp(Identifier, "attackmode") == 0)
				AttackMode = Script.readNumber();
			if (strcmp(Identifier, "chasemode") == 0) {
				ChaseMode = Script.readNumber();
				if (ChaseMode == CHASE_OBSOLETE)
					ChaseMode = CHASE_STAND;
			}
			if (strcmp(Identifier, "securemode") == 0)
				SecureMode = Script.readNumber() == 1;
			if (strcmp(Identifier, "buddy") == 0) {
				// The description is copied without a length limit: a description of 128 characters is kept whole, its
				// NUL in Notify, set below; one of 132 or more wrote past the entry in the original (undefined), cut to
				// 131 characters here. Appended when it is complete, as a ContentWindow's entry.
				TBuddy Buddy{};
				Script.readSymbol('(');
				Buddy.CharacterID = Script.readNumber();
				Script.readSymbol(',');
				Buddy.Icon = Script.readNumber();
				Script.readSymbol(',');
				const char *Description = Script.readString();
				Buddy.AssignDescriptionRead(Description);
				Script.readSymbol(',');
				const char *Notify = Script.readIdentifier();
				Buddy.Notify = strcmp(Notify, "yes") == 0;
				Script.readSymbol(')');
				Buddies.push_back(Buddy);
			}
			if (strcmp(Identifier, "white") == 0) {
				Script.readSymbol('{');
				for (;;) {
					Script.nextToken();
					if (Script.Token == TOKEN::SPECIAL && Script.getSpecial() == '}')
						break;
					if (Script.Token != TOKEN::SPECIAL || Script.getSpecial() != ',')
						Lists.AddBuddyIgnore(Script.getString(), true);
				}
			}
			if (strcmp(Identifier, "ignore") == 0) {
				Script.readSymbol('{');
				for (;;) {
					Script.nextToken();
					if (Script.Token == TOKEN::SPECIAL && Script.getSpecial() == '}')
						break;
					if (Script.Token != TOKEN::SPECIAL || Script.getSpecial() != ',')
						Lists.IgnoreName(Script.getString(), true);
				}
			}
			if (strcmp(Identifier, "knownhints") == 0) {
				Script.readSymbol('{');
				for (;;) {
					Script.nextToken();
					if (Script.Token == TOKEN::SPECIAL && Script.getSpecial() == '}')
						break;
					if (Script.Token != TOKEN::SPECIAL || Script.getSpecial() != ',') {
						KnownHints.push_back(Script.getNumber());
					}
				}
			}
			if (strcmp(Identifier, "shownewhints") == 0)
				ShowNewHints = strcmp(Script.readIdentifier(), "yes") == 0;
			if (strcmp(Identifier, "levelbar") == 0)
				LevelBar = strcmp(Script.readIdentifier(), "yes") == 0;
			if (strcmp(Identifier, "maglevelbar") == 0)
				MagLevelBar = strcmp(Script.readIdentifier(), "yes") == 0;
			if (strcmp(Identifier, "skillbars") == 0) {
				for (int i = 0; i < SKILLS; i++)
					SetSkillBar(i, false);
				Script.readSymbol('{');
				for (;;) {
					Script.nextToken();
					if (Script.Token == TOKEN::SPECIAL && Script.getSpecial() == '}')
						break;
					if (Script.Token != TOKEN::SPECIAL || Script.getSpecial() != ',')
						SetSkillBar(Script.getNumber(), true);
				}
			}
		}
	} catch (TMyException &) {
		SetDefaults(Lists);
	}
	PreferencesLoaded = true;
}

// The options as they are saved: the hotkeys with a text, the windowed mode,
// the lists up to their counts, the buddies without the deleted ones, the
// permanent entries of the Talk lists, NoStretching's "not set yet" as no, no
// fourth FullscreenMode value. A description is read up to its NUL, at most its
// 128 characters.
patella::settings::TPreferenceValues TPreferences::GetValues(TTalkLists &Lists)
{
	patella::settings::TPreferenceValues Values;
	Values.TestServer = TestServerLogin;
	if (FullscreenMode.Width != 0)
		Values.FullscreenMode = std::array<int, 3>{FullscreenMode.Width, FullscreenMode.Height, FullscreenMode.Depth};
	Values.WindowsMousepointer = WindowsMousepointer;
	Values.LightEffects = LightEffects;
	Values.TextualEffects = TextualEffects;
	Values.CreatureInfo = CreatureInfo;
	Values.NoStretching = NoStretching == 1;
	Values.ConfineFramerate = ConfineFramerate;
	Values.Engine = Engine;
	for (std::size_t i = 0; i < HOTKEYS; i++) {
		Values.Hotkeys[i] = static_cast<const char *>(Hotkeys[i]);
		Values.HotkeyAutoSend[i] = !Values.Hotkeys[i].empty() && HotkeyAutoSend[i];
		Values.HotkeyObjects[i] = HotkeyObjects[i];
	}
	Values.WindowedMode = {WindowedX, WindowedY, WindowedWidth, WindowedHeight};
	Values.WindowedMaximized = WindowedMaximized;
	Values.ConsoleHeight = ConsoleHeight;
	for (const TContentWindowSize &Entry : ContentWindows)
		Values.ContentWindows.push_back({Entry.ID, Entry.Size});
	Values.BuddySortmethods = BuddySortmethods;
	Values.BuddyHideOffline = BuddyHideOffline;
	for (int i = 0; i < NumberOfOpenDialogs; i++)
		Values.OpenDialogs.push_back(OpenDialogs(i));
	Values.LastMotD = LastMotD;
	Values.InfoMessages = InfoMessages;
	Values.InfoMessages860 = InfoMessages860;
	Values.EventMessages = EventMessages;
	Values.StatusMessages = StatusMessages;
	Values.StatusMessages860 = StatusMessages860;
	Values.TimeStamps = TimeStamps;
	Values.TimeStamps860 = TimeStamps860;
	Values.PrivateMessages = PrivateMessages;
	Values.OpenChannels = OpenChannels;
	Values.ClassicControl = ClassicControl;
	Values.AutoChaseOff = AutoChaseOff;
	Values.DragFullStacks = DragFullStacks;
	Values.HeldKeyWalking = HeldKeyWalking;
	Values.FloatingWindows = FloatingWindows;
	Values.ActionBar = ActionBar;
	Values.MoreActionBars = MoreActionBars;
	Values.LeftSidePanel = LeftSidePanel;
	Values.RightSidePanel = RightSidePanel;
	Values.ActionBarLocked = ActionBarLocked;
	Values.ActionBarKeys = ActionBarKeys;
	Values.HighlightMouse = HighlightMouse;
	Values.ManaBar = ManaBar;
	Values.HealthCircle = HealthCircle;
	Values.ManaCircle = ManaCircle;
	Values.ClassicClient = ClassicClient;
	Values.ShowFramerate = ShowFramerate;
	Values.ShowPing = ShowPing;
	Values.ServerPing = ServerPing;
	Values.VSync = VSync;
	Values.Antialiasing = Antialiasing;
	Values.WalkFrameTime = WalkFrameTime;
	Values.ClientVersion = ClientVersion;
	Values.WasdWalking = WasdWalking;
	Values.RememberLogin = RememberLogin;
	Values.LoginAccount = LoginAccount;
	Values.LoginAccountName = LoginAccountName;
	Values.RememberPassword = RememberPassword;
	Values.ForgetPasswords = ForgetPasswords;
	Values.LoginNamePassword = LoginNamePassword;
	Values.LoginPassword = LoginPassword;
	Values.AttackMode = AttackMode;
	Values.ChaseMode = ChaseMode;
	Values.SecureMode = SecureMode;
	for (const TBuddy &Buddy : Buddies) {
		if (Buddy.CharacterID == 0)
			continue;
		Values.Buddies.push_back({Buddy.CharacterID, Buddy.Icon, std::string(Buddy.Description.View()), Buddy.Notify});
	}
	const auto Names = [&Lists](char *List, bool (TTalkLists::*Permanent)(const char *)) {
		std::vector<std::string> Result;
		if (List == nullptr)
			return Result;
		std::string_view Rest = List;
		while (!Rest.empty()) {
			const std::size_t End = Rest.find('\n');
			const std::string Name(Rest.substr(0, End));
			Rest = End == std::string_view::npos ? std::string_view() : Rest.substr(End + 1);
			if (!Name.empty() && (Lists.*Permanent)(Name.c_str()))
				Result.push_back(Name);
		}
		delete[] List; // Patella-Plus: as Talk.cpp allocates it (the original's free)
		return Result;
	};
	Values.White = Names(Lists.GetBuddyIgnoreText(), &TTalkLists::IsPermanentBuddyIgnore);
	Values.Ignore = Names(Lists.GetIgnoreListText(), &TTalkLists::IsPermanentIgnore);
	Values.KnownHints = KnownHints;
	Values.KnownTutorialHints = KnownTutorialHints;
	Values.ShowNewHints = ShowNewHints;
	Values.LevelBar = LevelBar;
	Values.MagLevelBar = MagLevelBar;
	Values.StaminaBar = StaminaBar;
	Values.ExperienceBar = ExperienceBar; // Patella-Plus: 8.60
	Values.CooldownBar = CooldownBar;     // Patella-Plus: 10.98
	Values.OfflineTrainingBar = OfflineTrainingBar;
	Values.LevelsInConsole = LevelsInConsole;
	Values.LevelsInConsole800 = LevelsInConsole800;
	Values.AmbientLight = AmbientLight;
	Values.SortOrderBuy = SortOrderBuy; // Patella-Plus: 8.60
	Values.SortOrderSell = SortOrderSell;
	Values.BuyWithBackpacks = BuyWithBackpacks;
	Values.IgnoreCapacity = IgnoreCapacity;
	Values.SellEquipped = SellEquipped;
	Values.Mods = Mods; // Patella-Plus
	Values.ModDeveloper = ModDeveloper;
	Values.Skin = Skin;
	for (std::size_t i = 0; i < SKILLS; i++)
		Values.SkillBars[i] = SkillBars[i];
	return Values;
}

// The options as ReadTibiaCfg reads a Tibia.cfg that holds Values, after
// TPreferences::SetDefaults: the lists are appended to. PreferenceKeys.cpp's
// ReadPreferences already did what the original's reader does to the values
// (a hotkey's line breaks, ChaseMode 2, a repeated dialog).
void TPreferences::SetValues(const patella::settings::TPreferenceValues &Values, TTalkLists &Lists)
{
	TestServerLogin = Values.TestServer;
	if (Values.FullscreenMode) {
		FullscreenMode.Width = (*Values.FullscreenMode)[0];
		FullscreenMode.Height = (*Values.FullscreenMode)[1];
		FullscreenMode.Depth = (*Values.FullscreenMode)[2];
	}
	WindowsMousepointer = Values.WindowsMousepointer;
	LightEffects = Values.LightEffects;
	TextualEffects = Values.TextualEffects;
	CreatureInfo = Values.CreatureInfo;
	NoStretching = Values.NoStretching ? 1 : 0;
	ConfineFramerate = Values.ConfineFramerate;
	Engine = Values.Engine;
	HotkeyObjects = Values.HotkeyObjects;
	for (std::size_t i = 0; i < HOTKEYS; i++) {
		if (Values.Hotkeys[i].empty())
			continue;
		Hotkeys[i].Assign(Values.Hotkeys[i].c_str());
		HotkeyAutoSend[i] = Values.HotkeyAutoSend[i];
	}
	WindowedX = Values.WindowedMode[0];
	WindowedY = Values.WindowedMode[1];
	WindowedWidth = Values.WindowedMode[2];
	WindowedHeight = Values.WindowedMode[3];
	WindowedMaximized = Values.WindowedMaximized;
	ConsoleHeight = Values.ConsoleHeight;
	for (const patella::settings::TContentWindowValue &Entry : Values.ContentWindows)
		ContentWindows.push_back({Entry.ID, Entry.Size});
	BuddySortmethods = Values.BuddySortmethods;
	BuddyHideOffline = Values.BuddyHideOffline;
	for (const int Dialog : Values.OpenDialogs) {
		// ReadTibiaCfg's duplicate check, on the vector's fields as it reads them (entries an earlier load
		// left count too; in the client TPreferences::Init runs once).
		int i = OpenDialogs.min;
		for (;;) {
			if (i >= OpenDialogs.max) {
				OpenDialogs(NumberOfOpenDialogs) = Dialog;
				NumberOfOpenDialogs++;
				break;
			}
			if (OpenDialogs.entry[i++] == Dialog)
				break;
		}
	}
	LastMotD = Values.LastMotD;
	InfoMessages = Values.InfoMessages;
	InfoMessages860 = Values.InfoMessages860;
	EventMessages = Values.EventMessages;
	StatusMessages = Values.StatusMessages;
	StatusMessages860 = Values.StatusMessages860;
	TimeStamps = Values.TimeStamps;
	TimeStamps860 = Values.TimeStamps860;
	PrivateMessages = Values.PrivateMessages;
	OpenChannels.insert(OpenChannels.end(), Values.OpenChannels.begin(), Values.OpenChannels.end());
	ClassicControl = Values.ClassicControl;
	AutoChaseOff = Values.AutoChaseOff;
	DragFullStacks = Values.DragFullStacks;
	HeldKeyWalking = Values.HeldKeyWalking;
	FloatingWindows = Values.FloatingWindows;
	ActionBar = Values.ActionBar;
	MoreActionBars = Values.MoreActionBars;
	LeftSidePanel = Values.LeftSidePanel;
	RightSidePanel = Values.RightSidePanel;
	ActionBarLocked = Values.ActionBarLocked;
	ActionBarKeys = Values.ActionBarKeys;
	HighlightMouse = Values.HighlightMouse;
	ManaBar = Values.ManaBar;
	HealthCircle = Values.HealthCircle;
	ManaCircle = Values.ManaCircle;
	ClassicClient = Values.ClassicClient;
	ShowFramerate = Values.ShowFramerate;
	ShowPing = Values.ShowPing;
	ServerPing = Values.ServerPing;
	VSync = Values.VSync;
	Antialiasing = Values.Antialiasing;
	// Patella-Plus: a WalkFrameTime outside 0 to MaxWalkFrameTime is taken as the nearer end.
	WalkFrameTime = std::clamp(Values.WalkFrameTime, 0, patella::buildconfig::MaxWalkFrameTime);
	// Patella-Plus: a ClientVersion the client does not speak is taken as 7.72.
	ClientVersion = patella::IsClientVersion(Values.ClientVersion) ? Values.ClientVersion : patella::CLIENT_VERSION_772;
	WasdWalking = Values.WasdWalking;
	RememberLogin = Values.RememberLogin;
	LoginAccount = RememberLogin ? Values.LoginAccount : 0;
	LoginAccountName = RememberLogin ? Values.LoginAccountName : std::string();
	RememberPassword = Values.RememberPassword;
	ForgetPasswords = Values.ForgetPasswords;
	LoginNamePassword = RememberLogin ? Values.LoginNamePassword : std::string();
	LoginPassword = RememberLogin ? Values.LoginPassword : std::string();
	AttackMode = Values.AttackMode;
	ChaseMode = Values.ChaseMode;
	SecureMode = Values.SecureMode;
	for (const patella::settings::TBuddyValue &Entry : Values.Buddies) {
		TBuddy &Buddy = Buddies.emplace_back();
		Buddy.CharacterID = Entry.CharacterID;
		Buddy.Icon = Entry.Icon;
		Buddy.AssignDescriptionRead(Entry.Description.c_str());
		Buddy.Notify = Entry.Notify;
	}
	for (const std::string &Name : Values.White)
		Lists.AddBuddyIgnore(Name.c_str(), true);
	for (const std::string &Name : Values.Ignore)
		Lists.IgnoreName(Name.c_str(), true);
	KnownHints.insert(KnownHints.end(), Values.KnownHints.begin(), Values.KnownHints.end());
	for (const int Hint : Values.KnownTutorialHints)
		AddKnownTutorialHint(Hint);
	ShowNewHints = Values.ShowNewHints;
	LevelBar = Values.LevelBar;
	MagLevelBar = Values.MagLevelBar;
	StaminaBar = Values.StaminaBar;
	ExperienceBar = Values.ExperienceBar; // Patella-Plus: 8.60
	CooldownBar = Values.CooldownBar;     // Patella-Plus: 10.98
	OfflineTrainingBar = Values.OfflineTrainingBar;
	LevelsInConsole = Values.LevelsInConsole;
	LevelsInConsole800 = Values.LevelsInConsole800;
	AmbientLight = std::clamp(Values.AmbientLight, 0, 128);
	SortOrderBuy = std::clamp(Values.SortOrderBuy, 0, 2); // Patella-Plus: 8.60
	SortOrderSell = std::clamp(Values.SortOrderSell, 0, 2);
	BuyWithBackpacks = Values.BuyWithBackpacks;
	IgnoreCapacity = Values.IgnoreCapacity;
	SellEquipped = Values.SellEquipped;
	Mods = Values.Mods; // Patella-Plus
	ModDeveloper = Values.ModDeveloper;
	Skin = Values.Skin;
	for (std::size_t i = 0; i < SKILLS; i++)
		SkillBars[i] = Values.SkillBars[i];
}

// Patella-Plus, not in the original: every option the developer forced (BuildConfig.h) takes its value, whatever the
// file said, and a forced "Remember login" that is off forgets the saved account and password. The getters
// enforce the same values; this makes the members, and so the next save of Patella.ini, agree with them.
void TPreferences::ApplyFixedOptions()
{
	using namespace patella::buildconfig;
	TestServerLogin = Enforce(OptionTestServerLogin, TestServerLogin);
	WindowsMousepointer = Enforce(OptionWindowsMousepointer, WindowsMousepointer);
	LightEffects = Enforce(OptionLightEffects, LightEffects);
	TextualEffects = Enforce(OptionTextualEffects, TextualEffects);
	CreatureInfo = Enforce(OptionCreatureInfo, CreatureInfo);
	NoStretching = Enforce(OptionNoStretching, NoStretching);
	BuddyHideOffline = Enforce(OptionBuddyHideOffline, BuddyHideOffline);
	InfoMessages = Enforce(OptionInfoMessages, InfoMessages);
	InfoMessages860 = Enforce(OptionInfoMessages, InfoMessages860);
	EventMessages = Enforce(OptionEventMessages, EventMessages);
	StatusMessages = Enforce(OptionStatusMessages, StatusMessages);
	StatusMessages860 = Enforce(OptionStatusMessages, StatusMessages860);
	TimeStamps = Enforce(OptionTimeStamps, TimeStamps);
	TimeStamps860 = Enforce(OptionTimeStamps, TimeStamps860);
	PrivateMessages = Enforce(OptionPrivateMessages, PrivateMessages);
	ClassicControl = Enforce(OptionClassicControl, ClassicControl);
	AutoChaseOff = Enforce(OptionAutoChaseOff, AutoChaseOff);
	DragFullStacks = Enforce(OptionDragFullStacks, DragFullStacks);
	HeldKeyWalking = Enforce(OptionHeldKeyWalking, HeldKeyWalking);
	FloatingWindows = Enforce(OptionFloatingWindows, FloatingWindows);
	ActionBar = Enforce(OptionActionBar, ActionBar);
	for (size_t i = 0; i < MoreActionBars.size(); i++)
		MoreActionBars[i] = Enforce(OptionMoreActionBars[i], MoreActionBars[i]);
	LeftSidePanel = Enforce(OptionLeftSidePanel, LeftSidePanel);
	RightSidePanel = Enforce(OptionRightSidePanel, RightSidePanel);
	ActionBarLocked = Enforce(OptionActionBarLocked, ActionBarLocked);
	ActionBarKeys = Enforce(OptionActionBarKeys, ActionBarKeys);
	HighlightMouse = Enforce(OptionHighlightMouse, HighlightMouse);
	ManaBar = Enforce(OptionManaBar, ManaBar);
	HealthCircle = Enforce(OptionHealthCircle, HealthCircle);
	ManaCircle = Enforce(OptionManaCircle, ManaCircle);
	ClassicClient = Enforce(OptionClassicClient, ClassicClient);
	ShowFramerate = Enforce(OptionShowFramerate, ShowFramerate);
	ShowPing = Enforce(OptionShowPing, ShowPing);
	ServerPing = Enforce(OptionServerPing, ServerPing);
	VSync = Enforce(OptionVSync, VSync);
	Antialiasing = Enforce(OptionAntialiasing, Antialiasing);
	WalkFrameTime = Enforce(OptionWalkFrameTime, WalkFrameTime);
	ClientVersion = Enforce(OptionClientVersion, ClientVersion);
	WasdWalking = Enforce(OptionWasdWalking, WasdWalking);
	RememberLogin = Enforce(OptionRememberLogin, RememberLogin);
	if (!RememberLogin) {
		LoginAccount = 0;
		LoginAccountName.clear();
	}
	const bool MaySavePasswords = RememberLogin && Enforce(OptionRememberPassword, true);
	ForgetPasswords = ForgetPasswords || (RememberPassword && !MaySavePasswords);
	RememberPassword = GetRememberPassword();
	if (!MaySavePasswords) {
		DropOldPassword(true);
		DropOldPassword(false);
	}
	AttackMode = Enforce(OptionAttackMode, AttackMode);
	ChaseMode = Enforce(OptionChaseMode, ChaseMode);
	SecureMode = Enforce(OptionSecureMode, SecureMode);
	ShowNewHints = Enforce(OptionShowNewHints, ShowNewHints);
	LevelBar = Enforce(OptionLevelBar, LevelBar);
	MagLevelBar = Enforce(OptionMagLevelBar, MagLevelBar);
	StaminaBar = Enforce(OptionStaminaBar, StaminaBar);
	ExperienceBar = Enforce(OptionExperienceBar, ExperienceBar); // Patella-Plus: 8.60
	CooldownBar = Enforce(OptionCooldownBar, CooldownBar);       // Patella-Plus: 10.98
	OfflineTrainingBar = Enforce(OptionOfflineTrainingBar, OfflineTrainingBar);
	LevelsInConsole = Enforce(OptionLevelsInConsole, LevelsInConsole);
	LevelsInConsole800 = Enforce(OptionLevelsInConsole, LevelsInConsole800);
	AmbientLight = Enforce(OptionAmbientLight, AmbientLight);
	SortOrderBuy = Enforce(OptionSortOrderBuy, SortOrderBuy); // Patella-Plus: 8.60
	SortOrderSell = Enforce(OptionSortOrderSell, SortOrderSell);
	BuyWithBackpacks = Enforce(OptionBuyWithBackpacks, BuyWithBackpacks);
	IgnoreCapacity = Enforce(OptionIgnoreCapacity, IgnoreCapacity);
	SellEquipped = Enforce(OptionSellEquipped, SellEquipped);
	ModDeveloper = Enforce(OptionModDeveloper, ModDeveloper); // Patella-Plus
	if constexpr (IsForced(OptionSkillBars)) {
		for (int i = 0; i < SKILLS; i++)
			SkillBars[i] = (*OptionSkillBars)[i];
	}
}

// Loads the options from Patella.ini; when it has none (no PreferencesVersion
// key), imports Tibia.cfg once: the original's reader (ReadTibiaCfg; the
// defaults without a Tibia.cfg or with one it cannot read), then the options
// go into Patella.ini at once. Tibia.cfg is left as it is.
void TPreferences::Init(TTalkLists &Lists)
{
	using namespace patella::settings;
	SetDefaults(Lists);
	const std::optional<TSettingsFile> File = Load(FileSystem, FileName, NewFileNewline);
	// Patella-Plus, not in the original. Before the options: a file written by hand may hold only these keys.
	if (File) {
		KnownFile = *File;
		for (const std::string &Problem : ReadServerValues(*File, ServerValues))
			patella::log::Warn("{}: {}", FileName, Problem);
	}
	patella::log::Info("login RSA modulus starts with {}", std::string_view(GetRsaModulus()).substr(0, 12));
	if (File && HasPreferences(*File)) {
		TPreferenceValues Values = GetValues(Lists);
		for (const std::string &Problem : ReadPreferences(*File, Values))
			patella::log::Warn("{}: {}", FileName, Problem);
		// A file of version 1 (Windows-1252) is written as version 2 (UTF-8) at the next save.
		if (EncodingOf(*File) == TEncoding::Cp1252)
			patella::log::Info("{}: PreferencesVersion 1 (Windows-1252) read; written as version 2 (UTF-8) at the next save", FileName);
		SetValues(Values, Lists);
		ApplyFixedOptions();
		PreferencesLoaded = true;
		return;
	}
	constexpr const char *ImportFile = patella::buildconfig::ImportFileName;
	const bool Import = ImportFile[0] != '\0' && FileSystem.Exists(ImportFile);
	// Without the file ReadTibiaCfg gives the defaults, which SetDefaults above set already.
	if (Import)
		ReadTibiaCfg(Lists);
	else
		PreferencesLoaded = true;
	ApplyFixedOptions();
	if (Import)
		patella::log::Info("{}: the options imported from {} ({} is not written)", FileName, ImportFile, ImportFile);
	else
		patella::log::Info("{}: no options and no file to import: the default options", FileName);
	SavePreferences(Lists);
}

// Writes the options into Patella.ini (its other keys and lines stay), only after TPreferences::Init loaded them; a
// failure is reported in the log.
bool TPreferences::SavePreferences(TTalkLists &Lists)
{
	using namespace patella::settings;
	if (!PreferencesLoaded)
		return true;
	std::optional<TSettingsFile> File = LoadForUpdate(FileSystem, FileName);
	if (!File) {
		patella::log::Warn("{} cannot be read: the options are not saved", FileName);
		return false;
	}
	// Patella-Plus: only what this client has changed: another client's changes and the player's own stay.
	TSettingsFile Known = KnownFile;
	UpdatePreferences(*File, Known, GetValues(Lists), ServerValues);
	if (Save(FileSystem, FileName, *File)) {
		KnownFile = std::move(Known);
		return true;
	}
	patella::log::Warn("{} cannot be written: the options are not saved", FileName);
	return false;
}

// Frees the message of the day and saves the options (Patella.ini; Tibia.cfg in the original).
void TPreferences::Exit(TTalkLists &Lists)
{
	if (MotD != nullptr)
		delete[] MotD; // Patella-Plus: as it is allocated (the original's free)
	MotD = nullptr;
	SavePreferences(Lists);
}

} // namespace patella
// NOLINTEND(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory)

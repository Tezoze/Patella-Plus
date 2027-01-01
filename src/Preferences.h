// Preferences.h: the options, stored in Tibia.cfg by the original and in Patella.ini by this client (Preferences.cpp).
// The option names in the comments are the keys that the Tibia.cfg loader uses, which give the names of the members.
//
// The data is TPreferences', which TClient owns (Client.h); a caller that holds no reference to it calls
// Preferences() (Client.cpp).

#pragma once

#include "common.h" // IWYU pragma: keep (first: it configures the CRT for the C headers of types/FixedString.h)
#include "types/IndexedVector.h"
#include "platform/FileSystem.h"
#include "settings/PreferenceKeys.h"
#include "types/FixedString.h"
#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

// From the assertions.
inline constexpr int HOTKEYS = 36;
inline constexpr int HOTKEY_LENGTH = 256;
inline constexpr int BUDDYDESCRIPTION_LENGTH = 128;
inline constexpr int SKILLS = 7;

// The fight modes of the combat controls (ATTACK_*, CHASE_*) are in settings/PreferenceKeys.h, because the reader
// of the configuration names them too.

// "FullscreenMode = (Width,Height,Depth)"; the fourth value is not saved.
struct TFullscreenMode {
	int Width;
	int Height;
	int Depth;
	int Frequency;
};

// "ContentWindow = (ID,Size)": the stored size of a side-bar window.
struct TContentWindowSize {
	int ID;
	int Size;
};

// "Buddy = (CharacterID,Icon,Description,Notify)", 0x8c bytes. Notify
// shows "%s has logged in."; CharacterID 0 marks a deleted entry.
struct TBuddy {
	// strcpy(Description, Text) as the original's Tibia.cfg reader wrote it: the text and its NUL within the rest of
	// the entry (Description, Notify and the padding, 132 bytes). A description of 128 characters is kept whole, its
	// NUL in Notify, which the reader sets next, and up to 131 characters the bytes are the original's; a longer one,
	// which the original wrote past the entry, is cut at 131.
	void AssignDescriptionRead(const char *Text) noexcept
	{
		TStringBuffer(reinterpret_cast<char *>(this) + offsetof(TBuddy, Description), sizeof(TBuddy) - offsetof(TBuddy, Description))
			.Assign(Text);
	}
	// The description as a C string, at most its 128 characters (a deliberate difference): one of 128 has no NUL of its
	// own (its 129th byte is Notify), and Tibia.exe's readers read on past it (with Notify set, into the padding and
	// the next entry).
	[[nodiscard]] TFixedString<BUDDYDESCRIPTION_LENGTH + 1> DescriptionText() const noexcept
	{
		TFixedString<BUDDYDESCRIPTION_LENGTH + 1> Text;
		Text.Assign(Description.View());
		return Text;
	}

	int CharacterID;
	int Icon;
	TFixedString<BUDDYDESCRIPTION_LENGTH> Description;
	bool Notify;
};
// AssignDescriptionRead writes through the entry's bytes from Description on: Notify and the padding follow it.
static_assert(sizeof(TBuddy) == 0x8c && offsetof(TBuddy, Description) == 0x08 && offsetof(TBuddy, Notify) == 0x88,
	"TBuddy's layout");

namespace patella {

// The two lists of Talk.cpp that the options hold (Tibia.cfg's White and Ignore): TPreferences reaches them only
// through this, so that it does not depend on Talk. The functions are Talk.h's of the same names.
class TTalkLists {
public:
	TTalkLists() = default;
	TTalkLists(const TTalkLists &) = delete;
	TTalkLists &operator=(const TTalkLists &) = delete;
	TTalkLists(TTalkLists &&) = delete;
	TTalkLists &operator=(TTalkLists &&) = delete;
	virtual void ClearIgnoreList() = 0;
	virtual char *GetBuddyIgnoreText() = 0;
	virtual void AddBuddyIgnore(const char *Addressee, bool Permanent) = 0;
	virtual bool IsPermanentBuddyIgnore(const char *Addressee) = 0;
	virtual char *GetIgnoreListText() = 0;
	virtual void IgnoreName(const char *Addressee, bool Permanent) = 0;
	virtual bool IsPermanentIgnore(const char *Addressee) = 0;

protected:
	~TTalkLists() = default;
};

// Patella-Plus: how 8.00's object hotkeys use their object (Patella.ini's HotkeyObject<N>, Tibia.exe 8.00's numbers).
enum : int { // NOLINT(cppcoreguidelines-use-enum-class): int constants, as the others
	HOTKEY_USE_CROSSHAIRS = 0,
	HOTKEY_USE_TARGET = 1,
	HOTKEY_USE_YOURSELF = 2,
};

// Preferences.cpp's data and functions: the globals of the original are the members, with the same initial values (the
// others 0), and the functions the members of the same names. The ones that reach Talk's lists take them as Lists. The
// files are the platform's (IFileSystem, platform/FileSystem.h; Tibia.cfg's existence; Script.cpp opens the file
// itself).
class TPreferences {
public:
	explicit TPreferences(patella::platform::IFileSystem &FileSystemRef) : FileSystem(FileSystemRef) {}
	TPreferences(const TPreferences &) = delete;
	TPreferences &operator=(const TPreferences &) = delete;
	TPreferences(TPreferences &&) = delete;
	TPreferences &operator=(TPreferences &&) = delete;
	~TPreferences() = default;

	[[nodiscard]] bool GetTestServerLogin() const;
	void SetTestServerLogin(bool Value);
	void SetViewMode(int Value);
	void SetFullscreenMode(const TFullscreenMode *Mode);
	void SetWindowsMousepointer(bool Value);
	void SetLightEffects(bool Value);
	void SetTextualEffects(bool Value);
	void SetCreatureInfo(int Value);
	void SetNoStretching(bool Value);
	void SetDefaultNoStretching(bool Value);
	void SetConfineFramerate(int Value);
	void SetEngine(int Value);
	[[nodiscard]] int GetViewMode() const;
	TFullscreenMode *GetFullscreenMode();
	[[nodiscard]] bool GetWindowsMousepointer() const;
	[[nodiscard]] bool GetLightEffects() const;
	[[nodiscard]] bool GetTextualEffects() const;
	[[nodiscard]] int GetCreatureInfo() const;
	[[nodiscard]] bool GetNoStretching() const;
	[[nodiscard]] int GetConfineFramerate() const;
	[[nodiscard]] int GetEngine() const;
	void SetWindowedMode(int x, int y, int Width, int Height, bool Maximized);
	void GetWindowedMode(int *x, int *y, int *Width, int *Height, bool *Maximized) const;
	void SetConsoleHeight(int Value);
	[[nodiscard]] int GetConsoleHeight() const;
	void SetBuddySortmethods(const int *Methods);
	void GetBuddySortmethods(int *Methods) const;
	void SetBuddyHideOffline(bool Value);
	[[nodiscard]] bool GetBuddyHideOffline() const;
	void ClearOpenDialogs();
	[[nodiscard]] const char *GetMessageOfTheDay() const;
	void SetInfoMessages(bool Value);
	void SetEventMessages(bool Value);
	void SetStatusMessages(bool Value);
	void SetTimeStamps(bool Value);
	void SetPrivateMessages(bool Value);
	[[nodiscard]] bool GetInfoMessages() const;
	[[nodiscard]] bool GetEventMessages() const;
	[[nodiscard]] bool GetStatusMessages() const;
	[[nodiscard]] bool GetTimeStamps() const;
	[[nodiscard]] bool GetPrivateMessages() const;
	void ClearOpenChannels();
	void SetClassicControl(bool Value);
	void SetAutoChaseOff(bool Value);
	[[nodiscard]] bool GetClassicControl() const;
	[[nodiscard]] bool GetAutoChaseOff() const;
	void SetDragFullStacks(bool Value);
	[[nodiscard]] bool GetDragFullStacks() const;
	void SetHeldKeyWalking(bool Value);
	[[nodiscard]] bool GetHeldKeyWalking() const;
	void SetFloatingWindows(bool Value);
	[[nodiscard]] bool GetFloatingWindows() const;
	void SetActionBar(bool Value);
	[[nodiscard]] bool GetActionBar() const;
	// Patella-Plus: those after the first, from 0 on.
	void SetMoreActionBar(size_t Index, bool Value);
	[[nodiscard]] bool GetMoreActionBar(size_t Index) const;
	void SetLeftSidePanel(bool Value);
	[[nodiscard]] bool GetLeftSidePanel() const;
	void SetRightSidePanel(bool Value);
	[[nodiscard]] bool GetRightSidePanel() const;
	void SetActionBarLocked(bool Value);
	[[nodiscard]] bool GetActionBarLocked() const;
	void SetActionBarKeys(bool Value);
	[[nodiscard]] bool GetActionBarKeys() const;
	void SetHighlightMouse(bool Value);
	void SetManaBar(bool Value);
	void SetHealthCircle(bool Value);
	void SetManaCircle(bool Value);
	[[nodiscard]] bool GetHighlightMouse() const;
	[[nodiscard]] bool GetManaBar() const;
	[[nodiscard]] bool GetHealthCircle() const;
	[[nodiscard]] bool GetManaCircle() const;
	void SetClassicClient(bool Value);
	[[nodiscard]] bool GetClassicClient() const;
	void SetShowFramerate(bool Value);
	void SetShowPing(bool Value);
	void SetServerPing(bool Value);
	[[nodiscard]] bool GetShowFramerate() const;
	[[nodiscard]] bool GetShowPing() const;
	[[nodiscard]] bool GetServerPing() const;
	void SetVSync(bool Value);
	[[nodiscard]] bool GetVSync() const;
	void SetWasdWalking(bool Value);
	[[nodiscard]] bool GetWasdWalking() const;
	void SetLogin(bool Remember, int Account);
	[[nodiscard]] bool GetRememberLogin() const;
	[[nodiscard]] int GetLoginAccount() const;
	void SetLoginName(bool Remember, const char *AccountName);
	[[nodiscard]] const char *GetLoginAccountName() const;
	// The passwords themselves are the password store's (LoginPasswords.h).
	void SetRememberPassword(bool Value);
	[[nodiscard]] bool GetRememberPassword() const;
	// The password that an earlier client left in Patella.ini, of the account's name or number; empty: none. It stays there until
	// it is dropped and the options are saved.
	[[nodiscard]] const std::string &GetOldPassword(bool IsOfName) const { return IsOfName ? LoginNamePassword : LoginPassword; }
	void DropOldPassword(bool IsOfName);
	// The saved ones are to be forgotten: the player or this build wants none, and the store hasn't done it yet.
	void SetForgetPasswords(bool Value) { ForgetPasswords = Value; }
	[[nodiscard]] bool GetForgetPasswords() const { return ForgetPasswords; }
	void SetAntialiasing(bool Value);
	[[nodiscard]] bool GetAntialiasing() const;
	[[nodiscard]] int GetWalkFrameTime() const;
	[[nodiscard]] const patella::settings::TServerValues &GetServerValues() const;
	[[nodiscard]] const char *GetRsaModulus() const;
	void SetServer(const char *Address, int Port);              // Patella-Plus
	[[nodiscard]] int GetClientVersion() const;                 // Patella-Plus
	void SetClientVersion(int Version);                         // Patella-Plus
	bool SelectGameData();                                      // Patella-Plus
	bool FindGameFiles();                                       // Patella-Plus
	[[nodiscard]] bool HasGameFolder(int Version);              // Patella-Plus
	[[nodiscard]] std::string GetGameFolder(int Version) const; // Patella-Plus
	bool ChooseGameFiles();                                     // Patella-Plus
	void SetAttackMode(int Value);
	void SetChaseMode(int Value);
	void SetSecureMode(bool Value);
	[[nodiscard]] int GetAttackMode() const;
	[[nodiscard]] int GetChaseMode() const;
	[[nodiscard]] bool GetSecureMode() const;
	void SetShowNewHints(bool Value);
	[[nodiscard]] bool GetShowNewHints() const;
	[[nodiscard]] bool GetLevelBar() const;
	[[nodiscard]] bool GetMagLevelBar() const;
	void SetLevelBar(bool Value);
	void SetMagLevelBar(bool Value);
	[[nodiscard]] bool GetStaminaBar() const;    // Patella-Plus: 8.00
	void SetStaminaBar(bool Value);              // Patella-Plus: 8.00
	[[nodiscard]] bool GetExperienceBar() const; // Patella-Plus: 8.60
	void SetExperienceBar(bool Value);           // Patella-Plus: 8.60
	[[nodiscard]] bool GetCooldownBar() const;   // Patella-Plus: 10.98
	void SetCooldownBar(bool Value);
	[[nodiscard]] bool GetOfflineTrainingBar() const; // Patella-Plus: 10.98
	void SetOfflineTrainingBar(bool Value);
	[[nodiscard]] bool GetLevelsInConsole() const; // Patella-Plus: 8.00
	void SetLevelsInConsole(bool Value);           // Patella-Plus: 8.00
	[[nodiscard]] int GetAmbientLight() const;     // Patella-Plus: 8.00's, 0-128
	void SetAmbientLight(int Value);               // Patella-Plus: 8.00
	// Patella-Plus: 8.60's NPC trade window (NpcTradeWindow.h), its menu's options; a sort order 0-2.
	[[nodiscard]] int GetSortOrderBuy() const;
	void SetSortOrderBuy(int Value);
	[[nodiscard]] int GetSortOrderSell() const;
	void SetSortOrderSell(int Value);
	[[nodiscard]] bool GetBuyWithBackpacks() const;
	void SetBuyWithBackpacks(bool Value);
	[[nodiscard]] bool GetIgnoreCapacity() const;
	void SetIgnoreCapacity(bool Value);
	[[nodiscard]] bool GetSellEquipped() const;
	void SetSellEquipped(bool Value);
	// Patella-Plus: the mods (src/mods). Each entry of the list is "id permission permission", in UTF-8. SetMods is false,
	// and the list as it was, for one that Patella.ini can't hold (settings::ModsValue).
	[[nodiscard]] bool GetModsAllowed() const;
	[[nodiscard]] bool GetModDeveloper() const;
	void SetModDeveloper(bool Value);
	[[nodiscard]] const std::vector<std::string> &GetMods() const;
	[[nodiscard]] bool SetMods(std::vector<std::string> Value);
	// Patella-Plus: the client's modules: whether those of the folder modules run, or the client's own copies.
	[[nodiscard]] bool GetModulesInFolder() const;
	// Patella-Plus: the skin that the player has chosen, by its id; empty: none.
	[[nodiscard]] bool GetSkinsAllowed() const;
	[[nodiscard]] std::string GetSkin() const;
	void SetSkin(std::string Value);
	void SetDefaults(TTalkLists &Lists);
	void SetContentWindowSize(int ID, int Size);
	int GetContentWindowSize(int ID);
	int GetOpenDialogs(int **List);
	int GetOpenChannels(int **List);
	void AddKnownHint(int Hint);
	bool IsKnownHint(int Hint);
	// Patella-Plus: 8.60's tutorial hints the server has sent (Tibia.exe 8.60 FUN_00510280, FUN_005102a0; Tibia.cfg's
	// "KnownTutorialHints = {...}"), 1 to TUTORIALHINTS.
	void AddKnownTutorialHint(int Hint);
	bool IsKnownTutorialHint(int Hint);
	void SetHotkey(int Number, const char *Text, bool AutoSend);
	const char *GetHotkey(int Number, bool *AutoSend) const;
	// Patella-Plus: 8.00's object hotkeys: the object's type (0 none), its data and how it is used (HOTKEY_USE_*).
	void SetHotkeyObject(int Number, int Type, int Data, int UseMode);
	void GetHotkeyObject(int Number, int *Type, int *Data, int *UseMode) const;
	void AddOpenDialog(int Identifier);
	bool SetMessageOfTheDay(const char *Text);
	void AddOpenChannel(int Identifier);
	int FindBuddy(int CharacterID);
	void SetBuddy(int CharacterID, int Icon, const char *Description, bool Notify);
	void DeleteBuddy(int CharacterID);
	int GetBuddyIcon(int CharacterID);
	const char *GetBuddyDescription(int CharacterID);
	bool GetBuddyNotify(int CharacterID);
	[[nodiscard]] bool GetSkillBar(int SkillNumber) const;
	void SetSkillBar(int SkillNumber, bool Value);
	void ReadTibiaCfg(TTalkLists &Lists);
	patella::settings::TPreferenceValues GetValues(TTalkLists &Lists);
	void SetValues(const patella::settings::TPreferenceValues &Values, TTalkLists &Lists);
	// Patella-Plus: the options a developer fixed (BuildConfig.h) take their values, after a load.
	void ApplyFixedOptions();
	// Init, SavePreferences and Exit read and write Patella.ini (settings/PreferenceKeys.h); the
	// client never writes Tibia.cfg. Lists is the one client's TTalk.
	void Init(TTalkLists &Lists);
	bool SavePreferences(TTalkLists &Lists); // false: the file can't be read or written
	void Exit(TTalkLists &Lists);

private:
	// Patella-Plus: the value of what the original doesn't have: nothing in the classic client, unless the developer forces it.
	template <typename T>
	[[nodiscard]] T Addition(const std::optional<T> &Option, const T &Value) const
	{
		return Option ? *Option : GetClassicClient() ? T{}
													 : Value;
	}

	int WindowedWidth = 600; // "WindowedMode = (x,y,Width,Height,Maximized)"
	int WindowedHeight = 400;
	std::array<bool, SKILLS> SkillBars{}; // "SkillBars = {...}"
	bool MagLevelBar{};
	bool StaminaBar{};         // Patella-Plus
	bool ExperienceBar{};      // Patella-Plus: 8.60
	bool CooldownBar{};        // Patella-Plus: 10.98
	bool OfflineTrainingBar{}; // Patella-Plus: 10.98
	bool LevelsInConsole{};    // Patella-Plus
	bool LevelsInConsole800{}; // Patella-Plus: 8.00's
	int AmbientLight{};        // Patella-Plus
	// Patella-Plus: 8.60's NPC trade window.
	int SortOrderBuy{};
	int SortOrderSell{};
	bool BuyWithBackpacks{};
	bool IgnoreCapacity{};
	bool SellEquipped{};
	// Patella-Plus: the mods that are on, and the modules that are off.
	std::vector<std::string> Mods;
	bool ModDeveloper{};
	std::string Skin;
	bool LevelBar{};
	bool ShowNewHints{};
	// NumberOfKnownHints and NumberOfBuddyEntries: KnownHints.size() and Buddies.size().
	bool SecureMode{};
	int ChaseMode{};
	int AttackMode{};
	bool AutoChaseOff{};
	bool ClassicControl{};
	bool DragFullStacks{};                // Patella-Plus, not in the original
	bool HeldKeyWalking{true};            // Patella-Plus, not in the original
	bool FloatingWindows{true};           // Patella-Plus, not in the original
	bool ActionBar{};                     // Patella-Plus, not in the original
	std::array<bool, 8> MoreActionBars{}; // Patella-Plus, not in the original
	bool LeftSidePanel{};                 // Patella-Plus, not in the original
	bool RightSidePanel{};                // Patella-Plus, not in the original
	bool ActionBarLocked{};               // Patella-Plus, not in the original, as the next five
	bool ActionBarKeys{true};
	bool HighlightMouse{};
	bool ManaBar{};
	bool HealthCircle{};
	bool ManaCircle{};
	bool ClassicClient{};
	bool ShowFramerate{};
	bool ShowPing{};
	bool ServerPing{};
	bool VSync{};
	bool WasdWalking{};  // Patella-Plus, not in the original: W, A, S and D walk, the console's line is off
	bool Antialiasing{}; // Patella-Plus, not in the original: stretched pictures are smoothed
	int WalkFrameTime{}; // Patella-Plus, not in the original: the shortest time a walking frame is shown (ms, 0: original)
	int ClientVersion{}; // Patella-Plus, not in the original: 772 or 800 (ClientVersion.h)
	// Patella-Plus, not in the original: the login window's saved account (0 and empty without).
	bool RememberLogin{};
	int LoginAccount{};
	std::string LoginAccountName; // 8.60's account name, kept apart from LoginAccount (7.72's and 8.00's number)
	bool RememberPassword{};
	bool ForgetPasswords{};
	std::string LoginNamePassword; // GetOldPassword's
	std::string LoginPassword;
	// NumberOfOpenChannels: OpenChannels.size().
	bool PrivateMessages{};
	bool TimeStamps{};
	bool TimeStamps860{}; // Patella-Plus: 8.60's
	bool StatusMessages{};
	bool StatusMessages860{}; // Patella-Plus: 8.60's
	bool EventMessages{};
	bool InfoMessages{};
	bool InfoMessages860{};    // Patella-Plus: 8.60's
	char *MotD = nullptr;      // text of the message of the day
	int LastMotD{};            // its number
	int NumberOfOpenDialogs{}; // "OpenDialogs = ..."
	bool BuddyHideOffline{};
	std::array<int, 3> BuddySortmethods{};
	// NumberOfContentWindows: ContentWindows.size().
	int ConsoleHeight{};
	bool WindowedMaximized{};
	std::array<bool, HOTKEYS> HotkeyAutoSend{};                 // saved as a '\n' after the text
	std::array<TFixedString<HOTKEY_LENGTH>, HOTKEYS> Hotkeys{}; // "Hotkey = (Number,Text)"
	std::array<std::array<int, 3>, HOTKEYS> HotkeyObjects{};    // Patella-Plus: type, data, use mode
	int Engine{};                                               // -1 = not chosen
	int ConfineFramerate{};
	int NoStretching{}; // 0 or 1, 2 = not set yet
	int CreatureInfo{};
	bool TextualEffects{};
	bool LightEffects{};
	bool WindowsMousepointer{};
	TFullscreenMode FullscreenMode{}; // Width 0 = not set
	int ViewMode{};
	bool TestServerLogin{};   // "TestServer = yes"
	bool PreferencesLoaded{}; // set by Init; SavePreferences writes only then
	int WindowedX{};
	int WindowedY{};
	// The original's vector<T>(0, 9, 10) each, with the counts above: the lists that append at their count and read
	// below it are std::vectors, their size the count. OpenDialogs stays a TIndexedVector: ReadTibiaCfg's duplicate
	// check reads its entries from min to max - 1, the init fill (-1) and the entries past NumberOfOpenDialogs that
	// ClearOpenDialogs left.
	std::vector<TContentWindowSize> ContentWindows; // "ContentWindow = (...)"
	TIndexedVector<int> OpenDialogs{0, 9, 10, -1};
	std::vector<int> OpenChannels; // "OpenChannel = ..."
	std::vector<TBuddy> Buddies;   // "Buddy = (...)", deleted entries included
	std::vector<int> KnownHints;   // "KnownHints = {...}"
	// Patella-Plus: 8.60's, without duplicates.
	std::vector<int> KnownTutorialHints;

	patella::platform::IFileSystem &FileSystem;
	patella::settings::TServerValues ServerValues; // Patella-Plus, not in the original
	patella::settings::TSettingsFile KnownFile;    // Patella-Plus: Patella.ini as this client last read or wrote it
	// Not the original's: GetBuddyDescription's text, the entry's description with a NUL.
	TFixedString<BUDDYDESCRIPTION_LENGTH + 1> BuddyDescription{};

	// SetDefaults clears HotkeyAutoSend with a memset over its size.
	static_assert(sizeof(HotkeyAutoSend) == HOTKEYS, "HotkeyAutoSend");
};

} // namespace patella

// The one client's preferences (Client.cpp).
patella::TPreferences &Preferences();

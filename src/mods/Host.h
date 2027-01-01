// Host.h: runs the mods and the client's own modules: starting and stopping them, their events, keys, timers and stored values.
// Portable: the standard library, and Luau in Host.cpp. Storage.h has the stored values, ModuleSet.h what the modules share.

#pragma once

#include "mods/Machine.h"
#include "mods/ModGame.h"
#include "mods/ModWindows.h"
#include "mods/ModuleSet.h"
#include "mods/Mods.h"
#include "mods/Package.h"
#include "mods/Files.h"
#include "mods/Skins.h"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <expected>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace patella::mods {

struct TApiEntry;

struct THostFolders {
	std::filesystem::path Mods, Data, Modules, Skins = {};
};

// What the player chose. ClientGame.cpp has it over Preferences(), the tests in memory.
class THostSettings {
public:
	THostSettings() = default;
	virtual ~THostSettings() = default;
	THostSettings(const THostSettings &) = delete;
	THostSettings &operator=(const THostSettings &) = delete;

	virtual bool Allowed() = 0; // asked in each pass
	virtual bool Developer() = 0;
	virtual std::vector<std::string> Mods() = 0; // the mods that are on, each as "id permission permission"
	virtual void SetMods(const std::vector<std::string> &Entries) = 0;
	virtual bool OwnModulesOnly() = 0; // the folder modules/ is never touched; asked once
	virtual bool SkinsAllowed() { return true; }
	virtual std::string Skin() { return {}; } // an id, or empty; asked once
	virtual void SetSkin(const std::string & /*Id*/) {}
	virtual std::string NeededSkin() { return {}; } // an id: seen instead of the player's, whose choice stays; asked in each pass
};

// The word of TalkWords and TextWords for a mode of Talk.h, or an empty one. Here for ClientGame.cpp, which can compare them
// with the names of Talk.h.
[[nodiscard]] constexpr std::string_view TalkWord(int Mode)
{
	switch (Mode) {
	case 1: return "say";
	case 2: return "whisper";
	case 3: return "yell";
	case 4: return "private";
	case 5:  // TALK_CHANNEL_CALL
	case 12: // TALK_ORANGE_CHANNELCALL
	case 29: // TALK_CHANNEL_MESSAGE
		return "channel";
	case 6: // TALK_GAMEMASTER_REQUEST, _ANSWER, TALK_PLAYER_ANSWER: the talk about a report
	case 7:
	case 8:
	case 9: // TALK_GAMEMASTER_BROADCAST, _CHANNELCALL, _MESSAGE
	case 10:
	case 11:
	case 13: // TALK_ANONYMOUS_BROADCAST, _CHANNELCALL, _MESSAGE
	case 14:
	case 15:
		return "gamemaster";
	case 16: // TALK_ANIMAL_LOW, _LOUD
	case 17:
		return "monster";
	case 27: // TALK_NPC_TO, _FROM
	case 28:
		return "npc";
	default: return {};
	}
}

[[nodiscard]] constexpr std::string_view TextWord(int Mode)
{
	switch (Mode) {
	case 18: return "admin";
	case 19: return "event";
	case 20: return "eventStatus";
	case 21: return "status";
	case 22: return "info";
	case 23: return "statusOnly";
	case 24: return "blue";
	case 25: return "red";
	default: return {};
	}
}

class THost final : public IMods {
public:
	THost(IModGame &InGame, IModWindows &InWindows, TDeepStack InDeepStack, THostFolders InFolders, THostSettings &InSettings, TModuleParts InParts = {});
	~THost() override;

	void Update() override;
	void Settle() override;
	void Stop() override;
	void Close() noexcept override; // the modules end; the windows are the caller's
	void Abandon() noexcept override;
	bool TakeKey(int Code, bool Repeat) override { return TakeKeyFor(Code, Repeat, false); }
	bool TakeModuleKey(int Code, bool Repeat) override { return TakeKeyFor(Code, Repeat, true); }
	bool TakeNextKey(int Code) override;
	void Talk(int Mode, const char *Speaker, int Level, int Channel, const char *Text) override;
	void ServerText(int Mode, const char *Text) override;
	std::vector<TModInfo> List() override;
	std::string Folder() override;
	void SetOn(const std::string &Id, bool On) override;
	void Reload(const std::string &Id) override;
	void ShowWindows(const std::string &Id) override;
	std::vector<TModEntry> MenuEntries(std::string_view Menu) override;
	void ChooseEntry(int Number, TTarget Target) override { Answer(Number, std::move(Target)); }
	void Picked(TTarget Target) override { Answer(std::exchange(Picking, 0), std::move(Target)); }
	const std::vector<TMark> &Marks() override;
	unsigned MarksVersion() override { return static_cast<void>(Marks()), LastMarks; }
	std::optional<TJson> SettingsOf(const std::string &Id) override;
	std::string ChangeSettings(const std::string &Id, const TJson &Values) override;
	TSkinList Skins() override;
	void SelectSkin(const std::string &Id) override;
	void MakeSkin() override;
	bool HasTopBar() const override { return UsedSkin.Layout == ModernLayout && Set != nullptr; }

	[[nodiscard]] std::size_t Machines() const; // one for each mod, and one for all modules
	// Of the modules that run, until the next Update or Close; or nullptr.
	[[nodiscard]] ui::IScreen *Screen() const { return Set == nullptr || Abandoned ? nullptr : Set->Screen.get(); }

private:
	class TMod;
	struct TKept;
	class TSight;
	class TCalling;
	class TMakingRoom;
	using TPush = std::function<int(lua_State *)>; // puts the arguments of a call on the stack

	enum class TSession {
		Outside, // not in the game, or its first values haven't arrived
		Inside,
		Left, // Stop was called, and the game doesn't show it yet
	};
	// What the press that a handler answers may still do.
	enum class TPressState { None,
		Fresh,
		Closing, // bags and trades: more of them
		Used };
	struct TPress {
		TMod *Mod; // nullptr: a module that is gone
		int Connection;
		int Code; // of the key
	};
	// Something that the server showed, on its way to the mods.
	struct TLine {
		const TApiEntry *Event;
		TPush Push;
	};
	// The player's answer to a hook, on its way to the mod.
	struct TAnswer {
		int Hook;
		std::shared_ptr<const TTarget> Target; // nullptr: of a button
	};
	// Something that happened on the modules' screen, on its way to one handler.
	struct TScreenEvent {
		TMod *Mod;
		int Handler; // its number; 0: an action that a file names
		std::shared_ptr<const ui::TNodeEvent> Event;
		std::shared_ptr<TPressState> Press; // all handlers of one click share it
	};
	// A line that a starting set wanted to show.
	struct THeldLine {
		std::string Text;
		bool IsError, InChat;
	};
	struct TLogin {
		std::uint32_t Id = 0;
		std::string Name, World;
	};
	struct TReason {
		std::string Text;
		bool IsError; // false: the player switched the mod off
	};
	struct TWatched {
		std::filesystem::path Folder;
		std::string Name;
		std::vector<TStamp> Files;
	};
	// What was asked for from outside.
	struct TRequest {
		enum class TKind { On,
			Off,
			Reload,
			ShowWindows,
			Stop,
			Close } Kind;
		std::string Id;
	};

	template <typename TJob>
	void Run(TJob Job);
	void Ask(TRequest::TKind Kind, const std::string &Id);
	void FulfilRequests();
	void Fulfil(const TRequest &Request);
	std::optional<std::vector<std::string>> ChangeSettings(const std::string &Id, bool On);

	void Pass();
	void FollowSkin();
	[[nodiscard]] std::string UseSkin(const TSkinFiles &Its);
	[[nodiscard]] std::string Reskin(const std::string &Text);
	void FollowGame();
	[[nodiscard]] bool IsOtherLogin();
	void NoteLogin();
	void Begin();
	void End(bool Tell);
	void LookForChanges();
	void Watch(const std::string &Id, const std::filesystem::path &Folder, const std::string &Name);
	void StartMods();
	void Start(const std::string &Id, const std::vector<TPackage> &Packages, const std::vector<std::string> &Entries);
	void Finish(TMod &Mod) noexcept;
	void Keep(TKept &Kept) noexcept;

	void PrepareModules();
	void LookAtModules();
	[[nodiscard]] bool StartModules(TModuleShelf::TWhy Why, bool IsRetry);
	void GiveUp(TModuleFault Fault, std::vector<TModuleShelf::TLine> &Lines);
	[[nodiscard]] bool RepairModules(const TModuleFault &Fault, std::vector<TModuleShelf::TLine> &Lines);
	[[nodiscard]] std::optional<TModuleFault> TryModules(const TModulePlan &Plan);
	void TakeOver(TModulePlan Plan);
	[[nodiscard]] std::expected<std::string, std::string> StyleOf(const TModulePlan &Plan) const;
	[[nodiscard]] std::string UseStyle(const std::string &Text);
	void TakeStyleBack();
	void RestyleWindows() noexcept;
	void DropNewcomers() noexcept;
	void ShowHeld();
	void EndModules() noexcept;
	void EnterGame();
	void LeaveGame();
	void TakeScreenEvents(TModuleSet &Its, std::deque<TScreenEvent> &To);
	enum class TOnly { Sizes,
		Others };
	void DeliverScreenEvents(TOnly Only);
	[[nodiscard]] static TPush PushOf(const TScreenEvent &Its);
	[[nodiscard]] static TPush PushOfClaim(bool IsOpen, const std::optional<TPartPlace> &Place, const std::string &Name);
	void UpdateScreen();
	void TellDialog();
	[[nodiscard]] TPush PushOfDialog(const TDialogView &View) const;
	[[nodiscard]] std::string UnclaimedDialog(const TModulePlan &Plan, std::string &Owner) const;

	void SettleNow();
	[[nodiscard]] bool SettleWithin();
	void TakeParts(bool IsOwn = false);
	void GiveParts();
	bool TakeKeyFor(int Code, bool Repeat, bool OnlyModules);
	void RepeatKey(int Code);
	void TellParts(bool IsOfEnded = false);
	void TellReplaced(); // the windows that mods make in place of the modules'
	void TellLast();
	[[nodiscard]] bool WaitsForGame(TModuleSet &Its);
	static void QueuePart(TMod &Mod, const TPartsBook::TNews &News, const char *Event);
	[[nodiscard]] TModuleFault FaultOf(const std::string &Owner, std::string Text, std::vector<std::string> Stack = {}) const;
	[[nodiscard]] std::optional<TModuleFault> StartCall(TMod &Mod, int Handler, const TPush &Push);
	[[nodiscard]] std::optional<TModuleFault> LayOut();
	void Tell(std::string_view Text, bool IsError, bool InChat) noexcept;
	void Tell(const std::vector<TModuleShelf::TLine> &Its);
	void TellOfModules();
	void DescribeModules(std::vector<TModInfo> &Out) const;
	[[nodiscard]] static std::string KeysOf(const TMod &Mod);

	void SaveUnsaved();
	void SaveOne(double Now);
	void Save(TKept &Kept, int Tries) noexcept;
	void SwitchOff(TMod &Mod, std::string_view Reason);
	void DeliverPresses();
	void Answer(int Hook, std::optional<TTarget> Target) noexcept;
	void DeliverAnswers();
	[[nodiscard]] TMod *OwnerOf(int Hook) const;
	void FindButtonChanges(TMod &Mod);
	bool RunOwnKey(int Code);
	[[nodiscard]] double CountPages();
	void TakeWindowEvents();
	void DeliverWindowEvents();
	void DeliverLines();
	void DeliverEvents(TMod &Mod);
	void TellOfLost(TMod &Mod);
	void FindOptionChanges(TMod &Mod);
	void FindBlink(TMod &Mod);
	void FindOpenChanges(TMod &Mod);
	void FindChatChanges(TMod &Mod, TSight &Sight);
	void FindChanges(TMod &Mod, TSight &Sight);
	template <auto Number, typename TViews, typename TDifference>
	static void QueueDifferences(TMod &Mod, const TApiEntry &Event, TViews &Seen, const TViews &Now, TDifference Difference);
	void RunTimers(TMod &Mod, double Now);
	void QueueLine(const TApiEntry &Event, TPush Push);

	[[nodiscard]] bool MayCall(const TMod &Mod) const;
	std::optional<TError> Invoke(TMod &Mod, int Handler, const TPush &Push);
	void Judge(TMod &Mod, const std::optional<TError> &Error, const void *Function = nullptr);
	void Count(TMod &Mod);
	bool Call(TMod &Mod, int Handler, const TPush &Push, bool IsPress, TPressState *Shared = nullptr); // true: it failed, and not by a refusal
	void Limit(TMod &Mod, double Now);
	void LimitAll(double Now);
	[[nodiscard]] TMod *Find(std::string_view Id) const;
	[[nodiscard]] TModInfo Describe(const TPackage &Found, const TMod *Running, const std::vector<std::string> &Entries) const;
	[[nodiscard]] std::string CaughtText() noexcept;
	void Print(std::string_view Name, std::string_view Text, bool IsError) noexcept;
	void PrintError(std::string_view Name, std::string_view Text, const std::vector<std::string> &Stack) noexcept;

	IModGame &Game;
	IModWindows &Windows;
	TDeepStack DeepStack;
	THostFolders Folders;
	THostSettings &Settings;
	TModuleParts Parts;

	TSession Session = TSession::Outside;
	std::vector<std::unique_ptr<TMod>> Mods;                            // the modules first; those that are over stay until the end of the pass
	std::vector<TKept> Unsaved;                                         // values of mods that ended, whose last save failed
	std::deque<std::string> Starting;                                   // ids
	std::string CharacterFile;                                          // of the character in the game, from the first start on
	TLogin Login;                                                       // as CharacterFile
	std::map<std::string, TReason, std::less<>> Reasons;                // by id: why a mod that is on doesn't run
	std::map<std::string, std::vector<std::string>, std::less<>> Shown; // by id: the permissions that List gave last
	bool IsDeveloper = false;                                           // in this pass
	std::map<std::string, TWatched, std::less<>> Watched;               // by id: in developer mode, those that run or that an error stopped
	double NextLook = 0;                                                // at their files
	static constexpr double NoLimit = 1e9;
	double AllLeft = NoLimit; // milliseconds for the calls of all mods in this pass
	std::size_t FirstMod = 0; // whose turn it is to be the first
	std::vector<TPress> Presses;
	int HeldKey = 0;                        // the last key that was pressed, if a mod got it
	std::vector<TWindowEvent> WindowEvents; // actions and closed windows that wait
	std::vector<TLine> Lines;
	std::vector<TAnswer> Answers;
	int LastHook = 0;       // the numbers of entries, buttons and picks are the host's: each is used once
	int Picking = 0;        // the hook that waits for the player's click
	int ButtonsVersion = 0; // another one: ui.modButtons has changed
	std::vector<TMark> AllMarks;
	bool HaveMarksChanged = false;
	unsigned LastMarks = 0; // counts their changes
	std::deque<TRequest> Requests;
	bool HaveModsBegun = false; // in this game
	bool ModsWait = false;      // they will, and the lines wait for them

	std::unique_ptr<TModuleShelf> Shelf;          // from the first pass on, where there are modules
	std::shared_ptr<TModuleSet> Set;              // the one that runs; each of its modules has it, too
	std::shared_ptr<TModuleSet> NewSet;           // the one that starts,
	std::vector<std::unique_ptr<TMod>> Newcomers; // its modules,
	std::vector<THeldLine> Held;                  // what they showed,
	std::deque<TScreenEvent> NewScreenEvents;     // and what they haven't heard yet
	std::string Style, NewStyle, UsedStyle;       // what all pages begin with: of the set that runs, of that which starts, and now
	bool HasLostStyle = false;                    // Style isn't in use, for want of memory
	std::optional<TModuleShelf::TWhy> Wish;       // a new set is wanted
	std::optional<TModuleFault> Fault;            // of the one that runs
	double NextModuleLook = 0, NextStart = 0;
	std::optional<double> LastRepair;              // of a screen that failed without a changed module
	std::optional<double> NextRepair;              // where none runs, for its fault: when to try again
	std::optional<std::string> Skin;               // the one that the player has chosen, once Patella.ini was read
	bool HasSkins = false;                         // SkinsAllowed of the last pass
	std::string NeededSkin;                        // the settings' of the last pass
	bool WantsSkin = false;                        // it is read again
	TSkinFiles UsedSkin;                           // what is seen of it
	std::string SkinProblem;                       // why nothing is
	int SkinVersion = 0;                           // of the game, when it was read
	std::optional<std::vector<TStamp>> SkinStamps; // in developer mode
	double NextSkinLook = 0;
	std::string LastEnd;                            // that fault, which was told
	std::set<std::string, std::less<>> ToldModules; // whose errors the player has read in this game
	bool ToldOfFolder = false;                      // that modules/ can't be read
	int ModulesVersion = 0;                         // of the game, when they started
	bool IsClosed = false;
	std::deque<TScreenEvent> ScreenEvents;
	std::shared_ptr<TPressState> LastClick;
	TDialogState KeptOf; // what the player has typed in the dialog of this number
	TJson KeptValues;
	TPartsBook Book;        // what is open in the client
	int LastWindow = 0;     // TPartsBook::WindowNumber, the last time that somebody asked,
	double WindowSince = 0; // and when it became that
	bool IsSettling = false;
	double WithinMs = 0;       // that a mod's call has waited for the modules
	bool HasLostParts = false; // at the last take-over
	unsigned Calls = 0;        // into the modules, while it settles

	TMod *Calling = nullptr; // whose code runs now
	std::string Judged;      // the last error of modules.call in the running call
	bool Busy = false;       // inside Run
	bool Fulfilling = false;
	bool Abandoned = false;
	bool ToldOfLines = false, ToldOfGame = false; // once in each game
};

} // namespace patella::mods

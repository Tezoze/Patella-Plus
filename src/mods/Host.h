// Host.h: runs the mods: starting and stopping them, their events, keys, timers and stored values. Portable: the standard
// library, and Luau in Host.cpp. Storage.h has the stored values.

#pragma once

#include "mods/Machine.h"
#include "mods/ModGame.h"
#include "mods/ModWindows.h"
#include "mods/Mods.h"
#include "mods/Package.h"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace patella::mods {

struct TApiEntry;

struct THostFolders {
	std::filesystem::path Mods, Data;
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
	THost(IModGame &InGame, IModWindows &InWindows, TDeepStack InDeepStack, THostFolders InFolders, THostSettings &InSettings);
	~THost() override;

	void Update() override;
	void Stop() override;
	void Close() noexcept override {} // the windows are the caller's
	void Abandon() noexcept override;
	bool TakeKey(int Code, bool Repeat) override;
	void Talk(int Mode, const char *Speaker, int Level, int Channel, const char *Text) override;
	void ServerText(int Mode, const char *Text) override;
	std::vector<TModInfo> List() override;
	std::string Folder() override;
	void SetOn(const std::string &Id, bool On) override;
	void Reload(const std::string &Id) override;
	void ShowWindows(const std::string &Id) override;

	[[nodiscard]] std::size_t Machines() const { return Mods.size(); }

private:
	class TMod;
	struct TKept;
	class TSight;
	class TCalling;
	using TPush = std::function<int(lua_State *)>; // puts the arguments of a call on the stack

	enum class TSession {
		Outside, // not in the game, or its first values haven't arrived
		Inside,
		Left, // Stop was called, and the game doesn't show it yet
	};
	struct TPress {
		TMod *Mod;
		int Connection;
	};
	// Something that the server showed, on its way to the mods.
	struct TLine {
		const TApiEntry *Event;
		TPush Push;
	};
	// One file of a mod, for developer mode.
	struct TStamp {
		std::filesystem::path File;
		std::uintmax_t Size;
		std::filesystem::file_time_type Changed;
		bool operator==(const TStamp &) const = default;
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
			Stop } Kind;
		std::string Id;
	};

	template <typename TJob>
	void Run(TJob Job);
	void Ask(TRequest::TKind Kind, const std::string &Id);
	void FulfilRequests();
	void Fulfil(const TRequest &Request);
	std::optional<std::vector<std::string>> ChangeSettings(const std::string &Id, bool On);

	void Pass();
	void Begin();
	void End(bool Tell);
	void LookForChanges();
	void Watch(const std::string &Id, const std::filesystem::path &Folder, const std::string &Name);
	[[nodiscard]] static std::optional<std::vector<TStamp>> StampsOf(const std::filesystem::path &Folder);
	void StartMods();
	void Start(const std::string &Id, const std::vector<TPackage> &Packages, const std::vector<std::string> &Entries);
	void Finish(TMod &Mod);
	void SaveUnsaved();
	void SaveOne(double Now);
	void Save(TKept &Kept, int Tries) noexcept;
	void SwitchOff(TMod &Mod, std::string_view Reason);
	void DeliverPresses();
	[[nodiscard]] double CountPages();
	void TakeWindowEvents();
	void DeliverWindowEvents();
	void DeliverLines();
	void DeliverEvents(TMod &Mod);
	void FindChanges(TMod &Mod, TSight &Sight);
	template <auto Number, typename TViews, typename TDifference>
	static void QueueDifferences(TMod &Mod, const TApiEntry &Event, TViews &Seen, const TViews &Now, TDifference Difference);
	void RunTimers(TMod &Mod, double Now);
	void QueueLine(const TApiEntry &Event, TPush Push);

	[[nodiscard]] bool MayCall(const TMod &Mod) const;
	void Call(TMod &Mod, int Handler, const TPush &Push, bool IsPress, bool *IsUsed = nullptr);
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

	TSession Session = TSession::Outside;
	std::vector<std::unique_ptr<TMod>> Mods;                            // those that are over stay until the end of the pass
	std::vector<TKept> Unsaved;                                         // values of mods that ended, whose last save failed
	std::deque<std::string> Starting;                                   // ids
	std::string CharacterFile;                                          // of the character in the game, from the first mod's start on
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
	std::deque<TRequest> Requests;
	TMod *Calling = nullptr; // whose code runs now
	bool Busy = false;       // inside Run
	bool Fulfilling = false;
	bool Abandoned = false;
	bool ToldOfLines = false, ToldOfGame = false; // once in each game
};

} // namespace patella::mods

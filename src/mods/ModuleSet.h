// ModuleSet.h: the client's own modules, which run together in one machine with one screen: in which order they start, whose
// files run (the player's or the client's own copy), who is to blame when something fails, and what one running set of them
// shares. Host.h runs their code. Portable: the standard library, and Luau in ModuleSet.cpp.

#pragma once

#include "mods/Api.h"
#include "mods/ClientApi.h"
#include "mods/ClientParts.h"
#include "mods/Files.h"
#include "mods/Machine.h"
#include "mods/ModuleFolder.h"
#include "mods/OwnModules.h"
#include "mods/Package.h"
#include "ui/Screen.h"

#include <expected>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace patella::mods {

// Makes the screen: it, or the module in its place, always runs.
inline constexpr std::string_view ScreenModule = "game_interface";
inline constexpr std::string_view StartModule = "client_start"; // what is seen before the game

// Whether it, or the module in its place, always runs: the screen, and those that show what the client asks.
[[nodiscard]] bool IsAlwaysNeeded(std::string_view Id);

// What the client gives for its modules, and a test instead of it. Without MakeScreen there are no modules.
struct TModuleParts {
	std::span<const TOwnFile> Own; // OwnFiles(); outlives the host
	std::function<std::expected<std::unique_ptr<ui::IScreen>, std::string>()> MakeScreen = {};
	std::function<std::string(std::string_view)> SetBaseStyle = {};   // ui::SetBaseStyle; none: all pages do without
	std::function<std::string(std::string_view)> SetSkinStyle = {};   // ui::SetSkinStyle; none: there are no skins
	std::function<std::string(std::string_view)> SetSkinPicture = {}; // the bytes of a PNG, or empty for none; the answer is what is wrong
	IClientParts *Client = nullptr;                                   // outlives the host; nullptr: no part is open, and nobody hears of the modules' wishes
};

// The ids in the order in which the modules start: what one needs comes before it, else they go by name. The error is a text for
// the player.
[[nodiscard]] std::expected<std::vector<std::string>, std::string> LoadOrder(std::span<const TPackage> Packages);

// A module that is to run. All ids here are without the "@".
struct TModule {
	std::string Id;
	TPackage Package;
	std::shared_ptr<IPackageFiles> Files;
	bool IsInFolder = false; // it runs from modules/, not from the client's copy
	bool IsChanged = false;  // and is not as the client has it
};

// What went wrong while a set started or ran.
struct TModuleFault {
	std::vector<std::string> Modules; // those at fault, where that is known
	std::string Owner;                // else whose code ran, if any did
	std::string Text;
	std::vector<std::string> Stack;
	bool IsNoMemory = false; // of the client: nobody's fault, and another try may do
};

// What the State says of a module instead of "runs".
struct TModuleNote {
	std::string Text;
	bool IsError = false; // it doesn't run as the player saved it
};

struct TModulePlan {
	std::vector<TModule> Modules;                             // in their order
	std::map<std::string, std::string, std::less<>> Replaced; // by id: the module in its place
	std::map<std::string, TModuleNote, std::less<>> Notes;    // by id
	std::optional<TModuleFault> Fault;                        // then it can't run

	[[nodiscard]] const TModule *Find(std::string_view Id) const;
};

// The folder modules/ and the client's copies: which modules there are, which of them run, and why not the others. A module that
// fails is left out or replaced by the client's own until its files are saved again. A start is Begin, then Plan and Blame
// in turn until a plan runs or Blame gives up, and Accept in the first case.
class TModuleShelf {
public:
	enum class TWhy {
		Asked, // the first start, a wish of the player, another version of the client
		Saved, // files changed: what was refused before gets another chance
		Failed // the running modules
	};
	enum class TNews { None,
		Styles,
		Files };
	enum class TAnswer {
		Again,   // with another plan
		KeepOld, // the set that runs is better than what the new files make
		Nothing  // there is no one left to blame
	};
	// A line for the player.
	struct TLine {
		std::string Module, Text;
		std::vector<std::string> Stack;
	};

	TModuleShelf(std::filesystem::path InFolder, std::span<const TOwnFile> InOwn) : Folder(std::move(InFolder)), Own(InOwn) {}

	// Brings the folder up to date. OwnOnly: nothing in it is ever touched, and the client's copies run.
	void Open(bool OwnOnly);
	void SetOff(std::vector<std::string> Ids) { Off = std::set<std::string, std::less<>>(Ids.begin(), Ids.end()); }

	// What has changed since the last look or start. A folder that can't be read now counts as it was.
	[[nodiscard]] TNews Look();

	// False: modules/ can't be read, and what runs from it is better than what could start. Nothing has changed.
	[[nodiscard]] bool Begin(TWhy InWhy);
	// After a look or Begin: the modules whose folder can't be read, once each until it can.
	[[nodiscard]] std::vector<TLine> TakeLocked();
	// After Begin: files of the modules that run were saved since they started.
	[[nodiscard]] bool HasNewer() const;
	[[nodiscard]] TModulePlan Plan() const;
	// HasRunning: a set runs on if this one doesn't start. Lines gets what the player should hear.
	[[nodiscard]] TAnswer Blame(const TModuleFault &Fault, const TModulePlan &Plan, bool HasRunning, std::vector<TLine> &Lines);
	// Where it throws, all is as it was.
	void Accept(TModulePlan Plan);
	void Cancel() noexcept { Refused = std::move(Before); } // instead of Accept, where the client had no memory for it
	// The plan that Accept got last.
	[[nodiscard]] const TModulePlan &Running() const { return Accepted; }
	// Nothing runs, and why.
	void End(std::string Reason);

	// An own copy that fails can't be replaced. True: nobody needs this one, and it is left out from the next plan on.
	bool LeaveOut(const std::string &Id, const std::string &Text, std::vector<TLine> &Lines);
	void SetError(const std::string &Id, std::string Text) { Accepted.Notes.insert_or_assign(Id, TModuleNote{std::move(Text), true}); }
	// The modules that run and have new styles or pictures.
	[[nodiscard]] std::vector<std::string> HaveNewStyles() const;
	// After the pages have read them again: what was wrong with them.
	void Restyled(const std::vector<std::string> &Problems, std::vector<TLine> &Lines);

	// The player wants it to run again, whatever it did.
	void Forgive(const std::string &Id) { Refused.erase(Id); }
	void ForgiveAll() { Refused.clear(); }
	// Not empty: why not.
	[[nodiscard]] std::string Restore(const std::string &Id);

	// For the Mods page.
	struct TShown {
		TPackage Package;
		std::string State, Remark;
		bool IsOn = false, CanRestore = false;
		bool IsOwn = false;    // the client has one of this name
		bool IsAbsent = false; // the player removed it, or the folder is no module's: nothing to switch
		bool IsError = false;  // it is on, but doesn't run as the player saved it
	};
	[[nodiscard]] std::vector<TShown> List() const;
	// Whether any set runs; else each module that is on has the same State, which says why.
	[[nodiscard]] bool AnyRuns() const { return IsRunning; }
	// modules/ is there, but could not be read at the last start.
	[[nodiscard]] bool IsFolderLocked() const;

private:
	using TStamps = std::map<std::string, std::vector<TStamp>, std::less<>>; // by id
	struct TRefusal {
		bool IsOut;       // it doesn't run at all; else the client's copy does
		std::string Note; // for its State
		std::vector<TStamp> Files;
	};
	using TRefusals = std::map<std::string, TRefusal, std::less<>>;

	[[nodiscard]] bool HasOwn(std::string_view Id) const;
	[[nodiscard]] std::shared_ptr<IPackageFiles> FilesOf(const std::string &Id, bool IsInFolder) const;
	[[nodiscard]] TModule MakeModule(const std::string &Id, bool IsInFolder, bool IsChanged) const;
	[[nodiscard]] std::vector<std::string> Ids() const;
	[[nodiscard]] bool IsModuleThere(const std::string &Id) const;
	[[nodiscard]] TModuleState StateNow(const std::string &Id) const;
	[[nodiscard]] std::optional<TStamps> ReadStamps() const;
	void NoteFolders(const TStamps &Now, int Times);
	void Update();
	[[nodiscard]] bool HasNewFiles(const std::string &Id) const;
	static const std::vector<TStamp> &FilesIn(const TStamps &Stamps, std::string_view Id);
	void Refuse(const std::string &Id, const TModuleFault &Fault, bool IsNews, std::vector<TLine> &Lines);

	std::filesystem::path Folder;
	std::span<const TOwnFile> Own;
	bool OwnOnly = false, IsOpen = false;
	std::set<std::string, std::less<>> Off;
	std::set<std::string, std::less<>> OffThen;              // at the last Begin that was true
	std::set<std::string, std::less<>> Waiting;              // the player's choice for them, until modules/ can be read
	std::set<std::string, std::less<>> Unwritable;           // the client could not bring them up to date
	std::map<std::string, TModuleState, std::less<>> States; // at the last Begin
	bool HasFolder = true;                                   // at the last Begin
	TStamps Seen;                                            // at the last look or start
	TStamps Taken;                                           // what runs was made of
	std::map<std::string, int, std::less<>> Locked;          // folders that can't be read, and how often in a row
	std::set<std::string, std::less<>> ToldLocked;
	std::set<std::string, std::less<>> WereThere; // folders that any look has found
	TRefusals Refused;
	TRefusals Before; // Refused, as it was when the start began
	TWhy Why = TWhy::Asked;
	TModulePlan Accepted;
	std::map<std::string, std::string, std::less<>> NotTaken;   // by id: what is wrong with files that were saved since
	std::map<std::string, std::string, std::less<>> Unrestored; // by id: why the last Restore could not
	std::string Ended = "waits to start";                       // why nothing runs
	bool HasFailed = false;                                     // Ended is an error
	bool IsRunning = false;
};

// What one set of modules shows of what the client asks (ModGame.h).
class TSetDialogs {
public:
	struct TClaim {
		TModContext *Owner;
		int Handler; // a reference
	};
	// The last claim of a kind counts. With a problem Handler is the caller's.
	[[nodiscard]] std::string Claim(TModContext &Owner, std::string_view Kind, int Handler);
	[[nodiscard]] const TClaim *Find(std::string_view Kind) const;

	TDialogState Told; // Number 0: nothing that is open
	std::string Kind;  // of Told

private:
	std::map<std::string, TClaim, std::less<>> Claims;
	int Changes = 0;
};

// One set of modules: a machine and a screen, and what is common to those in them. Each module's own things are the host's.
class TModuleSet {
public:
	struct TMember {
		std::string Id;
		std::vector<std::string> Needs;
		TModContext *Context = nullptr;
		std::optional<int> Value; // what main.luau returned, as a reference; nothing while it hasn't run
	};

	TModuleSet(TDeepStack DeepStack, std::unique_ptr<ui::IScreen> InScreen, const TModulePlan &Plan);

	// Of a chunk's name: "=corelib/window.luau".
	[[nodiscard]] TMember *MemberOf(std::string_view Source);
	// "corelib/window.luau"
	[[nodiscard]] static std::string FileName(std::string_view Id, std::string_view Name);
	// The module in whose file the code stands that called the running C function, or nullptr. IsForCaller: the one that called that
	// module's code. So a module gets at another's files only while that one calls it.
	[[nodiscard]] TMember *Asking(lua_State *L, bool IsForCaller = false);
	// The module in whose file the function at Index stands, or nullptr.
	[[nodiscard]] TMember *OwnerOf(lua_State *L, int Index);
	// For modules.require.
	[[nodiscard]] std::string Push(lua_State *L, std::string_view Id);

	TModContext *Running = nullptr; // whose code runs now; before the machine, which knows its place
	std::vector<TMember> Members;   // in their order; doesn't change
	std::map<std::string, std::string, std::less<>> Replaced;
	std::unique_ptr<ui::IScreen> Screen;
	TSetParts Parts;
	TSetDialogs Dialogs;
	bool IsStarting = true; // nothing of it may be seen outside
	bool IsInside = false;  // the game: its onEnter handlers were or are being called
	bool IsLeaving = false;
	bool KnowsParts = true;    // false: the client has a new window of the game, of which it hasn't heard yet
	bool HasRemoved = false;   // elements: their handlers are to go
	std::string LayoutProblem; // of the last file that didn't load
	TMachine Machine;          // the last: it goes before what its functions use
};

} // namespace patella::mods

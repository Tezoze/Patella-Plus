// Mods.h: all that the game's code sees of the mods. Portable: the standard library only. All text here is the client's
// Windows-1252.

#pragma once

#include "mods/Json.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace patella::mods {

struct TTarget; // ModGame.h

// An entry that a mod has put into one of the client's menus.
struct TModEntry {
	int Number;
	std::string Text, ModName;
};

// What a mod draws on a creature, a field or the minimap. A colour is 0xRRGGBB.
struct TMarkLook {
	std::optional<std::uint32_t> Frame;
	std::uint32_t Color = 0xFFFFFF; // of the text and the bar
	std::string Text;               // one line
	std::optional<int> Bar;         // 0 to 100
	bool operator==(const TMarkLook &) const = default;
};
struct TMark {
	enum class TKind { Creature,
		Field,
		Minimap } Kind = TKind::Creature;
	std::uint32_t Creature = 0;
	int X = 0, Y = 0, Z = 0; // of a field, or of a place on the minimap
	TMarkLook Look = {};
};

// One mod for the Mods page.
struct TModInfo {
	std::string Id, Name, Author, Version; // Id is empty where the folder's name can't be one
	std::string State;                     // short, for the player: "off", "runs", "waits for the game", or why it doesn't run
	// The player's choice, also while the mod waits or was switched off for its errors; true for every mod that runs. A mod that
	// is on can always be switched off.
	bool On = false;
	bool CanTurnOn = false;                  // its files are fine
	std::vector<std::string> Permissions;    // that its mod.json asks for
	std::vector<std::string> NewPermissions; // those the player hasn't agreed to; it doesn't start before. An older version may run
	std::string Keys;                        // while it runs: "Ctrl+U Say my gain", a line for each key

	bool HasClosedWindows = false; // that ShowWindows opens
	bool HasSettings = false;      // SettingsOf has something for the player to choose

	// One of the client's own modules, or one of the player's beside them: Id is "@game_skills".
	bool IsModule = false;
	bool CanRestore = false; // the player changed or removed it, and the client has its own
	bool IsNeeded = false;   // the screen needs it: the page doesn't switch it off
	std::string Remark;      // of a module, a few words for the list: "client's", "changed by you", "error"

	bool operator==(const TModInfo &) const = default;
};

// One skin for the page that chooses it, in the client's text.
struct TSkinInfo {
	std::string Id, Name, Author, Version;
	std::string Problem; // why it can't be used
	bool operator==(const TSkinInfo &) const = default;
};
struct TSkinList {
	std::vector<TSkinInfo> All;
	std::string Chosen; // an id; empty: the client's own look
	std::string Folder; // where the skins are put
};

// No exception leaves any of these functions, and each may be called while a mod's code runs: what it does to a mod then
// happens when that code has returned.
class IMods {
public:
	IMods() = default;
	virtual ~IMods() = default;
	IMods(const IMods &) = delete;
	IMods &operator=(const IMods &) = delete;

	virtual void Update() = 0;                                                                      // the mods' point, once per pass of the main loop
	virtual void Settle() = 0;                                                                      // the modules hear what the client has opened, changed and closed, and the screen is laid out: before each hit test and picture
	virtual void Stop() = 0;                                                                        // the game is left
	virtual void Close() noexcept = 0;                                                              // after Stop: the client ends, and its surfaces go next
	virtual void Abandon() noexcept = 0;                                                            // a fatal error: no mod code runs again
	virtual bool TakeKey(int Code, bool Repeat) = 0;                                                // letters in upper case; true: the key was a mod's
	virtual bool TakeModuleKey(int Code, bool Repeat) = 0;                                          // as TakeKey, but only for the client's own modules
	virtual bool TakeNextKey(int Code) = 0;                                                         // in a dialog of a module, for the one that waits for any key (keys.next)
	virtual void Talk(int Mode, const char *Speaker, int Level, int Channel, const char *Text) = 0; // Mode is of Talk.h; Level 0 and Channel -1: none
	virtual void ServerText(int Mode, const char *Text) = 0;                                        // Mode is of Talk.h
	virtual std::vector<TModInfo> List() = 0;                                                       // reads the folder again
	virtual std::string Folder() = 0;                                                               // where the mods are put
	virtual void SetOn(const std::string &Id, bool On) = 0;                                         // On also agrees to the permissions that List showed last, and starts it again after errors
	virtual void Reload(const std::string &Id) = 0;                                                 // starts it afresh from its files, if it is on
	virtual void ShowWindows(const std::string &Id) = 0;                                            // opens those of its windows that are closed
	virtual void Restore(const std::string &Id) = 0;                                                // a module: the client's own again; the player's is put aside

	// The hooks. The numbers are never used again, and one that is gone does nothing. Each answer of the player is a press of its own.
	virtual std::vector<TModEntry> MenuEntries(std::string_view Menu) = 0; // of MenuWords
	virtual void ChooseEntry(int Number, TTarget Target) = 0;
	virtual void Picked(TTarget Target) = 0;                                            // the answer to IModGame::PickTarget
	virtual const std::vector<TMark> &Marks() = 0;                                      // valid until the next call of any function here
	virtual unsigned MarksVersion() = 0;                                                // another one: they have changed
	virtual std::optional<TJson> SettingsOf(const std::string &Id) = 0;                 // UTF-8, as the dialog "mod-settings" shows them; nothing: it doesn't run
	virtual std::string ChangeSettings(const std::string &Id, const TJson &Values) = 0; // what is wrong, UTF-8, and nothing has changed; or nothing

	virtual TSkinList Skins() = 0;                      // reads the folder again
	virtual void SelectSkin(const std::string &Id) = 0; // empty: the client's own look
};

} // namespace patella::mods

// The one client's mods (ClientGame.cpp).
patella::mods::IMods &Mods();

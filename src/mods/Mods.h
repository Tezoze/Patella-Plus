// Mods.h: all that the game's code sees of the mods. Portable: the standard library only. All text here is the client's
// Windows-1252.

#pragma once

#include <string>
#include <vector>

namespace patella::mods {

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

	// One of the client's own modules, or one of the player's beside them: Id is "@game_skills".
	bool IsModule = false;
	bool CanRestore = false; // the player changed or removed it, and the client has its own
	bool IsNeeded = false;   // the screen needs it: the page doesn't switch it off
	std::string Remark;      // of a module, a few words for the list: "client's", "changed by you", "error"

	bool operator==(const TModInfo &) const = default;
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
	virtual void Talk(int Mode, const char *Speaker, int Level, int Channel, const char *Text) = 0; // Mode is of Talk.h; Level 0 and Channel -1: none
	virtual void ServerText(int Mode, const char *Text) = 0;                                        // Mode is of Talk.h
	virtual std::vector<TModInfo> List() = 0;                                                       // reads the folder again
	virtual std::string Folder() = 0;                                                               // where the mods are put
	virtual void SetOn(const std::string &Id, bool On) = 0;                                         // On also agrees to the permissions that List showed last, and starts it again after errors
	virtual void Reload(const std::string &Id) = 0;                                                 // starts it afresh from its files, if it is on
	virtual void ShowWindows(const std::string &Id) = 0;                                            // opens those of its windows that are closed
	virtual void Restore(const std::string &Id) = 0;                                                // a module: the client's own again; the player's is put aside
};

} // namespace patella::mods

// The one client's mods (ClientGame.cpp).
patella::mods::IMods &Mods();

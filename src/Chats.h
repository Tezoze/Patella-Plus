// Chats.h (Patella-Plus, not in the original as a file of its own): the channels of the console, without its window, which the
// modules make: which there are, in which order, the one in front, what is unread, what a line sends, the hotkeys' texts and the WASD
// walking. The rules are those of the original's console (TConsoleWindow). All text is the client's Windows-1252.

#pragma once

#include "common.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

class TTalkBuffer; // Talk.h
struct TTalkLine;

namespace patella {

// The game's window has one. The channels of the last session are joined again when it is made.
class TChats {
public:
	struct TChat {
		std::string Key;   // the same as long as it is open: "default", "channel-5", "private-Anna"
		std::string Title; // trimmed
		TTalkBuffer *Buffer;
		bool IsUnread = false; // lines came while it wasn't in front; for that one it means nothing
		int SeenLines = 0;     // TTalkBuffer's LastId when it was looked at last
		int FlashEnd = 0;      // an action number; 0: it doesn't
		int Opening = 0;       // another number for each one that opens, also with the same key
		[[nodiscard]] bool IsFlashing() const;
	};
	// What a hotkey has sent last: nothing where it had the account's data in it.
	struct THotkey {
		int Number = 0; // another one each time
		std::string Sent;
	};

	TChats();
	~TChats() = default;
	TChats(const TChats &) = delete;
	TChats &operator=(const TChats &) = delete;
	// Before it goes: keeps the channels for the next session and leaves them all.
	void End();
	// The line that the player sends has the account's data in it: it stays here, and they are told.
	void Hold();

	[[nodiscard]] const std::vector<TChat> &All() const { return Chats; }
	[[nodiscard]] const TChat &Current() const;
	[[nodiscard]] const TChat *Find(std::string_view Key) const; // nullptr: it isn't open (any more)
	[[nodiscard]] TTalkLine *FindLine(std::string_view Key, int Id) const;
	void Look(); // for new lines

	void Show(std::string_view Key); // these do nothing where there is no such channel
	void ShowDefault();
	void Move(std::string_view Key, int Place); // from 0
	void Close(std::string_view Key);           // never the first one
	void Clear(std::string_view Key);
	bool Save(std::string_view Key) const; // appends it to "<title>.txt"

	// Takes the buffer that there is or makes one, and gives it a tab.
	TTalkBuffer *Open(int ReceiveMode, int SendMode, const char *Name, int Channel, const char *Title);
	void Add(TTalkBuffer *Buffer, const char *Title);
	void ReportRuleViolation(const char *Question);
	bool AddModsLine(const char *Text, bool IsError); // false: the player has closed the tab

	// The volume of the next line where a channel has one: TALK_SAY, TALK_WHISPER or TALK_YELL.
	[[nodiscard]] int Volume() const { return NextVolume; }
	void SetVolume(int Mode) { NextVolume = Mode; }
	// Return in the console's line: sends it, and goes back to walking where the line was opened out of it. An empty one turns the
	// walking on. What stands in the line next; nothing: it had the account's data in it, which nobody may keep.
	std::optional<std::string> Return(std::string_view Key, std::string_view Line);

	// The keys that are the console's whoever makes its window: F1 to F36, and Return while the letters walk. False: it is none.
	bool KeyPress(int Key);
	[[nodiscard]] const THotkey &Hotkey() const { return LastHotkey; }

	// W, A, S and D walk (TMainWindow::WasdKey), and the line takes no keys. For a line: opened for one message, sending it walks again.
	[[nodiscard]] bool IsWalking() const { return Walks; }
	void SetWalking(bool Walking);
	void OpenLine();
	void SetClassicClient(bool Is); // which has no such walking; afterwards it is as it was

	// Of what the menu is that MESSAGE_CHANNEL_MENU, MESSAGE_TEXT_MENU or MESSAGE_REQUEST_MENU opens.
	std::string MenuKey;

private:
	std::vector<TChat> Chats; // the first one is always open
	TTalkBuffer *InFront;     // one of theirs
	int SwitchTime;           // an action number: before it a new channel doesn't come to the front
	int NextVolume;
	bool Walks, WalksAgain;  // the second: once the line is sent
	bool HasModsTab = false; // AddModsLine has made it; where there is none now, the player closed it
	THotkey LastHotkey;
	int LastOpening = 0;

	[[nodiscard]] TChat *Get(std::string_view Key);
	[[nodiscard]] TChat *Get(const TTalkBuffer *Buffer);
	TChat &Append(TTalkBuffer *Buffer, const char *Title);
	void BringToFront(TChat &Chat);
	std::optional<std::string> Send(const TChat &Chat, std::string_view Line);
	void Walk(bool Walking, bool Again);
	void UseHotkey(int Number);
};

// Uses an object of the player's without its place, as 8.00's object hotkeys do. UseMode (HOTKEY_USE_*) is for a MULTIUSE one: with
// crosshairs, or on a target that isn't there, it starts the crosshairs.
void UseObjectWithoutPlace(int Type, int Data, int UseMode);

// The number of an F-key's hotkey: 12 more with Shift, 24 with Control. Nothing: it is another key.
[[nodiscard]] std::optional<int> HotkeyNumber(int Key);

} // namespace patella

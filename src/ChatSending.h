// ChatSending.h (Patella-Plus, not in the original as a file of its own): what a line that the player has written in a channel
// sends. The rules are those of the original's console (TConsoleWindow::SendInput and ParseInput): "#y text" is a command, "*name* text"
// a private message. Portable: the standard library only. All text is the client's Windows-1252.

#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace patella {

inline constexpr std::size_t MaxChatLine = 255;

// The channel that a line is written in.
struct TChatTarget {
	int Mode = 0;           // TALK_MODE, the channel's own; 0: nothing can be written
	int Channel = -1;       // its number; -1: it has none
	bool HasVolume = false; // the player's volume counts, not Mode
	std::string Name = {};  // of the player that all of it goes to; empty: none
};

// What the client does for it.
class IChatSending {
public:
	IChatSending() = default;
	virtual ~IChatSending() = default;
	IChatSending(const IChatSending &) = delete;
	IChatSending &operator=(const IChatSending &) = delete;

	virtual bool HoldsAccountData(std::string_view Text) = 0;
	virtual void WarnOfAccountData() = 0;
	virtual std::string MaskLinks(std::string Text) = 0; // unchanged where the version doesn't
	virtual std::string OwnName() = 0;
	virtual bool IsSameName(std::string_view One, std::string_view Other) = 0;
	virtual bool HasOwnChannel() = 0; // a private one of the player's own is open
	virtual void Invite(std::string_view Name) = 0;
	virtual void Exclude(std::string_view Name) = 0;
	virtual void Status(std::string_view Text) = 0;
	virtual void Talk(int Mode, std::string_view Text) = 0;
	virtual void TalkTo(int Mode, std::string_view Name, std::string_view Text) = 0;
	virtual void TalkIn(int Mode, int Channel, std::string_view Text) = 0;
	virtual void Note(std::string_view Text, int Mode, std::optional<std::string_view> Name, int Channel) = 0; // shows the player's own line
};

struct TSentLine {
	std::string Rest;    // what the field shows next: "*name* " after a private message
	bool IsHeld = false; // it had the account's data in it: nothing was sent, and nothing may keep it
};

// Volume: TALK_SAY, TALK_WHISPER or TALK_YELL.
[[nodiscard]] TSentLine SendChatLine(IChatSending &Client, const TChatTarget &Where, std::string_view Line, int Volume);

} // namespace patella

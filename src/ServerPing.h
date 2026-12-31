// ServerPing.h: Patella-Plus, not in the original: how long the game server takes to answer. The client asks once a
// second (GAME_SEND_SERVER_PING) and the server sends its usual ping back, as OTClient and TFS do. Portable: the
// standard library only.
//
// One question at a time: the answer carries no number, so a second one could not be told from the first. A server that
// has never answered is asked once and then left alone. Times are GetMilliseconds'.

#pragma once

#include <algorithm>

namespace patella {

class TServerPing {
public:
	// Another game connection.
	void Reset() { *this = TServerPing(); }

	// Whether to ask now; the caller then sends the question.
	[[nodiscard]] bool Ask(int Now)
	{
		if (IsWaiting)
			return false;
		IsWaiting = true;
		AskedAt = Now;
		return true;
	}

	// The server's ping has come: the answer, unless nothing was asked or it is too late for a first one (then it is the
	// server's own question, which looks the same).
	void Answer(int Now)
	{
		if (!IsWaiting || HasFailed(Now))
			return;
		IsWaiting = false;
		const int Time = (std::max)(Now - AskedAt, 0);
		Value = Value < 0 ? Time : (Value * 3 + Time + 2) / 4; // the server answers in beats, so single times jump
	}

	// Milliseconds; negative: not known. An answer that is late counts already while it is waited for.
	[[nodiscard]] int Get(int Now) const { return Value >= 0 && IsWaiting ? (std::max)(Value, Now - AskedAt) : Value; }

private:
	static constexpr int LongestFirst = 10000;
	[[nodiscard]] bool HasFailed(int Now) const { return Value < 0 && Now - AskedAt > LongestFirst; }

	bool IsWaiting = false;
	int AskedAt = 0;
	int Value = -1;
};

} // namespace patella

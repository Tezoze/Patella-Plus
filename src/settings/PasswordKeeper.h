// PasswordKeeper.h (Patella-Plus, not in the original): asks the system's password store (platform/PasswordStore.h) in a thread of
// its own, one thing after the other, so that the client goes on while the system asks the user to unlock it. Portable: the
// standard library only.

#pragma once

#include "platform/PasswordStore.h"

#include <chrono>
#include <functional>
#include <memory>
#include <string>

namespace patella::settings {

class TPasswordKeeper {
public:
	using TAnswer = platform::TPasswordAnswer;
	using TPlace = platform::TPasswordPlace;
	using TThen = std::function<void(TAnswer)>;
	using TThenPassword = std::function<void(TAnswer, const std::string &Password)>; // wiped after it

	explicit TPasswordKeeper(platform::IPasswordStore &Store); // which lives as long as the program
	TPasswordKeeper(const TPasswordKeeper &) = delete;
	TPasswordKeeper &operator=(const TPasswordKeeper &) = delete;
	~TPasswordKeeper(); // doesn't wait

	// Then is called by Poll or Finish, never at once.
	void Save(TPlace Place, std::string Password, TThen Then = {});
	void Load(TPlace Place, TThenPassword Then);
	void Forget(TPlace Place, TThen Then = {});
	void ForgetAll(TThen Then = {});

	// What the store has answered meanwhile.
	void Poll();
	// Waits so long for what is left to be saved or forgotten, and polls.
	void Finish(std::chrono::milliseconds Most);

private:
	struct TShared;
	std::shared_ptr<TShared> Shared; // also the thread's, which may outlive this
};

} // namespace patella::settings

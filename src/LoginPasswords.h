// LoginPasswords.h (Patella-Plus, not in the original): the saved passwords of the login window. The system's password store has
// them (platform/PasswordStore.h), one for each server and account; Patella.ini has none.

#pragma once

#include "platform/PasswordStore.h"

#include <chrono>
#include <functional>
#include <string>

namespace patella {

// The account of the options that is a name (8.60) or a number, as text; empty: none.
[[nodiscard]] std::string SavedAccount(bool IsName);

// Once the options are there: those an earlier client left in Patella.ini go to the store. Without a store they are gone, and the
// player is told. While the store refuses they stay, until the next start.
void MoveOldPasswords();

// The saved password of the options' account at the options' server. Then gets it when it is there, and not at all without one.
void LoadLoginPassword(bool IsName, std::function<void(const std::string &Password)> Then);

// What is saved before a login changes the options.
struct TSavedLogin {
	bool HasPassword = false;
	platform::TPasswordPlace Place;
};
[[nodiscard]] TSavedLogin SavedLogin(bool IsName);

// A login, once the options have its server and account: the password (the client's text) is saved for them in the place of the one
// Before, or, without IsRemembered, all are forgotten. The player is told where it isn't saved. The caller saves the options.
void KeepLoginPassword(const TSavedLogin &Before, bool IsRemembered, bool IsName, const std::string &Password);

void PollPasswords();                                 // each frame
void FinishPasswords(std::chrono::milliseconds Most); // at the end, before the options are saved

} // namespace patella

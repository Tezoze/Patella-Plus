// PasswordStore.h (Patella-Plus, not in the original): the system's own store of passwords, encrypted for the user's account of
// the computer: Windows' Credential Manager (PasswordStoreWin32.cpp), and on Linux the desktop's keyring, as KDE's KWallet and
// GNOME's (PasswordStoreLinux.cpp). Portable: the standard library only. A call may last as long as the user takes to answer the
// system's own question, so settings/PasswordKeeper.h calls it in a thread of its own.

#pragma once

#include <string>

namespace patella::platform {

// Whose password it is, in UTF-8.
struct TPasswordPlace {
	std::string Server;  // "host:port"
	std::string Account; // its number or its name

	bool operator==(const TPasswordPlace &) const = default;
};

enum class TPasswordAnswer : unsigned char { Done,
	NoStore,  // this computer has none
	Failed }; // it has one, which refused, as when the user doesn't unlock it

class IPasswordStore {
public:
	IPasswordStore() = default;
	IPasswordStore(const IPasswordStore &) = delete;
	IPasswordStore &operator=(const IPasswordStore &) = delete;
	virtual ~IPasswordStore() = default;

	virtual TPasswordAnswer Save(const TPasswordPlace &Place, const std::string &Password) = 0;
	virtual TPasswordAnswer Load(const TPasswordPlace &Place, std::string &Password) = 0; // empty: it has none
	virtual TPasswordAnswer Forget(const TPasswordPlace &Place) = 0;
	virtual TPasswordAnswer ForgetAll() = 0; // every password a client of this name has saved
};

// The system's. Never destroyed: a thread may still wait in it when the client ends.
[[nodiscard]] IPasswordStore &SystemPasswordStore();

} // namespace patella::platform

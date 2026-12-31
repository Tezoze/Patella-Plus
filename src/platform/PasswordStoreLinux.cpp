// PasswordStoreLinux.cpp: the desktop's keyring through libsecret, which is loaded when it is first needed: the client runs
// without it, and has no store then. What is declared here is libsecret's and GLib's stable binary interface.

#include "platform/PasswordStore.h"

#include "BuildConfig.h"
#include "log/Log.h"

#include <dlfcn.h>

#include <array>
#include <cstdint>
#include <format>
#include <string_view>

namespace patella::platform {

namespace {

struct TError { // GError
	std::uint32_t Domain;
	int Code;
	char *Message;
};

struct TSchema { // SecretSchema
	struct TAttribute {
		const char *Name;
		int Type; // 0: a text
	};
	const char *Name;
	int Flags;
	std::array<TAttribute, 32> Attributes;
	int Reserved;
	std::array<void *, 7> ReservedToo;
};

constexpr TSchema Schema{"org.patella.Login", 0, {{{"client", 0}, {"server", 0}, {"account", 0}}}, 0, {}};

struct TLibrary {
	int (*Store)(const TSchema *, const char *Collection, const char *Label, const char *Password, void *Cancel, TError **, ...) = nullptr;
	char *(*Lookup)(const TSchema *, void *Cancel, TError **, ...) = nullptr;
	int (*Clear)(const TSchema *, void *Cancel, TError **, ...) = nullptr;
	void (*Free)(char *) = nullptr; // it wipes the letters
	void (*FreeError)(TError *) = nullptr;
	const char *(*NameOf)(std::uint32_t Domain) = nullptr;
	bool IsThere = false;

	TLibrary()
	{
		void *const Its = ::dlopen("libsecret-1.so.0", RTLD_NOW | RTLD_LOCAL); // never closed: GLib can't be
		if (Its == nullptr) return;
		const auto Find = [Its](auto &To, const char *Name) {
			To = reinterpret_cast<std::remove_reference_t<decltype(To)>>(::dlsym(Its, Name));
			return To != nullptr;
		};
		IsThere = Find(Store, "secret_password_store_sync") && Find(Lookup, "secret_password_lookup_sync") && Find(Clear, "secret_password_clear_sync")
			&& Find(Free, "secret_password_free") && Find(FreeError, "g_error_free") && Find(NameOf, "g_quark_to_string");
	}
};

class TKeyring final : public IPasswordStore {
public:
	TPasswordAnswer Save(const TPasswordPlace &Place, const std::string &Password) override
	{
		if (!Library().IsThere) return NoLibrary();
		TError *Error = nullptr;
		const std::string Label = std::format("{}: {} ({})", buildconfig::ClientName, Place.Account, Place.Server);
		const bool IsDone = Library().Store(&Schema, nullptr, Label.c_str(), Password.c_str(), nullptr, &Error, "client", buildconfig::ClientName,
								"server", Place.Server.c_str(), "account", Place.Account.c_str(), nullptr)
			!= 0;
		if (Error != nullptr) return Problem(Error);
		return IsDone ? TPasswordAnswer::Done : TPasswordAnswer::Failed; // the user closed its question
	}
	TPasswordAnswer Load(const TPasswordPlace &Place, std::string &Password) override
	{
		if (!Library().IsThere) return NoLibrary();
		TError *Error = nullptr;
		char *const Its = Library().Lookup(&Schema, nullptr, &Error, "client", buildconfig::ClientName, "server", Place.Server.c_str(),
			"account", Place.Account.c_str(), nullptr);
		if (Error != nullptr) return Problem(Error);
		if (Its != nullptr) {
			Password = Its;
			Library().Free(Its);
		}
		return TPasswordAnswer::Done;
	}
	TPasswordAnswer Forget(const TPasswordPlace &Place) override
	{
		if (!Library().IsThere) return NoLibrary();
		TError *Error = nullptr;
		Library().Clear(&Schema, nullptr, &Error, "client", buildconfig::ClientName, "server", Place.Server.c_str(), "account",
			Place.Account.c_str(), nullptr);
		return Error != nullptr ? Problem(Error) : TPasswordAnswer::Done;
	}
	TPasswordAnswer ForgetAll() override
	{
		if (!Library().IsThere) return NoLibrary();
		TError *Error = nullptr;
		Library().Clear(&Schema, nullptr, &Error, "client", buildconfig::ClientName, nullptr);
		return Error != nullptr ? Problem(Error) : TPasswordAnswer::Done;
	}

private:
	static const TLibrary &Library()
	{
		static const TLibrary &Its = *new TLibrary; // NOLINT(cppcoreguidelines-owning-memory): never destroyed
		return Its;
	}
	static TPasswordAnswer NoLibrary()
	{
		log::Info("passwords: this computer has no libsecret-1.so.0");
		return TPasswordAnswer::NoStore;
	}
	// The message is the library's own; it never has the password in it.
	static TPasswordAnswer Problem(TError *Error)
	{
		const char *const Name = Library().NameOf(Error->Domain);
		const std::string_view Domain = Name == nullptr ? "" : Name;
		log::Info("passwords: the keyring: {} ({} {})", Error->Message == nullptr ? "" : Error->Message, Domain, Error->Code);
		// No bus to reach one through (G_IO_ERROR_FAILED, _NOT_FOUND, _INVALID_ARGUMENT, _CONNECTION_REFUSED; dbus-launch), or nobody
		// on it who is one (G_DBUS_ERROR_SERVICE_UNKNOWN, _NAME_HAS_NO_OWNER). Anything else is one that refuses.
		const bool IsNone = (Domain == "g-io-error-quark" && (Error->Code == 0 || Error->Code == 1 || Error->Code == 13 || Error->Code == 39))
			|| (Domain == "g-dbus-error-quark" && (Error->Code == 2 || Error->Code == 3)) || Domain == "g-exec-error-quark" || Domain == "g-spawn-exit-error-quark";
		Library().FreeError(Error);
		return IsNone ? TPasswordAnswer::NoStore : TPasswordAnswer::Failed;
	}
};

} // namespace

IPasswordStore &SystemPasswordStore()
{
	static TKeyring &Its = *new TKeyring; // NOLINT(cppcoreguidelines-owning-memory): never destroyed
	return Its;
}

} // namespace patella::platform

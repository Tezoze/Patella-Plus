// PasswordStoreWin32.cpp: Windows' Credential Manager, which encrypts what it has with the user's own key (DPAPI). The entries are
// "Patella/host:port/account" in "Windows Credentials", where the user can see and remove them.

#include "platform/Win32Platform.h"

#include "platform/PasswordStore.h"

#include "BuildConfig.h"
#include "log/Log.h"

#include <wincred.h>

#include <format>
#include <string>
#include <string_view>

namespace patella::platform {

namespace {

std::wstring Wide(std::string_view Utf8)
{
	const int Length = ::MultiByteToWideChar(CP_UTF8, 0, Utf8.data(), static_cast<int>(Utf8.size()), nullptr, 0);
	std::wstring Its(static_cast<std::size_t>(Length), L'\0');
	::MultiByteToWideChar(CP_UTF8, 0, Utf8.data(), static_cast<int>(Utf8.size()), Its.data(), Length);
	return Its;
}

std::wstring NameOf(const TPasswordPlace &Place) { return Wide(std::format("{}/{}/{}", buildconfig::ClientName, Place.Server, Place.Account)); }

class TCredentials final : public IPasswordStore {
public:
	TPasswordAnswer Save(const TPasswordPlace &Place, const std::string &Password) override
	{
		std::wstring Name = NameOf(Place), Account = Wide(Place.Account);
		std::string Copy = Password;
		CREDENTIALW Its{};
		Its.Type = CRED_TYPE_GENERIC;
		Its.TargetName = Name.data();
		Its.UserName = Account.data();
		Its.CredentialBlob = reinterpret_cast<BYTE *>(Copy.data());
		Its.CredentialBlobSize = static_cast<DWORD>(Copy.size());
		Its.Persist = CRED_PERSIST_LOCAL_MACHINE; // this computer's, for this user
		const DWORD Error = ::CredWriteW(&Its, 0) ? ERROR_SUCCESS : ::GetLastError();
		::SecureZeroMemory(Copy.data(), Copy.size());
		return Answer(Error);
	}
	TPasswordAnswer Load(const TPasswordPlace &Place, std::string &Password) override
	{
		CREDENTIALW *Its = nullptr;
		if (!::CredReadW(NameOf(Place).c_str(), CRED_TYPE_GENERIC, 0, &Its)) return Answer(::GetLastError());
		Password.assign(reinterpret_cast<const char *>(Its->CredentialBlob), Its->CredentialBlobSize);
		::SecureZeroMemory(Its->CredentialBlob, Its->CredentialBlobSize);
		::CredFree(Its);
		return TPasswordAnswer::Done;
	}
	TPasswordAnswer Forget(const TPasswordPlace &Place) override
	{
		return Answer(::CredDeleteW(NameOf(Place).c_str(), CRED_TYPE_GENERIC, 0) ? ERROR_SUCCESS : ::GetLastError());
	}
	TPasswordAnswer ForgetAll() override
	{
		DWORD Count = 0;
		CREDENTIALW **All = nullptr;
		if (!::CredEnumerateW(Wide(std::format("{}/*", buildconfig::ClientName)).c_str(), 0, &Count, &All)) return Answer(::GetLastError());
		DWORD Error = ERROR_SUCCESS;
		for (DWORD Index = 0; Index < Count; ++Index)
			if (All[Index]->Type == CRED_TYPE_GENERIC && !::CredDeleteW(All[Index]->TargetName, CRED_TYPE_GENERIC, 0)) Error = ::GetLastError();
		::CredFree(static_cast<void *>(All));
		return Answer(Error);
	}

private:
	static TPasswordAnswer Answer(DWORD Error)
	{
		if (Error == ERROR_SUCCESS || Error == ERROR_NOT_FOUND) return TPasswordAnswer::Done;
		log::Info("passwords: the Credential Manager: error {}", Error);
		// A session that has none: a service's, or one a policy of the computer keeps from saving.
		return Error == ERROR_NO_SUCH_LOGON_SESSION ? TPasswordAnswer::NoStore : TPasswordAnswer::Failed;
	}
};

} // namespace

IPasswordStore &SystemPasswordStore()
{
	static TCredentials &Its = *new TCredentials; // NOLINT(cppcoreguidelines-owning-memory): never destroyed
	return Its;
}

} // namespace patella::platform

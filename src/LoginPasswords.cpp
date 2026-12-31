// LoginPasswords.cpp: the login window's saved passwords (LoginPasswords.h).

#include "LoginPasswords.h"

#include "BuildConfig.h"
#include "DialogModels.h"
#include "log/Log.h"
#include "Network.h"
#include "platform/PasswordStore.h"
#include "Preferences.h"
#include "settings/PasswordKeeper.h"
#include "Talk.h"
#include "types/Cp1252.h"

#include <algorithm>
#include <chrono>
#include <format>
#include <functional>
#include <string>
#include <utility>

namespace patella {

namespace {

using platform::TPasswordAnswer;

settings::TPasswordKeeper &Keeper()
{
	static settings::TPasswordKeeper &Its = *new settings::TPasswordKeeper(platform::SystemPasswordStore()); // NOLINT(cppcoreguidelines-owning-memory): never destroyed
	return Its;
}

platform::TPasswordPlace PlaceOf(const std::string &Account)
{
	TServerName Server = ::Network().LoginServerName();
	std::ranges::transform(Server.Host, Server.Host.begin(), [](char Letter) { return Letter >= 'A' && Letter <= 'Z' ? static_cast<char>(Letter - 'A' + 'a') : Letter; });
	return {std::format("{}:{}", Server.Host, Server.Port), text::Cp1252ToUtf8(Account)};
}

// Without a store the box is off again.
void TellNotSaved(TPasswordAnswer Answer, bool IsOld = false)
{
	if (Answer == TPasswordAnswer::NoStore) {
		static bool IsTold = false; // where the build forces the option, each login would tell it
		if (std::exchange(IsTold, true) && buildconfig::IsForced(buildconfig::OptionRememberPassword)) return;
		Preferences().SetRememberPassword(false);
		model::TellProblem(std::format("{}\nhas no password store that is running.", IsOld ? std::format("Your saved password was removed from {},\nwhere anyone could read it. It can't be kept: this computer", buildconfig::SettingsFileName) : "Your password is not saved: this computer"));
	} else {
		model::TellProblem("Your password is not saved: this computer's\npassword store did not take it.");
	}
}

// While the store refuses, the options keep in mind that it is still to be done, for the next start.
void ForgetAll()
{
	Preferences().SetForgetPasswords(true);
	Keeper().ForgetAll([](TPasswordAnswer Answer) {
		if (Answer == TPasswordAnswer::Failed || !Preferences().GetForgetPasswords()) return;
		Preferences().SetForgetPasswords(false);
		Preferences().SavePreferences(::Talk());
	});
}

} // namespace

std::string SavedAccount(bool IsName)
{
	const TPreferences &Saved = Preferences();
	if (IsName) return Saved.GetLoginAccountName();
	return Saved.GetLoginAccount() > 0 ? std::format("{}", Saved.GetLoginAccount()) : std::string();
}

void MoveOldPasswords()
{
	TPreferences &Saved = Preferences();
	if (Saved.GetForgetPasswords()) ForgetAll();
	for (const bool IsName : {false, true}) {
		if (Saved.GetOldPassword(IsName).empty()) continue;
		const std::string Account = SavedAccount(IsName);
		if (Account.empty()) {
			Saved.DropOldPassword(IsName);
			continue;
		}
		Saved.SetRememberPassword(true);
		Keeper().Save(PlaceOf(Account), text::Cp1252ToUtf8(Saved.GetOldPassword(IsName)), [IsName](TPasswordAnswer Answer) {
			TPreferences &Its = Preferences();
			if (Its.GetOldPassword(IsName).empty()) return; // a login has decided meanwhile
			if (Answer == TPasswordAnswer::Failed) return log::Warn("passwords: one of an earlier client is still in {}: the password store did not take it", buildconfig::SettingsFileName);
			Its.DropOldPassword(IsName);
			if (Answer == TPasswordAnswer::Done) log::Info("passwords: one moved from {} to the password store", buildconfig::SettingsFileName);
			else if (Its.GetOldPassword(!IsName).empty()) TellNotSaved(Answer, true); // once for both
			Its.SavePreferences(::Talk());
		});
	}
}

void LoadLoginPassword(bool IsName, std::function<void(const std::string &Password)> Then)
{
	const TPreferences &Saved = Preferences();
	if (!Saved.GetRememberPassword()) return;
	if (const std::string &Old = Saved.GetOldPassword(IsName); !Old.empty()) return Then(Old);
	const std::string Account = SavedAccount(IsName);
	if (Account.empty()) return;
	Keeper().Load(PlaceOf(Account), [Does = std::move(Then)](TPasswordAnswer Answer, const std::string &Password) {
		if (Answer == TPasswordAnswer::Done && !Password.empty()) Does(text::Utf8ToCp1252(Password));
	});
}

TSavedLogin SavedLogin(bool IsName) { return {Preferences().GetRememberPassword(), PlaceOf(SavedAccount(IsName))}; }

void KeepLoginPassword(const TSavedLogin &Before, bool IsRemembered, bool IsName, const std::string &Password)
{
	TPreferences &Saved = Preferences();
	Saved.SetRememberPassword(IsRemembered);
	if (!IsRemembered) {
		Saved.DropOldPassword(false);
		Saved.DropOldPassword(true);
		if (Before.HasPassword) ForgetAll();
		return;
	}
	Saved.SetForgetPasswords(false);
	const std::string Account = SavedAccount(IsName);
	if (Account.empty() || Password.empty()) return; // nothing was typed: the saved one stays
	const platform::TPasswordPlace Place = PlaceOf(Account);
	if (Saved.GetOldPassword(IsName) != Password || Before.Place != Place) Saved.DropOldPassword(IsName); // else once the store has it
	if (Before.HasPassword && !Before.Place.Account.empty() && Before.Place != Place) Keeper().Forget(Before.Place);
	Keeper().Save(Place, text::Cp1252ToUtf8(Password), [IsName](TPasswordAnswer Answer) {
		TPreferences &Its = Preferences();
		const bool HasOld = !Its.GetOldPassword(IsName).empty();
		if (Answer != TPasswordAnswer::Failed) Its.DropOldPassword(IsName);
		if (Answer != TPasswordAnswer::Done) TellNotSaved(Answer);
		else if (!HasOld) return;
		Its.SavePreferences(::Talk());
	});
}

void PollPasswords() { Keeper().Poll(); }

void FinishPasswords(std::chrono::milliseconds Most) { Keeper().Finish(Most); }

} // namespace patella

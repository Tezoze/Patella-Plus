// LoginSecrets.h: the server, the account and the password while the login window is open, for its <secret/>. The account and the
// password are nowhere else before the login, and are wiped when the window goes. The server is one of them because it gets them: no
// module may choose another one.

#pragma once

#include "ui/Page.h"

#include <array>
#include <cstddef>
#include <string>
#include <string_view>

namespace patella::ui {

class TLoginSecrets final : public ISecrets {
public:
	static constexpr int MaxDigits = 8, MaxName = 30, MaxPassword = 29, MaxServer = 105;

	TLoginSecrets()
	{
		for (std::string &Its : Texts) Its.reserve(MaxServer); // they never move
	}
	TLoginSecrets(const TLoginSecrets &) = delete;
	TLoginSecrets &operator=(const TLoginSecrets &) = delete;
	~TLoginSecrets() override { End(); }

	// Names: the account is a name (8.60), and not a number. The account and the password are empty then; the server stays.
	void Begin(bool IsNames)
	{
		Fill({}, {});
		HasNames = IsNames;
		IsOpen = true;
	}
	void Fill(std::string_view Account, std::string_view Password)
	{
		Put(Texts[0], Account, Most("account"));
		Put(Texts[1], Password, MaxPassword);
		++Number;
	}
	void FillPassword(std::string_view Password)
	{
		Put(Texts[1], Password, MaxPassword);
		++Number;
	}
	void FillServer(std::string_view Server)
	{
		Put(Texts[2], Server, MaxServer);
		++Number;
	}
	void End() noexcept
	{
		for (std::string &Its : Texts) Wipe(Its);
		IsOpen = false;
		++Number;
	}

	[[nodiscard]] const std::string &Account() const { return Texts[0]; }
	[[nodiscard]] const std::string &Password() const { return Texts[1]; }
	[[nodiscard]] const std::string &Server() const { return Texts[2]; }

	std::string *Text(std::string_view Name) override
	{
		if (!IsOpen) return nullptr;
		if (Name == "account") return &Texts[0];
		if (Name == "password") return &Texts[1];
		return Name == "server" ? &Texts[2] : nullptr;
	}
	int Most(std::string_view Name) override
	{
		if (Name == "password") return MaxPassword;
		if (Name == "server") return MaxServer;
		return HasNames ? MaxName : MaxDigits;
	}
	bool TakesDigitsOnly(std::string_view Name) override { return Name == "account" && !HasNames; }
	bool IsReadable(std::string_view Name) override { return Name == "server"; }
	[[nodiscard]] unsigned Changes() const override { return Number; }

private:
	static void Put(std::string &To, std::string_view Its, int Most)
	{
		Wipe(To);
		To.assign(Its.substr(0, static_cast<std::size_t>(Most)));
	}

	std::array<std::string, 3> Texts;
	bool IsOpen = false, HasNames = false;
	unsigned Number = 0;
};

} // namespace patella::ui

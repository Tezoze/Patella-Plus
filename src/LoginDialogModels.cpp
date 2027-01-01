// LoginDialogModels.cpp (Patella-Plus, not in the original): what the login window and the character list ask (DialogModels.h). The
// account, the password and the server that gets them are in neither's values nor answers: a <secret/> of the page takes them
// straight into LoginSecrets.

#include "DialogModels.h"

#include "BuildConfig.h"
#include "ClientVersion.h"
#include "Communication.h"
#include "Dialogs.h"
#include "Events.h"
#include "graphics.h"
#include "LoginPasswords.h"
#include "Network.h"
#include "Objects.h"
#include "Preferences.h"
#include "Status.h"
#include "Talk.h"
#include "ui/LoginSecrets.h"

#include <charconv>
#include <cstdint>
#include <format>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace patella {

void model::TellProblem(const std::string &Its)
{
	char *const Copy = new char[Its.size() + 1]; // NOLINT(cppcoreguidelines-owning-memory): the message's, whose handler deletes it
	Copy[Its.copy(Copy, Its.size())] = 0;
	Interaction().AddMessageFirst(0x01, reinterpret_cast<std::intptr_t>("Enter Game"), reinterpret_cast<std::intptr_t>(Copy));
}

ui::TLoginSecrets &LoginSecrets()
{
	static ui::TLoginSecrets Secrets;
	return Secrets;
}

namespace {

using namespace model;

constexpr bool IsVersionShown = !buildconfig::IsForced(buildconfig::OptionClientVersion);
constexpr bool IsServerShown = !buildconfig::IsServerForced(buildconfig::ServerAddressOverride, buildconfig::ServerPortOverride);
constexpr bool IsRememberShown = !buildconfig::IsForced(buildconfig::OptionRememberLogin);
constexpr bool IsPasswordShown = !buildconfig::IsForced(buildconfig::OptionRememberPassword) && buildconfig::Enforce(buildconfig::OptionRememberLogin, true);
static_assert(ui::TLoginSecrets::MaxServer == buildconfig::MaxHostName + 6); // host:port

// The server every login goes to (TNetwork::ApplyServerOverride). Without ":port" the build's port stays; empty, the build's server.
// Not empty: what is wrong with it.
std::string ApplyServer(const std::string &Text)
{
	std::string Host = Text;
	int Port = 0;
	if (const std::size_t Colon = Text.rfind(':'); Colon != std::string::npos) {
		Host = Text.substr(0, Colon);
		const char *const Digits = Text.data() + Colon + 1, *const End = Text.data() + Text.size();
		const auto [Read, Error] = std::from_chars(Digits, End, Port);
		if (Digits == End || *Digits == '-' || Read != End || Error != std::errc() || !buildconfig::check::IsPort(Port))
			return "The port after the colon must be a number\nfrom 1 to 65535, as in 127.0.0.1:7171.";
	}
	if (!Host.empty() && !buildconfig::check::IsHost(Host.c_str())) return "The server must be a host name or an IP address\nwith its port, as in 127.0.0.1:7171.";
	if (Host.empty() && Port != 0) return "The server needs its address before the port,\nas in 127.0.0.1:7171.";
	Preferences().SetServer(Host.c_str(), Port);
	::Network().InitServerList(); // the build's servers again, then this one over them
	return {};
}

// A build without skins has no look of its own, and no start without the files either.
constexpr bool CanBeWithoutFiles() { return buildconfig::Enforce(buildconfig::OptionSkins, true); }

// The files of the client's version (data/772, data/1098), or nothing where they are missing.
void ReadGameFiles()
{
	const int Version = Preferences().GetClientVersion();
	if (Preferences().FindGameFiles() || !CanBeWithoutFiles()) {
		try {
			ObjectTypes().Load(buildconfig::DataFileName, Version);
		} catch (...) {
			throw TProgramError{PROGRAM_ERROR::OBJECTS_FILE};
		}
	} else
		ObjectTypes().LoadNothing(Version);
	SkinData().Init(Version);
	Graphics().ReloadFiles();
}

void SwitchClientVersion(int Version)
{
	if (Version == Preferences().GetClientVersion()) return;
	Preferences().SetClientVersion(Version);
	ReadGameFiles();
	Preferences().SavePreferences(Talk());
}

// What the player must do before the client can connect.
std::string MissingFilesText()
{
	const int Version = Preferences().GetClientVersion();
	// 7.40 is played with the files of 7.55 (TObjectTypes::LoadTable).
	std::string Text = HasObjectTable(Version)
		? std::format("To play {} you need the files of the game client 7.55:\n{}, {} and {}.", ClientVersionName(Version), buildconfig::DataFileName, buildconfig::SpriteFileName, buildconfig::PictureFileName)
		: std::format("To play {} you need the files of its game client:\n{}, {} and {}.", ClientVersionName(Version), buildconfig::DataFileName, buildconfig::SpriteFileName, buildconfig::PictureFileName);
	Text += "\nPut them into this folder, then try again:\n";
	const std::string Its = Preferences().GetGameFolder(Version);
	// The window is as wide as its longest line: a long path goes on in the next one, after a separator.
	constexpr std::size_t MaxLine = 50;
	for (std::size_t From = 0; From < Its.size();) {
		std::size_t Count = Its.size() - From;
		if (Count > MaxLine) {
			const std::size_t Separator = Its.find_last_of("/\\", From + MaxLine - 1);
			Count = Separator != std::string::npos && Separator > From ? Separator + 1 - From : MaxLine;
		}
		Text.append("\n").append(Its, From, Count);
		From += Count;
	}
	return Text;
}

// "Enter Game".
class TLoginModel final : public TDialogModel {
public:
	explicit TLoginModel(void (*ItsOpenURL)(const char *URL)) : TDialogModel("login"), OpenURL(ItsOpenURL)
	{
		for (const int Known : ClientVersions)
			if (CanBeWithoutFiles() || Known == CLIENT_VERSION_772 || Known == Preferences().GetClientVersion() || Preferences().HasGameFolder(Known)) Versions.push_back(Known);
		const settings::TServerValues &Its = Preferences().GetServerValues();
		if constexpr (IsServerShown) LoginSecrets().FillServer(Its.Port != 0 && !Its.Address.empty() ? std::format("{}:{}", Its.Address, Its.Port) : std::string(Its.Address));
		Open = this;
		FillAccount();
		Focus = !LoginSecrets().Account().empty() ? "password" : IsServerShown && LoginSecrets().Server().empty() ? "server"
																												  : "account";
	}
	~TLoginModel() override
	{
		if (Open != this) return;
		LoginSecrets().End();
		Open = nullptr;
	}

	// What a developer has forced is missing.
	TJson Values() override
	{
		TTable Its{{"title", Text("Enter Game")}, {"asksForName", Flag(HasNames)}, {"focus", Text(Focus)}};
		if constexpr (IsVersionShown) {
			TList Names;
			for (std::size_t Index = 0; Index < Versions.size(); ++Index) {
				Names.push_back(Text(ClientVersionName(Versions[Index])));
				if (Versions[Index] == Preferences().GetClientVersion()) Its.insert_or_assign("version", Number(static_cast<double>(Index) + 1));
			}
			Its.insert_or_assign("versions", TJson{std::move(Names)});
		}
		if constexpr (IsServerShown) Its.insert_or_assign("asksForServer", Flag(true));
		if constexpr (IsRememberShown) Its.insert_or_assign("remembers", Flag(Preferences().GetRememberLogin()));
		if constexpr (IsPasswordShown) Its.insert_or_assign("remembersPassword", Flag(Preferences().GetRememberPassword()));
		return {std::move(Its)};
	}

	// "account": the page for a new one. "version": the client's at once.
	std::string Answer(std::string_view Button, const TJson &Its) override
	{
		if (Button == "account") {
			OpenURL(buildconfig::LinkSignup);
			return {};
		}
		if (Button == "version") {
			if constexpr (IsVersionShown) {
				const int Index = NumberOf(Its, "version", 0);
				if (Index >= 1 && std::cmp_less_equal(Index, Versions.size())) Later([this, To = Versions[static_cast<std::size_t>(Index) - 1]] {
					if (Open == this) Switch(To);
				});
			}
			return {};
		}
		if (Button == "ok") {
			if constexpr (IsRememberShown)
				if (!HasFlag(Its, "remembers")) return NoValues;
			if constexpr (IsPasswordShown)
				if (!HasFlag(Its, "remembersPassword")) return NoValues;
			LogIn(Its);
		}
		LoginSecrets().End();
		Close();
		return {};
	}

private:
	static inline const TLoginModel *Open = nullptr;
	void (*OpenURL)(const char *URL);
	std::vector<int> Versions;
	const char *Focus = "account";
	bool HasNames = false;      // 8.60: the account is a name
	static inline int Asks = 0; // for a password, of all these windows

	// The account of the client's version, with the login that is saved for it.
	void FillAccount()
	{
		const TPreferences &Saved = Preferences();
		HasNames = HasAccountNames(Saved.GetClientVersion());
		LoginSecrets().Begin(HasNames);
		const std::string Account = SavedAccount(HasNames);
		if (Account.empty()) return;
		LoginSecrets().Fill(Account, {});
		// It may come later, when the player has unlocked the store, or has typed something else.
		LoadLoginPassword(HasNames, [this, Asked = ++Asks, Account, Server = LoginSecrets().Server()](const std::string &Password) {
			if (Asked == Asks && Open == this && LoginSecrets().Account() == Account && LoginSecrets().Server() == Server && LoginSecrets().Password().empty()) LoginSecrets().FillPassword(Password);
		});
	}

	// What was typed stays where the kind of account is the same.
	void Switch(int To)
	{
		SwitchClientVersion(To);
		if (HasAccountNames(Preferences().GetClientVersion()) != HasNames) {
			FillAccount();
			Focus = LoginSecrets().Account().empty() ? "account" : "password";
		}
		++Version;
	}

	// It saves the login, or forgets a saved one. A bad server shows why, and nothing is sent.
	static void LogIn(const TJson &Its)
	{
		// The player may have put them there since.
		if (!ObjectTypes().HasFiles()) {
			if (!Preferences().FindGameFiles()) return TellProblem(MissingFilesText());
			ReadGameFiles();
		}
		TPreferences &Saved = Preferences();
		const bool IsName = HasAccountNames(Saved.GetClientVersion());
		const TSavedLogin Before = SavedLogin(IsName);
		if constexpr (IsServerShown) {
			if (const std::string Wrong = ApplyServer(LoginSecrets().Server()); !Wrong.empty()) return TellProblem(Wrong);
		}
		bool Remembers = Saved.GetRememberLogin(); // forced: the developer's value
		if constexpr (IsRememberShown) Remembers = FlagOf(Its, "remembers");
		bool RemembersPassword = buildconfig::Enforce(buildconfig::OptionRememberPassword, false);
		if constexpr (IsPasswordShown) RemembersPassword = FlagOf(Its, "remembersPassword");
		const bool Stores = Remembers || Saved.GetRememberLogin();
		const std::string &Account = LoginSecrets().Account(), &Password = LoginSecrets().Password();
		if (IsName) { // as typed (Tibia.exe 8.60 FUN_00485fb0)
			Session().SetAccountName(Account.c_str(), Password.c_str());
			if (Stores) Saved.SetLoginName(Remembers, Account.c_str());
		} else {
			int Number = 0; // the field takes digits only
			(void)std::from_chars(Account.data(), Account.data() + Account.size(), Number);
			Session().SetAccount(Number, Password.c_str());
			if (Stores) Saved.SetLogin(Remembers, Number);
		}
		KeepLoginPassword(Before, Remembers && RemembersPassword, IsName, Password);
		Saved.SavePreferences(Talk()); // also the server and the version
		Interaction().AddMessage(MESSAGE_CONNECT_LOGIN_SERVER, 0, 0);
		Interaction().AddMessage(MESSAGE_CONNECTING_LOGIN_DIALOG, 0, 0);
	}
};

// "Select Character". It closes when nothing was pressed for a time.
class TCharactersModel final : public TDialogModel {
public:
	explicit TCharactersModel(int Tenths) : TDialogModel("characters"), Time(Tenths) { Pressed(); }

	TJson Values() override
	{
		TList Characters;
		const int Count = Session().GetAccountCharacters();
		for (int Index = 0; Index < Count; ++Index) Characters.push_back({TTable{{"name", Text(Session().GetCharacterName(Index))}, {"world", Text(Session().GetCharacterWorld(Index))}}});
		const bool HasPlayed = Session().GetConnectionState() == CONNECTION_IN_GAME && Session().GetActiveCharacter() < Count;
		TTable Status;
		AddParts(Status, StatusText().c_str(), 200, 28);
		return {TTable{{"title", Text("Select Character")}, {"characters", {std::move(Characters)}}, {"selected", Number(HasPlayed ? Session().GetActiveCharacter() + 1 : 1)}, {"status", {std::move(Status)}}}};
	}

	// It logs out of a running game first.
	std::string Answer(std::string_view Button, const TJson &Its) override
	{
		const int Index = NumberOf(Its, "character", 0);
		if (Button == "ok" && Index >= 1 && Index <= Session().GetAccountCharacters()) {
			Session().SetActiveCharacter(Index - 1);
			if (Session().GetConnectionState() == CONNECTION_IN_GAME || Session().GetConnectionState() == CONNECTION_GAME_LOGIN_ANSWERED) {
				// Not while drawing: a server that closes at once would end the game before the client knows that it comes back.
				Later([] {
					Interaction().AddMessage(MESSAGE_RECONNECT, 0, 0);
					Communication().SendLogout();
				});
			} else {
				Interaction().AddMessage(MESSAGE_CONNECT_GAME_SERVER, 0, 0);
				Interaction().AddMessage(MESSAGE_CONNECTING_GAME_DIALOG, 0, 0);
			}
		}
		Close();
		return {};
	}
	void Tick() override
	{
		if (Timer != nullptr && Timer->IsExpired()) Close();
	}
	void Pressed() override
	{
		if (Time > 0) Timer = std::make_unique<TTimer>(Time, TCallback(nullptr, 0));
	}

private:
	int Time;
	std::unique_ptr<TTimer> Timer;

	static std::string StatusText()
	{
		const TRGBColor Color = SkinProperties().Dialog.TextFont.Color;
		const std::string Plain = std::format("<font=4><red={}><green={}><blue={}>", Color.R, Color.G, Color.B), Front = Plain + "Account Status:\n";
		const int Days = Session().GetPremiumDays();
		if (Days == 0) return Front + "Free Account";
		if (Days == PREMIUM_DAYS_GRATIS) return Front + "Gratis Premium Account\n";
		const std::string Left = std::format("{} day{} left", Days, Days < 2 ? "" : "s");
		return Days < 14 ? std::format("{}Premium Account (<red=248><green=96><blue=96>{}{})", Front, Left, Plain.substr(Plain.find("<red"))) : std::format("{}Premium Account ({})", Front, Left);
	}
};

} // namespace

TDialogModelOwner LoginModel(void (*OpenURL)(const char *URL)) { return std::make_unique<TLoginModel>(OpenURL); }

TDialogModelOwner CharactersModel(int Timeout) { return std::make_unique<TCharactersModel>(Timeout); }

} // namespace patella

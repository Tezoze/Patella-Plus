// ShopDialogModels.cpp (Patella-Plus, not in the original): what 10.98's Market and Store, the server's own dialogs and the premium
// features show, and what their answers do (DialogModels.h). The server's side of them is in Shops.h.

#include "DialogModels.h"

#include "Communication.h"
#include "Creatures.h"
#include "Events.h"
#include "MainWindow.h"
#include "Objects.h"
#include "Shops.h"
#include "Status.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <ctime>
#include <format>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace patella {

namespace {

using namespace model;

// In the computer's own time zone, as the original.
std::string TimeText(std::uint32_t Seconds)
{
	const auto Time = static_cast<std::time_t>(Seconds);
	std::tm Its{};
#ifdef _WIN32
	if (localtime_s(&Its, &Time) != 0) return "unknown";
#else
	if (localtime_r(&Time, &Its) == nullptr) return "unknown";
#endif
	return std::format("{:04}-{:02}-{:02} {:02}:{:02}", Its.tm_year + 1900, Its.tm_mon + 1, Its.tm_mday, Its.tm_hour, Its.tm_min);
}

std::string Lower(std::string Its)
{
	for (char &Letter : Its) Letter = static_cast<char>(std::tolower(static_cast<unsigned char>(Letter)));
	return Its;
}

// ---- A dialog of the server ----

class TServerDialogModel final : public TDialogModel {
public:
	explicit TServerDialogModel(std::uint32_t Id) : TDialogModel("server-dialog"), Its(Communication().ServerDialogs[Id]) { Communication().ServerDialogs.erase(Id); }
	TJson Values() override
	{
		const auto ListOfButtons = [](const std::vector<TServerButton> &Buttons) {
			TList All;
			for (const TServerButton &One : Buttons) All.push_back({TTable{{"id", Number(One.Id)}, {"text", Text(One.Text)}}});
			return TJson{std::move(All)};
		};
		return {TTable{{"title", Text(Its.Title)}, {"text", Text(Its.Text)}, {"buttons", ListOfButtons(Its.Buttons)}, {"choices", ListOfButtons(Its.Choices)}, {"enter", Number(Its.Enter)}, {"escape", Number(Its.Escape)}}};
	}
	// "answer" with the numbers of a button and of a choice.
	std::string Answer(std::string_view Button, const TJson &Given) override
	{
		if (Button != "answer") return {};
		const int Pressed = NumberOf(Given, "button", -1);
		if (!Has(Its.Buttons, Pressed)) return {};
		Send(Pressed, NumberOf(Given, "choice", 0));
		return {};
	}
	void Cancel() override { Send(Its.Escape, 0); }

private:
	static bool Has(const std::vector<TServerButton> &Buttons, int Id)
	{
		return std::ranges::any_of(Buttons, [Id](const TServerButton &One) { return One.Id == Id; });
	}
	void Send(int Button, int Choice) const
	{
		Communication().SendServerDialog(Its.Id, Button, Has(Its.Choices, Choice) ? Choice : 0);
		Close();
	}
	TServerDialog Its;
};

// ---- The Market ----

constexpr int MOST_PRICE = 999999999;
constexpr int MOST_AMOUNT = 64000, MOST_AMOUNT_OF_SINGLES = 2000;
constexpr int ALL_WEAPONS = 255;

// In the original's order, with the numbers of Tibia.dat.
struct TCategory {
	int Number;
	const char *Name;
};
constexpr TCategory Categories[] = {{2, "Amulets"}, {1, "Armors"}, {3, "Boots"}, {4, "Containers"}, {5, "Decoration"}, {6, "Food"}, {7, "Helmets and Hats"}, {8, "Legs"}, {9, "Others"}, {10, "Potions"}, {22, "Premium Scrolls"}, {11, "Rings"}, {12, "Runes"},
	{13, "Shields"}, {23, "Tibia Coins"}, {14, "Tools"}, {15, "Valuables"}, {ALL_WEAPONS, "Weapons: All"}, {16, "Weapons: Ammunition"}, {17, "Weapons: Axes"}, {18, "Weapons: Clubs"}, {19, "Weapons: Distance"}, {20, "Weapons: Swords"}, {21, "Weapons: Wands"}};
constexpr std::array<const char *, 15> DetailNames = {"Armor", "Attack", "Capacity", "Defence", "Description", "Expires after", "Protection", "Minimum Required Level", "Minimum Required Magic Level", "Professions", "Spell", "Skill Boost", "Charges", "Weapon Type", "Weight"};

class TMarketModel final : public TDialogModel {
public:
	TMarketModel() : TDialogModel("market") { Pick(); }
	TJson Values() override
	{
		const TMarket &Its = Communication().Market;
		TList Names;
		for (const TCategory &One : Categories) Names.push_back(Text(One.Name));
		TTable All{{"title", Text("Market")}, {"categories", {std::move(Names)}}, {"category", Number(Category + 1)}, {"search", Text(Search)}, {"view", {View}}, {"balance", Number(Its.Balance)}, {"activeOffers", Number(Its.ActiveOffers)},
			{"isWaiting", Flag(Its.IsWaiting)}, {"ofLevel", Flag(OfLevel)}, {"ofVocation", Flag(OfVocation)}, {"inDepot", Flag(InDepot)}, {"mostPrice", Number(MOST_PRICE)}};
		TList Rows;
		for (const TMarketWare *const One : Shown) Rows.push_back({TTable{{"id", Number(One->Ware)}, {"name", Text(One->Name)}, {"owned", Number(OwnedOf(One->Ware))}}});
		All.insert_or_assign("wares", TJson{std::move(Rows)});
		if (const TMarketWare *const One = Find(Ware); One != nullptr)
			All.insert_or_assign("ware", TJson{TTable{{"id", Number(One->Ware)}, {"picture", Number(One->Picture)}, {"name", Text(One->Name)}, {"owned", Number(OwnedOf(One->Ware))}, {"most", Number(MostOf(One->Ware))}}});
		All.insert_or_assign("buy", OffersOf(Its.Buy, false));
		All.insert_or_assign("sell", OffersOf(Its.Sell, true));
		if (View == "details" && Its.DetailsOf == Ware && Ware != 0) All.insert_or_assign("details", Text(Details()));
		return {std::move(All)};
	}

	// Which offer is meant: "ends" and "counter".
	std::string Answer(std::string_view Button, const TJson &Its) override
	{
		TMarket &Market = Communication().Market;
		if (Button == "close") {
			Cancel();
		} else if (Button == "buy" || Button == "sell") { // from an offer to sell, and the other way round
			const TMarketOffer *const Offer = OfferAt(Button == "buy" ? Market.Sell : Market.Buy, Its);
			const int Amount = NumberOf(Its, "amount", 0);
			if (Offer == nullptr || Market.Browsed != Ware) return "This offer does not exist any more.";
			if (!In(Amount, 1, Offer->Amount)) return "This offer is not for so many.";
			if (Button == "buy" && static_cast<double>(Offer->Price) * Amount > Market.Balance) return "You do not have enough gold on your bank account.";
			if (Button == "sell" && Amount > OwnedOf(Ware)) return "You do not have so many of them in your depot.";
			Communication().SendAcceptOffer(*Offer, Amount);
		} else if (Button == "cancel-buy" || Button == "cancel-sell") {
			const TMarketOffer *const Offer = OfferAt(Button == "cancel-buy" ? Market.Buy : Market.Sell, Its);
			if (Offer == nullptr || Market.Browsed != MARKET_OWN_OFFERS) return "This offer does not exist any more.";
			Communication().SendCancelOffer(*Offer);
		} else if (Button == "create") {
			return Create(Its);
		}
		return {};
	}
	void Note(const TJson &Its) override
	{
		if (HasText(Its, "view")) {
			if (const std::string Now = TextOf(Its, "view"); Now != View && (Now == "offers" || Now == "details" || Now == "mine" || Now == "history")) {
				View = Now;
				++Version;
			}
		}
		const int NewCategory = std::clamp(NumberOf(Its, "category", Category + 1) - 1, 0, static_cast<int>(std::size(Categories)) - 1);
		const std::string NewSearch = HasText(Its, "search") ? TextOf(Its, "search").substr(0, 30) : Search;
		const auto FlagNow = [&Its](const char *Name, bool Before) { return HasFlag(Its, Name) ? FlagOf(Its, Name) : Before; };
		const bool NewLevel = FlagNow("ofLevel", OfLevel), NewVocation = FlagNow("ofVocation", OfVocation), NewDepot = FlagNow("inDepot", InDepot);
		if (NewCategory != Category || NewSearch != Search || NewLevel != OfLevel || NewVocation != OfVocation || NewDepot != InDepot) {
			Category = NewCategory;
			Search = NewSearch;
			OfLevel = NewLevel;
			OfVocation = NewVocation;
			InDepot = NewDepot;
			Pick();
			++Version;
		}
		if (const int Chosen = NumberOf(Its, "ware", Ware); Chosen != Ware && Find(Chosen) != nullptr) {
			Ware = Chosen;
			if (View == "mine" || View == "history") View = "offers";
			++Version;
		}
		// The server hears only of what is another one than it was asked for last.
		const int What = View == "mine" ? MARKET_OWN_OFFERS : View == "history" ? MARKET_OWN_HISTORY
																				: Ware;
		if (What != 0 && What != Communication().Market.Browsed) Communication().SendBrowseMarket(What);
	}
	void Tick() override
	{
		const TMarket &Its = Communication().Market;
		if (!Its.IsOpen) {
			Close(); // the server has ended it
		} else if (std::exchange(Changes, Its.Changes) != Its.Changes) {
			if (InDepot) Pick();
			++Version;
		}
	}
	void Cancel() override
	{
		if (Communication().Market.IsOpen) Communication().SendLeaveMarket();
		Close();
	}

private:
	static const TMarketWare *Find(int Number)
	{
		const std::vector<TMarketWare> &All = ObjectTypes().GetMarketWares();
		const auto Its = std::ranges::find(All, Number, &TMarketWare::Ware);
		return Its == All.end() ? nullptr : &*Its;
	}
	static int OwnedOf(int Number)
	{
		const auto Its = Communication().Market.Depot.find(Number);
		return Its == Communication().Market.Depot.end() ? 0 : Its->second;
	}
	static int MostOf(int Number) { return ObjectTypes().GetObjectFlag(Number, CUMULATIVE) ? MOST_AMOUNT : MOST_AMOUNT_OF_SINGLES; }

	// A search looks into all categories.
	void Pick()
	{
		Shown.clear();
		const std::string Wanted = Lower(Search);
		const int Number = Categories[Category].Number, Vocation = Communication().Premium.Vocation, Level = PlayerState().GetLevel();
		for (const TMarketWare &One : ObjectTypes().GetMarketWares()) {
			if (Wanted.empty() ? One.Category != Number && (Number != ALL_WEAPONS || !In(One.Category, 16, 21)) : Lower(One.Name).find(Wanted) == std::string::npos) continue;
			if (OfLevel && One.Level > Level) continue;
			if (OfVocation && One.Vocations != 0 && (One.Vocations >> Vocation & 1) == 0) continue;
			if (InDepot && OwnedOf(One.Ware) == 0) continue;
			Shown.push_back(&One);
		}
		std::ranges::sort(Shown, {}, [](const TMarketWare *One) { return std::pair(Lower(One->Name), One->Ware); });
	}

	// The best one first; one's own by their ends.
	static TJson OffersOf(std::vector<TMarketOffer> Offers, bool IsToSell)
	{
		const int Browsed = Communication().Market.Browsed;
		const bool IsOwn = Browsed >= MARKET_OWN_OFFERS;
		std::ranges::sort(Offers, [IsOwn, IsToSell](const TMarketOffer &One, const TMarketOffer &Other) {
			if (!IsOwn && One.Price != Other.Price) return IsToSell ? One.Price < Other.Price : One.Price > Other.Price;
			return std::pair(One.Ends, One.Counter) < std::pair(Other.Ends, Other.Counter);
		});
		TList All;
		for (const TMarketOffer &One : Offers) {
			const TMarketWare *const Its = IsOwn ? Find(One.Ware) : nullptr;
			const char *const State = Browsed != MARKET_OWN_HISTORY ? "" : One.State == 1 ? "cancelled"
				: One.State == 2                                                          ? "expired"
				: One.State == 3                                                          ? (IsToSell ? "sold" : "bought")
																						  : "active";
			All.push_back({TTable{{"ends", Number(One.Ends)}, {"counter", Number(One.Counter)}, {"name", Text(!IsOwn ? One.Player : Its == nullptr ? "(unknown)"
																																				   : Its->Name)},
				{"amount", Number(One.Amount)}, {"price", Number(One.Price)}, {"until", Text(TimeText(One.Ends))}, {"state", {std::string(State)}}}});
		}
		return {std::move(All)};
	}
	static const TMarketOffer *OfferAt(const std::vector<TMarketOffer> &Offers, const TJson &Its)
	{
		const std::string Ends = TextOf(Its, "ends"); // a text: the number may be larger than an answer's
		const int Counter = NumberOf(Its, "counter", -1);
		const auto Found = std::ranges::find_if(Offers, [&Ends, Counter](const TMarketOffer &One) { return std::to_string(One.Ends) == Ends && One.Counter == Counter; });
		return Found == Offers.end() ? nullptr : &*Found;
	}

	[[nodiscard]] std::string Create(const TJson &Its) const
	{
		const bool Sells = FlagOf(Its, "sells");
		const int Amount = NumberOf(Its, "amount", 0), Price = NumberOf(Its, "price", 0);
		if (Find(Ware) == nullptr) return "Please select an object first.";
		if (!In(Amount, 1, MostOf(Ware))) return std::format("The amount must be between 1 and {}.", MostOf(Ware));
		if (!In(Price, 1, MOST_PRICE)) return std::format("The piece price must be between 1 and {} gold.", MOST_PRICE);
		if (Sells && Amount > OwnedOf(Ware)) return "You do not have so many of them in your depot.";
		const double Total = static_cast<double>(Price) * Amount;
		if (Fee(Total) + (Sells ? 0 : Total) > Communication().Market.Balance) return "You do not have enough gold on your bank account.";
		Communication().SendCreateOffer(Sells, Ware, Amount, static_cast<std::uint32_t>(Price), FlagOf(Its, "isAnonymous"));
		return {};
	}
	// A hundredth, between 20 and 1000 gold.
	static double Fee(double Total) { return std::clamp(static_cast<double>((static_cast<std::int64_t>(Total) + 99) / 100), 20.0, 1000.0); }

	static std::string Details()
	{
		const TMarket &Its = Communication().Market;
		std::string All;
		for (std::size_t i = 0; i < DetailNames.size(); ++i)
			if (!Its.Details[i].empty()) All += std::format("{}: {}\n", DetailNames[i], Its.Details[i]);
		const auto Add = [&All](const char *Name, const std::vector<TMarketStatistic> &Days) {
			std::uint64_t Transactions = 0, Total = 0;
			std::uint32_t Highest = 0, Lowest = 0;
			for (const TMarketStatistic &Day : Days) {
				if (Day.Transactions == 0) continue;
				Lowest = Transactions == 0 ? Day.Lowest : (std::min)(Lowest, Day.Lowest);
				Highest = (std::max)(Highest, Day.Highest);
				Transactions += Day.Transactions;
				Total += Day.Total;
			}
			All += std::format("\n{}\nNumber of Transactions: {}\nHighest Price: {}\nAverage Price: {}\nLowest Price: {}\n", Name, Transactions, Highest, Transactions == 0 ? 0 : Total / Transactions, Lowest);
		};
		Add("Buy Offers:", Its.Bought);
		Add("Sell Offers:", Its.Sold);
		return All;
	}

	int Category = 0, Ware = 0;
	std::string Search, View = "offers";
	bool OfLevel = false, OfVocation = false, InDepot = false;
	std::vector<const TMarketWare *> Shown;
	int Changes = Communication().Market.Changes;
};

// ---- The Store ----

constexpr std::size_t MOST_NAME = 29;

class TStoreModel final : public TDialogModel {
public:
	TStoreModel() : TDialogModel("store") {}
	TJson Values() override
	{
		const TStore &Its = Communication().Store;
		TList Tree, Offers, Entries;
		// Each with those below it.
		const auto Add = [&Tree](const TStoreCategory &One, bool IsBelow) {
			Tree.push_back({TTable{{"name", Text(One.Name)}, {"description", Text(One.Description)}, {"isBelow", Flag(IsBelow)}, {"state", Number(One.State)}}});
		};
		for (const TStoreCategory &One : Its.Categories) {
			if (!One.Parent.empty()) continue;
			Add(One, false);
			for (const TStoreCategory &Other : Its.Categories)
				if (Other.Parent == One.Name) Add(Other, true);
		}
		for (const TStoreOffer &One : Its.Offers) {
			TList Parts;
			for (const std::string &Part : One.Parts) Parts.push_back(Text(Part));
			Offers.push_back({TTable{{"id", Text(std::to_string(One.Id))}, {"name", Text(One.Name)}, {"description", Text(One.Description)}, {"price", Number(One.Price)}, {"usualPrice", Number(One.UsualPrice)}, {"state", Number(One.State)}, {"refusal", Text(One.Refusal)}, {"parts", {std::move(Parts)}}}});
		}
		for (const TStoreEntry &One : Its.History) Entries.push_back({TTable{{"time", Text(TimeText(One.Time))}, {"amount", Number(One.Amount)}, {"description", Text(One.Description)}}});
		return {TTable{{"title", Text("Store")}, {"isOpen", Flag(Its.IsOpen)}, {"coins", Number(Its.Coins)}, {"transferable", Number(Its.Transferable)}, {"isUpdating", Flag(Its.IsUpdating)}, {"categories", {std::move(Tree)}}, {"category", Text(Its.OffersOf)}, {"offers", {std::move(Offers)}},
			{"hasHistory", Flag(Its.HasHistory)}, {"history", {std::move(Entries)}}, {"page", Number(Its.Page)}, {"pages", Number(Its.Pages)}, {"wantsName", Text(Its.WantsName == 0 ? "" : std::to_string(Its.WantsName))}, {"message", Text(Its.Message)}, {"isProblem", Flag(Its.IsProblem)}, {"answers", Number(Its.Answers)}}};
	}
	std::string Answer(std::string_view Button, const TJson &Its) override
	{
		TStore &Store = Communication().Store;
		if (Button == "close") {
			Close();
		} else if (Button == "browse") {
			const std::string Name = TextOf(Its, "category");
			if (std::ranges::any_of(Store.Categories, [&Name](const TStoreCategory &One) { return One.Name == Name; })) Communication().SendBrowseStore(Name);
		} else if (Button == "buy") {
			const TStoreOffer *const Offer = OfferAt(TextOf(Its, "offer"));
			if (Offer == nullptr) return "This product is not offered any more.";
			if (!Offer->Refusal.empty()) return "The product is not available for this character.";
			if (Offer->Price > Store.Coins) return "You do not have enough Tibia Coins.";
			Store.WantsName = 0;
			Communication().SendBuyOffer(Offer->Id);
		} else if (Button == "name") {
			const std::string Name = TextOf(Its, "name").substr(0, MOST_NAME);
			if (Store.WantsName == 0) return {};
			if (Name.empty()) return "Please enter a character name!";
			Communication().SendBuyOffer(std::exchange(Store.WantsName, 0U), Name);
			Store.Changes++;
		} else if (Button == "no-name") {
			Store.WantsName = 0;
			Store.Changes++;
		} else if (Button == "gift") {
			const std::string Name = TextOf(Its, "name").substr(0, MOST_NAME);
			const int Amount = NumberOf(Its, "amount", 0);
			if (Name.empty()) return "Please enter a character name!";
			if (Amount < 1 || static_cast<std::uint32_t>(Amount) > Store.Transferable) return "Please select the amount of Tibia Coins";
			Communication().SendGiftCoins(Name, static_cast<std::uint32_t>(Amount));
		} else if (Button == "history") {
			const int Page = NumberOf(Its, "page", 0);
			if (Page == 0 || In(Page, 0, static_cast<int>(Store.Pages) - 1)) Communication().SendRequestHistory(static_cast<std::uint32_t>(Page));
		}
		return {};
	}
	void Tick() override
	{
		if (std::exchange(Changes, Communication().Store.Changes) != Communication().Store.Changes) ++Version;
	}

private:
	static const TStoreOffer *OfferAt(const std::string &Id)
	{
		const std::vector<TStoreOffer> &All = Communication().Store.Offers;
		const auto Its = std::ranges::find_if(All, [&Id](const TStoreOffer &One) { return std::to_string(One.Id) == Id; });
		return Its == All.end() ? nullptr : &*Its;
	}
	int Changes = 0;
};

// ---- The premium features ----

constexpr const char *PremiumFeatures[] = {"Access new areas with nasty monsters", "Train your skills while offline", "Learn new powerful spells", "Travel faster by boat", "Ride speedy mounts", "Wear all outfits", "Get daily 2h XP boost", "Lose less XP/skills at death", "Place buy/sell offers",
	"Rent and decorate houses", "Enlarge your VIP list", "Enlarge your depot", "Invite your friends into a private chat", "Get your character promoted", "Prove your combat skills in an arena"};

class TPremiumModel final : public TDialogModel {
public:
	TPremiumModel() : TDialogModel("premium") {}
	TJson Values() override
	{
		const TPremium &Its = Communication().Premium;
		std::string State = Its.IsPremium ? "Premium Account" : "Free Account";
		if (const std::int64_t Now = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count(); Its.IsPremium && Its.Until > Now) {
			const std::int64_t Days = (Its.Until - Now + 86399) / 86400;
			State += std::format(" ({} day{} left)", Days, Days == 1 ? "" : "s");
		}
		TList All;
		for (const char *const One : PremiumFeatures) All.push_back(Text(One));
		return {TTable{{"title", Text("Premium Features")}, {"state", Text(State)}, {"features", {std::move(All)}}}};
	}
	std::string Answer(std::string_view Button, [[maybe_unused]] const TJson &Its) override
	{
		Close();
		if (Button == "store" && GUI().MainWindow != nullptr) GUI().MainWindow->HandleEvent(EVENT_STORE);
		return {};
	}
};

} // namespace

TDialogModelOwner ServerDialogModel(std::uint32_t Id) { return std::make_unique<TServerDialogModel>(Id); }
TDialogModelOwner MarketModel() { return std::make_unique<TMarketModel>(); }
TDialogModelOwner StoreModel() { return std::make_unique<TStoreModel>(); }
TDialogModelOwner PremiumModel() { return std::make_unique<TPremiumModel>(); }

} // namespace patella

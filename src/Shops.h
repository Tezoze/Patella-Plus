// Shops.h (Patella-Plus, not in the original): what the server of 10.98 has sent for the Market, the Store, its own dialogs and the
// unjustified kills. ServerPackets.cpp fills them (TCommunication), and ShopDialogModels.cpp shows them, again when Changes has moved.

#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace patella {

// ---- A dialog of the server ----

struct TServerButton {
	std::string Text;
	int Id = 0;
};
struct TServerDialog {
	std::uint32_t Id = 0;
	std::string Title, Text;
	std::vector<TServerButton> Buttons, Choices;
	int Escape = 0, Enter = 0; // the buttons of these keys
};

// ---- The Market ----

inline constexpr int MARKET_OWN_HISTORY = 0xffff; // in the place of a ware
inline constexpr int MARKET_OWN_OFFERS = 0xfffe;

struct TMarketOffer {
	std::uint32_t Ends = 0; // with Counter: which one it is
	int Counter = 0;
	int Ware = 0;
	int Amount = 0; // 0: it is gone
	std::uint32_t Price = 0;
	std::string Player; // of the offers for a ware
	int State = 0;      // in the history: 0 active, 1 cancelled, 2 expired, 3 accepted
};
struct TMarketStatistic {
	std::uint32_t Transactions = 0, Total = 0, Highest = 0, Lowest = 0;
};
struct TMarket {
	bool IsOpen = false;
	double Balance = 0; // of the bank, 8 bytes
	int ActiveOffers = 0;
	std::map<int, int> Depot; // how many the player has of each ware
	int Browsed = 0;          // the ware or one of the two above, 0 none yet
	bool IsWaiting = false;   // for the first answer
	std::vector<TMarketOffer> Buy, Sell;
	int DetailsOf = 0;
	std::array<std::string, 15> Details;
	std::vector<TMarketStatistic> Bought, Sold; // a day each
	int Changes = 0;
};

// ---- The Store ----

struct TStoreCategory {
	std::string Name, Description, Parent;
	int State = 0; // 1 new, 2 sale, 3 for a limited time
};
struct TStoreOffer {
	std::uint32_t Id = 0;
	std::string Name, Description;
	std::uint32_t Price = 0, UsualPrice = 0; // the latter only in a sale
	int State = 0;                           // as a category's
	std::string Refusal;                     // why this character can't buy it
	std::vector<std::string> Parts;
};
struct TStoreEntry {
	std::uint32_t Time = 0;
	int Amount = 0;
	std::string Description;
};
struct TStore {
	bool IsOpen = false; // the categories are there
	std::uint32_t Coins = 0, Transferable = 0;
	bool IsUpdating = false; // the coins
	std::vector<TStoreCategory> Categories;
	std::string OffersOf;
	std::vector<TStoreOffer> Offers;
	std::uint32_t Page = 0, Pages = 0;
	bool HasHistory = false;
	std::vector<TStoreEntry> History;
	std::uint32_t WantsName = 0; // the offer that needs a new name
	std::string Message;         // the last answer to a purchase or a gift
	bool IsProblem = false;
	int Answers = 0; // counts them
	int Changes = 0;
};

// ---- The player ----

// How much of an unjustified kill's bar is full in a day, a week and a month, and how many are left.
struct TUnjustifiedPoints {
	std::array<int, 3> Percent{}, Left{};
	int SkullDays = 0;
};
struct TPremium {
	bool IsPremium = false;
	std::uint32_t Until = 0; // seconds since 1970, 0 unknown
	int Vocation = 0;        // as the Market's wares count them: 1 knight, 2 paladin, 3 sorcerer, 4 druid
};

} // namespace patella

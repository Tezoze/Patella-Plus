// ServerPackets.cpp (Patella-Plus, not in the original): the packets of 10.98's Market, Store and server dialogs, both ways, as
// Tibia.exe 10.98 reads and writes them (FUN_0049e6c0's handlers from 0x436000 to 0x43c000). Members of TCommunication.

#include "Communication.h"

#include "Events.h"
#include "Inventory.h"
#include "Network.h"
#include "Shops.h"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace {

constexpr int ENTRIES_PER_PAGE = 16;

// An offer that is known already is replaced, and one without an amount is gone.
void Merge(std::vector<patella::TMarketOffer> &Offers, patella::TMarketOffer Its)
{
	const auto Found = std::ranges::find_if(Offers, [&Its](const patella::TMarketOffer &One) { return One.Ends == Its.Ends && One.Counter == Its.Counter; });
	if (Its.Amount == 0) {
		if (Found != Offers.end()) Offers.erase(Found);
	} else if (Found != Offers.end()) {
		*Found = std::move(Its);
	} else {
		Offers.push_back(std::move(Its));
	}
}

} // namespace

std::string patella::TCommunication::ReadText()
{
	const std::unique_ptr<char[]> Text(Network.GetString()); // NOLINT(modernize-avoid-c-arrays): GetString's block
	return Text.get();
}

void patella::TCommunication::ClearServerWindows()
{
	ServerDialogs.clear();
	Market = {};
	Store = {};
	Unjustified = {};
	StoreInbox = 0;
}

// ---- What the server sends ----

void patella::TCommunication::ReceiveServerDialog()
{
	TServerDialog Its;
	Its.Id = Network.GetQuad();
	Its.Title = ReadText();
	Its.Text = ReadText();
	for (std::vector<TServerButton> *const List : {&Its.Buttons, &Its.Choices}) {
		for (int i = Network.GetByte(); i > 0; i--) {
			TServerButton Button;
			Button.Text = ReadText();
			Button.Id = Network.GetByte();
			List->push_back(std::move(Button));
		}
	}
	Its.Escape = Network.GetByte();
	Its.Enter = Network.GetByte();
	const bool IsFirst = Network.GetByte() != 0;
	const auto Id = static_cast<std::intptr_t>(Its.Id);
	ServerDialogs.insert_or_assign(Its.Id, std::move(Its));
	if (IsFirst) Interaction().AddMessageFirst(MESSAGE_SERVER_DIALOG, Id, 0);
	else Interaction().AddMessage(MESSAGE_SERVER_DIALOG, Id, 0);
}

void patella::TCommunication::ReceiveMarketEnter()
{
	const std::uint32_t Low = Network.GetQuad();
	const std::uint32_t High = Network.GetQuad();
	Market.Balance = High * 4294967296.0 + Low;
	Market.ActiveOffers = Network.GetByte();
	Market.Depot.clear();
	for (int i = Network.GetWord(); i > 0; i--) {
		const int Ware = Network.GetWord();
		Market.Depot[Ware] = Network.GetWord();
	}
	Market.Changes++;
	if (!std::exchange(Market.IsOpen, true)) Interaction().AddMessage(MESSAGE_MARKET_DIALOG, 0, 0);
}

void patella::TCommunication::ReceiveMarketDetail()
{
	Market.DetailsOf = Network.GetWord();
	for (std::string &Line : Market.Details) Line = ReadText();
	for (std::vector<TMarketStatistic> *const List : {&Market.Bought, &Market.Sold}) {
		List->clear();
		for (int i = Network.GetByte(); i > 0; i--) {
			TMarketStatistic Its;
			Its.Transactions = Network.GetQuad();
			Its.Total = Network.GetQuad();
			Its.Highest = Network.GetQuad();
			Its.Lowest = Network.GetQuad();
			List->push_back(Its);
		}
	}
	Market.Changes++;
}

// All offers, or later only those that have changed.
void patella::TCommunication::ReceiveMarketBrowse()
{
	const int What = Network.GetWord();
	const bool IsOwn = What >= MARKET_OWN_OFFERS;
	const bool IsShown = What == Market.Browsed;
	for (std::vector<TMarketOffer> *const List : {&Market.Buy, &Market.Sell}) {
		for (uint32 i = Network.GetQuad(); i > 0; i--) {
			TMarketOffer Its;
			Its.Ends = Network.GetQuad();
			Its.Counter = Network.GetWord();
			Its.Ware = IsOwn ? Network.GetWord() : What;
			Its.Amount = Network.GetWord();
			Its.Price = Network.GetQuad();
			if (!IsOwn) Its.Player = ReadText();
			if (What == MARKET_OWN_HISTORY) Its.State = Network.GetByte();
			if (IsShown) Merge(*List, std::move(Its));
		}
	}
	if (IsShown) Market.IsWaiting = false;
	Market.Changes++;
}

void patella::TCommunication::ReadCoins()
{
	Store.Coins = Network.GetQuad();
	Store.Transferable = Network.GetQuad();
	Store.IsUpdating = false;
	Store.Changes++;
}

void patella::TCommunication::ReceiveStore()
{
	if (Network.GetByte() == 1) ReadCoins();
	Store.Categories.clear();
	for (int i = Network.GetWord(); i > 0; i--) {
		TStoreCategory Its;
		Its.Name = ReadText();
		Its.Description = ReadText();
		Its.State = Network.GetByte();
		SkipPictures();
		Its.Parent = ReadText();
		Store.Categories.push_back(std::move(Its));
	}
	Store.IsOpen = true;
	Store.Changes++;
}

// Their pictures are on the store's own website, which this client does not ask.
void patella::TCommunication::SkipPictures()
{
	for (int i = Network.GetByte(); i > 0; i--) static_cast<void>(ReadText());
}

void patella::TCommunication::ReceiveStoreOffers()
{
	Store.OffersOf = ReadText();
	Store.Offers.clear();
	for (int i = Network.GetWord(); i > 0; i--) {
		TStoreOffer Its;
		Its.Id = Network.GetQuad();
		Its.Name = ReadText();
		Its.Description = ReadText();
		Its.Price = Network.GetQuad();
		Its.State = Network.GetByte();
		if (Its.State == 2) {
			static_cast<void>(Network.GetQuad()); // when the sale ends
			Its.UsualPrice = Network.GetQuad();
		}
		if (Network.GetByte() == 1) Its.Refusal = ReadText();
		SkipPictures();
		for (int Part = Network.GetWord(); Part > 0; Part--) {
			Its.Parts.push_back(ReadText());
			static_cast<void>(ReadText());
			SkipPictures();
			static_cast<void>(ReadText());
		}
		Store.Offers.push_back(std::move(Its));
	}
	Store.Changes++;
}

void patella::TCommunication::ReceiveStoreHistory()
{
	Store.Page = Network.GetQuad();
	Store.Pages = Network.GetQuad();
	Store.History.clear();
	for (int i = Network.GetByte(); i > 0; i--) {
		TStoreEntry Its;
		Its.Time = Network.GetQuad();
		static_cast<void>(Network.GetByte()); // what kind it is: the description says it
		Its.Amount = static_cast<int>(Network.GetQuad());
		Its.Description = ReadText();
		Store.History.push_back(std::move(Its));
	}
	Store.HasHistory = true;
	Store.Changes++;
}

void patella::TCommunication::ReceiveStoreAnswer(bool IsGood)
{
	static_cast<void>(Network.GetByte());
	Store.Message = ReadText();
	Store.IsProblem = !IsGood;
	Store.WantsName = 0;
	Store.Answers++;
	Store.Changes++;
	if (!IsGood) return;
	ReadCoins();
	if (!Store.OffersOf.empty()) SendBrowseStore(Store.OffersOf); // what can be bought once is refused now
}

void patella::TCommunication::ReceivePurchaseData()
{
	const std::uint32_t Offer = Network.GetQuad();
	if (Network.GetByte() != 1) return;
	Store.WantsName = Offer;
	Store.Changes++;
}

void patella::TCommunication::ReceiveUnjustifiedPoints()
{
	for (std::size_t i = 0; i < Unjustified.Percent.size(); i++) {
		Unjustified.Percent[i] = (std::min)(static_cast<int>(Network.GetByte()), 100);
		Unjustified.Left[i] = Network.GetByte();
	}
	Unjustified.SkullDays = Network.GetByte();
}

void patella::TCommunication::ReceiveBasicData()
{
	Premium.IsPremium = Network.GetByte() != 0;
	Premium.Until = Network.GetQuad();
	Premium.Vocation = Network.GetByte() % 10; // the promoted ones are 10 higher
	for (int i = Network.GetWord(); i > 0; i--) static_cast<void>(Network.GetByte());
}

// ---- What the client sends ----

void patella::TCommunication::SendServerDialog(std::uint32_t Id, int Button, int Choice)
{
	Network.BeginCommand(GAME_SEND_SERVER_DIALOG);
	Network.SendQuad(Id);
	Network.SendByte(static_cast<uint8>(Button));
	Network.SendByte(static_cast<uint8>(Choice));
	Network.SendCommand(true);
}

void patella::TCommunication::SendLeaveMarket()
{
	Network.BeginCommand(GAME_SEND_MARKET_LEAVE);
	Network.SendCommand(true);
	Market = {};
}

void patella::TCommunication::SendBrowseMarket(int What)
{
	Market.Browsed = What;
	Market.IsWaiting = true;
	Market.Buy.clear();
	Market.Sell.clear();
	Market.Changes++;
	Network.BeginCommand(GAME_SEND_MARKET_BROWSE);
	Network.SendWord(static_cast<uint16>(What));
	Network.SendCommand(true);
}

void patella::TCommunication::SendCreateOffer(bool Sells, int Ware, int Amount, std::uint32_t Price, bool IsAnonymous)
{
	Network.BeginCommand(GAME_SEND_MARKET_CREATE);
	Network.SendByte(Sells ? 1 : 0);
	Network.SendWord(static_cast<uint16>(Ware));
	Network.SendWord(static_cast<uint16>(Amount));
	Network.SendQuad(Price);
	Network.SendByte(IsAnonymous ? 1 : 0);
	Network.SendCommand(true);
}

void patella::TCommunication::SendCancelOffer(const TMarketOffer &Offer)
{
	Network.BeginCommand(GAME_SEND_MARKET_CANCEL);
	Network.SendQuad(Offer.Ends);
	Network.SendWord(static_cast<uint16>(Offer.Counter));
	Network.SendCommand(true);
}

void patella::TCommunication::SendAcceptOffer(const TMarketOffer &Offer, int Amount)
{
	Network.BeginCommand(GAME_SEND_MARKET_ACCEPT);
	Network.SendQuad(Offer.Ends);
	Network.SendWord(static_cast<uint16>(Offer.Counter));
	Network.SendWord(static_cast<uint16>(Amount));
	Network.SendCommand(true);
}

// Category: empty for the first page.
void patella::TCommunication::SendOpenStore(const std::string &Category)
{
	Store = {};
	Network.BeginCommand(GAME_SEND_STORE_OPEN);
	Network.SendByte(0);
	Network.SendString(Category.c_str());
	Network.SendCommand(true);
}

void patella::TCommunication::SendBrowseStore(const std::string &Category)
{
	Network.BeginCommand(GAME_SEND_STORE_BROWSE);
	Network.SendByte(0);
	Network.SendString(Category.c_str());
	Network.SendCommand(true);
}

// NewName: for an offer that asked for one.
void patella::TCommunication::SendBuyOffer(std::uint32_t Offer, const std::string &NewName)
{
	Network.BeginCommand(GAME_SEND_STORE_BUY);
	Network.SendQuad(Offer);
	Network.SendByte(NewName.empty() ? 0 : 1);
	if (!NewName.empty()) Network.SendString(NewName.c_str());
	Network.SendCommand(true);
}

void patella::TCommunication::SendGiftCoins(const std::string &Name, std::uint32_t Amount)
{
	Network.BeginCommand(GAME_SEND_GIFT_COINS);
	Network.SendString(Name.c_str());
	Network.SendQuad(Amount);
	Network.SendCommand(true);
}

// The first page is asked for with a packet of its own.
void patella::TCommunication::SendRequestHistory(std::uint32_t Page)
{
	Network.BeginCommand(Page == 0 ? GAME_SEND_STORE_HISTORY : GAME_SEND_STORE_HISTORY_PAGE);
	if (Page != 0) Network.SendQuad(Page);
	Network.SendByte(ENTRIES_PER_PAGE);
	Network.SendCommand(true);
}

// The bag that has no place on the body: used as what one wears.
void patella::TCommunication::SendOpenStoreInbox()
{
	if (StoreInbox != 0) SendUseObject(POSITION_NOT_ON_MAP, STORE_INBOX_POSITION, 0, StoreInbox, 0, Inventory.GetFreeContainer());
}

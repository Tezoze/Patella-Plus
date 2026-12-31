// Inventory.h: the player's body slots, the open containers and the trade
// offers, as the server last sent them.

#pragma once

#include "Objects.h" // TObject
#include "types/FixedString.h"
#include <array>

inline constexpr int BODY_POSITIONS = 10;
inline constexpr int STORE_INBOX_POSITION = 11; // Patella-Plus: 10.98's, which has no picture on the body
inline constexpr int OPEN_CONTAINERS = 16;
inline constexpr int CONTAINER_OBJECTS = 36; // our name
inline constexpr int OBJECTS_PER_OFFER = 100;

struct TContainer {
	bool IsOpen;
	TObject Object; // the container itself
	TFixedString<30> Name;
	int Capacity;
	bool HasParent; // can move up
	int Opening;    // ours: another number each time it is opened
	int Count;
	std::array<TObject, CONTAINER_OBJECTS> Objects;
	// Patella-Plus: 10.98's, of a container that has more objects than it shows: the first one's place and how many there are.
	int First;
	int Total;
	bool HasPages;
};

struct TOffer {
	TFixedString<30> Name; // the trading partner
	int Count;
	std::array<TObject, OBJECTS_PER_OFFER> Objects;
};
namespace patella {

class TObjectTypes;

// Inventory.cpp's data and functions: the body slots, the open containers and the two offers, every member 0 at the
// start; the functions are the members of the same names. TMapState owns it (MapState.h), last; it reads TObjectTypes'
// NoObject. The data is private.
class TInventory {
public:
	explicit TInventory(TObjectTypes &ObjectTypes);
	TInventory(const TInventory &) = delete;
	TInventory &operator=(const TInventory &) = delete;
	TInventory(TInventory &&) = delete;
	TInventory &operator=(TInventory &&) = delete;
	~TInventory() = default;

	void ClearBody();
	void ClearOffers();
	// Patella-Plus: the trade itself, for the modules: an offer may have no object, and a saved module asks again.
	[[nodiscard]] bool IsTrading() const { return Trading; }        // the own offer came
	[[nodiscard]] bool HasCounterOffer() const { return Answered; } // the partner's came
	[[nodiscard]] bool IsTradeAccepted() const { return Accepted; }
	void SetTradeAccepted() { Accepted = true; }
	[[nodiscard]] int GetOffersNumber() const { return OffersNumber; } // another one with each offer that comes
	[[nodiscard]] int GetOwnOfferCount() const;
	[[nodiscard]] int GetCounterOfferCount() const;
	void SetBodyObject(int Position, TObject Object);
	void DeleteBodyObject(int Position);
	TObject *GetBodyObject(int Position);
	void OpenContainer(int Container, TObject Object, const char *Name, int Capacity, bool HasParent);
	void CloseContainer(int Container);
	[[nodiscard]] bool IsContainerOpen(int Container) const;
	void InsertContainerObject(int Container, TObject Object);
	void AppendContainerObject(int Container, TObject Object);
	// Patella-Plus: 10.98's, whose places count from the container's first object, not from the page's.
	void SetContainerPage(int Container, bool HasPages, int Total, int First);
	void InsertContainerObjectAt(int Container, int Place, TObject Object);
	void DeleteContainerObjectAt(int Container, int Place, const TObject *Next); // Next: what comes up at the page's end
	[[nodiscard]] int GetContainerFirst(int Container) const;
	[[nodiscard]] int GetContainerTotal(int Container) const;
	[[nodiscard]] bool HasContainerPages(int Container) const;
	void ChangeContainerObject(int Container, int Position, TObject Object);
	bool DeleteContainerObject(int Container, int Position);
	[[nodiscard]] int GetContainerObjectCount(int Container) const;
	[[nodiscard]] TObject GetContainerObject(int Container) const;
	[[nodiscard]] TObject GetContainerContent(int Container, int Position) const;
	char *GetContainerName(int Container);
	[[nodiscard]] int GetContainerCapacity(int Container) const;
	[[nodiscard]] bool HasContainerParent(int Container) const;
	[[nodiscard]] int GetContainerOpening(int Container) const; // ours: another one each time it is opened
	void KeepContainerOpening(int Container, int Opening);      // Patella-Plus: the page it showed was sent again
	[[nodiscard]] int GetFreeContainer() const;
	bool SetOwnOffer(const char *Name);
	bool SetCounterOffer(const char *Name);
	void AddOwnOfferObject(TObject Object);
	void AddCounterOfferObject(TObject Object);
	char *GetOwnOfferName();
	char *GetCounterOfferName();
	[[nodiscard]] TObject GetOwnOfferObject(int Position) const;
	[[nodiscard]] TObject GetCounterOfferObject(int Position) const;
	void Init();
	void Reset();
	static void Exit();

private:
	TObjectTypes &ObjectTypes;

	std::array<TObject, BODY_POSITIONS> Body{};
	std::array<TContainer, OPEN_CONTAINERS> Containers{};
	TOffer OwnOffer{};
	TOffer CounterOffer{};
	bool Trading = false, Answered = false, Accepted = false; // Patella-Plus
	int OffersNumber = 0;                                     // Patella-Plus
	int Openings = 0;                                         // Patella-Plus: of containers
};

} // namespace patella

// The one client's inventory (Client.cpp).
patella::TInventory &Inventory();

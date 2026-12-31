// Inventory.cpp: the player's body slots, the open containers and the trade offers, as the server last sent them.

#include "Inventory.h"
#include "Objects.h"
#include "Utils.h"
#include "common.h"
#include "types/FixedString.h"
#include <algorithm>
#include <array>
#include <cstring>


// The data is TInventory's (Inventory.h).

patella::TInventory::TInventory(TObjectTypes &ObjectTypesRef) : ObjectTypes(ObjectTypesRef) {}

void patella::TInventory::ClearBody()
{
	for (int i = 0; i < BODY_POSITIONS; i++)
		Body[i] = ObjectTypes.NoObject;
}

void patella::TInventory::ClearOffers()
{
	OwnOffer.Count = 0;
	CounterOffer.Count = 0;
	Trading = Answered = Accepted = false;
}

int patella::TInventory::GetOwnOfferCount() const
{
	return OwnOffer.Count;
}

int patella::TInventory::GetCounterOfferCount() const
{
	return CounterOffer.Count;
}

// Positions count from 1.
void patella::TInventory::SetBodyObject(int Position, TObject Object)
{
	const int Pos = Position - 1;
	PATELLA_ASSERT_VALUES(In(Pos,0,BODY_POSITIONS-1), Pos);
	Body[Pos] = Object;
}

void patella::TInventory::DeleteBodyObject(int Position)
{
	SetBodyObject(Position, ObjectTypes.NoObject);
}

TObject *patella::TInventory::GetBodyObject(int Position)
{
	const int Pos = Position - 1;
	PATELLA_ASSERT_VALUES(In(Pos,0,BODY_POSITIONS-1), Pos);
	return &Body[Pos];
}

// The name is stored capitalised.
void patella::TInventory::OpenContainer(int Container, TObject Object, const char *Name, int Capacity, bool HasParent)
{
	PATELLA_ASSERT_VALUES(In(Container,0,OPEN_CONTAINERS-1), Container);
	PATELLA_ASSERT(!Containers[Container].IsOpen);
	PATELLA_ASSERT(Name!=nullptr);
	PATELLA_ASSERT_VALUES(strlen(Name)<30, strlen(Name));
	Containers[Container].IsOpen = true;
	Containers[Container].Object = Object;
	Containers[Container].Name.Assign(Name);
	CapitalizeString(Containers[Container].Name);
	Containers[Container].HasParent = HasParent;
	Containers[Container].Count = 0;
	Containers[Container].Capacity = Capacity;
	Containers[Container].Opening = ++Openings;
	Containers[Container].First = 0;
	Containers[Container].Total = 0;
	Containers[Container].HasPages = false;
}

void patella::TInventory::CloseContainer(int Container)
{
	PATELLA_ASSERT_VALUES(In(Container,0,OPEN_CONTAINERS-1), Container);
	PATELLA_ASSERT(Containers[Container].IsOpen);
	Containers[Container].IsOpen = false;
}

bool patella::TInventory::IsContainerOpen(int Container) const
{
	PATELLA_ASSERT_VALUES(In(Container,0,OPEN_CONTAINERS-1), Container);
	return Containers[Container].IsOpen;
}

// Puts the object in front; a full container loses its last object
// first.
void patella::TInventory::InsertContainerObject(int Container, TObject Object)
{
	PATELLA_ASSERT_VALUES(In(Container,0,OPEN_CONTAINERS-1), Container);
	PATELLA_ASSERT(Containers[Container].IsOpen);
	if (Containers[Container].Count >= CONTAINER_OBJECTS)
		DeleteContainerObject(Container, Containers[Container].Count - 1);
	for (int i = Containers[Container].Count; i > 0; i--)
		Containers[Container].Objects[i] = Containers[Container].Objects[i - 1];
	Containers[Container].Objects[0] = Object;
	Containers[Container].Count++;
}

// Ignored when the container is full.
void patella::TInventory::AppendContainerObject(int Container, TObject Object)
{
	PATELLA_ASSERT_VALUES(In(Container,0,OPEN_CONTAINERS-1), Container);
	PATELLA_ASSERT_VALUES(Containers[Container].IsOpen, Container);
	if (Containers[Container].Count < CONTAINER_OBJECTS) {
		Containers[Container].Objects[Containers[Container].Count] = Object;
		Containers[Container].Count++;
	}
}

// Ignored for a position outside the contents.
void patella::TInventory::ChangeContainerObject(int Container, int Position, TObject Object)
{
	PATELLA_ASSERT_VALUES(In(Container,0,OPEN_CONTAINERS-1), Container);
	PATELLA_ASSERT_VALUES(Containers[Container].IsOpen, Container);
	if (In(Position, 0, Containers[Container].Count - 1))
		Containers[Container].Objects[Position] = Object;
}

// True when the container was full, so the server can send the
// object that moves up into view.
bool patella::TInventory::DeleteContainerObject(int Container, int Position)
{
	PATELLA_ASSERT_VALUES(In(Container,0,OPEN_CONTAINERS-1), Container);
	PATELLA_ASSERT_VALUES(Containers[Container].IsOpen, Container);
	if (!In(Position, 0, Containers[Container].Count - 1))
		return false;
	for (int i = Position; i < Containers[Container].Count - 1; i++)
		Containers[Container].Objects[i] = Containers[Container].Objects[i + 1];
	Containers[Container].Count--;
	return Containers[Container].Count == CONTAINER_OBJECTS - 1;
}

void patella::TInventory::SetContainerPage(int Container, bool HasPages, int Total, int First)
{
	PATELLA_ASSERT_VALUES(IsContainerOpen(Container), Container);
	Containers[Container].HasPages = HasPages;
	Containers[Container].Total = Total;
	Containers[Container].First = First;
}

// An object before the page moves nothing on it that the server does not send again; a full page loses its last one.
void patella::TInventory::InsertContainerObjectAt(int Container, int Place, TObject Object)
{
	PATELLA_ASSERT_VALUES(IsContainerOpen(Container), Container);
	TContainer &Its = Containers[Container];
	Its.Total++;
	const int Position = Place - Its.First;
	const int Most = (std::min)(Its.Capacity, CONTAINER_OBJECTS);
	if (!In(Position, 0, (std::min)(Its.Count, Most - 1)))
		return;
	if (Its.Count >= Most)
		Its.Count = Most - 1;
	for (int i = Its.Count; i > Position; i--)
		Its.Objects[i] = Its.Objects[i - 1];
	Its.Objects[Position] = Object;
	Its.Count++;
}

void patella::TInventory::DeleteContainerObjectAt(int Container, int Place, const TObject *Next)
{
	PATELLA_ASSERT_VALUES(IsContainerOpen(Container), Container);
	TContainer &Its = Containers[Container];
	if (Its.Total > 0)
		Its.Total--;
	if (!In(Place - Its.First, 0, Its.Count - 1))
		return;
	static_cast<void>(DeleteContainerObject(Container, Place - Its.First));
	if (Next != nullptr)
		AppendContainerObject(Container, *Next);
}

int patella::TInventory::GetContainerFirst(int Container) const
{
	PATELLA_ASSERT_VALUES(IsContainerOpen(Container), Container);
	return Containers[Container].First;
}

int patella::TInventory::GetContainerTotal(int Container) const
{
	PATELLA_ASSERT_VALUES(IsContainerOpen(Container), Container);
	return Containers[Container].Total;
}

bool patella::TInventory::HasContainerPages(int Container) const
{
	PATELLA_ASSERT_VALUES(IsContainerOpen(Container), Container);
	return Containers[Container].HasPages;
}

int patella::TInventory::GetContainerObjectCount(int Container) const
{
	PATELLA_ASSERT_VALUES(In(Container,0,OPEN_CONTAINERS-1), Container);
	PATELLA_ASSERT_VALUES(Containers[Container].IsOpen, Container);
	return Containers[Container].Count;
}

// The container itself.
TObject patella::TInventory::GetContainerObject(int Container) const
{
	PATELLA_ASSERT_VALUES(In(Container,0,OPEN_CONTAINERS-1), Container);
	PATELLA_ASSERT_VALUES(Containers[Container].IsOpen, Container);
	return Containers[Container].Object;
}

TObject patella::TInventory::GetContainerContent(int Container, int Position) const
{
	PATELLA_ASSERT_VALUES(In(Container,0,OPEN_CONTAINERS-1), Container);
	PATELLA_ASSERT_VALUES(Containers[Container].IsOpen, Container);
	PATELLA_ASSERT_VALUES(In(Position,0,Containers[Container].Count-1), Position, Containers[Container].Count-1);
	return Containers[Container].Objects[Position];
}

char *patella::TInventory::GetContainerName(int Container)
{
	PATELLA_ASSERT_VALUES(In(Container,0,OPEN_CONTAINERS-1), Container);
	PATELLA_ASSERT_VALUES(Containers[Container].IsOpen, Container);
	return Containers[Container].Name;
}

int patella::TInventory::GetContainerCapacity(int Container) const
{
	PATELLA_ASSERT_VALUES(In(Container,0,OPEN_CONTAINERS-1), Container);
	PATELLA_ASSERT_VALUES(Containers[Container].IsOpen, Container);
	return Containers[Container].Capacity;
}

int patella::TInventory::GetContainerOpening(int Container) const
{
	PATELLA_ASSERT_VALUES(In(Container,0,OPEN_CONTAINERS-1), Container);
	return Containers[Container].Opening;
}

void patella::TInventory::KeepContainerOpening(int Container, int Opening)
{
	PATELLA_ASSERT_VALUES(IsContainerOpen(Container), Container);
	Containers[Container].Opening = Opening;
}

bool patella::TInventory::HasContainerParent(int Container) const
{
	PATELLA_ASSERT_VALUES(In(Container,0,OPEN_CONTAINERS-1), Container);
	PATELLA_ASSERT_VALUES(Containers[Container].IsOpen, Container);
	return Containers[Container].HasParent;
}

// The first closed container; 15 when all are open.
int patella::TInventory::GetFreeContainer() const
{
	int i = 0;
	for (i = 0; i < OPEN_CONTAINERS; i++) {
		if (!IsContainerOpen(i))
			return i;
	}
	return OPEN_CONTAINERS - 1;
}

bool patella::TInventory::SetOwnOffer(const char *Name)
{
	PATELLA_ASSERT_VALUES(OwnOffer.Count==0, OwnOffer.Count);
	PATELLA_ASSERT(Name!=nullptr);
	PATELLA_ASSERT_VALUES(strlen(Name)<30, strlen(Name));
	OwnOffer.Name.Assign(Name);
	Trading = true;
	++OffersNumber;
	return true;
}

// False while a counter offer is shown.
bool patella::TInventory::SetCounterOffer(const char *Name)
{
	if (CounterOffer.Count != 0)
		return false;
	PATELLA_ASSERT(Name!=nullptr);
	PATELLA_ASSERT_VALUES(strlen(Name)<30, strlen(Name));
	CounterOffer.Name.Assign(Name);
	Answered = true;
	++OffersNumber;
	return true;
}

void patella::TInventory::AddOwnOfferObject(TObject Object)
{
	PATELLA_ASSERT_VALUES(OwnOffer.Count<OBJECTS_PER_OFFER, OwnOffer.Count);
	OwnOffer.Objects[OwnOffer.Count] = Object;
	OwnOffer.Count++;
}

void patella::TInventory::AddCounterOfferObject(TObject Object)
{
	PATELLA_ASSERT_VALUES(CounterOffer.Count<OBJECTS_PER_OFFER, CounterOffer.Count);
	CounterOffer.Objects[CounterOffer.Count] = Object;
	CounterOffer.Count++;
}

char *patella::TInventory::GetOwnOfferName()
{
	PATELLA_ASSERT_VALUES(OwnOffer.Count>0, OwnOffer.Count);
	return OwnOffer.Name;
}

char *patella::TInventory::GetCounterOfferName()
{
	PATELLA_ASSERT_VALUES(CounterOffer.Count>0, CounterOffer.Count);
	return CounterOffer.Name;
}

TObject patella::TInventory::GetOwnOfferObject(int Position) const
{
	PATELLA_ASSERT_VALUES(In(Position,0,OwnOffer.Count-1), Position, OwnOffer.Count-1);
	return OwnOffer.Objects[Position];
}

TObject patella::TInventory::GetCounterOfferObject(int Position) const
{
	PATELLA_ASSERT_VALUES(In(Position,0,CounterOffer.Count-1), Position, CounterOffer.Count-1);
	return CounterOffer.Objects[Position];
}

void patella::TInventory::Init()
{
	ClearBody();
	for (int i = 0; i < OPEN_CONTAINERS; i++)
		Containers[i].IsOpen = false;
	ClearOffers();
}

void patella::TInventory::Reset()
{
	Init();
}

// Empty. ExitControl calls it where Inventory.cpp's exit belongs in the reverse order of InitControl.
void patella::TInventory::Exit()
{
}

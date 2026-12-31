// ItemSlots.cpp (Patella-Plus, not in the original): see ItemSlots.h. The rules are those of the original's windows of
// the inventory and the containers.

#include "ItemSlots.h"

#include "Communication.h"
#include "GUI.h"
#include "Inventory.h"
#include "Objects.h"
#include "Preferences.h"
#include "Status.h"
#include "Talk.h"
#include "common.h"
#include "mods/ClientHooks.h"
#include "mods/ModGame.h"
#include "mods/Mods.h"

#include <charconv>
#include <cstddef>
#include <system_error>

namespace patella {

namespace {

bool IsOnBody(TItemSlot Slot) { return In(Slot.y, 1, BODY_POSITIONS); }

// Where the packets want its place once more: the index among the things of a field.
int IndexOf(TItemSlot Slot) { return IsOnBody(Slot) ? 0 : Slot.z; }

// Type 0: there is nothing.
TObject ObjectIn(TItemSlot Slot)
{
	if (IsOnBody(Slot)) return *Inventory().GetBodyObject(Slot.y);
	const int Container = Slot.y - POSITION_CONTAINER_BASE;
	if (!In(Container, 0, OPEN_CONTAINERS - 1) || !Inventory().IsContainerOpen(Container) || !In(Slot.z, 0, Inventory().GetContainerObjectCount(Container) - 1)) return {};
	return Inventory().GetContainerContent(Container, Slot.z);
}

// All of Text is a number of at most four digits.
std::optional<int> NumberIn(std::string_view Text)
{
	int Number = 0;
	const auto [End, Error] = std::from_chars(Text.data(), Text.data() + Text.size(), Number);
	return Error == std::errc() && End == Text.data() + Text.size() && Text.size() <= 4 && Number >= 0 ? std::optional(Number) : std::nullopt;
}

// Whether a pile that is dropped asks for the count, the option "Drag Full Stacks": without it unless Ctrl is held, as the original;
// with it only when Ctrl is held. TMapWindow::LeftButtonUp follows the same rule for the floor.
bool AsksForCount(int Flags)
{
	const bool Ctrl = (Flags & KEY_CONTROL) != 0;
	return Preferences().GetDragFullStacks() ? Ctrl : !Ctrl;
}

void DropInto(TItemSlot Slot, int Flags)
{
	int Index = 0, x = 0, y = 0, z = 0;
	const TObject Its = *Interaction().GetDragObject(&Index, &x, &y, &z);
	if (x == POSITION_NOT_ON_MAP && y == Slot.y && (IsOnBody(Slot) || z == Slot.z)) return; // it is there
	const bool IsPile = ObjectTypes().GetObjectFlag(Its.Type, CUMULATIVE) && Its.Data >= 2;
	if (IsPile && (Flags & SHIFT_OR_BOTH_BUTTONS) == 0 && AsksForCount(Flags)) {
		Interaction().SetDragTarget(POSITION_NOT_ON_MAP, Slot.y, Slot.z);
		Interaction().AddMessage(MESSAGE_MOVE_OBJECTS_DIALOG, 0, 0);
		return;
	}
	const int Count = IsPile && (Flags & SHIFT_OR_BOTH_BUTTONS) == 0 ? Its.Data : 1;
	Communication().SendMoveObject(x, y, z, Its.Type, Index, POSITION_NOT_ON_MAP, Slot.y, Slot.z, Count);
}

} // namespace

std::optional<TItemSlot> SlotNamed(std::string_view Name)
{
	if (Name == "any") return TItemSlot{};
	if (const std::optional<std::size_t> Place = mods::WordIndex(mods::SlotWords, Name)) return TItemSlot{static_cast<int>(*Place) + 1, 0};
	constexpr std::string_view Bag = "bag-";
	if (!Name.starts_with(Bag)) return std::nullopt;
	Name.remove_prefix(Bag.size());
	const std::size_t Colon = Name.find(':');
	const std::optional<int> Container = NumberIn(Name.substr(0, Colon));
	if (!Container || *Container >= OPEN_CONTAINERS) return std::nullopt;
	const int y = POSITION_CONTAINER_BASE + *Container;
	if (Colon == std::string_view::npos) return TItemSlot{y, -1};
	const std::optional<int> Place = NumberIn(Name.substr(Colon + 1));
	return Place && In(*Place, 1, 255) ? std::optional(TItemSlot{y, *Place - 1}) : std::nullopt; // a byte in the packets
}

void PressSlot(TItemSlot Slot)
{
	if (const TObject Its = ObjectIn(Slot); Its.Type != 0) Interaction().SetDragObject(Its, IndexOf(Slot), POSITION_NOT_ON_MAP, Slot.y, Slot.z);
}

void ReleaseOnSlot(TItemSlot Slot, int Flags)
{
	const TObject Its = ObjectIn(Slot);
	switch (Interaction().GetActionState()) {
	case ACTIONSTATE_USE_WITH: {
		if (Its.Type == 0) return;
		int Index = 0, x = 0, y = 0, z = 0;
		const TObject Used = *Interaction().GetUseObject(&Index, &x, &y, &z);
		if (Used.Type != 0 && Used.Type != CREATURE) Communication().SendUseObjectWith(x, y, z, Used.Type, Index, POSITION_NOT_ON_MAP, Slot.y, Slot.z, Its.Type, IndexOf(Slot));
		return;
	}
	case ACTIONSTATE_TRADE_WITH: Talk().SetStatusMessage("Select a player to trade with.", false); return;
	case ACTIONSTATE_HOTKEY_OBJECT: // 8.00's: the hotkey options again, with it
		if (Its.Type != 0) Interaction().AddMessage(MESSAGE_HOTKEY_DIALOG, Its.Type, Its.Data);
		return;
	case ACTIONSTATE_MOD_TARGET:
		if (Its.Type != 0) Mods().Picked(mods::TargetOfObject(Its, POSITION_NOT_ON_MAP, Slot.y, Slot.z));
		return;
	case ACTIONSTATE_DRAGGING: DropInto(Slot, Flags); return;
	default:
		if (Flags != 0) UseSlot(Slot, Flags);
		return;
	}
}

void UseSlot(TItemSlot Slot, int Flags)
{
	if (Slot.y == 0 || Slot.z < 0) return;
	const TObject Its = ObjectIn(Slot);
	if (Its.Type == 0) return;
	Interaction().SetTradeInfo(0);
	Interaction().SetTradeObject(Its, IndexOf(Slot), POSITION_NOT_ON_MAP, Slot.y, Slot.z);
	Interaction().SetUseObject(Its, IndexOf(Slot), POSITION_NOT_ON_MAP, Slot.y, Slot.z);
	// Shift looks at it. With classic controls Ctrl opens the menu and a plain click uses it, else the other way round.
	if ((Flags & SHIFT_OR_BOTH_BUTTONS) != 0)
		Communication().SendLook(POSITION_NOT_ON_MAP, Slot.y, Slot.z, Its.Type, IndexOf(Slot));
	else if (((Flags & KEY_CONTROL) != 0) == Preferences().GetClassicControl())
		Interaction().AddMessage(MESSAGE_OBJECT_MENU, 0, 0);
	else if (ObjectTypes().GetObjectFlag(Its.Type, MULTIUSE))
		Interaction().AddMessage(MESSAGE_USE_WITH, 0, 0);
	else // what opens on the body gets a window of its own, what is in a bag opens in that bag's window
		Communication().SendUseObject(POSITION_NOT_ON_MAP, Slot.y, Slot.z, Its.Type, IndexOf(Slot), IsOnBody(Slot) ? Inventory().GetFreeContainer() : Slot.y - POSITION_CONTAINER_BASE);
}

} // namespace patella

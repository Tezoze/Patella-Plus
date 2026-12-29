// ItemSlots.h (Patella-Plus, not in the original): the places of the player's items, which the modules lay out with
// slot="..." and which take and give the items here, under the client's rules. The names:
//
//	head neck back body right left legs feet finger ammo   a place on the body
//	bag-2:5                                                the fifth place of the open container 2
//	bag-2                                                  the space around its places, which only takes: anywhere in it
//	any                                                    which only takes, too: the first free place that the server finds

#pragma once

#include <optional>
#include <string_view>

namespace patella {

// Of the position 0xffff, y, z, as the packets have it.
struct TItemSlot {
	int y = 0; // 1 to 10 on the body, 0x40 and the container's number, or 0 for any
	int z = 0; // in a container, from 0; -1: around the places
	bool operator==(const TItemSlot &) const = default;
};

[[nodiscard]] std::optional<TItemSlot> SlotNamed(std::string_view Name); // also of a container that isn't open

// The left button went down: what lies there may be dragged.
void PressSlot(TItemSlot Slot);
// It was let go: the end of a crosshair or of what is dragged. With Flags alone it is a click of the right button.
void ReleaseOnSlot(TItemSlot Slot, int Flags);
// The right button's click: the item's menu, a look, or its use.
void UseSlot(TItemSlot Slot, int Flags);

} // namespace patella

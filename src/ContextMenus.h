// ContextMenus.h: the help bubble and the context menus, which Control.cpp
// creates (the help bubble in action state 9, help mode). Patella-Plus: a
// module shows them (DialogModels.h); these say what is in them and where.
//
// THelpBubble finds the place for a help text next to the window it explains
// (Help.cpp's help area), on the side where it fits. A TContextMenu is a
// list of entries (TContextMenuEntry: a text, an optional shortcut and a
// callback) with separators between groups. Its subclasses fill it in their
// constructors and do the work of an entry in HandleEvent: the menus of a map
// object (TObjectContextMenu), of a creature in the battle list
// (TCreatureContextMenu), of a VIP (TBuddyContextMenu), of a console line
// (TTextContextMenu), of a line in the rule violation channel
// (TRequestContextMenu), of the console channel (TChannelContextMenu), of an
// edit line (TEditContextMenu) and of an automap point (TMarkContextMenu).

#pragma once

#include "common.h"
#include "GUI.h"
#include "Map.h"     // TCoordinate, TMark
#include "Status.h"  // SetActionState
#include "Objects.h" // TObject
#include "types/FixedString.h"

#include <string_view>

class TEditLine;      // DialogElements.h
class TFormattedText; // DialogElements.h

class THelpBubble : public TWindow {
public:
	THelpBubble(const char *HelpText);
	void SetSize(int Width, int Height) override;
	int GetMinimumWidth() override { return SkinProperties().HelpBubbleMinimumWidth; }
	int GetMinimumHeight() override { return SkinProperties().HelpBubbleMinimumHeight; }
	void Place(TWindow *Window);
	bool FitsIn(int &x, int &y, int &Width, int &Height, TWindow *Window);

	TFormattedText *Text;
};

// One entry of a context menu.
class TContextMenuEntry final : public TElement {
public:
	TContextMenuEntry(const char *_Text, const char *_Shortcut, TCallback _Callback);

	TFixedString<61> Text; // Patella-Plus: 50 in the original; the modules' menus have longer ones
	TFixedString<20> Shortcut;
	TCallback Callback;
};

// The base class of the menus.
class TContextMenu : public TWindow {
public:
	TContextMenu();
	// The subclasses override it; an entry of the base class only closes the
	// menu.
	void HandleEvent([[maybe_unused]] int Event) override { Interaction().SetActionState(ACTIONSTATE_NONE); }
	void AddEntry(int Event, const char *Text, const char *Shortcut);
	void AddSeparator();
	void AddModEntries(std::string_view Menu); // Patella-Plus: what mods have added to it (mods/ModGame.h: MenuWords), last

	bool Separator; // the next entry starts a new group
	bool Empty;     // no entry yet
};

// The menu of a map or inventory object: the looked-at object and the
// object to use (Status.cpp's GetTradeObject, GetUseObject) and the creature
// on the field (GetTradeInfo).
class TObjectContextMenu : public TContextMenu {
public:
	TObjectContextMenu();
	void HandleEvent(int Event) override;

	TObject LookedObject;
	int LookedObjectIndex; // the position on the field or in the container
	int LookedObjectX;     // 0xffff in a container or the inventory
	int LookedObjectY;     // then 64 plus the container number
	int LookedObjectZ;
	TObject UsedObject;
	int UsedObjectIndex;
	int UsedObjectX;
	int UsedObjectY;
	int UsedObjectZ;
	uint32 CreatureID; // 0 without a creature

private:
	bool HasModCreature = false; // Patella-Plus: mods have entries for it
};

// The menu of a creature in the battle list.
class TCreatureContextMenu : public TContextMenu {
public:
	TCreatureContextMenu(uint32 CreatureID);
	void HandleEvent(int Event) override;

	uint32 CreatureID;
};

// The menu of the VIP list, on a VIP or on the free space.
class TBuddyContextMenu : public TContextMenu {
public:
	TBuddyContextMenu(uint32 _CharacterID);
	void HandleEvent(int Event) override;

	uint32 CharacterID;
};

// The menu of a line in a console channel.
class TTextContextMenu : public TContextMenu {
public:
	TTextContextMenu(const std::string &_Key, int _Line);
	void HandleEvent(int Event) override;

	std::string Key; // Patella-Plus: these three: the channel's (Chats.h), which may go while the menu is open
	int LineId;
};

// The menu of a request in the rule violation channel.
class TRequestContextMenu : public TContextMenu {
public:
	TRequestContextMenu(const std::string &_Key, int _Line);
	void HandleEvent(int Event) override;

	std::string Key;
	int LineId;
};

// The menu of a channel of the console (its tab).
class TChannelContextMenu : public TContextMenu {
public:
	TChannelContextMenu(const std::string &_Key);
	void HandleEvent(int Event) override;

	std::string Key;
	bool ShowServerMessages; // the value "Show/Hide server messages" sets
};

// The menu of an edit line.
class TEditContextMenu : public TContextMenu {
public:
	TEditContextMenu(TEditLine *_Edit);
	void HandleEvent(int Event) override;

	TEditLine *Edit;
};

// Patella-Plus: the same for the console's line, which is the modules'.
class TLineContextMenu final : public TContextMenu {
public:
	TLineContextMenu(bool HasSelection);
	void HandleEvent(int Event) override;
};

// The point of the automap a mark menu is opened for. The automap view
// (Minimap.cpp) makes it with new and the
// menu's constructor deletes it; its constructor clears the coordinate and the
// mark.
struct TMarkMenuData {
	TMarkMenuData()
	{
		Coordinate.x = 0;
		Coordinate.y = 0;
		Coordinate.z = 0;
	}

	TCoordinate Coordinate; // the field
	TMark Mark;             // the mark there; x and y 0 without one
};

// The menu of a point of the automap.
class TMarkContextMenu : public TContextMenu {
public:
	TMarkContextMenu(TMarkMenuData *_Data);
	void HandleEvent(int Event) override;

	TMarkMenuData Data;
};

// Patella-Plus: the menu of 8.60's NPC trade window's list (Tibia.exe 8.60 FUN_004556e0): the other two sort orders of
// the shown mode and its options, without those a developer fixed (BuildConfig.h). A choice fills the list again.
class TNpcTradeContextMenu : public TContextMenu {
public:
	TNpcTradeContextMenu(bool Buy);
	void HandleEvent(int Event) override;
};

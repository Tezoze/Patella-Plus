// Help.h: the help bubble of the help mode and the event helps (hints).

#pragma once

#include "types/FixedString.h"
#include <vector>

inline constexpr int EVENTHELPS = 14;
inline constexpr int TUTORIALHINTS = 19; // Patella-Plus: 8.60's tutorial hints, 1 to 19

// The help numbers, named. Enumerators for the reason GUI.h gives at the modifier flags. No names of the original are
// known; each is taken from the title of the text Help.cpp returns for the number, or from the code that passes it.
//
// HELP_* are the Handle of THelp::SetHandle, THelp::GetHandle and THelp::GetText: what the help bubble of the help mode
// explains. 10-23 are parts of the screen, which the windows' HelpMouseMove set. 1000-1002 are things on the map,
// which TMapWindow::HelpMouseMove sets. 1100-1112 are the lens help of an object type, read from Tibia.dat (LENSHELP,
// Objects.h), so only THelp::GetText's case labels have them; a type without one has HELP_NONE (Objects.cpp).
enum : int {       // NOLINT(cppcoreguidelines-use-enum-class): int constants
	HELP_NONE = 0, // no bubble: an element that explains nothing, a field with nothing to explain
	// THelp::Init's, until the first THelp::SetHandle. Nothing sets it and it has no text, so that first call is always
	// a change, also when it sets HELP_NONE.
	HELP_UNSET = 1,
	HELP_AUTOMAP = 10,
	HELP_STATUS_BARS = 11,
	HELP_INVENTORY = 12,
	HELP_MINIMISED_INVENTORY = 13,
	HELP_COMBAT_CONTROLS_LARGE = 14, // TCombatControls with IsLarge: "Options" and "Help" are text buttons
	HELP_COMBAT_CONTROLS_SMALL = 15, // without IsLarge: the two are picture buttons
	HELP_CONTROL_BUTTONS = 16,       // Skills, Battle, VIP, Logout
	HELP_SKILLS = 17,
	HELP_BATTLE = 18,
	HELP_VIP = 19,
	HELP_OPEN_CONTAINERS = 20, // a container's window
	HELP_TRADE = 21,
	HELP_CONSOLE = 22,
	HELP_CONSOLE_CHANNELS = 23,    // the console's tab bar
	HELP_INFORMATION_BUTTONS = 24, // Patella-Plus: 8.00's large controls below the combat buttons
	HELP_NPC_TRADE = 25,           // Patella-Plus: 8.60's NPC trade window (NpcTradeWindow.h)
	HELP_CREATURES = 1000,         // a creature that is not the player
	HELP_YOUR_CHARACTER = 1001,
	HELP_CONTAINERS = 1002, // a container on the map without a lens help
	HELP_LADDERS = 1100,
	HELP_SEWER_GRATES = 1101,
	HELP_DUNGEON_FLOOR = 1102,
	HELP_LEVERS = 1103,
	HELP_DOORS = 1104,
	HELP_SPECIAL_DOORS = 1105,
	HELP_STAIRS = 1106,
	HELP_MAILBOXES = 1107,
	HELP_DEPOT_BOXES = 1108,
	HELP_DUSTBINS = 1109,
	HELP_STONE_PILES = 1110,
	HELP_SIGNS = 1111,
	HELP_BOOKS_AND_SCROLLS = 1112,
};

// HINT_* are the Number of AddEventHelp, GetEventHelpTitle and GetEventHelpText, what GetEventHelp and PopEventHelp
// return and what Preferences.cpp's KnownHints holds: the event helps, 1 to EVENTHELPS. The prefix is the original's
// other word for them ("unknown hint", the Hint of MapWindow.cpp's assertion), because EVENT_HELP and EVENT_HINTS
// are event numbers (Events.h). The names follow GetEventHelpTitle's titles. HINT_FIRST and HINT_LAST bound the loops
// of THintsDialog (Dialogs.cpp).
enum : int {       // NOLINT(cppcoreguidelines-use-enum-class): int constants
	HINT_NONE = 0, // GetEventHelp and PopEventHelp: the queue is empty
	HINT_FIRST_LOGIN = 1,
	HINT_FIRST = HINT_FIRST_LOGIN,
	HINT_NPC_CIPFRIED = 2,
	HINT_ROOKGAARD_CROSSROAD = 3,
	HINT_NPC_SEYMOUR = 4,
	HINT_BUYING_AND_SELLING = 5, // the shopkeepers of Rookgaard
	HINT_UNDERGROUND = 6,
	HINT_FIRST_EXPERIENCE_POINTS = 7,
	HINT_LEVEL_2 = 8,
	HINT_FIRST_SKILL_ADVANCE = 9,
	HINT_LEVEL_8 = 10,
	HINT_CONTINENT = 11, // the arrival on the mainland
	HINT_DEPOT = 12,
	HINT_PLAYER_KILLING = 13, // a creature with a skull
	HINT_LEVEL_20 = 14,       // "Level 20 and Security Information"
	HINT_LAST = HINT_LEVEL_20,
};

namespace patella {

// Help.cpp's state, with the file's functions as its members. TGUI owns it (GUI.h).
class THelp {
public:
	THelp() = default;
	THelp(const THelp &) = delete;
	THelp &operator=(const THelp &) = delete;
	THelp(THelp &&) = delete;
	THelp &operator=(THelp &&) = delete;
	~THelp() = default;

	void SetPosition(int x, int y);
	void MovePosition(int dx, int dy);
	void SetSize(int Width, int Height);
	void SetHandle(int Handle);
	void GetArea(int *x, int *y, int *Width, int *Height) const;
	[[nodiscard]] int GetHandle() const;
	bool TakeHandleChanged();
	void Init();
	// Empty, so static (as TCommunication::Exit).
	static void Exit();
	int GetEventHelp();
	int PopEventHelp();
	const char *GetText(int Handle);
	void AddEventHelp(int Number);
	void CheckEventHelpName(const char *Name);
	void CheckEventHelpPosition(int x, int y, int z);
	const char *GetEventHelpTitle(int Number);
	const char *GetEventHelpText(int Number);
	const char *GetCurrentText();
	// Patella-Plus: 8.60's ten seconds of blinking highlights after a tutorial hint (Tibia.exe 8.60 FUN_004c7a40): hints 2
	// and 14 the automap's marks (FUN_004c7b00), 5 and 9 the objects in containers (FUN_004c7b30), 5 also the slot of
	// SKIN_EMPTY_SLOT_4 (FUN_004c7b60).
	void StartTutorialHighlight(int Hint);
	// Patella-Plus: the marks' highlight alone, after a mark from the server (Tibia.exe 8.60 FUN_004c7af0).
	void StartMarksHighlight();
	bool IsMarksHighlighted();
	bool IsContainersHighlighted();
	bool IsSlotHighlighted();
	// Patella-Plus: 8.60's blinking at a tutorial hint itself (Tibia.exe 8.60 FUN_004c7980, message 0x3f): hint 3 the
	// Quests button for 30 seconds (FUN_004d1530), 7 the battle window for 10 (FUN_004c7ac0), 18 the chase button
	// for 10 (FUN_004d1380), 19 the status bars for 10 (FUN_004c7b90). Each blinks with Interaction's blink state.
	void StartTutorialAction(int Hint);
	bool IsQuestsButtonHighlighted();
	bool IsBattleHighlighted();
	bool IsChaseButtonHighlighted();
	bool IsStatusBarsHighlighted();
	// Patella-Plus: 8.60's tutorial hints 1 to TUTORIALHINTS, their titles and texts (FUN_004c77c0, FUN_004c78a0).
	static const char *GetTutorialHintTitle(int Hint);
	static const char *GetTutorialHintText(int Hint);

private:
	bool HelpHandleChanged{};
	int HelpHandle{}; // what the help bubble explains
	int HelpHeight{};
	int HelpWidth{};
	int HelpY{};
	int HelpX{};
	// A queue that appends at its end and pops at 0.
	std::vector<int> EventHelps;
	// Patella-Plus: the ends (GetMilliseconds) of the tutorial highlights, 0 for none.
	int MarksHighlightEnd{};
	int ContainersHighlightEnd{};
	int SlotHighlightEnd{};
	int QuestsButtonHighlightEnd{};
	int BattleHighlightEnd{};
	int ChaseButtonHighlightEnd{};
	int StatusBarsHighlightEnd{};
	TFixedString<2048> HelpText{};
};

} // namespace patella

// The one client's help (Client.cpp).
patella::THelp &Help();

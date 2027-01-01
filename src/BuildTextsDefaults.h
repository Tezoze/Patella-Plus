// BuildTextsDefaults.h: the texts players read that a developer may change for their own server: the ones that name
// the game, the client, its world or its makers, the help mode's bubbles, the hints and what shows them. BuildTexts.h
// includes this file and checks every value at compile time; include BuildTexts.h, not this.
//
// To change them, copy this file somewhere outside the repository, change the values in the copy and configure with
// -DPATELLA_BUILD_TEXTS=<your copy>: your file replaces this one, as -DPATELLA_BUILD_CONFIG does for
// BuildConfigDefaults.h (README.md, "Building for your own server"). The values here are the original's, byte for byte.
// Every name below must stay: a missing one fails the compile.
//
// Every text is ASCII; \n is a line break, and no other control character is allowed. Nothing here is read from
// Patella.ini or the environment. The texts are plain text in the program.

#pragma once

#include "BuildConfigTypes.h"

#include <array>

namespace patella::buildtexts {

using patella::buildconfig::THint;
using patella::buildconfig::THintArea;
using patella::buildconfig::THintCreature;

// --- The client's own texts --------------------------------------------------------------------------------------

// The Info dialog's first lines.
inline constexpr const char *ClientVersion = "Patella\nVersion 7.72";
// Patella-Plus: the same lines when 7.40 is the client version.
inline constexpr const char *ClientVersion740 = "Patella\nVersion 7.40";
// Patella-Plus: the same lines when 8.00 is the client version.
inline constexpr const char *ClientVersion800 = "Patella\nVersion 8.00";
inline constexpr const char *ClientVersion860 = "Patella\nVersion 8.60";
inline constexpr const char *ClientVersion1098 = "Patella\nVersion 10.98";
// The caption of the box of an error that ends the program, of the box of an internal error, and that box's text.
inline constexpr const char *ErrorCaption = "Tibia Error";
inline constexpr const char *InternalErrorCaption = "Tibia Error - Debug Assertion";
inline constexpr const char *InternalErrorText = "The Tibia client encountered a critical error and had to be stopped.";
// The box at the start where the window could not be found: its caption and its text.
inline constexpr const char *StartErrorCaption = "Tibia - Error";
inline constexpr const char *StartCorruptedText = "Application is corrupted! Please re-install Tibia.";
// The question of the window's close button while a character is in the game.
inline constexpr const char *LeaveQuestion = "Are you sure you want to leave Tibia?";
// The first line of a settings file the client creates: a comment, so it starts with '#' or ';'.
inline constexpr const char *SettingsFileComment = "# Patella-Modern's settings";
// The caption of the hints dialog (Help, Hints).
inline constexpr const char *HintsCaption = "Hints for Tibia";
// The first check box of General Options (OptionClassicControl in BuildConfigDefaults.h).
inline constexpr const char *ClassicControlLabel = "Tibia Classic Control";

// --- The help mode's bubbles ------------------------------------------------------------------------------------
//
// What the magnifying glass explains. A text is std::format's language: each {} is a button's picture, drawn
// inside the text, and the text must have exactly as many as the comment above it says (write {{ and }} for a brace).
// At most 2047 characters. <B> and <N> start bold and normal text, <br=N> a line break of N pixels, <INDENT=N> an
// indent, <hspace=N> a space, <FONT=N> a font.

// 5 pictures:
inline constexpr const char *HelpAutomap = "<B>Automap<N>\n<br=5>The automap shows a bird\'s-eye view of your surroundings. Only those areas you have already explored are shown, while areas you have not been to yet are covered by dark fog. Your current position is marked by a white cross. To move your character simply click on any spot on the automap using the left mouse button. Your character will try to walk there automatically.\nIt is possible to mark individual spots on the automap by right-clicking onto them. You can choose from a number of different symbols and add comments.\nBy using the buttons next to the automap window you can scroll the automap in any direction:\n<SKIN={}><INDENT=46>Click on the compass rose to scroll the map into the desired direction.<INDENT=0>\n\n<SKIN={}><hspace=3><SKIN={}><INDENT=46>Switch between floors, i.e. levels of the map.<INDENT=0>\n\n<SKIN={}><hspace=3><SKIN={}><INDENT=46>Zoom in or out. By using these buttons you can set the automap to the zoom level of your choice.<INDENT=0>\n<FONT=3>Centre<FONT=2><INDENT=46>A click on this button will centre the automap around your character.<INDENT=0>\nYour automap is saved locally in the folder automap on your computer, in one file for each server. Your automap will not be available if you play on a different computer or if you re-install Tibia into a different directory.";
inline constexpr const char *HelpStatusBars = "<B>Status Bars<N>\n<br=5>These two bars show the condition of your characters\' most important attributes: Their health (red) and their mana (blue), i.e. their magical energy. The bars show the current state of these attributes in relation to their respective maximums, while the numbers behind the bars show the actual amount of hit points and mana your character has.\n<br=5>There are different ways to regain health and mana: you can either eat something, drink special potions such as life or mana fluids, or use magic.";
// 1 picture:
inline constexpr const char *HelpInventory = "<B>Inventory<N>\n<br=5>The inventory shows your equipment. You can see a portrait of your character\'s body split up into a number of individual slots.\nThere are three slots in the left column. From top to bottom, these slots represent:\n<indent=10>Neck, right hand and fingers.<indent=0>\nThe central column contains four slots:\n<indent=10>Head, body, legs and feet.<indent=0>\nFinally, the column to the right comprises:\n<indent=10>Container, left hand, and belt.<indent=0>\n<br=5>Note that items will only be useful if placed in the slots they are designed for. E.g. weapons and shields must be placed in hand slots, while rings must be equipped in the finger slot.\n<br=5>In the bottom left corner you see the amount of soul points (Soul). These are needed to cast rune spells.\n<br=5>In the bottom right corner you see your capacity (Cap). Your character cannot pick up items whose weight exceeds his capacity.\n<br=5>The little field on the bottom shows special character conditions. Their nature is indicated by a corresponding icon. To get further information on these conditions, move the mouse over it and wait. A tooltip will pop up and explain the special condition.\n<br=5>You can minimise your inventory by clicking on the\n<SKIN={}> button.";
// Patella-Plus: 7.40's (its Tibia.exe's text); 1 picture:
inline constexpr const char *HelpInventory740 = "<B>Inventory<N>\n<br=5>The inventory shows your character\'s equipment. You can see a portrait of your character\'s body that is split up into a number of individual slots.\nThere are three slots in the column to the left. From top to bottom, these slots represent:\n<indent=10>Neck, right hand and fingers.<indent=0>\nThe central column contains four slots:\n<indent=10>Head, body, legs and feet.<indent=0>\nFinally, the column to the right comprises:\n<indent=10>Container, left hand, and belt.<indent=0>\n<br=5>Note that items will only be useful when they are placed in the slots they are designed for. E.g. weapons and shields must be placed in hand slots, while rings must be equipped in the fingers slot.\n<br=5>The small field in the bottom right hand corner of the inventory shows a character\'s current capacity. Your character will not be able to pick up any items whose weight exceeds his capacity.\n<br=5>The field in the bottom left hand corner will tell you if your character is suffering from a special condition. Its nature is indicated by a corresponding icon. To get further information on this special condition place the mouse-pointer on the icon and wait. A tooltip will pop up which will explain the special condition.\n<br=5>You can minimise your inventory by clicking on the\n<SKIN={}> button.";
// 1 picture:
inline constexpr const char *HelpMinimisedInventory = "<B>Minimised Inventory<N>\n<br=5>The little window to the left shows your character\'s remaining capacity (Cap), i.e., the amount of additional weight he can carry. You also see your remaining soul points (Soul). They are needed to cast rune spells. They regenerate for a certain time when you kill a monster that yields XP equal or above your XP level. Also, if your character is affected by a special condition a corresponding icon will be displayed here. Place the mouse-pointer on the icon and wait a second to get a tooltip that will explain the special condition\'s meaning.\n<br=5>Even though you cannot see your character\'s equipment as long as the inventory is minimised, you can still pick up items by dragging them onto this window. They will be placed in a suitable slot automatically.\n<br=5>To see your inventory, click on the <SKIN={}> button.";
// Patella-Plus: 7.40's (its Tibia.exe's text); 1 picture:
inline constexpr const char *HelpMinimisedInventory740 = "<B>Minimised Inventory<N>\n<br=5>The little window to the left shows your character\'s remaining capacity, i.e., the amount of additional weight he can carry. Also, if your character is affected by a special condition a corresponding icon will be displayed here. Place the mouse-pointer on the icon and wait a second to get a tooltip that will explain the special condition\'s meaning.\n<br=5>Even though you cannot see your character\'s equipment as long as the inventory is minimised, you can still pick up items by dragging them onto this window. They will be placed in a suitable slot automatically. To see your inventory, click on the <SKIN={}> button.";
// 7 pictures:
inline constexpr const char *HelpCombatControlsLarge = "<B>Combat Controls and Other Buttons<N>\n<br=5>This area contains some buttons to control your combat tactics as well as two buttons with other functions.\n<br=5><SKIN={}><hspace=3><SKIN={}><hspace=3><SKIN={}><INDENT=73>Offensive, balanced and defensive fighting. These buttons determine how aggressively a character engages in combat, which will affect their general performance on the battlefield. E.g. characters who take an offensive stance in combat will hit harder, but they will also suffer more damage.<INDENT=0>\n<SKIN={}><hspace=3><SKIN={}><INDENT=73>Stand still or chase your opponent. If you use a distance fighting weapon, you should probably select \'stand\'. If you prefer melee, \'chase\' may be the right choice.<INDENT=0>\n<SKIN={}><hspace=3><SKIN={}><INDENT=73>Secure/Normal mode. In secure mode you cannot attack unmarked characters. The flat hand indicates secure mode, while the fist indicates normal mode.<INDENT=0>\n<FONT=3>Stop<FONT=2><INDENT=73>Stop fighting, walking, or any object handling at all immediately.<INDENT=0>\n<FONT=3>Options<FONT=2><INDENT=73>This button opens a menu where you can set several options for the program\'s behaviour.<INDENT=0>\n<FONT=3>Help<FONT=2><INDENT=73>This button opens a menu where you can get help in several different ways.<INDENT=0>";
// 9 pictures:
// Patella-Plus: 8.00's large controls: the combat buttons and, below them, Stop, Quests, Options and Help.
inline constexpr const char *HelpCombatControls800 = "<B>Combat Controls<N>\n<br=5>This area contains some buttons to control your combat tactics.\n<br=5><SKIN={}><hspace=3><SKIN={}><hspace=3><SKIN={}><INDENT=73>Offensive, balanced and defensive fighting. These buttons determine how aggressively a character engages in combat, which will affect their general performance on the battlefield. E.g. characters who take an offensive stance in combat will hit harder, but they will also suffer more damage.<INDENT=0>\n<SKIN={}><hspace=3><SKIN={}><INDENT=73>Stand still or chase your opponent. If you use a distance fighting weapon, you should probably select \'stand\'. If you prefer melee, \'chase\' may be the right choice.<INDENT=0>\n<SKIN={}><hspace=3><SKIN={}><INDENT=73>Secure/Normal mode. In secure mode you cannot attack unmarked characters. The flat hand indicates secure mode, while the fist indicates normal mode.<INDENT=0>";
inline constexpr const char *HelpInformationButtons800 = "<B>Information and Modification Buttons<N>\n<br=5>This area contains the \'Stop\' button and further buttons which either open menus that give various information or allow you to modify certain settings\n<br=5><FONT=3>Stop<FONT=2><INDENT=73>Stop fighting, walking, or any object handling at all immediately.<INDENT=0>\n<FONT=3>Quests<FONT=2><INDENT=73>This button opens your quest log. Here you can check quests that your character has started or already completed.<INDENT=0>\n<FONT=3>Options<FONT=2><INDENT=73>This button opens a menu where you can set several options for the program\'s behaviour.<INDENT=0>\n<FONT=3>Help<FONT=2><INDENT=73>This button opens a menu where you can get help in several different ways.<INDENT=0>";
inline constexpr const char *HelpCombatControlsSmall = "<B>Combat Controls and Other Buttons<N>\n<br=5>This area contains some buttons to control your combat tactics as well as two buttons with other functions.\n<br=5><SKIN={}><hspace=3><SKIN={}><hspace=3><SKIN={}><INDENT=73>Offensive, balanced and defensive fighting. These buttons determine how aggressively a character engages in combat, which will affect their general performance on the battlefield. E.g. characters who take an offensive stance in combat will hit harder, but they will also suffer more damage.<INDENT=0>\n<SKIN={}><hspace=3><SKIN={}><INDENT=73>Stand still or chase your opponent. If you use a distance fighting weapon, you should probably select \'stand\'. If you prefer melee, \'chase\' may be the right choice.<INDENT=0>\n<SKIN={}><hspace=3><SKIN={}><INDENT=73>Secure/Normal mode. In secure mode you cannot attack unmarked characters. The flat hand indicates secure mode, while the fist indicates normal mode.<INDENT=0>\n<FONT=3>Stop<FONT=2><INDENT=73>Stop fighting, walking, or any object handling at all immediately.<INDENT=0>\n<SKIN={}><INDENT=73>This button opens a menu where you can set several options for the program\'s behaviour.<INDENT=0>\n<SKIN={}><INDENT=73>This button opens a menu where you can get help in several different ways.<INDENT=0>";
inline constexpr const char *HelpControlButtons = "<B>Control Buttons<N>\n<br=5>This section of the screen contains three buttons that serve to open further subwindows as well as the \'Logout\' button. To get further information on any of these subwindows open it and move the magnifying glass onto it.\n<br=5><FONT=3>Skills<FONT=2><INDENT=50>In this subwindow you will find important character values such as experience and skill levels.<INDENT=0>\n<FONT=3>Battle<FONT=2><INDENT=50>The battle window contains a list of all characters and monsters that are currently within battle range. You can use this window to single out enemies for attack.<INDENT=0>\n<FONT=3>VIP<FONT=2><INDENT=50>The VIP list is an editable list of characters that are of special interest to you. Characters that are currently online are highlighted by green writing.<INDENT=0>\n<FONT=3>Logout<FONT=2><INDENT=50>Click on this button to logout. Note that it is not possible to logout in certain places or whenever the character is affected by a logout block.<INDENT=0>";
// 10.98's, 12 and 7 pictures:
inline constexpr const char *HelpCombatControls1098 = "<B>Combat Controls<N>\n<br=5>This area contains some buttons to control your combat tactics.\n<br=5><SKIN={}><hspace=3><SKIN={}><hspace=3><SKIN={}><INDENT=73>Offensive, balanced and defensive fighting. An offensive stance hits harder, but you will also suffer more damage.<INDENT=0>\n<SKIN={}><hspace=3><SKIN={}><INDENT=73>Stand still or chase your opponent.<INDENT=0>\n<SKIN={}><hspace=3><SKIN={}><INDENT=73>Secure mode on or off. While it is on you can attack only those players your expert mode allows. The fist indicates that you may attack anyone.<INDENT=0>\n<SKIN={}><INDENT=73>Shows the expert PvP modes, where the server has them:<INDENT=0>\n<SKIN={}><INDENT=73>Dove: you only defend yourself.<INDENT=0>\n<SKIN={}><INDENT=73>White hand: you defend yourself and your group.<INDENT=0>\n<SKIN={}><INDENT=73>Yellow hand: you may attack any player with a skull.<INDENT=0>\n<SKIN={}><INDENT=73>Red fist: you may attack and block anyone.<INDENT=0>\n<FONT=3>Stop<FONT=2><INDENT=73>Stop fighting, walking, or any object handling at all immediately.<INDENT=0>";
inline constexpr const char *HelpControlButtons1098 = "<B>Control Buttons<N>\n<br=5>These buttons open further windows. To get further information on one of them open it and move the magnifying glass onto it.\n<br=5><SKIN={}><INDENT=50>Skills: important character values such as experience and skill levels.<INDENT=0>\n<SKIN={}><INDENT=50>Battle: all characters and monsters that are currently within battle range.<INDENT=0>\n<SKIN={}><INDENT=50>VIP: a list of the characters that are of special interest to you.<INDENT=0>\n<SKIN={}><INDENT=50>The quest log: the quests that you have started or completed.<INDENT=0>\n<SKIN={}><INDENT=50>Unjustified points: how near your unjustified kills are to the next skull.<INDENT=0>\n<SKIN={}><INDENT=50>The options.<INDENT=0>\n<SKIN={}><INDENT=50>Leave the game. Note that it is not possible in certain places or whenever the character is affected by a logout block.<INDENT=0>";
inline constexpr const char *HelpSkills = "<B>Skills<N>\n<br=5>This window shows important information about your character, such as your experience, level, hit points, mana, capacity and magic level. Also you can check the levels of your character\'s skills, like fishing, shielding and handling of various weapons. The skillbars show the percentages that are needed to the next advancement of each skill or to the next level. By right-clicking on this window you can turn on and off individual or all skill bars.";
inline constexpr const char *HelpBattle = "<B>Battle<N>\n<br=5>This window contains a list of all creatures that are currently within battle range. You can single out any creature on this list for attack by clicking on its name using the left mouse button. You can also choose to follow creatures or characters that are displayed on this list. To do so open a context menu by right-clicking on the respective name and select \'follow\'.\n<br=5>Creatures or characters that are attacked are marked by a red frame, while those who are followed are marked by a green frame. The creature you are aiming at using the mouse-pointer is marked by a white frame.";
inline constexpr const char *HelpVip = "<B>VIP<N>\n<br=5>This window contains an editable list of players that are of special interest to you. Character names listed here are highlighted by green writing whenever the respective player is online.\n<br=5>You can add players to your list by using the context menu on the map, in the battle window, or in the VIP window.\n<br=5>By selecting \'Edit ...\' you can add further information on characters. For example, you can sort names by various factors, add notes and icons, or arrange to be notified whenever the marked character logs in.\n<br=5>Context menus can also be used to select additonal actions such as sending private messages to players, to  remove players from the list or to sort the list by various criteria.";
// 1 picture:
inline constexpr const char *HelpOpenContainers = "<B>Open Containers<N>\n<br=5>Whenever you open a container, its contents are displayed in this window. You can put items into containers or remove them by using drag & drop, i.e. you left-click at the item you want to move and drag it onto the container, keeping the mouse-button pressed. If the item is placed on a container that is stored within the open container, it will be placed in there; otherwise it will simply be moved to the first free slot of the current container.\n<br=5>If a container is stored within another container a <SKIN={}>\nbutton will be displayed. Use this button to switch between containers. To move items from a subordinate to the main container open the context menu and select \'Move up\'.";
inline constexpr const char *HelpTrade = "<B>Trade<N>\n<br=5>If you start a trade with another player, you will see both your own as well as your trading partner\'s offer displayed in this window, provided they have already been submitted.\n<br=5>You can now inspect the items on offer by clicking onto them with either mouse button. Any contents of containers will be extracted to make sure both trading partners can see exactly what they will get if they accept the trade.\n<br=5>If you agree with your partner\'s offer, click on <FONT=3> Accept <FONT=2>. <FONT=3> Reject <FONT=2> will abort the trade.\n<br=5>The trade will be completed if both partners accept, and if both of them possess enough capacity to carry the new items they are about to buy.";
// Patella-Plus: 8.60's NPC trade window (Tibia.exe 8.60's help text 25):
inline constexpr const char *HelpNpcTrade = "<B>NPC Trade<N>\n<br=5>The trade window is only available when talking to an NPC who has a trade option. By using the keyword \'trade\' during the NPC conversation, this window will automatically open if the NPC either buys something from you or sells something to you.\n<br=5>The button <FONT=3> Buy <FONT=2> shows all wares which can be bought from this NPC. The button <FONT=3> Sell <FONT=2> displays all goods which you can sell to this NPC. The number given behind the name of the item is its price.\n<br=5>Select the item which you want to buy or sell by left-clicking on it in the list. Pay attention to have the correct trade button activated, e.g. if you want to buy something, the <FONT=3> Buy <FONT=2> button must be active. You can check the attributes of this item by clicking on the picture shown in the lower right with either mouse button.\n<br=5>Adjust the amount that you want to buy or sell with the slide bar under the list. The total price given below the amount will automatically update itself. The figure behind \'Money\' shows how much gold you are currently carrying with you. Once you have chosen the desired amount, click on <FONT=3> Ok <FONT=2> to complete the trade.\n<br=5>Should you not immediately see the item you bought because your inventory is rather full, look through your bags, backpacks or other containers in your inventory.";
// 3 pictures:
inline constexpr const char *HelpConsole = "<B>Console<N>\n<br=5>This area is reserved for communication with other players. Communication is organised into several different channels. The default channel contains all public communication that is taking place in the immediate vicinity.\n<br=5>Any recent messages on the active channel are displayed in the large box in the centre. You can enter your own messages in the entry field at the bottom of the box. Simply type whatever you wish to say and confirm by pressing Return.\n<br=5>On the default channel, you can modify your character\'s speech volume by using the button in the bottom left corner:\n<SKIN={}> say, <SKIN={}> whisper, <SKIN={}> yell.\n<br=7>Alternatively, you can modify the speech volume by placing #S, #W, or #Y to \'say\', \'whisper\', or \'yell\' in front of your message.\n<br=5>Placing *Name* in front of a message will cause it to be sent directly to the designated player regardless of which channel is active. It is possible to attach tildes (~) to incomplete names in order to have them completed automatically.\n<br=5>For a detailed description of communication in the game please take a look at the manual.";
// 4 pictures:
inline constexpr const char *HelpConsoleChannels = "<B>Console Channels<N>\n<br=5>This section of the screen is reserved for communication with other players. Communication is organised into several different channels. The default channel contains all public communication that is taking place in the immediate vicinity.\n<br=5>In addition to this channel you can open private channels to message other players or join public channels. To switch between channels click on the tab at the top of the respective channel or use the TAB key.\n<br=5>If you wish to open a new channel, click on the\n<SKIN={}> button, then choose an existing channel in the following dialog or open a private channel by entering a character\'s name. \n<br=5>Clicking on the <SKIN={}> button will open a dialog in which you can either ignore characters or allow them to message you while you are ignoring all other private messages.\n<br=5>To close channels click on the <SKIN={}> button. You can also select whether server messages  should be displayed in each channel by clicking on the\n<SKIN={}> button.\n<br=5>For a detailed description of communication please take a look at the manual.";
inline constexpr const char *HelpCreatures = "<B>Creatures<N>\n<br=5>There are three types of creatures: Player characters, NPCs, and monsters.\n<br=5>NPCs can help you by selling useful items to you or by sending you on exciting quests. To start a conversation with NPCs move close to them and say \'Hello\'.\n<br=5>Monsters are your enemies! Fight them! Whenever you defeat one you will get experience and possibly some loot. But watch out! Initially, many monsters will be much stronger than you!";
inline constexpr const char *HelpYourCharacter = "<B>Your Character<N>\n<br=5>This is your character. You can move around by using the cursor keys or by left-clicking on a spot in the game window or in the automap.\n<br=5>To change your outfit, right-click on your character and select \'Set outfit\' from the context menu.";
inline constexpr const char *HelpContainers = "<B>Containers<N>\n<br=5>A container can hold other items. To check its contents right-click on a container and select \'Open\' from the context menu. A window will pop up in which the container\'s contents will be shown. You can move items into or out of the container by using drag & drop.";
inline constexpr const char *HelpLadders = "<B>Ladders<N>\n<br=5>By using ladders you can climb up to the next floor. To climb a ladder right-click on the field that is directly in front of it and select \'Use\' from the context menu.";
inline constexpr const char *HelpSewerGrates = "<B>Sewer Grates<N>\n<br=5>It is possible to enter the sewers through sewer grates. To enter the sewers right-click on a sewer grate and select \'Use\' from the context menu. Watch out, though, for the sewers are teeming with rats! Also, make sure you have a light source such as a torch with you.";
inline constexpr const char *HelpDungeonFloor = "<B>Dungeon Floor<N>\n<br=5>Spots like this one indicate that there is a hole in the ceiling. You can climb up through holes using a rope. To do so right-click on the rope, then move the cursor on the spot and click on the left mouse button.";
inline constexpr const char *HelpLevers = "<B>Levers<N>\n<br=5>Levers typically trigger some event close to your character. To pull a lever right-click on it and select \'Use\' from the context menu.";
inline constexpr const char *HelpDoors = "<B>Doors<N>\n<br=5>To open or close a door right-click on it and select \'Use\' from the context menu. Keep in mind that you need a key to open locked doors.";
inline constexpr const char *HelpSpecialDoors = "<B>Special Doors<N>\n<br=5>This door belongs to a private house. Only house owners and characters who have their explicit permission are allowed to open private houses. Please see the manual on our website for further information on houses.";
inline constexpr const char *HelpStairs = "<B>Stairs<N>\n<br=5>To climb stairs just move your character onto them.";
inline constexpr const char *HelpMailboxes = "<B>Mailboxes<N>\n<br=5>You can use mailboxes to send letters or parcels to yourself or to any other player. To send a letter or parcel simply move it onto the mailbox. It will be sent to the addressee\'s depot immediately. You can buy letters and parcels in every city that has a depot.";
inline constexpr const char *HelpDepotBoxes = "<B>Depot boxes<N>\n<br=5>Whenever you enter the field in front of a depot box, the contents of your personal depot are loaded into it. As a free player, you can store up to 1,000 objects in your box, regardless of their size and weight. Note that if you have a Premium Account, the amount of items you may store in depot boxes is 2000. Once you move away from the box, all contents are saved automatically, and no other player can get access to your depot.";
inline constexpr const char *HelpDustbins = "<B>Dustbins<N>\n<br=5>Dustbins can absorb unlimited amounts of waste. Be careful, though, because any item you move into a dustbin is lost forever.";
inline constexpr const char *HelpStonePiles = "<B>Stone Piles<N>\n<br=5>It appears that there is some sort of opening underneath this pile of stones. In order to find out what is hidden underneath you need a shovel to remove the debris. Right-click on the shovel, then select \'use with...\' and click on the pile of stones with the left mouse button.";
inline constexpr const char *HelpSigns = "<B>Signs<N>\n<br=5>To read a sign right-click on it and select \'Look\' from the context menu.";
inline constexpr const char *HelpBooksAndScrolls = "<B>Books and Scrolls<N>\n<br=5>To read or edit a book right-click on it and select \'Use\' from the context menu.";

// --- The hints -------------------------------------------------------------------------------------------------
//
// Their titles (the hints dialog's list) and texts. <b>, <n>, <br=N> and <indent=N> as in the bubbles above; no {}.
// The first hint's text is HintFirstLoginBeforeSite, BuildConfig.h's SiteName and HintFirstLoginAfterSite.

inline constexpr const char *HintTitleFirstLogin = "First Login";
inline constexpr const char *HintTitleNpcCipfried = "NPC Cipfried";
inline constexpr const char *HintTitleRookgaardCrossroad = "Rookgaard Crossroad";
inline constexpr const char *HintTitleNpcSeymour = "NPC Seymour";
inline constexpr const char *HintTitleBuyingAndSelling = "Buying & Selling";
inline constexpr const char *HintTitleUnderground = "Underground";
inline constexpr const char *HintTitleFirstExperiencePoints = "First Experience Points";
inline constexpr const char *HintTitleLevel2 = "Advancing to Level 2";
inline constexpr const char *HintTitleFirstSkillAdvance = "First Skill Advance";
inline constexpr const char *HintTitleLevel8 = "Reaching Level 8";
inline constexpr const char *HintTitleContinent = "Continent";
inline constexpr const char *HintTitleDepot = "Depot";
inline constexpr const char *HintTitlePlayerKilling = "Player Killing";
inline constexpr const char *HintTitleLevel20 = "Level 20 and Security Information";

inline constexpr const char *HintFirstLoginBeforeSite = "<b>Welcome to Tibia!\n<br=7><n>Greetings wanderer! You are about to enter the mysterious world of Tibia. Fight fearsome monsters, find untold treasures and make your character a true hero of the land! There are many different ways to play Tibia, but keep in mind that there are many others players out there who want to enjoy the game just like you, so please play fair and follow the Tibia Rules at all times.\n<br=7>To move your character use the cursor keys or click on a spot on the game window or in the automap. Right-clicking on items, monsters, characters or simply on the map will open context menus in which you can select appropriate actions such as attacking or using things. Items can be moved around by using drag&drop.\n<br=7>If you need assistance, click on the \'Help\' button to the right. There are several help options to choose from. For instance, the \'Client Help\' will provide you with information on important objects on the map or parts of the client program. Also, a flashing exclamation mark will appear in the top right corner from time to time to inform you that further hints like this one you are reading right now are available. To review previous hints click on \'Help\', then \'Hints\'. For detailed information please read the manual and the \'FAQ\' on our offical website ";
inline constexpr const char *HintFirstLoginAfterSite = ".";
inline constexpr const char *HintTextNpcCipfried = "You have met an NPC (Non-Player-Character) called Cipfried. To talk to NPCs or other players that are close to you type any text you wish to say on the keyboard and press Enter. You will find your conversations are logged in the lower section of the adventure screen. This section of the screen is called the \'Default Console\'.\n<br=5>To start a conversation with Cipfried say \'hello\'. NPCs react on certain keywords. For example, if you would like to find out more an NPCs you should ask him about his \'job\' or \'name\'.\n<br=5>Note that Cipfried can give you certain \'hints\', and he can \'heal\' you if your are heavily wounded or poisoned. To find out more you should try out further keywords. Conversations are generally ended by saying \'bye\'.";
inline constexpr const char *HintTextRookgaardCrossroad = "You have taken your first steps into the village of Rookgaard. To the south you can see the temple where you have started out. Cipfried, the kind priest living there, will gladly heal some of your wounds whenever you are seriously injured. It is a good idea to visit the academy now. Go north until you reach a large building. The Academy\'s famous library contains many important books on Tibia\'s history and on its inhabitants. Also, Seymour, the Academy\'s master, is happy to chat with all new citizens.\n<br=7>To the east you will find Obi\'s shop. The old smith sells and buys weapons, armors, and equipment. Moreover, there are further shops in the village you should take a look at.\n<br=7>To get an idea of what combat is like it is a good idea to look for some animals to hunt. Follow the path to the west or the east in order to enter the woods close to the village. Don\'t worry - you won\'t run into any dangerous enemies there. Once you feel prepared for your first battle you should start exploring the village sewers. You can enter them through the sewer grates.";
inline constexpr const char *HintTextNpcSeymour = "The academy is the village\'s main building. It is run by Seymour. Seymour always has some \'mission\' for new Tibians. Please read the hints on the boards.\n<br=7>The library contains important books concerning various aspects of Tibia, including its history and its fauna. A small training centre has been set up in the cellar where new players can try out some basic elements of the game.";
inline constexpr const char *HintTextBuyingAndSelling = "In this shop you can trade with an NPC. Just greet him or her with a hearty \'hello\' to start a conversation. You will receive a list of the items that are in stock if you ask shop owners about their \'offers\'. If you are interested in buying an object type \'buy <name of object>\'. The shop owner will tell you the price and ask you to confirm the deal. Type \'yes\' and hit Enter if you agree to the trade.\n<br=7>NPC shop owners typically buy objects, too. If you would like to earn an extra gold coin by selling some spare object type \'sell <name of object>\'. Again you will be asked to confirm your offer by typing \'yes\' in order for the trade to take place.";
inline constexpr const char *HintTextUnderground = "You have now entered a dungeon. These areas are often dangerous because they are popular hideouts of all kinds of nasty creatures. If you should bump into a monster you try fighting it. Right-click onto the creature and select \'Attack\'.\n<br=7>It is a good idea to carefully watch your hit points during battle. If you lose too many hit points in too short a time you should run for it. Remember that even though death in Tibia is not final, it is a costly matter because you may loose hard-earned abilities or objects.\n<br=7>To get a detailed list of all creatures close to you press the \'Battle\' button to the right to open the battle window. You can use the battle window to attack monsters. Simply right-click on the creature\'s name on the list and select \'Attack\'.\n<br=7>For details on combat modes use the \'Client Help\' and place the magnifying glass on the combat control buttons to the right hand side of the screen.Note that dungeons are dark and dreary places, so you should always make sure to have a light source such as a torch with you. Also, keep in mind that many dungeons should only be entered if you have a rope with you.";
inline constexpr const char *HintTextFirstExperiencePoints = "<b>Congratulations!\n<br=7><n>You have gained your first experience points (XP)! You need to collect a certain amount of XP to reach a new \'level\' and to improve your character\'s abilities. Also, keep in mind that dead monsters often contain valuable items such as money or food. If you collect enough hard cash you can buy equipment such as better weapons and armour at a shop or from a player.\n<br=7>You should use the best weapons, armour and shields money can buy in order to improve your character\'s performance in combat. To equip items place them in the corresponding inventory slot. Remember that wounds can be healed by eating food, although this takes a while.";
inline constexpr const char *HintTextLevel2 = "You advanced to Level 2! Your character\'s abilites have improved:\n<br=7>-<indent=15>You will be more difficult to kill because your number of hit points has increased.<indent=0>\n-<indent=15>You are walking faster.<indent=0>\n-<indent=15>You can carry additional weight.<indent=0>\n-<indent=15>You have gained mana which you will need later on to cast spells.<indent=0>\n-<indent=15>You can now yell messages. Also, from now on you are allowed to chat with other players on public channels.<indent=0>\n-<indent=15>Finally, you may now leave the safety of the village via the bridge to the north. Watch out! There are dangerous creatures lurking in the wilderness!";
inline constexpr const char *HintTextFirstSkillAdvance = "You can check your character\'s current abilities by pressing the button labelled \'Skills\' at the right hand side of the screen. This will open a window containing important information such as your character\'s experience, hit points, and skills.\n<br=5>Skill levels advance if the respective skill is used as often as possible. For example, if the sword is your weapon of choice and you have a sword equipped whenever you storm into combat, your sword skill will eventually rise. Needless to say, the higher the skill the better your character.";
inline constexpr const char *HintTextLevel8 = "Characters of Level 8 or higher may leave Rookgaard and choose a vocation. There are fours paths to choose from: Be a valorous knight, a nimble paladin, a mysterious druid or a mighty sorcerer! To choose your destiny visit the oracle in the academy\'s tower or the gatekeeper in Rookgaard\'s premium area.\n<br=5><b>Warning:<n> Characters who do not leave Rookgaard while they are still level 8 will have reduced stats and skills on the main continent! You should make sure to leave Rookgaard as soon as possible.\n<br=5><h>Knights<n> are powerful melee fighters. They have the largest amount of hit points of all vocations and their combat skills are unrivalled. However, knights can cast very few spells. <h>Paladins<n> are the best distance fighters, and they perform reasonably well in melee. Since the Paladin also is a respectable magic user who knows how to cast many important spells he is the best all-around vocation. <h>Druids<n> are rather bad melee fighters, but their large number of mana and an impressive arsenal of spells make up for this drawback. The druids\' focus is on healing spells and on the benevolent aspects of magic, although they know how to cast many offensive spells as well. Like druids, <h>sorcerers<n> focus on magic. Being worse melee fighters than even their spell-casting cousins, sorcerers rely completely on their devastating spells to survive. High-level sorcerers are feared far and wide because of their deadly magic.";
inline constexpr const char *HintTextContinent = "<b>Congratulations!\n<br=7><n>You have finally mastered Rookgaard and found your way to the mainland. There, you will get more of everything - more areas, more creatures and more items! Also, many additional features will now be available to you: You can store items in depots, you can send parcels and letters to other players ... and of course, you can use magic!\n<br=7>Travel to various cities to find NPCs who serve as masters of your vocation. These masters will sell spells to you. Once you have learnt a spell you can cast it by uttering the magic words. Mana is used whenever a spell is successfully cast, but thankfully characters continually regenerate mana as long as they have enough to eat.\n<br=7>If you are playing on a PvP (Player versus Player) or on a PvP-enforced world you will notice another important difference to Rookgaard: Players can now actively attack and even kill each other! However, on PvP worlds there are limits on how many player characters may be killed within certain periods of time. Unlimited playerkilling is only allowed on PvP-enforced worlds, while characters playing on Non-PvP worlds cannot attack each other just like on Rookgaard.";
inline constexpr const char *HintTextDepot = "You have entered a depot - a warehouse where players can safely store items. Each major town has one, and players can store a certain amount of items in each of them, the limit being 1000 items per depot for free players and a staggering 2000 items per depot for premium players. To access your personal depot step on the field in front of any locker and open it like a normal container. Don\'t worry - your items will be perfectly safe in depots!\n<br=7>Depots typically contain mailboxes which you can use to send letters or parcels to other characters. To buy a parcel or a letter talk to one of the numerous post officials.\n<br=7>To send a parcel or a letter write the name of the addressee in the first line and his home town in the second line. Note that this information must be entered on a label if you are planning to send a parcel. Do not forget to place the label in the parcel before you post it!\n<br=7>To send off your letter or parcel simply move it onto the mailbox. If everything is fine the letter or parcel will be delivered right away.";
inline constexpr const char *HintTextPlayerKilling = "<b>Watch out!\n<n><br=5>You have just encountered a marked player. The little skull mark underneath the name indicates that he has been involved in violence. All characters are free to attack marked players. If a marked player is killed the character who has killed him will not receive a mark himself.\n<br=7>On the other hand, if you attack unmarked players you will be marked yourself, and all other players are free to attack you!\n<br=7>Please note that the skulls come in various colours. For further details please see the manual on the website.";
inline constexpr const char *HintTextLevel20 = "<b>Congratulations!\n<br=7><n>You have reached level 20!\n<br=5>If you are a premium player and if your character has the necessary funds, you can now promote your character to the elite rank of his vocation!\n<br=7>We would like to take the opportunity to remind you that you should keep your account secure. Remember there might be people who try to steal it!\n<br=7>Please take a minute and read the following security hints carefully. For further information please see our website. \n<br=10>1.<INDENT=15>Never give your password and/or account number away! <INDENT=0>\n<br=2>2.<INDENT=15>Use a secure password.<INDENT=0>\n<br=2>3.<INDENT=15>Do not store account data on your computer.<INDENT=0>\n<br=2>3.<INDENT=15>Do not download modified clients or tools for Tibia!<INDENT=0>\n<br=2>4.<INDENT=15>Do not share or trade accounts!<INDENT=0>\n<br=2>5.<INDENT=15>Protect your computer.<INDENT=0>\n<br=2>6.<INDENT=15>Keep an eye on the registered email address.<INDENT=0>\n<br=2>7.<INDENT=15>Personalise your account!<INDENT=0>\n<br=2>";

// --- What shows a hint ------------------------------------------------------------------------------------------
//
// The other hints come with the game's events (the first login, levels, skills, a marked player). A hint is shown once:
// Patella.ini's KnownHints remembers it. An empty list is std::array<THintCreature, 0>{} or std::array<THintArea, 0>{}.

// The creatures, by name, the first time one is next to the player.
inline constexpr std::array HintCreatures = {
	THintCreature{"Cipfried", THint::NpcCipfried},
	THintCreature{"Seymour", THint::NpcSeymour},
	THintCreature{"Obi", THint::BuyingAndSelling},
	THintCreature{"Norma", THint::BuyingAndSelling},
	THintCreature{"Al Dee", THint::BuyingAndSelling},
	THintCreature{"Tom", THint::BuyingAndSelling},
	THintCreature{"Dixi", THint::BuyingAndSelling},
	THintCreature{"Lily", THint::BuyingAndSelling},
};

// The places: x from, x to, y from, y to (both ends included), floor, hint.
inline constexpr std::array HintAreas = {
	THintArea{32094, 32100, 32213, 32213, 7, THint::RookgaardCrossroad},
	THintArea{31936, 32191, 32064, 32255, 8, THint::Underground},
	THintArea{32366, 32372, 32238, 32244, 7, THint::Continent},
	THintArea{32357, 32363, 31779, 31785, 7, THint::Continent},
	THintArea{33214, 33220, 31811, 31817, 8, THint::Continent},
	THintArea{32954, 32960, 32073, 32079, 7, THint::Continent},
	THintArea{32344, 32346, 32218, 32218, 7, THint::Depot},
	THintArea{32341, 32341, 32221, 32223, 7, THint::Depot},
	THintArea{32341, 32341, 32837, 32839, 7, THint::Depot},
	THintArea{32341, 32341, 32836, 32838, 6, THint::Depot},
	THintArea{32335, 32338, 31787, 31787, 7, THint::Depot},
	THintArea{32339, 32339, 31783, 31785, 7, THint::Depot},
	THintArea{33167, 33169, 31813, 31813, 8, THint::Depot},
	THintArea{32910, 32910, 32075, 32075, 7, THint::Depot},
	THintArea{32910, 32910, 32078, 32078, 7, THint::Depot},
	THintArea{32919, 32919, 32072, 32072, 7, THint::Depot},
	THintArea{32931, 32931, 32074, 32078, 7, THint::Depot},
	THintArea{33020, 33020, 32060, 32060, 7, THint::Depot},
	THintArea{32645, 32645, 31907, 31907, 8, THint::Depot},
	THintArea{32644, 32644, 31916, 31917, 8, THint::Depot},
	THintArea{32680, 32683, 31683, 31683, 7, THint::Depot},
	THintArea{32680, 32682, 31689, 31689, 7, THint::Depot},
	THintArea{33213, 33215, 32456, 32456, 8, THint::Depot},
	THintArea{33125, 33127, 32851, 32851, 7, THint::Depot},
	THintArea{33125, 33127, 32836, 32836, 7, THint::Depot},
	THintArea{33126, 33126, 32849, 32849, 6, THint::Depot},
	THintArea{33125, 33127, 32838, 32838, 6, THint::Depot},
	THintArea{33121, 33121, 32843, 32844, 6, THint::Depot},
	THintArea{33132, 33132, 32843, 32844, 6, THint::Depot},
	THintArea{33126, 33127, 32847, 32847, 5, THint::Depot},
	THintArea{32622, 32632, 32748, 32748, 7, THint::Depot},
	THintArea{32326, 32326, 32834, 32836, 7, THint::Depot},
	THintArea{32335, 32337, 32848, 32848, 7, THint::Depot},
	THintArea{32335, 32337, 32848, 32848, 6, THint::Depot},
};

// --- Patella-Plus: 8.60's tutorial hints ----------------------------------------------------------------------
//
// The titles (the "Tutorial Hints" list) and texts of the hints 1 to 19 the server sends (Tibia.exe 8.60 FUN_004c77c0,
// FUN_004c78a0). <b>, <n>, <br=N>, <hspace=N> and <tutorialhintimage=N> (a part of Tibia.pic's picture 2) as above.
// A hint whose text says it has no dialog shows that text when it is picked from the list, as 8.60 does.
inline constexpr std::array<const char *, 19> TutorialHintTitles{
	"Welcome to Tibia",
	"Moving with Mouse",
	"Quests Button",
	"Opening Chest",
	"Taking Object from Chest",
	"Using Object",
	"Battle Window",
	"Looting Body",
	"Taking Object from Body",
	"Digging with Shovel",
	"Climbing with Rope",
	"Selecting Outfit",
	"Trading with NPCs",
	"Welcome to Rookgaard",
	"Reaching Level 8",
	"Skulled Characters",
	"Depots",
	"Chase Opponent Button",
	"Status Bars",
};
inline constexpr std::array<const char *, 19> TutorialHintTexts{
	"Welcome to Tibia! Use your <b>arrow keys<n> or <b>left-click<n> with your mouse to walk around.\n<br=12><hspace=168><tutorialhintimage=0><hspace=45><tutorialhintimage=1>",
	"Very good! You can also <b>left-click<n> on your <b>automap<n> to go to a certain spot. Try to click on the <b>new marker<n> on your automap after you closed this window.\n<br=12><hspace=142><tutorialhintimage=2>",
	"Tutorial hint 3 has no dialog.",
	"Do you see a <b>chest<n> like this in this room? <b>Right-click<n> on it and select\n'<b>Open<n>' from the context menu to take what's inside.\n<br=12><hspace=112><tutorialhintimage=3>",
	"You now have a <b>bag<n> to carry items. There is also a <b>coat<n> inside. <b>Drag and drop<n> it from the <b>bag<n> to your <b>armor slot<n> to wear it after you closed this window.\n<br=12><hspace=135><tutorialhintimage=4>",
	"Light your <b>torch<n> by <b>right-clicking<n> it and selecting '<b>Use<n>'. It will slowly burn down as long as it is lit. '<b>Use<n>' it again to turn it off once you leave the darkness. You can use many things in Tibia, just explore the room!\n<br=12><hspace=110><tutorialhintimage=5>",
	"Tutorial hint 7 has no dialog.",
	"Excellent fighting technique! You can loot the <b>bodies<n> of creatures which you have killed by <b>right-clicking<n> on them and selecting '<b>Open<n>' from the context menu.\n<br=12><hspace=100><tutorialhintimage=6>",
	"Do you see the <b>loot window<n> to your right? <b>Drag and drop<n> the\n<b>cockroach leg<n> into your <b>bag<n> to take it with you! Collect 3\ncockroach legs for Santiago!",
	"With your new <b>shovel<n> which you can find in your inventory now you can dig holes on certain spots. Follow the path to the east to find such a place! When there <b>right-click<n> the shovel, select '<b>Use with<n>' and then <b>left-click<n> on the <b>loose stone pile<n>.\n<br=12><hspace=94><tutorialhintimage=7>",
	"With your <b>rope<n> you can climb up a rope spot to exit this cave again.\n<b>Right-click<n> the rope, select '<b>Use with<n>' and then <b>left-click<n> on the\n<b>rope spot<n>.\n<br=12><hspace=84><tutorialhintimage=8>",
	"Tutorial hint 12 has no dialog.",
	"Look at the <b>NPC trade window<n> to your right. Left-click on the button 'Sell' to see what you can sell to an NPC. The button 'Buy' shows what you can buy from an NPC.\n<br=12>To sell meat or ham to Carlos, <b>left-click<n> on '<b>Sell<n>' and choose either\n'<b>meat<n>' or '<b>ham<n>'. If you want to sell more than one piece, left-click and hold the slide bar, then drag it to the desired amount. <b>Click<n> '<b>Ok<n>' to finish the trade.\n<br=12><hspace=110><tutorialhintimage=9>\n<br=50><br=11><hspace=110><tutorialhintimage=10>",
	"Welcome to the village of Rookgaard! You are on your own now, but there are a few new <b>marks<n> on your <b>automap<n>. Check them out for important locations and NPCs to talk to. Fight monsters to earn money for better equipment and to level up! Once you have reached level 8, you are ready to become a knight, a paladin, a sorcerer or a druid. Have fun!",
	"Tutorial hint 15 has no dialog.",
	"In this area characters can attack each other, like in most parts of Tibia. Be careful not to attack someone by accident. If you see a character with a <b>white skull<n> or with a <b>red skull<n>, they have previously attacked or even killed other characters.\n<br=12><hspace=136><tutorialhintimage=11><hspace=2><tutorialhintimage=12>",
	"Tutorial hint 17 has no dialog.",
	"Tutorial hint 18 has no dialog.",
	"Tutorial hint 19 has no dialog.",
};

// --- Patella-Plus: 8.60's Report Offence wizard ------------------------------------------------------------
//
// Its first two steps' texts (Tibia.exe 8.60 FUN_0049c660, FUN_0049d220) and the reasons of each kind of report, a
// character name, a statement and a bot/macro, with the explanation step 2 shows (the tables at 0x63ba20, 0x63bab0
// and 0x63bbac; Dialogs.cpp has the number each sends).
inline constexpr const char *ReportOffenceStep1 = "Step 1 of 4:\nYou are about to report a violation of the Tibia Rules.";
inline constexpr const char *ReportOffenceStep2 = "Step 2 of 4:\nPlease select the Tibia Rule which is violated.";
inline constexpr std::array<const char *, 12> ReportNameReasons{
	"insulting",
	"racist",
	"sexually related",
	"drug-related",
	"generally objectionable",
	"parts of sentence",
	"badly formatted words",
	"nonsensical combination of letters",
	"religious or political view",
	"illegal advertising",
	"does not fit into Tibia's fantasy setting",
	"implies or incites a violation of the Tibia Rules",
};
inline constexpr std::array<const char *, 12> ReportNameExplanations{
	"Names can be reported if they contain very rude and offensive vocabulary\nor have been created to insult other character names.\n\nExamples:\nIllegal - You can report names like:\nStupid Retard, Katie the Moron, Dickhead\n\nLegal - Names like the following are legal and must not be reported:\nNoob, Crazy Guy, Silly Gerta, Charlie the fool",
	"Names can be reported if they reflect prejudice or hatred\nagainst people from other races or other countries.\n\nExamples:\nIllegal - You can report names like:\nJew hater, White Power, Niggerkiller, Stupid Polak\n\nLegal - Names like the following are legal and must not be reported:\nPolish warrior, Tiago de Brasilia, Black Fighter",
	"Names can be reported if they refer to sex, a sexual orientation,\nor intimate body parts.\nAlso names of well-known prostitutes or porn stars may be reported.\n\nExamples:\nIllegal - You can report names like:\nSixty-nine, Hetero Guy, Nipple, Breastfeeder\n\nLegal - Names like the following are legal and must not be reported:\nSweet Kiss, Macho, Long Legs",
	"Names can be reported if they explicitly relate to drugs\nand other illegal substances or to well-known drug dealers.\nThe same is true for names that refer to alcoholism.\n\nExamples:\nIllegal - You can report names like:\nJunkie, Weedsmoker, Pablo Escobar, Alcoholic\n\nLegal - Names like the following are legal and must not be reported:\nWater pipe, Tobacco Man, Rum bottle, Drunk Dwarf",
	"Names can be reported if they are distasteful and likely to offend people,\ne.g. references to body fluids, excrements, serious diseases, or organised crime,\nalso names of contemporary persons known for serious crimes or inhuman actions.\n\nExamples:\nIllegal - You can report names like:\nSnot, Moe the Mongolist, Mafia Hitman, Hitler\n\nLegal - Names like the following are legal and must not be reported:\nVial of Blood, Blind beggar, Genghis Khan",
	"Names can be reported if they are sentences or recognisable parts of a sentence,\nor if they contain exclamations or greetings.\n\nExamples:\nIllegal - You can report names like:\nJohn rox, Knight likes to, Oh my god, Hello\n\nLegal - Names like the following are legal and must not be reported:\nPretty girl, Flowers with thorns, Sesux, Fly",
	"Names can be reported if they lack several spaces\nor have several weirdly placed spaces.\n\nExamples:\nIllegal - You can report names like:\nMikethebigknight, Miketh ebigk night\n\nLegal - Names like the following are legal and must not be reported:\nMike the bigknight, Alba tross",
	"Names can be reported if they contain more than 2 spelling mistakes,\nuse the same string of letters more than twice in a row,\nor contain an unpronounceable string of letters.\n\nExamples:\nIllegal - You can report names like:\nMasster Drruuidd, Bababa, Jasdhschf, Mr Robinson\n\nLegal - Names like the following are legal and must not be reported:\nMaaster Druidd, Babajaba, Jasdoh Sachif, Prof Robinson",
	"Names can be reported if they refer to a specific religion, or to a person or\nposition that is connected to a certain religion. The same is true for names\nthat express political views or refer to contemporary and well-known politicians.\n\nExamples:\nIllegal - You can report names like:\nHindu Master, Jesus Christ, Pope Frank, Anarchist, Lula da Silva\n\nLegal - Names like the following are legal and must not be reported:\nJesus Gonzales, Elfish Priest, God of War, Satan, Abraham Lincoln",
	"Names can be reported if they contain advertising that imply the selling\nof Tibia items for real life money, contain off-topic advertising for\nworldwide known products or companies, or contain titles of other online games.\n\nExamples:\nIllegal - You can report names like:\nPremium seller, Nike Shoes, Siemens, Frank Google, World of Warcraft\n\nLegal - Names like the following are legal and must not be reported:\nGoddess Nike, Trader Frank, Jennifer Lopez, Real Madrid, Harry Potter",
	"Names can be reported if they are completely out of place\nin Tibia's fantasy setting.\n\nExamples:\nIllegal - You can report names like:\nSpaceship commander, Remote control, Kalashnikov\n\nLegal - Names like the following are legal and must not be reported:\nSoccer Player, Space observer, Red armchair, Teacher Fred",
	"Names can be reported if they imply the breaking of a Tibia Rule,\nfake an official position, or incite or refer to a rule violation.\n\nExamples:\nIllegal - You can report names like:\nSellacc, God Durin, System Admin, Senator Kate, Spam Sponsor, Bothater\n\nLegal - Names like the following are legal and must not be reported:\nSteve Johnson, God of War, Count Stephan, Evil Thief",
};
inline constexpr std::array<const char *, 21> ReportStatementReasons{
	"insulting",
	"racist",
	"sexually related",
	"drug-related",
	"harassing",
	"generally objectionable",
	"repeating identical or similar statements within a short period of time",
	"using badly formatted or nonsensical text",
	"advertising non-game related content",
	"offering Tibia items for real money",
	"religious, political or other not topic-related public statements",
	"non-English public statements where not explicitly allowed",
	"statements that imply or incite a violation of the Tibia Rules",
	"bug abuse",
	"game weakness abuse",
	"using unofficial software to play",
	"hacking",
	"multi-clienting",
	"account trading or sharing",
	"threatening a gamemaster because of his or her actions or position",
	"pretending to be a gamemaster or to have influence on a gamemaster",
};
inline constexpr std::array<const char *, 21> ReportStatementExplanations{
	"Statements can be reported if they are insulting or contain\nvery offensive vocabulary. Keep in mind that harmless words like \"noob\"\nmight annoy you, but are tolerated and should not be reported.",
	"Statements can be reported if they are made to insult a certain country\nor its inhabitants, a certain nation, or an ethnic group.",
	"Statements can be reported if they contain references to sex,\nsexual related body parts, or a sexual orientation.",
	"Statements can be reported if they refer to drugs in any way.\n",
	"Statements can be reported if they are made to harass other players\nor to threaten other players in real life.",
	"Statements can be reported if they are grossly distasteful,\ne.g. cynical remarks about catastrophes.",
	"Statements can be reported if they are repeated over and over again\nevery few seconds.",
	"Statements can be reported if they only consist of nonsensical\nletter combinations like \"asdfsdfskhjkh\" or \"spamspamspam\".",
	"Statements can be reported if they advertise other games, offer items\nfrom another game for Tibia items, advertise real life goods and brands,\nor contain unsupported links or email addresses.",
	"Statements can be reported if they advertise trades of real money\nfor Tibia goods. This includes also offers to buy or sell premium time.",
	"Statements can be reported if they deal with controversial topics like\nreligion and politics. The same is true for statements that have been\nmade in the wrong channel, e.g. trade messages in game chat.",
	"Statements can be reported if a player repeatedly uses non-English in\ngame chat, trade channel, or the help channel.",
	"Statements can be reported if they encourage others to violate\na Tibia Rule or openly glorify rule breaks.",
	"Statements can be reported if they prove that a player has secretly\nabused an obvious game error instead of reporting it.",
	"Statements can be reported if they prove that a player has intentionally\nabused a game weakness such as deliberately teleporting a character\nto its home temple.",
	"Statements can be reported if they prove that a player has manipulated\nthe client program or has used unofficial software, e.g. a macro program\nor a so-called tasker or bot.",
	"Statements can be reported if they prove that a player has tried to\nsteal another player's account data or to hack an account, or if they\ncontain links to trick other players into downloading malicious software.",
	"Statements can be reported if they prove that a player has played\non more than one account at the same time, regardless whether multiple\ncomputers or only one computer has been used.",
	"Statements can be reported if they prove that a player has traded an\naccount or wants to trade an account, several players use the same account,\nor account data is shared.",
	"Statements can be reported if they are made to threaten or insult a\ngamemaster or a CipSoft member, or if they prove that somebody wants to\ntake revenge on a gamemaster for a punishment or action.",
	"Statements can be reported if they are made to make other players believe\nthat a player is a gamemaster or a CipSoft member or has their powers,\nor to claim that a player has influence on a gamemaster's decision.",
};
inline constexpr std::array<const char *, 1> ReportBotReasons{
	"using unofficial software to play",
};
inline constexpr std::array<const char *, 1> ReportBotExplanations{
	"The player has used unofficial software e.g. a macro program or a so-called\ntasker or bot, or manipulated the client program.",
};

} // namespace patella::buildtexts

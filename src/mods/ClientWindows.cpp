// ClientWindows.cpp: see ClientWindows.h. Here is also what the pages take from the client: its pictures and its clipboard.
//
// A page ends only when the host asks for it: a frame that the player closes, or that must make room, leaves its page behind
// until the next TakeEvents. So nothing is ended while it draws or gets the mouse.

#include "mods/ClientWindows.h"

#include "Chats.h"
#include "ClientVersion.h"
#include "Creatures.h"
#include "DialogWindow.h"
#include "GUI.h"
#include "MainWindow.h"
#include "MapWindow.h"
#include "Minimap.h"
#include "ModFrames.h"
#include "Objects.h"
#include "Preferences.h"
#include "Skins.h"
#include "Status.h"
#include "Talk.h"
#include "Utils.h"
#include "graphics.h"
#include "mods/ClientScreen.h"
#include "mods/WindowPlaces.h"
#include "sysinc.h"
#include "types/Cp1252.h"
#include "ui/Page.h"
#include "ui/Screen.h"

#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_surface.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <format>
#include <iterator>
#include <list>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace patella::mods {

namespace {

constexpr double SavePlacesMs = 5000;
constexpr int MaxContentHeight = 200; // of a window whose mod doesn't say how high it is
constexpr int DialogWidth = 300;      // of a dialog's page, where its mod doesn't say it
constexpr int PictureOfSkins = 4;
constexpr int PictureOfHints = 2; // of 8.60

// ---- The client's pictures ----

struct TSurfaceEnd {
	void operator()(SDL_Surface *Surface) const { SDL_DestroySurface(Surface); }
};
using TSurfacePointer = std::unique_ptr<SDL_Surface, TSurfaceEnd>;

ui::TArea AreaOf(int Skin)
{
	const int Version = ::Preferences().GetClientVersion();
	if ((Skin == SKIN_STATE_DROWNING && !HasStateWord(Version)) || (Skin > SKIN_STATE_DROWNING && !HasSkins860(Version)) || (Skin > SKIN_MARK_19 && !HasFiles1098(Version))) return {}; // its picture has something else there
	const TSkin &Its = ::Skins()[Skin];
	return {Its.x, Its.y, Its.width, Its.height};
}

// Nine parts of one picture, whose edges are Edge wide.
ui::TSkinParts Cut(const ui::TArea &Its, int Edge)
{
	ui::TSkinParts Parts;
	const std::array Lefts{Its.x, Its.x + Edge, Its.x + Its.Width - Edge}, Widths{Edge, Its.Width - 2 * Edge, Edge};
	const std::array Tops{Its.y, Its.y + Edge, Its.y + Its.Height - Edge}, Heights{Edge, Its.Height - 2 * Edge, Edge};
	for (std::size_t Row = 0; Row < 3; ++Row)
		for (std::size_t Column = 0; Column < 3; ++Column) Parts.Areas[Row * 3 + Column] = {Lefts[Column], Tops[Row], Widths[Column], Heights[Row]};
	return Parts;
}

ui::TSkinParts SkinFrame(int TopLeft, int Top, int TopRight, int Left, int Middle, int Right, int BottomLeft, int Bottom, int BottomRight)
{
	ui::TSkinParts Parts;
	const std::array Its{TopLeft, Top, TopRight, Left, Middle, Right, BottomLeft, Bottom, BottomRight};
	std::ranges::transform(Its, Parts.Areas.begin(), AreaOf); // SKIN_NONE is 0 wide
	return Parts;
}

// As large as Size, in the middle of Its.
ui::TArea Inside(const ui::TArea &Its, const TRect &Size)
{
	return {Its.x + (Its.Width - Size.width) / 2, Its.y + (Its.Height - Size.height) / 2, Size.width, Size.height};
}

ui::TSkinParts Alone(int Skin) { return SkinFrame(SKIN_NONE, SKIN_NONE, SKIN_NONE, SKIN_NONE, Skin, SKIN_NONE, SKIN_NONE, SKIN_NONE, SKIN_NONE); }

// The marks beside a creature's name, from 1 on; shield-5 to shield-8, skull-5 and the emblems are only in 8.60's files.
constexpr std::array Skulls{SKIN_BATTLE_SKULL_1, SKIN_BATTLE_SKULL_2, SKIN_BATTLE_SKULL_3, SKIN_BATTLE_SKULL_4, SKIN_BATTLE_SKULL_5, SKIN_MAP_SKULL_6};
constexpr std::array Shields{SKIN_BATTLE_SHIELD_1, SKIN_BATTLE_SHIELD_2, SKIN_BATTLE_SHIELD_3, SKIN_BATTLE_SHIELD_4, SKIN_BATTLE_SHIELD_5, SKIN_BATTLE_SHIELD_6, SKIN_BATTLE_SHIELD_7, SKIN_BATTLE_SHIELD_8, SKIN_MAP_SHIELD_9};
constexpr std::array Emblems{SKIN_BATTLE_WAR_EMBLEM_1, SKIN_BATTLE_WAR_EMBLEM_2, SKIN_BATTLE_WAR_EMBLEM_3, SKIN_MAP_WAR_EMBLEM_4, SKIN_MAP_WAR_EMBLEM_5};

constexpr std::array VipIcons{SKIN_BUDDY_ICON_1, SKIN_BUDDY_ICON_2, SKIN_BUDDY_ICON_3, SKIN_BUDDY_ICON_4, SKIN_BUDDY_ICON_5, SKIN_BUDDY_ICON_6, SKIN_BUDDY_ICON_7, SKIN_BUDDY_ICON_8, SKIN_BUDDY_ICON_9, SKIN_BUDDY_ICON_10};

// Those that are one picture of the client's.
struct TSingleSkin {
	std::string_view Name;
	int Skin;
};
constexpr TSingleSkin SingleSkins[] = {
	{"balanced", SKIN_BALANCED_BUTTON_UP},
	{"balanced-down", SKIN_BALANCED_BUTTON_DOWN},
	{"bar-back", SKIN_HITPOINTS_BAR_BACKGROUND},
	{"bar-health", SKIN_HITPOINTS_BAR},
	{"bar-mana", SKIN_MANA_BAR},
	{"blessing", SKIN_BLESSING},
	{"box", SKIN_SOUL_CAPACITY_BACKGROUND},
	{"button-battle", SKIN_BATTLE_BUTTON_UP},
	{"button-battle-down", SKIN_BATTLE_BUTTON_DOWN},
	{"button-kills", SKIN_KILLS_BUTTON_UP},
	{"button-kills-down", SKIN_KILLS_BUTTON_DOWN},
	{"button-leave", SKIN_LEAVE_BUTTON_UP},
	{"button-leave-down", SKIN_LEAVE_BUTTON_DOWN},
	{"button-options", SKIN_ROW_OPTIONS_BUTTON_UP},
	{"button-options-down", SKIN_ROW_OPTIONS_BUTTON_DOWN},
	{"button-quests", SKIN_QUESTS_BUTTON_UP},
	{"button-quests-down", SKIN_QUESTS_BUTTON_DOWN},
	{"button-skills", SKIN_SKILLS_BUTTON_UP},
	{"button-skills-down", SKIN_SKILLS_BUTTON_DOWN},
	{"button-vip", SKIN_VIP_BUTTON_UP},
	{"button-vip-down", SKIN_VIP_BUTTON_DOWN},
	{"channel-close", SKIN_CLOSE_CHANNEL_BUTTON_UP},
	{"channel-close-down", SKIN_CLOSE_CHANNEL_BUTTON_DOWN},
	{"channel-new", SKIN_NEW_CHANNEL_BUTTON_UP},
	{"channel-new-down", SKIN_NEW_CHANNEL_BUTTON_DOWN},
	{"chase", SKIN_CHASE_BUTTON_UP},
	{"chase-down", SKIN_CHASE_BUTTON_DOWN},
	{"close", SKIN_CLOSE_BUTTON_UP},
	{"close-down", SKIN_CLOSE_BUTTON_DOWN},
	{"color-button", SKIN_COLOR_BUTTON_UP},
	{"color-button-down", SKIN_COLOR_BUTTON_DOWN},
	{"compass", SKIN_COMPASS_ROSE},
	{"defensive", SKIN_DEFENSIVE_BUTTON_UP},
	{"defensive-down", SKIN_DEFENSIVE_BUTTON_DOWN},
	{"dove", SKIN_DOVE_BUTTON_UP},
	{"dove-down", SKIN_DOVE_BUTTON_DOWN},
	{"drop-area", SKIN_SMALL_INVENTORY_DROP_AREA},
	{"edit-list", SKIN_EDIT_LIST_PICTURE},
	{"empty-ammo", SKIN_EMPTY_SLOT_10},
	{"empty-back", SKIN_EMPTY_SLOT_3},
	{"empty-body", SKIN_EMPTY_SLOT_4},
	{"empty-feet", SKIN_EMPTY_SLOT_8},
	{"empty-finger", SKIN_EMPTY_SLOT_9},
	{"empty-head", SKIN_EMPTY_SLOT_1},
	{"empty-left", SKIN_EMPTY_SLOT_6},
	{"empty-legs", SKIN_EMPTY_SLOT_7},
	{"empty-neck", SKIN_EMPTY_SLOT_2},
	{"empty-right", SKIN_EMPTY_SLOT_5},
	{"experience-boost", SKIN_EXPERIENCE_BOOST_BUTTON_UP},
	{"experience-boost-down", SKIN_EXPERIENCE_BOOST_BUTTON_DOWN},
	{"expert", SKIN_EXPERT_BUTTON_UP},
	{"expert-down", SKIN_EXPERT_BUTTON_DOWN},
	{"expert-off", SKIN_EXPERT_BUTTON_OFF},
	{"floor-down", SKIN_LOWER_FLOOR_BUTTON_UP},
	{"floor-down-down", SKIN_LOWER_FLOOR_BUTTON_DOWN},
	{"floor-up", SKIN_HIGHER_FLOOR_BUTTON_UP},
	{"floor-up-down", SKIN_HIGHER_FLOOR_BUTTON_DOWN},
	{"help", SKIN_HELP_BUTTON_UP},
	{"help-down", SKIN_HELP_BUTTON_DOWN},
	{"helpers", SKIN_MAP_HELPERS},
	{"icon-button", SKIN_ICON_BUTTON_UP},
	{"icon-button-down", SKIN_ICON_BUTTON_DOWN},
	{"icon-health", SKIN_HITPOINTS_ICON},
	{"icon-kills", SKIN_KILLS_ICON},
	{"icon-mana", SKIN_MANA_ICON},
	{"ignore", SKIN_IGNORE_BUTTON_UP},
	{"ignore-down", SKIN_IGNORE_BUTTON_DOWN},
	{"ignore-throttled", SKIN_IGNORE_BUTTON_UP_THROTTLED},
	{"kills-few", SKIN_KILLS_BAR_FEW},
	{"kills-last", SKIN_KILLS_BAR_LAST},
	{"kills-many", SKIN_KILLS_BAR_MANY},
	{"lag-heavy", SKIN_LAG_HEAVY},
	{"lag-low", SKIN_LAG_LOW},
	{"lag-medium", SKIN_LAG_MEDIUM},
	{"large-button", SKIN_LARGE_BUTTON_UP},
	{"large-button-down", SKIN_LARGE_BUTTON_DOWN},
	{"medium-button", SKIN_MEDIUM_BUTTON_UP},
	{"medium-button-down", SKIN_MEDIUM_BUTTON_DOWN},
	{"minimize", SKIN_MINIMISE_BUTTON_UP},
	{"minimize-down", SKIN_MINIMISE_BUTTON_DOWN},
	{"offensive", SKIN_OFFENSIVE_BUTTON_UP},
	{"offensive-down", SKIN_OFFENSIVE_BUTTON_DOWN},
	{"options", SKIN_OPTIONS_BUTTON_UP},
	{"options-down", SKIN_OPTIONS_BUTTON_DOWN},
	{"outfit-next", SKIN_NEXT_OUTFIT_BUTTON_UP},
	{"outfit-next-down", SKIN_NEXT_OUTFIT_BUTTON_DOWN},
	{"outfit-previous", SKIN_PREVIOUS_OUTFIT_BUTTON_UP},
	{"outfit-previous-down", SKIN_PREVIOUS_OUTFIT_BUTTON_DOWN},
	{"red-fist", SKIN_RED_FIST_BUTTON_UP},
	{"red-fist-down", SKIN_RED_FIST_BUTTON_DOWN},
	{"resizer", SKIN_RESIZER},
	{"restore", SKIN_MAXIMISE_BUTTON_UP},
	{"restore-down", SKIN_MAXIMISE_BUTTON_DOWN},
	{"say", SKIN_SAY_BUTTON_UP},
	{"say-down", SKIN_SAY_BUTTON_DOWN},
	{"secure", SKIN_SECURE_BUTTON_UP},
	{"secure-down", SKIN_SECURE_BUTTON_DOWN},
	{"secure-wide", SKIN_WIDE_SECURE_BUTTON_UP},
	{"secure-wide-down", SKIN_WIDE_SECURE_BUTTON_DOWN},
	{"server-messages", SKIN_SERVER_MESSAGES_BUTTON_UP},
	{"server-messages-down", SKIN_SERVER_MESSAGES_BUTTON_DOWN},
	{"slot", SKIN_CONTAINER_SLOT},
	{"slot-blessed", SKIN_SLOT_BLESSED},
	{"slot-body", SKIN_SLOT_FRAME},
	{"slot-highlight", SKIN_SLOT_HIGHLIGHT},
	{"spell-groups", SKIN_SPELL_GROUPS},
	{"spells", SKIN_SPELLS},
	{"stand", SKIN_STAND_BUTTON_UP},
	{"stand-down", SKIN_STAND_BUTTON_DOWN},
	{"state-bleeding", SKIN_STATE_BLEEDING},
	{"state-burning", SKIN_STATE_BURNING},
	{"state-cursed", SKIN_STATE_CURSED},
	{"state-dazzled", SKIN_STATE_DAZZLED},
	{"state-drowning", SKIN_STATE_DROWNING},
	{"state-drunk", SKIN_STATE_DRUNK},
	{"state-electrified", SKIN_STATE_ELECTRIFIED},
	{"state-fighting", SKIN_STATE_IN_FIGHT},
	{"state-freezing", SKIN_STATE_FREEZING},
	{"state-guildWar", SKIN_STATE_GUILD_WAR},
	{"state-hasted", SKIN_STATE_HASTED},
	{"state-manaShield", SKIN_STATE_MANA_SHIELD},
	{"state-paralysed", SKIN_STATE_PARALYZED},
	{"state-poisoned", SKIN_STATE_POISONED},
	{"state-protectionZone", SKIN_STATE_IN_PZ},
	{"state-protectionZoneBlock", SKIN_STATE_PZ_BLOCKED},
	{"state-skull-1", SKIN_STATE_SKULL_1},
	{"state-skull-2", SKIN_STATE_SKULL_2},
	{"state-skull-3", SKIN_STATE_SKULL_3},
	{"state-skull-4", SKIN_STATE_SKULL_4},
	{"state-skull-5", SKIN_STATE_SKULL_5},
	{"state-skull-6", SKIN_STATE_SKULL_6},
	{"state-strengthened", SKIN_STATE_STRENGTHENED},
	{"states", SKIN_PLAYER_STATES_BACKGROUND},
	{"states-edge", SKIN_PLAYER_STATES_EDGE_RIGHT},
	{"stop", SKIN_STOP_BUTTON_UP},
	{"stop-down", SKIN_STOP_BUTTON_DOWN},
	{"store", SKIN_STORE_BUTTON_UP},
	{"store-down", SKIN_STORE_BUTTON_DOWN},
	{"store-inbox", SKIN_STORE_INBOX_BUTTON_UP},
	{"store-inbox-down", SKIN_STORE_INBOX_BUTTON_DOWN},
	{"summon-1", SKIN_MAP_SUMMON_OWN},
	{"summon-2", SKIN_MAP_SUMMON_OTHER},
	{"tab", SKIN_TAB_INACTIVE},
	{"tab-active", SKIN_TAB_ACTIVE},
	{"tabs-left", SKIN_TABS_LEFT_BUTTON_UP},
	{"tabs-left-down", SKIN_TABS_LEFT_BUTTON_DOWN},
	{"tabs-right", SKIN_TABS_RIGHT_BUTTON_UP},
	{"tabs-right-down", SKIN_TABS_RIGHT_BUTTON_DOWN},
	{"up", SKIN_HIGHER_CONTAINER_BUTTON_UP},
	{"up-down", SKIN_HIGHER_CONTAINER_BUTTON_DOWN},
	{"whisper", SKIN_WHISPER_BUTTON_UP},
	{"whisper-down", SKIN_WHISPER_BUTTON_DOWN},
	{"white-hand", SKIN_WHITE_HAND_BUTTON_UP},
	{"white-hand-down", SKIN_WHITE_HAND_BUTTON_DOWN},
	{"yell", SKIN_YELL_BUTTON_UP},
	{"yell-down", SKIN_YELL_BUTTON_DOWN},
	{"yellow-hand", SKIN_YELLOW_HAND_BUTTON_UP},
	{"yellow-hand-down", SKIN_YELLOW_HAND_BUTTON_DOWN},
	{"zoom-in", SKIN_ZOOM_IN_BUTTON_UP},
	{"zoom-in-down", SKIN_ZOOM_IN_BUTTON_DOWN},
	{"zoom-out", SKIN_ZOOM_OUT_BUTTON_UP},
	{"zoom-out-down", SKIN_ZOOM_OUT_BUTTON_DOWN},
};

std::uint32_t OutfitColor(int Color)
{
	int R = 0, G = 0, B = 0;
	GetOutfitColor((std::max)(Color, 0), &R, &G, &B);
	return static_cast<std::uint32_t>(R & 255) << 16 | static_cast<std::uint32_t>(G & 255) << 8 | static_cast<std::uint32_t>(B & 255);
}

// As TGraphics::DrawObject.
bool ReadItem(int Id, int Count, ui::TThing &Out)
{
	const TObjectTypes &Types = ::ObjectTypes();
	if (Id <= CREATURE || !Types.IsObjectType(Id)) return false;
	TObject Object{Id, std::clamp(Count, 0, 255), 0};
	int PatternX = 1, PatternY = 1;
	const bool IsPile = Types.GetObjectFlag(Id, CUMULATIVE);
	if (IsPile) Types.GetCumulativePattern(Object, &PatternX, &PatternY);
	if (Types.GetObjectFlag(Id, LIQUIDPOOL) || Types.GetObjectFlag(Id, LIQUIDCONTAINER)) Types.GetLiquidPattern(Object, &PatternX, &PatternY);
	const int Phases = Types.GetObjectPhases(Id);
	Out.ExactSize = Types.GetObjectExactSize(Id);
	if (Phases <= 0 || Out.ExactSize <= 0) return false;
	const int Phase = Types.GetObjectPhase(Id);
	for (int Layer = 1; Layer <= Types.GetObjectLayers(Id); ++Layer)
		for (int Column = 1; Column <= Types.GetObjectWidth(Id); ++Column)
			for (int Row = 1; Row <= Types.GetObjectHeight(Id); ++Row)
				if (const int Sprite = Types.GetObjectSpriteNumber(Id, Column, Row, Layer, PatternX, PatternY, 1, Phase); Sprite != 0) Out.Parts.push_back({Sprite, 0, Column, Row});
	if (Object.Data > 1 && (IsPile || Types.GetObjectCharges(Id))) {
		Out.Count = std::to_string(Object.Data);
		Out.CountAtTop = !IsPile;
	}
	return true;
}

// As TGraphics::DrawOutfit.
bool ReadOutfit(const ui::TOutfit &Its, ui::TThing &Out)
{
	const TObjectTypes &Types = ::ObjectTypes();
	ui::TOutfit Outfit = Its;
	Outfit.Type = Types.GetStandingOutfit(Outfit.Type);
	Out.ExactSize = Types.GetOutfitExactSize(Outfit.Type); // it throws where there is none
	if (Outfit.Type <= 0 || Out.ExactSize <= 0) return false;
	Out.Colors = {OutfitColor(Outfit.Head), OutfitColor(Outfit.Body), OutfitColor(Outfit.Legs), OutfitColor(Outfit.Feet)};
	const bool HasMask = Types.GetOutfitLayers(Outfit.Type) == 2;
	for (int Pattern = 1; Pattern <= Types.GetOutfitPatternHeight(Outfit.Type); ++Pattern) {
		if (Pattern > 1 && (Outfit.Addons & (1 << (Pattern - 2))) == 0) continue;
		for (int Column = 1; Column <= Types.GetOutfitWidth(Outfit.Type); ++Column)
			for (int Row = 1; Row <= Types.GetOutfitHeight(Outfit.Type); ++Row) {
				const auto Sprite = [&](int Layer) { return Types.GetOutfitSpriteNumber(Outfit.Type, Column, Row, Layer, DIRECTION_SOUTH, 1, Pattern); };
				if (const int First = Sprite(1); First != 0) Out.Parts.push_back({First, HasMask ? Sprite(2) : 0, Column, Row});
			}
	}
	return true;
}

// Its sides stand in the 8 bytes after the first 16: what is too large isn't unpacked.
bool ReadPng(std::string_view Bytes, ui::TPixels &Out, int MaxSide = ui::MaxPictureSize)
{
	if (Bytes.size() < 24) return false;
	for (const std::size_t At : {16, 20}) {
		std::uint32_t Side = 0;
		for (const char Byte : Bytes.substr(At, 4)) Side = Side << 8 | static_cast<unsigned char>(Byte);
		if (Side == 0 || std::cmp_greater(Side, MaxSide)) return false;
	}
	const TSurfacePointer File(SDL_LoadPNG_IO(SDL_IOFromConstMem(Bytes.data(), Bytes.size()), true));
	if (File == nullptr || File->w <= 0 || File->h <= 0 || File->w > MaxSide || File->h > MaxSide) return false;
	const TSurfacePointer Its(SDL_ConvertSurface(File.get(), SDL_PIXELFORMAT_ARGB8888));
	if (Its == nullptr || !SDL_PremultiplySurfaceAlpha(Its.get(), false)) return false;
	Out.Width = Its->w;
	Out.Height = Its->h;
	const auto Width = static_cast<std::size_t>(Its->w);
	Out.Colors.resize(Width * static_cast<std::size_t>(Its->h));
	for (std::size_t Row = 0; Row < static_cast<std::size_t>(Its->h); ++Row)
		std::memcpy(&Out.Colors[Row * Width], static_cast<const std::byte *>(Its->pixels) + Row * static_cast<std::size_t>(Its->pitch), Width * sizeof(std::uint32_t));
	return true;
}

// Empty: there is no memory for it. Only for colours that are opaque or nothing.
std::string WritePng(ui::TPixels &Its)
{
	const TSurfacePointer Surface(SDL_CreateSurfaceFrom(Its.Width, Its.Height, SDL_PIXELFORMAT_ARGB8888, Its.Colors.data(), Its.Width * static_cast<int>(sizeof(std::uint32_t))));
	SDL_IOStream *const To = SDL_IOFromDynamicMem();
	if (Surface == nullptr || To == nullptr) {
		if (To != nullptr) SDL_CloseIO(To);
		return {};
	}
	std::string Bytes;
	if (SDL_SavePNG_IO(Surface.get(), To, false)) {
		const auto *const From = static_cast<const char *>(SDL_GetPointerProperty(SDL_GetIOProperties(To), SDL_PROP_IOSTREAM_DYNAMIC_MEMORY_POINTER, nullptr));
		if (const Sint64 Size = SDL_TellIO(To); From != nullptr && Size > 0) Bytes.assign(From, static_cast<std::size_t>(Size));
	}
	SDL_CloseIO(To);
	return Bytes;
}

TStartImage StartPicture;

// The skins of the images that the client draws itself.
constexpr TSingleSkin ClientSkins[] = {
	{"map-skull-1", SKIN_MAP_SKULL_1},
	{"map-skull-2", SKIN_MAP_SKULL_2},
	{"map-skull-3", SKIN_MAP_SKULL_3},
	{"map-skull-4", SKIN_MAP_SKULL_4},
	{"map-skull-5", SKIN_MAP_SKULL_5},
	{"map-skull-6", SKIN_MAP_SKULL_6},
	{"map-shield-1", SKIN_MAP_SHIELD_1},
	{"map-shield-2", SKIN_MAP_SHIELD_2},
	{"map-shield-3", SKIN_MAP_SHIELD_3},
	{"map-shield-4", SKIN_MAP_SHIELD_4},
	{"map-shield-5", SKIN_MAP_SHIELD_5},
	{"map-shield-6", SKIN_MAP_SHIELD_6},
	{"map-shield-7", SKIN_MAP_SHIELD_7},
	{"map-shield-8", SKIN_MAP_SHIELD_8},
	{"map-shield-9", SKIN_MAP_SHIELD_9},
	{"map-emblem-1", SKIN_MAP_WAR_EMBLEM_1},
	{"map-emblem-2", SKIN_MAP_WAR_EMBLEM_2},
	{"map-emblem-3", SKIN_MAP_WAR_EMBLEM_3},
	{"map-emblem-4", SKIN_MAP_WAR_EMBLEM_4},
	{"map-emblem-5", SKIN_MAP_WAR_EMBLEM_5},
	{"map-helpers", SKIN_MAP_HELPERS},
	{"map-summon-own", SKIN_MAP_SUMMON_OWN},
	{"map-summon-other", SKIN_MAP_SUMMON_OTHER},
	{"map-bubble-1", SKIN_MAP_BUBBLE_1},
	{"map-bubble-2", SKIN_MAP_BUBBLE_2},
	{"map-bubble-3", SKIN_MAP_BUBBLE_3},
	{"map-bubble-5", SKIN_MAP_BUBBLE_5},
	{"map-mark-highlight", SKIN_MARK_HIGHLIGHT},
	{"cursor-arrow", SKIN_CURSOR_DEFAULT},
	{"cursor-resize", SKIN_CURSOR_RESIZE},
	{"cursor-use", SKIN_CURSOR_USE_WITH}, // and SKIN_CURSOR_DRAGGING, which has the same place
	{"cursor-help", SKIN_CURSOR_HELP},
};

// Its place in the client's picture; empty in a version whose picture doesn't have it.
ui::TArea ClientArea(std::string_view Name)
{
	if (Name.starts_with("mark-")) {
		int Type = 0;
		for (const char Digit : Name.substr(5)) Type = Type * 10 + (Digit - '0');
		return AreaOf(MarkSkin(Type, true));
	}
	const auto *const Its = std::ranges::find(ClientSkins, Name, &TSingleSkin::Name);
	return Its == std::end(ClientSkins) ? ui::TArea() : AreaOf(Its->Skin);
}

// The client's functions throw for what is not in its files.
template <typename TJob> bool Try(TJob Job)
{
	try {
		return Job();
	} catch (...) {
		return false;
	}
}

// ---- The lines of the console ----

// The colour's, as TTalk::GetColor groups them.
std::string_view KindOf(int Mode)
{
	switch (Mode) {
	case TALK_SAY: return "say";
	case TALK_WHISPER: return "whisper";
	case TALK_YELL: return "yell";
	case TALK_PRIVATE_MESSAGE: return "private";
	case TALK_CHANNEL_CALL: return "channel";
	case TALK_GAMEMASTER_REQUEST: return "request";
	case TALK_GAMEMASTER_ANSWER:
	case TALK_PLAYER_ANSWER: return "answer";
	case TALK_GAMEMASTER_BROADCAST:
	case TALK_GAMEMASTER_CHANNELCALL:
	case TALK_GAMEMASTER_MESSAGE:
	case TALK_ANONYMOUS_BROADCAST:
	case TALK_ANONYMOUS_CHANNELCALL:
	case TALK_ANONYMOUS_MESSAGE: return "gamemaster";
	case TALK_ORANGE_CHANNELCALL: return "orange";
	case TALK_ANIMAL_LOW:
	case TALK_ANIMAL_LOUD: return "monster";
	case TALK_ADMIN_MESSAGE: return "admin";
	case TALK_EVENT_MESSAGE:
	case TALK_EVENT_STATUS_MESSAGE: return "event";
	case TALK_STATUS_MESSAGE:
	case TALK_STATUS_ONLY_MESSAGE: return "status";
	case TALK_INFO_MESSAGE: return "info";
	case TALK_BLUE_CONSOLE_MESSAGE: return "blue";
	case TALK_NPC_FROM: return "npc";
	case TALK_NPC_TO: return "npcTo";
	case TALK_CHANNEL_MESSAGE: return "channelMessage";
	default: return "red"; // 8.60's 26, too
	}
}

bool ReadChatLines(std::string_view Channel, ui::TChatState &State, std::vector<ui::TChatLine> &Out)
{
	const TMainWindow *const Main = ::GUI().MainWindow.get();
	const TChats::TChat *const Chat = Main == nullptr || Main->Chats == nullptr ? nullptr : Main->Chats->Find(text::Utf8ToCp1252(Channel));
	if (Chat == nullptr) return false;
	const TTalkBuffer &Buffer = *Chat->Buffer;
	ui::TChatState Now;
	Now.Version = static_cast<unsigned>(Chat->Opening) * 2 + (::Preferences().GetTimeStamps() ? 1 : 0);
	Now.First = Buffer.first != nullptr ? Buffer.first->Id : Buffer.LastId + 1;
	Now.Last = Buffer.LastId;
	Now.Count = Buffer.lines;
	const int Known = Now.Version == State.Version ? State.Last : 0;
	for (const TTalkLine *Line = Buffer.last; Line != nullptr && Line->Id > Known; Line = Line->Previous)
		Out.push_back({Line->Id, text::Cp1252ToUtf8(Line->GetText()), std::string(KindOf(Line->Mode)), In(Line->Mode, TALK_ADMIN_MESSAGE, TALK_INFO_MESSAGE)});
	std::ranges::reverse(Out);
	State = Now;
	return true;
}

class TClientPictures final : public ui::IPictures {
public:
	unsigned Generation() override { return ::Graphics().GetFileGeneration() + Changes; } // both only grow
	std::uint64_t Frame() override { return ::GUI().Frames; }
	bool IsSmooth() override { return ::Preferences().GetAntialiasing(); }
	bool Letters(ui::TPageFont Font, ui::TLetters &Out) override
	{
		if (const auto &Its = Fonts.at(static_cast<std::size_t>(Font))) {
			Out = *Its;
			return true;
		}
		return Try([&] {
			const TFontInfo &Its = ::Graphics().FontInfo(FontNumbers[static_cast<std::size_t>(Font)]);
			Out.PerLine = Its.CharsPerLine;
			Out.CellWidth = Its.CharWidth;
			Out.CellHeight = Its.CharHeight;
			Out.Widths = Its.Widths;
			Out.Heights = Its.Heights;
			Out.Spacing = Its.Spacing;
			Out.Height = Its.Height;
			Out.LineHeight = Its.LineHeight;
			return ::Graphics().ReadPicture(Its.PictureNumber, Out.Image.Colors, Out.Image.Width, Out.Image.Height);
		});
	}
	bool Skins(ui::TPixels &Out) override
	{
		if (!ClientSkins(Out, false)) return false;
		return Try([&] {
			Images.AppendTo(Out);
			return true;
		});
	}
	bool Skin(std::string_view Name, ui::TSkinParts &Out) override
	{
		const ui::TSkinParts *const Its = Images.Find(Name);
		if (Its == nullptr) return ClientSkin(Name, Out);
		Out = *Its;
		return true;
	}
	// The images of a skin; the answer names each that isn't used.
	std::vector<std::string> SetImages(const std::vector<TImageFile> &Files)
	{
		std::vector<std::string> Problems;
		++Changes;
		Images.Clear();
		ForClient.clear();
		Fonts = {};
		StartPicture.Pixels = {};
		++StartPicture.Version;
		for (const TImageFile &File : Files) {
			ui::TPixels Its;
			const bool IsStart = File.Name == StartImage;
			std::string Problem;
			if (!ReadPng(File.Png, Its, IsStart ? MaxStartSize : MaxImageSize)) Problem = std::format("it can't be read, or is larger than {} pixels", IsStart ? MaxStartSize : MaxImageSize);
			else if (IsStart) StartPicture.Pixels = std::move(Its);
			else if (const auto Font = std::ranges::find(FontImages, File.Name); Font != FontImages.end()) {
				if (auto Letters = LettersOf(File, std::move(Its))) Fonts.at(static_cast<std::size_t>(Font - FontImages.begin())) = std::move(*Letters);
				else Problem = std::move(Letters.error());
			} else if (const auto Entry = std::ranges::find(SkinImages(), File.Name, &TSkinImage::File); Entry != SkinImages().end()) Problem = Add(*Entry, File, std::move(Its));
			if (!Problem.empty()) Problems.push_back(std::format("images/{}.png: {}", File.Name, Problem));
		}
		for (std::size_t Index = 0; Index < Fonts.size(); ++Index)
			::Graphics().SetPageFont(FontNumbers.at(Index), Fonts.at(Index).transform([](const ui::TLetters &Its) {
				return TFontInfo{0, Its.PerLine, Its.CellWidth, Its.CellHeight, Its.Widths, Its.Heights, Its.Spacing, Its.Height, Its.LineHeight};
			}));
		return Problems;
	}
	// Over the client's picture 4, whose size Out has; first what the pages see of that.
	// The client's own drawing gets the frames and buttons, too, where a skin's are as large: it still draws a few, as the frame of the
	// map. The pages have them by name: some share their places in the client's picture, and a skin may change only one of those.
	void PaintForClient(ui::TPixels &Out)
	{
		OverOwn = Out;
		PaintSingle(OverOwn);
		Images.PaintOver(Out, [&](std::string_view Name) -> std::optional<ui::TSkinParts> {
			ui::TSkinParts Own;
			return ClientSkin(Name, Own) ? std::optional(Own) : std::nullopt; }, TGraphics::SkinHole);
		PaintSingle(Out);
	}
	void SeeOnly(const ui::TPixels &Out) { OverOwn = Out; }
	void PaintSingle(ui::TPixels &Out) const
	{
		for (const auto &[Name, Its] : ForClient) {
			const ui::TArea Area = ClientArea(Name);
			for (int y = 0; y < Area.Height; ++y)
				for (int x = 0; x < Area.Width; ++x) {
					const std::uint32_t Color = Its.Colors[static_cast<std::size_t>(y * Its.Width + x)], Alpha = Color >> 24;
					const auto Whole = [&](int Shift) { return (std::min)((Color >> Shift & 255U) * 255U / Alpha, 255U) << Shift; };
					Out.Colors[static_cast<std::size_t>((Area.y + y) * Out.Width + Area.x + x)] = Alpha < 128 ? TGraphics::SkinHole : 0xFF000000U | Whole(16) | Whole(8) | Whole(0);
				}
		}
	}
	[[nodiscard]] bool PaintsForClient() const { return !ForClient.empty() || !Images.IsEmpty(); }
	std::vector<std::pair<std::string, std::string>> OwnImages()
	{
		std::vector<std::pair<std::string, std::string>> Result;
		const auto Write = [&Result](std::string_view Name, ui::TPixels &Its) {
			if (std::string Bytes = Its.Colors.empty() ? std::string() : WritePng(Its); !Bytes.empty()) Result.emplace_back(Name, std::move(Bytes));
		};
		ui::TPixels All;
		if (Try([&] { return ::Graphics().ReadPicture(1, All.Colors, All.Width, All.Height); })) {
			if (HasFiles1098(::ObjectTypes().LoadedVersion)) { // it fills only a part of the picture
				ui::TPixels Its;
				Its.Width = (std::min)(550, All.Width);
				Its.Height = (std::min)(440, All.Height);
				for (int y = 0; y < Its.Height; ++y) {
					const auto Row = All.Colors.begin() + static_cast<std::ptrdiff_t>(y) * All.Width;
					Its.Colors.insert(Its.Colors.end(), Row, Row + Its.Width);
				}
				All = std::move(Its);
			}
			Write(StartImage, All);
		}
		if (!ClientSkins(All, true)) return {};
		for (const TSkinImage &Its : SkinImages()) {
			std::vector<ui::TSkinParts> States(Its.Count());
			for (std::size_t State = 0; State < States.size(); ++State) {
				if (Its.IsClients) States[State].Areas[ui::TSkinParts::Middle] = ClientArea(Its.States.at(State));
				else (void)ClientSkin(Its.States.at(State), States[State]);
			}
			ui::TPixels Image = ComposeImage(All, States);
			Write(Its.File, Image);
		}
		return Result;
	}

	bool Sprite(int Number, std::span<std::uint32_t, 1024> Out) override
	{
		return Try([&] { return ::Graphics().ReadSprite(Number, Out); });
	}
	bool Item(int Id, int Count, ui::TThing &Out) override
	{
		return Try([&] { return ReadItem(Id, Count, Out); });
	}
	bool Outfit(const ui::TOutfit &Outfit, ui::TThing &Out) override
	{
		return Try([&] { return ReadOutfit(Outfit, Out); });
	}
	bool Creature(std::uint32_t Id, ui::TThing &Out) override
	{
		return Try([&] {
			const TCreature *const Its = ::Creatures().SeenCreature(Id);
			if (Its == nullptr) return false;
			const auto &Colors = Its->Colors;
			return Its->OutfitType == 0 ? ReadItem(Colors[0], 1, Out) : ReadOutfit({Its->OutfitType, Colors[0], Colors[1], Colors[2], Colors[3], Its->Addons}, Out);
		});
	}
	bool Minimap(const ui::TMinimapView &View, int Width, int Height, ui::TMinimapState &State, ui::TPixels &Out) override
	{
		return Try([&] { return DrawMinimap(View, Width, Height, State, Out); });
	}
	bool ChatLines(std::string_view Channel, ui::TChatState &State, std::vector<ui::TChatLine> &Out) override
	{
		return Try([&] { return ReadChatLines(Channel, State, Out); });
	}
	bool Png(std::string_view Bytes, ui::TPixels &Out) override
	{
		return Try([&] { return ReadPng(Bytes, Out); });
	}
	std::string ClipboardText() override
	{
		if (IsClipboardEmpty()) return {};
		char *const Text = GetClipboardText();
		if (Text == nullptr) return {};
		std::string Its = text::Cp1252ToUtf8(Text);
		for (volatile char *Letter = Text; *Letter != 0; ++Letter) *Letter = 0; // it may be a password, and the client's copy stays until the next one
		return Its;
	}
	void SetClipboardText(std::string_view Text) override { ::Interaction().CheckClipboardText(text::Utf8ToCp1252(Text)); }

private:
	static constexpr int MaxImageSize = 2048, MaxStartSize = 2560;

	std::string Add(const TSkinImage &Its, const TImageFile &File, ui::TPixels Pixels)
	{
		if (Its.IsClients) {
			const ui::TArea Area = ClientArea(Its.States.front());
			if (Area.Width == 0) return {}; // this version doesn't have it
			if (Pixels.Width != Area.Width || Pixels.Height != Area.Height) return std::format("it has {}x{} pixels, and must have {}x{}", Pixels.Width, Pixels.Height, Area.Width, Area.Height);
			ForClient.emplace_back(Its.States.front(), Pixels);
			if (!Its.States.front().starts_with("mark-")) return {}; // else it is in the windows, too
		}
		ui::TSkinParts Own;
		(void)ClientSkin(Its.States.front(), Own);
		return Images.Add(Its, File, std::move(Pixels), BorderOf(Own));
	}
	// Its own picture of frames and buttons, and what is below it.
	bool ClientSkins(ui::TPixels &Out, bool IsWithoutSkin)
	{
		return Try([&] {
			if (!::Graphics().ReadOwnPicture(PictureOfSkins, Out.Colors, Out.Width, Out.Height)) return false;
			if (!IsWithoutSkin && OverOwn.Width == Out.Width && OverOwn.Height == Out.Height)
				std::ranges::transform(Out.Colors, OverOwn.Colors, Out.Colors.begin(), [](std::uint32_t Its, std::uint32_t Over) { return Over == TGraphics::SkinHole ? 0U : Over >> 24 == 255 ? Over
																																															   : Its; });
			if (HasEventHelp(::Preferences().GetClientVersion())) return true;
			ui::TPixels Hints; // 8.60's tutorial hints: below the skins
			if (!::Graphics().ReadPicture(PictureOfHints, Hints.Colors, Hints.Width, Hints.Height)) return true;
			const int Width = (std::max)(Out.Width, Hints.Width);
			ui::TPixels Both;
			Both.Width = Width;
			Both.Height = Out.Height + Hints.Height;
			Both.Colors.resize(static_cast<std::size_t>(Width) * static_cast<std::size_t>(Both.Height));
			const auto Copy = [&](const ui::TPixels &From, int Top) {
				for (int y = 0; y < From.Height; ++y)
					std::copy_n(From.Colors.begin() + static_cast<std::ptrdiff_t>(y) * From.Width, From.Width, Both.Colors.begin() + static_cast<std::ptrdiff_t>(Top + y) * Width);
			};
			Copy(Out, 0);
			Copy(Hints, Out.Height);
			HintsTop = Out.Height;
			Out = std::move(Both);
			return true;
		});
	}
	bool ClientSkin(std::string_view Name, ui::TSkinParts &Out)
	{
		return Try([&] {
			using TParts = ui::TSkinParts;
			const auto Numbered = [Name](const auto &Skins) {
				std::size_t Number = 0; // from 1 on
				for (const char Digit : Name.substr(Name.find('-') + 1)) Number = Number * 10 + static_cast<std::size_t>(Digit - '0');
				return Alone(Skins.at(Number - 1));
			};
			if (const auto *const Single = std::ranges::find(SingleSkins, Name, &TSingleSkin::Name); Single != std::end(SingleSkins))
				Out = Alone(Single->Skin);
			else if (Name == "window")
				Out = SkinFrame(SKIN_DIALOG_CORNER_TOPLEFT, SKIN_DIALOG_EDGE_TOP, SKIN_DIALOG_CORNER_TOPRIGHT, SKIN_DIALOG_EDGE_LEFT, SKIN_DIALOG_BACKGROUND, SKIN_DIALOG_EDGE_RIGHT,
					SKIN_DIALOG_CORNER_BOTTOMLEFT, SKIN_DIALOG_EDGE_BOTTOM, SKIN_DIALOG_CORNER_BOTTOMRIGHT);
			else if (Name == "console")
				Out = SkinFrame(SKIN_CONSOLE_CORNER_TOPLEFT, SKIN_CONSOLE_EDGE_TOP, SKIN_CONSOLE_CORNER_TOPRIGHT, SKIN_CONSOLE_EDGE_LEFT, SKIN_CONSOLE_BACKGROUND, SKIN_CONSOLE_EDGE_RIGHT,
					SKIN_CONSOLE_CORNER_BOTTOMLEFT, SKIN_CONSOLE_EDGE_BOTTOM, SKIN_CONSOLE_CORNER_BOTTOMRIGHT);
			else if (Name == "console-text") // around its lines
				Out = SkinFrame(SKIN_CONSOLETEXT_CORNER_TOPLEFT, SKIN_CONSOLETEXT_EDGE_TOP, SKIN_CONSOLETEXT_CORNER_TOPRIGHT, SKIN_CONSOLETEXT_EDGE_LEFT, SKIN_NONE, SKIN_CONSOLETEXT_EDGE_RIGHT,
					SKIN_CONSOLETEXT_CORNER_BOTTOMLEFT, SKIN_CONSOLETEXT_EDGE_BOTTOM, SKIN_CONSOLETEXT_CORNER_BOTTOMRIGHT);
			else if (Name == "tabs-left-unread" || Name == "tabs-left-flashing" || Name == "tabs-right-unread" || Name == "tabs-right-flashing") { // before 8.60 they show nothing of it
				const bool IsLeft = Name.starts_with("tabs-left"), IsUnread = Name.ends_with("unread");
				if (!HasSkins860(::Preferences().GetClientVersion())) Out = Alone(IsLeft ? SKIN_TABS_LEFT_BUTTON_UP : SKIN_TABS_RIGHT_BUTTON_UP);
				else if (IsLeft) Out = Alone(IsUnread ? SKIN_TABS_LEFT_BUTTON_UNREAD : SKIN_TABS_LEFT_BUTTON_FLASHING);
				else Out = Alone(IsUnread ? SKIN_TABS_RIGHT_BUTTON_UNREAD : SKIN_TABS_RIGHT_BUTTON_FLASHING);
			} else if (Name == "panel")
				Out = SkinFrame(SKIN_PANEL_CORNER_TOPLEFT, SKIN_PANEL_EDGE_TOP, SKIN_PANEL_CORNER_TOPRIGHT, SKIN_PANEL_EDGE_LEFT, SKIN_PANEL_BACKGROUND, SKIN_PANEL_EDGE_RIGHT,
					SKIN_PANEL_CORNER_BOTTOMLEFT, SKIN_PANEL_EDGE_BOTTOM, SKIN_PANEL_CORNER_BOTTOMRIGHT);
			else if (Name == "background")
				Out = Alone(SKIN_BACKGROUND);
			else if (Name == "border") // around the free space of a column
				Out = SkinFrame(SKIN_BORDER_CORNER_TOPLEFT, SKIN_BORDER_EDGE_TOP, SKIN_BORDER_CORNER_TOPRIGHT, SKIN_BORDER_EDGE_LEFT, SKIN_NONE, SKIN_BORDER_EDGE_RIGHT, SKIN_BORDER_CORNER_BOTTOMLEFT,
					SKIN_BORDER_EDGE_BOTTOM, SKIN_BORDER_CORNER_BOTTOMRIGHT);
			else if (Name == "frame") // around a window
				Out = SkinFrame(SKIN_SUBWINDOW_CORNER_TOPLEFT, SKIN_SUBWINDOW_EDGE_TOP, SKIN_SUBWINDOW_CORNER_TOPRIGHT, SKIN_SUBWINDOW_EDGE_LEFT, SKIN_NONE, SKIN_SUBWINDOW_EDGE_RIGHT,
					SKIN_SUBWINDOW_CORNER_BOTTOMLEFT, SKIN_SUBWINDOW_EDGE_BOTTOM, SKIN_SUBWINDOW_CORNER_BOTTOMRIGHT);
			else if (Name == "splitter") // the lower edge of what is above it, and the upper one of what is below
				Out = SkinFrame(SKIN_NONE, SKIN_FRAME_EDGE_BOTTOM, SKIN_NONE, SKIN_NONE, SKIN_BACKGROUND, SKIN_NONE, SKIN_NONE, SKIN_FRAME_EDGE_TOP, SKIN_NONE);
			else if (Name == "line" || Name == "line-vertical") // two pixels between two parts of a window
				Out = Name == "line" ? SkinFrame(SKIN_NONE, SKIN_FRAME_EDGE_TOP, SKIN_NONE, SKIN_NONE, SKIN_NONE, SKIN_NONE, SKIN_NONE, SKIN_FRAME_EDGE_BOTTOM, SKIN_NONE)
									 : SkinFrame(SKIN_NONE, SKIN_NONE, SKIN_NONE, SKIN_FRAME_EDGE_LEFT, SKIN_NONE, SKIN_FRAME_EDGE_RIGHT, SKIN_NONE, SKIN_NONE, SKIN_NONE);
			else if (Name == "button" || Name == "button-down")
				Out = Cut(AreaOf(Name == "button" ? SKIN_BUTTON_UP : SKIN_BUTTON_DOWN), 3);
			else if (Name == "menu")
				Out = SkinFrame(SKIN_MENU_CORNER_TOPLEFT, SKIN_MENU_EDGE_TOP, SKIN_MENU_CORNER_TOPRIGHT, SKIN_MENU_EDGE_LEFT, SKIN_MENU_BACKGROUND, SKIN_MENU_EDGE_RIGHT,
					SKIN_MENU_CORNER_BOTTOMLEFT, SKIN_MENU_EDGE_BOTTOM, SKIN_MENU_CORNER_BOTTOMRIGHT);
			else if (Name == "check-frame")
				Out = SkinFrame(SKIN_NONE, SKIN_CHECKBOX_EDGE_TOP, SKIN_NONE, SKIN_CHECKBOX_EDGE_LEFT, SKIN_NONE, SKIN_CHECKBOX_EDGE_RIGHT, SKIN_NONE, SKIN_CHECKBOX_EDGE_BOTTOM, SKIN_NONE);
			else if (Name == "progress" || Name == "progress-filled")
				Out = Name == "progress" ? SkinFrame(SKIN_NONE, SKIN_NONE, SKIN_NONE, SKIN_PROGRESS_LEFT, SKIN_PROGRESS_MIDDLE, SKIN_PROGRESS_RIGHT, SKIN_NONE, SKIN_NONE, SKIN_NONE)
										 : SkinFrame(SKIN_NONE, SKIN_NONE, SKIN_NONE, SKIN_PROGRESS_FILLED_LEFT, SKIN_PROGRESS_FILLED_MIDDLE, SKIN_PROGRESS_FILLED_RIGHT, SKIN_NONE, SKIN_NONE, SKIN_NONE);
			else if (Name.starts_with("hint-picture-")) { // only where Skins has them
				int Number = 0;
				for (const char Digit : Name.substr(13)) Number = Number * 10 + (Digit - '0');
				const TRect Part = TutorialHintImage(Number);
				if (!HasEventHelp(::Preferences().GetClientVersion())) Out.Areas[TParts::Middle] = {Part.x, Part.y + HintsTop, Part.width, Part.height};
			} else if (Name.starts_with("mark-")) { // its type, from 0 on
				int Type = 0;
				for (const char Digit : Name.substr(5)) Type = Type * 10 + (Digit - '0');
				Out = Alone(MarkSkin(Type, HasSkins860(::Preferences().GetClientVersion())));
			} else if (Name == "small-button" || Name == "small-button-down")
				Out = Alone(Name == "small-button" ? SKIN_SMALL_BUTTON_UP : SKIN_SMALL_BUTTON_DOWN);
			else if (Name.starts_with("skull-"))
				Out = Numbered(Skulls);
			else if (Name.starts_with("shield-"))
				Out = Numbered(Shields);
			else if (Name.starts_with("emblem-"))
				Out = Numbered(Emblems);
			else if (Name.starts_with("vip-"))
				Out = Numbered(VipIcons);
			else if (Name == "field" || Name == "field-shut" || Name == "list") {
				Out = SkinFrame(SKIN_NONE, SKIN_FRAME_EDGE_TOP, SKIN_NONE, SKIN_FRAME_EDGE_LEFT, SKIN_NONE, SKIN_FRAME_EDGE_RIGHT, SKIN_NONE, SKIN_FRAME_EDGE_BOTTOM, SKIN_NONE);
				Out.Fill = Name == "field" ? 0xFF363636U : Name == "list" ? 0xFF404040U
																		  : 0xFF474747U;
			} else if (Name == "check-on" || Name == "check-off")
				Out = Alone(Name == "check-on" ? SKIN_CHECKBOX_CHECKED : SKIN_CHECKBOX_UNCHECKED);
			else if (Name == "icon-skills")
				Out = Alone(SKIN_SKILLS_ICON);
			else if (Name == "icon-battle")
				Out = Alone(SKIN_BATTLE_ICON);
			else if (Name == "icon-vip")
				Out = Alone(SKIN_VIP_ICON);
			else if (Name == "icon-trade")
				Out = Alone(SKIN_TRADE_ICON);
			else if (Name == "icon-mod")
				Out.Areas[TParts::Middle] = Inside(AreaOf(SKIN_HELP_BUTTON_UP), ::SkinProperties().SubWindow.Icon); // its "?" without the button's frame
			else if (Name == "scroll-up" || Name == "scroll-down")
				Out = Alone(Name == "scroll-up" ? SKIN_SCROLL_UP_BUTTON_UP : SKIN_SCROLL_DOWN_BUTTON_UP);
			else if (Name == "scroll-up-down" || Name == "scroll-down-down")
				Out = Alone(Name == "scroll-up-down" ? SKIN_SCROLL_UP_BUTTON_DOWN : SKIN_SCROLL_DOWN_BUTTON_DOWN);
			else if (Name == "scroll-back")
				Out = Alone(SKIN_SCROLLBAR_TRACK);
			else if (Name == "scroll-left" || Name == "scroll-right")
				Out = Alone(Name == "scroll-left" ? SKIN_SCROLL_LEFT_BUTTON_UP : SKIN_SCROLL_RIGHT_BUTTON_UP);
			else if (Name == "scroll-left-down" || Name == "scroll-right-down")
				Out = Alone(Name == "scroll-left-down" ? SKIN_SCROLL_LEFT_BUTTON_DOWN : SKIN_SCROLL_RIGHT_BUTTON_DOWN);
			else if (Name == "scroll-back-wide")
				Out = Alone(SKIN_HSCROLLBAR_TRACK);
			else if (Name == "scroll-bar-wide")
				Out = SkinFrame(SKIN_NONE, SKIN_NONE, SKIN_NONE, SKIN_HSCROLLBAR_SLIDER_LEFT, SKIN_HSCROLLBAR_SLIDER_MIDDLE, SKIN_HSCROLLBAR_SLIDER_RIGHT, SKIN_NONE, SKIN_NONE, SKIN_NONE);
			else if (Name == "scroll-bar") {
				Out.Areas[TParts::Top] = AreaOf(SKIN_SCROLLBAR_SLIDER_TOP);
				Out.Areas[TParts::Middle] = AreaOf(SKIN_SCROLLBAR_SLIDER_MIDDLE);
				Out.Areas[TParts::Bottom] = AreaOf(SKIN_SCROLLBAR_SLIDER_BOTTOM);
			} else
				return false;
			return true;
		});
	}

	static constexpr std::array<int, ui::PageFonts> FontNumbers{FONT_SMOOTH, FONT_SHARP, FONT_BORDERED, FONT_SMALL}; // in TPageFont's order

	int HintsTop = 0; // in what ClientSkins gave
	TImageSet Images;
	std::vector<std::pair<std::string_view, ui::TPixels>> ForClient; // each as large as its place
	ui::TPixels OverOwn;                                             // the skin's over the client's picture, as the pages see it
	std::array<std::optional<ui::TLetters>, ui::PageFonts> Fonts;    // of a skin
	unsigned Changes = 0;
};

std::string PageText(char Letter) { return text::Cp1252ToUtf8({&Letter, 1}); }

std::string ClientText(std::string_view Utf8)
{
	std::string Text = text::Utf8ToCp1252(Utf8);
	std::ranges::replace_if(Text, [](char Letter) { const auto Code = static_cast<unsigned char>(Letter); return Code < 0x20 || Code == 0x7F; }, ' ');
	return Text;
}

// ---- The windows ----

class TClientWindows final : public IClientWindows, private IModFrameOwner, private IModPartOwner {
public:
	TClientWindows(IModGame &ItsGame, std::filesystem::path ItsData) : Game(ItsGame), Data(std::move(ItsData)) {}

	std::expected<std::optional<int>, std::string> Open(TWindowRequest Request, bool Force) override
	{
		try {
			return OpenWindow(Request, Force);
		} catch (const std::exception &Error) {
			return std::unexpected(std::string(Error.what()));
		} catch (...) {
			return std::unexpected("the client can't show it");
		}
	}

	std::optional<int> OpenMenu(std::vector<std::string> Entries) override
	{
		if (IsOver || ::GUI().MainWindow == nullptr || HasDialog()) return std::nullopt;
		try {
			for (std::string &Entry : Entries) Entry = ClientText(Entry);
			AskForModMenu(LastNumber + 1, std::move(Entries));
			return ++LastNumber;
		} catch (...) {
			return std::nullopt; // no memory
		}
	}

	void Close(int Number) override
	{
		CloseModMenu(Number);
		if (const auto Window = Find(Number); Window != Windows.end()) Remove(Window);
	}

	void CloseAll(std::string_view ModId) noexcept override
	{
		NotePlaces();
		for (auto Window = Windows.begin(); Window != Windows.end();) {
			const auto Next = std::next(Window);
			if (Window->ModId == ModId) Remove(Window);
			Window = Next;
		}
		if (const auto Its = Mods.find(ModId); Its != Mods.end()) {
			SavePlaces(Its->second);
			Mods.erase(Its);
		}
	}

	std::vector<std::string> Restyle(std::string_view ModId) override
	{
		std::vector<std::string> Problems;
		try {
			for (TWindow &Window : Windows) {
				if (Window.ModId != ModId || !Window.IsOpen) continue;
				for (std::string &Message : Window.Page->Restyle())
					if (std::ranges::find(Problems, Message) == Problems.end()) Problems.push_back(std::move(Message));
			}
		} catch (...) {
			// No memory: they come with the next change.
		}
		return Problems;
	}

	std::vector<TWindowEvent> TakeEvents() override
	{
		std::vector<TWindowEvent> Events;
		try {
			for (auto Window = Windows.begin(); Window != Windows.end();) {
				const auto Next = std::next(Window);
				TakeEventsOf(*Window, Events);
				if (!Window->IsOpen) Remove(Window);
				Window = Next;
			}
			Events.reserve(Events.size() + 1);
			if (const std::optional<TModMenuEnd> End = TakeModMenuEnd()) Events.push_back({End->Menu, TWindowEvent::TKind::Menu, {}, {}, End->Choice});
			if (const double Now = Game.Milliseconds(); Now >= NextSave) {
				NextSave = Now + SavePlacesMs;
				NotePlaces();
				for (auto &[Id, Mod] : Mods) SavePlaces(Mod);
			}
		} catch (...) {
			// No memory: what is left comes with the next pass.
		}
		return Events;
	}

	std::map<std::string, double> TakeSpentMs() override
	{
		try {
			for (TWindow &Window : Windows) SpentMs[Window.ModId] += Window.Page->TakeSpentMs();
		} catch (...) {
			return {};
		}
		return std::exchange(SpentMs, {});
	}

	std::expected<std::unique_ptr<ui::IScreen>, std::string> MakeScreen() override
	{
		if (IsOver || !ui::StartPages(Pictures)) return std::unexpected("the client can't show windows of modules");
		return ui::MakeScreen(NoParts());
	}

	std::string SetBaseStyle(std::string_view Text) override
	{
		if (IsOver || !ui::StartPages(Pictures)) return "the client can't show windows of modules";
		return ui::SetBaseStyle(Text);
	}
	std::string SetSkinStyle(std::string_view Text) override
	{
		if (IsOver || !ui::StartPages(Pictures)) return "the client can't show windows of modules";
		return ui::SetSkinStyle(Text);
	}
	std::string SetSkinPicture(std::string_view Png) override
	{
		if (IsOver) return {};
		ui::TPixels Its, Own;
		if (!Png.empty() && !ReadPng(Png, Its)) return "it can't be read";
		(void)::Graphics().ReadOwnPicture(PictureOfSkins, Own.Colors, Own.Width, Own.Height);
		if (!Png.empty() && (Its.Width != Own.Width || Its.Height != Own.Height)) return std::format("it has {}x{} pixels, and the client's picture {}x{}", Its.Width, Its.Height, Own.Width, Own.Height);
		SkinPicture = std::move(Its);
		Repaint();
		return {};
	}
	std::vector<std::string> SetSkinImages(const std::vector<TImageFile> &Files) override
	{
		if (IsOver) return {};
		std::vector<std::string> Problems = Pictures.SetImages(Files);
		Repaint();
		return Problems;
	}
	// None without the game's files.
	std::vector<std::pair<std::string, std::string>> OwnImages() override { return IsOver || !::ObjectTypes().HasFiles() ? std::vector<std::pair<std::string, std::string>>() : Pictures.OwnImages(); }

	void End() noexcept override
	{
		IsOver = true;
		while (!Windows.empty()) Remove(Windows.begin());
		ui::EndPages();
	}

	void Abandon() noexcept override
	{
		IsOver = true;
		static_cast<void>(Left.release()); // NOLINT(bugprone-unused-return-value): all of it is left
	}

private:
	// What the skin has for the client's picture 4: a whole picture, and over it the images that the client draws itself.
	void Repaint()
	{
		ui::TPixels Its = SkinPicture;
		Pictures.SeeOnly(Its);
		if (Pictures.PaintsForClient()) {
			if (Its.Colors.empty() && ::Graphics().ReadOwnPicture(PictureOfSkins, Its.Colors, Its.Width, Its.Height)) std::ranges::fill(Its.Colors, 0U);
			Pictures.PaintForClient(Its);
		}
		(void)::Graphics().SetSkinPicture(PictureOfSkins, std::move(Its.Colors), Its.Width, Its.Height);
	}

	struct TWindow {
		int Number = 0;
		std::string ModId, ModName, Name;
		std::unique_ptr<ui::IPage> Page;
		std::unique_ptr<TPageBody> Body;
		TWindowRequest::TKind Kind = TWindowRequest::TKind::Window;
		bool IsOpen = false;            // a dialog also while it waits for its turn
		TSubWindow *Frame = nullptr;    // of an open window
		TWindowPlace Place;             // of a window: as the modules say it
		TModOverlay *Overlay = nullptr; // an open one
		bool ClosedByPlayer = false;
		bool HasFailed = false;
	};
	struct TMod {
		std::string Name;
		TWindowPlaces Places;
		std::string Problem;               // of the file, that was told
		std::set<std::string> WithoutRoom; // that were told about
	};
	using TWindows = std::list<TWindow>;

	IModGame &Game;
	std::filesystem::path Data;
	TClientPictures Pictures;
	ui::TPixels SkinPicture;
	std::unique_ptr<TWindows> Left = std::make_unique<TWindows>();
	TWindows &Windows = *Left;
	std::map<std::string, TMod, std::less<>> Mods;
	std::map<std::string, double> SpentMs;
	int LastNumber = 0;
	double NextSave = 0;
	bool IsOver = false;

	TWindows::iterator Find(int Number) { return std::ranges::find(Windows, Number, &TWindow::Number); }

	void Tell(const std::string &ModName, std::string_view Text, bool IsError) { Game.Print(std::format("[{}] {}", ModName, Text), IsError); }

	TMod &ModOf(const TWindowRequest &Request)
	{
		if (const auto Its = Mods.find(Request.ModId); Its != Mods.end()) return Its->second;
		TMod &Mod = Mods.emplace(Request.ModId, TMod{Request.ModName, {Data, Request.ModId}, {}, {}}).first->second;
		TellProblem(Mod, Mod.Places.Read());
		return Mod;
	}

	void TellProblem(TMod &Mod, std::string Problem)
	{
		if (Problem == Mod.Problem) return;
		Mod.Problem = std::move(Problem);
		if (!Mod.Problem.empty()) Tell(Mod.Name, Mod.Problem, true);
	}

	void SavePlaces(TMod &Mod) noexcept
	{
		if (!Mod.Places.IsChanged()) return;
		try {
			TellProblem(Mod, Mod.Places.Save());
		} catch (...) {
			// No memory. They are still there for the next time.
		}
	}

	void NotePlaces() noexcept
	{
		for (const TWindow &Window : Windows) {
			const auto Mod = Mods.find(Window.ModId);
			if (Window.Frame == nullptr || Mod == Mods.end()) continue;
			try {
				Mod->second.Places.Set(Window.Name, Window.Place);
			} catch (...) {
				// No memory. It is as it was before.
			}
		}
	}

	static TPartPlace PartPlaceOf(const TWindowPlace &Its)
	{
		TPartPlace Place;
		if (Its.Height > 0) Place.Height = Its.Height;
		if (Its.Width > 0) Place.Width = Its.Width;
		Place.IsMinimized = Its.Minimized;
		Place.IsFloating = Its.Floats;
		if (Its.Floats) {
			Place.x = Its.x;
			Place.y = Its.y;
		}
		return Place;
	}

	std::expected<std::optional<int>, std::string> OpenWindow(TWindowRequest &Request, bool Force)
	{
		if (IsOver || ::GUI().MainWindow == nullptr || ::GUI().MainWindow->Screen == nullptr) return std::nullopt;
		using TKind = TWindowRequest::TKind;
		const bool HasPlace = Request.Kind == TKind::Window;
		if (Request.Kind == TKind::Dialog && HasDialog()) return std::nullopt;
		if (Request.Kind == TKind::Overlay && ::GUI().MainWindow->MapFrame == nullptr) return std::nullopt;
		const TWindowPlace Place = HasPlace ? ModOf(Request).Places.Find(Request.Name).value_or(FirstPlace(Request)) : TWindowPlace();
		if (!Place.Open && !Force) return std::nullopt;
		if (!ui::StartPages(Pictures)) return std::unexpected("the client can't show windows of mods");
		auto Page = ui::LoadPage(Request.Source, Request.ModName);
		if (!Page) return std::unexpected(std::move(Page.error()));
		static_cast<void>((*Page)->TakeSpentMs()); // the host has counted it, as a call of the mod

		TWindow &Window = Windows.emplace_back();
		const auto Its = std::prev(Windows.end());
		try {
			Window.Number = ++LastNumber;
			Window.ModId = Request.ModId;
			Window.ModName = Request.ModName;
			Window.Name = Request.Name;
			Window.Page = std::move(*Page);
			Window.Body = std::make_unique<TPageBody>(*Window.Page, PageText);
			Window.Kind = Request.Kind;
			if (Request.Kind == TKind::Dialog) {
				Ask(Window, Request);
				return Window.Number;
			}
			if (Request.Kind == TKind::Overlay) {
				Window.Overlay = new TModOverlay(*Window.Body, *this, Window.Number); // NOLINT(cppcoreguidelines-owning-memory): the map's
				Window.IsOpen = true;
				::GUI().MainWindow->MapFrame->MapWindow->Overlays->AddOverlay(Window.Overlay);
				return Window.Number;
			}
			TMod &Mod = ModOf(Request);
			if (!Show(Window, Request, Place, Force)) {
				if (Mod.WithoutRoom.insert(Request.Name).second)
					Tell(Request.ModName, std::format("{}: no room in the side bar.{}", Window.Page->Title(), Request.ModId.starts_with('@') ? "" : " Options, Mods, \"Show windows\" opens it."), false);
				Remove(Its);
				return std::nullopt;
			}
			Mod.WithoutRoom.erase(Request.Name);
			Mod.Places.Set(Request.Name, Window.Place);
		} catch (...) {
			Remove(Its);
			throw;
		}
		return Window.Number;
	}

	// Another menu or dialog is open. A box of the client's that is open or on its way comes first or after it; two of the mods'
	// would fight for the place.
	[[nodiscard]] bool HasDialog() const
	{
		return ::GUI().ModalWindow != nullptr || HasModMenu() || ::Interaction().PeekMessageType() == MESSAGE_CREATURE_MENU || std::ranges::any_of(Windows, [](const TWindow &Window) { return Window.Kind == TWindowRequest::TKind::Dialog && Window.IsOpen; });
	}

	void Ask(TWindow &Window, const TWindowRequest &Request)
	{
		const int Width = Request.Width > 0 ? Request.Width : DialogWidth;
		int PageHeight = Request.Height;
		if (PageHeight <= 0) {
			Window.Page->SetSize(Width, MaxContentHeight);
			PageHeight = Window.Page->ContentHeight();
		}
		AskForModDialog({*Window.Body, *this, Window.Number, ClientText(Window.Page->Title()), ClientText(Window.ModName), Width, PageHeight, Window.ModId.starts_with('@')});
		Window.IsOpen = true;
	}

	TWindowPlace FirstPlace(const TWindowRequest &Request) const
	{
		TWindowPlace Place;
		Place.Floats = Request.Floats;
		Place.Width = Request.Width;
		Place.x = Place.y = 40 + 20 * static_cast<int>(Windows.size() % 10); // not each on the one before
		return Place;
	}

	// Without a wanted height as high as the content, which depends on the width.
	static int PageHeightOf(TWindow &Window, int FrameWidth, int Wanted)
	{
		if (Wanted <= 0) {
			const TRect &Body = ::SkinProperties().SubWindow.Body;
			Window.Page->SetSize(FrameWidth + Body.width - Body.x, MaxContentHeight);
			Wanted = (std::min)(Window.Page->ContentHeight(), MaxContentHeight);
		}
		return (std::max)(Wanted, MinModWindowHeight);
	}

	// Opens the window's part. Without Force only where nothing else must shrink.
	bool Show(TWindow &Window, const TWindowRequest &Request, const TWindowPlace &Place, bool Force)
	{
		const int Wanted = Place.Height > 0 ? Place.Height : Request.Height;
		const int SideBar = ::SkinProperties().SideBarWidth;
		int PageHeight = PageHeightOf(Window, Place.Floats && Place.Width > 0 ? Place.Width : SideBar, Wanted);
		if (const int Room = FreePartRoom() - TSubWindow::GetFrameHeight(); !Place.Floats && !Force && Room < PageHeight) {
			if (Room < MinModWindowHeight) return false;
			PageHeight = Room;
		}
		Window.Place = Place;
		Window.Place.Open = true;
		Window.Place.Height = PageHeight;
		if (Window.Place.Width <= 0) Window.Place.Width = SideBar;
		if (Force) Window.Place.Minimized = false;
		const std::string &Title = Window.Page->Title();
		Window.Frame = CreateModWindow({*Window.Body, *this, Window.Number, PageHeight});
		Window.IsOpen = true;
		OpenModPart({Window.Number, this, std::format("mod-{}/{}", Window.ModId, Window.Name), Title, std::format("{} - a window of the mod {}", Title, Window.ModName), Force, PartPlaceOf(Window.Place)}, Window.Frame);
		return true;
	}

	void TakeEventsOf(TWindow &Window, std::vector<TWindowEvent> &Events)
	{
		for (const std::string &Message : Window.Page->TakeMessages()) Tell(Window.ModName, Message, true);
		if (Window.HasFailed) return;
		for (ui::TPageAction &Action : Window.Page->TakeActions()) Events.push_back({Window.Number, TWindowEvent::TKind::Action, std::move(Action), {}});
		if (!Window.Body->GetProblem().empty()) {
			Events.push_back({Window.Number, TWindowEvent::TKind::Failed, {}, Window.Body->GetProblem()});
			Window.HasFailed = true;
		} else if (!Window.IsOpen) {
			Events.push_back({Window.Number, TWindowEvent::TKind::Closed, {}, {}});
			const auto Mod = Mods.find(Window.ModId);
			if (Mod == Mods.end() || !Window.ClosedByPlayer) return;
			Window.Place.Open = false;
			Mod->second.Places.Set(Window.Name, Window.Place);
		}
	}

	// The page goes last: its frame draws it.
	void Remove(TWindows::iterator Window) noexcept
	{
		Window->IsOpen = false;
		if (TSubWindow *Frame = std::exchange(Window->Frame, nullptr)) CloseModWindow(Frame);
		if (TModOverlay *Overlay = std::exchange(Window->Overlay, nullptr)) CloseModOverlay(Overlay);
		if (Window->Kind == TWindowRequest::TKind::Dialog) CloseModDialog(Window->Number);
		Window->Body.reset();
		try {
			if (Window->Page) SpentMs[Window->ModId] += Window->Page->TakeSpentMs();
		} catch (...) {
			// It isn't counted.
		}
		Windows.erase(Window);
	}

	// IModPartOwner
	TPartPlace RememberPart(int Number, const TPartPlace &Place) override
	{
		const auto Window = Find(Number);
		if (Window == Windows.end()) return {};
		TWindowPlace &Its = Window->Place;
		Its.Height = Place.Height.value_or(Its.Height);
		Its.Width = Place.Width.value_or(Its.Width);
		Its.x = Place.x.value_or(Its.x);
		Its.y = Place.y.value_or(Its.y);
		Its.Minimized = Place.IsMinimized.value_or(Its.Minimized);
		Its.Floats = Place.IsFloating.value_or(Its.Floats);
		return PartPlaceOf(Its);
	}

	// IModFrameOwner
	void FrameClosed(int Number, bool ByPlayer) noexcept override
	{
		const auto Window = Find(Number);
		if (Window == Windows.end() || !Window->IsOpen) return; // it is removed
		Window->ClosedByPlayer = ByPlayer;
		if (!ByPlayer) NotePlaces();
		Window->IsOpen = false;
		Window->Frame = nullptr;
		Window->Overlay = nullptr;
	}
};

} // namespace

const TStartImage &SkinStart() { return StartPicture; }

std::unique_ptr<IClientWindows> MakeClientWindows(IModGame &Game, std::filesystem::path Data)
{
	return std::make_unique<TClientWindows>(Game, std::move(Data));
}

std::string_view SkinName(int Skin)
{
	const auto *const Its = std::ranges::find(SingleSkins, Skin, &TSingleSkin::Skin);
	return Its == std::end(SingleSkins) ? std::string_view() : Its->Name;
}

} // namespace patella::mods

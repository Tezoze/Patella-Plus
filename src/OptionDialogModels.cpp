// OptionDialogModels.cpp (Patella-Plus, not in the original): what the options dialogs and the hotkeys ask (DialogModels.h). An option
// is a line of a list with its kind and its value: a new one shows without a change to the module. One that a developer forced
// (BuildConfig.h) isn't in it.

#include "DialogModels.h"

#include "BuildConfig.h"
#include "BuildTexts.h"
#include "ClientVersion.h"
#include "Events.h"
#include "GUI.h"
#include "Objects.h"
#include "Preferences.h"
#include "Status.h"
#include "Surface.h"
#include "Talk.h"
#include "mods/Mods.h"
#include "vulkan/DeviceChoice.h"
#include "vulkan/DeviceSettings.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace patella {

namespace {

using namespace model;
using TOpenURL = void (*)(const char *URL);

int VersionNow() { return Preferences().GetClientVersion(); }

// ---- One option ----

struct TSwitch {
	const char *Id, *Label;
	bool IsForced;
	std::function<bool(const TPreferences &)> Get;
	std::function<void(TPreferences &, bool)> Set;
	bool IsUsable = true;
};

// The bar with the picture for each second: 201 is no limit.
constexpr int LeastFramerate = 10, NoFramerate = 201;
constexpr int MostAmbient = 128;

TJson SliderOf(const char *Id, const char *Label, int Least, int Most, int Now, const char *Unit)
{
	return {TTable{{"id", Text(Id)}, {"kind", Text("slider")}, {"text", Text(Label)}, {"least", Number(Least)}, {"most", Number(Most)}, {"now", Number(Now)}, {"unit", Text(Unit)}, {"tooltip", Text("")}, {"isUsable", Flag(true)}}};
}

TJson ChoiceOf(const char *Id, const std::string &Label, int Now, TList Choices)
{
	return {TTable{{"id", Text(Id)}, {"kind", Text("choice")}, {"text", Text(Label)}, {"now", Number(Now)}, {"choices", {std::move(Choices)}}, {"tooltip", Text("")}, {"isUsable", Flag(true)}}};
}

// What all of them have: Ok sets what the module gives, Help opens the page about them, and Cancel changes nothing.
class TOptionsModel : public TDialogModel {
public:
	TOptionsModel(std::string_view ItsKind, const char *ItsTitle, TOpenURL ItsOpenURL, const char *ItsHelp, std::vector<TSwitch> ItsSwitches)
		: TDialogModel(ItsKind), Title(ItsTitle), OpenURL(ItsOpenURL), Help(ItsHelp), Switches(std::move(ItsSwitches))
	{
		std::erase_if(Switches, [](const TSwitch &Its) { return Its.IsForced; });
	}
	TJson Values() override
	{
		TList Options;
		AddBefore(Options);
		for (const TSwitch &Its : Switches) {
			Options.push_back({TTable{{"id", Text(Its.Id)}, {"kind", Text("switch")}, {"text", Text(Its.Label)}, {"tooltip", Text("")}, {"now", Flag(Its.Get(Preferences()))}, {"isUsable", Flag(Its.IsUsable)}}});
		}
		AddAfter(Options);
		return {TTable{{"title", Text(Title)}, {"options", {std::move(Options)}}}};
	}
	std::string Answer(std::string_view Button, const TJson &Its) override
	{
		if (Button == "help") {
			OpenURL(Help);
			return {};
		}
		if (Button == "ok") {
			for (const TSwitch &One : Switches)
				if (One.IsUsable && HasFlag(Its, One.Id)) One.Set(Preferences(), FlagOf(Its, One.Id));
			Done(Its);
		} else {
			Left();
		}
		Close();
		return {};
	}
	void Cancel() override
	{
		Left();
		Close();
	}

protected:
	virtual void AddBefore([[maybe_unused]] TList &To) {}
	virtual void AddAfter([[maybe_unused]] TList &To) {}
	virtual void Done([[maybe_unused]] const TJson &Its) {}
	virtual void Left() {}

private:
	const char *Title;
	TOpenURL OpenURL;
	const char *Help;
	std::vector<TSwitch> Switches;
};

// ---- The page of pages ----

// Closing saves the options. Each button opens its dialog, and this one again after it.
class TPagesModel final : public TDialogModel {
public:
	TPagesModel() : TDialogModel("options")
	{
		Pages = {{"general", "General", "Change general\ngame options", MESSAGE_GENERAL_OPTIONS_DIALOG},
			{"graphics", "Graphics", "Change graphics and\nperformance settings", MESSAGE_GRAPHICS_OPTIONS_DIALOG},
			{"console", "Console", "Customise the console", MESSAGE_CONSOLE_OPTIONS_DIALOG}};
		if (!UsesInterface800(VersionNow())) Pages.push_back({"network", "Network", "Change network settings", MESSAGE_NETWORK_OPTIONS_DIALOG});
		Pages.push_back({"hotkeys", "Hotkeys", "Edit your hotkey texts", MESSAGE_HOTKEY_DIALOG});
		const bool HasMods = Preferences().GetModsAllowed();
		if (HasMods || Preferences().GetModulesInFolder()) Pages.push_back({"mods", HasMods ? "Mods" : "Modules", HasMods ? "Turn mods on and off" : "Turn modules on and off", MESSAGE_MODS_DIALOG});
		if (Preferences().GetSkinsAllowed()) Pages.push_back({"skins", "Skins", "Change how the client\nlooks", MESSAGE_SKINS_DIALOG});
		Pages.push_back({"motd", "Motd", "Show the most recent\nMessage of the Day", MESSAGE_MESSAGE_OF_THE_DAY});
	}
	TJson Values() override
	{
		TList All;
		for (const TPage &Its : Pages) All.push_back({TTable{{"id", Text(Its.Id)}, {"button", Text(Its.Button)}, {"text", Text(Its.About)}, {"isApart", Flag(Its.Message == MESSAGE_MESSAGE_OF_THE_DAY)}}});
		return {TTable{{"title", Text("Options")}, {"pages", {std::move(All)}}}};
	}
	std::string Answer(std::string_view Button, [[maybe_unused]] const TJson &Its) override
	{
		for (const TPage &One : Pages) {
			if (Button != One.Id) continue;
			Interaction().AddMessage(One.Message, 0, 0);
			Interaction().AddMessage(MESSAGE_OPTIONS_DIALOG, 0, 0);
			Close();
			return {};
		}
		Cancel();
		return {};
	}
	void Cancel() override
	{
		Preferences().SavePreferences(Talk());
		Close();
	}

private:
	struct TPage {
		const char *Id, *Button, *About;
		int Message;
	};
	std::vector<TPage> Pages;
};

// ---- Graphics ----

bool IsFullscreen() { return Preferences().GetViewMode() == 2; }

class TGraphicsModel final : public TDialogModel {
public:
	TGraphicsModel(TOpenURL ItsOpenURL, void (*ItsSetDisplayMode)(int Mode), TWindow *ItsParent) : TDialogModel("options-graphics"), OpenURL(ItsOpenURL), SetDisplayMode(ItsSetDisplayMode), Parent(ItsParent)
	{
		TFullscreenMode *List = nullptr;
		const int Count = GraphicsEngine().GetSurface()->GetFullscreenModes(&List);
		const std::unique_ptr<TFullscreenMode[]> Owner(List); // NOLINT(modernize-avoid-c-arrays): new[]'s
		for (int Index = 0; Index < Count; ++Index) Modes.push_back(List[Index]);
	}
	// The mode is the one that is set, or else the first.
	TJson Values() override
	{
		const TFullscreenMode *const Now = Preferences().GetFullscreenMode();
		TList Names;
		int Chosen = Modes.empty() ? 0 : 1;
		for (const TFullscreenMode &Its : Modes) {
			Names.push_back({TTable{{"text", Text(std::format("{}*{}, {} Bits{}", Its.Width, Its.Height, Its.Depth, Its.Frequency != 0 ? std::format(", {} Hz", Its.Frequency) : ""))}}});
			if (Now->Width == Its.Width && Now->Height == Its.Height && Now->Depth == Its.Depth) Chosen = static_cast<int>(Names.size());
		}
		return {TTable{{"title", Text("Graphics Options")},
			{"options", {TList{{TTable{{"id", Text("fullscreen")}, {"kind", Text("switch")}, {"text", Text("Fullscreen")}, {"tooltip", Text("")}, {"now", Flag(IsFullscreen())}, {"isUsable", Flag(true)}}}, ChoiceOf("mode", "Available resolutions:", Chosen, std::move(Names))}}}}};
	}
	std::string Answer(std::string_view Button, const TJson &Its) override
	{
		if (Button == "help") {
			OpenURL(buildconfig::LinkGraphicsHelp);
			return {};
		}
		if (Button == "advanced") {
			Interaction().AddMessageFirst(MESSAGE_GRAPHICS_OPTIONS_DIALOG, 0, 0);
			Interaction().AddMessageFirst(MESSAGE_ADVANCED_GRAPHICS_DIALOG, reinterpret_cast<std::intptr_t>(Parent), 0);
		} else if (Button == "ok") {
			const int Mode = NumberOf(Its, "mode", 0);
			const bool HasMode = Mode >= 1 && std::cmp_less_equal(Mode, Modes.size()), IsWanted = FlagOf(Its, "fullscreen");
			if (HasMode) Preferences().SetFullscreenMode(&Modes[static_cast<std::size_t>(Mode) - 1]);
			const bool IsOther = IsFullscreen() != IsWanted && (!IsWanted || HasMode);
			Later([IsOther, IsWanted, Sets = SetDisplayMode] {
				if (IsOther) Sets(IsWanted ? 2 : 1);
				if (IsWanted) GUI().Resize(0, 0);
			});
		}
		Close();
		return {};
	}

private:
	TOpenURL OpenURL;
	void (*SetDisplayMode)(int Mode);
	TWindow *Parent;
	std::vector<TFullscreenMode> Modes;
};

// The device is changed at once, as is the limit of the pictures while its bar moves; Cancel sets that one back.
class TAdvancedModel final : public TOptionsModel {
public:
	TAdvancedModel(TOpenURL ItsOpenURL, TComponent *ItsReceiver) : TOptionsModel("options-graphics-advanced", "Advanced Graphics Options", ItsOpenURL, buildconfig::LinkGraphicsHelp, SwitchesNow()), Receiver(ItsReceiver) { State = StateNow(); }
	TJson Values() override
	{
		TJson Its = TOptionsModel::Values();
		if (auto *const Table = std::get_if<TTable>(&Its.Value)) Table->insert_or_assign("rate", Text(State.Rate));
		return Its;
	}
	std::string Answer(std::string_view Button, const TJson &Its) override
	{
		constexpr std::pair<std::string_view, int> Devices[] = {{"device-1", EVENT_DEVICE_AUTOMATIC}, {"device-2", EVENT_DEVICE_GPU}, {"device-3", EVENT_DEVICE_CPU}};
		for (std::size_t Index = 0; Index < std::size(Devices); ++Index) {
			if (Button != Devices[Index].first) continue;
			if (IsDeviceUsable(Index)) Later([To = Receiver, Event = Devices[Index].second] { To->HandleEvent(Event); });
			return {};
		}
		return TOptionsModel::Answer(Button, Its);
	}
	void Note(const TJson &Its) override
	{
		if (const int Limit = NumberOf(Its, "framerate", 0); In(Limit, LeastFramerate, NoFramerate)) GraphicsEngine().GetSurface()->SetFramerateLimit(Limit);
	}
	void Tick() override
	{
		if (TState Now = StateNow(); Now != State) {
			State = std::move(Now);
			++Version;
		}
	}

protected:
	void AddBefore(TList &To) override
	{
		constexpr const char *Names[] = {"Automatic", "GPU", "CPU"};
		constexpr const char *Helps[] = {"Use the best graphics device: a GPU, else the CPU", "Use the graphics card (GPU); with several, each click takes the next", "CPU (compatibility): draw without the graphics card"};
		TList Choices;
		for (std::size_t Index = 0; Index < std::size(Names); ++Index) Choices.push_back({TTable{{"text", Text(Names[Index])}, {"tooltip", Text(Helps[Index])}, {"isUsable", Flag(IsDeviceUsable(Index))}}});
		To.push_back(ChoiceOf("device", State.Device.empty() ? "Select graphics device:" : "Device: " + State.Device, State.Button, std::move(Choices)));
		if (HasAmbient()) To.push_back(SliderOf("ambient", "Set ambient light: ", 0, MostAmbient, Preferences().GetAmbientLight(), "percent"));
	}
	void AddAfter(TList &To) override
	{
		const int Limit = Preferences().GetConfineFramerate();
		To.push_back(SliderOf("framerate", "Adjust framerate limit: ", LeastFramerate, NoFramerate, In(Limit, LeastFramerate, NoFramerate) ? Limit : NoFramerate, "none at most"));
	}
	void Done(const TJson &Its) override
	{
		if (HasAmbient()) {
			if (const int Light = NumberOf(Its, "ambient", -1); In(Light, 0, MostAmbient)) Preferences().SetAmbientLight(Light);
		}
		if (const int Limit = NumberOf(Its, "framerate", 0); In(Limit, LeastFramerate, NoFramerate)) Preferences().SetConfineFramerate(Limit);
		Left();
		if (!DidStretch && Preferences().GetNoStretching()) Later([To = Receiver] { To->HandleEvent(EVENT_REARRANGE); });
	}
	void Left() override { GraphicsEngine().GetSurface()->SetFramerateLimit(Preferences().GetConfineFramerate()); }

private:
	struct TState {
		std::string Rate, Device;
		int Button = 1;
		bool operator==(const TState &) const = default;
	};
	static TState StateNow()
	{
		return {std::format("Current framerate: {:.2f}", GraphicsEngine().GetSurface()->GetFPS()), GetDeviceName(), static_cast<int>(vulkan::ButtonOf(GetDeviceChoice())) + 1};
	}
	static bool HasAmbient() { return HasAmbientLight(VersionNow()) && !buildconfig::IsForced(buildconfig::OptionAmbientLight); }
	// Fullscreen allows no other device; the second needs a graphics card, and the third its driver beside the client.
	static bool IsDeviceUsable(std::size_t Index) { return !IsFullscreen() && (Index != 1 || GetNumberOfGpus() > 0) && (Index != 2 || !GetCpuDriverManifest().empty()); }
	static std::vector<TSwitch> SwitchesNow()
	{
		using namespace buildconfig;
		return {{"lightEffects", "Show Light Effects", IsForced(OptionLightEffects), &TPreferences::GetLightEffects, &TPreferences::SetLightEffects, GraphicsEngine().GetSurface()->CanShadeRectangles()},
			{"noStretching", UsesInterface800(VersionNow()) ? "Don't Stretch/Shrink Game Window" : "Don't stretch/shrink the Map", IsForced(OptionNoStretching), &TPreferences::GetNoStretching, &TPreferences::SetNoStretching},
			{"windowsMousepointer", "Windows Mouse Pointer", IsForced(OptionWindowsMousepointer), &TPreferences::GetWindowsMousepointer, &TPreferences::SetWindowsMousepointer},
			{"antialiasing", "Anti-aliasing", IsForced(OptionAntialiasing), &TPreferences::GetAntialiasing, &TPreferences::SetAntialiasing}};
	}

	TComponent *Receiver;
	TState State;
	bool DidStretch = Preferences().GetNoStretching(); // the map wasn't stretched when it opened
};

class TConsoleModel final : public TOptionsModel {
public:
	using TOptionsModel::TOptionsModel;

protected:
	void Done([[maybe_unused]] const TJson &Its) override { Talk().SetConsoleChanged(); }
};

std::vector<TSwitch> GeneralSwitches()
{
	using namespace buildconfig;
	return {{"classicControl", buildtexts::ClassicControlLabel, IsForced(OptionClassicControl), &TPreferences::GetClassicControl, &TPreferences::SetClassicControl},
		{"autoChaseOff", "Auto Chase Off", IsForced(OptionAutoChaseOff), &TPreferences::GetAutoChaseOff, &TPreferences::SetAutoChaseOff},
		{"showNewHints", "Show Hints", IsForced(OptionShowNewHints) || !HasEventHelp(VersionNow()), &TPreferences::GetShowNewHints, &TPreferences::SetShowNewHints},
		// Their names and their bars: 2, or nothing.
		{"creatureNames", "Show Names of Creatures", IsForced(OptionCreatureInfo), [](const TPreferences &Its) { return Its.GetCreatureInfo() != 0; }, [](TPreferences &Its, bool Is) { Its.SetCreatureInfo(Is ? 2 : 0); }},
		{"textualEffects", "Show Textual Effects", IsForced(OptionTextualEffects), &TPreferences::GetTextualEffects, &TPreferences::SetTextualEffects},
		{"dragFullStacks", "Drag Full Stacks", IsForced(OptionDragFullStacks), &TPreferences::GetDragFullStacks, &TPreferences::SetDragFullStacks},
		{"heldKeyWalking", "Continuous Key Walking", IsForced(OptionHeldKeyWalking), &TPreferences::GetHeldKeyWalking, &TPreferences::SetHeldKeyWalking},
		{"floatingWindows", "Floating Windows", IsForced(OptionFloatingWindows), &TPreferences::GetFloatingWindows, &TPreferences::SetFloatingWindows},
		{"actionBar", "Action Bar", IsForced(OptionActionBar), &TPreferences::GetActionBar, &TPreferences::SetActionBar},
		{"leftSidePanel", "Left Side Panel", IsForced(OptionLeftSidePanel), &TPreferences::GetLeftSidePanel, &TPreferences::SetLeftSidePanel},
		{"rightSidePanel", "Second Right Side Panel", IsForced(OptionRightSidePanel), &TPreferences::GetRightSidePanel, &TPreferences::SetRightSidePanel}};
}

std::vector<TSwitch> ConsoleSwitches()
{
	using namespace buildconfig;
	const bool Is800 = UsesInterface800(VersionNow());
	return {{"infoMessages", "Show Info Messages in Console", IsForced(OptionInfoMessages), &TPreferences::GetInfoMessages, &TPreferences::SetInfoMessages},
		{"eventMessages", "Show Event Messages in Console", IsForced(OptionEventMessages), &TPreferences::GetEventMessages, &TPreferences::SetEventMessages},
		{"statusMessages", "Show Status Messages in Console", IsForced(OptionStatusMessages), &TPreferences::GetStatusMessages, &TPreferences::SetStatusMessages},
		{"timeStamps", Is800 ? "Show Timestamps in Console" : "Show Timestamp in Console", IsForced(OptionTimeStamps), &TPreferences::GetTimeStamps, &TPreferences::SetTimeStamps},
		{"levelsInConsole", "Show Levels in Console", IsForced(OptionLevelsInConsole) || !Is800, &TPreferences::GetLevelsInConsole, &TPreferences::SetLevelsInConsole},
		{"privateMessages", "Show Private Messages in Game Window", IsForced(OptionPrivateMessages), &TPreferences::GetPrivateMessages, &TPreferences::SetPrivateMessages}};
}

// ---- The hotkeys ----

int PickingHotkey = -1; // the one whose object the player picks

// The module changes the texts; an object comes only from here, and can only be taken away.
class THotkeysModel final : public TDialogModel {
public:
	// ObjectType: what was picked, or 0.
	THotkeysModel(int ObjectType, int ObjectData) : TDialogModel("hotkeys"), HasObjects(HasObjectHotkeys(VersionNow()))
	{
		for (int Index = 0; Index < HOTKEYS; ++Index) {
			THotkey &Its = Hotkeys[static_cast<std::size_t>(Index)];
			Its.Letters = Preferences().GetHotkey(Index, &Its.IsSent);
			if (!HasObjects) continue;
			Preferences().GetHotkeyObject(Index, &Its.Object, &Its.Data, &Its.Use);
			if (Its.Object != 0 && !ObjectTypes().IsObjectType(Its.Object)) Its.Object = Its.Data = Its.Use = 0; // not in these files
			if (Index != PickingHotkey || ObjectType <= 0) continue;
			Its = {.Letters = "", .IsSent = false, .Object = ObjectType, .Data = ObjectTypes().GetObjectFlag(ObjectType, LIQUIDCONTAINER) ? ObjectData : 0, .Use = Its.Use};
		}
		if (HasObjects && In(PickingHotkey, 0, HOTKEYS - 1)) Chosen = PickingHotkey + 1;
		PickingHotkey = -1;
	}
	TJson Values() override
	{
		TList All;
		for (int Index = 0; Index < HOTKEYS; ++Index) {
			const THotkey &Its = Hotkeys[static_cast<std::size_t>(Index)];
			const char *const Row = Index < 12 ? "" : Index < 24 ? "Shift+"
																 : "Control+";
			All.push_back({TTable{{"key", Text(std::format("{}F{}", Row, Index % 12 + 1))}, {"text", Text(IsHidden(Its) ? "" : Its.Letters)}, {"isHidden", Flag(IsHidden(Its))}, {"isSent", Flag(Its.IsSent)}, {"object", Number(Its.Object)}, {"count", Number(Its.Data)},
				{"use", Number(Its.Use)}, {"hasUse", Flag(Its.Object != 0 && ObjectTypes().GetObjectFlag(Its.Object, MULTIUSE))}}});
		}
		return {TTable{{"title", Text("Hotkey Options")}, {"most", Number(MostLetters)}, {"hasObjects", Flag(HasObjects)}, {"chosen", Number(Chosen)}, {"hotkeys", {std::move(All)}}}};
	}
	std::string Answer(std::string_view Button, const TJson &Its) override
	{
		const bool Picks = Button == "pick";
		if (!Picks && Button != "ok") {
			Close();
			return {};
		}
		const int Wanted = NumberOf(Its, "chosen", 0);
		if (Picks && (!HasObjects || !In(Wanted, 1, HOTKEYS))) return {};
		const std::string Name = "hotkeys";
		const TList &New = ListOf(Its, Name);
		if (New.size() != Hotkeys.size() || !std::ranges::all_of(New, [](const TJson &To) { return HasText(To, "text") && HasNumber(To, "object"); })) return NoValues;
		for (std::size_t Index = 0; Index < (std::min)(New.size(), Hotkeys.size()); ++Index)
			if (TextOf(New[Index], "text").size() > MostLetters) return std::format("The text is too long: {} letters are the most.", MostLetters);
		for (std::size_t Index = 0; Index < (std::min)(New.size(), Hotkeys.size()); ++Index) {
			THotkey &One = Hotkeys[Index];
			const TJson &To = New[Index];
			if (NumberOf(To, "object", 0) != One.Object) One.Object = One.Data = One.Use = 0;
			else if (const int Use = NumberOf(To, "use", One.Use); In(Use, HOTKEY_USE_CROSSHAIRS, HOTKEY_USE_YOURSELF)) One.Use = Use;
			if (One.Object != 0) One.Letters.clear();
			else if (!IsHidden(One) || !FlagOf(To, "isHidden")) One.Letters = TextOf(To, "text");
			std::erase_if(One.Letters, [](char Letter) { return static_cast<unsigned char>(Letter) < ' '; });
			One.IsSent = !One.Letters.empty() && FlagOf(To, "isSent");
			Preferences().SetHotkey(static_cast<int>(Index), One.Letters.c_str(), One.IsSent);
			if (HasObjects) Preferences().SetHotkeyObject(static_cast<int>(Index), One.Object, One.Data, One.Use);
		}
		if (Picks) {
			// The options dialog that waits behind this one would open at once, and end it.
			Interaction().ClearMessages();
			PickingHotkey = Wanted - 1;
			Interaction().SetActionState(ACTIONSTATE_HOTKEY_OBJECT);
			return {};
		}
		Close();
		if (Interaction().PeekMessageType() != MESSAGE_OPTIONS_DIALOG) Preferences().SavePreferences(Talk()); // that one saves them itself
		return {};
	}

private:
	static constexpr std::size_t MostLetters = 255;
	struct THotkey {
		std::string Letters;
		bool IsSent = false;
		int Object = 0, Data = 0, Use = 0;
	};
	// The number or the password of the account: no module gets it, and it stays until the player writes something else.
	[[nodiscard]] static bool IsHidden(const THotkey &Its) { return !Its.Letters.empty() && Session().HoldsAccountData(Its.Letters.c_str()); }

	bool HasObjects;
	int Chosen = 0;
	std::array<THotkey, HOTKEYS> Hotkeys;
};

// ---- The settings of a mod ----

// The host has checked what the mod wants, and checks what the player answers.
class TModSettingsModel final : public TDialogModel {
public:
	TModSettingsModel(std::string ItsId, TTable ItsFields) : TDialogModel("mod-settings"), Id(std::move(ItsId)), Fields(std::move(ItsFields))
	{
		const auto *const Name = std::get_if<std::string>(&Fields["mod"].Value);
		Fields.insert_or_assign("title", TJson{std::format("Settings of the Mod {}", Name == nullptr ? Id : *Name)});
	}
	TJson Values() override { return {Fields}; }
	std::string Answer(std::string_view Button, const TJson &Its) override
	{
		if (Button == "ok")
			if (std::string Problem = Mods().ChangeSettings(Id, Its); !Problem.empty()) return Problem;
		Close();
		return {};
	}

private:
	std::string Id;
	TTable Fields;
};

// ---- The skins ----

// The first line is the client's own look. One that can't be used stays in the list, with the reason.
class TSkinsModel final : public TDialogModel {
public:
	TSkinsModel() : TDialogModel("options-skins"), Skins(Mods().Skins()) {}
	TJson Values() override
	{
		TList All{{TTable{{"name", Text("Classic")}, {"about", Text("The client's own look.")}, {"problem", Text("")}}}};
		int Chosen = 1;
		for (const mods::TSkinInfo &Its : Skins.All) {
			std::string About = Its.Version.empty() ? std::string() : "Version " + Its.Version;
			if (!Its.Author.empty()) About += (About.empty() ? "By " : " by ") + Its.Author;
			All.push_back({TTable{{"name", Text(Its.Name.empty() ? "?" : Its.Name)}, {"about", Text(About)}, {"problem", Text(Its.Problem)}}});
			if (!Its.Id.empty() && Its.Id == Skins.Chosen) Chosen = static_cast<int>(All.size());
		}
		return {TTable{{"title", Text("Skins")}, {"skins", {std::move(All)}}, {"chosen", Number(Chosen)}, {"folder", Text(Skins.Folder)}}};
	}
	std::string Answer(std::string_view Button, const TJson &Its) override
	{
		if (Button == "ok") {
			const int Line = NumberOf(Its, "skin", 0);
			if (Line >= 2 && std::cmp_less_equal(Line, Skins.All.size() + 1)) {
				const mods::TSkinInfo &One = Skins.All[static_cast<std::size_t>(Line) - 2];
				if (One.Id.empty()) return "This skin can't be used.";
				Mods().SelectSkin(One.Id); // also one that had a mistake: it is read again
			} else if (Line == 1) {
				Mods().SelectSkin({});
			}
		}
		Close();
		return {};
	}

private:
	mods::TSkinList Skins;
};

} // namespace

TDialogModelOwner OptionsModel() { return std::make_unique<TPagesModel>(); }
TDialogModelOwner GeneralOptionsModel(void (*OpenURL)(const char *URL)) { return std::make_unique<TOptionsModel>("options-general", "General Options", OpenURL, buildconfig::LinkOptionsHelp, GeneralSwitches()); }
TDialogModelOwner GraphicsOptionsModel(void (*OpenURL)(const char *URL), void (*SetDisplayMode)(int Mode), TWindow *Parent) { return std::make_unique<TGraphicsModel>(OpenURL, SetDisplayMode, Parent); }
TDialogModelOwner AdvancedGraphicsModel(void (*OpenURL)(const char *URL), TComponent *Receiver) { return std::make_unique<TAdvancedModel>(OpenURL, Receiver); }
TDialogModelOwner ConsoleOptionsModel(void (*OpenURL)(const char *URL)) { return std::make_unique<TConsoleModel>("options-console", "Console Options", OpenURL, buildconfig::LinkConsoleHelp, ConsoleSwitches()); }
TDialogModelOwner NetworkOptionsModel(void (*OpenURL)(const char *URL))
{
	return std::make_unique<TOptionsModel>("options-network", "Network Options", OpenURL, buildconfig::LinkNetworkHelp,
		std::vector<TSwitch>{{"testServerLogin", "Test Server Login", buildconfig::IsForced(buildconfig::OptionTestServerLogin), &TPreferences::GetTestServerLogin, &TPreferences::SetTestServerLogin}});
}
TDialogModelOwner SkinsModel() { return std::make_unique<TSkinsModel>(); }
TDialogModelOwner ModSettingsModel(const std::string &ModId)
{
	std::optional<TJson> Its = Mods().SettingsOf(ModId);
	auto *const Table = Its ? std::get_if<TTable>(&Its->Value) : nullptr;
	return Table == nullptr ? nullptr : std::make_unique<TModSettingsModel>(ModId, std::move(*Table));
}
TDialogModelOwner HotkeysModel(int ObjectType, int ObjectData) { return std::make_unique<THotkeysModel>(ObjectType, ObjectData); }

} // namespace patella

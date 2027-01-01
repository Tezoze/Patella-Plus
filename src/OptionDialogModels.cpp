// OptionDialogModels.cpp (Patella-Plus, not in the original): what the options windows and the hotkeys ask (DialogModels.h). An option
// is a line of a list with its kind and its value: a new one shows without a change to the module. One that a developer forced
// (BuildConfig.h) isn't in it. There are two looks: one window with all pages (TMenuModel), and in the classic client the original's
// windows, one for each page.

#include "DialogModels.h"

#include "BuildConfig.h"
#include "BuildTexts.h"
#include "Chats.h"
#include "ClientVersion.h"
#include "Events.h"
#include "GUI.h"
#include "MainWindow.h"
#include "Objects.h"
#include "Preferences.h"
#include "Status.h"
#include "Surface.h"
#include "Talk.h"
#include "mods/Mods.h"
#include "settings/PreferenceKeys.h"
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
	// For the window with all pages:
	const char *About = "";
	std::optional<bool> Default = {}; // nothing: "Reset this page" leaves it
};

TJson SwitchOf(const TSwitch &Its)
{
	TTable Result{{"id", Text(Its.Id)}, {"kind", Text("switch")}, {"text", Text(Its.Label)}, {"tooltip", Text(Its.About)}, {"now", Flag(Its.Get(Preferences()))}, {"isUsable", Flag(Its.IsUsable)}};
	if (Its.Default) Result.insert_or_assign("default", Flag(*Its.Default));
	return {std::move(Result)};
}

// What the player hasn't touched isn't set: its value may be one that the switch can't show.
// Whether one has changed.
bool SetSwitches(const std::vector<TSwitch> &Switches, const TJson &Its)
{
	bool IsOther = false;
	for (const TSwitch &One : Switches) {
		if (!One.IsUsable || !HasFlag(Its, One.Id) || FlagOf(Its, One.Id) == One.Get(Preferences())) continue;
		One.Set(Preferences(), FlagOf(Its, One.Id));
		IsOther = true;
	}
	return IsOther;
}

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
			TSwitch Shown = Its;
			Shown.About = ""; // as in the original
			Options.push_back(SwitchOf(Shown));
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
			(void)SetSwitches(Switches, Its);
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

void SetClassicClient(bool Is)
{
	const TMainWindow *const Main = GUI().MainWindow.get();
	if (Main != nullptr && Main->Chats != nullptr) Main->Chats->SetClassicClient(Is);
	else Preferences().SetClassicClient(Is);
}

// The classic client's. Closing saves the options. Each button opens its dialog, and this one again after it. The last line leads back to
// the other window.
class TPagesModel final : public TDialogModel {
public:
	TPagesModel() : TDialogModel("options")
	{
		Pages = {{"general", "General", "Change general\ngame options", MESSAGE_GENERAL_OPTIONS_DIALOG},
			{"graphics", "Graphics", "Change graphics and\nperformance settings", MESSAGE_GRAPHICS_OPTIONS_DIALOG},
			{"console", "Console", "Customise the console", MESSAGE_CONSOLE_OPTIONS_DIALOG}};
		if (!UsesInterface800(VersionNow())) Pages.push_back({"network", "Network", "Change network settings", MESSAGE_NETWORK_OPTIONS_DIALOG});
		Pages.push_back({"hotkeys", "Hotkeys", "Edit your hotkey texts", MESSAGE_HOTKEY_DIALOG});
		Pages.push_back({"motd", "Motd", "Show the most recent\nMessage of the Day", MESSAGE_MESSAGE_OF_THE_DAY});
		if (!buildconfig::IsForced(buildconfig::OptionClassicClient)) Pages.push_back({"full", "Full Client", "Bring back all that\nPatella-Plus has added", MESSAGE_OPTIONS_DIALOG});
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
			if (Button == "full") {
				SetClassicClient(false);
				Preferences().SavePreferences(Talk());
			} else {
				Interaction().AddMessage(One.Message, 0, 0);
			}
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

// The resolutions, and the one that is set, or else the first.
struct TModes {
	TModes()
	{
		TFullscreenMode *List = nullptr;
		const int Count = GraphicsEngine().GetSurface()->GetFullscreenModes(&List);
		const std::unique_ptr<TFullscreenMode[]> Owner(List); // NOLINT(modernize-avoid-c-arrays): new[]'s
		for (int Index = 0; Index < Count; ++Index) All.push_back(List[Index]);
	}
	[[nodiscard]] TJson Option() const
	{
		const TFullscreenMode *const Now = Preferences().GetFullscreenMode();
		TList Names;
		int Chosen = All.empty() ? 0 : 1;
		for (const TFullscreenMode &Its : All) {
			Names.push_back({TTable{{"text", Text(std::format("{}*{}, {} Bits{}", Its.Width, Its.Height, Its.Depth, Its.Frequency != 0 ? std::format(", {} Hz", Its.Frequency) : ""))}}});
			if (Now->Width == Its.Width && Now->Height == Its.Height && Now->Depth == Its.Depth) Chosen = static_cast<int>(Names.size());
		}
		return ChoiceOf("mode", "Available resolutions:", Chosen, std::move(Names));
	}
	// Whether the screen changes: that comes later, where nothing is drawn.
	[[nodiscard]] bool Set(const TJson &Its, bool IsWanted, void (*SetDisplayMode)(int Mode)) const
	{
		const int Mode = NumberOf(Its, "mode", 0);
		const bool HasMode = Mode >= 1 && std::cmp_less_equal(Mode, All.size());
		const TFullscreenMode Before = *Preferences().GetFullscreenMode();
		if (HasMode) Preferences().SetFullscreenMode(&All[static_cast<std::size_t>(Mode) - 1]);
		const TFullscreenMode &Now = *Preferences().GetFullscreenMode();
		const bool IsOther = IsFullscreen() != IsWanted && (!IsWanted || HasMode);
		Later([IsOther, IsWanted, SetDisplayMode] {
			if (IsOther) SetDisplayMode(IsWanted ? 2 : 1);
			if (IsWanted) GUI().Resize(0, 0);
		});
		return IsOther || (IsWanted && (Before.Width != Now.Width || Before.Height != Now.Height || Before.Depth != Now.Depth));
	}
	std::vector<TFullscreenMode> All;
};

class TGraphicsModel final : public TDialogModel {
public:
	TGraphicsModel(TOpenURL ItsOpenURL, void (*ItsSetDisplayMode)(int Mode), TWindow *ItsParent) : TDialogModel("options-graphics"), OpenURL(ItsOpenURL), SetDisplayMode(ItsSetDisplayMode), Parent(ItsParent) {}
	TJson Values() override
	{
		return {TTable{{"title", Text("Graphics Options")},
			{"options", {TList{{TTable{{"id", Text("fullscreen")}, {"kind", Text("switch")}, {"text", Text("Fullscreen")}, {"tooltip", Text("")}, {"now", Flag(IsFullscreen())}, {"isUsable", Flag(true)}}}, Modes.Option()}}}}};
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
			(void)Modes.Set(Its, HasFlag(Its, "fullscreen") ? FlagOf(Its, "fullscreen") : IsFullscreen(), SetDisplayMode);
		}
		Close();
		return {};
	}

private:
	TOpenURL OpenURL;
	void (*SetDisplayMode)(int Mode);
	TWindow *Parent;
	TModes Modes;
};

// What the client changes by itself: the device, and how many pictures there are.
struct TGraphicsState {
	std::string Rate, Device;
	int Button = 1;
	bool IsFull = false; // Alt+Tab and a web page end it, too
	bool operator==(const TGraphicsState &) const = default;
	static TGraphicsState Now()
	{
		return {std::format("Current framerate: {:.2f}", GraphicsEngine().GetSurface()->GetFPS()), GetDeviceName(), static_cast<int>(vulkan::ButtonOf(GetDeviceChoice())) + 1, IsFullscreen()};
	}
	[[nodiscard]] TJson Option(bool HasNext) const;
};
constexpr int DeviceEvents[] = {EVENT_DEVICE_AUTOMATIC, EVENT_DEVICE_GPU, EVENT_DEVICE_CPU, EVENT_DEVICE_GPU}; // the last: the next GPU
// Fullscreen allows no other device; the second needs a graphics card, and the third its driver beside the client.
bool IsDeviceUsable(std::size_t Index) { return !IsFullscreen() && (Index != 1 || GetNumberOfGpus() > 0) && (Index != 2 || !GetCpuDriverManifest().empty()) && (Index != 3 || (GetNumberOfGpus() > 1 && vulkan::ButtonOf(GetDeviceChoice()) == vulkan::TDeviceButton::Gpu)); }
// HasNext: with a button of its own for the next of several.
TJson TGraphicsState::Option(bool HasNext) const
{
	constexpr const char *Names[] = {"Automatic", "GPU", "CPU", "Next GPU"};
	const char *const Helps[] = {"Use the best graphics device: a GPU, else the CPU", HasNext ? "Use the graphics card (GPU)" : "Use the graphics card (GPU); with several, each click takes the next", "CPU (compatibility): draw without the graphics card", "Use the next of your graphics cards"};
	TList Choices;
	for (std::size_t Index = 0; Index < std::size(Names); ++Index)
		if (Index != 3 || (HasNext && GetNumberOfGpus() > 1)) Choices.push_back({TTable{{"text", Text(Names[Index])}, {"tooltip", Text(Helps[Index])}, {"isUsable", Flag(IsDeviceUsable(Index))}}});
	return ChoiceOf("device", Device.empty() ? "Select graphics device:" : "Device: " + Device, Button, std::move(Choices));
}

bool HasAmbient() { return HasAmbientLight(VersionNow()) && !buildconfig::IsForced(buildconfig::OptionAmbientLight); }
TJson AmbientOption() { return SliderOf("ambient", "Set ambient light: ", 0, MostAmbient, Preferences().GetAmbientLight(), "percent"); }
TJson FramerateOption()
{
	const int Limit = Preferences().GetConfineFramerate();
	return SliderOf("framerate", "Adjust framerate limit: ", LeastFramerate, NoFramerate, In(Limit, LeastFramerate, NoFramerate) ? Limit : NoFramerate, "none at most");
}
void SetSliders(const TJson &Its)
{
	if (HasAmbient())
		if (const int Light = NumberOf(Its, "ambient", -1); In(Light, 0, MostAmbient)) Preferences().SetAmbientLight(Light);
	if (const int Limit = NumberOf(Its, "framerate", 0); In(Limit, LeastFramerate, NoFramerate)) Preferences().SetConfineFramerate(Limit);
}
// While its bar moves, and back.
void TryFramerate(const TJson &Its)
{
	if (const int Limit = NumberOf(Its, "framerate", 0); In(Limit, LeastFramerate, NoFramerate)) GraphicsEngine().GetSurface()->SetFramerateLimit(Limit);
}
void UseFramerate() { GraphicsEngine().GetSurface()->SetFramerateLimit(Preferences().GetConfineFramerate()); }

// Patella.ini's values before the player has changed any.
const settings::TPreferenceValues &Fresh()
{
	static const settings::TPreferenceValues Its;
	return Its;
}

std::vector<TSwitch> GraphicsSwitches()
{
	using namespace buildconfig;
	return {{"lightEffects", "Show Light Effects", IsForced(OptionLightEffects), &TPreferences::GetLightEffects, &TPreferences::SetLightEffects, GraphicsEngine().GetSurface()->CanShadeRectangles(), "Smooth light; off, the darkness is a pattern", Fresh().LightEffects},
		{"noStretching", UsesInterface800(VersionNow()) ? "Don't Stretch/Shrink Game Window" : "Don't stretch/shrink the Map", IsForced(OptionNoStretching), &TPreferences::GetNoStretching, &TPreferences::SetNoStretching, true, "The map keeps its size instead of filling its window", Fresh().NoStretching},
		{"windowsMousepointer", "Windows Mouse Pointer", IsForced(OptionWindowsMousepointer), &TPreferences::GetWindowsMousepointer, &TPreferences::SetWindowsMousepointer, true, "Your system's pointer; off, the client draws its own", Fresh().WindowsMousepointer},
		{"antialiasing", "Anti-aliasing", IsForced(OptionAntialiasing), &TPreferences::GetAntialiasing, &TPreferences::SetAntialiasing, true, "Smooths the map where it is stretched", Fresh().Antialiasing},
		{"vSync", "V-Sync", IsForced(OptionVSync), &TPreferences::GetVSync, &TPreferences::SetVSync, true, "Each picture waits for the display: no torn pictures, and no more of them than it can show", Fresh().VSync},
		{"showFramerate", "Show Framerate", IsForced(OptionShowFramerate), &TPreferences::GetShowFramerate, &TPreferences::SetShowFramerate, true, "In the upper left corner, as with Alt+F8", Fresh().ShowFramerate},
		{"showPing", "Show Ping", IsForced(OptionShowPing), &TPreferences::GetShowPing, &TPreferences::SetShowPing, true, "In the upper left corner: how long the way to the server and back takes", Fresh().ShowPing},
		{"serverPing", "Ping Asks the Server", IsForced(OptionServerPing), &TPreferences::GetServerPing, &TPreferences::SetServerPing, true, "Show Ping then has the server's own delay too. Only for servers that know OTClient's ping: others may disconnect you", Fresh().ServerPing}};
}

// The device is changed at once, as is the limit of the pictures while its bar moves; Cancel sets that one back.
class TAdvancedModel final : public TOptionsModel {
public:
	TAdvancedModel(TOpenURL ItsOpenURL, TComponent *ItsReceiver) : TOptionsModel("options-graphics-advanced", "Advanced Graphics Options", ItsOpenURL, buildconfig::LinkGraphicsHelp, SwitchesNow()), Receiver(ItsReceiver) { State = TGraphicsState::Now(); }
	TJson Values() override
	{
		TJson Its = TOptionsModel::Values();
		if (auto *const Table = std::get_if<TTable>(&Its.Value)) Table->insert_or_assign("rate", Text(State.Rate));
		return Its;
	}
	std::string Answer(std::string_view Button, const TJson &Its) override
	{
		for (std::size_t Index = 0; Index < 3; ++Index) {
			if (Button != std::format("device-{}", Index + 1)) continue;
			if (IsDeviceUsable(Index)) Later([To = Receiver, Event = DeviceEvents[Index]] { To->HandleEvent(Event); });
			return {};
		}
		return TOptionsModel::Answer(Button, Its);
	}
	void Note(const TJson &Its) override { TryFramerate(Its); }
	void Tick() override
	{
		if (TGraphicsState Now = TGraphicsState::Now(); Now != State) {
			State = std::move(Now);
			++Version;
		}
	}

protected:
	void AddBefore(TList &To) override
	{
		To.push_back(State.Option(false));
		if (HasAmbient()) To.push_back(AmbientOption());
	}
	void AddAfter(TList &To) override { To.push_back(FramerateOption()); }
	void Done(const TJson &Its) override
	{
		SetSliders(Its);
		Left();
		if (!DidStretch && Preferences().GetNoStretching()) Later([To = Receiver] { To->HandleEvent(EVENT_REARRANGE); });
	}
	void Left() override { UseFramerate(); }

private:
	// The classic client's: without anti-aliasing.
	static std::vector<TSwitch> SwitchesNow()
	{
		std::vector<TSwitch> All = GraphicsSwitches();
		std::erase_if(All, [](const TSwitch &Its) { return std::string_view(Its.Id) == "antialiasing" || std::string_view(Its.Id) == "showFramerate" || std::string_view(Its.Id) == "showPing" || std::string_view(Its.Id) == "serverPing" || std::string_view(Its.Id) == "vSync"; });
		return All;
	}

	TComponent *Receiver;
	TGraphicsState State;
	bool DidStretch = Preferences().GetNoStretching(); // the map wasn't stretched when it opened
};

class TConsoleModel final : public TOptionsModel {
public:
	using TOptionsModel::TOptionsModel;

protected:
	void Done([[maybe_unused]] const TJson &Its) override { Talk().SetConsoleChanged(); }
};

// The names and the bars of creatures are one number: 0 neither, 1 bars, 2 both, 3 names.
bool HasNames(const TPreferences &Its) { return Its.GetCreatureInfo() >= 2; }
bool HasBars(const TPreferences &Its) { return Its.GetCreatureInfo() == 1 || Its.GetCreatureInfo() == 2; }
constexpr int InfoOf(bool Names, bool Bars) { return Names ? (Bars ? 2 : 3) : (Bars ? 1 : 0); }

// The classic client's: the original's five.
std::vector<TSwitch> GeneralSwitches()
{
	using namespace buildconfig;
	return {{"classicControl", buildtexts::ClassicControlLabel, IsForced(OptionClassicControl), &TPreferences::GetClassicControl, &TPreferences::SetClassicControl},
		{"autoChaseOff", "Auto Chase Off", IsForced(OptionAutoChaseOff), &TPreferences::GetAutoChaseOff, &TPreferences::SetAutoChaseOff},
		{"showNewHints", "Show Hints", IsForced(OptionShowNewHints) || !HasEventHelp(VersionNow()), &TPreferences::GetShowNewHints, &TPreferences::SetShowNewHints},
		// Their names and their bars: 2, or nothing.
		{"creatureNames", "Show Names of Creatures", IsForced(OptionCreatureInfo), [](const TPreferences &Its) { return Its.GetCreatureInfo() != 0; }, [](TPreferences &Its, bool Is) { Its.SetCreatureInfo(Is ? 2 : 0); }},
		{"textualEffects", "Show Textual Effects", IsForced(OptionTextualEffects), &TPreferences::GetTextualEffects, &TPreferences::SetTextualEffects},
		{"cooldownBar", "Show Cooldown Bar", IsForced(OptionCooldownBar) || !HasCooldowns(VersionNow()), &TPreferences::GetCooldownBar, &TPreferences::SetCooldownBar}};
}

// In the game the console has it (Chats.h).
TChats *OpenChats() { return GUI().MainWindow == nullptr ? nullptr : GUI().MainWindow->Chats.get(); }

std::vector<TSwitch> ControlSwitches()
{
	using namespace buildconfig;
	return {{"classicControl", buildtexts::ClassicControlLabel, IsForced(OptionClassicControl), &TPreferences::GetClassicControl, &TPreferences::SetClassicControl, true, "The right button uses and attacks at once; off, it opens a menu", Fresh().ClassicControl},
		{"autoChaseOff", "Auto Chase Off", IsForced(OptionAutoChaseOff), &TPreferences::GetAutoChaseOff, &TPreferences::SetAutoChaseOff, true, "Walking by yourself ends the chasing of your target", Fresh().AutoChaseOff},
		{"dragFullStacks", "Drag Full Stacks", IsForced(OptionDragFullStacks), &TPreferences::GetDragFullStacks, &TPreferences::SetDragFullStacks, true, "A stack moves whole; with Ctrl you are asked how many", Fresh().DragFullStacks},
		{"heldKeyWalking", "Continuous Key Walking", IsForced(OptionHeldKeyWalking), &TPreferences::GetHeldKeyWalking, &TPreferences::SetHeldKeyWalking, true, "A key that you hold walks on as soon as a step is over", Fresh().HeldKeyWalking},
		{"wasdWalking", "WASD Walking", IsForced(OptionWasdWalking), [](const TPreferences &Its) { return OpenChats() != nullptr ? OpenChats()->IsWalking() : Its.GetWasdWalking(); },
			[](TPreferences &Its, bool Is) {
				Its.SetWasdWalking(Is);
				if (OpenChats() != nullptr) OpenChats()->SetWalking(Is);
			},
			true, "W, A, S and D walk; Enter opens the console's line for writing", Fresh().WasdWalking}};
}

std::vector<TSwitch> InterfaceSwitches()
{
	using namespace buildconfig;
	return {{"showNewHints", "Show Hints", IsForced(OptionShowNewHints) || !HasEventHelp(VersionNow()), &TPreferences::GetShowNewHints, &TPreferences::SetShowNewHints, true, "Hints for new players", Fresh().ShowNewHints},
		{"creatureNames", "Names of Creatures", IsForced(OptionCreatureInfo), &HasNames, [](TPreferences &Its, bool Is) { Its.SetCreatureInfo(InfoOf(Is, HasBars(Its))); }, true, "Above each creature on the map", true},
		{"creatureBars", "Health Bars of Creatures", IsForced(OptionCreatureInfo), &HasBars, [](TPreferences &Its, bool Is) { Its.SetCreatureInfo(InfoOf(HasNames(Its), Is)); }, true, "Above each creature on the map", true},
		{"manaBar", "Your Mana Bar", IsForced(OptionManaBar), &TPreferences::GetManaBar, &TPreferences::SetManaBar, true, "Below your own health bar on the map", Fresh().ManaBar},
		{"textualEffects", "Show Textual Effects", IsForced(OptionTextualEffects), &TPreferences::GetTextualEffects, &TPreferences::SetTextualEffects, true, "Damage, healing and experience as numbers on the map", Fresh().TextualEffects},
		{"cooldownBar", "Show Cooldown Bar", IsForced(OptionCooldownBar) || !HasCooldowns(VersionNow()), &TPreferences::GetCooldownBar, &TPreferences::SetCooldownBar, true, "Above the console: the spells that you can't use yet", Fresh().CooldownBar},
		{"highlightMouse", "Highlight What Is Under the Mouse", IsForced(OptionHighlightMouse), &TPreferences::GetHighlightMouse, &TPreferences::SetHighlightMouse, true, "A frame round the creature or the field that a click means", Fresh().HighlightMouse},
		{"healthCircle", "Health Circle", IsForced(OptionHealthCircle), &TPreferences::GetHealthCircle, &TPreferences::SetHealthCircle, true, "Your health as an arc at the left of your character", Fresh().HealthCircle},
		{"manaCircle", "Mana Circle", IsForced(OptionManaCircle), &TPreferences::GetManaCircle, &TPreferences::SetManaCircle, true, "Your mana as an arc at the right of your character", Fresh().ManaCircle},
		{"floatingWindows", "Floating Windows", IsForced(OptionFloatingWindows), &TPreferences::GetFloatingWindows, &TPreferences::SetFloatingWindows, true, "Bags, Battle, Skills and the others can be pulled over the map", Fresh().FloatingWindows},
		{"leftSidePanel", "Left Side Panel", IsForced(OptionLeftSidePanel), &TPreferences::GetLeftSidePanel, &TPreferences::SetLeftSidePanel, true, "One more column for windows at the left", Fresh().LeftSidePanel},
		{"rightSidePanel", "Second Right Side Panel", IsForced(OptionRightSidePanel), &TPreferences::GetRightSidePanel, &TPreferences::SetRightSidePanel, true, "One more column for windows at the right", Fresh().RightSidePanel}};
}

// Apart from the others: it is set last, and "Reset this page" leaves it.
TSwitch ClassicSwitch()
{
	return {"classicClient", "Classic Client", buildconfig::IsForced(buildconfig::OptionClassicClient), &TPreferences::GetClassicClient, [](TPreferences &, bool Is) { SetClassicClient(Is); }, true, "The original's options, without anything that Patella-Plus has added. The old menu has a button that leads back"};
}

std::vector<TSwitch> ActionBarSwitches()
{
	using namespace buildconfig;
	std::vector<TSwitch> All{{"actionBar", "Below the Map, Bar 1", IsForced(OptionActionBar), &TPreferences::GetActionBar, &TPreferences::SetActionBar, true, "50 slots for items and texts. The arrows at its ends show those that have no room, and so does the mouse wheel", Fresh().ActionBar}};
	static constexpr struct {
		const char *Id, *Label;
	} More[] = {{"actionBar2", "Below the Map, Bar 2"}, {"actionBar3", "Below the Map, Bar 3"}, {"actionBar4", "Left of the Map, Bar 1"}, {"actionBar5", "Left of the Map, Bar 2"}, {"actionBar6", "Left of the Map, Bar 3"},
		{"actionBar7", "Right of the Map, Bar 1"}, {"actionBar8", "Right of the Map, Bar 2"}, {"actionBar9", "Right of the Map, Bar 3"}};
	static_assert(std::size(More) == std::tuple_size_v<decltype(settings::TPreferenceValues::MoreActionBars)>);
	for (size_t i = 0; i < std::size(More); i++)
		All.push_back({More[i].Id, More[i].Label, IsForced(OptionMoreActionBars[i]), [i](const TPreferences &Its) { return Its.GetMoreActionBar(i); }, [i](TPreferences &Its, bool Is) { Its.SetMoreActionBar(i, Is); }, true, "50 more slots, with keys of their own", Fresh().MoreActionBars[i]});
	All.push_back({"actionBarLocked", "Lock Action Bars", IsForced(OptionActionBarLocked), &TPreferences::GetActionBarLocked, &TPreferences::SetActionBarLocked, true, "Their slots can be used, but not changed. The padlock on them does the same", Fresh().ActionBarLocked});
	All.push_back({"actionBarKeys", "Show Keys", IsForced(OptionActionBarKeys), &TPreferences::GetActionBarKeys, &TPreferences::SetActionBarKeys, true, "Each slot shows its hotkey", Fresh().ActionBarKeys});
	return All;
}

std::vector<TSwitch> ConsoleSwitches()
{
	using namespace buildconfig;
	const bool Is800 = UsesInterface800(VersionNow());
	const bool Is860 = HasConsoleOptions860(VersionNow());
	return {{"infoMessages", "Show Info Messages in Console", IsForced(OptionInfoMessages), &TPreferences::GetInfoMessages, &TPreferences::SetInfoMessages, true, "What you look at, and other information", Is860 ? Fresh().InfoMessages860 : Fresh().InfoMessages},
		{"eventMessages", "Show Event Messages in Console", IsForced(OptionEventMessages), &TPreferences::GetEventMessages, &TPreferences::SetEventMessages, true, "Loot, damage and advances", Fresh().EventMessages},
		{"statusMessages", "Show Status Messages in Console", IsForced(OptionStatusMessages), &TPreferences::GetStatusMessages, &TPreferences::SetStatusMessages, true, "The short white lines below the map", Is860 ? Fresh().StatusMessages860 : Fresh().StatusMessages},
		{"timeStamps", Is800 ? "Show Timestamps in Console" : "Show Timestamp in Console", IsForced(OptionTimeStamps), &TPreferences::GetTimeStamps, &TPreferences::SetTimeStamps, true, "The time before each line", Is860 ? Fresh().TimeStamps860 : Fresh().TimeStamps},
		{"levelsInConsole", "Show Levels in Console", IsForced(OptionLevelsInConsole) || !Is800, &TPreferences::GetLevelsInConsole, &TPreferences::SetLevelsInConsole, true, "The level behind the name of who speaks", Is860 ? Fresh().LevelsInConsole : Fresh().LevelsInConsole800},
		{"privateMessages", "Show Private Messages in Game Window", IsForced(OptionPrivateMessages), &TPreferences::GetPrivateMessages, &TPreferences::SetPrivateMessages, true, "Private messages also stand over the map", Fresh().PrivateMessages}};
}

std::vector<TSwitch> NetworkSwitches()
{
	using namespace buildconfig;
	return {{"testServerLogin", "Test Server Login", IsForced(OptionTestServerLogin), &TPreferences::GetTestServerLogin, &TPreferences::SetTestServerLogin, true, "You log in to the test server", Fresh().TestServer}};
}

// ---- The hotkeys ----

int PickingHotkey = -1; // the one whose object the player picks

// The module changes the texts; an object comes only from here, and can only be taken away.
class THotkeySet {
public:
	// ObjectType: what was picked, or 0.
	THotkeySet(int ObjectType, int ObjectData) : HasObjects(HasObjectHotkeys(VersionNow()))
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
	void AddTo(TTable &To) const
	{
		TList All;
		for (int Index = 0; Index < HOTKEYS; ++Index) {
			const THotkey &Its = Hotkeys[static_cast<std::size_t>(Index)];
			const char *const Row = Index < 12 ? "" : Index < 24 ? "Shift+"
																 : "Control+";
			All.push_back({TTable{{"key", Text(std::format("{}F{}", Row, Index % 12 + 1))}, {"text", Text(Its.Letters)}, {"isSent", Flag(Its.IsSent)}, {"object", Number(Its.Object)}, {"count", Number(Its.Data)},
				{"use", Number(Its.Use)}, {"hasUse", Flag(Its.Object != 0 && ObjectTypes().GetObjectFlag(Its.Object, MULTIUSE))}}});
		}
		To.insert_or_assign("most", Number(MostLetters));
		To.insert_or_assign("hasObjects", Flag(HasObjects));
		To.insert_or_assign("chosen", Number(Chosen));
		To.insert_or_assign("hotkeys", TJson{std::move(All)});
	}
	// What is wrong with an answer, or nothing. Then nothing has changed.
	[[nodiscard]] std::string Problem(const TJson &Its) const
	{
		const std::string Name = "hotkeys";
		const TList &New = ListOf(Its, Name);
		if (New.size() != Hotkeys.size() || !std::ranges::all_of(New, [](const TJson &To) { return HasText(To, "text") && HasNumber(To, "object"); })) return NoValues;
		if (std::ranges::any_of(New, [](const TJson &To) { return TextOf(To, "text").size() > MostLetters; })) return std::format("The text is too long: {} letters are the most.", MostLetters);
		return {};
	}
	// One without a problem.
	void Set(const TJson &Its)
	{
		const std::string Name = "hotkeys";
		const TList &New = ListOf(Its, Name);
		for (std::size_t Index = 0; Index < (std::min)(New.size(), Hotkeys.size()); ++Index) {
			THotkey &One = Hotkeys[Index];
			const TJson &To = New[Index];
			if (NumberOf(To, "object", 0) != One.Object) One.Object = One.Data = One.Use = 0;
			else if (const int Use = NumberOf(To, "use", One.Use); In(Use, HOTKEY_USE_CROSSHAIRS, HOTKEY_USE_YOURSELF)) One.Use = Use;
			if (One.Object != 0) One.Letters.clear();
			else One.Letters = TextOf(To, "text");
			std::erase_if(One.Letters, [](char Letter) { return static_cast<unsigned char>(Letter) < ' '; });
			One.IsSent = !One.Letters.empty() && FlagOf(To, "isSent");
			Preferences().SetHotkey(static_cast<int>(Index), One.Letters.c_str(), One.IsSent);
			if (HasObjects) Preferences().SetHotkeyObject(static_cast<int>(Index), One.Object, One.Data, One.Use);
		}
	}
	[[nodiscard]] bool CanPick(const TJson &Its) const { return HasObjects && In(NumberOf(Its, "chosen", 0), 1, HOTKEYS); }
	// The player chooses the object in the game; MESSAGE_HOTKEY_DIALOG has it then.
	static void Pick(const TJson &Its)
	{
		// The options dialog that waits behind this one would open at once, and end it.
		Interaction().ClearMessages();
		PickingHotkey = NumberOf(Its, "chosen", 0) - 1;
		Interaction().SetActionState(ACTIONSTATE_HOTKEY_OBJECT);
	}

private:
	static constexpr std::size_t MostLetters = 255;
	struct THotkey {
		std::string Letters;
		bool IsSent = false;
		int Object = 0, Data = 0, Use = 0;
	};

	bool HasObjects;
	int Chosen = 0;
	std::array<THotkey, HOTKEYS> Hotkeys;
};

// The classic client's window of its own.
class THotkeysModel final : public TDialogModel {
public:
	THotkeysModel(int ObjectType, int ObjectData) : TDialogModel("hotkeys"), Hotkeys(ObjectType, ObjectData) {}
	TJson Values() override
	{
		TTable Result{{"title", Text("Hotkey Options")}};
		Hotkeys.AddTo(Result);
		return {std::move(Result)};
	}
	std::string Answer(std::string_view Button, const TJson &Its) override
	{
		const bool Picks = Button == "pick";
		if (!Picks && Button != "ok") {
			Close();
			return {};
		}
		if (Picks && !Hotkeys.CanPick(Its)) return {};
		if (std::string Problem = Hotkeys.Problem(Its); !Problem.empty()) return Problem;
		Hotkeys.Set(Its);
		if (Picks) {
			THotkeySet::Pick(Its);
			return {};
		}
		Close();
		if (Interaction().PeekMessageType() != MESSAGE_OPTIONS_DIALOG) Preferences().SavePreferences(Talk()); // that one saves them itself
		return {};
	}

private:
	THotkeySet Hotkeys;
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
class TSkinSet {
public:
	void AddTo(TTable &To) const
	{
		TList All{{TTable{{"name", Text("Classic")}, {"about", Text("The client's own look.")}, {"problem", Text("")}}}};
		for (const mods::TSkinInfo &Its : Skins.All) {
			std::string About = Its.Version.empty() ? std::string() : "Version " + Its.Version;
			if (!Its.Author.empty()) About += (About.empty() ? "By " : " by ") + Its.Author;
			All.push_back({TTable{{"name", Text(Its.Name.empty() ? "?" : Its.Name)}, {"about", Text(About)}, {"problem", Text(Its.Problem)}}});
		}
		To.insert_or_assign("skins", TJson{std::move(All)});
		To.insert_or_assign("chosen", Number(Chosen()));
		To.insert_or_assign("folder", Text(Skins.Folder));
	}
	[[nodiscard]] std::string Problem(const TJson &Its) const
	{
		const mods::TSkinInfo *const One = Wanted(Its);
		return One != nullptr && One->Id.empty() ? "This skin can't be used." : "";
	}
	// The same again is read again: the player may have changed its files.
	void Set(const TJson &Its)
	{
		const int Line = NumberOf(Its, "skin", 0);
		const mods::TSkinInfo *const One = Wanted(Its);
		if ((One == nullptr && Line != 1) || (One == nullptr && Line == Chosen())) return;
		Mods().SelectSkin(One == nullptr ? std::string() : One->Id);
		Skins.Chosen = One == nullptr ? std::string() : One->Id;
	}

private:
	[[nodiscard]] int Chosen() const
	{
		const auto Its = std::ranges::find_if(Skins.All, [this](const mods::TSkinInfo &One) { return !One.Id.empty() && One.Id == Skins.Chosen; });
		return Its == Skins.All.end() ? 1 : static_cast<int>(Its - Skins.All.begin()) + 2;
	}
	[[nodiscard]] const mods::TSkinInfo *Wanted(const TJson &Its) const
	{
		const int Line = NumberOf(Its, "skin", 0);
		return Line >= 2 && std::cmp_less_equal(Line, Skins.All.size() + 1) ? &Skins.All[static_cast<std::size_t>(Line) - 2] : nullptr;
	}
	mods::TSkinList Skins = Mods().Skins();
};

// ---- The window with all pages ----

std::string LastPage; // that the player has seen, until the client ends

// Its answer has the values of all pages, and nothing is set before Ok or Apply. What leads out of the window sets them, too.
class TMenuModel final : public TDialogModel {
public:
	TMenuModel(const TOptionsLinks &ItsLinks, std::string_view ItsPage, int ObjectType, int ObjectData) : TDialogModel("options-menu"), Links(ItsLinks), Hotkeys(ObjectType, ObjectData)
	{
		if (!ItsPage.empty()) LastPage = ItsPage;
		AddPage("controls", "Controls", ControlSwitches());
		AddPage("interface", "Interface", InterfaceSwitches());
		AddPage("actionbar", "Action Bar", ActionBarSwitches());
		std::vector<TSwitch> OfGraphics = GraphicsSwitches();
		for (TSwitch &One : OfGraphics)
			if (One.Id == std::string_view("noStretching")) One.Label = "Don't Stretch the Map"; // two are beside each other
		AddPage("graphics", "Graphics", std::move(OfGraphics));
		AddPage("console", "Console", ConsoleSwitches());
		if (!UsesInterface800(VersionNow())) AddPage("network", "Network", NetworkSwitches());
		if (Preferences().GetSkinsAllowed()) Skins.emplace();
		Mode = NumberOf(Modes.Option(), "now", 0);
	}
	TJson Values() override
	{
		TList All;
		const auto Add = [&All](const char *Id, const char *Name, const char *PageKind, TTable More) {
			More.insert_or_assign("id", Text(Id));
			More.insert_or_assign("text", Text(Name));
			More.insert_or_assign("kind", Text(PageKind));
			All.push_back({std::move(More)});
		};
		for (const TPage &Its : Pages) {
			TList Options;
			const bool IsGraphics = Its.Id == std::string_view("graphics");
			if (IsGraphics) {
				Options.push_back(SwitchOf({"fullscreen", "Fullscreen", false, [](const TPreferences &) { return IsFullscreen(); }, {}, true, "The game fills the whole screen (Alt+Enter)"}));
				Options.push_back(Modes.Option());
				Options.push_back(State.Option(true));
				if (HasAmbient()) Options.push_back(WithDefault(AmbientOption(), Fresh().AmbientLight));
				Options.push_back(WithDefault(FramerateOption(), NoFramerate));
			}
			for (const TSwitch &One : Its.Switches) Options.push_back(SwitchOf(One));
			if (const TSwitch Classic = ClassicSwitch(); Its.Id == std::string_view("interface") && !Classic.IsForced) Options.push_back(SwitchOf(Classic));
			if (Options.empty()) continue;
			TTable Table{{"options", {std::move(Options)}}};
			if (IsGraphics) Table.insert_or_assign("rate", Text(State.Rate));
			Add(Its.Id, Its.Name, "options", std::move(Table));
		}
		TTable OfHotkeys;
		Hotkeys.AddTo(OfHotkeys);
		Add("hotkeys", "Hotkeys", "hotkeys", std::move(OfHotkeys));
		if (Preferences().GetModsAllowed()) Add("mods", "Mods", "mods", {});
		if (Skins) {
			TTable OfSkins;
			Skins->AddTo(OfSkins);
			Add("skins", "Skins", "skins", std::move(OfSkins));
		}
		return {TTable{{"title", Text("Options")}, {"page", Text(LastPage)}, {"applied", Number(Applied)}, {"pages", {std::move(All)}}}};
	}
	std::string Answer(std::string_view Button, const TJson &Its) override
	{
		NotePage(Its);
		// From 10.98 on the panel has no button for the help menu: the options have it.
		const bool IsHelpMenu = Button == "help" && HasPvpMode(Preferences().GetClientVersion()) && Session().GetConnectionState() == CONNECTION_IN_GAME;
		if (Button == "help" && !IsHelpMenu) {
			Links.OpenURL(LastPage == "graphics" ? buildconfig::LinkGraphicsHelp : LastPage == "console" ? buildconfig::LinkConsoleHelp
					: LastPage == "network"                                                              ? buildconfig::LinkNetworkHelp
																										 : buildconfig::LinkOptionsHelp);
			return {};
		}
		if (Button == "cancel") {
			Cancel();
			return {};
		}
		const bool Picks = Button == "pick", IsOut = Button == "mods" || Button == "motd" || Button == "make-skin" || IsHelpMenu;
		if (!Picks && !IsOut && Button != "ok" && Button != "apply") return {};
		if (Picks && !Hotkeys.CanPick(Its)) return {};
		if (std::string Problem = Hotkeys.Problem(Its); !Problem.empty()) return Problem;
		if (std::string Problem = Skins ? Skins->Problem(Its) : std::string(); !Problem.empty()) return Problem;
		if (Button == "make-skin" && !Skins) return {};
		// Another look, or another screen, below an open window: it is opened again.
		const bool IsOther = Set(Its);
		Preferences().SavePreferences(Talk());
		if (Picks) {
			THotkeySet::Pick(Its);
			return {};
		}
		if (IsOut) {
			if (Button == "make-skin") Later([] { // the page still waits for its answer, and may not for long
				Mods().MakeSkin();
				Interaction().AddMessageFirst(MESSAGE_OPTIONS_DIALOG, 0, 0);
			});
			else if (IsHelpMenu) Interaction().AddMessage(MESSAGE_HELP_DIALOG, 0, 0);
			else if (Button == "motd") Interaction().AddMessage(MESSAGE_MESSAGE_OF_THE_DAY, 0, 0);
			else if (Preferences().GetModsAllowed()) Interaction().AddMessage(MESSAGE_MODS_DIALOG, 0, 0); // the classic client has none
			if (Button != "make-skin" && !IsHelpMenu) Interaction().AddMessage(MESSAGE_OPTIONS_DIALOG, 0, 0);
		} else if (Button == "apply" && !IsOther) {
			++Applied;
			++Version;
			return {};
		} else if (Button == "apply" || HasOtherLook()) {
			Interaction().AddMessageFirst(MESSAGE_OPTIONS_DIALOG, 0, 0);
		}
		Close();
		return {};
	}
	// What the player has turned on or off in the Mods window before is saved here, too.
	void Cancel() override
	{
		UseFramerate();
		Preferences().SavePreferences(Talk());
		Close();
	}
	void Note(const TJson &Its) override
	{
		NotePage(Its);
		TryFramerate(Its);
	}
	void Tick() override
	{
		if (TGraphicsState Now = TGraphicsState::Now(); Now != State) {
			State = std::move(Now);
			++Version;
		}
	}

private:
	struct TPage {
		const char *Id, *Name;
		std::vector<TSwitch> Switches;
	};
	void AddPage(const char *Id, const char *Name, std::vector<TSwitch> Switches)
	{
		std::erase_if(Switches, [](const TSwitch &Its) { return Its.IsForced; });
		Pages.push_back({Id, Name, std::move(Switches)});
	}
	static TJson WithDefault(TJson Option, int Default)
	{
		if (auto *const Table = std::get_if<TTable>(&Option.Value)) Table->insert_or_assign("default", Number(Default));
		return Option;
	}
	static void NotePage(const TJson &Its)
	{
		if (HasText(Its, "page")) LastPage = TextOf(Its, "page").substr(0, 20);
	}
	static bool HasOtherLook() { return Preferences().GetClassicClient(); }
	// Whether the window has to be opened again.
	bool Set(const TJson &Its)
	{
		const bool WasStretched = !Preferences().GetNoStretching();
		for (const TPage &One : Pages)
			if (SetSwitches(One.Switches, Its) && One.Id == std::string_view("console")) Talk().SetConsoleChanged();
		SetSliders(Its);
		UseFramerate();
		if (WasStretched && Preferences().GetNoStretching()) Later([To = Links.Receiver] { To->HandleEvent(EVENT_REARRANGE); });
		Hotkeys.Set(Its);
		if (Skins) Skins->Set(Its);
		const bool WantsFullscreen = HasFlag(Its, "fullscreen") ? FlagOf(Its, "fullscreen") : IsFullscreen();
		if (const int Device = NumberOf(Its, "device", 0); In(Device, 1, 4) && Device != State.Button && IsDeviceUsable(static_cast<std::size_t>(Device) - 1))
			Later([To = Links.Receiver, Event = DeviceEvents[Device - 1]] { To->HandleEvent(Event); });
		if (const TSwitch Classic = ClassicSwitch(); !Classic.IsForced) (void)SetSwitches({Classic}, Its); // after all others: in the classic client their getters give no value of the player's
		bool IsOther = HasOtherLook();
		if (const int Now = NumberOf(Its, "mode", Mode); Now != Mode || WantsFullscreen != IsFullscreen()) {
			IsOther = Modes.Set(Its, WantsFullscreen, Links.SetDisplayMode) || IsOther;
			Mode = Now;
		}
		return IsOther;
	}

	TOptionsLinks Links;
	std::vector<TPage> Pages;
	THotkeySet Hotkeys;
	std::optional<TSkinSet> Skins;
	TModes Modes;
	int Mode = 0;    // the line of the one that is set
	int Applied = 0; // times: a device that has failed is no longer the pressed one
	TGraphicsState State = TGraphicsState::Now();
};

} // namespace

TDialogModelOwner OptionsModel(const TOptionsLinks &Links)
{
	if (Preferences().GetClassicClient()) return std::make_unique<TPagesModel>();
	return std::make_unique<TMenuModel>(Links, "", 0, 0);
}
TDialogModelOwner GeneralOptionsModel(void (*OpenURL)(const char *URL)) { return std::make_unique<TOptionsModel>("options-general", "General Options", OpenURL, buildconfig::LinkOptionsHelp, GeneralSwitches()); }
TDialogModelOwner GraphicsOptionsModel(void (*OpenURL)(const char *URL), void (*SetDisplayMode)(int Mode), TWindow *Parent) { return std::make_unique<TGraphicsModel>(OpenURL, SetDisplayMode, Parent); }
TDialogModelOwner AdvancedGraphicsModel(void (*OpenURL)(const char *URL), TComponent *Receiver) { return std::make_unique<TAdvancedModel>(OpenURL, Receiver); }
TDialogModelOwner ConsoleOptionsModel(void (*OpenURL)(const char *URL)) { return std::make_unique<TConsoleModel>("options-console", "Console Options", OpenURL, buildconfig::LinkConsoleHelp, ConsoleSwitches()); }
TDialogModelOwner NetworkOptionsModel(void (*OpenURL)(const char *URL))
{
	return std::make_unique<TOptionsModel>("options-network", "Network Options", OpenURL, buildconfig::LinkNetworkHelp, NetworkSwitches());
}
TDialogModelOwner ModSettingsModel(const std::string &ModId)
{
	std::optional<TJson> Its = Mods().SettingsOf(ModId);
	auto *const Table = Its ? std::get_if<TTable>(&Its->Value) : nullptr;
	return Table == nullptr ? nullptr : std::make_unique<TModSettingsModel>(ModId, std::move(*Table));
}
TDialogModelOwner HotkeysModel(const TOptionsLinks &Links, int ObjectType, int ObjectData)
{
	if (Preferences().GetClassicClient()) return std::make_unique<THotkeysModel>(ObjectType, ObjectData);
	return std::make_unique<TMenuModel>(Links, "hotkeys", ObjectType, ObjectData);
}

} // namespace patella

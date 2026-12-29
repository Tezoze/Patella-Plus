// ClientScreen.cpp: see ClientScreen.h. The client's text is Windows-1252, the modules' UTF-8.
//
// What is opened and closed is written down where it happens; whether something about an open one is another is only looked at when
// the host asks (TakeEvents). So nothing in the client needs to say that a title, an icon or a height has changed.

#include "mods/ClientScreen.h"

#include "Communication.h"
#include "ContentWindows.h"
#include "DialogElements.h"
#include "DialogWindow.h"
#include "GUI.h"
#include "Inventory.h"
#include "MainWindow.h"
#include "MapWindow.h"
#include "NpcTradeWindow.h"
#include "Preferences.h"
#include "ScreenWindow.h"
#include "Skins.h"
#include "Talk.h"
#include "graphics.h"
#include "mods/ModGame.h"
#include "mods/Mods.h"
#include "types/Cp1252.h"

#include <algorithm>
#include <climits>
#include <cstddef>
#include <exception>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// cppcoreguidelines-owning-memory is off for the file: the window tree owns its children, as in the original.
// NOLINTBEGIN(cppcoreguidelines-owning-memory)

namespace patella {

namespace {

using mods::TPartEvent;
using mods::TPartPlace;
using mods::TPartView;

constexpr int LeastConsoleWidth = 240; // the map's, too

struct TOpenPart {
	int Identifier;
	std::string Name;
	int Number = 0;            // of the opening; 0: a claimed one
	TComponent *Its = nullptr; // of a claimed one: none; nor of one that waits for a module to claim it
	int Height = 0;            // that it wants
	std::optional<TModPart> OfMod;
	std::optional<int> Index; // in its column, as the modules said it last
	TPartView Told;           // as the host knows it
};

struct TPartName {
	int Identifier;
	std::string_view Name;
};
constexpr TPartName PartNames[] = {
	{MAP_PART, "map"},
	{CONSOLE_PART, "console"},
	{AUTOMAP_WINDOW, "minimap"},
	{STATUS_WINDOW, "status"},
	{INVENTORY_WINDOW, "inventory"},
	{SMALL_INVENTORY_WINDOW, "inventory"},
	{BUTTONS_WINDOW, "buttons"},
	{BATTLE_WINDOW, "battle"},
	{BUDDYLIST_WINDOW, "vip"},
	{SKILLS_WINDOW, "skills"},
	{TRADE_WINDOW, "trade"},
	{NPC_TRADE_WINDOW, "npc-trade"},
};

bool IsBag(int Identifier) { return Identifier >= CONTAINER_WINDOW; }
bool IsFixed(int Identifier) { return Identifier < SKILLS_WINDOW; }
bool MayBeClaimed(int Identifier) { return !IsFixed(Identifier) || Identifier == BUTTONS_WINDOW; }
bool IsTrade(int Identifier) { return Identifier == TRADE_WINDOW || Identifier == NPC_TRADE_WINDOW; }
bool KeepsHeight(int Identifier) { return Identifier == SKILLS_WINDOW || Identifier == BATTLE_WINDOW || Identifier == BUDDYLIST_WINDOW; }

std::string NameOf(int Identifier)
{
	if (IsBag(Identifier)) return std::format("bag-{}", Identifier - CONTAINER_WINDOW);
	const auto *const Its = std::ranges::find(PartNames, Identifier, &TPartName::Identifier);
	return Its == std::end(PartNames) ? std::string() : std::string(Its->Name);
}

std::string ToUtf8(char Letter) { return text::Cp1252ToUtf8({&Letter, 1}); }
std::string ToClient(std::string_view Utf8) { return text::Utf8ToCp1252(Utf8); }

std::string IconOf(int Identifier)
{
	switch (Identifier) {
	case NPC_TRADE_WINDOW: return "icon-trade";
	case MOD_WINDOW: return "icon-mod";
	default: return {};
	}
}

std::optional<TPartPlace> KeptPlace(int Identifier)
{
	const int Height = Identifier == CONSOLE_PART ? Preferences().GetConsoleHeight() : KeepsHeight(Identifier) ? Preferences().GetContentWindowSize(Identifier)
																											   : 0;
	if (Height <= 0) return std::nullopt;
	TPartPlace Place;
	Place.Height = Height;
	return Place;
}

TPartView ViewOf(const TOpenPart &Part)
{
	TPartView View;
	View.Name = Part.Name;
	View.Key = Part.OfMod ? Part.OfMod->Key : Part.Name;
	View.Height = Part.Height;
	View.IsForced = true;
	View.Place = KeptPlace(Part.Identifier);
	if (Part.Identifier == MAP_PART) {
		View.MinHeight = Part.Its->GetMinimumHeight();
		View.Height = View.MaxHeight = TMapFrame::GetMaximumHeight();
		return View;
	}
	if (Part.Identifier == CONSOLE_PART) {
		View.MinHeight = Part.Its->GetMinimumHeight();
		return View;
	}
	if (IsFixed(Part.Identifier)) {
		View.MinHeight = View.MaxHeight = Part.Height;
		return View;
	}
	const auto *const Holder = static_cast<const TSubWindow *>(Part.Its);
	View.MinHeight = Holder->Body->GetMinimumHeight();
	View.MaxHeight = Holder->Body->GetMaximumHeight();
	View.CanFloat = Part.OfMod || Preferences().GetFloatingWindows();
	View.Icon = IconOf(Part.Identifier);
	if (Part.OfMod) {
		View.Title = Part.OfMod->Title;
		View.TitleTooltip = Part.OfMod->Tooltip;
		View.IsForced = Part.OfMod->IsForced;
		View.Place = Part.OfMod->Place;
		return View;
	}
	View.Title = text::Cp1252ToUtf8(Holder->Title);
	if (IsBag(Part.Identifier)) {
		View.Icon = Holder->IconType;
		const int Container = Part.Identifier - CONTAINER_WINDOW;
		View.HasUp = Inventory().IsContainerOpen(Container) && Inventory().HasContainerParent(Container);
	}
	return View;
}

// What the windows of 7.72 and 8.60 sent when they closed. The last thing that is done: a send may end the game.
void SendEndOfTrade(int Identifier)
{
	if (Identifier == TRADE_WINDOW) {
		const bool HasOffer = Inventory().GetOwnOfferCount() > 0;
		Inventory().ClearOffers();
		if (HasOffer) Communication().SendRejectTrade();
	} else {
		Interaction().AddMessage(MESSAGE_NPC_TRADE_CLOSED, 0, 0);
		Communication().SendCloseNpcTrade();
	}
}

void TellNoTrade(int Identifier, const char *Why)
{
	const std::string Line = std::format("You can't trade: the module {} {}.", Identifier == TRADE_WINDOW ? "game_trade" : "game_npctrade", Why);
	if (Talk().DefaultTextBuffer != nullptr) Talk().AddTextBufferLine(Talk().DefaultTextBuffer, 0, Line.c_str(), TALK_BLUE_CONSOLE_MESSAGE, nullptr, 0);
}

std::exception_ptr Kept;

class TNoParts final : public ui::IParts {
public:
	void Place(std::string_view, std::optional<ui::TArea>) override {}
	void Draw(std::string_view, ui::TArea, platform::TEdgeRect) override {}
};

class TClientScreen final : public mods::IClientParts {
public:
	std::vector<TOpenPart> Parts; // in the order of their opening
	std::vector<TPartEvent> Events;
	std::vector<std::string> Claims;
	ui::IScreen *Screen = nullptr;
	TScreenWindow *Window = nullptr; // in the game
	int LastNumber = 0;
	int Room = 0;

	TOpenPart *Find(int Identifier)
	{
		const auto Its = std::ranges::find(Parts, Identifier, &TOpenPart::Identifier);
		return Its == Parts.end() ? nullptr : &*Its;
	}

	void Note(TPartEvent::TKind Kind, const std::string &Name, int Number)
	{
		TPartEvent &Event = Events.emplace_back();
		Event.Kind = Kind;
		Event.Number = Number;
		Event.View.Name = Name;
	}

	void Add(TOpenPart Part, int LeastWidth, int LeastHeight)
	{
		PATELLA_ASSERT(Window!=nullptr);
		Part.Number = ++LastNumber;
		Note(TPartEvent::TKind::Opened, Part.Name, Part.Number);
		TComponent *const Its = Part.Its;
		const std::string Name = Part.Name;
		// Unclaimed again it has its old place in the order.
		if (const auto Old = std::ranges::find(Parts, Name, &TOpenPart::Name); Old != Parts.end()) {
			Part.Index = Old->Index;
			*Old = std::move(Part);
		} else {
			Parts.push_back(std::move(Part));
		}
		Window->AddPart(Name, Its, LeastWidth, LeastHeight);
	}

	// It counts as open from now on, whenever its module makes it.
	void AddClaimed(int Identifier)
	{
		if (Find(Identifier) == nullptr) Parts.push_back({Identifier, NameOf(Identifier), 0, nullptr, 0, {}, {}, {}});
	}

	// mods::IClientParts. What the client throws here ends it with the next picture (KeepException).
	std::vector<TPartEvent> TakeEvents() override
	{
		try {
			for (TOpenPart &Part : Parts) {
				if (Part.Its == nullptr) continue;
				TPartView View = ViewOf(Part);
				const auto Opened = std::ranges::find_if(Events, [&Part](const TPartEvent &Event) { return Event.Kind == TPartEvent::TKind::Opened && Event.Number == Part.Number; });
				if (Opened != Events.end())
					Opened->View = View;
				else if (View != Part.Told)
					Events.push_back({TPartEvent::TKind::Changed, Part.Number, View, 0, 0});
				Part.Told = std::move(View);
			}
			DropPassed();
			return std::exchange(Events, {});
		} catch (...) {
			KeepException();
			return {};
		}
	}
	bool MaySettle() override { return !TPartsWait::IsOn(); }

	void SetScreen(ui::IScreen *Its) override
	{
		Try([&] {
			if (Window != nullptr) Window->SetScreen(Its);
		});
		Screen = Its;
	}

	void SetClaims(const std::vector<std::string> &Names) override
	{
		Try([&] {
			for (const TOpenPart &Part : Parts)
				if (Part.Its == nullptr && !std::ranges::contains(Claims, Part.Name) && std::ranges::contains(Names, Part.Name)) Note(TPartEvent::TKind::Opened, Part.Name, 0); // it waited
			Claims = Names;
			for (const std::string &Name : Names) {
				const auto Part = std::ranges::find(Parts, Name, &TOpenPart::Name);
				if (Part == Parts.end() || Part->Its == nullptr || !MayBeClaimed(Part->Identifier)) continue;
				Part->Number = 0;
				Window->DeleteChild(std::exchange(Part->Its, nullptr));
			}
			std::vector<int> Unclaimed;
			for (const TOpenPart &Part : Parts)
				if (Part.Its == nullptr && Part.Identifier != BUTTONS_WINDOW && !std::ranges::contains(Names, Part.Name)) Unclaimed.push_back(Part.Identifier);
			for (const int Identifier : Unclaimed) {
				if (IsTrade(Identifier))
					RefuseTrade(Identifier);
				else
					GUI().MainWindow->OpenContentWindow(Identifier);
			}
		});
	}

	void Close(int Number, bool ByPlayer) override
	{
		Try([&] {
			const auto Part = std::ranges::find(Parts, Number, &TOpenPart::Number);
			if (Number == 0 || Part == Parts.end() || IsFixed(Part->Identifier)) return;
			auto *const Holder = static_cast<TSubWindow *>(Part->Its);
			if (ByPlayer && Part->OfMod) // the owner must know who it was
				Holder->Body->HandleEvent(EVENT_WINDOW_CLOSE);
			else
				Window->DeleteChild(Holder);
		});
	}

	void CloseClaimed(std::string_view Name) override { EndClaimed(Name, nullptr); }
	void RefuseClaimed(std::string_view Name) override { EndClaimed(Name, "has failed"); }
	void EndClaimed(std::string_view Name, const char *Why)
	{
		Try([&] {
			const auto Part = std::ranges::find(Parts, Name, &TOpenPart::Name);
			if (Part == Parts.end() || Part->Its != nullptr || !IsTrade(Part->Identifier)) return;
			const int Identifier = Part->Identifier;
			if (Why != nullptr) TellNoTrade(Identifier, Why);
			EndTrade(Identifier);
		});
	}

	void Press(int Number, std::string_view Button) override
	{
		Try([&] {
			const auto Part = std::ranges::find(Parts, Number, &TOpenPart::Number);
			if (Number == 0 || Part == Parts.end()) return;
			if (Button == "up" && IsBag(Part->Identifier))
				static_cast<TSubWindow *>(Part->Its)->Body->HandleEvent(EVENT_CONTAINER_UP);
			else if (Button == "small" && Part->Identifier == INVENTORY_WINDOW)
				GUI().MainWindow->HandleEvent(EVENT_MINIMISE_INVENTORY);
			else if (Button == "large" && Part->Identifier == SMALL_INVENTORY_WINDOW)
				GUI().MainWindow->HandleEvent(EVENT_MAXIMISE_INVENTORY);
		});
	}

	void Toggle(std::string_view Name) override
	{
		Try([&] {
			if (Window == nullptr) return;
			constexpr int Toggles[] = {EVENT_TOGGLE_SKILLS, EVENT_TOGGLE_BATTLE, EVENT_TOGGLE_VIP};
			static_assert(std::size(Toggles) == mods::WordCount(mods::ToggleWords) && mods::Word(mods::ToggleWords, 1) == "battle");
			if (const auto Its = mods::WordIndex(mods::ToggleWords, Name)) GUI().MainWindow->HandleEvent(Toggles[*Its]);
		});
	}

	void SetOpen(std::string_view Name, bool IsOpen) override
	{
		Try([&] {
			const auto Part = std::ranges::find(Parts, Name, &TOpenPart::Name);
			if (Part != Parts.end() && Part->Its != nullptr) return; // it isn't claimed
			if (!IsOpen) {
				if (Part != Parts.end()) Parts.erase(Part);
				return;
			}
			const auto *const Its = std::ranges::find(PartNames, Name, &TPartName::Name);
			if (Window != nullptr && Its != std::end(PartNames)) AddClaimed(Its->Identifier);
		});
	}

	void SetRoom(int Pixels) override { Room = Pixels; }

	std::optional<TPartPlace> Remember(std::string_view Name, [[maybe_unused]] int Number, const TPartPlace &Place) override
	{
		std::optional<TPartPlace> Now;
		Try([&] {
			const auto Part = std::ranges::find(Parts, Name, &TOpenPart::Name);
			if (Part != Parts.end() && Part->OfMod) {
				TModPart &Its = *Part->OfMod;
				Its.Place = Its.Owner->RememberPart(Its.Window, Place);
				Now = Its.Place;
				return;
			}
			if (Part != Parts.end()) {
				if (Place.Index) Part->Index = Place.Index;
				if (Place.IsFloating.value_or(false)) Part->Index.reset();
			}
			const auto *const Its = std::ranges::find(PartNames, Name, &TPartName::Name);
			if (Its == std::end(PartNames)) return;
			if (Place.Height.value_or(0) > 0) {
				if (Its->Identifier == CONSOLE_PART) Preferences().SetConsoleHeight(*Place.Height);
				if (KeepsHeight(Its->Identifier)) Preferences().SetContentWindowSize(Its->Identifier, *Place.Height);
			}
			Now = KeptPlace(Its->Identifier);
		});
		return Now;
	}

private:
	// What was opened and closed again since the last question never was there.
	void DropPassed()
	{
		std::vector<int> Passed;
		for (const TPartEvent &Event : Events)
			if (Event.Kind == TPartEvent::TKind::Opened && Event.Number != 0 && !std::ranges::contains(Parts, Event.Number, &TOpenPart::Number)) Passed.push_back(Event.Number);
		std::erase_if(Events, [&Passed](const TPartEvent &Event) { return std::ranges::contains(Passed, Event.Number); });
	}

	template <typename TJob> static void Try(const TJob &Job) noexcept
	{
		try {
			Job();
		} catch (...) {
			KeepException();
		}
	}
};

TClientScreen &Screen()
{
	static TClientScreen TheScreen;
	return TheScreen;
}

} // namespace

// ---- The game's screen ----

TScreenWindow *MakeScreenWindow()
{
	auto *Window = new TScreenWindow(ToUtf8, ToClient);
	Screen().Window = Window;
	Window->SetScreen(Screen().Screen);
	return Window;
}

void ShowScreen()
{
	if (Screen().Window != nullptr) Screen().Window->Show();
}

// From the top to the bottom, the four at the top first. Not the bags; nor the mods' windows, which their mods open.
void StoreOpenParts()
{
	std::vector<const TOpenPart *> Its;
	for (const TOpenPart &Part : Screen().Parts)
		if (Part.Identifier > 0 && Part.Identifier < CONTAINER_WINDOW && Part.Identifier != MOD_WINDOW) Its.push_back(&Part);
	std::ranges::stable_sort(Its, {}, [](const TOpenPart *Part) { return std::pair(!IsFixed(Part->Identifier), Part->Index.value_or(INT_MAX)); });
	Preferences().ClearOpenDialogs();
	for (const TOpenPart *Part : Its) Preferences().AddOpenDialog(Part->Identifier);
}

void EndParts()
{
	TClientScreen &All = Screen();
	for (const TOpenPart &Part : All.Parts) All.Note(TPartEvent::TKind::Closed, Part.Name, Part.Number);
	const std::vector<TOpenPart> Ended = std::exchange(All.Parts, {});
	if (TScreenWindow *Window = std::exchange(All.Window, nullptr)) Window->SetScreen(nullptr);
	for (const TOpenPart &Part : Ended)
		if (IsTrade(Part.Identifier)) SendEndOfTrade(Part.Identifier);
}

// Of those that the modules can't hear of meanwhile the last is enough.
void NoteMainSize(int Width, int Height)
{
	std::vector<TPartEvent> &Events = Screen().Events;
	if (Events.empty() || Events.back().Kind != TPartEvent::TKind::Resized) Screen().Note(TPartEvent::TKind::Resized, {}, 0);
	Events.back().Width = Width;
	Events.back().Height = Height;
}

// ---- The parts ----

void OpenPart(int Identifier, TSubWindow *Holder)
{
	if (Holder == nullptr) {
		if (IsPartClaimed(Identifier)) Screen().Note(TPartEvent::TKind::Opened, NameOf(Identifier), 0);
		return Screen().AddClaimed(Identifier);
	}
	const TRect &Edges = SkinProperties().SubWindow.Body;
	Screen().Add({Identifier, NameOf(Identifier), 0, Holder, Holder->Height, {}, {}, {}}, SkinProperties().SideBarWidth - Edges.x + Edges.width, 0);
}

// The four at the top are as narrow as the side bar's border leaves them, and always as high as they are.
void OpenFixedPart(int Identifier, TComponent *Component, int Height)
{
	const bool IsAtTop = Identifier != MAP_PART && Identifier != CONSOLE_PART;
	const int Border = Skins()[SKIN_BORDER_EDGE_LEFT].width + Skins()[SKIN_BORDER_EDGE_RIGHT].width;
	const int LeastWidth = IsAtTop ? SkinProperties().SideBarWidth - Border : (std::max)(LeastConsoleWidth, Component->GetMinimumWidth());
	Screen().Add({Identifier, NameOf(Identifier), 0, Component, Height, {}, {}, {}}, LeastWidth, IsAtTop ? Height : 0);
}

void OpenModPart(TModPart Part, TSubWindow *Holder)
{
	TOpenPart Open{MOD_WINDOW, std::format("mod-{}", Part.Window), 0, Holder, Holder->Height, std::move(Part), {}, {}};
	Screen().Add(std::move(Open), 1, 0);
}

void ClosePart(int Identifier)
{
	const TOpenPart *Part = Screen().Find(Identifier);
	if (Part == nullptr) return;
	if (Part->Its != nullptr) return Screen().Window->DeleteChild(Part->Its);
	// Its module may never have heard that it was open, and has nothing to answer then.
	Screen().Note(TPartEvent::TKind::Closed, Part->Name, 0);
	Screen().Parts.erase(Screen().Parts.begin() + (Part - Screen().Parts.data()));
}

TSubWindow *FindPart(int Identifier)
{
	PATELLA_ASSERT_VALUES(!IsFixed(Identifier), Identifier);
	const TOpenPart *Part = Screen().Find(Identifier);
	return Part == nullptr ? nullptr : static_cast<TSubWindow *>(Part->Its);
}

bool IsPartOpen(int Identifier)
{
	const TOpenPart *Part = Screen().Find(Identifier);
	return Part != nullptr && (Part->Its != nullptr || IsPartClaimed(Identifier));
}

bool IsPartClaimed(int Identifier) { return std::ranges::contains(Screen().Claims, NameOf(Identifier)); }

void ResizePart(int Identifier, int Height)
{
	if (TOpenPart *Part = Screen().Find(Identifier); Part != nullptr) Part->Height = Height;
}

void ExchangePart(int Old, int New, TContentWindow *Component)
{
	TOpenPart *Part = Screen().Find(Old);
	PATELLA_ASSERT(Part!=nullptr);
	TComponent *const Before = std::exchange(Part->Its, Component);
	Part->Identifier = New;
	Part->Height = Component->Height;
	Screen().Window->ExchangePart(Before, Component, Component->Height);
}

int FreePartRoom()
{
	Mods().Settle();
	return Screen().Room;
}

// ---- The trades ----

void EndTrade(int Identifier)
{
	ClosePart(Identifier);
	SendEndOfTrade(Identifier);
}

void RefuseTrade(int Identifier)
{
	std::erase_if(Screen().Parts, [Identifier](const TOpenPart &Part) { return Part.Identifier == Identifier; }); // it has no module that could hear of it
	TellNoTrade(Identifier, "is off");
	SendEndOfTrade(Identifier);
}

// ---- For TScreenWindow and the main loop ----

void PartGone(const TComponent *Component)
{
	std::vector<TOpenPart> &Parts = Screen().Parts;
	const auto Part = std::ranges::find_if(Parts, [Component](const TOpenPart &Open) { return Open.Its == Component; });
	if (Part == Parts.end()) return;
	Screen().Note(TPartEvent::TKind::Closed, Part->Name, Part->Number);
	Parts.erase(Part);
}

ui::IParts &NoParts()
{
	static TNoParts None;
	return None;
}

void KeepException() noexcept
{
	if (Kept == nullptr) Kept = std::current_exception();
}

void ThrowKept()
{
	if (Kept != nullptr) std::rethrow_exception(std::exchange(Kept, nullptr));
}

mods::IClientParts &mods::ClientParts() { return Screen(); }

} // namespace patella
// NOLINTEND(cppcoreguidelines-owning-memory)

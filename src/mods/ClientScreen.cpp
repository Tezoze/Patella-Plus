// ClientScreen.cpp: see ClientScreen.h. The client's text is Windows-1252, the modules' UTF-8.
//
// What is opened and closed is written down where it happens; whether something about an open one is another is only looked at when
// the host asks (TakeEvents). So nothing in the client needs to say that a title, an icon or a height has changed.

#include "mods/ClientScreen.h"

#include "ClientVersion.h"
#include "Communication.h"
#include "DialogElements.h"
#include "DialogWindow.h"
#include "GUI.h"
#include "Inventory.h"
#include "MainWindow.h"
#include "MapWindow.h"
#include "NpcTradeWindow.h"
#include "Objects.h"
#include "Preferences.h"
#include "ScreenWindow.h"
#include "ModFrames.h"
#include "Skins.h"
#include "Talk.h"
#include "graphics.h"
#include "mods/ClientWindows.h"
#include "mods/ModGame.h"
#include "mods/Mods.h"
#include "types/Cp1252.h"

#include <algorithm>
#include <array>
#include <climits>
#include <cstddef>
#include <exception>
#include <format>
#include <map>
#include <memory>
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

constexpr int LeastMapWidth = 240;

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
bool IsTrade(int Identifier) { return Identifier == TRADE_WINDOW || Identifier == NPC_TRADE_WINDOW; }
bool KeepsHeight(int Identifier) { return Identifier == SKILLS_WINDOW || Identifier == BATTLE_WINDOW || Identifier == BUDDYLIST_WINDOW; }

std::string NameOf(int Identifier)
{
	if (IsBag(Identifier)) return std::format("bag-{}", Identifier - CONTAINER_WINDOW);
	const auto *const Its = std::ranges::find(PartNames, Identifier, &TPartName::Identifier);
	return Its == std::end(PartNames) ? std::string() : std::string(Its->Name);
}

std::string ClaimOf(int Identifier) { return IsBag(Identifier) ? "bags" : NameOf(Identifier); }

std::string ToUtf8(char Letter) { return text::Cp1252ToUtf8({&Letter, 1}); }
std::string ToClient(std::string_view Utf8) { return text::Utf8ToCp1252(Utf8); }

std::optional<TPartPlace> KeptPlace(int Identifier)
{
	const int Height = Identifier == CONSOLE_PART ? Preferences().GetConsoleHeight() : KeepsHeight(Identifier) ? Preferences().GetContentWindowSize(Identifier)
																											   : 0;
	TPartPlace Place;
	if (Height > 0) Place.Height = Height;
	if (Identifier == INVENTORY_WINDOW || Identifier == SMALL_INVENTORY_WINDOW) Place.IsMinimized = Identifier == SMALL_INVENTORY_WINDOW;
	return Place == TPartPlace() ? std::nullopt : std::optional(Place);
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
	const TModPart &OfMod = *Part.OfMod; // all others are modules'
	const auto *const Holder = static_cast<const TSubWindow *>(Part.Its);
	View.MinHeight = Holder->Body->GetMinimumHeight();
	View.MaxHeight = Holder->Body->GetMaximumHeight();
	View.CanFloat = true;
	View.Icon = "icon-mod";
	View.Title = OfMod.Title;
	View.TitleTooltip = OfMod.Tooltip;
	View.IsForced = OfMod.IsForced;
	View.Place = OfMod.Place;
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
	TScreenWindow *Window = nullptr;  // in the game
	TScreenWindow *Outside = nullptr; // and out of it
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
			if (TScreenWindow *const Now = DialogPage()) Now->SetScreen(Its);
		});
		Screen = Its;
	}

	void SetClaims(const std::vector<std::string> &Names) override
	{
		Try([&] {
			for (const TOpenPart &Part : Parts)
				if (Part.Its == nullptr && !std::ranges::contains(Claims, ClaimOf(Part.Identifier)) && std::ranges::contains(Names, ClaimOf(Part.Identifier))) Note(TPartEvent::TKind::Opened, Part.Name, 0); // it waited
			Claims = Names;
			std::vector<int> Refused; // all others wait for their modules
			for (const TOpenPart &Part : Parts)
				if (IsTrade(Part.Identifier) && !std::ranges::contains(Names, Part.Name)) Refused.push_back(Part.Identifier);
			for (const int Identifier : Refused) RefuseTrade(Identifier);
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
			if (Part == Parts.end() || Part->Its != nullptr) return;
			const int Identifier = Part->Identifier;
			if (IsBag(Identifier)) {
				ClosePart(Identifier);
				Communication().SendCloseContainer(Identifier - CONTAINER_WINDOW); // the last thing that is done: a send may end the game
				return;
			}
			if (!IsTrade(Identifier)) return;
			if (Why != nullptr) TellNoTrade(Identifier, Why);
			EndTrade(Identifier);
		});
	}

	void Press(std::string_view Name, std::string_view Button) override
	{
		Try([&] {
			const auto Part = std::ranges::find(Parts, Name, &TOpenPart::Name);
			if (Part == Parts.end()) return;
			if (Button == "up" && IsBag(Part->Identifier))
				GoUp(Part->Identifier - CONTAINER_WINDOW);
			else if ((Button == "previous" || Button == "next") && IsBag(Part->Identifier))
				TurnPage(Part->Identifier - CONTAINER_WINDOW, Button == "next");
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
			Now = KeptPlace(Part != Parts.end() ? Part->Identifier : Its->Identifier);
		});
		return Now;
	}

private:
	std::map<int, int> WentUp; // of each container the opening whose answer is still to come

	// Once per opening: before the server's answer a second one would go up from there.
	void GoUp(int Container)
	{
		if (!Inventory().IsContainerOpen(Container) || !Inventory().HasContainerParent(Container)) return;
		const int Opening = Inventory().GetContainerOpening(Container);
		if (std::exchange(WentUp[Container], Opening) != Opening) Communication().SendContainerUp(Container);
	}

	// A container of 10.98 with more objects than it shows. The server sends it anew.
	static void TurnPage(int Container, bool Forward)
	{
		if (!Inventory().IsContainerOpen(Container) || !Inventory().HasContainerPages(Container)) return;
		const int Capacity = (std::max)(Inventory().GetContainerCapacity(Container), 1);
		const int First = Inventory().GetContainerFirst(Container) + (Forward ? Capacity : -Capacity);
		if (First >= 0 && First < Inventory().GetContainerTotal(Container)) Communication().SendContainerPage(Container, First);
	}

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

// Picture 1 goes to the 640x480 surface 2 and is stretched over the start screen's part. A skin's picture fills it and keeps its
// proportions, but one of that size is drawn as the client's.
class TStartPicture final : public TWindow {
public:
	TStartPicture() = default;
	~TStartPicture() override { Free(); }
	TStartPicture(const TStartPicture &) = delete;
	TStartPicture &operator=(const TStartPicture &) = delete;
	void Draw(int Surface, int x, int y) override
	{
		if (const mods::TStartImage &Its = mods::SkinStart(); !Its.Pixels.Colors.empty() && DrawImage(Its, x, y)) return;
		Graphics().DrawPicture(2, 0, 0, 1);
		GraphicsEngine().GetSurface()->StretchBlitRect(Surface, TRect(x, y, Width, Height), 2, HasFiles1098(::ObjectTypes().LoadedVersion) ? TRect(0, 0, 550, 440) : TRect(0, 0, 640, 480)); // 10.98's is smaller, with nothing to the right and below
	}

private:
	bool DrawImage(const mods::TStartImage &Its, int x, int y)
	{
		ui::IPainter &Painter = PagePainter();
		if (Version != Its.Version || Generation != Painter.PageImageGeneration()) {
			Free();
			Version = Its.Version;
			Generation = Painter.PageImageGeneration();
			Image = Painter.CreatePageImage(Its.Pixels.Width, Its.Pixels.Height, Its.Pixels.Colors.data(), true);
		}
		if (Image == 0 || Width <= 0 || Height <= 0) return false;
		const auto Wide = static_cast<float>(Width), High = static_cast<float>(Height), ImageWidth = static_cast<float>(Its.Pixels.Width), ImageHeight = static_cast<float>(Its.Pixels.Height);
		const float Scale = (std::max)(Wide / ImageWidth, High / ImageHeight);
		const bool IsStretched = Its.Pixels.Width == 640 && Its.Pixels.Height == 480;
		const float u = IsStretched ? 0 : (1 - Wide / (ImageWidth * Scale)) / 2, v = IsStretched ? 0 : (1 - High / (ImageHeight * Scale)) / 2;
		const std::array Corners{TPageVertex{0, 0, 255, 255, 255, 255, u, v, 0}, TPageVertex{Wide, 0, 255, 255, 255, 255, 1 - u, v, 0}, TPageVertex{Wide, High, 255, 255, 255, 255, 1 - u, 1 - v, 0}, TPageVertex{0, High, 255, 255, 255, 255, u, 1 - v, 0}};
		constexpr std::array Indices{0, 1, 2, 0, 2, 3};
		Painter.DrawPage(Corners, Indices, static_cast<float>(x), static_cast<float>(y), Image, {x, y, x + Width, y + Height});
		return true;
	}
	void Free()
	{
		if (Image != 0 && Generation == PagePainter().PageImageGeneration()) PagePainter().FreePageImage(Image);
		Image = 0;
	}

	int Image = 0;
	unsigned Version = 0, Generation = 0;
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
	auto *Window = new TScreenWindow(ToUtf8, ToClient, true);
	Screen().Window = Window;
	Window->SetScreen(Screen().Screen);
	return Window;
}

void ShowScreen()
{
	if (TScreenWindow *const Its = DialogPage()) Its->Show();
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

TScreenWindow *MakeOutsideWindow()
{
	auto *Window = new TScreenWindow(ToUtf8, ToClient, false);
	Screen().Outside = Window;
	Window->AddPart("start", new TStartPicture, 1, 1);
	Window->SetScreen(Screen().Screen);
	return Window;
}

void EndOutside()
{
	if (TScreenWindow *const Window = std::exchange(Screen().Outside, nullptr)) Window->SetScreen(nullptr);
}

TScreenWindow *DialogPage() { return Screen().Window != nullptr ? Screen().Window : Screen().Outside; }

// ---- The parts ----

void OpenPart(int Identifier)
{
	if (IsPartClaimed(Identifier)) Screen().Note(TPartEvent::TKind::Opened, NameOf(Identifier), 0);
	Screen().AddClaimed(Identifier);
}

void OpenFixedPart(int Identifier, TComponent *Component, int Height)
{
	PATELLA_ASSERT(Identifier==MAP_PART);
	Screen().Add({Identifier, NameOf(Identifier), 0, Component, Height, {}, {}, {}}, (std::max)(LeastMapWidth, Component->GetMinimumWidth()), 0);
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

bool IsPartOpen(int Identifier)
{
	const TOpenPart *Part = Screen().Find(Identifier);
	return Part != nullptr && (Part->Its != nullptr || IsPartClaimed(Identifier));
}

bool IsPartClaimed(int Identifier) { return std::ranges::contains(Screen().Claims, ClaimOf(Identifier)); }

void ExchangePart(int Old, int New)
{
	TOpenPart *Part = Screen().Find(Old);
	if (Part == nullptr) return;
	Part->Identifier = New;
	if (IsPartClaimed(New)) Screen().Note(TPartEvent::TKind::Opened, Part->Name, 0);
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
	TellNoTrade(Identifier, "doesn't run");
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

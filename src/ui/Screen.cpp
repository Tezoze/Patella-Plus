#include "ui/Screen.h"

#include "ui/ChatElement.h"
#include "ui/MinimapElement.h"
#include "ui/PageCheck.h"
#include "ui/RmlPage.h"
#include "ui/SecretElement.h"

#include <RmlUi/Core.h>
#include <RmlUi/Core/ElementText.h>
#include <RmlUi/Core/ElementUtilities.h>
#include <RmlUi/Core/Elements/ElementFormControlInput.h>
#include <RmlUi/Core/Elements/ElementFormControlTextArea.h>
#include <RmlUi/Core/EventListener.h>
#include <RmlUi/Core/Math.h>
#include <RmlUi/Core/PropertyDefinition.h>
#include <RmlUi/Core/StreamMemory.h>
#include <RmlUi/Core/StringUtilities.h>
#include <RmlUi/Core/StyleSheetSpecification.h>
#include <RmlUi/Core/SystemInterface.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <format>
#include <functional>
#include <iterator>
#include <limits>
#include <map>
#include <set>
#include <type_traits>
#include <utility>

namespace patella::ui {

class TPartElement final : public Rml::Element, public IMoving {
public:
	explicit TPartElement(const Rml::String &Tag) : Element(Tag) {}

	// What the client knows it by; empty: it has none yet.
	[[nodiscard]] std::string Name() const { return GetTagName() == "map" ? "map" : GetAttribute<Rml::String>("name", ""); }
	void DrawNow() override;

	class TScreenCore *Screen = nullptr; // that has drawn it

protected:
	void OnRender() override
	{
		if (TRmlPage *const Page = RunningPage()) Page->DrawPart(*this);
	}
};

namespace {

constexpr const char *Gone = "the element is gone";
constexpr const char *NoMemory = "no memory";
constexpr std::size_t MaxEvents = 1000; // not taken yet
constexpr int MaxSelection = 1 << 20;   // behind the last letter of any text
constexpr std::size_t MaxWrongs = 100;  // problems of what had waited; not taken yet

// The events that a script can listen to, and RmlUi's names for them.
struct TKind {
	std::string_view Name, Its;
};
constexpr std::array<TKind, 16> Kinds{{{"click", "click"}, {"rightclick", "rightclick"}, {"bothclick", "bothclick"}, {"doubleclick", "dblclick"}, {"mousedown", "mousedown"}, {"mouseup", "mouseup"}, {"mouseover", "mouseover"},
	{"mouseout", "mouseout"}, {"dragstart", "dragstart"}, {"drag", "drag"}, {"dragend", "dragend"}, {"partpress", "partpress"}, {"resize", ""}, {"move", ""}, {"change", "change"}, {"key", "key"}}}; // RmlUi tells a new box to documents only

std::string KindOf(const Rml::Event &Event)
{
	const auto Found = std::ranges::find(Kinds, std::string_view(Event.GetType()), &TKind::Its);
	return Found != Kinds.end() ? std::string(Found->Name) : Event.GetType();
}

TModifiers HeldIn(const Rml::Event &Event)
{
	return {.Shift = Event.GetParameter("shift_key", false), .Alt = Event.GetParameter("alt_key", false), .Control = Event.GetParameter("ctrl_key", false)};
}

// The first of Its and all in it, in the order of the tree, that Test is true for; null: none.
template <typename TTest> Rml::Element *FirstIn(Rml::Element &Its, const TTest &Test)
{
	if (Test(Its)) return &Its;
	for (int Index = 0; Index < Its.GetNumChildren(); ++Index)
		if (Rml::Element *const Found = FirstIn(*Its.GetChild(Index), Test)) return Found;
	return nullptr;
}

bool IsPart(const Rml::Element &Its) { return Its.GetTagName() == "part" || Its.GetTagName() == "map"; }
std::string PartName(const Rml::Element &Its) { return IsPart(Its) ? static_cast<const TPartElement &>(Its).Name() : std::string(); }

// None for a scroll bar: that is the page's, though it is inside of what scrolls.
const Rml::Element *SlotAround(const Rml::Element *Its)
{
	while (Its != nullptr && !Its->HasAttribute("slot")) {
		if (Its->GetTagName() == "scrollbarvertical" || Its->GetTagName() == "scrollbarhorizontal") return nullptr;
		Its = Its->GetParentNode();
	}
	return Its;
}

// As it is drawn, on whole pixels; none: it is hidden.
std::optional<TArea> AreaOf(Rml::Element &Its, Rml::BoxArea Which)
{
	if (!Its.IsVisible(true)) return std::nullopt;
	Rml::Vector2f Place = Its.GetAbsoluteOffset(Which), Size = Its.GetBox().GetSize(Which);
	Rml::Math::SnapToPixelGrid(Place, Size);
	return TArea{static_cast<int>(Place.x), static_cast<int>(Place.y), static_cast<int>(Size.x), static_cast<int>(Size.y)};
}

bool IsSame(const TArea &A, const TArea &B) { return A.x == B.x && A.y == B.y && A.Width == B.Width && A.Height == B.Height; }

float ZIndexOf(Rml::Element &Its)
{
	const Rml::Property *const Value = Its.GetProperty(Rml::PropertyId::ZIndex);
	return Value != nullptr && Value->unit == Rml::Unit::NUMBER ? Value->Get<float>() : 0;
}

class TPartInstancer final : public Rml::ElementInstancer {
public:
	Rml::ElementPtr InstanceElement(Rml::Element *, const Rml::String &Tag, const Rml::XMLAttributes &) override { return Rml::ElementPtr(new TPartElement(Tag)); }
	void ReleaseElement(Rml::Element *Element) override { delete Element; }
};

} // namespace

Rml::ElementInstancer &PartInstancer()
{
	static TPartInstancer Result;
	return Result;
}

// The screen itself. TScreen below stands before it: it holds back what is asked for while IParts is called.
class TScreenCore final : public TRmlPage, private Rml::EventListener {
public:
	using TLater = std::function<std::vector<std::string>(TScreenCore &)>; // answers with the problems

	explicit TScreenCore(IParts &Its) : TRmlPage("", "the screen", TPageKind::Screen), Parts(&Its) {}
	~TScreenCore() override { Close(); } // RmlUi knows this as a listener
	[[nodiscard]] std::string Start();

	std::string Update() override;
	void Draw(IPainter &Painter, int x, int y, patella::platform::TEdgeRect Clip) override;
	void DrawPart(TPartElement &Its) override;
	void DrawPartNow(TPartElement &Its);

	[[nodiscard]] bool IsBusy() const { return Busy; }
	void Later(TLater Job) { Waiting.push_back(std::move(Job)); }
	void Abandon() { Waiting.clear(); }
	[[nodiscard]] TNode NextNode() { return ++LastNode; }

	ISecrets *GetSecrets() override { return Secrets; }
	void SetSecrets(ISecrets *Its)
	{
		Secrets = Its;
		Do([] {});
	}
	void SetParts(IParts &Its)
	{
		Parts = &Its;
		IsAnew = true;
	}
	std::expected<TNode, std::string> Load(const TPageSource &Source, TNode Parent, TNode Number);
	std::expected<TNode, std::string> Create(const std::string &Tag, TNode Parent, TNode Number);
	std::string Remove(TNode Node);
	std::string SetText(TNode Node, const std::string &Text);
	std::string SetClass(TNode Node, const std::string &Class, bool On);
	std::string SetStyle(TNode Node, const std::string &Style, const std::string &Value);
	std::string SetAttribute(TNode Node, const std::string &Attribute, const std::string &Value);
	std::string RemoveAttribute(TNode Node, const std::string &Attribute);
	std::string Listen(TNode Node, std::string_view Kind);
	std::string ToFront(TNode Node);
	std::string ScrollTo(TNode Node, int y, int Height);
	[[nodiscard]] TNode Find(TNode Inside, std::string_view Id);
	[[nodiscard]] TNode Parent(TNode Node);
	[[nodiscard]] bool IsThere(TNode Node) const { return ElementOf(Node) != nullptr; }
	[[nodiscard]] bool HasPart(std::string_view Its) const { return !PartIsThere(std::string(Its)).empty(); }
	[[nodiscard]] std::optional<TArea> Box(TNode Node) const;
	[[nodiscard]] std::string PartAt(int x, int y, bool IsBelowGrip);
	[[nodiscard]] std::optional<THelpArea> HelpAt(int x, int y);
	[[nodiscard]] std::optional<TArea> HelpArea(std::string_view Which) const;
	[[nodiscard]] std::optional<std::uint32_t> CreatureAt(int x, int y);
	[[nodiscard]] std::string SlotAt(int x, int y, bool IsBelowGrip);
	[[nodiscard]] std::optional<TMinimapAt> MinimapAt(int x, int y, bool IsBelowGrip);
	[[nodiscard]] std::optional<TChatAt> ChatAt(int x, int y, bool IsBelowGrip) { return TChatInstancer::At(TopAt(x, y, IsBelowGrip), x, y); }
	[[nodiscard]] std::string SelectedChat(std::string_view Channel) const { return Context == nullptr ? std::string() : PageChats().Selected(*Context, Channel); }
	void SelectChat(std::string_view Channel)
	{
		Do([&] { PageChats().SelectAll(*Context, Channel); });
	}
	[[nodiscard]] Rml::Element *TopAt(int x, int y, bool IsBelowGrip)
	{
		Rml::Element *const Top = ElementAt(x, y);
		return IsBelowGrip ? BelowGrip(Top, x, y) : Top;
	}
	void SetState(const std::string &Class, bool On);
	[[nodiscard]] int TextWidth(TNode Node, std::string_view Text) const;
	[[nodiscard]] std::string Cursor() const { return CursorName; }
	void PartPressed(int x, int y);
	std::string SetFront(TNode Node);
	[[nodiscard]] bool HasFront() const { return Front.get() != nullptr; }
	std::string Focus(TNode Node, bool IsAll);
	void Text(std::string_view Utf8) override;
	void SetIdleKeys(bool IsOn)
	{
		HasIdleKeys = IsOn;
		TendIdleField();
	}
	[[nodiscard]] bool IsTyping() const { return Idle && TextField() == Idle.get(); }
	[[nodiscard]] Rml::ElementFormControlInput *IdleField() const { return rmlui_dynamic_cast<Rml::ElementFormControlInput *>(Idle.get()); }
	[[nodiscard]] std::string IdleText() const { return IdleField() == nullptr ? std::string() : IdleField()->GetValue(); }
	bool SetIdleText(const std::string &Text);
	[[nodiscard]] std::optional<bool> IdleFieldAt(int x, int y);
	[[nodiscard]] bool HasTextFocus() const override { return TextField() != nullptr && !IsTyping(); }
	void KeyPress(TPageKey Key, bool Shift, bool Control) override;
	std::vector<TNodeEvent> TakeNodeEvents() { return std::exchange(Events, {}); }
	std::vector<std::string> TakeMessages() override;

private:
	struct TNodeEntry {
		Rml::ObserverPtr<Rml::Element> Element;
		std::set<std::string, std::less<>> Listens;
		TArea Box; // where it listens to "resize" or "move"
	};
	// While one lives, what RmlUi says is heard for one call alone.
	class TAlone {
	public:
		TAlone(TScreenCore &Its, std::string_view FileName) : Screen(Its), Before(std::exchange(Its.Messages, TMessages(std::string(FileName), Its.Files))) {}
		~TAlone() { Screen.Messages = std::move(Before); }
		TAlone(const TAlone &) = delete;
		TAlone &operator=(const TAlone &) = delete;

	private:
		TScreenCore &Screen;
		TMessages Before;
	};
	// While one lives, Its is true.
	class TWhile {
	public:
		explicit TWhile(bool &ItsFlag) : Flag(ItsFlag), Before(std::exchange(ItsFlag, true)) {}
		~TWhile() { Flag = Before; }
		TWhile(const TWhile &) = delete;
		TWhile &operator=(const TWhile &) = delete;

	private:
		bool &Flag, Before;
	};
	// What the elements of a file have before they are put in.
	struct TFound {
		std::map<std::string, Rml::Element *> Parts;
		std::set<std::string> Braces; // texts with "{{"
	};

	// Job gets the element and answers with a problem; what RmlUi says about it counts more.
	template <typename TJob> std::string Change(TNode Node, TJob Job)
	{
		if (!Problem.empty()) return Problem;
		Rml::Element *const Its = ElementOf(Node);
		if (Its == nullptr) return Gone;
		const TAlone Alone(*this, {});
		std::string Result;
		Do([&] { Result = Job(*Its); });
		if (!Problem.empty()) return Problem;
		const std::vector<std::string> Found = Messages.Take();
		return Found.empty() ? Result : FirstOf(Found);
	}
	// IParts is called; what it throws ends here. False: it threw.
	template <typename TJob> bool Call(TJob Job)
	{
		const TPause Pause;
		try {
			Job();
			return true;
		} catch (...) {
			return false;
		}
	}

	[[nodiscard]] Rml::Element *ElementOf(TNode Node) const;
	[[nodiscard]] TNode Known(Rml::Element *Its) const;
	TNode Give(Rml::Element &Its, TNode Number = 0);
	[[nodiscard]] std::string CatchUp();
	[[nodiscard]] std::string Look(Rml::Element &Its, int Depth, TFound &Out) const;
	[[nodiscard]] static std::string Unread(Rml::Element &Its, const std::set<std::string> &Braces);
	[[nodiscard]] std::string PartIsThere(const std::string &PartName, const Rml::Element *Except = nullptr) const;
	std::string Put(const std::shared_ptr<TPageFile> &File, const std::string &Text, Rml::Element &Into, TNode Number);
	void AddSheet(const std::shared_ptr<TPageFile> &File, std::string Head, Rml::SharedPtr<Rml::StyleSheetContainer> Rules, int Number);
	[[nodiscard]] static std::vector<Rml::Element *> ElementsOf(const TPageFile &File, Rml::Element &Parent);
	void TakeOut(const TPageFile &File, Rml::Element &Parent);
	void Sweep();
	void PlaceParts();
	void TellBoxes();
	void RunWaiting();
	void Report(std::string Wrong);
	void AddEvent(TNodeEvent Its);

	void SendKey(Rml::Element &To, const std::string &Word);
	void FrontKey(TPageKey Key, bool Shift, bool Control);
	[[nodiscard]] bool AsksForSecrets();
	void NextField(bool IsBack);
	void TendIdleField();
	[[nodiscard]] bool ChatKey(TPageKey Key);
	void Settled() override;
	void Answer(const TPageFile &File, const std::string &Action, Rml::Event &Event, const Rml::VariantList &Arguments) override;
	void ProcessEvent(Rml::Event &Event) override;

	IParts *Parts;
	ISecrets *Secrets = nullptr;
	unsigned SecretsSeen = 0;
	bool IsAnew = false;                                                      // Parts is new: it knows nothing yet
	std::map<std::string, Rml::ObserverPtr<Rml::Element>, std::less<>> Named; // the parts by their names
	std::map<std::string, std::optional<TArea>, std::less<>> Told;            // to Parts

	Rml::ObserverPtr<Rml::Element> Idle; // the field with "idle-keys"
	bool HasIdleKeys = false;
	bool IsCaretLate = false; // a field that has had no layout has no place for it
	[[nodiscard]] bool IsIdleChange(const Rml::Event &Event) const { return Event.GetId() == Rml::EventId::Change && Idle && Event.GetTargetElement() == Idle.get(); }

	TNode LastNode = 0;
	std::map<TNode, TNodeEntry> Nodes;
	std::map<const Rml::Element *, TNode> ByElement; // may be of an element that is gone, whose place another one has
	std::map<int, TNode> Loads;                      // by the number of the file
	std::vector<TNodeEvent> Events;

	bool Busy = false;       // the client's parts are at work
	bool IsQuiet = false;    // Parts isn't called after this update
	bool IsRemoving = false; // elements that go tell nothing
	std::vector<TLater> Waiting;
	std::vector<std::string> Wrongs; // of what had waited; not yet taken
	// The last event with a named action, and the element that had it.
	unsigned AnsweredIn = 0;
	Rml::EventId Answered{};
	const Rml::Element *AnsweredFor = nullptr, *AnsweredBy = nullptr;
};

void TPartElement::DrawNow()
{
	if (Screen != nullptr) Screen->DrawPartNow(*this);
}

std::string TScreenCore::Start()
{
	if (!MakeContext("screen-" + std::to_string(NextFileNumber()))) return std::format("{}: there is no memory for it", What);
	Do([this] {
		Document = Context->CreateDocument("body");
		if (Document == nullptr) return;
		Document->SetStyleSheetContainer(AllStyles());
		Document->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
		(void)Context->Update();
	});
	if (!Problem.empty()) return Problem;
	return Document == nullptr ? std::format("{} can't be made", What) : std::string();
}

// ---- Elements and their numbers ----

Rml::Element *TScreenCore::ElementOf(TNode Node) const
{
	const auto Found = Nodes.find(Node);
	return Found != Nodes.end() ? Found->second.Element.get() : nullptr;
}

// 0: it has no number.
TNode TScreenCore::Known(Rml::Element *Its) const
{
	const auto Found = ByElement.find(Its);
	return Found != ByElement.end() && ElementOf(Found->second) == Its ? Found->second : 0;
}

TNode TScreenCore::Give(Rml::Element &Its, TNode Number)
{
	if (const TNode Old = Known(&Its); Old != 0) return Old;
	if (Number == 0) Number = NextNode();
	Nodes[Number].Element = Its.GetObserverPtr();
	ByElement.insert_or_assign(&Its, Number);
	return Number;
}

TNode TScreenCore::Find(TNode Inside, std::string_view Id)
{
	Rml::Element *const First = Inside == 0 ? Document : ElementOf(Inside);
	if (First == nullptr || Id.empty()) return 0;
	std::vector<Rml::Element *> Places{First};
	const auto Load = std::ranges::find(Loads, Inside, [](const auto &Its) { return Its.second; });
	if (Load != Loads.end() && First->GetParentNode() != nullptr) Places = ElementsOf(*Files.at(Load->first), *First->GetParentNode());
	for (Rml::Element *const Place : Places)
		if (Rml::Element *const Found = FirstIn(*Place, [Id](const Rml::Element &Its) { return Its.GetId() == Id; })) return Give(*Found);
	return 0;
}

TNode TScreenCore::Parent(TNode Node)
{
	Rml::Element *const Its = ElementOf(Node), *const Outer = Its == nullptr ? nullptr : Its->GetParentNode();
	return Outer == nullptr || Outer == Document ? 0 : Give(*Outer);
}

std::optional<TArea> TScreenCore::Box(TNode Node) const
{
	Rml::Element *const Its = ElementOf(Node);
	return Its != nullptr && Problem.empty() ? AreaOf(*Its, Rml::BoxArea::Border) : std::nullopt;
}

std::string TScreenCore::PartAt(int x, int y, bool IsBelowGrip)
{
	const Rml::Element *const Its = TopAt(x, y, IsBelowGrip);
	return Its != nullptr ? PartName(*Its) : std::string();
}

std::optional<THelpArea> TScreenCore::HelpAt(int x, int y)
{
	for (Rml::Element *Its = BelowGrip(ElementAt(x, y, true), x, y); Its != nullptr; Its = Its->GetParentNode()) {
		if (!Its->HasAttribute("help")) continue;
		const std::optional<TArea> Area = AreaOf(*Its, Rml::BoxArea::Border);
		return Area ? std::optional(THelpArea{Its->GetAttribute<Rml::String>("help", ""), *Area}) : std::nullopt;
	}
	return std::nullopt;
}

std::optional<TArea> TScreenCore::HelpArea(std::string_view Which) const
{
	if (Document == nullptr || !Problem.empty()) return std::nullopt;
	std::optional<TArea> Result;
	(void)FirstIn(*Document, [&](Rml::Element &Its) {
		if (Its.HasAttribute("help") && Its.GetAttribute<Rml::String>("help", "") == Which) Result = AreaOf(Its, Rml::BoxArea::Border);
		if (Result) Result->Width -= static_cast<int>(Its.GetElementScroll()->GetScrollbarSize(Rml::ElementScroll::VERTICAL));
		return Result.has_value();
	});
	return Result;
}

std::optional<std::uint32_t> TScreenCore::CreatureAt(int x, int y)
{
	const Rml::Element *Its = ElementAt(x, y);
	while (Its != nullptr && !Its->HasAttribute("creature")) Its = Its->GetParentNode();
	if (Its == nullptr) return std::nullopt;
	const std::string Text = Its->GetAttribute<Rml::String>("creature", "");
	std::uint32_t Id = 0;
	const auto [End, Error] = std::from_chars(Text.data(), Text.data() + Text.size(), Id);
	return Error == std::errc() && End == Text.data() + Text.size() && Id != 0 ? std::optional(Id) : std::nullopt;
}

std::string TScreenCore::SlotAt(int x, int y, bool IsBelowGrip)
{
	const Rml::Element *const Its = SlotAround(TopAt(x, y, IsBelowGrip));
	return Its != nullptr ? Its->GetAttribute<Rml::String>("slot", "") : std::string();
}

std::optional<TMinimapAt> TScreenCore::MinimapAt(int x, int y, bool IsBelowGrip)
{
	Rml::Element *const Its = TopAt(x, y, IsBelowGrip);
	const std::optional<TMinimapView> View = Its != nullptr ? MinimapOf(*Its) : std::nullopt;
	const std::optional<TArea> Area = View ? AreaOf(*Its, Rml::BoxArea::Content) : std::nullopt;
	if (!Area || x < Area->x || y < Area->y || x >= Area->x + (std::min)(Area->Width, MaxMinimapSize) || y >= Area->y + (std::min)(Area->Height, MaxMinimapSize)) return std::nullopt;
	return TMinimapAt{*View, {Area->x, Area->y, (std::min)(Area->Width, MaxMinimapSize), (std::min)(Area->Height, MaxMinimapSize)}};
}

void TScreenCore::SetState(const std::string &Class, bool On)
{
	if (Document == nullptr || Document->IsClassSet(Class) == On) return;
	Do([&] { Document->SetClass(Class, On); });
}

int TScreenCore::TextWidth(TNode Node, std::string_view Its) const
{
	Rml::Element *const Element = ElementOf(Node);
	return Element != nullptr && Problem.empty() ? Rml::ElementUtilities::GetStringWidth(Element, Rml::String(Its)) : 0;
}

void TScreenCore::PartPressed(int x, int y)
{
	Do([&] {
		Rml::Element *const Its = Context->GetElementAtPoint({static_cast<float>(x), static_cast<float>(y)});
		if (Its != nullptr && (IsPart(*Its) || SlotAround(Its) != nullptr || MinimapOf(*Its))) (void)Its->DispatchEvent("partpress", {{"mouse_x", Rml::Variant(x)}, {"mouse_y", Rml::Variant(y)}});
	});
}

// ---- The keyboard ----

// After every click and with every update: it has the keyboard where nothing else wants it.
void TScreenCore::TendIdleField()
{
	if (HasFront()) { // what is selected in it stays under a menu, which may be for that
		if (Idle && !HasIdleKeys && Context->GetFocusElement() == Idle.get()) Do([&] { Idle->Blur(); });
		return;
	}
	Rml::Element *const Field = Idle.get(), *const Now = TextField();
	if (Field == nullptr || (Now != nullptr && Now != Field)) return;
	const bool Wants = HasIdleKeys && !Field->HasAttribute("disabled") && Field->IsVisible(true);
	if (Wants == (Now == Field)) return;
	Do([&] {
		if (!Wants) return Field->Blur();
		(void)Field->Focus();
		if (auto *const Its = std::exchange(IsCaretLate, false) ? IdleField() : nullptr) Its->SetSelectionRange(MaxSelection, MaxSelection);
	});
}

bool TScreenCore::SetIdleText(const std::string &Text)
{
	Rml::ElementFormControlInput *const Field = IdleField();
	if (Field == nullptr) return false;
	Do([&] {
		Field->SetValue(Text);
		Field->SetSelectionRange(MaxSelection, MaxSelection);
		IsCaretLate = Field != TextField();
	});
	return true;
}

std::optional<bool> TScreenCore::IdleFieldAt(int x, int y)
{
	const Rml::Element *Its = ElementAt(x, y);
	while (Its != nullptr && Its != Idle.get()) Its = Its->GetParentNode();
	auto *const Field = Its == nullptr ? nullptr : rmlui_dynamic_cast<Rml::ElementFormControlInput *>(Idle.get());
	if (Field == nullptr || Field->HasAttribute("disabled")) return std::nullopt;
	Rml::String Selected;
	Field->GetSelection(nullptr, nullptr, &Selected);
	return !Selected.empty();
}

// Ctrl+A, C and X: whether they were for the lines of the chat. They are where something of them is selected, or the field is empty.
bool TScreenCore::ChatKey(TPageKey Key)
{
	if (Key == TPageKey::A) {
		const auto *const Field = rmlui_dynamic_cast<Rml::ElementFormControlInput *>(Idle.get());
		const bool IsEmpty = !IsTyping() || Field == nullptr || Field->GetValue().empty();
		Do([&] {
			PageChats().ClearSelections(*Context);
			if (IsEmpty) PageChats().SelectShown(*Context);
		});
		return IsEmpty;
	}
	if ((Key != TPageKey::C && Key != TPageKey::X) || Context == nullptr) return false;
	const std::string Text = PageChats().Selected(*Context);
	if (!Text.empty() && Key == TPageKey::C) Rml::GetSystemInterface()->SetClipboardText(Text);
	return !Text.empty();
}

std::string TScreenCore::SetFront(TNode Node)
{
	Rml::Element *const Its = ElementOf(Node);
	if (Node != 0 && Its == nullptr) return Gone;
	if (Its == Front.get()) return {};
	Do([&] {
		EndMouse();
		Front = Its != nullptr ? Its->GetObserverPtr() : Rml::ObserverPtr<Rml::Element>();
		Rml::Element *const Now = Context->GetFocusElement();
		if (Its != nullptr && Now != nullptr && Now != Document && Now != Idle.get() && !IsInFront(Now)) Now->Blur();
	});
	TendIdleField();
	return Problem;
}

std::string TScreenCore::Focus(TNode Node, bool IsAll)
{
	return Change(Node, [&](Rml::Element &Its) -> std::string {
		if (!IsInFront(&Its)) return "something else is in front";
		(void)Its.Focus();
		if (TextField() != &Its) return "it is no text field that can have the keyboard";
		if (IsSecret(Its)) EndSecret(Its);
		const auto Put = [IsAll](auto &Field) { Field.SetSelectionRange(IsAll ? 0 : MaxSelection, MaxSelection); };
		if (auto *const Field = rmlui_dynamic_cast<Rml::ElementFormControlInput *>(&Its)) Put(*Field);
		if (auto *const Field = rmlui_dynamic_cast<Rml::ElementFormControlTextArea *>(&Its)) Put(*Field);
		return {};
	});
}

void TScreenCore::SendKey(Rml::Element &To, const std::string &Word)
{
	Do([&] {
		BeginPress();
		(void)To.DispatchEvent("key", {{"value", Rml::Variant(Rml::String(Word))}});
	});
}

// The rest of the page has no keys: not with RmlUi's own Tab, which also stops at buttons.
void TScreenCore::NextField(bool IsBack)
{
	std::vector<Rml::Element *> Fields;
	(void)FirstIn(*Front.get(), [&](Rml::Element &Its) {
		const bool IsField = Its.GetTagName() == "textarea" || IsSecret(Its) || (Its.GetTagName() == "input" && Its.IsClassSet("text"));
		if (IsField && !Its.HasAttribute("disabled") && Its.IsVisible(true)) Fields.push_back(&Its);
		return false;
	});
	const auto Now = std::ranges::find(Fields, TextField());
	if (Now == Fields.end()) return;
	const auto Place = static_cast<std::size_t>(Now - Fields.begin());
	Do([&] { (void)Fields[(Place + (IsBack ? Fields.size() - 1 : 1)) % Fields.size()]->Focus(); });
}

void TScreenCore::FrontKey(TPageKey Key, bool Shift, bool Control)
{
	constexpr std::array Words{"Escape", "Return", "", "Tab", "Backspace", "Delete", "Left", "Right", "Up", "Down", "Home", "End", "PageUp", "PageDown"};
	constexpr std::array OfTheFront{TPageKey::Escape, TPageKey::Return, TPageKey::Up, TPageKey::Down, TPageKey::PageUp, TPageKey::PageDown};
	Rml::Element *Field = TextField();
	if (Field != nullptr && Key == TPageKey::Tab) return NextField(Shift);
	if (Field != nullptr && AsksForSecrets() && !IsSecret(*Field)) Field = nullptr; // it gets nothing of a paste, either
	const bool IsFields = Field != nullptr && (Field->GetTagName() == "textarea" && !Field->HasAttribute("readonly") ? Key != TPageKey::Escape : !std::ranges::contains(OfTheFront, Key));
	if (IsFields) return TRmlPage::KeyPress(Key, Shift, Control);
	const auto Index = static_cast<std::size_t>(Key);
	if (Control || Index >= Words.size() || Key == TPageKey::HeldReturn) return;
	SendKey(*Front.get(), Key == TPageKey::Tab && Shift ? "Shift+Tab" : Words[Index]);
}

// While the client asks for the password, letters go nowhere else: the player may take any field for the one that asks.
bool TScreenCore::AsksForSecrets() { return GetSecrets() != nullptr && GetSecrets()->Text("password") != nullptr; }

void TScreenCore::Text(std::string_view Utf8)
{
	if (AsksForSecrets() && (TextField() == nullptr || !IsSecret(*TextField()))) return;
	if (HasFront() && TextField() == nullptr) return SendKey(*Front.get(), std::string(Utf8));
	TRmlPage::Text(Utf8);
}

void TScreenCore::KeyPress(TPageKey Key, bool Shift, bool Control)
{
	if (!HasFront() && AsksForSecrets()) return;
	if (HasFront()) return FrontKey(Key, Shift, Control);
	Rml::Element *const Field = Idle.get();
	if (HasTextFocus() || Field == nullptr || !Field->IsVisible(true)) return TRmlPage::KeyPress(Key, Shift, Control);
	if (Control && ChatKey(Key)) return;
	const char *const Word = Key == TPageKey::Tab ? (Shift ? "Shift+Tab" : "Tab") : !IsTyping() ? nullptr
		: Key == TPageKey::Return                                                               ? "Return"
		: Key == TPageKey::Up                                                                   ? "Up"
		: Key == TPageKey::Down                                                                 ? "Down"
																								: nullptr;
	if (Word == nullptr) return TRmlPage::KeyPress(Key, Shift, Control);
	Do([&] {
		if (Key == TPageKey::Return) BeginPress();
		Rml::Dictionary Sent{{"value", Rml::Variant(Rml::String(Word))}};
		if (Key != TPageKey::Tab) {
			std::string Text = IdleText();
			std::erase(Text, '\x7F'); // a paste may bring it
			Sent["text"] = Rml::Variant(Rml::String(Text));
		}
		(void)Field->DispatchEvent("key", Sent);
		// At once, and not when a module has heard of it: the next letter may come before.
		if (auto *const Its = Key == TPageKey::Return ? IdleField() : nullptr) Its->SetValue("");
	});
}

// ---- Files ----

// What was asked for before is worked out: a mistake in it isn't the next file's.
std::string TScreenCore::CatchUp()
{
	const TWhile Quiet(IsQuiet);
	return TRmlPage::Update();
}

std::string TScreenCore::PartIsThere(const std::string &Its, const Rml::Element *Except) const
{
	const auto Found = Named.find(Its);
	if (Found == Named.end() || !Found->second || Found->second.get() == Except) return {};
	return std::format("the part \"{}\" is on the screen already", Its);
}

// Depth: how many elements are around it, or will be.
std::string TScreenCore::Look(Rml::Element &Its, int Depth, TFound &Out) const
{
	if (Depth > MaxDepth + 2) return std::format("elements may be at most {} deep inside each other", MaxDepth);
	if (const auto *const Text = rmlui_dynamic_cast<const Rml::ElementText *>(&Its); Text != nullptr && Text->GetText().contains("{{")) Out.Braces.insert(Text->GetText());
	// Of a list there is only the text of what will be in its rows.
	const std::string Rows = Its.GetAttribute<Rml::String>("rmlui-inner-rml", "");
	for (std::size_t Pos = 0; Pos < Rows.size();) {
		const std::size_t End = (std::min)(Rows.find('<', Pos), Rows.size());
		if (std::string Text = Rml::StringUtilities::DecodeRml(Rows.substr(Pos, End - Pos)); Text.contains("{{")) Out.Braces.insert(std::move(Text));
		Pos = (std::min)(Rows.find('>', End), Rows.size() - 1) + 1;
	}
	if (IsPart(Its)) {
		const std::string Part = PartName(Its);
		if (Part.empty()) return "a <part> has no name";
		if (std::string Wrong = PartIsThere(Part); !Wrong.empty()) return Wrong;
		if (!Out.Parts.emplace(Part, &Its).second) return std::format("the part \"{}\" is on the screen already", Part);
	}
	for (int Index = 0; Index < Its.GetNumChildren(); ++Index)
		if (std::string Wrong = Look(*Its.GetChild(Index), Depth + 1, Out); !Wrong.empty()) return Wrong;
	return {};
}

// A text that is as it was in the file, though it names a value.
std::string TScreenCore::Unread(Rml::Element &Its, const std::set<std::string> &Braces)
{
	if (const auto *const Text = rmlui_dynamic_cast<const Rml::ElementText *>(&Its); Text != nullptr && Braces.contains(Text->GetText())) return std::format("\"{}\" shows no value", CutText(Text->GetText()));
	for (int Index = 0; Index < Its.GetNumChildren(); ++Index)
		if (std::string Wrong = Unread(*Its.GetChild(Index), Braces); !Wrong.empty()) return Wrong;
	return {};
}

// A window that is opened again brings its styles once.
void TScreenCore::AddSheet(const std::shared_ptr<TPageFile> &File, std::string Head, Rml::SharedPtr<Rml::StyleSheetContainer> Rules, int Number)
{
	if (Rules == nullptr) return;
	const auto IsAsHere = [&File, &Head](const TSheet &Sheet) {
		const TPageFile &Other = *Sheet.File;
		if (Other.Source.FileName != File->Source.FileName || Sheet.Text != Head) return false;
		const auto HasSame = [&](const std::string &Path) {
			const std::string There = Other.Prefix + std::string(File->Inside(Path));
			if (const auto Style = File->Opened.find(Path); Style != File->Opened.end()) {
				const auto Its = Other.Opened.find(There);
				return Its != Other.Opened.end() && Its->second == Style->second;
			}
			return Other.Source.Read(Other.Inside(There)) == File->Source.Read(File->Inside(Path));
		};
		return std::ranges::all_of(File->Joined, HasSame);
	};
	if (std::ranges::any_of(Sheets, IsAsHere)) return;
	Sheets.push_back({File, std::move(Head), std::move(Rules), Number});
	Count.Rules += Number;
	Document->SetStyleSheetContainer(AllStyles());
}

std::vector<Rml::Element *> TScreenCore::ElementsOf(const TPageFile &File, Rml::Element &Parent)
{
	std::vector<Rml::Element *> Result;
	const std::string Model = File.Whole();
	for (int Index = 0; Index < Parent.GetNumChildren(); ++Index) {
		Rml::Element *const Its = Parent.GetChild(Index);
		if (Its->GetAttribute<Rml::String>("data-model", "") == Model) Result.push_back(Its);
	}
	return Result;
}

// The file's elements get their model, with all of its values and actions, before they are put in: RmlUi binds an element once,
// when it comes to its parent. Empty: they are there.
std::string TScreenCore::Put(const std::shared_ptr<TPageFile> &File, const std::string &Text, Rml::Element &Into, TNode Number)
{
	const TAlone Alone(*this, File->Source.FileName);
	const std::string Model = File->Whole();
	std::string Wrong;
	TFound Found;
	Rml::Element *First = nullptr;
	bool IsInTime = true;
	Do([&] {
		Bind(*File, Model);
		(void)ReadData();
		const int Rules = Count.Rules;
		Rml::StreamMemory Stream(reinterpret_cast<const Rml::byte *>(Text.data()), Text.size());
		Stream.SetSourceURL(Model);
		const Rml::ElementPtr Its = Rml::Factory::InstanceDocumentStream(nullptr, &Stream, "body");
		const int Own = std::exchange(Count.Rules, Rules) - Rules; // they count when they are there
		auto *const Page = rmlui_dynamic_cast<Rml::ElementDocument *>(Its.get());
		IsInTime = !Deadline->Passed();
		if (!IsInTime) return;
		if (Page == nullptr) {
			Wrong = "it can't be read";
			return;
		}
		int Depth = 1;
		for (const Rml::Element *Above = Into.GetParentNode(); Above != nullptr; Above = Above->GetParentNode()) ++Depth;
		for (int Index = 0; Index < Page->GetNumChildren() && Wrong.empty(); ++Index) {
			Rml::Element &Child = *Page->GetChild(Index);
			if (First == nullptr && Child.GetTagName() != "#text") First = &Child;
			Wrong = Look(Child, Depth, Found);
		}
		if (Wrong.empty() && First == nullptr) Wrong = "its <body> has no element";
		if (!Wrong.empty()) return;
		AddSheet(File, HeadOf(Text), StylesOf(*Page), Own);
		while (Page->GetNumChildren() > 0) {
			Rml::ElementPtr Child = Page->RemoveChild(Page->GetChild(0));
			Child->SetAttribute("data-model", Model);
			(void)Into.AppendChild(std::move(Child));
		}
		(void)Context->Update();
		IsInTime = !Deadline->Passed();
	});
	Rml::Factory::ClearStyleSheetCache();
	if (!Problem.empty()) return Problem;
	std::vector<std::string> Said = Messages.Take();
	FindPictures(*File, Said);
	const std::string &FileName = File->Source.FileName;
	if (!Said.empty()) return FirstOf(Said);
	if (!IsInTime) return std::format("{} takes too long", FileName);
	if (Wrong.empty() && Count.Elements > 2 * Count.MostElements()) Wrong = Count.TooManyElements();
	for (Rml::Element *const One : ElementsOf(*File, Into))
		if (Wrong.empty()) Wrong = Unread(*One, Found.Braces);
	if (!Wrong.empty()) return std::format("{}: {}", FileName, Wrong);
	for (const auto &[Part, Element] : Found.Parts) Named.insert_or_assign(Part, Element->GetObserverPtr());
	Loads.emplace(File->Number, Give(*First, Number));
	for (Rml::Element *const One : ElementsOf(*File, Into))
		if (Rml::Element *const Field = FirstIn(*One, [](const Rml::Element &Its) { return Its.HasAttribute("idle-keys"); })) Idle = Field->GetObserverPtr();
	return {};
}

std::expected<TNode, std::string> TScreenCore::Load(const TPageSource &Source, TNode Parent, TNode Number)
{
	if (std::string Wrong = CatchUp(); !Wrong.empty()) return std::unexpected(std::move(Wrong));
	Rml::Element *const Into = Parent == 0 ? Document : ElementOf(Parent);
	if (Into == nullptr) return std::unexpected(Gone);
	const int LateBefore = Late;
	std::shared_ptr<TPageFile> File;
	std::string Wrong;
	try {
		File = AddFile(Source);
		const auto Text = ReadWhole(*File);
		Wrong = Text ? Put(File, *Text, *Into, Number) : Text.error();
		if (Wrong.empty()) return Number;
	} catch (const std::exception &) {
		Wrong = NoMemory;
	}
	// All is as it was before.
	if (File != nullptr) TakeOut(*File, *Into);
	Late = LateBefore;
	return std::unexpected(std::move(Wrong));
}

void TScreenCore::TakeOut(const TPageFile &File, Rml::Element &Parent)
{
	const TWhile Removing(IsRemoving);
	Do([&] {
		for (Rml::Element *const Its : ElementsOf(File, Parent)) (void)Parent.RemoveChild(Its);
		if (!Loads.contains(File.Number) && std::erase_if(Sheets, [&](const TSheet &Sheet) {
				if (Sheet.File.get() != &File) return false;
				Count.Rules -= Sheet.Number;
				return true;
			}) > 0) Document->SetStyleSheetContainer(AllStyles());
		Sweep();
	});
}

// What belonged to elements that are gone. Inside of Do. The styles of a file stay for the next time.
void TScreenCore::Sweep()
{
	std::erase_if(Nodes, [](const auto &Its) { return !Its.second.Element; });
	std::erase_if(ByElement, [this](const auto &Its) { return !Nodes.contains(Its.second); });
	std::erase_if(Loads, [this](const auto &Its) { return !Nodes.contains(Its.second); });
	for (auto Its = Files.begin(); Its != Files.end();) {
		const std::shared_ptr<TPageFile> File = Its->second;
		if (Loads.contains(File->Number)) {
			++Its;
			continue;
		}
		if (File->Model) (void)Context->RemoveDataModel(File->Whole());
		File->Model = {};
		File->Fields.clear();
		if (std::ranges::contains(Sheets, File, &TSheet::File)) {
			++Its;
			continue;
		}
		for (const std::string &Path : File->Textures) (void)Rml::ReleaseTexture(Path);
		Its = Files.erase(Its);
	}
}

// ---- One element ----

std::expected<TNode, std::string> TScreenCore::Create(const std::string &Tag, TNode Parent, TNode Number)
{
	constexpr std::array<std::string_view, 8> Refused{"rml", "html", "head", "body", "title", "link", "style", "script"};
	if (!Problem.empty()) return std::unexpected(Problem);
	Rml::Element *const Into = Parent == 0 ? Document : ElementOf(Parent);
	if (Into == nullptr) return std::unexpected(Gone);
	const bool IsName = !Tag.empty() && Tag.size() <= 64 && Tag[0] >= 'a' && Tag[0] <= 'z' && std::ranges::all_of(Tag, [](char Letter) { return (Letter >= 'a' && Letter <= 'z') || (Letter >= '0' && Letter <= '9') || Letter == '-'; });
	if (!IsName || std::ranges::contains(Refused, std::string_view(Tag))) return std::unexpected(std::format("there can be no element \"{}\"", Tag.substr(0, 64)));
	if (Tag == "map")
		if (std::string Wrong = PartIsThere("map"); !Wrong.empty()) return std::unexpected(std::move(Wrong));
	const TAlone Alone(*this, {});
	Rml::Element *Its = nullptr;
	Do([&] {
		if (Rml::ElementPtr New = Rml::Factory::InstanceElement(Into, Tag, Tag, {})) Its = Into->AppendChild(std::move(New));
		if (Its == nullptr) return;
		(void)Give(*Its, Number);
		if (Tag == "map") Named.insert_or_assign(Tag, Its->GetObserverPtr());
	});
	if (!Problem.empty()) return std::unexpected(Problem);
	if (Its != nullptr) return Number;
	const std::vector<std::string> Found = Messages.Take();
	return std::unexpected(Found.empty() ? std::format("<{}> can't be made", Tag) : FirstOf(Found));
}

std::string TScreenCore::Remove(TNode Node)
{
	if (!Problem.empty()) return Problem;
	Rml::Element *const Its = ElementOf(Node);
	if (Its == nullptr) return Gone;
	Rml::Element &Parent = *Its->GetParentNode();
	if (const auto Load = std::ranges::find(Loads, Node, [](const auto &One) { return One.second; }); Load != Loads.end()) {
		const std::shared_ptr<TPageFile> File = Files.at(Load->first);
		TakeOut(*File, Parent);
		return Problem;
	}
	const TWhile Removing(IsRemoving);
	return Change(Node, [&](Rml::Element &) {
		(void)Parent.RemoveChild(Its);
		Sweep();
		return std::string();
	});
}

// RmlUi reads "&amp;" also in a text that is no RML.
static std::string Shown(const std::string &Text)
{
	std::string Its;
	for (const char Letter : CutText(Text)) {
		Its.push_back(Letter);
		if (Letter == '&') Its += "amp;";
	}
	return Its;
}

std::string TScreenCore::SetText(TNode Node, const std::string &Text)
{
	return Change(Node, [&](Rml::Element &Its) -> std::string {
		// Most texts are changed again and again.
		auto *Only = Its.GetNumChildren() == 1 ? rmlui_dynamic_cast<Rml::ElementText *>(Its.GetChild(0)) : nullptr;
		if (Only != nullptr && !Only->HasAttribute("data-text") && !Text.empty()) {
			Only->SetText(Shown(Text));
			return {};
		}
		if (Count.Elements > Count.MostElements()) return Count.TooManyElements();
		{
			const TWhile Removing(IsRemoving);
			while (Its.GetNumChildren() > 0) (void)Its.RemoveChild(Its.GetChild(0));
			Sweep();
		}
		if (!Text.empty()) (void)Its.AppendChild(Document->CreateTextNode(Shown(Text)));
		return {};
	});
}

std::string TScreenCore::SetClass(TNode Node, const std::string &Class, bool On)
{
	return Change(Node, [&](Rml::Element &Its) {
		Its.SetClass(Class, On);
		return std::string();
	});
}

std::string TScreenCore::SetStyle(TNode Node, const std::string &Style, const std::string &Value)
{
	std::string Result = Change(Node, [&](Rml::Element &Its) -> std::string {
		using TKnown = Rml::StyleSheetSpecification;
		if (!Style.starts_with("--") && TKnown::GetPropertyId(Style) == Rml::PropertyId::Invalid && TKnown::GetShorthandId(Style) == Rml::ShorthandId::Invalid) return std::format("no style is named {}", Style);
		if (Value.empty()) Its.RemoveProperty(Style);
		else (void)Its.SetProperty(Style, Value);
		return {};
	});
	if (Result.starts_with("Syntax error")) return std::format("\"{}\" can't be the value of {}", Value, Style);
	return Result;
}

// RmlUi reads them only when the element comes to its parent, or they would run something. The type of an outfit is its number.
static bool IsOfFile(const Rml::Element &Its, const std::string &Attribute)
{
	return Attribute.starts_with("data-") || Attribute.starts_with("on") || (Attribute == "type" && Its.GetTagName() != "outfit");
}

std::string TScreenCore::SetAttribute(TNode Node, const std::string &Attribute, const std::string &Value)
{
	return Change(Node, [&](Rml::Element &Its) -> std::string {
		if (Attribute.empty()) return "an attribute has a name";
		if (IsOfFile(Its, Attribute)) return std::format("{} can only be in a file", Attribute);
		const bool IsName = Attribute == "name" && Its.GetTagName() == "part";
		if (IsName) {
			if (std::string Wrong = PartIsThere(Value, &Its); !Wrong.empty()) return Wrong;
			const std::string Old = PartName(Its);
			Rml::ObserverPtr<Rml::Element> Weak = Its.GetObserverPtr();
			if (!Value.empty()) Named.insert_or_assign(Value, std::move(Weak));
			if (Old != Value) Named.erase(Old);
		}
		Its.SetAttribute(Attribute, Value);
		if (auto *const Field = rmlui_dynamic_cast<Rml::ElementFormControlInput *>(&Its); Field != nullptr && Attribute == "value" && &Its == Idle.get()) Field->SetSelectionRange(MaxSelection, MaxSelection); // the caret to its end
		return {};
	});
}

std::string TScreenCore::RemoveAttribute(TNode Node, const std::string &Attribute)
{
	if (Attribute == "name") return SetAttribute(Node, Attribute, {});
	return Change(Node, [&](Rml::Element &Its) -> std::string {
		if (IsOfFile(Its, Attribute)) return std::format("{} can only be in a file", Attribute);
		Its.RemoveAttribute(Attribute);
		return {};
	});
}

std::string TScreenCore::Listen(TNode Node, std::string_view Kind)
{
	return Change(Node, [&](Rml::Element &Its) -> std::string {
		const auto Found = std::ranges::find(Kinds, Kind, &TKind::Name);
		if (Found == Kinds.end()) {
			std::string All;
			for (const TKind &Known : Kinds) All.append(All.empty() ? "" : ", ").append(Known.Name);
			return std::format("there is no event \"{}\"; there are: {}", Kind.substr(0, 64), All);
		}
		TNodeEntry &Entry = Nodes.at(Node);
		if (!Entry.Listens.emplace(Kind).second) return {};
		if (Found->Its.empty()) Entry.Box = AreaOf(Its, Rml::BoxArea::Border).value_or(TArea{});
		else Its.AddEventListener(Rml::String(Found->Its), this);
		return {};
	});
}

std::string TScreenCore::ToFront(TNode Node)
{
	return Change(Node, [&](Rml::Element &Its) {
		const Rml::Element &Parent = *Its.GetParentNode();
		float Highest = -std::numeric_limits<float>::infinity();
		for (int Index = 0; Index < Parent.GetNumChildren(); ++Index)
			if (Rml::Element *const Other = Parent.GetChild(Index); Other != &Its) Highest = (std::max)(Highest, ZIndexOf(*Other));
		if (ZIndexOf(Its) <= Highest) (void)Its.SetProperty(Rml::PropertyId::ZIndex, Rml::Property(Highest + 1, Rml::Unit::NUMBER));
		return std::string();
	});
}

std::string TScreenCore::ScrollTo(TNode Node, int y, int Height)
{
	return Change(Node, [&](Rml::Element &Its) {
		Document->UpdateDocument(); // what was put into it just now counts, too
		const float Top = Its.GetScrollTop(), Seen = Its.GetClientHeight();
		const auto First = static_cast<float>(y), End = static_cast<float>(y + Height);
		if (First < Top)
			Its.SetScrollTop(First);
		else if (End > Top + Seen)
			Its.SetScrollTop(End - Seen);
		return std::string();
	});
}

// ---- Events. They are written down while RmlUi runs, and read later. ----

void TScreenCore::AddEvent(TNodeEvent Its)
{
	// Of a movement only the end counts.
	if (Its.Kind == "drag" && !Events.empty() && Events.back().Kind == "drag" && Events.back().Node == Its.Node && Its.Action.Name.empty() && Events.back().Action.Name.empty()) Events.back() = std::move(Its);
	else if (Events.size() < MaxEvents) Events.push_back(std::move(Its));
}

// Of the elements around the mouse only the innermost with a named action has it.
void TScreenCore::Answer(const TPageFile &File, const std::string &Action, Rml::Event &Event, const Rml::VariantList &Arguments)
{
	const auto Load = Loads.find(File.Number);
	if (IsRemoving || Load == Loads.end() || IsIdleChange(Event)) return;
	const Rml::Element *const For = Event.GetTargetElement(), *const By = Event.GetCurrentElement();
	if (AnsweredIn == Calls && AnsweredFor == For && Answered == Event.GetId() && AnsweredBy != By) return;
	AnsweredIn = Calls;
	Answered = Event.GetId();
	AnsweredFor = For;
	AnsweredBy = By;
	TNodeEvent Its{Load->second, KindOf(Event), Event.GetParameter<int>("mouse_x", 0), Event.GetParameter<int>("mouse_y", 0), {Action, {}, false, false}, HeldIn(Event)};
	for (const Rml::Variant &Argument : Arguments) Its.Action.Arguments.push_back(FromVariant(Argument));
	MarkPress(Its.Action, Event);
	AddEvent(std::move(Its));
}

// Of an element that listens.
void TScreenCore::ProcessEvent(Rml::Event &Event)
{
	try {
		const TNode Node = Known(Event.GetCurrentElement());
		if (IsRemoving || Node == 0 || IsIdleChange(Event)) return;
		const Rml::EventId Id = Event.GetId();
		// The mouse is still over it when it goes to another element inside; and what is dragged inside, such as a scroll bar, isn't it.
		constexpr std::array OfOneAlone{Rml::EventId::Mouseover, Rml::EventId::Mouseout, Rml::EventId::Dragstart, Rml::EventId::Drag, Rml::EventId::Dragend};
		if (std::ranges::contains(OfOneAlone, Id) && Event.GetTargetElement() != Event.GetCurrentElement()) return;
		TNodeEvent Its{Node, KindOf(Event), Event.GetParameter<int>("mouse_x", 0), Event.GetParameter<int>("mouse_y", 0), {}, HeldIn(Event)};
		if (const auto Value = Event.GetParameters().find("value"); (Id == Rml::EventId::Change || Event.GetType() == "key") && Value != Event.GetParameters().end()) Its.Action.Arguments.push_back(FromVariant(Value->second));
		if (const auto Text = Event.GetParameters().find("text"); Event.GetType() == "key" && Text != Event.GetParameters().end()) Its.Action.Arguments.push_back(FromVariant(Text->second));
		MarkPress(Its.Action, Event);
		AddEvent(std::move(Its));
	} catch (...) {
		// It is as if nothing had happened.
	}
}

void TScreenCore::TellBoxes()
{
	for (auto &[Node, Entry] : Nodes) {
		const bool WantsSize = Entry.Listens.contains("resize"), WantsPlace = Entry.Listens.contains("move");
		if (!Entry.Element || (!WantsSize && !WantsPlace)) continue;
		const auto Now = AreaOf(*Entry.Element.get(), Rml::BoxArea::Border);
		if (!Now) {
			Entry.Box = {}; // told when it is shown again
			continue;
		}
		const TArea Before = std::exchange(Entry.Box, *Now);
		if (WantsSize && (Now->Width != Before.Width || Now->Height != Before.Height)) AddEvent({Node, "resize", 0, 0, {}, {}});
		if (WantsPlace && (Now->x != Before.x || Now->y != Before.y)) AddEvent({Node, "move", 0, 0, {}, {}});
	}
}

// ---- The client's parts ----

void TScreenCore::PlaceParts()
{
	if (std::exchange(IsAnew, false)) Told.clear();
	std::erase_if(Named, [](const auto &Its) { return !Its.second; });
	std::vector<std::pair<std::string, std::optional<TArea>>> Changes;
	for (const auto &[Part, Area] : Told)
		if (!Named.contains(Part)) Changes.emplace_back(Part, std::nullopt);
	for (const auto &[Part, Element] : Named) {
		std::optional<TArea> Area = AreaOf(*Element.get(), Rml::BoxArea::Content);
		if (Area && (Area->Width <= 0 || Area->Height <= 0)) Area.reset();
		const auto Known = Told.find(Part);
		if (Known == Told.end() || Area.has_value() != Known->second.has_value() || (Area && !IsSame(*Area, *Known->second))) Changes.emplace_back(Part, Area);
	}
	const TWhile Working(Busy);
	for (const auto &[Part, Area] : Changes) {
		if (IsAnew) return;
		const auto Known = Told.find(Part);
		const bool IsNews = Known == Told.end() || Known->second || Area;
		if (IsNews && !Call([&] { Parts->Place(Part, Area); })) {
			Told.insert_or_assign(Part, TArea()); // no part is so small: it is told again
			Pending = 2;
		} else if (Named.contains(Part)) {
			Told.insert_or_assign(Part, Area);
		} else {
			Told.erase(Part);
		}
	}
}

void TScreenCore::DrawPart(TPartElement &Its)
{
	const auto Area = AreaOf(Its, Rml::BoxArea::Content);
	if (!Area) return;
	const TView Seen = PageDrawing().Visible();
	const auto Left = static_cast<float>(Area->x), Top = static_cast<float>(Area->y), Right = Left + static_cast<float>(Area->Width), Bottom = Top + static_cast<float>(Area->Height);
	const TView Room{(std::max)(Seen.Left, Left), (std::max)(Seen.Top, Top), (std::min)(Seen.Right, Right), (std::min)(Seen.Bottom, Bottom)};
	if (Room.Left >= Room.Right || Room.Top >= Room.Bottom) return;
	Its.Screen = this;
	try {
		PageDrawing().Draw(Its, Room);
	} catch (...) {
		PageDrawing().Miss();
	}
}

// The record is repeated: RmlUi isn't at work, and TDrawing keeps its own state meanwhile.
void TScreenCore::DrawPartNow(TPartElement &Its)
{
	if (IsAnew) return;
	const auto Start = std::chrono::steady_clock::now();
	(void)Call([&] {
		const auto Area = AreaOf(Its, Rml::BoxArea::Content);
		const std::string Part = Its.Name();
		if (!Area || Part.empty()) return;
		const TView Seen = PageDrawing().Visible();
		const Rml::Vector2i Corner = PageDrawing().Corner();
		const patella::platform::TEdgeRect Clip{Corner.x + (std::max)(static_cast<int>(Seen.Left), Area->x), Corner.y + (std::max)(static_cast<int>(Seen.Top), Area->y),
			Corner.x + (std::min)(static_cast<int>(Seen.Right), Area->x + Area->Width), Corner.y + (std::min)(static_cast<int>(Seen.Bottom), Area->y + Area->Height)};
		Parts->Draw(Part, {Corner.x + Area->x, Corner.y + Area->y, Area->Width, Area->Height}, Clip);
	});
	// The picture's time has it, but it isn't the screen's.
	SpentMs -= std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - Start).count();
}

// ---- The picture ----

void TScreenCore::Settled()
{
	if (IsQuiet) return;
	try {
		TellBoxes();
		PlaceParts();
	} catch (...) {
		Pending = 2; // no memory: once more
	}
}

std::string TScreenCore::Update()
{
	if (Busy) return {};
	if (IsAnew) Pending = 2;
	TendIdleField();
	if (Secrets != nullptr && std::exchange(SecretsSeen, Secrets->Changes()) != Secrets->Changes()) Do([] {}); // other stars
	const std::string Result = TRmlPage::Update();
	RunWaiting();
	return Result.empty() ? Problem : Result;
}

void TScreenCore::Draw(IPainter &Painter, int x, int y, patella::platform::TEdgeRect Clip)
{
	if (Busy) return;
	{
		const TWhile Drawing(Busy);
		TRmlPage::Draw(Painter, x, y, Clip);
	}
	RunWaiting();
}

void TScreenCore::RunWaiting()
{
	for (const TLater &Job : std::exchange(Waiting, {})) {
		try {
			for (std::string &Wrong : Job(*this))
				if (!Wrong.empty() && Wrong != Problem) Report(std::move(Wrong)); // Update tells the Problem
		} catch (...) {
			try {
				Report(NoMemory);
			} catch (...) {
				// Not even for that.
			}
		}
	}
}

// Not one of the page's own messages: nobody else tells it, so that it comes even if it has come before.
void TScreenCore::Report(std::string Wrong)
{
	if (Wrongs.size() < MaxWrongs) Wrongs.push_back(std::move(Wrong));
}

std::vector<std::string> TScreenCore::TakeMessages()
{
	std::vector<std::string> Result = TRmlPage::TakeMessages();
	try {
		Result.reserve(Result.size() + Wrongs.size());
		std::ranges::move(Wrongs, std::back_inserter(Result));
		Wrongs.clear();
	} catch (...) {
		// They wait for the next time.
	}
	return Result;
}

// ---- What the others see ----

namespace {

using TText = const std::string &;

class TScreen final : public IScreen {
public:
	explicit TScreen(std::shared_ptr<TScreenCore> Its) : Core(std::move(Its)) {}
	~TScreen() override { Core->Abandon(); } // a picture or an update that is running keeps the rest

	const std::string &Title() const override { return Core->Title(); }
	void SetSize(int Width, int Height) override
	{
		(void)Ask<bool>([=](TScreenCore &Its, TText, TText) { return Its.SetSize(Width, Height), true; });
	}
	std::vector<std::string> Restyle() override
	{
		return Ask<std::vector<std::string>>([](TScreenCore &Its, TText, TText) { return Its.Restyle(); });
	}
	int ContentHeight() override
	{
		return Look<int>([](TScreenCore &Its) { return Its.IsBusy() ? 0 : Its.ContentHeight(); });
	}
	std::string Update() override
	{
		const std::shared_ptr<TScreenCore> Its = Core; // it may be destroyed meanwhile
		try {
			return Its->Update();
		} catch (...) {
			return NoMemory;
		}
	}
	void Draw(IPainter &Painter, int x, int y, patella::platform::TEdgeRect Clip) override
	{
		const std::shared_ptr<TScreenCore> Its = Core;
		try {
			Its->Draw(Painter, x, y, Clip);
		} catch (...) {
			// Something is missing in this picture.
		}
	}

	bool MouseMove(int x, int y) override
	{
		return Ask<bool>([=](TScreenCore &Its, TText, TText) { return Its.MouseMove(x, y); });
	}
	bool LeftButtonDown(int x, int y, TModifiers Held) override
	{
		return Ask<bool>([=](TScreenCore &Its, TText, TText) { return Its.LeftButtonDown(x, y, Held); });
	}
	bool LeftButtonUp(int x, int y, TModifiers Held) override
	{
		return Ask<bool>([=](TScreenCore &Its, TText, TText) { return Its.LeftButtonUp(x, y, Held); });
	}
	bool RightButtonUp(int x, int y, TModifiers Held) override
	{
		return Ask<bool>([=](TScreenCore &Its, TText, TText) { return Its.RightButtonUp(x, y, Held); });
	}
	bool Click(int x, int y) override
	{
		return Ask<bool>([=](TScreenCore &Its, TText, TText) { return Its.Click(x, y); });
	}
	void BothButtonsUp(int x, int y) override
	{
		(void)Ask<bool>([=](TScreenCore &Its, TText, TText) { return Its.BothButtonsUp(x, y), true; });
	}
	void DropItem(int x, int y, int Id, int Count) override
	{
		(void)Ask<bool>([=](TScreenCore &Its, TText, TText) { return Its.DropItem(x, y, Id, Count), true; });
	}
	bool MouseWheel(int x, int y, int Direction) override
	{
		return Ask<bool>([=](TScreenCore &Its, TText, TText) { return Its.MouseWheel(x, y, Direction); });
	}
	void MouseLeave() override
	{
		(void)Ask<bool>([](TScreenCore &Its, TText, TText) { return Its.MouseLeave(), true; });
	}
	std::string TooltipAt(int x, int y) override { return Core->TooltipAt(x, y); }

	bool HasTextFocus() const override { return Core->HasTextFocus(); }
	void KeyPress(TPageKey Key, bool Shift, bool Control) override
	{
		(void)Ask<bool>([=](TScreenCore &Its, TText, TText) { return Its.KeyPress(Key, Shift, Control), true; });
	}
	void Text(std::string_view Utf8) override
	{
		(void)Ask<bool>([](TScreenCore &Its, TText What, TText) { return Its.Text(What), true; }, Utf8);
	}
	void LeaveText() override
	{
		(void)Ask<bool>([](TScreenCore &Its, TText, TText) { return Its.LeaveText(), true; });
	}

	std::vector<TPageAction> TakeActions() override { return {}; }
	std::vector<std::string> TakeMessages() override { return Core->TakeMessages(); }
	double TakeSpentMs() override { return Core->TakeSpentMs(); }

	void SetParts(IParts &Parts) override { Core->SetParts(Parts); }
	void SetSecrets(ISecrets *Secrets) override { Core->SetSecrets(Secrets); }
	std::expected<TNode, std::string> Load(const TPageSource &Source, TNode Parent) override
	{
		return Make([Parent](TScreenCore &Its, const TPageSource &File, TNode Number) { return Its.Load(File, Parent, Number); }, Source);
	}
	std::expected<TNode, std::string> Create(std::string_view Tag, TNode Parent) override
	{
		return Make([Parent](TScreenCore &Its, const std::string &Name, TNode Number) { return Its.Create(Name, Parent, Number); }, Tag);
	}
	std::string Remove(TNode Node) override
	{
		return Ask<std::string>([=](TScreenCore &Its, TText, TText) { return Its.Remove(Node); });
	}
	std::string SetText(TNode Node, std::string_view Text) override
	{
		return Ask<std::string>([=](TScreenCore &Its, TText What, TText) { return Its.SetText(Node, What); }, Text);
	}
	std::string SetClass(TNode Node, std::string_view Class, bool On) override
	{
		return Ask<std::string>([=](TScreenCore &Its, TText Name, TText) { return Its.SetClass(Node, Name, On); }, Class);
	}
	std::string SetStyle(TNode Node, std::string_view Name, std::string_view Value) override
	{
		return Ask<std::string>([=](TScreenCore &Its, TText Style, TText What) { return Its.SetStyle(Node, Style, What); }, Name, Value);
	}
	std::string SetAttribute(TNode Node, std::string_view Name, std::string_view Value) override
	{
		return Ask<std::string>([=](TScreenCore &Its, TText Attribute, TText What) { return Its.SetAttribute(Node, Attribute, What); }, Name, Value);
	}
	std::string RemoveAttribute(TNode Node, std::string_view Name) override
	{
		return Ask<std::string>([=](TScreenCore &Its, TText Attribute, TText) { return Its.RemoveAttribute(Node, Attribute); }, Name);
	}
	std::string Listen(TNode Node, std::string_view Kind) override
	{
		return Ask<std::string>([=](TScreenCore &Its, TText Event, TText) { return Its.Listen(Node, Event); }, Kind);
	}
	std::string ScrollTo(TNode Node, int y, int Height) override
	{
		return Ask<std::string>([=](TScreenCore &Its, TText, TText) { return Its.ScrollTo(Node, y, Height); });
	}
	std::string ToFront(TNode Node) override
	{
		return Ask<std::string>([=](TScreenCore &Its, TText, TText) { return Its.ToFront(Node); });
	}
	TNode Find(TNode Inside, std::string_view Id) override
	{
		return Look<TNode>([=](TScreenCore &Its) { return Its.Find(Inside, Id); });
	}
	TNode Parent(TNode Node) override
	{
		return Look<TNode>([=](TScreenCore &Its) { return Its.Parent(Node); });
	}
	bool IsThere(TNode Node) override { return Core->IsThere(Node); }
	[[nodiscard]] bool HasPart(std::string_view Name) const override { return Core->HasPart(Name); }
	std::optional<TArea> Box(TNode Node) override
	{
		return Look<std::optional<TArea>>([=](TScreenCore &Its) { return Its.Box(Node); });
	}
	std::string PartAt(int x, int y) override
	{
		return Look<std::string>([=](TScreenCore &Its) { return Its.PartAt(x, y, false); });
	}
	std::string PartBelowGrip(int x, int y) override
	{
		return Look<std::string>([=](TScreenCore &Its) { return Its.PartAt(x, y, true); });
	}
	std::optional<THelpArea> HelpAt(int x, int y) override
	{
		return Look<std::optional<THelpArea>>([=](TScreenCore &Its) { return Its.HelpAt(x, y); });
	}
	std::optional<TArea> HelpArea(std::string_view Name) override
	{
		return Look<std::optional<TArea>>([=](TScreenCore &Its) { return Its.HelpArea(Name); });
	}
	std::optional<std::uint32_t> CreatureAt(int x, int y) override
	{
		return Look<std::optional<std::uint32_t>>([=](TScreenCore &Its) { return Its.CreatureAt(x, y); });
	}
	std::string SlotAt(int x, int y, bool IsBelowGrip) override
	{
		return Look<std::string>([=](TScreenCore &Its) { return Its.SlotAt(x, y, IsBelowGrip); });
	}
	std::optional<TMinimapAt> MinimapAt(int x, int y, bool IsBelowGrip) override
	{
		return Look<std::optional<TMinimapAt>>([=](TScreenCore &Its) { return Its.MinimapAt(x, y, IsBelowGrip); });
	}
	std::optional<TChatAt> ChatAt(int x, int y, bool IsBelowGrip) override
	{
		return Look<std::optional<TChatAt>>([=](TScreenCore &Its) { return Its.ChatAt(x, y, IsBelowGrip); });
	}
	std::string SelectedChat(std::string_view Channel) override
	{
		return Look<std::string>([=](TScreenCore &Its) { return Its.SelectedChat(Channel); });
	}
	void SelectChat(std::string_view Channel) override
	{
		(void)Ask<bool>([](TScreenCore &Its, TText Which, TText) { return Its.SelectChat(Which), true; }, Channel);
	}
	void SetState(std::string_view Class, bool On) override
	{
		(void)Ask<bool>([On](TScreenCore &Its, TText Name, TText) { return Its.SetState(Name, On), true; }, Class);
	}
	int TextWidth(TNode Node, std::string_view Text) override
	{
		return Look<int>([=](TScreenCore &Its) { return Its.TextWidth(Node, Text); });
	}
	std::string Cursor() override
	{
		return Look<std::string>([](TScreenCore &Its) { return Its.Cursor(); });
	}
	void PartPressed(int x, int y) override
	{
		(void)Ask<bool>([=](TScreenCore &Its, TText, TText) { return Its.PartPressed(x, y), true; });
	}
	std::string SetFront(TNode Node) override
	{
		return Ask<std::string>([=](TScreenCore &Its, TText, TText) { return Its.SetFront(Node); });
	}
	bool HasFront() override { return Core->HasFront(); }
	std::string Focus(TNode Node, bool IsAll) override
	{
		return Ask<std::string>([=](TScreenCore &Its, TText, TText) { return Its.Focus(Node, IsAll); });
	}
	void SetIdleKeys(bool IsOn) override
	{
		(void)Ask<bool>([=](TScreenCore &Its, TText, TText) { return Its.SetIdleKeys(IsOn), true; });
	}
	bool IsTyping() override { return Core->IsTyping(); }
	std::string IdleText() override { return Core->IdleText(); }
	bool SetIdleText(std::string_view Text) override
	{
		return Ask<bool>([](TScreenCore &Its, TText First, TText) { return Its.SetIdleText(First); }, Text);
	}
	std::optional<bool> IdleFieldAt(int x, int y) override
	{
		return Look<std::optional<bool>>([=](TScreenCore &Its) { return Its.IdleFieldAt(x, y); });
	}
	std::vector<TNodeEvent> TakeNodeEvents() override { return Core->TakeNodeEvents(); }

private:
	// A change: at once, or when the client's parts have done their work. Job gets the texts as its own.
	template <typename TResult, typename TJob> TResult Ask(TJob Job, std::string_view First = {}, std::string_view Second = {})
	{
		constexpr bool HasProblem = std::is_same_v<TResult, std::string>;
		try {
			const std::string A(First), B(Second);
			if (!Core->IsBusy()) return Job(*Core, A, B);
			Core->Later([Job, A, B](TScreenCore &Its) -> std::vector<std::string> {
				if constexpr (HasProblem) return {Job(Its, A, B)};
				else if constexpr (std::is_same_v<TResult, std::vector<std::string>>) return Job(Its, A, B);
				else return (void)Job(Its, A, B), std::vector<std::string>();
			});
			return {};
		} catch (...) {
			if constexpr (HasProblem) return NoMemory;
			else return {};
		}
	}
	// A new element, from a copy of From.
	template <typename TJob, typename TFrom> std::expected<TNode, std::string> Make(TJob Job, const TFrom &From)
	{
		using TOwn = std::conditional_t<std::is_same_v<TFrom, std::string_view>, std::string, TFrom>;
		const TNode Number = Core->NextNode();
		try {
			const TOwn Its(From);
			if (!Core->IsBusy()) return Job(*Core, Its, Number);
			Core->Later([Job, Its, Number](TScreenCore &Screen) -> std::vector<std::string> {
				const auto Made = Job(Screen, Its, Number);
				if (Made) return {};
				return {Made.error()};
			});
			return Number;
		} catch (...) {
			return std::unexpected(NoMemory);
		}
	}
	// A question.
	template <typename TResult, typename TJob> TResult Look(TJob Job)
	{
		try {
			return Job(*Core);
		} catch (...) {
			return {};
		}
	}

	std::shared_ptr<TScreenCore> Core;
};

} // namespace

std::expected<std::unique_ptr<IScreen>, std::string> MakeScreen(IParts &Parts)
{
	try {
		if (!PagesRun()) return std::unexpected("there are no windows");
		auto Core = std::make_shared<TScreenCore>(Parts);
		if (std::string Problem = Core->Start(); !Problem.empty()) return std::unexpected(std::move(Problem));
		return std::make_unique<TScreen>(std::move(Core));
	} catch (...) {
		return std::unexpected(NoMemory);
	}
}

} // namespace patella::ui

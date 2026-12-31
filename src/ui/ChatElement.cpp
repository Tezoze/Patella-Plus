#include "ui/ChatElement.h"

#include "types/Cp1252.h"
#include "ui/Fonts.h"
#include "ui/Screen.h"

#include <RmlUi/Core/ComputedValues.h>
#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/Event.h>
#include <RmlUi/Core/StringUtilities.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <deque>
#include <iterator>
#include <map>
#include <ranges>
#include <tuple>
#include <utility>

namespace patella::ui {

namespace {

constexpr int NextIndent = 10; // of all but the first line of a text
constexpr TPageFont Font = TPageFont::Smooth;
const Rml::Colourb SelectionColor(128, 128, 128);

bool IsBlank(char Letter) { return Letter == ' ' || (Letter >= '\t' && Letter <= '\r'); }

// "say:#f0f000; private:#60f8f8". What can't be read is left out.
std::map<std::string, Rml::Colourb, std::less<>> ColorsIn(const std::string &Text)
{
	std::map<std::string, Rml::Colourb, std::less<>> Result;
	Rml::StringList Entries;
	Rml::StringUtilities::ExpandString(Entries, Text, ';');
	for (const std::string &Entry : Entries) {
		const std::size_t Colon = Entry.find(':');
		if (Colon == std::string::npos) continue;
		const std::string Value = Rml::StringUtilities::StripWhitespace(Entry.substr(Colon + 1));
		unsigned Number = 0;
		if (Value.size() != 7 || Value[0] != '#') continue;
		if (const auto [End, Error] = std::from_chars(Value.data() + 1, Value.data() + 7, Number, 16); Error != std::errc() || End != Value.data() + 7) continue;
		Result.insert_or_assign(Rml::StringUtilities::StripWhitespace(Entry.substr(0, Colon)), Rml::Colourb(static_cast<Rml::byte>(Number >> 16), static_cast<Rml::byte>(Number >> 8 & 255), static_cast<Rml::byte>(Number & 255)));
	}
	return Result;
}

} // namespace

std::vector<TChatPart> BreakChatLine(std::string_view Bytes, int Width, bool IsFlat, const std::function<int(std::string_view, int)> &Fitting)
{
	std::vector<TChatPart> Result;
	const int Size = static_cast<int>(Bytes.size());
	int Start = 0, Indent = 0;
	for (bool IsLast = false; !IsLast;) {
		const int Room = Fitting(Bytes.substr(static_cast<std::size_t>(Start)), Width - Indent);
		const int End = (std::min)(Size, Start + (std::max)(Room, 1)); // one at least, or it would never end
		int Pos = Start, Blank = -1;
		for (; Pos < End; ++Pos) {
			const char Letter = Bytes[static_cast<std::size_t>(Pos)];
			if (IsBlank(Letter)) Blank = Pos;
			if (Letter == '\n') break;
		}
		IsLast = Pos == Size;
		const int Length = (IsLast || Blank == -1 ? Pos : Blank) - Start;
		if (Length > 0) Result.push_back({Start, Length, Indent});
		Start = IsLast || Blank == -1 ? Pos : Blank + 1;
		Indent = IsFlat ? 0 : NextIndent;
	}
	return Result;
}

class TChatElement final : public Rml::Element {
public:
	TChatElement(const Rml::String &Tag, TChatInstancer &By) : Element(Tag), Maker(By) { By.All.push_back(this); }
	~TChatElement() override { std::erase(Maker.All, this); }
	TChatElement(const TChatElement &) = delete;
	TChatElement &operator=(const TChatElement &) = delete;

	// A place in the texts: a line's number, and a byte in it.
	struct TPlace {
		int Id = 0, Offset = 0;
		auto operator<=>(const TPlace &) const = default;
	};

	[[nodiscard]] const std::string &GetChannel() const { return Channel; }

	[[nodiscard]] bool HasNews()
	{
		TChatState Now = State;
		std::vector<TChatLine> New;
		(void)Maker.Pictures.ChatLines(Channel, Now, New);
		return Now != State || FontVersion != Maker.Fonts.GetVersion(0);
	}

	void Take()
	{
		NoteView();
		TChatState Now = State;
		std::vector<TChatLine> New;
		if (!Maker.Pictures.ChatLines(Channel, Now, New)) Now = {};
		if (Now != State) {
			Add(Now, New);
			// One in the middle has gone.
			if (static_cast<int>(Lines.size()) != Now.Count) {
				New.clear();
				Now = {};
				State = {};
				if (!Maker.Pictures.ChatLines(Channel, Now, New)) Now = {};
				Lines.clear();
				Add(Now, New);
			}
			State = Now;
			LimitSelection();
		}
		if (const int Version = Maker.Fonts.GetVersion(0); FontVersion != Version) {
			FontVersion = Version;
			BreakAll();
		}
		SetHeight();
	}

	[[nodiscard]] bool Fit()
	{
		const TBox Now = View();
		if (Now.Width == Width && Now.Height == Height) return false;
		if (std::exchange(Width, Now.Width) != Now.Width) BreakAll();
		Height = Now.Height;
		SetHeight();
		return true;
	}

	// The box may be at its end only now that its height is another.
	void Follow()
	{
		Rml::Element *const Box = GetParentNode();
		if (Box == nullptr) return;
		const int Below = IsAtEnd ? 0 : (std::min)(PartsBelow(Bottom), Hidden());
		const float Wanted = static_cast<float>((Hidden() - Below) * LineHeight());
		if (IsAtEnd || Below != LinesBelow()) Box->SetScrollTop(Wanted);
	}

	[[nodiscard]] std::optional<TPlace> PlaceAt(int x, int y)
	{
		const TBox Box = View();
		x = std::clamp(x - Box.Left, 0, Box.Width);
		y = std::clamp(y - Box.Top, 0, Box.Height);
		std::optional<TPlace> Result;
		ForSeen([&](const TLine &Line, const TChatPart &Part, int Top, int High) {
			if (y < Top || y > Top + High) return true;
			const int Room = (std::max)(x - Part.Indent, 0);
			Result = {Line.Id, Part.Start + (std::min)(Maker.Fonts.Fitting(Font, Line.Bytes.substr(static_cast<std::size_t>(Part.Start)), Room), Part.Length)};
			return false;
		});
		if (!Result && !Lines.empty()) Result = {Lines.front().Id, 0}; // above all
		return Result;
	}

	void ClearSelection() { From = To = {}; }
	void SelectAll()
	{
		if (Lines.empty()) return;
		From = {Lines.front().Id, 0};
		To = {Lines.back().Id, static_cast<int>(Lines.back().Bytes.size())};
	}
	[[nodiscard]] std::string Selected() const
	{
		const auto [First, Last] = std::minmax(From, To);
		std::string Result;
		if (First == Last) return Result;
		for (const TLine &Line : Lines) {
			if (Line.Id < First.Id || Line.Id > Last.Id) continue;
			const auto Start = static_cast<std::size_t>(Line.Id == First.Id ? First.Offset : 0);
			const std::size_t End = Line.Id == Last.Id ? static_cast<std::size_t>(Last.Offset) : Line.Bytes.size();
			Result += Line.Bytes.substr(Start, End - Start);
			if (Line.Id != Last.Id) Result += '\n';
		}
		return text::Cp1252ToUtf8(Result);
	}

protected:
	void OnAttributeChange(const Rml::ElementAttributes &Changed) override
	{
		Element::OnAttributeChange(Changed);
		if (Changed.find("colors") != Changed.end()) Colors = ColorsIn(GetAttribute<Rml::String>("colors", ""));
		if (Changed.find("channel") == Changed.end()) return;
		std::string New = GetAttribute<Rml::String>("channel", "");
		if (New == Channel) return;
		Channel = std::move(New);
		Lines.clear();
		State = {};
		Parts = 0;
		ClearSelection();
		IsAtEnd = true;
		IsNew = true;
	}

	void ProcessDefaultAction(Rml::Event &Event) override
	{
		Element::ProcessDefaultAction(Event);
		const Rml::EventId Id = Event.GetId();
		if (Id != Rml::EventId::Mousedown && Id != Rml::EventId::Drag && Id != Rml::EventId::Dblclick) return;
		if (Id == Rml::EventId::Mousedown && Event.GetParameter<int>("button", 0) != 0) return;
		const std::optional<TPlace> At = PlaceAt(Event.GetParameter<int>("mouse_x", 0), Event.GetParameter<int>("mouse_y", 0));
		if (!At) return;
		if (Id == Rml::EventId::Dblclick) {
			SelectWord(*At);
			return;
		}
		if (Id == Rml::EventId::Mousedown) From = *At;
		if (From.Id != 0) To = *At;
	}

	void OnRender() override
	{
		try {
			Render();
		} catch (...) {
			Maker.Drawing.Miss();
		}
	}

private:
	struct TLine {
		int Id;
		std::string Bytes; // Windows-1252: each is a letter
		std::string Kind;
		bool IsFlat;
		std::vector<TChatPart> Parts;
	};
	struct TBox {
		int Left = 0, Top = 0, Width = 0, Height = 0;
	};

	[[nodiscard]] int LineHeight() const { return (std::max)(Maker.Fonts.LineHeight(Font), 1); }
	[[nodiscard]] int LastHeight() const { return Maker.Fonts.LetterHeight(Font); }

	// What the player sees of the lines: this one's width, and the height of the box around it.
	[[nodiscard]] TBox View()
	{
		Rml::Element *const Box = GetParentNode();
		if (Box == nullptr) return {};
		const Rml::Vector2f Its = GetAbsoluteOffset(Rml::BoxArea::Content).Round();
		const float Above = Box->GetBox().GetEdge(Rml::BoxArea::Padding, Rml::BoxEdge::Top), Below = Box->GetBox().GetEdge(Rml::BoxArea::Padding, Rml::BoxEdge::Bottom);
		return {static_cast<int>(Its.x), static_cast<int>(std::round(Box->GetAbsoluteOffset(Rml::BoxArea::Padding).y + Above)), static_cast<int>(std::round(GetBox().GetSize().x)), static_cast<int>(std::round(Box->GetClientHeight() - Above - Below))};
	}

	// How many have no room above the last one.
	[[nodiscard]] int Hidden() const
	{
		const int Fitting = Height < LastHeight() ? 0 : 1 + (Height - LastHeight()) / LineHeight();
		return (std::max)(Parts - (std::max)(Fitting, 1), 0);
	}
	// How many are below the view, by the box.
	[[nodiscard]] int LinesBelow()
	{
		Rml::Element *const Box = GetParentNode();
		if (Box == nullptr) return 0;
		return std::clamp(Hidden() - static_cast<int>(std::lround(Box->GetScrollTop() / static_cast<float>(LineHeight()))), 0, Hidden());
	}

	// Before anything changes: what is at the bottom of the view.
	void NoteView()
	{
		if (std::exchange(IsNew, false)) return;
		const int Below = LinesBelow();
		IsAtEnd = Below == 0;
		if (IsAtEnd) return;
		ForSeen([&](const TLine &Line, const TChatPart &Part, int, int) {
			Bottom = {Line.Id, Part.Start};
			return false;
		});
	}
	[[nodiscard]] int PartsBelow(TPlace Its) const
	{
		int Result = 0;
		for (const TLine &Line : Lines)
			if (Line.Id >= Its.Id) Result += static_cast<int>(std::ranges::count_if(Line.Parts, [&](const TChatPart &Part) { return TPlace{Line.Id, Part.Start} > Its; }));
		return Result;
	}

	// From the last line that is seen upwards, each with its place in the view, as long as Job answers true.
	template <typename TJob> void ForSeen(TJob Job)
	{
		int Skip = LinesBelow(), Top = View().Height;
		bool IsFirst = true;
		for (const TLine &Line : std::ranges::reverse_view(Lines)) {
			if (Skip >= static_cast<int>(Line.Parts.size())) {
				Skip -= static_cast<int>(Line.Parts.size());
				continue;
			}
			for (const TChatPart &Part : std::ranges::reverse_view(Line.Parts)) {
				if (Skip > 0) {
					--Skip;
					continue;
				}
				const int High = std::exchange(IsFirst, false) ? LastHeight() : LineHeight();
				Top -= High;
				if (Top < 0 || !Job(Line, Part, Top, High)) return;
			}
		}
	}

	void Break(TLine &Line)
	{
		Parts -= static_cast<int>(Line.Parts.size());
		Line.Parts = BreakChatLine(Line.Bytes, Width, Line.IsFlat, [this](std::string_view Bytes, int Room) { return Maker.Fonts.Fitting(Font, Bytes, Room); });
		Parts += static_cast<int>(Line.Parts.size());
	}
	void BreakAll()
	{
		for (TLine &Line : Lines) Break(Line);
	}

	void Add(const TChatState &Now, std::vector<TChatLine> &New)
	{
		if (Now.Version != State.Version) {
			Lines.clear();
			ClearSelection(); // its places were in the other texts
		}
		while (!Lines.empty() && Lines.front().Id < Now.First) Lines.pop_front();
		Parts = 0;
		for (const TLine &Line : Lines) Parts += static_cast<int>(Line.Parts.size());
		for (TChatLine &One : New) {
			Lines.push_back({One.Id, text::Utf8ToCp1252(One.Text), std::move(One.Kind), One.IsFlat, {}});
			if (Width > 0) Break(Lines.back());
		}
	}

	// A line of it has gone at the top: it begins at the first one that is left.
	void LimitSelection()
	{
		if (Lines.empty() || (std::max)(From, To).Id < Lines.front().Id) return ClearSelection();
		for (TPlace *Place : {&From, &To})
			if (Place->Id < Lines.front().Id) *Place = {Lines.front().Id, 0};
	}

	void SetHeight()
	{
		const int Wanted = Height + Hidden() * LineHeight();
		if (std::exchange(SetTo, Wanted) != Wanted) (void)SetProperty(Rml::PropertyId::Height, Rml::Property(static_cast<float>(Wanted), Rml::Unit::PX));
	}

	void SelectWord(TPlace At)
	{
		const auto Line = std::ranges::find(Lines, At.Id, &TLine::Id);
		if (Line == Lines.end()) return;
		const auto Part = std::ranges::find_if(Line->Parts, [&](const TChatPart &One) { return At.Offset >= One.Start && At.Offset <= One.Start + One.Length; });
		if (Part == Line->Parts.end()) return;
		const auto IsLetter = [&](int Pos) { return !IsBlank(Line->Bytes[static_cast<std::size_t>(Pos)]); };
		int Start = At.Offset, End = At.Offset;
		while (Start > Part->Start && IsLetter(Start - 1)) --Start;
		while (End < Part->Start + Part->Length && IsLetter(End)) ++End;
		From = {At.Id, Start};
		To = {At.Id, End};
	}

	void Render()
	{
		const TBox Box = View();
		const float Opacity = std::clamp(GetComputedValues().opacity(), 0.F, 1.F);
		const auto [First, Last] = std::minmax(From, To);
		TQuads Marks, Letters(Maker.Fonts.Image(Font));
		ForSeen([&, First = First, Last = Last](const TLine &Line, const TChatPart &Part, int Top, int High) {
			const std::string_view Text = std::string_view(Line.Bytes).substr(static_cast<std::size_t>(Part.Start), static_cast<std::size_t>(Part.Length));
			const auto x = static_cast<float>(Box.Left + Part.Indent), y = static_cast<float>(Box.Top + Top);
			// The part of it that is selected.
			const int Start = First.Id > Line.Id ? Part.Length : First.Id == Line.Id ? std::clamp(First.Offset - Part.Start, 0, Part.Length)
																					 : 0;
			const int End = Last.Id < Line.Id ? 0 : Last.Id == Line.Id ? std::clamp(Last.Offset - Part.Start, 0, Part.Length)
																	   : Part.Length;
			if (First != Last && Start < End) {
				const auto Before = static_cast<float>(Maker.Fonts.Width(Font, Text.substr(0, static_cast<std::size_t>(Start))));
				const auto Wide = static_cast<float>(Maker.Fonts.Width(Font, Text.substr(static_cast<std::size_t>(Start), static_cast<std::size_t>(End - Start))));
				Marks.Add(x + Before, y, Wide, static_cast<float>(High), SelectionColor.ToPremultiplied(Opacity));
			}
			const auto Color = Colors.find(Line.Kind);
			Maker.Fonts.AddBytes(Letters, Font, x, y, Text, (Color == Colors.end() ? GetComputedValues().color() : Color->second).ToPremultiplied(Opacity));
			return true;
		});
		Maker.Drawing.Draw(Marks);
		Maker.Drawing.Draw(Letters);
	}

	TChatInstancer &Maker;
	std::string Channel;
	std::map<std::string, Rml::Colourb, std::less<>> Colors;
	std::deque<TLine> Lines;
	TChatState State;
	int Parts = 0; // of all the lines
	int FontVersion = 0;
	int Width = 0, Height = 0; // that the parts and the element's height are made for
	int SetTo = -1;            // the element's height
	TPlace From, To;           // of the selection, in the order of the mouse; both the same: none
	bool IsAtEnd = true;       // the last line is in view
	bool IsNew = true;         // the channel: it begins at its end
	TPlace Bottom;             // of the view, where it isn't
};

Rml::ElementPtr TChatInstancer::InstanceElement(Rml::Element *, const Rml::String &Tag, const Rml::XMLAttributes &)
{
	return Rml::ElementPtr(new TChatElement(Tag, *this));
}

void TChatInstancer::ReleaseElement(Rml::Element *Element) { delete Element; }

bool TChatInstancer::HasNews(const Rml::Context &Its)
{
	return std::ranges::any_of(All, [&](TChatElement *One) { return One->GetContext() == &Its && One->HasNews(); });
}

void TChatInstancer::Take(const Rml::Context &Its)
{
	for (TChatElement *const One : All)
		if (One->GetContext() == &Its) One->Take();
}

bool TChatInstancer::Fit(const Rml::Context &Its)
{
	bool Result = false;
	for (TChatElement *const One : All)
		if (One->GetContext() == &Its && One->IsVisible(true) && One->Fit()) Result = true;
	return Result;
}

void TChatInstancer::Follow(const Rml::Context &Its)
{
	for (TChatElement *const One : All)
		if (One->GetContext() == &Its && One->IsVisible(true)) One->Follow();
}

std::optional<TChatAt> TChatInstancer::At(Rml::Element *Its, int x, int y)
{
	if (Its == nullptr || Its->GetTagName() != "chat") return std::nullopt;
	TChatElement &One = static_cast<TChatElement &>(*Its);
	const auto Place = One.PlaceAt(x, y);
	return TChatAt{One.GetChannel(), Place ? Place->Id : 0};
}

std::string TChatInstancer::Selected(const Rml::Context &Its, std::string_view Channel) const
{
	for (const TChatElement *const One : All)
		if (One->GetContext() == &Its && One->GetChannel() == Channel) return One->Selected();
	return {};
}

void TChatInstancer::SelectAll(const Rml::Context &Its, std::string_view Channel)
{
	for (TChatElement *const One : All)
		if (One->GetContext() == &Its && One->GetChannel() == Channel) One->SelectAll();
}

std::string TChatInstancer::Selected(const Rml::Context &Its) const
{
	for (TChatElement *const One : All)
		if (One->GetContext() == &Its && One->IsVisible(true))
			if (std::string Text = One->Selected(); !Text.empty()) return Text;
	return {};
}

void TChatInstancer::SelectShown(const Rml::Context &Its)
{
	for (TChatElement *const One : All)
		if (One->GetContext() == &Its && One->IsVisible(true)) return One->SelectAll();
}

void TChatInstancer::ClearSelections(const Rml::Context &Its)
{
	for (TChatElement *const One : All)
		if (One->GetContext() == &Its) One->ClearSelection();
}

void TChatInstancer::Press(const Rml::Context &Its, const Rml::Element *Where)
{
	for (TChatElement *const One : All) {
		if (One->GetContext() != &Its) continue;
		const Rml::Element *Window = One;
		while (Window != nullptr && !Window->HasAttribute("help")) Window = Window->GetParentNode();
		const Rml::Element *Above = Where;
		while (Above != nullptr && Above != Window) Above = Above->GetParentNode();
		if (Window != nullptr && Above != nullptr) One->ClearSelection();
	}
}

} // namespace patella::ui

#include "ui/Library.h"

#include "ui/Page.h"
#include "ui/Skin.h"

#include <RmlUi/Core.h>
#include <RmlUi/Core/Decorator.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Factory.h>
#include <RmlUi/Core/Plugin.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <format>
#include <string>
#include <string_view>
#include <utility>

namespace patella::ui {

struct TRunning {
	TDeadline *Deadline = nullptr;
	int OwnStyles = 0;
	bool Started = false;

	[[nodiscard]] TPageCount *Page() const { return Deadline != nullptr ? Deadline->Page : nullptr; }

	bool OutOfTime() const
	{
		if (Deadline == nullptr) return false;
		if (!Deadline->IsOver && (++Deadline->Asked & 15u) == 0 && TDeadline::TClock::now() > Deadline->End) Deadline->IsOver = true;
		return Deadline->IsOver;
	}
};

namespace {

TRunning Running;

constexpr int MaxTyped = 1024; // characters of up to four bytes
constexpr double MaxLength = 100'000;
constexpr int MaxBrackets = 16; // in a style sheet, one inside the other

// ---- Counting ----

class TCounter final : public Rml::Plugin {
public:
	int GetEventClasses() override { return EVT_ELEMENT; }
	void OnElementCreate(Rml::Element *Element) override
	{
		TPageCount *Page = Running.Page();
		if (Page == nullptr) return;
		++Page->Elements;
		const Rml::String &Tag = Element->GetTagName();
		if (Tag == "body" && Page->Model != nullptr) {
			Element->SetAttribute("data-model", Page->Model);
		} else if (Tag == "input" || Tag == "textarea") {
			const int Longest = Element->GetAttribute<int>("maxlength", -1);
			if (Longest < 0 || Longest > MaxTyped) Element->SetAttribute("maxlength", MaxTyped);
		}
	}
	void OnElementDestroy(Rml::Element *) override
	{
		if (TPageCount *Page = Running.Page()) --Page->Elements;
	}
};
TCounter Counter;

// ---- Decorators ----

// Stands for the decorators that need more than the client draws (gradients, shaders).
class TRefusedDecorator final : public Rml::DecoratorInstancer {
public:
	Rml::SharedPtr<Rml::Decorator> InstanceDecorator(const Rml::String &, const Rml::PropertyDictionary &, const Rml::DecoratorInstancerInterface &) override { return nullptr; }
};

constexpr std::array RefusedDecorators{"text", "shader", "gradient", "horizontal-gradient", "vertical-gradient", "linear-gradient", "repeating-linear-gradient", "radial-gradient",
	"repeating-radial-gradient", "conic-gradient", "repeating-conic-gradient"};

// It lives until the library has ended.
TRefusedDecorator &RefusedDecorator()
{
	static TRefusedDecorator Result;
	return Result;
}

// ---- Styles ----

bool IsNameLetter(char Letter)
{
	return (Letter >= 'a' && Letter <= 'z') || (Letter >= 'A' && Letter <= 'Z') || (Letter >= '0' && Letter <= '9') || Letter == '-' || Letter == '_' || Letter == '#' || Letter == '.';
}

// The skins in a decorator; else RmlUi would say it only when an element needs one.
bool SkinsExist(std::string_view Value)
{
	constexpr std::string_view Call = "skin(";
	for (std::size_t Pos = Value.find(Call); Pos != std::string_view::npos; Pos = Value.find(Call, Pos + 1)) {
		if (Pos > 0 && IsNameLetter(Value[Pos - 1])) continue; // the end of another name
		std::string Name = Rml::StringUtilities::StripWhitespace(Rml::String(Value.substr(Pos + Call.size(), Value.find(')', Pos) - Pos - Call.size())));
		Name.resize((std::min)(Name.find(' '), Name.size())); // behind it, where the pattern begins
		if (!Name.starts_with("var(") && !HasSkin(Name)) return false;
	}
	return true;
}

constexpr std::string_view OwnStylesOnly = "only a page's own styles can say this";

// What the base style's decorator may not have, else empty. A picture is found from the file of its page, and what a variable
// stands for is known only in a page, which would then fail for it: so it is skins alone.
std::string_view RefusedInBase(std::string_view Decorator)
{
	if (Decorator.contains("var(")) return "var() in a decorator";
	int Depth = 0;
	for (std::size_t Pos = 0; Pos < Decorator.size(); ++Pos) {
		if (Decorator[Pos] == ')') --Depth;
		if (Decorator[Pos] != '(' || Depth++ > 0) continue;
		const std::string_view Before = Decorator.substr(0, Pos);
		if (!Before.ends_with("skin") || (Pos > 4 && IsNameLetter(Before[Pos - 5]))) return "a picture";
	}
	return {};
}

std::string WithoutComments(std::string_view Style)
{
	std::string Result;
	while (true) {
		const std::size_t Start = Style.find("/*");
		Result += Style.substr(0, Start);
		const std::size_t End = Start == std::string_view::npos ? Start : Style.find("*/", Start + 2);
		if (End == std::string_view::npos) return Result;
		Style.remove_prefix(End + 2);
	}
}

// The rule that gives pictures names, else empty.
std::string_view PictureRule(std::string_view Style)
{
	for (std::size_t Pos = Style.find('@'); Pos != std::string_view::npos; Pos = Style.find('@', Pos + 1)) {
		const std::size_t Start = Style.find_first_not_of(" \t\r\n", Pos + 1);
		if (Start == std::string_view::npos) break;
		for (const std::string_view Name : {"@spritesheet", "@decorator"})
			if (Style.substr(Start).starts_with(Name.substr(1))) return Name;
	}
	return {};
}

constexpr std::array<std::string_view, 9> RefusedProperties{"box-shadow", "filter", "backdrop-filter", "mask-image", "transform", "transform-origin", "perspective", "perspective-origin", "font-effect"};
constexpr std::array<std::string_view, 5> RefusedParts{"transform-origin-x", "transform-origin-y", "transform-origin-z", "perspective-origin-x", "perspective-origin-y"};
constexpr std::array<std::string_view, 4> FontFamilies{"smooth", "sharp", "bordered", "small"};
constexpr std::string_view NoSizes = "a page has four fonts, without sizes: font-family: smooth | sharp | bordered | small";

// The first length in Value that is too large ("1e30px"), else empty.
std::string_view TooLong(std::string_view Value)
{
	std::size_t Pos = 0;
	while (Pos < Value.size()) {
		if (!IsNameLetter(Value[Pos])) {
			++Pos;
			continue;
		}
		std::size_t End = Pos;
		while (End < Value.size() && (IsNameLetter(Value[End]) || (Value[End] == '+' && (Value[End - (End > Pos ? 1 : 0)] | 0x20) == 'e'))) ++End;
		std::string_view Word = Value.substr(Pos, End - Pos);
		std::string_view Number = Word.starts_with('-') ? Word.substr(1) : Word;
		double Size = 0;
		const auto [Rest, Error] = std::from_chars(Number.data(), Number.data() + Number.size(), Size);
		const bool HasUnit = Rest != Number.data() + Number.size();
		if (Rest != Number.data() && HasUnit && (Error == std::errc::result_out_of_range || !(Size <= MaxLength))) return Word;
		Pos = End;
	}
	return {};
}

} // namespace

void Tell(const std::string &Text) { Rml::Log::Message(Rml::Log::LT_WARNING, "%c%s", OwnMessage, Text.c_str()); }

std::string CutText(std::string Text)
{
	if (Text.size() <= MaxPageText) return Text;
	std::size_t End = MaxPageText;
	while (End > 0 && (static_cast<unsigned char>(Text[End]) & 0xC0) == 0x80) --End;
	Text.resize(End);
	return Text;
}

std::string TPageCount::TooManyElements() const
{
	return IsScreen ? std::format("the screen may have at most {},{:03} elements", MaxScreenElements / 1000, MaxScreenElements % 1000) : std::format("a page may have at most {} elements, its texts included", MaxElements);
}

bool MayDraw(std::size_t Corners)
{
	const TPageCount *Page = Running.Page();
	if (Page == nullptr || static_cast<std::size_t>(Page->Corners) + Corners <= MaxCorners) return true;
	Tell(std::format("{} may show at most {} letters and boxes at the same time", Page->IsScreen ? "the screen" : "a page", MaxCorners / 4));
	return false;
}

// ---- The library ----

bool StartLibrary(const TInterfaces &Interfaces)
{
	if (Running.Started) return true;
	Rml::SetSystemInterface(Interfaces.System);
	Rml::SetFileInterface(Interfaces.File);
	Rml::SetRenderInterface(Interfaces.Render);
	Rml::SetFontEngineInterface(Interfaces.Font);
	if (!Rml::Initialise()) return false;
	Rml::RegisterPlugin(&Counter);
	for (const char *Name : RefusedDecorators) Rml::Factory::RegisterDecoratorInstancer(Name, &RefusedDecorator());
	Running.Started = true;
	return true;
}

void EndLibrary() noexcept
{
	if (!Running.Started) return;
	Running.Started = false;
	try {
		Rml::Shutdown();
	} catch (...) {
		// The client ends; nobody would read it.
	}
}

bool LibraryRuns() { return Running.Started; }

TDeadline::TDeadline(double Ms, TPageCount *ItsPage) : Start(TClock::now()), Page(ItsPage), Outer(Running.Deadline)
{
	End = Start + std::chrono::duration_cast<TClock::duration>(std::chrono::duration<double, std::milli>(Ms));
	if (Outer != nullptr) {
		End = (std::min)(End, Outer->End);
		if (Page == nullptr) Page = Outer->Page;
	}
	Running.Deadline = this;
}

TPageCount *TDeadline::Paying() { return Running.Page(); }

TDeadline::~TDeadline()
{
	Running.Deadline = Outer;
}

bool TDeadline::Passed() const
{
	if (!IsOver && TClock::now() > End) IsOver = true;
	return IsOver;
}

double TDeadline::SpentMs() const
{
	return std::chrono::duration<double, std::milli>(TClock::now() - Start).count();
}

TPause::TPause() : Before(std::exchange(Running.Deadline, nullptr)) {}
TPause::~TPause() { Running.Deadline = Before; }

TOwnStyles::TOwnStyles() { ++Running.OwnStyles; }
TOwnStyles::~TOwnStyles() { --Running.OwnStyles; }

} // namespace patella::ui

// ---- What cmake/RmlUiPatch.cmake asks ----

namespace Rml {

bool PatellaOutOfTime();
bool PatellaAllows(const String &Property, const String &Value);
bool PatellaMayCreate(const Element *Parent, const String &Tag);
bool PatellaMayRead(const String &Style);
String PatellaFileOf(const Element *Element, const String &Document);
String PatellaCut(String Text);
int PatellaScrollStep(const Element *Bar);
int PatellaScrollPage(const Element *Bar);
int PatellaSliderLength(const Element *Bar, float Track, float Least);
int PatellaSliderTop(const Element *Bar, float Track, float Length, float Position);
int PatellaDragged(const Element *Bar, float Track, float Length, float Top);

// Reads the clock at each 16th question.
bool PatellaOutOfTime() { return patella::ui::Running.OutOfTime(); }

// Whether a page may use the property; if not, the reason is told, and RmlUi adds the file and the line.
bool PatellaAllows(const String &Property, const String &Value)
{
	using namespace patella::ui;
	if (Running.OwnStyles > 0) return true;
	const TPageCount *const Page = Running.Page();
	const bool IsBase = Page != nullptr && Page->IsBase;
	if (IsBase) {
		std::string_view Refused;
		if (Property == "pointer-events") Refused = Property; // the mouse goes through the overlays of the mods because of it
		if (Property == "fill-image") Refused = "a picture";
		if (Property == "decorator") Refused = RefusedInBase(Value);
		if (!Refused.empty()) {
			Tell(std::format("{}: {}", Refused, OwnStylesOnly));
			return false;
		}
	}
	if ((Property == "font-size" && !IsBase) || Property == "font") {
		Tell(std::format("{}: {}", Property, NoSizes));
		return false;
	}
	if (Property == "font-family" && !Value.contains("var(")) {
		const std::string_view Name = std::string_view(Value).substr(0, 40);
		if (!std::ranges::contains(FontFamilies, Rml::StringUtilities::StripWhitespace(Value))) {
			Tell(std::format("font-family: there is no font \"{}\"; there are: smooth, sharp, bordered, small", Name));
			return false;
		}
	}
	if (Property == "decorator" && !SkinsExist(Value)) return false;
	if (std::ranges::contains(RefusedProperties, std::string_view(Property)) || std::ranges::contains(RefusedParts, std::string_view(Property))) {
		Tell(std::format("{} isn't drawn by the client", Property));
		return false;
	}
	if (const std::string_view Length = TooLong(Value); !Length.empty()) {
		Tell(std::format("{}: {} is too long", Property, Length.substr(0, 40)));
		return false;
	}
	return true;
}

// Whether an element or a text ("#text") may be added to Parent; no Parent: a document, or a row of a list, which is told apart
// later.
bool PatellaMayCreate(const Element *Parent, const String &Tag)
{
	using namespace patella::ui;
	const TPageCount *Page = Running.Page();
	if (Page == nullptr) return true;
	if (Running.OutOfTime()) return false;
	// The context's own elements and the document are more than the page named.
	if (Page->Elements > Page->MostElements()) {
		Tell(Page->TooManyElements());
		return false;
	}
	if (Tag == "script" || Tag == "template" || Tag == "handle") {
		Tell(std::format("<{}> isn't allowed in a page", Tag));
		return false;
	}
	const bool IsControl = Tag == "input" || Tag == "select" || Tag == "textarea";
	int Depth = 0;
	for (const Element *Above = Parent; Above != nullptr; Above = Above->GetParentNode()) {
		++Depth;
		if (IsControl) {
			const String &Name = Above->GetTagName();
			if (Name == "input" || Name == "select" || Name == "textarea") {
				Tell(std::format("<{}> can't be inside <{}>", Tag, Name));
				return false;
			}
		}
	}
	// The document and RmlUi's root above it don't count. A select needs its options: they are parts of it.
	if (Depth > MaxDepth + 2 && Tag != "option") {
		Tell(std::format("elements may be at most {} deep inside each other", MaxDepth));
		return false;
	}
	return true;
}

// Whether a style sheet may be read at all: its rules are counted, and brackets inside each other make the parser call itself.
bool PatellaMayRead(const String &Style)
{
	using namespace patella::ui;
	TPageCount *Page = Running.Page();
	if (Running.OwnStyles > 0 || Page == nullptr) return true;
	if (Style.contains("@font-face")) {
		Tell("@font-face: a page has the client's four fonts");
		return false;
	}
	if (Page->IsBase) {
		if (const std::string_view Rule = PictureRule(WithoutComments(Style)); !Rule.empty()) {
			Tell(std::format("{}: {}", Rule, OwnStylesOnly));
			return false;
		}
	}
	int Rules = 0, Selectors = 1, Brackets = 0;
	for (std::size_t Pos = 0; Pos < Style.size(); ++Pos) {
		switch (Style[Pos]) {
		case '/':
			if (Pos + 1 < Style.size() && Style[Pos + 1] == '*') {
				const std::size_t End = Style.find("*/", Pos + 2);
				Pos = End == String::npos ? Style.size() : End + 1;
			}
			break;
		case ',': ++Selectors; break;
		case '{': Rules += Selectors; [[fallthrough]];
		case ';':
		case '}': Selectors = 1; break;
		case '(':
			if (++Brackets > MaxBrackets) {
				Tell("the style has too many brackets inside each other");
				return false;
			}
			break;
		case ')': Brackets = (std::max)(Brackets - 1, 0); break;
		default: break;
		}
	}
	Page->Rules += Rules;
	if (Page->Rules > Page->MostRules()) {
		Tell(std::format("{} may have at most {} style rules", Page->IsScreen ? "the screen" : "a page", Page->MostRules()));
		return false;
	}
	return true;
}

// The file that names the picture of an element. On the modules' screen each file's elements are around its own data model, which
// has the file's name; a mod's page is one file, and its model has none.
String PatellaFileOf(const Element *Element, const String &Document)
{
	for (; Element != nullptr; Element = Element->GetParentNode())
		if (const Variant *Model = Element->GetAttribute("data-model"); Model != nullptr && Model->GetType() == Variant::STRING) {
			String File = Model->Get<String>();
			return File.contains('/') ? File : Document;
		}
	return Document;
}

// A text that is put together while the page is shown.
String PatellaCut(String Text) { return patella::ui::CutText(std::move(Text)); }

// ---- The scroll bar of an element with the attribute scroll-step ----

// The numbers of the client's own TScrollBar and TScrollBarRange (DialogElements.cpp). scroll-step is how far an arrow and the
// wheel move. scroll-margin is what of the element's height the client doesn't count as seen: the space above and below its lines.
namespace {

int Whole(float Value) { return static_cast<int>(std::lround(Value)); }

// How far the element can be scrolled.
int MostOf(const Element *Bar)
{
	Element *const Scrolled = Bar->GetParentNode();
	return Scrolled == nullptr ? 0 : (std::max)(Whole(Scrolled->GetScrollHeight() - Scrolled->GetClientHeight()), 0);
}

int VisibleOf(const Element *Bar)
{
	Element *const Scrolled = Bar->GetParentNode();
	return Scrolled == nullptr ? 0 : (std::max)(Whole(Scrolled->GetClientHeight()) - Scrolled->GetAttribute<int>("scroll-margin", 0), 0);
}

} // namespace

// Bar: the <scrollbarvertical> itself. 0: the element has RmlUi's own scroll bar.
int PatellaScrollStep(const Element *Bar)
{
	const Element *const Scrolled = Bar->GetParentNode();
	return Scrolled == nullptr ? 0 : (std::max)(Scrolled->GetAttribute<int>("scroll-step", 0), 0);
}

// A press beside the slider: what is seen now, but one pixel.
int PatellaScrollPage(const Element *Bar) { return (std::max)(VisibleOf(Bar) - 1, 0); }

// 0 where there is nothing to scroll: then the client shows none.
int PatellaSliderLength(const Element *Bar, float Track, float Least)
{
	const int Most = MostOf(Bar), Visible = VisibleOf(Bar);
	if (Most == 0) return 0;
	const double Share = static_cast<double>(Visible) / static_cast<double>(Most + Visible);
	return (std::max)(static_cast<int>(Whole(Track) * Share), Whole(Least));
}

// Position: of what is seen, from 0 to 1.
int PatellaSliderTop(const Element *Bar, float Track, float Length, float Position)
{
	const int Most = MostOf(Bar);
	return Most == 0 ? 0 : Whole(Position * static_cast<float>(Most)) * (Whole(Track) - Whole(Length)) / Most;
}

// The mouse has pulled the slider to Top in the track: how far down that is.
int PatellaDragged(const Element *Bar, float Track, float Length, float Top)
{
	const int Most = MostOf(Bar);
	return std::clamp(Whole(Top) * (Most + 1) / (std::max)(Whole(Track) - Whole(Length) + 1, 1), 0, Most);
}

} // namespace Rml

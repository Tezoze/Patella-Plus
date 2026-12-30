#include "ui/PageCheck.h"

#include <RmlUi/Core/BaseXMLParser.h>
#include <RmlUi/Core/Stream.h>
#include <RmlUi/Core/StringUtilities.h>
#include <RmlUi/Core/URL.h>
#include <RmlUi/Core/Variant.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <format>
#include <optional>
#include <utility>

namespace patella::ui {

namespace {

constexpr std::array<std::string_view, 4> Functions{"format", "round", "to_lower", "to_upper"};
constexpr std::array<std::string_view, 44> Events{"animationend", "blur", "bothclick", "change", "click", "dblclick", "drag", "dragdrop", "dragend", "dragmove", "dragout", "dragover", "dragstart", "focus", "handledrag",
	"hide", "itemdrop", "keydown", "keyup", "load", "mousedown", "mousemove", "mouseout", "mouseover", "mousescroll", "mouseup", "rebuild", "resize", "rightclick", "scroll", "scrollchange", "show", "submit", "tabchange", "textinput",
	"touchcancel", "touchend", "touchmove", "touchstart", "transitionend", "unload", "rowadd", "rowremove", "rowupdate"};

constexpr std::size_t MostNames = 20; // in one message
constexpr std::size_t MostDeep = 100; // RmlUi refuses the page sooner

bool IsLetter(char Letter) { return (Letter >= 'a' && Letter <= 'z') || (Letter >= 'A' && Letter <= 'Z'); }
bool IsDigit(char Letter) { return Letter >= '0' && Letter <= '9'; }
bool IsBlank(char Letter) { return Letter == ' ' || Letter == '\t' || Letter == '\n' || Letter == '\r'; }

std::string_view Trimmed(std::string_view Text)
{
	while (!Text.empty() && IsBlank(Text.front())) Text.remove_prefix(1);
	while (!Text.empty() && IsBlank(Text.back())) Text.remove_suffix(1);
	return Text;
}

// "no value "gaind"; there are: gained, perHour"
std::string Missing(std::string_view What, std::string_view Name, const std::vector<std::string_view> &Known, std::string_view None)
{
	std::string Result = std::format("no {} \"{}\"; ", What, Name.substr(0, 64));
	if (Known.empty()) return Result.append(None);
	Result += Known.size() == 1 ? "there is: " : "there are: ";
	for (std::size_t Index = 0; Index < (std::min)(Known.size(), MostNames); ++Index) Result.append(Index > 0 ? ", " : "").append(Known[Index]);
	if (Known.size() > MostNames) Result += ", ...";
	return Result;
}

// A text as RmlUi's parser wants it.
class TTextStream final : public Rml::Stream {
public:
	TTextStream(const std::string &Its, const Rml::String &Name) : Text(Its) { SetStreamDetails(Rml::URL(Name), MODE_READ); }
	size_t Length() const override { return Text.size(); }
	size_t Tell() const override { return Place; }
	bool Seek(long, int) const override { return false; }
	size_t Read(void *Buffer, size_t Bytes) const override
	{
		const std::size_t Size = (std::min)(Bytes, Text.size() - Place);
		std::memcpy(Buffer, Text.data() + Place, Size);
		Place += Size;
		return Size;
	}
	using Rml::Stream::Read;
	using Rml::Stream::Write;
	size_t Write(const void *, size_t) override { return 0; }
	bool IsReadReady() override { return true; }
	bool IsWriteReady() override { return false; }
	size_t Truncate(size_t) override { return 0; }

private:
	const std::string &Text;
	mutable std::size_t Place = 0;
};

class TChecker final : public Rml::BaseXMLParser {
public:
	TChecker(const TPageCheck &Its, std::size_t Number) : Check(Its), Most(Number)
	{
		RegisterCDATATag("script");
		RegisterCDATATag("style");
	}

	std::vector<std::string> Found;
	bool HasBody = false;

	void HandleElementStart(const Rml::String &Its, const Rml::XMLAttributes &Attributes) override
	{
		const std::string Tag = Rml::StringUtilities::ToLower(Its);
		HasBody = HasBody || Tag == "body";
		Names.emplace_back();
		Lists.push_back((!Lists.empty() && Lists.back()) || Attributes.find("data-for") != Attributes.end());
		if (Found.size() >= Most || Names.size() > MostDeep) return;
		if (Tag == "script" || Tag == "template") Report(std::format("<{}> isn't allowed in a page", Tag));
		const auto Text = [&](const char *Name) -> std::string {
			const auto Attribute = Attributes.find(Name);
			return Attribute != Attributes.end() ? Attribute->second.Get<Rml::String>() : Rml::String();
		};
		if (Tag == "link" && Rml::StringUtilities::ToLower(Text("type")) == "text/template") Report("<link type=\"text/template\"> isn't allowed in a page");
		if (Tag == "input" && Rml::StringUtilities::ToLower(Text("type")) == "password") Report("<input type=\"password\">: a page has no password fields");
		if (Tag == "secret" && !Check.IsScreen) Report("<secret>: only the client's own modules have such a field, and it gives them nothing of what is typed");
		if (const std::string Source = Text("src"); !Source.empty()) {
			if (const std::string Problem = Check.Picture(Source); !Problem.empty()) Report(Problem);
		}
		// The names of a list's rows are known in its own other attributes, too.
		if (const auto List = Attributes.find("data-for"); List != Attributes.end()) CheckList(List->second.Get<Rml::String>());
		if (Check.IsScreen && Lists.back()) {
			if (Tag == "part" || Tag == "map") Report(std::format("<{}> inside a list: the client has each of its parts once", Tag));
			for (const char *Name : {"id", "data-attr-id", "data-attrif-id"})
				if (Attributes.find(Name) != Attributes.end()) Report("\"id\" inside a list: a list makes and removes its rows itself");
		}
		if (Check.IsScreen && Tag == "part") {
			for (const char *Name : {"data-attr-name", "data-attrif-name"})
				if (Attributes.find(Name) != Attributes.end()) Report(std::format("{} isn't allowed on a <part>: its name stays", Name));
		}
		for (const auto &[Name, Value] : Attributes) CheckAttribute(Name, Value.Get<Rml::String>());
	}

	void HandleElementEnd(const Rml::String &) override
	{
		if (Names.empty()) return;
		Names.pop_back();
		Lists.pop_back();
	}

	void HandleData(const Rml::String &Data, Rml::XMLDataType Type) override
	{
		if (Type == Rml::XMLDataType::CDATA) return;
		// Where the brackets are wrong, RmlUi says so.
		int Line = GetLineNumber() - static_cast<int>(std::ranges::count(Data, '\n'));
		for (std::size_t Pos = 0; Pos + 1 < Data.size(); ++Pos) {
			Line += Data[Pos] == '\n' ? 1 : 0;
			if (Data[Pos] != '{' || Data[Pos + 1] != '{') continue;
			bool InText = false;
			std::size_t End = Pos + 2;
			while (End + 1 < Data.size() && (InText || Data[End] != '}' || Data[End + 1] != '}')) InText ^= Data[End++] == '\'';
			AtLine = Line;
			CheckExpression(Rml::StringUtilities::DecodeRml(Data.substr(Pos + 2, End - Pos - 2)), false, false);
			AtLine.reset();
			Pos = End - 1;
		}
	}

private:
	void Report(const std::string &What)
	{
		std::string Message = std::format("{}:{}: {}", Check.FileName, AtLine.value_or(GetLineNumber()), What);
		if (Found.size() < Most && !std::ranges::contains(Found, Message)) Found.push_back(std::move(Message));
	}

	// "row, i : rows"; "rows" alone names a row "it".
	void CheckList(std::string_view Text)
	{
		std::string_view Row = "it", Number = "it_index";
		if (const std::size_t Colon = Text.find(':'); Colon != std::string_view::npos) {
			Row = Trimmed(Text.substr(0, Colon));
			Text = Text.substr(Colon + 1);
			if (const std::size_t Comma = Row.find(','); Comma != std::string_view::npos) {
				Number = Trimmed(Row.substr(Comma + 1));
				Row = Trimmed(Row.substr(0, Comma));
			}
		}
		CheckExpression(Text, false, false);
		Names.back().emplace_back(Row);
		Names.back().emplace_back(Number);
	}

	void CheckAttribute(std::string_view Name, std::string_view Value)
	{
		if (Name.starts_with("on")) return Report(std::format("{}: a page has no scripts; data-event-{} calls an action", Name, Name.substr(2)));
		if (Name == "template") return Report("template: a page has no templates");
		if (!Name.starts_with("data-")) return;
		const std::string_view Kind = Name.substr(5, Name.find('-', 5) - 5);
		const std::string_view About = Name.size() > 6 + Kind.size() ? Name.substr(6 + Kind.size()) : std::string_view();
		if (Kind == "for") return;
		if (Kind == "event") {
			if (!std::ranges::contains(Events, About)) return Report(std::format("{}: there is no event \"{}\"", Name, About));
			return CheckExpression(Value, true, true);
		}
		if (Kind == "alias") {
			CheckExpression(Value, false, false);
			Names.back().emplace_back(About);
			return;
		}
		if (Kind == "attr" || Kind == "attrif") {
			if (About.empty() || About == "type" || About.starts_with("data-") || About.starts_with("on")) return Report(std::format("{} isn't allowed in a page", Name));
			return CheckExpression(Value, false, false);
		}
		constexpr std::array<std::string_view, 6> Views{"checked", "class", "if", "style", "value", "visible"};
		if (!std::ranges::contains(Views, Kind)) return Report(std::format("{} isn't allowed in a page", Name));
		CheckExpression(Value, false, false);
	}

	[[nodiscard]] bool IsKnown(std::string_view Name) const
	{
		if (Check.Data != nullptr && Check.Data->All().contains(Name)) return true;
		return std::ranges::any_of(Names, [Name](const auto &Its) { return std::ranges::contains(Its, Name); });
	}

	void CheckValue(std::string_view Name)
	{
		const std::string_view First = Name.substr(0, Name.find('.'));
		if (IsKnown(First)) return;
		std::vector<std::string_view> Known;
		if (Check.Data != nullptr)
			for (const auto &[Its, Field] : Check.Data->All()) Known.emplace_back(Its);
		Report(Missing("value", First, Known, "the window was given no data"));
	}

	// The names in an expression; its grammar is RmlUi's to check. IsAction: "buy(row.id, 5); open = true".
	void CheckExpression(std::string_view Text, bool IsAction, bool HasEvent)
	{
		bool IsStart = IsAction; // of one of the actions
		int Depth = 0;
		char Before = 0; // the last that isn't a blank
		for (std::size_t Pos = 0; Pos < Text.size();) {
			const char Letter = Text[Pos];
			if (Letter == '\'') {
				Pos = Text.find('\'', Pos + 1);
				if (Pos == std::string_view::npos) return;
			} else if (IsLetter(Letter)) {
				const std::size_t Begin = Pos;
				while (Pos < Text.size() && (IsLetter(Text[Pos]) || IsDigit(Text[Pos]) || Text[Pos] == '_' || Text[Pos] == '.')) ++Pos;
				const std::string_view Name = Text.substr(Begin, Pos - Begin);
				while (Pos < Text.size() && IsBlank(Text[Pos])) ++Pos;
				const char After = Pos < Text.size() ? Text[Pos] : '\0';
				const bool IsPiped = Before == '|' && (Begin < 2 || Text.substr(0, Begin).find_last_not_of(" \t\r\n") == 0 || Text[Text.substr(0, Begin).find_last_not_of(" \t\r\n") - 1] != '|');
				if (IsStart && Depth == 0 && After != '=') {
					if (!std::ranges::contains(Check.Actions, Name)) Report(Missing("action", Name, {Check.Actions.begin(), Check.Actions.end()}, "the window was given none"));
				} else if (IsPiped || (After == '(' && Before != '.')) {
					if (!std::ranges::contains(Functions, Name)) Report(Missing("function", Name, {Functions.begin(), Functions.end()}, ""));
				} else if (Before != '.' && Name != "true" && Name != "false" && !(HasEvent && Name.starts_with("ev."))) {
					CheckValue(Name);
				}
				IsStart = false;
				Before = 'a';
				continue;
			} else if (IsDigit(Letter)) {
				while (Pos < Text.size() && (IsDigit(Text[Pos]) || Text[Pos] == '.')) ++Pos;
				Before = '0';
				continue;
			} else if (Letter == '(' || Letter == '[') {
				++Depth;
			} else if (Letter == ')' || Letter == ']') {
				--Depth;
			} else if (Letter == ';' && Depth <= 0) {
				IsStart = IsAction;
			}
			if (!IsBlank(Letter)) Before = Letter;
			++Pos;
		}
	}

	const TPageCheck &Check;
	std::size_t Most;
	std::vector<std::vector<std::string>> Names; // of the rows around the present place
	std::vector<bool> Lists;                     // whether the elements around it are inside a list, or one themselves
	std::optional<int> AtLine;
};

} // namespace

std::vector<std::string> CheckPage(const std::string &Rml, const TPageCheck &Check, std::size_t Most)
{
	TTextStream Stream(Rml, Rml::String(Check.FileName));
	TChecker Checker(Check, Most);
	Checker.Parse(&Stream);
	if (Checker.Found.empty() && !Checker.HasBody) Checker.Found.push_back(std::format("{}: it has no <body>", Check.FileName));
	return std::move(Checker.Found);
}

std::string HeadOf(const std::string &Rml)
{
	const std::string Lower = Rml::StringUtilities::ToLower(Rml);
	const std::string_view Its = Lower;
	for (std::size_t Pos = Its.find('<'); Pos != std::string_view::npos; Pos = Its.find('<', Pos)) {
		const std::string_view Rest = Its.substr(Pos);
		if (Rest.starts_with("<body")) return Rml.substr(0, Pos) + "<body></body></rml>";
		// A comment or a style may name it, too.
		const std::string_view End = Rest.starts_with("<!--") ? "-->" : Rest.starts_with("<style") ? "</style"
																								   : "";
		Pos = End.empty() ? Pos + 1 : Its.find(End, Pos);
	}
	return Rml;
}

} // namespace patella::ui

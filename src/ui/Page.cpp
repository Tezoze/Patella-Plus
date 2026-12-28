#include "ui/Page.h"

#include "ui/BaseStyle.h"
#include "ui/Data.h"
#include "ui/Drawing.h"
#include "ui/Fonts.h"
#include "ui/Library.h"
#include "ui/PageCheck.h"
#include "ui/Skin.h"
#include "ui/Sprites.h"

#include <RmlUi/Core.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/FileInterface.h>
#include <RmlUi/Core/Input.h>
#include <RmlUi/Core/Plugin.h>
#include <RmlUi/Core/StreamMemory.h>
#include <RmlUi/Core/StyleSheetContainer.h>
#include <RmlUi/Core/SystemInterface.h>

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstring>
#include <exception>
#include <format>
#include <limits>
#include <set>
#include <utility>

namespace patella::ui {

namespace {

constexpr std::size_t MaxFile = 256 * 1024;
constexpr std::size_t MaxMessages = 20;  // of one page
constexpr std::size_t FirstMessages = 3; // in the reason why a page isn't shown
constexpr std::size_t MaxActions = 100;  // not taken yet
constexpr int MaxLate = 3;               // times in a row
constexpr int MaxPageSize = 8192;
constexpr float WheelStep = 42.F / 80; // three lines; RmlUi's unit is 80 pixels
constexpr const char *ModelName = "m";

double Now()
{
	static const auto Start = std::chrono::steady_clock::now();
	return std::chrono::duration<double>(std::chrono::steady_clock::now() - Start).count();
}

std::string_view Trimmed(std::string_view Text)
{
	constexpr std::string_view Blanks = " \t\r\n";
	const std::size_t First = Text.find_first_not_of(Blanks);
	return First == std::string_view::npos ? std::string_view() : Text.substr(First, Text.find_last_not_of(Blanks) - First + 1);
}

// The size of a PNG by its first bytes.
std::string PictureProblem(std::string_view Name, const std::expected<std::string, std::string> &Bytes)
{
	if (!Bytes) return Bytes.error();
	const std::string &Its = *Bytes;
	if (Its.size() < 24 || !Its.starts_with("\x89PNG\r\n\x1a\n") || Its.compare(12, 4, "IHDR") != 0) return std::format("{} is not a PNG", Name);
	const auto Side = [&Its](std::size_t Place) {
		std::uint32_t Result = 0;
		for (std::size_t Index = Place; Index < Place + 4; ++Index) Result = Result << 8 | static_cast<unsigned char>(Its[Index]);
		return Result;
	};
	if (Side(16) > MaxPictureSize || Side(20) > MaxPictureSize) return std::format("{} is larger than {}x{} pixels", Name, MaxPictureSize, MaxPictureSize);
	return {};
}

// What RmlUi says about a page, as its author should read it. The files of a page have its number before their names.
class TMessages {
public:
	TMessages(std::string ThePrefix, std::string TheFile) : Prefix(std::move(ThePrefix)), FileName(std::move(TheFile)) {}

	void Hear(std::string_view Message, bool IsLate)
	{
		if (Message.starts_with(OwnMessage)) {
			Flush();
			Waiting = Message.substr(1);
			return;
		}
		const bool HasOwn = !Waiting.empty();
		if (HasOwn && Message.starts_with("Syntax error parsing")) {
			// The place of what was told before.
			const std::string Place = PlaceOf(Message).first;
			Add(std::format("{}: {}", Place.empty() ? FileName : Place, std::exchange(Waiting, {})));
			return;
		}
		Flush();
		if (Message.starts_with(' ')) { // an expression, or an arrow below it
			if (LastIsExpression && !All.empty() && Message.starts_with("  \"")) All.back().append(" ").append(Trimmed(Message));
			LastIsExpression = false;
			return;
		}
		if (std::ranges::any_of(Consequences, [Message](std::string_view Its) { return Message.starts_with(Its); }) && (IsLate || !All.empty())) return;
		const auto [Place, Rest] = PlaceOf(Message);
		const std::size_t Before = All.size();
		Add(std::format("{}: {}", Place.empty() ? FileName : Place, Rest));
		LastIsExpression = All.size() > Before && Message.starts_with("Error in data expression");
	}
	// One that has its place already, or needs none.
	void Add(std::string Message)
	{
		LastIsExpression = false;
		if (Known.size() < MaxMessages && Known.insert(Message).second) All.push_back(std::move(Message));
	}
	void AddAbout(std::string_view What) { Add(std::format("{}: {}", FileName, What)); }
	std::vector<std::string> Take()
	{
		Flush();
		return std::exchange(All, {});
	}

private:
	static constexpr std::array<std::string_view, 9> Consequences{"Got empty compiled geometry",
		"Failed to create element", "Unable to open file", "Failed to load style sheet", "Could not load texture", "Could not add data-", "Decorator '", "Failed to instance text element", "Invalid element in data-for"};

	void Flush()
	{
		if (!Waiting.empty()) AddAbout(std::exchange(Waiting, {}));
	}

	// "a.rcss:12" and the message without it; empty: it has no line, the message only loses the page's number.
	[[nodiscard]] std::pair<std::string, std::string> PlaceOf(std::string_view Message) const
	{
		const auto IsDigit = [](char Letter) { return Letter >= '0' && Letter <= '9'; };
		std::string Whole(Trimmed(Message));
		const std::size_t Start = Whole.find(Prefix);
		std::string Result;
		if (Start != std::string::npos && (Start == 0 || Whole[Start - 1] == ' ')) {
			const std::size_t Name = Start + Prefix.size();
			std::size_t End = Whole.find_first_of(": ", Name);
			if (End == std::string::npos) End = Whole.size();
			std::string File = Whole.substr(Name, End - Name);
			std::size_t Line = End;
			while (Line < Whole.size() && (Whole[Line] == ':' || Whole[Line] == ' ')) ++Line;
			std::size_t After = Line;
			while (After < Whole.size() && IsDigit(Whole[After])) ++After;
			std::size_t Begin = Start;
			if (After > Line) {
				Result = std::format("{}:{}", File, Whole.substr(Line, After - Line));
			} else if (const std::size_t OnLine = Whole.rfind("on line ", Start); OnLine != std::string::npos) { // "on line 5 of a.rml."
				if (File.ends_with('.')) File.pop_back();
				std::size_t Number = OnLine + 8;
				while (Number < Whole.size() && IsDigit(Whole[Number])) ++Number;
				Result = std::format("{}:{}", File, Whole.substr(OnLine + 8, Number - OnLine - 8));
				Begin = OnLine;
				After = End;
			}
			if (Result.empty()) {
				Whole.erase(Start, Prefix.size());
			} else {
				std::string_view Head = Trimmed(std::string_view(Whole).substr(0, Begin));
				for (const std::string_view Word : {" declared at", ", declared at", " At", " at", " in", " on"}) {
					if (Head.ends_with(Word)) {
						Head.remove_suffix(Word.size());
						break;
					}
				}
				Whole = std::string(Head) + Whole.substr(After);
			}
		}
		while (Whole.ends_with('.') || Whole.ends_with(' ')) Whole.pop_back();
		return {std::move(Result), std::move(Whole)};
	}

	std::string Prefix, FileName, Waiting;
	std::vector<std::string> All;
	std::set<std::string, std::less<>> Known;
	bool LastIsExpression = false;
};

class TPage;

// ---- What RmlUi asks of the client ----

class TSystem final : public Rml::SystemInterface {
public:
	double GetElapsedTime() override { return Now(); }
	void JoinPath(Rml::String &Joined, const Rml::String &Document, const Rml::String &Path) override;
	bool LogMessage(Rml::Log::Type Type, const Rml::String &Message) override;
	void SetMouseCursor(const Rml::String &) override {}
	void SetClipboardText(const Rml::String &Text) override;
	void GetClipboardText(Rml::String &Text) override;
};

class TFiles final : public Rml::FileInterface {
public:
	Rml::FileHandle Open(const Rml::String &Path) override;
	void Close(Rml::FileHandle Handle) override { delete Its(Handle); }
	size_t Read(void *Buffer, size_t Size, Rml::FileHandle Handle) override
	{
		TFile &File = *Its(Handle);
		Size = (std::min)(Size, File.Text.size() - File.Place);
		std::memcpy(Buffer, File.Text.data() + File.Place, Size);
		File.Place += Size;
		return Size;
	}
	bool Seek(Rml::FileHandle Handle, long Offset, int Origin) override
	{
		TFile &File = *Its(Handle);
		const auto Size = static_cast<long long>(File.Text.size());
		const long long Place = Offset + (Origin == SEEK_SET ? 0LL : Origin == SEEK_END ? Size
																						: static_cast<long long>(File.Place));
		if (Place < 0 || Place > Size) return false;
		File.Place = static_cast<std::size_t>(Place);
		return true;
	}
	size_t Tell(Rml::FileHandle Handle) override { return Its(Handle)->Place; }

private:
	struct TFile {
		std::string Text;
		std::size_t Place = 0;
	};
	static TFile *Its(Rml::FileHandle Handle) { return reinterpret_cast<TFile *>(Handle); }
};

class TLoadPlugin final : public Rml::Plugin {
public:
	int GetEventClasses() override { return EVT_DOCUMENT; }
	void OnDocumentLoad(Rml::ElementDocument *Document) override;
};

// All that the pages share.
struct TShared {
	explicit TShared(IPictures &From);

	IPictures &Pictures;
	TSystem System;
	TFiles Files;
	TDrawing Drawing;
	TFonts Fonts;
	TSprites Sprites;
	TThingInstancer Things;
	TLoadPlugin Plugin;
	std::unique_ptr<TSkinInstancer> Skins; // made when RmlUi runs
	Rml::SharedPtr<Rml::StyleSheetContainer> Style, Overlay;
	std::map<int, TPage *> Pages;
	int LastNumber = 0;
	TPage *Current = nullptr; // whose call is running
};
std::unique_ptr<TShared> Shared;

void Refresh()
{
	Shared->Fonts.Refresh();
	Shared->Skins->Refresh();
	Shared->Sprites.Refresh();
}

// ---- One page ----

class TPage final : public IPage {
public:
	TPage(const TPageSource &Its, std::string_view ModName) : Source(Its), Number(++Shared->LastNumber), Prefix(std::to_string(Number) + '/'), Name(ModName), Messages(Prefix, Its.FileName) { Shared->Pages.emplace(Number, this); }
	~TPage() override
	{
		Problem.clear();
		Do([this] {
			Rml::RemoveContext(Context->GetName());
			Context = nullptr;
			for (const std::string &Path : Textures) Rml::ReleaseTexture(Path);
		});
		Shared->Pages.erase(Number);
	}

	// Empty: it is there.
	std::string Load();

	const std::string &Title() const override { return Name; }
	void SetSize(int Width, int Height) override
	{
		const Rml::Vector2i Size{std::clamp(Width, 1, MaxPageSize), std::clamp(Height, 1, MaxPageSize)};
		if (Context != nullptr && Context->GetDimensions() != Size) Do([&] { Context->SetDimensions(Size); });
	}
	std::vector<std::string> Restyle() override;
	int ContentHeight() override;
	std::string Update() override;
	void Draw(IPainter &Painter, int x, int y, patella::platform::TEdgeRect Clip) override;

	bool MouseMove(int x, int y) override
	{
		bool Takes = false;
		Do([&] { Takes = !Context->ProcessMouseMove(x, y, 0); });
		return Takes;
	}
	bool LeftButtonDown(int x, int y) override;
	bool LeftButtonUp(int x, int y) override
	{
		bool Takes = false;
		Do([&] {
			Takes = !Context->ProcessMouseMove(x, y, 0);
			if (!IsHeld) return;
			IsHeld = false;
			Press = TPress::Fresh;
			Takes = !Context->ProcessMouseButtonUp(0, 0);
		});
		return Takes;
	}
	bool MouseWheel(int x, int y, int Direction) override
	{
		bool Takes = false;
		Do([&] {
			Takes = !Context->ProcessMouseMove(x, y, 0);
			(void)Context->ProcessMouseWheel(static_cast<float>(Direction) * WheelStep, 0);
		});
		return Takes;
	}
	void MouseLeave() override
	{
		Do([this] {
			(void)Context->ProcessMouseLeave();
			if (!IsHeld) return;
			IsHeld = false;
			(void)Context->ProcessMouseButtonUp(0, 0);
			(void)Context->ProcessMouseLeave();
		});
	}

	bool HasTextFocus() const override { return TextField() != nullptr; }
	void KeyPress(TPageKey Key, bool Shift, bool Control) override;
	void Text(std::string_view Utf8) override
	{
		Do([&] {
			if (HasTextFocus()) (void)Context->ProcessTextInput(CutText(std::string(Utf8)));
		});
	}
	void LeaveText() override
	{
		Do([this] {
			if (Rml::Element *Field = TextField()) Field->Blur();
		});
	}

	std::vector<TPageAction> TakeActions() override { return std::exchange(Actions, {}); }
	std::vector<std::string> TakeMessages() override
	{
		try {
			return Messages.Take();
		} catch (...) {
			return {};
		}
	}
	double TakeSpentMs() override { return std::exchange(SpentMs, 0); }

	// ---- For the interfaces above; the page is the one whose call is running, or the one a path names. ----

	void Loaded(Rml::ElementDocument *Its);
	// A debug build's RmlUi checks itself. What it takes for impossible is the empty box of an element that came too late.
	void Hear(std::string_view Message, bool IsAssertion)
	{
		const bool IsOver = Deadline != nullptr && Deadline->Passed();
		if (!IsOver || !IsAssertion) Messages.Hear(Message, IsOver);
	}
	void Join(Rml::String &Joined, const Rml::String &From, const Rml::String &Path);
	bool ReadFile(std::string_view Path, std::string &Out);
	bool ReadPicture(const std::string &Path, TPixels &Out);

private:
	enum class TPress : std::uint8_t { None,
		Fresh,
		Answered }; // by an action

	template <typename TJob> void Do(TJob Job);
	bool ReadData();
	void Again();
	void Answer(const std::string &Action, Rml::Event &Event, const Rml::VariantList &Arguments);
	[[nodiscard]] Rml::Element *TextField() const;
	[[nodiscard]] std::string_view Inside(std::string_view Path) const { return Path.starts_with(Prefix) ? Path.substr(Prefix.size()) : std::string_view(); }
	// The page's own are counted as they are read (PatellaMayCreate); this is about the many that RmlUi adds to some of them.
	[[nodiscard]] std::string TooMany() const { return std::format("{}: a page may have at most {} elements, its texts included", Source.FileName, MaxElements); }
	std::string FirstOf(std::vector<std::string> Its) const;
	// The page's own styles after the client's; null: it has none.
	[[nodiscard]] Rml::SharedPtr<Rml::StyleSheetContainer> WithBase(const Rml::StyleSheetContainer *Own) const;

	TPageSource Source;
	int Number;
	std::string Prefix, Name;
	TMessages Messages;
	TPageCount Count;
	std::map<std::string, std::unique_ptr<TFieldVariable>> Fields;
	Rml::Context *Context = nullptr;
	Rml::ElementDocument *Document = nullptr;
	Rml::DataModelHandle Model;
	std::set<std::string> Joined, Opened, Textures; // whole paths
	const TDeadline *Deadline = nullptr;            // of the call that is running
	bool WasLoaded = false;                         // all of its elements could be read in time

	std::string Problem;
	int Late = 0;
	bool WasDrawnLate = false;
	bool IsLate = false;   // something was left out: once more from the beginning
	int Pending = 0;       // updates that must follow
	double NextUpdate = 0; // for what moves by itself
	unsigned Generation = 0;
	bool IsHeld = false; // the left button
	TPress Press = TPress::None;
	std::vector<TPageAction> Actions;
	double SpentMs = 0;
	TDrawing::TRecord Drawn; // the last picture, while nothing has changed since
	bool DrawnSmooth = false;
};

// Every call into RmlUi goes through here.
template <typename TJob> void TPage::Do(TJob Job)
{
	if (Context == nullptr || !Problem.empty()) return;
	TPage *const Before = std::exchange(Shared->Current, this);
	{
		const TDeadline Its(MaxPageMs, &Count);
		const TDeadline *const Outer = std::exchange(Deadline, &Its);
		try {
			Job();
		} catch (const std::exception &Error) {
			// RmlUi may be left half way: the page is closed.
			try {
				Problem = std::format("{}: {}", Source.FileName, Error.what());
			} catch (...) {
				Problem = "error";
			}
		}
		if (Its.Passed()) {
			IsLate = true;
			++Late;
		}
		SpentMs += Its.SpentMs();
		Deadline = Outer;
	}
	Press = TPress::None;
	Drawn.Forget();
	Pending = 2; // the second for what the first has moved
	Shared->Current = Before;
}

// Whether there is something new.
bool TPage::ReadData()
{
	bool Result = false;
	for (const auto &[Field, Variable] : Fields) {
		if (!Variable->HasNews()) continue;
		Model.DirtyVariable(Field);
		Result = true;
	}
	return Result;
}

// After a call that ran out of time: whatever it left out is worked out anew.
void TPage::Again()
{
	IsLate = false;
	Model.DirtyAllVariables();
	Document->SetStyleSheetContainer(Document->GetStyleSheetContainer()->CombineStyleSheetContainer(Rml::StyleSheetContainer()));
	const Rml::Vector2i Size = Context->GetDimensions();
	Context->SetDimensions({Size.x + 1, Size.y});
	Context->SetDimensions(Size);
}

std::string TPage::FirstOf(std::vector<std::string> Its) const
{
	std::string Result;
	for (std::size_t Index = 0; Index < (std::min)(Its.size(), FirstMessages); ++Index) Result.append(Index > 0 ? "\n" : "").append(Its[Index]);
	return Result;
}

std::string TPage::Load()
{
	const auto Text = Source.Read(Source.FileName);
	if (!Text) return Text.error();
	if (Text->size() > MaxFile) return std::format("{}: a file may have at most 256 KB", Source.FileName);
	if (!mods::IsValidUtf8(*Text)) return std::format("{} is not UTF-8", Source.FileName);
	const std::string Folder = Source.FileName.substr(0, Source.FileName.rfind('/') + 1);
	const auto Picture = [&](std::string_view Path) { return Path.starts_with('?') ? std::format("there is no file \"{}\"", Path) : PictureProblem(Path, Source.Read(Folder + std::string(Path))); };
	if (std::vector<std::string> Found = CheckPage(*Text, {Source.FileName, Source.Data.get(), Source.Actions, Picture}, FirstMessages); !Found.empty()) return FirstOf(std::move(Found));

	Context = Rml::CreateContext("page-" + std::to_string(Number), {160, 200}, &Shared->Drawing);
	if (Context == nullptr) return std::format("{}: there is no memory for it", Source.FileName);
	Refresh();
	Context->SetDefaultScrollBehavior(Rml::ScrollBehavior::Instant, 1);
	Count.Model = ModelName;
	Do([&] {
		Rml::DataModelConstructor Its = Context->CreateDataModel(ModelName);
		Model = Its.GetModelHandle();
		if (Source.Data != nullptr) {
			for (auto &[Field, Value] : Source.Data->All()) {
				auto &Variable = Fields[Field] = std::make_unique<TFieldVariable>(Value);
				(void)Its.BindCustomDataVariable(Field, Variable->Root());
			}
		}
		for (const std::string &Action : Source.Actions)
			(void)Its.BindEventCallback(Action, [this, Action](Rml::DataModelHandle, Rml::Event &Event, const Rml::VariantList &Arguments) { Answer(Action, Event, Arguments); });
		(void)ReadData();
		if (Context->LoadDocumentFromMemory(*Text, Prefix + Source.FileName) == nullptr) Document = nullptr;
		if (Document == nullptr || !WasLoaded) return;
		Document->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
		(void)Context->Update();
	});
	Count.Model = nullptr;
	Rml::Factory::ClearStyleSheetCache();
	if (!Problem.empty()) return Problem;
	std::vector<std::string> Found = Messages.Take();
	// The pictures of its styles.
	for (const std::string &Path : Joined) {
		if (Found.size() >= FirstMessages) break;
		if (Opened.contains(Path)) continue;
		const std::string File(Inside(Path));
		if (std::string Wrong = PictureProblem(File, Source.Read(File)); !Wrong.empty()) Found.push_back(std::format("{}: {}", Source.FileName, Wrong));
	}
	if (!Found.empty()) return FirstOf(std::move(Found));
	if (!WasLoaded) return std::format("{} takes too long", Source.FileName);
	if (Count.Elements > 2 * MaxElements) return TooMany();
	if (Document == nullptr) return std::format("{} can't be read", Source.FileName);
	if (const std::string_view Its = Trimmed(Document->GetTitle()); !Its.empty()) Name = Its;
	return {};
}

Rml::SharedPtr<Rml::StyleSheetContainer> TPage::WithBase(const Rml::StyleSheetContainer *Own) const
{
	const Rml::StyleSheetContainer &First = Source.IsOverlay ? *Shared->Overlay : *Shared->Style;
	const Rml::StyleSheetContainer Nothing;
	return First.CombineStyleSheetContainer(Own != nullptr ? *Own : Nothing);
}

// Its elements are there; nothing has been worked out yet.
void TPage::Loaded(Rml::ElementDocument *Its)
{
	Document = Its;
	WasLoaded = !Deadline->Passed();
	if (!WasLoaded) return;
	Its->SetStyleSheetContainer(WithBase(Its->GetStyleSheetContainer()));
}

// Its elements stay. The new styles are read as those of a page of their own that has nothing in it, and then tried: pictures are
// only asked for in use.
std::vector<std::string> TPage::Restyle()
{
	if (Context == nullptr || !Problem.empty()) return {};
	try {
		const auto Text = Source.Read(Source.FileName);
		if (!Text) return {Text.error()};
		const std::string Head = HeadOf(*Text);
		// What was told before is told again.
		TMessages Before = std::exchange(Messages, {Prefix, Source.FileName});
		Rml::SharedPtr<Rml::StyleSheetContainer> Old = Document->GetStyleSheetContainer()->CombineStyleSheetContainer(Rml::StyleSheetContainer()), New;
		const int Rules = std::exchange(Count.Rules, 0);
		Joined.clear();
		Opened.clear();
		bool IsInTime = false;
		Do([&] {
			Rml::StreamMemory Stream(reinterpret_cast<const Rml::byte *>(Head.data()), Head.size());
			Stream.SetSourceURL(Prefix + Source.FileName);
			const Rml::ElementPtr Its = Rml::Factory::InstanceDocumentStream(nullptr, &Stream, "body");
			const auto *Page = rmlui_dynamic_cast<const Rml::ElementDocument *>(Its.get());
			if (Page != nullptr) New = WithBase(Page->GetStyleSheetContainer());
			IsInTime = !Deadline->Passed();
		});
		Rml::Factory::ClearStyleSheetCache();
		std::vector<std::string> Found = Messages.Take();
		if (!IsInTime) Found.insert(Found.begin(), std::format("{} takes too long", Source.FileName));
		if (New == nullptr && Found.empty()) Found.push_back(std::format("{} can't be read", Source.FileName));
		const bool IsTried = Found.empty();
		if (IsTried) {
			Do([&] {
				Document->SetStyleSheetContainer(New);
				(void)Context->Update();
			});
			Found = Messages.Take();
		}
		Messages = std::move(Before);
		if (!Problem.empty()) return {}; // Update tells it
		// Those of the new styles must be there. Another one that isn't may be one of the old styles.
		std::set<std::string> Fresh;
		TPixels Pixels;
		const auto Look = [&](const std::string &Path, bool IsNeeded) {
			const std::string File(Inside(Path));
			const auto Bytes = Source.Read(File);
			std::string Wrong = PictureProblem(File, Bytes);
			if (Wrong.empty() && !Shared->Pictures.Png(*Bytes, Pixels)) Wrong = std::format("{} can't be read", File);
			if (Wrong.empty()) Fresh.insert(Path);
			else if (Wrong = std::format("{}: {}", Source.FileName, Wrong); (IsNeeded || Bytes) && !std::ranges::contains(Found, Wrong)) Found.push_back(std::move(Wrong));
		};
		for (const std::string &Path : Joined)
			if (!Opened.contains(Path)) Look(Path, true);
		const bool IsFine = Found.empty();
		for (const std::string &Path : Textures)
			if (!Joined.contains(Path)) Look(Path, false);
		Do([&] {
			for (const std::string &Path : Fresh) (void)Rml::ReleaseTexture(Path);
			if (IsTried && !IsFine) Document->SetStyleSheetContainer(Old);
		});
		if (!IsFine) Count.Rules = Rules;
		IsLate = true; // pictures may have another size
		if (Found.size() > FirstMessages) Found.resize(FirstMessages);
		return Found;
	} catch (const std::exception &Error) {
		return {std::format("{}: {}", Source.FileName, Error.what())};
	}
}

std::string TPage::Update()
{
	if (!Problem.empty()) return Problem;
	const unsigned Files = Shared->Pictures.Generation();
	const int LateBefore = Late;
	int Left = Pending;
	if (IsLate || Generation != Files) Left = 2;
	Generation = Files;
	// Most pages are idle in most pictures.
	bool HasNews = false;
	for (const auto &[Field, Variable] : Fields) HasNews = HasNews || Variable->IsNew();
	if (HasNews) Left = 2;
	if (Left == 0 && Now() < NextUpdate) return {};
	Do([this] {
		Refresh();
		(void)ReadData();
		if (IsLate) Again();
		(void)Context->Update();
		NextUpdate = Now() + Context->GetNextUpdateDelay();
	});
	Pending = (std::max)(Left - 1, 0);
	if (Late == LateBefore && !WasDrawnLate) Late = 0;
	if (Late >= MaxLate) Problem = std::format("{} takes too long", Source.FileName);
	else if (Count.Elements > 2 * MaxElements) Problem = TooMany();
	return Problem;
}

void TPage::Draw(IPainter &Painter, int x, int y, patella::platform::TEdgeRect Clip)
{
	const int Before = Pending, LateBefore = Late;
	const bool WasLate = IsLate, IsSmooth = Shared->Pictures.IsSmooth();
	if (Context == nullptr || !Problem.empty()) return;
	const Rml::Vector2i Size = Context->GetDimensions();
	if (Generation == Shared->Pictures.Generation() && DrawnSmooth == IsSmooth) {
		const TDeadline Its(MaxPageMs, &Count);
		bool IsDone = false;
		try {
			Shared->Drawing.Begin(Painter, x, y, Size.x, Size.y, Clip);
			IsDone = Shared->Drawing.Repeat(Drawn);
		} catch (...) {
			IsDone = true; // no memory: a part is missing in this picture
		}
		Shared->Drawing.End();
		SpentMs += Its.SpentMs();
		if (IsDone) return;
	}
	Drawn = {};
	DrawnSmooth = IsSmooth;
	TDrawing::TRecord New;
	Do([&] {
		Refresh();
		Shared->Drawing.Begin(Painter, x, y, Size.x, Size.y, Clip, &New);
		(void)Context->Render();
	});
	Shared->Drawing.End();
	if (Late == LateBefore && Problem.empty()) Drawn = std::move(New);
	Pending = Before;
	IsLate = WasLate; // what was left out here is drawn the next time
	WasDrawnLate = Late != LateBefore;
}

int TPage::ContentHeight()
{
	int Result = 0;
	Do([&] {
		Refresh();
		(void)ReadData();
		Document->SetProperty(Rml::PropertyId::Height, Rml::Property(Rml::Style::Height::Auto));
		Document->SetProperty(Rml::PropertyId::OverflowY, Rml::Property(Rml::Style::Overflow::Visible));
		(void)Context->Update();
		Result = static_cast<int>(std::ceil(Document->GetBox().GetSize(Rml::BoxArea::Margin).y));
		Document->RemoveProperty(Rml::PropertyId::Height);
		Document->RemoveProperty(Rml::PropertyId::OverflowY);
	});
	return Result;
}

// ---- Input ----

Rml::Element *TPage::TextField() const
{
	Rml::Element *Its = Context != nullptr ? Context->GetFocusElement() : nullptr;
	if (Its == nullptr || Its->HasAttribute("disabled")) return nullptr;
	if (Its->GetTagName() == "textarea") return Its;
	return Its->GetTagName() == "input" && Its->IsClassSet("text") ? Its : nullptr;
}

bool TPage::LeftButtonDown(int x, int y)
{
	bool Takes = false;
	Do([&] {
		(void)Context->ProcessMouseMove(x, y, 0);
		Rml::Element *const Field = TextField();
		Takes = !Context->ProcessMouseButtonDown(0, 0);
		IsHeld = true;
		if (Field == nullptr || TextField() != nullptr) return;
		// A button doesn't end the typing.
		for (Rml::Element *Its = Context->GetHoverElement(); Its != nullptr; Its = Its->GetParentNode()) {
			if (Its->GetTagName() != "button" && Its->GetTagName() != "input") continue;
			(void)Field->Focus();
			break;
		}
	});
	return Takes;
}

void TPage::KeyPress(TPageKey Key, bool Shift, bool Control)
{
	using namespace Rml::Input;
	constexpr std::array Keys{KI_ESCAPE, KI_RETURN, KI_RETURN, KI_TAB, KI_BACK, KI_DELETE, KI_LEFT, KI_RIGHT, KI_UP, KI_DOWN, KI_HOME, KI_END, KI_PRIOR, KI_NEXT, KI_A, KI_C, KI_V, KI_X};
	const auto Index = static_cast<std::size_t>(Key);
	if (Index >= Keys.size()) return;
	const int With = (Shift ? KM_SHIFT : 0) | (Control ? KM_CTRL : 0);
	Do([&] {
		Rml::Element *const Field = TextField();
		if (Field == nullptr) return;
		if (Field->GetTagName() == "input") {
			if (Key == TPageKey::HeldReturn) return;
			if (Key == TPageKey::Return) Press = TPress::Fresh;
		}
		(void)Context->ProcessKeyDown(Keys[Index], With);
		if (Key != TPageKey::Tab) return;
		// From one text field to the next: the rest of the page has no keys.
		for (int Tries = 0; Tries < 200 && TextField() == nullptr; ++Tries) (void)Context->ProcessKeyDown(KI_TAB, With);
		if (TextField() == nullptr) (void)Field->Focus();
	});
}

void TPage::Answer(const std::string &Action, Rml::Event &Event, const Rml::VariantList &Arguments)
{
	try {
		if (Actions.size() >= MaxActions) return;
		const Rml::EventId Id = Event.GetId();
		const bool IsAnswer = Id == Rml::EventId::Click || Id == Rml::EventId::Change || Id == Rml::EventId::Submit;
		TPageAction Its{Action, {}, IsAnswer && Press != TPress::None, IsAnswer && Press == TPress::Answered};
		for (const Rml::Variant &Argument : Arguments) Its.Arguments.push_back(FromVariant(Argument));
		Actions.push_back(std::move(Its));
		if (Actions.back().IsPress) Press = TPress::Answered;
	} catch (...) {
		// It is as if nothing was pressed.
	}
}

// ---- Files. RmlUi knows them by the number of the page and the name: "3/icons/a.png". ----

void TPage::Join(Rml::String &Whole, const Rml::String &From, const Rml::String &Path)
{
	const std::size_t Folder = From.rfind('/');
	// One that begins with '/' stays so; Source.Read refuses it.
	Whole = (Path.starts_with('/') || Folder == Rml::String::npos ? Prefix : From.substr(0, Folder + 1)) + Path;
	Joined.insert(Whole);
}

bool TPage::ReadFile(std::string_view Path, std::string &Out)
{
	const std::string_view File = Inside(Path);
	auto Text = File.empty() ? std::unexpected(std::format("there is no file \"{}\"", Path)) : Source.Read(File);
	if (Text && Text->size() > MaxFile) Text = std::unexpected(std::format("{}: a file may have at most 256 KB", File));
	if (Text && !mods::IsValidUtf8(*Text)) Text = std::unexpected(std::format("{} is not UTF-8", File));
	Opened.emplace(Path);
	if (!Text) {
		Messages.AddAbout(Text.error());
		return false;
	}
	Out = std::move(*Text);
	return true;
}

bool TPage::ReadPicture(const std::string &Path, TPixels &Out)
{
	const std::string File(Inside(Path));
	const auto Bytes = File.empty() ? std::unexpected(std::format("there is no file \"{}\"", Path)) : Source.Read(File);
	std::string Wrong = PictureProblem(File, Bytes);
	if (Wrong.empty() && !Shared->Pictures.Png(*Bytes, Out)) Wrong = std::format("{} can't be read", File);
	Textures.insert(Path);
	if (Wrong.empty()) return true;
	Messages.AddAbout(Wrong);
	return false;
}

// ---- The interfaces. Nothing may be thrown into RmlUi. ----

// The page whose call is running.
TPage *Asking() { return Shared != nullptr ? Shared->Current : nullptr; }

void TSystem::JoinPath(Rml::String &Joined, const Rml::String &Document, const Rml::String &Path)
{
	Joined.clear();
	try {
		if (Asking() != nullptr) Asking()->Join(Joined, Document, Path);
	} catch (...) {
		// There is no such file.
	}
}

bool TSystem::LogMessage(Rml::Log::Type Type, const Rml::String &Message)
{
	try {
		if (Asking() != nullptr && Type != Rml::Log::LT_INFO && Type != Rml::Log::LT_DEBUG) Asking()->Hear(Message, Type == Rml::Log::LT_ASSERT);
	} catch (...) {
		// Lost.
	}
	return true;
}

void TSystem::SetClipboardText(const Rml::String &Text)
{
	try {
		Shared->Pictures.SetClipboardText(Text);
	} catch (...) {
		// The clipboard stays as it is.
	}
}

void TSystem::GetClipboardText(Rml::String &Text)
{
	try {
		Text = CutText(Shared->Pictures.ClipboardText());
	} catch (...) {
		Text.clear();
	}
}

Rml::FileHandle TFiles::Open(const Rml::String &Path)
{
	try {
		auto File = std::make_unique<TFile>();
		if (Asking() == nullptr || !Asking()->ReadFile(Path, File->Text)) return 0;
		return reinterpret_cast<Rml::FileHandle>(File.release());
	} catch (...) {
		return 0;
	}
}

void TLoadPlugin::OnDocumentLoad(Rml::ElementDocument *Document)
{
	if (Asking() != nullptr) Asking()->Loaded(Document);
}

TShared::TShared(IPictures &From) : Pictures(From),
									Drawing([](const std::string &Path, TPixels &Out) { return Asking() != nullptr && Asking()->ReadPicture(Path, Out); }),
									Fonts(From, Drawing), Sprites(From, Drawing, Fonts), Things(Sprites)
{
}

} // namespace

bool StartPages(IPictures &Pictures)
{
	if (Shared != nullptr) return true;
	try {
		Shared = std::make_unique<TShared>(Pictures);
		if (StartLibrary({&Shared->System, &Shared->Files, &Shared->Drawing, &Shared->Fonts})) {
			Rml::RegisterPlugin(&Shared->Plugin);
			Shared->Skins = std::make_unique<TSkinInstancer>(Pictures, Shared->Drawing);
			Rml::Factory::RegisterDecoratorInstancer("skin", Shared->Skins.get());
			Rml::Factory::RegisterElementInstancer("item", &Shared->Things);
			Rml::Factory::RegisterElementInstancer("outfit", &Shared->Things);
			const TOwnStyles Own;
			Shared->Style = Rml::Factory::InstanceStyleSheetString(BaseStyle);
			const auto Over = Rml::Factory::InstanceStyleSheetString(OverlayStyle);
			if (Shared->Style != nullptr && Over != nullptr) {
				Shared->Overlay = Shared->Style->CombineStyleSheetContainer(*Over);
				return true;
			}
		}
	} catch (...) {
		// As when RmlUi refuses.
	}
	EndPages();
	return false;
}

void EndPages() noexcept
{
	if (Shared == nullptr) return;
	Shared->Style.reset();
	Shared->Overlay.reset();
	EndLibrary();
	Shared.reset();
}

std::expected<std::unique_ptr<IPage>, std::string> LoadPage(const TPageSource &Source, std::string_view ModName)
{
	try {
		if (Shared == nullptr) return std::unexpected("there are no windows");
		auto Page = std::make_unique<TPage>(Source, ModName);
		if (std::string Problem = Page->Load(); !Problem.empty()) return std::unexpected(std::move(Problem));
		return Page;
	} catch (const std::exception &Error) {
		return std::unexpected(std::format("{}: {}", Source.FileName, Error.what()));
	}
}

} // namespace patella::ui

#include "ui/Page.h"

#include "ui/BaseStyle.h"
#include "ui/ChatElement.h"
#include "ui/Data.h"
#include "ui/Drawing.h"
#include "ui/Fonts.h"
#include "ui/Library.h"
#include "ui/MinimapElement.h"
#include "ui/PageCheck.h"
#include "ui/RmlPage.h"
#include "ui/SecretElement.h"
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
#include <optional>
#include <set>
#include <utility>

namespace patella::ui {

namespace {

constexpr std::size_t MaxFile = 256 * 1024;
constexpr std::size_t MaxMessages = 20; // of one page
constexpr std::size_t MaxActions = 100; // not taken yet
constexpr int MaxLate = 3;              // times in a row
constexpr int MaxPageSize = 8192;
constexpr float WheelPixels = 42, RmlWheelPixels = 80; // three lines, and RmlUi's unit
constexpr const char *ModelName = "m";
constexpr std::size_t MaxTooltip = 255; // characters

int KeysOf(const TModifiers &Held)
{
	using namespace Rml::Input;
	return (Held.Shift ? KM_SHIFT : 0) | (Held.Alt ? KM_ALT : 0) | (Held.Control ? KM_CTRL : 0);
}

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

constexpr std::array<std::string_view, 9> Consequences{"Got empty compiled geometry",
	"Failed to create element", "Unable to open file", "Failed to load style sheet", "Could not load texture", "Could not add data-", "Decorator '", "Failed to instance text element", "Invalid element in data-for"};

bool IsDigit(char Letter) { return Letter >= '0' && Letter <= '9'; }

// ---- What RmlUi asks of the client ----

class TSystem final : public Rml::SystemInterface {
public:
	double GetElapsedTime() override { return Now(); }
	void JoinPath(Rml::String &Joined, const Rml::String &Document, const Rml::String &Path) override;
	bool LogMessage(Rml::Log::Type Type, const Rml::String &Message) override;
	void SetMouseCursor(const Rml::String &Name) override
	{
		if (RunningPage() != nullptr) RunningPage()->SetCursor(Name);
	}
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
	void SetStyle(const Rml::StyleSheetContainer &Its)
	{
		auto Whole = FirstRules->CombineStyleSheetContainer(Its);
		auto Over = Whole->CombineStyleSheetContainer(*OverlayRules), All = Whole->CombineStyleSheetContainer(*ScreenRules);
		Style = std::move(Whole);
		Overlay = std::move(Over);
		Screen = std::move(All);
	}

	IPictures &Pictures;
	TSystem System;
	TFiles Files;
	TDrawing Drawing;
	TFonts Fonts;
	TSprites Sprites;
	TThingInstancer Things;
	TMinimapInstancer Minimaps;
	TChatInstancer Chats;
	TSecretInstancer SecretFields;
	TLoadPlugin Plugin;
	std::unique_ptr<TSkinInstancer> Skins;                                          // made when RmlUi runs
	Rml::SharedPtr<Rml::StyleSheetContainer> FirstRules, OverlayRules, ScreenRules; // BaseStyle.h's
	Rml::SharedPtr<Rml::StyleSheetContainer> Style, Overlay, Screen;                // SetBaseStyle's, with those
	Rml::SharedPtr<Rml::StyleSheetContainer> Skin;                                  // SetSkinStyle's, or null
	int LastNumber = 0;
	TRmlPage *Current = nullptr; // whose call is running
};
std::unique_ptr<TShared> Shared;

TRmlPage *Asking() { return RunningPage(); }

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
									Fonts(From, Drawing), Sprites(From, Drawing, Fonts), Things(Sprites), Minimaps(From, Drawing), Chats(From, Drawing, Fonts), SecretFields(From, Drawing, Fonts)
{
}

// ---- A page of a mod ----

class TPage final : public TRmlPage {
public:
	TPage(const TPageSource &Its, std::string_view ModName) : TRmlPage(std::string(ModName), Its.FileName, Its.IsOverlay ? TPageKind::Overlay : TPageKind::Window), File(AddFile(Its)) {}

	// Empty: it is there.
	std::string Load();
	void Loaded(Rml::ElementDocument *Its) override;

private:
	std::shared_ptr<TPageFile> File;
	bool WasLoaded = false; // all of its elements could be read in time
};

std::string TPage::Load()
{
	const auto Text = ReadWhole(*File);
	if (!Text) return Text.error();
	if (!MakeContext("page-" + std::to_string(File->Number))) return std::format("{}: there is no memory for it", What);
	Count.Model = ModelName;
	Do([&] {
		Bind(*File, ModelName);
		(void)ReadData();
		if (Context->LoadDocumentFromMemory(*Text, File->Whole()) == nullptr) Document = nullptr;
		if (Document == nullptr || !WasLoaded) return;
		Document->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
		(void)Context->Update();
	});
	Count.Model = nullptr;
	Rml::Factory::ClearStyleSheetCache();
	if (!Problem.empty()) return Problem;
	std::vector<std::string> Found = Messages.Take();
	FindPictures(*File, Found);
	if (!Found.empty()) return FirstOf(Found);
	if (!WasLoaded) return std::format("{} takes too long", What);
	if (Count.Elements > 2 * Count.MostElements()) return std::format("{}: {}", What, Count.TooManyElements());
	if (Document == nullptr) return std::format("{} can't be read", What);
	if (const std::string_view Its = Trimmed(Document->GetTitle()); !Its.empty()) Name = Its;
	return {};
}

// Its elements are there; nothing has been worked out yet.
void TPage::Loaded(Rml::ElementDocument *Its)
{
	Document = Its;
	WasLoaded = !Deadline->Passed();
	if (!WasLoaded) return;
	Sheets.push_back({File, {}, StylesOf(*Its), Count.Rules});
	Its->SetStyleSheetContainer(AllStyles());
}

// ---- The client's own styles ----

// Nothing of a page but its limits.
class TStyleReader final : public TRmlPage {
public:
	explicit TStyleReader(std::string_view File) : TRmlPage("", std::string(File), TPageKind::Window) { Count.IsBase = true; }
	std::expected<Rml::SharedPtr<Rml::StyleSheetContainer>, std::string> Read(std::string_view Text);
};

std::expected<Rml::SharedPtr<Rml::StyleSheetContainer>, std::string> TStyleReader::Read(std::string_view Text)
{
	const auto Refuse = [this](std::string_view Reason) { return std::unexpected(std::format("{}: {}", What, Reason)); };
	if (Text.size() > MaxFile) return Refuse("a file may have at most 256 KB");
	if (!mods::IsValidUtf8(Text)) return Refuse("it is not UTF-8");
	const TPageSource Source{What, [](std::string_view Path) -> std::expected<std::string, std::string> { return std::unexpected(std::format("there is no file \"{}\"", Path)); }, nullptr, {}, false};
	const auto File = AddFile(Source);
	Rml::SharedPtr<Rml::StyleSheetContainer> Rules;
	bool IsInTime = true;
	{
		const TPlace Its(*this); // without a context: RmlUi's isn't safe where memory ends while it is made
		Rml::StreamMemory Stream(reinterpret_cast<const Rml::byte *>(Text.data()), Text.size());
		Stream.SetSourceURL(File->Whole());
		Rules = Rml::Factory::InstanceStyleSheetStream(&Stream);
		IsInTime = !Deadline->Passed();
	}
	const std::vector<std::string> Found = Messages.Take();
	if (!Found.empty()) return std::unexpected(FirstOf(Found));
	if (!IsInTime) return Refuse("it takes too long");
	if (Rules == nullptr) return Refuse("it can't be read");
	return Rules;
}

} // namespace

std::string SetBaseStyle(std::string_view Text)
{
	try {
		if (Shared == nullptr) return "there are no windows";
		auto Its = TStyleReader(BaseStyleFile).Read(Text);
		if (!Its) return Its.error();
		Shared->SetStyle(**Its);
		return {};
	} catch (const std::bad_alloc &) {
		throw;
	} catch (const std::exception &Error) {
		return std::format("{}: {}", BaseStyleFile, Error.what());
	}
}

std::string SetSkinStyle(std::string_view Text)
{
	constexpr std::string_view File = "style.rcss";
	try {
		if (Shared == nullptr) return "there are no windows";
		if (Text.empty()) {
			Shared->Skin.reset();
			return {};
		}
		auto Its = TStyleReader(File).Read(Text);
		if (!Its) return Its.error();
		Shared->Skin = std::move(*Its);
		return {};
	} catch (const std::bad_alloc &) {
		throw;
	} catch (const std::exception &Error) {
		return std::format("{}: {}", File, Error.what());
	}
}

// ---- What RmlUi says ----

void TMessages::Hear(std::string_view Message, bool IsLate)
{
	if (Message.starts_with(OwnMessage)) {
		Flush();
		Waiting = Message.substr(1);
		return;
	}
	const bool HasOwn = !Waiting.empty();
	if (HasOwn && Message.starts_with("Syntax error parsing")) {
		// The place of what was told before.
		Add(About(PlaceOf(Message).first, std::exchange(Waiting, {})));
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
	Add(About(Place, Rest));
	LastIsExpression = All.size() > Before && Message.starts_with("Error in data expression");
}

void TMessages::Add(std::string Message)
{
	LastIsExpression = false;
	if (Known.size() < MaxMessages && Known.insert(Message).second) All.push_back(std::move(Message));
}

std::vector<std::string> TMessages::Take()
{
	Flush();
	return std::exchange(All, {});
}

void TMessages::Flush()
{
	if (!Waiting.empty()) Add(About({}, std::exchange(Waiting, {})));
}

std::string TMessages::About(std::string_view Place, std::string_view What) const
{
	const std::string_view Its = Place.empty() ? std::string_view(FileName) : Place;
	return Its.empty() ? std::string(What) : std::format("{}: {}", Its, What);
}

// "a.rcss:12" and the message without it; empty: it has no line, the message only loses the file's number.
std::pair<std::string, std::string> TMessages::PlaceOf(std::string_view Message) const
{
	std::string Whole(Trimmed(Message));
	// The first "3/" of one of the files.
	std::size_t Start = std::string::npos, Name = 0;
	for (std::size_t Pos = 0; Pos < Whole.size() && Start == std::string::npos; ++Pos) {
		if (!IsDigit(Whole[Pos]) || (Pos > 0 && Whole[Pos - 1] != ' ')) continue;
		int Number = 0;
		const auto [End, Error] = std::from_chars(Whole.data() + Pos, Whole.data() + Whole.size(), Number);
		if (Error != std::errc() || End == Whole.data() + Whole.size() || *End != '/' || !Files->contains(Number)) continue;
		Start = Pos;
		Name = static_cast<std::size_t>(End - Whole.data()) + 1;
	}
	std::string Result;
	if (Start != std::string::npos) {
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
			Whole.erase(Start, Name - Start);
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

// ---- What the pages share ----

bool PagesRun() { return Shared != nullptr; }
TRmlPage *RunningPage() { return Shared != nullptr ? Shared->Current : nullptr; }
int NextFileNumber() { return ++Shared->LastNumber; }
TDrawing &PageDrawing() { return Shared->Drawing; }
TChatInstancer &PageChats() { return Shared->Chats; }

void RefreshPictures()
{
	Shared->Fonts.Refresh();
	Shared->Skins->Refresh();
	Shared->Sprites.Refresh();
}

// ---- A page and its files ----

std::string TPageFile::PictureProblem(std::string_view Path) const
{
	const std::string File(Inside(Path));
	return ui::PictureProblem(File, Source.Read(File));
}

TRmlPage::TRmlPage(std::string TheName, std::string TheWhat, TPageKind TheKind)
	: Name(std::move(TheName)), What(std::move(TheWhat)), PageKind(TheKind), MostMs(TheKind == TPageKind::Screen ? MaxScreenMs : MaxPageMs), Messages(What, Files), Base(BaseOf(TheKind))
{
	Count.IsScreen = TheKind == TPageKind::Screen;
}

Rml::SharedPtr<Rml::StyleSheetContainer> TRmlPage::BaseOf(TPageKind Its)
{
	return Its == TPageKind::Screen ? Shared->Screen : Its == TPageKind::Overlay ? Shared->Overlay
																				 : Shared->Style;
}

TRmlPage::~TRmlPage() { Close(); }

void TRmlPage::Close() noexcept
{
	Problem.clear();
	Do([this] {
		try {
			Context->UnloadAllDocuments();
		} catch (const std::exception &) {
			// No memory. The context's destructor goes on with it; an exception that begins there would end the client.
		}
		Rml::RemoveContext(Context->GetName());
		Context = nullptr;
		for (const auto &[Number, File] : Files)
			for (const std::string &Path : File->Textures) Rml::ReleaseTexture(Path);
	});
	Context = nullptr;
}

std::shared_ptr<TPageFile> TRmlPage::AddFile(const TPageSource &Source)
{
	auto Result = std::make_shared<TPageFile>(Source, NextFileNumber());
	Files.emplace(Result->Number, Result);
	return Result;
}

TPageFile *TRmlPage::FileOf(std::string_view Path) const
{
	int Number = 0;
	const auto [End, Error] = std::from_chars(Path.data(), Path.data() + Path.size(), Number);
	const auto Found = Files.find(Number);
	return Error == std::errc() && Found != Files.end() && Path.starts_with(Found->second->Prefix) ? Found->second.get() : nullptr;
}

std::expected<std::string, std::string> TRmlPage::ReadWhole(const TPageFile &File) const
{
	const TPageSource &Source = File.Source;
	auto Text = Source.Read(Source.FileName);
	if (!Text) return Text;
	if (Text->size() > MaxFile) return std::unexpected(std::format("{}: a file may have at most 256 KB", Source.FileName));
	if (!mods::IsValidUtf8(*Text)) return std::unexpected(std::format("{} is not UTF-8", Source.FileName));
	const std::string Folder = Source.FileName.substr(0, Source.FileName.rfind('/') + 1);
	const auto Picture = [&](std::string_view Path) { return Path.starts_with('?') ? std::format("there is no file \"{}\"", Path) : PictureProblem(Path, Source.Read(Folder + std::string(Path))); };
	if (const std::vector<std::string> Found = CheckPage(*Text, {Source.FileName, Source.Data.get(), Source.Actions, Picture, Count.IsScreen}, FirstMessages); !Found.empty()) return std::unexpected(FirstOf(Found));
	return Text;
}

bool TRmlPage::MakeContext(const std::string &ContextName)
{
	Context = Rml::CreateContext(ContextName, {160, 200}, &Shared->Drawing);
	if (Context == nullptr) return false;
	RefreshPictures();
	Context->SetDefaultScrollBehavior(Rml::ScrollBehavior::Instant, 1);
	return true;
}

void TRmlPage::Bind(TPageFile &File, const std::string &ItsName)
{
	Rml::DataModelConstructor Its = Context->CreateDataModel(ItsName);
	File.Model = Its.GetModelHandle();
	if (File.Source.Data != nullptr) {
		for (auto &[Field, Value] : File.Source.Data->All()) {
			auto &Variable = File.Fields[Field] = std::make_unique<TFieldVariable>(Value);
			(void)Its.BindCustomDataVariable(Field, Variable->Root());
		}
	}
	for (const std::string &Action : File.Source.Actions)
		(void)Its.BindEventCallback(Action, [this, &File, Action](Rml::DataModelHandle, Rml::Event &Event, const Rml::VariantList &Arguments) {
			try {
				Answer(File, Action, Event, Arguments);
			} catch (...) {
				// It is as if nothing was pressed.
			}
		});
}

void TRmlPage::FindPictures(const TPageFile &File, std::vector<std::string> &Out) const
{
	for (const std::string &Path : File.Joined) {
		if (Out.size() >= FirstMessages) break;
		if (File.Opened.contains(Path)) continue;
		if (const std::string Wrong = File.PictureProblem(Path); !Wrong.empty()) Out.push_back(std::format("{}: {}", File.Source.FileName, Wrong));
	}
}

std::string TRmlPage::FirstOf(const std::vector<std::string> &Its)
{
	std::string Result;
	for (std::size_t Index = 0; Index < (std::min)(Its.size(), FirstMessages); ++Index) Result.append(Index > 0 ? "\n" : "").append(Its[Index]);
	return Result;
}

Rml::SharedPtr<Rml::StyleSheetContainer> TRmlPage::StylesOf(const Rml::ElementDocument &Its)
{
	const Rml::StyleSheetContainer *const Own = Its.GetStyleSheetContainer();
	return Own != nullptr ? Own->CombineStyleSheetContainer(Rml::StyleSheetContainer()) : nullptr;
}

Rml::SharedPtr<Rml::StyleSheetContainer> TRmlPage::AllStyles() const
{
	auto Result = Base->CombineStyleSheetContainer(Rml::StyleSheetContainer());
	for (const TSheet &Sheet : Sheets)
		if (Sheet.Rules != nullptr) Result = Result->CombineStyleSheetContainer(*Sheet.Rules);
	if (Shared->Skin != nullptr) Result = Result->CombineStyleSheetContainer(*Shared->Skin);
	return Result;
}

// ---- Every call into RmlUi ----

TRmlPage::TPlace::TPlace(TRmlPage &It) : Page(It), Before(std::exchange(Shared->Current, &It)), Its(It.MostMs, &It.Count), Outer(std::exchange(It.Deadline, &Its)) {}

TRmlPage::TPlace::~TPlace()
{
	if (Its.Passed()) {
		Page.IsLate = true;
		++Page.Late;
	}
	Page.SpentMs += Its.SpentMs();
	Page.Deadline = Outer;
	++Page.Calls;
	Page.Press = TPress::None;
	Page.Drawn.Forget();
	Page.Pending = 2; // the second for what the first has moved
	Shared->Current = Before;
}

void TRmlPage::Break(const std::exception &Error) noexcept
{
	try {
		Problem = std::format("{}: {}", What, dynamic_cast<const std::bad_alloc *>(&Error) != nullptr ? "no memory" : Error.what());
	} catch (...) {
		Problem = "no memory";
	}
}

// Whether there is something new.
bool TRmlPage::ReadData()
{
	bool Result = false;
	for (const auto &[Number, File] : Files) {
		for (const auto &[Field, Variable] : File->Fields) {
			if (!Variable->HasNews()) continue;
			File->Model.DirtyVariable(Field);
			Result = true;
		}
	}
	return Result;
}

// After a call that ran out of time: whatever it left out is worked out anew.
void TRmlPage::Again()
{
	IsLate = false;
	for (const auto &[Number, File] : Files)
		if (File->Model) File->Model.DirtyAllVariables();
	Document->SetStyleSheetContainer(AllStyles());
	const Rml::Vector2i Size = Context->GetDimensions();
	Context->SetDimensions({Size.x + 1, Size.y});
	Context->SetDimensions(Size);
}

void TRmlPage::SetSize(int Width, int Height)
{
	const Rml::Vector2i Size{std::clamp(Width, 1, MaxPageSize), std::clamp(Height, 1, MaxPageSize)};
	if (Context != nullptr && Context->GetDimensions() != Size) Do([&] { Context->SetDimensions(Size); });
}

std::vector<std::string> TRmlPage::TakeMessages()
{
	try {
		return Messages.Take();
	} catch (...) {
		return {};
	}
}

// Its elements stay. The new styles are read as those of a page of their own that has nothing in it, and then tried: pictures are
// only asked for in use.
std::vector<std::string> TRmlPage::Restyle()
{
	if (Context == nullptr || !Problem.empty()) return {};
	std::vector<TSheet> Old;
	const auto OldBase = Base;
	std::optional<TMessages> Before; // what was told before is told again
	const int Rules = Count.Rules;
	bool IsBegun = false;
	try {
		std::vector<TSheet> New = Sheets;
		for (TSheet &Sheet : New) {
			auto Text = Sheet.File->Source.Read(Sheet.File->Source.FileName);
			if (!Text) return {Text.error()};
			Sheet.Text = HeadOf(*Text);
		}
		std::vector<std::string> Found;
		Old = Sheets;
		Before = std::exchange(Messages, TMessages(What, Files));
		IsBegun = true;
		Base = BaseOf(PageKind);
		for (TSheet &Sheet : New) {
			const std::string &FileName = Sheet.File->Source.FileName;
			Messages = TMessages(FileName, Files);
			Sheet.File->Joined.clear();
			Sheet.File->Opened.clear();
			Count.Rules -= Sheet.Number;
			const int Others = Count.Rules;
			bool IsRead = false, IsInTime = false;
			Do([&] {
				Rml::StreamMemory Stream(reinterpret_cast<const Rml::byte *>(Sheet.Text.data()), Sheet.Text.size());
				Stream.SetSourceURL(Sheet.File->Whole());
				const Rml::ElementPtr Its = Rml::Factory::InstanceDocumentStream(nullptr, &Stream, "body");
				if (const auto *Page = rmlui_dynamic_cast<const Rml::ElementDocument *>(Its.get())) {
					IsRead = true;
					Sheet.Rules = StylesOf(*Page);
				}
				IsInTime = !Deadline->Passed();
			});
			Sheet.Number = Count.Rules - Others;
			std::vector<std::string> Its = Messages.Take();
			if (!IsInTime) Its.insert(Its.begin(), std::format("{} takes too long", FileName));
			if (!IsRead && Its.empty()) Its.push_back(std::format("{} can't be read", FileName));
			Found.insert(Found.end(), Its.begin(), Its.end());
			std::ranges::replace_if(Sheets, [&Sheet](const TSheet &One) { return One.File == Sheet.File; }, Sheet);
		}
		Rml::Factory::ClearStyleSheetCache();
		const bool IsTried = Found.empty();
		if (IsTried) {
			Messages = TMessages(What, Files);
			Do([&] {
				Document->SetStyleSheetContainer(AllStyles());
				(void)Context->Update();
			});
			Found = Messages.Take();
		}
		Messages = std::move(*Before);
		Before.reset();
		if (!Problem.empty()) return {}; // Update tells it
		// Those of the new styles must be there. Another one that isn't may be one of the old styles.
		std::set<std::string> Fresh;
		TPixels Pixels;
		const auto Look = [&](const TPageFile &File, const std::string &Path, bool IsNeeded) {
			const std::string Its(File.Inside(Path));
			const auto Bytes = File.Source.Read(Its);
			std::string Wrong = PictureProblem(Its, Bytes);
			if (Wrong.empty() && !Shared->Pictures.Png(*Bytes, Pixels)) Wrong = std::format("{} can't be read", Its);
			if (Wrong.empty()) Fresh.insert(Path);
			else if (Wrong = std::format("{}: {}", File.Source.FileName, Wrong); (IsNeeded || Bytes) && !std::ranges::contains(Found, Wrong)) Found.push_back(std::move(Wrong));
		};
		for (const TSheet &Sheet : New)
			for (const std::string &Path : Sheet.File->Joined)
				if (!Sheet.File->Opened.contains(Path)) Look(*Sheet.File, Path, true);
		const bool IsFine = Found.empty();
		for (const auto &[Number, File] : Files)
			for (const std::string &Path : File->Textures)
				if (!File->Joined.contains(Path)) Look(*File, Path, false);
		if (!IsFine) {
			Sheets = std::move(Old);
			Base = OldBase;
			Count.Rules = Rules;
		}
		IsBegun = false;
		Do([&] {
			for (const std::string &Path : Fresh) (void)Rml::ReleaseTexture(Path);
			if (IsTried && !IsFine) Document->SetStyleSheetContainer(AllStyles());
		});
		IsLate = true; // pictures may have another size
		if (Found.size() > FirstMessages) Found.resize(FirstMessages);
		return Found;
	} catch (const std::exception &Error) {
		if (Before) Messages = std::move(*Before);
		if (IsBegun) {
			Sheets = std::move(Old);
			Base = OldBase;
			Count.Rules = Rules;
			Do([&] { Document->SetStyleSheetContainer(AllStyles()); });
			IsLate = true;
		}
		return {std::format("{}: {}", What, Error.what())};
	}
}

std::string TRmlPage::Update()
{
	if (!Problem.empty()) return Problem;
	const unsigned ReadAs = Shared->Pictures.Generation();
	const int LateBefore = Late;
	int Left = Pending;
	if (IsLate || Generation != ReadAs) Left = 2;
	Generation = ReadAs;
	// Most pages are idle in most pictures.
	bool HasNews = false;
	for (const auto &[Number, File] : Files)
		for (const auto &[Field, Variable] : File->Fields) HasNews = HasNews || Variable->IsNew();
	if (HasNews) Left = 2;
	const bool HasChats = Count.IsScreen && Context != nullptr;
	if (HasChats && Shared->Chats.HasNews(*Context)) Left = 2;
	if (Left == 0 && Now() < NextUpdate) return {};
	Do([this, HasChats] {
		RefreshPictures();
		(void)ReadData();
		if (IsLate) Again();
		if (HasChats) Shared->Chats.Take(*Context);
		(void)Context->Update();
		if (HasChats) {
			// A box has its size only now; one more where a scroll bar has come with it.
			for (int Times = 0; Times < 2 && Shared->Chats.Fit(*Context); ++Times) (void)Context->Update();
			Shared->Chats.Follow(*Context);
		}
		NextUpdate = Now() + Context->GetNextUpdateDelay();
	});
	Pending = (std::max)(Left - 1, 0);
	if (Late == LateBefore && !WasDrawnLate) Late = 0;
	if (Late >= MaxLate) Problem = std::format("{} takes too long", What);
	else if (Count.Elements > 2 * Count.MostElements()) Problem = std::format("{}: {}", What, Count.TooManyElements());
	if (Problem.empty() && Late == LateBefore) Settled();
	return Problem;
}

void TRmlPage::Draw(IPainter &Painter, int x, int y, patella::platform::TEdgeRect Clip)
{
	const int Before = Pending, LateBefore = Late;
	const bool WasLate = IsLate, IsSmooth = Shared->Pictures.IsSmooth();
	if (Context == nullptr || !Problem.empty()) return;
	TDrawing &Drawing = Shared->Drawing;
	const Rml::Vector2i Size = Context->GetDimensions();
	// False: the record isn't of this picture.
	const auto Repeat = [&](bool IsFromNow) {
		const TDeadline Its(MostMs, &Count);
		bool IsDone = false;
		try {
			Drawing.Begin(Painter, x, y, Size.x, Size.y, Clip);
			if (IsFromNow) Drawing.Play(Drawn);
			IsDone = IsFromNow || Drawing.Repeat(Drawn);
		} catch (...) {
			IsDone = true; // no memory: a part is missing in this picture
		}
		Drawing.End();
		SpentMs += Its.SpentMs();
		return IsDone;
	};
	if (Generation == Shared->Pictures.Generation() && DrawnSmooth == IsSmooth && Repeat(false)) return;
	Drawn = {};
	DrawnSmooth = IsSmooth;
	TDrawing::TRecord New;
	// The client's parts of the screen may draw pages of mods: not while RmlUi draws.
	const bool OnlyRecord = Count.IsScreen;
	Do([&] {
		RefreshPictures();
		Drawing.Begin(Painter, x, y, Size.x, Size.y, Clip, &New, OnlyRecord);
		(void)Context->Render();
	});
	Drawing.End();
	const bool IsWhole = Late == LateBefore;
	if (Problem.empty() && (IsWhole || OnlyRecord)) Drawn = std::move(New);
	Pending = Before;
	IsLate = WasLate; // what was left out here is drawn the next time
	WasDrawnLate = !IsWhole;
	if (!OnlyRecord || !Problem.empty()) return;
	try {
		TDrawing::Gather(Drawn);
	} catch (...) {
		// No memory: they are drawn one by one.
	}
	(void)Repeat(true);
	if (!IsWhole) Drawn.Forget();
}

int TRmlPage::ContentHeight()
{
	int Result = 0;
	Do([&] {
		RefreshPictures();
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

Rml::Element *TRmlPage::TextField() const
{
	Rml::Element *Its = Context != nullptr ? Context->GetFocusElement() : nullptr;
	if (Its == nullptr || Its->HasAttribute("disabled") || !IsInFront(Its)) return nullptr;
	if (Its->GetTagName() == "textarea" || IsSecret(*Its)) return Its;
	return Its->GetTagName() == "input" && Its->IsClassSet("text") ? Its : nullptr;
}

bool TRmlPage::MouseMove(int x, int y)
{
	bool Takes = false;
	const bool IsNowhere = IsBeside(x, y);
	Do([&] {
		if (IsNowhere)
			(void)Context->ProcessMouseLeave();
		else
			Takes = !Context->ProcessMouseMove(x, y, 0);
	});
	return Takes;
}

bool TRmlPage::LeftButtonUp(int x, int y, TModifiers Held)
{
	if (IsBeside(x, y)) return MouseMove(x, y);
	bool Takes = false;
	Do([&] {
		Takes = !Context->ProcessMouseMove(x, y, KeysOf(Held));
		if (!IsHeld) return;
		IsHeld = false;
		Press = TPress::Fresh;
		Takes = !Context->ProcessMouseButtonUp(0, KeysOf(Held));
	});
	return Takes;
}

void TRmlPage::SendClick(const char *Kind, int x, int y, int Button, TModifiers Held)
{
	Rml::Element *const Its = BelowGrip(Context->GetHoverElement(), x, y);
	if (Its == nullptr) return;
	Press = TPress::Fresh;
	(void)Its->DispatchEvent(Kind, {{"mouse_x", Rml::Variant(x)}, {"mouse_y", Rml::Variant(y)}, {"button", Rml::Variant(Button)}, {"shift_key", Rml::Variant(Held.Shift)}, {"alt_key", Rml::Variant(Held.Alt)}, {"ctrl_key", Rml::Variant(Held.Control)}});
}

bool TRmlPage::RightButtonUp(int x, int y, TModifiers Held)
{
	if (IsBeside(x, y)) return MouseMove(x, y);
	bool Takes = false;
	Do([&] {
		Takes = !Context->ProcessMouseMove(x, y, KeysOf(Held));
		SendClick("rightclick", x, y, 1, Held);
	});
	return Takes;
}

void TRmlPage::BothButtonsUp(int x, int y)
{
	if (IsBeside(x, y)) return (void)MouseMove(x, y);
	Do([&] {
		if (IsHeld) EndMouse();
		(void)Context->ProcessMouseMove(x, y, 0);
		SendClick("bothclick", x, y, 0, {});
	});
}

void TRmlPage::DropItem(int x, int y, int Id, int Amount)
{
	if (IsBeside(x, y)) return;
	Do([&] {
		(void)Context->ProcessMouseMove(x, y, 0);
		Rml::Element *const Its = BelowGrip(Context->GetHoverElement(), x, y);
		if (Its == nullptr) return;
		Press = TPress::Fresh;
		(void)Its->DispatchEvent("itemdrop", {{"mouse_x", Rml::Variant(x)}, {"mouse_y", Rml::Variant(y)}, {"item", Rml::Variant(Id)}, {"count", Rml::Variant(Amount)}});
	});
}

bool TRmlPage::Click(int x, int y)
{
	if (IsBeside(x, y)) return MouseMove(x, y);
	bool Takes = false;
	Do([&] {
		Takes = !Context->ProcessMouseMove(x, y, 0);
		SendClick("click", x, y, 0, {});
	});
	return Takes;
}

bool TRmlPage::MouseWheel(int x, int y, int Direction)
{
	if (IsBeside(x, y)) return MouseMove(x, y);
	bool Takes = false;
	Do([&] {
		Takes = !Context->ProcessMouseMove(x, y, 0);
		Rml::Element *const Its = BelowGrip(Context->GetHoverElement(), x, y);
		Rml::Element *const Scrolls = Its != nullptr ? Its->GetClosestScrollableContainer({0, static_cast<float>(Direction)}) : nullptr;
		if (const float Step = Scrolls != nullptr ? Scrolls->GetAttribute<float>("scroll-step", 0) : 0; Step > 0) {
			Scrolls->SetScrollTop(Scrolls->GetScrollTop() + static_cast<float>(Direction) * Step);
			return;
		}
		if (Its == Context->GetHoverElement()) {
			(void)Context->ProcessMouseWheel(static_cast<float>(Direction) * WheelPixels / RmlWheelPixels, 0);
			return;
		}
		if (Scrolls != nullptr) Scrolls->SetScrollTop(Scrolls->GetScrollTop() + static_cast<float>(Direction) * WheelPixels);
	});
	return Takes;
}

void TRmlPage::EndMouse()
{
	(void)Context->ProcessMouseLeave();
	if (!IsHeld) return;
	IsHeld = false;
	(void)Context->ProcessMouseButtonUp(0, 0);
	(void)Context->ProcessMouseLeave();
}

void TRmlPage::MouseLeave()
{
	Do([this] { EndMouse(); });
}

// Not with Do: it only looks, in every picture, and the picture stays as it is.
Rml::Element *TRmlPage::ElementAt(int x, int y, bool IsAlsoBehind)
{
	if (Context == nullptr || !Problem.empty()) return nullptr;
	try {
		Rml::Element *const Its = Context->GetElementAtPoint({static_cast<float>(x), static_cast<float>(y)});
		return IsAlsoBehind || IsInFront(Its) ? Its : nullptr;
	} catch (const std::exception &Error) {
		Break(Error);
		return nullptr;
	}
}

bool TRmlPage::IsInFront(const Rml::Element *Its) const
{
	const Rml::Element *const First = Front.get();
	if (First == nullptr) return true;
	while (Its != nullptr && Its != First) Its = Its->GetParentNode();
	return Its != nullptr;
}

Rml::Element *TRmlPage::BelowGrip(Rml::Element *Its, int x, int y) const
{
	for (Rml::Element *Above = Its; Above != nullptr; Above = Above->GetParentNode())
		if (Above->HasAttribute("grip")) return Context->GetElementAtPoint({static_cast<float>(x), static_cast<float>(y)}, Above);
	return Its;
}

std::string TRmlPage::TooltipAt(int x, int y)
{
	try {
		const Rml::Element *Its = ElementAt(x, y);
		while (Its != nullptr && !Its->HasAttribute("tooltip")) Its = Its->GetParentNode();
		if (Its == nullptr) return {};
		std::string Result = Its->GetAttribute<Rml::String>("tooltip", "");
		std::size_t Characters = 0;
		for (std::size_t Pos = 0; Pos < Result.size(); ++Pos) {
			if ((static_cast<unsigned char>(Result[Pos]) & 0xC0) == 0x80 || ++Characters <= MaxTooltip) continue;
			Result.resize(Pos);
		}
		return Result;
	} catch (...) {
		return {};
	}
}

void TRmlPage::Text(std::string_view Utf8)
{
	Do([&] {
		Rml::Element *const Field = TextField();
		if (Field != nullptr && IsSecret(*Field)) return TypeSecret(*Field, Utf8);
		if (Field != nullptr && !Field->HasAttribute("readonly")) (void)Context->ProcessTextInput(CutText(std::string(Utf8)));
	});
}

void TRmlPage::LeaveText()
{
	Do([this] {
		if (Rml::Element *Field = TextField()) Field->Blur();
	});
}

void TRmlPage::EnterText()
{
	Do([this] {
		Rml::Element *const Its = Document == nullptr ? nullptr : Document->QuerySelector("[autofocus]");
		if (Its == nullptr) return;
		(void)Its->Focus();
		if (TextField() == nullptr) Its->Blur();
	});
}

bool TRmlPage::LeftButtonDown(int x, int y, TModifiers Held)
{
	if (IsBeside(x, y)) return MouseMove(x, y);
	bool Takes = false;
	Do([&] {
		(void)Context->ProcessMouseMove(x, y, KeysOf(Held));
		Rml::Element *const Field = TextField();
		if (Count.IsScreen) Shared->Chats.Press(*Context, Context->GetHoverElement());
		Takes = !Context->ProcessMouseButtonDown(0, KeysOf(Held));
		IsHeld = true;
		if (Field == nullptr || TextField() != nullptr) return;
		if (Front) return (void)Field->Focus();
		// A button doesn't end the typing.
		for (Rml::Element *Its = Context->GetHoverElement(); Its != nullptr; Its = Its->GetParentNode()) {
			if (Its->GetTagName() != "button" && Its->GetTagName() != "input") continue;
			(void)Field->Focus();
			break;
		}
	});
	return Takes;
}

void TRmlPage::KeyPress(TPageKey Key, bool Shift, bool Control)
{
	using namespace Rml::Input;
	constexpr std::array Keys{KI_ESCAPE, KI_RETURN, KI_RETURN, KI_TAB, KI_BACK, KI_DELETE, KI_LEFT, KI_RIGHT, KI_UP, KI_DOWN, KI_HOME, KI_END, KI_PRIOR, KI_NEXT, KI_A, KI_C, KI_V, KI_X};
	const auto Index = static_cast<std::size_t>(Key);
	if (Index >= Keys.size()) return;
	const int With = (Shift ? KM_SHIFT : 0) | (Control ? KM_CTRL : 0);
	Do([&] {
		Rml::Element *const Field = TextField();
		if (Field == nullptr) return;
		if (IsSecret(*Field) && Key != TPageKey::Tab) return PressSecret(*Field, Key, Control);
		if (Field->HasAttribute("readonly") && (Key == TPageKey::Return || Key == TPageKey::HeldReturn || Key == TPageKey::Backspace || Key == TPageKey::Delete || Key == TPageKey::V || Key == TPageKey::X)) return;
		if (Field->GetTagName() == "input") {
			if (Key == TPageKey::HeldReturn) return;
			if (Key == TPageKey::Return) Press = TPress::Fresh;
		}
		(void)Context->ProcessKeyDown(Keys[Index], With);
		if (Keys[Index] == KI_RETURN && Field->GetTagName() == "textarea") (void)Context->ProcessTextInput('\n'); // it takes it for a letter
		if (Key != TPageKey::Tab) return;
		// From one text field to the next: the rest of the page has no keys.
		for (int Tries = 0; Tries < 200 && TextField() == nullptr; ++Tries) (void)Context->ProcessKeyDown(KI_TAB, With);
		if (TextField() == nullptr) (void)Field->Focus();
	});
}

void TRmlPage::MarkPress(TPageAction &Its, const Rml::Event &Event)
{
	const Rml::EventId Id = Event.GetId();
	const bool IsAnswer = Id == Rml::EventId::Click || Id == Rml::EventId::Change || Id == Rml::EventId::Submit || Event.GetType() == "rightclick" || Event.GetType() == "bothclick" || Event.GetType() == "itemdrop" || Event.GetType() == "key";
	Its.IsPress = IsAnswer && Press != TPress::None;
	Its.IsSame = IsAnswer && Press == TPress::Answered;
	if (Its.IsPress) Press = TPress::Answered;
}

void TRmlPage::Answer(const TPageFile &, const std::string &Action, Rml::Event &Event, const Rml::VariantList &Arguments)
{
	if (Actions.size() >= MaxActions) return;
	TPageAction Its{Action, {}, false, false};
	for (const Rml::Variant &Argument : Arguments) Its.Arguments.push_back(FromVariant(Argument));
	Actions.reserve(MaxActions);
	MarkPress(Its, Event);
	Actions.push_back(std::move(Its));
}

// ---- Files. RmlUi knows them by the number of the file they belong to and the name: "3/icons/a.png". ----

// A debug build's RmlUi checks itself. What it takes for impossible is the empty box of an element that came too late.
void TRmlPage::Hear(std::string_view Message, bool IsAssertion)
{
	const bool IsOver = Deadline != nullptr && Deadline->Passed();
	if (!IsOver || !IsAssertion) Messages.Hear(Message, IsOver);
}

void TRmlPage::Join(Rml::String &Whole, const Rml::String &From, const Rml::String &Path)
{
	TPageFile *const File = FileOf(From);
	if (File == nullptr) return;
	// One that begins with '/' stays so; Source.Read refuses it.
	Whole = (Path.starts_with('/') ? File->Prefix : From.substr(0, From.rfind('/') + 1)) + Path;
	File->Joined.insert(Whole);
}

bool TRmlPage::ReadFile(std::string_view Path, std::string &Out)
{
	TPageFile *const Its = FileOf(Path);
	const std::string_view File = Its != nullptr ? Its->Inside(Path) : std::string_view();
	auto Text = File.empty() ? std::unexpected(std::format("there is no file \"{}\"", Path)) : Its->Source.Read(File);
	if (Text && Text->size() > MaxFile) Text = std::unexpected(std::format("{}: a file may have at most 256 KB", File));
	if (Text && !mods::IsValidUtf8(*Text)) Text = std::unexpected(std::format("{} is not UTF-8", File));
	if (Its != nullptr) Its->Opened.insert_or_assign(std::string(Path), Text.value_or(""));
	if (!Text) {
		Messages.Add(std::format("{}: {}", Its != nullptr ? Its->Source.FileName : What, Text.error()));
		return false;
	}
	Out = std::move(*Text);
	return true;
}

bool TRmlPage::ReadPicture(const std::string &Path, TPixels &Out)
{
	TPageFile *const Its = FileOf(Path);
	const std::string File(Its != nullptr ? Its->Inside(Path) : std::string_view());
	const auto Bytes = File.empty() ? std::unexpected(std::format("there is no file \"{}\"", Path)) : Its->Source.Read(File);
	std::string Wrong = PictureProblem(File, Bytes);
	if (Wrong.empty() && !Shared->Pictures.Png(*Bytes, Out)) Wrong = std::format("{} can't be read", File);
	if (Its != nullptr) Its->Textures.insert(Path);
	if (Wrong.empty()) return true;
	Messages.Add(std::format("{}: {}", Its != nullptr ? Its->Source.FileName : What, Wrong));
	return false;
}

// ---- The first page and the last ----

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
			Rml::Factory::RegisterElementInstancer("minimap", &Shared->Minimaps);
			Rml::Factory::RegisterElementInstancer("chat", &Shared->Chats);
			Rml::Factory::RegisterElementInstancer("secret", &Shared->SecretFields);
			for (const char *Tag : {"part", "map"}) Rml::Factory::RegisterElementInstancer(Tag, &PartInstancer());
			for (const char *Event : {"rightclick", "bothclick", "itemdrop", "partpress", "key"}) (void)Rml::RegisterEventType(Event, true, true);
			const TOwnStyles Own;
			Shared->OverlayRules = Rml::Factory::InstanceStyleSheetString(OverlayStyle);
			Shared->ScreenRules = Rml::Factory::InstanceStyleSheetString(ScreenStyle);
			Shared->FirstRules = Rml::Factory::InstanceStyleSheetString(FirstStyle);
			if (Shared->FirstRules != nullptr && Shared->OverlayRules != nullptr && Shared->ScreenRules != nullptr) {
				Shared->SetStyle(Rml::StyleSheetContainer());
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
	for (auto *const Its : {&Shared->FirstRules, &Shared->OverlayRules, &Shared->ScreenRules, &Shared->Style, &Shared->Overlay, &Shared->Screen}) Its->reset();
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

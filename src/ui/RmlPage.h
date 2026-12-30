// RmlPage.h: what a mod's page and the modules' screen have in common: one context of RmlUi, the files that are in it with their
// data, and the calls into RmlUi, each with its limits. Only for Page.cpp and Screen.cpp.

#pragma once

#include "ui/Data.h"
#include "ui/Drawing.h"
#include "ui/Library.h"
#include "ui/Page.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/StyleSheetContainer.h>

#include <RmlUi/Core/ElementInstancer.h>

#include <cstddef>
#include <cstdint>
#include <exception>
#include <format>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace patella::ui {

inline constexpr std::size_t FirstMessages = 3; // in the reason why a page isn't shown

struct TPageFile;
using TPageFiles = std::map<int, std::shared_ptr<TPageFile>>; // by their numbers

// What RmlUi says about a page, as its author should read it. RmlUi knows a file by its number and its name: "3/a.rcss".
class TMessages {
public:
	// FileName: what a message is about that names no file itself; may be empty. Files: those of the page, as they are at the time.
	TMessages(std::string TheFile, const TPageFiles &TheFiles) : FileName(std::move(TheFile)), Files(&TheFiles) {}

	void Hear(std::string_view Message, bool IsLate);
	// One that has its place already, or needs none.
	void Add(std::string Message);
	std::vector<std::string> Take();

private:
	void Flush();
	[[nodiscard]] std::string About(std::string_view Place, std::string_view What) const;
	[[nodiscard]] std::pair<std::string, std::string> PlaceOf(std::string_view Message) const;

	std::string FileName, Waiting;
	const TPageFiles *Files;
	std::vector<std::string> All;
	std::set<std::string, std::less<>> Known;
	bool LastIsExpression = false;
};

// A file that is in a page, with its data and all that it reads.
struct TPageFile {
	TPageFile(const TPageSource &Its, int ItsNumber) : Source(Its), Number(ItsNumber), Prefix(std::to_string(ItsNumber) + '/') {}

	[[nodiscard]] std::string Whole() const { return Prefix + Source.FileName; }
	// "icons/a.png" of "3/icons/a.png".
	[[nodiscard]] std::string_view Inside(std::string_view Path) const { return Path.starts_with(Prefix) ? Path.substr(Prefix.size()) : std::string_view(); }
	[[nodiscard]] std::string PictureProblem(std::string_view Path) const; // empty: it is one

	TPageSource Source;
	int Number;
	std::string Prefix;
	std::map<std::string, std::unique_ptr<TFieldVariable>> Fields;
	Rml::DataModelHandle Model;
	std::set<std::string> Joined, Textures;    // whole paths; the names that its styles and elements asked for, and its pictures
	std::map<std::string, std::string> Opened; // its style files, as they were read
};

// The styles of a page's file.
struct TSheet {
	std::shared_ptr<TPageFile> File;
	std::string Text;                               // the file's head
	Rml::SharedPtr<Rml::StyleSheetContainer> Rules; // null: none
	int Number = 0;                                 // of its rules
};

class TPartElement;
class TChatInstancer;

class TRmlPage : public IPage {
public:
	~TRmlPage() override;

	const std::string &Title() const override { return Name; }
	void SetSize(int Width, int Height) override;
	std::vector<std::string> Restyle() override;
	int ContentHeight() override;
	std::string Update() override;
	void Draw(IPainter &Painter, int x, int y, patella::platform::TEdgeRect Clip) override;

	bool MouseMove(int x, int y) override;
	bool LeftButtonDown(int x, int y, TModifiers Held = {}) override;
	bool LeftButtonUp(int x, int y, TModifiers Held = {}) override;
	bool RightButtonUp(int x, int y, TModifiers Held = {}) override;
	void BothButtonsUp(int x, int y) override;
	void DropItem(int x, int y, int Id, int Amount) override;
	bool Click(int x, int y) override;
	bool MouseWheel(int x, int y, int Direction) override;
	void MouseLeave() override;
	std::string TooltipAt(int x, int y) override;

	bool HasTextFocus() const override { return TextField() != nullptr; }
	void KeyPress(TPageKey Key, bool Shift, bool Control) override;
	void Text(std::string_view Utf8) override;
	void LeaveText() override;
	void EnterText() override;

	std::vector<TPageAction> TakeActions() override { return std::exchange(Actions, {}); }
	std::vector<std::string> TakeMessages() override;
	double TakeSpentMs() override { return std::exchange(SpentMs, 0); }

	// ---- For RmlUi's interfaces; the page is the one whose call is running. ----

	virtual void Loaded(Rml::ElementDocument *) {}
	// A <part> or <map> is drawn; one in a mod's page is nothing.
	virtual void DrawPart(TPartElement &) {}
	virtual ISecrets *GetSecrets() { return nullptr; } // for a <secret/>: only the modules' screen has them
	void Hear(std::string_view Message, bool IsAssertion);
	void SetCursor(const std::string &Its) { CursorName = Its; }
	void Join(Rml::String &Joined, const Rml::String &From, const Rml::String &Path);
	bool ReadFile(std::string_view Path, std::string &Out);
	bool ReadPicture(const std::string &Path, TPixels &Out);

protected:
	enum class TPageKind : std::uint8_t { Window,
		Overlay,
		Screen };
	enum class TPress : std::uint8_t { None,
		Fresh,
		Answered }; // by an action

	// What: what its problems name, "tracker.rml" or "the screen".
	TRmlPage(std::string TheName, std::string TheWhat, TPageKind TheKind);

	// Ends all of it. What is derived from this must call it, if RmlUi knows one of its members.
	void Close() noexcept;
	// The next file, not read yet.
	std::shared_ptr<TPageFile> AddFile(const TPageSource &Source);
	// Its text, or the mistakes in it.
	[[nodiscard]] std::expected<std::string, std::string> ReadWhole(const TPageFile &File) const;
	// False: there is no memory for it.
	[[nodiscard]] bool MakeContext(const std::string &ContextName);
	// All of the file's data and actions; before one of its elements is in the context. Inside of Do.
	void Bind(TPageFile &File, const std::string &ModelName);
	// The pictures in its styles that aren't there.
	void FindPictures(const TPageFile &File, std::vector<std::string> &Out) const;
	[[nodiscard]] static std::string FirstOf(const std::vector<std::string> &Its);
	// The document's own styles; null: it has none.
	[[nodiscard]] static Rml::SharedPtr<Rml::StyleSheetContainer> StylesOf(const Rml::ElementDocument &Its);
	// The base, and all the sheets after it.
	[[nodiscard]] Rml::SharedPtr<Rml::StyleSheetContainer> AllStyles() const;

	// Every call into RmlUi goes through here, but for TStyleReader's.
	template <typename TJob> void Do(TJob Job)
	{
		if (Context == nullptr || !Problem.empty()) return;
		TPlace Its(*this);
		try {
			Job();
		} catch (const std::exception &Error) {
			Break(Error); // RmlUi may be left half way: the page is closed.
		}
	}
	[[nodiscard]] static Rml::SharedPtr<Rml::StyleSheetContainer> BaseOf(TPageKind Kind);
	bool ReadData();
	// Null: there is none. RmlUi may put its elements in order for it.
	[[nodiscard]] Rml::Element *ElementAt(int x, int y, bool IsAlsoBehind = false); // else null where it isn't in Front
	// Whether it is Front or in it; all are, where there is none.
	[[nodiscard]] bool IsInFront(const Rml::Element *Its) const;
	[[nodiscard]] bool IsBeside(int x, int y) { return Front && !IsHeld && ElementAt(x, y) == nullptr; } // there the mouse does nothing
	// Inside of Do. The mouse goes, and with it a button that is held.
	void EndMouse();
	// Its, or where it is one with "grip" or inside of one, what is below that: a grip takes only the left button.
	[[nodiscard]] Rml::Element *BelowGrip(Rml::Element *Its, int x, int y) const;
	// A page's update has ended, in time.
	virtual void Settled() {}
	virtual void Answer(const TPageFile &File, const std::string &Action, Rml::Event &Event, const Rml::VariantList &Arguments);
	// Whether the event answers a click or a key, and whether it isn't the first that does.
	// From here on: the event that follows is the answer to a press.
	void BeginPress() { Press = TPress::Fresh; }
	void MarkPress(TPageAction &Its, const Rml::Event &Event);
	[[nodiscard]] Rml::Element *TextField() const;
	[[nodiscard]] TPageFile *FileOf(std::string_view Path) const;

	std::string Name, What;
	TPageKind PageKind;
	double MostMs;
	TMessages Messages;
	TPageCount Count;
	Rml::SharedPtr<Rml::StyleSheetContainer> Base; // the client's styles for such a page
	TPageFiles Files;
	std::vector<TSheet> Sheets; // a later one wins
	Rml::Context *Context = nullptr;
	Rml::ElementDocument *Document = nullptr;
	const TDeadline *Deadline = nullptr;  // of the call that is running
	Rml::ObserverPtr<Rml::Element> Front; // of a screen: only what is in it has the mouse and the keys

	std::string Problem;
	int Late = 0;
	bool IsLate = false; // something was left out: once more from the beginning
	int Pending = 0;     // updates that must follow
	unsigned Calls = 0;  // of Do
	std::vector<TPageAction> Actions;
	std::string CursorName; // of the element under the mouse
	double SpentMs = 0;

	// Around a call.
	class TPlace {
	public:
		explicit TPlace(TRmlPage &Its);
		~TPlace();
		TPlace(const TPlace &) = delete;
		TPlace &operator=(const TPlace &) = delete;

	private:
		TRmlPage &Page, *Before;
		TDeadline Its;
		const TDeadline *Outer;
	};

private:
	void Break(const std::exception &Error) noexcept;
	void Again();
	// Inside of Do. A click that RmlUi doesn't know, to what is there now; sent as those that it knows are.
	void SendClick(const char *Kind, int x, int y, int Button, TModifiers Held);

	bool WasDrawnLate = false;
	double NextUpdate = 0; // for what moves by itself
	unsigned Generation = 0;
	bool IsHeld = false; // the left button
	TPress Press = TPress::None;
	TDrawing::TRecord Drawn; // the last picture, while nothing has changed since
	bool DrawnSmooth = false;
};

// ---- What the pages share ----

[[nodiscard]] bool PagesRun();
[[nodiscard]] TRmlPage *RunningPage(); // whose call into RmlUi is running; may be null
[[nodiscard]] int NextFileNumber();
[[nodiscard]] TDrawing &PageDrawing();
[[nodiscard]] TChatInstancer &PageChats();
void RefreshPictures(); // where the client read its files again

// Makes <part> and <map>. It lives until the library has ended.
[[nodiscard]] Rml::ElementInstancer &PartInstancer();

} // namespace patella::ui

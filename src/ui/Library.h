// Library.h: RmlUi as the client uses it: started with the first page of a mod, and with limits on what one page may cost
// (cmake/RmlUiPatch.cmake has the places that ask). Used on one thread.

#pragma once

#include <chrono>
#include <cstddef>
#include <string>

namespace Rml {
class FileInterface;
class FontEngineInterface;
class RenderInterface;
class SystemInterface;
} // namespace Rml

namespace patella::ui {

inline constexpr int MaxElements = 5000; // of one page, its texts included
inline constexpr int MaxScreenElements = 20'000;
inline constexpr int MaxDepth = 64;
inline constexpr int MaxRules = 500; // selectors; a rule "a, b { }" has two
inline constexpr int MaxScreenRules = 5000;
inline constexpr int MaxCorners = 400'000; // of the triangles it draws; a letter or a box has four
inline constexpr double MaxPageMs = 50;
inline constexpr double MaxScreenMs = 100;

// They must live until EndLibrary has returned.
struct TInterfaces {
	Rml::SystemInterface *System;
	Rml::FileInterface *File;
	Rml::RenderInterface *Render;
	Rml::FontEngineInterface *Font;
};

// False: RmlUi refused. Starting it again while it runs does nothing.
[[nodiscard]] bool StartLibrary(const TInterfaces &Interfaces);
void EndLibrary() noexcept;
[[nodiscard]] bool LibraryRuns();

// Says what is wrong with a page, as RmlUi does; its message then follows with the place, or is about the same.
void Tell(const std::string &Text);
inline constexpr char OwnMessage = '\x01'; // the first letter of such a message in SystemInterface::LogMessage

// At most MaxPageText bytes, whole characters.
[[nodiscard]] std::string CutText(std::string Text);

// What a page has so far.
struct TPageCount {
	int Elements = 0; // RmlUi's own of the page's context and its parts included
	int Rules = 0;
	int Corners = 0;
	const char *Model = nullptr; // while the page is read: the data model of its <body>
	bool IsScreen = false;       // the modules' page: larger limits, one for all its files
	bool IsBase = false;         // the styles of all pages, corelib's or a skin's: they say how large 1em is, and have no pictures

	[[nodiscard]] std::string TooManyElements() const;
	[[nodiscard]] int MostElements() const { return IsScreen ? MaxScreenElements : MaxElements; }
	[[nodiscard]] int MostRules() const { return IsScreen ? MaxScreenRules : MaxRules; }
};

// Whether the page may show so many corners more; if not, it is told.
[[nodiscard]] bool MayDraw(std::size_t Corners);

// Goes around every call into RmlUi: the time it may take, and the page that pays. One inside another ends with the outer one
// at the latest.
class TDeadline {
public:
	// The page of the call that is running; null: none.
	[[nodiscard]] static TPageCount *Paying();

	explicit TDeadline(double Ms, TPageCount *Page = nullptr);
	~TDeadline();
	TDeadline(const TDeadline &) = delete;
	TDeadline &operator=(const TDeadline &) = delete;

	// Whether something was left out for want of time, or the time is over now.
	[[nodiscard]] bool Passed() const;
	[[nodiscard]] double SpentMs() const;

private:
	friend struct TRunning;
	using TClock = std::chrono::steady_clock;
	TClock::time_point Start, End;
	TPageCount *Page;
	TDeadline *Outer;
	mutable bool IsOver = false;
	unsigned Asked = 0;
};

// While one lives, the call that is running neither pays nor ends: in the middle of a page the client draws something else.
class TPause {
public:
	TPause();
	~TPause();
	TPause(const TPause &) = delete;
	TPause &operator=(const TPause &) = delete;

private:
	TDeadline *Before;
};

// While one lives, the client's own styles are read: they may use everything.
class TOwnStyles {
public:
	TOwnStyles();
	~TOwnStyles();
	TOwnStyles(const TOwnStyles &) = delete;
	TOwnStyles &operator=(const TOwnStyles &) = delete;
};

} // namespace patella::ui

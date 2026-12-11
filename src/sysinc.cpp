// sysinc.cpp: system helpers: the millisecond clock, file checks, the PROGRAM_ERROR texts, the clipboard with its
// buffer, and half of the encoded window title and class name.

#include "sysinc.h"
#include "BuildConfig.h"
#include "common.h"
#include "platform/Platform.h"
#include <array>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <string>

// cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory off for the file: the original's malloc'd entries and
// texts, freed by their lists; the original's raw owners: the window tree owns its children, the message queue its
// blocks, the lists their entries
// NOLINTBEGIN(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory)

namespace {

char *ClipboardBuffer;
unsigned int ClipboardBufferSize;
// NOLINTNEXTLINE(bugprone-throwing-static-initialization): the binary's initialiser reads the clock before main; the platform's clock does not throw
int StartTime = (int)patella::platform::Platform().Clock.Milliseconds();

} // namespace

int GetMilliseconds()
{
	return (int)patella::platform::Platform().Clock.Milliseconds() - StartTime;
}

// True when the clipboard has no text. The clipboard's text is its UTF-16 text (CF_UNICODETEXT; Windows makes it from
// CF_TEXT and CF_TEXT from it, so the one is there when the other is). The clipboard is the platform's IClipboard
// (platform/Clipboard.h; TSdlClipboard).
bool IsClipboardEmpty()
{
	return !patella::platform::Platform().Clipboard.HasText();
}

namespace {

// The data files' errors name BuildConfig.h's file names (the original's Tibia.dat, Tibia.spr and Tibia.pic).
constexpr const char *CannotFind = "Cannot find file \"";
constexpr const char *CannotOpen = "Cannot open file \"";
constexpr const char *FileEnd = "\".";
constexpr auto MissingDataFile = patella::buildconfig::ComposeText<patella::buildconfig::ComposedSize(CannotFind,
	patella::buildconfig::DataFileName, FileEnd)>(CannotFind, patella::buildconfig::DataFileName, FileEnd);
constexpr auto MissingSpriteFile = patella::buildconfig::ComposeText<patella::buildconfig::ComposedSize(CannotFind,
	patella::buildconfig::SpriteFileName, FileEnd)>(CannotFind, patella::buildconfig::SpriteFileName, FileEnd);
constexpr auto MissingPictureFile = patella::buildconfig::ComposeText<patella::buildconfig::ComposedSize(CannotFind,
	patella::buildconfig::PictureFileName, FileEnd)>(CannotFind, patella::buildconfig::PictureFileName, FileEnd);
constexpr auto UnreadableSpriteFile = patella::buildconfig::ComposeText<patella::buildconfig::ComposedSize(CannotOpen,
	patella::buildconfig::SpriteFileName, FileEnd)>(CannotOpen, patella::buildconfig::SpriteFileName, FileEnd);
constexpr auto UnreadablePictureFile = patella::buildconfig::ComposeText<patella::buildconfig::ComposedSize(CannotOpen,
	patella::buildconfig::PictureFileName, FileEnd)>(CannotOpen, patella::buildconfig::PictureFileName, FileEnd);

} // namespace

// What failed, for a PROGRAM_ERROR code (Player.cpp).
const char *GetErrorText(int Error)
{
	switch (Error) {
	case 1:
		return MissingDataFile.data();
	case 2:
		return MissingSpriteFile.data();
	case 3:
		return MissingPictureFile.data();
	case 4:
		return UnreadableSpriteFile.data();
	case 5:
		return UnreadablePictureFile.data();
	case 6:
		return "Cannot initialize Windows Sockets.";
	case 7:
		return "Cannot initialize DirectX.";
	case 8:
		return "Too low color depth detected.";
	case 9:
	case 10:
	case 11:
		return "Cannot initialize video graphics mode.";
	case 12:
	case 13:
	case 14:
	case 15:
	case 16:
	case 17:
	case 18:
		return "Video surface allocation failed.";
	default:
		return "Unknown error.";
	}
}

namespace {

// The last hint names the bug report address (BuildConfig.h).
constexpr const char *BugReportBefore = "Please submit a detailed bugreport including the error code number to ";
constexpr const char *BugReportAfter = ".";
constexpr auto BugReportHint = patella::buildconfig::ComposeText<patella::buildconfig::ComposedSize(BugReportBefore,
	patella::buildconfig::BugReportAddress, BugReportAfter)>(BugReportBefore, patella::buildconfig::BugReportAddress, BugReportAfter);

} // namespace

// What to do about it.
const char *GetErrorHint(int Error)
{
	switch (Error) {
	case 1:
	case 2:
	case 3:
	case 4:
	case 5:
		return "Please re-install the program.";
	case 6:
		return "Please check the network settings of your system.";
	case 7:
		return "Please install DirectX version 5.0 or later.";
	case 8:
		return "Please switch to a graphics mode with a color depth of at least 16 bit.";
	case 9:
	case 10:
	case 11:
	case 12:
	case 13:
	case 14:
	case 15:
	case 16:
	case 17:
	case 18:
		return "Please choose another video graphics mode.";
	default:
		return BugReportHint.data();
	}
}

// Also seeds rand.
void InitSysinc()
{
	ClipboardBuffer = new char[1024];
	ClipboardBufferSize = 1024;
	srand(patella::platform::Platform().Clock.Milliseconds());
}

// The buffer comes from new[]. Patella-Plus: released with delete[] (the original's free, which MSVC 7.1 allowed).
void ExitSysinc()
{
	delete[] ClipboardBuffer;
	ClipboardBuffer = nullptr;
}

// Grows the buffer, keeping its contents.
void ResizeClipboardBuffer(unsigned int Size)
{
	if (ClipboardBufferSize < Size) {
		char *help = new char[Size];
		PATELLA_ASSERT(help!=nullptr);
		memcpy(help, ClipboardBuffer, ClipboardBufferSize);
		delete[] ClipboardBuffer;
		ClipboardBufferSize = Size;
		ClipboardBuffer = help;
	}
}

// The clipboard text in the buffer with CRs removed and line breaks turned into spaces; NULL when the clipboard
// cannot be opened. Odd behaviour kept: each removed CR moves Size-i bytes from i+1, one byte past the
// clipboard data. Patella-Modern issue #112 (plan D4): the original read CF_TEXT, the text in the system's ANSI
// code page (or the code page of the input language that put it there); the client's text is Windows-1252 on
// every system, so the clipboard's UTF-16 text is converted (types/Cp1252.h: '?' for a character the code page
// does not have). Size is the converted text's with its NUL (the original's was the CF_TEXT memory's, at least
// that). Since issue #119 the clipboard's calls (OpenClipboard to CloseClipboard, the conversion with them) are
// the platform's IClipboard::Text (platform/ Clipboard.h; TSdlClipboard): the
// clipboard is closed before the buffer is filled, and a clipboard without text gives an empty text, Size 1
// (the original's Size 0 and a NUL in the buffer: the same buffer). GCC's analyzer (Debug, issue #111): the
// original's read one byte past the text at a removed CR (above), kept.
PATELLA_GCC_DIAGNOSTIC("GCC diagnostic push")
PATELLA_GCC_DIAGNOSTIC("GCC diagnostic ignored \"-Wanalyzer-out-of-bounds\"")
char *GetClipboardText()
{
	const std::optional<std::string> Text = patella::platform::Platform().Clipboard.Text();
	if (!Text.has_value())
		return nullptr;
	const std::size_t Size = Text->size() + 1;
	ResizeClipboardBuffer((unsigned int)Size);
	memcpy(ClipboardBuffer, Text->c_str(), Size);
	for (std::size_t i = 0; i < Size; i++) {
		if (ClipboardBuffer[i] == '\r')
			memmove(&ClipboardBuffer[i], &ClipboardBuffer[i + 1], Size - i);
		if (ClipboardBuffer[i] == '\n')
			ClipboardBuffer[i] = ' ';
		if (ClipboardBuffer[i] == 0)
			break;
	}
	return ClipboardBuffer;
}
PATELLA_GCC_DIAGNOSTIC("GCC diagnostic pop")

// The text (the client's, Windows-1252) goes on the clipboard as UTF-16
// (CF_UNICODETEXT), instead of the original's CF_TEXT, so that another program
// reads it as the client shows it whatever the system's ANSI code page and the
// input language: the platform's IClipboard::SetText (TSdlClipboard).
bool SetClipboardText(const char *Text)
{
	return patella::platform::Platform().Clipboard.SetText(Text);
}
// NOLINTEND(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory)

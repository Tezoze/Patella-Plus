// Process.h: the platform services of the process that are not interfaces of platform/Platform.h, for both systems:
// the SDL3 window's input, the data files' file system, the network's socket and, on Linux, the command line. Each
// system's platform layer defines them (Win32Platform.cpp, DataLocationWin32.cpp, NetworkWin32.cpp; LinuxPlatform.cpp,
// DataLocationLinux.cpp, NetworkLinux.cpp).

#pragma once

#include "common.h"
#include "platform/LoopTimer.h"
#include "platform/Platform.h"

#include <cstdint>
#include <string>
#include <vector>

namespace patella::platform {

// The SDL3 window's input (SdlFrame.cpp): the main timer is the loop's (TLoopTimer: SdlFrame.cpp's loop asks TimerDue
// and calls TimerEvent); the cursor is Win32's GetCursorPos on Windows, SDL's global mouse position on Linux. The
// timer's Id is not kept: the client has one timer (1).
class TSdlLoopInput final : public IInput {
public:
	bool CursorPosition(TPoint &Point) override;
	void StartTimer(TWindowHandle Window, unsigned int Id, unsigned int Milliseconds) override;
	void StopTimer(TWindowHandle Window, unsigned int Id) override;
	void BeginIdle() override {}
	[[nodiscard]] bool IgnoreCaptureChange() override { return false; }
	[[nodiscard]] bool IgnoreDesktopInput() override { return false; }
	// One tick of the main timer when it is due at Now (the platform clock's milliseconds).
	[[nodiscard]] bool TimerDue(std::uint32_t Now) { return Timer.Due(Now); }

private:
	TLoopTimer Timer;
};

// The cursor's screen position into a POINT, as GetCursorPos(&Point) wrote it: unchanged where it cannot be read.
inline void ReadCursorPosition(IInput &Input, POINT &Point)
{
	TPoint Position;
	if (Input.CursorPosition(Position)) {
		Point.x = Position.x;
		Point.y = Position.y;
	}
}

// The process's file system (platform/FileSystem.h TDataFileSystem), set once at the start (DataLocation*.cpp,
// Player.cpp InitInstance), before the first file is opened; until then the working folder's. On Windows
// DataLocationWin32.cpp, on Linux DataLocationLinux.cpp (the executable's folder from /proc/self/exe, the original
// names found without regard to ASCII case, the XDG option). LogDataFiles logs them once the log's settings
// (Patella.ini's, in the folder chosen) are read.
TDataFileSystem &SystemFileSystem();
void ConfigureDataFiles();
void LogDataFiles();
// The process's network: TPortableSocket.
ISocket &NetworkSocket();
// The SDL3 window's input, and the input of the process's window (WindowInput: SdlLoopInput()), which Platform() gives.
TSdlLoopInput &SdlLoopInput();
IInput &WindowInput();
// The clipboard and the desktop of the process's window: SDL3's (platform/SdlPlatform.h).
IClipboard &WindowClipboard();
IWindow &WindowDesktop();

#if !defined(_WIN32)
// The command line of the Linux client, without the program's name (LinuxPlatform.cpp: /proc/self/cmdline, at any
// time, also before main, as Windows' GetCommandLine).
[[nodiscard]] const std::vector<std::string> &Arguments();
#endif
// Whether the command line has this word, of ASCII alone.
[[nodiscard]] bool HasArgument(std::string_view Word);

} // namespace patella::platform

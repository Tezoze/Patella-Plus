// EntryWin32.cpp: the Windows client's entry point. It does what MFC's WinMain (AfxWinMain) did for the original and
// the client relies on: the program's critical errors without Windows' own boxes; the command line; InitInstance, and
// Run unless InitInstance returned FALSE (the exit code is then 0, after a start refused with one of InitInstance's
// boxes). With --mod-types <folder> it only writes the type file of the mods there.

#include "Player.h"
#include "common.h"
#include "mods/Api.h"
#include "platform/Win32Platform.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

int WINAPI WinMain(_In_ HINSTANCE Instance, _In_opt_ HINSTANCE Previous, _In_ LPSTR CommandLine, _In_ int ShowCommand)
{
	(void)Instance;
	(void)Previous;
	(void)ShowCommand;
	// AfxWinInit's.
	SetErrorMode(SetErrorMode(0) | SEM_FAILCRITICALERRORS | SEM_NOOPENFILEERRORBOX);
	const std::vector<std::wstring> Words = patella::platform::Arguments();
	if (const auto Option = std::find(Words.begin(), Words.end(), L"--mod-types"); Option != Words.end()) {
		const std::string Problem = patella::mods::WriteTypeFiles(Option + 1 != Words.end() ? std::filesystem::path(*(Option + 1)) : std::filesystem::path());
		if (Problem.empty())
			return 0;
		std::fprintf(stderr, "--mod-types: %s\n", Problem.c_str()); // nowhere, unless a script gave the client one
		return 1;
	}
	theApp.CommandLine = CommandLine;
	if (theApp.InitInstance() == FALSE)
		return 0;
	return theApp.Run();
}

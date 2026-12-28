// EntryLinux.cpp: the Linux client's entry point (EntryWin32.cpp's counterpart). The command line is passed on as
// WinMain's is (one string, joined with spaces, for InitInstance's tokens), and the words (--data) as the list of
// platform::Arguments. With --mod-types <folder> it only writes the type file of the mods there.

#include "Player.h"
#include "common.h"
#include "mods/Api.h"
#include "platform/Process.h"

#include <algorithm>
#include <csignal>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

int main()
{
	// A write to a closed socket is an error of the send call (TPortableSocket), not the end of the process.
	std::signal(SIGPIPE, SIG_IGN); // NOLINT(misc-include-cleaner): <csignal> gives SIGPIPE on POSIX; only glibc's internal <bits/signum-arch.h> names it
	const std::vector<std::string> &Words = patella::platform::Arguments();
	if (const auto Option = std::find(Words.begin(), Words.end(), "--mod-types"); Option != Words.end()) {
		const std::string Problem = patella::mods::WriteTypeFiles(Option + 1 != Words.end() ? std::filesystem::path(*(Option + 1)) : std::filesystem::path());
		if (Problem.empty())
			return 0;
		std::fprintf(stderr, "--mod-types: %s\n", Problem.c_str());
		return 1;
	}
	static std::string CommandLine;
	for (const std::string &Word : Words) {
		if (!CommandLine.empty())
			CommandLine += ' ';
		CommandLine += Word;
	}
	theApp.CommandLine = CommandLine.data();
	if (theApp.InitInstance() == FALSE)
		return 0;
	return theApp.Run();
}

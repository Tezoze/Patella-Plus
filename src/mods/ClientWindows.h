// ClientWindows.h: the mods' windows in the client. The pages (ui/Page.h) are made and ended here, their frames are ModFrames.h's.

#pragma once

#include "mods/ModGame.h"
#include "mods/ModWindows.h"

#include <filesystem>
#include <memory>

namespace patella::mods {

class IClientWindows : public IModWindows {
public:
	virtual void End() noexcept = 0;     // the client ends: no page is left, and none comes any more
	virtual void Abandon() noexcept = 0; // a fatal error: all stays as it is, and nothing of it runs again
};

// Data is the folder mod-data: each mod's windows.json. Game is for lines in the Mods tab.
std::unique_ptr<IClientWindows> MakeClientWindows(IModGame &Game, std::filesystem::path Data);

} // namespace patella::mods

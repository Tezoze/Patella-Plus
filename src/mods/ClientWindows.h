// ClientWindows.h: the mods' windows in the client. The pages (ui/Page.h) are made and ended here, their frames are ModFrames.h's.

#pragma once

#include "mods/ModGame.h"
#include "mods/ModWindows.h"
#include "ui/Screen.h"

#include <expected>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>

namespace patella::mods {

class IClientWindows : public IModWindows {
public:
	// For the modules; it goes before End. It has no parts and nobody draws it before IClientParts::SetScreen (ClientScreen.cpp).
	[[nodiscard]] virtual std::expected<std::unique_ptr<ui::IScreen>, std::string> MakeScreen() = 0;
	[[nodiscard]] virtual std::string SetBaseStyle(std::string_view Text) = 0;  // ui::SetBaseStyle
	[[nodiscard]] virtual std::string SetSkinStyle(std::string_view Text) = 0;  // ui::SetSkinStyle
	[[nodiscard]] virtual std::string SetSkinPicture(std::string_view Png) = 0; // over the client's frames and buttons; empty: none. The answer is what is wrong
	virtual void End() noexcept = 0;                                            // the client ends: no page is left, and none comes any more
	virtual void Abandon() noexcept = 0;                                        // a fatal error: all stays as it is, and nothing of it runs again
};

// Data is the folder mod-data: each mod's windows.json. Game is for lines in the Mods tab.
std::unique_ptr<IClientWindows> MakeClientWindows(IModGame &Game, std::filesystem::path Data);

// What the pages call this picture of the client's; nothing if they have no name for it.
[[nodiscard]] std::string_view SkinName(int Skin);

} // namespace patella::mods

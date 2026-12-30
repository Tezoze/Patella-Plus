// ScreenWindow.h (Patella-Plus, not in the original): the game's screen. The modules' page (ui/Screen.h) says where everything
// is; the client's own windows, the parts, are the children here, placed and drawn when the page asks for it. Which parts there
// are belongs to mods/ClientScreen.cpp.

#pragma once

#include "GUI.h"
#include "ModFrames.h"
#include "ui/Screen.h"

#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

class TCreature;

namespace patella {

// The main window's only child in the game. Out of it there is another one, for the dialogs (mods/ClientScreen.h).
class TScreenWindow final : public TWindow, public ui::IParts {
public:
	using TToClient = std::string (*)(std::string_view Utf8);
	TScreenWindow(TPageBody::TToUtf8 ItsToUtf8, TToClient ItsToClient, bool IsOfGame) : ToUtf8(ItsToUtf8), ToClient(ItsToClient), IsInside(IsOfGame) {}
	~TScreenWindow() override;

	// None: nothing of the game is drawn, and the mouse finds nothing. The one before must still be there.
	void SetScreen(ui::IScreen *Its);
	// From now on it is drawn. Until then all is black.
	void Show() { IsReady = true; }

	// What the modules have in front of all else: a dialog, a menu. The client's modal window passes everything on to here
	// (DialogModels.cpp).
	[[nodiscard]] bool HasScreen() const { return Screen != nullptr; }
	[[nodiscard]] bool HasFront() const { return Screen != nullptr && Screen->HasFront(); }
	void FrontMouseMove(int x, int y);
	void FrontButtonDown(int x, int y, int Flags);
	bool FrontButtonUp(int x, int y, int Flags); // false: beside it
	bool FrontClick(int x, int y);               // the same without a press before
	bool FrontRightButtonUp(int x, int y, int Flags);
	void FrontMouseWheel(int x, int y, int Direction);
	void FrontHover(int x, int y);
	void FrontKey(int Key, bool IsRepeat);
	void LeaveFront();
	void EndFront();              // the keys are the screen's again
	void DrawFront(int x, int y); // out of the game, where nothing else of the page is shown

	// Takes the part, which isn't shown before the page has a place for it. It isn't shown either where the page gives it less
	// than the least size, or less than its GetMinimumHeight.
	void AddPart(std::string_view Name, TComponent *Part, int LeastWidth, int LeastHeight);
	void PlaceParts(); // once more, where they are

	// The console's line (ui::IScreen::SetIdleKeys) and its lines above.
	void TendLine();                        // before a key: whether it has the keyboard now
	void PressLine(int Key, bool IsRepeat); // a key that is for it
	void EditLine(ui::TPageKey Key);        // with Control: A, C, V or X; without: Delete
	void WriteLine(std::string_view Text);  // takes the place of what is there
	[[nodiscard]] bool IsTyping() const { return Screen != nullptr && Screen->IsTyping(); }
	[[nodiscard]] std::string SelectedChat(const std::string &Channel) const;
	void SelectChat(const std::string &Channel);

	// ui::IParts
	void Place(std::string_view Name, std::optional<ui::TArea> Area) override;
	void Draw(std::string_view Name, ui::TArea Area, platform::TEdgeRect Clip) override;

	// TWindow
	void RemoveChild(TComponent *Child) override; // tells mods/ClientScreen.cpp
	void Draw(int Surface, int x, int y) override;
	bool MouseMove(int x, int y) override;
	bool LeftButtonDown(int x, int y, int Flags) override;
	bool LeftButtonUp(int x, int y, int Flags) override;
	bool LeftButtonDoubleClick(int x, int y, int Flags) override;
	bool RightButtonUp(int x, int y, int Flags) override;
	bool MouseWheel(int x, int y, int Direction) override;
	void MouseHover(int x, int y) override;
	bool HelpMouseMove(int x, int y) override;
	void ReleaseCapture(TComponent *Component) override;
	void StopDragging() override;

private:
	struct TPart {
		std::string Name;
		TComponent *Its;
		int LeastWidth, LeastHeight;
		bool IsShown = false;
		std::optional<ui::TArea> Covered = {}; // of the map: where the last picture had all of it
	};

	TPageBody::TToUtf8 ToUtf8;
	TToClient ToClient;
	bool IsInside; // false: over the start window, and no child of the main window
	ui::IScreen *Screen = nullptr;
	std::optional<TPageBody> Page;                       // Screen's, for the mouse and the keyboard
	std::vector<TPart> Parts;                            // each is a child
	std::map<std::string, ui::TArea, std::less<>> Areas; // of all that the page places, also before there is such a part
	std::string Tooltip;
	bool IsReady = false;
	std::string KeptLine; // UTF-8: what the player was writing when the screen went, for the next one
	bool IsMinimapPressed = false;
	bool HasHighlight = false; // this has marked a creature on the map

	[[nodiscard]] bool IsSeen() const { return Screen != nullptr && IsReady; }
	void PlacePart(TPart &Part);
	void Blacken(int Surface, int x, int y); // before a picture
	[[nodiscard]] TComponent *PartNamed(std::string_view Name);
	// Each nullptr: an element of the page.
	[[nodiscard]] TComponent *PartAt(int x, int y) { return PartNamed(Screen->PartAt(x, y)); }
	[[nodiscard]] TComponent *PartBelowGrip(int x, int y) { return PartNamed(Screen->PartBelowGrip(x, y)); } // for the right button and the wheel
	// That the element there stands for; nullptr: none, one that the player doesn't see (any more), or a part of the client is there.
	[[nodiscard]] const TCreature *CreatureAt(int x, int y);
	void Highlight(int x, int y); // the creature at the mouse; x, y: the window's place
	bool PressPage(int x, int y, int Flags);
	bool OpenChatMenu(int x, int y);
	void TellPress(int x, int y);
	// The elements that stand for the client's own things: the places of items (ItemSlots.h) and the map of the island (Minimap.h).
	bool PressOwn(int x, int y);
	bool ReleaseOnOwn(int x, int y, int Flags);
	bool RightClickOwn(int x, int y, int Flags);
	void TellStates();
	static void LetGoOfMouse();
};

} // namespace patella

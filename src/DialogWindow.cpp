// DialogWindow.cpp: the base class of the windows of the side bar
// (TContentWindow) and the holder of a body (TSubWindow); see DialogWindow.h.

#include "DialogWindow.h"
#include "Preferences.h"
#include "Skins.h"
#include "Surface.h"
#include "GUI.h"
#include "common.h"

#include <algorithm>

TContentWindow::TContentWindow(int _Identifier, bool _Background)
{
	Identifier = _Identifier;
	Background = _Background;
}

// The background is skin 7. Patella-Plus: its pattern begins anew in each of the side panel's windows, as it did in the original,
// which only arranged them before they had their place.
void TContentWindow::Draw(int Surface, int x, int y)
{
	if (Background) {
		PATELLA_ASSERT_VALUES(x>=0, x);
		PATELLA_ASSERT_VALUES(y>=0, y);
		DrawSkin(Surface, x, y, Width, Height, SKIN_BACKGROUND, 0, 0);
	}
	// NOLINTNEXTLINE(bugprone-parent-virtual-call): the original's call of the base's base (the image's)
	TComponent::Draw(Surface, x, y);
	for (TComponent *Child = FirstChild; Child != nullptr; Child = Child->GetNext())
		Child->Draw(Surface, Child->OffsetX + x, Child->OffsetY + y);
}

// --- TSubWindow ------------------------------------------------------------

// As large as the body wants to be inside a frame as wide as the side bar.
TSubWindow::TSubWindow(int _Identifier, TSubWindowBody *_Body, const char *_Title)
	: TContentWindow(_Identifier, false), Body(_Body), Title(_Title)
{
	PATELLA_ASSERT(_Body!=nullptr);
	TWindow::InsertChild(Body);
	const TRect &Edges = SkinProperties().SubWindow.Body;
	Body->SetSize(SkinProperties().SideBarWidth - Edges.x + Edges.width, (std::max)(Body->GetInitialHeight(), Body->GetMinimumHeight()));
	TSubWindow::SetSize(Body->Width, Body->Height);
}

// The battle and VIP windows store their body's height in the preferences ("ContentWindow").
void TSubWindow::OnClose()
{
	if (Identifier == BATTLE_WINDOW || Identifier == BUDDYLIST_WINDOW)
		Preferences().SetContentWindowSize(Identifier, Body->Height);
	TContentWindow::OnClose();
}

int TSubWindow::GetFrameHeight()
{
	return Skins()[SKIN_SUBWINDOW_EDGE_BOTTOM].height + Skins()[SKIN_SUBWINDOW_EDGE_TOP].height;
}

// Exactly as large as its place; what a body doesn't need of it is the page's.
void TSubWindow::SetSize(int Width, int Height)
{
	TWindow::SetSize(Width, Height);
	Body->SetPosition(0, 0);
	Body->SetSize(Width, Height);
	Arrange();
}

// A container's body looks again whether it is in another container.
void TSubWindow::Arrange()
{
	TContentWindow::Arrange();
	if (Identifier >= CONTAINER_WINDOW)
		UpdateContainerUpButton(Body);
}

// Event 10 deletes the window.
void TSubWindow::HandleEvent(int Event)
{
	if (Event == EVENT_WINDOW_CLOSE)
		GetParent()->DeleteChild(this);
}

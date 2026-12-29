// DialogWindow.cpp: the holder of a mod's window (TSubWindow); see DialogWindow.h.

#include "DialogWindow.h"
#include "Skins.h"
#include "Surface.h"
#include "GUI.h"
#include "common.h"

#include <algorithm>

// As large as the body wants to be inside a frame as wide as the side bar.
TSubWindow::TSubWindow(TSubWindowBody *_Body) : Body(_Body)
{
	PATELLA_ASSERT(_Body!=nullptr);
	TWindow::InsertChild(Body);
	const TRect &Edges = SkinProperties().SubWindow.Body;
	Body->SetSize(SkinProperties().SideBarWidth - Edges.x + Edges.width, (std::max)(Body->GetInitialHeight(), Body->GetMinimumHeight()));
	TSubWindow::SetSize(Body->Width, Body->Height);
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

// Event 10 deletes the window.
void TSubWindow::HandleEvent(int Event)
{
	if (Event == EVENT_WINDOW_CLOSE)
		GetParent()->DeleteChild(this);
}

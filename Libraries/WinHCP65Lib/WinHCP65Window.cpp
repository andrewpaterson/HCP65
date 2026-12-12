#include "WindowLib/Window.h"
#include "WinHCP65WindowFactory.h"
#include "WinHCP65Window.h"


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Window::Init(CWindow* pcWindow, CNativeWindowFactory* pcWindowFactory)
{
	CNativeWindow::Init(pcWindow, pcWindowFactory);
	mbCreated = false;
	mcBounds.Init(0, 0, 0, 0);
	mcPresenting.Init();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Window::Kill(void)
{
	if (mbCreated)
	{
		GetFactory()->RemoveWindow(this);
		mbCreated = false;
	}
	mcPresenting.Kill();
	CNativeWindow::Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// The window goes on top of the screen's: the screen is started if this
// is its first.  A main window is the whole screen; an owned one the size
// asked for, no bigger than the screen, in its middle.
//
//////////////////////////////////////////////////////////////////////////
bool CWinHCP65Window::CreateNativeWindow(void)
{
	CWinHCP65WindowFactory*	pcFactory;
	CInt32Rect				cScreen;
	int32					iWidth;
	int32					iHeight;
	int32					iLeft;
	int32					iTop;

	pcFactory = GetFactory();
	if (!pcFactory->StartScreen())
	{
		return false;
	}

	pcFactory->GetScreenArea(&cScreen);
	iWidth = cScreen.GetWidth();
	iHeight = cScreen.GetHeight();
	if (mpcOwner && (msRequestedSize.x > 0) && (msRequestedSize.y > 0))
	{
		iWidth = (msRequestedSize.x < iWidth) ? msRequestedSize.x : iWidth;
		iHeight = (msRequestedSize.y < iHeight) ? msRequestedSize.y : iHeight;
	}
	iLeft = (cScreen.GetWidth() - iWidth) / 2;
	iTop = (cScreen.GetHeight() - iHeight) / 2;
	cScreen.Init(iLeft, iTop, iLeft + iWidth, iTop + iHeight);
	CNativeWindow::SetScreenRectangle(&cScreen);
	mcBounds.Init(0, 0, iWidth, iHeight);

	if (!pcFactory->AddWindow(this))
	{
		return false;
	}
	mbCreated = true;
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// What it covered is shown again.
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Window::DestroyNativeWindow(void)
{
	if (mbCreated)
	{
		GetFactory()->RemoveWindow(this);
		mbCreated = false;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The keyboard and the mouse are read, and the pointer's move given to
// the window it is over.
//
//////////////////////////////////////////////////////////////////////////
bool CWinHCP65Window::ExecuteNativeWindow(void)
{
	GetFactory()->ReadInput();
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool CWinHCP65Window::CanWaitForEvents(void)
{
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Window::WaitForEvents(int64 iMilliseconds)
{
	GetFactory()->WaitForInput(iMilliseconds);
}


//////////////////////////////////////////////////////////////////////////
//
// What was asked to be shown since the last present goes to the screen.
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Window::Present(CNativeCanvas* pcNativeCanvas, int32 iWidth, int32 iHeight)
{
	GetFactory()->Present(this, &mcPresenting);
	mcPresenting.Clear();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Window::SignalPresent(void)
{
	mcPresenting.AddAll();
	CNativeWindow::Present();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Window::SignalPresentArea(CInt32Rect* pcArea)
{
	mcPresenting.Add(pcArea);
	CNativeWindow::Present();
}


//////////////////////////////////////////////////////////////////////////
//
// A paint's damage, however many areas or none, is one present.
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Window::SignalPresentDamage(CDamageArea* pcDamage)
{
	size	i;

	if (pcDamage->IsAll())
	{
		mcPresenting.AddAll();
	}
	for (i = 0; i < pcDamage->NumRectangles(); i++)
	{
		mcPresenting.Add(pcDamage->GetRectangle(i));
	}
	CNativeWindow::Present();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Window::GetRectangle(CInt32Rect* pcDest)
{
	pcDest->Init(&mcBounds);
}


//////////////////////////////////////////////////////////////////////////
//
// The client area is the rectangle's size, at 0, 0 in the window.  What
// the window covered and now covers is shown again.
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Window::SetScreenRectangle(CInt32Rect* pcRectangle)
{
	CInt32Rect	cOld;

	GetScreenBounds(&cOld);
	CNativeWindow::SetScreenRectangle(pcRectangle);
	mcBounds.Init(0, 0, pcRectangle->GetWidth(), pcRectangle->GetHeight());
	if (mbCreated)
	{
		GetFactory()->Moved(&cOld);
	}
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool CWinHCP65Window::GetPointerScreenPosition(SInt32Vec2* psDest)
{
	GetFactory()->GetPointer(psDest);
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool CWinHCP65Window::GetScreenArea(CInt32Rect* pcDest)
{
	return GetFactory()->GetScreenArea(pcDest);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Window::Raise(void)
{
	if (mbCreated)
	{
		GetFactory()->RaiseWindow(this);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// A main window is the whole screen already; an owned one can't be.
//
//////////////////////////////////////////////////////////////////////////
bool CWinHCP65Window::SetFullscreen(bool bFullscreen)
{
	if (mpcOwner)
	{
		return false;
	}
	mbFullscreen = bFullscreen;
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// Where the window is on the screen.
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Window::GetScreenBounds(CInt32Rect* pcDest)
{
	pcDest->Init(&mcScreenRectangle);
}


bool CWinHCP65Window::IsCreated(void) const { return mbCreated; }
CWindow* CWinHCP65Window::GetWindow(void) const { return mpcWindow; }
CWinHCP65WindowFactory* CWinHCP65Window::GetFactory(void) const { return (CWinHCP65WindowFactory*)mpcWindowFactory; }


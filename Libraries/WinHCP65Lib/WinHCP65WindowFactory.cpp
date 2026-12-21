#include "BaseLib/Logger.h"
#include "SupportLib/ColourARGB32.h"
#include "WindowLib/Window.h"
#include "WindowLib/Canvas.h"
#include "WindowLib/JewelTheme.h"
#include "WinHCP65Canvas.h"
#include "WinHCP65Clipboard.h"
#include "WinHCP65Input.h"
#include "WinHCP65Theme.h"
#include "WinHCP65View.h"
#include "WinHCP65WindowFactory.h"


//The window palette's entry for a theme's colour (HCP65VideoBoard.h's VIDEO_WINDOW_COLOUR).


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65WindowFactory::Init(CMallocator* pcMallocator)
{
	PreInit();
	CNativeWindowFactory::Init(pcMallocator);
	mcScreen.Init();
	mcColours.Init();
	mpcInput = NULL;
	muiNumWindows = 0;
	muiNumViews = 0;
	msPointer.Init(0, 0);
	mbScreenFailed = false;
	mszClipboardText.Init();
	mpScratch = NULL;
	mpTextViewport = NULL;
	mpTextCache = NULL;
	mcTextBlitter.Init(&mcColours);
	mcTextDestination.Init(&mcTextBlitter, &mcTextBlitter, CCO_RGB);
	PostInit();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65WindowFactory::Class(void)
{
	CNativeWindowFactory::Class();
	U_Unknown(CWinHCP65Screen, mcScreen);
	U_Unknown(CWinHCP65Colours, mcColours);
	U_Pointer(mpcInput);
	U_Unknown(CWinHCP65Window* [WIN_HCP65_MAX_WINDOWS], mapcWindows);
	U_Size(muiNumWindows);
	U_Unknown(CWinHCP65View* [WIN_HCP65_MAX_VIEWS], mapcViews);
	U_Size(muiNumViews);
	U_2Int32(msPointer);
	U_Bool(mbScreenFailed);
	U_String(mszClipboardText);
	M_Pointer(mpScratch);
	M_Pointer(mpTextViewport);
	M_Pointer(mpTextCache);
	U_Unknown(CImageBlitterDestination, mcTextDestination);
	U_Unknown(CWinHCP65TextBlitter, mcTextBlitter);
}


//////////////////////////////////////////////////////////////////////////
//
// The screen goes back to the console, and the keyboard before it.
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65WindowFactory::Free(void)
{
	mszClipboardText.Kill();
	mpScratch = NULL;
	mpTextCache = NULL;
	mpTextViewport = NULL;
	mcColours.Kill();
	if (mpcInput && mcScreen.IsStarted())
	{
		mpcInput->CloseKeyboard();
	}
	mcScreen.Kill();
	muiNumWindows = 0;
	mpcInput = NULL;
	CNativeWindowFactory::Free();
}


//////////////////////////////////////////////////////////////////////////
//
// The input that is read as the windows execute.  It must outlive the
// factory.  Its keyboard is opened when the factory has the screen, if it
// couldn't be before (the kernal's console lends it with the screen), and
// closed when the factory gives the screen back; its mouse, the kernal's
// pointer, is started and shown when the factory has the screen.
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65WindowFactory::SetInput(CWinHCP65Input* pcInput)
{
	mpcInput = pcInput;
	if (mpcInput && mcScreen.IsStarted())
	{
		mpcInput->OpenKeyboard();
		StartMouse();
	}
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
CNativeWindow* CWinHCP65WindowFactory::CreateNativeWindow(CWindow* pcWindow)
{
	CWinHCP65Window*	pcNativeWindow;

	pcNativeWindow = NativeMalloc<CWinHCP65Window>();
	pcNativeWindow->Init(pcWindow, this);
	return pcNativeWindow;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
CNativeCanvas* CWinHCP65WindowFactory::CreateNativeCanvas(CCanvas* pcCanvas)
{
	CWinHCP65Canvas*	pcNativeCanvas;

	pcNativeCanvas = NativeMalloc<CWinHCP65Canvas>();
	pcNativeCanvas->Init(pcCanvas, this);
	if (!pcNativeCanvas->CreateNativeCanvas())
	{
		DestroyNativeCanvas(pcNativeCanvas);
		return NULL;
	}
	return pcNativeCanvas;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
CNativeClipboard* CWinHCP65WindowFactory::CreateNativeClipboard(CClipboard* pcClipboard)
{
	CWinHCP65Clipboard*	pcNativeClipboard;

	pcNativeClipboard = NativeMalloc<CWinHCP65Clipboard>();
	pcNativeClipboard->Init(pcClipboard, this);
	return pcNativeClipboard;
}


//////////////////////////////////////////////////////////////////////////
//
// Takes the screen, if it hasn't been taken.  The window palette is the
// Jewel dark theme's colours (the Video Board's driver loads them), so
// those are the colours that are its entries, the kernal's arrow's too;
// the pointer starts in the middle, or where the kernal has it.
//
//////////////////////////////////////////////////////////////////////////
bool CWinHCP65WindowFactory::StartScreen(void)
{
	if (mcScreen.IsStarted())
	{
		return true;
	}
	if (mbScreenFailed)
	{
		return false;
	}

	if (mcColours.NumWindowColours() == 0)
	{
		WinHCP65JewelDarkColours(&mcColours);
	}
	if (!mcScreen.Start())
	{
		mbScreenFailed = true;
		return gcLogger.Error2(__METHOD__, " The kernal didn't give the screen: another program has it, there is no Video Board, or there isn't the memory.", NULL);
	}
	msPointer.Init(mcScreen.GetWidth() / 2, mcScreen.GetHeight() / 2);
	if (mpcInput)
	{
		mpcInput->OpenKeyboard();
		StartMouse();
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// The kernal's pointer started, if there is a mouse, and shown; the
// factory's place is the kernal's.
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65WindowFactory::StartMouse(void)
{
	if (mpcInput->StartMouse())
	{
		mcScreen.ShowPointer();
		mcScreen.GetPointer(&msPointer);
	}
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool CWinHCP65WindowFactory::GetScreenArea(CInt32Rect* pcDest)
{
	if (!mcScreen.IsStarted())
	{
		pcDest->Init(0, 0, WIN_HCP65_SCREEN_WIDTH, WIN_HCP65_SCREEN_HEIGHT);
		return true;
	}
	pcDest->Init(0, 0, mcScreen.GetWidth(), mcScreen.GetHeight());
	return true;
}


CWinHCP65Screen* CWinHCP65WindowFactory::GetScreen(void) { return &mcScreen; }
CWinHCP65Colours* CWinHCP65WindowFactory::GetColours(void) { return &mcColours; }
CChars* CWinHCP65WindowFactory::GetClipboardText(void) { return &mszClipboardText; }
void CWinHCP65WindowFactory::GetPointer(SInt32Vec2* psDest) { *psDest = msPointer; }


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
size CWinHCP65WindowFactory::FindWindow(CWinHCP65Window* pcWindow)
{
	size	i;

	for (i = 0; i < muiNumWindows; i++)
	{
		if (mapcWindows[i] == pcWindow)
		{
			return i;
		}
	}
	return muiNumWindows;
}


//////////////////////////////////////////////////////////////////////////
//
// On top.  It is shown when it first presents.  False if there are
// WIN_HCP65_MAX_WINDOWS already.
//
//////////////////////////////////////////////////////////////////////////
bool CWinHCP65WindowFactory::AddWindow(CWinHCP65Window* pcWindow)
{
	if (FindWindow(pcWindow) != muiNumWindows)
	{
		return true;
	}
	if (muiNumWindows == WIN_HCP65_MAX_WINDOWS)
	{
		return gcLogger.Error2(__METHOD__, " Too many windows.", NULL);
	}
	mapcWindows[muiNumWindows] = pcWindow;
	muiNumWindows++;
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// What it covered is made again from the windows left, and shown.
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65WindowFactory::RemoveWindow(CWinHCP65Window* pcWindow)
{
	size		uiIndex;
	size		i;
	CInt32Rect	cArea;

	uiIndex = FindWindow(pcWindow);
	if (uiIndex == muiNumWindows)
	{
		return;
	}
	pcWindow->GetScreenBounds(&cArea);
	for (i = uiIndex + 1; i < muiNumWindows; i++)
	{
		mapcWindows[i - 1] = mapcWindows[i];
	}
	muiNumWindows--;
	if (muiNumWindows > 0)
	{
		Show(&cArea);
	}
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65WindowFactory::RaiseWindow(CWinHCP65Window* pcWindow)
{
	size		uiIndex;
	size		i;
	CInt32Rect	cArea;

	uiIndex = FindWindow(pcWindow);
	if ((uiIndex == muiNumWindows) || (uiIndex == muiNumWindows - 1))
	{
		return;
	}
	for (i = uiIndex + 1; i < muiNumWindows; i++)
	{
		mapcWindows[i - 1] = mapcWindows[i];
	}
	mapcWindows[muiNumWindows - 1] = pcWindow;
	pcWindow->GetScreenBounds(&cArea);
	Show(&cArea);
}


//////////////////////////////////////////////////////////////////////////
//
// A window was moved or resized from pcOld: what it covered is made again
// from the windows.  Where it is now is drawn when it presents.
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65WindowFactory::Moved(CInt32Rect* pcOld)
{
	Show(pcOld);
}


//////////////////////////////////////////////////////////////////////////
//
// Shows the screen again: pcArea of it has changed (NULL: nothing has,
// and nothing is shown).  What the screen says must be drawn is, from
// every window (ShowWindow), the lowest first, over black where the
// bottom window doesn't cover it (a main window does).  Nothing while the
// screen isn't started (CWinHCP65Screen::Begin).
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65WindowFactory::Show(CInt32Rect* pcArea)
{
	CInt32Rect			cDraw;
	CInt32Rect			cWindow;
	size				i;

	if (!mcScreen.Begin(pcArea, &cDraw))
	{
		return;
	}

	if ((cDraw.GetWidth() > 0) && (cDraw.GetHeight() > 0))
	{
		if (muiNumWindows > 0)
		{
			mapcWindows[0]->GetScreenBounds(&cWindow);
		}
		if ((muiNumWindows == 0) || (cWindow.GetLeft() > cDraw.GetLeft()) || (cWindow.GetTop() > cDraw.GetTop()) ||
			(cWindow.GetRight() < cDraw.GetRight()) || (cWindow.GetBottom() < cDraw.GetBottom()))
		{
			mcScreen.Fill(&cDraw, 0);
		}
		for (i = 0; i < muiNumWindows; i++)
		{
			ShowWindow(mapcWindows[i], &cDraw);
		}
	}
	mcScreen.End();
}


//////////////////////////////////////////////////////////////////////////
//
// The part of the window that is in pcDraw of the screen, drawn into the
// frame being drawn.  Its views' frames first, each where the view was
// last drawn in the window; then the window's canvas: over a view with
// entry 0 not drawn, so the frame shows where the window has drawn
// nothing, and everywhere else with every entry drawn (a transparent blit
// only where there is a view: the user's ruling, DRGViewPlan D-4).  Rows
// over a view where the window has drawn nothing at all are left out
// (DRGViewPlan J2).
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65WindowFactory::ShowWindow(CWinHCP65Window* pcWindow, CInt32Rect* pcDraw)
{
	Ptr<CCanvas>		pCanvas;
	CWinHCP65Canvas*	pcNativeCanvas;
	CInt32Rect			cWindow;
	CInt32Rect			cView;
	CInt32Rect			cFrame;
	CInt32Rect			acOver[WIN_HCP65_MAX_VIEWS];	//Where the canvas goes over a view,
	CWinHCP65View*		apcOver[WIN_HCP65_MAX_VIEWS];	//and the view.
	CInt32Rect			acAround[WIN_HCP65_MAX_AREAS];	//The rest of the window's part.
	CInt32Rect			acBefore[WIN_HCP65_MAX_AREAS];
	CInt32Rect			cArea;
	size				uiNumOver;
	size				uiNumAround;
	size				uiNum;
	size				i;
	size				j;
	int32				iTop;
	int32				iBottom;
	uint16				uiImage;
	uint16				uiWidth;
	uint16				uiHeight;

	pCanvas = pcWindow->GetWindow()->GetCanvas();
	if (pCanvas.IsNull())
	{
		return;
	}
	pcNativeCanvas = (CWinHCP65Canvas*)pCanvas->GetNativeCanvas();
	if (pcNativeCanvas == NULL)
	{
		return;
	}
	pcWindow->GetScreenBounds(&cWindow);
	acAround[0].Init(pcDraw);
	acAround[0].ClipTo(&cWindow);
	if ((acAround[0].GetWidth() <= 0) || (acAround[0].GetHeight() <= 0))
	{
		return;
	}
	uiNumAround = 1;
	uiNumOver = 0;

	for (i = 0; i < muiNumViews; i++)
	{
		if ((&mapcViews[i]->GetWindow() != pcWindow->GetWindow()) || !mapcViews[i]->GetWindowArea(&cView) || !mapcViews[i]->GetFrameImage(&uiImage, &uiWidth, &uiHeight))
		{
			continue;
		}
		cView.Init(cView.GetLeft() + cWindow.GetLeft(), cView.GetTop() + cWindow.GetTop(), cView.GetRight() + cWindow.GetLeft(), cView.GetBottom() + cWindow.GetTop());
		cFrame.Init(cView.GetLeft(), cView.GetTop(), cView.GetLeft() + uiWidth, cView.GetTop() + uiHeight);
		cView.ClipTo(pcDraw);
		cView.ClipTo(&cWindow);
		if ((cView.GetWidth() <= 0) || (cView.GetHeight() <= 0))
		{
			continue;
		}

		//The frame, over black if it is smaller than the view.
		if ((cFrame.GetRight() < cView.GetRight()) || (cFrame.GetBottom() < cView.GetBottom()))
		{
			mcScreen.Fill(&cView, 0);
		}
		mcScreen.DrawImage(uiImage, cFrame.GetLeft(), cFrame.GetTop(), &cView);
		acOver[uiNumOver] = cView;
		apcOver[uiNumOver] = mapcViews[i];
		uiNumOver++;

		//What is left of the rest is what is above, below, left and right of the view.
		uiNum = uiNumAround;
		for (j = 0; j < uiNum; j++)
		{
			acBefore[j] = acAround[j];
		}
		uiNumAround = 0;
		for (j = 0; j < uiNum; j++)
		{
			cArea = acBefore[j];
			if ((cArea.GetLeft() >= cView.GetRight()) || (cArea.GetRight() <= cView.GetLeft()) || (cArea.GetTop() >= cView.GetBottom()) || (cArea.GetBottom() <= cView.GetTop()))
			{
				if (uiNumAround < WIN_HCP65_MAX_AREAS)
				{
					acAround[uiNumAround] = cArea;
					uiNumAround++;
				}
				continue;
			}
			//With more parts than there is room for (many views side by side), the last aren't drawn.
			if ((cArea.GetTop() < cView.GetTop()) && (uiNumAround < WIN_HCP65_MAX_AREAS))
			{
				acAround[uiNumAround].Init(cArea.GetLeft(), cArea.GetTop(), cArea.GetRight(), cView.GetTop());
				uiNumAround++;
			}
			if ((cArea.GetBottom() > cView.GetBottom()) && (uiNumAround < WIN_HCP65_MAX_AREAS))
			{
				acAround[uiNumAround].Init(cArea.GetLeft(), cView.GetBottom(), cArea.GetRight(), cArea.GetBottom());
				uiNumAround++;
			}
			if ((cArea.GetLeft() < cView.GetLeft()) && (uiNumAround < WIN_HCP65_MAX_AREAS))
			{
				acAround[uiNumAround].Init(cArea.GetLeft(), (cArea.GetTop() > cView.GetTop()) ? cArea.GetTop() : cView.GetTop(), cView.GetLeft(),
					(cArea.GetBottom() < cView.GetBottom()) ? cArea.GetBottom() : cView.GetBottom());
				uiNumAround++;
			}
			if ((cArea.GetRight() > cView.GetRight()) && (uiNumAround < WIN_HCP65_MAX_AREAS))
			{
				acAround[uiNumAround].Init(cView.GetRight(), (cArea.GetTop() > cView.GetTop()) ? cArea.GetTop() : cView.GetTop(), cArea.GetRight(),
					(cArea.GetBottom() < cView.GetBottom()) ? cArea.GetBottom() : cView.GetBottom());
				uiNumAround++;
			}
		}
	}

	if ((uiNumAround > 0) && pcNativeCanvas->GetScreenImage(&uiImage, false))
	{
		for (i = 0; i < uiNumAround; i++)
		{
			mcScreen.DrawImage(uiImage, cWindow.GetLeft(), cWindow.GetTop(), &acAround[i]);
		}
	}
	if ((uiNumOver > 0) && pcNativeCanvas->GetScreenImage(&uiImage, true))
	{
		for (i = 0; i < uiNumOver; i++)
		{
			iBottom = acOver[i].GetTop() - cWindow.GetTop();
			while (apcOver[i]->GetDrawnRows(pcNativeCanvas, iBottom, acOver[i].GetBottom() - cWindow.GetTop(), &iTop, &iBottom))
			{
				cArea.Init(acOver[i].GetLeft(), iTop + cWindow.GetTop(), acOver[i].GetRight(), iBottom + cWindow.GetTop());
				mcScreen.DrawImage(uiImage, cWindow.GetLeft(), cWindow.GetTop(), &cArea);
			}
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// A view is the factory's from its Init to its Free.  False if there are
// WIN_HCP65_MAX_VIEWS already: it is then never shown.
//
//////////////////////////////////////////////////////////////////////////
bool CWinHCP65WindowFactory::AddView(CWinHCP65View* pcView)
{
	if (muiNumViews == WIN_HCP65_MAX_VIEWS)
	{
		return gcLogger.Error2(__METHOD__, " There are too many views.", NULL);
	}
	mapcViews[muiNumViews] = pcView;
	muiNumViews++;
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65WindowFactory::RemoveView(CWinHCP65View* pcView)
{
	size	i;
	size	j;

	for (i = 0; i < muiNumViews; i++)
	{
		if (mapcViews[i] == pcView)
		{
			for (j = i + 1; j < muiNumViews; j++)
			{
				mapcViews[j - 1] = mapcViews[j];
			}
			muiNumViews--;
			return;
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// A view's frame has changed, in pcChanged of it (NULL: anywhere): where
// that is on the screen is shown again.
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65WindowFactory::ShowView(CWinHCP65View* pcView, CInt32Rect* pcChanged)
{
	size		i;
	CInt32Rect	cView;
	CInt32Rect	cWindow;
	CInt32Rect	cChanged;

	if (!mcScreen.IsStarted() || !pcView->GetWindowArea(&cView))
	{
		return;
	}
	for (i = 0; i < muiNumWindows; i++)
	{
		if (mapcWindows[i]->GetWindow() == &pcView->GetWindow())
		{
			mapcWindows[i]->GetScreenBounds(&cWindow);
			cView.Init(cView.GetLeft() + cWindow.GetLeft(), cView.GetTop() + cWindow.GetTop(), cView.GetRight() + cWindow.GetLeft(), cView.GetBottom() + cWindow.GetTop());
			if (pcChanged)
			{
				cChanged.Init(cView.GetLeft() + pcChanged->GetLeft(), cView.GetTop() + pcChanged->GetTop(), cView.GetLeft() + pcChanged->GetRight(), cView.GetTop() + pcChanged->GetBottom());
				cView.ClipTo(&cChanged);
			}
			Show(((cView.GetWidth() > 0) && (cView.GetHeight() > 0)) ? &cView : NULL);
			return;
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The image maps are blitted into, in the colours a transparent canvas
// would have (pcCanvas's, with opacity), when their cels aren't ones the
// text blitter draws: made the first time.
//
//////////////////////////////////////////////////////////////////////////
Ptr<CImage> CWinHCP65WindowFactory::GetScratch(CCanvas* pcCanvas)
{
	EColourFormat	eFormat;

	if (mpScratch.IsNull())
	{
		eFormat = pcCanvas->GetColourFormat();
		eFormat = ((eFormat == CFT_XRGB) || (eFormat == CFT_ARGB)) ? CFT_ARGB : CFT_RGBA;
		OTMallocHeld<CImage>(mpScratch, WIN_HCP65_BAND_WIDTH, WIN_HCP65_BAND_HEIGHT, eFormat, pcCanvas->GetColourOrder(), pcCanvas->GetColourBits(), ARGB_8bit);
	}
	return mpScratch;
}



//////////////////////////////////////////////////////////////////////////
//
// The cache of the blitters maps draw a canvas with: one for every
// canvas, so each cel's blitter is made once.  Its blitters draw into
// the text destination (GetTextDestination), through the text blitter.
//
//////////////////////////////////////////////////////////////////////////
Ptr<CImageCelBlitterCache> CWinHCP65WindowFactory::GetTextCache(void)
{
	if (mpTextCache.IsNull())
	{
		OTMallocHeld<CImageCelBlitterCache>(mpTextCache, GetTextViewport());
		mpTextCache->SetDestination(&mcTextDestination);
	}
	return mpTextCache;
}


//////////////////////////////////////////////////////////////////////////
//
// The viewport maps are drawn through into a canvas, a band of it at a
// time: only its size is used, so its pixels are a byte each.
//
//////////////////////////////////////////////////////////////////////////
Ptr<CImage> CWinHCP65WindowFactory::GetTextViewport(void)
{
	if (mpTextViewport.IsNull())
	{
		OTMallocHeld<CImage>(mpTextViewport, WIN_HCP65_BAND_WIDTH, WIN_HCP65_BAND_HEIGHT, PT_uint8, WIN_HCP65_INDEX_CHANNEL, CHANNEL_STOP);
	}
	return mpTextViewport;
}


//////////////////////////////////////////////////////////////////////////
//
// The destination the text cache's blitters draw into, its blitter
// putting pixels on pcCanvas.  The canvas points it at its pixels.
//
//////////////////////////////////////////////////////////////////////////
CImageBlitterDestination* CWinHCP65WindowFactory::GetTextDestination(CWinHCP65Canvas* pcCanvas)
{
	mcTextBlitter.SetCanvas(pcCanvas);
	return &mcTextDestination;
}

//////////////////////////////////////////////////////////////////////////
//
// A window presents pcDamage (in the window): each area of it, and of
// the windows over it, is drawn again on the screen, which is shown once.
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65WindowFactory::Present(CWinHCP65Window* pcWindow, CDamageArea* pcDamage)
{
	size		uiIndex;
	size		i;
	CInt32Rect	cWindow;
	CInt32Rect	cArea;
	CInt32Rect	cShown;
	bool		bShown;

	for (i = 0; i < muiNumViews; i++)
	{
		if (&mapcViews[i]->GetWindow() == pcWindow->GetWindow())
		{
			mapcViews[i]->CanvasPainted(pcDamage);
		}
	}
	uiIndex = FindWindow(pcWindow);
	if ((uiIndex == muiNumWindows) || !mcScreen.IsStarted())
	{
		return;
	}

	pcWindow->GetScreenBounds(&cWindow);
	bShown = false;
	if (pcDamage->IsAll())
	{
		cShown.Init(&cWindow);
		bShown = true;
	}
	else
	{
		for (i = 0; i < pcDamage->NumRectangles(); i++)
		{
			cArea.Init(pcDamage->GetRectangle(i));
			cArea.Init(cArea.GetLeft() + cWindow.GetLeft(), cArea.GetTop() + cWindow.GetTop(), cArea.GetRight() + cWindow.GetLeft(), cArea.GetBottom() + cWindow.GetTop());
			cArea.ClipTo(&cWindow);
			if ((cArea.GetWidth() > 0) && (cArea.GetHeight() > 0))
			{
				if (bShown)
				{
					cShown.GrowToContain(&cArea);
				}
				else
				{
					cShown.Init(&cArea);
					bShown = true;
				}
			}
		}
	}
	if (bShown)
	{
		Show(&cShown);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The pointer is put at (x, y) of the screen, kept on it, and the top
// window told.
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65WindowFactory::SetPointer(int32 x, int32 y)
{
	CInt32Rect			cWindow;
	CWinHCP65Window*	pcTop;
	int32				iWidth;
	int32				iHeight;

	iWidth = mcScreen.IsStarted() ? mcScreen.GetWidth() : WIN_HCP65_SCREEN_WIDTH;
	iHeight = mcScreen.IsStarted() ? mcScreen.GetHeight() : WIN_HCP65_SCREEN_HEIGHT;
	x = (x < 0) ? 0 : ((x >= iWidth) ? iWidth - 1 : x);
	y = (y < 0) ? 0 : ((y >= iHeight) ? iHeight - 1 : y);
	if ((x == msPointer.x) && (y == msPointer.y))
	{
		return;
	}
	msPointer.Init(x, y);
	if (muiNumWindows > 0)
	{
		pcTop = mapcWindows[muiNumWindows - 1];
		pcTop->GetScreenBounds(&cWindow);
		pcTop->GetWindow()->PointerMoved((int)(x - cWindow.GetLeft()), (int)(y - cWindow.GetTop()));
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The keyboard's port and the kernal's pointer events are read (the keys
// and buttons go to InputLib when it updates), and the pointer is put
// where the last mouse event InputLib's next update takes left it, so its
// buttons are taken where they went down or up (CWinHCP65Input's
// NextUpdate).  Without mouse events, where the kernal has it now (a mode
// may have moved it).
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65WindowFactory::ReadInput(void)
{
	SInt32Vec2	sPointer;

	if (mpcInput == NULL)
	{
		return;
	}
	mpcInput->Poll();
	if (mpcInput->GetUpdatePlace(&sPointer) || mcScreen.GetPointer(&sPointer))
	{
		SetPointer(sPointer.x, sPointer.y);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Sleeps until the keyboard or the mouse sends something, no longer than
// iMilliseconds (for ever if that is under 0).  Nothing interrupts a
// program for its ports, so it looks at them every tick or so.
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65WindowFactory::WaitForInput(int64 iMilliseconds)
{
	uint32	uiStart;
	uint32	uiTicks;

	if ((iMilliseconds == 0) || (mpcInput && mpcInput->HasEvents()))
	{
		//Events an update left wait for the next.
		return;
	}
	uiTicks = (iMilliseconds < 0) ? 0xFFFFFFFF : (uint32)((iMilliseconds * 256 + 999) / 1000);
	uiStart = CWinHCP65Screen::Ticks();
	for (;;)
	{
		if (mpcInput && mpcInput->Poll())
		{
			return;
		}
		if ((uiTicks != 0xFFFFFFFF) && ((CWinHCP65Screen::Ticks() - uiStart) >= uiTicks))
		{
			return;
		}
		CWinHCP65Screen::Sleep(WIN_HCP65_WAIT_TICKS);
#if !defined(__W65C816__)
		return;
#endif
	}
}


#include "BaseLib/Logger.h"
#include "SupportLib/ColourARGB32.h"
#include "WindowLib/Window.h"
#include "WindowLib/Canvas.h"
#include "WindowLib/JewelTheme.h"
#include "UserLib/HCP65VideoBoard.h"
#include "WinHCP65Canvas.h"
#include "WinHCP65Clipboard.h"
#include "WinHCP65Input.h"
#include "WinHCP65WindowFactory.h"


//The window palette's entry for a theme's colour (HCP65VideoBoard.h's VIDEO_WINDOW_COLOUR).
#define WIN_HCP65_WINDOW_COLOUR(colour)		((uint8)(1 + (colour)))


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65WindowFactory::Init(CMallocator* pcMallocator)
{
	PreInit();
	CNativeWindowFactory::Init(pcMallocator);
	mcScreen.Init(pcMallocator);
	mcColours.Init();
	mpcInput = NULL;
	muiNumWindows = 0;
	msPointer.Init(0, 0);
	mbPointerMoved = false;
	mbScreenFailed = false;
	mszClipboardText.Init();
	mpScratch = NULL;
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
	U_2Int32(msPointer);
	U_Bool(mbPointerMoved);
	U_Bool(mbScreenFailed);
	U_String(mszClipboardText);
	M_Pointer(mpScratch);
}


//////////////////////////////////////////////////////////////////////////
//
// The screen goes back to the console.
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65WindowFactory::Free(void)
{
	mszClipboardText.Kill();
	mpScratch = NULL;
	mcColours.Kill();
	mcScreen.Kill();
	muiNumWindows = 0;
	mpcInput = NULL;
	CNativeWindowFactory::Free();
}


//////////////////////////////////////////////////////////////////////////
//
// The input the pointer's movement is taken from, and that is read as
// the windows execute.  It must outlive the factory's windows.
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65WindowFactory::SetInput(CWinHCP65Input* pcInput)
{
	mpcInput = pcInput;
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
// those are the colours that are its entries; the pointer starts in the
// middle.
//
//////////////////////////////////////////////////////////////////////////
bool CWinHCP65WindowFactory::StartScreen(void)
{
	size	i;
	uint32	uiRed;
	uint32	uiGreen;
	uint32	uiBlue;
	uint32	uiAlpha;
	static const uint8	gauiWinHCP65Pairs[VIDEO_WINDOW_NUM_PAIRS][2] = { VIDEO_WINDOW_PAIRS };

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
		for (i = 0; i < TC_NumColours; i++)
		{
			Get32BitColour(&uiRed, &uiGreen, &uiBlue, &uiAlpha, CJewelTheme::GetDarkColour((EThemeColour)i));
			mcColours.AddWindowColour((uint8)uiRed, (uint8)uiGreen, (uint8)uiBlue);
		}
		for (i = 0; i < VIDEO_WINDOW_NUM_PAIRS; i++)
		{
			mcColours.AddPair(gauiWinHCP65Pairs[i][0], gauiWinHCP65Pairs[i][1]);
		}
	}
	if (!mcScreen.Start(WIN_HCP65_WINDOW_COLOUR(TC_BrightText), WIN_HCP65_WINDOW_COLOUR(TC_Editor)))
	{
		mbScreenFailed = true;
		return gcLogger.Error2(__METHOD__, " The kernal didn't give the screen: another program has it, there is no Video Board, or there isn't the memory.", NULL);
	}
	msPointer.Init(mcScreen.GetWidth() / 2, mcScreen.GetHeight() / 2);
	return true;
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
// On top.  It is shown when it first presents.
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65WindowFactory::AddWindow(CWinHCP65Window* pcWindow)
{
	if (FindWindow(pcWindow) != muiNumWindows)
	{
		return;
	}
	if (muiNumWindows == WIN_HCP65_MAX_WINDOWS)
	{
		gcLogger.Error2(__METHOD__, " Too many windows.", NULL);
		return;
	}
	mapcWindows[muiNumWindows] = pcWindow;
	muiNumWindows++;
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
	if (mcScreen.IsStarted() && (muiNumWindows > 0))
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
	if (mcScreen.IsStarted())
	{
		Show(pcOld);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Shows the screen again: pcArea of it has changed (NULL: only the
// pointer may have moved).  What the screen says must be drawn is, from
// every window's canvas, the lowest first, over black where the bottom
// window doesn't cover it (a main window does).
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65WindowFactory::Show(CInt32Rect* pcArea)
{
	CInt32Rect			cDraw;
	CInt32Rect			cWindow;
	size				i;
	Ptr<CCanvas>		pCanvas;
	CWinHCP65Canvas*	pcNativeCanvas;
	uint16				uiImage;

	if (!mcScreen.Begin(pcArea, msPointer.x, msPointer.y, &cDraw))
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
			pCanvas = mapcWindows[i]->GetWindow()->GetCanvas();
			if (pCanvas.IsNotNull())
			{
				pcNativeCanvas = (CWinHCP65Canvas*)pCanvas->GetNativeCanvas();
				if (pcNativeCanvas && pcNativeCanvas->GetScreenImage(&uiImage))
				{
					mapcWindows[i]->GetScreenBounds(&cWindow);
					mcScreen.DrawImage(uiImage, cWindow.GetLeft(), cWindow.GetTop(), &cDraw);
				}
			}
		}
	}
	mcScreen.End(msPointer.x, msPointer.y);
	mbPointerMoved = false;
}


//////////////////////////////////////////////////////////////////////////
//
// The image maps are blitted into, in the colours a transparent canvas
// would have (pcCanvas's, with opacity): made the first time.
//
//////////////////////////////////////////////////////////////////////////
Ptr<CImage> CWinHCP65WindowFactory::GetScratch(CCanvas* pcCanvas)
{
	EColourFormat	eFormat;

	if (mpScratch.IsNull())
	{
		eFormat = pcCanvas->GetColourFormat();
		eFormat = ((eFormat == CFT_XRGB) || (eFormat == CFT_ARGB)) ? CFT_ARGB : CFT_RGBA;
		mpScratch = OMalloc<CImage>(WIN_HCP65_SCRATCH_WIDTH, WIN_HCP65_SCRATCH_HEIGHT, eFormat, pcCanvas->GetColourOrder(), pcCanvas->GetColourBits(), ARGB_8bit);
	}
	return mpScratch;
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
	if (bShown || mbPointerMoved)
	{
		Show(bShown ? &cShown : NULL);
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
	mbPointerMoved = true;
	if (muiNumWindows > 0)
	{
		pcTop = mapcWindows[muiNumWindows - 1];
		pcTop->GetScreenBounds(&cWindow);
		pcTop->GetWindow()->PointerMoved((int)(x - cWindow.GetLeft()), (int)(y - cWindow.GetTop()));
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The keyboard's and the mouse's ports are read (the keys and buttons go
// to InputLib when it updates), and the pointer moves as far as the mouse
// did.
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65WindowFactory::ReadInput(void)
{
	int32	iX;
	int32	iY;

	if (mpcInput == NULL)
	{
		return;
	}
	mpcInput->Poll();
	if (mpcInput->TakeMovement(&iX, &iY))
	{
		SetPointer(msPointer.x + iX, msPointer.y + iY);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The pointer where it is now, if it moved and nothing has been shown
// since.
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65WindowFactory::ShowPointer(void)
{
	if (mbPointerMoved && mcScreen.IsStarted())
	{
		Show(NULL);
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

	ShowPointer();
	if (iMilliseconds == 0)
	{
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


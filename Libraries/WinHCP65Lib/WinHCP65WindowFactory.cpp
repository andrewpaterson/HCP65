#include "BaseLib/Logger.h"
#include "SupportLib/ColourARGB32.h"
#include "WindowLib/Window.h"
#include "WindowLib/Canvas.h"
#include "WindowLib/JewelTheme.h"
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
	muiConverted = 0;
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
	U_UInt32(muiConverted);
}


//////////////////////////////////////////////////////////////////////////
//
// The screen goes back to the console.
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65WindowFactory::Free(void)
{
	mszClipboardText.Kill();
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
uint32 CWinHCP65WindowFactory::NumConverted(void) const { return muiConverted; }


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
		Compose(&cArea, 0);
		mcScreen.Show(&cArea, msPointer.x, msPointer.y);
		mbPointerMoved = false;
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
	Compose(&cArea, muiNumWindows - 1);
	mcScreen.Show(&cArea, msPointer.x, msPointer.y);
	mbPointerMoved = false;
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
		Compose(pcOld, 0);
		mcScreen.Show(pcOld, msPointer.x, msPointer.y);
		mbPointerMoved = false;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// pcArea of the screen's pixels made again from the windows, from
// uiFirstWindow up: 0 if what is under the lowest that changed may show
// (black where no window is).
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65WindowFactory::Compose(CInt32Rect* pcArea, size uiFirstWindow)
{
	CInt32Rect	cArea;
	CInt32Rect	cScreen;
	size		i;
	int32		y;
	size		x;
	uint8*		puiIndices;
	uint8*		puiNumbers;
	lsize		uiOffset;

	cScreen.Init(0, 0, mcScreen.GetWidth(), mcScreen.GetHeight());
	cArea.Init(pcArea);
	cArea.ClipTo(&cScreen);
	if ((cArea.GetWidth() <= 0) || (cArea.GetHeight() <= 0))
	{
		return;
	}

	if (uiFirstWindow == 0)
	{
		//Unless the bottom window covers it all, as a main window does.
		if (muiNumWindows > 0)
		{
			mapcWindows[0]->GetScreenBounds(&cScreen);
		}
		if ((muiNumWindows == 0) || (cScreen.GetLeft() > cArea.GetLeft()) || (cScreen.GetTop() > cArea.GetTop()) ||
			(cScreen.GetRight() < cArea.GetRight()) || (cScreen.GetBottom() < cArea.GetBottom()))
		{
			puiIndices = mcScreen.GetIndices();
			puiNumbers = mcScreen.GetNumbers();
			for (y = cArea.GetTop(); y < cArea.GetBottom(); y++)
			{
				uiOffset = (lsize)y * (lsize)mcScreen.GetWidth() + (lsize)cArea.GetLeft();
				for (x = 0; x < (size)cArea.GetWidth(); x++)
				{
					puiIndices[uiOffset + x] = 0;
					puiNumbers[uiOffset + x] = 0;
				}
			}
		}
	}
	for (i = uiFirstWindow; i < muiNumWindows; i++)
	{
		ConvertWindow(mapcWindows[i], &cArea);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The part of the window's canvas that is in pcArea of the screen, as the
// screen's pixels.
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65WindowFactory::ConvertWindow(CWinHCP65Window* pcWindow, CInt32Rect* pcArea)
{
	CInt32Rect				cArea;
	CInt32Rect				cWindow;
	Ptr<CCanvas>			pCanvas;
	Ptr<CImage>				pImage;
	CNativeCanvas*			pcNativeCanvas;
	CArrayChannelOffset*	pacChannels;
	CChannel*				pcChannel;
	size					i;
	size					uiRed;
	size					uiGreen;
	size					uiBlue;
	size					uiFound;
	size					uiStride;
	int32					y;
	int32					iWidth;
	uint8*					puiSource;
	lsize					uiOffset;

	pCanvas = pcWindow->GetWindow()->GetCanvas();
	if (pCanvas.IsNull())
	{
		return;
	}
	pcNativeCanvas = pCanvas->GetNativeCanvas();
	if (pcNativeCanvas == NULL)
	{
		return;
	}
	pImage = ((CWinHCP65Canvas*)pcNativeCanvas)->GetNativeImage();
	if (pImage.IsNull())
	{
		return;
	}

	//Only what of the area is in the window, and in the window's image.
	pcWindow->GetScreenBounds(&cWindow);
	cArea.Init(pcArea);
	cArea.ClipTo(&cWindow);
	iWidth = cWindow.GetLeft() + (int32)pImage->GetWidth();
	y = cWindow.GetTop() + (int32)pImage->GetHeight();
	cWindow.Init(cWindow.GetLeft(), cWindow.GetTop(), iWidth, y);
	cArea.ClipTo(&cWindow);
	if ((cArea.GetWidth() <= 0) || (cArea.GetHeight() <= 0))
	{
		return;
	}

	//Where a pixel's red, green and blue bytes are.
	uiRed = 0;
	uiGreen = 0;
	uiBlue = 0;
	uiFound = 0;
	pacChannels = pImage->GetChannelOffsets();
	for (i = 0; i < pacChannels->NumElements(); i++)
	{
		pcChannel = pacChannels->Get(i);
		if (pcChannel->miByteSize == 1)
		{
			if (pcChannel->iChannel == IMAGE_DIFFUSE_RED)
			{
				uiRed = pcChannel->miByteOffset;
				uiFound++;
			}
			else if (pcChannel->iChannel == IMAGE_DIFFUSE_GREEN)
			{
				uiGreen = pcChannel->miByteOffset;
				uiFound++;
			}
			else if (pcChannel->iChannel == IMAGE_DIFFUSE_BLUE)
			{
				uiBlue = pcChannel->miByteOffset;
				uiFound++;
			}
		}
	}
	if (uiFound != 3)
	{
		gcLogger.Error2(__METHOD__, " A window's canvas must have red, green and blue channels of a byte each.", NULL);
		return;
	}

	uiStride = pImage->GetPixelByteStride();
	iWidth = cArea.GetWidth();
	for (y = cArea.GetTop(); y < cArea.GetBottom(); y++)
	{
		puiSource = &((uint8*)pImage->GetData())[((lsize)(y - cWindow.GetTop()) * (lsize)pImage->GetWidth() + (lsize)(cArea.GetLeft() - cWindow.GetLeft())) * uiStride];
		uiOffset = (lsize)y * (lsize)mcScreen.GetWidth() + (lsize)cArea.GetLeft();
		mcColours.Convert(puiSource, uiStride, uiRed, uiGreen, uiBlue, &mcScreen.GetIndices()[uiOffset], &mcScreen.GetNumbers()[uiOffset], (size)iWidth);
	}
	muiConverted += (uint32)iWidth * (uint32)cArea.GetHeight();
}


//////////////////////////////////////////////////////////////////////////
//
// A window presents pcDamage (in the window): each area of it, and of
// the windows over it, becomes the screen's pixels, and the screen is
// shown once.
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
		Compose(&cWindow, uiIndex);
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
				Compose(&cArea, uiIndex);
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
		mcScreen.Show(bShown ? &cShown : NULL, msPointer.x, msPointer.y);
		mbPointerMoved = false;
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
		mcScreen.Show(NULL, msPointer.x, msPointer.y);
		mbPointerMoved = false;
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


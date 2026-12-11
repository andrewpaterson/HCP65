#include "StandardLib/ClassDefines.h"
#include "WindowLib/Window.h"
#include "WinHCP65Canvas.h"
#include "WinHCP65WindowFactory.h"
#include "WinHCP65View.h"


//////////////////////////////////////////////////////////////////////////
//
// A view iWidth by iHeight in pWindow, one of pcFactory's.
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65View::Init(Ptr<CWindow> pWindow, CWinHCP65WindowFactory* pcFactory, int32 iWidth, int32 iHeight)
{
	PreInit();

	mpcFactory = pcFactory;
	muiFrameWidth = 0;
	muiFrameHeight = 0;
	muiFrameImage = 0;
	mbFrameImage = false;
	CCanvas::Init(pWindow, Ptr<CCanvasDraw>());
	SetDesiredSize(iWidth, iHeight);
	mpcFactory->AddView(this);

	PostInit();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65View::Class(void)
{
	CCanvas::Class();
	U_Pointer(mpcFactory);
	U_UInt16(muiFrameWidth);
	U_UInt16(muiFrameHeight);
	U_UInt16(muiFrameImage);
	U_Bool(mbFrameImage);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65View::Free(void)
{
	ClearFrame();
	mpcFactory->RemoveView(this);
	CCanvas::Free();
}


//////////////////////////////////////////////////////////////////////////
//
// The view's part of the window's canvas becomes entry 0 (within what a
// partial paint draws); its children are drawn over that.
//
//////////////////////////////////////////////////////////////////////////
bool CWinHCP65View::Draw(void)
{
	Ptr<CCanvas>		pWindowCanvas;
	CWinHCP65Canvas*	pcNativeCanvas;
	CInt32Rect			cArea;
	CInt32Rect			cClip;

	pWindowCanvas = mpWindow->GetCanvas();
	cArea.Init(mcDrawnArea.GetLeft(), mcDrawnArea.GetTop(), mcDrawnArea.GetRight(), mcDrawnArea.GetBottom());
	if (pWindowCanvas.IsNotNull() && pWindowCanvas->GetPaintClip(&cClip))
	{
		cArea.ClipTo(&cClip);
	}
	if (pWindowCanvas.IsNotNull() && (cArea.GetWidth() > 0) && (cArea.GetHeight() > 0))
	{
		pcNativeCanvas = (CWinHCP65Canvas*)pWindowCanvas->GetNativeCanvas();
		if (pcNativeCanvas != NULL)
		{
			cArea.Init(cArea.GetLeft(), cArea.GetTop(), cArea.GetRight() - 1, cArea.GetBottom() - 1);
			pcNativeCanvas->DrawHole(&cArea);
		}
	}
	mbContentDirty = false;
	return CComponent::Draw();
}


//////////////////////////////////////////////////////////////////////////
//
// The frame the view shows: uiWidth by uiHeight pixels at pvPixels, which
// must stay there until ClearFrame or another SetFrame.  bDirect: two
// planes, the pixels' indices then their palette numbers (direct colour,
// or palettes of the program's).  Else a byte a pixel, in palette
// uiPalette.  The frame is shown from the view's top left, at its own
// size.  False if the kernal won't take it (the screen isn't started, or
// it has no handle left).
//
//////////////////////////////////////////////////////////////////////////
bool CWinHCP65View::SetFrame(const void* pvPixels, uint16 uiWidth, uint16 uiHeight, bool bDirect, uint16 uiPalette)
{
	ClearFrame();
	if (!mpcFactory->StartScreen())
	{
		return false;
	}
	if (!mpcFactory->GetScreen()->AddImage(pvPixels, uiWidth, uiHeight, bDirect ? WIN_HCP65_IMAGE_DIRECT : WIN_HCP65_IMAGE_OPAQUE, bDirect ? WIN_HCP65_NO_PALETTE : uiPalette, &muiFrameImage))
	{
		return false;
	}
	muiFrameWidth = uiWidth;
	muiFrameHeight = uiHeight;
	mbFrameImage = true;
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65View::ClearFrame(void)
{
	if (mbFrameImage)
	{
		mpcFactory->GetScreen()->RemoveImage(muiFrameImage);
		mbFrameImage = false;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The frame's pixels have changed: the view is shown again.
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65View::ShowFrame(void)
{
	mpcFactory->ShowView(this);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool CWinHCP65View::GetFrameImage(uint16* puiImage, uint16* puiWidth, uint16* puiHeight) const
{
	*puiImage = muiFrameImage;
	*puiWidth = muiFrameWidth;
	*puiHeight = muiFrameHeight;
	return mbFrameImage;
}


//////////////////////////////////////////////////////////////////////////
//
// Where in its window the view was last drawn.  False if nowhere.
//
//////////////////////////////////////////////////////////////////////////
bool CWinHCP65View::GetWindowArea(CInt32Rect* pcDest) const
{
	pcDest->Init(mcDrawnArea.GetLeft(), mcDrawnArea.GetTop(), mcDrawnArea.GetRight(), mcDrawnArea.GetBottom());
	return (pcDest->GetWidth() > 0) && (pcDest->GetHeight() > 0);
}

#include <string.h>
#include "StandardLib/ClassDefines.h"
#include "WindowLib/DamageArea.h"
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
	mcBandsArea.Init(0, 0, 0, 0);
	memset(mauiBands, WIN_HCP65_BAND_UNKNOWN, sizeof(mauiBands));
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
	U_Data(CInt32Rect, mcBandsArea);
	U_UInt8Array(mauiBands, WIN_HCP65_VIEW_BANDS);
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
// The frame's pixels have changed, those in pcChanged of it (NULL: any):
// the view is shown again, there.
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65View::ShowFrame(CInt32Rect* pcChanged)
{
	mpcFactory->ShowView(this, pcChanged);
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


//////////////////////////////////////////////////////////////////////////
//
// The window's canvas has been painted in pcDamage (the factory's
// Present): what it has over the view there isn't known any more.
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65View::CanvasPainted(CDamageArea* pcDamage)
{
	size	i;

	if (pcDamage->IsAll())
	{
		ForgetBands(&mcBandsArea);
		return;
	}
	for (i = 0; i < pcDamage->NumRectangles(); i++)
	{
		ForgetBands(pcDamage->GetRectangle(i));
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The bands with any of pcArea, of the window, in them are unknown.
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65View::ForgetBands(CInt32Rect* pcArea)
{
	CInt32Rect	cArea;
	int32		iBand;
	int32		iLast;

	cArea = *pcArea;
	cArea.ClipTo(&mcBandsArea);
	if ((cArea.GetWidth() <= 0) || (cArea.GetHeight() <= 0))
	{
		return;
	}
	iLast = (cArea.GetBottom() - 1 - mcBandsArea.GetTop()) / WIN_HCP65_VIEW_BAND_ROWS;
	for (iBand = (cArea.GetTop() - mcBandsArea.GetTop()) / WIN_HCP65_VIEW_BAND_ROWS; (iBand <= iLast) && (iBand < WIN_HCP65_VIEW_BANDS); iBand++)
	{
		mauiBands[iBand] = WIN_HCP65_BAND_UNKNOWN;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Whether the window's canvas has anything over the view in the band iRow
// of the window is in, looked for if it isn't known.  A band below those
// kept is taken to have.
//
//////////////////////////////////////////////////////////////////////////
bool CWinHCP65View::IsDrawnOver(CWinHCP65Canvas* pcCanvas, int32 iRow)
{
	CInt32Rect	cBand;
	int32		iBand;
	int32		iTop;

	iBand = (iRow - mcBandsArea.GetTop()) / WIN_HCP65_VIEW_BAND_ROWS;
	if (iBand >= WIN_HCP65_VIEW_BANDS)
	{
		return true;
	}
	if (mauiBands[iBand] == WIN_HCP65_BAND_UNKNOWN)
	{
		iTop = mcBandsArea.GetTop() + iBand * WIN_HCP65_VIEW_BAND_ROWS;
		cBand.Init(mcBandsArea.GetLeft(), iTop, mcBandsArea.GetRight(), iTop + WIN_HCP65_VIEW_BAND_ROWS);
		cBand.ClipTo(&mcBandsArea);
		mauiBands[iBand] = pcCanvas->IsEmpty(&cBand) ? WIN_HCP65_BAND_EMPTY : WIN_HCP65_BAND_DRAWN;
	}
	return mauiBands[iBand] == WIN_HCP65_BAND_DRAWN;
}


//////////////////////////////////////////////////////////////////////////
//
// The first rows from iTop to before iBottom, rows of the window inside
// the view, where the window's canvas has something over the view, whole
// bands of them: *piTop to before *piBottom.  False if there are none.
//
//////////////////////////////////////////////////////////////////////////
bool CWinHCP65View::GetDrawnRows(CWinHCP65Canvas* pcCanvas, int32 iTop, int32 iBottom, int32* piTop, int32* piBottom)
{
	CInt32Rect	cArea;
	int32		iRow;
	int32		iInBand;

	//The bands are of where the view was; it has been laid out again somewhere else.
	GetWindowArea(&cArea);
	if (!cArea.Equals(&mcBandsArea))
	{
		mcBandsArea = cArea;
		memset(mauiBands, WIN_HCP65_BAND_UNKNOWN, sizeof(mauiBands));
	}

	iInBand = (iTop - mcBandsArea.GetTop()) % WIN_HCP65_VIEW_BAND_ROWS;
	iRow = iTop;
	while ((iRow < iBottom) && !IsDrawnOver(pcCanvas, iRow))
	{
		iRow += WIN_HCP65_VIEW_BAND_ROWS - iInBand;
		iInBand = 0;
	}
	if (iRow >= iBottom)
	{
		return false;
	}
	*piTop = iRow;
	while ((iRow < iBottom) && IsDrawnOver(pcCanvas, iRow))
	{
		iRow += WIN_HCP65_VIEW_BAND_ROWS - iInBand;
		iInBand = 0;
	}
	*piBottom = (iRow < iBottom) ? iRow : iBottom;
	return true;
}

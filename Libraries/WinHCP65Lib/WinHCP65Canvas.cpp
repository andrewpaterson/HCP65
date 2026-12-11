#include <string.h>
#include "BaseLib/Logger.h"
#include "SupportLib/ImageCopier.h"
#include "SupportLib/ImagePremultipliedBlend.h"
#include "WindowLib/Canvas.h"
#include "WinHCP65Screen.h"
#include "WinHCP65Canvas.h"


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Canvas::Init(CCanvas* pcCanvas, CNativeWindowFactory* pcWindowFactory)
{
	CNativeCanvas::Init(pcCanvas, pcWindowFactory);
	mpcImage = NULL;
	msLastColour = 0;
	mbLastColour = false;
	muiStride = 0;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Canvas::Kill(void)
{
	//The image is held by the canvas, like the other software canvases' images.
	if (mpcImage)
	{
		mcDraw.Kill();
		mpcImage = NULL;
	}
	SetImage(NULL);
	CNativeCanvas::Kill();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool CWinHCP65Canvas::CreateNativeCanvas(void)
{
	SInt32Vec2	sSize;
	Ptr<CImage>	pImage;

	sSize = mpcCanvas->GetNativeSize();
	pImage = OMalloc<CImage>(sSize.x, sSize.y, mpcCanvas->GetColourFormat(), mpcCanvas->GetColourOrder(), mpcCanvas->GetColourBits(), mpcCanvas->GetAlphaBits());
	if (pImage.IsNull())
	{
		SetSize(-1, -1);
		return false;
	}
	pImage->Black();
	SetImage(pImage);
	mpcImage = &pImage;
	SetSize(sSize.x, sSize.y);
	mcDraw.Init(mpcImage);
	muiStride = mpcImage->GetPixelByteStride();
	mbLastColour = false;
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Canvas::CopyCanvas(CNativeCanvas* pcSourceCanvas)
{
}


//////////////////////////////////////////////////////////////////////////
//
// The canvas's pixels, for the window's presents.
//
//////////////////////////////////////////////////////////////////////////
Ptr<CImage> CWinHCP65Canvas::GetNativeImage(void) const
{
	return GetImage();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
uint8* CWinHCP65Canvas::Pixel(int32 x, int32 y)
{
	return &((uint8*)mpcImage->GetData())[((lsize)y * (lsize)mpcImage->GetWidth() + (lsize)x) * muiStride];
}


//////////////////////////////////////////////////////////////////////////
//
// Makes mauiPixel sColour as the image holds it: the image's own drawing
// writes one pixel of it, the canvas's first, which is put back.  False
// if the canvas has no pixels, or a pixel is too many bytes.
//
//////////////////////////////////////////////////////////////////////////
bool CWinHCP65Canvas::SetColour(ARGB32 sColour)
{
	CImageColourRGB		cColour;
	CImageColourARGB	cAlphaColour;
	float				r;
	float				g;
	float				b;
	uint32				uiRed;
	uint32				uiGreen;
	uint32				uiBlue;
	uint32				uiAlpha;
	uint8				auiFirst[WIN_HCP65_PIXEL_MOST];
	uint8*				puiFirst;

	if ((mpcImage == NULL) || (mpcImage->GetWidth() == 0) || (mpcImage->GetHeight() == 0) || (muiStride == 0) || (muiStride > WIN_HCP65_PIXEL_MOST))
	{
		return false;
	}
	if (mbLastColour && (sColour == msLastColour))
	{
		return true;
	}

	if (mpcImage->HasChannel(IMAGE_OPACITY))
	{
		//A canvas with opacity (a transparent canvas) holds its colours multiplied by their opacity.
		Get32BitColour(&uiRed, &uiGreen, &uiBlue, &uiAlpha, sColour);
		uiRed = (uiRed * uiAlpha + 127) / 255;
		uiGreen = (uiGreen * uiAlpha + 127) / 255;
		uiBlue = (uiBlue * uiAlpha + 127) / 255;
		cAlphaColour.Init(uiAlpha / 255.0f, uiRed / 255.0f, uiGreen / 255.0f, uiBlue / 255.0f);
		mcDraw.SetColour(&cAlphaColour);
	}
	else
	{
		Get32BitColour(&r, &g, &b, sColour);
		cColour.Init(r, g, b);
		mcDraw.SetColour(&cColour);
	}

	puiFirst = (uint8*)mpcImage->GetData();
	memcpy(auiFirst, puiFirst, muiStride);
	mcDraw.DrawPixel(0, 0);
	memcpy(mauiPixel, puiFirst, muiStride);
	memcpy(puiFirst, auiFirst, muiStride);
	msLastColour = sColour;
	mbLastColour = true;
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// iCount pixels of mauiPixel from (x, y), inside the image: the first is
// written and what is written is copied after itself, twice as much each
// time.
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Canvas::FillRow(int32 x, int32 y, int32 iCount)
{
	uint8*	puiRow;
	size	uiBytes;
	size	uiDone;
	size	uiPart;

	puiRow = Pixel(x, y);
	uiBytes = (size)iCount * muiStride;
	memcpy(puiRow, mauiPixel, muiStride);
	for (uiDone = muiStride; uiDone < uiBytes; uiDone += uiPart)
	{
		uiPart = ((uiBytes - uiDone) < uiDone) ? (uiBytes - uiDone) : uiDone;
		memcpy(&puiRow[uiDone], puiRow, uiPart);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The rectangle's right and bottom are in it (as CImageDraw::DrawBox's).
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Canvas::DrawBox(CInt32Rect* pcRectangle, bool bFilled, ARGB32 sColour)
{
	int32	iLeft;
	int32	iTop;
	int32	iRight;
	int32	iBottom;
	int32	iWidth;
	int32	iHeight;
	int32	iRows;
	int32	iPart;
	int32	y;
	lsize	uiRowBytes;

	if (!SetColour(sColour))
	{
		return;
	}
	iWidth = (int32)mpcImage->GetWidth();
	iHeight = (int32)mpcImage->GetHeight();
	iLeft = (pcRectangle->GetLeft() < 0) ? 0 : pcRectangle->GetLeft();
	iTop = (pcRectangle->GetTop() < 0) ? 0 : pcRectangle->GetTop();
	iRight = (pcRectangle->GetRight() >= iWidth) ? iWidth - 1 : pcRectangle->GetRight();
	iBottom = (pcRectangle->GetBottom() >= iHeight) ? iHeight - 1 : pcRectangle->GetBottom();
	if ((iLeft > iRight) || (iTop > iBottom))
	{
		return;
	}

	if (!bFilled)
	{
		//Only the edges that are in the image.
		if (pcRectangle->GetTop() == iTop)
		{
			FillRow(iLeft, iTop, iRight - iLeft + 1);
		}
		if (pcRectangle->GetBottom() == iBottom)
		{
			FillRow(iLeft, iBottom, iRight - iLeft + 1);
		}
		for (y = iTop; y <= iBottom; y++)
		{
			if (pcRectangle->GetLeft() == iLeft)
			{
				memcpy(Pixel(iLeft, y), mauiPixel, muiStride);
			}
			if (pcRectangle->GetRight() == iRight)
			{
				memcpy(Pixel(iRight, y), mauiPixel, muiStride);
			}
		}
		return;
	}

	FillRow(iLeft, iTop, iRight - iLeft + 1);
	uiRowBytes = (lsize)(iRight - iLeft + 1) * muiStride;
	iRows = iBottom - iTop + 1;
	if ((iLeft == 0) && (iRight == iWidth - 1))
	{
		//Whole rows are one after another: the rows filled are copied after themselves, twice as many each time.
		for (y = 1; y < iRows; y += iPart)
		{
			iPart = ((iRows - y) < y) ? (iRows - y) : y;
			CWinHCP65Screen::Copy(Pixel(0, iTop + y), Pixel(0, iTop), uiRowBytes * (lsize)iPart);
		}
	}
	else
	{
		for (y = iTop + 1; y <= iBottom; y++)
		{
			CWinHCP65Screen::Copy(Pixel(iLeft, y), Pixel(iLeft, iTop), uiRowBytes);
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Canvas::DrawPixel(int iX, int iY, ARGB32 sColour)
{
	if (!SetColour(sColour))
	{
		return;
	}
	if ((iX < 0) || (iY < 0) || ((int32)iX >= (int32)mpcImage->GetWidth()) || ((int32)iY >= (int32)mpcImage->GetHeight()))
	{
		return;
	}
	memcpy(Pixel(iX, iY), mauiPixel, muiStride);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Canvas::DrawCanvas(int iX, int iY, CNativeCanvas* pcSource, CInt32Rect* pcClip)
{
	CWinHCP65Canvas*	pcHCP65Source;
	CInt32Rect			cDest;
	CInt32Rect			cCanvas;
	lsize				uiRowBytes;
	int32				y;

	pcHCP65Source = (CWinHCP65Canvas*)pcSource;
	if ((pcHCP65Source == NULL) || (pcHCP65Source->mpcImage == NULL) || (mpcImage == NULL))
	{
		return;
	}

	if (pcHCP65Source->mpcCanvas->IsTransparent())
	{
		//What the transparent canvas didn't cover must show through so it is blended rather than copied.
		BlendPremultipliedImage(pcHCP65Source->mpcImage, mpcImage, iX, iY, pcClip);
		return;
	}

	//A canvas in another format can't be drawn onto this (as a cel blitter wouldn't).
	if (!mpcImage->IsSameFormat(pcHCP65Source->mpcImage))
	{
		gcLogger.Error2(__METHOD__, " Cannot draw canvas, the source and destination image formats do not match.", NULL);
		return;
	}

	//Only the part of the source inside the clip and this canvas is copied.
	cDest.Init(iX, iY, iX + (int32)pcHCP65Source->mpcImage->GetWidth(), iY + (int32)pcHCP65Source->mpcImage->GetHeight());
	if (pcClip)
	{
		cDest.ClipTo(pcClip);
	}
	cCanvas.Init(0, 0, (int32)mpcImage->GetWidth(), (int32)mpcImage->GetHeight());
	cDest.ClipTo(&cCanvas);
	if ((cDest.GetWidth() <= 0) || (cDest.GetHeight() <= 0))
	{
		return;
	}

	uiRowBytes = (lsize)cDest.GetWidth() * muiStride;
	if ((cDest.GetWidth() == (int32)mpcImage->GetWidth()) && (cDest.GetWidth() == (int32)pcHCP65Source->mpcImage->GetWidth()))
	{
		//Whole rows of both: one copy.
		CWinHCP65Screen::Copy(Pixel(0, cDest.GetTop()), pcHCP65Source->Pixel(0, cDest.GetTop() - iY), uiRowBytes * (lsize)cDest.GetHeight());
		return;
	}
	for (y = cDest.GetTop(); y < cDest.GetBottom(); y++)
	{
		CWinHCP65Screen::Copy(Pixel(cDest.GetLeft(), y), pcHCP65Source->Pixel(cDest.GetLeft() - iX, y - iY), uiRowBytes);
	}
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Canvas::DrawImage(int iX, int iY, Ptr<CImage> pSourceImage)
{
	if (mpcImage && pSourceImage.IsNotNull())
	{
		CImageCopier::Copy(pSourceImage, mpcImage, iX, iY);
	}
}


#include <string.h>
#include "BaseLib/Logger.h"
#include "WindowLib/Canvas.h"
#include "WinHCP65Colours.h"
#include "WinHCP65Screen.h"
#include "WinHCP65WindowFactory.h"
#include "WinHCP65Canvas.h"
#include "StandardLib/Objects.h"




//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Canvas::Init(CCanvas* pcCanvas, CWinHCP65WindowFactory* pcWindowFactory)
{
	CNativeCanvas::Init(pcCanvas, pcWindowFactory);
	mpcFactory = pcWindowFactory;
	mpcColours = pcWindowFactory->GetColours();
	mpcImage = NULL;
	muiStride = 0;
	muiIndexAt = 0;
	muiCoverageAt = 0;
	mabScreenImages[0] = false;
	mabScreenImages[1] = false;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Canvas::Kill(void)
{
	size	i;

	for (i = 0; i < 2; i++)
	{
		if (mabScreenImages[i])
		{
			mpcFactory->GetScreen()->RemoveImage(mauiScreenImages[i]);
			mabScreenImages[i] = false;
		}
	}

	//The image is held by the canvas, like the other software canvases' images.
	mpcImage = NULL;
	SetImage(NULL);
	CNativeCanvas::Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// The byte offset in a pixel of pcImage's channel iChannel, if it has it
// and it is a byte.
//
//////////////////////////////////////////////////////////////////////////
bool WinHCP65ByteChannel(CImage* pcImage, size iChannel, size* puiOffset)
{
	CChannel*	pcChannel;

	pcChannel = pcImage->GetChannel(iChannel);
	if ((pcChannel == NULL) || (pcChannel->miByteSize != 1))
	{
		return false;
	}
	*puiOffset = pcChannel->miByteOffset;
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// The byte offsets of pcImage's red, green and blue, if it has all three
// and each is a byte.
//
//////////////////////////////////////////////////////////////////////////
bool WinHCP65ColourChannels(CImage* pcImage, size* puiRed, size* puiGreen, size* puiBlue)
{
	return WinHCP65ByteChannel(pcImage, IMAGE_DIFFUSE_RED, puiRed) && WinHCP65ByteChannel(pcImage, IMAGE_DIFFUSE_GREEN, puiGreen) &&
		WinHCP65ByteChannel(pcImage, IMAGE_DIFFUSE_BLUE, puiBlue);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
bool CWinHCP65Canvas::CreateNativeCanvas(void)
{
	SInt32Vec2				sSize;
	Ptr<CImage>				pImage;

	sSize = mpcCanvas->GetNativeSize();
	if (mpcCanvas->IsTransparent())
	{
		pImage = OTMalloc<CImage>(sSize.x, sSize.y, PT_uint8, (EChannel)WIN_HCP65_INDEX_CHANNEL, (EChannel)IMAGE_OPACITY, CHANNEL_STOP);
	}
	else
	{
		pImage = OTMalloc<CImage>(sSize.x, sSize.y, PT_uint8, (EChannel)WIN_HCP65_INDEX_CHANNEL, CHANNEL_STOP);
	}
	if (pImage.IsNull() || (pImage->GetData() == NULL))
	{
		SetSize(-1, -1);
		return false;
	}

	pImage->Black();
	SetImage(pImage);
	mpcImage = &pImage;
	SetSize(sSize.x, sSize.y);

	muiStride = mpcImage->GetPixelByteStride();
	muiIndexAt = 0;
	muiCoverageAt = 0;
	WinHCP65ByteChannel(mpcImage, WIN_HCP65_INDEX_CHANNEL, &muiIndexAt);
	WinHCP65ByteChannel(mpcImage, IMAGE_OPACITY, &muiCoverageAt);
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// The source canvas's pixels replace this one's, top left on top left,
// where the two overlap.  A pixel's entry is the source's, and so is its
// coverage if both have coverage; one copied from a canvas without
// coverage is all covered.
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Canvas::CopyCanvas(CNativeCanvas* pcSourceCanvas)
{
	CWinHCP65Canvas*	pcSource;
	uint8*				puiSource;
	uint8*				puiDest;
	int32				iWidth;
	int32				iHeight;
	int32				x;
	int32				y;

	pcSource = (CWinHCP65Canvas*)pcSourceCanvas;
	if ((pcSource == NULL) || (pcSource->mpcImage == NULL) || (mpcImage == NULL))
	{
		return;
	}
	iWidth = ((int32)pcSource->mpcImage->GetWidth() < (int32)mpcImage->GetWidth()) ? (int32)pcSource->mpcImage->GetWidth() : (int32)mpcImage->GetWidth();
	iHeight = ((int32)pcSource->mpcImage->GetHeight() < (int32)mpcImage->GetHeight()) ? (int32)pcSource->mpcImage->GetHeight() : (int32)mpcImage->GetHeight();
	for (y = 0; y < iHeight; y++)
	{
		puiSource = pcSource->Pixel(0, y);
		puiDest = Pixel(0, y);
		if ((pcSource->muiStride == muiStride) && (pcSource->muiIndexAt == muiIndexAt) && (pcSource->muiCoverageAt == muiCoverageAt))
		{
			memcpy(puiDest, puiSource, (size)iWidth * muiStride);
			continue;
		}
		for (x = 0; x < iWidth; x++)
		{
			puiDest[muiIndexAt] = puiSource[pcSource->muiIndexAt];
			if (muiStride == 2)
			{
				puiDest[muiCoverageAt] = (pcSource->muiStride == 2) ? puiSource[pcSource->muiCoverageAt] : WIN_HCP65_COVERED;
			}
			puiSource += pcSource->muiStride;
			puiDest += muiStride;
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The kernal's handle to the canvas's pixels, which it is given the first
// time: an image in the window palette, every pixel drawn, or with
// bTransparent entry 0 not drawn (the same pixels, for where a view's
// frame is under the window).  False if the canvas has coverage or no
// pixels, or the kernal won't take it.
//
//////////////////////////////////////////////////////////////////////////
bool CWinHCP65Canvas::GetScreenImage(uint16* puiImage, bool bTransparent)
{
	size	uiWhich;

	uiWhich = bTransparent ? 1 : 0;
	if (!mabScreenImages[uiWhich])
	{
		if ((mpcImage == NULL) || (muiStride != 1) || (mpcImage->GetWidth() == 0) || (mpcImage->GetHeight() == 0))
		{
			return false;
		}
		if (!mpcFactory->GetScreen()->AddImage(mpcImage->GetData(), (uint16)mpcImage->GetWidth(), (uint16)mpcImage->GetHeight(),
			bTransparent ? WIN_HCP65_IMAGE_TRANSPARENT : WIN_HCP65_IMAGE_OPAQUE, WIN_HCP65_WINDOW_PALETTE, &mauiScreenImages[uiWhich]))
		{
			return false;
		}
		mabScreenImages[uiWhich] = true;
	}
	*puiImage = mauiScreenImages[uiWhich];
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether every pixel of pcArea, inside the canvas, is entry 0, which a
// transparent screen image doesn't draw.  Only a canvas with no coverage,
// a window's, is looked at: another is never said to be.
//
//////////////////////////////////////////////////////////////////////////
bool CWinHCP65Canvas::IsEmpty(CInt32Rect* pcArea)
{
	uint16*	puiPixels;
	size	uiWidth;
	size	uiPairs;
	int32	y;

	if ((mpcImage == NULL) || (muiStride != 1) || (pcArea->GetLeft() < 0) || (pcArea->GetTop() < 0) ||
		(pcArea->GetRight() > (int32)mpcImage->GetWidth()) || (pcArea->GetBottom() > (int32)mpcImage->GetHeight()))
	{
		return false;
	}
	uiWidth = (size)pcArea->GetWidth();
	for (y = pcArea->GetTop(); y < pcArea->GetBottom(); y++)
	{
		//Two pixels at a time, then the odd one.
		puiPixels = (uint16*)Pixel(pcArea->GetLeft(), y);
		for (uiPairs = uiWidth / 2; uiPairs > 0; uiPairs--)
		{
			if (*puiPixels != 0)
			{
				return false;
			}
			puiPixels++;
		}
		if ((uiWidth & 1) && (*(uint8*)puiPixels != 0))
		{
			return false;
		}
	}
	return true;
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
// Makes mauiPixel sColour's pixel: its entry, and with coverage its
// opacity (a colour of no opacity is the pixel that isn't drawn).  An
// opaque canvas has no use for the opacity.  False if the canvas has no
// pixels.
//
//////////////////////////////////////////////////////////////////////////
bool CWinHCP65Canvas::SetColour(ARGB32 sColour)
{
	uint32	uiRed;
	uint32	uiGreen;
	uint32	uiBlue;
	uint32	uiAlpha;

	if ((mpcImage == NULL) || (mpcImage->GetWidth() == 0) || (mpcImage->GetHeight() == 0) || (muiStride == 0) || (muiStride > WIN_HCP65_PIXEL_MOST))
	{
		return false;
	}
	Get32BitColour(&uiRed, &uiGreen, &uiBlue, &uiAlpha, sColour);
	if (muiStride == 2)
	{
		mauiPixel[muiIndexAt] = (uiAlpha == 0) ? 0 : mpcColours->Index((uint8)uiRed, (uint8)uiGreen, (uint8)uiBlue);
		mauiPixel[muiCoverageAt] = (uint8)uiAlpha;
	}
	else
	{
		mauiPixel[0] = mpcColours->Index((uint8)uiRed, (uint8)uiGreen, (uint8)uiBlue);
	}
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
	if (SetColour(sColour))
	{
		FillBox(pcRectangle, bFilled);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The rectangle (its right and bottom edges in it) becomes entry 0, which
// no colour is: where a view's frame shows through the window
// (CWinHCP65View).
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Canvas::DrawHole(CInt32Rect* pcRectangle)
{
	if (SetColour(0))
	{
		mauiPixel[0] = 0;
		mauiPixel[1] = 0;
		FillBox(pcRectangle, true);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The rectangle filled, or its outline, with mauiPixel.
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Canvas::FillBox(CInt32Rect* pcRectangle, bool bFilled)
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
// Entry uiIndex, covering uiCoverage of the pixel, drawn over the pixel
// at puiDest.  On an opaque canvas a partly covered pixel becomes the
// entry between the two.  With coverage it can only be that where the
// pixel under it is all one entry; where that is itself an edge the one
// that covers more of the pixel stays.
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Canvas::Put(uint8* puiDest, uint8 uiIndex, uint8 uiCoverage)
{
	uint8	uiUnder;

	if (uiCoverage == 0)
	{
		return;
	}
	if (muiStride == 1)
	{
		*puiDest = (uiCoverage == WIN_HCP65_COVERED) ? uiIndex : mpcColours->Edge(uiIndex, *puiDest, uiCoverage);
		return;
	}

	uiUnder = puiDest[muiCoverageAt];
	if ((uiCoverage == WIN_HCP65_COVERED) || (uiUnder == 0))
	{
		puiDest[muiIndexAt] = uiIndex;
		puiDest[muiCoverageAt] = uiCoverage;
	}
	else if (uiUnder == WIN_HCP65_COVERED)
	{
		puiDest[muiIndexAt] = mpcColours->Edge(uiIndex, puiDest[muiIndexAt], uiCoverage);
	}
	else if (uiCoverage >= uiUnder)
	{
		puiDest[muiIndexAt] = uiIndex;
		puiDest[muiCoverageAt] = uiCoverage;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The source canvas drawn with its top left at (iX, iY), inside pcClip
// (NULL: all of it).  An opaque one onto an opaque one is copied a row at
// a time; one with coverage is drawn a pixel at a time, where it covers.
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Canvas::DrawCanvas(int iX, int iY, CNativeCanvas* pcSource, CInt32Rect* pcClip)
{
	CWinHCP65Canvas*	pcHCP65Source;
	CInt32Rect			cDest;
	CInt32Rect			cCanvas;
	lsize				uiRowBytes;
	int32				x;
	int32				y;
	uint8*				puiSource;
	uint8*				puiDest;
	size				uiSourceStride;

	pcHCP65Source = (CWinHCP65Canvas*)pcSource;
	if ((pcHCP65Source == NULL) || (pcHCP65Source->mpcImage == NULL) || (mpcImage == NULL))
	{
		return;
	}

	//Only the part of the source inside the clip and this canvas is drawn.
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

	uiSourceStride = pcHCP65Source->muiStride;
	if ((uiSourceStride == 1) && (muiStride == 1))
	{
		uiRowBytes = (lsize)cDest.GetWidth();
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
		return;
	}

	for (y = cDest.GetTop(); y < cDest.GetBottom(); y++)
	{
		puiSource = pcHCP65Source->Pixel(cDest.GetLeft() - iX, y - iY);
		puiDest = Pixel(cDest.GetLeft(), y);
		if (uiSourceStride == 1)
		{
			for (x = cDest.GetWidth(); x > 0; x--)
			{
				puiDest[muiIndexAt] = *puiSource;
				puiDest[muiCoverageAt] = WIN_HCP65_COVERED;
				puiSource++;
				puiDest += 2;
			}
		}
		else
		{
			for (x = cDest.GetWidth(); x > 0; x--)
			{
				if (puiSource[pcHCP65Source->muiCoverageAt] != 0)
				{
					Put(puiDest, puiSource[pcHCP65Source->muiIndexAt], puiSource[pcHCP65Source->muiCoverageAt]);
				}
				puiSource += 2;
				puiDest += muiStride;
			}
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// pcSourceRect of an image drawn iWidth by iHeight with its top left at
// (iX, iY), inside pcClip (NULL: all of it): the source's nearest pixel
// to each when that isn't the rectangle's size.  A palette image's pixels
// are entries as they are, 0 not drawn; any other must have a byte each of
// red, green and blue, and each pixel is its colour's entry.  Its opacity,
// if it has it, is the pixel's coverage; bPremultiplied if its colours
// are multiplied by it (a transparent canvas's image, not a cel's).
// False if the image is neither.
//
//////////////////////////////////////////////////////////////////////////
bool CWinHCP65Canvas::DrawPixels(CImage* pcSource, CInt32Rect* pcSourceRect, int32 iX, int32 iY, int32 iWidth, int32 iHeight, CInt32Rect* pcClip, bool bPremultiplied)
{
	size					uiRed;
	size					uiGreen;
	size					uiBlue;
	size					uiOpacity;
	size					uiIndex;
	bool					bOpacity;
	bool					bIndexed;
	size					uiSourceStride;
	int32					iSourceWidth;
	int32					iSourceHeight;
	CInt32Rect				cDest;
	CInt32Rect				cCanvas;
	int32					x;
	int32					y;
	int32					iSourceX;
	int32					iSourceY;
	int32					iFirstX;
	int32					iFirstPartX;
	int32					iPartX;
	int32					iPartY;
	uint8*					puiSource;
	uint8*					puiDest;
	uint8					uiAlpha;
	uint8					r;
	uint8					g;
	uint8					b;
	uint16					uiPart;

	if ((mpcImage == NULL) || (pcSource == NULL))
	{
		return true;
	}

	uiRed = 0;
	uiGreen = 0;
	uiBlue = 0;
	uiOpacity = 0;
	uiIndex = 0;
	bOpacity = WinHCP65ByteChannel(pcSource, IMAGE_OPACITY, &uiOpacity);
	bIndexed = WinHCP65ByteChannel(pcSource, WIN_HCP65_INDEX_CHANNEL, &uiIndex);
	if (!bIndexed && !WinHCP65ColourChannels(pcSource, &uiRed, &uiGreen, &uiBlue))
	{
		return gcLogger.Error2(__METHOD__, " An image drawn on a canvas must be a palette image or have red, green and blue channels of a byte each.", NULL);
	}

	iSourceWidth = pcSourceRect->GetWidth();
	iSourceHeight = pcSourceRect->GetHeight();
	if ((iSourceWidth <= 0) || (iSourceHeight <= 0) || (iWidth <= 0) || (iHeight <= 0))
	{
		return true;
	}
	cDest.Init(iX, iY, iX + iWidth, iY + iHeight);
	if (pcClip)
	{
		cDest.ClipTo(pcClip);
	}
	cCanvas.Init(0, 0, (int32)mpcImage->GetWidth(), (int32)mpcImage->GetHeight());
	cDest.ClipTo(&cCanvas);
	if ((cDest.GetWidth() <= 0) || (cDest.GetHeight() <= 0))
	{
		return true;
	}

	//The source's pixel for the first drawn, and how far towards the next: each pixel drawn is iSourceWidth more of
	//iWidth along the source's row, so nothing is divided in the rows.
	iFirstX = (int32)(((int64)(cDest.GetLeft() - iX) * iSourceWidth) / iWidth);
	iFirstPartX = (int32)(((int64)(cDest.GetLeft() - iX) * iSourceWidth) % iWidth);
	iSourceY = (int32)(((int64)(cDest.GetTop() - iY) * iSourceHeight) / iHeight);
	iPartY = (int32)(((int64)(cDest.GetTop() - iY) * iSourceHeight) % iHeight);

	uiSourceStride = pcSource->GetPixelByteStride();
	for (y = cDest.GetTop(); y < cDest.GetBottom(); y++)
	{
		puiDest = Pixel(cDest.GetLeft(), y);
		iSourceX = iFirstX;
		iPartX = iFirstPartX;
		puiSource = &((uint8*)pcSource->GetData())[((lsize)(pcSourceRect->GetTop() + iSourceY) * (lsize)pcSource->GetWidth() + (lsize)(pcSourceRect->GetLeft() + iSourceX)) * uiSourceStride];
		for (x = cDest.GetWidth(); x > 0; x--)
		{
			uiAlpha = bOpacity ? puiSource[uiOpacity] : WIN_HCP65_COVERED;
			if (bIndexed)
			{
				if ((uiAlpha != 0) && (puiSource[uiIndex] != 0))
				{
					Put(puiDest, puiSource[uiIndex], uiAlpha);
				}
			}
			else if (uiAlpha != 0)
			{
				r = puiSource[uiRed];
				g = puiSource[uiGreen];
				b = puiSource[uiBlue];
				if (bPremultiplied && (uiAlpha != WIN_HCP65_COVERED))
				{
					uiPart = (uint16)(((uint16)r * 255) / uiAlpha);
					r = (uiPart > 255) ? 255 : (uint8)uiPart;
					uiPart = (uint16)(((uint16)g * 255) / uiAlpha);
					g = (uiPart > 255) ? 255 : (uint8)uiPart;
					uiPart = (uint16)(((uint16)b * 255) / uiAlpha);
					b = (uiPart > 255) ? 255 : (uint8)uiPart;
				}
				Put(puiDest, mpcColours->Index(r, g, b), uiAlpha);
			}

			puiDest += muiStride;
			iPartX += iSourceWidth;
			while (iPartX >= iWidth)
			{
				iPartX -= iWidth;
				puiSource += uiSourceStride;
			}
		}

		iPartY += iSourceHeight;
		while (iPartY >= iHeight)
		{
			iPartY -= iHeight;
			iSourceY++;
		}
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// The cel drawn with its position at (iX, iY), inside pcClip.
//
//////////////////////////////////////////////////////////////////////////
bool CWinHCP65Canvas::DrawCel(int iX, int iY, Ptr<CImageCel> pSource, CInt32Rect* pcClip)
{
	CSubImage*	pcSubImage;
	Ptr<CImage>	pImage;
	SInt32Vec2	sPosition;

	if (pSource.IsNull() || (mpcImage == NULL))
	{
		return true;
	}
	pcSubImage = pSource->GetSubImage();
	pImage = pSource->GetSourceImage();
	if (pImage.IsNull() || pcSubImage->IsImageEmpty())
	{
		return true;
	}
	sPosition = pcSubImage->GetImageDestPos(iX, iY);
	return DrawPixels(&pImage, &pcSubImage->mcImageRect, sPosition.x, sPosition.y, pcSubImage->GetImageWidth(), pcSubImage->GetImageHeight(), pcClip, false);
}


//////////////////////////////////////////////////////////////////////////
//
// As DrawCel, the whole cel, its transparent borders too, drawn iWidth by
// iHeight (as CImageBlitter's sized Blit: its alignment is sized with it).
//
//////////////////////////////////////////////////////////////////////////
bool CWinHCP65Canvas::DrawCel(int iX, int iY, int iWidth, int iHeight, Ptr<CImageCel> pSource, CInt32Rect* pcClip)
{
	CSubImage*	pcSubImage;
	Ptr<CImage>	pImage;
	int32		iFullWidth;
	int32		iFullHeight;
	int32		iLeft;
	int32		iTop;
	int32		iRight;
	int32		iBottom;

	if (pSource.IsNull() || (mpcImage == NULL))
	{
		return true;
	}
	pcSubImage = pSource->GetSubImage();
	iFullWidth = pcSubImage->GetFullWidth();
	iFullHeight = pcSubImage->GetFullHeight();
	if ((iWidth == iFullWidth) && (iHeight == iFullHeight))
	{
		return DrawCel(iX, iY, pSource, pcClip);
	}
	pImage = pSource->GetSourceImage();
	if (pImage.IsNull() || pcSubImage->IsImageEmpty() || (iWidth <= 0) || (iHeight <= 0) || (iFullWidth <= 0) || (iFullHeight <= 0))
	{
		return true;
	}

	iLeft = iX + (int32)(((int64)pcSubImage->msAlignment.x * iWidth) / iFullWidth);
	iTop = iY + (int32)(((int64)pcSubImage->msAlignment.y * iHeight) / iFullHeight);
	iRight = iLeft + (int32)(((int64)(pcSubImage->msOffsetTopLeft.x + pcSubImage->GetImageWidth()) * iWidth) / iFullWidth);
	iBottom = iTop + (int32)(((int64)(pcSubImage->msOffsetTopLeft.y + pcSubImage->GetImageHeight()) * iHeight) / iFullHeight);
	iLeft += (int32)(((int64)pcSubImage->msOffsetTopLeft.x * iWidth) / iFullWidth);
	iTop += (int32)(((int64)pcSubImage->msOffsetTopLeft.y * iHeight) / iFullHeight);
	return DrawPixels(&pImage, &pcSubImage->mcImageRect, iLeft, iTop, iRight - iLeft, iBottom - iTop, pcClip, false);
}


//////////////////////////////////////////////////////////////////////////
//
// The canvas's pixels in pcArea (all of them if it is NULL) in colours: a
// byte of red, green and blue each, the window palette's colour of each
// pixel's entry, then on a transparent canvas a byte of opacity, its
// coverage.  The redraw check and tests read them; a pixel not drawn on
// a transparent canvas is black with no opacity.
//
//////////////////////////////////////////////////////////////////////////
Ptr<CImage> CWinHCP65Canvas::ReadPixels(CInt32Rect* pcArea)
{
	Ptr<CImage>	pDest;
	CInt32Rect	cRead;
	uint8*		puiSource;
	uint8*		puiDest;
	size		uiDestStride;
	int32		x;
	int32		y;

	if (mbPixelsLent)
	{
		gcLogger.Error2(__METHOD__, " Can't read the canvas's pixels while they are lent.", NULL);
		return NULL;
	}
	if ((mpcImage == NULL) || (mpcImage->GetWidth() == 0) || (mpcImage->GetHeight() == 0))
	{
		return NULL;
	}
	cRead.Init(0, 0, (int32)mpcImage->GetWidth(), (int32)mpcImage->GetHeight());
	if (pcArea)
	{
		cRead.ClipTo(pcArea);
	}
	if ((cRead.GetWidth() <= 0) || (cRead.GetHeight() <= 0))
	{
		return NULL;
	}

	if (muiStride == 1)
	{
		pDest = OTMalloc<CImage>(cRead.GetWidth(), cRead.GetHeight(), PT_uint8, (EChannel)IMAGE_DIFFUSE_RED, (EChannel)IMAGE_DIFFUSE_GREEN, (EChannel)IMAGE_DIFFUSE_BLUE, CHANNEL_STOP);
		uiDestStride = 3;
	}
	else
	{
		pDest = OTMalloc<CImage>(cRead.GetWidth(), cRead.GetHeight(), PT_uint8, (EChannel)IMAGE_DIFFUSE_RED, (EChannel)IMAGE_DIFFUSE_GREEN, (EChannel)IMAGE_DIFFUSE_BLUE, (EChannel)IMAGE_OPACITY, CHANNEL_STOP);
		uiDestStride = 4;
	}
	if (pDest.IsNull() || (pDest->GetData() == NULL))
	{
		return NULL;
	}
	puiDest = (uint8*)pDest->GetData();
	for (y = cRead.GetTop(); y < cRead.GetBottom(); y++)
	{
		puiSource = Pixel(cRead.GetLeft(), y);
		for (x = cRead.GetLeft(); x < cRead.GetRight(); x++)
		{
			mpcColours->Colour(puiSource[muiIndexAt], &puiDest[0], &puiDest[1], &puiDest[2]);
			if (uiDestStride == 4)
			{
				puiDest[3] = puiSource[muiCoverageAt];
			}
			puiSource += muiStride;
			puiDest += uiDestStride;
		}
	}
	return pDest;
}


//////////////////////////////////////////////////////////////////////////
//
// The maps' viewport drawn with its top left at the canvas's, inside
// pcClip.  SupportLib's cel blitters draw straight into the canvas,
// through the text blitter (CWinHCP65TextBlitter), which makes each
// pixel's colour an entry and its opacity a coverage.  The blitters are
// the factory's text cache's, so every canvas draws a font's cels with the
// same ones.  The maps' viewport is a band of the canvas, so they are
// drawn a band at a time, the viewport moved to it.  Maps with a cel the
// text blitter can't draw are drawn through colours (DrawMapsInColours).
//
//////////////////////////////////////////////////////////////////////////
bool CWinHCP65Canvas::DrawMaps(Ptr<CMaps> pMaps, CInt32Rect* pcClip)
{
	Ptr<CImage>	pViewport;
	CInt32Rect	cArea;

	if (pMaps.IsNull() || (mpcImage == NULL))
	{
		return true;
	}
	cArea.Init(0, 0, (int32)mpcImage->GetWidth(), (int32)mpcImage->GetHeight());
	if (pcClip)
	{
		cArea.ClipTo(pcClip);
	}
	if ((cArea.GetWidth() <= 0) || (cArea.GetHeight() <= 0))
	{
		return true;
	}

	pViewport = mpcFactory->GetTextViewport();
	pMaps->SetCacheAndViewport(mpcFactory->GetTextCache(), pViewport);
	if (!pMaps->HasCelBlitters())
	{
		if (!pMaps->CreateCelBlitters())
		{
			return DrawMapsInColours(pMaps, &cArea);
		}
	}

	return BlitMapsInBands(pMaps, &cArea, (int32)pViewport->GetWidth(), (int32)pViewport->GetHeight(), mpcFactory->GetTextDestination(this), NULL);
}


//////////////////////////////////////////////////////////////////////////
//
// The maps drawn in pcArea of the canvas as DrawMaps does, when their
// cels aren't ones the text blitter draws: SupportLib blits them, in
// colours, into the factory's scratch image, a band of the canvas at a
// time, each band then drawn as a cel's pixels are.
//
//////////////////////////////////////////////////////////////////////////
bool CWinHCP65Canvas::DrawMapsInColours(Ptr<CMaps> pMaps, CInt32Rect* pcArea)
{
	Ptr<CImage>	pScratch;

	pScratch = mpcFactory->GetScratch(mpcCanvas);
	if (pScratch.IsNull())
	{
		return false;
	}

	pMaps->SetCacheAndViewport(pScratch->GetBlitterCache(), pScratch);
	if (!pMaps->HasCelBlitters())
	{
		if (!pMaps->CreateCelBlitters())
		{
			return false;
		}
	}

	return BlitMapsInBands(pMaps, pcArea, (int32)pScratch->GetWidth(), (int32)pScratch->GetHeight(), NULL, &pScratch);
}


//////////////////////////////////////////////////////////////////////////
//
// The maps blitted over pcArea of the canvas a band of iBandWidth by
// iBandHeight at a time, the maps' viewport moved to each.  With
// pcDestination (DrawMaps) a band is blitted straight into the canvas,
// the destination's top left the band's; else (DrawMapsInColours) into
// pcScratch, cleared first, then drawn into the canvas as a cel's pixels
// are.
//
//////////////////////////////////////////////////////////////////////////
bool CWinHCP65Canvas::BlitMapsInBands(Ptr<CMaps> pMaps, CInt32Rect* pcArea, int32 iBandWidth, int32 iBandHeight, CImageBlitterDestination* pcDestination, CImage* pcScratch)
{
	CInt32Rect	cBand;
	SInt32Vec2	sPosition;
	size		uiScratchStride;
	int32		x;
	int32		y;
	int32		iRow;
	int32		iWidth;
	int32		iHeight;
	bool		bResult;

	uiScratchStride = pcScratch ? pcScratch->GetPixelByteStride() : 0;
	sPosition = pMaps->GetViewportPosition();
	bResult = true;
	for (y = pcArea->GetTop(); bResult && (y < pcArea->GetBottom()); y += iBandHeight)
	{
		iHeight = ((pcArea->GetBottom() - y) < iBandHeight) ? (pcArea->GetBottom() - y) : iBandHeight;
		for (x = pcArea->GetLeft(); bResult && (x < pcArea->GetRight()); x += iBandWidth)
		{
			iWidth = ((pcArea->GetRight() - x) < iBandWidth) ? (pcArea->GetRight() - x) : iBandWidth;
			if (pcDestination)
			{
				//The band's top left is the destination's, its rows the canvas's.
				pcDestination->SetPixels(Pixel(x, y), (size)mpcImage->GetWidth(), (size)iHeight, muiStride);
			}
			else
			{
				for (iRow = 0; iRow < iHeight; iRow++)
				{
					memset(&((uint8*)pcScratch->GetData())[(lsize)iRow * (lsize)iBandWidth * uiScratchStride], 0, (size)iWidth * uiScratchStride);
				}
			}
			cBand.Init(0, 0, iWidth, iHeight);
			pMaps->SetViewportPosition(sPosition.x + x, sPosition.y + y);
			bResult = pMaps->Blit(false, &cBand);
			if (bResult && (pcDestination == NULL))
			{
				bResult = DrawPixels(pcScratch, &cBand, x, y, iWidth, iHeight, NULL, true);
			}
		}
	}
	pMaps->SetViewportPosition(sPosition);
	return bResult;
}


//////////////////////////////////////////////////////////////////////////
//
// The image drawn with its top left at (iX, iY): each pixel its colour's
// entry.
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Canvas::DrawImage(int iX, int iY, Ptr<CImage> pSourceImage)
{
	CInt32Rect	cSource;

	if (mpcImage && pSourceImage.IsNotNull())
	{
		cSource.Init(0, 0, (int32)pSourceImage->GetWidth(), (int32)pSourceImage->GetHeight());
		DrawPixels(&pSourceImage, &cSource, iX, iY, cSource.GetWidth(), cSource.GetHeight(), NULL, false);
	}
}

#include "SupportLib/ImageBlitterContext.h"
#include "WinHCP65Canvas.h"
#include "WinHCP65Colours.h"
#include "WinHCP65TextBlitter.h"


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65TextBlitter::Init(CWinHCP65Colours* pcColours)
{
	mpcCanvas = NULL;
	mpcColours = pcColours;
	muiLastRed = 0;
	muiLastGreen = 0;
	muiLastBlue = 0;
	muiLastEntry = 0;
	mbLast = false;
}


//////////////////////////////////////////////////////////////////////////
//
// The canvas the next blits draw into: its pixels are the destination's.
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65TextBlitter::SetCanvas(CWinHCP65Canvas* pcCanvas)
{
	mpcCanvas = pcCanvas;
}


//////////////////////////////////////////////////////////////////////////
//
// A run of a cel's row, iSourceXLeft to iSourceXRight of row iSourceY, to
// the canvas from (iDestX, iDestY).  A run is all translucent pixels or
// all opaque ones; the clear ones aren't given.
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65TextBlitter::Copy(CImageBlitterContext* pcContext, void* pvSource, void* pvDest, size iDestX, size iDestY, size iSourceXLeft, size iSourceXRight, size iSourceY)
{
	uint8*	puiSource;
	uint8*	puiDest;
	uint8*	puiColour;
	size	x;
	uint8	uiAlpha;

	puiSource = (uint8*)pvSource + (lsize)iSourceY * pcContext->miSourceRowStride + (lsize)iSourceXLeft * pcContext->miSourcePixelStride;
	puiDest = (uint8*)pvDest + (lsize)iDestY * pcContext->miDestRowStride + (lsize)iDestX * pcContext->miDestPixelStride;
	for (x = iSourceXLeft; x < iSourceXRight; x++)
	{
		uiAlpha = puiSource[pcContext->muiSourceAlphaOffset];
		if (uiAlpha != 0)
		{
			puiColour = &puiSource[pcContext->muiSourceColourOffset];
			if (!mbLast || (puiColour[0] != muiLastRed) || (puiColour[1] != muiLastGreen) || (puiColour[2] != muiLastBlue))
			{
				muiLastRed = puiColour[0];
				muiLastGreen = puiColour[1];
				muiLastBlue = puiColour[2];
				muiLastEntry = mpcColours->Index(muiLastRed, muiLastGreen, muiLastBlue);
				mbLast = true;
			}
			mpcCanvas->Put(puiDest, muiLastEntry, uiAlpha);
		}
		puiSource += pcContext->miSourcePixelStride;
		puiDest += pcContext->miDestPixelStride;
	}
}

#include "WinHCP65Colours.h"


#define WIN_HCP65_DIRECT_BLUES		28		//HCP65VideoBoard.h's VIDEO_DIRECT_BLUES,
#define WIN_HCP65_DIRECT_BLUE_FIRST	4		//VIDEO_DIRECT_BLUE_FIRST
#define WIN_HCP65_WINDOW_FIRST		1		//and VIDEO_WINDOW_COLOUR's first entry.


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Colours::Init(void)
{
	size	i;

	muiNumColours = 0;
	for (i = 0; i < WIN_HCP65_BUCKETS; i++)
	{
		mauiBuckets[i] = WIN_HCP65_NO_COLOUR;
	}

	//A direct pixel is red in bits 0 to 4, green in 5 to 9 and blue + 4 in 10 to 14: blue is bits 2 to 6 of its high
	//byte.
	for (i = 0; i < 256; i++)
	{
		mauiDirectBlue[i] = (uint8)((((i * WIN_HCP65_DIRECT_BLUES) >> 8) + WIN_HCP65_DIRECT_BLUE_FIRST) << 2);
	}
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Colours::Kill(void)
{
	muiNumColours = 0;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
size CWinHCP65Colours::Bucket(uint8 uiRed, uint8 uiGreen, uint8 uiBlue) const
{
	return (size)((uiRed ^ (uiGreen >> 2) ^ (uiBlue << 1)) & (WIN_HCP65_BUCKETS - 1));
}


//////////////////////////////////////////////////////////////////////////
//
// The next of the window palette's colours, in EThemeColour's order.
// False once it has them all.
//
//////////////////////////////////////////////////////////////////////////
bool CWinHCP65Colours::AddWindowColour(uint8 uiRed, uint8 uiGreen, uint8 uiBlue)
{
	size	uiBucket;
	uint8	uiColour;
	uint8	uiLast;

	if (muiNumColours == WIN_HCP65_WINDOW_COLOURS)
	{
		return false;
	}
	mauiRed[muiNumColours] = uiRed;
	mauiGreen[muiNumColours] = uiGreen;
	mauiBlue[muiNumColours] = uiBlue;
	mauiNext[muiNumColours] = WIN_HCP65_NO_COLOUR;

	//At its bucket's end, so the first of two that are the same is the one found.
	uiBucket = Bucket(uiRed, uiGreen, uiBlue);
	uiColour = mauiBuckets[uiBucket];
	if (uiColour == WIN_HCP65_NO_COLOUR)
	{
		mauiBuckets[uiBucket] = muiNumColours;
	}
	else
	{
		do
		{
			uiLast = uiColour;
			uiColour = mauiNext[uiColour];
		}
		while (uiColour != WIN_HCP65_NO_COLOUR);
		mauiNext[uiLast] = muiNumColours;
	}
	muiNumColours++;
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
size CWinHCP65Colours::NumWindowColours(void) const
{
	return muiNumColours;
}


//////////////////////////////////////////////////////////////////////////
//
// The colour's pixel: the window palette's entry if it is one of the
// theme's colours, else the direct pixel nearest under it.
//
//////////////////////////////////////////////////////////////////////////
uint16 CWinHCP65Colours::Pixel(uint8 uiRed, uint8 uiGreen, uint8 uiBlue) const
{
	uint8	uiColour;

	uiColour = mauiBuckets[Bucket(uiRed, uiGreen, uiBlue)];
	while (uiColour != WIN_HCP65_NO_COLOUR)
	{
		if ((mauiRed[uiColour] == uiRed) && (mauiGreen[uiColour] == uiGreen) && (mauiBlue[uiColour] == uiBlue))
		{
			return (uint16)(WIN_HCP65_WINDOW_FIRST + uiColour);
		}
		uiColour = mauiNext[uiColour];
	}
	return (uint16)(((uint16)(mauiDirectBlue[uiBlue] | (uiGreen >> 6)) << 8) | (uint8)(((uiGreen >> 3) << 5) | (uiRed >> 3)));
}


//////////////////////////////////////////////////////////////////////////
//
// uiCount pixels of an image's row as the screen's: puiSource is the
// first, each uiStride bytes with its red, green and blue bytes at
// uiRed, uiGreen and uiBlue.  A colour the same as the one before it
// isn't looked up again: most of a window is runs of one colour.
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Colours::Convert(const uint8* puiSource, size uiStride, size uiRed, size uiGreen, size uiBlue, uint8* puiIndices, uint8* puiNumbers, size uiCount) const
{
	uint8	uiLastRed;
	uint8	uiLastGreen;
	uint8	uiLastBlue;
	uint8	uiIndex;
	uint8	uiNumber;
	uint16	uiPixel;
	size	i;

	if (uiCount == 0)
	{
		return;
	}
	uiLastRed = puiSource[uiRed];
	uiLastGreen = puiSource[uiGreen];
	uiLastBlue = puiSource[uiBlue];
	uiPixel = Pixel(uiLastRed, uiLastGreen, uiLastBlue);
	uiIndex = (uint8)uiPixel;
	uiNumber = (uint8)(uiPixel >> 8);
	for (i = 0; i < uiCount; i++)
	{
		if ((puiSource[uiRed] != uiLastRed) || (puiSource[uiGreen] != uiLastGreen) || (puiSource[uiBlue] != uiLastBlue))
		{
			uiLastRed = puiSource[uiRed];
			uiLastGreen = puiSource[uiGreen];
			uiLastBlue = puiSource[uiBlue];
			uiPixel = Pixel(uiLastRed, uiLastGreen, uiLastBlue);
			uiIndex = (uint8)uiPixel;
			uiNumber = (uint8)(uiPixel >> 8);
		}
		puiIndices[i] = uiIndex;
		puiNumbers[i] = uiNumber;
		puiSource += uiStride;
	}
}


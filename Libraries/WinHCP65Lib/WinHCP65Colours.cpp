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
	muiNumPairs = 0;
	for (i = 0; i < WIN_HCP65_BUCKETS; i++)
	{
		mauiBuckets[i] = WIN_HCP65_NO_COLOUR;
	}
	for (i = 0; i < WIN_HCP65_NEAREST; i++)
	{
		mauiNearIndex[i] = 0;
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
// The theme's colour that is exactly this, the first of them;
// WIN_HCP65_NO_COLOUR if none is.
//
//////////////////////////////////////////////////////////////////////////
uint8 CWinHCP65Colours::Find(uint8 uiRed, uint8 uiGreen, uint8 uiBlue) const
{
	uint8	uiColour;

	uiColour = mauiBuckets[Bucket(uiRed, uiGreen, uiBlue)];
	while (uiColour != WIN_HCP65_NO_COLOUR)
	{
		if ((mauiRed[uiColour] == uiRed) && (mauiGreen[uiColour] == uiGreen) && (mauiBlue[uiColour] == uiBlue))
		{
			return uiColour;
		}
		uiColour = mauiNext[uiColour];
	}
	return WIN_HCP65_NO_COLOUR;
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

	uiColour = Find(uiRed, uiGreen, uiBlue);
	if (uiColour != WIN_HCP65_NO_COLOUR)
	{
		return (uint16)(WIN_HCP65_WINDOW_FIRST + uiColour);
	}
	return (uint16)(((uint16)(mauiDirectBlue[uiBlue] | (uiGreen >> 6)) << 8) | (uint8)(((uiGreen >> 3) << 5) | (uiRed >> 3)));
}


//////////////////////////////////////////////////////////////////////////
//
// The colour's entry in the window palette: its own if it is one of the
// theme's colours, else the entry of the theme's colour nearest it (the
// least sum of the squares of the differences of its red, green and
// blue).  0 only when there are no colours.
//
//////////////////////////////////////////////////////////////////////////
uint8 CWinHCP65Colours::Index(uint8 uiRed, uint8 uiGreen, uint8 uiBlue)
{
	uint8	uiColour;
	size	uiNear;
	size	i;
	int16	iDifference;
	uint32	uiDistance;
	uint32	uiLeast;
	uint8	uiNearest;

	uiColour = Find(uiRed, uiGreen, uiBlue);
	if (uiColour != WIN_HCP65_NO_COLOUR)
	{
		return (uint8)(WIN_HCP65_WINDOW_FIRST + uiColour);
	}

	uiNear = (size)((uiRed ^ (uiGreen << 2) ^ (uiBlue >> 1) ^ (uiBlue << 4)) & (WIN_HCP65_NEAREST - 1));
	if ((mauiNearIndex[uiNear] != 0) && (mauiNearRed[uiNear] == uiRed) && (mauiNearGreen[uiNear] == uiGreen) && (mauiNearBlue[uiNear] == uiBlue))
	{
		return mauiNearIndex[uiNear];
	}

	uiNearest = 0;
	uiLeast = 0xFFFFFFFF;
	for (i = 0; i < muiNumColours; i++)
	{
		iDifference = (int16)mauiRed[i] - (int16)uiRed;
		uiDistance = (uint32)((int32)iDifference * iDifference);
		iDifference = (int16)mauiGreen[i] - (int16)uiGreen;
		uiDistance += (uint32)((int32)iDifference * iDifference);
		iDifference = (int16)mauiBlue[i] - (int16)uiBlue;
		uiDistance += (uint32)((int32)iDifference * iDifference);
		if (uiDistance < uiLeast)
		{
			uiLeast = uiDistance;
			uiNearest = (uint8)(WIN_HCP65_WINDOW_FIRST + i);
		}
	}
	if (uiNearest != 0)
	{
		mauiNearRed[uiNear] = uiRed;
		mauiNearGreen[uiNear] = uiGreen;
		mauiNearBlue[uiNear] = uiBlue;
		mauiNearIndex[uiNear] = uiNearest;
	}
	return uiNearest;
}


//////////////////////////////////////////////////////////////////////////
//
// The palette's next pair: the theme's colour uiTextColour on its colour
// uiBackgroundColour (EThemeColour's numbers), in the palette's order
// (HCP65VideoBoard.h's VIDEO_WINDOW_PAIRS).  After the colours.  False once
// it has them all, or for a colour the theme hasn't.
//
//////////////////////////////////////////////////////////////////////////
bool CWinHCP65Colours::AddPair(size uiTextColour, size uiBackgroundColour)
{
	if ((muiNumPairs == WIN_HCP65_WINDOW_PAIRS) || (uiTextColour >= muiNumColours) || (uiBackgroundColour >= muiNumColours))
	{
		return false;
	}
	//As Index gives them: the first of two colours that are the same.
	mauiPairText[muiNumPairs] = (uint8)(WIN_HCP65_WINDOW_FIRST + Find(mauiRed[uiTextColour], mauiGreen[uiTextColour], mauiBlue[uiTextColour]));
	mauiPairBackground[muiNumPairs] = (uint8)(WIN_HCP65_WINDOW_FIRST + Find(mauiRed[uiBackgroundColour], mauiGreen[uiBackgroundColour], mauiBlue[uiBackgroundColour]));
	muiNumPairs++;
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
size CWinHCP65Colours::NumPairs(void) const
{
	return muiNumPairs;
}


//////////////////////////////////////////////////////////////////////////
//
// The entry for a pixel uiCoverage of 255 covered by entry uiText over
// entry uiBackground: one of the pair's WIN_HCP65_WINDOW_LEVELS (the
// background, the colours between, the text) if the palette has the
// pair, else the text if it covers half the pixel or more and the
// background if it doesn't.
//
//////////////////////////////////////////////////////////////////////////
uint8 CWinHCP65Colours::Edge(uint8 uiText, uint8 uiBackground, uint8 uiCoverage) const
{
	size	i;
	size	uiLevel;

	if (uiText == uiBackground)
	{
		return uiText;
	}
	for (i = 0; i < muiNumPairs; i++)
	{
		if ((mauiPairText[i] == uiText) && (mauiPairBackground[i] == uiBackground))
		{
			uiLevel = ((size)uiCoverage * (WIN_HCP65_WINDOW_LEVELS - 1) + 127) / 255;
			if (uiLevel == 0)
			{
				return uiBackground;
			}
			if (uiLevel == WIN_HCP65_WINDOW_LEVELS - 1)
			{
				return uiText;
			}
			return (uint8)(WIN_HCP65_WINDOW_FIRST_EDGE + i * (WIN_HCP65_WINDOW_LEVELS - 2) + (uiLevel - 1));
		}
	}
	return (uiCoverage >= 128) ? uiText : uiBackground;
}


//////////////////////////////////////////////////////////////////////////
//
// The colour the window palette shows uiEntry as: 0 black, a theme's
// colour its own, an edge's the colour its level is between its pair's
// background and text, as the Video Board's driver makes it.  False, and
// black, for an entry the palette has no colour in.
//
//////////////////////////////////////////////////////////////////////////
bool CWinHCP65Colours::Colour(uint8 uiEntry, uint8* puiRed, uint8* puiGreen, uint8* puiBlue) const
{
	size	uiPair;
	size	uiLevel;
	uint8	uiText;
	uint8	uiBackground;

	*puiRed = 0;
	*puiGreen = 0;
	*puiBlue = 0;
	if (uiEntry == 0)
	{
		return true;
	}
	if (uiEntry < WIN_HCP65_WINDOW_FIRST_EDGE)
	{
		if ((size)(uiEntry - WIN_HCP65_WINDOW_FIRST) >= muiNumColours)
		{
			return false;
		}
		*puiRed = mauiRed[uiEntry - WIN_HCP65_WINDOW_FIRST];
		*puiGreen = mauiGreen[uiEntry - WIN_HCP65_WINDOW_FIRST];
		*puiBlue = mauiBlue[uiEntry - WIN_HCP65_WINDOW_FIRST];
		return true;
	}

	uiPair = (size)(uiEntry - WIN_HCP65_WINDOW_FIRST_EDGE) / (WIN_HCP65_WINDOW_LEVELS - 2);
	uiLevel = (size)(uiEntry - WIN_HCP65_WINDOW_FIRST_EDGE) % (WIN_HCP65_WINDOW_LEVELS - 2) + 1;
	if (uiPair >= muiNumPairs)
	{
		return false;
	}
	uiText = (uint8)(mauiPairText[uiPair] - WIN_HCP65_WINDOW_FIRST);
	uiBackground = (uint8)(mauiPairBackground[uiPair] - WIN_HCP65_WINDOW_FIRST);
	*puiRed = Between(mauiRed[uiText], mauiRed[uiBackground], uiLevel);
	*puiGreen = Between(mauiGreen[uiText], mauiGreen[uiBackground], uiLevel);
	*puiBlue = Between(mauiBlue[uiText], mauiBlue[uiBackground], uiLevel);
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// Level uiLevel of an edge, 1 to WIN_HCP65_WINDOW_LEVELS - 2, from the
// background to the text, rounded to the nearest.
//
//////////////////////////////////////////////////////////////////////////
uint8 CWinHCP65Colours::Between(uint8 uiText, uint8 uiBackground, size uiLevel)
{
	return (uint8)(((size)uiBackground * ((WIN_HCP65_WINDOW_LEVELS - 1) - uiLevel) + (size)uiText * uiLevel + (WIN_HCP65_WINDOW_LEVELS - 1) / 2) / (WIN_HCP65_WINDOW_LEVELS - 1));
}

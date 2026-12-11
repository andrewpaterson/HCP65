#ifndef __WIN_HCP65_COLOURS_H__
#define __WIN_HCP65_COLOURS_H__
#include "BaseLib/PrimitiveTypes.h"


#define WIN_HCP65_WINDOW_COLOURS	63		//The window palette's colours (HCP65VideoBoard.h's VIDEO_WINDOW_NUM_COLOURS).
#define WIN_HCP65_BUCKETS			64
#define WIN_HCP65_NO_COLOUR			0xFF


//Design page: Docs/hcp65/design/windows.md
//A colour's pixel on the Video Board (HCP65VideoBoard.h): the window palette's entry for one of a window theme's
//colours, exactly it, and a direct colour pixel, the nearest of its 28,672, for any other.  A pixel is a word: its low
//byte the index and its high the palette number, as the screen's two planes hold them.  The theme's colours are given
//in WindowLib's EThemeColour's order, which is the window palette's: colour n is palette 0's entry 1 + n.  Two of a
//theme's colours that are the same are the entry of the first.
class CWinHCP65Colours
{
protected:
	uint8	mauiRed[WIN_HCP65_WINDOW_COLOURS];
	uint8	mauiGreen[WIN_HCP65_WINDOW_COLOURS];
	uint8	mauiBlue[WIN_HCP65_WINDOW_COLOURS];
	uint8	mauiNext[WIN_HCP65_WINDOW_COLOURS];		//The next colour in its bucket, WIN_HCP65_NO_COLOUR at its end.
	uint8	mauiBuckets[WIN_HCP65_BUCKETS];			//The first colour of each bucket.
	uint8	mauiDirectBlue[256];					//A blue's part of a direct pixel's high byte.
	uint8	muiNumColours;

public:
	void	Init(void);
	void	Kill(void);

	bool	AddWindowColour(uint8 uiRed, uint8 uiGreen, uint8 uiBlue);
	size	NumWindowColours(void) const;

	uint16	Pixel(uint8 uiRed, uint8 uiGreen, uint8 uiBlue) const;
	void	Convert(const uint8* puiSource, size uiStride, size uiRed, size uiGreen, size uiBlue, uint8* puiIndices, uint8* puiNumbers, size uiCount) const;

protected:
	size	Bucket(uint8 uiRed, uint8 uiGreen, uint8 uiBlue) const;
};


#endif // __WIN_HCP65_COLOURS_H__


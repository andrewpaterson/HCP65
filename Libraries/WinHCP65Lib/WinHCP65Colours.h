#ifndef __WIN_HCP65_COLOURS_H__
#define __WIN_HCP65_COLOURS_H__
#include "BaseLib/PrimitiveTypes.h"


#define WIN_HCP65_WINDOW_COLOURS	63		//The window palette's colours (HCP65VideoBoard.h's VIDEO_WINDOW_NUM_COLOURS).
#define WIN_HCP65_BUCKETS			64
#define WIN_HCP65_NO_COLOUR			0xFF
#define WIN_HCP65_WINDOW_PAIRS		32		//VIDEO_WINDOW_NUM_PAIRS,
#define WIN_HCP65_WINDOW_LEVELS		8		//VIDEO_WINDOW_LEVELS
#define WIN_HCP65_WINDOW_FIRST_EDGE	64		//and VIDEO_WINDOW_FIRST_EDGE.
#define WIN_HCP65_NEAREST			64		//Colours that aren't the palette's whose nearest entry is remembered.
#define WIN_HCP65_COVERED			0xFF	//A pixel's coverage when all of it is its colour.


//Design page: Docs/hcp65/design/windows.md
//A colour on the Video Board (HCP65VideoBoard.h).  The window palette, palette 0, holds a window theme's colours in
//WindowLib's EThemeColour's order, colour n its entry 1 + n, and two of a theme's colours that are the same are the
//entry of the first.  Windows are drawn in its entries, a byte a pixel (Index): a theme's colour is its entry, exactly
//it, and any other colour the entry of the theme's colour nearest it.  Entry 0 is never a colour's: it is the pixel
//that isn't drawn.
//
//Text's edges are smooth where the palette has the pair: a text colour on a background, with the colours between the
//two (AddPair, in the palette's order).  Edge is the entry for so much of a pixel covered by the one over the other;
//a pair the palette hasn't is the text's or the background's, whichever is more of the pixel.
//
//Pixel is a colour as a word, its low byte the index and its high the palette number, as the screen's two planes hold
//them: the window palette's entry, or a direct colour pixel, the nearest of its 28,672, for a colour that isn't a
//theme's.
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
	uint8	mauiPairText[WIN_HCP65_WINDOW_PAIRS];	//Entries.
	uint8	mauiPairBackground[WIN_HCP65_WINDOW_PAIRS];
	uint8	muiNumPairs;
	uint8	mauiNearRed[WIN_HCP65_NEAREST];			//The colours last looked for that aren't the palette's,
	uint8	mauiNearGreen[WIN_HCP65_NEAREST];
	uint8	mauiNearBlue[WIN_HCP65_NEAREST];
	uint8	mauiNearIndex[WIN_HCP65_NEAREST];		//and the entry nearest each; 0 if there is none here.

public:
	void	Init(void);
	void	Kill(void);

	bool	AddWindowColour(uint8 uiRed, uint8 uiGreen, uint8 uiBlue);
	size	NumWindowColours(void) const;

	bool	AddPair(size uiTextColour, size uiBackgroundColour);
	size	NumPairs(void) const;
	uint16	Pixel(uint8 uiRed, uint8 uiGreen, uint8 uiBlue) const;
	uint8	Index(uint8 uiRed, uint8 uiGreen, uint8 uiBlue);
	uint8	Edge(uint8 uiText, uint8 uiBackground, uint8 uiCoverage) const;
	bool	Colour(uint8 uiEntry, uint8* puiRed, uint8* puiGreen, uint8* puiBlue) const;

protected:
	size	Bucket(uint8 uiRed, uint8 uiGreen, uint8 uiBlue) const;
	uint8	Find(uint8 uiRed, uint8 uiGreen, uint8 uiBlue) const;

	static uint8	Between(uint8 uiText, uint8 uiBackground, size uiLevel);
};


#endif // __WIN_HCP65_COLOURS_H__


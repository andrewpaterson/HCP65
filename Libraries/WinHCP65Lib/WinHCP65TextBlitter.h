#ifndef __WIN_HCP65_TEXT_BLITTER_H__
#define __WIN_HCP65_TEXT_BLITTER_H__
#include "SupportLib/BaseImageRowBlitter.h"


class CWinHCP65Canvas;
class CWinHCP65Colours;


//Design page: Docs/hcp65/design/windows.md
//SupportLib's cel blitters draw text into a canvas of palette entries through this (a CImageBlitterDestination's row
//blitter, for runs of translucent and of opaque pixels alike): each pixel's colour made the window palette's entry
//nearest it and its opacity a coverage, put on the canvas as the canvas puts a pixel (an edge of a pair, or the
//coverage kept).  The factory points it at the canvas being drawn (SetCanvas).  The cels are a byte of opacity and of
//each colour, red first.
class CWinHCP65TextBlitter : public CBaseImageRowBlitter
{
protected:
	CWinHCP65Canvas*	mpcCanvas;
	CWinHCP65Colours*	mpcColours;
	uint8				muiLastRed;		//The colour last made an entry,
	uint8				muiLastGreen;
	uint8				muiLastBlue;
	uint8				muiLastEntry;	//and its entry,
	bool				mbLast;			//if there is one.

public:
	void	Init(CWinHCP65Colours* pcColours);
	void	SetCanvas(CWinHCP65Canvas* pcCanvas);

	void	Copy(CImageBlitterContext* pcContext, void* pvSource, void* pvDest, size iDestX, size iDestY, size iSourceXLeft, size iSourceXRight, size iSourceY) override;
};


#endif // __WIN_HCP65_TEXT_BLITTER_H__

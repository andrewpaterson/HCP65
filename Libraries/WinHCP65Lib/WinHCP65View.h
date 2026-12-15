#ifndef __WIN_HCP65_VIEW_H__
#define __WIN_HCP65_VIEW_H__
#include "WindowLib/Canvas.h"


#define WIN_HCP65_VIEW_BAND_ROWS	4		//The rows of a view that are looked at, and drawn over it, together,
#define WIN_HCP65_VIEW_BANDS		60		//and how many of those are kept: the screen's rows.

//A band of the window's canvas over a view (CWinHCP65View's mauiBands).
#define WIN_HCP65_BAND_UNKNOWN		0		//Painted since it was looked at.
#define WIN_HCP65_BAND_EMPTY		1		//Entry 0 in every pixel: the frame is all that shows.
#define WIN_HCP65_BAND_DRAWN		2


class CWinHCP65WindowFactory;
class CWinHCP65Canvas;
class CDamageArea;


//Design page: Docs/hcp65/design/windows.md
//A component that shows a frame something else draws: a 3D view, a picture.  The frame is the program's own pixels,
//in a palette of its own or in direct colour (two planes, the indices then the palette numbers), which the kernal is
//given a handle to (SetFrame).  When the screen is drawn the frame is drawn first, by the boards, and the window's
//canvas over it with entry 0 not drawn (CWinHCP65WindowFactory::ShowWindow).  The view has no pixels of its own: it
//draws a hole of entry 0 in the window's canvas, so the frame shows through, and whatever the window draws over the
//view afterwards (the view's children, a menu) is over the frame.  Outside views the window's canvas is drawn with
//every entry.
//
//ShowFrame shows the frame again after the program has changed its pixels (a part of them, if it says which); nothing of the window is drawn again for
//it but what the boards copy: the window's canvas only where it has something over the view (GetDrawnRows), which is
//looked for again only where the window has been painted since (CanvasPainted).
class CWinHCP65View : public CCanvas
{
CONSTRUCTABLE(CWinHCP65View);
DESTRUCTABLE(CWinHCP65View);
protected:
	CWinHCP65WindowFactory*	mpcFactory;
	uint16					muiFrameWidth;
	uint16					muiFrameHeight;
	uint16					muiFrameImage;	//The kernal's handle to the frame,
	bool					mbFrameImage;	//if it has one.
	CInt32Rect				mcBandsArea;	//The view's area in the window that mauiBands is of,
	uint8					mauiBands[WIN_HCP65_VIEW_BANDS];	//and what the window's canvas has over it, from its top.

public:
	void	Init(Ptr<CWindow> pWindow, CWinHCP65WindowFactory* pcFactory, int32 iWidth, int32 iHeight);
	void	Class(void) override;
	void	Free(void) override;

	bool	Draw(void) override;

	bool	SetFrame(const void* pvPixels, uint16 uiWidth, uint16 uiHeight, bool bDirect, uint16 uiPalette);
	void	ClearFrame(void);
	void	ShowFrame(CInt32Rect* pcChanged = NULL);

	bool	GetFrameImage(uint16* puiImage, uint16* puiWidth, uint16* puiHeight) const;
	bool	GetWindowArea(CInt32Rect* pcDest) const;

	void	CanvasPainted(CDamageArea* pcDamage);
	bool	GetDrawnRows(CWinHCP65Canvas* pcCanvas, int32 iTop, int32 iBottom, int32* piTop, int32* piBottom);

protected:
	void	ForgetBands(CInt32Rect* pcArea);
	bool	IsDrawnOver(CWinHCP65Canvas* pcCanvas, int32 iRow);
};


#endif // __WIN_HCP65_VIEW_H__

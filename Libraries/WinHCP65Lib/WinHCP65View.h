#ifndef __WIN_HCP65_VIEW_H__
#define __WIN_HCP65_VIEW_H__
#include "WindowLib/Canvas.h"


class CWinHCP65WindowFactory;


//Design page: Docs/hcp65/design/windows.md
//A component that shows a frame something else draws: a 3D view, a picture.  The frame is the program's own pixels,
//in a palette of its own or in direct colour (two planes, the indices then the palette numbers), which the kernal is
//given a handle to (SetFrame).  When the screen is drawn the frame is drawn first, by the boards, and the window's
//canvas over it with entry 0 not drawn (CWinHCP65WindowFactory::ShowWindow).  The view has no pixels of its own: it
//draws a hole of entry 0 in the window's canvas, so the frame shows through, and whatever the window draws over the
//view afterwards (the view's children, a menu) is over the frame.  Outside views the window's canvas is drawn with
//every entry.
//
//ShowFrame shows the frame again after the program has changed its pixels; nothing of the window is drawn again for
//it but what the boards copy.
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

public:
	void	Init(Ptr<CWindow> pWindow, CWinHCP65WindowFactory* pcFactory, int32 iWidth, int32 iHeight);
	void	Class(void) override;
	void	Free(void) override;

	bool	Draw(void) override;

	bool	SetFrame(const void* pvPixels, uint16 uiWidth, uint16 uiHeight, bool bDirect, uint16 uiPalette);
	void	ClearFrame(void);
	void	ShowFrame(void);

	bool	GetFrameImage(uint16* puiImage, uint16* puiWidth, uint16* puiHeight) const;
	bool	GetWindowArea(CInt32Rect* pcDest) const;
};


#endif // __WIN_HCP65_VIEW_H__

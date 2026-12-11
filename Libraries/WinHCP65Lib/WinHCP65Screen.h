#ifndef __WIN_HCP65_SCREEN_H__
#define __WIN_HCP65_SCREEN_H__
#include "BaseLib/Mallocator.h"
#include "SupportLib/Int32Rect.h"


#define WIN_HCP65_SCREEN_WIDTH		320
#define WIN_HCP65_SCREEN_HEIGHT		240
#define WIN_HCP65_POINTER_WIDTH		8
#define WIN_HCP65_POINTER_HEIGHT	12
#define WIN_HCP65_IMAGE_OPAQUE		0		//AddImage's kinds, HCP65User.h's KERNAL_IMAGE_*: every pixel drawn,
#define WIN_HCP65_IMAGE_TRANSPARENT	1		//0 not drawn,
#define WIN_HCP65_IMAGE_DIRECT		2		//two planes, indices then palette numbers.
#define WIN_HCP65_WINDOW_PALETTE	0		//KERNAL_SCREEN_WINDOW_PALETTE,
#define WIN_HCP65_NO_PALETTE		0xFF	//KERNAL_SCREEN_NO_PALETTE.
#define WIN_HCP65_COPY_LEAST		512		//A copy of fewer bytes isn't worth a kernal call: the processor makes it.
#define WIN_HCP65_BLANK_TICKS		8		//The longest wait for a flip, in the kernal's ticks: two frames.


//Design page: Docs/hcp65/design/windows.md
//The HCP65's screen as WinHCP65Lib's windows use it: the kernal's 320 by 240 picture (HCP65User.h's screen calls).
//A window's canvas is an image of the window palette's entries, which the kernal is given a handle to (AddImage), as
//it is to a view's frame.  To
//show what changed, the part of the picture that did is drawn again into the frame that isn't shown, by the boards:
//Begin says which part (the frame before was drawn a flip ago, so what changed then is drawn again with what changed
//now), Fill and DrawImage draw it, the lowest window first, and End draws the pointer over it and flips.  No copy of
//the picture is kept and nothing is converted: the Video Board writes the window palette's number beside every pixel
//drawn.
//
//On anything but the W65C816 there is no kernal: nothing is shown.
class CWinHCP65Screen
{
protected:
	CMallocator*	mpcMallocator;
	uint8*			mpuiPointer;		//The pointer's picture, a transparent image in the window palette.
	uint16			muiWidth;
	uint16			muiHeight;
	uint16			muiPointerImage;	//The kernal's handle.
	bool			mbStarted;
	bool			mbPrevious;			//mcPrevious is an area.
	CInt32Rect		mcPrevious;			//What the last Show drew.
	uint32			muiShows;

public:
	void	Init(CMallocator* pcMallocator);
	void	Kill(void);

	bool	Start(uint8 uiPointerFill, uint8 uiPointerEdge);
	void	Stop(void);
	bool	IsStarted(void) const;

	int32	GetWidth(void) const;
	int32	GetHeight(void) const;
	uint32	NumShows(void) const;

	bool	AddImage(const void* pvPixels, uint16 uiWidth, uint16 uiHeight, uint16 uiKind, uint16 uiPalette, uint16* puiImage);
	void	RemoveImage(uint16 uiImage);
	bool	Begin(CInt32Rect* pcArea, int32 iPointerX, int32 iPointerY, CInt32Rect* pcDraw);
	void	Fill(CInt32Rect* pcArea, uint8 uiIndex);
	void	DrawImage(uint16 uiImage, int32 iX, int32 iY, CInt32Rect* pcClip);
	void	End(int32 iPointerX, int32 iPointerY);

	static void		Copy(void* pvDest, const void* pvSource, lsize uiLength);
	static uint32	Ticks(void);
	static void		Sleep(uint32 uiTicks);
};


#endif // __WIN_HCP65_SCREEN_H__


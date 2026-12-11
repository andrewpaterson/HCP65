#ifndef __WIN_HCP65_SCREEN_H__
#define __WIN_HCP65_SCREEN_H__
#include "BaseLib/Mallocator.h"
#include "SupportLib/Int32Rect.h"


#define WIN_HCP65_SCREEN_WIDTH		320
#define WIN_HCP65_SCREEN_HEIGHT		240
#define WIN_HCP65_POINTER_WIDTH		8
#define WIN_HCP65_POINTER_HEIGHT	12
#define WIN_HCP65_COPY_LEAST		512		//A copy of fewer bytes isn't worth a kernal call: the processor makes it.
#define WIN_HCP65_BLANK_TICKS		8		//The longest wait for a flip, in the kernal's ticks: two frames.


//Design page: Docs/hcp65/design/windows.md
//The HCP65's screen as WinHCP65Lib's windows use it: the kernal's 320 by 240 picture in direct colour
//(HCP65User.h's screen calls).  The windows' pixels are kept here as the Video Board's own two planes, each pixel's
//index then each pixel's palette number, which the kernal knows as one direct colour image: Show has the boards draw
//the part of it that changed into the frame that isn't shown, with the pointer over it, and flips.  The frame before
//was drawn a flip ago, so what changed then is drawn again with what changed now.
//
//On anything but the W65C816 there is no kernal: the planes are kept and nothing is shown.
class CWinHCP65Screen
{
protected:
	CMallocator*	mpcMallocator;
	uint8*			mpuiPlanes;			//Indices, then palette numbers.
	uint8*			mpuiPointer;		//The pointer's picture, a transparent image in the window palette.
	uint16			muiWidth;
	uint16			muiHeight;
	uint16			muiImage;			//The kernal's handles.
	uint16			muiPointerImage;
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
	uint8*	GetIndices(void);
	uint8*	GetNumbers(void);
	uint32	NumShows(void) const;

	void	Show(CInt32Rect* pcArea, int32 iPointerX, int32 iPointerY);

	static void		Copy(void* pvDest, const void* pvSource, lsize uiLength);
	static uint32	Ticks(void);
	static void		Sleep(uint32 uiTicks);
};


#endif // __WIN_HCP65_SCREEN_H__


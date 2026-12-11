#include <string.h>
#include "WinHCP65Screen.h"
#if defined(__W65C816__)
#include "HCP65User.h"
#endif


#define WIN_HCP65_COPY_MOST		0x4000		//A memcpy's most, whose length is a size.


//The pointer: an arrow, '#' its edge and 'o' its inside.
static const char*	gaszWinHCP65Pointer[WIN_HCP65_POINTER_HEIGHT] =
{
	"#       ",
	"##      ",
	"#o#     ",
	"#oo#    ",
	"#ooo#   ",
	"#oooo#  ",
	"#ooooo# ",
	"#oooooo#",
	"#ooo####",
	"#o#oo#  ",
	"## #oo# ",
	"    ##  ",
};


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Screen::Init(CMallocator* pcMallocator)
{
	mpcMallocator = pcMallocator;
	mpuiPlanes = NULL;
	mpuiPointer = NULL;
	muiWidth = 0;
	muiHeight = 0;
	muiImage = 0;
	muiPointerImage = 0;
	mbStarted = false;
	mbPrevious = false;
	mcPrevious.Init(0, 0, 0, 0);
	muiShows = 0;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Screen::Kill(void)
{
	Stop();
	mpcMallocator = NULL;
}


//////////////////////////////////////////////////////////////////////////
//
// Takes the picture: 320 by 240 in direct colour, black.  The pointer is
// drawn in the window palette's entries uiPointerFill and uiPointerEdge.
// False if the kernal won't give the picture (another program has it, or
// there is no Video Board) or there isn't the memory.
//
//////////////////////////////////////////////////////////////////////////
bool CWinHCP65Screen::Start(uint8 uiPointerFill, uint8 uiPointerEdge)
{
	lsize	uiPlane;
	lsize	uiDone;
	size	uiPart;
	size	x;
	size	y;
	char	c;

	if (mbStarted)
	{
		return true;
	}

	muiWidth = WIN_HCP65_SCREEN_WIDTH;
	muiHeight = WIN_HCP65_SCREEN_HEIGHT;
#if defined(__W65C816__)
	if (KernalScreenSetMode(KERNAL_SCREEN_320_240) != KERNAL_DEVICE_SUCCESS)
	{
		return false;
	}
	if ((KernalScreenGetSize(&muiWidth, &muiHeight) != KERNAL_DEVICE_SUCCESS) || (KernalScreenStartDirect() != KERNAL_DEVICE_SUCCESS))
	{
		KernalScreenSetText();
		return false;
	}
#endif

	uiPlane = (lsize)muiWidth * muiHeight;
	mpuiPlanes = (uint8*)mpcMallocator->Malloc(uiPlane * 2);
	mpuiPointer = (uint8*)mpcMallocator->Malloc(WIN_HCP65_POINTER_WIDTH * WIN_HCP65_POINTER_HEIGHT);
	if ((mpuiPlanes == NULL) || (mpuiPointer == NULL))
	{
		Stop();
		return false;
	}
	for (uiDone = 0; uiDone < uiPlane * 2; uiDone += uiPart)
	{
		uiPart = ((uiPlane * 2 - uiDone) > WIN_HCP65_COPY_MOST) ? WIN_HCP65_COPY_MOST : (size)(uiPlane * 2 - uiDone);
		memset(&mpuiPlanes[uiDone], 0, uiPart);
	}
	for (y = 0; y < WIN_HCP65_POINTER_HEIGHT; y++)
	{
		for (x = 0; x < WIN_HCP65_POINTER_WIDTH; x++)
		{
			c = gaszWinHCP65Pointer[y][x];
			mpuiPointer[y * WIN_HCP65_POINTER_WIDTH + x] = (c == '#') ? uiPointerEdge : ((c == 'o') ? uiPointerFill : 0);
		}
	}

#if defined(__W65C816__)
	if ((KernalScreenAddImage(mpuiPlanes, muiWidth, muiHeight, KERNAL_IMAGE_DIRECT, KERNAL_SCREEN_NO_PALETTE, &muiImage) != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenAddImage(mpuiPointer, WIN_HCP65_POINTER_WIDTH, WIN_HCP65_POINTER_HEIGHT, KERNAL_IMAGE_TRANSPARENT, KERNAL_SCREEN_WINDOW_PALETTE, &muiPointerImage) != KERNAL_DEVICE_SUCCESS))
	{
		Stop();
		return false;
	}
#endif
	mbStarted = true;
	mbPrevious = false;
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// Gives the picture back: the console's text is shown again.
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Screen::Stop(void)
{
#if defined(__W65C816__)
	if (muiWidth != 0)
	{
		//The picture's images, palettes and direct colour go back with it.
		KernalScreenSetText();
	}
#endif
	if (mpuiPlanes && mpcMallocator)
	{
		mpcMallocator->Free(mpuiPlanes);
	}
	if (mpuiPointer && mpcMallocator)
	{
		mpcMallocator->Free(mpuiPointer);
	}
	mpuiPlanes = NULL;
	mpuiPointer = NULL;
	muiWidth = 0;
	muiHeight = 0;
	muiImage = 0;
	muiPointerImage = 0;
	mbStarted = false;
	mbPrevious = false;
}


bool CWinHCP65Screen::IsStarted(void) const { return mbStarted; }
int32 CWinHCP65Screen::GetWidth(void) const { return muiWidth; }
int32 CWinHCP65Screen::GetHeight(void) const { return muiHeight; }
uint8* CWinHCP65Screen::GetIndices(void) { return mpuiPlanes; }
uint8* CWinHCP65Screen::GetNumbers(void) { return mpuiPlanes ? &mpuiPlanes[(lsize)muiWidth * muiHeight] : NULL; }
uint32 CWinHCP65Screen::NumShows(void) const { return muiShows; }


//////////////////////////////////////////////////////////////////////////
//
// Shows the planes with the pointer's top left at (iPointerX, iPointerY):
// pcArea of them has changed since the last Show (NULL: nothing has, only
// the pointer may have moved).  Waits for the flip, a frame at most.
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Screen::Show(CInt32Rect* pcArea, int32 iPointerX, int32 iPointerY)
{
	CInt32Rect	cPointer;
	CInt32Rect	cNow;
	CInt32Rect	cDraw;
	CInt32Rect	cScreen;

	if (!mbStarted)
	{
		return;
	}

	//The pointer is drawn over the frame, not in the planes, so where it is drawn is drawn again from them next time.
	cPointer.Init(iPointerX, iPointerY, iPointerX + WIN_HCP65_POINTER_WIDTH, iPointerY + WIN_HCP65_POINTER_HEIGHT);
	cNow.Init(&cPointer);
	if (pcArea)
	{
		cNow.GrowToContain(pcArea);
	}
	cDraw.Init(&cNow);
	if (mbPrevious)
	{
		cDraw.GrowToContain(&mcPrevious);
	}
	else
	{
		cDraw.Init(0, 0, muiWidth, muiHeight);
	}
	cScreen.Init(0, 0, muiWidth, muiHeight);
	cDraw.ClipTo(&cScreen);
	mcPrevious.Init(&cNow);
	mbPrevious = true;
	muiShows++;

#if defined(__W65C816__)
	SKernalBlit	sBlit;

	memset(&sBlit, 0, sizeof(SKernalBlit));
	sBlit.uiImage = muiImage;
	sBlit.uiFlags = KERNAL_BLIT_IMAGE | KERNAL_BLIT_CLIP;
	sBlit.iClipLeft = (int16)cDraw.GetLeft();
	sBlit.iClipTop = (int16)cDraw.GetTop();
	sBlit.iClipRight = (int16)cDraw.GetRight();
	sBlit.iClipBottom = (int16)cDraw.GetBottom();
	KernalScreenBlit(&sBlit);

	memset(&sBlit, 0, sizeof(SKernalBlit));
	sBlit.uiImage = muiPointerImage;
	sBlit.iX = (int16)iPointerX;
	sBlit.iY = (int16)iPointerY;
	sBlit.uiFlags = KERNAL_BLIT_IMAGE;
	KernalScreenBlit(&sBlit);

	KernalScreenFlip();
	KernalScreenWaitBlank(WIN_HCP65_BLANK_TICKS);
#endif
}


//////////////////////////////////////////////////////////////////////////
//
// uiLength bytes copied, by the boards when it is worth asking and they
// can (a program's low banks are out of their reach), else by the
// processor.  The two mustn't overlap.
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Screen::Copy(void* pvDest, const void* pvSource, lsize uiLength)
{
	lsize	uiDone;
	size	uiPart;

#if defined(__W65C816__)
	if ((uiLength >= WIN_HCP65_COPY_LEAST) && (KernalScreenCopyMemory(pvDest, pvSource, uiLength) == KERNAL_DEVICE_SUCCESS))
	{
		return;
	}
#endif
	for (uiDone = 0; uiDone < uiLength; uiDone += uiPart)
	{
		uiPart = ((uiLength - uiDone) > WIN_HCP65_COPY_MOST) ? WIN_HCP65_COPY_MOST : (size)(uiLength - uiDone);
		memcpy(&((uint8*)pvDest)[uiDone], &((const uint8*)pvSource)[uiDone], uiPart);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The kernal's timer's ticks, 256 a second.
//
//////////////////////////////////////////////////////////////////////////
uint32 CWinHCP65Screen::Ticks(void)
{
#if defined(__W65C816__)
	return KernalGetTicks();
#else
	return 0;
#endif
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Screen::Sleep(uint32 uiTicks)
{
#if defined(__W65C816__)
	KernalSleep(uiTicks);
#endif
}


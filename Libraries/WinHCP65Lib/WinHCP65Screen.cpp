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
	mpuiPointer = NULL;
	muiWidth = 0;
	muiHeight = 0;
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
// Takes the picture: 320 by 240, with direct colour started.  The pointer is
// drawn in the window palette's entries uiPointerFill and uiPointerEdge.
// False if the kernal won't give the picture (another program has it, or
// there is no Video Board) or there isn't the memory.
//
//////////////////////////////////////////////////////////////////////////
bool CWinHCP65Screen::Start(uint8 uiPointerFill, uint8 uiPointerEdge)
{
	size	x;
	size	y;
	char	c;
	uint16	uiWidth;
	uint16	uiHeight;

	if (mbStarted)
	{
		return true;
	}

#if defined(__W65C816__)
	if (KernalScreenSetMode(KERNAL_SCREEN_320_240) != KERNAL_DEVICE_SUCCESS)
	{
		return false;
	}
#endif
	//The picture is the program's from here, and Stop gives it back: a width that isn't 0 says so.
	uiWidth = WIN_HCP65_SCREEN_WIDTH;
	uiHeight = WIN_HCP65_SCREEN_HEIGHT;
	muiWidth = uiWidth;
	muiHeight = uiHeight;
#if defined(__W65C816__)
	if ((KernalScreenGetSize(&uiWidth, &uiHeight) != KERNAL_DEVICE_SUCCESS) || (KernalScreenStartDirect() != KERNAL_DEVICE_SUCCESS))
	{
		Stop();
		return false;
	}
	muiWidth = uiWidth;
	muiHeight = uiHeight;
#endif

	mpuiPointer = (uint8*)mpcMallocator->Malloc(WIN_HCP65_POINTER_WIDTH * WIN_HCP65_POINTER_HEIGHT);
	if (mpuiPointer == NULL)
	{
		Stop();
		return false;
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
	if (KernalScreenAddImage(mpuiPointer, WIN_HCP65_POINTER_WIDTH, WIN_HCP65_POINTER_HEIGHT, KERNAL_IMAGE_TRANSPARENT, KERNAL_SCREEN_WINDOW_PALETTE, &muiPointerImage) != KERNAL_DEVICE_SUCCESS)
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
	if (mpuiPointer && mpcMallocator)
	{
		mpcMallocator->Free(mpuiPointer);
	}
	mpuiPointer = NULL;
	muiWidth = 0;
	muiHeight = 0;
	muiPointerImage = 0;
	mbStarted = false;
	mbPrevious = false;
}


bool CWinHCP65Screen::IsStarted(void) const { return mbStarted; }
int32 CWinHCP65Screen::GetWidth(void) const { return muiWidth; }
int32 CWinHCP65Screen::GetHeight(void) const { return muiHeight; }
uint32 CWinHCP65Screen::NumShows(void) const { return muiShows; }


//////////////////////////////////////////////////////////////////////////
//
// Gives the kernal an image's pixels, uiWidth by uiHeight, of kind
// WIN_HCP65_IMAGE_* and drawn in palette uiPalette (WIN_HCP65_NO_PALETTE
// for a direct one, whose second plane is its palette numbers).  They must
// stay where they are until RemoveImage.  False if the kernal has no
// handle left.
//
//////////////////////////////////////////////////////////////////////////
bool CWinHCP65Screen::AddImage(const void* pvPixels, uint16 uiWidth, uint16 uiHeight, uint16 uiKind, uint16 uiPalette, uint16* puiImage)
{
#if defined(__W65C816__)
	if (!mbStarted)
	{
		return false;
	}
	return KernalScreenAddImage(pvPixels, uiWidth, uiHeight, uiKind, uiPalette, puiImage) == KERNAL_DEVICE_SUCCESS;
#else
	*puiImage = 0;
	return mbStarted;
#endif
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Screen::RemoveImage(uint16 uiImage)
{
#if defined(__W65C816__)
	void*	pvPixels;

	if (mbStarted)
	{
		KernalScreenRemoveImage(uiImage, &pvPixels);
	}
#endif
}


//////////////////////////////////////////////////////////////////////////
//
// Starts a show with the pointer's top left at (iPointerX, iPointerY):
// pcArea of the picture has changed since the last (NULL: nothing has,
// only the pointer may have moved).  pcDraw is what must be drawn again
// before End.  False if nothing can be shown.
//
//////////////////////////////////////////////////////////////////////////
bool CWinHCP65Screen::Begin(CInt32Rect* pcArea, int32 iPointerX, int32 iPointerY, CInt32Rect* pcDraw)
{
	CInt32Rect	cNow;
	CInt32Rect	cScreen;

	if (!mbStarted)
	{
		return false;
	}

	//The pointer is drawn over the frame, so where it is drawn is drawn again from the windows next time.
	cNow.Init(iPointerX, iPointerY, iPointerX + WIN_HCP65_POINTER_WIDTH, iPointerY + WIN_HCP65_POINTER_HEIGHT);
	if (pcArea)
	{
		cNow.GrowToContain(pcArea);
	}
	pcDraw->Init(&cNow);
	if (mbPrevious)
	{
		pcDraw->GrowToContain(&mcPrevious);
	}
	else
	{
		pcDraw->Init(0, 0, muiWidth, muiHeight);
	}
	cScreen.Init(0, 0, muiWidth, muiHeight);
	pcDraw->ClipTo(&cScreen);
	mcPrevious.Init(&cNow);
	mbPrevious = true;
	muiShows++;
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// pcArea of the frame being drawn made the window palette's entry
// uiIndex.
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Screen::Fill(CInt32Rect* pcArea, uint8 uiIndex)
{
#if defined(__W65C816__)
	KernalScreenSetPalette(KERNAL_SCREEN_WINDOW_PALETTE);
	KernalScreenFill((int16)pcArea->GetLeft(), (int16)pcArea->GetTop(), (uint16)pcArea->GetWidth(), (uint16)pcArea->GetHeight(), uiIndex, false);
#endif
}


//////////////////////////////////////////////////////////////////////////
//
// The part of an image (AddImage) that is in pcClip drawn into the frame
// being drawn, the image's top left at (iX, iY).
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Screen::DrawImage(uint16 uiImage, int32 iX, int32 iY, CInt32Rect* pcClip)
{
#if defined(__W65C816__)
	SKernalBlit	sBlit;

	memset(&sBlit, 0, sizeof(SKernalBlit));
	sBlit.uiImage = uiImage;
	sBlit.iX = (int16)iX;
	sBlit.iY = (int16)iY;
	sBlit.uiFlags = KERNAL_BLIT_IMAGE | KERNAL_BLIT_CLIP;
	sBlit.iClipLeft = (int16)pcClip->GetLeft();
	sBlit.iClipTop = (int16)pcClip->GetTop();
	sBlit.iClipRight = (int16)pcClip->GetRight();
	sBlit.iClipBottom = (int16)pcClip->GetBottom();
	KernalScreenBlit(&sBlit);
#endif
}


//////////////////////////////////////////////////////////////////////////
//
// Ends a show: the pointer is drawn over the frame and it is shown.
// Waits for the flip, a frame at most.
//
//////////////////////////////////////////////////////////////////////////
void CWinHCP65Screen::End(int32 iPointerX, int32 iPointerY)
{
#if defined(__W65C816__)
	SKernalBlit	sBlit;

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


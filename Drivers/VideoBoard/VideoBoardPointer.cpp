#include <string.h>
#include "KernalInterrupts.h"
#include "KernalProcess.h"
#include "WindowLib/ThemeColour.h"
#include "VideoBoard.h"


extern "C"
{
	uint8*	gpuiVideoPointerFrame;
	uint8*	gpuiVideoPointerUnder;
	uint8*	gpuiVideoPointerImage;
	uint16	guiVideoPointerRows;
	uint16	guiVideoPointerAcross;
	uint16	guiVideoPointerStride;
	uint16	guiVideoPointerPalette;
}


//The pointer drawn when a program has given no image: WinHCP65Lib's arrow, '#' its edge and 'o' its inside.
static const char*	gaszVideoPointerArrow[VIDEO_POINTER_ARROW_HEIGHT] =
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
// uiY x uiStride + uiX, by shifts and adds: the blank's handler is
// trusted, and has no multiply.
//
//////////////////////////////////////////////////////////////////////////
static uint32 VideoPointerOffset(uint16 uiX, uint16 uiY, uint16 uiStride)
{
	uint32	uiOffset;
	uint32	uiRows;

	uiOffset = uiX;
	uiRows = uiStride;
	while (uiY != 0)
	{
		if (uiY & 1)
		{
			uiOffset += uiRows;
		}
		uiRows <<= 1;
		uiY >>= 1;
	}
	return uiOffset;
}


//////////////////////////////////////////////////////////////////////////
//
// No pointer anywhere, hidden, the arrow its image.  Its image and what
// is kept from under it are in one bank of the kernal's main memory: the
// blank reaches them only while the bus is free, and MPU RAM is short.
// Without it there is no pointer.
//
//////////////////////////////////////////////////////////////////////////
void CKernalVideoBoard::InitPointer(void)
{
	mpuiPointerImage = (uint8*)KernalMainMalloc(VIDEO_POINTER_IMAGE_SIZE + 2 * VIDEO_POINTER_UNDER_SIZE, KERNAL_MAIN_ONE_BANK);
	mapuiPointerUnder[0] = mpuiPointerImage ? mpuiPointerImage + VIDEO_POINTER_IMAGE_SIZE : NULL;
	mapuiPointerUnder[1] = mpuiPointerImage ? mapuiPointerUnder[0] + VIDEO_POINTER_UNDER_SIZE : NULL;
	memset(&msPointerShown, 0, sizeof(SVideoPointerDrawn));
	memset(&msPointerDrawn, 0, sizeof(SVideoPointerDrawn));
	msPointerShown.uiUnder = 0;
	msPointerDrawn.uiUnder = 1;
	mpiPointerPlace = NULL;
	mbPointerOn = false;
	muiBlankFirst = 0;
	muiLines = 0;
	muiPointerLines = 0;
	muiPointerTook = 0;
	muiPointerMost = 0;
	SetPointerArrow();
}


//////////////////////////////////////////////////////////////////////////
//
// The image is the arrow, in the window palette (palette 0), its hot spot
// its tip.
//
//////////////////////////////////////////////////////////////////////////
void CKernalVideoBoard::SetPointerArrow(void)
{
	uint8*	puiRow;
	char	c;
	uint8	x;
	uint8	y;

	if (!mpuiPointerImage)
	{
		return;
	}
	memset(mpuiPointerImage, 0, VIDEO_POINTER_IMAGE_SIZE);
	puiRow = mpuiPointerImage;
	for (y = 0; y < VIDEO_POINTER_ARROW_HEIGHT; y++)
	{
		for (x = 0; x < VIDEO_POINTER_ARROW_WIDTH; x++)
		{
			c = gaszVideoPointerArrow[y][x];
			puiRow[x] = (c == '#') ? VIDEO_WINDOW_COLOUR(TC_Editor) : ((c == 'o') ? VIDEO_WINDOW_COLOUR(TC_BrightText) : 0);
		}
		puiRow += VIDEO_POINTER_MOST;
	}
	muiPointerWidth = VIDEO_POINTER_ARROW_WIDTH;
	muiPointerHeight = VIDEO_POINTER_ARROW_HEIGHT;
	muiPointerSpotX = 0;
	muiPointerSpotY = 0;
	muiPointerPalette = 0;
	mbPointerRedraw = true;
	PointerFits(muiPointerWidth, muiPointerHeight, &muiPointerLines);
}


//////////////////////////////////////////////////////////////////////////
//
// Whether a blank of the mode holds a move of a uiWidth by uiHeight
// image (its cycles, about, as VIDEO_POINTER_MOVE_CYCLES ... say), with
// VIDEO_POINTER_SPARE_LINES over.  *puiLines is the lines of the blank
// the move needs.  True without a mode, which SetMode asks again.
//
//////////////////////////////////////////////////////////////////////////
bool CKernalVideoBoard::PointerFits(uint16 uiWidth, uint16 uiHeight, uint16* puiLines)
{
	uint32	uiCycles;
	uint32	uiLine;

	if (muiMode >= VIDEO_NUM_MODES)
	{
		*puiLines = 0;
		return true;
	}
	uiCycles = VIDEO_POINTER_MOVE_CYCLES + (uint32)uiWidth * uiHeight * VIDEO_POINTER_PIXEL_CYCLES + (uint32)uiHeight * VIDEO_POINTER_ROW_CYCLES;
	uiLine = gauiVideoLineCycles[muiMode];
	*puiLines = (uint16)((uiCycles + uiLine - 1) / uiLine + VIDEO_POINTER_SPARE_LINES);
	return *puiLines < (uint16)(muiLines - muiBlankFirst);
}


//////////////////////////////////////////////////////////////////////////
//
// The image is the running process's psImage, copied, or the arrow for
// NULL.  KERNAL_DRIVER_BAD_ARGUMENT for one that isn't transparent, is
// direct colour or is too large (or a blank of the mode can't hold its
// move: PointerFits), or whose memory the process hasn't.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalVideoBoard::SetPointerImage(const SKernalImage* psImage)
{
	uint32	uiPixels;
	uint8*	puiRow;
	uint16	uiLines;
	uint16	y;

	PointerTakeOut();
	if (!mpuiPointerImage)
	{
		return KERNAL_DRIVER_FAILED;
	}
	if (!psImage)
	{
		SetPointerArrow();
		return KERNAL_DRIVER_SUCCESS;
	}
	if (!(psImage->uiFlags & KERNAL_IMAGE_TRANSPARENT) || (psImage->uiFlags & KERNAL_IMAGE_DIRECT) ||
		(psImage->uiWidth == 0) || (psImage->uiHeight == 0) || (psImage->uiWidth > VIDEO_POINTER_MOST) || (psImage->uiHeight > VIDEO_POINTER_MOST) ||
		!PointerFits(psImage->uiWidth, psImage->uiHeight, &uiLines))
	{
		return KERNAL_DRIVER_BAD_ARGUMENT;
	}

	memset(mpuiPointerImage, 0, VIDEO_POINTER_IMAGE_SIZE);
	puiRow = mpuiPointerImage;
	uiPixels = psImage->uiPixels;
	for (y = 0; y < psImage->uiHeight; y++)
	{
		if (!KernalCopyFromUser(puiRow, uiPixels, psImage->uiWidth))
		{
			SetPointerArrow();
			return KERNAL_DRIVER_BAD_ARGUMENT;
		}
		puiRow += VIDEO_POINTER_MOST;
		uiPixels += psImage->uiWidth;
	}
	muiPointerWidth = (uint8)psImage->uiWidth;
	muiPointerHeight = (uint8)psImage->uiHeight;
	muiPointerSpotX = 0;
	muiPointerSpotY = 0;
	muiPointerPalette = (psImage->uiPalette == KERNAL_SCREEN_NO_PALETTE) ? 0 : psImage->uiPalette;
	muiPointerLines = uiLines;
	mbPointerRedraw = true;
	return KERNAL_DRIVER_SUCCESS;
}


//////////////////////////////////////////////////////////////////////////
//
// The image's top left, from the place less the hot spot.  False when
// there is no pointer to draw: hidden, no place, or no picture.
//
//////////////////////////////////////////////////////////////////////////
bool CKernalVideoBoard::PointerPlace(int16* piLeft, int16* piTop)
{
	if (!mbPointerOn || !mpiPointerPlace || !mpuiPointerImage)
	{
		return false;
	}
	*piLeft = (int16)(mpiPointerPlace[0] - muiPointerSpotX);
	*piTop = (int16)(mpiPointerPlace[1] - muiPointerSpotY);
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// The line the board is drawing, its counter's high byte read again
// until it is the same on both sides of the low.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalVideoBoard::PointerLine(void)
{
	uint8	uiHigh;
	uint8	uiLow;

	do
	{
		uiHigh = (uint8)(mpuiRegisters[VIDEO_VERTICAL + 1] & 0x0F);
		uiLow = mpuiRegisters[VIDEO_VERTICAL];
	}
	while ((uint8)(mpuiRegisters[VIDEO_VERTICAL + 1] & 0x0F) != uiHigh);
	return (uint16)(((uint16)uiHigh << 8) | uiLow);
}


//////////////////////////////////////////////////////////////////////////
//
// Whether the board is in the vertical blank with the lines a move needs
// still to come before the first line shown.  *puiLine is the line.
//
//////////////////////////////////////////////////////////////////////////
bool CKernalVideoBoard::PointerHasBlank(uint16* puiLine)
{
	uint16	uiLine;

	uiLine = PointerLine();
	*puiLine = uiLine;
	return (uiLine >= muiBlankFirst) && (uiLine < muiLines) && ((uint16)(muiLines - uiLine) > muiPointerLines);
}


//////////////////////////////////////////////////////////////////////////
//
// The same for the lines the row table takes to write.
//
//////////////////////////////////////////////////////////////////////////
bool CKernalVideoBoard::HasScrollBlank(void)
{
	uint16	uiLine;

	uiLine = PointerLine();
	return (uiLine >= muiBlankFirst) && (uiLine < muiLines) && ((uint16)(muiLines - uiLine) > muiScrollLines);
}


//////////////////////////////////////////////////////////////////////////
//
// The pointer drawn with its image's top left at (iLeft, iTop) in the
// frame the processor has, what is under it kept in psDrawn's buffer
// first.  What is outside the picture isn't drawn.  Palette Write must
// be off.
//
////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
//
// The pointer drawn with its image's top left at (iLeft, iTop) in the
// frame the processor has, what is under it kept in psDrawn's buffer
// first (VideoPointerPut).  What is outside the picture isn't drawn.
// Palette Write must be off.
//
//////////////////////////////////////////////////////////////////////////
void CKernalVideoBoard::PointerPut(SVideoPointerDrawn* psDrawn, int16 iLeft, int16 iTop)
{
	int16	iRight;
	int16	iBottom;
	int16	iX;
	int16	iY;

	psDrawn->iLeft = iLeft;
	psDrawn->iTop = iTop;
	psDrawn->uiStride = muiWidth;
	psDrawn->bIn = true;
	iX = (iLeft < 0) ? 0 : iLeft;
	iY = (iTop < 0) ? 0 : iTop;
	iRight = (int16)(iLeft + muiPointerWidth);
	iBottom = (int16)(iTop + muiPointerHeight);
	if (iRight > (int16)muiWidth)
	{
		iRight = (int16)muiWidth;
	}
	if (iBottom > (int16)muiHeight)
	{
		iBottom = (int16)muiHeight;
	}
	if ((iX >= iRight) || (iY >= iBottom))
	{
		psDrawn->uiWidth = 0;
		psDrawn->uiHeight = 0;
		return;
	}
	psDrawn->uiWidth = (uint8)(iRight - iX);
	psDrawn->uiHeight = (uint8)(iBottom - iY);
	psDrawn->uiFirst = VideoPointerOffset((uint16)iX, (uint16)iY, muiWidth);

	gpuiVideoPointerFrame = (uint8*)(muiWindow + psDrawn->uiFirst);
	gpuiVideoPointerUnder = mapuiPointerUnder[psDrawn->uiUnder];
	gpuiVideoPointerImage = &mpuiPointerImage[((uint16)(iY - iTop) << VIDEO_POINTER_STRIDE_SHIFT) + (uint16)(iX - iLeft)];
	guiVideoPointerRows = psDrawn->uiHeight;
	guiVideoPointerAcross = psDrawn->uiWidth;
	guiVideoPointerStride = muiWidth;
	guiVideoPointerPalette = muiPointerPalette;
	VideoPointerPut();
}


//////////////////////////////////////////////////////////////////////////
//
// What was under the pointer psDrawn says is in the frame the processor
// has put back, if it is there (VideoPointerRestore).  Palette Write must
// be off.
//
//////////////////////////////////////////////////////////////////////////
void CKernalVideoBoard::PointerRestore(SVideoPointerDrawn* psDrawn)
{
	if (!psDrawn->bIn)
	{
		return;
	}
	psDrawn->bIn = false;
	gpuiVideoPointerFrame = (uint8*)(muiWindow + psDrawn->uiFirst);
	gpuiVideoPointerUnder = mapuiPointerUnder[psDrawn->uiUnder];
	guiVideoPointerRows = psDrawn->uiHeight;
	guiVideoPointerAcross = psDrawn->uiWidth;
	guiVideoPointerStride = psDrawn->uiStride;
	VideoPointerRestore();
}


////////////////////
void CKernalVideoBoard::PointerBlank(bool bFlipped)
{
	SVideoPointerDrawn	sSwap;
	uint16				uiStart;
	uint16				uiEnd;
	int16				iLeft;
	int16				iTop;
	uint8				uiFlags;
	bool				bShow;

	if (bFlipped)
	{
		sSwap = msPointerShown;
		msPointerShown = msPointerDrawn;
		msPointerDrawn = sSwap;
	}
	if ((muiMode == 0xFF) || mbText || !muiWindow || gbKernalMainBusBusy)
	{
		return;
	}

	uiFlags = guiVideoFlags;
	bShow = PointerPlace(&iLeft, &iTop);
	if ((bShow && (!msPointerShown.bIn || mbPointerRedraw || (iLeft != msPointerShown.iLeft) || (iTop != msPointerShown.iTop))) || (!bShow && msPointerShown.bIn))
	{
		if (PointerHasBlank(&uiStart))
		{
			WriteFlags((uint8)((uiFlags ^ VIDEO_FLAG_MEMORY_FRAME) & ~VIDEO_FLAG_PALETTE_WRITE));
			PointerRestore(&msPointerShown);
			if (bShow)
			{
				PointerPut(&msPointerShown, iLeft, iTop);
				mbPointerRedraw = false;
			}
			WriteFlags(uiFlags);
			uiEnd = PointerLine();
			muiPointerTook = (uint16)(uiEnd - uiStart);
			if (muiPointerTook > muiPointerMost)
			{
				muiPointerMost = muiPointerTook;
			}
		}
	}

	if (msPointerDrawn.bIn)
	{
		WriteFlags((uint8)(uiFlags & ~VIDEO_FLAG_PALETTE_WRITE));
		PointerRestore(&msPointerDrawn);
		WriteFlags(uiFlags);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// A flip is asked for: the pointer drawn in the frame the processor has,
// which the flip will show, where it is now.
//
//////////////////////////////////////////////////////////////////////////
void CKernalVideoBoard::PointerFlip(void)
{
	int16	iLeft;
	int16	iTop;
	uint8	uiFlags;

	if ((muiMode == 0xFF) || mbText || !muiWindow)
	{
		return;
	}
	uiFlags = guiVideoFlags;
	WriteFlags((uint8)(uiFlags & ~VIDEO_FLAG_PALETTE_WRITE));
	PointerRestore(&msPointerDrawn);
	if (PointerPlace(&iLeft, &iTop))
	{
		PointerPut(&msPointerDrawn, iLeft, iTop);
	}
	WriteFlags(uiFlags);
}


//////////////////////////////////////////////////////////////////////////
//
// The pointer taken out of the frame the processor has, before the frame
// is read or drawn in: a program never finds it there.
//
//////////////////////////////////////////////////////////////////////////
void CKernalVideoBoard::PointerTakeOut(void)
{
	uint8	uiFlags;

	if (!msPointerDrawn.bIn || !muiWindow)
	{
		return;
	}
	uiFlags = guiVideoFlags;
	WriteFlags((uint8)(uiFlags & ~VIDEO_FLAG_PALETTE_WRITE));
	PointerRestore(&msPointerDrawn);
	WriteFlags(uiFlags);
}


//////////////////////////////////////////////////////////////////////////
//
// The picture is off (Off): the pointer taken out of both frames, the one
// that was shown too, which isn't seen now.
//
//////////////////////////////////////////////////////////////////////////
void CKernalVideoBoard::PointerForget(void)
{
	uint8	uiFlags;

	if (muiWindow && (msPointerShown.bIn || msPointerDrawn.bIn))
	{
		uiFlags = guiVideoFlags;
		WriteFlags((uint8)(uiFlags & ~VIDEO_FLAG_PALETTE_WRITE));
		PointerRestore(&msPointerDrawn);
		WriteFlags((uint8)((uiFlags ^ VIDEO_FLAG_MEMORY_FRAME) & ~VIDEO_FLAG_PALETTE_WRITE));
		PointerRestore(&msPointerShown);
		WriteFlags(uiFlags);
	}
	msPointerShown.bIn = false;
	msPointerDrawn.bIn = false;
}

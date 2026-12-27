#include <string.h>
#include "KernalInterrupts.h"
#include "KernalProcess.h"
#include "WindowLib/ThemeColour.h"
#include "VideoBoard.h"


//The modes' timings (VESA): 640x480, 800x600 and 1024x768, all at 60Hz; and 320x240, which is 640x480's with each
//pixel and row shown twice.
static const SVideoMode	gasVideoModes[VIDEO_NUM_MODES] =
{
	{ VIDEO_CLOCK_ENABLE | 2, VIDEO_FLAG_VSYNC_NEGATIVE | VIDEO_FLAG_HSYNC_NEGATIVE, 1, { 80, 82, 94, 100 }, { 480, 490, 492, 525 } },
	{ VIDEO_CLOCK_ENABLE | 5, 0, 1, { 100, 105, 121, 132 }, { 600, 601, 605, 628 } },
	{ VIDEO_CLOCK_ENABLE | 6, VIDEO_FLAG_VSYNC_NEGATIVE | VIDEO_FLAG_HSYNC_NEGATIVE, 1, { 128, 131, 148, 168 }, { 768, 771, 777, 806 } },
	{ VIDEO_CLOCK_ENABLE | 2, VIDEO_FLAG_VSYNC_NEGATIVE | VIDEO_FLAG_HSYNC_NEGATIVE, 2, { 80, 82, 94, 100 }, { 480, 490, 492, 525 } },
};

//Clock Select's pixel clocks (its low three bits), in Hz: the board's four oscillators and each halved.
static const uint32		gauiVideoPixelClocks[8] = { 12587500, 20000000, 25175000, 32500000, 37125000, 40000000, 65000000, 74250000 };

//The MPU's cycles in a line of each mode, from the clock the kernal measured (Init): a line's pixel clocks (the last
//horizontal count, by 8) at the mode's clock, rounded up.  For the pointer's moves in the blank (VideoBoardPointer.cpp's
//PointerFits).
uint32	gauiVideoLineCycles[VIDEO_NUM_MODES];


//////////////////////////////////////////////////////////////////////////
//
// Enabled with its interrupt on and Palette Write on (palette 0), but no
// mode: the clock stopped and the output off.  The interrupt is trusted.
//
//////////////////////////////////////////////////////////////////////////
//noinspection MemberNotInitialised: the text's are set as it starts, and mbText says whether it has.
uint16 CKernalVideoBoard::Init(SKernalDevice* psDevice, uint16 uiSlot)
{
	uint16	uiResult;
	uint64	uiPixels;
	uint32	uiPixelClock;
	int		i;

	uiResult = CKernalDriver::Init(psDevice, uiSlot);
	for (i = 0; i < VIDEO_NUM_MODES; i++)
	{
		uiPixelClock = gauiVideoPixelClocks[gasVideoModes[i].uiClockSelect & 0x07];
		uiPixels = 8 * (uint64)gasVideoModes[i].auiHorizontal[3];
		gauiVideoLineCycles[i] = (uint32)((uiPixels * guiKernalClockRate + uiPixelClock - 1) / uiPixelClock);
	}
	mbSeparateUnits = false;
	muiMode = 0xFF;
	muiFontSize = 0;
	mpuiOffsetsBoard = NULL;
	muiOffsetsSource = 0;
	muiOffsetsDrawn = 0;
	muiOffsetsFirst = 0;
	muiOffsetsCount = 0;
	mbOffsetsMirror = false;
	gpuiVideoFont = (uint8*)KernalMainMalloc(VIDEO_FONT_SIZE, KERNAL_MAIN_ONE_BANK);
	gpuiVideoClear = (uint8*)KernalMainMalloc(VIDEO_CLEAR_SIZE, KERNAL_MAIN_ONE_BANK);
	if (gpuiVideoClear)
	{
		memset(gpuiVideoClear, 0, VIDEO_CLEAR_SIZE);
	}
	gpuiVideoFill = (uint8*)KernalMainMalloc(VIDEO_FIXED_COUNT, KERNAL_MAIN_ONE_BANK);
	gpuiVideoOffsets = (uint8*)KernalMainMalloc(KERNAL_SHARE_OFFSETS_MOST * 2, KERNAL_MAIN_ONE_BANK);
	muiWidth = 0;
	muiHeight = 0;
	mbFlip = false;
	muiVBlanks = 0;
	mbText = false;
	mbDirect = false;
	FreePalettes();
	guiVideoColumns = 0;
	guiVideoRows = 0;
	muiWindow = ((psDevice->uiWindow != KERNAL_NO_WINDOW) && (psDevice->uiWindow != 0)) ? (uint32)psDevice->uiWindow * VIDEO_WINDOW_SIZE : 0;
	InitPointer();

	Off();
	mpuiRegisters[VIDEO_PALETTE_BYTE] = 0;
	SetInterrupt(&mpuiRegisters[VIDEO_FLAGS], true);
	WriteFlags(VIDEO_FLAG_ENABLE | VIDEO_FLAG_INTERRUPT | VIDEO_FLAG_PALETTE_WRITE);
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CKernalVideoBoard::Kill(void)
{
	Off();
	WriteFlags(0);
	KernalMainFree(gpuiVideoFont);
	gpuiVideoFont = NULL;
	KernalMainFree(gpuiVideoClear);
	gpuiVideoClear = NULL;
	KernalMainFree(gpuiVideoFill);
	gpuiVideoFill = NULL;
	KernalMainFree(gpuiVideoOffsets);
	gpuiVideoOffsets = NULL;
	KernalMainFree(mpuiPointerImage);
	mpuiPointerImage = NULL;
	CKernalDriver::Kill();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalVideoBoard::NumUnits(void) const
{
	return VIDEO_BOARD_FONT + 1;
}


//////////////////////////////////////////////////////////////////////////
//
// Vertical blank: cleared, counted, a flip made and the pointer moved.
// Trusted: only the board and the driver's own memory, but for the
// pointer's frames while the bus is free (PointerBlank).
//
//////////////////////////////////////////////////////////////////////////
void CKernalVideoBoard::Interrupt(void)
{
	bool	bFlipped;

	mpuiRegisters[VIDEO_CLEAR_INTERRUPT] = 0;
	muiVBlanks++;
	bFlipped = mbFlip;
	if (mbFlip && mbText && (muiShownTop != muiTop) && !HasScrollBlank())
	{
		bFlipped = false;	//The interrupt is late: the scroll is shown at a blank there is time for it in.
		mbLateFlip = true;
	}
	if (bFlipped)
	{
		mbFlip = false;
		mbLateFlip = false;
		WriteFlags((uint8)(guiVideoFlags ^ VIDEO_FLAG_MEMORY_FRAME));
	}
	TextBlank(bFlipped);
	PointerBlank(bFlipped);
}


//////////////////////////////////////////////////////////////////////////
//
// uiLength bytes of the unit from uiOffset to the running process's
// memory at uiUserAddress.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalVideoBoard::Read(uint16 uiUnit, uint32 uiOffset, uint32 uiUserAddress, uint32 uiLength, uint32* puiDone)
{
	uint8*	puiMemory;

	PointerTakeOut();
	puiMemory = UnitMemory(uiUnit, uiOffset, uiLength);
	if (!puiMemory || !KernalCopyToUser(uiUserAddress, puiMemory, uiLength))
	{
		return KERNAL_DRIVER_BAD_ARGUMENT;
	}
	*puiDone += uiLength;
	return KERNAL_DRIVER_SUCCESS;
}


//////////////////////////////////////////////////////////////////////////
//
// uiLength bytes from the running process's memory at uiUserAddress to
// the unit from uiOffset.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalVideoBoard::Write(uint16 uiUnit, uint32 uiOffset, uint32 uiUserAddress, uint32 uiLength, uint32* puiDone)
{
	uint8*	puiMemory;

	if (uiUnit == VIDEO_BOARD_TEXT)
	{
		return WriteText(uiOffset, uiUserAddress, uiLength, puiDone);
	}
	if (uiUnit == VIDEO_BOARD_FONT)
	{
		//The font is what was written from offset 0 on.  It can't change under text that is being drawn with it.
		if (mbText || !gpuiVideoFont || (uiOffset > VIDEO_FONT_SIZE) || (uiLength > VIDEO_FONT_SIZE - uiOffset) || !KernalCopyFromUser(&gpuiVideoFont[uiOffset], uiUserAddress, uiLength))
		{
			return KERNAL_DRIVER_BAD_ARGUMENT;
		}
		if ((uiOffset == 0) || (uiOffset + uiLength > muiFontSize))
		{
			muiFontSize = (uint16)(uiOffset + uiLength);
		}
		*puiDone += uiLength;
		return KERNAL_DRIVER_SUCCESS;
	}

	PointerTakeOut();
	puiMemory = UnitMemory(uiUnit, uiOffset, uiLength);
	if (!puiMemory || !KernalCopyFromUser(puiMemory, uiUserAddress, uiLength))
	{
		return KERNAL_DRIVER_BAD_ARGUMENT;
	}
	*puiDone += uiLength;
	return KERNAL_DRIVER_SUCCESS;
}


//////////////////////////////////////////////////////////////////////////
//
// Where uiLength bytes of the unit from uiOffset are: in the main memory
// window, or the device RAM.  NULL if they aren't all in the unit.
//
//////////////////////////////////////////////////////////////////////////
uint8* CKernalVideoBoard::UnitMemory(uint16 uiUnit, uint32 uiOffset, uint32 uiLength)
{
	uint32	uiSize;
	uint32	uiAddress;

	switch (uiUnit)
	{
	case VIDEO_BOARD_PIXELS:
		uiSize = VIDEO_BOARD_FRAME_SIZE;
		uiAddress = muiWindow;
		break;

	case VIDEO_BOARD_PALETTE_NUMBERS:
		uiSize = VIDEO_BOARD_FRAME_SIZE;
		uiAddress = muiWindow ? muiWindow + VIDEO_BOARD_FRAME_SIZE : 0;
		break;

	case VIDEO_BOARD_PALETTES:
		uiSize = VIDEO_BOARD_PALETTES_SIZE;
		uiAddress = mpsDevice->uiAddress + VIDEO_PALETTES;
		break;

	case VIDEO_BOARD_TEXT:
	case VIDEO_BOARD_FONT:
		return NULL;

	default:
		uiSize = VIDEO_BOARD_ROWS_SIZE;
		uiAddress = mpsDevice->uiAddress + VIDEO_ROW_TABLE;
		break;
	}
	if ((uiAddress == 0) || (uiOffset >= uiSize) || (uiLength > uiSize - uiOffset))
	{
		return NULL;
	}
	return (uint8*)(uiAddress + uiOffset);
}


//////////////////////////////////////////////////////////////////////////
//
// HCP65VideoBoard.h's VIDEO_BOARD_* codes.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalVideoBoard::Control(uint16 uiUnit, uint16 uiCode, uint32 uiValue, uint32* puiResult)
{
	switch (uiCode)
	{
	case VIDEO_BOARD_SET_MODE:
		if (uiValue >= VIDEO_NUM_MODES)
		{
			return KERNAL_DRIVER_BAD_ARGUMENT;
		}
		Off();					//The palettes are written while nothing is shown.
		LoadWindowPalette();
		SetMode((uint8)uiValue);
		return KERNAL_DRIVER_SUCCESS;

	case VIDEO_BOARD_GET_WIDTH:
		*puiResult = muiWidth;
		return KERNAL_DRIVER_SUCCESS;

	case VIDEO_BOARD_GET_HEIGHT:
		*puiResult = muiHeight;
		return KERNAL_DRIVER_SUCCESS;

	case VIDEO_BOARD_SET_PALETTE:
		if (uiValue == VIDEO_PALETTE_NONE)
		{
			WriteFlags((uint8)(guiVideoFlags & ~VIDEO_FLAG_PALETTE_WRITE));
			return KERNAL_DRIVER_SUCCESS;
		}
		if (uiValue >= VIDEO_BOARD_NUM_PALETTES)
		{
			return KERNAL_DRIVER_BAD_ARGUMENT;
		}
		mpuiRegisters[VIDEO_PALETTE_BYTE] = (uint8)uiValue;
		WriteFlags((uint8)(guiVideoFlags | VIDEO_FLAG_PALETTE_WRITE));
		return KERNAL_DRIVER_SUCCESS;

	case VIDEO_BOARD_FLIP:
		PointerFlip();
		mbFlip = true;
		return KERNAL_DRIVER_SUCCESS;

	case VIDEO_BOARD_GET_SHOWN:
		*puiResult = (guiVideoFlags & VIDEO_FLAG_MEMORY_FRAME) ? 0 : 1;
		return KERNAL_DRIVER_SUCCESS;

	case VIDEO_BOARD_GET_VBLANKS:
		*puiResult = muiVBlanks;
		return KERNAL_DRIVER_SUCCESS;

	case VIDEO_BOARD_OFF:
		Off();
		mbDirect = false;
		FreePalettes();
		return KERNAL_DRIVER_SUCCESS;

	case VIDEO_BOARD_SET_TEXT_MODE:
		if (uiValue >= VIDEO_NUM_TEXT_MODES)
		{
			return KERNAL_DRIVER_BAD_ARGUMENT;
		}
		return SetTextMode((uint8)uiValue) ? KERNAL_DRIVER_SUCCESS : KERNAL_DRIVER_FAILED;

	case VIDEO_BOARD_GET_COLUMNS:
		*puiResult = mbText ? guiVideoColumns : 0;
		return KERNAL_DRIVER_SUCCESS;

	case VIDEO_BOARD_GET_ROWS:
		*puiResult = mbText ? guiVideoRows : 0;
		return KERNAL_DRIVER_SUCCESS;

	case VIDEO_BOARD_SET_TEXT_COLOUR:
		if (!mbText || (uiValue >= VIDEO_TEXT_CURSOR_PALETTE))
		{
			return KERNAL_DRIVER_BAD_ARGUMENT;
		}
		guiVideoTextColour = (uint8)uiValue;
		return KERNAL_DRIVER_SUCCESS;

	case VIDEO_BOARD_SCROLL_TEXT:
		return ScrollText(uiValue);

	case VIDEO_BOARD_CLEAR_TEXT:
		return ClearText();

	case VIDEO_BOARD_SET_CURSOR:
		if (!mbText || ((uiValue != VIDEO_CURSOR_NONE) && (uiValue >= (uint32)guiVideoRows * guiVideoColumns)))
		{
			return KERNAL_DRIVER_BAD_ARGUMENT;
		}
		SetCursorCell((uiValue == VIDEO_CURSOR_NONE) ? VIDEO_CURSOR_NONE : PhysicalCell((uint16)uiValue));
		return KERNAL_DRIVER_SUCCESS;

	case VIDEO_BOARD_SET_DIRECT:
		return SetDirect((uint8)uiValue);

	case VIDEO_BOARD_REQUEST_PALETTE:
		return RequestPalette((uint8)(uiValue >> 8), puiResult);

	case VIDEO_BOARD_RELEASE_PALETTE:
		if (((uint8)uiValue >= VIDEO_BOARD_NUM_PALETTES) || (uiValue <= 0xFF) || (mauiHolders[(uint8)uiValue] != (uint8)(uiValue >> 8)))
		{
			return KERNAL_DRIVER_BAD_HANDLE;
		}
		mauiHolders[(uint8)uiValue] = VIDEO_PALETTE_FREE;
		return KERNAL_DRIVER_SUCCESS;

	case VIDEO_BOARD_GET_PALETTE_HOLDER:
		if (uiValue >= VIDEO_BOARD_NUM_PALETTES)
		{
			return KERNAL_DRIVER_BAD_ARGUMENT;
		}
		*puiResult = mauiHolders[uiValue];
		return KERNAL_DRIVER_SUCCESS;

	case VIDEO_BOARD_GET_DIRECT:
		*puiResult = mbDirect ? 1 : 0;
		return KERNAL_DRIVER_SUCCESS;

	case VIDEO_BOARD_SET_POINTER_PLACE:
		mpiPointerPlace = (volatile int16*)uiValue;
		return KERNAL_DRIVER_SUCCESS;

	case VIDEO_BOARD_SET_POINTER_IMAGE:
		return SetPointerImage((const SKernalImage*)uiValue);

	case VIDEO_BOARD_SET_POINTER_SPOT:
		if (((uint8)uiValue >= muiPointerWidth) || ((uint8)(uiValue >> 8) >= muiPointerHeight) || (uiValue > 0xFFFF))
		{
			return KERNAL_DRIVER_BAD_ARGUMENT;
		}
		PointerTakeOut();
		muiPointerSpotX = (uint8)uiValue;
		muiPointerSpotY = (uint8)(uiValue >> 8);
		mbPointerRedraw = true;
		return KERNAL_DRIVER_SUCCESS;

	case VIDEO_BOARD_SHOW_POINTER:
		if (uiValue > 1)
		{
			return KERNAL_DRIVER_BAD_ARGUMENT;
		}
		mbPointerOn = uiValue == 1;
		if (!mbPointerOn)
		{
			PointerTakeOut();
		}
		return KERNAL_DRIVER_SUCCESS;

	case VIDEO_BOARD_GET_POINTER_LINES:
		*puiResult = muiPointerTook | ((uint32)muiPointerMost << 16);
		return KERNAL_DRIVER_SUCCESS;

	default:
		return KERNAL_DRIVER_NOT_SUPPORTED;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Sleeps up to uiTicks for the next vertical blank.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalVideoBoard::Wait(uint16 uiUnit, uint32 uiValue, uint16 uiTicks)
{
	if (uiValue != VIDEO_WAIT_VBLANK)
	{
		return KERNAL_DRIVER_BAD_ARGUMENT;
	}
	return WaitFor(uiUnit, muiVBlanks, uiTicks);
}


//////////////////////////////////////////////////////////////////////////
//
// uiValue is the vertical blanks counted when the wait started.
//
//////////////////////////////////////////////////////////////////////////
bool CKernalVideoBoard::IsWaitOver(uint16 uiUnit, uint32 uiValue)
{
	return muiVBlanks != uiValue;
}


//////////////////////////////////////////////////////////////////////////
//
// The output off and the clock stopped while the timing changes; a row
// after another in the row table, the pattern a pixel a clock and the
// sync polarities; then the clock and the output on.  A mode that shows
// each pixel twice has the pattern move on every other clock, and each
// row at two lines of the row table.
//
//////////////////////////////////////////////////////////////////////////
void CKernalVideoBoard::SetMode(uint8 uiMode)
{
	const SVideoMode*	psMode;
	volatile uint8*		puiRow;
	uint32				uiStart;
	uint16				uiLines;
	uint8				uiShown;
	uint16				i;

	psMode = &gasVideoModes[uiMode];
	Off();
	for (i = 0; i < 4; i++)
	{
		//The board counts its lines from 0 and takes each of these as the line before it ends.
		uiLines = (uint16)(psMode->auiVertical[i] - 1);
		mpuiRegisters[VIDEO_HORIZONTAL + i] = psMode->auiHorizontal[i];
		mpuiRegisters[VIDEO_VERTICAL + i * 2] = (uint8)uiLines;
		mpuiRegisters[VIDEO_VERTICAL + i * 2 + 1] = (uint8)(uiLines >> 8);
	}
	mpuiRegisters[VIDEO_PATTERN_LOW] = (psMode->uiRepeat == 2) ? 0x0A : 0x0F;
	mpuiRegisters[VIDEO_PATTERN_HIGH] = (psMode->uiRepeat == 2) ? 0xAA : 0xFF;

	uiLines = psMode->auiVertical[0];
	muiWidth = (uint16)(psMode->auiHorizontal[0] * 8);
	muiHeight = uiLines;
	if (psMode->uiRepeat == 2)
	{
		muiWidth >>= 1;
		muiHeight >>= 1;
	}
	guiVideoWidth = muiWidth;
	puiRow = (volatile uint8*)(mpsDevice->uiAddress + VIDEO_ROW_TABLE);
	uiStart = 0;
	uiShown = 0;
	for (i = 0; i < uiLines; i++)
	{
		puiRow[0] = (uint8)uiStart;
		puiRow[1] = (uint8)(uiStart >> 8);
		puiRow[2] = (uint8)(uiStart >> 16);
		puiRow[3] = 0;
		puiRow += 4;
		uiShown++;
		if (uiShown == psMode->uiRepeat)
		{
			uiShown = 0;
			uiStart += muiWidth;
		}
	}

	WriteFlags((uint8)((guiVideoFlags & ~(VIDEO_FLAG_VSYNC_NEGATIVE | VIDEO_FLAG_HSYNC_NEGATIVE)) | psMode->uiSyncFlags));
	muiBlankFirst = psMode->auiVertical[0];
	muiLines = psMode->auiVertical[3];
	mpuiRegisters[VIDEO_CLOCK_SELECT] = psMode->uiClockSelect;
	mpuiRegisters[VIDEO_SIGNAL_DELAY] = VIDEO_DELAY_PICTURE;
	muiMode = uiMode;
	if (!PointerFits(muiPointerWidth, muiPointerHeight, &muiPointerLines))
	{
		SetPointerArrow();
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Nobody holds a palette but the kernal, palette 0.
//
//////////////////////////////////////////////////////////////////////////
void CKernalVideoBoard::FreePalettes(void)
{
	memset(mauiHolders, VIDEO_PALETTE_FREE, sizeof(mauiHolders));
	mauiHolders[0] = VIDEO_PALETTE_KERNAL;
}


//////////////////////////////////////////////////////////////////////////
//
// The lowest free palette, of those under direct colour's while that is
// on, is uiHolder's.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalVideoBoard::RequestPalette(uint8 uiHolder, uint32* puiResult)
{
	uint16	uiEnd;
	uint16	i;

	if (uiHolder == VIDEO_PALETTE_FREE)
	{
		return KERNAL_DRIVER_BAD_ARGUMENT;
	}
	uiEnd = mbDirect ? VIDEO_DIRECT_FIRST_PALETTE : VIDEO_BOARD_NUM_PALETTES;
	for (i = 0; i < uiEnd; i++)
	{
		if (mauiHolders[i] == VIDEO_PALETTE_FREE)
		{
			mauiHolders[i] = uiHolder;
			*puiResult = i;
			return KERNAL_DRIVER_SUCCESS;
		}
	}
	return KERNAL_DRIVER_NO_HANDLES;
}


//////////////////////////////////////////////////////////////////////////
//
// Direct colour starts (1: its ramp is loaded) or stops (0).  It can't
// start while one of the ramp's palettes is held, nor in text.
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalVideoBoard::SetDirect(uint8 uiValue)
{
	uint16	i;

	if ((uiValue > 1) || mbText)
	{
		return KERNAL_DRIVER_BAD_ARGUMENT;
	}
	if (uiValue && !mbDirect)
	{
		for (i = VIDEO_DIRECT_FIRST_PALETTE; i < VIDEO_BOARD_NUM_PALETTES; i++)
		{
			if (mauiHolders[i] != VIDEO_PALETTE_FREE)
			{
				return KERNAL_DRIVER_IN_USE;
			}
		}
		LoadRamp();
	}
	mbDirect = uiValue != 0;
	return KERNAL_DRIVER_SUCCESS;
}


//////////////////////////////////////////////////////////////////////////
//
// Direct colour's ramp in palettes VIDEO_DIRECT_FIRST_PALETTE to 127: the
// entry of a direct pixel's palette number and index is its levels'
// colour (HCP65VideoBoard.h).
//
//////////////////////////////////////////////////////////////////////////
void CKernalVideoBoard::LoadRamp(void)
{
	volatile uint8*	puiRed;
	volatile uint8*	puiGreen;
	volatile uint8*	puiBlue;
	uint8			auiLevels[VIDEO_DIRECT_REDS];		//Red's and green's.
	uint8			auiBlues[VIDEO_DIRECT_BLUES];
	uint16			uiPixel;
	uint16			i;

	for (i = 0; i < VIDEO_DIRECT_REDS; i++)
	{
		auiLevels[i] = VIDEO_DIRECT_LEVEL(i, VIDEO_DIRECT_REDS);
	}
	for (i = 0; i < VIDEO_DIRECT_BLUES; i++)
	{
		auiBlues[i] = VIDEO_DIRECT_LEVEL(i, VIDEO_DIRECT_BLUES);
	}
	puiRed = (volatile uint8*)(mpsDevice->uiAddress + VIDEO_PALETTES + VIDEO_DIRECT_FIRST_PALETTE * 256);
	puiGreen = puiRed + VIDEO_BOARD_GREEN;
	puiBlue = puiRed + VIDEO_BOARD_BLUE;
	for (uiPixel = VIDEO_DIRECT_PIXEL(0, 0, 0); uiPixel < VIDEO_BOARD_PALETTE_ENTRIES; uiPixel++)
	{
		*puiRed = auiLevels[VIDEO_DIRECT_RED(uiPixel)];
		*puiGreen = auiLevels[VIDEO_DIRECT_GREEN(uiPixel)];
		*puiBlue = auiBlues[VIDEO_DIRECT_BLUE(uiPixel)];
		puiRed++;
		puiGreen++;
		puiBlue++;
	}
}


//The window palette's theme colours, each red, green and blue, by EThemeColour: the Jewel dark theme's, as
//WindowLib/JewelTheme.cpp's gasJewelThemeColours has them (a change there is made here).
static const uint8	gauiVideoWindowColours[VIDEO_WINDOW_NUM_COLOURS][3] =
{
	{ 0xDF, 0xE1, 0xE5 },	//TC_Text
	{ 0x4B, 0x50, 0x59 },	//TC_DimText
	{ 0xFF, 0xFF, 0xFF },	//TC_BrightText
	{ 0xCE, 0xD0, 0xD6 },	//TC_Icon
	{ 0x2B, 0x2D, 0x30 },	//TC_Panel
	{ 0x1E, 0x1F, 0x22 },	//TC_Editor
	{ 0x43, 0x45, 0x4A },	//TC_Separator
	{ 0x4E, 0x51, 0x57 },	//TC_Border
	{ 0x6F, 0x73, 0x7A },	//TC_BorderHover
	{ 0x35, 0x74, 0xF0 },	//TC_Accent
	{ 0x46, 0x82, 0xFA },	//TC_AccentHover
	{ 0x4E, 0xA8, 0x5C },	//TC_Success
	{ 0xDB, 0x4E, 0x4E },	//TC_Failure
	{ 0xD9, 0xA3, 0x43 },	//TC_Warning
	{ 0x2E, 0x43, 0x6E },	//TC_TextSelection
	{ 0x2B, 0x33, 0x45 },	//TC_TextOccurrence
	{ 0x40, 0x33, 0x2B },	//TC_TextWriteOccurrence
	{ 0xCE, 0xD0, 0xD6 },	//TC_Caret
	{ 0x26, 0x28, 0x2E },	//TC_CaretLine
	{ 0x32, 0x59, 0x3D },	//TC_SearchMatch
	{ 0x2E, 0x43, 0x6E },	//TC_ListSelected
	{ 0x39, 0x3B, 0x40 },	//TC_ListHover
	{ 0x1E, 0x1F, 0x22 },	//TC_TabBar
	{ 0x39, 0x3B, 0x40 },	//TC_TabHover
	{ 0x35, 0x74, 0xF0 },	//TC_TabUnderline
	{ 0x43, 0x45, 0x4A },	//TC_TabSeparator
	{ 0x27, 0x28, 0x2E },	//TC_MenuBar
	{ 0x2B, 0x2D, 0x30 },	//TC_MenuBackground
	{ 0x43, 0x45, 0x4A },	//TC_MenuBorder
	{ 0x2E, 0x43, 0x6E },	//TC_MenuSelected
	{ 0x39, 0x3B, 0x40 },	//TC_MenuHover
	{ 0x43, 0x45, 0x4A },	//TC_MenuSeparator
	{ 0x2B, 0x2D, 0x30 },	//TC_DialogBackground
	{ 0x43, 0x45, 0x4A },	//TC_DialogDivider
	{ 0x4B, 0x50, 0x59 },	//TC_LineNumber
	{ 0xA1, 0xA3, 0xAB },	//TC_LineNumberActive
	{ 0x1E, 0x1F, 0x22 },	//TC_Gutter
	{ 0x29, 0x44, 0x36 },	//TC_DiffInsertedLines
	{ 0x48, 0x4A, 0x4A },	//TC_DiffDeletedLines
	{ 0x38, 0x55, 0x70 },	//TC_DiffModifiedLines
	{ 0x44, 0x71, 0x52 },	//TC_DiffInsertedChanges
	{ 0x65, 0x6E, 0x76 },	//TC_DiffDeletedChanges
	{ 0x43, 0x69, 0x8D },	//TC_DiffModifiedChanges
	{ 0x1E, 0x1F, 0x22 },	//TC_DiffDivider
	{ 0x1E, 0x1F, 0x22 },	//TC_DockTitleBar
	{ 0x2E, 0x43, 0x6E },	//TC_DockActiveTitleBar
	{ 0x2B, 0x2D, 0x30 },	//TC_DockSash
	{ 0x2B, 0x2D, 0x30 },	//TC_DockBackground
	{ 0x1E, 0x1F, 0x22 },	//TC_DockIsland
	{ 0x2B, 0x2D, 0x30 },	//TC_DockStrip
	{ 0x2B, 0x2D, 0x30 },	//TC_DockStripTab
	{ 0x39, 0x3B, 0x40 },	//TC_DockStripTabHover
	{ 0x4E, 0x51, 0x57 },	//TC_DockStripTabLine
	{ 0x2B, 0x2D, 0x30 },	//TC_DockGuide
	{ 0x6F, 0x73, 0x7A },	//TC_DockGuideBorder
	{ 0x2E, 0x43, 0x6E },	//TC_DockGuideHover
	{ 0x35, 0x74, 0xF0 },	//TC_DockGuideArrow
	{ 0x35, 0x74, 0xF0 },	//TC_DockPreview
	{ 0x35, 0x74, 0xF0 },	//TC_DockPreviewBorder
	{ 0x43, 0x45, 0x4A },	//TC_DockFrameBorder
	{ 0x1E, 0x1F, 0x22 },	//TC_SplitSash
	{ 0x2B, 0x2D, 0x30 },	//TC_ToolTip
	{ 0x43, 0x45, 0x4A },	//TC_ToolTipBorder
};
static_assert(TC_NumColours == VIDEO_WINDOW_NUM_COLOURS, "The window palette has an entry for each EThemeColour.");

//The pairs whose edges the window palette has colours for: { text, background }.
static const uint8	gauiVideoWindowPairs[VIDEO_WINDOW_NUM_PAIRS][2] =
{
	VIDEO_WINDOW_PAIRS
};


//////////////////////////////////////////////////////////////////////////
//
// Palette 0's colours the window palette's (HCP65VideoBoard.h's
// VIDEO_WINDOW_*), which a mode loads: black, the theme's colours
// (gauiVideoWindowColours), and for each of gauiVideoWindowPairs the
// colours between its background and its text.
//
//////////////////////////////////////////////////////////////////////////
void CKernalVideoBoard::LoadWindowPalette(void)
{
	volatile uint8*	puiRed;
	uint16			uiEntry;
	uint16			uiText;
	uint16			uiBackground;
	uint8			uiPart;
	uint8			uiLevel;
	uint8			i;

	puiRed = (volatile uint8*)(mpsDevice->uiAddress + VIDEO_PALETTES);
	for (uiPart = 0; uiPart < 3; uiPart++)
	{
		puiRed[0] = 0;
		for (i = 0; i < VIDEO_WINDOW_NUM_COLOURS; i++)
		{
			puiRed[VIDEO_WINDOW_COLOUR(i)] = gauiVideoWindowColours[i][uiPart];
		}
		uiEntry = VIDEO_WINDOW_FIRST_EDGE;
		for (i = 0; i < VIDEO_WINDOW_NUM_PAIRS; i++)
		{
			uiText = gauiVideoWindowColours[gauiVideoWindowPairs[i][0]][uiPart];
			uiBackground = gauiVideoWindowColours[gauiVideoWindowPairs[i][1]][uiPart];
			for (uiLevel = 1; uiLevel <= VIDEO_WINDOW_BETWEEN; uiLevel++)
			{
				puiRed[uiEntry] = (uint8)((uiBackground * ((VIDEO_WINDOW_LEVELS - 1) - uiLevel) + uiText * uiLevel + (VIDEO_WINDOW_LEVELS - 1) / 2) /
						(VIDEO_WINDOW_LEVELS - 1));
				uiEntry++;
			}
		}
		puiRed += VIDEO_BOARD_GREEN;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Nothing to the monitor: the output off and the pixel clock stopped.
//
//////////////////////////////////////////////////////////////////////////
void CKernalVideoBoard::Off(void)
{
	mbText = false;
	mpuiRegisters[VIDEO_SIGNAL_DELAY] = VIDEO_DELAY_OFF;
	mpuiRegisters[VIDEO_CLOCK_SELECT] = 0;
	PointerForget();
	muiMode = 0xFF;
	muiWidth = 0;
	muiHeight = 0;
	guiVideoWidth = 0;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CKernalVideoBoard::WriteFlags(uint8 uiFlags)
{
	guiVideoFlags = uiFlags;
	mpuiRegisters[VIDEO_FLAGS] = uiFlags;
}


//The driver of the video board.
static CKernalVideoBoard	gacVideoBoards[VIDEO_BOARD_MAX_BOARDS];


//////////////////////////////////////////////////////////////////////////
//
// The kernal's loader calls it, once the driver is in place and its
// globals are constructed, for each board it drives: the driver of the
// uiIndex'th, NULL if there are too many.
//
//////////////////////////////////////////////////////////////////////////
extern "C" CKernalDriver* KernalCreateDriver(uint16 uiIndex)
{
	return (uiIndex < VIDEO_BOARD_MAX_BOARDS) ? &gacVideoBoards[uiIndex] : NULL;
}

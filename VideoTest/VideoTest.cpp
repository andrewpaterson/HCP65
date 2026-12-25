#include <string.h>
#include "BaseLib/StringHelper.h"
#include "HCP65User.h"
#include "HCP65SFT.h"
#include "HCP65VideoBoard.h"


//TestHCP65KernalVideo runs this (\vidtest.exe) as its start up program with a Video Board, and checks the picture it leaves: 640x480, the pixel
//at (x, y) palette 0's colour (x + y) & $FF, but row 0, whose palette number is 5 (all red), and row 1, which the row
//table makes row 0 again.  Palette 0's colour i is red i, green 255 - i and blue $40.  Before it opens the board for that it
//checks the screen's calls, reading back the pixels blits should and shouldn't have drawn.
#define VIDEO_TEST_MAX_BOARDS	20
#define VIDEO_TEST_WAIT_TICKS	KERNAL_DEVICE_TICKS_PER_SECOND
#define VIDEO_TEST_WIDTH		640
#define VIDEO_TEST_HEIGHT		480
#define VIDEO_TEST_RED			5


#define VIDEO_TEST_GROUND		0x77	//What is under the blits.
#define VIDEO_TEST_COPY_SIZE	2600	//More than two of a Graphics Board's copies.
#define VIDEO_TEST_GRAPHICS		1		//The argument when there is a Graphics Board: only the screen's calls are tested.
#define VIDEO_TEST_IMAGES_X		300		//Where the images whose palettes TestHCP65KernalVideo reads are drawn.
#define VIDEO_TEST_IMAGES_Y		150


uint8	gauiVideoTestRow[VIDEO_TEST_WIDTH];
uint8			gauiVideoTestFrom[VIDEO_TEST_COPY_SIZE];	//VideoTestFills' copy in memory.
uint8			gauiVideoTestTo[VIDEO_TEST_COPY_SIZE + 2];
uint8	gauiVideoTestColours[SFT_COLOURS_SIZE];

//A container of two images and a palette between them.  The first image is opaque, 4 by 3:
//  01 02 03 04
//  05 06 07 08
//  09 0A 0B 0C
//The palette is four colours from $A1: reds $10 to $40, greens $11 to $41 and blues $12 to $42.  The second image is
//transparent, 4 by 4, with rows without a pixel:
//  .. A1 A2 ..
//  .. .. .. ..
//  A3 .. .. A4
//  .. .. .. ..
#define VIDEO_TEST_OPAQUE			8		//Where each record is in it.
#define VIDEO_TEST_OPAQUE_SIZE		20
#define VIDEO_TEST_PALETTE			30
#define VIDEO_TEST_PALETTE_HASH		0x32DE3A94
#define VIDEO_TEST_TRANSPARENT		56
#define VIDEO_TEST_TRANSPARENT_SIZE	19

static const uint8	gauiVideoTestImages[] =
{
	0x53, 0x46, SFT_VERSION, SFT_TYPE_CONTAINER, 3, 0,
	22, 0,
	0x53, 0x46, SFT_VERSION, SFT_TYPE_OPAQUE, 4, 0, 3, 0,
	0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C,
	26, 0,
	0x53, 0x46, SFT_VERSION, SFT_TYPE_PALETTE, 0xA1, 0, 4, 0, 0x94, 0x3A, 0xDE, 0x32,
	0x10, 0x20, 0x30, 0x40, 0x11, 0x21, 0x31, 0x41, 0x12, 0x22, 0x32, 0x42,
	0, 0,
	0x53, 0x46, SFT_VERSION, SFT_TYPE_TRANSPARENT, 4, 0, 4, 0,
	0x80, 2, 0xA1, 0xA2,			//Skip 1, then two pixels.
	0xC1,						//Down two rows.
	1, 0xA3,
	0x81, 1, 0xA4,				//Skip 2, then a pixel.
	0,
};

static const uint8	gauiVideoTestWide[] =		//A transparent image whose run goes past its right.
{
	0x53, 0x46, SFT_VERSION, SFT_TYPE_TRANSPARENT, 2, 0, 1, 0,
	0x80, 2, 0xB1, 0xB2,
	0,
};

static const uint8	gauiVideoTestTall[] =		//A transparent image whose run is below its last row.
{
	0x53, 0x46, SFT_VERSION, SFT_TYPE_TRANSPARENT, 2, 0, 1, 0,
	0xC0, 1, 0xB1,
	0,
};

static const uint8	gauiVideoTestOldImage[] =	//The layout before SFT_VERSION 1: refused.
{
	0x57, 0xE4, 1, 0, 1, 0,
	0x01,
};

//A palette record with no colours, one past index 255, and one of another version.
static const uint8	gauiVideoTestNoColours[] = { 0x53, 0x46, SFT_VERSION, SFT_TYPE_PALETTE, 0, 0, 0, 0, 0, 0, 0, 0 };
static const uint8	gauiVideoTestPastEnd[] = { 0x53, 0x46, SFT_VERSION, SFT_TYPE_PALETTE, 0xFF, 0, 2, 0, 0, 0, 0, 0, 1, 2, 3, 4, 5, 6 };
static const uint8	gauiVideoTestVersion[] = { 0x53, 0x46, SFT_VERSION + 1, SFT_TYPE_PALETTE, 0, 0, 1, 0, 0, 0, 0, 0, 1, 2, 3 };


static uint16	guiArgument;	//The program's argument, a number (KernalArgumentNumber).


//////////////////////////////////////////////////////////////////////////
//
// The board is there with its six units; it opens and refuses what it
// doesn't take.
//
//////////////////////////////////////////////////////////////////////////
uint16 VideoTestOpen(uint16* puiPixels, uint16* puiPalettes, uint16* puiNumbers, uint16* puiRows)
{
	SKernalDeviceInfo	sInfo;
	uint16				uiIndex;
	uint16				uiHandle;
	uint32				uiResult;

	for (uiIndex = 0; uiIndex < VIDEO_TEST_MAX_BOARDS; uiIndex++)
	{
		if (KernalDeviceInfo(uiIndex, &sInfo) != KERNAL_DEVICE_SUCCESS)
		{
			return 1;
		}
		if ((StringCompare(sInfo.szManufacturer, VIDEO_BOARD_MANUFACTURER) == 0) && (StringCompare(sInfo.szName, VIDEO_BOARD_NAME) == 0))
		{
			break;
		}
	}
	if ((sInfo.uiNumUnits != 6) || sInfo.uiOpen)
	{
		return 2;
	}
	if (KernalDeviceOpen(VIDEO_BOARD_MANUFACTURER, VIDEO_BOARD_NAME, 0, 6, &uiHandle) != KERNAL_DEVICE_BAD_UNIT)
	{
		return 3;
	}
	if ((KernalDeviceOpen(VIDEO_BOARD_MANUFACTURER, VIDEO_BOARD_NAME, 0, VIDEO_BOARD_PIXELS, puiPixels) != KERNAL_DEVICE_SUCCESS) ||
		(KernalDeviceOpen(VIDEO_BOARD_MANUFACTURER, VIDEO_BOARD_NAME, 0, VIDEO_BOARD_PALETTES, puiPalettes) != KERNAL_DEVICE_SUCCESS) ||
		(KernalDeviceOpen(VIDEO_BOARD_MANUFACTURER, VIDEO_BOARD_NAME, 0, VIDEO_BOARD_PALETTE_NUMBERS, puiNumbers) != KERNAL_DEVICE_SUCCESS) ||
		(KernalDeviceOpen(VIDEO_BOARD_MANUFACTURER, VIDEO_BOARD_NAME, 0, VIDEO_BOARD_ROWS, puiRows) != KERNAL_DEVICE_SUCCESS))
	{
		return 4;
	}

	uiResult = 1;
	if ((KernalDeviceControl(*puiPixels, VIDEO_BOARD_GET_WIDTH, 0, &uiResult) != KERNAL_DEVICE_SUCCESS) || (uiResult != 0))
	{
		return 5;
	}
	if ((KernalDeviceControl(*puiPixels, 99, 0, &uiResult) != KERNAL_DEVICE_NOT_SUPPORTED) ||
		(KernalDeviceControl(*puiPixels, VIDEO_BOARD_SET_MODE, VIDEO_NUM_MODES, NULL) != KERNAL_DEVICE_BAD_ARGUMENT) ||
		(KernalDeviceControl(*puiPixels, VIDEO_BOARD_SET_PALETTE, VIDEO_BOARD_NUM_PALETTES, NULL) != KERNAL_DEVICE_BAD_ARGUMENT) ||
		(KernalDeviceWait(*puiPixels, 1, 1) != KERNAL_DEVICE_BAD_ARGUMENT) ||
		(KernalDeviceWrite(*puiPixels, VIDEO_BOARD_FRAME_SIZE - 1, gauiVideoTestRow, 2, NULL) != KERNAL_DEVICE_BAD_ARGUMENT) ||
		(KernalDeviceWrite(*puiRows, VIDEO_BOARD_ROWS_SIZE, gauiVideoTestRow, 1, NULL) != KERNAL_DEVICE_BAD_ARGUMENT))
	{
		return 6;
	}
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// 320x240: the row table has each row at two lines.  Direct colour: the
// ramp is in palettes 16 to 127, palette 15 as it was, and a direct pixel
// is its index and its palette number, written and read back.  Text
// doesn't have the mode.
//
//////////////////////////////////////////////////////////////////////////
uint16 VideoTestDirect(uint16 uiPixels, uint16 uiPalettes, uint16 uiNumbers, uint16 uiRows)
{
	uint32	uiResult;
	uint32	uiStart;
	uint16	uiPixel;

	if ((KernalDeviceControl(uiPixels, VIDEO_BOARD_SET_TEXT_MODE, VIDEO_MODE_320_240, NULL) != KERNAL_DEVICE_BAD_ARGUMENT) ||
		(KernalDeviceControl(uiPixels, VIDEO_BOARD_SET_MODE, VIDEO_MODE_320_240, NULL) != KERNAL_DEVICE_SUCCESS))
	{
		return 1;
	}
	if ((KernalDeviceControl(uiPixels, VIDEO_BOARD_GET_WIDTH, 0, &uiResult) != KERNAL_DEVICE_SUCCESS) || (uiResult != 320) ||
		(KernalDeviceControl(uiPixels, VIDEO_BOARD_GET_HEIGHT, 0, &uiResult) != KERNAL_DEVICE_SUCCESS) || (uiResult != 240))
	{
		return 2;
	}

	//Lines 0 and 1 are row 0, lines 2 and 3 row 1, and the last two row 239.
	uiStart = 1;
	if ((KernalDeviceRead(uiRows, 4, &uiStart, 4, NULL) != KERNAL_DEVICE_SUCCESS) || (uiStart != 0) ||
		(KernalDeviceRead(uiRows, 8, &uiStart, 4, NULL) != KERNAL_DEVICE_SUCCESS) || (uiStart != 320) ||
		(KernalDeviceRead(uiRows, 12, &uiStart, 4, NULL) != KERNAL_DEVICE_SUCCESS) || (uiStart != 320) ||
		(KernalDeviceRead(uiRows, 478 * 4, &uiStart, 4, NULL) != KERNAL_DEVICE_SUCCESS) || (uiStart != (uint32)239 * 320) ||
		(KernalDeviceRead(uiRows, 479 * 4, &uiStart, 4, NULL) != KERNAL_DEVICE_SUCCESS) || (uiStart != (uint32)239 * 320))
	{
		return 3;
	}

	//Palette 15's last colour, which the ramp must leave.
	gauiVideoTestRow[0] = 0x5A;
	uiResult = 1;
	if ((KernalDeviceWrite(uiPalettes, VIDEO_DIRECT_FIRST_PALETTE * 256 - 1, gauiVideoTestRow, 1, NULL) != KERNAL_DEVICE_SUCCESS) ||
		(KernalDeviceControl(uiPixels, VIDEO_BOARD_GET_DIRECT, 0, &uiResult) != KERNAL_DEVICE_SUCCESS) || (uiResult != 0) ||
		(KernalDeviceControl(uiPixels, VIDEO_BOARD_SET_DIRECT, 2, NULL) != KERNAL_DEVICE_BAD_ARGUMENT) ||
		(KernalDeviceControl(uiPixels, VIDEO_BOARD_SET_DIRECT, 1, NULL) != KERNAL_DEVICE_SUCCESS) ||
		(KernalDeviceControl(uiPixels, VIDEO_BOARD_GET_DIRECT, 0, &uiResult) != KERNAL_DEVICE_SUCCESS) || (uiResult != 1))
	{
		return 4;
	}
	uiPixel = VIDEO_DIRECT_PIXEL(5, 17, 9);
	if ((KernalDeviceRead(uiPalettes, VIDEO_DIRECT_FIRST_PALETTE * 256 - 1, gauiVideoTestRow, 2, NULL) != KERNAL_DEVICE_SUCCESS) ||
		(gauiVideoTestRow[0] != 0x5A) || (gauiVideoTestRow[1] != 0) ||
		(KernalDeviceRead(uiPalettes, uiPixel, &gauiVideoTestRow[0], 1, NULL) != KERNAL_DEVICE_SUCCESS) ||
		(KernalDeviceRead(uiPalettes, VIDEO_BOARD_GREEN + uiPixel, &gauiVideoTestRow[1], 1, NULL) != KERNAL_DEVICE_SUCCESS) ||
		(KernalDeviceRead(uiPalettes, VIDEO_BOARD_BLUE + uiPixel, &gauiVideoTestRow[2], 1, NULL) != KERNAL_DEVICE_SUCCESS) ||
		(gauiVideoTestRow[0] != 0x29) || (gauiVideoTestRow[1] != 0x8C) || (gauiVideoTestRow[2] != 0x55) ||
		(KernalDeviceRead(uiPalettes, VIDEO_BOARD_BLUE + VIDEO_BOARD_NUM_PALETTES * 256 - 1, gauiVideoTestRow, 1, NULL) != KERNAL_DEVICE_SUCCESS) ||
		(gauiVideoTestRow[0] != 0xFF))
	{
		return 5;
	}

	//A direct pixel at (7, 3): its index with no palette number set, then its palette number.
	gauiVideoTestRow[0] = (uint8)uiPixel;
	gauiVideoTestRow[1] = (uint8)(uiPixel >> 8);
	gauiVideoTestRow[2] = 0;
	gauiVideoTestRow[3] = 0;
	if ((KernalDeviceControl(uiPixels, VIDEO_BOARD_SET_PALETTE, VIDEO_PALETTE_NONE, NULL) != KERNAL_DEVICE_SUCCESS) ||
		(KernalDeviceWrite(uiPixels, 3 * 320 + 7, &gauiVideoTestRow[0], 1, NULL) != KERNAL_DEVICE_SUCCESS) ||
		(KernalDeviceWrite(uiNumbers, 3 * 320 + 7, &gauiVideoTestRow[1], 1, NULL) != KERNAL_DEVICE_SUCCESS) ||
		(KernalDeviceRead(uiPixels, 3 * 320 + 7, &gauiVideoTestRow[2], 1, NULL) != KERNAL_DEVICE_SUCCESS) ||
		(KernalDeviceRead(uiNumbers, 3 * 320 + 7, &gauiVideoTestRow[3], 1, NULL) != KERNAL_DEVICE_SUCCESS) ||
		(gauiVideoTestRow[2] != (uint8)uiPixel) || (gauiVideoTestRow[3] != (uint8)(uiPixel >> 8)))
	{
		return 6;
	}
	if ((KernalDeviceControl(uiPixels, VIDEO_BOARD_SET_DIRECT, 0, NULL) != KERNAL_DEVICE_SUCCESS) ||
		(KernalDeviceControl(uiPixels, VIDEO_BOARD_GET_DIRECT, 0, &uiResult) != KERNAL_DEVICE_SUCCESS) || (uiResult != 0))
	{
		return 7;
	}
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// 640x480, and palettes 0 (red i, green 255 - i, blue $40) and 5 (red).
//
//////////////////////////////////////////////////////////////////////////
uint16 VideoTestMode(uint16 uiPixels, uint16 uiPalettes)
{
	uint32	uiResult;
	uint16	i;

	if (KernalDeviceControl(uiPixels, VIDEO_BOARD_SET_MODE, VIDEO_MODE_640_480, NULL) != KERNAL_DEVICE_SUCCESS)
	{
		return 1;
	}
	if ((KernalDeviceControl(uiPixels, VIDEO_BOARD_GET_WIDTH, 0, &uiResult) != KERNAL_DEVICE_SUCCESS) || (uiResult != VIDEO_TEST_WIDTH) ||
		(KernalDeviceControl(uiPixels, VIDEO_BOARD_GET_HEIGHT, 0, &uiResult) != KERNAL_DEVICE_SUCCESS) || (uiResult != VIDEO_TEST_HEIGHT))
	{
		return 2;
	}

	for (i = 0; i < 256; i++)
	{
		gauiVideoTestRow[i] = (uint8)i;
	}
	if (KernalDeviceWrite(uiPalettes, 0, gauiVideoTestRow, 256, NULL) != KERNAL_DEVICE_SUCCESS)
	{
		return 3;
	}
	for (i = 0; i < 256; i++)
	{
		gauiVideoTestRow[i] = (uint8)(255 - i);
	}
	if (KernalDeviceWrite(uiPalettes, VIDEO_BOARD_GREEN, gauiVideoTestRow, 256, NULL) != KERNAL_DEVICE_SUCCESS)
	{
		return 4;
	}
	memset(gauiVideoTestRow, 0x40, 256);
	if (KernalDeviceWrite(uiPalettes, VIDEO_BOARD_BLUE, gauiVideoTestRow, 256, NULL) != KERNAL_DEVICE_SUCCESS)
	{
		return 5;
	}

	memset(gauiVideoTestRow, 0xFF, 256);
	if (KernalDeviceWrite(uiPalettes, VIDEO_TEST_RED * 256, gauiVideoTestRow, 256, NULL) != KERNAL_DEVICE_SUCCESS)
	{
		return 6;
	}
	memset(gauiVideoTestRow, 0, 256);
	if ((KernalDeviceWrite(uiPalettes, VIDEO_BOARD_GREEN + VIDEO_TEST_RED * 256, gauiVideoTestRow, 256, NULL) != KERNAL_DEVICE_SUCCESS) ||
		(KernalDeviceWrite(uiPalettes, VIDEO_BOARD_BLUE + VIDEO_TEST_RED * 256, gauiVideoTestRow, 256, NULL) != KERNAL_DEVICE_SUCCESS))
	{
		return 7;
	}
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// uiLength pixels from (x, y) of the frame being drawn made the ground.
//
//////////////////////////////////////////////////////////////////////////
bool VideoTestGround(uint16 x, uint16 y, uint16 uiLength)
{
	memset(gauiVideoTestRow, VIDEO_TEST_GROUND, uiLength);
	return KernalScreenWrite((uint32)y * VIDEO_TEST_WIDTH + x, gauiVideoTestRow, uiLength) == KERNAL_DEVICE_SUCCESS;
}


//////////////////////////////////////////////////////////////////////////
//
// The frame being drawn's pixels from (x, y) are the uiLength at
// puiExpected.
//
//////////////////////////////////////////////////////////////////////////
bool VideoTestPixels(uint16 x, uint16 y, const uint8* puiExpected, uint16 uiLength)
{
	if (KernalScreenRead((uint32)y * VIDEO_TEST_WIDTH + x, gauiVideoTestRow, uiLength) != KERNAL_DEVICE_SUCCESS)
	{
		return false;
	}
	return memcmp(gauiVideoTestRow, puiExpected, uiLength) == 0;
}


//////////////////////////////////////////////////////////////////////////
//
// The image of uiSize bytes at pvImage blitted to (x, y).
//
//////////////////////////////////////////////////////////////////////////
uint16 VideoTestBlitAt(const void* pvImage, uint32 uiSize, int16 x, int16 y)
{
	SKernalBlit	sBlit;

	memset(&sBlit, 0, sizeof(SKernalBlit));
	sBlit.uiImage = (uint32)pvImage;
	sBlit.uiSize = uiSize;
	sBlit.iX = x;
	sBlit.iY = y;
	return KernalScreenBlit(&sBlit);
}


//////////////////////////////////////////////////////////////////////////
//
// The image whose handle is uiImage blitted to (x, y), clipped to the
// rectangle from (iClipLeft, iClipTop) if bClip.
//
//////////////////////////////////////////////////////////////////////////
uint16 VideoTestBlitImage(uint16 uiImage, int16 x, int16 y, bool bClip, int16 iClipLeft, int16 iClipTop, int16 iClipRight, int16 iClipBottom)
{
	SKernalBlit	sBlit;

	memset(&sBlit, 0, sizeof(SKernalBlit));
	sBlit.uiImage = uiImage;
	sBlit.iX = x;
	sBlit.iY = y;
	sBlit.uiFlags = (uint16)(KERNAL_BLIT_IMAGE | (bClip ? KERNAL_BLIT_CLIP : 0));
	sBlit.iClipLeft = iClipLeft;
	sBlit.iClipTop = iClipTop;
	sBlit.iClipRight = iClipRight;
	sBlit.iClipBottom = iClipBottom;
	return KernalScreenBlit(&sBlit);
}


//////////////////////////////////////////////////////////////////////////
//
// Images: the container's two made into images (SFTImageMake) and drawn
// as the SFTs are, whole and through a clip rectangle; one whose rows
// cross from one of the program's banks to another that isn't next to it
// in main memory; handles that have gone or were never given, a size of
// 0 and memory the program hasn't are refused, and there are no more than
// KERNAL_SCREEN_MAX_IMAGES.  With the palette set 4, the opaque image is
// drawn with its palette 3 at (VIDEO_TEST_IMAGES_X, VIDEO_TEST_IMAGES_Y),
// the transparent one with none at 10 to its right and the SFT opaque at
// 20 to its right after them (TestHCP65KernalVideo reads their palette
// numbers: 3, 4, 4).  Two images are left for the kernal to take back
// when the program ends.
//
//////////////////////////////////////////////////////////////////////////
uint16 VideoTestImages(const uint8* puiOpaque, uint32 uiOpaqueSize, const uint8* puiTransparent, uint32 uiTransparentSize)
{
	//noinspection DuplicatedCode: the rows each test expects of its picture.
	static const uint8	auiOpaque0[] = { 0x77, 0x01, 0x02, 0x03, 0x04, 0x77 };
	static const uint8	auiOpaque1[] = { 0x77, 0x05, 0x06, 0x07, 0x08, 0x77 };
	static const uint8	auiOpaque2[] = { 0x77, 0x09, 0x0A, 0x0B, 0x0C, 0x77 };
	static const uint8	auiGround[] = { 0x77, 0x77, 0x77, 0x77, 0x77, 0x77 };
	static const uint8	auiClear0[] = { 0x77, 0x77, 0xA1, 0xA2, 0x77, 0x77 };
	static const uint8	auiClear2[] = { 0x77, 0xA3, 0x77, 0x77, 0xA4, 0x77 };
	static const uint8	auiClip1[] = { 0x77, 0x06, 0x07, 0x77, 0x77 };
	static const uint8	auiCross0[] = { 0x77, 0xD1, 0xD2, 0xD3, 0xD4, 0x77 };
	static const uint8	auiCross1[] = { 0x77, 0xD5, 0xD6, 0xD7, 0xD8, 0x77 };
	static uint8		auiTiny[1] = { 0x55 };
	uint16				auiImages[KERNAL_SCREEN_MAX_IMAGES];
	uint16				uiOpaqueImage;
	uint16				uiTransparentImage;
	uint16				uiCrossImage;
	uint16				uiImage;
	uint16				uiMore;
	uint8*				puiCross;
	void*				pvPixels;
	uint16				i;
	uint16				y;

	//Made from the SFTs, then drawn whole with the ground around them.
	if ((SFTImageMake(puiOpaque, uiOpaqueSize, KERNAL_SCREEN_NO_PALETTE, &uiOpaqueImage) != KERNAL_DEVICE_SUCCESS) ||
		(SFTImageMake(puiTransparent, uiTransparentSize, KERNAL_SCREEN_NO_PALETTE, &uiTransparentImage) != KERNAL_DEVICE_SUCCESS) ||
		(SFTImageMake(puiOpaque, uiOpaqueSize - 1, KERNAL_SCREEN_NO_PALETTE, &uiImage) != KERNAL_DEVICE_BAD_ARGUMENT) ||
		(SFTImageMake(gauiVideoTestWide, sizeof(gauiVideoTestWide), KERNAL_SCREEN_NO_PALETTE, &uiImage) != KERNAL_DEVICE_BAD_ARGUMENT) ||
		(SFTImageMake(gauiVideoTestImages, sizeof(gauiVideoTestImages), KERNAL_SCREEN_NO_PALETTE, &uiImage) != KERNAL_DEVICE_BAD_ARGUMENT))
	{
		return 1;
	}
	for (y = 60; y < 66; y++)
	{
		if (!VideoTestGround(100, y, 6) || !VideoTestGround(110, y, 6))
		{
			return 2;
		}
	}
	if ((VideoTestBlitImage(uiOpaqueImage, 101, 61, false, 0, 0, 0, 0) != KERNAL_DEVICE_SUCCESS) ||
		!VideoTestPixels(100, 60, auiGround, 6) ||
		!VideoTestPixels(100, 61, auiOpaque0, 6) ||
		!VideoTestPixels(100, 62, auiOpaque1, 6) ||
		!VideoTestPixels(100, 63, auiOpaque2, 6) ||
		!VideoTestPixels(100, 64, auiGround, 6))
	{
		return 3;
	}
	if ((VideoTestBlitImage(uiTransparentImage, 111, 61, false, 0, 0, 0, 0) != KERNAL_DEVICE_SUCCESS) ||
		!VideoTestPixels(110, 60, auiGround, 6) ||
		!VideoTestPixels(110, 61, auiClear0, 6) ||
		!VideoTestPixels(110, 62, auiGround, 6) ||
		!VideoTestPixels(110, 63, auiClear2, 6) ||
		!VideoTestPixels(110, 64, auiGround, 6) ||
		!VideoTestPixels(110, 65, auiGround, 6))
	{
		return 4;
	}

	//Through a clip rectangle that has only the middle row's middle two pixels.
	for (y = 110; y < 113; y++)
	{
		if (!VideoTestGround(200, y, 5))
		{
			return 5;
		}
	}
	if ((VideoTestBlitImage(uiOpaqueImage, 200, 110, true, 201, 111, 203, 112) != KERNAL_DEVICE_SUCCESS) ||
		!VideoTestPixels(200, 110, auiGround, 5) ||
		!VideoTestPixels(200, 111, auiClip1, 5) ||
		!VideoTestPixels(200, 112, auiGround, 5))
	{
		return 6;
	}

	//Rows across banks: $C0 is mapped, then $C2, then $C1, so $C0 and $C1 aren't next to each other in main memory.  The
	//image's first row is the last two bytes of $C0 and the first two of $C1.
	if ((KernalMapBanks((void*)0xC00000, 1) != KERNAL_RESULT_SUCCESS) ||
		(KernalMapBanks((void*)0xC20000, 1) != KERNAL_RESULT_SUCCESS) ||
		(KernalMapBanks((void*)0xC10000, 1) != KERNAL_RESULT_SUCCESS))
	{
		return 7;
	}
	puiCross = (uint8*)0xC0FFFE;
	for (i = 0; i < 8; i++)
	{
		puiCross[i] = (uint8)(0xD1 + i);
	}
	for (y = 70; y < 74; y++)
	{
		if (!VideoTestGround(100, y, 6))
		{
			return 8;
		}
	}
	if ((KernalScreenAddImage(puiCross, 4, 2, 0, KERNAL_SCREEN_NO_PALETTE, &uiCrossImage) != KERNAL_DEVICE_SUCCESS) ||
		(VideoTestBlitImage(uiCrossImage, 101, 71, false, 0, 0, 0, 0) != KERNAL_DEVICE_SUCCESS) ||
		!VideoTestPixels(100, 70, auiGround, 6) ||
		!VideoTestPixels(100, 71, auiCross0, 6) ||
		!VideoTestPixels(100, 72, auiCross1, 6) ||
		!VideoTestPixels(100, 73, auiGround, 6) ||
		(KernalScreenRemoveImage(uiCrossImage, &pvPixels) != KERNAL_DEVICE_SUCCESS) || (pvPixels != puiCross))
	{
		return 9;
	}

	//What isn't refused: an image on memory the program no longer has is, when it is blitted.
	if ((KernalScreenAddImage(puiCross, 4, 2, 0, KERNAL_SCREEN_NO_PALETTE, &uiCrossImage) != KERNAL_DEVICE_SUCCESS) ||
		(KernalUnmapBanks((void*)0xC00000, 3) != KERNAL_RESULT_SUCCESS) ||
		(VideoTestBlitImage(uiCrossImage, 101, 71, false, 0, 0, 0, 0) != KERNAL_DEVICE_BAD_ARGUMENT) ||
		(KernalScreenRemoveImage(uiCrossImage, NULL) != KERNAL_DEVICE_SUCCESS))
	{
		return 10;
	}

	//Refused: a size of 0, memory the program hasn't, flags and palettes there aren't, and handles that have gone or were
	//never given.
	if ((KernalScreenAddImage(auiTiny, 0, 1, 0, KERNAL_SCREEN_NO_PALETTE, &uiImage) != KERNAL_DEVICE_BAD_ARGUMENT) ||
		(KernalScreenAddImage(auiTiny, 1, 0, 0, KERNAL_SCREEN_NO_PALETTE, &uiImage) != KERNAL_DEVICE_BAD_ARGUMENT) ||
		(KernalScreenAddImage((void*)0xC00000, 1, 1, 0, KERNAL_SCREEN_NO_PALETTE, &uiImage) != KERNAL_DEVICE_BAD_ARGUMENT) ||
		(KernalScreenAddImage(auiTiny, 1, 1, 0x0004, KERNAL_SCREEN_NO_PALETTE, &uiImage) != KERNAL_DEVICE_BAD_ARGUMENT) ||
		(KernalScreenAddImage(auiTiny, 1, 1, 0, KERNAL_SCREEN_NUM_PALETTES, &uiImage) != KERNAL_DEVICE_BAD_ARGUMENT) ||
		(VideoTestBlitImage(0, 300, 300, false, 0, 0, 0, 0) != KERNAL_DEVICE_BAD_HANDLE) ||
		(VideoTestBlitImage(uiCrossImage, 300, 300, false, 0, 0, 0, 0) != KERNAL_DEVICE_BAD_HANDLE) ||
		(KernalScreenRemoveImage(uiCrossImage, NULL) != KERNAL_DEVICE_BAD_HANDLE) ||
		(KernalScreenRemoveImage(0, NULL) != KERNAL_DEVICE_BAD_HANDLE))
	{
		return 11;
	}

	//No more than KERNAL_SCREEN_MAX_IMAGES (the two above among them), and an entry used again has a new handle.
	uiMore = KERNAL_SCREEN_MAX_IMAGES - 2;
	for (i = 0; i < uiMore; i++)
	{
		if (KernalScreenAddImage(auiTiny, 1, 1, 0, KERNAL_SCREEN_NO_PALETTE, &auiImages[i]) != KERNAL_DEVICE_SUCCESS)
		{
			return 12;
		}
	}
	if (KernalScreenAddImage(auiTiny, 1, 1, 0, KERNAL_SCREEN_NO_PALETTE, &uiImage) != KERNAL_DEVICE_NO_HANDLES)
	{
		return 13;
	}
	if ((KernalScreenRemoveImage(auiImages[0], NULL) != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenAddImage(auiTiny, 1, 1, 0, KERNAL_SCREEN_NO_PALETTE, &uiImage) != KERNAL_DEVICE_SUCCESS) ||
		(uiImage == auiImages[0]) ||
		(KernalScreenRemoveImage(auiImages[0], NULL) != KERNAL_DEVICE_BAD_HANDLE) ||
		(KernalScreenRemoveImage(uiImage, NULL) != KERNAL_DEVICE_SUCCESS))
	{
		return 14;
	}
	for (i = 1; i < uiMore; i++)
	{
		if (KernalScreenRemoveImage(auiImages[i], NULL) != KERNAL_DEVICE_SUCCESS)
		{
			return 15;
		}
	}

	//The palettes they are drawn with (TestHCP65KernalVideo looks): the opaque image's own 3, the set palette 4 for the
	//transparent one, which has none, and 4 again for the SFT after them.
	if ((SFTImageFree(uiOpaqueImage) != KERNAL_DEVICE_SUCCESS) ||
		(SFTImageFree(uiOpaqueImage) != KERNAL_DEVICE_BAD_HANDLE) ||
		(SFTImageMake(puiOpaque, uiOpaqueSize, 3, &uiOpaqueImage) != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenSetPalette(4) != KERNAL_DEVICE_SUCCESS) ||
		(VideoTestBlitImage(uiOpaqueImage, VIDEO_TEST_IMAGES_X, VIDEO_TEST_IMAGES_Y, false, 0, 0, 0, 0) != KERNAL_DEVICE_SUCCESS) ||
		(VideoTestBlitImage(uiTransparentImage, VIDEO_TEST_IMAGES_X + 10, VIDEO_TEST_IMAGES_Y, false, 0, 0, 0, 0) != KERNAL_DEVICE_SUCCESS) ||
		(VideoTestBlitAt(puiOpaque, uiOpaqueSize, VIDEO_TEST_IMAGES_X + 20, VIDEO_TEST_IMAGES_Y) != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenSetPalette(0) != KERNAL_DEVICE_SUCCESS))
	{
		return 16;
	}
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// An image's pixel at (x, y) for VideoTestImageRows: every fifth is 0.
//
//////////////////////////////////////////////////////////////////////////
uint8 VideoTestImagePixel(uint16 x, uint16 y)
{
	return ((x + y) % 5 == 0) ? 0 : (uint8)(x * 3 + y * 11 + 1);
}


//////////////////////////////////////////////////////////////////////////
//
// An image of uiWidth by uiHeight made at puiPixels and drawn at (x, y),
// with uiClip pixels clipped from each of its sides and as many rows from
// its top and its bottom: what is drawn is right, and the ground is left
// beside it, above it and below it.
//
//////////////////////////////////////////////////////////////////////////
bool VideoTestImageRowsAt(uint8* puiPixels, uint16 uiWidth, uint16 uiHeight, uint16 uiFlags, uint16 x, uint16 y, uint16 uiClip)
{
	static uint8	auiExpected[VIDEO_TEST_WIDTH];
	uint16			uiImage;
	uint16			uiLeft;
	uint16			uiRight;
	uint16			uiX;
	uint16			uiY;
	uint8			uiPixel;
	uint8*			puiPixel;

	puiPixel = puiPixels;
	for (uiY = 0; uiY < uiHeight; uiY++)
	{
		for (uiX = 0; uiX < uiWidth; uiX++)
		{
			*puiPixel++ = VideoTestImagePixel(uiX, uiY);
		}
	}

	//A pixel each side of it, where the picture has them.
	uiLeft = (x > 0) ? (uint16)(x - 1) : 0;
	uiRight = (x + uiWidth < VIDEO_TEST_WIDTH) ? (uint16)(x + uiWidth + 1) : VIDEO_TEST_WIDTH;
	for (uiY = (uint16)(y - 1); uiY <= y + uiHeight; uiY++)
	{
		if (!VideoTestGround(uiLeft, uiY, (uint16)(uiRight - uiLeft)))
		{
			return false;
		}
	}
	if ((KernalScreenAddImage(puiPixels, uiWidth, uiHeight, uiFlags, KERNAL_SCREEN_NO_PALETTE, &uiImage) != KERNAL_DEVICE_SUCCESS) ||
		(VideoTestBlitImage(uiImage, x, y, uiClip > 0, x + uiClip, y + uiClip, x + uiWidth - uiClip, y + uiHeight - uiClip) != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenRemoveImage(uiImage, NULL) != KERNAL_DEVICE_SUCCESS))
	{
		return false;
	}
	for (uiY = (uint16)(y - 1); uiY <= y + uiHeight; uiY++)
	{
		memset(auiExpected, VIDEO_TEST_GROUND, uiRight - uiLeft);
		if ((uiY >= y + uiClip) && (uiY < y + uiHeight - uiClip))
		{
			for (uiX = uiClip; uiX < uiWidth - uiClip; uiX++)
			{
				uiPixel = VideoTestImagePixel(uiX, (uint16)(uiY - y));
				if ((uiPixel != 0) || !(uiFlags & KERNAL_IMAGE_TRANSPARENT))
				{
					auiExpected[x + uiX - uiLeft] = uiPixel;
				}
			}
		}
		if (!VideoTestPixels(uiLeft, uiY, auiExpected, (uint16)(uiRight - uiLeft)))
		{
			return false;
		}
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// Images of several rows in each of two of the program's banks that aren't
// next to each other in main memory: the first bank ending with a row and
// in the middle of one, opaque and transparent, whole and clipped, as wide
// as the picture, and one of a row and of a column.  They are drawn over
// the row of the picture that is in two of main memory's banks (102: pixel
// 65536 is its 257th).
//
//////////////////////////////////////////////////////////////////////////
uint16 VideoTestImageRows(void)
{
	static const uint16	auiFlags[] = { 0, KERNAL_IMAGE_TRANSPARENT };
	uint8*				puiNext;
	uint16				i;

	if ((KernalMapBanks((void*)0xC00000, 1) != KERNAL_RESULT_SUCCESS) ||
		(KernalMapBanks((void*)0xC20000, 1) != KERNAL_RESULT_SUCCESS) ||
		(KernalMapBanks((void*)0xC10000, 1) != KERNAL_RESULT_SUCCESS))
	{
		return 1;
	}
	puiNext = (uint8*)0xC10000;
	for (i = 0; i < 2; i++)
	{
		if (!VideoTestImageRowsAt(puiNext - 200, 100, 5, auiFlags[i], 200, 100, 0) ||
			!VideoTestImageRowsAt(puiNext - 250, 100, 5, auiFlags[i], 200, 100, 0))
		{
			return 2;
		}
		if (!VideoTestImageRowsAt(puiNext - 300, 100, 7, auiFlags[i], 200, 99, 1) ||
			!VideoTestImageRowsAt(puiNext - 350, 100, 7, auiFlags[i], 200, 99, 2))
		{
			return 3;
		}
		if (!VideoTestImageRowsAt(puiNext - 2 * VIDEO_TEST_WIDTH, VIDEO_TEST_WIDTH, 4, auiFlags[i], 0, 100, 0) ||
			!VideoTestImageRowsAt(puiNext - 1000, VIDEO_TEST_WIDTH, 8, auiFlags[i], 0, 100, 0) ||
			!VideoTestImageRowsAt(puiNext - 1000, VIDEO_TEST_WIDTH, 5, auiFlags[i], 0, 100, 1))
		{
			return 4;
		}
		if (!VideoTestImageRowsAt(puiNext - 50, 100, 1, auiFlags[i], 200, 102, 0) ||
			!VideoTestImageRowsAt(puiNext - 3, 1, 6, auiFlags[i], 256, 100, 0))
		{
			return 5;
		}
	}
	return (KernalUnmapBanks((void*)0xC00000, 3) == KERNAL_RESULT_SUCCESS) ? 0 : 6;
}


//////////////////////////////////////////////////////////////////////////
//
// The image pixel drawn at uiDrawn of uiDrawnSize from uiSize: the nearest,
// ((2d + 1) x s) / 2n, counted from the end if bMirror.
//
//////////////////////////////////////////////////////////////////////////
//noinspection DuplicatedCode: the board's VideoScaledOffset, worked out by the test for itself to check it.
uint16 VideoTestNearest(uint16 uiDrawn, uint16 uiSize, uint16 uiDrawnSize, bool bMirror)
{
	uint16	uiAt;

	uiAt = (uint16)(((2 * (uint32)uiDrawn + 1) * uiSize) / (2 * (uint32)uiDrawnSize));
	return bMirror ? (uint16)(uiSize - 1 - uiAt) : uiAt;
}


//////////////////////////////////////////////////////////////////////////
//
// The image (uiImage, whose uiWidth by uiHeight pixels are puiPixels)
// blitted to (x, y) at uiDrawnWidth by uiDrawnHeight with uiFlags
// (KERNAL_BLIT_SCALED and the mirrors), clipped to the rectangle if bClip,
// onto the ground; then every pixel of its rectangle and a pixel around it
// is what it should be: the ground, or the image's nearest pixel where it
// is drawn (and, if bTransparent, isn't 0).
//
//////////////////////////////////////////////////////////////////////////
bool VideoTestScaledBlit(uint16 uiImage, const uint8* puiPixels, uint16 uiWidth, uint16 uiHeight, bool bTransparent, int16 x, int16 y, uint16 uiDrawnWidth, uint16 uiDrawnHeight, uint16 uiFlags, bool bClip, int16 iClipLeft, int16 iClipTop, int16 iClipRight, int16 iClipBottom)
{
	static uint8	auiExpected[VIDEO_TEST_WIDTH];
	SKernalBlit		sBlit;
	uint16			uiLength;
	uint16			uiPixel;
	int16			iX;
	int16			iY;
	uint16			i;

	uiLength = (uint16)(uiDrawnWidth + 2);
	for (iY = (int16)(y - 1); iY <= y + (int16)uiDrawnHeight; iY++)
	{
		if (!VideoTestGround((uint16)(x - 1), (uint16)iY, uiLength))
		{
			return false;
		}
	}

	memset(&sBlit, 0, sizeof(SKernalBlit));
	sBlit.uiImage = uiImage;
	sBlit.iX = x;
	sBlit.iY = y;
	sBlit.uiFlags = (uint16)(KERNAL_BLIT_IMAGE | uiFlags | (bClip ? KERNAL_BLIT_CLIP : 0));
	sBlit.iClipLeft = iClipLeft;
	sBlit.iClipTop = iClipTop;
	sBlit.iClipRight = iClipRight;
	sBlit.iClipBottom = iClipBottom;
	sBlit.uiWidth = uiDrawnWidth;
	sBlit.uiHeight = uiDrawnHeight;
	if (KernalScreenBlit(&sBlit) != KERNAL_DEVICE_SUCCESS)
	{
		return false;
	}

	for (iY = (int16)(y - 1); iY <= y + (int16)uiDrawnHeight; iY++)
	{
		for (i = 0; i < uiLength; i++)
		{
			iX = (int16)(x - 1 + i);
			auiExpected[i] = VIDEO_TEST_GROUND;
			if ((iX < x) || (iX >= x + (int16)uiDrawnWidth) || (iY < y) || (iY >= y + (int16)uiDrawnHeight))
			{
				continue;
			}
			if (bClip && ((iX < iClipLeft) || (iX >= iClipRight) || (iY < iClipTop) || (iY >= iClipBottom)))
			{
				continue;
			}
			uiPixel = puiPixels[(uint32)VideoTestNearest((uint16)(iY - y), uiHeight, uiDrawnHeight, (uiFlags & KERNAL_BLIT_MIRROR_Y) != 0) * uiWidth +
								VideoTestNearest((uint16)(iX - x), uiWidth, uiDrawnWidth, (uiFlags & KERNAL_BLIT_MIRROR_X) != 0)];
			if (!bTransparent || (uiPixel != 0))
			{
				auiExpected[i] = (uint8)uiPixel;
			}
		}
		if (!VideoTestPixels((uint16)(x - 1), (uint16)iY, auiExpected, uiLength))
		{
			return false;
		}
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// Scaled and mirrored blits of images (by the Graphics Board): with
// bGraphics, at 1:1, twice, half, odd sizes and mirrored, transparent,
// clipped, and with rows across two banks that aren't next to each other
// in main memory; refused with an SFT and a size of 0.  Without it,
// refused (KERNAL_DEVICE_NOT_FOUND).
//
//////////////////////////////////////////////////////////////////////////
//noinspection DuplicatedCode: the test's steps, each with a failure of its own.
uint16 VideoTestScaled(const uint8* puiOpaque, uint32 uiOpaqueSize, const uint8* puiTransparent, uint32 uiTransparentSize, bool bGraphics)
{
	static uint8	auiOpaquePixels[4 * 3];
	static uint8	auiTransparentPixels[4 * 4];
	SKernalBlit		sBlit;
	uint16			uiOpaqueImage;
	uint16			uiTransparentImage;
	uint16			uiCrossImage;
	uint8*			puiCross;
	uint16			i;

	if (!SFTImageUnpack(puiOpaque, uiOpaqueSize, auiOpaquePixels) ||
		!SFTImageUnpack(puiTransparent, uiTransparentSize, auiTransparentPixels) ||
		(SFTImageMake(puiOpaque, uiOpaqueSize, KERNAL_SCREEN_NO_PALETTE, &uiOpaqueImage) != KERNAL_DEVICE_SUCCESS) ||
		(SFTImageMake(puiTransparent, uiTransparentSize, KERNAL_SCREEN_NO_PALETTE, &uiTransparentImage) != KERNAL_DEVICE_SUCCESS))
	{
		return 1;
	}

	if (!bGraphics)
	{
		memset(&sBlit, 0, sizeof(SKernalBlit));
		sBlit.uiImage = uiOpaqueImage;
		sBlit.iX = 400;
		sBlit.iY = 200;
		sBlit.uiWidth = 8;
		sBlit.uiHeight = 6;
		sBlit.uiFlags = KERNAL_BLIT_IMAGE | KERNAL_BLIT_SCALED;
		if (KernalScreenBlit(&sBlit) != KERNAL_DEVICE_NOT_FOUND)
		{
			return 2;
		}
		sBlit.uiFlags = KERNAL_BLIT_IMAGE | KERNAL_BLIT_MIRROR_X;
		if (KernalScreenBlit(&sBlit) != KERNAL_DEVICE_NOT_FOUND)
		{
			return 3;
		}
	}
	else
	{
		if (!VideoTestScaledBlit(uiOpaqueImage, auiOpaquePixels, 4, 3, false, 400, 200, 4, 3, KERNAL_BLIT_SCALED, false, 0, 0, 0, 0) ||
			!VideoTestScaledBlit(uiOpaqueImage, auiOpaquePixels, 4, 3, false, 410, 200, 8, 6, KERNAL_BLIT_SCALED, false, 0, 0, 0, 0) ||
			!VideoTestScaledBlit(uiOpaqueImage, auiOpaquePixels, 4, 3, false, 425, 200, 2, 2, KERNAL_BLIT_SCALED, false, 0, 0, 0, 0) ||
			!VideoTestScaledBlit(uiOpaqueImage, auiOpaquePixels, 4, 3, false, 430, 200, 7, 5, KERNAL_BLIT_SCALED, false, 0, 0, 0, 0) ||
			!VideoTestScaledBlit(uiOpaqueImage, auiOpaquePixels, 4, 3, false, 445, 200, 4, 3, KERNAL_BLIT_MIRROR_X, false, 0, 0, 0, 0) ||
			!VideoTestScaledBlit(uiOpaqueImage, auiOpaquePixels, 4, 3, false, 455, 200, 6, 4, KERNAL_BLIT_SCALED | KERNAL_BLIT_MIRROR_X | KERNAL_BLIT_MIRROR_Y, false, 0, 0, 0, 0))
		{
			return 4;
		}
		if (!VideoTestScaledBlit(uiTransparentImage, auiTransparentPixels, 4, 4, true, 470, 200, 8, 8, KERNAL_BLIT_SCALED, false, 0, 0, 0, 0) ||
			!VideoTestScaledBlit(uiTransparentImage, auiTransparentPixels, 4, 4, true, 485, 200, 5, 3, KERNAL_BLIT_SCALED | KERNAL_BLIT_MIRROR_Y, false, 0, 0, 0, 0))
		{
			return 5;
		}
		if (!VideoTestScaledBlit(uiOpaqueImage, auiOpaquePixels, 4, 3, false, 500, 200, 8, 6, KERNAL_BLIT_SCALED, true, 502, 201, 506, 205) ||
			!VideoTestScaledBlit(uiOpaqueImage, auiOpaquePixels, 4, 3, false, 515, 200, 9, 6, KERNAL_BLIT_SCALED | KERNAL_BLIT_MIRROR_X, true, 510, 199, 519, 203))
		{
			return 6;
		}

		//Rows across banks: $C0 and $C1 aren't next to each other in main memory ($C2 was mapped between them), and the
		//image's rows start two bytes before $C1.
		if ((KernalMapBanks((void*)0xC00000, 1) != KERNAL_RESULT_SUCCESS) ||
			(KernalMapBanks((void*)0xC20000, 1) != KERNAL_RESULT_SUCCESS) ||
			(KernalMapBanks((void*)0xC10000, 1) != KERNAL_RESULT_SUCCESS))
		{
			return 7;
		}
		puiCross = (uint8*)0xC0FFFE;
		for (i = 0; i < 8; i++)
		{
			puiCross[i] = (uint8)(0xD1 + i);
		}
		if ((KernalScreenAddImage(puiCross, 4, 2, 0, KERNAL_SCREEN_NO_PALETTE, &uiCrossImage) != KERNAL_DEVICE_SUCCESS) ||
			!VideoTestScaledBlit(uiCrossImage, puiCross, 4, 2, false, 400, 220, 8, 4, KERNAL_BLIT_SCALED, false, 0, 0, 0, 0) ||
			!VideoTestScaledBlit(uiCrossImage, puiCross, 4, 2, false, 415, 220, 7, 3, KERNAL_BLIT_SCALED | KERNAL_BLIT_MIRROR_X, false, 0, 0, 0, 0) ||
			!VideoTestScaledBlit(uiCrossImage, puiCross, 4, 2, false, 430, 220, 8, 4, KERNAL_BLIT_SCALED, true, 431, 221, 435, 223) ||
			(KernalScreenRemoveImage(uiCrossImage, NULL) != KERNAL_DEVICE_SUCCESS) ||
			(KernalUnmapBanks((void*)0xC00000, 3) != KERNAL_RESULT_SUCCESS))
		{
			return 8;
		}

		//Refused: a size of 0, and an SFT.
		memset(&sBlit, 0, sizeof(SKernalBlit));
		sBlit.uiImage = uiOpaqueImage;
		sBlit.iX = 400;
		sBlit.iY = 240;
		sBlit.uiWidth = 0;
		sBlit.uiHeight = 6;
		sBlit.uiFlags = KERNAL_BLIT_IMAGE | KERNAL_BLIT_SCALED;
		if (KernalScreenBlit(&sBlit) != KERNAL_DEVICE_BAD_ARGUMENT)
		{
			return 9;
		}
		sBlit.uiImage = (uint32)puiOpaque;
		sBlit.uiSize = uiOpaqueSize;
		sBlit.uiWidth = 8;
		sBlit.uiFlags = KERNAL_BLIT_SCALED;
		if (KernalScreenBlit(&sBlit) != KERNAL_DEVICE_BAD_ARGUMENT)
		{
			return 10;
		}
	}

	if ((SFTImageFree(uiOpaqueImage) != KERNAL_DEVICE_SUCCESS) || (SFTImageFree(uiTransparentImage) != KERNAL_DEVICE_SUCCESS))
	{
		return 11;
	}
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// The palettes, with the picture and palettes 1 and 2 held: only a held
// palette is given back or changed; the lowest free is given; direct
// colour leaves the 15 under its ramp to give, and can't start while one
// of the ramp's is held; a direct pixel is its index and its palette
// number, beside a palette's pixel; a direct colour image's blit draws
// both; a change of mode keeps the palettes.
// It leaves 1 and 2 held, direct colour off and no palette set.
//
//////////////////////////////////////////////////////////////////////////
uint16 VideoTestPalettes(void)
{
	//A direct colour image's planes: six pixels' low bytes, then their high: direct pixels, and one of palette 1's.
	static const uint8	auiDirect[12] = { 0x25, 0xFF, 0x00, 0x1F, 0xE0, 0x33,   0x36, 0x7F, 0x10, 0x10, 0x13, 0x01 };
	SKernalBlit	sBlit;
	uint32		uiAt;
	uint16		uiPalette;
	uint16		uiPixel;
	uint16		uiImage;
	uint16		i;
	uint8		auiRead[4];
	uint8		auiRow[4];

	if ((KernalScreenReleasePalette(3) != KERNAL_DEVICE_BAD_HANDLE) ||
		(KernalScreenReleasePalette(KERNAL_SCREEN_WINDOW_PALETTE) != KERNAL_DEVICE_BAD_HANDLE) ||
		(KernalScreenReleasePalette(KERNAL_SCREEN_NUM_PALETTES) != KERNAL_DEVICE_BAD_HANDLE) ||
		(KernalScreenReleasePalette(1) != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenSetColours(1, gauiVideoTestColours) != KERNAL_DEVICE_BAD_HANDLE) ||
		(KernalScreenRequestPalette(&uiPalette) != KERNAL_DEVICE_SUCCESS) || (uiPalette != 1))
	{
		return 1;
	}

	//Direct colour: 3 to 15 are left to give.
	if ((KernalScreenStartDirect() != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenStartDirect() != KERNAL_DEVICE_SUCCESS))
	{
		return 2;
	}
	for (i = 3; i < KERNAL_SCREEN_DIRECT_PALETTE; i++)
	{
		if ((KernalScreenRequestPalette(&uiPalette) != KERNAL_DEVICE_SUCCESS) || (uiPalette != i))
		{
			return 3;
		}
	}
	if (KernalScreenRequestPalette(&uiPalette) != KERNAL_DEVICE_NO_HANDLES)
	{
		return 4;
	}

	//A direct pixel in the last row, and a pixel of palette 2 after it.
	uiAt = (uint32)(VIDEO_TEST_HEIGHT - 1) * VIDEO_TEST_WIDTH + 600;
	uiPixel = KERNAL_SCREEN_PIXEL(5, 17, 9);
	if ((uiPixel != 0x3625) || (KERNAL_SCREEN_RGB(255, 255, 255) != 0x7FFF) || (KERNAL_SCREEN_PIXEL(0, 0, 0) != (KERNAL_SCREEN_DIRECT_PALETTE << 8)) ||
		(KernalScreenSetPalette(KERNAL_SCREEN_NO_PALETTE) != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenWrite(uiAt, &uiPixel, 1) != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenWriteNumbers(uiAt, (uint8*)&uiPixel + 1, 1) != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenSetPalette(2) != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenWrite(uiAt + 1, &uiPixel, 1) != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenSetPalette(KERNAL_SCREEN_NO_PALETTE) != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenRead(uiAt, &auiRead[0], 2) != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenReadNumbers(uiAt, &auiRead[2], 2) != KERNAL_DEVICE_SUCCESS) ||
		(auiRead[0] != 0x25) || (auiRead[1] != 0x25) || (auiRead[2] != 0x36) || (auiRead[3] != 2) ||
		(KernalScreenWriteNumbers(VIDEO_BOARD_FRAME_SIZE, auiRead, 1) != KERNAL_DEVICE_BAD_ARGUMENT) ||
		(KernalScreenReadNumbers(VIDEO_BOARD_FRAME_SIZE - 1, auiRead, 2) != KERNAL_DEVICE_BAD_ARGUMENT))
	{
		return 5;
	}

	//A direct colour image of 3 by 2, its two planes one after the other, drawn at (300, 200) while palette 2 is set:
	//each pixel is its own palette number's, and palette 2 is still the one set after it.  Off the picture's left by
	//one, its second column is the first drawn.  It isn't transparent, scaled or mirrored.
	uiAt = (uint32)200 * VIDEO_TEST_WIDTH + 300;
	memset(&sBlit, 0, sizeof(SKernalBlit));
	sBlit.iX = 300;
	sBlit.iY = 200;
	sBlit.uiFlags = KERNAL_BLIT_IMAGE;
	if ((KernalScreenAddImage(auiDirect, 3, 2, KERNAL_IMAGE_DIRECT | 0x0004, KERNAL_SCREEN_NO_PALETTE, &uiImage) != KERNAL_DEVICE_BAD_ARGUMENT) ||
		(KernalScreenAddImage(auiDirect, 3, 2, KERNAL_IMAGE_DIRECT, KERNAL_SCREEN_NO_PALETTE, &uiImage) != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenSetPalette(2) != KERNAL_DEVICE_SUCCESS))
	{
		return 9;
	}
	sBlit.uiImage = uiImage;
	if ((KernalScreenBlit(&sBlit) != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenRead(uiAt, auiRow, 3) != KERNAL_DEVICE_SUCCESS) || (memcmp(auiRow, &auiDirect[0], 3) != 0) ||
		(KernalScreenRead(uiAt + VIDEO_TEST_WIDTH, auiRow, 3) != KERNAL_DEVICE_SUCCESS) || (memcmp(auiRow, &auiDirect[3], 3) != 0) ||
		(KernalScreenReadNumbers(uiAt, auiRow, 3) != KERNAL_DEVICE_SUCCESS) || (memcmp(auiRow, &auiDirect[6], 3) != 0) ||
		(KernalScreenReadNumbers(uiAt + VIDEO_TEST_WIDTH, auiRow, 3) != KERNAL_DEVICE_SUCCESS) || (memcmp(auiRow, &auiDirect[9], 3) != 0) ||
		(KernalScreenWrite(uiAt + 3, auiDirect, 1) != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenReadNumbers(uiAt + 3, auiRow, 1) != KERNAL_DEVICE_SUCCESS) || (auiRow[0] != 2))
	{
		return 10;
	}
	sBlit.iX = -1;
	sBlit.iY = 210;
	uiAt = (uint32)210 * VIDEO_TEST_WIDTH;
	if ((KernalScreenBlit(&sBlit) != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenRead(uiAt, auiRow, 2) != KERNAL_DEVICE_SUCCESS) || (memcmp(auiRow, &auiDirect[1], 2) != 0) ||
		(KernalScreenReadNumbers(uiAt + VIDEO_TEST_WIDTH, auiRow, 2) != KERNAL_DEVICE_SUCCESS) || (memcmp(auiRow, &auiDirect[10], 2) != 0))
	{
		return 11;
	}
	sBlit.uiFlags = KERNAL_BLIT_IMAGE | KERNAL_BLIT_MIRROR_X;
	if ((KernalScreenBlit(&sBlit) != KERNAL_DEVICE_BAD_ARGUMENT) ||
		(KernalScreenRemoveImage(uiImage, NULL) != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenAddImage(auiDirect, 3, 2, KERNAL_IMAGE_DIRECT | KERNAL_IMAGE_TRANSPARENT, KERNAL_SCREEN_NO_PALETTE, &uiImage) != KERNAL_DEVICE_SUCCESS))
	{
		return 12;
	}
	sBlit.uiImage = uiImage;
	sBlit.uiFlags = KERNAL_BLIT_IMAGE;
	if ((KernalScreenBlit(&sBlit) != KERNAL_DEVICE_BAD_ARGUMENT) ||
		(KernalScreenRemoveImage(uiImage, NULL) != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenSetPalette(KERNAL_SCREEN_NO_PALETTE) != KERNAL_DEVICE_SUCCESS))
	{
		return 13;
	}

	//Off, the next free is the ramp's first, and direct colour can't start while it is held.
	if ((KernalScreenStopDirect() != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenRequestPalette(&uiPalette) != KERNAL_DEVICE_SUCCESS) || (uiPalette != KERNAL_SCREEN_DIRECT_PALETTE) ||
		(KernalScreenStartDirect() != KERNAL_DEVICE_IN_USE) ||
		(KernalScreenReleasePalette(KERNAL_SCREEN_DIRECT_PALETTE) != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenStartDirect() != KERNAL_DEVICE_SUCCESS))
	{
		return 6;
	}

	//A mode set again keeps the palettes and direct colour.
	if ((KernalScreenSetMode(KERNAL_SCREEN_640_480) != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenRequestPalette(&uiPalette) != KERNAL_DEVICE_NO_HANDLES) ||
		(KernalScreenSetColours(1, gauiVideoTestColours) != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenSetPalette(KERNAL_SCREEN_NO_PALETTE) != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenStopDirect() != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenStopDirect() != KERNAL_DEVICE_SUCCESS))
	{
		return 7;
	}
	for (i = 3; i < KERNAL_SCREEN_DIRECT_PALETTE; i++)
	{
		if (KernalScreenReleasePalette(i) != KERNAL_DEVICE_SUCCESS)
		{
			return 8;
		}
	}
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// uiWidth by uiHeight pixels filled from (x, y), which is 1 or more from
// the picture's edges: all of them are, and the ground is left a pixel
// each side of them, above them and below them.
//
//////////////////////////////////////////////////////////////////////////
bool VideoTestFillAt(uint16 x, uint16 y, uint16 uiWidth, uint16 uiHeight, uint8 uiValue)
{
	static uint8	auiExpected[VIDEO_TEST_WIDTH];
	uint16			uiY;
	bool			bFilled;

	for (uiY = (uint16)(y - 1); uiY <= y + uiHeight; uiY++)
	{
		if (!VideoTestGround((uint16)(x - 1), uiY, (uint16)(uiWidth + 2)))
		{
			return false;
		}
	}
	if (KernalScreenFill(x, y, uiWidth, uiHeight, uiValue, false) != KERNAL_DEVICE_SUCCESS)
	{
		return false;
	}
	for (uiY = (uint16)(y - 1); uiY <= y + uiHeight; uiY++)
	{
		bFilled = (uiY >= y) && (uiY < y + uiHeight);
		memset(auiExpected, bFilled ? uiValue : VIDEO_TEST_GROUND, uiWidth + 2);
		auiExpected[0] = VIDEO_TEST_GROUND;
		auiExpected[uiWidth + 1] = VIDEO_TEST_GROUND;
		if (!VideoTestPixels((uint16)(x - 1), uiY, auiExpected, (uint16)(uiWidth + 2)))
		{
			return false;
		}
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// Fills, with the picture and palette 2 held: a rectangle's pixels are
// the pixel's low byte with the palette set, or with a direct fill both
// its bytes; what is outside the picture isn't drawn; rows of the
// picture's whole width are one run.  And a copy and a fill in the
// program's own memory, each more than one of a board's copies.  It
// leaves no palette set.
//
//////////////////////////////////////////////////////////////////////////
uint16 VideoTestFills(void)
{
	static const uint8	auiFilled[8] = { 0x77, 0x55, 0x55, 0x55, 0x55, 0x55, 0x55, 0x77 };
	static const uint8	auiGround[8] = { 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77 };
	static const uint8	auiDirect[5] = { 0x77, 0x25, 0x25, 0x25, 0x77 };
	static const uint8	auiEdge[4] = { 0x66, 0x66, 0x77, 0x77 };
	uint32	uiAt;
	uint16	i;
	uint8	auiRow[4];

	for (i = 300; i < 303; i++)
	{
		if (!VideoTestGround(399, i, 8))
		{
			return 1;
		}
	}
	uiAt = (uint32)300 * VIDEO_TEST_WIDTH + 400;
	if ((KernalScreenSetPalette(2) != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenFill(400, 300, 6, 2, 0x0155, false) != KERNAL_DEVICE_SUCCESS) ||
		!VideoTestPixels(399, 300, auiFilled, 8) || !VideoTestPixels(399, 301, auiFilled, 8) || !VideoTestPixels(399, 302, auiGround, 8) ||
		(KernalScreenReadNumbers(uiAt, auiRow, 1) != KERNAL_DEVICE_SUCCESS) || (auiRow[0] != 2) ||
		(KernalScreenReadNumbers(uiAt + VIDEO_TEST_WIDTH + 5, auiRow, 1) != KERNAL_DEVICE_SUCCESS) || (auiRow[0] != 2))
	{
		return 2;
	}

	//A direct fill of three pixels in the row below, whatever palette is set: and that is still set after it.
	uiAt = (uint32)302 * VIDEO_TEST_WIDTH + 400;
	if ((KernalScreenFill(400, 302, 3, 1, KERNAL_SCREEN_PIXEL(5, 17, 9), true) != KERNAL_DEVICE_SUCCESS) ||
		!VideoTestPixels(399, 302, auiDirect, 5) ||
		(KernalScreenReadNumbers(uiAt, auiRow, 3) != KERNAL_DEVICE_SUCCESS) || (auiRow[0] != 0x36) || (auiRow[1] != 0x36) || (auiRow[2] != 0x36) ||
		(KernalScreenWrite(uiAt + 3, auiFilled, 1) != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenReadNumbers(uiAt + 3, auiRow, 1) != KERNAL_DEVICE_SUCCESS) || (auiRow[0] != 2))
	{
		return 3;
	}

	//Off the left, off the picture, and of no size.
	if (!VideoTestGround(0, 310, 4) ||
		(KernalScreenFill(-4, 310, 6, 1, 0x66, false) != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenFill(VIDEO_TEST_WIDTH, 310, 5, 5, 0x11, false) != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenFill(0, VIDEO_TEST_HEIGHT, 5, 5, 0x11, false) != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenFill(2, 310, 0, 5, 0x11, false) != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenFill(2, 310, 5, 0, 0x11, false) != KERNAL_DEVICE_SUCCESS) ||
		!VideoTestPixels(0, 310, auiEdge, 4))
	{
		return 4;
	}

	//Two rows of the picture's whole width, and the row after them left.
	if (!VideoTestGround(0, 322, 8) ||
		(KernalScreenFill(-10, 320, VIDEO_TEST_WIDTH + 20, 2, 0x44, false) != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenRead((uint32)320 * VIDEO_TEST_WIDTH, auiRow, 1) != KERNAL_DEVICE_SUCCESS) || (auiRow[0] != 0x44) ||
		(KernalScreenRead((uint32)321 * VIDEO_TEST_WIDTH - 1, auiRow, 2) != KERNAL_DEVICE_SUCCESS) || (auiRow[0] != 0x44) || (auiRow[1] != 0x44) ||
		(KernalScreenRead((uint32)322 * VIDEO_TEST_WIDTH - 1, auiRow, 1) != KERNAL_DEVICE_SUCCESS) || (auiRow[0] != 0x44) ||
		(KernalScreenRead((uint32)320 * VIDEO_TEST_WIDTH - 1, auiRow, 1) != KERNAL_DEVICE_SUCCESS) || (auiRow[0] == 0x44) ||
		!VideoTestPixels(0, 322, auiGround, 8) ||
		(KernalScreenSetPalette(KERNAL_SCREEN_NO_PALETTE) != KERNAL_DEVICE_SUCCESS))
	{
		return 5;
	}

	//Many rows, one row and one column, over the row that is in two of main memory's banks (102), each of another colour
	//than the last.
	if (!VideoTestFillAt(200, 99, 300, 8, 0x5B) || !VideoTestFillAt(1, 100, VIDEO_TEST_WIDTH - 2, 5, 0x31) ||
		!VideoTestFillAt(200, 102, 300, 1, 0x62) || !VideoTestFillAt(256, 98, 1, 9, 0x13) || !VideoTestFillAt(230, 101, 40, 2, 0))
	{
		return 10;
	}

	//The program's own memory: a copy, then a fill inside it, with what is each side of them left.
	for (i = 0; i < VIDEO_TEST_COPY_SIZE; i++)
	{
		gauiVideoTestFrom[i] = (uint8)(i * 7 + 1);
	}
	memset(gauiVideoTestTo, 0xEE, sizeof(gauiVideoTestTo));
	if ((KernalScreenCopyMemory(&gauiVideoTestTo[1], gauiVideoTestFrom, VIDEO_TEST_COPY_SIZE) != KERNAL_DEVICE_SUCCESS) ||
		(memcmp(&gauiVideoTestTo[1], gauiVideoTestFrom, VIDEO_TEST_COPY_SIZE) != 0) ||
		(gauiVideoTestTo[0] != 0xEE) || (gauiVideoTestTo[VIDEO_TEST_COPY_SIZE + 1] != 0xEE))
	{
		return 6;
	}
	if ((KernalScreenFillMemory(&gauiVideoTestTo[2], 0x5C, VIDEO_TEST_COPY_SIZE - 2) != KERNAL_DEVICE_SUCCESS) ||
		(gauiVideoTestTo[0] != 0xEE) || (gauiVideoTestTo[1] != gauiVideoTestFrom[0]) ||
		(gauiVideoTestTo[VIDEO_TEST_COPY_SIZE] != gauiVideoTestFrom[VIDEO_TEST_COPY_SIZE - 1]) || (gauiVideoTestTo[VIDEO_TEST_COPY_SIZE + 1] != 0xEE))
	{
		return 7;
	}
	for (i = 2; i < VIDEO_TEST_COPY_SIZE; i++)
	{
		if (gauiVideoTestTo[i] != 0x5C)
		{
			return 8;
		}
	}
	if ((KernalScreenCopyMemory((void*)0xC00000, gauiVideoTestFrom, 4) != KERNAL_DEVICE_BAD_ARGUMENT) ||
		(KernalScreenCopyMemory(gauiVideoTestTo, (void*)0xC00000, 4) != KERNAL_DEVICE_BAD_ARGUMENT) ||
		(KernalScreenFillMemory((void*)0xC00000, 0, 4) != KERNAL_DEVICE_BAD_ARGUMENT) ||
		(KernalScreenCopyMemory(gauiVideoTestTo, gauiVideoTestFrom, 0) != KERNAL_DEVICE_SUCCESS) ||
		(gauiVideoTestTo[0] != 0xEE))
	{
		return 9;
	}
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// The screen's calls.  The picture is this program's from when it sets a
// mode until it sets text: the kernal has the Video Board meanwhile, and
// lets it go after (the console isn't on it).  Blits: an opaque and a
// transparent image, whole, off each edge of the picture and through a
// clip rectangle; and what isn't an image.  Then images, and scaled blits
// (which need a Graphics Board: bGraphics says whether there is one); the
// palettes and direct colour (VideoTestPalettes), and fills
// (VideoTestFills).  With bGraphics it is
// left with the picture, in 320 by 240 and holding two palettes, for the
// kernal to take back when the program ends.
//
//////////////////////////////////////////////////////////////////////////
uint16 VideoTestScreen(bool bGraphics)
{
	//noinspection DuplicatedCode: the rows each test expects of its picture.
	static const uint8	auiOpaque0[] = { 0x77, 0x01, 0x02, 0x03, 0x04, 0x77 };
	static const uint8	auiOpaque1[] = { 0x77, 0x05, 0x06, 0x07, 0x08, 0x77 };
	static const uint8	auiOpaque2[] = { 0x77, 0x09, 0x0A, 0x0B, 0x0C, 0x77 };
	static const uint8	auiGround[] = { 0x77, 0x77, 0x77, 0x77, 0x77, 0x77 };
	static const uint8	auiClear0[] = { 0x77, 0x77, 0xA1, 0xA2, 0x77, 0x77 };
	static const uint8	auiClear2[] = { 0x77, 0xA3, 0x77, 0x77, 0xA4, 0x77 };
	static const uint8	auiCorner0[] = { 0x07, 0x08, 0x77 };
	static const uint8	auiCorner1[] = { 0x0B, 0x0C, 0x77 };
	static const uint8	auiLast[] = { 0x77, 0x01, 0x02, 0x77 };
	static const uint8	auiClip1[] = { 0x77, 0x06, 0x07, 0x77, 0x77 };
	static const uint8	auiLeft0[] = { 0xA2, 0x77, 0x77 };
	static const uint8	auiLeft2[] = { 0x77, 0xA4, 0x77 };
	const uint8*	puiOpaque;
	const uint8*	puiTransparent;
	uint32			uiOpaqueSize;
	uint32			uiTransparentSize;
	uint32			uiSize;
	const SSFTPalette*	psPalette;
	const uint8*	puiColours;
	SKernalBlit		sBlit;
	uint16			uiResult;
	uint16			uiHandle;
	uint16			uiWidth;
	uint16			uiHeight;
	uint16			uiFirst;
	uint16			uiSecond;
	uint16			y;

	//Nothing but a mode before there is one; then the picture's size, and the board is the kernal's.
	if ((KernalScreenFlip() != KERNAL_DEVICE_NOT_OPEN) ||
		(KernalScreenSetText() != KERNAL_DEVICE_NOT_OPEN) ||
		(KernalScreenSetMode(KERNAL_SCREEN_NUM_MODES) != KERNAL_DEVICE_BAD_ARGUMENT) ||
		(KernalScreenSetMode(KERNAL_SCREEN_640_480) != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenGetSize(&uiWidth, &uiHeight) != KERNAL_DEVICE_SUCCESS) || (uiWidth != VIDEO_TEST_WIDTH) || (uiHeight != VIDEO_TEST_HEIGHT) ||
		(KernalDeviceOpen(VIDEO_BOARD_MANUFACTURER, VIDEO_BOARD_NAME, 0, VIDEO_BOARD_PIXELS, &uiHandle) != KERNAL_DEVICE_IN_USE))
	{
		return 15;
	}

	//The images are where they should be in their container.
	puiOpaque = (const uint8*)SFTContainedImage(gauiVideoTestImages, sizeof(gauiVideoTestImages), 0, &uiOpaqueSize);
	puiTransparent = (const uint8*)SFTContainedImage(gauiVideoTestImages, sizeof(gauiVideoTestImages), 1, &uiTransparentSize);
	psPalette = SFTContainedPalette(gauiVideoTestImages, sizeof(gauiVideoTestImages), 1);
	if ((puiOpaque != &gauiVideoTestImages[VIDEO_TEST_OPAQUE]) || (uiOpaqueSize != VIDEO_TEST_OPAQUE_SIZE) ||
		(puiTransparent != &gauiVideoTestImages[VIDEO_TEST_TRANSPARENT]) || (uiTransparentSize != VIDEO_TEST_TRANSPARENT_SIZE) ||
		(SFTContainedImage(gauiVideoTestImages, sizeof(gauiVideoTestImages), 2, &uiSize) != NULL) ||
		(SFTContainedImage(gauiVideoTestWide, sizeof(gauiVideoTestWide), 0, &uiSize) != NULL) ||
		(SFTContainedPalette(gauiVideoTestImages, sizeof(gauiVideoTestImages), 0) != NULL) ||
		((const uint8*)psPalette != &gauiVideoTestImages[VIDEO_TEST_PALETTE]) ||
		(psPalette->uiHash != VIDEO_TEST_PALETTE_HASH) || (SFTPaletteHash(psPalette) != VIDEO_TEST_PALETTE_HASH) ||
		!SFTIsRecord(puiOpaque, uiOpaqueSize, SFT_TYPE_OPAQUE) || SFTIsRecord(puiOpaque, uiOpaqueSize, SFT_TYPE_TRANSPARENT) ||
		SFTIsRecord(gauiVideoTestOldImage, sizeof(gauiVideoTestOldImage), SFT_TYPE_OPAQUE))
	{
		return 1;
	}

	//The colours a pixel's bits are: $FF white, $07 red, $38 green, $C0 blue, $49 a dark grey.  The palette's hash is
	//SFT_COLOURS_HASH.
	SFTColours(gauiVideoTestColours);
	puiColours = &gauiVideoTestColours[sizeof(SSFTPalette)];
	if ((puiColours[0xFF] != 0xFF) || (puiColours[0x07] != 0xFF) || (puiColours[0x38] != 0) || (puiColours[0x49] != 0x24) ||
		(puiColours[256 + 0x38] != 0xFF) || (puiColours[256 + 0x07] != 0) || (puiColours[256 + 0x49] != 0x24) ||
		(puiColours[512 + 0xC0] != 0xFF) || (puiColours[512 + 0x49] != 0x55) || (puiColours[512 + 0x3F] != 0) ||
		(SFTPaletteHash((const SSFTPalette*)gauiVideoTestColours) != SFT_COLOURS_HASH))
	{
		return 14;
	}

	//Whole, with the ground around them.
	for (y = 50; y < 56; y++)
	{
		if (!VideoTestGround(100, y, 6) || !VideoTestGround(110, y, 6))
		{
			return 2;
		}
	}
	if ((VideoTestBlitAt(puiOpaque, uiOpaqueSize, 101, 51) != KERNAL_DEVICE_SUCCESS) ||
		!VideoTestPixels(100, 50, auiGround, 6) ||
		!VideoTestPixels(100, 51, auiOpaque0, 6) ||
		!VideoTestPixels(100, 52, auiOpaque1, 6) ||
		!VideoTestPixels(100, 53, auiOpaque2, 6) ||
		!VideoTestPixels(100, 54, auiGround, 6))
	{
		return 3;
	}
	if ((VideoTestBlitAt(puiTransparent, uiTransparentSize, 111, 51) != KERNAL_DEVICE_SUCCESS) ||
		!VideoTestPixels(110, 50, auiGround, 6) ||
		!VideoTestPixels(110, 51, auiClear0, 6) ||
		!VideoTestPixels(110, 52, auiGround, 6) ||
		!VideoTestPixels(110, 53, auiClear2, 6) ||
		!VideoTestPixels(110, 54, auiGround, 6) ||
		!VideoTestPixels(110, 55, auiGround, 6))
	{
		return 4;
	}

	//Off the top left, and off the bottom right (the row after the picture's last isn't drawn on).
	if (!VideoTestGround(0, 0, 6) || !VideoTestGround(0, 1, 6) || !VideoTestGround(0, 2, 6) ||
		!VideoTestGround(VIDEO_TEST_WIDTH - 3, VIDEO_TEST_HEIGHT - 1, 3 + 6))
	{
		return 5;
	}
	if ((VideoTestBlitAt(puiOpaque, uiOpaqueSize, -2, -1) != KERNAL_DEVICE_SUCCESS) ||
		!VideoTestPixels(0, 0, auiCorner0, 3) ||
		!VideoTestPixels(0, 1, auiCorner1, 3) ||
		!VideoTestPixels(0, 2, auiGround, 3))
	{
		return 6;
	}
	if ((VideoTestBlitAt(puiOpaque, uiOpaqueSize, VIDEO_TEST_WIDTH - 2, VIDEO_TEST_HEIGHT - 1) != KERNAL_DEVICE_SUCCESS) ||
		!VideoTestPixels(VIDEO_TEST_WIDTH - 3, VIDEO_TEST_HEIGHT - 1, auiLast, 3) ||
		!VideoTestPixels(0, VIDEO_TEST_HEIGHT, auiGround, 6))
	{
		return 7;
	}
	if ((VideoTestBlitAt(puiOpaque, uiOpaqueSize, VIDEO_TEST_WIDTH, 0) != KERNAL_DEVICE_SUCCESS) ||
		(VideoTestBlitAt(puiOpaque, uiOpaqueSize, 0, VIDEO_TEST_HEIGHT) != KERNAL_DEVICE_SUCCESS) ||
		(VideoTestBlitAt(puiTransparent, uiTransparentSize, -4, -4) != KERNAL_DEVICE_SUCCESS) ||
		!VideoTestPixels(0, VIDEO_TEST_HEIGHT, auiGround, 6) ||
		!VideoTestPixels(0, 2, auiGround, 3))
	{
		return 8;
	}

	//A transparent image off the left: its first row's second pixel and its third row's last are left.
	for (y = 20; y < 24; y++)
	{
		if (!VideoTestGround(0, y, 3))
		{
			return 9;
		}
	}
	if ((VideoTestBlitAt(puiTransparent, uiTransparentSize, -2, 20) != KERNAL_DEVICE_SUCCESS) ||
		!VideoTestPixels(0, 20, auiLeft0, 3) ||
		!VideoTestPixels(0, 21, auiGround, 3) ||
		!VideoTestPixels(0, 22, auiLeft2, 3) ||
		!VideoTestPixels(0, 23, auiGround, 3))
	{
		return 10;
	}

	//Through a clip rectangle that has only the middle row's middle two pixels.
	for (y = 100; y < 103; y++)
	{
		if (!VideoTestGround(200, y, 5))
		{
			return 11;
		}
	}
	memset(&sBlit, 0, sizeof(SKernalBlit));
	sBlit.uiImage = (uint32)puiOpaque;
	sBlit.uiSize = uiOpaqueSize;
	sBlit.iX = 200;
	sBlit.iY = 100;
	sBlit.uiFlags = KERNAL_BLIT_CLIP;
	sBlit.iClipLeft = 201;
	sBlit.iClipTop = 101;
	sBlit.iClipRight = 203;
	sBlit.iClipBottom = 102;
	if ((KernalScreenBlit(&sBlit) != KERNAL_DEVICE_SUCCESS) ||
		!VideoTestPixels(200, 100, auiGround, 5) ||
		!VideoTestPixels(200, 101, auiClip1, 5) ||
		!VideoTestPixels(200, 102, auiGround, 5))
	{
		return 12;
	}

	//What isn't an image, is cut short or has a run outside it; a unit that isn't a picture; no blit at all.
	if ((VideoTestBlitAt(gauiVideoTestImages, sizeof(gauiVideoTestImages), 300, 300) != KERNAL_DEVICE_BAD_ARGUMENT) ||
		(VideoTestBlitAt(puiOpaque, 5, 300, 300) != KERNAL_DEVICE_BAD_ARGUMENT) ||
		(VideoTestBlitAt(puiOpaque, uiOpaqueSize - 1, 300, 300) != KERNAL_DEVICE_BAD_ARGUMENT) ||
		(VideoTestBlitAt(puiTransparent, uiTransparentSize - 1, 300, 300) != KERNAL_DEVICE_BAD_ARGUMENT) ||
		(VideoTestBlitAt(puiTransparent, 6 + 2 + 1, 300, 300) != KERNAL_DEVICE_BAD_ARGUMENT) ||
		(VideoTestBlitAt(gauiVideoTestTall, sizeof(gauiVideoTestTall), 300, 300) != KERNAL_DEVICE_BAD_ARGUMENT) ||
		(VideoTestBlitAt(gauiVideoTestWide, sizeof(gauiVideoTestWide), 300, 300) != KERNAL_DEVICE_BAD_ARGUMENT) ||
		(VideoTestBlitAt(gauiVideoTestOldImage, sizeof(gauiVideoTestOldImage), 300, 300) != KERNAL_DEVICE_BAD_ARGUMENT) ||
		(VideoTestBlitAt((const void*)0xF00000, 100, 300, 300) != KERNAL_DEVICE_BAD_ARGUMENT) ||
		(KernalScreenBlit((const SKernalBlit*)0xF00000) != KERNAL_DEVICE_BAD_ARGUMENT))
	{
		return 13;
	}

	//Images.
	uiResult = VideoTestImages(puiOpaque, uiOpaqueSize, puiTransparent, uiTransparentSize);
	if (uiResult != 0)
	{
		return 20 + uiResult;
	}
	uiResult = VideoTestImageRows();
	if (uiResult != 0)
	{
		return 90 + uiResult;
	}
	uiResult = VideoTestScaled(puiOpaque, uiOpaqueSize, puiTransparent, uiTransparentSize, bGraphics);
	if (uiResult != 0)
	{
		return 40 + uiResult;
	}

	//A palette's colours, the palette drawn with, and the frames flipped; then the picture is given back.
	//Palette 2 all SFTColours' but the container's palette's four colours at $A1 (TestHCP65KernalVideo looks).
	//The window palette is the kernal's and no other is the program's until it asks: the lowest free, 1 then 2.
	if ((KernalScreenSetColours(KERNAL_SCREEN_WINDOW_PALETTE, gauiVideoTestColours) != KERNAL_DEVICE_BAD_HANDLE) ||
		(KernalScreenSetColours(1, gauiVideoTestColours) != KERNAL_DEVICE_BAD_HANDLE) ||
		(KernalScreenRequestPalette(&uiFirst) != KERNAL_DEVICE_SUCCESS) || (uiFirst != 1) ||
		(KernalScreenRequestPalette(&uiSecond) != KERNAL_DEVICE_SUCCESS) || (uiSecond != 2))
	{
		return 18;
	}
	if ((KernalScreenSetColours(1, gauiVideoTestColours) != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenSetColours(KERNAL_SCREEN_NUM_PALETTES, gauiVideoTestColours) != KERNAL_DEVICE_BAD_ARGUMENT) ||
		(KernalScreenSetColours(2, gauiVideoTestColours) != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenSetColours(2, psPalette) != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenSetColours(2, gauiVideoTestNoColours) != KERNAL_DEVICE_BAD_ARGUMENT) ||
		(KernalScreenSetColours(2, gauiVideoTestPastEnd) != KERNAL_DEVICE_BAD_ARGUMENT) ||
		(KernalScreenSetColours(2, gauiVideoTestVersion) != KERNAL_DEVICE_BAD_ARGUMENT) ||
		(KernalScreenSetPalette(1) != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenSetPalette(KERNAL_SCREEN_NUM_PALETTES) != KERNAL_DEVICE_BAD_ARGUMENT) ||
		(KernalScreenSetPalette(KERNAL_SCREEN_NO_PALETTE) != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenFlip() != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenWaitBlank(VIDEO_TEST_WAIT_TICKS) != KERNAL_DEVICE_SUCCESS))
	{
		return 16;
	}
	uiResult = VideoTestPalettes();
	if (uiResult != 0)
	{
		return 60 + uiResult;
	}
	uiResult = VideoTestFills();
	if (uiResult != 0)
	{
		return 80 + uiResult;
	}
	if ((KernalScreenSetText() != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenFlip() != KERNAL_DEVICE_NOT_OPEN) ||
		(KernalScreenRequestPalette(&uiFirst) != KERNAL_DEVICE_NOT_OPEN))
	{
		return 17;
	}

	//The palettes went back with the picture, and direct colour ended: the first asked for is 1 again.  With bGraphics
	//the program ends holding two, in 320 by 240, for the kernal to free.
	if ((KernalScreenSetMode(KERNAL_SCREEN_320_240) != KERNAL_DEVICE_SUCCESS) ||
		(KernalScreenGetSize(&uiWidth, &uiHeight) != KERNAL_DEVICE_SUCCESS) || (uiWidth != 320) || (uiHeight != 240) ||
		(KernalScreenRequestPalette(&uiFirst) != KERNAL_DEVICE_SUCCESS) || (uiFirst != 1) ||
		(KernalScreenRequestPalette(&uiSecond) != KERNAL_DEVICE_SUCCESS) || (uiSecond != 2))
	{
		return 19;
	}
	if (!bGraphics && (KernalScreenSetText() != KERNAL_DEVICE_SUCCESS))
	{
		return 20;
	}
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// The frame being drawn: (x + y) & $FF with palette 0 (the pixel writes
// set it), then row 0's palette numbers 5.  It is shown at the next
// vertical blank.
//
//////////////////////////////////////////////////////////////////////////
uint16 VideoTestDraw(uint16 uiPixels, uint16 uiNumbers)
{
	uint32	uiShown;
	uint32	uiNowShown;
	uint32	uiDone;
	uint16	x;
	uint16	y;

	if (KernalDeviceControl(uiPixels, VIDEO_BOARD_SET_PALETTE, 0, NULL) != KERNAL_DEVICE_SUCCESS)
	{
		return 1;
	}
	for (y = 0; y < VIDEO_TEST_HEIGHT; y++)
	{
		for (x = 0; x < VIDEO_TEST_WIDTH; x++)
		{
			gauiVideoTestRow[x] = (uint8)(x + y);
		}
		uiDone = 0;
		if ((KernalDeviceWrite(uiPixels, (uint32)y * VIDEO_TEST_WIDTH, gauiVideoTestRow, VIDEO_TEST_WIDTH, &uiDone) != KERNAL_DEVICE_SUCCESS) || (uiDone != VIDEO_TEST_WIDTH))
		{
			return 2;
		}
	}
	memset(gauiVideoTestRow, VIDEO_TEST_RED, VIDEO_TEST_WIDTH);
	if (KernalDeviceWrite(uiNumbers, 0, gauiVideoTestRow, VIDEO_TEST_WIDTH, NULL) != KERNAL_DEVICE_SUCCESS)
	{
		return 3;
	}

	//Read back what was written.
	if ((KernalDeviceRead(uiPixels, VIDEO_TEST_WIDTH + 10, gauiVideoTestRow, 1, NULL) != KERNAL_DEVICE_SUCCESS) || (gauiVideoTestRow[0] != 11))
	{
		return 4;
	}

	if (KernalDeviceControl(uiPixels, VIDEO_BOARD_GET_SHOWN, 0, &uiShown) != KERNAL_DEVICE_SUCCESS)
	{
		return 5;
	}
	if (KernalDeviceControl(uiPixels, VIDEO_BOARD_FLIP, 0, NULL) != KERNAL_DEVICE_SUCCESS)
	{
		return 6;
	}
	if (KernalDeviceWait(uiPixels, VIDEO_WAIT_VBLANK, VIDEO_TEST_WAIT_TICKS) != KERNAL_DEVICE_SUCCESS)
	{
		return 7;
	}
	if ((KernalDeviceControl(uiPixels, VIDEO_BOARD_GET_SHOWN, 0, &uiNowShown) != KERNAL_DEVICE_SUCCESS) || (uiNowShown == uiShown))
	{
		return 8;
	}
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// Row 1 is made row 0 again through the row table, and the picture is
// left as it is once two more frames have been drawn.
//
//////////////////////////////////////////////////////////////////////////
uint16 VideoTestRows(uint16 uiPixels, uint16 uiRows)
{
	uint32	uiVBlanks;
	uint16	i;

	memset(gauiVideoTestRow, 0, 4);
	if (KernalDeviceWrite(uiRows, 4, gauiVideoTestRow, 4, NULL) != KERNAL_DEVICE_SUCCESS)
	{
		return 1;
	}
	if ((KernalDeviceRead(uiRows, 8, gauiVideoTestRow, 4, NULL) != KERNAL_DEVICE_SUCCESS) || (gauiVideoTestRow[0] != (uint8)(2 * VIDEO_TEST_WIDTH)) || (gauiVideoTestRow[1] != (uint8)((2 * VIDEO_TEST_WIDTH) >> 8)))
	{
		return 2;
	}
	for (i = 0; i < 2; i++)
	{
		if (KernalDeviceWait(uiPixels, VIDEO_WAIT_VBLANK, VIDEO_TEST_WAIT_TICKS) != KERNAL_DEVICE_SUCCESS)
		{
			return 3;
		}
	}
	if ((KernalDeviceControl(uiPixels, VIDEO_BOARD_GET_VBLANKS, 0, &uiVBlanks) != KERNAL_DEVICE_SUCCESS) || (uiVBlanks < 3))
	{
		return 4;
	}
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// The Video Board driver's test (TestHCP65KernalVideo's card starts it:
// \OS\STARTUP.TXT names it; TestHCP65KernalBlitter runs it from the
// shell with VIDEO_TEST_GRAPHICS).  Exits 0 if everything did what it should, otherwise 100
// times the step that failed plus which check in it.  It leaves the
// picture shown.
//
//////////////////////////////////////////////////////////////////////////
int main(int argc, char** argv)
{
	uint16	uiPixels;
	uint16	uiPalettes;
	uint16	uiNumbers;
	uint16	uiRows;
	uint16	uiResult;

	guiArgument = KernalArgumentNumber(argc, argv);
	//With VIDEO_TEST_GRAPHICS (from the shell, on a computer with a Graphics Board and the console on the Video Board)
	//only the screen's calls.
	if (guiArgument == VIDEO_TEST_GRAPHICS)
	{
		uiResult = VideoTestScreen(true);
		return (uiResult != 0) ? 500 + uiResult : 0;
	}
	uiResult = VideoTestScreen(false);
	if (uiResult != 0)
	{
		return 500 + uiResult;
	}
	uiResult = VideoTestOpen(&uiPixels, &uiPalettes, &uiNumbers, &uiRows);
	if (uiResult != 0)
	{
		return 100 + uiResult;
	}
	uiResult = VideoTestDirect(uiPixels, uiPalettes, uiNumbers, uiRows);
	if (uiResult != 0)
	{
		return 600 + uiResult;
	}
	uiResult = VideoTestMode(uiPixels, uiPalettes);
	if (uiResult != 0)
	{
		return 200 + uiResult;
	}
	uiResult = VideoTestDraw(uiPixels, uiNumbers);
	if (uiResult != 0)
	{
		return 300 + uiResult;
	}
	uiResult = VideoTestRows(uiPixels, uiRows);
	if (uiResult != 0)
	{
		return 400 + uiResult;
	}
	return 0;
}


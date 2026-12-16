//copies.exe, TestHCP65KernalCopies' program (Kernal/BlitterSharingPlan.txt A1): the screen's and a coprocessor's copies,
//each kind COPY_TIMES_OPS times between two values the test watches for (CopyTimes.h).  Run as the start up program it
//starts itself on MPU0 and then on MPU1, with an argument, and exits with 0, or the line that failed.
#include <stdlib.h>
#include <string.h>
#include "HCP65User.h"
#include "HCP65CoprocessorBoard.h"
#include "../CoprocTest/CoprocTest.h"
#include "CopyTimes.h"


#define COPY_TIMES_PATH				"\\copies.exe"
#define COPY_TIMES_PROGRAM			"\\coproc.cop"
#define COPY_TIMES_LOAD_TICKS		(KERNAL_DEVICE_TICKS_PER_SECOND * 4)
#define COPY_TIMES_PICTURE_SIZE		((uint32)COPY_TIMES_WIDTH * COPY_TIMES_HEIGHT)
#define COPY_TIMES_ADDRESS			0x20000		//In the coprocessor's memory, past its program.

#define COPY_TIMES_CHECK(condition)	if (!(condition)) { return __LINE__; }


static uint8*		gpuiCopyTimesSource;		//Two planes of the picture,
static uint8*		gpuiCopyTimesDest;			//and as much as the longest copy.
static uint16		guiCopyTimesImage;
static uint16		guiCopyTimesDirect;
static uint16		guiCopyTimesSprite;
static uint16		guiCopyTimesQuarter;
static uint16		guiCopyTimesWindow;
static CCoprocessor	gcCopyTimesCoprocessor;


//////////////////////////////////////////////////////////////////////////
//
// An image drawn at (iX, iY), clipped to a window's rectangle there if
// KERNAL_BLIT_CLIP is in uiFlags; with KERNAL_BLIT_SCALED at the whole
// picture's size.
//
//////////////////////////////////////////////////////////////////////////
static uint16 CopyTimesBlit(uint16 uiImage, uint16 uiFlags, int16 iX, int16 iY)
{
	SKernalBlit	sBlit;

	memset(&sBlit, 0, sizeof(SKernalBlit));
	sBlit.uiImage = uiImage;
	sBlit.iX = iX;
	sBlit.iY = iY;
	sBlit.uiFlags = (uint16)(KERNAL_BLIT_IMAGE | uiFlags);
	sBlit.iClipLeft = 80;
	sBlit.iClipTop = 70;
	sBlit.iClipRight = 80 + COPY_TIMES_WINDOW_WIDTH;
	sBlit.iClipBottom = 70 + COPY_TIMES_WINDOW_HEIGHT;
	sBlit.uiWidth = COPY_TIMES_WIDTH;
	sBlit.uiHeight = COPY_TIMES_HEIGHT;
	return KernalScreenBlit(&sBlit);
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
static uint16 CopyTimesOp(uint16 uiStage)
{
	uint16	uiWidth;
	uint16	uiHeight;

	switch (uiStage)
	{
	case COPY_TIMES_CALL:
		return KernalScreenGetSize(&uiWidth, &uiHeight);
	case COPY_TIMES_COPY_SHORT:
		return KernalScreenCopyMemory(gpuiCopyTimesDest, gpuiCopyTimesSource, COPY_TIMES_SHORT);
	case COPY_TIMES_COPY_PIECE:
		return KernalScreenCopyMemory(gpuiCopyTimesDest, gpuiCopyTimesSource, COPY_TIMES_PIECE);
	case COPY_TIMES_COPY_LONG:
		return KernalScreenCopyMemory(gpuiCopyTimesDest, gpuiCopyTimesSource, COPY_TIMES_LONG);
	case COPY_TIMES_PICTURE:
		return CopyTimesBlit(guiCopyTimesImage, 0, 0, 0);
	case COPY_TIMES_DIRECT:
		return CopyTimesBlit(guiCopyTimesDirect, 0, 0, 0);
	case COPY_TIMES_WINDOW:
		return CopyTimesBlit(guiCopyTimesImage, KERNAL_BLIT_CLIP, 0, 0);
	case COPY_TIMES_SPRITE:
		return CopyTimesBlit(guiCopyTimesSprite, 0, 100, 100);
	case COPY_TIMES_FILL_PICTURE:
		return KernalScreenFill(0, 0, COPY_TIMES_WIDTH, COPY_TIMES_HEIGHT, 1, false);
	case COPY_TIMES_FILL_WINDOW:
		return KernalScreenFill(80, 70, COPY_TIMES_WINDOW_WIDTH, COPY_TIMES_WINDOW_HEIGHT, 2, false);
	case COPY_TIMES_SCALED:
		return CopyTimesBlit(guiCopyTimesQuarter, KERNAL_BLIT_SCALED, 0, 0);
	case COPY_TIMES_MIRRORED:
		return CopyTimesBlit(guiCopyTimesWindow, KERNAL_BLIT_MIRROR_X, 80, 70);
	case COPY_TIMES_WRITE:
		return gcCopyTimesCoprocessor.Write(COPY_TIMES_ADDRESS, gpuiCopyTimesSource, COPY_TIMES_PIECE);
	case COPY_TIMES_READ:
		return gcCopyTimesCoprocessor.Read(COPY_TIMES_ADDRESS, gpuiCopyTimesDest, COPY_TIMES_BAND);
	}
	return KERNAL_DEVICE_BAD_ARGUMENT;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
static int CopyTimesRun(void)
{
	uint32	ui;
	uint16	uiStage;
	uint16	i;

	gpuiCopyTimesSource = (uint8*)malloc(COPY_TIMES_PICTURE_SIZE * 2);
	gpuiCopyTimesDest = (uint8*)malloc(COPY_TIMES_LONG);
	COPY_TIMES_CHECK(gpuiCopyTimesSource && gpuiCopyTimesDest);
	for (ui = 0; ui < COPY_TIMES_PICTURE_SIZE * 2; ui += 256)
	{
		memset(&gpuiCopyTimesSource[ui], (uint8)(ui >> 8) | 1, 256);
	}

	COPY_TIMES_CHECK(KernalScreenSetMode(KERNAL_SCREEN_320_240) == KERNAL_DEVICE_SUCCESS);
	COPY_TIMES_CHECK(KernalScreenAddImage(gpuiCopyTimesSource, COPY_TIMES_WIDTH, COPY_TIMES_HEIGHT, 0, KERNAL_SCREEN_NO_PALETTE, &guiCopyTimesImage) == KERNAL_DEVICE_SUCCESS);
	COPY_TIMES_CHECK(KernalScreenAddImage(gpuiCopyTimesSource, COPY_TIMES_WIDTH, COPY_TIMES_HEIGHT, KERNAL_IMAGE_DIRECT, KERNAL_SCREEN_NO_PALETTE, &guiCopyTimesDirect) == KERNAL_DEVICE_SUCCESS);
	COPY_TIMES_CHECK(KernalScreenAddImage(gpuiCopyTimesSource, COPY_TIMES_SPRITE_SIZE, COPY_TIMES_SPRITE_SIZE, KERNAL_IMAGE_TRANSPARENT, KERNAL_SCREEN_NO_PALETTE, &guiCopyTimesSprite) == KERNAL_DEVICE_SUCCESS);
	COPY_TIMES_CHECK(KernalScreenAddImage(gpuiCopyTimesSource, COPY_TIMES_WIDTH / 2, COPY_TIMES_HEIGHT / 2, 0, KERNAL_SCREEN_NO_PALETTE, &guiCopyTimesQuarter) == KERNAL_DEVICE_SUCCESS);
	COPY_TIMES_CHECK(KernalScreenAddImage(gpuiCopyTimesSource, COPY_TIMES_WINDOW_WIDTH, COPY_TIMES_WINDOW_HEIGHT, 0, KERNAL_SCREEN_NO_PALETTE, &guiCopyTimesWindow) == KERNAL_DEVICE_SUCCESS);
	COPY_TIMES_CHECK(CCoprocessor::Allocate(&gcCopyTimesCoprocessor, 1) == KERNAL_DEVICE_SUCCESS);
	COPY_TIMES_CHECK(gcCopyTimesCoprocessor.Load(COPY_TIMES_PROGRAM, COPROC_TEST_ID, COPROC_TEST_VERSION, sizeof(SCoprocTestJob), COPY_TIMES_LOAD_TICKS) == KERNAL_DEVICE_SUCCESS);

	for (uiStage = 0; uiStage < COPY_TIMES_NUM_STAGES; uiStage++)
	{
		//One first that isn't counted: a scaled blit's offsets are worked out by the first of them.
		COPY_TIMES_CHECK(CopyTimesOp(uiStage) == KERNAL_DEVICE_SUCCESS);
		KernalPutValue((uint16)(COPY_TIMES_BEGIN + uiStage));
		for (i = 0; i < COPY_TIMES_OPS; i++)
		{
			COPY_TIMES_CHECK(CopyTimesOp(uiStage) == KERNAL_DEVICE_SUCCESS);
		}
		KernalPutValue((uint16)(COPY_TIMES_END + uiStage));
	}
	COPY_TIMES_CHECK(KernalScreenSetText() == KERNAL_DEVICE_SUCCESS);
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
int main(int argc, char** argv)
{
	uint16	uiProgram;
	uint16	uiExitCode;
	uint16	uiProcessor;

	if (argc > 1)
	{
		return CopyTimesRun();
	}
	for (uiProcessor = 0; uiProcessor < 2; uiProcessor++)
	{
		COPY_TIMES_CHECK(KernalStartProgram(COPY_TIMES_PATH, "1", KERNAL_START_SHARE | KERNAL_START_ON(uiProcessor), &uiProgram) == KERNAL_RESULT_SUCCESS);
		COPY_TIMES_CHECK(KernalGiveConsole(uiProgram) == KERNAL_RESULT_SUCCESS);
		COPY_TIMES_CHECK(KernalWaitForProgram(uiProgram, KERNAL_WAIT_FOREVER, &uiExitCode) == KERNAL_RESULT_EXITED);
		if (uiExitCode != 0)
		{
			return (int)uiExitCode;
		}
	}
	return 0;
}


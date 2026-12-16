//shared.exe, TestHCP65KernalSharedCopies' program (Kernal/BlitterSharingPlan.txt A8).  Run as the start up program it
//starts itself on MPU0, MPU1 and MPU2 in turn to make the kernal's large copies of every kind (SharedCopies.h), while
//another of it on each satellite works out sums of its own all the time.  With argument SHARED_LOSE MPU1 is lost while it
//copies instead.  It exits with 0, or the line that failed (a started one's, the processor x SHARED_PROCESSOR_LINE more).
#include <stdlib.h>
#include <string.h>
#include "HCP65User.h"
#include "HCP65CoprocessorBoard.h"
#include "HCP65UARTBoard.h"
#include "../CoprocTest/CoprocTest.h"
#include "SharedCopies.h"


#define SHARED_PATH				"\\shared.exe"
#define SHARED_PROGRAM			"\\coproc.cop"
#define SHARED_DRAW				1			//The argument's low byte: make the copies,
#define SHARED_WORK				2			//or work until told to stop.  Its high byte is the shared block.
#define SHARED_HOLD				4			//SHARED_LOSE's on MPU1.
#define SHARED_PROCESSORS		3
#define SHARED_PROCESSOR_LINE	1000
#define SHARED_PARENT_BANK		((SSharedBlock*)0xF80000)
#define SHARED_CHILD_BANK		((SSharedBlock*)0xE00000)

#define SHARED_PICTURE_SIZE		((uint32)SHARED_WIDTH * SHARED_HEIGHT)
#define SHARED_COPY_OFFSET		3			//The memory's copy starts at an odd address,
#define SHARED_COPY_SIZE		61441		//and is of an odd length.
#define SHARED_BAND_SIZE		25601
#define SHARED_ADDRESS			0x20000		//In the coprocessor's memory, past its program.
#define SHARED_LOW_WIDTH		64
#define SHARED_LOW_HEIGHT		8
#define SHARED_WORK_SIZE		2048
#define SHARED_LOAD_TICKS		(KERNAL_DEVICE_TICKS_PER_SECOND * 4)
#define SHARED_STOP_TICKS		(KERNAL_DEVICE_TICKS_PER_SECOND * 4)
#define SHARED_COPROCESSORS		4
#define SHARED_HELD				3			//Of them, while one draws with the other.
#define SHARED_READ_SIZE		128
#define SHARED_MOST_COPIES		2000		//Far more than are made while the bytes come.
#define SHARED_ENDS_TICKS		16			//For the kernal to take back what a lost processor's programs had.

#define SHARED_CHECK(condition)	if (!(condition)) { return __LINE__; }


struct SSharedBlock
{
	volatile uint16		uiStop;							//The parent's: the workers are to end.
	volatile uint16		auiRounds[SHARED_PROCESSORS];	//Each worker's sums so far.
	volatile uint16		uiHeld;							//SHARED_HOLD's: 1 when it has the coprocessors and the port, 2 when every
														//byte has come.
};


static uint8*		gpuiSharedSource;		//Two planes of the picture.
static uint8*		gpuiSharedDest;
static CCoprocessor	gcSharedCoprocessor;
static CCoprocessor	gacSharedHeld[SHARED_COPROCESSORS];
static char			gszSharedArguments[KERNAL_NUMBER_ARGUMENTS];


//////////////////////////////////////////////////////////////////////////
//
// The stage's picture is drawn: the test is told, and given the time to
// look at it.
//
//////////////////////////////////////////////////////////////////////////
static void SharedDrawn(uint16 uiStage)
{
	KernalPutValue((uint16)(SHARED_DRAWN + uiStage));
	KernalSleep(SHARED_LOOK_TICKS);
}


//////////////////////////////////////////////////////////////////////////
//
// puiPixels, uiWidth by uiHeight, drawn at (iX, iY) as an image with
// uiFlags (KERNAL_IMAGE_*), inside the stages' clip rectangle if bClip;
// and uiDrawnWidth by uiDrawnHeight with uiBlitFlags (KERNAL_BLIT_*).
//
//////////////////////////////////////////////////////////////////////////
static uint16 SharedScaled(const uint8* puiPixels, uint16 uiWidth, uint16 uiHeight, uint16 uiFlags, int16 iX, int16 iY, bool bClip, uint16 uiDrawnWidth, uint16 uiDrawnHeight, uint16 uiBlitFlags)
{
	SKernalBlit	sBlit;
	uint16		uiImage;
	uint16		uiResult;

	uiResult = KernalScreenAddImage(puiPixels, uiWidth, uiHeight, uiFlags, KERNAL_SCREEN_NO_PALETTE, &uiImage);
	if (uiResult != KERNAL_DEVICE_SUCCESS)
	{
		return uiResult;
	}
	memset(&sBlit, 0, sizeof(SKernalBlit));
	sBlit.uiImage = uiImage;
	sBlit.iX = iX;
	sBlit.iY = iY;
	sBlit.uiWidth = uiDrawnWidth;
	sBlit.uiHeight = uiDrawnHeight;
	sBlit.uiFlags = (uint16)(KERNAL_BLIT_IMAGE | uiBlitFlags | (bClip ? KERNAL_BLIT_CLIP : 0));
	sBlit.iClipLeft = 33;
	sBlit.iClipTop = 21;
	sBlit.iClipRight = 286;
	sBlit.iClipBottom = 220;
	uiResult = KernalScreenBlit(&sBlit);
	KernalScreenRemoveImage(uiImage, NULL);
	return uiResult;
}


static uint16 SharedBlit(const uint8* puiPixels, uint16 uiWidth, uint16 uiHeight, uint16 uiFlags, int16 iX, int16 iY, bool bClip)
{
	return SharedScaled(puiPixels, uiWidth, uiHeight, uiFlags, iX, iY, bClip, 0, 0, 0);
}


//////////////////////////////////////////////////////////////////////////
//
// A copy in the program's memory, the bytes either side of it left as
// they were, then shown.
//
//////////////////////////////////////////////////////////////////////////
static int SharedMemory(void)
{
	memset(gpuiSharedDest, 0xA5, SHARED_PICTURE_SIZE);
	SHARED_CHECK(KernalScreenCopyMemory(&gpuiSharedDest[SHARED_COPY_OFFSET], &gpuiSharedSource[SHARED_COPY_OFFSET * 2], SHARED_COPY_SIZE) == KERNAL_DEVICE_SUCCESS);
	SHARED_CHECK(memcmp(&gpuiSharedDest[SHARED_COPY_OFFSET], &gpuiSharedSource[SHARED_COPY_OFFSET * 2], SHARED_COPY_SIZE) == 0);
	SHARED_CHECK(gpuiSharedDest[SHARED_COPY_OFFSET - 1] == 0xA5);
	SHARED_CHECK(gpuiSharedDest[SHARED_COPY_OFFSET + (uint32)SHARED_COPY_SIZE] == 0xA5);
	SHARED_CHECK(SharedBlit(gpuiSharedDest, SHARED_WIDTH, SHARED_HEIGHT, 0, 0, 0, false) == KERNAL_DEVICE_SUCCESS);
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// To a coprocessor's memory and back, then shown.
//
//////////////////////////////////////////////////////////////////////////
static int SharedCoprocessor(void)
{
	SHARED_CHECK(CCoprocessor::Allocate(&gcSharedCoprocessor, 1) == KERNAL_DEVICE_SUCCESS);
	SHARED_CHECK(gcSharedCoprocessor.Load(SHARED_PROGRAM, COPROC_TEST_ID, COPROC_TEST_VERSION, sizeof(SCoprocTestJob), SHARED_LOAD_TICKS) == KERNAL_DEVICE_SUCCESS);
	memset(gpuiSharedDest, 0x5A, SHARED_PICTURE_SIZE);
	SHARED_CHECK(gcSharedCoprocessor.Write(SHARED_ADDRESS, gpuiSharedSource, SHARED_BAND_SIZE) == KERNAL_DEVICE_SUCCESS);
	SHARED_CHECK(gcSharedCoprocessor.Read(SHARED_ADDRESS, gpuiSharedDest, SHARED_BAND_SIZE) == KERNAL_DEVICE_SUCCESS);
	SHARED_CHECK(memcmp(gpuiSharedDest, gpuiSharedSource, SHARED_BAND_SIZE) == 0);
	SHARED_CHECK(gpuiSharedDest[SHARED_BAND_SIZE] == 0x5A);
	gcSharedCoprocessor.Close();
	SHARED_CHECK(SharedBlit(gpuiSharedDest, SHARED_WIDTH, SHARED_HEIGHT, 0, 0, 0, false) == KERNAL_DEVICE_SUCCESS);
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// The stages, one after another.
//
//////////////////////////////////////////////////////////////////////////
static int SharedDraw(void)
{
	uint8	auiLow[SHARED_LOW_WIDTH * SHARED_LOW_HEIGHT];
	uint32	ui;
	uint16	i;
	int		iResult;

	gpuiSharedSource = (uint8*)malloc(SHARED_PICTURE_SIZE * 2);
	gpuiSharedDest = (uint8*)malloc(SHARED_PICTURE_SIZE);
	SHARED_CHECK(gpuiSharedSource && gpuiSharedDest);
	//No two rows, or pieces of a copy, are alike; an eighth of it is 0.
	for (ui = 0; ui < SHARED_PICTURE_SIZE * 2; ui++)
	{
		i = (uint16)((uint16)ui ^ (uint16)(ui >> 7));
		gpuiSharedSource[ui] = ((i & 0x1C) == 0) ? 0 : (uint8)i;
	}
	for (i = 0; i < sizeof(auiLow); i++)
	{
		auiLow[i] = (uint8)(i * 5 + 1);
	}

	SHARED_CHECK(KernalScreenSetMode(KERNAL_SCREEN_320_240) == KERNAL_DEVICE_SUCCESS);
	SHARED_CHECK(SharedBlit(gpuiSharedSource, SHARED_WIDTH, SHARED_HEIGHT, 0, 0, 0, false) == KERNAL_DEVICE_SUCCESS);
	SharedDrawn(SHARED_PICTURE);
	SHARED_CHECK(SharedBlit(gpuiSharedSource, SHARED_WIDTH, SHARED_HEIGHT, KERNAL_IMAGE_DIRECT, 0, 0, false) == KERNAL_DEVICE_SUCCESS);
	SharedDrawn(SHARED_DIRECT);
	SHARED_CHECK(SharedBlit(gpuiSharedSource + 77, SHARED_WIDTH, SHARED_HEIGHT, 0, -5, 9, true) == KERNAL_DEVICE_SUCCESS);
	SharedDrawn(SHARED_WINDOW);
	SHARED_CHECK(SharedBlit(gpuiSharedSource + 1234, SHARED_WIDTH, SHARED_HEIGHT, KERNAL_IMAGE_TRANSPARENT, 0, 0, false) == KERNAL_DEVICE_SUCCESS);
	SharedDrawn(SHARED_TRANSPARENT);
	SHARED_CHECK(SharedBlit(gpuiSharedSource + 4321, SHARED_WIDTH, SHARED_HEIGHT, KERNAL_IMAGE_TRANSPARENT, 7, -11, true) == KERNAL_DEVICE_SUCCESS);
	SharedDrawn(SHARED_TRANSPARENT_WINDOW);
	SHARED_CHECK(SharedBlit(auiLow, SHARED_LOW_WIDTH, SHARED_LOW_HEIGHT, 0, 101, 57, false) == KERNAL_DEVICE_SUCCESS);
	SharedDrawn(SHARED_LOW);
	SHARED_CHECK(KernalScreenFill(0, 0, SHARED_WIDTH, SHARED_HEIGHT, 0x3C, false) == KERNAL_DEVICE_SUCCESS);
	SHARED_CHECK(KernalScreenFill(41, 23, 211, 187, 0x81, false) == KERNAL_DEVICE_SUCCESS);
	SharedDrawn(SHARED_FILLS);
	iResult = SharedMemory();
	if (iResult != 0)
	{
		return iResult;
	}
	SharedDrawn(SHARED_MEMORY);
	iResult = SharedCoprocessor();
	if (iResult != 0)
	{
		return iResult;
	}
	SharedDrawn(SHARED_COPROCESSOR);
	SHARED_CHECK(SharedScaled(gpuiSharedSource + 99, 301, 227, 0, 0, 0, false, SHARED_WIDTH, SHARED_HEIGHT, KERNAL_BLIT_SCALED) == KERNAL_DEVICE_SUCCESS);
	SharedDrawn(SHARED_SCALED);
	SHARED_CHECK(SharedScaled(gpuiSharedSource + 777, 411, 331, KERNAL_IMAGE_TRANSPARENT, 11, -7, true, 290, 239, KERNAL_BLIT_SCALED | KERNAL_BLIT_MIRROR_X | KERNAL_BLIT_MIRROR_Y) == KERNAL_DEVICE_SUCCESS);
	SharedDrawn(SHARED_MIRRORED);
	SHARED_CHECK(SharedScaled(gpuiSharedSource + 31, 401, 163, 0, -1203, 3, true, 2917, 201, KERNAL_BLIT_SCALED | KERNAL_BLIT_MIRROR_X) == KERNAL_DEVICE_SUCCESS);
	SHARED_CHECK(SharedScaled(gpuiSharedSource + 31, 401, 163, 0, -703, 93, true, 2917, 101, KERNAL_BLIT_SCALED | KERNAL_BLIT_MIRROR_X) == KERNAL_DEVICE_SUCCESS);
	SharedDrawn(SHARED_WIDE);
	SHARED_CHECK(KernalScreenFill(0, 0, SHARED_WIDTH, SHARED_HEIGHT, 0x5AC3, true) == KERNAL_DEVICE_SUCCESS);
	SHARED_CHECK(KernalScreenFill(37, 19, 203, 151, 0x1E77, true) == KERNAL_DEVICE_SUCCESS);
	SharedDrawn(SHARED_DIRECT_FILLS);
	SHARED_CHECK(KernalScreenSetText() == KERNAL_DEVICE_SUCCESS);
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// SHARED_RECEIVED bytes from this processor's UART Board at 115,200 baud:
// all of them, in order.
//
//////////////////////////////////////////////////////////////////////////
static int SharedReceive(SSharedBlock* psBlock)
{
	uint8	auiRead[SHARED_READ_SIZE];
	uint32	uiDone;
	uint32	uiErrors;
	uint16	uiHandle;
	uint16	uiReceived;
	uint16	i;

	SHARED_CHECK(KernalDeviceOpen(UART_BOARD_MANUFACTURER, UART_BOARD_NAME, KERNAL_DEVICE_ON(1), UART_BOARD_TTL, &uiHandle) == KERNAL_DEVICE_SUCCESS);
	psBlock->uiHeld = 1;
	for (uiReceived = 0; uiReceived < SHARED_RECEIVED; uiReceived = (uint16)(uiReceived + (uint16)uiDone))
	{
		SHARED_CHECK(KernalDeviceWait(uiHandle, UART_WAIT_RX | 1, SHARED_STOP_TICKS) == KERNAL_DEVICE_SUCCESS);
		SHARED_CHECK(KernalDeviceRead(uiHandle, 0, auiRead, SHARED_READ_SIZE, &uiDone) == KERNAL_DEVICE_SUCCESS);
		for (i = 0; i < (uint16)uiDone; i++)
		{
			SHARED_CHECK(auiRead[i] == SHARED_BYTE((uint16)(uiReceived + i)));
		}
	}
	SHARED_CHECK(KernalDeviceControl(uiHandle, UART_BOARD_GET_ERRORS, 0, &uiErrors) == KERNAL_DEVICE_SUCCESS);
	SHARED_CHECK(uiErrors == 0);
	psBlock->uiHeld = 2;
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// SHARED_LOSE's program on MPU1, which is lost while it has coprocessors
// and a port: it never returns, unless something is wrong.
//
//////////////////////////////////////////////////////////////////////////
static int SharedHold(uint8 uiBlock)
{
	SSharedBlock*	psBlock;
	int				iResult;

	psBlock = SHARED_CHILD_BANK;
	SHARED_CHECK(KernalMapShared(uiBlock, psBlock) == KERNAL_RESULT_SUCCESS);
	SHARED_CHECK(CCoprocessor::Allocate(gacSharedHeld, SHARED_HELD) == KERNAL_DEVICE_SUCCESS);
	iResult = SharedReceive(psBlock);
	if (iResult != 0)
	{
		return iResult;
	}
	for (;;)
	{
		psBlock->auiRounds[1]++;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// SHARED_DRAW's program run on processor uiProcessor: 0, or what it
// returned and the processor's lines.
//
//////////////////////////////////////////////////////////////////////////
static int SharedRunDraw(uint16 uiProcessor)
{
	uint16	uiProgram;
	uint16	uiExitCode;

	SHARED_CHECK(KernalStartProgram(SHARED_PATH, KernalNumberArguments(SHARED_DRAW, gszSharedArguments), KERNAL_START_SHARE | KERNAL_START_ON(uiProcessor), &uiProgram) == KERNAL_RESULT_SUCCESS);
	SHARED_CHECK(KernalGiveConsole(uiProgram) == KERNAL_RESULT_SUCCESS);
	SHARED_CHECK(KernalWaitForProgram(uiProgram, KERNAL_WAIT_FOREVER, &uiExitCode) == KERNAL_RESULT_EXITED);
	return (uiExitCode != 0) ? (int)(uiExitCode + uiProcessor * SHARED_PROCESSOR_LINE) : 0;
}


//////////////////////////////////////////////////////////////////////////
//
// The start up program with SHARED_LOSE: MPU1's port loses nothing while
// its board copies, and once MPU1 is lost in a copy the pictures are
// still right, its program is over, its coprocessors are free and MPU0
// and MPU2 go on.
//
//////////////////////////////////////////////////////////////////////////
static int SharedLose(void)
{
	SSharedBlock*	psBlock;
	uint16			uiProgram;
	uint16			uiNone;
	uint16			uiExitCode;
	uint16			i;
	int				iResult;
	uint8			uiBlock;

	psBlock = SHARED_PARENT_BANK;
	SHARED_CHECK(KernalShareBanks(psBlock, 1, &uiBlock) == KERNAL_RESULT_SUCCESS);
	gpuiSharedSource = (uint8*)malloc(SHARED_COPY_SIZE);
	gpuiSharedDest = (uint8*)malloc(SHARED_COPY_SIZE);
	SHARED_CHECK(gpuiSharedSource && gpuiSharedDest);
	SHARED_CHECK(KernalStartProgram(SHARED_PATH, KernalNumberArguments((uint16)(SHARED_HOLD | ((uint16)uiBlock << 8)), gszSharedArguments), KERNAL_START_SHARE | KERNAL_START_ON(1), &uiProgram) == KERNAL_RESULT_SUCCESS);
	for (i = 0; (i < SHARED_STOP_TICKS) && (psBlock->uiHeld == 0); i++)
	{
		KernalSleep(1);
	}
	SHARED_CHECK(psBlock->uiHeld == 1);
	SHARED_CHECK(KernalScreenSetMode(KERNAL_SCREEN_320_240) == KERNAL_DEVICE_SUCCESS);
	KernalPutValue(SHARED_SEND);
	for (i = 0; (i < SHARED_MOST_COPIES) && (psBlock->uiHeld == 1); i++)
	{
		SHARED_CHECK(KernalScreenCopyMemory(gpuiSharedDest, gpuiSharedSource, SHARED_COPY_SIZE) == KERNAL_DEVICE_SUCCESS);
	}
	if (psBlock->uiHeld != 2)
	{
		SHARED_CHECK(KernalWaitForProgram(uiProgram, SHARED_STOP_TICKS, &uiExitCode) == KERNAL_RESULT_EXITED);
		return (int)(uiExitCode + SHARED_PROCESSOR_LINE);
	}

	SHARED_CHECK(KernalScreenSetText() == KERNAL_DEVICE_SUCCESS);
	KernalPutValue(SHARED_STOP);
	iResult = SharedRunDraw(0);
	if (iResult != 0)
	{
		return iResult;
	}
	SHARED_CHECK(KernalWaitForProgram(uiProgram, SHARED_STOP_TICKS, &uiExitCode) == KERNAL_RESULT_NO_PROCESSOR);
	SHARED_CHECK(KernalStartProgram(SHARED_PATH, KernalNumberArguments(SHARED_DRAW, gszSharedArguments), KERNAL_START_SHARE | KERNAL_START_ON(1), &uiNone) == KERNAL_RESULT_NO_PROCESSOR);
	KernalSleep(SHARED_ENDS_TICKS);
	SHARED_CHECK(CCoprocessor::Allocate(gacSharedHeld, SHARED_COPROCESSORS) == KERNAL_DEVICE_SUCCESS);
	for (i = 0; i < SHARED_COPROCESSORS; i++)
	{
		gacSharedHeld[i].Close();
	}
	return SharedRunDraw(2);
}


//////////////////////////////////////////////////////////////////////////
//
// Fills some memory and adds it up, over and over, until the parent says
// to stop: every sum is right, though this processor's NMI handler copies
// meanwhile.
//
//////////////////////////////////////////////////////////////////////////
static int SharedWork(uint8 uiBlock)
{
	SSharedBlock*	psBlock;
	uint16*			puiWork;
	uint16			uiRound;
	uint16			uiSum;
	uint16			uiExpected;
	uint16			uiProcessor;
	uint16			i;

	psBlock = SHARED_CHILD_BANK;
	SHARED_CHECK(KernalMapShared(uiBlock, psBlock) == KERNAL_RESULT_SUCCESS);
	puiWork = (uint16*)malloc(SHARED_WORK_SIZE * sizeof(uint16));
	SHARED_CHECK(puiWork);
	uiProcessor = (uint16)(KernalProgramID() >> KERNAL_PROGRAM_PROCESSOR_SHIFT);
	SHARED_CHECK(uiProcessor < SHARED_PROCESSORS);
	for (uiRound = 1; !psBlock->uiStop; uiRound++)
	{
		uiExpected = 0;
		for (i = 0; i < SHARED_WORK_SIZE; i++)
		{
			puiWork[i] = (uint16)(i * uiRound + 3);
			uiExpected = (uint16)(uiExpected + (uint16)(i * uiRound + 3));
		}
		uiSum = 0;
		for (i = 0; i < SHARED_WORK_SIZE; i++)
		{
			uiSum = (uint16)(uiSum + puiWork[i]);
		}
		SHARED_CHECK(uiSum == uiExpected);
		psBlock->auiRounds[uiProcessor] = uiRound;
	}
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// The start up program.
//
//////////////////////////////////////////////////////////////////////////
static int SharedParent(void)
{
	SSharedBlock*	psBlock;
	uint16			auiWorkers[SHARED_PROCESSORS];
	uint16			uiExitCode;
	uint16			uiProcessor;
	int				iResult;
	uint8			uiBlock;

	psBlock = SHARED_PARENT_BANK;
	SHARED_CHECK(KernalShareBanks(psBlock, 1, &uiBlock) == KERNAL_RESULT_SUCCESS);
	for (uiProcessor = 1; uiProcessor < SHARED_PROCESSORS; uiProcessor++)
	{
		SHARED_CHECK(KernalStartProgram(SHARED_PATH, KernalNumberArguments((uint16)(SHARED_WORK | ((uint16)uiBlock << 8)), gszSharedArguments), KERNAL_START_SHARE | KERNAL_START_ON(uiProcessor), &auiWorkers[uiProcessor]) == KERNAL_RESULT_SUCCESS);
	}
	for (uiProcessor = 0; uiProcessor < SHARED_PROCESSORS; uiProcessor++)
	{
		iResult = SharedRunDraw(uiProcessor);
		if (iResult != 0)
		{
			return iResult;
		}
	}
	psBlock->uiStop = 1;
	for (uiProcessor = 1; uiProcessor < SHARED_PROCESSORS; uiProcessor++)
	{
		SHARED_CHECK(KernalWaitForProgram(auiWorkers[uiProcessor], SHARED_STOP_TICKS, &uiExitCode) == KERNAL_RESULT_EXITED);
		SHARED_CHECK(uiExitCode == 0);
		SHARED_CHECK(psBlock->auiRounds[uiProcessor] > 1);
	}
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
int main(int argc, char** argv)
{
	uint16	uiArgument;

	uiArgument = (argc > 1) ? KernalArgumentNumber(argc, argv) : 0;
	switch (uiArgument & 0xFF)
	{
	case SHARED_DRAW:
		return SharedDraw();
	case SHARED_WORK:
		return SharedWork((uint8)(uiArgument >> 8));
	case SHARED_LOSE:
		return SharedLose();
	case SHARED_HOLD:
		return SharedHold((uint8)(uiArgument >> 8));
	}
	return SharedParent();
}

//lowbanks.exe, TestHCP65KernalLowBanks's program (TestHCP65Kernal.cpp), run as \lowbanks.exe on the Large machine,
//whose third Memory Board has window 0: its lower 2MB, physical banks $01 to $1F, are low banks, which kernel mode
//can't reach.  The kernal gives them only as a heap's banks, once the others are used up, and reaches them through its
//copier (Kernal/LowBanksPlan.txt T1 to T3).  Run with argument 0 it runs itself with argument 1, which takes banks
//until the kernal gives low ones, then moves data into and out of them through the kernal's calls: a file written from
//them and read back into them (whole, and through a FILE), spans that cross banks and are bigger than the copier's
//bounce buffer, a path in them and a call's result written into them; and images drawn from them (an opaque and a
//run-coded transparent SFT, and an image's handle with spans), each the same as when drawn from other memory, and a
//palette from them.  Then (T4) it runs itself again nested, which takes low banks of its own once it has taken the
//other banks given back for it, and its own are as they were after; and on the Large machine, it reads a file into
//low banks again and again while the test sends it bytes on the UART's RS232 port, which interrupt the copier, and
//reads those into low banks.  Run with argument 2 (on the Boards machine, with a Sound Board and a Graphics Board) it does the
//same and then plays samples from them and draws an image from them scaled and mirrored.  Once that has exited, every
//bank it had must be free again.  It exits with the line of the first check that failed, 0 if none did.  With argument
//8 (TestHCP65KernalLowDebug, which steps over and into the calls marked for it, and TestHCP65KernalLowWatch, which
//watches the call's result and a buffer a file is read into) it ends after a call's result is written into low banks
//and a file is read into other memory, and with argument 16 (TestHCP65KernalLowCost, which counts the cycles between the lines marked
//for it) once it has made the same calls and reads into other memory and into low banks.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "HCP65User.h"
#include "HCP65SFT.h"
#include "HCP65SoundBoard.h"
#include "HCP65UARTBoard.h"


#define LOW_PATH			"\\lowbanks.exe"
#define LOW_BANKS			31			//$01 to $1F: bank 0 is never given.
#define LOW_STEP_SIZE		0x8000		//What is taken at a time until the kernal gives low banks.
#define LOW_MAX_STEPS		1000
#define LOW_BLOCK_SIZE		0x40000		//Four banks or more, all low: its second and third banks' ends are well inside it.
#define LOW_SPAN_OFFSET		0x8000		//The span written and read: from halfway into the block's first bank, across
#define LOW_SPAN_SIZE		0x18000		//two banks' ends, and bigger than the bounce buffer (KERNAL_COPIER_BOUNCE_SIZE).
#define LOW_READ_OFFSET		0x4321		//Where it is read back to.
#define LOW_FILE			"\\LOWBANKS.BIN"
#define LOW_FILE2			"\\LOWFILE2.BIN"
#define LOW_NAMED			"\\LOWNAMED.TXT"	//Written with its path in low banks, across a bank's end.
#define LOW_NAMED_TEXT		"Low\n"
#define LOW_IMAGE_WIDTH		200			//Each test image's size, and where those drawn from low banks are drawn.
#define LOW_IMAGE_HEIGHT	100
#define LOW_IMAGE_SIZE		(LOW_IMAGE_WIDTH * LOW_IMAGE_HEIGHT)
#define LOW_IMAGE_LOW_X		320
#define LOW_NEAR_SIZE		0xC000		//Taken first, from banks kernel mode reaches: the images drawn from them.
#define LOW_CODES_MOST		0x2800		//The transparent image's codes are no more.
#define LOW_RUN_LOW			1			//The argument's bits: the run that takes low banks (else it runs itself with
#define LOW_RUN_BOARDS		2			//this bit), and the Boards machine's boards are used too.
#define LOW_RUN_NESTED		4			//The nested run.
#define LOW_RUN_DEBUG		8			//TestHCP65KernalLowDebug's and TestHCP65KernalLowWatch's run: it ends once the
										//call's result is in low banks and a file is read into other memory,
#define LOW_WATCH_READ_SIZE	0x8000		//this many bytes, more than a cluster.
#define LOW_RUN_COST		16			//TestHCP65KernalLowCost's run: it ends once the costs' phases have run.
#define LOW_COST_CALLS		100			//The calls in each of the costs' first two phases (TEST_HCP65_LOW_COST_CALLS),
#define LOW_COST_READS		20			//and the reads in each of the last two (TEST_HCP65_LOW_COST_READS), each
#define LOW_COST_READ_SIZE	0x8000		//this many bytes (TEST_HCP65_LOW_COST_READ_SIZE).
#define LOW_NESTED_BANKS	8			//The banks given back for the nested run to load into and take.
#define LOW_NESTED_FILE		"\\LOWNEST.BIN"
#define LOW_NESTED_FIRST	77			//Its block's pattern, from here.
#define LOW_PARENT_FIRST	1000		//The block's pattern while it runs.
#define LOW_UART_READY		'U'			//Sent on the RS232 port when it is ready for the test's bytes.
#define LOW_UART_BYTES		200			//How many the test sends (TEST_HCP65_LOW_UART_BYTES).
#define LOW_UART_MOST_READS	400			//Files read into low banks until they have all come, at most.
#define LOW_UART_TICKS		256			//A second for each of the rest to come once reading has stopped.
#define LOW_SAMPLES_OFFSET	0x1000		//Where the samples go in each of the Sound Board's RAMs, and how many: the
#define LOW_SAMPLES_SIZE	0x6000		//test compares RAM A, from other memory, with RAM B, from low banks.
#define LOW_SCALED_WIDTH	150			//The image drawn scaled to an image's size, and mirrored.
#define LOW_SCALED_HEIGHT	60
#define LOW_SCALED_SIZE		(LOW_SCALED_WIDTH * LOW_SCALED_HEIGHT)
#define LOW_COPY_SIZE			2600	//A copy and a fill in the program's memory: more than two of the Graphics Board's.
#define CHECK(b)			do { if (!(b)) { printf("lowbanks.exe: check on line %d failed\n", __LINE__); return __LINE__; } } while (0)


static char		gszArguments[KERNAL_NUMBER_ARGUMENTS];	//A number as the arguments of a program it runs (KernalNumberArguments).


static uint8_t Pattern(uint32_t ui)
{
	return (uint8_t)((ui * 7) + (ui >> 8));
}


//The address of the uiNth bank's end after pui (the first is the end of pui's bank).
static uint8_t* BankEnd(uint8_t* pui, uint32_t uiNth)
{
	return (uint8_t*)(((uint32_t)pui & 0xFFFF0000UL) + uiNth * 0x10000UL);
}


//Whether uiSize bytes at pui are the pattern from uiFirst.
static bool IsPattern(const uint8_t* pui, uint32_t uiFirst, uint32_t uiSize)
{
	uint32_t	ui;

	for (ui = 0; ui < uiSize; ui++)
	{
		if (pui[ui] != Pattern(uiFirst + ui))
		{
			return false;
		}
	}
	return true;
}


//An opaque SFT image at puiImage, its pixels numbered.
static void MakeOpaque(uint8_t* puiImage)
{
	SSFTImage*	psImage;
	uint32_t	ui;

	psImage = (SSFTImage*)puiImage;
	psImage->uiMagic = SFT_MAGIC;
	psImage->uiVersion = SFT_VERSION;
	psImage->uiType = SFT_TYPE_OPAQUE;
	psImage->uiWidth = LOW_IMAGE_WIDTH;
	psImage->uiHeight = LOW_IMAGE_HEIGHT;
	for (ui = 0; ui < LOW_IMAGE_SIZE; ui++)
	{
		puiImage[sizeof(SSFTImage) + ui] = (uint8_t)(Pattern(ui) | 1);
	}
}


//A transparent SFT image at puiImage, a row's every kind of code on each row; how many bytes it is.
static uint32_t MakeTransparent(uint8_t* puiImage)
{
	SSFTImage*	psImage;
	uint8_t*	pui;
	uint16_t	uiRow;
	uint16_t	i;

	psImage = (SSFTImage*)puiImage;
	psImage->uiMagic = SFT_MAGIC;
	psImage->uiVersion = SFT_VERSION;
	psImage->uiType = SFT_TYPE_TRANSPARENT;
	psImage->uiWidth = LOW_IMAGE_WIDTH;
	psImage->uiHeight = LOW_IMAGE_HEIGHT;
	pui = puiImage + sizeof(SSFTImage);
	for (uiRow = 0; uiRow < LOW_IMAGE_HEIGHT; uiRow++)
	{
		*pui++ = (uint8_t)(SFT_RUN_SKIP + (uiRow % 20));		//Skip 1 to 20.
		*pui++ = 40;										//40 pixels.
		for (i = 0; i < 40; i++)
		{
			*pui++ = (uint8_t)(uiRow + i + 2);
		}
		*pui++ = SFT_RUN_MIXED + 15;						//16, every third transparent.
		for (i = 0; i < 16; i++)
		{
			*pui++ = (i % 3 == 0) ? SFT_PIXEL_TRANSPARENT : (uint8_t)(uiRow * 3 + i + 1);
		}
		*pui++ = SFT_RUN_ROWS;
	}
	*pui++ = SFT_RUN_END;
	return (uint32_t)(pui - puiImage);
}


//Draws the SFT image at pvImage (uiSize bytes) at (iX, iY); a KERNAL_DEVICE_* result.
static uint16_t Blit(const void* pvImage, uint32_t uiSize, int16_t iX, int16_t iY, uint16_t uiFlags, const uint16_t* puiSpans)
{
	SKernalBlit	sBlit;

	memset(&sBlit, 0, sizeof(SKernalBlit));
	sBlit.uiImage = (uint32_t)pvImage;
	sBlit.uiSize = uiSize;
	sBlit.iX = iX;
	sBlit.iY = iY;
	sBlit.uiFlags = uiFlags;
	sBlit.iClipLeft = iX;
	sBlit.iClipTop = iY;
	sBlit.iClipRight = (int16_t)(iX + LOW_IMAGE_WIDTH);
	sBlit.iClipBottom = (int16_t)(iY + LOW_IMAGE_HEIGHT);
	sBlit.uiSpans = (uint32_t)puiSpans;
	return KernalScreenBlit(&sBlit);
}


//Whether what is drawn at (0, iY) and (LOW_IMAGE_LOW_X, iY) is the same, an image's size each.
static bool SameDrawn(uint16_t uiScreenWidth, int16_t iY)
{
	uint8_t		auiNear[LOW_IMAGE_WIDTH];
	uint8_t		auiLow[LOW_IMAGE_WIDTH];
	uint32_t	uiRow;
	uint16_t	uiY;

	for (uiY = 0; uiY < LOW_IMAGE_HEIGHT; uiY++)
	{
		uiRow = (uint32_t)(iY + uiY) * uiScreenWidth;
		if ((KernalScreenRead(uiRow, auiNear, LOW_IMAGE_WIDTH) != KERNAL_DEVICE_SUCCESS) ||
			(KernalScreenRead(uiRow + LOW_IMAGE_LOW_X, auiLow, LOW_IMAGE_WIDTH) != KERNAL_DEVICE_SUCCESS) ||
			(memcmp(auiNear, auiLow, LOW_IMAGE_WIDTH) != 0))
		{
			return false;
		}
	}
	return true;
}


//Images drawn from low banks (at puiLow, LOW_BLOCK_SIZE bytes) and from other memory (at puiNear, LOW_NEAR_SIZE bytes) must be
//drawn the same: opaque, run-coded transparent over it, and an image's handle, whole and with spans.  And a palette
//from low banks.
static int LowScreen(uint8_t* puiNear, uint8_t* puiLow)
{
	uint8_t*	puiOpaqueLow;
	uint8_t*	puiCodesLow;
	uint8_t*	puiCodesNear;
	uint8_t*	puiPaletteLow;
	uint16_t*	puiSpansLow;
	uint16_t*	puiSpansNear;
	uint32_t	uiOpaqueSize;
	uint32_t	uiCodesSize;
	uint16_t	uiWidth;
	uint16_t	uiHeight;
	uint16_t	uiImageNear;
	uint16_t	uiImageLow;
	uint16_t	uiPalette;
	uint16_t	i;

	//In low banks: the images across a bank's end.
	uiOpaqueSize = sizeof(SSFTImage) + LOW_IMAGE_SIZE;
	puiOpaqueLow = BankEnd(puiLow, 2) - 5000;
	puiSpansLow = (uint16_t*)(BankEnd(puiLow, 2) + 20001);
	puiCodesLow = BankEnd(puiLow, 3) - 1000;
	puiPaletteLow = BankEnd(puiLow, 3) + 10000;
	MakeOpaque(puiOpaqueLow);
	MakeOpaque(puiNear);
	uiCodesSize = MakeTransparent(puiCodesLow);
	CHECK(uiCodesSize <= LOW_CODES_MOST);
	puiCodesNear = puiNear + uiOpaqueSize;
	CHECK(MakeTransparent(puiCodesNear) == uiCodesSize);
	puiSpansNear = (uint16_t*)(puiCodesNear + uiCodesSize);
	for (i = 0; i < LOW_IMAGE_HEIGHT; i++)
	{
		puiSpansNear[i * 2] = (uint16_t)(i % 50);
		puiSpansNear[i * 2 + 1] = (uint16_t)(100 + i % 70);
		puiSpansLow[i * 2] = puiSpansNear[i * 2];
		puiSpansLow[i * 2 + 1] = puiSpansNear[i * 2 + 1];
	}
	CHECK((uint8_t*)(puiSpansNear + 2 * LOW_IMAGE_HEIGHT) <= puiNear + LOW_NEAR_SIZE);

	CHECK(KernalScreenSetMode(KERNAL_SCREEN_640_480) == KERNAL_DEVICE_SUCCESS);
	CHECK(KernalScreenGetSize(&uiWidth, &uiHeight) == KERNAL_DEVICE_SUCCESS);

	//Opaque, then transparent over another opaque (so what isn't drawn is the same), then an image's handle whole, then
	//with spans over another.
	CHECK(Blit(puiNear, uiOpaqueSize, 0, 0, 0, NULL) == KERNAL_DEVICE_SUCCESS);
	CHECK(Blit(puiOpaqueLow, uiOpaqueSize, LOW_IMAGE_LOW_X, 0, 0, NULL) == KERNAL_DEVICE_SUCCESS);
	CHECK(SameDrawn(uiWidth, 0));
	CHECK(Blit(puiNear, uiOpaqueSize, 0, 120, 0, NULL) == KERNAL_DEVICE_SUCCESS);
	CHECK(Blit(puiNear, uiOpaqueSize, LOW_IMAGE_LOW_X, 120, 0, NULL) == KERNAL_DEVICE_SUCCESS);
	CHECK(Blit(puiCodesNear, uiCodesSize, 0, 120, 0, NULL) == KERNAL_DEVICE_SUCCESS);
	CHECK(Blit(puiCodesLow, uiCodesSize, LOW_IMAGE_LOW_X, 120, 0, NULL) == KERNAL_DEVICE_SUCCESS);
	CHECK(SameDrawn(uiWidth, 120));

	CHECK(KernalScreenAddImage(puiNear + sizeof(SSFTImage), LOW_IMAGE_WIDTH, LOW_IMAGE_HEIGHT, 0, KERNAL_SCREEN_NO_PALETTE, &uiImageNear) == KERNAL_DEVICE_SUCCESS);
	CHECK(KernalScreenAddImage(puiOpaqueLow + sizeof(SSFTImage), LOW_IMAGE_WIDTH, LOW_IMAGE_HEIGHT, 0, KERNAL_SCREEN_NO_PALETTE, &uiImageLow) == KERNAL_DEVICE_SUCCESS);
	CHECK(Blit((void*)(uint32_t)uiImageNear, 0, 0, 240, KERNAL_BLIT_IMAGE, NULL) == KERNAL_DEVICE_SUCCESS);
	CHECK(Blit((void*)(uint32_t)uiImageLow, 0, LOW_IMAGE_LOW_X, 240, KERNAL_BLIT_IMAGE, NULL) == KERNAL_DEVICE_SUCCESS);
	CHECK(SameDrawn(uiWidth, 240));
	CHECK(Blit(puiCodesNear, uiCodesSize, 0, 360, 0, NULL) == KERNAL_DEVICE_SUCCESS);
	CHECK(Blit(puiCodesNear, uiCodesSize, LOW_IMAGE_LOW_X, 360, 0, NULL) == KERNAL_DEVICE_SUCCESS);
	CHECK(Blit((void*)(uint32_t)uiImageNear, 0, 0, 360, KERNAL_BLIT_IMAGE | KERNAL_BLIT_CLIP | KERNAL_BLIT_SPANS, puiSpansNear) == KERNAL_DEVICE_SUCCESS);
	CHECK(Blit((void*)(uint32_t)uiImageLow, 0, LOW_IMAGE_LOW_X, 360, KERNAL_BLIT_IMAGE | KERNAL_BLIT_CLIP | KERNAL_BLIT_SPANS, puiSpansLow) == KERNAL_DEVICE_SUCCESS);
	CHECK(SameDrawn(uiWidth, 360));
	CHECK(KernalScreenRemoveImage(uiImageNear, NULL) == KERNAL_DEVICE_SUCCESS);
	CHECK(KernalScreenRemoveImage(uiImageLow, NULL) == KERNAL_DEVICE_SUCCESS);

	//A palette in low banks, across a bank's end.
	SFTColours(puiPaletteLow);
	CHECK(KernalScreenRequestPalette(&uiPalette) == KERNAL_DEVICE_SUCCESS);
	CHECK(KernalScreenSetColours(uiPalette, puiPaletteLow) == KERNAL_DEVICE_SUCCESS);
	CHECK(KernalScreenSetText() == KERNAL_DEVICE_SUCCESS);
	return 0;
}


//Draws the pixels at pvPixels (an image of LOW_SCALED_WIDTH by LOW_SCALED_HEIGHT) at (iX, iY) at an image's size with
//uiFlags (KERNAL_BLIT_MIRROR_*), by the Graphics Board; a KERNAL_DEVICE_* result.
static uint16_t BlitScaled(const void* pvPixels, int16_t iX, int16_t iY, uint16_t uiFlags)
{
	SKernalBlit	sBlit;
	uint16_t	uiImage;
	uint16_t	uiResult;

	uiResult = KernalScreenAddImage(pvPixels, LOW_SCALED_WIDTH, LOW_SCALED_HEIGHT, 0, KERNAL_SCREEN_NO_PALETTE, &uiImage);
	if (uiResult != KERNAL_DEVICE_SUCCESS)
	{
		return uiResult;
	}
	memset(&sBlit, 0, sizeof(SKernalBlit));
	sBlit.uiImage = uiImage;
	sBlit.iX = iX;
	sBlit.iY = iY;
	sBlit.uiFlags = (uint16_t)(KERNAL_BLIT_IMAGE | KERNAL_BLIT_SCALED | uiFlags);
	sBlit.uiWidth = LOW_IMAGE_WIDTH;
	sBlit.uiHeight = LOW_IMAGE_HEIGHT;
	uiResult = KernalScreenBlit(&sBlit);
	if (KernalScreenRemoveImage(uiImage, NULL) != KERNAL_DEVICE_SUCCESS)
	{
		return KERNAL_DEVICE_BAD_ARGUMENT;
	}
	return uiResult;
}


//The Boards machine's Sound Board and Graphics Board from low banks (at puiLow, LOW_BLOCK_SIZE bytes, which LowScreen
//has finished with) and from other memory (at puiNear): samples copied to RAM A from other memory and to RAM B from
//low banks, across a bank's end (the test compares them); and an image drawn scaled from each, mirrored either way,
//the same.
static int LowBoards(uint8_t* puiNear, uint8_t* puiLow)
{
	uint8_t*	puiSamplesLow;
	uint8_t*	puiScaledLow;
	uint8_t*	puiScaledNear;
	uint32_t	uiDone;
	uint32_t	ui;
	uint16_t	uiLeft;
	uint16_t	uiRight;
	uint16_t	uiWidth;
	uint16_t	uiHeight;

	puiSamplesLow = BankEnd(puiLow, 2) - 0x3000;
	puiScaledLow = BankEnd(puiLow, 3) - 4500;
	puiScaledNear = puiNear + LOW_SAMPLES_SIZE;
	for (ui = 0; ui < LOW_SAMPLES_SIZE; ui++)
	{
		puiNear[ui] = Pattern(ui);
		puiSamplesLow[ui] = Pattern(ui);
	}
	CHECK(KernalDeviceOpen(SOUND_BOARD_MANUFACTURER, SOUND_BOARD_NAME, 0, SOUND_BOARD_LEFT, &uiLeft) == KERNAL_DEVICE_SUCCESS);
	CHECK(KernalDeviceOpen(SOUND_BOARD_MANUFACTURER, SOUND_BOARD_NAME, 0, SOUND_BOARD_RIGHT, &uiRight) == KERNAL_DEVICE_SUCCESS);
	uiDone = 0;
	CHECK(KernalDeviceWrite(uiLeft, LOW_SAMPLES_OFFSET, puiNear, LOW_SAMPLES_SIZE, &uiDone) == KERNAL_DEVICE_SUCCESS);
	CHECK(uiDone == LOW_SAMPLES_SIZE);
	uiDone = 0;
	CHECK(KernalDeviceWrite(uiRight, LOW_SAMPLES_OFFSET, puiSamplesLow, LOW_SAMPLES_SIZE, &uiDone) == KERNAL_DEVICE_SUCCESS);
	CHECK(uiDone == LOW_SAMPLES_SIZE);
	CHECK(KernalDeviceClose(uiRight) == KERNAL_DEVICE_SUCCESS);
	CHECK(KernalDeviceClose(uiLeft) == KERNAL_DEVICE_SUCCESS);

	for (ui = 0; ui < LOW_SCALED_SIZE; ui++)
	{
		puiScaledNear[ui] = (uint8_t)(Pattern(ui * 3) | 1);
		puiScaledLow[ui] = puiScaledNear[ui];
	}
	CHECK(KernalScreenSetMode(KERNAL_SCREEN_640_480) == KERNAL_DEVICE_SUCCESS);
	CHECK(KernalScreenGetSize(&uiWidth, &uiHeight) == KERNAL_DEVICE_SUCCESS);
	CHECK(BlitScaled(puiScaledNear, 0, 0, KERNAL_BLIT_MIRROR_X) == KERNAL_DEVICE_SUCCESS);
	CHECK(BlitScaled(puiScaledLow, LOW_IMAGE_LOW_X, 0, KERNAL_BLIT_MIRROR_X) == KERNAL_DEVICE_SUCCESS);
	CHECK(SameDrawn(uiWidth, 0));
	CHECK(BlitScaled(puiScaledNear, 0, 120, KERNAL_BLIT_MIRROR_Y) == KERNAL_DEVICE_SUCCESS);
	CHECK(BlitScaled(puiScaledLow, LOW_IMAGE_LOW_X, 120, KERNAL_BLIT_MIRROR_Y) == KERNAL_DEVICE_SUCCESS);
	CHECK(SameDrawn(uiWidth, 120));

	//A copy and a fill in the program's own memory, which are this machine's Graphics Board's (it has no Blitter Board),
	//more than one of its copies each; not in a low bank, which the boards can't reach.  And a fill on the picture.  The
	//board's offsets for them are apart from a scaled blit's: one drawn after is as it was.
	for (ui = 0; ui < LOW_COPY_SIZE; ui++)
	{
		puiNear[ui] = Pattern(ui * 5);
	}
	CHECK(KernalScreenCopyMemory(puiNear + 2 * LOW_COPY_SIZE, puiNear, LOW_COPY_SIZE) == KERNAL_DEVICE_SUCCESS);
	CHECK(memcmp(puiNear + 2 * LOW_COPY_SIZE, puiNear, LOW_COPY_SIZE) == 0);
	CHECK(KernalScreenFillMemory(puiNear + 1, 0xA7, LOW_COPY_SIZE - 2) == KERNAL_DEVICE_SUCCESS);
	CHECK(puiNear[0] == Pattern(0));
	CHECK(puiNear[1] == 0xA7);
	CHECK(puiNear[1100] == 0xA7);
	CHECK(puiNear[LOW_COPY_SIZE - 2] == 0xA7);
	CHECK(puiNear[LOW_COPY_SIZE - 1] == Pattern((LOW_COPY_SIZE - 1) * 5));
	CHECK(KernalScreenCopyMemory(puiLow, puiNear, 16) == KERNAL_DEVICE_BAD_ARGUMENT);
	CHECK(KernalScreenCopyMemory(puiNear, puiLow, 16) == KERNAL_DEVICE_BAD_ARGUMENT);
	CHECK(KernalScreenFillMemory(puiLow, 0, 16) == KERNAL_DEVICE_BAD_ARGUMENT);
	CHECK(KernalScreenFill(10, 300, 20, 2, 0x5A, false) == KERNAL_DEVICE_SUCCESS);
	CHECK(KernalScreenRead((uint32_t)301 * uiWidth + 9, puiNear, 22) == KERNAL_DEVICE_SUCCESS);
	CHECK(puiNear[0] != 0x5A);
	CHECK(puiNear[1] == 0x5A);
	CHECK(puiNear[20] == 0x5A);
	CHECK(puiNear[21] != 0x5A);
	CHECK(BlitScaled(puiScaledNear, 0, 120, KERNAL_BLIT_MIRROR_Y) == KERNAL_DEVICE_SUCCESS);
	CHECK(SameDrawn(uiWidth, 120));
	CHECK(KernalScreenSetText() == KERNAL_DEVICE_SUCCESS);
	return 0;
}


//The run with LOW_RUN_NESTED, inside one with LOW_RUN_LOW (T4): takes banks until the kernal gives it low ones (it
//can't have the low banks its parent has), then writes a file from them and reads it back into them.
static int LowNested(void)
{
	SKernalMemoryInfo	sInfo;
	uint8_t*			puiBlock;
	uint32_t			ui;
	uint16_t			uiFreeLow;
	int					iSteps;

	CHECK(KernalMemoryInfo(&sInfo) == KERNAL_RESULT_SUCCESS);
	CHECK(sInfo.uiFreeLowBanks < LOW_BANKS);
	uiFreeLow = sInfo.uiFreeLowBanks;
	for (iSteps = 0; iSteps < LOW_MAX_STEPS; iSteps++)
	{
		CHECK(malloc32(LOW_STEP_SIZE) != NULL);
		CHECK(KernalMemoryInfo(&sInfo) == KERNAL_RESULT_SUCCESS);
		if (sInfo.uiFreeLowBanks < uiFreeLow)
		{
			break;
		}
	}
	CHECK(iSteps < LOW_MAX_STEPS);
	CHECK(sInfo.uiFreeBanks == 1);

	puiBlock = (uint8_t*)malloc32(LOW_BLOCK_SIZE);
	CHECK(puiBlock != NULL);
	CHECK(KernalMemoryInfo(&sInfo) == KERNAL_RESULT_SUCCESS);
	CHECK(sInfo.uiFreeBanks == 1);
	for (ui = 0; ui < LOW_BLOCK_SIZE; ui++)
	{
		puiBlock[ui] = Pattern(LOW_NESTED_FIRST + ui);
	}
	CHECK(KernalFileWrite(LOW_NESTED_FILE, puiBlock + 0x100, LOW_SPAN_SIZE) == KERNAL_RESULT_SUCCESS);
	memset32(puiBlock, 0, LOW_BLOCK_SIZE);
	CHECK(KernalFileRead(LOW_NESTED_FILE, 0, puiBlock + LOW_READ_OFFSET, LOW_SPAN_SIZE) == KERNAL_RESULT_SUCCESS);
	CHECK(IsPattern(puiBlock + LOW_READ_OFFSET, LOW_NESTED_FIRST + 0x100, LOW_SPAN_SIZE));
	CHECK(puiBlock[LOW_READ_OFFSET - 1] == 0);
	return 0;
}


//The nested run (T4): the banks from the first after puiSteps (the banks taken before the low ones, iSteps of
//LOW_STEP_SIZE) are given back for it, it runs, and the low banks at puiBlock are as they were, and its own low banks
//are free again.
static int LowRunNested(uint8_t* puiSteps, int iSteps, uint8_t* puiBlock)
{
	SKernalMemoryInfo	sBefore;
	SKernalMemoryInfo	sAfter;
	uint8_t*			puiBanks;
	uint32_t			ui;
	uint16_t			uiExitCode;

	for (ui = 0; ui < LOW_BLOCK_SIZE; ui++)
	{
		puiBlock[ui] = Pattern(LOW_PARENT_FIRST + ui);
	}
	CHECK((uint32_t)iSteps * LOW_STEP_SIZE >= (LOW_NESTED_BANKS + 2) * KERNAL_HEAP_BANK_SIZE);
	puiBanks = BankEnd(puiSteps, 1);
	CHECK(KernalUnmapBanks(puiBanks, LOW_NESTED_BANKS) == KERNAL_RESULT_SUCCESS);
	CHECK(KernalMemoryInfo(&sBefore) == KERNAL_RESULT_SUCCESS);
	CHECK(sBefore.uiFreeBanks == 1 + LOW_NESTED_BANKS);

	uiExitCode = 0xFFFF;
	CHECK(KernalExecute(LOW_PATH, KernalNumberArguments(LOW_RUN_NESTED, gszArguments), &uiExitCode) == KERNAL_RESULT_EXITED);
	if (uiExitCode != 0)
	{
		return uiExitCode;
	}
	CHECK(KernalMemoryInfo(&sAfter) == KERNAL_RESULT_SUCCESS);
	CHECK(sAfter.uiFreeLowBanks == sBefore.uiFreeLowBanks);
	CHECK(sAfter.uiFreeBanks == sBefore.uiFreeBanks);
	CHECK(IsPattern(puiBlock, LOW_PARENT_FIRST, LOW_BLOCK_SIZE));
	return 0;
}


//Interrupts while the copier runs (T4, LowBanksPlan.txt C6): once the RS232 port is open it tells the test, which
//sends LOW_UART_BYTES bytes, and while they come the file LOW_FILE is read into low banks (at puiRead) again and again;
//then the bytes are read into low banks, across a bank's end.  The UART's interrupts and the Video Board's come while
//the copier runs (the test counts them), and nothing is lost.
static int LowInterrupts(uint8_t* puiRead)
{
	uint8_t*	puiBytes;
	uint32_t	uiDone;
	uint32_t	uiWaiting;
	uint32_t	uiGot;
	uint16_t	uiRS232;
	uint16_t	i;

	CHECK(KernalDeviceOpen(UART_BOARD_MANUFACTURER, UART_BOARD_NAME, 0, UART_BOARD_RS232, &uiRS232) == KERNAL_DEVICE_SUCCESS);
	puiBytes = BankEnd(puiRead, 2) - 50;
	uiDone = 0;
	CHECK(KernalDeviceWrite(uiRS232, 0, "U", 1, &uiDone) == KERNAL_DEVICE_SUCCESS);
	CHECK(uiDone == 1);
	uiWaiting = 0;
	//Little but the copier runs in user mode meanwhile, so most of the interrupts from user mode are from it.
	memset32(puiRead + LOW_READ_OFFSET, 0, LOW_SPAN_SIZE);
	for (i = 0; (i < LOW_UART_MOST_READS) && (uiWaiting < LOW_UART_BYTES); i++)
	{
		CHECK(KernalFileRead(LOW_FILE, 0, puiRead + LOW_READ_OFFSET, LOW_SPAN_SIZE) == KERNAL_RESULT_SUCCESS);
		CHECK(KernalDeviceControl(uiRS232, UART_BOARD_GET_RX_COUNT, 0, &uiWaiting) == KERNAL_DEVICE_SUCCESS);
	}
	CHECK(IsPattern(puiRead + LOW_READ_OFFSET, LOW_SPAN_OFFSET, LOW_SPAN_SIZE));
	for (uiGot = 0; uiGot < LOW_UART_BYTES; uiGot += uiDone)
	{
		CHECK(KernalDeviceWait(uiRS232, UART_WAIT_RX | 1, LOW_UART_TICKS) == KERNAL_DEVICE_SUCCESS);
		uiDone = 0;
		CHECK(KernalDeviceRead(uiRS232, 0, puiBytes + uiGot, LOW_UART_BYTES - uiGot, &uiDone) == KERNAL_DEVICE_SUCCESS);
	}
	CHECK(uiGot == LOW_UART_BYTES);
	for (i = 0; i < LOW_UART_BYTES; i++)
	{
		CHECK(puiBytes[i] == (uint8_t)(i * 13 + 5));
	}
	CHECK(KernalDeviceClose(uiRS232) == KERNAL_DEVICE_SUCCESS);
	return 0;
}


//Where TestHCP65KernalLowWatch finds the call's result in low banks and the buffer in other memory that a file is read
//into, for its data breakpoints: set before the line TestHCP65KernalLowDebug steps over.
static SKernalMemoryInfo* volatile	gpsLowWatchedInfo;
static uint8_t* volatile			gpuiLowWatchedRead;


//Written at each of the lines marked for TestHCP65KernalLowCost, so that each has code to stop at.
static volatile uint16_t	guiLowPhase;


//What the copier costs (LowBanksPlan.txt T6), in phases that TestHCP65KernalLowCost times: a call's result written
//into other memory (the stack) and into low banks (all in one bank, at puiLow, LOW_BLOCK_SIZE bytes), each
//LOW_COST_CALLS times; then a file read into other memory (puiNear) and into low banks, each LOW_COST_READS times.
static int LowCost(uint8_t* puiNear, uint8_t* puiLow)
{
	SKernalMemoryInfo	sNear;
	SKernalMemoryInfo*	psLow;
	uint8_t*			puiReadLow;
	uint16_t			i;

	psLow = (SKernalMemoryInfo*)(BankEnd(puiLow, 2) - 0x100);
	puiReadLow = BankEnd(puiLow, 1);
	guiLowPhase = 0;		//TestHCP65KernalLowCost: 0
	for (i = 0; i < LOW_COST_CALLS; i++)
	{
		CHECK(KernalMemoryInfo(&sNear) == KERNAL_RESULT_SUCCESS);
	}
	guiLowPhase = 1;		//TestHCP65KernalLowCost: 1
	for (i = 0; i < LOW_COST_CALLS; i++)
	{
		CHECK(KernalMemoryInfo(psLow) == KERNAL_RESULT_SUCCESS);
	}
	guiLowPhase = 2;		//TestHCP65KernalLowCost: 2
	for (i = 0; i < LOW_COST_READS; i++)
	{
		CHECK(KernalFileRead(LOW_FILE, 0, puiNear, LOW_COST_READ_SIZE) == KERNAL_RESULT_SUCCESS);
	}
	guiLowPhase = 3;		//TestHCP65KernalLowCost: 3
	for (i = 0; i < LOW_COST_READS; i++)
	{
		CHECK(KernalFileRead(LOW_FILE, 0, puiReadLow, LOW_COST_READ_SIZE) == KERNAL_RESULT_SUCCESS);
	}
	guiLowPhase = 4;		//TestHCP65KernalLowCost: 4
	CHECK(memcmp(&sNear, psLow, sizeof(SKernalMemoryInfo)) == 0);
	CHECK(memcmp(puiNear, puiReadLow, LOW_COST_READ_SIZE) == 0);
	CHECK(IsPattern(puiReadLow, LOW_SPAN_OFFSET, LOW_COST_READ_SIZE));
	return 0;
}


//The run with LOW_RUN_LOW: takes banks until low ones are given, then moves data in and out of them.
static int LowBanks(bool bBoards, bool bDebug, bool bCost)
{
	SKernalMemoryInfo	sInfo;
	SKernalMemoryInfo*	psLowInfo;
	uint8_t*			puiNear;
	uint8_t*			puiSteps;
	uint8_t*			puiBlock;
	uint8_t*			puiRead;
	char*				szPath;
	FILE*				pFile;
	uint32_t			ui;
	uint16_t			uiFreeLow;
	int					iSteps;
	int					iLine;

	CHECK(KernalMemoryInfo(&sInfo) == KERNAL_RESULT_SUCCESS);
	CHECK(sInfo.uiLowBanks == LOW_BANKS);
	CHECK(sInfo.uiFreeLowBanks == LOW_BANKS);
	puiNear = (uint8_t*)malloc32(LOW_NEAR_SIZE);
	CHECK(puiNear != NULL);
	CHECK(KernalMemoryInfo(&sInfo) == KERNAL_RESULT_SUCCESS);
	CHECK(sInfo.uiFreeLowBanks == LOW_BANKS);

	//The other banks are given first: low banks only once the last free one is all that is left, which the kernal keeps.
	puiSteps = NULL;
	for (iSteps = 0; iSteps < LOW_MAX_STEPS; iSteps++)
	{
		puiRead = (uint8_t*)malloc32(LOW_STEP_SIZE);
		CHECK(puiRead != NULL);
		puiSteps = puiSteps ? puiSteps : puiRead;
		CHECK(KernalMemoryInfo(&sInfo) == KERNAL_RESULT_SUCCESS);
		if (sInfo.uiFreeLowBanks < LOW_BANKS)
		{
			break;
		}
	}
	CHECK(iSteps < LOW_MAX_STEPS);
	CHECK(sInfo.uiFreeBanks == 1);

	uiFreeLow = sInfo.uiFreeLowBanks;
	puiBlock = (uint8_t*)malloc32(LOW_BLOCK_SIZE);
	CHECK(puiBlock != NULL);
	puiRead = (uint8_t*)malloc32(LOW_BLOCK_SIZE);
	CHECK(puiRead != NULL);
	CHECK(KernalMemoryInfo(&sInfo) == KERNAL_RESULT_SUCCESS);
	CHECK(sInfo.uiFreeLowBanks + 7 <= uiFreeLow);	//0x80000 bytes, but the first may start in the last low bank taken.
	CHECK(sInfo.uiFreeBanks == 1);
	for (ui = 0; ui < LOW_BLOCK_SIZE; ui++)
	{
		puiBlock[ui] = Pattern(ui);
	}
	memset32(puiRead, 0, LOW_BLOCK_SIZE);

	//Written from low banks (KernalCopyFromUser, in runs) and read into them (KernalReadToUser, through the bounce
	//buffer).
	CHECK(KernalFileWrite(LOW_FILE, puiBlock + LOW_SPAN_OFFSET, LOW_SPAN_SIZE) == KERNAL_RESULT_SUCCESS);
	CHECK(KernalFileSize(LOW_FILE) == LOW_SPAN_SIZE);
	CHECK(KernalFileRead(LOW_FILE, 0, puiRead + LOW_READ_OFFSET, LOW_SPAN_SIZE) == KERNAL_RESULT_SUCCESS);
	CHECK(IsPattern(puiRead + LOW_READ_OFFSET, LOW_SPAN_OFFSET, LOW_SPAN_SIZE));
	CHECK(puiRead[LOW_READ_OFFSET - 1] == 0);
	CHECK(puiRead[LOW_READ_OFFSET + LOW_SPAN_SIZE] == 0);

	//Through a FILE: the file calls (COP 16), read straight into low banks and written straight from them.
	memset32(puiRead, 0, LOW_BLOCK_SIZE);
	pFile = fopen(LOW_FILE, "rb");
	CHECK(pFile != NULL);
	CHECK(fread32(puiRead + 1, 1, LOW_SPAN_SIZE, pFile) == LOW_SPAN_SIZE);
	CHECK(fclose(pFile) == 0);
	CHECK(IsPattern(puiRead + 1, LOW_SPAN_OFFSET, LOW_SPAN_SIZE));
	pFile = fopen(LOW_FILE2, "wb");
	CHECK(pFile != NULL);
	CHECK(fwrite32(puiBlock + 0x100, 1, LOW_SPAN_SIZE, pFile) == LOW_SPAN_SIZE);
	CHECK(fclose(pFile) == 0);
	memset32(puiRead, 0, LOW_BLOCK_SIZE);
	CHECK(KernalFileRead(LOW_FILE2, 0, puiRead, LOW_SPAN_SIZE) == KERNAL_RESULT_SUCCESS);
	CHECK(IsPattern(puiRead, 0x100, LOW_SPAN_SIZE));

	//A path in low banks, across a bank's end (KernalUserString).
	szPath = (char*)BankEnd(puiBlock, 2) - 5;
	strcpy(szPath, LOW_NAMED);
	CHECK(KernalFileWrite(szPath, LOW_NAMED_TEXT, 4) == KERNAL_RESULT_SUCCESS);
	CHECK(KernalFileSize(LOW_NAMED) == 4);

	//A call's result written into low banks, across a bank's end (KernalCopyToUser).
	psLowInfo = (SKernalMemoryInfo*)(BankEnd(puiRead, 2) - 3);
	memset(psLowInfo, 0xEE, sizeof(SKernalMemoryInfo));
	gpsLowWatchedInfo = psLowInfo;
	gpuiLowWatchedRead = puiNear;
	CHECK(KernalMemoryInfo(psLowInfo) == KERNAL_RESULT_SUCCESS);		//TestHCP65KernalLowDebug steps over this line.
	CHECK(KernalMemoryInfo(&sInfo) == KERNAL_RESULT_SUCCESS);
	CHECK(memcmp(psLowInfo, &sInfo, sizeof(SKernalMemoryInfo)) == 0);
	if (bDebug)
	{
		CHECK(KernalMemoryInfo(psLowInfo) == KERNAL_RESULT_SUCCESS);	//TestHCP65KernalLowDebug steps into the copier here.
		memset(puiNear, 0, LOW_WATCH_READ_SIZE);
		CHECK(KernalFileRead(LOW_FILE, 0, puiNear, LOW_WATCH_READ_SIZE) == KERNAL_RESULT_SUCCESS);	//The SD card's DMA writes it.
		CHECK(IsPattern(puiNear, LOW_SPAN_OFFSET, LOW_WATCH_READ_SIZE));
		return 0;
	}
	if (bCost)
	{
		return LowCost(puiNear, puiBlock);
	}

	iLine = LowScreen(puiNear, puiBlock);
	if ((iLine == 0) && bBoards)
	{
		iLine = LowBoards(puiNear, puiBlock);
	}
	if (iLine == 0)
	{
		iLine = LowRunNested(puiSteps, iSteps, puiBlock);
	}
	if ((iLine == 0) && !bBoards)
	{
		iLine = LowInterrupts(puiRead);
	}
	return iLine;
}


//Without LOW_RUN_LOW: runs LowBanks in a process of its own, then every bank must be free again.
static int RunLowBanks(uint16_t uiArgument)
{
	SKernalMemoryInfo	sBefore;
	SKernalMemoryInfo	sAfter;
	uint16_t			uiExitCode;

	CHECK(KernalMemoryInfo(&sBefore) == KERNAL_RESULT_SUCCESS);
	CHECK(sBefore.uiFreeLowBanks == LOW_BANKS);
	uiExitCode = 0xFFFF;
	CHECK(KernalExecute(LOW_PATH, KernalNumberArguments((uint16_t)(uiArgument | LOW_RUN_LOW), gszArguments), &uiExitCode) == KERNAL_RESULT_EXITED);
	if (uiExitCode != 0)
	{
		return uiExitCode;
	}
	CHECK(KernalMemoryInfo(&sAfter) == KERNAL_RESULT_SUCCESS);
	CHECK(sAfter.uiLowBanks == LOW_BANKS);
	CHECK(sAfter.uiFreeLowBanks == LOW_BANKS);
	CHECK(sAfter.uiFreeBanks == sBefore.uiFreeBanks);
	return 0;
}


int main(int argc, char** argv)
{
	uint16_t	uiArgument;

	uiArgument = KernalArgumentNumber(argc, argv);
	if (uiArgument & LOW_RUN_NESTED)
	{
		return LowNested();
	}
	return (uiArgument & LOW_RUN_LOW) ? LowBanks((uiArgument & LOW_RUN_BOARDS) != 0, (uiArgument & LOW_RUN_DEBUG) != 0, (uiArgument & LOW_RUN_COST) != 0) : RunLowBanks(uiArgument);
}

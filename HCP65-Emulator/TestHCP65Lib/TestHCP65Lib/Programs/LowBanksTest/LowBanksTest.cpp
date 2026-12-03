//lowbanks.exe, TestHCP65KernalLowBanks's program (TestHCP65Kernal.cpp), run as \lowbanks.exe on the Large machine,
//whose third Memory Board has window 0: its lower 2MB, physical banks $01 to $1F, are low banks, which kernel mode
//can't reach.  The kernal gives them only as a heap's banks, once the others are used up, and reaches them through its
//copier (Kernal/LowBanksPlan.txt T1 to T3).  Run with argument 0 it runs itself with argument 1, which takes banks
//until the kernal gives low ones, then moves data into and out of them through the kernal's calls: a file written from
//them and read back into them (whole, and through a FILE), spans that cross banks and are bigger than the copier's
//bounce buffer, a path in them and a call's result written into them; and images drawn from them (an opaque and a
//run-coded transparent SFT, and an image's handle with spans), each the same as when drawn from other memory, and a
//palette from them.  Once that has exited, every bank it had must be free again.  It exits with the line of the first
//check that failed, 0 if none did.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "HCP65User.h"
#include "HCP65SFT.h"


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
#define CHECK(b)			do { if (!(b)) { printf("lowbanks.exe: check on line %d failed\n", __LINE__); return __LINE__; } } while (0)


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
	CHECK(KernalScreenSetColours(1, puiPaletteLow) == KERNAL_DEVICE_SUCCESS);
	CHECK(KernalScreenSetText() == KERNAL_DEVICE_SUCCESS);
	return 0;
}


//Argument 1: takes banks until low ones are given, then moves data in and out of them.
static int LowBanks(void)
{
	SKernalMemoryInfo	sInfo;
	SKernalMemoryInfo*	psLowInfo;
	uint8_t*			puiNear;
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
	for (iSteps = 0; iSteps < LOW_MAX_STEPS; iSteps++)
	{
		CHECK(malloc32(LOW_STEP_SIZE) != NULL);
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
	CHECK(KernalMemoryInfo(psLowInfo) == KERNAL_RESULT_SUCCESS);
	CHECK(KernalMemoryInfo(&sInfo) == KERNAL_RESULT_SUCCESS);
	CHECK(memcmp(psLowInfo, &sInfo, sizeof(SKernalMemoryInfo)) == 0);

	iLine = LowScreen(puiNear, puiBlock);
	return iLine;
}


//Argument 0: runs LowBanks in a process of its own, then every bank must be free again.
static int RunLowBanks(void)
{
	SKernalMemoryInfo	sBefore;
	SKernalMemoryInfo	sAfter;
	uint16_t			uiExitCode;

	CHECK(KernalMemoryInfo(&sBefore) == KERNAL_RESULT_SUCCESS);
	CHECK(sBefore.uiFreeLowBanks == LOW_BANKS);
	uiExitCode = 0xFFFF;
	CHECK(KernalExecute(LOW_PATH, 1, &uiExitCode) == KERNAL_RESULT_EXITED);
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


int main(void)
{
	return (KernalGetArgument() == 0) ? RunLowBanks() : LowBanks();
}

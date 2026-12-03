//lowbanks.exe, TestHCP65KernalLowBanks's program (TestHCP65Kernal.cpp), run as \lowbanks.exe on the Large machine,
//whose third Memory Board has window 0: its lower 2MB, physical banks $01 to $1F, are low banks, which kernel mode
//can't reach.  The kernal gives them only as a heap's banks, once the others are used up, and reaches them through its
//copier (Kernal/LowBanksPlan.txt T1 to T3).  Run with argument 0 it runs itself with argument 1, which takes banks
//until the kernal gives low ones, then moves data into and out of them through the kernal's calls: a file written from
//them and read back into them (whole, and through a FILE), spans that cross banks and are bigger than the copier's
//bounce buffer, a path in them and a call's result written into them.  Once that has exited, every bank it had must be
//free again.  It exits with the line of the first check that failed, 0 if none did.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "HCP65User.h"


#define LOW_PATH			"\\lowbanks.exe"
#define LOW_BANKS			31			//$01 to $1F: bank 0 is never given.
#define LOW_STEP_SIZE		0x8000		//What is taken at a time until the kernal gives low banks.
#define LOW_MAX_STEPS		1000
#define LOW_BLOCK_SIZE		0x30000		//Three banks or more, all low.
#define LOW_SPAN_OFFSET		0x8000		//The span written and read: from halfway into the block's first bank, across
#define LOW_SPAN_SIZE		0x18000		//two banks' ends, and bigger than the bounce buffer (KERNAL_COPIER_BOUNCE_SIZE).
#define LOW_READ_OFFSET		0x4321		//Where it is read back to.
#define LOW_FILE			"\\LOWBANKS.BIN"
#define LOW_FILE2			"\\LOWFILE2.BIN"
#define LOW_NAMED			"\\LOWNAMED.TXT"	//Written with its path in low banks, across a bank's end.
#define LOW_NAMED_TEXT		"Low\n"
#define CHECK(b)			do { if (!(b)) { printf("lowbanks.exe: check on line %d failed\n", __LINE__); return __LINE__; } } while (0)


static uint8_t Pattern(uint32_t ui)
{
	return (uint8_t)((ui * 7) + (ui >> 8));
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


//Argument 1: takes banks until low ones are given, then moves data in and out of them.
static int LowBanks(void)
{
	SKernalMemoryInfo	sInfo;
	SKernalMemoryInfo*	psLowInfo;
	uint8_t*			puiBlock;
	uint8_t*			puiRead;
	char*				szPath;
	FILE*				pFile;
	uint32_t			ui;
	uint16_t			uiFreeLow;
	int					iSteps;

	CHECK(KernalMemoryInfo(&sInfo) == KERNAL_RESULT_SUCCESS);
	CHECK(sInfo.uiLowBanks == LOW_BANKS);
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
	CHECK(sInfo.uiFreeLowBanks + 5 <= uiFreeLow);	//0x60000 bytes, but the first may start in the last low bank taken.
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
	szPath = (char*)puiBlock + 0x20000 - 5;
	strcpy(szPath, LOW_NAMED);
	CHECK(KernalFileWrite(szPath, LOW_NAMED_TEXT, 4) == KERNAL_RESULT_SUCCESS);
	CHECK(KernalFileSize(LOW_NAMED) == 4);

	//A call's result written into low banks, across a bank's end (KernalCopyToUser).
	psLowInfo = (SKernalMemoryInfo*)(puiRead + 0x10000 - 3);
	memset(psLowInfo, 0xEE, sizeof(SKernalMemoryInfo));
	CHECK(KernalMemoryInfo(psLowInfo) == KERNAL_RESULT_SUCCESS);
	CHECK(KernalMemoryInfo(&sInfo) == KERNAL_RESULT_SUCCESS);
	CHECK(memcmp(psLowInfo, &sInfo, sizeof(SKernalMemoryInfo)) == 0);
	return 0;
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

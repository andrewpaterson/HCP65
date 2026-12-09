#include <stddef.h>
#include <string.h>
#include "HCP65User.h"
#include "HCP65CoprocessorBoard.h"
#include "../CoprocTest/CoprocTest.h"


//TestHCP65KernalCoprocessor runs this (\coprochost.exe) as its start up program with a Coprocessor Board that has two
//coprocessors fitted and \coproc.cop (CoprocTest) on the card.  It runs it on both through UserLib's CCoprocessor over
//COPROC.DRV and exits 0 if all was as it should be, else the number of the check that failed.
#define COPROC_HOST_PROGRAM		"\\coproc.cop"
#define COPROC_HOST_UNITS		2
#define COPROC_HOST_TICKS		(KERNAL_DEVICE_TICKS_PER_SECOND * 4)


CCoprocessor	gacCoprocHost[COPROC_HOST_UNITS];
SCoprocTestJob	gsCoprocHostJob;
int32			gaiCoprocHostExpected[COPROC_TEST_SIZE * COPROC_TEST_SIZE];


//////////////////////////////////////////////////////////////////////////
//
// A multiply of all the rows from iSeed (TestHCP65Coprocessor.cpp's)
// written to the stopped coprocessor's job block, the product it should
// give worked out, and the job started.
//
//////////////////////////////////////////////////////////////////////////
bool CoprocHostStartJob(CCoprocessor* pcCoprocessor, int32 iSeed)
{
	int		iRow;
	int		iColumn;
	int		i;

	memset(&gsCoprocHostJob, 0, sizeof(gsCoprocHostJob));
	for (i = 0; i < COPROC_TEST_SIZE * COPROC_TEST_SIZE; i++)
	{
		gsCoprocHostJob.aiA[i] = iSeed * (i + 1) - 7;
		gsCoprocHostJob.aiB[i] = (i * 37 + iSeed) % 101 - 50;
	}
	for (iRow = 0; iRow < COPROC_TEST_SIZE; iRow++)
	{
		for (iColumn = 0; iColumn < COPROC_TEST_SIZE; iColumn++)
		{
			gaiCoprocHostExpected[iRow * COPROC_TEST_SIZE + iColumn] = 0;
			for (i = 0; i < COPROC_TEST_SIZE; i++)
			{
				gaiCoprocHostExpected[iRow * COPROC_TEST_SIZE + iColumn] += gsCoprocHostJob.aiA[iRow * COPROC_TEST_SIZE + i] * gsCoprocHostJob.aiB[i * COPROC_TEST_SIZE + iColumn];
			}
		}
	}
	gsCoprocHostJob.uiFirstRow = 0;
	gsCoprocHostJob.uiRows = COPROC_TEST_SIZE;
	if ((pcCoprocessor->WriteJob(offsetof(SCoprocTestJob, aiA), gsCoprocHostJob.aiA, sizeof(gsCoprocHostJob.aiA) * 2) != KERNAL_DEVICE_SUCCESS) ||
		(pcCoprocessor->WriteJob(offsetof(SCoprocTestJob, uiFirstRow), &gsCoprocHostJob.uiFirstRow, sizeof(uint16) * 2) != KERNAL_DEVICE_SUCCESS))
	{
		return false;
	}
	return pcCoprocessor->Start(COPROC_TEST_MULTIPLY) == KERNAL_DEVICE_SUCCESS;
}


//////////////////////////////////////////////////////////////////////////
//
// The finished job's block: done uiDone jobs and the product as it
// should be.
//
//////////////////////////////////////////////////////////////////////////
bool CoprocHostCheckJob(CCoprocessor* pcCoprocessor, uint16 uiDone)
{
	int		i;

	if (pcCoprocessor->ReadJob(0, &gsCoprocHostJob, sizeof(gsCoprocHostJob)) != KERNAL_DEVICE_SUCCESS)
	{
		return false;
	}
	if ((gsCoprocHostJob.sHeader.uiStatus != COPROCESSOR_JOB_DONE) || (gsCoprocHostJob.uiDone != uiDone) || (gsCoprocHostJob.iInitialised != 0x12345678))
	{
		return false;
	}
	for (i = 0; i < COPROC_TEST_SIZE * COPROC_TEST_SIZE; i++)
	{
		if (gsCoprocHostJob.aiC[i] != gaiCoprocHostExpected[i])
		{
			return false;
		}
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
int main(void)
{
	CCoprocessor		cOther;
	SCoprocessorHeader	sHeader;
	uint16				uiState;
	uint16				i;
	uint8				auiByte[2];

	//Two units fitted, each reset when opened; a third isn't.
	for (i = 0; i < COPROC_HOST_UNITS; i++)
	{
		gacCoprocHost[i].Init();
		if (gacCoprocHost[i].Open(0, i) != KERNAL_DEVICE_SUCCESS)
		{
			return 10;
		}
		if ((gacCoprocHost[i].State(&uiState) != KERNAL_DEVICE_SUCCESS) || (uiState != COPROCESSOR_STATE_RESET))
		{
			return 11;
		}
	}
	cOther.Init();
	if (cOther.Open(0, COPROC_HOST_UNITS) != KERNAL_DEVICE_BAD_UNIT)
	{
		return 12;
	}

	//What isn't there, isn't a coprocessor program (an executable has no header at $00:FFC0) or isn't the one the host
	//was built against isn't loaded.
	if (gacCoprocHost[0].Load("\\nothere.cop", COPROC_TEST_ID, COPROC_TEST_VERSION, sizeof(SCoprocTestJob), COPROC_HOST_TICKS) != KERNAL_DEVICE_NOT_FOUND)
	{
		return 13;
	}
	if (gacCoprocHost[0].Load("\\coprochost.exe", COPROC_TEST_ID, COPROC_TEST_VERSION, sizeof(SCoprocTestJob), COPROC_HOST_TICKS) != KERNAL_DEVICE_BAD_ARGUMENT)
	{
		return 14;
	}
	if (gacCoprocHost[0].Load(COPROC_HOST_PROGRAM, COPROC_TEST_ID, COPROC_TEST_VERSION + 1, sizeof(SCoprocTestJob), COPROC_HOST_TICKS) != COPROCESSOR_WRONG_PROGRAM)
	{
		return 15;
	}

	//Loaded, started to its job loop, stopped and checked.
	for (i = 0; i < COPROC_HOST_UNITS; i++)
	{
		if (gacCoprocHost[i].Load(COPROC_HOST_PROGRAM, COPROC_TEST_ID, COPROC_TEST_VERSION, sizeof(SCoprocTestJob), COPROC_HOST_TICKS) != KERNAL_DEVICE_SUCCESS)
		{
			return 20;
		}
		if ((gacCoprocHost[i].Header(&sHeader) != KERNAL_DEVICE_SUCCESS) || (sHeader.uiMagic != COPROCESSOR_HEADER_MAGIC) || (sHeader.uiState != COPROCESSOR_PROGRAM_STARTED) || (sHeader.uiJob != gacCoprocHost[i].GetJob()))
		{
			return 21;
		}
		if ((gacCoprocHost[i].State(&uiState) != KERNAL_DEVICE_SUCCESS) || (uiState != 0))
		{
			return 22;
		}
	}

	//A job each, side by side; while one runs its memory can't be read.  Then a second for coprocessor 0, which goes on
	//from its loop.
	for (i = 0; i < COPROC_HOST_UNITS; i++)
	{
		if (!CoprocHostStartJob(&gacCoprocHost[i], (int32)(3 + i * 8)))
		{
			return 30;
		}
	}
	if (gacCoprocHost[1].Read(0, auiByte, 2) != KERNAL_DEVICE_BAD_ARGUMENT)
	{
		return 31;
	}
	for (i = 0; i < COPROC_HOST_UNITS; i++)
	{
		if (gacCoprocHost[i].Finish(COPROC_HOST_TICKS) != KERNAL_DEVICE_SUCCESS)
		{
			return 32;
		}
	}
	if (!CoprocHostCheckJob(&gacCoprocHost[1], 1))
	{
		return 33;
	}
	if (!CoprocHostStartJob(&gacCoprocHost[0], -5) || (gacCoprocHost[0].Finish(COPROC_HOST_TICKS) != KERNAL_DEVICE_SUCCESS))
	{
		return 40;
	}
	if (!CoprocHostCheckJob(&gacCoprocHost[0], 2))
	{
		return 41;
	}

	//A command it doesn't know fails with the program's error, and it goes on.
	if ((gacCoprocHost[1].Start(9) != KERNAL_DEVICE_SUCCESS) || (gacCoprocHost[1].Finish(COPROC_HOST_TICKS) != COPROCESSOR_JOB_FAILED_RESULT) || (gacCoprocHost[1].GetError() != COPROC_TEST_UNKNOWN))
	{
		return 50;
	}

	//A wait with nothing to wait for times out.
	if (gacCoprocHost[1].Wait(2) != KERNAL_DEVICE_TIMEOUT)
	{
		return 60;
	}

	//Coprocessor 1 is left running: closing the handles resets both.
	if (gacCoprocHost[1].Run() != KERNAL_DEVICE_SUCCESS)
	{
		return 61;
	}
	for (i = 0; i < COPROC_HOST_UNITS; i++)
	{
		if (gacCoprocHost[i].Close() != KERNAL_DEVICE_SUCCESS)
		{
			return 62;
		}
	}
	return 0;
}

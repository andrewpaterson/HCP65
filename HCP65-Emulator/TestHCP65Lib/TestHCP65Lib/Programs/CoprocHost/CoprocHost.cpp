#include <stdio.h>
#include <stddef.h>
#include <string.h>
#include "HCP65User.h"
#include "HCP65CoprocessorBoard.h"
#include "../CoprocTest/CoprocTest.h"


//TestHCP65KernalCoprocessor runs this (\coprochost.exe) as its start up program with a Coprocessor Board that has two
//coprocessors fitted, and \coproc.bin on the card: coproc.cop (CoprocTest) as a coprocessor's memory holds it from
//address 0 (CoprocessorPlan.txt C5's loader isn't built yet, so the test flattens it).  It runs it on both by hand
//through COPROC.DRV and exits 0 if all was as it should be, else the number of the check that failed.
#define COPROC_HOST_IMAGE		"\\coproc.bin"
#define COPROC_HOST_CHUNK		4096
#define COPROC_HOST_UNITS		2
#define COPROC_HOST_TICKS		(KERNAL_DEVICE_TICKS_PER_SECOND * 4)


uint8			gauiCoprocHostChunk[COPROC_HOST_CHUNK];
SCoprocTestJob	gsCoprocHostJob;
int32			gaiCoprocHostExpected[COPROC_TEST_SIZE * COPROC_TEST_SIZE];


//////////////////////////////////////////////////////////////////////////
//
// The image written to the coprocessor's memory from 0.
//
//////////////////////////////////////////////////////////////////////////
bool CoprocHostLoad(uint16 uiHandle)
{
	FILE*	f;
	uint32	uiAddress;
	size_t	uiRead;
	uint32	uiDone;
	bool	bResult;

	f = fopen(COPROC_HOST_IMAGE, "rb");
	if (!f)
	{
		return false;
	}
	bResult = true;
	uiAddress = 0;
	for (;;)
	{
		uiRead = fread(gauiCoprocHostChunk, 1, COPROC_HOST_CHUNK, f);
		if (uiRead == 0)
		{
			break;
		}
		if (KernalDeviceWrite(uiHandle, uiAddress, gauiCoprocHostChunk, uiRead, &uiDone) != KERNAL_DEVICE_SUCCESS)
		{
			bResult = false;
			break;
		}
		uiAddress += uiRead;
	}
	fclose(f);
	return bResult && (uiAddress > 0x10000);
}


//////////////////////////////////////////////////////////////////////////
//
// The program's header, read from its memory.
//
//////////////////////////////////////////////////////////////////////////
bool CoprocHostHeader(uint16 uiHandle, SCoprocessorHeader* psHeader)
{
	uint32	uiDone;

	return KernalDeviceRead(uiHandle, COPROCESSOR_HEADER_ADDRESS, psHeader, sizeof(SCoprocessorHeader), &uiDone) == KERNAL_DEVICE_SUCCESS;
}


//////////////////////////////////////////////////////////////////////////
//
// A job from iSeed (TestHCP65Coprocessor.cpp's), written to the stopped
// coprocessor's job block, and the product it should give.
//
//////////////////////////////////////////////////////////////////////////
bool CoprocHostWriteJob(uint16 uiHandle, uint32 uiJob, int32 iSeed)
{
	int		iRow;
	int		iColumn;
	int		i;
	uint32	uiDone;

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
	if ((KernalDeviceWrite(uiHandle, uiJob + offsetof(SCoprocTestJob, aiA), gsCoprocHostJob.aiA, sizeof(gsCoprocHostJob.aiA) * 2, &uiDone) != KERNAL_DEVICE_SUCCESS) ||
		(KernalDeviceWrite(uiHandle, uiJob + offsetof(SCoprocTestJob, uiFirstRow), &gsCoprocHostJob.uiFirstRow, sizeof(uint16) * 2, &uiDone) != KERNAL_DEVICE_SUCCESS))
	{
		return false;
	}
	gsCoprocHostJob.sHeader.uiCommand = COPROC_TEST_MULTIPLY;
	gsCoprocHostJob.sHeader.uiStatus = COPROCESSOR_JOB_BUSY;
	gsCoprocHostJob.sHeader.uiError = 0;
	return KernalDeviceWrite(uiHandle, uiJob + offsetof(SCoprocJobHeader, uiCommand), (const void*)&gsCoprocHostJob.sHeader.uiCommand, sizeof(uint16) * 3, &uiDone) == KERNAL_DEVICE_SUCCESS;
}


//////////////////////////////////////////////////////////////////////////
//
// The stopped coprocessor's job block: done uiDone jobs and the product
// as it should be.
//
//////////////////////////////////////////////////////////////////////////
bool CoprocHostCheckJob(uint16 uiHandle, uint32 uiJob, uint16 uiDone)
{
	uint32	uiRead;
	int		i;

	if (KernalDeviceRead(uiHandle, uiJob, &gsCoprocHostJob, sizeof(gsCoprocHostJob), &uiRead) != KERNAL_DEVICE_SUCCESS)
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
// Runs it and waits for its touch, then stops it.  While it runs its
// memory can't be read.
//
//////////////////////////////////////////////////////////////////////////
uint16 CoprocHostRunUntilDone(uint16 uiHandle)
{
	uint32	uiState;
	uint32	uiDone;

	if (KernalDeviceControl(uiHandle, COPROCESSOR_BOARD_RUN, 0, NULL) != KERNAL_DEVICE_SUCCESS)
	{
		return 1;
	}
	if (KernalDeviceRead(uiHandle, 0, gauiCoprocHostChunk, 2, &uiDone) != KERNAL_DEVICE_BAD_ARGUMENT)
	{
		return 2;
	}
	if (KernalDeviceWait(uiHandle, 0, COPROC_HOST_TICKS) != KERNAL_DEVICE_SUCCESS)
	{
		return 3;
	}
	if ((KernalDeviceControl(uiHandle, COPROCESSOR_BOARD_STATE, 0, &uiState) != KERNAL_DEVICE_SUCCESS) || (uiState != COPROCESSOR_STATE_RUNNING))
	{
		return 4;
	}
	if (KernalDeviceControl(uiHandle, COPROCESSOR_BOARD_STOP, 0, NULL) != KERNAL_DEVICE_SUCCESS)
	{
		return 5;
	}
	if ((KernalDeviceControl(uiHandle, COPROCESSOR_BOARD_STATE, 0, &uiState) != KERNAL_DEVICE_SUCCESS) || (uiState != 0))
	{
		return 6;
	}
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
int main(void)
{
	uint16				auiHandles[COPROC_HOST_UNITS];
	uint16				uiHandle;
	SCoprocessorHeader	sHeader;
	uint32				uiJob;
	uint32				uiState;
	uint16				i;
	uint16				uiResult;
	uint32				uiDone;

	//Two units fitted, each reset when opened; a third isn't.
	for (i = 0; i < COPROC_HOST_UNITS; i++)
	{
		if (KernalDeviceOpen(COPROCESSOR_BOARD_MANUFACTURER, COPROCESSOR_BOARD_NAME, 0, i, &auiHandles[i]) != KERNAL_DEVICE_SUCCESS)
		{
			return 10;
		}
		if ((KernalDeviceControl(auiHandles[i], COPROCESSOR_BOARD_STATE, 0, &uiState) != KERNAL_DEVICE_SUCCESS) || (uiState != COPROCESSOR_STATE_RESET))
		{
			return 11;
		}
	}
	if (KernalDeviceOpen(COPROCESSOR_BOARD_MANUFACTURER, COPROCESSOR_BOARD_NAME, 0, COPROC_HOST_UNITS, &uiHandle) != KERNAL_DEVICE_BAD_UNIT)
	{
		return 12;
	}

	//Loaded, started: each touches once when it is ready (COPROCESSOR_PROGRAM_STARTED).
	uiJob = 0;
	for (i = 0; i < COPROC_HOST_UNITS; i++)
	{
		if (!CoprocHostLoad(auiHandles[i]))
		{
			return 20;
		}
		if (!CoprocHostHeader(auiHandles[i], &sHeader) || (sHeader.uiMagic != COPROCESSOR_HEADER_MAGIC) || (sHeader.uiState != COPROCESSOR_PROGRAM_LOADED) || (sHeader.uiJob == 0))
		{
			return 21;
		}
		uiJob = sHeader.uiJob;
		uiResult = CoprocHostRunUntilDone(auiHandles[i]);
		if (uiResult)
		{
			return 30 + uiResult;
		}
		if (!CoprocHostHeader(auiHandles[i], &sHeader) || (sHeader.uiState != COPROCESSOR_PROGRAM_STARTED))
		{
			return 22;
		}
		if ((KernalDeviceRead(auiHandles[i], uiJob, &gsCoprocHostJob.sHeader, sizeof(SCoprocJobHeader), &uiDone) != KERNAL_DEVICE_SUCCESS) ||
			(gsCoprocHostJob.sHeader.uiID != COPROC_TEST_ID) || (gsCoprocHostJob.sHeader.uiVersion != COPROC_TEST_VERSION) || (gsCoprocHostJob.sHeader.uiSize != sizeof(SCoprocTestJob)))
		{
			return 23;
		}
	}

	//A job each, then a second for coprocessor 0, which goes on from its loop.
	for (i = 0; i < COPROC_HOST_UNITS; i++)
	{
		if (!CoprocHostWriteJob(auiHandles[i], uiJob, (int32)(3 + i * 8)))
		{
			return 40;
		}
		uiResult = CoprocHostRunUntilDone(auiHandles[i]);
		if (uiResult)
		{
			return 50 + uiResult;
		}
		if (!CoprocHostCheckJob(auiHandles[i], uiJob, 1))
		{
			return 41;
		}
	}
	if (!CoprocHostWriteJob(auiHandles[0], uiJob, -5))
	{
		return 60;
	}
	uiResult = CoprocHostRunUntilDone(auiHandles[0]);
	if (uiResult)
	{
		return 70 + uiResult;
	}
	if (!CoprocHostCheckJob(auiHandles[0], uiJob, 2))
	{
		return 61;
	}

	//A wait with nothing to wait for times out.
	if (KernalDeviceWait(auiHandles[1], 0, 2) != KERNAL_DEVICE_TIMEOUT)
	{
		return 80;
	}

	//Coprocessor 1 is left running: closing the handles resets both.
	if (KernalDeviceControl(auiHandles[1], COPROCESSOR_BOARD_RUN, 0, NULL) != KERNAL_DEVICE_SUCCESS)
	{
		return 81;
	}
	for (i = 0; i < COPROC_HOST_UNITS; i++)
	{
		if (KernalDeviceClose(auiHandles[i]) != KERNAL_DEVICE_SUCCESS)
		{
			return 82;
		}
	}
	return 0;
}

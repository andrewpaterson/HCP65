#include <string.h>
#include "KernalDriver.h"
#include "KernalInterrupts.h"
#include "KernalDeviceCalls.h"
#include "UserLib/HCP65User.h"
#include "UserLib/HCP65CoprocessorBoard.h"
#include "../CoprocTest/CoprocTest.h"
#include "CoprocKernal.h"


#define COPROC_KERNAL_TICKS		(KERNAL_TICKS_PER_SECOND * 4)


//A driver that uses coprocessors as the kernal or any driver would: COPROC_KERNAL_* (CoprocKernal.h).
class CKernalCoprocKernal : public CKernalDriver
{
public:
	uint16	Control(uint16 uiUnit, uint16 uiCode, uint32 uiValue, uint32* puiResult) override;
};


static int32	gaiCoprocKernalExpected[COPROC_TEST_SIZE * COPROC_TEST_SIZE];


//////////////////////////////////////////////////////////////////////////
//
// The job, with A and B from a seed, written in place into the mapped
// coprocessor's job block, and the product it should give worked out.
//
//////////////////////////////////////////////////////////////////////////
static void CoprocKernalWriteJob(SCoprocTestJob* psJob)
{
	int		iRow;
	int		iColumn;
	int		i;

	for (i = 0; i < COPROC_TEST_SIZE * COPROC_TEST_SIZE; i++)
	{
		psJob->aiA[i] = 5 * (i + 1) - 7;
		psJob->aiB[i] = (i * 37 + 5) % 101 - 50;
	}
	for (iRow = 0; iRow < COPROC_TEST_SIZE; iRow++)
	{
		for (iColumn = 0; iColumn < COPROC_TEST_SIZE; iColumn++)
		{
			gaiCoprocKernalExpected[iRow * COPROC_TEST_SIZE + iColumn] = 0;
			for (i = 0; i < COPROC_TEST_SIZE; i++)
			{
				gaiCoprocKernalExpected[iRow * COPROC_TEST_SIZE + iColumn] += psJob->aiA[iRow * COPROC_TEST_SIZE + i] * psJob->aiB[i * COPROC_TEST_SIZE + iColumn];
			}
		}
	}
	psJob->uiFirstRow = 0;
	psJob->uiRows = COPROC_TEST_SIZE;
	psJob->sHeader.uiCommand = COPROC_TEST_MULTIPLY;
	psJob->sHeader.uiStatus = COPROCESSOR_JOB_BUSY;
	psJob->sHeader.uiError = 0;
}


//////////////////////////////////////////////////////////////////////////
//
// Runs the coprocessor until it touches, then stops it.
//
//////////////////////////////////////////////////////////////////////////
static bool CoprocKernalRunToTouch(uint16 uiHandle)
{
	return (KernalCoprocessorControl(uiHandle, COPROCESSOR_BOARD_RUN, 0, NULL) == KERNAL_DEVICE_SUCCESS) &&
		   (KernalCoprocessorWait(uiHandle, COPROC_KERNAL_TICKS) == KERNAL_DEVICE_SUCCESS) &&
		   (KernalCoprocessorControl(uiHandle, COPROCESSOR_BOARD_STOP, 0, NULL) == KERNAL_DEVICE_SUCCESS);
}


//////////////////////////////////////////////////////////////////////////
//
// Coprocessor uiCoprocessor opened, coproc.cop loaded and run to its job
// loop; its memory mapped (a kernel pointer) and its header and job
// block checked; a multiply written in place; not run while mapped, then
// run unmapped and its product checked in place.  0 or the failed step.
//
//////////////////////////////////////////////////////////////////////////
static uint32 CoprocKernalRun(uint16 uiHandle)
{
	SCoprocessorHeader*	psHeader;
	SCoprocTestJob*		psJob;
	uint32				uiJob;
	uint32				uiMemory;
	uint32				uiAgain;
	int					i;

	if (KernalCoprocessorControl(uiHandle, COPROCESSOR_BOARD_LOAD, (uint32)COPROC_KERNAL_PROGRAM, &uiJob) != KERNAL_DEVICE_SUCCESS)
	{
		return 1;
	}
	if (!CoprocKernalRunToTouch(uiHandle))
	{
		return 2;
	}
	if ((KernalCoprocessorControl(uiHandle, COPROCESSOR_BOARD_MAP, 0, &uiMemory) != KERNAL_DEVICE_SUCCESS) || (uiMemory == 0))
	{
		return 3;
	}
	psHeader = (SCoprocessorHeader*)(uiMemory + COPROCESSOR_HEADER_ADDRESS);
	psJob = (SCoprocTestJob*)(uiMemory + uiJob);
	if ((psHeader->uiMagic != COPROCESSOR_HEADER_MAGIC) || (psHeader->uiState != COPROCESSOR_PROGRAM_STARTED) || (psHeader->uiJob != uiJob))
	{
		return 4;
	}
	if ((psJob->sHeader.uiID != COPROC_TEST_ID) || (psJob->sHeader.uiVersion != COPROC_TEST_VERSION) || (psJob->sHeader.uiSize != sizeof(SCoprocTestJob)))
	{
		return 5;
	}
	CoprocKernalWriteJob(psJob);
	if (KernalCoprocessorControl(uiHandle, COPROCESSOR_BOARD_RUN, 0, NULL) != KERNAL_DEVICE_IN_USE)
	{
		return 6;
	}
	if ((KernalCoprocessorControl(uiHandle, COPROCESSOR_BOARD_UNMAP, 0, NULL) != KERNAL_DEVICE_SUCCESS) || !CoprocKernalRunToTouch(uiHandle))
	{
		return 7;
	}
	if ((KernalCoprocessorControl(uiHandle, COPROCESSOR_BOARD_MAP, 0, &uiAgain) != KERNAL_DEVICE_SUCCESS) || (uiAgain != uiMemory))
	{
		return 8;
	}
	if ((psJob->sHeader.uiStatus != COPROCESSOR_JOB_DONE) || (psJob->uiDone != 1))
	{
		return 9;
	}
	for (i = 0; i < COPROC_TEST_SIZE * COPROC_TEST_SIZE; i++)
	{
		if (psJob->aiC[i] != gaiCoprocKernalExpected[i])
		{
			return 10;
		}
	}
	if (KernalCoprocessorControl(uiHandle, COPROCESSOR_BOARD_UNMAP, 0, NULL) != KERNAL_DEVICE_SUCCESS)
	{
		return 11;
	}
	return 0;
}


//////////////////////////////////////////////////////////////////////////
//
// uiCount allocated for the kernal and closed: what allocating gave.
//
//////////////////////////////////////////////////////////////////////////
static uint32 CoprocKernalAllocate(uint16 uiCount)
{
	uint16	auiHandles[COPROC_KERNAL_UNITS + 1];
	uint16	uiResult;
	uint16	i;

	uiResult = KernalCoprocessorAllocate(uiCount, auiHandles);
	for (i = 0; (i < uiCount) && (uiResult == KERNAL_DEVICE_SUCCESS); i++)
	{
		if (KernalCoprocessorClose(auiHandles[i]) != KERNAL_DEVICE_SUCCESS)
		{
			return COPROC_KERNAL_OPEN_FAILED;
		}
	}
	return uiResult;
}


//////////////////////////////////////////////////////////////////////////
//
// COPROC_KERNAL_RUN on coprocessor uiValue: opened for the kernal, run
// and closed.  COPROC_KERNAL_ALLOCATE: uiValue of them (no more than the
// machine's and one).
//
//////////////////////////////////////////////////////////////////////////
uint16 CKernalCoprocKernal::Control(uint16 uiUnit, uint16 uiCode, uint32 uiValue, uint32* puiResult)
{
	uint16	uiHandle;
	uint16	uiResult;

	if ((uiCode == COPROC_KERNAL_ALLOCATE) && (uiValue <= COPROC_KERNAL_UNITS + 1))
	{
		*puiResult = CoprocKernalAllocate((uint16)uiValue);
		return KERNAL_DRIVER_SUCCESS;
	}
	if (uiCode != COPROC_KERNAL_RUN)
	{
		return KERNAL_DRIVER_NOT_SUPPORTED;
	}
	uiResult = KernalCoprocessorOpen(0, (uint16)uiValue, &uiHandle);
	if (uiResult != KERNAL_DEVICE_SUCCESS)
	{
		*puiResult = COPROC_KERNAL_OPEN_FAILED + uiResult;
		return KERNAL_DRIVER_SUCCESS;
	}
	*puiResult = CoprocKernalRun(uiHandle);
	if ((KernalCoprocessorClose(uiHandle) != KERNAL_DEVICE_SUCCESS) && (*puiResult == 0))
	{
		*puiResult = 12;
	}
	return KERNAL_DRIVER_SUCCESS;
}


static CKernalCoprocKernal	gcCoprocKernal;


extern "C" CKernalDriver* KernalCreateDriver(uint16 uiIndex)
{
	return (uiIndex == 0) ? &gcCoprocKernal : NULL;
}


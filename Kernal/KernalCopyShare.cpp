#include <stddef.h>
#include "KernalDevices.h"
#include "KernalDriver.h"
#include "KernalInterrupts.h"
#include "KernalProcessors.h"
#include "KernalScheduler.h"
#include "KernalCopyShare.h"
#include "Kernal.h"


uint8			gbKernalCopies;
uint8			guiKernalCopiers;

KERNAL_NO_INLINE static void	KernalMakeCopy(SKernalCopyRows* psRows, bool bShare);
static uint8	guiKernalGiven;		//MPU0: bit n is set if MPUn has been given a job that KernalFinishCopies hasn't waited for.


//KernalNmiCopies.asm's offsets.
static_assert(sizeof(SKernalCopyJob) == KERNAL_COPY_JOB_SIZE, "SKernalCopyJob");
static_assert(offsetof(SKernalCopyQueue, asJobs) == 8, "SKernalCopyQueue");


//////////////////////////////////////////////////////////////////////////
//
// A satellite: the NMI handler's pointers to its ring and to the board
// that makes its copies, and MPU0 told it has one, or that it hasn't.
//
//////////////////////////////////////////////////////////////////////////
void KernalSetCopies(void)
{
	uint8	uiProcessor;

	uiProcessor = KernalProcessorNumber();
	gbKernalCopies = 0;
	if ((gpsKernalShared == NULL) || (uiProcessor == 0))
	{
		return;
	}
	if (!gpuiKernalBlitter)
	{
		gpsKernalShared->auiCopies[uiProcessor] = 0;
		return;
	}
	*(SKernalCopyQueue**)(KERNAL_NMI_COPIES_PAGE + KERNAL_NMI_COPIES_QUEUE) = &gpsKernalShared->aasCopies[0][uiProcessor];
	*(volatile uint8**)(KERNAL_NMI_COPIES_PAGE + KERNAL_NMI_COPIES_BOARD) = gpuiKernalBlitter;
	gbKernalCopies = 1;
	gpsKernalShared->auiCopies[uiProcessor] = KERNAL_COPIES_PLAIN;
}


//////////////////////////////////////////////////////////////////////////
//
// MPU0: which satellites have a board, kept here so that a copy with none
// to share it with costs a byte's test.
//
//////////////////////////////////////////////////////////////////////////
void KernalFindCopiers(void)
{
	uint8	uiCopiers;
	uint8	i;

	uiCopiers = 0;
	for (i = 1; i < KERNAL_MAX_PROCESSORS; i++)
	{
		if ((gpsKernalShared->auiCopies[i] != 0) && (gpsKernalShared->aasCopies[0][i].uiTaken == 0))
		{
			uiCopiers = (uint8)(uiCopiers | (1 << i));
		}
	}
	guiKernalCopiers = uiCopiers;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether any processor has a board that copies.
//
//////////////////////////////////////////////////////////////////////////
bool KernalHasCopyBoard(void)
{
	return (gpuiKernalBlitter != NULL) || (guiKernalCopiers != 0);
}


//////////////////////////////////////////////////////////////////////////
//
// Satellite uiProcessor's jobs taken back and made by others, and no more
// given to it.  It says it has begun a job before it looks whether they
// are taken, and they are taken here before looking whether it has begun:
// main memory is in strict turn, so one of the two sees the other.  If
// both do it says it has left the job.  One that stays begun may have its
// board still writing, so the satellite is held in reset, which stops the
// board, before the job is made again.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static void KernalTakeCopies(uint8 uiProcessor)
{
	SKernalCopyQueue*	psQueue;
	SKernalCopyRows		sRows;
	uint16				uiStart;
	uint8				uiJob;

	psQueue = &gpsKernalShared->aasCopies[0][uiProcessor];
	psQueue->uiTaken = 1;
	guiKernalCopiers = (uint8)(guiKernalCopiers & ~(1 << uiProcessor));
	uiStart = (uint16)guiKernalTicks;
	while (psQueue->uiBegun != psQueue->uiDone)
	{
		if ((uint16)((uint16)guiKernalTicks - uiStart) >= KERNAL_COPY_BEGUN_TICKS)
		{
			KernalLoseSatellites((uint8)(1 << (uiProcessor - 1)));
			break;
		}
	}
	for (uiJob = psQueue->uiDone; uiJob != psQueue->uiWrite; uiJob++)
	{
		sRows = psQueue->asJobs[uiJob & (KERNAL_COPY_JOBS - 1)].sRows;
		KernalMakeCopy(&sRows, false);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// Waits until satellite uiProcessor has uiMost jobs or fewer left.  It is
// signalled again when its ring hasn't moved for a while: it leaves its
// jobs for the next signal when a device of its own is interrupting, or
// when the signal came as its program's turn ended.  After
// KERNAL_COPY_TICKS it is given up (KernalTakeCopies), and has none.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static void KernalAwaitCopies(uint8 uiProcessor, uint8 uiMost)
{
	SKernalCopyQueue*	psQueue;
	uint16				uiLooks;
	uint16				uiStart;
	uint8				uiWrite;
	uint8				uiDone;
	uint8				uiLast;

	psQueue = &gpsKernalShared->aasCopies[0][uiProcessor];
	uiWrite = psQueue->uiWrite;
	uiLast = psQueue->uiDone;
	uiLooks = 0;
	uiStart = (uint16)guiKernalTicks;
	for (;;)
	{
		uiDone = psQueue->uiDone;
		if ((uint8)(uiWrite - uiDone) <= uiMost)
		{
			return;
		}
		if (uiDone != uiLast)
		{
			uiLast = uiDone;
			uiLooks = 0;
			uiStart = (uint16)guiKernalTicks;
		}
		uiLooks++;
		if (uiLooks == KERNAL_COPY_LOOKS)
		{
			uiLooks = 0;
			if ((uint16)((uint16)guiKernalTicks - uiStart) >= KERNAL_COPY_TICKS)
			{
				KernalTakeCopies(uiProcessor);
				return;
			}
			KernalPulse((uint8)(1 << (uiProcessor - 1)));
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// psRows, a job's worth of them, given to satellite uiProcessor if it has
// room for another: false if not.  It is signalled if its ring may have
// been empty: while the job before isn't done its handler has still to
// look for the next.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static bool KernalGiveCopy(uint8 uiProcessor, const SKernalCopyRows* psRows)
{
	SKernalCopyQueue*	psQueue;
	uint8				uiWrite;

	psQueue = &gpsKernalShared->aasCopies[0][uiProcessor];
	uiWrite = psQueue->uiWrite;
	if ((uint8)(uiWrite - psQueue->uiDone) >= KERNAL_COPY_JOBS_GIVEN)
	{
		return false;
	}
	psQueue->asJobs[uiWrite & (KERNAL_COPY_JOBS - 1)].sRows = *psRows;
	psQueue->uiWrite = (uint8)(uiWrite + 1);
	guiKernalGiven = (uint8)(guiKernalGiven | (1 << uiProcessor));
	if (psQueue->uiDone == uiWrite)
	{
		KernalPulse((uint8)(1 << (uiProcessor - 1)));
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// A job's worth of rows copied by whoever is free: a satellite, if bShare,
// else MPU0's board.  With no board of MPU0's they wait for a satellite
// (bShare is nothing then), and with none at all the processor copies
// them.  *psRows is changed.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static void KernalMakeCopy(SKernalCopyRows* psRows, bool bShare)
{
	uint8	i;

	for (;;)
	{
		if (bShare || !gpuiKernalBlitter)
		{
			for (i = 1; i < KERNAL_MAX_PROCESSORS; i++)
			{
				if ((guiKernalCopiers & (1 << i)) && KernalGiveCopy(i, psRows))
				{
					return;
				}
			}
		}
		if (gpuiKernalBlitter)
		{
			KernalMainCopyRows(psRows);
			return;
		}
		if (guiKernalCopiers == 0)
		{
			break;
		}
		KernalAwaitCopies((guiKernalCopiers & 2) ? 1 : 2, KERNAL_COPY_JOBS_GIVEN - 1);
	}
	for (; psRows->uiRows > 0; psRows->uiRows--)
	{
		KernalMainCopy(psRows->puiDest, psRows->puiSource, psRows->uiCount, psRows->uiTransparent);
		psRows->puiDest += psRows->uiDestStride;
		psRows->puiSource += psRows->uiSourceStride;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// See KernalDriver.h.  MPU0 makes the last job, as nothing is left to do
// beside it: a copy that is one job isn't shared, and is found without a
// division.
//
//////////////////////////////////////////////////////////////////////////
void KernalShareRows(SKernalCopyRows* psRows)
{
	SKernalCopyRows	sJob;
	uint16			uiLast;
	uint16			uiSource;
	uint16			uiRows;
	uint16			uiMost;

	if (gpuiKernalBlitter && ((guiKernalCopiers == 0) ||
		((psRows->uiRows <= KERNAL_COPY_JOB_MOST_ROWS) && (psRows->uiCount <= KERNAL_COPY_JOB_MOST_COUNT) && ((uint16)(psRows->uiRows * (uint16)(psRows->uiCount + KERNAL_COPY_ROW_BYTES)) <= KERNAL_COPY_JOB_BYTES))))
	{
		KernalMainCopyRows(psRows);
		return;
	}

	//The rows that are all in the source's bank.
	uiLast = (uint16)(0 - psRows->uiCount);
	uiSource = (uint16)(uint32)psRows->puiSource;
	if (uiSource > uiLast)
	{
		return;
	}
	uiRows = psRows->uiRows;
	if (psRows->uiSourceStride != 0)
	{
		uiMost = (uint16)((uint16)(uiLast - uiSource) / psRows->uiSourceStride);
		if (uiMost < uiRows)
		{
			uiRows = (uint16)(uiMost + 1);
		}
	}

	sJob = *psRows;
	uiMost = (uint16)(KERNAL_COPY_JOB_BYTES / (uint16)(psRows->uiCount + KERNAL_COPY_ROW_BYTES));
	uiMost = (uiMost > 0) ? uiMost : 1;
	while (uiRows > 0)
	{
		sJob.puiDest = psRows->puiDest;
		sJob.puiSource = psRows->puiSource;
		sJob.uiRows = (uiRows < uiMost) ? uiRows : uiMost;
		uiRows = (uint16)(uiRows - sJob.uiRows);
		psRows->uiRows = (uint16)(psRows->uiRows - sJob.uiRows);
		psRows->puiDest += (uint32)sJob.uiRows * sJob.uiDestStride;
		psRows->puiSource += (uint32)sJob.uiRows * sJob.uiSourceStride;
		KernalMakeCopy(&sJob, uiRows > 0);
	}
}


//////////////////////////////////////////////////////////////////////////
//
// See KernalDriver.h.
//
//////////////////////////////////////////////////////////////////////////
void KernalShareCopy(uint8* puiDest, const uint8* puiSource, uint16 uiCount, uint16 uiTransparent, uint16 uiMore)
{
	SKernalCopyRows	sRows;

	if ((guiKernalCopiers == 0) || (uiCount < KERNAL_COPY_SHARE_LEAST) || ((uiMore == 0) && gpuiKernalBlitter))
	{
		KernalMainCopy(puiDest, puiSource, uiCount, uiTransparent);
		return;
	}
	sRows.uiDestStride = 0;
	sRows.uiSourceStride = 0;
	sRows.uiTransparent = uiTransparent;
	do
	{
		sRows.puiDest = puiDest;
		sRows.puiSource = puiSource;
		sRows.uiRows = 1;
		sRows.uiCount = (uiCount < KERNAL_COPY_JOB_COUNT) ? uiCount : KERNAL_COPY_JOB_COUNT;
		puiDest += sRows.uiCount;
		puiSource += sRows.uiCount;
		uiCount = (uint16)(uiCount - sRows.uiCount);
		KernalMakeCopy(&sRows, (uiCount != 0) || (uiMore != 0));
	}
	while (uiCount > 0);
}


//////////////////////////////////////////////////////////////////////////
//
// See KernalDriver.h.
//
//////////////////////////////////////////////////////////////////////////
void KernalFinishCopies(void)
{
	uint8	i;

	if (guiKernalGiven == 0)
	{
		return;
	}
	for (i = 1; i < KERNAL_MAX_PROCESSORS; i++)
	{
		if (guiKernalGiven & guiKernalCopiers & (1 << i))
		{
			KernalAwaitCopies(i, 0);
		}
	}
	guiKernalGiven = 0;
}

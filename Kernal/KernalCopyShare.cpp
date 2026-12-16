#include <stddef.h>
#include <string.h>
#include "KernalDevices.h"
#include "KernalDriver.h"
#include "KernalInterrupts.h"
#include "KernalProcessors.h"
#include "KernalScheduler.h"
#include "KernalCopyShare.h"
#include "Kernal.h"


uint8			gbKernalCopies;
uint8			guiKernalCopiers;
uint8			guiKernalScalers;

KERNAL_NO_INLINE static void	KernalMakeCopy(SKernalCopyRows* psRows, bool bShare);
static uint8	guiKernalGiven;		//MPU0: bit n is set if MPUn has been given a job that KernalFinishCopies hasn't waited for.

static SKernalCopyQueue*	gapsKernalCopies[KERNAL_MAX_PROCESSORS];	//MPU0: each satellite's ring, as finding one takes a multiply.
static const uint8*	gpuiKernalOffsets;		//MPU0: KernalShareOffsets',
static uint16		guiKernalOffsets;		//how many,
static uint16		gauiKernalOffsetsGiven[KERNAL_MAX_PROCESSORS];	//and how many of them each satellite's board has been given.


//KernalNmiCopies.asm's offsets.
static_assert(sizeof(SKernalCopyJob) == KERNAL_COPY_JOB_SIZE, "SKernalCopyJob");
static_assert(offsetof(SKernalCopyQueue, asJobs) == 8, "SKernalCopyQueue");
static_assert(offsetof(SKernalCopyRows, uiSourceStep) == 20, "SKernalCopyRows");


//////////////////////////////////////////////////////////////////////////
//
// A satellite: the NMI handler's pointers to its ring and to the boards
// that make its copies, and MPU0 told what they can copy.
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
	*(volatile uint8**)(KERNAL_NMI_COPIES_PAGE + KERNAL_NMI_COPIES_BLITTER) = gpuiKernalBlitter;
	*(volatile uint8**)(KERNAL_NMI_COPIES_PAGE + KERNAL_NMI_COPIES_GRAPHICS) = gpuiKernalGraphics;
	gbKernalCopies = 1;
	gpsKernalShared->auiCopies[uiProcessor] = gpuiKernalGraphics ? (KERNAL_COPIES_PLAIN | KERNAL_COPIES_SCALED) : KERNAL_COPIES_PLAIN;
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
	uint8	uiScalers;
	uint8	i;

	uiCopiers = 0;
	uiScalers = 0;
	for (i = 1; i < KERNAL_MAX_PROCESSORS; i++)
	{
		gapsKernalCopies[i] = &gpsKernalShared->aasCopies[0][i];
		if ((gpsKernalShared->auiCopies[i] != 0) && (gpsKernalShared->aasCopies[0][i].uiTaken == 0))
		{
			uiCopiers = (uint8)(uiCopiers | (1 << i));
			if (gpsKernalShared->auiCopies[i] & KERNAL_COPIES_SCALED)
			{
				uiScalers = (uint8)(uiScalers | (1 << i));
			}
		}
	}
	guiKernalCopiers = uiCopiers;
	guiKernalScalers = uiScalers;
}


//////////////////////////////////////////////////////////////////////////
//
// Whether any processor has a board that copies, and whether any has a
// Graphics Board.
//
//////////////////////////////////////////////////////////////////////////
bool KernalHasCopyBoard(void)
{
	return (gpuiKernalBlitter != NULL) || (guiKernalCopiers != 0);
}
bool KernalHasScaledBoard(void)
{
	return (gpuiKernalGraphics != NULL) || (guiKernalScalers != 0);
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
	guiKernalScalers = (uint8)(guiKernalScalers & ~(1 << uiProcessor));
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
		if (sRows.uiRows > 0)  //Not its board's offsets.
		{
			KernalMakeCopy(&sRows, false);
		}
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
// psRows, a job's worth of them, given to satellite uiProcessor (uiBit is
// its bit, 1 << uiProcessor) if it has room for another: false if not.
// It is signalled if its ring may have been empty: while the job before
// isn't done its handler has still to look for the next.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static bool KernalGiveCopy(uint8 uiProcessor, uint8 uiBit, const SKernalCopyRows* psRows)
{
	SKernalCopyQueue*	psQueue;
	SKernalCopyRows*	psJob;
	uint8				uiWrite;

	psQueue = gapsKernalCopies[uiProcessor];
	uiWrite = psQueue->uiWrite;
	if ((uint8)(uiWrite - psQueue->uiDone) >= KERNAL_COPY_JOBS_GIVEN)
	{
		return false;
	}
	psJob = &psQueue->asJobs[uiWrite & (KERNAL_COPY_JOBS - 1)].sRows;
	if (psRows->uiStart == 0)
	{
		memcpy(psJob, psRows, offsetof(SKernalCopyRows, uiSourceStep));
	}
	else
	{
		*psJob = *psRows;
	}
	psQueue->uiWrite = (uint8)(uiWrite + 1);
	guiKernalGiven = (uint8)(guiKernalGiven | uiBit);
	if (psQueue->uiDone == uiWrite)
	{
		KernalPulse((uint8)(uiBit >> 1));
	}
	return true;
}


//////////////////////////////////////////////////////////////////////////
//
// Satellite uiProcessor's (its bit uiBit) Graphics Board given what it
// hasn't of the offsets: false if it has no room for all of them yet.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static bool KernalGiveOffsets(uint8 uiProcessor, uint8 uiBit)
{
	SKernalCopyRows	sRows;
	uint16			uiGiven;
	uint16			uiCount;

	uiGiven = gauiKernalOffsetsGiven[uiProcessor];
	if (uiGiven >= guiKernalOffsets)
	{
		return true;
	}
	memset(&sRows, 0, sizeof(SKernalCopyRows));
	sRows.uiSourceStride = KERNAL_SHARE_OFFSETS_MOST;
	for (; uiGiven < guiKernalOffsets; uiGiven = (uint16)(uiGiven + uiCount))
	{
		uiCount = (uint16)((guiKernalOffsets - uiGiven + 1) & ~1);
		uiCount = (uiCount < KERNAL_COPY_OFFSETS) ? uiCount : KERNAL_COPY_OFFSETS;
		sRows.puiSource = gpuiKernalOffsets + uiGiven;
		sRows.uiStart = (uint16)(KERNAL_GRAPHICS_FREE_START + uiGiven);
		sRows.uiCount = uiCount;
		if (!KernalGiveCopy(uiProcessor, uiBit, &sRows))
		{
			break;
		}
	}
	gauiKernalOffsetsGiven[uiProcessor] = uiGiven;
	return uiGiven >= guiKernalOffsets;
}


//////////////////////////////////////////////////////////////////////////
//
// A job's worth of rows copied by whoever is free: a satellite, if bShare,
// else MPU0's board.  With no board of MPU0's for them they wait for a
// satellite (bShare is nothing then).  With none at all, the last having
// been lost with them, the processor copies plain ones; the others, this
// once, aren't drawn.  *psRows is changed.
//
//////////////////////////////////////////////////////////////////////////
KERNAL_NO_INLINE static void KernalMakeCopy(SKernalCopyRows* psRows, bool bShare)
{
	uint8	uiCopiers;
	uint8	uiBit;
	uint8	i;
	bool	bOwn;

	bOwn = (psRows->uiStart == 0) ? (gpuiKernalBlitter != NULL) : (gpuiKernalGraphics != NULL);
	for (;;)
	{
		uiCopiers = (psRows->uiStart == 0) ? guiKernalCopiers : guiKernalScalers;
		if (bShare || !bOwn)
		{
			for (i = 1, uiBit = 2; i < KERNAL_MAX_PROCESSORS; i++, uiBit <<= 1)
			{
				if ((uiCopiers & uiBit) && ((psRows->uiStart == 0) || KernalGiveOffsets(i, uiBit)) && KernalGiveCopy(i, uiBit, psRows))
				{
					return;
				}
			}
		}
		if (bOwn)
		{
			KernalMainCopyRows(psRows);
			return;
		}
		if (uiCopiers == 0)
		{
			break;
		}
		KernalAwaitCopies((uiCopiers & 2) ? 1 : 2, KERNAL_COPY_JOBS_GIVEN - 1);
	}
	if (psRows->uiStart != 0)
	{
		return;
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
	uint8*			puiDest;
	uint32			uiBank;
	uint32			uiTotal;
	uint32			uiJobDest;
	uint16			uiJobSource;
	uint16			uiJobStep;
	uint16			uiLast;
	uint16			uiSource;
	uint16			uiRows;
	uint16			uiLeft;
	uint16			uiMost;
	bool			bPlain;

	bPlain = (psRows->uiStart == 0);
	if ((bPlain ? gpuiKernalBlitter : gpuiKernalGraphics) && (((bPlain ? guiKernalCopiers : guiKernalScalers) == 0) ||
		((psRows->uiRows <= KERNAL_COPY_JOB_MOST_ROWS) && (psRows->uiCount <= KERNAL_COPY_JOB_MOST_COUNT) && ((uint16)(psRows->uiRows * (uint16)(psRows->uiCount + KERNAL_COPY_ROW_BYTES)) <= KERNAL_COPY_JOB_BYTES))))
	{
		KernalMainCopyRows(psRows);
		return;
	}

	//The plain rows that are all in the source's bank.
	sJob = *psRows;
	uiRows = psRows->uiRows;
	if (bPlain)
	{
		uiLast = (uint16)(0 - psRows->uiCount);
		uiSource = (uint16)(uint32)psRows->puiSource;
		if (uiSource > uiLast)
		{
			return;
		}
		if (psRows->uiSourceStride != 0)
		{
			uiMost = (uint16)((uint16)(uiLast - uiSource) / psRows->uiSourceStride);
			if (uiMost < uiRows)
			{
				uiRows = (uint16)(uiMost + 1);
			}
		}
		sJob.uiDenominator = 0;
	}

	//What a job of the most rows moves on: the destination, the source in its bank, and a scaled one's remainder.
	uiMost = (uint16)(KERNAL_COPY_JOB_BYTES / (uint16)(psRows->uiCount + KERNAL_COPY_ROW_BYTES));
	uiMost = (uiMost > 0) ? uiMost : 1;
	uiJobDest = 0;
	uiJobSource = 0;
	uiJobStep = 0;
	if (uiRows > uiMost)
	{
		uiJobDest = (uint32)uiMost * sJob.uiDestStride;
		uiJobSource = (uint16)(uiMost * sJob.uiSourceStride);
		if (sJob.uiDenominator != 0)
		{
			uiTotal = (uint32)uiMost * sJob.uiStep;
			uiSource = (uint16)(uiTotal / sJob.uiDenominator);
			uiJobSource = (uint16)(uiJobSource + uiSource * sJob.uiSourceStep);
			uiJobStep = (uint16)(uiTotal - (uint32)uiSource * sJob.uiDenominator);
		}
	}
	//KernalMakeCopy changes the destination, the source and the rows, and no more.
	puiDest = sJob.puiDest;
	uiBank = (uint32)sJob.puiSource & 0xFFFF0000;
	uiSource = (uint16)(uint32)sJob.puiSource;
	for (uiLeft = uiRows; uiLeft > uiMost; uiLeft = (uint16)(uiLeft - uiMost))
	{
		sJob.uiRows = uiMost;
		KernalMakeCopy(&sJob, true);
		puiDest += uiJobDest;
		sJob.puiDest = puiDest;
		uiSource = (uint16)(uiSource + uiJobSource);
		if (sJob.uiDenominator != 0)
		{
			uiTotal = (uint32)sJob.uiRemainder + uiJobStep;
			if (uiTotal >= sJob.uiDenominator)
			{
				uiTotal -= sJob.uiDenominator;
				uiSource = (uint16)(uiSource + sJob.uiSourceStep);
			}
			sJob.uiRemainder = (uint16)uiTotal;
		}
		sJob.puiSource = (const uint8*)(uiBank | uiSource);
	}
	sJob.uiRows = uiLeft;
	KernalMakeCopy(&sJob, false);

	psRows->uiRows = (uint16)(psRows->uiRows - uiRows);
	psRows->puiDest += (uint32)uiRows * psRows->uiDestStride;
	if (bPlain)
	{
		psRows->puiSource += (uint32)uiRows * psRows->uiSourceStride;
	}
}


//////////////////////////////////////////////////////////////////////////
//
// See KernalDriver.h.  MPU0's own board is given them here.
//
//////////////////////////////////////////////////////////////////////////
void KernalShareOffsets(const uint8* puiOffsets, uint16 uiCount)
{
	gpuiKernalOffsets = puiOffsets;
	guiKernalOffsets = uiCount;
	memset(gauiKernalOffsetsGiven, 0, sizeof(gauiKernalOffsetsGiven));
	if (gpuiKernalGraphics)
	{
		memcpy((uint8*)gpuiKernalGraphics + KERNAL_GRAPHICS_OFFSETS_LOW + KERNAL_GRAPHICS_FREE_START, puiOffsets, uiCount);
		memcpy((uint8*)gpuiKernalGraphics + KERNAL_GRAPHICS_OFFSETS_HIGH + KERNAL_GRAPHICS_FREE_START, puiOffsets + KERNAL_SHARE_OFFSETS_MOST, uiCount);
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
	sRows.uiStart = 0;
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

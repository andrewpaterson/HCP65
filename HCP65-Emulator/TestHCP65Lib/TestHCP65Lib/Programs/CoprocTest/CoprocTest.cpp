#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include "Coprocessor/Coproc.h"
#include "CoprocTest.h"


//The job block (CoprocTest.h), found by the host through the program's header.  Its header is set as start up runs
//the initialisers, before the host writes a job.
extern "C" SCoprocTestJob	CoprocJob;
SCoprocTestJob				CoprocJob = { { COPROC_TEST_ID, COPROC_TEST_VERSION, 0, sizeof(SCoprocTestJob), 0, COPROCESSOR_JOB_IDLE, 0, 0 } };

static int32				giInitialised = 0x12345678;
static uint16				guiJobs;		//bss: 0 at the start.


//////////////////////////////////////////////////////////////////////////
//
// Rows uiFirstRow to uiFirstRow + uiRows - 1 of C = A x B, row by column.
//
//////////////////////////////////////////////////////////////////////////
static void Multiply(SCoprocTestJob* psJob)
{
	int		iRow;
	int		iColumn;
	int		i;
	int32	iSum;

	for (iRow = psJob->uiFirstRow; iRow < psJob->uiFirstRow + psJob->uiRows; iRow++)
	{
		for (iColumn = 0; iColumn < COPROC_TEST_SIZE; iColumn++)
		{
			iSum = 0;
			for (i = 0; i < COPROC_TEST_SIZE; i++)
			{
				iSum += psJob->aiA[iRow * COPROC_TEST_SIZE + i] * psJob->aiB[i * COPROC_TEST_SIZE + iColumn];
			}
			psJob->aiC[iRow * COPROC_TEST_SIZE + iColumn] = iSum;
		}
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The job loop: resident, it waits for a job, does it and tells the main
// processor.
//
//////////////////////////////////////////////////////////////////////////
int main(void)
{
	int32*	piCopy;
	uint16	uiCommand;

	for (;;)
	{
		uiCommand = CoprocWaitForJob(&CoprocJob.sHeader);
		if (uiCommand == COPROC_TEST_MULTIPLY)
		{
			Multiply(&CoprocJob);
			piCopy = (int32*)malloc(sizeof(CoprocJob.aiC));
			if (piCopy)
			{
				memcpy(piCopy, CoprocJob.aiC, sizeof(CoprocJob.aiC));
				memcpy(CoprocJob.aiC, piCopy, sizeof(CoprocJob.aiC));
				CoprocJob.uiHeap = (uint32)piCopy;
				free(piCopy);
			}
			CoprocJob.pC.Set(CoprocJob.aiC);
			guiJobs++;
			CoprocJob.uiDone = guiJobs;
			CoprocJob.iInitialised = giInitialised;
			CoprocFinishJob(&CoprocJob.sHeader, COPROCESSOR_JOB_DONE, 0);
		}
		else if (uiCommand == COPROC_TEST_ABORT)
		{
			abort();
		}
		else if (uiCommand == COPROC_TEST_ASSERT)
		{
			assert(uiCommand == COPROC_TEST_MULTIPLY);
			CoprocFinishJob(&CoprocJob.sHeader, COPROCESSOR_JOB_DONE, 0);
		}
		else
		{
			CoprocFinishJob(&CoprocJob.sHeader, COPROCESSOR_JOB_FAILED, COPROC_TEST_UNKNOWN);
		}
	}
	return 0;
}

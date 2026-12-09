#include <stdlib.h>
#include <string.h>
#include "CoprocLib/Coproc.h"
#include "CoprocTest.h"


//The job block (CoprocTest.h), found by the host through the program's header.
extern "C" SCoprocTestJob	CoprocJob;
SCoprocTestJob				CoprocJob;

static int32				giInitialised = 0x12345678;
static uint16				guiJobs;		//bss: 0 at the start.


//////////////////////////////////////////////////////////////////////////
//
// C = A x B, row by column.
//
//////////////////////////////////////////////////////////////////////////
static void Multiply(SCoprocTestJob* psJob)
{
	int		iRow;
	int		iColumn;
	int		i;
	int32	iSum;

	for (iRow = 0; iRow < COPROC_TEST_SIZE; iRow++)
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
// The job loop: resident, it waits for a command, does it and tells the
// main processor.
//
//////////////////////////////////////////////////////////////////////////
int main(void)
{
	int32*	piCopy;

	for (;;)
	{
		while (CoprocJob.uiCommand == COPROC_TEST_IDLE)
		{
		}

		Multiply(&CoprocJob);
		piCopy = (int32*)malloc(sizeof(CoprocJob.aiC));
		if (piCopy)
		{
			memcpy(piCopy, CoprocJob.aiC, sizeof(CoprocJob.aiC));
			memcpy(CoprocJob.aiC, piCopy, sizeof(CoprocJob.aiC));
			CoprocJob.uiHeap = (uint32)piCopy;
			free(piCopy);
		}
		guiJobs++;
		CoprocJob.uiDone = guiJobs;
		CoprocJob.iInitialised = giInitialised;
		CoprocJob.uiCommand = COPROC_TEST_IDLE;
		CoprocDone();
	}
	return 0;
}

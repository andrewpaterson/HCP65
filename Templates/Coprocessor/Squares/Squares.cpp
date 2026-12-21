#include "Coprocessor/Coproc.h"
#include "../SquaresJob.h"


//The job block: its address is in the program's header, where the host finds it.
extern "C" SSquaresJob	CoprocJob;
SSquaresJob				CoprocJob = { { SQUARES_ID, SQUARES_VERSION, 0, sizeof(SSquaresJob), 0, COPROCESSOR_JOB_IDLE, 0, 0 } };


//////////////////////////////////////////////////////////////////////////
//
// The job loop: waits for each job the host gives it, does it and says
// how it went.  The program stays loaded between jobs.
//
//////////////////////////////////////////////////////////////////////////
int main(void)
{
	uint16	i;

	for (;;)
	{
		if (CoprocWaitForJob(&CoprocJob.sHeader) != SQUARES_RUN)
		{
			CoprocFinishJob(&CoprocJob.sHeader, COPROCESSOR_JOB_FAILED, SQUARES_UNKNOWN);
			continue;
		}
		for (i = 0; (i < CoprocJob.uiCount) && (i < SQUARES_COUNT); i++)
		{
			CoprocJob.aiValues[i] = CoprocJob.aiValues[i] * CoprocJob.aiValues[i];
		}
		CoprocFinishJob(&CoprocJob.sHeader, COPROCESSOR_JOB_DONE, 0);
	}
	return 0;
}


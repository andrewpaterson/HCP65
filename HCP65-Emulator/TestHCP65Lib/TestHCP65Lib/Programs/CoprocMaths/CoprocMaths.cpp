#include <stdlib.h>
#include <math.h>
#include "Coprocessor/Coproc.h"
#include "CoprocMaths.h"


extern "C" SCoprocMathsJob	CoprocJob;
SCoprocMathsJob				CoprocJob = { { COPROC_MATHS_ID, COPROC_MATHS_VERSION, 0, sizeof(SCoprocMathsJob), 0, COPROCESSOR_JOB_IDLE, 0, 0 } };


//////////////////////////////////////////////////////////////////////////
//
// The job loop: floats and multiplies through the maths tables, which
// the driver copied in when it loaded the program.
//
//////////////////////////////////////////////////////////////////////////
int main(void)
{
	void*	pvBlock;
	int		i;

	for (;;)
	{
		if (CoprocWaitForJob(&CoprocJob.sHeader) != COPROC_MATHS_RUN)
		{
			CoprocFinishJob(&CoprocJob.sHeader, COPROCESSOR_JOB_FAILED, 1);
			continue;
		}
		for (i = 0; i < COPROC_MATHS_COUNT; i++)
		{
			CoprocJob.afOut[i] = sqrtf(CoprocJob.afIn[i]) / 2.0f + CoprocJob.afIn[i] * CoprocJob.afIn[i];
			CoprocJob.aiOut[i] = CoprocJob.aiIn[i] * CoprocJob.aiIn[i];
		}
		pvBlock = malloc(64);
		CoprocJob.uiHeap = (uint32)pvBlock;
		free(pvBlock);
		CoprocFinishJob(&CoprocJob.sHeader, COPROCESSOR_JOB_DONE, 0);
	}
	return 0;
}

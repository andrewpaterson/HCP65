#include "Coproc.h"


//////////////////////////////////////////////////////////////////////////
//
// Spins until the host sets the job busy (only the coprocessor sees its
// memory while it runs, so nothing else contends), and returns its
// command.
//
//////////////////////////////////////////////////////////////////////////
uint16 CoprocWaitForJob(SCoprocJobHeader* psJob)
{
	while (psJob->uiStatus != COPROCESSOR_JOB_BUSY)
	{
	}
	return psJob->uiCommand;
}


//////////////////////////////////////////////////////////////////////////
//
// The job is over: its error, then its status (DONE or FAILED), then the
// main processor is told.
//
//////////////////////////////////////////////////////////////////////////
void CoprocFinishJob(SCoprocJobHeader* psJob, uint16 uiStatus, uint16 uiError)
{
	psJob->uiError = uiError;
	psJob->uiStatus = uiStatus;
	CoprocDone();
}

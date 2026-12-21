#ifndef __COPROC_H__
#define __COPROC_H__
#include "User/HCP65CoprocessorBoard.h"


//A coprocessor program's side of the HCP65 Coprocessor Board: HCP65/Coprocessor, which a coprocessor program's project
//links as a program's links HCP65/User.  CoprocStart.asm starts it (its entry) and calls main, which runs the program's job loop;
//CoprocVectors.asm has its vectors and the header the host reads (SCoprocessorHeader, at COPROCESSOR_HEADER_ADDRESS).
//It has no kernal: what it may use of Libc65 is the compiler's runtime, string.h, math.h and malloc (over its memory
//from the program's end to bank $0F), not stdio, files or anything else that calls the kernal.
//
//The job block is the global the header's uiJob names (extern "C" CoprocJob).  CoprocStart calls CoprocDone once before
//main, when start up is over (COPROCESSOR_PROGRAM_STARTED): the host writes the first job after that, as it does every
//other, because start up clears bss and runs the initialisers, which would undo a job written before.
//
//CoprocDone tells the main processor: it touches COPROCESSOR_TOUCH_ADDRESS, which sets the coprocessor's INT on the
//board, and the driver wakes a host waiting for it (KernalDeviceWait).
extern "C" void		CoprocDone(void);

//The job loop's helpers (CoprocJob.cpp), over the job block's SCoprocJobHeader (HCP65CoprocessorBoard.h):
//CoprocWaitForJob spins until the host has set a job busy and returns its command; CoprocFinishJob sets the status
//(COPROCESSOR_JOB_DONE or _FAILED) and error and calls CoprocDone.  A program's main is a loop of the two:
//
//	for (;;)
//	{
//		uiCommand = CoprocWaitForJob(&CoprocJob.sHeader);
//		...
//		CoprocFinishJob(&CoprocJob.sHeader, COPROCESSOR_JOB_DONE, 0);
//	}
uint16				CoprocWaitForJob(SCoprocJobHeader* psJob);
void				CoprocFinishJob(SCoprocJobHeader* psJob, uint16 uiStatus, uint16 uiError);


#endif // __COPROC_H__

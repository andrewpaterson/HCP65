#ifndef __COPROC_H__
#define __COPROC_H__
#include "UserLib/HCP65CoprocessorBoard.h"


//A coprocessor program's side of the HCP65 Coprocessor Board: CoprocLib, which a coprocessor program's project links as
//a program's links UserLib.  CoprocStart.asm starts it (its entry) and calls main, which runs the program's job loop;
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


#endif // __COPROC_H__

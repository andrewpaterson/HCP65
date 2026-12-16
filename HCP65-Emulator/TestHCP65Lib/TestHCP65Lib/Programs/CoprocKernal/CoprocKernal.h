#ifndef __COPROC_KERNAL_H__
#define __COPROC_KERNAL_H__


//CoprocKernalDriver.cpp, the test's driver for the VIA Board (\OS\Drivers\VIA.DRV), and CoprocKernalHost.cpp, the
//program that asks it: its Control's COPROC_KERNAL_RUN runs a CoprocTest multiply on coprocessor uiValue of the first
//Coprocessor Board through the kernal's coprocessor functions (KernalDeviceCalls.h, CoprocessorPlan.txt B9).  Its
//result is 0 if all was right, COPROC_KERNAL_OPEN_FAILED plus the result if the kernal's open failed, else the step that
//went wrong.  COPROC_KERNAL_ALLOCATE allocates uiValue coprocessors for the kernal and closes them: its result is the
//allocate's (KERNAL_DEVICE_*), COPROC_KERNAL_OPEN_FAILED if one wouldn't close.
#define COPROC_KERNAL_RUN			1
#define COPROC_KERNAL_ALLOCATE		2
#define COPROC_KERNAL_UNITS			2		//The machine's.
#define COPROC_KERNAL_OPEN_FAILED	1000
#define COPROC_KERNAL_PROGRAM		"\\coproc.cop"


#endif // __COPROC_KERNAL_H__


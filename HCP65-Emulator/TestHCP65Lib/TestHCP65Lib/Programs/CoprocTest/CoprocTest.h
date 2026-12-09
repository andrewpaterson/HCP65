#ifndef __COPROC_TEST_H__
#define __COPROC_TEST_H__
#include "UserLib/HCP65CoprocessorBoard.h"


//The job block coproc.cop (CoprocTest.cpp) and its hosts share (CoprocessorPlan.txt C6): its address is in the program's
//header, and it starts with SCoprocJobHeader.  COPROC_TEST_MULTIPLY works out rows uiFirstRow to uiFirstRow + uiRows - 1
//of C = A x B, copies them through a block it mallocs (whose address it leaves in uiHeap), counts the job in uiDone and
//copies a global's initial value to iInitialised (the program's data was loaded) and points pC at aiC.  COPROC_TEST_ABORT aborts and
//COPROC_TEST_ASSERT fails an assert, each failing the job (COPROCESSOR_JOB_EXITED); any other command fails with
//COPROC_TEST_UNKNOWN.  Every member is a whole number of words, so the 65 compiler and a host's lay it out the same.
#define COPROC_TEST_ID			0x54504F43	//"COPT".
#define COPROC_TEST_VERSION		1
#define COPROC_TEST_SIZE		16

#define COPROC_TEST_MULTIPLY	1
#define COPROC_TEST_ABORT		2
#define COPROC_TEST_ASSERT		3

#define COPROC_TEST_UNKNOWN		7			//uiError for a command it doesn't know.

struct SCoprocTestJob
{
	SCoprocJobHeader	sHeader;
	uint16				uiFirstRow;
	uint16				uiRows;
	uint16				uiDone;			//Jobs done since the program started.
	uint16				uiReserved;
	uint32				uiHeap;
	int32				iInitialised;
	TCoprocPointer<int32>	pC;			//aiC, set by every multiply: a coprocessor pointer the host reads through.
	int32				aiA[COPROC_TEST_SIZE * COPROC_TEST_SIZE];
	int32				aiB[COPROC_TEST_SIZE * COPROC_TEST_SIZE];
	int32				aiC[COPROC_TEST_SIZE * COPROC_TEST_SIZE];
};


#endif // __COPROC_TEST_H__

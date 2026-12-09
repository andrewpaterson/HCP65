#ifndef __COPROC_TEST_H__
#define __COPROC_TEST_H__
#include "BaseLib/PrimitiveTypes.h"


//The job block coproc.cop (CoprocTest.cpp) and the host that runs it share: its address is in the program's header
//(SCoprocessorHeader::uiJob).  The host writes A, B and the command; the program multiplies the 4 x 4 matrices into C,
//copies C through a block it mallocs (whose address it leaves in uiHeap), counts the job, sets the command back to
//COPROC_TEST_IDLE and calls CoprocDone.
#define COPROC_TEST_IDLE		0
#define COPROC_TEST_MULTIPLY	1
#define COPROC_TEST_SIZE		4

struct SCoprocTestJob
{
	volatile uint16	uiCommand;
	uint16			uiDone;			//Jobs done since the program started.
	int32			aiA[COPROC_TEST_SIZE * COPROC_TEST_SIZE];
	int32			aiB[COPROC_TEST_SIZE * COPROC_TEST_SIZE];
	int32			aiC[COPROC_TEST_SIZE * COPROC_TEST_SIZE];
	uint32			uiHeap;
	int32			iInitialised;	//A global's initial value, copied: the program's data was loaded.
};


#endif // __COPROC_TEST_H__

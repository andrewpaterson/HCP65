#ifndef __SQUARES_JOB_H__
#define __SQUARES_JOB_H__
#include "UserLib/HCP65CoprocessorBoard.h"


//The job block squares.cop (Squares.cpp) and its host (Host.cpp) share: it starts with SCoprocJobHeader, then the
//job's inputs and results.  SQUARES_RUN replaces each of the first uiCount of aiValues with its square; any other
//command fails with SQUARES_UNKNOWN.  Change SQUARES_VERSION when the struct changes, so a host never runs a program
//built against another layout (CCoprocessor::Load checks it).  SQUARES_ID is the program's four characters: give a
//program of your own its own.
#define SQUARES_ID			0x51535153	//"SQSQ".
#define SQUARES_VERSION		1
#define SQUARES_COUNT		64

#define SQUARES_RUN			1			//The program's own commands.

#define SQUARES_UNKNOWN		1			//uiError for a command it doesn't know.

struct SSquaresJob
{
	SCoprocJobHeader	sHeader;
	uint16				uiCount;
	uint16				uiReserved;
	int32				aiValues[SQUARES_COUNT];
};


#endif // __SQUARES_JOB_H__


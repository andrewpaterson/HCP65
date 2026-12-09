#ifndef __COPROC_MATHS_H__
#define __COPROC_MATHS_H__
#include "UserLib/HCP65CoprocessorBoard.h"


//The job block coprocmaths.cop (CoprocMaths.cpp) and its host share.  The program uses the maths tables
//(CoprocMathTables.asm), so loading it copies them in.  COPROC_MATHS_RUN works out, for each i, afOut[i] =
//sqrtf(afIn[i]) / 2 + afIn[i] * afIn[i] (soft float: its divide reads MathInvertHigh) and aiOut[i] = aiIn[i] * aiIn[i]
//(the runtime's multiply reads MathMult), and leaves a block it mallocs in uiHeap (the heap ends below the tables).
#define COPROC_MATHS_ID			0x4D504F43	//"COPM".
#define COPROC_MATHS_VERSION	1
#define COPROC_MATHS_COUNT		8

#define COPROC_MATHS_RUN		1

struct SCoprocMathsJob
{
	SCoprocJobHeader	sHeader;
	uint32				uiHeap;
	float				afIn[COPROC_MATHS_COUNT];
	float				afOut[COPROC_MATHS_COUNT];
	int32				aiIn[COPROC_MATHS_COUNT];
	int32				aiOut[COPROC_MATHS_COUNT];
};


#endif // __COPROC_MATHS_H__

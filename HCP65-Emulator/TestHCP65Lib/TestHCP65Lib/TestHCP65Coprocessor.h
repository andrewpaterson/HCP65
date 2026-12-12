#ifndef __TEST_HCP65_COPROCESSOR_H__
#define __TEST_HCP65_COPROCESSOR_H__
#include "HCP65Lib/HCP65.h"
#include "HCP65Lib/HCP65MemoryBoard.h"
#include "HCP65Lib/HCP65Coprocessor.h"


//TestHCP65Coprocessor.cpp's machine with a Coprocessor Board, which other tests that run coprocessor programs share
//(TestRaster65.cpp's).  The board is in socket X with its window at $400000: coprocessor n's memory is at
//$400000 + n x 1MB on the main bus while it has none.
#define TEST_COPROCESSOR_SLOT		3				//Socket X: the channel's register 1, D3-D2.
#define TEST_COPROCESSOR_DEVICE		0x118000		//Slot 3 in kernel mode.
#define TEST_COPROCESSOR_REGISTERS	(TEST_COPROCESSOR_DEVICE + HCP65_COPROCESSOR_REGISTERS)
#define TEST_COPROCESSOR_WINDOW		0x400000		//Window 1.

//The board, with iFitted coprocessors, in socket X and the test's memory board in window 0; the CPU runs puiCPU (a
//BRA to itself if NULL) and the board is out of reset.
void TestCoprocessorMachine(CHCP65* pcHCP65, CHCP65MemoryBoard* pcMemory, CHCP65CoprocessorBoard* pcBoard, int iFitted, const uint8* puiCPU = NULL, size uiCPULength = 0);

//The coprocessors in iMask given their memory back and let go.
void TestCoprocessorGo(CHCP65* pcHCP65, int iMask);

//The machine runs until every coprocessor in iMask has touched; then they are stopped, their memory taken and their
//INTs cleared.  False if they didn't in time.
bool TestCoprocessorRunUntilDone(CHCP65* pcHCP65, CHCP65CoprocessorBoard* pcBoard, int iMask);

//A job, uiCommand, for coprocessor iCoprocessor, its job block at uiJob: written through the window, its status busy.
void TestCoprocessorStartJob(CHCP65* pcHCP65, int iCoprocessor, uint32 uiJob, uint16 uiCommand);


#endif // __TEST_HCP65_COPROCESSOR_H__

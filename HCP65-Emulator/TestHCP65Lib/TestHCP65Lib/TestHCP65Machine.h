#ifndef __TEST_HCP65_MACHINE_H__
#define __TEST_HCP65_MACHINE_H__
#include "HCP65Lib/HCP65.h"
#include "HCP65Lib/HCP65MemoryBoard.h"


//The HCP65's clock in the machine and board tests; the kernal's run at TestHCP65Kernal.h's TEST_HCP65_CLOCK_RATE.
#define TEST_HCP65_MACHINE_CLOCK_RATE	10000000


//The machine tests' helpers (TestHCP65Machine.cpp), which the boards' tests use too.

//uiLength bytes of puiBytes copied to puiMemory at uiAddress.
void TestHCP65Put(uint8* puiMemory, uint32 uiAddress, const uint8* puiBytes, size uiLength);

//A memory board in the test's socket (V, device 18): in window 0 until the channel says otherwise, so main memory is
//$000000 to $3FFFFF, the kernel mode part from $200000.
void TestHCP65AddMemory(CHCP65* pcHCP65, CHCP65MemoryBoard* pcMemory);

//The byte of main memory at the physical address uiAddress (there must be memory there).
uint8* TestHCP65Main(CHCP65* pcHCP65, uint32 uiAddress);

//A program in ROM and the same in RAM at its address (as the start up's copy would leave it), started from $8000 by
//the reset vector.
void TestHCP65Program(CHCP65* pcHCP65, const uint8* puiProgram, size uiLength);

//Native mode, interrupts on, then waits; uiIrqHandler and uiNmiHandler are the native vectors.  Returns the MPU's RAM.
uint8* TestHCP65WaitingKernal(CHCP65* pcHCP65, uint16 uiIrqHandler, uint16 uiNmiHandler);

//szFilename is written with uiSize bytes of nothing, or szText if it's given.
void TestHCP65WriteFile(const char* szFilename, const char* szText, size uiSize);


#endif // __TEST_HCP65_MACHINE_H__


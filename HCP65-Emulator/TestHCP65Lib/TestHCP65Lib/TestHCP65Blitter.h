#ifndef __TEST_HCP65_BLITTER_H__
#define __TEST_HCP65_BLITTER_H__
#include "HCP65Lib/HCP65Blitter.h"


//The Blitter Board's register helpers (TestHCP65Blitter.cpp), which the Graphics Board's tests use too.

//uiValue written to the Blitter Board's 24 bit address whose low byte's register is uiRegister, or its 16 bit count's.
void TestHCP65BlitterAddress(CHCP65BlitterBoard* pcBlitter, uint32 uiRegister, uint32 uiValue);

//The Blitter Board's count's start and stop written.
void TestHCP65BlitterCount(CHCP65BlitterBoard* pcBlitter, uint16 uiStart, uint16 uiStop);

//The Blitter Board's count, read from its start registers.
uint16 TestHCP65BlitterReadCount(CHCP65BlitterBoard* pcBlitter);


#endif // __TEST_HCP65_BLITTER_H__


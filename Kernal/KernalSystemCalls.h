#ifndef __KERNAL_SYSTEM_CALLS_H__
#define __KERNAL_SYSTEM_CALLS_H__
#include "BaseLib/PrimitiveTypes.h"


//The system calls (COP 13: HCP65User.h's SKernalSystemCall): the SD card's directories and files beyond reading them,
//the kernal's memory, and mapping the heap's banks.
uint16	KernalCallSystem(uint32 uiAddress);

//The maths tables, loaded from the card if they weren't, copied to puiDest (KERNAL_NUM_TABLE_BANKS banks: MathMult, then
//MathInvertHigh); a KERNAL_RESULT_*.  The Coprocessor Board's driver's.
uint16	KernalLoadMathTables(void);
uint16	KernalCopyMathTables(uint8* puiDest);


#endif // __KERNAL_SYSTEM_CALLS_H__

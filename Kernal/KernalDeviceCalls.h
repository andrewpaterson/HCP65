#ifndef __KERNAL_DEVICE_CALLS_H__
#define __KERNAL_DEVICE_CALLS_H__
#include "BaseLib/PrimitiveTypes.h"


#define KERNAL_MAX_HANDLES		32		//Handles open at once, every process's.


//The device calls (COP 12, UserLib/HCP65User.h's KernalDevice*): a process's handles on units of the boards, through
//their drivers.  The call block is at uiAddress in the running process's memory.  Returns a KERNAL_DEVICE_* result.
uint16	KernalCallDevice(uint32 uiAddress);

//The handles uiProcess has open are let go (it has ended); KernalCloseDrivers lets its boards go.
void	KernalCloseHandles(uint8 uiProcess);
void	KernalCloseCallerHandles(uint16 uiCaller);

//The kernal's and drivers' use of a Coprocessor Board's coprocessors (CoprocessorPlan.txt B9, Q18): what a program does
//through the device calls, owned by KERNAL_DRIVER_KERNAL_OWNER, so a coprocessor is the first opener's until it is
//closed (Open is KERNAL_DEVICE_IN_USE while a program has it, and a program's open is while the kernal has it).
//Control is COPROCESSOR_BOARD_*'s, with kernel addresses: LOAD's value is a path the kernal can read, and MAP's result
//is the coprocessor's memory as the kernal sees it (no copy, and no Read or Write).  The results are KERNAL_DEVICE_*.
//Allocate opens uiCount that nobody has, the kernal included, on any of the boards: all or none, as KernalDeviceAllocate.
uint16	KernalCoprocessorAllocate(uint16 uiCount, uint16* puiHandles);
uint16	KernalCoprocessorOpen(uint16 uiBoard, uint16 uiUnit, uint16* puiHandle);
uint16	KernalCoprocessorControl(uint16 uiHandle, uint16 uiCode, uint32 uiValue, uint32* puiResult);
uint16	KernalCoprocessorWait(uint16 uiHandle, uint16 uiTicks);
uint16	KernalCoprocessorClose(uint16 uiHandle);


#endif // __KERNAL_DEVICE_CALLS_H__

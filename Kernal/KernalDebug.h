#ifndef __KERNAL_DEBUG_H__
#define __KERNAL_DEBUG_H__
#include "BaseLib/PrimitiveTypes.h"


struct SHCP65DebugSlots;


//What the kernal tells the emulator for a debugger (DebugLib/HCP65DebugMessage.h): each process started and ended, each
//main memory bank given to a process, each driver loaded from the SD card (where it is, before it runs), each
//process's failed check (its break call, which asks whether a debugger watches) and each program a coprocessor is given
//(COPROC.DRV tells it, and when it is reset).  They cost little, and on a real
//HCP65 they do nothing.
void	KernalDebugProcessStarted(uint8 uiProcess, const char* szPath);
void	KernalDebugProcessEnded(uint8 uiProcess, uint16 uiExitCode);
void	KernalDebugBank(uint8 uiPhysical);
void	KernalDebugDriver(uint16 uiSlot, const char* szPath, uint32 uiAddress, uint32 uiSize);
void	KernalDebugSeldom(const char* szPath, uint32 uiAddress, uint32 uiSize);
void	KernalDebugCopier(uint8 uiProcess);
void	KernalDebugCoprocessor(uint16 uiSlot, uint16 uiUnit, const char* szPath);
bool	KernalDebugBreak(uint8 uiProcess, uint32 uiAddress);
void	KernalDebugStack(uint8 uiProcess, uint16 uiCanary);
void	KernalDebugPointer(uint32 uiPlace, bool bShown);
void	KernalDebugSlots(const void* pvTable, uint8 uiEntries, uint16 uiEntrySize, const uint8* puiRunning, const SHCP65DebugSlots* psLayout);


#endif // __KERNAL_DEBUG_H__

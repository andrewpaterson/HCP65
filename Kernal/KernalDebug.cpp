#include <string.h>
#include "DebugLib/HCP65DebugMessage.h"
#include "KernalDebug.h"


SHCP65DebugMessage	gsKernalDebugMessage;	//Only read during the WDM that tells of it.
SHCP65DebugMessage	gsKernalDebugStackMessage;	//KernalDebugStack's own: a switch may come while another is being filled.


extern "C" void		KernalDebugTell(SHCP65DebugMessage* psMessage) noexcept;		//KernalDebug.asm: the WDM.


//////////////////////////////////////////////////////////////////////////
//
// szPath into the message, cut short if it doesn't fit.
//
//////////////////////////////////////////////////////////////////////////
static void KernalDebugSetName(const char* szPath)
{
	uint16	i;

	for (i = 0; (i < HCP65_DEBUG_NAME_SIZE - 1) && (szPath[i] != '\0'); i++)
	{
		gsKernalDebugMessage.szName[i] = szPath[i];
	}
	gsKernalDebugMessage.szName[i] = '\0';
}


//////////////////////////////////////////////////////////////////////////
//
// uiProcess has started running szPath.
//
//////////////////////////////////////////////////////////////////////////
void KernalDebugProcessStarted(uint8 uiProcess, const char* szPath)
{
	gsKernalDebugMessage.uiCommand = HCP65_DEBUG_STARTED;
	gsKernalDebugMessage.uiValue = uiProcess;
	gsKernalDebugMessage.uiExitCode = 0;
	KernalDebugSetName(szPath);
	KernalDebugTell(&gsKernalDebugMessage);
}


//////////////////////////////////////////////////////////////////////////
//
// uiProcess has ended with uiExitCode.
//
//////////////////////////////////////////////////////////////////////////
void KernalDebugProcessEnded(uint8 uiProcess, uint16 uiExitCode)
{
	gsKernalDebugMessage.uiCommand = HCP65_DEBUG_ENDED;
	gsKernalDebugMessage.uiValue = uiProcess;
	gsKernalDebugMessage.uiExitCode = uiExitCode;
	KernalDebugTell(&gsKernalDebugMessage);
}


//////////////////////////////////////////////////////////////////////////
//
// The main memory bank uiPhysical was given to a process: the emulator
// fills it in its fill mode.  The kernal doesn't clear the banks it gives
// (a program's start up clears its bss).
//
//////////////////////////////////////////////////////////////////////////
void KernalDebugBank(uint8 uiPhysical)
{
	gsKernalDebugMessage.uiCommand = HCP65_DEBUG_BANK;
	gsKernalDebugMessage.uiValue = uiPhysical;
	KernalDebugTell(&gsKernalDebugMessage);
}


//////////////////////////////////////////////////////////////////////////
//
// The copier (KernalCopier.h) runs as uiProcess: a debugger leaves it
// alone (no breakpoints, no data watches, no stepping into it).
//
//////////////////////////////////////////////////////////////////////////
void KernalDebugCopier(uint8 uiProcess)
{
	gsKernalDebugMessage.uiCommand = HCP65_DEBUG_COPIER;
	gsKernalDebugMessage.uiValue = uiProcess;
	KernalDebugTell(&gsKernalDebugMessage);
}


//////////////////////////////////////////////////////////////////////////
//
// The driver szPath was put at uiAddress (uiSize bytes, relocated, not run
// yet) for the board in uiSlot: a debugger can bind its breakpoints in it
// before its constructors run.
//
//////////////////////////////////////////////////////////////////////////
void KernalDebugDriver(uint16 uiSlot, const char* szPath, uint32 uiAddress, uint32 uiSize)
{
	gsKernalDebugMessage.uiCommand = HCP65_DEBUG_DRIVER;
	gsKernalDebugMessage.uiValue = (uint8)uiSlot;
	gsKernalDebugMessage.uiAddress = uiAddress;
	gsKernalDebugMessage.uiSize = uiSize;
	KernalDebugSetName(szPath);
	KernalDebugTell(&gsKernalDebugMessage);
}


//////////////////////////////////////////////////////////////////////////
//
// The seldom code, szPath, was put at uiAddress in main memory (uiSize
// bytes, relocated, not run yet), one copy every processor calls: a
// debugger moves its lines and symbols there.
//
//////////////////////////////////////////////////////////////////////////
void KernalDebugSeldom(const char* szPath, uint32 uiAddress, uint32 uiSize)
{
	gsKernalDebugMessage.uiCommand = HCP65_DEBUG_SELDOM;
	gsKernalDebugMessage.uiValue = 0;
	gsKernalDebugMessage.uiAddress = uiAddress;
	gsKernalDebugMessage.uiSize = uiSize;
	KernalDebugSetName(szPath);
	KernalDebugTell(&gsKernalDebugMessage);
}


//////////////////////////////////////////////////////////////////////////
//
// Coprocessor uiUnit of the Coprocessor Board in uiSlot was given the
// program szPath (loaded, not run yet), or with "" was reset or closed:
// a debugger binds the program's breakpoints in its space before it runs
// (CoprocessorPlan.txt D3).
//
//////////////////////////////////////////////////////////////////////////
void KernalDebugCoprocessor(uint16 uiSlot, uint16 uiUnit, const char* szPath)
{
	gsKernalDebugMessage.uiCommand = HCP65_DEBUG_COPROCESSOR;
	gsKernalDebugMessage.uiValue = (uint8)uiSlot;
	gsKernalDebugMessage.uiAddress = uiUnit;
	gsKernalDebugMessage.uiSize = 0;
	KernalDebugSetName(szPath);
	KernalDebugTell(&gsKernalDebugMessage);
}


//////////////////////////////////////////////////////////////////////////
//
// uiProcess failed a check: its break call is at uiAddress (its own
// address).  True if a debugger watches (the emulator answers in the
// message); a real HCP65 leaves the answer false.
//
//////////////////////////////////////////////////////////////////////////
bool KernalDebugBreak(uint8 uiProcess, uint32 uiAddress)
{
	gsKernalDebugMessage.uiCommand = HCP65_DEBUG_BREAK;
	gsKernalDebugMessage.uiValue = uiProcess;
	gsKernalDebugMessage.uiExitCode = 0;
	gsKernalDebugMessage.uiAddress = uiAddress;
	KernalDebugTell(&gsKernalDebugMessage);
	return gsKernalDebugMessage.uiExitCode == HCP65_DEBUG_WATCHED;
}


//////////////////////////////////////////////////////////////////////////
//
// uiProcess's running stack (a thread's, or main's) has its canary at
// uiCanary in its bank 0: the emulator stops where the stack goes below
// it, as the kernal only finds that at the program's next call.
//
//////////////////////////////////////////////////////////////////////////
void KernalDebugStack(uint8 uiProcess, uint16 uiCanary)
{
	gsKernalDebugStackMessage.uiCommand = HCP65_DEBUG_STACK;
	gsKernalDebugStackMessage.uiValue = uiProcess;
	gsKernalDebugStackMessage.uiAddress = uiCanary;
	KernalDebugTell(&gsKernalDebugStackMessage);
}


//////////////////////////////////////////////////////////////////////////
//
// The slot table is at pvTable, uiEntries of uiEntrySize bytes laid out as
// psLayout says, and the running slot's ID at puiRunning: the emulator reads
// the programs' threads from it for a debugger (ThreadsPlan.txt F1).
//
//////////////////////////////////////////////////////////////////////////
void KernalDebugSlots(const void* pvTable, uint8 uiEntries, uint16 uiEntrySize, const uint8* puiRunning, const SHCP65DebugSlots* psLayout)
{
	gsKernalDebugMessage.uiCommand = HCP65_DEBUG_SLOTS;
	gsKernalDebugMessage.uiValue = uiEntries;
	gsKernalDebugMessage.uiExitCode = uiEntrySize;
	gsKernalDebugMessage.uiAddress = (uint32)pvTable;
	gsKernalDebugMessage.uiSize = (uint32)puiRunning;
	memcpy(gsKernalDebugMessage.szName, psLayout, sizeof(SHCP65DebugSlots));
	KernalDebugTell(&gsKernalDebugMessage);
}


//////////////////////////////////////////////////////////////////////////
//
// The pointer's place is kept at uiPlace (the PS2 driver's, with its count
// of packets taken after it), and it is shown or hidden (bShown): the
// emulator keeps a shown one under the host's pointer.
//
//////////////////////////////////////////////////////////////////////////
void KernalDebugPointer(uint32 uiPlace, bool bShown)
{
	gsKernalDebugMessage.uiCommand = HCP65_DEBUG_POINTER;
	gsKernalDebugMessage.uiValue = bShown ? 1 : 0;
	gsKernalDebugMessage.uiAddress = uiPlace;
	KernalDebugTell(&gsKernalDebugMessage);
}
